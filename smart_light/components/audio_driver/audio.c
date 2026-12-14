#include "insights.h"
#include <math.h>
#include "esp_err.h"
#include "esp_log.h"
#include "driver/i2s_std.h"
#include "state.h"
#include "audio.h"

static i2s_chan_handle_t mic;
static bool mic_active;
static unsigned s_read_failures;
static unsigned long s_last_read_warning;
static const char *TAG = "audio";
static int32_t raw[FFT_N];
static float re[FFT_N], im[FFT_N], win[FFT_N], twR[FFT_N / 2], twI[FFT_N / 2];
static int band_end[BANDS];
_Static_assert((FFT_N & (FFT_N - 1)) == 0, "FFT_N must be a power of two");
float level[BANDS], peak[BANDS];
static float agc = 0, avgVol = 0;
float volume = 0, hue = 0;

bool micBegin(void) {
  for (int i = 0; i < FFT_N; i++) win[i] = 0.5f - 0.5f * cosf(2 * PI * i / (FFT_N - 1));
  for (int i = 0; i < FFT_N / 2; i++) {
    twR[i] = cosf(-2 * PI * i / FFT_N);
    twI[i] = sinf(-2 * PI * i / FFT_N);
  }
  // Logarithmic band boundaries are fixed; compute them once at startup.
  int lo = 2;
  for (int b = 0; b < BANDS; b++) {
    int hi = (int)(2 * powf(100.0f, (b + 1.0f) / BANDS));
    band_end[b] = min(max(hi, lo + 1), FFT_N / 2);
    lo = band_end[b];
  }
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  if (i2s_new_channel(&cc, NULL, &mic) != ESP_OK) return false;
  i2s_std_config_t sc = {
    .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(SRATE),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = (gpio_num_t)MIC_SCK,
      .ws   = (gpio_num_t)MIC_WS,
      .dout = I2S_GPIO_UNUSED,
      .din  = (gpio_num_t)MIC_SD,
      .invert_flags = {},
    },
  };
  sc.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
  if (i2s_channel_init_std_mode(mic, &sc) != ESP_OK) {
    i2s_del_channel(mic);
    mic = NULL;
    return false;
  }
  return true;
}

bool micSetActive(bool active) {
  if (!mic) return false;
  if (active == mic_active) return true;
  esp_err_t err = active ? i2s_channel_enable(mic) : i2s_channel_disable(mic);
  if (err != ESP_OK) return false;
  mic_active = active;
  return true;
}

static void fft(void) {
  for (int i = 1, j = 0; i < FFT_N; i++) {
    int bit = FFT_N >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (int len = 2; len <= FFT_N; len <<= 1) {
    int step = FFT_N / len;
    for (int i = 0; i < FFT_N; i += len)
      for (int k = 0; k < len / 2; k++) {
        int a = i + k, b = a + len / 2;
        float wr = twR[k * step], wi = twI[k * step];
        float tr = re[b] * wr - im[b] * wi;
        float ti = re[b] * wi + im[b] * wr;
        re[b] = re[a] - tr; im[b] = im[a] - ti;
        re[a] += tr;        im[a] += ti;
      }
  }
}

bool readAudio(void) {
  size_t got = 0;
  if (!micOk || !mic_active) return false;
  esp_err_t err = i2s_channel_read(mic, raw, sizeof(raw), &got, 100);
  if (err != ESP_OK || got != sizeof(raw)) {
    if (s_read_failures < 10) s_read_failures++;
    unsigned long now = millis();
    if (s_read_failures == 10 &&
        (!s_last_read_warning || now - s_last_read_warning >= 60000)) {
      s_last_read_warning = now;
      insights_error("hardware", "Repeated microphone I2S read failure");
      ESP_LOGW(TAG, "Microphone read failed: %s, bytes=%u", esp_err_to_name(err), (unsigned)got);
    }
    return false;
  }
  s_read_failures = 0;

  float mean = 0;
  for (int i = 0; i < FFT_N; i++) mean += raw[i] >> 8;   // mau 24 bit
  mean /= FFT_N;
  for (int i = 0; i < FFT_N; i++) {
    re[i] = ((raw[i] >> 8) - mean) * win[i];
    im[i] = 0;
  }
  fft();

  // Chia BANDS dai tan theo thang log, ~60Hz den ~6kHz.
  float band[BANDS], top = 0, total = 0;
  int lo = 2;
  for (int b = 0; b < BANDS; b++) {
    int hi = band_end[b];
    float m = 0;
    // sqrt is monotonic: find the largest energy first, then take one root.
    for (int i = lo; i < hi; i++) m = max(m, re[i] * re[i] + im[i] * im[i]);
    lo = hi;
    band[b] = sqrtf(m) * 4 / FFT_N;   // xap xi bien do
    top = max(top, band[b]);
    total += band[b];
  }

  // tu dong chinh do loi; nguong san de im lang thi tat
  LOCK();
  int sensitivity = sens;
  UNLOCK();
  float floorAmp = 40000.0f / sensitivity;
  agc = max(top, agc * 0.98f);
  float ref = max(agc, floorAmp * 6);
  for (int b = 0; b < BANDS; b++) {
    float v = constrain((band[b] - floorAmp) / (ref - floorAmp), 0.0f, 1.0f);
    v = sqrtf(v);
    level[b] = max(v, level[b] - 0.08f);          // len nhanh, xuong cham
    peak[b]  = max(level[b], peak[b] - 0.03f);    // cham dinh
  }
  float v = constrain((total / BANDS - floorAmp * 0.5f) / (ref * 0.5f), 0.0f, 1.0f);
  volume = max(v, volume * 0.85f);

  // rainbow: troi cham, nhay mau khi co nhip manh
  hue += 0.5f + volume * 4;
  if (v > 0.25f && v > avgVol * 1.5f) hue += 50;
  avgVol = avgVol * 0.9f + v * 0.1f;
  if (hue >= 360) hue -= 360;
  return true;
}
