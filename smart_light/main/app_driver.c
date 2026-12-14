#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "state.h"
#include "control.h"
#include "display.h"
#include "audio.h"
#include "net.h"
#include "rainmaker.h"
#include "buttons.h"
#include "oled.h"
#include "app_driver.h"
#include "insights.h"

static const char *TAG = "app_driver";

void app_driver_run(void) {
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
    int diagnostic_mode = ctl_mode();
    int diagnostic_effect = fxId, diagnostic_brightness = brightness;
    bool diagnostic_power = power;
    bool clock_selected = diagnostic_mode == 5;
    bool wantSound = soundMode && power && !testMode;
    UNLOCK();

    // I2S master giu clock/PM lock khi enabled; tat luc khong can lay mau.
    if (micOk) {
      if (!micSetActive(wantSound)) {
        if (!i2s_transition_warned) {
          insights_error("hardware", "Microphone I2S state change failed");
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

    insights_state(diagnostic_mode, diagnostic_effect, diagnostic_power, diagnostic_brightness);
    insights_poll(clock_selected);
    net_poll();               // cap nhat ghep BLE va theo doi chat luong WiFi
    // Polling web/network khong can chay 500 lan/giay; 10 ms van
    // dap ung nhanh lenh dieu khien va giam CPU khi khong co khung hinh moi.
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
