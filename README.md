# Hệ thống giám sát và cảnh báo lũ IoT (Flood-IoT)

Hệ thống giám sát mực nước và cảnh báo lũ theo thời gian thực gồm 3 trạm đo ESP32 (kết nối 4G/Wi-Fi), giao diện web theo dõi/cấu hình qua Firebase Realtime Database và đồng bộ dữ liệu sang Google Sheets qua Google Apps Script.

## Cấu trúc thư mục

- `index.html`, `style.css`, `script.js`, `images/`: Giao diện web giám sát, vẽ biểu đồ, dự đoán và cấu hình các trạm.
- `firmware/DoAnTN_Tram01/`, `firmware/DoAnTN_Tram02/`, `firmware/DoAnTN_Tram03/`: Mã nguồn Arduino/ESP32 cho 3 trạm đo (`station-1`, `station-2`, `station-3`).
- `google-sheets-sync/`: Google Apps Script (`Code.gs`) và hướng dẫn triển khai lưu trữ lịch sử đo lên Google Sheets.

## Cấu hình trước khi chạy

Các thông tin cá nhân và khóa kết nối đã được ẩn bằng giá trị mẫu. Trước khi triển khai, hãy điền lại thông tin của bạn:

1. **Web (`script.js`)**:
   - Điền `firebaseConfig` từ Firebase Console của bạn.
   - Điền email quản trị vào `ADMIN_EMAILS` (hoặc để `[]` nếu phân quyền trực tiếp bằng Firebase Rules).

2. **Firmware ESP32 (`firmware/DoAnTN_Tram01..03/*.ino`)**:
   - `WIFI_SSID`, `WIFI_PASSWORD`: Tên và mật khẩu Wi-Fi dự phòng.
   - `FIREBASE_HOST`: Đường dẫn Firebase Realtime Database của bạn.
   - `PHONE_NUMBER`, `PHONE_NUMBER_INTL`: Số điện thoại nhận SMS và cuộc gọi cảnh báo.
   - `SHEETS_URL` (và `SHEETS_TOKEN` nếu dùng): URL Web App sau khi deploy `google-sheets-sync/Code.gs`.

3. **Google Sheets (`google-sheets-sync/Code.gs`)**:
   - Xem chi tiết hướng dẫn trong [google-sheets-sync/README.md](google-sheets-sync/README.md).
