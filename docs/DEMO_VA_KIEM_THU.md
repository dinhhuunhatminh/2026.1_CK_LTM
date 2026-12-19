# Hướng dẫn Demo & Kết quả Kiểm thử (Tuần 4)

Tài liệu này tổng hợp cách demo bốn thiết bị cùng controller dòng lệnh và cách đọc số liệu chịu tải. Xem thêm [kịch bản kiểm thử chi tiết](KICH_BAN_KIEM_THU.md) và [kiến thức để báo cáo](KIEN_THUC_BAO_CAO.md).

---

## 1. Build hệ thống trên Ubuntu / WSL2

```bash
sudo apt update
sudo apt install build-essential python3
make                # build build/device_sim và build/controller
make test           # chạy toàn bộ unit test và integration test
make coverage-unit  # chỉ chạy unit test và yêu cầu coverage dòng > 90%
make coverage       # đo coverage dòng của unit + integration trong build/coverage/lines.txt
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

## 4. Trạng thái kiểm thử đã ghi nhận & Giới hạn hiện tại

### Kết quả nghiệm thu trên Ubuntu/WSL2

- **205 test đạt**, gồm 166 unit test và 39 integration test. Unit test mới thay socket thật bằng phản hồi có kiểm soát để thử từng nhánh xử lý, còn integration test dùng TCP/UDP thật trên loopback.
- **Coverage dòng riêng unit test đạt 91,71%** (2.952/3.219 dòng mã chương trình trong `src/`). Lượt `make coverage` chạy cả unit và integration test đạt **92,70%** (2.984/3.219 dòng). Mẫu số gồm các file chương trình đã biên dịch, kể cả file chưa có dòng được chạy. Mã test trong `src/tests/` nằm ngoài phép đo.
- Demo bằng hai chương trình đã biên dịch xác nhận controller tìm thấy `S01` qua UDP, kết nối qua TCP và đọc `DATA` thấy độ ẩm ban đầu 60% và N/P/K đều 50. Lượt này dùng unicast loopback để cố định môi trường.
- **Loadtest đạt** với 50 lệnh mỗi client đã xác thực. Gửi từng byte nhận đủ **1/1** phản hồi; gửi gộp nhận đủ **20/20** phản hồi.

| Kịch bản | Kết nối thành công | Bị từ chối | Lệnh thành công / lỗi | Yêu cầu/giây | p95 | Chậm nhất |
|---|---:|---|---:|---:|---:|---:|
| 32 app ID khác nhau | 16 | 16 mã `205` | 800 / 0 | 35.478 | 1 ms | 2 ms |
| 16 client | 16 | 0 | 800 / 0 | 51.000 | 1 ms | 1 ms |
| 64 client | 64 | 0 | 3.200 / 0 | 31.086 | 2 ms | 42 ms |
| 100 client | 64 | 36 kết nối | 3.200 / 0 | 48.000 | 2 ms | 3 ms |

Đây là số liệu tham khảo của lượt nghiệm thu trên loopback WSL2 trước khi gom lại mã nguồn. Lượt kiểm tra sau khi gom mã vẫn chấp nhận đủ 64 kết nối ở mức 64 và từ chối 36 kết nối ở mức 100, với 3.200 lệnh thành công và 0 lệnh lỗi ở mỗi mức. Công cụ tính thông lượng từ số CONNECT và số lệnh thành công chia cho thời gian toàn lượt. Độ trễ tính trên các yêu cầu thành công, gồm cả CONNECT. Kết quả có thể thay đổi theo máy và tải nền.

### Giới hạn thiết kế cần lưu ý
1. **Giới hạn 64 kết nối TCP đồng thời (`SERVER_MAX_CLIENTS = 64`):** `server.c` dùng mảng `pollfd` cố định 64 client; kết nối thứ 65 trở lên sẽ bị đóng ngay và ghi log `WARN connection refused: client limit reached`.
2. **Giới hạn 16 ứng dụng xác thực đồng thời (`SESSION_MAX_APPS = 16`):** vượt quá 16 `app_id` khác nhau trên cùng thiết bị sẽ nhận `205 TOO MANY APPS` (không làm treo server).
3. **Hai lệnh `FEED NPK` + `FEED WATER` trên `FERT` không nguyên tử:** nếu mất kết nối sau `FEED NPK`, hệ thống ghi `WARN`, áp dụng cooldown 10 phút giả lập và không tự gửi lại để tránh bón trùng liều.
