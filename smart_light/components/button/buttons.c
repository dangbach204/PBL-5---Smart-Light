#include "insights.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "state.h"
#include "control.h"
#include "sprites.h"
#include "buttons.h"
#include "oled.h"

#define BUTTON_NEXT   BUTTON_NEXT_PIN
#define BUTTON_SELECT BUTTON_SELECT_PIN
#define DEBOUNCE_MS 30
#define BRIGHTNESS_STEP 5

typedef struct {
  gpio_num_t pin;
  bool raw_pressed;
  bool pressed;
  unsigned long raw_changed_at;
} Button;

static Button next_button = { .pin = BUTTON_NEXT };
static Button select_button = { .pin = BUTTON_SELECT };
static OledMenu menu;
static OledModeGroup group;
static int selected;

static bool pressed_now(Button *b, unsigned long now) {
  bool raw = gpio_get_level(b->pin) == 0;
  if (raw != b->raw_pressed) {
    b->raw_pressed = raw;
    b->raw_changed_at = now;
  }
  if (raw != b->pressed && now - b->raw_changed_at >= DEBOUNCE_MS) {
    b->pressed = raw;
    return raw;
  }
  return false;
}

static int item_count(void) {
  switch (menu) {
    case OLED_MENU_MAIN: return 3;
    case OLED_MENU_BRIGHTNESS: return 3;
    case OLED_MENU_MODE_GROUPS: return 4; // Sprite, FX, Sound, Back
    case OLED_MENU_MODE_ITEMS:
      if (group == OLED_GROUP_SPRITE) return SPRITE_COUNT + 1;
      if (group == OLED_GROUP_FX) return 10; // 9 effects + Back
      return 3; // 2 sound modes + Back
  }
  return 3;
}

void buttons_start(void) {
  gpio_config_t cfg = {
    .pin_bit_mask = (1ULL << BUTTON_NEXT) | (1ULL << BUTTON_SELECT),
    .mode = GPIO_MODE_INPUT,
    .pull_up_en = GPIO_PULLUP_ENABLE,
    .pull_down_en = GPIO_PULLDOWN_DISABLE,
    .intr_type = GPIO_INTR_DISABLE,
  };
  INSIGHTS_CHECK(gpio_config(&cfg));
  ESP_LOGI("buttons", "Next=GPIO%d Select=GPIO%d", BUTTON_NEXT, BUTTON_SELECT);
}

void buttons_poll(void) {
  unsigned long now = millis();
  bool next = pressed_now(&next_button, now);
  bool select = pressed_now(&select_button, now);

  if (next) {
    selected = (selected + 1) % item_count();
    oled_menu_set(menu, group, selected);
  }
  if (!select) return;

  switch (menu) {
    case OLED_MENU_MAIN:
      if (selected == 0) {
        LOCK(); ctl_power(!power); UNLOCK();
      } else {
        menu = selected == 1 ? OLED_MENU_MODE_GROUPS : OLED_MENU_BRIGHTNESS;
        selected = 0;
      }
      break;
    case OLED_MENU_BRIGHTNESS:
      if (selected == 2) {
        menu = OLED_MENU_MAIN;
        selected = 2;
      } else {
        LOCK();
        ctl_brightness(brightness + (selected == 0 ? BRIGHTNESS_STEP : -BRIGHTNESS_STEP));
        UNLOCK();
      }
      break;
    case OLED_MENU_MODE_GROUPS:
      if (selected == 3) {
        menu = OLED_MENU_MAIN;
        selected = 1;
      } else {
        group = (OledModeGroup)selected;
        menu = OLED_MENU_MODE_ITEMS;
        selected = 0;
      }
      break;
    case OLED_MENU_MODE_ITEMS:
      if (selected == item_count() - 1) {
        menu = OLED_MENU_MODE_GROUPS;
        selected = group;
      } else {
        LOCK();
        if (group == OLED_GROUP_SPRITE) ctl_sprite(selected);
        else if (group == OLED_GROUP_FX) ctl_fx(selected);
        else ctl_sound(selected + 1);
        UNLOCK();
      }
      break;
  }
  oled_menu_set(menu, group, selected);
}
