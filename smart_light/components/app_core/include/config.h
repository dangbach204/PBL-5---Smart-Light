#pragma once
// ===== CAU HINH PHAN CUNG =====
#define LED_PIN    4      // GPIO noi voi chan DIN
#define BOARD_RGB_PIN 8  // LED RGB tren board (WS2812)
// Mic INMP441: VDD->3V3, GND->GND, L/R->GND
#define MIC_SCK    5
#define MIC_WS     6
#define MIC_SD     7

#define BUTTON_NEXT_PIN   0
#define BUTTON_SELECT_PIN 1
#define OLED_SDA_PIN      2
#define OLED_SCL_PIN      3

#define COLS       32
#define ROWS       15
#define NUM_LEDS   (COLS * ROWS)
#define MAX_MA     800    // gioi han dong uoc tinh; nguon 5V 3A co the dat 2500
#define IDLE_MA    480    // ~1mA/LED khi tat

// 0: RMT (mac dinh), 1: SPI + DMA (it bi nhap nhay hon khi WiFi ban)
#define LED_USE_SPI 0

// ===== AM THANH =====
#define FFT_N   512
#define SRATE   16000
#define BANDS   16

#define TXT_MAX 80
