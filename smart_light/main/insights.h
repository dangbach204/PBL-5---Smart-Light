#pragma once

#include <stdbool.h>
#include <stdint.h>

bool insights_start(bool power, uint8_t brightness, uint8_t mode, uint8_t effect, uint8_t sprite);
void insights_power_changed(bool power);
void insights_brightness_changed(uint8_t brightness);
void insights_mode_changed(uint8_t mode);
void insights_effect_selected(uint8_t effect);
void insights_sprite_selected(uint8_t sprite);
void insights_image_uploaded(void);
void insights_paint_uploaded(void);
void insights_poll(void);
void insights_wifi_weak(int rssi);
void insights_wifi_disconnected(unsigned reason);
