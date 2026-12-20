# Hệ thống mô phỏng chăm sóc vườn cây tự động

Đồ án cuối kỳ môn **Thực hành Lập trình mạng (IT4062)**, viết bằng **C** (C11, POSIX) với Socket API, chạy trên Linux/WSL.

Ứng dụng gồm hai chương trình giao tiếp qua socket:

- **`device_sim`**: mô phỏng một thiết bị (cảm biến môi trường, bộ tưới nước, bộ bón phân NPK, đèn quang hợp). Mỗi thiết bị là một process có ID riêng.
- **`controller`**: ứng dụng điều khiển cho người dùng. Quản lý vườn, quét thiết bị, kết nối, đặt thông số, điều khiển.

Đề bài chi tiết: [De_bai.md](De_bai.md). Thiết kế và giao thức: [DESIGN.md](DESIGN.md).

## Chạy nhanh trên Ubuntu hoặc WSL

Mở terminal trong thư mục chứa `Makefile` và `demo.sh`. Cài các công cụ sau một lần trên máy mới.

```bash
sudo apt update
sudo apt install build-essential libsqlite3-dev python3 util-linux
```

Để biên dịch, khởi động tám thiết bị và mở controller trong cùng một terminal, chạy

```bash
bash demo.sh
```

**Thử đọc độ ẩm lần đầu** trên dữ liệu mẫu

1. Tại **Quản lý vườn**, chọn `1` để xem bốn vườn. Chọn `6` rồi nhập ID `1` để vào `Vuon Demo`.
2. Chọn `3` để mở danh sách thiết bị. Chọn cảm biến `S01`, bấm `a` và nhập mật khẩu ban đầu `1234`.
3. Bấm `d` rồi `4` để đọc độ ẩm và N/P/K. Bấm `5` ngay trong menu này để xem lịch sử đo.
4. Bấm `0` để lùi từng cấp. Bấm `0` tại **Quản lý vườn** để thoát và dừng các thiết bị do script mở.

Lần đầu, script nạp [dữ liệu mẫu](docs/DU_LIEU_DEMO.sql) vào `data/demo.sqlite3`. Các lần sau sẽ dùng lại dữ liệu đã sửa. Để thử lại từ đầu, thoát phiên đang chạy rồi dùng tên tệp mới, ví dụ `bash demo.sh data/kiem-thu-moi.sqlite3`.

## Tài liệu

| Mục đích | Tài liệu |
|---|---|
| Chạy chương trình, hiểu menu và xử lý lỗi | [Hướng dẫn sử dụng](docs/HUONG_DAN_SU_DUNG.md) |
| Thử từng chức năng và đối chiếu kết quả | [Kịch bản kiểm thử](docs/KICH_BAN_KIEM_THU.md) |
| Tra cứu 26 use case và 169 ca unit test | [Use case và unit test](docs/USE_CASE_VA_UNIT_TEST.md) |
| Xem kết quả kiểm thử, độ bao phủ và giới hạn tải | [Demo và kiểm thử](docs/DEMO_VA_KIEM_THU.md) |
| Ôn phần mạng và lần theo luồng xử lý | [Kiến thức báo cáo](docs/KIEN_THUC_BAO_CAO.md) |

## Biên dịch và kiểm thử

```bash
make                # build device_sim, controller
make test           # chạy unit test + integration test
make coverage-unit  # coverage riêng unit test > 90%
make coverage       # coverage tổng -> build/coverage/lines.txt
make loadtest       # chạy bài test chịu tải
```

## Chạy thủ công và thử giao thức

Dùng cách này khi cần dừng riêng từng thiết bị. Chạy `make` trước, sau đó mở mỗi lệnh trong một terminal riêng. Chế độ này dùng tệp trạng thái riêng và cổng TCP 7001–7004. Cách liên kết bơm và bộ bón phân với cảm biến có trong [hướng dẫn chạy thủ công](docs/HUONG_DAN_SU_DUNG.md#3-thử-các-thiết-bị-khác).

```bash
./build/device_sim --type sensor --id S01 --port 7001 --password 1234
./build/device_sim --type pump   --id P01 --port 7002 --password 1234
./build/device_sim --type fert   --id F01 --port 7003 --password 1234
./build/device_sim --type light  --id L01 --port 7004 --password 1234
./build/controller
```

Nếu đã cài `netcat-openbsd`, có thể thử giao thức bằng `nc 127.0.0.1 7002`, ví dụ:

```
CONNECT 9f3a1c0b7d2e4a58 1234
<token nhận được> INFO
```

Một số tham số của `device_sim`: `--type --id --port` (bắt buộc), `--password` (bắt buộc ở lần chạy đầu), `--timescale`, `--state-dir`, `--log-dir`, `--bind`, `--scan-port`. Chạy `./build/device_sim --help` để xem chi tiết. Mật khẩu đã đổi được lưu trong `data/<ID>.state`, log ghi ở `logs/<ID>.log` (giờ UTC).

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
mật khẩu liên kết nằm trong tệp trạng thái hoặc SQLite tùy cách chạy. PARAMS và log không hiển thị mật khẩu.

Bộ bón phân đã hỗ trợ `SET NMIN/PMIN/KMIN/CONC/VOLUME/NPK_RATIO/SENSOR`
và `FERTILIZE`. Sau CONNECT tới F01, có thể chạy:

```text
<token> SET SENSOR 127.0.0.1 7001 1234
<token> SET NMIN 55
<token> SET CONC 6
<token> SET VOLUME 1
<token> SET NPK_RATIO 2:1:3
<token> FERTILIZE
<token> STATUS
```

FERT tự đọc N/P/K qua TCP kể cả khi controller tắt; bón khi một chỉ số thấp hơn
ngưỡng tương ứng. Mỗi lần thử cấp phân bắt đầu cooldown 10 phút giả lập;
bón trực tiếp bỏ qua điều kiện/ngưỡng/cooldown và bắt đầu lại cooldown tự động.
Mỗi tick đọc + cấp NPK + cấp nước có deadline tổng 1 giây thật.
Hai lệnh cấp không nguyên tử: chỉ gửi nước sau khi NPK được xác nhận.
Nếu mất phản hồi hoặc bị từ chối, ghi WARN và không tự gửi lại liều;
`STATUS` có `npk_code`/`water_code` (0 = chưa gửi ở lần thử gần nhất),
tổng từng chất/nước đã xác nhận và `last_attempt` dùng để tính cooldown.
Mẫu N/P/K hiển thị là mẫu đọc gần nhất, có thể cũ khi cảm biến mất kết nối.
Lượng cấp chỉ xuất hiện ở DATA cảm biến từ mẫu đo kế tiếp.
Cấu hình và app_id được lưu qua restart; tổng lượng/cooldown là trạng thái trong RAM,
được đặt lại khi khởi động. Không trả mật khẩu cảm biến qua PARAMS hoặc log.

Đèn quang hợp đã hỗ trợ `SET WATT <0..400>`,
`SET SCHEDULE <HH:MM-HH:MM[,...]|NONE>` và `LIGHT ON|OFF`. Ví dụ sau CONNECT:

```text
<token> SET WATT 150
<token> SET SCHEDULE 06:00-10:00,22:00-02:00
<token> LIGHT ON
<token> STATUS
```

Lịch dùng giờ giả lập UTC, tối đa 8 khung; thời điểm bắt đầu được tính vào khung,
thời điểm kết thúc không tính. Cho phép qua nửa đêm và chồng nhau; đầu bằng cuối
hoặc khung trùng bị từ chối. `NONE` tắt theo lịch. Điều khiển trực tiếp ghi đè tới
mốc đầu/cuối kế tiếp của bất kỳ khung nào; nếu `NONE` thì giữ tới khi đổi lịch,
đổi nguồn hoặc khởi động lại. Đổi lịch hủy override và áp dụng ngay; đổi WATT giữ
override. `POWER OFF` tắt đèn và hủy override, `POWER ON` áp dụng lịch hiện tại.
Lặp lại POWER với cùng trạng thái không hủy override. Sau restart chỉ nạp công suất
và lịch, không phục hồi override. WATT=0 hợp lệ, kể cả trạng thái LIGHT ON.
`STATUS` trả `power`, `light`, `watt`, `override`, `until` (-1 khi không có hạn).
Server vẫn chạy lịch khi controller tắt; bước nhảy thời gian áp dụng trạng thái đích,
không phát lại các lần bật/tắt đã qua. Log ghi khi trạng thái tự động đổi và khi
người dùng cấu hình/điều khiển.

## Đọc mã nguồn từ đâu

| Muốn hiểu phần nào | Mở file này |
|---|---|
| Người dùng chọn thao tác ở đâu | [menu.c](src/menu.c), hàm `menu_run()`. Các menu con ở `menu_gardens.c`, `menu_devices.c` và `menu_settings.c`. |
| Cách tìm thiết bị trong mạng | [discovery.c](src/discovery.c), gửi quét UDP và nhận danh sách. |
| Cách gửi lệnh và nhận dữ liệu | [client.c](src/client.c), kết nối TCP, lấy token và gửi lệnh. |
| Server phục vụ nhiều client thế nào | [server.c](src/server.c) dùng `poll()`, rồi chuyển dòng nhận được cho [device.c](src/device.c) để xác thực và xử lý lệnh. |
| Thiết bị tự động chạy thế nào | [sensor.c](src/sensor.c), [pump.c](src/pump.c), [fertilizer.c](src/fertilizer.c), [light.c](src/light.c). Bơm và bộ bón phân dùng [sensor_link.c](src/sensor_link.c) để hỏi cảm biến. |
| Cú pháp và ranh giới thông điệp | [protocol.c](src/protocol.c) ghép dòng. [protocol_commands.c](src/protocol_commands.c) đọc lệnh, [protocol_messages.c](src/protocol_messages.c) đọc và tạo phản hồi. |
| Lưu cấu hình và phiên | [garden.c](src/garden.c) quản lý vườn trong bộ nhớ. [garden_store.c](src/garden_store.c) lưu vườn và ID ứng dụng; [device_state.c](src/device_state.c) lưu cấu hình thiết bị; [session.c](src/session.c) giữ phiên xác thực. |

Khi bảo vệ phần mạng, bắt đầu từ `client.c → server.c`. Khi minh họa đọc cảm biến, đi tiếp `device.c → sensor.c`.

Toàn bộ mã C nằm trong `src/`; test nằm ở `src/tests/{unit,integration,load}/`. Các header dùng chung nằm trong `include/`, tài liệu trong `docs/` và đầu ra biên dịch trong `build/`.

Phần lưu trữ SQLite nằm trong [sqlite_store.c](src/sqlite_store.c). Script [demo.sh](demo.sh) khởi động các tiến trình dùng chung một cơ sở dữ liệu.

## Thành viên và phân công

| Thành viên | MSSV | Phụ trách |
|---|---|---|
| Đinh Hữu Nhật Minh | 20235778 | Thiết bị mô phỏng, xử lý truyền dòng và kiểm thử phía thiết bị |
| Lại Việt Cường | 20235666 | Controller, giao thức, tiện ích mạng và kiểm thử chịu tải |
