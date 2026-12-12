#include <string.h>
#include <time.h>
#include "state.h"
#include "audio.h"
#include "font.h"
#include "display.h"
#include "effects.h"

void renderSound(void) {
  if (soundMode == 1) {          // cot nhac
    for (int x = 0; x < COLS; x++) {
      if (barGap && (x & 1)) continue;
      // cot le (khi lien nhau) lay trung binh hai dai ke ben
      int b = x / 2;
      int n = (x & 1) ? min(b + 1, BANDS - 1) : b;
      int h = (int)((level[b] + level[n]) / 2 * ROWS + 0.5f);
      for (int y = 0; y < h; y++)
        setPixel(x, y, wheel(x * 360.0f / COLS + y * 4, 1));
      int p = (int)((peak[b] + peak[n]) / 2 * ROWS + 0.5f) - 1;
      if (p >= 0) setPixel(x, p, 0xFFFFFF);
    }
  } else {                       // ca den doi mau theo nhac
    float v = 0.08f + 0.92f * volume;
    for (int y = 0; y < ROWS; y++)
      for (int x = 0; x < COLS; x++)
        setPixel(x, y, wheel(hue + x * 360.0f / COLS + y * 8, v));
  }
}

static void drawNumber(int x, int top, int value, int count, uint32_t c) {
  for (int n = count - 1; n >= 0; n--) {
    int d = value % 10;
    value /= 10;
    for (int r = 0; r < 5; r++)
      for (int k = 0; k < 3; k++)
        if (DIGITS[d][r] & (4 >> k)) setPixel(x + n * 4 + k, top - r, c);
  }
}

// lan luot: gio/phut (5s) -> ngay/thang (3s) -> nam (2s)
void renderClock(void) {
  if (!timeOk) {               // chua co gio: hai gach do
    for (int x = 0; x < 3; x++) {
      setPixel(clockPos + x, 8, 0xFF0000);
      setPixel(clockPos + 4 + x, 8, 0xFF0000);
    }
    return;
  }
  time_t now = time(NULL);
  struct tm t;
  localtime_r(&now, &t);
  int page = (millis() / 1000) % 10;
  if (page < 5) {              // gio o tren, phut o duoi
    drawNumber(clockPos, 13, t.tm_hour, 2, 0x00C0FF);
    drawNumber(clockPos, 6, t.tm_min, 2, 0xFFA000);
  } else if (page < 8) {       // ngay o tren, thang o duoi
    drawNumber(clockPos, 13, t.tm_mday, 2, 0x00FF40);
    drawNumber(clockPos, 6, t.tm_mon + 1, 2, 0xFF40A0);
  } else {                     // nam 4 chu so
    drawNumber(clockPos - 4, 10, t.tm_year + 1900, 4, 0xFFFFFF);
  }
}

void renderPaint(void) {
  for (int row = 0; row < ROWS; row++)
    for (int col = 0; col < COLS; col++) {
      const uint8_t* p = &paintBuf[(row * COLS + col) * 3];
      setPixel((paintMove ? offsetX : 0) + col, ROWS - 1 - row,
        ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2]);
    }
}

void renderEffect(void) {
  float t = fxT;
  for (int y = 0; y < ROWS; y++)
    for (int x = 0; x < COLS; x++) {
      uint32_t c = 0;
      switch (fxId) {
        case 0:   // rainbow xoan quanh tru
          c = wheel(fmodf(x * 360.0f / COLS + y * 8 - dir * t * 90 + 36000, 360), 1);
          break;
        case 1:   // nhap nhay
          c = fmodf(t, 1.0f) < 0.5f ? fxColor : 0;
          break;
        case 2:   // tho
          c = dim(fxColor, 0.05f + 0.95f * (0.5f - 0.5f * cosf(t * 2)));
          break;
        case 4: { // giang sinh: soc do - xanh xoay, dom trang lap lanh
          int k = (int)floorf((x + y - dir * t * 5) / 4.0f);
          c = (k & 1) ? 0xFF0000 : 0x00A000;
          uint32_t seed = y * COLS + x + (uint32_t)(t * 3) * 997;
          if (rnd(seed) > 0.96f) c = 0xFFFFFF;
          break;
        }
        case 5: { // lua: nong o day, tat dan len dinh
          float a = t * 8;
          uint32_t i = (uint32_t)a;
          float f = a - i;
          float n = rnd((y * COLS + x) * 31 + i) * (1 - f) + rnd((y * COLS + x) * 31 + i + 1) * f;
          float h = 1.2f - (float)y / ROWS - n * 0.7f;
          if (h > 0)
            c = ((uint32_t)(255 * min(1.0f, h * 2)) << 16) |
                ((uint32_t)(180 * constrain(h - 0.35f, 0.0f, 1.0f)) << 8);
          break;
        }
        case 7:   // song quet len xuong
          c = dim(fxColor, powf(0.5f + 0.5f * sinf(y * 0.7f - t * 5 + sinf(x * 2 * PI / COLS) * 2), 3));
          break;
      }
      if (c) setPixel(x, y, c);
    }

  if (fxId == 3) {          // sao bang: 6 vet roi xien, duoi mo dan
    for (int m = 0; m < 6; m++) {
      float pos = t * (10 + m) + m * 7.3f;
      int len = ROWS + 10;
      uint32_t turn = (uint32_t)(pos / len);
      float head = ROWS - fmodf(pos, len);
      int x0 = m * COLS / 6 + (int)(rnd(turn * 13 + m) * 5);
      for (int k = 0; k < 7; k++) {
        int y = (int)floorf(head) + k;
        int x = x0 + dir * (ROWS - y) / 3;
        setPixel(x, y, k == 0 ? 0xFFFFFF : dim(fxColor, 1.0f - k / 7.0f));
      }
    }
  } else if (fxId == 8) {   // phao hoa: 4 qua lech nhip, bay len roi no
    const uint32_t FW[6] = { 0xFF0000, 0xFFC000, 0x00FF40, 0x0080FF, 0xFF00C0, 0xFFFFFF };
    for (int m = 0; m < 4; m++) {
      float local = t + m * 0.55f;
      uint32_t turn = (uint32_t)(local / 2.2f);
      float a = local - turn * 2.2f;             // 0..2.2 giay
      uint32_t seed = turn * 31 + m * 7;
      int cx = m * COLS / 4 + (int)(rnd(seed) * 8);
      int cy = 8 + (int)(rnd(seed + 1) * 4);
      uint32_t col = FW[(int)(rnd(seed + 2) * 6)];
      if (a < 0.8f) {                            // bay len
        int y = (int)(a / 0.8f * cy);
        setPixel(cx, y, 0xFFE0A0);
        setPixel(cx, y - 1, 0x804000);
        setPixel(cx, y - 2, 0x301000);
      } else {                                   // no
        float e = (a - 0.8f) / 1.4f;             // 0..1
        float rad = 6.5f * sqrtf(e);
        for (int k = 0; k < 12; k++) {
          float ang = k * PI / 6;
          for (int tail = 0; tail < 2; tail++) {
            float rr = rad - tail * 1.3f;
            if (rr < 0) continue;
            setPixel(cx + (int)lroundf(cosf(ang) * rr),
                     cy + (int)lroundf(sinf(ang) * rr - e * e * 3),
                     dim(col, (1 - e) * (tail ? 0.35f : 1.0f)));
          }
        }
      }
    }
  } else if (fxId == 6) {   // tuyet roi
    for (int m = 0; m < 36; m++) {
      float pos = t * (2 + rnd(m) * 3) + rnd(m + 100) * ROWS;
      uint32_t turn = (uint32_t)(pos / ROWS);
      int y = ROWS - 1 - (int)fmodf(pos, ROWS);
      setPixel((int)(rnd(turn * 71 + m) * COLS), y, 0xC0D0FF);
    }
  }
}

void renderText(void) {
  int n = strlen(txt);
  // tu dong: mot tu -> co thuong, ca cau -> co nho
  int mode = txtSize ? txtSize : (strchr(txt, ' ') ? 3 : 1);
  bool small = mode == 3;
  int scale = mode == 2 ? 2 : 1;
  int gw = small ? 3 : 5, gh = small ? 5 : 7, cell = gw + 1;
  int textW = n * cell * scale;
  int total = textW + COLS;            // het cau co khoang nghi mot vong
  int y0 = (ROWS - gh * scale) / 2;
  for (int x = 0; x < COLS; x++) {
    // chu di tu phai sang trai; cho noi dau-cuoi nam o clockPos
    int src = (txtScroll % total) + x - COLS;
    if (src < 0) src += total;
    if (src >= textW) continue;
    int col = src / scale;
    int ch = txt[col / cell] - ' ';
    int cx = col % cell;
    if (cx == gw || ch < 0 || ch >= 59) continue;
    uint32_t c = txtRainbow ? wheel((col * 6) % 360, 1) : txtColor;
    for (int r = 0; r < gh; r++) {
      bool on = small ? (SMALL[ch] >> ((4 - r) * 3 + (2 - cx))) & 1
                      : (FONT[ch][cx] >> r) & 1;
      if (!on) continue;
      for (int k = 0; k < scale; k++)
        setPixel(clockPos + x, y0 + gh * scale - 1 - (r * scale + k), c);
    }
  }
}
