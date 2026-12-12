#include <stdlib.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_pm.h"
#include "state.h"
#include "storage.h"
#include "display.h"
#include "audio.h"
#include "net.h"
#include "rainmaker.h"
#include "web.h"
#include "buttons.h"
#include "oled.h"
#include "insights.h"

static const char *TAG = "smartlight";

static void heap_alloc_failed(size_t size, uint32_t caps, const char *function_name) {
  ESP_EARLY_LOGE(TAG, "Allocation failed: %u bytes, caps=0x%lx, caller=%s, free=%u, largest=%u",
                 (unsigned)size, (unsigned long)caps, function_name,
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
}

void app_main(void) {
  ESP_ERROR_CHECK(heap_caps_register_failed_alloc_callback(heap_alloc_failed));
  g_mtx = xSemaphoreCreateMutex();
  storage_start();
  // DFS va light sleep tu dong; driver RMT/I2C/I2S giu PM lock khi truyen.
  esp_pm_config_t pm = {
    .max_freq_mhz = 160,
    .min_freq_mhz = 10,
    .light_sleep_enable = true,
  };
  ESP_ERROR_CHECK(esp_pm_configure(&pm));
  setenv("TZ", "ICT-7", 1);   // gio Viet Nam
  tzset();
  led_start();
  buttons_start();
  oled_start();

  rm_start();                 // WiFi + RainMaker (BLE cau hinh lan dau bang app RainMaker)
  web_start();                // web local: http://192.168.4.1 hoac dia chi IP trong WiFi nha

  micOk = micBegin();
  if (micOk) ESP_LOGI(TAG, "Mic I2S: OK");
  else ESP_LOGE(TAG, "Microphone initialization failed");

  bool i2s_transition_warned = false;

  // ===== vong lap chinh (tuong duong loop() cua Arduino) =====
  while (1) {
    buttons_poll();
    oled_poll();
    unsigned long now = millis();

    LOCK();
    if (now - lastStep >= (unsigned long)stepMs) {
      lastStep = now;
      if (power && !testMode) {
        offsetX = (offsetX + dir + COLS) % COLS;
        stepCount++;
        txtScroll++;
        dirty = true;
      }
    }
    if (!timeOk && time(NULL) > 1700000000L) timeOk = true;   // da co gio (NTP hoac dien thoai)
    bool wantSound = soundMode && power && !testMode;
    insights_poll();
    UNLOCK();

    // I2S master giu clock/PM lock khi enabled; tat luc khong can lay mau.
    if (micOk) {
      if (!micSetActive(wantSound)) {
        if (!i2s_transition_warned) {
          ESP_LOGW(TAG, "Microphone I2S state change failed");
          i2s_transition_warned = true;
        }
      } else if (i2s_transition_warned) {
        i2s_transition_warned = false;
      }
    }
    // doc mic ngoai mutex de web khong bi chan ~30ms
    if (wantSound && readAudio()) {
      LOCK(); dirty = true; UNLOCK();
    }

    now = millis();
    LOCK();
    if (extra == 3 && power && now - lastFx >= 30) {   // ~33 khung/giay
      // thanh toc do 1..20 -> he so 0.2..2.0
      float k = ((420 - stepMs) / 20) / 10.0f;
      fxT += min(now - lastFx, 100UL) / 1000.0f * k;
      lastFx = now;
      dirty = true;
    }
    if (dirty) {
      dirty = false;
      render();
    }
    UNLOCK();

    net_poll();               // bat WiFi "SmartLight" khi can
    rm_poll();                // khoi tao Insights sau khi MQTT da ket noi
    // Polling web/network khong can chay 500 lan/giay; 10 ms van
    // dap ung nhanh lenh dieu khien va giam CPU khi khong co khung hinh moi.
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
