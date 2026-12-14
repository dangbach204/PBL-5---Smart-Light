#include <stdlib.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_pm.h"
#include "state.h"
#include "storage.h"
#include "display.h"
#include "audio.h"
#include "rainmaker.h"
#include "web.h"
#include "buttons.h"
#include "oled.h"
#include "app_driver.h"
#include "control.h"
#include "insights.h"

static const char *TAG = "smartlight";

static void heap_alloc_failed(size_t size, uint32_t caps, const char *function_name)
{
  insights_alloc_failed(size);
  (void)caps;
  (void)function_name;
}

void app_main(void)
{
  ESP_ERROR_CHECK(heap_caps_register_failed_alloc_callback(heap_alloc_failed));
  g_mtx = xSemaphoreCreateMutex();
  if (!g_mtx)
  {
    insights_error("memory", "Cannot create application mutex");
    ESP_LOGE(TAG, "Cannot create application mutex");
    abort();
  }
  insights_selection(ctl_mode(), fxId, spriteId);
  storage_start();
  // DFS va light sleep tu dong; driver RMT/I2C/I2S giu PM lock khi truyen.
  esp_pm_config_t pm = {
      .max_freq_mhz = 160,
      .min_freq_mhz = 10,
      .light_sleep_enable = true,
  };
  ESP_ERROR_CHECK(esp_pm_configure(&pm));
  setenv("TZ", "ICT-7", 1); // gio Viet Nam
  tzset();
  led_start();
  buttons_start();
  oled_start();

  rm_start();  // WiFi + RainMaker (BLE cau hinh lan dau bang app RainMaker)
  web_start(); // web local: IP cua ESP trong WiFi nha

  micOk = micBegin();
  if (micOk)
    ESP_LOGI(TAG, "Mic I2S: OK");
  else {
    insights_error("hardware", "Microphone initialization failed");
    ESP_LOGE(TAG, "Microphone initialization failed");
  }

  app_driver_run();
}
