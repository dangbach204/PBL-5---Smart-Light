#include <stdlib.h>
#include <stdatomic.h>
#include "esp_log.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "network_provisioning/manager.h"
#include "app_network.h"
#include "state.h"
#include "net.h"
#include "insights.h"
#include "oled.h"

// Wi-Fi station only; first-time credentials are provided over BLE.
#define PROVISIONING_POP "123456"    // ma PoP co dinh de nhap trong app RainMaker

static const char *TAG = "net";
static _Atomic bool s_got_ip, s_prov_active;
static bool s_pairing_shown;
static unsigned long s_last_rssi_check;
static uint8_t s_weak_samples, s_good_samples;
static bool s_weak_signal;

#define WIFI_RSSI_CHECK_MS 5000
#define WIFI_WEAK_RSSI_DBM (-75)
#define WIFI_RECOVERED_RSSI_DBM (-68)
#define WIFI_RSSI_SAMPLES 3

static void event_cb(void *arg, esp_event_base_t base, int32_t id, void *data) {
  if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    const ip_event_got_ip_t *event = data;
    s_got_ip = true;
    if (event) ESP_LOGW(TAG, "Local web: http://" IPSTR, IP2STR(&event->ip_info.ip));
    /* RainMaker starts SNTP before Wi-Fi. Clear any pre-connection retry
     * backoff now that DNS and the default route are available. */
    if (esp_sntp_enabled()) {
      esp_err_t err = esp_netif_sntp_start();
      if (err == ESP_OK) ESP_LOGW(TAG, "SNTP restarted after obtaining IP");
      else ESP_LOGE(TAG, "Cannot restart SNTP: %s", esp_err_to_name(err));
    }
  }
  else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    const wifi_event_sta_disconnected_t *disconnect = data;
    insights_wifi_disconnected(disconnect ? disconnect->reason : 0U);
    if (s_got_ip) {
      const wifi_event_sta_disconnected_t *event = data;
      unsigned reason = event ? (unsigned)event->reason : 0U;
      ESP_LOGW(TAG, "Wi-Fi disconnected, reason=%u", reason);
      static int64_t last_disconnect_warning;
      int64_t now = esp_timer_get_time();
      if (!last_disconnect_warning || now - last_disconnect_warning >= 60000000) {
        last_disconnect_warning = now;
        insights_warning("Wi-Fi disconnected, reason", (int)reason);
      }
    }
    s_got_ip = false;
  }
  else if (base == NETWORK_PROV_EVENT && id == NETWORK_PROV_START) s_prov_active = true;
  else if (base == NETWORK_PROV_EVENT && id == NETWORK_PROV_END) s_prov_active = false;
}

void net_init(void) {
  ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, event_cb, NULL));
  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, event_cb, NULL));
  ESP_ERROR_CHECK(esp_event_handler_register(NETWORK_PROV_EVENT, NETWORK_PROV_START, event_cb, NULL));
  ESP_ERROR_CHECK(esp_event_handler_register(NETWORK_PROV_EVENT, NETWORK_PROV_END, event_cb, NULL));
}

const char *net_prepare_pin(void) {
  return PROVISIONING_POP;
}

// Hien ten BLE va PoP tren OLED khi dang cho ghep; khong doi mode cua LED.
static void pairing_display_poll(void) {
  bool pairing = s_prov_active && !s_got_ip;
  if (pairing == s_pairing_shown) return;
  if (pairing) {
    char *name = app_network_get_device_service_name();
    if (!name) return; // Thu lai o vong lap sau neu thieu bo nho.
    oled_provisioning_set(true, name, PROVISIONING_POP);
    free(name);
  } else {
    oled_provisioning_set(false, NULL, NULL);
  }
  s_pairing_shown = pairing;
}

void net_poll(void) {
  pairing_display_poll();

  unsigned long now = millis();
  if (s_got_ip && now - s_last_rssi_check >= WIFI_RSSI_CHECK_MS) {
    s_last_rssi_check = now;
    wifi_ap_record_t ap_info;
    if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
      if (ap_info.rssi <= WIFI_WEAK_RSSI_DBM) {
        s_good_samples = 0;
        if (s_weak_samples < WIFI_RSSI_SAMPLES) s_weak_samples++;
        if (!s_weak_signal && s_weak_samples == WIFI_RSSI_SAMPLES) {
          s_weak_signal = true;
          ESP_LOGW(TAG, "Wi-Fi signal weak: RSSI=%d dBm", ap_info.rssi);
          static unsigned long last_weak_warning;
          if (!last_weak_warning || now - last_weak_warning >= 60000) {
            last_weak_warning = now;
            insights_warning("Wi-Fi signal weak, RSSI dBm", ap_info.rssi);
          }
        }
      } else if (ap_info.rssi >= WIFI_RECOVERED_RSSI_DBM) {
        s_weak_samples = 0;
        if (s_good_samples < WIFI_RSSI_SAMPLES) s_good_samples++;
        if (s_weak_signal && s_good_samples == WIFI_RSSI_SAMPLES) s_weak_signal = false;
      } else {
        s_weak_samples = 0;
        s_good_samples = 0;
      }
    }
  } else if (!s_got_ip) {
    s_weak_samples = 0;
    s_good_samples = 0;
    s_weak_signal = false;
  }
}
