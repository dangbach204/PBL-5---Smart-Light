#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/time.h>
#include "esp_err.h"
#include "esp_http_server.h"
#include "state.h"
#include "control.h"
#include "storage.h"
#include "rainmaker.h"
#include "web.h"

extern const uint8_t index_html_start[] asm("_binary_index_html_start");
extern const uint8_t index_html_end[]   asm("_binary_index_html_end");

static int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static void urldecode(char *s) {
  char *o = s;
  while (*s) {
    if (*s == '+') { *o++ = ' '; s++; }
    else if (*s == '%' && s[1] && s[2] && hexVal(s[1]) >= 0 && hexVal(s[2]) >= 0) {
      *o++ = (char)(hexVal(s[1]) * 16 + hexVal(s[2])); s += 3;
    }
    else *o++ = *s++;
  }
  *o = 0;
}

// query "a=1&b=2": co khoa nay khong?
static bool q_has(const char *q, const char *key) {
  char tmp[4];
  return httpd_query_key_value(q, key, tmp, sizeof(tmp)) != ESP_ERR_NOT_FOUND;
}

// lay gia tri so (0 neu khong co / sai)
static long q_int(const char *q, const char *key) {
  char tmp[16] = "";
  if (httpd_query_key_value(q, key, tmp, sizeof(tmp)) != ESP_OK) return 0;
  return strtol(tmp, NULL, 10);
}

// lay gia tri chuoi hex (mau) -> so
static uint32_t q_hex(const char *q, const char *key) {
  char tmp[16] = "";
  if (httpd_query_key_value(q, key, tmp, sizeof(tmp)) != ESP_OK) return 0;
  return strtoul(tmp, NULL, 16) & 0xFFFFFF;
}

// doc toan bo body POST (form urlencoded), tra ve chuoi malloc hoac NULL
static char *read_body(httpd_req_t *req, size_t max_len) {
  size_t len = req->content_len;
  if (len == 0 || len > max_len) return NULL;
  char *buf = malloc(len + 1);
  if (!buf) return NULL;
  size_t got = 0;
  int retry = 0;
  while (got < len) {
    int r = httpd_req_recv(req, buf + got, len - got);
    if (r == HTTPD_SOCK_ERR_TIMEOUT && ++retry < 5) continue;
    if (r <= 0) { free(buf); return NULL; }
    got += r;
  }
  buf[len] = 0;
  return buf;
}

// giai ma "d=<hex>" vao out (dung n byte)
static bool decode_hex_body(httpd_req_t *req, uint8_t *out, size_t n) {
  char *body = read_body(req, n * 2 + 64);
  if (!body) return false;
  bool ok = false;
  const char *p = strstr(body, "d=");
  if (p && (p == body || p[-1] == '&')) {
    p += 2;
    size_t l = strcspn(p, "&");
    if (l == n * 2) {
      ok = true;
      for (size_t i = 0; i < n; i++) {
        int hi = hexVal(p[i * 2]), lo = hexVal(p[i * 2 + 1]);
        if (hi < 0 || lo < 0) { ok = false; break; }
        out[i] = hi * 16 + lo;
      }
    }
  }
  free(body);
  return ok;
}

static esp_err_t send_text(httpd_req_t *req, const char *status, const char *msg) {
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, "text/plain");
  return httpd_resp_sendstr(req, msg);
}

static esp_err_t h_root(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html");
  return httpd_resp_send(req, (const char *)index_html_start, index_html_end - index_html_start);
}

static esp_err_t h_favicon(httpd_req_t *req) {
  httpd_resp_set_status(req, "204 No Content");
  return httpd_resp_send(req, NULL, 0);
}

static esp_err_t h_img(httpd_req_t *req) {
  static uint8_t tmp[sizeof(img)];
  if (!decode_hex_body(req, tmp, sizeof(tmp))) return send_text(req, "400 Bad Request", "Sai kich thuoc");
  LOCK();
  memcpy(img, tmp, sizeof(img));
  esp_err_t save_err = storage_save_img();   // luu lai khi mat dien
  hasImg = true;
  ctl_showimg(true);
  testMode = false;
  UNLOCK();
  rm_notify_changed();
  return save_err == ESP_OK ? send_text(req, "200 OK", "OK") :
                              send_text(req, "500 Internal Server Error", "Khong luu duoc anh");
}

static esp_err_t h_paint_post(httpd_req_t *req) {
  static uint8_t tmp[sizeof(paintBuf)];
  if (!decode_hex_body(req, tmp, sizeof(tmp))) return send_text(req, "400 Bad Request", "Sai kich thuoc");
  LOCK();
  memcpy(paintBuf, tmp, sizeof(paintBuf));
  esp_err_t save_err = storage_save_paint();
  ctl_extra(1);
  UNLOCK();
  rm_notify_changed();
  return save_err == ESP_OK ? send_text(req, "200 OK", "OK") :
                              send_text(req, "500 Internal Server Error", "Khong luu duoc bang mau");
}

static esp_err_t h_paint_get(httpd_req_t *req) {
  char *out = malloc(sizeof(paintBuf) * 2 + 1);
  if (!out) return send_text(req, "500 Internal Server Error", "Het bo nho");
  const char *H = "0123456789abcdef";
  LOCK();
  for (size_t i = 0; i < sizeof(paintBuf); i++) {
    out[i * 2]     = H[paintBuf[i] >> 4];
    out[i * 2 + 1] = H[paintBuf[i] & 15];
  }
  UNLOCK();
  out[sizeof(paintBuf) * 2] = 0;
  httpd_resp_set_type(req, "text/plain");
  esp_err_t r = httpd_resp_sendstr(req, out);
  free(out);
  return r;
}

// nhan gio (giay Unix) tu trinh duyet
static esp_err_t h_time(httpd_req_t *req) {
  char q[64] = "";
  httpd_req_get_url_query_str(req, q, sizeof(q));
  long t = q_int(q, "t");
  if (t > 1700000000L) {
    struct timeval tv = { .tv_sec = (time_t)t, .tv_usec = 0 };
    settimeofday(&tv, NULL);
    LOCK(); timeOk = true; UNLOCK();
  }
  return send_text(req, "200 OK", "OK");
}

static esp_err_t h_text(httpd_req_t *req) {
  char *body = read_body(req, 1024);
  if (!body) return send_text(req, "400 Bad Request", "Chu khong hop le");
  char t[400] = "";
  httpd_query_key_value(body, "t", t, sizeof(t));
  urldecode(t);
  uint32_t c = q_hex(body, "c");
  int rb = (int)q_int(body, "rb");
  int s  = (int)q_int(body, "s");
  free(body);

  LOCK();
  bool ok = ctl_text(t);          // bo dau tieng Viet, doi sang chu hoa, bat che do chu
  if (ok) {
    ctl_text_color(c);
    ctl_text_rainbow(rb);
    ctl_text_size(s);
  }
  UNLOCK();
  if (!ok) return send_text(req, "400 Bad Request", "Chu khong hop le");
  rm_notify_changed();
  return send_text(req, "200 OK", "OK");
}

static esp_err_t h_set(httpd_req_t *req) {
  char q[256] = "";
  httpd_req_get_url_query_str(req, q, sizeof(q));   // khong co query -> q rong
  #define HAS(k) q_has(q, k)
  #define ARG(k) ((int)q_int(q, k))

  LOCK();
  if (HAS("sprite"))  ctl_sprite(ARG("sprite"));
  if (HAS("showimg")) ctl_showimg(ARG("showimg"));
  if (HAS("sound"))   ctl_sound(ARG("sound"));
  if (HAS("extra"))   ctl_extra(constrain(ARG("extra"), 0, 3));
  if (HAS("fx"))      ctl_fx(ARG("fx"));
  if (HAS("fxc"))     ctl_fx_color(q_hex(q, "fxc"));
  if (HAS("pos"))     ctl_clock_pos(ARG("pos"));
  if (HAS("pmove"))   ctl_paint_move(ARG("pmove"));
  if (HAS("gap"))     ctl_gap(ARG("gap"));
  if (HAS("sens"))    ctl_sens(ARG("sens"));
  if (HAS("imgmove")) ctl_img_move(ARG("imgmove"));
  if (HAS("speed"))   ctl_speed(ARG("speed"));
  if (HAS("bright"))  ctl_brightness(ARG("bright"));
  if (HAS("dir"))     ctl_dir(ARG("dir"));
  if (HAS("power"))   ctl_power(ARG("power"));
  if (HAS("ground"))  ctl_ground(ARG("ground"));
  if (HAS("test"))    ctl_test(ARG("test"));
  if (HAS("mirror"))  ctl_mirror(ARG("mirror"));
  if (HAS("flip"))    ctl_flip(ARG("flip"));
  dirty = true;

  char json[512];
  snprintf(json, sizeof(json),
    "{\"sprite\":%d,\"speed\":%d,\"bright\":%d,\"dir\":%d,\"power\":%d,"
    "\"ground\":%d,\"test\":%d,\"mirror\":%d,\"flip\":%d,\"showimg\":%d,\"imgmove\":%d,\"sound\":%d,\"sens\":%d,\"gap\":%d,\"extra\":%d,\"pos\":%d,\"pmove\":%d,\"fx\":%d,\"fxc\":\"#%06lx\"}",
    spriteId, ctl_get_speed(), brightness, dir, (int)power,
    (int)ground, (int)testMode, (int)mirrorX, (int)flipY,
    (int)showImg, (int)imgMove, soundMode, sens, (int)barGap, extra, clockPos, (int)paintMove,
    extra == 3 ? fxId : -1, (unsigned long)fxColor);
  UNLOCK();

  rm_notify_changed();
  httpd_resp_set_type(req, "application/json");
  return httpd_resp_sendstr(req, json);
  #undef HAS
  #undef ARG
}

void web_start(void) {
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.stack_size = 8192;
  cfg.max_uri_handlers = 12;
  cfg.lru_purge_enable = true;
  cfg.ctrl_port = 32770;      // tranh trung cong dieu khien cua RainMaker local control
  httpd_handle_t srv = NULL;
  ESP_ERROR_CHECK(httpd_start(&srv, &cfg));

  const httpd_uri_t routes[] = {
    { .uri = "/",            .method = HTTP_GET,  .handler = h_root },
    { .uri = "/set",         .method = HTTP_GET,  .handler = h_set },
    { .uri = "/img",         .method = HTTP_POST, .handler = h_img },
    { .uri = "/paint",       .method = HTTP_POST, .handler = h_paint_post },
    { .uri = "/paint",       .method = HTTP_GET,  .handler = h_paint_get },
    { .uri = "/time",        .method = HTTP_GET,  .handler = h_time },
    { .uri = "/text",        .method = HTTP_POST, .handler = h_text },
    { .uri = "/favicon.ico", .method = HTTP_GET,  .handler = h_favicon },
  };
  for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); i++)
    ESP_ERROR_CHECK(httpd_register_uri_handler(srv, &routes[i]));
}

