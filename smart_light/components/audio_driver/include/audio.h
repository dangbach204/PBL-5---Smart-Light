#pragma once
#include <stdbool.h>
#include "config.h"

bool micBegin(void);
bool micSetActive(bool active);      // chi bat I2S khi dang dung che do am thanh
bool readAudio(void);               // doc mic + FFT, cap nhat level/peak/volume/hue

extern float level[BANDS], peak[BANDS];
extern float volume, hue;
