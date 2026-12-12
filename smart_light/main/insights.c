#include "insights.h"

#include "esp_diagnostics.h"
#include "esp_diagnostics_variables.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "app_insights.h"
#include <stdarg.h>
#include <stdatomic.h>

static const char *TAG = "insights";
static _Atomic bool s_ready;
static uint8_t s_last_mode;
static uint8_t s_last_effect;
static bool s_last_power;
static uint8_t s_last_brightness;
static uint8_t s_reported_brightness;
static uint8_t s_last_sprite;
static bool s_brightness_pending;
static int64_t s_brightness_changed_at;

static const char *const s_mode_names[] = {
  "Sprite", "Effect", "Music bars", "Music rainbow",
  "Text", "Clock", "Paint", "Image"
};

static const char *const s_effect_names[] = {
  "Rainbow", "Blink", "Breathing", "Meteor", "Christmas",
  "Fire", "Snow", "Wave", "Fireworks"
};

static const char *const s_sprite_names[] = {
  "Dog", "Car", "Train", "Reindeer", "Santa", "Tree",
  "Snowman", "Penguin", "Peach blossom", "Apricot blossom", "Lantern", "Chung cake"
};

static const char *reset_name(esp_reset_reason_t reason)
{
  switch (reason) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    case ESP_RST_BROWNOUT: return "brownout";
    default: return "other";
  }
}

static void report_wifi(esp_log_level_t level, const char *format, ...)
{
#if CONFIG_ESP_INSIGHTS_ENABLED
  if (!s_ready) return;
  va_list args;
  va_start(args, format);
  esp_diag_log_write(level, "net", format, args);
  va_end(args);
#else
  (void)level;
  (void)format;
#endif
}

bool insights_start(bool power, uint8_t brightness, uint8_t mode, uint8_t effect, uint8_t sprite)
{
#if CONFIG_ESP_INSIGHTS_ENABLED
  esp_err_t err;
  // app_insights_enable() initializes the diagnostics variable store.
  // Registering variables before this call returns ESP_ERR_INVALID_STATE.
  err = app_insights_enable();
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "Khong bat duoc ESP Insights: %s", esp_err_to_name(err));
    return false;
  }
#if CONFIG_DIAG_ENABLE_VARIABLES
  err = esp_diag_variable_register("smart_light", "power", "Power", "SmartLight", ESP_DIAG_DATA_TYPE_UINT);
  if (err != ESP_OK) ESP_LOGW(TAG, "Khong dang ky duoc bien power: %s", esp_err_to_name(err));
  err = esp_diag_variable_register("smart_light", "brightness", "Brightness", "SmartLight", ESP_DIAG_DATA_TYPE_UINT);
  if (err != ESP_OK) ESP_LOGW(TAG, "Khong dang ky duoc bien brightness: %s", esp_err_to_name(err));
  err = esp_diag_variable_register("smart_light", "mode", "Mode", "SmartLight", ESP_DIAG_DATA_TYPE_UINT);
  if (err != ESP_OK) ESP_LOGW(TAG, "Khong dang ky duoc bien mode: %s", esp_err_to_name(err));
  err = esp_diag_variable_register("smart_light", "effect", "Effect", "SmartLight", ESP_DIAG_DATA_TYPE_UINT);
  if (err != ESP_OK) ESP_LOGW(TAG, "Khong dang ky duoc bien effect: %s", esp_err_to_name(err));
#endif

  esp_diag_log_hook_enable(ESP_DIAG_LOG_TYPE_ERROR |
                           ESP_DIAG_LOG_TYPE_WARNING |
                           ESP_DIAG_LOG_TYPE_EVENT);
  s_ready = true;
  s_last_mode = mode;
  s_last_effect = effect;
  s_last_power = power;
  s_last_brightness = brightness;
  s_reported_brightness = brightness;
  s_last_sprite = sprite;
#if CONFIG_DIAG_ENABLE_VARIABLES
  (void)esp_diag_variable_add_uint("power", power ? 1U : 0U);
  (void)esp_diag_variable_add_uint("brightness", brightness);
  (void)esp_diag_variable_add_uint("mode", mode);
  (void)esp_diag_variable_add_uint("effect", effect);
#endif
  err = esp_diag_log_event("smart_light", "Reboot: %s", reset_name(esp_reset_reason()));
  if (err == ESP_OK) ESP_LOGW(TAG, "ESP Insights active; reboot event queued");
  else ESP_LOGE(TAG, "ESP Insights event queue failed: %s", esp_err_to_name(err));
  return true;
#else
  (void)power;
  (void)brightness;
  (void)mode;
  (void)effect;
  (void)sprite;
  return false;
#endif
}

void insights_power_changed(bool power)
{
#if CONFIG_ESP_INSIGHTS_ENABLED && CONFIG_DIAG_ENABLE_VARIABLES
  if (s_ready && power != s_last_power) {
    s_last_power = power;
    (void)esp_diag_variable_add_uint("power", power ? 1U : 0U);
    ESP_DIAG_EVENT("smart_light", "Power: %s", power ? "on" : "off");
  }
#else
  (void)power;
#endif
}

void insights_brightness_changed(uint8_t brightness)
{
#if CONFIG_ESP_INSIGHTS_ENABLED && CONFIG_DIAG_ENABLE_VARIABLES
  if (s_ready && brightness != s_last_brightness) {
    s_last_brightness = brightness;
    (void)esp_diag_variable_add_uint("brightness", brightness);
    s_brightness_pending = true;
    s_brightness_changed_at = esp_timer_get_time();
  }
#else
  (void)brightness;
#endif
}

void insights_mode_changed(uint8_t mode)
{
#if CONFIG_ESP_INSIGHTS_ENABLED
  if (s_ready && mode != s_last_mode) {
    s_last_mode = mode;
#if CONFIG_DIAG_ENABLE_VARIABLES
    (void)esp_diag_variable_add_uint("mode", mode);
#endif
    if (mode < sizeof(s_mode_names) / sizeof(s_mode_names[0]))
      ESP_DIAG_EVENT("smart_light", "Mode: %s", s_mode_names[mode]);
  }
#else
  (void)mode;
#endif
}

void insights_effect_selected(uint8_t effect)
{
#if CONFIG_ESP_INSIGHTS_ENABLED
  if (s_ready && (effect != s_last_effect || s_last_mode != 1)) {
    s_last_mode = 1;
#if CONFIG_DIAG_ENABLE_VARIABLES
    (void)esp_diag_variable_add_uint("mode", 1);
    if (effect != s_last_effect) (void)esp_diag_variable_add_uint("effect", effect);
#endif
    s_last_effect = effect;
    if (effect < sizeof(s_effect_names) / sizeof(s_effect_names[0]))
      ESP_DIAG_EVENT("smart_light", "Effect: %s", s_effect_names[effect]);
  }
#else
  (void)effect;
#endif
}

void insights_sprite_selected(uint8_t sprite)
{
#if CONFIG_ESP_INSIGHTS_ENABLED
  if (s_ready && (sprite != s_last_sprite || s_last_mode != 0)) {
    s_last_sprite = sprite;
    s_last_mode = 0;
#if CONFIG_DIAG_ENABLE_VARIABLES
    (void)esp_diag_variable_add_uint("mode", 0);
#endif
    if (sprite < sizeof(s_sprite_names) / sizeof(s_sprite_names[0]))
      ESP_DIAG_EVENT("smart_light", "Image: %s", s_sprite_names[sprite]);
  }
#else
  (void)sprite;
#endif
}

void insights_image_uploaded(void)
{
#if CONFIG_ESP_INSIGHTS_ENABLED
  if (s_ready) {
    s_last_mode = 7;
#if CONFIG_DIAG_ENABLE_VARIABLES
    (void)esp_diag_variable_add_uint("mode", 7);
#endif
    ESP_DIAG_EVENT("smart_light", "Image uploaded");
  }
#endif
}

void insights_paint_uploaded(void)
{
#if CONFIG_ESP_INSIGHTS_ENABLED
  if (s_ready) {
    s_last_mode = 6;
#if CONFIG_DIAG_ENABLE_VARIABLES
    (void)esp_diag_variable_add_uint("mode", 6);
#endif
    ESP_DIAG_EVENT("smart_light", "Paint uploaded");
  }
#endif
}

void insights_poll(void)
{
#if CONFIG_ESP_INSIGHTS_ENABLED && CONFIG_DIAG_ENABLE_VARIABLES
  if (s_ready && s_brightness_pending && esp_timer_get_time() - s_brightness_changed_at >= 1000000) {
    s_brightness_pending = false;
    if (s_last_brightness != s_reported_brightness) {
      s_reported_brightness = s_last_brightness;
      ESP_DIAG_EVENT("smart_light", "Brightness: %u", (unsigned)s_last_brightness);
    }
  }
#endif
}

void insights_wifi_weak(int rssi)
{
  report_wifi(ESP_LOG_WARN, "Wi-Fi signal weak: RSSI=%d dBm", rssi);
}

void insights_wifi_disconnected(unsigned reason)
{
  report_wifi(ESP_LOG_ERROR, "Wi-Fi disconnected, reason=%u", reason);
}
