#pragma once
#include <stdint.h>

void led_start(void);                     // khoi tao dai LED
void setPixel(int x, int y, uint32_t c);  // x: trai -> phai, y: 0 la day tru
void showFrame(void);                     // ap do sang + gioi han dong roi day ra LED
void render(void);                        // ve khung hinh theo che do hien tai

uint32_t wheel(float h, float v);         // mau theo goc 0..360, v 0..1
uint32_t dim(uint32_t c, float v);
float rnd(uint32_t n);                    // so "ngau nhien" co dinh theo n
