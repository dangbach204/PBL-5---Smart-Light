#include "insights.h"
#include "app_insights.h"
#include "state_variables.h"
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "esp_diagnostics.h"
#include "esp_diagnostics_metrics.h"
#include "esp_heap_caps.h"
#include "esp_insights.h"
#include "esp_system.h"
#include "esp_app_desc.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_rmaker_core.h"

#define TAG "smartlight_diag"
#define QUEUE_SIZE 12
// Fixed queue bounds memory while offline. Oldest unsent entry is discarded on overflow.
typedef struct { unsigned sequence; unsigned type; char message[96]; } entry_t;
static entry_t queue[QUEUE_SIZE];
static unsigned head, count, next_sequence;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static unsigned alloc_failures;
static size_t failed_size;
static bool ready, metrics_ready, variables_ready;
static int64_t last_variables_attempt;
static _Atomic bool mqtt_connected;
static _Atomic int64_t connected_at;

void insights_mqtt_connected(bool connected) {
  if (connected) {
    connected_at = esp_timer_get_time();
    insights_variables_refresh();
  }
  mqtt_connected = connected;
}

static void insights_ingest(unsigned type, const char *format, ...);
static int last_mode, last_effect, last_character;
static bool have_selection;
static int64_t last_poll, last_attempt, last_metrics, last_clock_warning;
static bool clock_warned;

static void record(unsigned type, const char *format, ...) {
  entry_t entry = {.type = type};
  va_list args;
  va_start(args, format);
  vsnprintf(entry.message, sizeof(entry.message), format, args);
  va_end(args);
  portENTER_CRITICAL(&lock);
  if (count == QUEUE_SIZE) { head = (head + 1) % QUEUE_SIZE; --count; }
  entry.sequence = ++next_sequence;
  queue[(head + count++) % QUEUE_SIZE] = entry;
  portEXIT_CRITICAL(&lock);
}

void insights_error(const char *source, const char *message) {
  record(ESP_DIAG_LOG_TYPE_ERROR, "%s: %s", source, message);
}

void insights_warning(const char *message, int value) {
  record(ESP_DIAG_LOG_TYPE_WARNING, "%s (%d)", message, value);
}

void insights_alloc_failed(size_t size) {
  portENTER_CRITICAL(&lock);
  if (alloc_failures != UINT32_MAX) ++alloc_failures;
  failed_size = size;
  portEXIT_CRITICAL(&lock);
}

void insights_selection(int mode, int effect, int character) {
  static const char *const modes[] = {"Sprite", "Effect", "Music Bars", "Music Rainbow", "Scrolling Text", "Clock", "Paint", "Image"};
  static const char *const effects[] = {"Rainbow", "Blink", "Breathing", "Meteor", "Christmas", "Fire", "Snowfall", "Wave", "Fireworks"};
  static const char *const characters[] = {"Dog", "Car", "Train", "Reindeer Sleigh", "Santa Claus", "Christmas Tree", "Snowman", "Penguin", "Peach Blossom", "Apricot Blossom", "Lantern", "Banh Chung"};
  if (have_selection) {
    if (mode != last_mode && mode >= 0 && mode < 8)
      record(ESP_DIAG_LOG_TYPE_EVENT, "Mode: %s", modes[mode]);
    if (mode == 1 && (last_mode != 1 || effect != last_effect) && effect >= 0 && effect < 9)
      record(ESP_DIAG_LOG_TYPE_EVENT, "Effect: %s", effects[effect]);
    if (mode == 0 && (last_mode != 0 || character != last_character) && character >= 0 && character < 12)
      record(ESP_DIAG_LOG_TYPE_EVENT, "Character: %s", characters[character]);
  }
  last_mode = mode; last_effect = effect; last_character = character;
  have_selection = true;
}

static const char *reset_name(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "software reset";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_EXT: return "external reset";
    default: return "other";
  }
}

static esp_err_t register_metrics(void) {
  esp_err_t err = esp_diag_metrics_register(TAG, "rssi", "Wi-Fi RSSI", "wifi", ESP_DIAG_DATA_TYPE_INT);
  if (err != ESP_OK) return err;
  err = esp_diag_metrics_add_unit("rssi", "dBm");
  if (err == ESP_OK) err = esp_diag_metrics_register(TAG, "heap_free", "Free heap", "heap", ESP_DIAG_DATA_TYPE_UINT);
  if (err == ESP_OK) err = esp_diag_metrics_add_unit("heap_free", "bytes");
  if (err != ESP_OK) esp_diag_metrics_unregister_all();
  return err;
}

void insights_poll(bool clock_selected) {
  int64_t now = esp_timer_get_time();
  if (last_poll && now - last_poll < 1000000) return;
  last_poll = now;
  bool valid_time = time(NULL) > 1700000000L;
  if (clock_selected && !valid_time) {
    if (!clock_warned || now - last_clock_warning >= 300000000) {
      insights_warning("Clock has no valid system time", 0);
      last_clock_warning = now;
      clock_warned = true;
    }
  } else clock_warned = false;

  // Do not timestamp cloud data with 1970; retry without a separate task/timer.
  if (!ready) {
    if (!mqtt_connected || now - connected_at < 5000000 || !valid_time || (last_attempt && now - last_attempt < 30000000)) return;
    last_attempt = now;
    if (!esp_rmaker_get_node_id()) return;
    if (app_insights_enable() != ESP_OK) return;
    ready = true;
    ESP_LOGW(TAG, "Insights active: valid time, MQTT connected");
    const esp_app_desc_t *app = esp_app_get_description();
    char sha[17];
    for (unsigned i = 0; i < 8; ++i) snprintf(sha + i * 2, 3, "%02x", app->app_elf_sha256[i]);
    ESP_LOGW(TAG, "Firmware %s: ELF SHA prefix=%s; log arguments=TLV", app->version, sha);
    esp_reset_reason_t reason = esp_reset_reason();
    ESP_DIAG_EVENT(TAG, "Boot: %s (reset reason=%d)", reset_name(reason), (int)reason);
  }
  if (!metrics_ready && (!last_metrics || now - last_metrics >= 60000000)) {
    last_metrics = now;
    metrics_ready = register_metrics() == ESP_OK;
    if (!metrics_ready) ESP_LOGE(TAG, "Cannot register Insights metrics");
    else last_metrics = 0;
  }

  if (!variables_ready && (!last_variables_attempt || now - last_variables_attempt >= 30000000)) {
    last_variables_attempt = now;
    esp_err_t variable_err = insights_variables_register();
    variables_ready = variable_err == ESP_OK;
    if (!variables_ready) ESP_LOGE(TAG, "Cannot register Insights variables: %s", esp_err_to_name(variable_err));
  }
  if (variables_ready) insights_variables_report();

  // No diagnostic API is called from the allocation failure hook itself.
  unsigned failures;
  size_t size;
  portENTER_CRITICAL(&lock);
  failures = alloc_failures; size = failed_size;
  alloc_failures = 0;
  portEXIT_CRITICAL(&lock);
  if (failures) record(ESP_DIAG_LOG_TYPE_ERROR, "Memory allocation failed: count=%u, last bytes=%u", failures, (unsigned)size);

  for (unsigned i = 0; i < 4; ++i) {
    entry_t entry;
    portENTER_CRITICAL(&lock);
    bool available = count != 0;
    if (available) {
      entry = queue[head];
    }
    portEXIT_CRITICAL(&lock);
    if (!available) break;
    if (entry.type == ESP_DIAG_LOG_TYPE_EVENT) {
      esp_err_t event_err = esp_diag_log_event(TAG, "EV (%" PRIu32 ") %s: %s", esp_log_timestamp(), TAG, entry.message);
      if (event_err != ESP_OK) {
        ESP_LOGW(TAG, "Event deferred: %s (%s)", entry.message, esp_err_to_name(event_err));
        break;
      }
      ESP_LOGW(TAG, "Event accepted by Diagnostics: %s", entry.message);
    } else {
      // Explicit ingestion avoids collecting unrelated library WARN/ERROR logs.
      // esp_diag_log_write accepts application tags; writev only captures Wi-Fi.
      insights_ingest(entry.type, "%s", entry.message);
    }
    portENTER_CRITICAL(&lock);
    if (count && queue[head].sequence == entry.sequence) {
      head = (head + 1) % QUEUE_SIZE; --count;
    }
    portEXIT_CRITICAL(&lock);
  }
  if (metrics_ready && (!last_metrics || now - last_metrics >= 60000000)) {
    last_metrics = now;
    esp_err_t err = esp_diag_metrics_add_uint("heap_free", heap_caps_get_free_size(MALLOC_CAP_8BIT));
    wifi_ap_record_t ap;
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
      esp_err_t wifi_err = esp_diag_metrics_add_int("rssi", ap.rssi);
      if (err == ESP_OK) err = wifi_err;
    }
    if (err != ESP_OK) ESP_LOGW(TAG, "Insights metric buffer full: %s", esp_err_to_name(err));
  }
}

static void insights_ingest(unsigned type, const char *format, ...) {
  va_list args;
  va_start(args, format);
  esp_diag_log_write(type == ESP_DIAG_LOG_TYPE_ERROR ? ESP_LOG_ERROR : ESP_LOG_WARN, TAG, format, args);
  va_end(args);
}
