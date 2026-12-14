# SmartLight V2

Firmware ESP-IDF cho ESP32-C3. V2 được chia thành component theo chức năng;
`main/` chỉ khởi tạo hệ thống và điều phối vòng lặp.

```text
smart_light/
├── components/
│   ├── app_core/       # Trạng thái, controller dùng chung, chuẩn hóa chữ
│   ├── app_storage/    # NVS: lưu ảnh và bảng màu
│   ├── app_wifi/       # Wi-Fi STA, ghép BLE, giám sát RSSI
│   ├── app_rainmaker/  # Thiết bị/tham số RainMaker, OTA, đồng bộ cloud
│   ├── app_insights/   # Event, lỗi, warning chọn lọc; RSSI/heap và biến trạng thái
│   ├── app_web/        # HTTP API và index.html
│   ├── button/         # Nút bấm, debounce, điều hướng menu
│   ├── light_driver/   # WS2812, render, hiệu ứng, giới hạn dòng
│   ├── audio_driver/   # I2S, FFT, phân tích phổ và âm lượng
│   ├── oled_driver/    # SSD1306, menu và màn hình ghép nối
│   └── display_assets/ # Font và dữ liệu sprite dùng chung
├── main/
│   ├── include/app_driver.h
│   ├── app_main.c      # Điểm vào app_main(), khởi tạo phần cứng/dịch vụ
│   ├── app_driver.c    # Polling, xử lý âm thanh, cập nhật khung hình
│   ├── CMakeLists.txt
│   └── idf_component.yml
├── managed_components/ # Thư viện do ESP-IDF Component Manager quản lý
├── CMakeLists.txt
├── dependencies.lock
├── partitions.csv
├── sdkconfig
└── sdkconfig.defaults
```

Mỗi component có `CMakeLists.txt` và `include/` cho API công khai. Header nội bộ
như `effects.h` và `textutil.h` nằm cạnh file C; chỉ component
tương ứng được dùng chúng. Khai báo phụ thuộc qua `REQUIRES`/`PRIV_REQUIRES`,
không dùng đường dẫn include ngược vào `main/`. Manifest trong `main/` quản lý
các phiên bản thư viện bên ngoài cho toàn project.

## Vị trí chỉnh sửa

| Công việc | File/thư mục |
| --- | --- |
| GPIO, kích thước ma trận, dòng tối đa, thông số mic | `components/app_core/include/config.h` |
| Trạng thái ban đầu và lệnh điều khiển | `components/app_core/state.c`, `control.c` |
| Thêm hiệu ứng LED | `components/light_driver/effects.c` |
| Thay font hoặc hình nhân vật | `components/display_assets/` |
| Điều chỉnh FFT, độ nhạy âm thanh | `components/audio_driver/audio.c` |
| Thêm tham số RainMaker | `components/app_rainmaker/rainmaker.c` |
| Sửa giao diện web/API | `components/app_web/index.html`, `web.c` |
| Sửa menu OLED/nút bấm | `components/oled_driver/`, `components/button/` |
| Chẩn đoán mạng, PoP ghép BLE | `components/app_wifi/net.c` |

Các hàm `ctl_*()` và thao tác với trạng thái dùng chung phải chạy trong
`LOCK()`/`UNLOCK()` theo hợp đồng ở `control.h`. Đọc I2S ngoài mutex để tránh
chặn điều khiển web; chỉ lấy bản sao độ nhạy trong mutex trước khi tính phổ.

## Kết nối và điều khiển

ESP chỉ kết nối Wi-Fi router (STA). Đã bỏ mạng phát `SmartLight`, mật khẩu AP,
fallback AP và logic tự bật lại AP. `CONFIG_ESP_WIFI_SOFTAP_SUPPORT` tắt trong
cả `sdkconfig` và `sdkconfig.defaults`; provisioning dùng BLE.

Lần đầu, dùng ứng dụng RainMaker để ghép BLE và nhập thông tin Wi-Fi nhà.
OLED vẫn hiển thị tên BLE và PIN/PoP. Cấu hình Wi-Fi đã lưu tiếp tục được dùng.

Web vẫn phục vụ trong mạng LAN: kết nối điện thoại/máy tính cùng Wi-Fi rồi mở
IP của ESP. Khi ESP nhận IP, Serial in `Local web: http://<IP>` ở mức WARN.
Cũng có thể tìm IP trong danh sách DHCP của router. Không còn địa chỉ AP
`192.168.4.1`; nếu router không hoạt động, nút bấm và các chế độ LED cục bộ
vẫn dùng được, web/cloud chờ Wi-Fi kết nối lại.

## Build và nạp

Đã kiểm tra build với ESP-IDF **v6.0.2**, target **esp32c3**. Sau khi kích hoạt
môi trường ESP-IDF, chạy trong thư mục `smart_light`:

```sh
idf.py build
idf.py -p PORT flash monitor
```

Thay `PORT` bằng cổng bo mạch. Firmware nằm ở `build/smart_light.bin`.
Không cần xóa NVS/erase-flash khi cập nhật cấu trúc code này.
Nếu sao chép project sang vị trí khác, tạo lại thư mục build để tránh CMake
cache trỏ tới đường dẫn cũ. Giữ `sdkconfig` để giữ cấu hình đang dùng;
`sdkconfig.defaults` phục vụ khởi tạo cấu hình mới.

Chi tiết Alexa, OTA và cấu hình Insights tối giản: [README_RAINMAKER.md](README_RAINMAKER.md).

## Các tối ưu và kiểm tra

- Tính biên dải tần FFT một lần lúc khởi tạo; lấy năng lượng lớn nhất trong
  mỗi dải rồi mới tính căn bậc hai, giảm phép toán trong mỗi khung âm thanh.
- Giải phóng channel I2S nếu khởi tạo mic thất bại; kiểm tra lỗi tạo mutex
  và task đồng bộ RainMaker.
- Từ chối ảnh/bảng màu chứa ký tự hex sai trước khi cập nhật trạng thái/NVS;
  kiểm tra kết quả đọc tham số HTTP và bảo vệ cập nhật `timeOk` bằng mutex.
- Tách font/sprite thành dữ liệu độc lập để OLED và nút bấm không phải phụ
  thuộc vào driver LED/âm thanh.

Đã đối chiếu xử lý âm thanh trước/sau bằng harness C trên máy tính: 320 khung,
8 loại tín hiệu (im lặng, DC, sin tần số thấp/trung/cao, đa tần, nhiễu, xung),
độ nhạy 1–10; 10.880 giá trị đầu ra trùng nhau. Harness chạy với AddressSanitizer
và UndefinedBehaviorSanitizer. Đây là kiểm tra xử lý số với I2S giả lập;
BLE, Wi-Fi, LED, OLED, mic và OTA cần được kiểm tra trên bo mạch sau khi nạp.
