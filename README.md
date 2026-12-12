# PBL5 - Smart Light

Dự án đèn ma trận LED điều khiển bằng ESP32-C3. Firmware cung cấp điều khiển
tại thiết bị, giao diện web cục bộ và kết nối ESP RainMaker. Thư mục
`app_android/` chứa ứng dụng Android ESP RainMaker được dùng để ghép nối và
điều khiển thiết bị.

## Thành phần

- [`smart_light/`](./smart_light/): firmware ESP-IDF cho ESP32-C3.
- [`app_android/`](./app_android/): ứng dụng Android RainMaker.
- [`smart_light/README_RAINMAKER.md`](./smart_light/README_RAINMAKER.md):
  hướng dẫn ghép nối, OTA và ESP Insights.
- [`smart_light/README_OLED_MENU.md`](./smart_light/README_OLED_MENU.md):
  cách đấu nối và sử dụng menu OLED.

Firmware hỗ trợ ma trận LED 32 × 15, hiệu ứng và hiển thị chữ/hình, hiệu ứng
âm thanh với mic I2S, menu OLED, điều khiển qua Wi-Fi/web và ESP RainMaker.
Phiên bản firmware hiện được đặt trong `smart_light/CMakeLists.txt`.

## Phần cứng

| Thiết bị | Chân ESP32-C3 |
| --- | --- |
| DIN ma trận LED | GPIO 4 |
| Micro I2S SCK / WS / SD | GPIO 5 / 6 / 7 |
| OLED SSD1306 SDA / SCL | GPIO 2 / 3 |
| Nút di chuyển / chọn | GPIO 0 / 1 |
| LED RGB trên board | GPIO 8 |

OLED và các thiết bị ngoại vi cần dùng mức logic 3,3 V phù hợp. Nối chân còn
lại của mỗi nút xuống GND. Xem
[`README_OLED_MENU.md`](./smart_light/README_OLED_MENU.md) để biết thêm về
đấu nối OLED và cách thao tác menu.

## Build và nạp firmware

Cài đặt ESP-IDF phiên bản 5.1 trở lên và kích hoạt môi trường ESP-IDF trước
khi chạy các lệnh sau:

```sh
cd smart_light
idf.py set-target esp32c3
idf.py build
idf.py -p PORT flash monitor
```

Thay `PORT` bằng cổng serial của board, ví dụ `/dev/ttyUSB0` trên Linux.
`set-target` chỉ cần thiết lập khi tạo cấu hình build lần đầu. Nếu thay đổi
bảng phân vùng, có thể cần xóa flash và ghép nối thiết bị lại; thao tác này
xóa dữ liệu đã lưu trên board.

## Ứng dụng Android

Mở thư mục `app_android/` trong Android Studio, cài Android SDK cần thiết và
đồng bộ Gradle. Gradle yêu cầu file `app_android/local.properties` để biết
đường dẫn Android SDK và các tuỳ chọn provisioning. Tạo file này trên máy
của bạn, không dùng đường dẫn SDK của máy khác; các tuỳ chọn mẫu được mô tả
trong [`app_android/README.md`](./app_android/README.md).

## Cấu hình riêng và bảo mật

- Cấu hình Wi-Fi của firmware nằm trong `smart_light/main/config.h`. Hãy thay
  thông tin mẫu bằng cấu hình riêng của bạn và không đưa mật khẩu Wi-Fi thật
  lên Git.
- Không commit `local.properties`, cấu hình dịch vụ Google/Firebase, khóa ký
  ứng dụng hoặc thông tin xác thực.
- Khi sử dụng mạng Wi-Fi, thiết bị chỉ hỗ trợ mạng 2,4 GHz.

Các hướng dẫn riêng về provisioning, điều khiển khi mất Internet và OTA nằm
trong [`smart_light/README_RAINMAKER.md`](./smart_light/README_RAINMAKER.md).
