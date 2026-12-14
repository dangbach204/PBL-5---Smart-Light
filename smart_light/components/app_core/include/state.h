#pragma once
// Trang thai dung chung giua task HTTP va vong lap LED.
// LUU Y: file .c phai include header IDF TRUOC, roi moi include state.h
// (state.h dinh nghia macro min/max/constrain/PI).
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "config.h"

// helper giong Arduino
#define PI 3.14159265358979f
#define min(a, b) ({ __typeof__(a) _a = (a); __typeof__(b) _b = (b); _a < _b ? _a : _b; })
#define max(a, b) ({ __typeof__(a) _a = (a); __typeof__(b) _b = (b); _a > _b ? _a : _b; })
#define constrain(x, lo, hi) ({ __typeof__(x) _x = (x); _x < (lo) ? (lo) : (_x > (hi) ? (hi) : _x); })

static inline unsigned long millis(void) { return (unsigned long)(esp_timer_get_time() / 1000); }

extern SemaphoreHandle_t g_mtx;      // bao ve trang thai giua task HTTP va vong lap LED
#define LOCK()   xSemaphoreTake(g_mtx, portMAX_DELAY)
#define UNLOCK() xSemaphoreGive(g_mtx)

// ===== TRANG THAI =====
extern int  spriteId;      // 0 cho 1 o to 2 tau 3 tuan loc 4 noel 5 cay 6 nguoi tuyet 7 canh cut 8 dao 9 mai 10 long den 11 banh chung
extern int  stepMs;        // thoi gian dich 1 cot
extern int  brightness;    // 1..120
extern int  dir;           // 1: sang phai, -1: sang trai (nhin tu ngoai)
extern bool mirrorX;       // LED quan theo chieu kim dong ho (nhin tu tren)
extern bool flipY;
extern bool ground;
extern bool power;
extern bool testMode;

extern int offsetX;
extern int stepCount;
extern unsigned long lastStep;
extern bool dirty;
extern uint8_t fb[NUM_LEDS][3];

// anh tai len (hang 0 la dinh anh)
extern uint8_t img[NUM_LEDS * 3];
extern bool hasImg, showImg, imgMove;

// am thanh
extern int  soundMode;     // 0 tat, 1 cot nhac, 2 rainbow
extern int  sens;          // 1..10
extern bool barGap;        // true: cot cach nhau, false: cot lien nhau
extern bool micOk;

// to diem va dong ho
extern int     extra;      // 0 khong, 1 to diem, 2 dong ho, 3 hieu ung, 4 chu chay
extern uint8_t paintBuf[NUM_LEDS * 3];   // hang 0 la dinh tru
extern int     clockPos;   // cot bat dau cua so
extern bool    timeOk;
extern bool    paintMove;  // bang mau chay vong quanh tru

// hieu ung
extern int      fxId;      // 0 rainbow 1 blink 2 breath 3 sao bang 4 giang sinh 5 lua 6 tuyet 7 song 8 phao hoa
extern uint32_t fxColor;
extern float    fxT;       // thoi gian hieu ung (giay, theo toc do)
extern unsigned long lastFx;

// chu chay
extern char     txt[TXT_MAX + 1];
extern uint32_t txtColor;
extern bool     txtRainbow;
extern int      txtSize;   // 0 tu dong, 1 thuong 5x7, 2 lon, 3 nho 3x5
extern int      txtScroll;
