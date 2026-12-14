#pragma once
#include "esp_err.h"
void storage_start(void);        // khoi tao NVS va nap anh / bang mau da luu
esp_err_t storage_save_img(void);
esp_err_t storage_save_paint(void);
