# Hệ thống mô phỏng chăm sóc vườn cây tự động

Đồ án cuối kỳ môn **Thực hành Lập trình mạng (IT4062)**, viết bằng **C** (C11, POSIX) với Socket API, chạy trên Linux/WSL.

Ứng dụng gồm hai chương trình giao tiếp qua socket:

- **`device_sim`**: mô phỏng một thiết bị (cảm biến môi trường, bộ tưới nước, bộ bón phân NPK, đèn quang hợp). Mỗi thiết bị là một process có ID riêng.
- **`controller`**: ứng dụng điều khiển cho người dùng. Quản lý vườn, quét thiết bị, kết nối, đặt thông số, điều khiển.

Đề bài chi tiết: [De_bai.md](De_bai.md). Thiết kế và giao thức: [DESIGN.md](DESIGN.md).

## Thành viên

| Họ tên | MSSV | Phụ trách |
|---|---|---|
| Đinh Hữu Nhật Minh | 20235778 | Phía thiết bị (`device_sim`), các module nền tảng trong `common` |
| Lại Việt Cường | _(điền)_ | Phía controller (`appid`, `garden`, `scan`, `client`, menu CLI), `proto`, `netutil` |

## Yêu cầu môi trường

- Ubuntu (WSL2 trên Windows hoặc Linux thật)
- `gcc`, `make`, `gdb`, `gcovr` (đo coverage)

```bash
sudo apt update
sudo apt install build-essential gdb gcovr
```

## Build và chạy

> Chạy trong WSL/Ubuntu. `make` và `make test` dùng được ngay, tạo cả hai chương trình `build/device_sim` và `build/controller`.

```bash
make                # build device_sim, controller
make test           # chạy unit test + integration test
make coverage       # báo cáo coverage -> build/coverage/index.html
make loadtest       # chạy bài test chịu tải
```

Chạy thử bốn thiết bị và controller (mỗi lệnh một terminal):

```bash
./build/device_sim --type sensor --id S01 --port 7001 --password 1234
./build/device_sim --type pump   --id P01 --port 7002 --password 1234
./build/device_sim --type fert   --id F01 --port 7003 --password 1234
./build/device_sim --type light  --id L01 --port 7004 --password 1234
./build/controller
```

Có thể thử giao thức thủ công bằng `nc 127.0.0.1 7002`, ví dụ:

```
CONNECT 9f3a1c0b7d2e4a58 1234
<token nhận được> INFO
```

Tham số của `device_sim`: `--type --id --port` (bắt buộc), `--password` (bắt buộc ở lần chạy đầu), `--timescale`, `--state-dir`, `--log-dir`, `--bind`, `--scan-port`. Chạy `./build/device_sim --help` để xem chi tiết. Mật khẩu đã đổi được lưu trong `data/<ID>.state`, log ghi ở `logs/<ID>.log` (giờ UTC).

Cảm biến đã hỗ trợ `SET INTERVAL <1..1440>`, `DATA`, `HISTORY [n]`,
`FEED WATER <lít>` và `FEED NPK <N> <P> <K>` (đặt token trước mỗi lệnh).
Chu kỳ mặc định 5 phút được lưu qua lần khởi động lại. Cảm biến tự đo và ghi log
kể cả không có controller; dùng `--timescale 600` để 5 phút giả lập bằng 0,5 giây thật.
`DATA`/`STATUS` trả mẫu đo gần nhất; lượng nước/phân mới cấp xuất hiện từ mẫu kế tiếp.
Lõi giữ 256 mẫu; `HISTORY` mặc định 20 và giới hạn 100 mẫu mới nhất/phản hồi,
theo thứ tự cũ đến mới để tương thích bộ đọc của controller.
`POWER OFF` tạm dừng mô phỏng đất và đo; `POWER ON` bắt đầu chu kỳ mới,
giữ lịch sử cũ và không tạo mẫu cho khoảng thời gian tắt.

Bơm tưới đã hỗ trợ `SET HMIN/HMAX/SCHEDULE/VOLUME/SENSOR` và `PUMP <lít>`.
Ví dụ sau khi CONNECT vào bơm (thay `<token>` bằng token trả về):

```text
<token> SET SENSOR 127.0.0.1 7001 1234
<token> SET SCHEDULE 06:00,17:00
<token> SET HMIN 30
<token> SET HMAX 70
<token> SET VOLUME 2
<token> PUMP 1.5
```

Bơm tự đọc cảm biến qua TCP khi controller tắt; tưới khi độ ẩm dưới HMIN hoặc
đến giờ trong lịch và độ ẩm không vượt HMAX. Mỗi mốc lịch chỉ xét một lần/ngày UTC;
`SET SCHEDULE NONE` bỏ lịch nhưng vẫn giữ cơ chế HMIN. Giữa hai lần tự động cần
ít nhất 10 phút giả lập; tưới trực tiếp bỏ qua điều kiện này và bắt đầu lại cooldown
cho lần tự động tiếp theo. `POWER OFF` dừng tưới, bật lại không tưới bù lịch đã qua.
Một tick tự động (đọc + cấp nước) có tổng hạn chờ 1 giây thật. Nếu không xác nhận
được phản hồi cấp nước, bơm ghi WARN, áp dụng cooldown và không tự gửi lại lệnh.
`STATUS` có độ ẩm gần nhất, mã phản hồi cảm biến, tổng lít đã xác nhận và mốc tưới/
thử tưới gần nhất (kể cả lần chưa xác nhận, dùng để tính cooldown).
Địa chỉ cảm biến phải là IPv4 dạng số. Cấu hình và app_id riêng của bơm được lưu bền;
mật khẩu cảm biến chỉ lưu trong file state quyền 0600, không trả qua PARAMS hoặc log.

## Cấu trúc thư mục

```
include/   header của các module
src/common/      linebuf, proto, netutil, simclock, log, util
src/device/      main, options, server poll(), device, session, store, dev_sensor/pump/fert/light
src/controller/  menu CLI, garden, scan, client, appid
tests/unit/ tests/integration/ tests/load/
docs/      báo cáo, slide, test case
```

## Tiến độ

Tuần 4: đã bổ sung lõi bón phân NPK thuần (`dev_fert`) và unit test:
kiểm tra cấu hình, tính lượng phân/nước, ngưỡng N/P/K và cooldown 10 phút giả lập.
Phần tích hợp FERT với cảm biến và server sẽ thực hiện ở commit tiếp theo;
hiện các lệnh riêng của FERT vẫn chưa hoạt động trên `device_sim`.

- [x] Thiết kế kiến trúc và giao thức
- [x] Khung dự án, Makefile, framework test
- [x] Module `common` (linebuf, proto, util, simclock, log, netutil)
- [ ] Phía thiết bị (đã xong: `session`, `store`, `device` + `server` poll, cảm biến `dev_sensor` và bơm `dev_pump` đã tích hợp; còn `dev_fert`, `dev_light`)
- [x] Phía controller (`appid`, `garden`, `scan`, `client`, menu CLI quản lý vườn, quét/kết nối và thiết lập/điều khiển thiết bị)
- [ ] Integration test, test chịu tải
- [ ] Báo cáo, slide
