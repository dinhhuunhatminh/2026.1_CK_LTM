# Hướng dẫn Demo & Kết quả Kiểm thử (Tuần 4)

Tài liệu này tổng hợp kịch bản chạy thử đầy đủ 4 loại thiết bị (`SENSOR`, `PUMP`, `FERT`, `LIGHT`) cùng `controller`, cách chạy kiểm thử chịu tải (`loadtest`), các kết quả đã ghi nhận và những giới hạn hiện tại của hệ thống.

---

## 1. Build hệ thống trên Ubuntu / WSL2

```bash
sudo apt update
sudo apt install build-essential gdb gcovr
make                # build build/device_sim và build/controller
make test           # chạy toàn bộ unit test và integration test
```

---

## 2. Kịch bản demo 4 thiết bị + Controller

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
   - Chọn `1. Quản lý vườn` → `3. Thêm vườn mới` (ví dụ: *Vườn Sân Thượng*, *Cà chua*, `25` m²).
   - Chọn `2. Quét thiết bị` → lần lượt thêm `S01`, `P01`, `F01`, `L01` vào vườn.
2. **Kết nối & Liên kết cảm biến:**
   - Chọn `3. Thiết bị trong vườn` → chọn `P01` → `a. Kết nối` (`1234`) → `e. Thiết lập thông số` → `5. Cảm biến liên kết SENSOR` → nhập `127.0.0.1`, cổng `7001`, mật khẩu `1234`.
   - Làm tương tự với `F01` → `a. Kết nối` (`1234`) → `e. Thiết lập thông số` → `7. Cảm biến liên kết SENSOR` → nhập `127.0.0.1`, cổng `7001`, mật khẩu `1234`.
3. **Demo tự động theo ngưỡng & lịch:**
   - Với `P01`: đặt `HMIN=58`, `HMAX=70`, `VOLUME=2`, `SCHEDULE=06:00,17:00`. Khi độ ẩm đất trên `S01` giảm xuống dưới `58%` (hoặc đến mốc lịch), `P01` tự động tưới và gọi `FEED WATER` sang `S01`.
   - Với `F01`: đặt `NMIN=49`, `CONC=6`, `VOLUME=1`, `NPK_RATIO=2:1:3`. Khi `N` trên `S01` giảm dưới `49`, `F01` tự động bón và gọi `FEED NPK` + `FEED WATER` sang `S01`.
   - Với `L01`: đặt `WATT=150`, `SCHEDULE=06:00-10:00,22:00-02:00` để kiểm tra tự bật/tắt theo khung giờ giả lập (kể cả qua nửa đêm).
4. **Demo điều khiển trực tiếp & kiểm tra log:**
   - Dùng mục `f. Điều khiển trực tiếp` trên `P01` (`PUMP 1.5`), `F01` (`FERTILIZE`), `L01` (`LIGHT ON` / `LIGHT OFF`).
   - Dùng `d` (`DATA` / `HISTORY` trên `S01`, `STATUS` / `PARAMS` trên từng thiết bị) và `g` (`LOG`) để quan sát thay đổi thực tế.

---

## 3. Kiểm thử chịu tải (`tests/load/loadtest.c`)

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

---

## 4. Trạng thái kiểm thử đã ghi nhận & Giới hạn hiện tại

### Kết quả đã chạy xác nhận
- Tại commit `c7e4522` (Ubuntu WSL): toàn bộ **193 test / 30 bộ test** đạt, gồm cả unit test và integration test cho `SENSOR`, `PUMP`, `FERT`, `LIGHT` (`dev_sensor` 100%, `dev_pump` 100%, `dev_fert` 100%, `dev_light` 100%).
- Tại môi trường Windows (`gcc` MinGW): `test_menu` đạt **4/4 test (63 phép kiểm)** bao gồm kịch bản đủ 4 loại thiết bị; `tests/integration/test_controller_device.c` và `tests/load/loadtest.c` đã kiểm tra cú pháp sạch (cần chạy thực thi trên Ubuntu WSL bằng `make test` và `make loadtest` để ghi nhận số liệu throughput/latency thực tế trên Linux).

### Giới hạn thiết kế cần lưu ý
1. **Giới hạn 64 kết nối TCP đồng thời (`SERVER_MAX_CLIENTS = 64`):** `server.c` dùng mảng `pollfd` cố định 64 client; kết nối thứ 65 trở lên sẽ bị đóng ngay và ghi log `WARN connection refused: client limit reached`.
2. **Giới hạn 16 ứng dụng xác thực đồng thời (`SESSION_MAX_APPS = 16`):** vượt quá 16 `app_id` khác nhau trên cùng thiết bị sẽ nhận `205 TOO MANY APPS` (không làm treo server).
3. **Hai lệnh `FEED NPK` + `FEED WATER` trên `FERT` không nguyên tử:** nếu mất kết nối sau `FEED NPK`, hệ thống ghi `WARN`, áp dụng cooldown 10 phút giả lập và không tự gửi lại để tránh bón trùng liều.
