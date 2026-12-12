#pragma once
#include <stdbool.h>

typedef enum {
  OLED_MENU_MAIN,
  OLED_MENU_BRIGHTNESS,
  OLED_MENU_MODE_GROUPS,
  OLED_MENU_MODE_ITEMS,
} OledMenu;

typedef enum {
  OLED_GROUP_SPRITE,
  OLED_GROUP_FX,
  OLED_GROUP_SOUND,
} OledModeGroup;

// SSD1306 128x64 I2C menu. Call poll from the main loop.
void oled_start(void);
void oled_menu_set(OledMenu menu, OledModeGroup group, int selected);
void oled_provisioning_set(bool active, const char *device_name, const char *pin);
void oled_poll(void);
