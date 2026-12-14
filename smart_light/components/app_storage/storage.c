#include "insights.h"
#include "esp_err.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include "state.h"
#include "storage.h"

static nvs_handle_t g_nvs;
static const char *TAG = "storage";

void storage_start(void) {
  esp_err_t e = nvs_flash_init();
  if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    INSIGHTS_CHECK(nvs_flash_erase());
    e = nvs_flash_init();
  }
  INSIGHTS_CHECK(e);
  INSIGHTS_CHECK(nvs_open("smartlight", NVS_READWRITE, &g_nvs));

  size_t len = sizeof(img);
  e = nvs_get_blob(g_nvs, "img32", img, &len);
  if (e == ESP_OK && len == sizeof(img)) hasImg = true;
  else if (e != ESP_ERR_NVS_NOT_FOUND) insights_error("NVS", e == ESP_OK ? "Invalid image length" : esp_err_to_name(e));
  len = sizeof(paintBuf);
  e = nvs_get_blob(g_nvs, "paint32", paintBuf, &len);
  if ((e != ESP_OK && e != ESP_ERR_NVS_NOT_FOUND) || (e == ESP_OK && len != sizeof(paintBuf)))
    insights_error("NVS", e == ESP_OK ? "Invalid paint length" : esp_err_to_name(e));
}

esp_err_t storage_save_img(void) {
  esp_err_t err = nvs_set_blob(g_nvs, "img32", img, sizeof(img));
  if (err == ESP_OK) err = nvs_commit(g_nvs);
  if (err != ESP_OK) {
    insights_error("NVS image save", esp_err_to_name(err));
    ESP_LOGE(TAG, "Save image failed: %s", esp_err_to_name(err));
  }
  return err;
}

esp_err_t storage_save_paint(void) {
  esp_err_t err = nvs_set_blob(g_nvs, "paint32", paintBuf, sizeof(paintBuf));
  if (err == ESP_OK) err = nvs_commit(g_nvs);
  if (err != ESP_OK) {
    insights_error("NVS paint save", esp_err_to_name(err));
    ESP_LOGE(TAG, "Save paint failed: %s", esp_err_to_name(err));
  }
  return err;
}
