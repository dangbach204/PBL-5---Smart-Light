#include "insights.h"
#include <stdio.h>
#include <string.h>
#include "driver/i2c_master.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "state.h"
#include "font.h"
#include "oled.h"

#define OLED_SDA OLED_SDA_PIN
#define OLED_SCL OLED_SCL_PIN
#define OLED_ADDR 0x3C
#define OLED_WIDTH 128
#define OLED_HEIGHT 64

static const char *TAG = "oled";
static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t device;
static uint8_t pixels[OLED_WIDTH * OLED_HEIGHT / 8];
static bool ready;
static bool oled_warned;
static unsigned long missing_since;
static OledMenu menu;
static OledModeGroup group;
static int choice;
static bool menu_dirty = true;
static unsigned long last_probe;
static bool pairing_active;
static char pairing_name[32];
static char pairing_pin[16];

typedef struct {
  bool power;
  int brightness;
  int sprite;
  int fx;
  int sound;
  int extra;
  bool image;
} OledState;

static OledState displayed;
static bool have_displayed;

static esp_err_t command(uint8_t c) {
  uint8_t data[] = {0x00, c};
  return i2c_master_transmit(device, data, sizeof(data), 100);
}

static void pixel(int x, int y) {
  if (x >= 0 && x < OLED_WIDTH && y >= 0 && y < OLED_HEIGHT)
    pixels[(y / 8) * OLED_WIDTH + x] |= 1U << (y % 8);
}

static void label(int x, int y, const char *s) {
  for (; *s && x <= OLED_WIDTH - 6; s++, x += 6) {
    char c = *s;
    if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    if (c < ' ' || c > 'Z') c = ' ';
    for (int col = 0; col < 5; col++) {
      uint8_t bits = FONT[c - ' '][col];
      for (int row = 0; row < 7; row++)
        if (bits & (1U << row)) pixel(x + col, y + row);
    }
  }
}

static const char *const sprite_names[] = {
  "DOG", "CAR", "TRAIN", "REINDEER", "SANTA", "TREE",
  "SNOWMAN", "PENGUIN", "PEACH BLOSSOM", "APRICOT FLOWER",
  "LANTERN", "CHUNG CAKE"
};
static const char *const fx_names[] = {
  "RAINBOW", "BLINK", "BREATHE", "METEOR", "CHRISTMAS",
  "FIRE", "SNOW", "WAVE", "FIREWORKS"
};
static const char *const sound_names[] = {"MUSIC BARS", "MUSIC RAINBOW"};

static void row(int visible_index, int item_index, const char *s) {
  int y = 17 + visible_index * 13;
  if (choice == item_index) label(2, y, ">");
  label(12, y, s);
}

static int list_start(int count) {
  int start = choice > 1 ? choice - 1 : 0;
  return start > count - 3 ? count - 3 : start;
}

static esp_err_t draw(const OledState *state) {
  char line[32];
  memset(pixels, 0, sizeof(pixels));
  if (pairing_active) {
    label(2, 2, "BLE PAIRING");
    label(2, 16, "DEVICE NAME");
    label(2, 26, pairing_name);
    label(2, 40, "PIN / POP");
    label(2, 50, pairing_pin);
  } else if (menu == OLED_MENU_MAIN) {
    snprintf(line, sizeof(line), "SMART LIGHT V%.8s", esp_app_get_description()->version);
    label(2, 2, line);
    snprintf(line, sizeof(line), "ON/OFF LED: %s", state->power ? "ON" : "OFF");
    row(0, 0, line);
    if (state->sound) snprintf(line, sizeof(line), "MODE: SOUND %d", state->sound);
    else if (state->extra == 3) snprintf(line, sizeof(line), "MODE: FX %d", state->fx + 1);
    else if (state->extra || state->image) snprintf(line, sizeof(line), "MODE: OTHER");
    else snprintf(line, sizeof(line), "MODE: SPRITE %d", state->sprite + 1);
    row(1, 1, line);
    snprintf(line, sizeof(line), "BRIGHTNESS: %d", state->brightness);
    row(2, 2, line);
  } else if (menu == OLED_MENU_BRIGHTNESS) {
    snprintf(line, sizeof(line), "BRIGHTNESS: %d/120", state->brightness);
    label(2, 2, line);
    row(0, 0, "UP +5");
    row(1, 1, "DOWN -5");
    row(2, 2, "BACK");
  } else if (menu == OLED_MENU_MODE_GROUPS) {
    label(2, 2, "MODE");
    static const char *const groups[] = {"SPRITE", "FX", "SOUND", "BACK"};
    int start = list_start(4);
    for (int i = 0; i < 3; i++) row(i, start + i, groups[start + i]);
  } else {
    const char *const *names;
    int count;
    if (group == OLED_GROUP_SPRITE) {
      names = sprite_names;
      count = sizeof(sprite_names) / sizeof(sprite_names[0]);
      label(2, 2, "MODE / SPRITE");
    } else if (group == OLED_GROUP_FX) {
      names = fx_names;
      count = sizeof(fx_names) / sizeof(fx_names[0]);
      label(2, 2, "MODE / FX");
    } else {
      names = sound_names;
      count = sizeof(sound_names) / sizeof(sound_names[0]);
      label(2, 2, "MODE / SOUND");
    }
    int start = list_start(count + 1);
    for (int i = 0; i < 3; i++) {
      int item = start + i;
      if (item == count) {
        row(i, item, "BACK");
      } else {
        bool active = (group == OLED_GROUP_SPRITE && !state->extra &&
                       !state->sound && !state->image && state->sprite == item) ||
                      (group == OLED_GROUP_FX && state->extra == 3 && state->fx == item) ||
                      (group == OLED_GROUP_SOUND && state->sound == item + 1);
        snprintf(line, sizeof(line), "%02d %s%s", item + 1, names[item], active ? " *" : "");
        row(i, item, line);
      }
    }
  }
  if (!pairing_active) label(2, 57, "NEXT       SELECT");

  for (int page = 0; page < 8; page++) {
    if (command(0xB0 + page) != ESP_OK || command(0x00) != ESP_OK ||
        command(0x10) != ESP_OK) return ESP_FAIL;
    uint8_t data[OLED_WIDTH + 1];
    data[0] = 0x40;
    memcpy(data + 1, pixels + page * OLED_WIDTH, OLED_WIDTH);
    if (i2c_master_transmit(device, data, sizeof(data), 100) != ESP_OK) return ESP_FAIL;
  }
  return ESP_OK;
}

static bool init_panel(void) {
  // SSD1306 page addressing, 128x64, normal orientation.
  static const uint8_t setup[] = {
    0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
    0x8D, 0x14, 0x20, 0x02, 0xA1, 0xC8, 0xDA, 0x12,
    0x81, 0x7F, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0xAF
  };
  for (size_t i = 0; i < sizeof(setup); i++)
    if (command(setup[i]) != ESP_OK) return false;
  return true;
}

void oled_start(void) {
  i2c_master_bus_config_t cfg = {
    .i2c_port = I2C_NUM_0,
    .sda_io_num = OLED_SDA,
    .scl_io_num = OLED_SCL,
    .clk_source = I2C_CLK_SRC_DEFAULT,
    .glitch_ignore_cnt = 7,
    .flags.enable_internal_pullup = true,
  };
  INSIGHTS_CHECK(i2c_new_master_bus(&cfg, &bus));
  i2c_device_config_t dev_cfg = {
    .dev_addr_length = I2C_ADDR_BIT_LEN_7,
    .device_address = OLED_ADDR,
    .scl_speed_hz = 100000,
  };
  INSIGHTS_CHECK(i2c_master_bus_add_device(bus, &dev_cfg, &device));
  ESP_LOGI(TAG, "SSD1306 128x64: SDA=GPIO%d SCL=GPIO%d address=0x%02X",
           OLED_SDA, OLED_SCL, OLED_ADDR);
}

void oled_menu_set(OledMenu new_menu, OledModeGroup new_group, int selected) {
  menu = new_menu;
  group = new_group;
  choice = selected;
  menu_dirty = true;
}

void oled_provisioning_set(bool active, const char *device_name, const char *pin) {
  pairing_active = active;
  if (active) {
    snprintf(pairing_name, sizeof(pairing_name), "%s", device_name ? device_name : "");
    snprintf(pairing_pin, sizeof(pairing_pin), "%s", pin ? pin : "");
  }
  menu_dirty = true;
}

void oled_poll(void) {
  unsigned long now = millis();
  if (!ready) {
    if (!missing_since) missing_since = now;
    if (!oled_warned && now - missing_since >= 30000) {
      oled_warned = true;
      insights_error("hardware", "OLED unavailable for 30 seconds");
      ESP_LOGW(TAG, "OLED unavailable for 30 seconds");
    }
    if (last_probe && now - last_probe < 2000) return;
    last_probe = now;
    if (i2c_master_probe(bus, OLED_ADDR, 100) != ESP_OK || !init_panel()) return;
    ready = true;
    missing_since = 0;
    if (oled_warned) {
      oled_warned = false;
    }
    menu_dirty = true;
    ESP_LOGI(TAG, "OLED connected");
  }

  OledState current;
  LOCK();
  current = (OledState){
    .power = power, .brightness = brightness, .sprite = spriteId,
    .fx = fxId, .sound = soundMode, .extra = extra, .image = showImg,
  };
  UNLOCK();
  if (!menu_dirty && have_displayed &&
      current.power == displayed.power &&
      current.brightness == displayed.brightness &&
      current.sprite == displayed.sprite &&
      current.fx == displayed.fx &&
      current.sound == displayed.sound &&
      current.extra == displayed.extra &&
      current.image == displayed.image) return;
  if (draw(&current) != ESP_OK) {
    ready = false;
    missing_since = now;
    last_probe = now;
    if (!oled_warned) {
      oled_warned = true;
      insights_error("hardware", "OLED disconnected; retrying");
      ESP_LOGW(TAG, "OLED disconnected; retrying");
    }
    return;
  }
  displayed = current;
  have_displayed = true;
  menu_dirty = false;
}
