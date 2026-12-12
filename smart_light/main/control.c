#include <math.h>
#include <string.h>
#include "state.h"
#include "textutil.h"
#include "control.h"
#include "insights.h"

void ctl_power(bool on)        { power = on; dirty = true; insights_power_changed(on); }
void ctl_brightness(int v)     { brightness = constrain(v, 1, 120); dirty = true; insights_brightness_changed(brightness); }
void ctl_speed(int s)          { stepMs = 420 - 20 * constrain(s, 1, 20); dirty = true; }
int  ctl_get_speed(void)       { return (420 - stepMs) / 20; }
void ctl_dir(int d)            { dir = d < 0 ? -1 : 1; dirty = true; }

void ctl_sprite(int id) {
  spriteId = constrain(id, 0, 11);
  showImg = false;
  soundMode = 0;
  extra = 0;
  dirty = true;
  insights_sprite_selected((uint8_t)spriteId);
}

void ctl_showimg(bool on) {
  showImg = on && hasImg;
  soundMode = 0;
  extra = 0;
  dirty = true;
  insights_mode_changed((uint8_t)ctl_mode());
}

void ctl_sound(int v) {
  soundMode = constrain(v, 0, 2);
  if (soundMode) { testMode = false; extra = 0; }
  dirty = true;
  insights_mode_changed((uint8_t)ctl_mode());
}

void ctl_sens(int v)           { sens = constrain(v, 1, 10); dirty = true; }

void ctl_extra(int v) {
  extra = constrain(v, 0, 4);
  if (extra) { soundMode = 0; testMode = false; }
  dirty = true;
  insights_mode_changed((uint8_t)ctl_mode());
}

void ctl_fx(int id) {
  fxId = constrain(id, 0, 8);
  extra = 3;
  fxT = 0;
  soundMode = 0;
  testMode = false;
  dirty = true;
  insights_effect_selected((uint8_t)fxId);
}

void ctl_fx_color(uint32_t rgb) { fxColor = rgb & 0xFFFFFF; dirty = true; }
void ctl_clock_pos(int p)       { clockPos = constrain(p, 0, COLS - 1); dirty = true; }

void ctl_test(bool on) {
  testMode = on;
  soundMode = 0;
  extra = 0;
  dirty = true;
  insights_mode_changed((uint8_t)ctl_mode());
}

void ctl_ground(bool v)     { ground = v; dirty = true; }
void ctl_mirror(bool v)     { mirrorX = v; dirty = true; }
void ctl_flip(bool v)       { flipY = v; dirty = true; }
void ctl_gap(bool v)        { barGap = v; dirty = true; }
void ctl_paint_move(bool v) { paintMove = v; dirty = true; }
void ctl_img_move(bool v)   { imgMove = v; dirty = true; }

bool ctl_text(const char *utf8) {
  char t[TXT_MAX + 1];
  if (!text_normalize(utf8, t, sizeof(t))) return false;
  strcpy(txt, t);
  txtScroll = 0;
  extra = 4;
  soundMode = 0;
  testMode = false;
  dirty = true;
  insights_mode_changed((uint8_t)ctl_mode());
  return true;
}

void ctl_text_color(uint32_t rgb) { txtColor = rgb & 0xFFFFFF; dirty = true; }
void ctl_text_rainbow(bool v)     { txtRainbow = v; dirty = true; }
void ctl_text_size(int s)         { txtSize = constrain(s, 0, 3); dirty = true; }

uint32_t ctl_hue_to_rgb(int hue) {
  hue %= 360;
  if (hue < 0) hue += 360;
  float x = 1.0f - fabsf(fmodf(hue / 60.0f, 2.0f) - 1.0f);
  float r = 0, g = 0, b = 0;
  switch (hue / 60) {
    case 0: r = 1; g = x; break;
    case 1: r = x; g = 1; break;
    case 2: g = 1; b = x; break;
    case 3: g = x; b = 1; break;
    case 4: r = x; b = 1; break;
    default: r = 1; b = x; break;
  }
  return ((uint32_t)lroundf(r * 255) << 16) | ((uint32_t)lroundf(g * 255) << 8) | (uint32_t)lroundf(b * 255);
}

int ctl_rgb_to_hue(uint32_t rgb) {
  float r = ((rgb >> 16) & 255) / 255.0f, g = ((rgb >> 8) & 255) / 255.0f, b = (rgb & 255) / 255.0f;
  float mx = max(r, max(g, b)), mn = min(r, min(g, b)), d = mx - mn;
  if (d < 1e-6f) return 0;
  float h;
  if (mx == r) h = fmodf((g - b) / d, 6.0f);
  else if (mx == g) h = (b - r) / d + 2.0f;
  else h = (r - g) / d + 4.0f;
  int deg = (int)lroundf(h * 60.0f);
  return (deg % 360 + 360) % 360;
}

int ctl_mode(void) {
  if (extra == 1) return 6;
  if (extra == 4) return 4;
  if (extra == 3) return 1;
  if (extra == 2) return 5;
  if (soundMode) return soundMode == 1 ? 2 : 3;
  if (showImg) return 7;
  return 0;
}
