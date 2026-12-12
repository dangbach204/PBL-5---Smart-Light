# PBL5 - Smart Light

An ESP32-C3-controlled LED matrix project. The firmware provides on-device
controls, a local web interface, and ESP RainMaker connectivity. The
`app_android/` directory contains the ESP RainMaker Android app used to
provision and control the device.

## Components

- [`smart_light/`](./smart_light/): ESP-IDF firmware for the ESP32-C3.
- [`app_android/`](./app_android/): RainMaker Android app.
- [`smart_light/README_RAINMAKER.md`](./smart_light/README_RAINMAKER.md):
  provisioning, OTA, and ESP Insights instructions.
- [`smart_light/README_OLED_MENU.md`](./smart_light/README_OLED_MENU.md):
  OLED wiring and menu instructions.

The firmware supports a 32 × 15 LED matrix, effects and text/image display,
audio-reactive effects using an I2S microphone, an OLED menu, Wi-Fi/web
controls, and ESP RainMaker. The firmware version is set in
`smart_light/CMakeLists.txt`.

## Hardware

| Device | ESP32-C3 pin |
| --- | --- |
| LED matrix DIN | GPIO 4 |
| I2S microphone SCK / WS / SD | GPIO 5 / 6 / 7 |
| SSD1306 OLED SDA / SCL | GPIO 2 / 3 |
| Navigation / select buttons | GPIO 0 / 1 |
| On-board RGB LED | GPIO 8 |

Use compatible 3.3 V logic for the OLED and peripherals. Connect the other
terminal of each button to GND. See
[`README_OLED_MENU.md`](./smart_light/README_OLED_MENU.md) for more OLED
wiring details and menu instructions.

## Build and flash the firmware

Install ESP-IDF version 5.1 or later and activate the ESP-IDF environment
before running:

```sh
cd smart_light
idf.py set-target esp32c3
idf.py build
idf.py -p PORT flash monitor
```

Replace `PORT` with the board's serial port, for example `/dev/ttyUSB0` on
Linux. Set the target when creating the build configuration for the first
time. If you change the partition table, you may need to erase the flash and
provision the device again; erasing the flash removes data stored on the
board.

## Android app

Open `app_android/` in Android Studio, install the required Android SDK, and
sync Gradle. Gradle requires `app_android/local.properties` to specify the
Android SDK location and provisioning options. Create this file on your
machine rather than reusing another machine's SDK path. Example options are
described in [`app_android/README.md`](./app_android/README.md).

## Local configuration and security

- Firmware Wi-Fi settings are in `smart_light/main/config.h`. Replace the
  sample values with your own and do not commit real Wi-Fi passwords.
- Do not commit `local.properties`, Google/Firebase service configuration,
  app-signing keys, or credentials.
- The device supports 2.4 GHz Wi-Fi only.

For details on provisioning, offline controls, and OTA, see
[`smart_light/README_RAINMAKER.md`](./smart_light/README_RAINMAKER.md).
