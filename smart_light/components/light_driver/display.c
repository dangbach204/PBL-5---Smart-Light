#include "insights.h"
#include <string.h>
#include "esp_err.h"
#include "led_strip.h"
#include "state.h"
#include "sprites.h"
#include "effects.h"
#include "display.h"

static led_strip_handle_t strip;

void led_start(void) {
  // LED RGB tren board luu mau cu; gui khung den de tat han.
  led_strip_handle_t board_rgb;
  led_strip_config_t board_sc = {
    .strip_gpio_num = BOARD_RGB_PIN,
    .max_leds = 1,
    .led_model = LED_MODEL_WS2812,
    .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
    .flags = { .invert_out = false },
  };
  led_strip_rmt_config_t board_rmt = {
    .clk_src = RMT_CLK_SRC_DEFAULT,
    .resolution_hz = 10 * 1000 * 1000,
    .flags = { .with_dma = false },
  };
  INSIGHTS_CHECK(led_strip_new_rmt_device(&board_sc, &board_rmt, &board_rgb));
  INSIGHTS_CHECK(led_strip_clear(board_rgb));
  INSIGHTS_CHECK(led_strip_del(board_rgb));

  led_strip_config_t sc = {
    .strip_gpio_num = LED_PIN,
    .max_leds = NUM_LEDS,
    .led_model = LED_MODEL_WS2812,
    .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
    .flags = { .invert_out = false },
  };
#if LED_USE_SPI
  led_strip_spi_config_t spi = {
    .clk_src = SPI_CLK_SRC_DEFAULT,
    .spi_bus = SPI2_HOST,
    .flags = { .with_dma = true },
  };
  INSIGHTS_CHECK(led_strip_new_spi_device(&sc, &spi, &strip));
#else
  led_strip_rmt_config_t rmt = {
    .clk_src = RMT_CLK_SRC_DEFAULT,
    .resolution_hz = 10 * 1000 * 1000,
    .flags = { .with_dma = false },
  };
  INSIGHTS_CHECK(led_strip_new_rmt_device(&sc, &rmt, &strip));
#endif
  INSIGHTS_CHECK(led_strip_clear(strip));
}

// x: trai -> phai, y: 0 la day tru
void setPixel(int x, int y, uint32_t c) {
  if (y < 0 || y >= ROWS) return;
  x = ((x % COLS) + COLS) % COLS;          // vong quanh tru
  if (mirrorX) x = COLS - 1 - x;
  if (flipY)   y = ROWS - 1 - y;
  int i = y * COLS + x;
  fb[i][0] = c >> 16;
  fb[i][1] = c >> 8;
  fb[i][2] = c;
}

// Ap do sang + gioi han dong roi day ra LED
void showFrame(void) {
  uint32_t sum = 0;
  for (int i = 0; i < NUM_LEDS; i++)
    for (int k = 0; k < 3; k++) sum += fb[i][k] * brightness / 255;

  float mA = sum * 20.0f / 255.0f;
  float budget = MAX_MA - IDLE_MA;
  float scale = (mA > budget) ? budget / mA : 1.0f;

  for (int i = 0; i < NUM_LEDS; i++) {
    led_strip_set_pixel(strip, i,
      (uint8_t)(fb[i][0] * brightness / 255 * scale),
      (uint8_t)(fb[i][1] * brightness / 255 * scale),
      (uint8_t)(fb[i][2] * brightness / 255 * scale));
  }
  esp_err_t refresh_err = led_strip_refresh(strip);
  static unsigned long last_refresh_error;
  if (refresh_err != ESP_OK && (!last_refresh_error || millis() - last_refresh_error >= 60000)) {
    last_refresh_error = millis();
    insights_error("LED refresh", esp_err_to_name(refresh_err));
  }
}

// mau theo goc 0..360, v 0..1
uint32_t wheel(float h, float v) {
  h = fmodf(h, 360) / 60;
  int i = (int)h;
  float f = h - i;
  uint8_t on = 255 * v, up = on * f, dn = on * (1 - f);
  uint8_t r, g, b;
  switch (i) {
    case 0:  r = on; g = up; b = 0;  break;
    case 1:  r = dn; g = on; b = 0;  break;
    case 2:  r = 0;  g = on; b = up; break;
    case 3:  r = 0;  g = dn; b = on; break;
    case 4:  r = up; g = 0;  b = on; break;
    default: r = on; g = 0;  b = dn; break;
  }
  return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

uint32_t dim(uint32_t c, float v) {
  v = constrain(v, 0.0f, 1.0f);
  return ((uint32_t)(((c >> 16) & 255) * v) << 16) |
         ((uint32_t)(((c >> 8) & 255) * v) << 8) |
          (uint32_t)((c & 255) * v);
}

// so "ngau nhien" co dinh theo n, de khong phai luu trang thai
float rnd(uint32_t n) {
  n = (n ^ 61) ^ (n >> 16);
  n *= 9;
  n ^= n >> 4;
  n *= 0x27d4eb2d;
  n ^= n >> 15;
  return (n % 1000) / 1000.0f;
}

static uint32_t sprite_color(char c) {
  switch (c) {
    case 'B': return spriteId == 2 ? 0x0050FF : 0xFF8010; // xanh / vang nau
    case 'D': return 0x802800;
    case 'R': return 0xFF0000;
    case 'G': return 0x00C030;
    case 'C': return 0x00C0FF;
    case 'Y': return 0xFFE000;
    case 'W': return 0xC0C0C0;
    case 'K': return 0x302050; // "den" -> tim toi de van nhin thay
    case 'S': return 0xFF9060;   // da
    case 'N': return 0x1040C0;   // xanh dam (canh cut)
    case 'O': return 0xFF6000;
    case 'P': return 0xFF1050;   // hong dao
    case 'L': return 0xFF6090;
    case 'y': return 0x806000;   // day cuong
    case '1': case '2': case '3': {   // den nhap nhay tren cay
      const uint32_t L[4] = { 0xFF0000, 0xFFD000, 0x0060FF, 0xFF00C0 };
      return L[(stepCount / 4 + (c - '1')) % 4];
    }
    default:  return 0;
  }
}

void render(void) {
  memset(fb, 0, sizeof(fb));

  if (power && testMode) {
    // Dung: hang do o day, hang xanh duong o dinh, chu F xanh la doc xuoi
    for (int x = 0; x < COLS; x++) {
      setPixel(x, 0, 0xFF0000);
      setPixel(x, ROWS - 1, 0x0000FF);
    }
    for (int y = 3; y <= 12; y++) setPixel(12, y, 0x00FF00);
    for (int x = 12; x <= 18; x++) setPixel(x, 12, 0x00FF00);
    for (int x = 12; x <= 16; x++) setPixel(x, 8, 0x00FF00);
  } else if (power && extra == 1) {
    renderPaint();
  } else if (power && extra == 4) {
    renderText();
  } else if (power && extra == 3) {
    renderEffect();
  } else if (power && extra == 2) {
    renderClock();
  } else if (power && soundMode) {
    renderSound();
  } else if (power && showImg) {
    for (int row = 0; row < ROWS; row++)
      for (int col = 0; col < COLS; col++) {
        const uint8_t* p = &img[(row * COLS + col) * 3];
        uint32_t c = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
        setPixel((imgMove ? offsetX : 0) + col, ROWS - 1 - row, c);
      }
  } else if (power) {
    const Sprite s = SPRITES[spriteId];
    int f = (stepCount / 2) % 2;
    bool still = spriteId == 5 || spriteId == 6 || spriteId >= 8;   // dung yen
    int copies = still ? 2 : 1;                    // 2 ban doi dien nhau
    if (spriteId >= 8) {                           // canh hoa / kim tuyen roi
      uint32_t petal = spriteId == 8 ? 0x802040 : 0x806000;
      for (int m = 0; m < 14; m++) {
        int y = ROWS - 1 - (int)((stepCount / 3 + m * 7) % ROWS);
        setPixel((m * 13 + 5) % COLS, y, petal);
      }
    } else if (spriteId >= 3) {                    // tuyet roi phia sau
      for (int m = 0; m < 14; m++) {
        int y = ROWS - 1 - (int)((stepCount / 3 + m * 7) % ROWS);
        setPixel((m * 13 + 5) % COLS, y, 0x506080);
      }
    }
    for (int n = 0; n < copies; n++)
      for (int row = 0; row < SPR_H; row++) {
        const char* line = s.frame[f][row];
        int len = strlen(line);
        for (int col = 0; col < len; col++) {
          if (line[col] == '.') continue;
          int dx = (still || dir > 0) ? col : s.w - 1 - col; // lat hinh khi doi chieu
          int x0 = still ? 2 + n * COLS / 2 : offsetX;
          setPixel(x0 + dx, 3 + (SPR_H - 1 - row), sprite_color(line[col]));
        }
      }
    if (ground) {
      // mat duong dung yen so voi canh, troi nguoc chieu nhe de tang cam giac chay
      for (int x = 0; x < COLS; x++) {
        bool on = ((x + dir * (stepCount / 3)) % 4 + 4) % 4 < 3;
        if (on) setPixel(x, 2, spriteId >= 8 ? 0xA01000 : spriteId >= 3 ? 0x8090A0 : spriteId == 2 ? 0x606060 : 0x005010);
      }
    }
  }
  showFrame();
}
