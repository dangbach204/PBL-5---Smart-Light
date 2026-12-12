# Build và chạy app Android

```bash
cd /home/dangbach/PBL5/app_android
/home/dangbach/Android/Sdk/emulator/emulator -avd Pixel_7 &
adb wait-for-device
./gradlew assembleDebug
adb install -r app/build/outputs/apk/debug/app-debug.apk
adb shell monkey -p com.espressif.rainmaker 1
```

APK debug dùng package `com.espressif.rainmaker` để khớp với `google-services.json` hiện có.
