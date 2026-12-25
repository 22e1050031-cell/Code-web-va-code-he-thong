# Gửi dữ liệu đo lên Google Sheets (trạm ESP32 tự gửi, không cần mở web)

**Từ 14/12/2026:** mỗi trạm ESP32 tự POST từng kết quả đo chính thức tới một Google Apps Script Web App, song song với Firebase. Trang web **không còn** sao lưu sang Sheets (đã gỡ ô nhập URL, hàng đợi và mốc `WebSettings/BackupLastKey`) nên không bị ghi trùng và không cần có ai mở web.

```
ESP32 ──(WiFi hoặc 4G)──► Firebase Realtime Database  ──► Web (hiển thị, cấu hình)
   │
   └─(WiFi hoặc 4G, POST JSON)──► Apps Script Web App ──► Google Sheets (tab "DuLieuDo")
```

## 1. Tạo bảng tính và Apps Script
1. Tạo một Google Sheet mới (hoặc dùng sheet cũ). **Tiện ích mở rộng → Apps Script** (script gắn với bảng tính này).
2. Xóa mã mẫu, dán toàn bộ nội dung `Code.gs` (cùng thư mục này). Lưu.
3. (Tùy chọn) đặt `TOKEN = 'chuoi-bi-mat'` trong `Code.gs` và đặt đúng chuỗi đó vào `SHEETS_TOKEN` trong firmware. Để trống cả hai nếu không cần.
4. Chọn hàm `thuNghiem` → **Run**. Lần đầu Google hỏi cấp quyền (nếu hiện "Google hasn't verified this app": *Advanced → Go to ... (unsafe)* – đây là script của chính bạn). Kết quả: tab `DuLieuDo` được tạo, có 1 dòng thử mã trạm `test`. Chạy lần 2 phải thấy `duplicates: 1` trong Execution log (chống trùng hoạt động). **Xóa dòng `test` sau khi thử.**

## 2. Deploy Web App
1. **Deploy → New deployment → loại Web app.**
2. *Execute as:* **Me**. *Who has access:* **Anyone** (bắt buộc: ESP32 không đăng nhập Google. Chọn "Anyone with Google account" thì trạm sẽ bị chuyển tới trang đăng nhập và KHÔNG ghi được).
3. Deploy, sao chép **Web app URL** (dạng `https://script.google.com/macros/s/…/exec`).
4. Kiểm tra: mở URL đó bằng cửa sổ ẩn danh. Phải thấy JSON `{"ok":true,"service":"Flood-IoT Sheets",…}`. Nếu thấy trang đăng nhập Google → chưa chọn đúng "Anyone".

**Sửa mã sau này:** *Deploy → Manage deployments → ✏️ → Version: New version → Deploy*. URL `/exec` giữ nguyên. Chỉ lưu code mà không tạo version mới thì trạm vẫn chạy mã cũ. Nếu trước đây bạn đã có deployment cho script cũ (do web gọi), hãy dán `Code.gs` mới vào đúng script đó rồi "New version" – URL cũ dùng tiếp được; tab dữ liệu cũ giữ nguyên, dữ liệu mới vào tab `DuLieuDo`.

## 3. Firmware ESP32
Trong `DoAnTN_Tram01_gui-sheets.ino` (mục "GUI LEN GOOGLE SHEETS"):

| Hằng số | Ý nghĩa | Mặc định |
|---|---|---|
| `SHEETS_URL` | **Bạn điền**: Web app URL ở bước 2. Để nguyên giá trị mẫu (`…DAN_ID_TRIEN_KHAI_VAO_DAY…`) thì tính năng TẮT, các chức năng khác vẫn chạy. | giá trị mẫu |
| `SHEETS_TOKEN` | Trùng `TOKEN` trong `Code.gs`; `""` = không kiểm tra | `""` |
| `STATION_PATH` | Có sẵn: mã trạm gửi Sheets lấy từ phần sau dấu `/` cuối (`/Stations/station-1` → `station-1`). Trạm 2, 3 chỉ cần sửa dòng này. | `/Stations/station-1` |
| `SHEETS_QUEUE_SIZE` | số điểm tối đa chờ gửi (RAM, 16 KB) | 1000 |
| `SHEETS_BATCH_MAX` | số điểm tối đa mỗi yêu cầu POST | 10 |
| `SHEETS_RETRY_MIN_MS` / `SHEETS_RETRY_MAX_MS` | thử lại sau lỗi: 15 s, gấp đôi mỗi lần, tối đa 120 s | 15000 / 120000 |
| `SHEETS_HTTP_CONNECT_TIMEOUT_MS` / `SHEETS_HTTP_TIMEOUT_MS` | WiFi: chờ kết nối / chờ phản hồi | 5000 / 10000 |

Nạp firmware, mở Serial Monitor (115200). Mỗi lần đo bạn sẽ thấy `[SHEETS] WiFi, mã HTTP: 302 (da nhan)` rồi `[SHEETS] Da gui 1 diem …`. **302 là bình thường**: Apps Script ghi dữ liệu xong mới trả 302 chuyển hướng tới nơi lấy kết quả; trạm không đi theo chuyển hướng đó.

## 4. Các cột trong tab `DuLieuDo`
| Cột | Nội dung |
|---|---|
| A Mã trạm | `station-1`, `station-2`, … |
| B Tên trạm | `Trạm 1`, … (sửa `STATION_NAMES` trong `Code.gs`) |
| C Thời gian đo | `yyyy-MM-dd HH:mm:ss` giờ VN, dạng văn bản. Khi ESP32 chưa có giờ thực = giờ Sheets nhận − `age`. |
| D Khoảng cách cảm biến (m) | số, 2 chữ số thập phân như Firebase; **trống** nếu ngoài tầm đo |
| E Trạng thái | `Hợp lệ` hoặc `Ngoài tầm đo` (kết quả −1: vùng mù < 0,25 m hoặc > 6 m) |
| F Nhận lúc | giờ Sheets nhận bản ghi; lệch nhiều so với cột C = điểm được gửi bù sau khi mất mạng |

**Khác với bản sao lưu cũ của web:** không còn cột "Mức nước dâng" (rise) vì trạm không biết mực nước tham chiếu `d_ref` (chỉ web biết). Nước dâng = `d_ref − khoảng cách`; nếu cần, thêm cột công thức trong Sheets (ví dụ `=$H$1-D2` với `H1` là `d_ref`). Kết quả −1 trước đây bị bỏ qua, nay có dòng "Ngoài tầm đo" (hữu ích khi nước vào vùng mù).

## 5. Chống ghi trùng
Khóa = **mã trạm + thời điểm đo (đến giây)**. Trạm gửi lại một lô đã ghi (mất phản hồi, quá thời gian chờ…) thì dòng trùng bị bỏ; chỉ đối chiếu với 3000 dòng cuối của tab. Giới hạn: nếu ESP32 chưa bao giờ có giờ thực (ô C tự tính từ `age`) mà phản hồi bị mất đúng lúc, bản gửi lại có thể thành dòng trùng lệch vài giây – hiếm gặp, chưa kiểm chứng ngoài mô phỏng.

## 6. Giới hạn cần biết
- Trạm **không đọc được** lỗi bên trong Apps Script (chỉ biết HTTP 200/3xx). Nếu script báo lỗi, trạm vẫn coi là đã gửi. Kiểm tra bằng cách xem tab `DuLieuDo` thật sự có dòng mới, hoặc *Apps Script → Executions*.
- Hàng đợi gửi bù nằm trong RAM: mất điện/khởi động lại thì mất các điểm chưa gửi; đầy 1000 điểm thì bỏ điểm cũ nhất.
- Qua 4G (AT+HTTP) mã 302 và việc modem có tự theo chuyển hướng hay không **chưa kiểm chứng trên A7680C**: nếu Serial hiện mã 405 qua 4G mà Sheets vẫn có dữ liệu → modem đang theo chuyển hướng; hãy báo để đổi cách nhận biết thành công.
- Google Sheets giới hạn 10 triệu ô mỗi bảng tính: 6 cột × 3 trạm × 1 điểm/phút ≈ 9,5 triệu ô/năm, nên ở chu kỳ 60 s cả ba trạm gần đầy sau khoảng 1 năm (chu kỳ 5 phút thì ~5 năm); khi đó cần tạo bảng tính mới. Hạn mức gọi Apps Script xem [Quotas for Google Services](https://developers.google.com/apps-script/guides/services/quotas) – chưa kiểm tra mức dùng thực tế của 3 trạm.
- Mọi thứ ở trên **chưa chạy với Apps Script/Sheets thật và chưa chạy trên phần cứng**; đã kiểm tra bằng mô phỏng (xem `kiem-thu-mo-phong/`).

## 7. Xử lý sự cố (Serial Monitor)
| Dòng log | Nguyên nhân thường gặp |
|---|---|
| `CHUA dien SHEETS_URL` | chưa thay giá trị mẫu |
| `chuyen toi trang DANG NHAP Google` | chưa deploy "Anyone" hoặc URL sai (chỉ nhận biết được qua WiFi) |
| `ma HTTP: 404` / `403` / `500` | sai URL / chưa cấp quyền / lỗi script: xem Executions |
| `Loi gui (WiFi): read timeout` | Apps Script chạy chậm > 10 s; điểm được giữ và gửi lại, Apps Script lọc trùng |
| `Gui THAT BAI … thu lai sau N s` | mất mạng hoặc server lỗi; N tăng 15→30→60→120 s |
