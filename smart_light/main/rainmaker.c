#include <string.h>
#include <stdlib.h>
#include <stdatomic.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_rmaker_core.h"
#include "esp_rmaker_common_events.h"
#include "esp_rmaker_standard_types.h"
#include "esp_rmaker_standard_params.h"
#include "esp_rmaker_standard_devices.h"
#include "esp_rmaker_scenes.h"
#include "esp_rmaker_ota.h"
#include "nvs.h"
#include "app_network.h"
#include "state.h"
#include "control.h"
#include "net.h"
#include "rainmaker.h"
#include "insights.h"

static const char *TAG = "rainmaker";

// ===== Ten thiet bi va tham so (ten tham so dung ASCII; gia tri trong danh sach chon dung tieng Viet) =====
#define DEV_MAIN   "SmartLight"
#define DEV_TEXT   "SmartLight Text"
#define DEV_SETUP  "SmartLight Setup"

#define P_POWER    ESP_RMAKER_DEF_POWER_NAME        // "Power"
#define P_BRIGHT   ESP_RMAKER_DEF_BRIGHTNESS_NAME   // "Brightness" (1..100 %)
#define P_SPEED    ESP_RMAKER_DEF_SPEED_NAME        // "Speed" (1..20)
#define P_DIR      "Direction"
#define P_MODE     "Mode"
#define P_CHAR     "Character"
#define P_FX       "Effect"
#define P_FXCOL    "Effect Color"
#define P_SENS     "Sensitivity"

#define P_TEXT     "Text"
#define P_TCOL     "Text Color"
#define P_RAINBOW  "Rainbow"
#define P_SIZE     "Size"

#define P_POS      "Clock Position"
#define P_GROUND   "Ground"
#define P_MIRROR   "Mirror"
#define P_FLIP     "Flip"
#define P_TEST     "Test Pattern"
#define P_GAP      "Bar Gap"
#define P_PMOVE    "Move Paint"
#define P_IMOVE    "Move Image"

static const char *MODES[] = { "Nhân vật", "Hiệu ứng", "Nhạc: cột nhạc", "Nhạc: cầu vồng",
                               "Chữ chạy", "Đồng hồ", "Bảng màu", "Ảnh" };
static const char *SPRITES[] = { "Con chó", "Ô tô", "Tàu hỏa", "Tuần lộc kéo xe", "Ông già Noel", "Cây thông",
                                 "Người tuyết", "Chim cánh cụt", "Hoa đào", "Hoa mai", "Đèn lồng", "Bánh chưng" };
static const char *FXS[] = { "Cầu vồng", "Nhấp nháy", "Thở", "Sao băng", "Giáng sinh", "Lửa",
                             "Tuyết rơi", "Sóng", "Pháo hoa" };
static const char *DIRS[] = { "Trái", "Phải" };
static const char *SIZES[] = { "Tự động", "Nhỏ", "Thường", "Lớn" };
static const int SIZE_VAL[] = { 0, 3, 1, 2 };   // vi tri trong SIZES -> txtSize

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

// ID co dinh de giu scene da co khi cap nhat firmware. Ten toi da 32 byte UTF-8.
static const char *SPRITE_SCENES[] = {
  "Đèn con chó", "Đèn ô tô", "Đèn tàu hỏa", "Đèn tuần lộc", "Đèn ông già Noel", "Đèn cây thông",
  "Đèn người tuyết", "Đèn chim cánh cụt", "Đèn hoa đào", "Đèn hoa mai", "Đèn lồng", "Đèn bánh chưng"
};
static const char *FX_SCENES[] = {
  "Đèn cầu vồng", "Đèn nhấp nháy", "Đèn thở", "Đèn sao băng", "Đèn Giáng sinh",
  "Đèn lửa", "Đèn tuyết rơi", "Đèn sóng", "Đèn pháo hoa"
};
static const char *MODE_SCENES[] = {
  "Đèn cột nhạc", "Đèn nhạc cầu vồng", "Đèn chữ chạy", "Đèn đồng hồ", "Đèn bảng màu", "Đèn hiển thị ảnh"
};
#define DEFAULT_SCENE_COUNT (COUNT(SPRITE_SCENES) + COUNT(FX_SCENES) + COUNT(MODE_SCENES))

// SDK 1.x chi mo API enable; dung duong xu ly set-params cua chinh SDK de them scene.
extern esp_err_t esp_rmaker_handle_set_params(char *data, size_t data_len, esp_rmaker_req_src_t src);

static bool scene_id_exists(const char *scenes_json, int index) {
  char key[24];
  snprintf(key, sizeof(key), "\"id\":\"SLD%02d\"", index + 1);
  return scenes_json && strstr(scenes_json, key) != NULL;
}

static esp_err_t remove_scene(int index) {
  char request[96];
  int len = snprintf(request, sizeof(request),
    "{\"Scenes\":{\"Scenes\":[{\"id\":\"SLD%02d\",\"operation\":\"remove\"}]}}", index + 1);
  if (len < 0 || len >= sizeof(request)) return ESP_ERR_INVALID_SIZE;
  return esp_rmaker_handle_set_params(request, (size_t)len, ESP_RMAKER_REQ_SRC_FIRMWARE);
}

static void seed_all_scenes(const esp_rmaker_node_t *node) {
  nvs_handle_t nvs;
  esp_err_t err = nvs_open("sl_scenes", NVS_READWRITE, &nvs);
  if (err != ESP_OK) { ESP_LOGE(TAG, "Khong mo duoc NVS cho scene: %s", esp_err_to_name(err)); return; }

  uint8_t seeded = 0;
  if (nvs_get_u8(nvs, "scene_seed_v1", &seeded) == ESP_OK && seeded) { nvs_close(nvs); return; }

  esp_rmaker_device_t *service = esp_rmaker_node_get_device_by_name(node, "Scenes");
  esp_rmaker_param_t *param = service ? esp_rmaker_device_get_param_by_name(service, "Scenes") : NULL;
  esp_rmaker_param_val_t *val = param ? esp_rmaker_param_get_val(param) : NULL;
  if (!val || !val->val.s) { ESP_LOGE(TAG, "Khong tim thay tham so Scenes"); nvs_close(nvs); return; }

  // Tao lai cac scene mac dinh sau khi MQTT da san sang de cloud nhan tung thay doi.
  // Giu nguyen scene nhap nhay SLD14 da duoc Gemini nhan va cac scene nguoi dung tu tao.
  int removed = 0;
  for (int i = 0; i < DEFAULT_SCENE_COUNT; i++) {
    if (i == 13) continue;
    val = esp_rmaker_param_get_val(param);
    if (!scene_id_exists(val ? val->val.s : NULL, i)) continue;
    err = remove_scene(i);
    if (err == ESP_OK) removed++;
    else ESP_LOGE(TAG, "Khong xoa duoc scene %d: %s", i + 1, esp_err_to_name(err));
    vTaskDelay(pdMS_TO_TICKS(250));
  }

  int added = 0;
  for (int i = 0; i < DEFAULT_SCENE_COUNT; i++) {
    val = esp_rmaker_param_get_val(param);
    if (scene_id_exists(val ? val->val.s : NULL, i)) continue;
    const char *name, *field, *choice;
    if (i < COUNT(SPRITE_SCENES)) {
      name = SPRITE_SCENES[i]; field = P_CHAR; choice = SPRITES[i];
    } else if (i < COUNT(SPRITE_SCENES) + COUNT(FX_SCENES)) {
      int j = i - COUNT(SPRITE_SCENES);
      name = FX_SCENES[j]; field = P_FX; choice = FXS[j];
    } else {
      int j = i - COUNT(SPRITE_SCENES) - COUNT(FX_SCENES);
      name = MODE_SCENES[j]; field = P_MODE; choice = MODES[j + 2];
    }
    char request[320];
    int len = snprintf(request, sizeof(request),
      "{\"Scenes\":{\"Scenes\":[{\"id\":\"SLD%02d\",\"name\":\"%s\",\"operation\":\"add\","
      "\"action\":{\"%s\":{\"%s\":true,\"%s\":\"%s\"}}}]}}",
      i + 1, name, DEV_MAIN, P_POWER, field, choice);
    if (len < 0 || len >= sizeof(request)) { ESP_LOGE(TAG, "Scene %d vuot bo dem", i + 1); continue; }
    err = esp_rmaker_handle_set_params(request, (size_t)len, ESP_RMAKER_REQ_SRC_FIRMWARE);
    if (err == ESP_OK) added++;
    else ESP_LOGE(TAG, "Khong them duoc scene %d: %s", i + 1, esp_err_to_name(err));
    vTaskDelay(pdMS_TO_TICKS(250));
  }

  val = esp_rmaker_param_get_val(param);
  bool complete = val && val->val.s;
  for (int i = 0; complete && i < DEFAULT_SCENE_COUNT; i++) complete = scene_id_exists(val->val.s, i);
  if (complete) {
    err = nvs_set_u8(nvs, "scene_seed_v1", 1);
    if (err == ESP_OK) err = nvs_commit(nvs);
    if (err == ESP_OK) ESP_LOGI(TAG, "Da dong bo %d scene; xoa %d, them %d khi MQTT san sang", DEFAULT_SCENE_COUNT, removed, added);
    else ESP_LOGE(TAG, "Khong luu duoc trang thai scene: %s", esp_err_to_name(err));
  } else ESP_LOGE(TAG, "Chua tao du scene; se thu lai lan khoi dong sau");
  nvs_close(nvs);
}

static void seed_scenes_task(void *arg) {
  seed_all_scenes((const esp_rmaker_node_t *)arg);
  vTaskDelete(NULL);
}

static _Atomic bool s_mqtt_connected;
static _Atomic unsigned long s_mqtt_connected_at;
static bool s_insights_attempted;
static bool s_insights_started;
static unsigned long s_insights_started_at;
static bool s_scene_seed_started;
static bool s_scenes_enabled;
static unsigned long s_scene_seed_retry_at;
static esp_rmaker_node_t *s_node;

static void mqtt_rmaker_event(void *arg, esp_event_base_t base, int32_t event_id, void *data) {
  (void)arg;
  (void)data;
  if (base != RMAKER_COMMON_EVENT) return;
  if (event_id != RMAKER_MQTT_EVENT_CONNECTED &&
      event_id != RMAKER_MQTT_EVENT_DISCONNECTED &&
      event_id != RMAKER_MQTT_EVENT_ERROR) return;
  s_mqtt_connected = (event_id == RMAKER_MQTT_EVENT_CONNECTED);
  if (s_mqtt_connected) s_mqtt_connected_at = millis();
  ESP_LOGI(TAG, "MQTT event %ld: heap free=%u, largest=%u, minimum=%u",
           (long)event_id,
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
           (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT),
           (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));
}

static esp_rmaker_device_t *dev_main, *dev_text, *dev_setup;
static TaskHandle_t sync_task_h;

// ===== Quy doi gia tri =====
static int bright_to_pct(int b)  { return constrain((b * 100 + 60) / 120, 1, 100); }
static int pct_to_bright(int p)  { return constrain((p * 120 + 50) / 100, 1, 120); }
static int size_to_idx(int s)    { for (int i = 0; i < COUNT(SIZE_VAL); i++) if (SIZE_VAL[i] == s) return i; return 0; }
static int index_of(const char *const *list, int n, const char *s) {
  for (int i = 0; i < n; i++) if (strcmp(list[i], s) == 0) return i;
  return -1;
}

// ===== Anh chup trang thai den =====
typedef struct {
  int power, bright, speed, dir, mode, sprite, fx, fxhue, sens;
  int txthue, rainbow, size, pos;
  int ground, mirror, flip, test, gap, pmove, imove;
  char txt[TXT_MAX + 1];
} snap_t;

static snap_t cache;    // gia tri da bao len RainMaker gan nhat

static void take_snap(snap_t *s) {
  LOCK();
  s->power   = power;
  s->bright  = bright_to_pct(brightness);
  s->speed   = ctl_get_speed();
  s->dir     = dir < 0 ? 0 : 1;
  s->mode    = ctl_mode();
  s->sprite  = spriteId;
  s->fx      = fxId;
  s->fxhue   = ctl_rgb_to_hue(fxColor);
  s->sens    = sens;
  s->txthue  = ctl_rgb_to_hue(txtColor);
  s->rainbow = txtRainbow;
  s->size    = size_to_idx(txtSize);
  s->pos     = clockPos;
  s->ground  = ground;
  s->mirror  = mirrorX;
  s->flip    = flipY;
  s->test    = testMode;
  s->gap     = barGap;
  s->pmove   = paintMove;
  s->imove   = imgMove;
  strlcpy(s->txt, txt, sizeof(s->txt));
  UNLOCK();
}

// ===== Tao tham so =====
static esp_rmaker_param_t *mk_int(const char *name, const char *type, int v, int lo, int hi, const char *ui) {
  esp_rmaker_param_t *p = esp_rmaker_param_create(name, type, esp_rmaker_int(v), PROP_FLAG_READ | PROP_FLAG_WRITE);
  esp_rmaker_param_add_ui_type(p, ui);
  esp_rmaker_param_add_bounds(p, esp_rmaker_int(lo), esp_rmaker_int(hi), esp_rmaker_int(1));
  return p;
}
static esp_rmaker_param_t *mk_bool(const char *name, bool v) {
  esp_rmaker_param_t *p = esp_rmaker_param_create(name, ESP_RMAKER_PARAM_TOGGLE, esp_rmaker_bool(v), PROP_FLAG_READ | PROP_FLAG_WRITE);
  esp_rmaker_param_add_ui_type(p, ESP_RMAKER_UI_TOGGLE);
  return p;
}
static esp_rmaker_param_t *mk_list(const char *name, const char *type, const char *cur, const char *list[], int n) {
  esp_rmaker_param_t *p = esp_rmaker_param_create(name, type, esp_rmaker_str(cur), PROP_FLAG_READ | PROP_FLAG_WRITE);
  esp_rmaker_param_add_ui_type(p, ESP_RMAKER_UI_DROPDOWN);
  esp_rmaker_param_add_valid_str_list(p, list, (uint8_t)n);
  return p;
}
static esp_rmaker_param_t *mk_text(const char *name, const char *cur) {
  esp_rmaker_param_t *p = esp_rmaker_param_create(name, NULL, esp_rmaker_str(cur), PROP_FLAG_READ | PROP_FLAG_WRITE);
  esp_rmaker_param_add_ui_type(p, ESP_RMAKER_UI_TEXT);
  return p;
}
static void add(esp_rmaker_device_t *d, esp_rmaker_param_t *p) {
  if (p) esp_rmaker_device_add_param(d, p);
}

// ===== Nhan lenh tu app =====
static void apply(const char *n, esp_rmaker_param_val_t v) {
  int i;
  if      (!strcmp(n, P_POWER))   ctl_power(v.val.b);
  else if (!strcmp(n, P_BRIGHT))  ctl_brightness(pct_to_bright(v.val.i));
  else if (!strcmp(n, P_SPEED))   ctl_speed(v.val.i);
  else if (!strcmp(n, P_DIR))     { i = index_of(DIRS, COUNT(DIRS), v.val.s); if (i >= 0) ctl_dir(i == 0 ? -1 : 1); }
  else if (!strcmp(n, P_MODE)) {
    i = index_of(MODES, COUNT(MODES), v.val.s);
    switch (i) {
      case 0: ctl_sprite(spriteId); break;
      case 1: ctl_fx(fxId); break;
      case 2: ctl_sound(1); break;
      case 3: ctl_sound(2); break;
      case 4: ctl_extra(4); break;
      case 5: ctl_extra(2); break;
      case 6: ctl_extra(1); break;
      case 7: ctl_showimg(true); break;
      default: break;
    }
  }
  else if (!strcmp(n, P_CHAR))    { i = index_of(SPRITES, COUNT(SPRITES), v.val.s); if (i >= 0) ctl_sprite(i); }
  else if (!strcmp(n, P_FX))      { i = index_of(FXS, COUNT(FXS), v.val.s); if (i >= 0) ctl_fx(i); }
  else if (!strcmp(n, P_FXCOL))   ctl_fx_color(ctl_hue_to_rgb(v.val.i));
  else if (!strcmp(n, P_SENS))    ctl_sens(v.val.i);
  else if (!strcmp(n, P_TEXT))    ctl_text(v.val.s);
  else if (!strcmp(n, P_TCOL))    ctl_text_color(ctl_hue_to_rgb(v.val.i));
  else if (!strcmp(n, P_RAINBOW)) ctl_text_rainbow(v.val.b);
  else if (!strcmp(n, P_SIZE))    { i = index_of(SIZES, COUNT(SIZES), v.val.s); if (i >= 0) ctl_text_size(SIZE_VAL[i]); }
  else if (!strcmp(n, P_POS))     ctl_clock_pos(v.val.i);
  else if (!strcmp(n, P_GROUND))  ctl_ground(v.val.b);
  else if (!strcmp(n, P_MIRROR))  ctl_mirror(v.val.b);
  else if (!strcmp(n, P_FLIP))    ctl_flip(v.val.b);
  else if (!strcmp(n, P_TEST))    ctl_test(v.val.b);
  else if (!strcmp(n, P_GAP))     ctl_gap(v.val.b);
  else if (!strcmp(n, P_PMOVE))   ctl_paint_move(v.val.b);
  else if (!strcmp(n, P_IMOVE))   ctl_img_move(v.val.b);
  else ESP_LOGW(TAG, "Tham so la: %s", n);
}

static esp_err_t write_cb(const esp_rmaker_device_t *device, const esp_rmaker_param_write_req_t req[],
                          uint8_t count, void *priv, esp_rmaker_write_ctx_t *ctx) {
  LOCK();
  for (int k = 0; k < count; k++) apply(esp_rmaker_param_get_name(req[k].param), req[k].val);
  UNLOCK();
  for (int k = 0; k < count; k++) esp_rmaker_param_update(req[k].param, req[k].val);
  rm_notify_changed();      // bao lai cac tham so bi anh huong theo (vi du chon nhan vat thi Mode doi)
  return ESP_OK;
}

// ===== Dong bo trang thai den -> app (khi doi bang web, hoac tham so bi anh huong cheo) =====
static bool changed;

static void up_int(esp_rmaker_device_t *d, const char *name, int *old, int now) {
  if (*old == now) return;
  esp_rmaker_param_t *p = esp_rmaker_device_get_param_by_name(d, name);
  if (p && esp_rmaker_param_update(p, esp_rmaker_int(now)) == ESP_OK) { *old = now; changed = true; }
}
static void up_bool(esp_rmaker_device_t *d, const char *name, int *old, int now) {
  if (*old == now) return;
  esp_rmaker_param_t *p = esp_rmaker_device_get_param_by_name(d, name);
  if (p && esp_rmaker_param_update(p, esp_rmaker_bool(now != 0)) == ESP_OK) { *old = now; changed = true; }
}
static void up_str(esp_rmaker_device_t *d, const char *name, const char *cur, const char *now) {
  esp_rmaker_param_t *p = esp_rmaker_device_get_param_by_name(d, name);
  if (p && esp_rmaker_param_update(p, esp_rmaker_str(now)) == ESP_OK) { (void)cur; changed = true; }
}

static void sync_state(void) {
  snap_t s;
  take_snap(&s);
  changed = false;
  up_bool(dev_main, P_POWER, &cache.power, s.power);
  up_int(dev_main, P_BRIGHT, &cache.bright, s.bright);
  up_int(dev_main, P_SPEED, &cache.speed, s.speed);
  if (cache.dir != s.dir)       { up_str(dev_main, P_DIR, NULL, DIRS[s.dir]); cache.dir = s.dir; }
  if (cache.mode != s.mode)     { up_str(dev_main, P_MODE, NULL, MODES[s.mode]); cache.mode = s.mode; }
  if (cache.sprite != s.sprite) { up_str(dev_main, P_CHAR, NULL, SPRITES[s.sprite]); cache.sprite = s.sprite; }
  if (cache.fx != s.fx)         { up_str(dev_main, P_FX, NULL, FXS[s.fx]); cache.fx = s.fx; }
  up_int(dev_main, P_FXCOL, &cache.fxhue, s.fxhue);
  up_int(dev_main, P_SENS, &cache.sens, s.sens);

  if (strcmp(cache.txt, s.txt) != 0) { up_str(dev_text, P_TEXT, NULL, s.txt); strcpy(cache.txt, s.txt); }
  up_int(dev_text, P_TCOL, &cache.txthue, s.txthue);
  up_bool(dev_text, P_RAINBOW, &cache.rainbow, s.rainbow);
  if (cache.size != s.size)     { up_str(dev_text, P_SIZE, NULL, SIZES[s.size]); cache.size = s.size; }

  up_int(dev_setup, P_POS, &cache.pos, s.pos);
  up_bool(dev_setup, P_GROUND, &cache.ground, s.ground);
  up_bool(dev_setup, P_MIRROR, &cache.mirror, s.mirror);
  up_bool(dev_setup, P_FLIP, &cache.flip, s.flip);
  up_bool(dev_setup, P_TEST, &cache.test, s.test);
  up_bool(dev_setup, P_GAP, &cache.gap, s.gap);
  up_bool(dev_setup, P_PMOVE, &cache.pmove, s.pmove);
  up_bool(dev_setup, P_IMOVE, &cache.imove, s.imove);

  if (changed) esp_rmaker_report_updated_params();   // gom tat ca vao 1 ban tin
}

static void sync_task(void *arg) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    vTaskDelay(pdMS_TO_TICKS(1500));   // gom nhieu thay doi lien tiep (keo thanh truot tren web)
    ulTaskNotifyTake(pdTRUE, 0);
    sync_state();
  }
}

void rm_notify_changed(void) {
  if (sync_task_h) xTaskNotifyGive(sync_task_h);
}

void rm_poll(void) {
  if (!s_node || !s_mqtt_connected) return;
  unsigned long now = millis();

  if (!s_insights_attempted && now - s_mqtt_connected_at >= 5000) {
    s_insights_attempted = true;
    LOCK();
    bool insight_power = power;
    uint8_t insight_brightness = (uint8_t)brightness;
    uint8_t insight_mode = (uint8_t)ctl_mode();
    uint8_t insight_effect = (uint8_t)fxId;
    uint8_t insight_sprite = (uint8_t)spriteId;
    UNLOCK();
    s_insights_started = insights_start(insight_power, insight_brightness, insight_mode,
                                        insight_effect, insight_sprite);
    if (s_insights_started) s_insights_started_at = millis();
  }

  if (!s_mqtt_connected) return;
  now = millis();
  if (now - s_mqtt_connected_at < 10000 ||
      (s_insights_started && now - s_insights_started_at < 5000)) return;
  if (s_scenes_enabled && !s_scene_seed_started &&
      (!s_scene_seed_retry_at || now - s_scene_seed_retry_at >= 5000)) {
    if (xTaskCreate(seed_scenes_task, "scene_seed", 6144, s_node, 4, NULL) == pdPASS) {
      s_scene_seed_started = true;
    } else {
      s_scene_seed_retry_at = now;
      ESP_LOGE(TAG, "Khong tao duoc task dong bo scene");
    }
  }
}

// ===== Khoi tao =====
void rm_start(void) {
  app_network_init();     // WiFi + provisioning (phai goi truoc esp_rmaker_node_init)
  net_init();

  esp_rmaker_config_t cfg = {
    .enable_time_sync = true,   // lay gio qua SNTP cho dong ho
    .local_only = !app_network_provides_network(),
  };
  esp_rmaker_node_t *node = esp_rmaker_node_init(&cfg, "SmartLight", "Lightbulb");
  if (!node) {
    ESP_LOGE(TAG, "Khong tao duoc node RainMaker");
    return;
  }

  take_snap(&cache);   // gia tri ban dau = trang thai that cua den

  // --- Thiet bi chinh ---
  dev_main = esp_rmaker_lightbulb_device_create(DEV_MAIN, NULL, cache.power);
  esp_rmaker_device_add_bulk_cb(dev_main, write_cb, NULL);
  {
    esp_rmaker_param_t *p;
    p = esp_rmaker_param_create(P_BRIGHT, ESP_RMAKER_PARAM_BRIGHTNESS, esp_rmaker_int(cache.bright), PROP_FLAG_READ | PROP_FLAG_WRITE);
    esp_rmaker_param_add_ui_type(p, ESP_RMAKER_UI_SLIDER);
    esp_rmaker_param_add_bounds(p, esp_rmaker_int(1), esp_rmaker_int(100), esp_rmaker_int(1));
    add(dev_main, p);
    add(dev_main, mk_int(P_SPEED, ESP_RMAKER_PARAM_SPEED, cache.speed, 1, 20, ESP_RMAKER_UI_SLIDER));
    add(dev_main, mk_list(P_DIR, NULL, DIRS[cache.dir], DIRS, COUNT(DIRS)));
    add(dev_main, mk_list(P_MODE, ESP_RMAKER_PARAM_MODE, MODES[cache.mode], MODES, COUNT(MODES)));
    add(dev_main, mk_list(P_CHAR, NULL, SPRITES[cache.sprite], SPRITES, COUNT(SPRITES)));
    add(dev_main, mk_list(P_FX, NULL, FXS[cache.fx], FXS, COUNT(FXS)));
    add(dev_main, mk_int(P_FXCOL, NULL, cache.fxhue, 0, 359, ESP_RMAKER_UI_HUE_SLIDER));
    add(dev_main, mk_int(P_SENS, ESP_RMAKER_PARAM_RANGE, cache.sens, 1, 10, ESP_RMAKER_UI_SLIDER));
  }
  esp_rmaker_node_add_device(node, dev_main);

  // --- Chu chay ---
  dev_text = esp_rmaker_device_create(DEV_TEXT, ESP_RMAKER_DEVICE_OTHER, NULL);
  esp_rmaker_device_add_bulk_cb(dev_text, write_cb, NULL);
  add(dev_text, mk_text(P_TEXT, cache.txt));
  add(dev_text, mk_int(P_TCOL, NULL, cache.txthue, 0, 359, ESP_RMAKER_UI_HUE_SLIDER));
  add(dev_text, mk_bool(P_RAINBOW, cache.rainbow));
  add(dev_text, mk_list(P_SIZE, NULL, SIZES[cache.size], SIZES, COUNT(SIZES)));
  esp_rmaker_node_add_device(node, dev_text);

  // --- Cai dat ---
  dev_setup = esp_rmaker_device_create(DEV_SETUP, ESP_RMAKER_DEVICE_OTHER, NULL);
  esp_rmaker_device_add_bulk_cb(dev_setup, write_cb, NULL);
  add(dev_setup, mk_int(P_POS, ESP_RMAKER_PARAM_RANGE, cache.pos, 0, 31, ESP_RMAKER_UI_SLIDER));
  add(dev_setup, mk_bool(P_GROUND, cache.ground));
  add(dev_setup, mk_bool(P_MIRROR, cache.mirror));
  add(dev_setup, mk_bool(P_FLIP, cache.flip));
  add(dev_setup, mk_bool(P_TEST, cache.test));
  add(dev_setup, mk_bool(P_GAP, cache.gap));
  add(dev_setup, mk_bool(P_PMOVE, cache.pmove));
  add(dev_setup, mk_bool(P_IMOVE, cache.imove));
  esp_rmaker_node_add_device(node, dev_setup);

  esp_err_t scenes_err = esp_rmaker_scenes_enable();
  if (scenes_err != ESP_OK) ESP_LOGE(TAG, "Khong bat duoc RainMaker Scenes: %s", esp_err_to_name(scenes_err));
  else s_scenes_enabled = true;
  s_node = node;
  ESP_ERROR_CHECK(esp_event_handler_register(RMAKER_COMMON_EVENT, ESP_EVENT_ANY_ID,
                                             mqtt_rmaker_event, NULL));

  esp_err_t ota_err = esp_rmaker_ota_enable_default();    // cap nhat firmware tu xa (OTA)
  if (ota_err != ESP_OK) ESP_LOGE(TAG, "Khong bat duoc OTA: %s", esp_err_to_name(ota_err));

  esp_rmaker_system_serv_config_t sys = {
    .flags = SYSTEM_SERV_FLAGS_ALL,   // khoi dong lai, xoa WiFi, khoi phuc goc tu app
    .reboot_seconds = 2,
    .reset_seconds = 2,
    .reset_reboot_seconds = 2,
  };
  esp_rmaker_system_service_enable(&sys);

  esp_rmaker_start();

  app_network_set_custom_mfg_data(MFG_DATA_DEVICE_TYPE_LIGHT, MFG_DATA_DEVICE_SUBTYPE_LIGHT);
  app_network_set_custom_pop(net_prepare_pin());     // PoP co dinh, dung nhap trong app RainMaker
  esp_err_t err = app_network_start(POP_TYPE_CUSTOM); // chua cau hinh: phat BLE de app RainMaker ket noi
  if (err != ESP_OK) ESP_LOGE(TAG, "Khong khoi dong duoc mang: %s", esp_err_to_name(err));

  xTaskCreate(sync_task, "rm_sync", 4096, NULL, 4, &sync_task_h);
}
