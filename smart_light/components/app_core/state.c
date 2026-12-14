#include "state.h"

SemaphoreHandle_t g_mtx;

int  spriteId   = 0;
int  stepMs     = 120;
int  brightness = 30;
int  dir        = 1;
bool mirrorX    = true;
bool flipY      = false;
bool ground     = true;
bool power      = true;
bool testMode   = false;

int offsetX = 0;
int stepCount = 0;
unsigned long lastStep = 0;
bool dirty = true;
uint8_t fb[NUM_LEDS][3];

uint8_t img[NUM_LEDS * 3];
bool hasImg  = false;
bool showImg = false;
bool imgMove = false;

int  soundMode = 0;
int  sens = 5;
bool barGap = true;
bool micOk = false;

int     extra = 0;
uint8_t paintBuf[NUM_LEDS * 3];
int     clockPos = 8;
bool    timeOk = false;
bool    paintMove = false;

int      fxId = 0;
uint32_t fxColor = 0x00A0FF;
float    fxT = 0;
unsigned long lastFx = 0;

char     txt[TXT_MAX + 1] = "HAPPY NEW YEAR";
uint32_t txtColor = 0xFFC000;
bool     txtRainbow = true;
int      txtSize = 0;
int      txtScroll = 0;
