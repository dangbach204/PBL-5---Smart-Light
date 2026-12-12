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
    ESP_ERROR_CHECK(nvs_flash_erase());
    e = nvs_flash_init();
  }
  ESP_ERROR_CHECK(e);
  ESP_ERROR_CHECK(nvs_open("smartlight", NVS_READWRITE, &g_nvs));

  size_t len = sizeof(img);
  if (nvs_get_blob(g_nvs, "img32", img, &len) == ESP_OK && len == sizeof(img)) hasImg = true;
  len = sizeof(paintBuf);
  nvs_get_blob(g_nvs, "paint32", paintBuf, &len);
}

esp_err_t storage_save_img(void) {
  esp_err_t err = nvs_set_blob(g_nvs, "img32", img, sizeof(img));
  if (err == ESP_OK) err = nvs_commit(g_nvs);
  if (err != ESP_OK) ESP_LOGE(TAG, "Save image failed: %s", esp_err_to_name(err));
  return err;
}

esp_err_t storage_save_paint(void) {
  esp_err_t err = nvs_set_blob(g_nvs, "paint32", paintBuf, sizeof(paintBuf));
  if (err == ESP_OK) err = nvs_commit(g_nvs);
  if (err != ESP_OK) ESP_LOGE(TAG, "Save paint failed: %s", esp_err_to_name(err));
  return err;
}
