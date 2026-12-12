#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include "esp_log.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "insights.h"
#include "network_provisioning/manager.h"
#include "app_network.h"
#include "state.h"
#include "net.h"
#include "oled.h"

// WiFi "SmartLight" (de dung web khi khong co WiFi nha / Internet) chay song song voi RainMaker:
//  - bat ngay khi da vao WiFi nha, hoac
//  - bat sau 30 giay neu da ghep WiFi nha nhung khong vao duoc (router tat, di noi khac), hoac
//  - bat sau 2 phut neu chua tung ghep (dang cho ghep BLE ma nguoi dung khong ghep).
// BLE ghep van chay song song, nen ghep sau van duoc.
#define AP_SSID "SmartLight"
#define AP_PASS "12345678"
#define AP_FALLBACK_MS 30000        // da ghep roi nhung khong vao duoc WiFi
#define AP_FALLBACK_UNPROV_MS 120000 // chua ghep lan nao
#define PROVISIONING_POP "123456"    // ma PoP co dinh de nhap trong app RainMaker

static const char *TAG = "net";
static _Atomic bool s_got_ip, s_prov_active;
static bool s_ap_on;
static unsigned long s_ap_chk;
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
    s_got_ip = true;
  }
  else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    if (s_got_ip) {
      const wifi_event_sta_disconnected_t *event = data;
      unsigned reason = event ? (unsigned)event->reason : 0U;
      ESP_LOGE(TAG, "Wi-Fi disconnected, reason=%u", reason);
      insights_wifi_disconnected(reason);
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

static void enable_ap(void) {
  wifi_mode_t mode;
  if (esp_wifi_get_mode(&mode) != ESP_OK) return;     // WiFi chua san sang, thu lai sau

  if (!esp_netif_get_handle_from_ifkey("WIFI_AP_DEF")) esp_netif_create_default_wifi_ap();

  wifi_config_t ap = { 0 };
  strlcpy((char *)ap.ap.ssid, AP_SSID, sizeof(ap.ap.ssid));
  strlcpy((char *)ap.ap.password, AP_PASS, sizeof(ap.ap.password));
  ap.ap.ssid_len = strlen(AP_SSID);
  ap.ap.channel = 1;                  // neu da vao WiFi nha thi tu dong theo kenh cua router
  ap.ap.max_connection = 4;
  ap.ap.authmode = WIFI_AUTH_WPA2_PSK;

  if (esp_wifi_set_mode(WIFI_MODE_APSTA) != ESP_OK) return;
  if (esp_wifi_set_config(WIFI_IF_AP, &ap) != ESP_OK) return;
  if (mode == WIFI_MODE_NULL && esp_wifi_start() != ESP_OK) return;
  esp_wifi_set_max_tx_power(34);      // 8.5 dBm: on dinh hon tren mot so board C3 mini
  s_ap_on = true;
  ESP_LOGI(TAG, "WiFi %s da bat, mo http://192.168.4.1", AP_SSID);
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
          insights_wifi_weak(ap_info.rssi);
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
  if (s_ap_on) {
    // Neu thu vien ghep doi lai che do STA thi bat lai AP
    if (now - s_ap_chk > 3000) {
      s_ap_chk = now;
      wifi_mode_t m;
      if (esp_wifi_get_mode(&m) == ESP_OK && m != WIFI_MODE_APSTA && m != WIFI_MODE_AP) enable_ap();
    }
    return;
  }
  if (s_got_ip || now > (s_prov_active ? AP_FALLBACK_UNPROV_MS : AP_FALLBACK_MS))
    enable_ap();
}
