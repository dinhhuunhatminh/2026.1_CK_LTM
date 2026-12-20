# Demo và kết quả kiểm thử

## 1. Chạy với dữ liệu mẫu

Sau khi [cài công cụ trên Ubuntu hoặc WSL](../README.md#chạy-nhanh-trên-ubuntu-hoặc-wsl), mở terminal tại thư mục dự án và chạy

```bash
bash demo.sh
```

Chọn `6` rồi nhập ID vườn. Vườn 1 dùng để tưới và bón thủ công, vườn 2 minh họa tưới tự động, vườn 3 có một cảm biến ngắt kết nối và một đèn tắt nguồn, vườn 4 để trống. Xem [từng bước thao tác và kết quả mong đợi](KICH_BAN_KIEM_THU.md#mở-nhanh-với-dữ-liệu-mẫu).

## 2. Chạy riêng từng tiến trình

Để quan sát thiết bị tiếp tục chạy khi thoát controller, dùng cách chạy thủ công bên dưới. Từ thư mục dự án, chạy `make` một lần trước khi mở các tiến trình.

Mở 5 cửa sổ terminal trong thư mục gốc dự án (dùng `--timescale 600` để 1 phút giả lập chỉ mất 0,1 giây thật):

```bash
# Terminal 1: Cảm biến môi trường S01
./build/device_sim --type sensor --id S01 --port 7001 --password 1234 --timescale 600

# Terminal 2: Bộ tưới nước P01
./build/device_sim --type pump   --id P01 --port 7002 --password 1234 --timescale 600

# Terminal 3: Bộ bón phân NPK F01
./build/device_sim --type fert   --id F01 --port 7003 --password 1234 --timescale 600

# Terminal 4: Đèn quang hợp L01
./build/device_sim --type light  --id L01 --port 7004 --password 1234 --timescale 600

# Terminal 5: Ứng dụng điều khiển
./build/controller
```

### Trình tự thao tác demo trên `controller`

1. **Tạo vườn & Quét thiết bị:**
   - Tại màn hình **Quản lý vườn**, chọn `3. Thêm vườn mới` (ví dụ *Vườn Sân Thượng*, *Cà chua*, `25` m²), rồi chọn `6` và nhập ID để vào vườn.
   - Trong menu vườn, chọn `2. Quét thiết bị`, lần lượt thêm `S01`, `P01`, `F01`, `L01` từ cùng danh sách rồi bấm `0`.
2. **Kết nối & Liên kết cảm biến:**
   - Chọn `3. Thiết bị trong vườn` → chọn `P01` → `a. Kết nối` (`1234`) → `e. Thiết lập thông số` → `5. Cảm biến liên kết SENSOR` → nhập `127.0.0.1`, cổng `7001`, mật khẩu `1234`.
   - Bấm `0` để về menu `P01`, rồi `0` lần nữa để về danh sách. Chọn `F01` → `a. Kết nối` (`1234`) → `e. Thiết lập thông số` → `7. Cảm biến liên kết SENSOR` → nhập `127.0.0.1`, cổng `7001`, mật khẩu `1234`.
3. **Demo tự động theo ngưỡng & lịch:**
   - Với `P01`: đặt `HMIN=58`, `HMAX=70`, `VOLUME=2`, `SCHEDULE=06:00,17:00`. Khi độ ẩm đất trên `S01` giảm xuống dưới `58%` (hoặc đến mốc lịch và độ ẩm không vượt `HMAX`), `P01` tự động tưới và gọi `FEED WATER` sang `S01`.
   - Với `F01`: đặt `NMIN=49`, `CONC=6`, `VOLUME=1`, `NPK_RATIO=2:1:3`. Khi `N` trên `S01` giảm dưới `49`, `F01` tự động bón và gọi `FEED NPK` + `FEED WATER` sang `S01`.
   - Với `L01`: kết nối bằng mục `a` rồi đặt `WATT=150`, `SCHEDULE=06:00-10:00,22:00-02:00` để kiểm tra tự bật/tắt theo khung giờ giả lập (kể cả qua nửa đêm).
4. **Demo điều khiển trực tiếp & kiểm tra log:**
   - Dùng mục `f. Điều khiển trực tiếp` trên `P01` (`PUMP 1.5`), `F01` (`FERTILIZE`), `L01` (`LIGHT ON` / `LIGHT OFF`).
   - Dùng `d` (`DATA` / `HISTORY` trên `S01`, `STATUS` / `PARAMS` trên từng thiết bị) và `g` (`LOG`) để quan sát thay đổi thực tế.

---

## 3. Kiểm thử chịu tải (`src/tests/load/loadtest.c`)

### Cách chạy

```bash
# Chạy kịch bản mặc định (tự khởi tạo thiết bị P01 nội bộ trên 127.0.0.1):
#   - 32 client app_id riêng (kiểm tra giới hạn 16 app -> 16 OK, 16 trả 205)
#   - 16 -> 64 -> 100 client xoay vòng 16 app_id (kiểm tra giới hạn 64 socket)
#   - Kịch bản stream: gửi từng byte một & gửi 20 lệnh dính nhau
make loadtest

# Hoặc trỏ tới một device_sim đang chạy bên ngoài với tham số tùy chỉnh:
./build/tests/load/loadtest --host 127.0.0.1 --port 7002 --clients 100 --cmds 50
```

### Các chỉ số báo cáo của `loadtest`
- Số kết nối thành công (`100 OK`), bị từ chối bởi giới hạn ứng dụng (`205 TOO MANY APPS`), và bị từ chối/đóng bởi giới hạn socket (`SERVER_MAX_CLIENTS = 64`).
- Tổng số lệnh thành công / thất bại, thời gian thực thi (giây), thông lượng (`req/s`).
- Độ trễ từng yêu cầu: trung bình (`avg`), phân vị 95 (`p95`) và lớn nhất (`max`) tính theo `ms`.

Mỗi kịch bản mặc định khởi tạo một thiết bị mới. Các client đã xác thực giữ kết nối tới khi tất cả client thử kết nối xong, sau đó mới gửi lệnh. Như vậy ca quá giới hạn thực sự kiểm tra nhiều kết nối cùng lúc. Lệnh trả mã lỗi nếu không đạt số phiên, số phản hồi hoặc các điều kiện của ca stream. Khi test thiết bị ngoài, dùng một tiến trình thử nghiệm mới vì bài tải gửi `SET HMIN 30`.

---

## 4. Kết quả kiểm thử trên Ubuntu/WSL2

| Lệnh | Kết quả ghi nhận |
|---|---|
| `make test` | 208/208 ca đạt, gồm 169 unit test và 39 integration test |
| `make coverage-unit` | 3.116/3.410 dòng, đạt 91,38% |
| `make coverage` | 3.141/3.410 dòng, đạt 92,11% |
| `make loadtest` | Các kịch bản mặc định đạt. Ở mức 64 client, 3.200 lệnh thành công và 0 lệnh lỗi. |

Độ bao phủ được tính trên mã chương trình trong `src/`, loại trừ `src/tests/`. Xem [danh mục kiểm thử và mô tả từng ca](USE_CASE_VA_UNIT_TEST.md). Khi đo lại để báo cáo, ghi thông lượng và độ trễ từ cùng một lượt chạy vì các chỉ số này phụ thuộc vào máy và tải nền.

Với dữ liệu SQLite mới tạo, danh sách có bốn vườn và chín thiết bị. Quét UDP tìm thấy tám thiết bị vì `S03` đang ngắt kết nối. Các thao tác đã thử gồm đọc năm mục thông tin cảm biến liên tiếp, sửa nhiều tham số trong cùng menu và thêm nhiều thiết bị sau một lần quét.

### Giới hạn thiết kế cần lưu ý
1. **Giới hạn 64 kết nối TCP đồng thời (`SERVER_MAX_CLIENTS = 64`):** `server.c` dùng mảng `pollfd` cố định 64 client; kết nối thứ 65 trở lên sẽ bị đóng ngay và ghi log `WARN connection refused: client limit reached`.
2. **Giới hạn 16 ứng dụng xác thực đồng thời (`SESSION_MAX_APPS = 16`):** vượt quá 16 `app_id` khác nhau trên cùng thiết bị sẽ nhận `205 TOO MANY APPS` (không làm treo server).
3. **Hai lệnh `FEED NPK` + `FEED WATER` trên `FERT` không nguyên tử:** nếu mất kết nối sau `FEED NPK`, hệ thống ghi `WARN`, áp dụng cooldown 10 phút giả lập và không tự gửi lại để tránh bón trùng liều.
