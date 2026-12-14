#pragma once
#include <stdint.h>

// ===== HINH PIXEL (dong dau la dinh hinh, hinh quay mat sang PHAI) =====
#define SPR_H 12
typedef struct Sprite {
  int w;
  const char* frame[2][SPR_H];
} Sprite;

extern const Sprite SPRITES[];
extern const int SPRITE_COUNT;
