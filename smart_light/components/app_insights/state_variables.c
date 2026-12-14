#include "insights.h"
#include "state_variables.h"
#include <stdint.h>
#include <stdatomic.h>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "esp_diagnostics_variables.h"
#include "esp_netif.h"
#include "esp_wifi.h"

// Application snapshots are supplied and consumed only by the main loop.
static int mode, effect, brightness;
static bool power, have_state;
static portMUX_TYPE network_lock = portMUX_INITIALIZER_UNLOCKED;
static uint32_t disconnect_count, disconnect_reason;

void insights_state(int current_mode, int current_effect, bool current_power, int current_brightness) {
  mode = current_mode;
  effect = current_effect;
  power = current_power;
  brightness = current_brightness;
  have_state = true;
}

// Called for every STA disconnect, including failures before Insights starts.
void insights_wifi_disconnected(unsigned reason) {
  portENTER_CRITICAL(&network_lock);
  disconnect_reason = reason;
  if (disconnect_count != UINT32_MAX) ++disconnect_count;
  portEXIT_CRITICAL(&network_lock);
}

typedef struct {
  const char *tag, *key, *label, *path;
  esp_diag_data_type_t type;
} variable_t;
static const variable_t variables[] = {
  {"smartlight", "light_effect", "Effect", "SmartLight", ESP_DIAG_DATA_TYPE_INT},
  {"smartlight", "light_mode", "Mode", "SmartLight", ESP_DIAG_DATA_TYPE_INT},
  {"smartlight", "light_power", "Power", "SmartLight", ESP_DIAG_DATA_TYPE_INT},
  {"smartlight", "light_bright", "Brightness", "SmartLight", ESP_DIAG_DATA_TYPE_INT},
  {"ip", "ipv4", "IPv4", "IP.Station", ESP_DIAG_DATA_TYPE_IPv4},
  {"ip", "gw", "Gateway", "IP.Station", ESP_DIAG_DATA_TYPE_IPv4},
  {"ip", "netmask", "Netmask", "IP.Station", ESP_DIAG_DATA_TYPE_IPv4},
  {"wifi", "reason", "Last Wi-Fi disconnect reason", "Wi-Fi.Station", ESP_DIAG_DATA_TYPE_UINT},
  {"wifi", "auth", "Auth Mode", "Wi-Fi.Station", ESP_DIAG_DATA_TYPE_UINT},
  {"wifi", "disconn_cnt", "Disconnect count since last reboot", "Wi-Fi.Station", ESP_DIAG_DATA_TYPE_UINT},
  {"wifi", "channel", "Channel", "Wi-Fi.Station", ESP_DIAG_DATA_TYPE_UINT},
};
#define VARIABLE_COUNT (sizeof(variables) / sizeof(variables[0]))
static unsigned registered;
static uint32_t sent[VARIABLE_COUNT];
static uint32_t sent_mask;
static int64_t last_snapshot;
static _Atomic bool refresh_requested;

void insights_variables_refresh(void) {
  // Called from MQTT/event tasks; only the main loop owns the value cache.
  atomic_store(&refresh_requested, true);
}

esp_err_t insights_variables_register(void) {
  // Resume partial registration without unregistering the library's own variable.
  while (registered < VARIABLE_COUNT) {
    const variable_t *v = &variables[registered];
    esp_err_t err = esp_diag_variable_register(v->tag, v->key, v->label, v->path, v->type);
    if (err != ESP_OK) return err;
    ++registered;
  }
  return ESP_OK;
}

void insights_variables_report(void) {
  if (registered != VARIABLE_COUNT) return;
  int64_t now = esp_timer_get_time();
  bool refresh = atomic_exchange(&refresh_requested, false);
  if (!last_snapshot || now - last_snapshot >= 300000000 || refresh) {
    // SDK acceptance is not an end-to-end cloud acknowledgement. Refresh stable
    // values after metadata/reconnect and periodically to recover a lost snapshot.
    sent_mask = 0;
    last_snapshot = now;
  }
  uint32_t values[VARIABLE_COUNT] = {(uint32_t)effect, (uint32_t)mode, power ? 1U : 0U, (uint32_t)brightness};
  uint32_t available = ((1U << VARIABLE_COUNT) - 1U);
  if (!have_state) available &= ~0xfU;
  esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  esp_netif_ip_info_t ip = {0};
  if (sta && esp_netif_is_netif_up(sta) && esp_netif_get_ip_info(sta, &ip) == ESP_OK) {
    values[4] = ip.ip.addr;
    values[5] = ip.gw.addr;
    values[6] = ip.netmask.addr;
  }
  portENTER_CRITICAL(&network_lock);
  values[7] = disconnect_reason;
  values[9] = disconnect_count;
  portEXIT_CRITICAL(&network_lock);
  wifi_ap_record_t ap;
  if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
    values[8] = ap.authmode;
    values[10] = ap.primary;
  } else {
    // Preserve last known auth/channel while disconnected; do not invent readings.
    available &= ~((1U << 8) | (1U << 10));
  }
  for (unsigned i = 0; i < VARIABLE_COUNT; ++i) {
    uint32_t bit = 1U << i;
    if (!(available & bit) || ((sent_mask & bit) && sent[i] == values[i])) continue;
    const variable_t *v = &variables[i];
    esp_err_t err;
    if (v->type == ESP_DIAG_DATA_TYPE_IPv4) err = esp_diag_variable_add_ipv4(v->key, values[i]);
    else if (v->type == ESP_DIAG_DATA_TYPE_INT) err = esp_diag_variable_add_int(v->key, (int32_t)values[i]);
    else err = esp_diag_variable_add_uint(v->key, values[i]);
    // If the Diagnostics buffer is full, retain the previous cache and retry next poll.
    if (err == ESP_OK) { sent[i] = values[i]; sent_mask |= bit; }
  }
}
