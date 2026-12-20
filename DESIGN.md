# Tài liệu thiết kế – Hệ thống mô phỏng chăm sóc vườn cây tự động

Tài liệu mô tả hai chương trình C11 trên Ubuntu/WSL và giao thức giữa chúng. Xem [hướng dẫn chạy](README.md) và [đề bài](De_bai.md).

---

## 1. Tổng quan

Hệ thống gồm hai loại chương trình, giao tiếp qua socket theo mô hình client–server:

| Chương trình | Vai trò | Binary |
|---|---|---|
| **Device simulator** | Mô phỏng 1 thiết bị (cảm biến / bơm tưới / bón phân / đèn). Chạy mỗi thiết bị là **một process riêng**, có ID riêng. | `build/device_sim` |
| **Controller** | Ứng dụng điều khiển của người dùng: quản lý vườn, quét, kết nối, điều khiển thiết bị. | `build/controller` |

```
                 UDP broadcast :9999  (SCAN)
  ┌────────────┐ ───────────────────────────────►  ┌───────────────┐
  │            │ ◄───────────────────────────────  │ device_sim    │ sensor  S01  tcp:7001
  │ controller │        DEVICE <id> <type> <port>  ├───────────────┤
  │            │                                   │ device_sim    │ pump    P01  tcp:7002
  │ (CLI menu) │ ═══════ TCP, giao thức text ════► ├───────────────┤
  │            │   CONNECT / SET / DATA / PUMP ...  │ device_sim    │ fert    F01  tcp:7003
  └────────────┘                                   ├───────────────┤
                                                   │ device_sim    │ light   L01  tcp:7004
                                                   └───────────────┘
       bơm / bón phân ──(TCP, như một client)──► cảm biến   (hỏi độ ẩm/NPK, báo lượng nước/phân đã cấp)
```

### Quyết định thiết kế chính (và lý do)

| # | Quyết định | Lý do |
|---|---|---|
| D1 | **Quét thiết bị bằng UDP broadcast**, kết nối/điều khiển bằng **TCP** | Khớp đề ("lắng nghe thông điệp quét"), khớp chương 2 giáo trình (UDP sender/receiver + TCP server/client). |
| D2 | **Giao thức text, mỗi lệnh một dòng kết thúc `\n`** | Theo mẫu chat protocol ở mục 4.3 giáo trình; dễ debug bằng `nc`; dễ viết unit test. |
| D3 | Server dùng **một luồng + `poll()`** (event loop), không fork/thread | Một vòng lặp xử lý được UDP scan, TCP accept, TCP client, và timer (lịch tưới, chu kỳ cảm biến). Không cần khóa. Giáo trình mục 3.5 (multiplexing). |
| D4 | **Mọi lệnh sau khi kết nối đều mang token**: `<token> <LỆNH> ...` | Đề yêu cầu token gắn với ID ứng dụng để quản lý ứng dụng đã xác thực. Mang token mỗi lệnh → client có thể ngắt và nối lại TCP mà không phải đăng nhập lại. |
| D5 | **Tách logic thuần khỏi I/O** (parser, auth, lịch, quy tắc tưới/bón/đèn nhận thời gian & dữ liệu qua tham số) | Để đạt coverage > 90% bằng unit test không cần socket. Phần socket mỏng, được phủ bằng integration test trên loopback. |
| D6 | **Đồng hồ giả lập có hệ số tăng tốc** (`--timescale`) | Lịch "tưới 6:00 sáng", chu kỳ T phút... không thể chờ thật khi test. Test và demo chạy nhanh 60×–3600×. |
| D7 | **Bơm/bón phân tự hỏi cảm biến qua TCP** (như một client bình thường), cảm biến mô phỏng đất | Hệ thống phải tự động chạy kể cả khi controller tắt. Đóng được vòng lặp mô phỏng: khô → tưới → ẩm lên. |
| D8 | Cấu hình lưu bằng tệp hoặc SQLite. Bảng phiên xác thực của thiết bị nằm trong RAM. Mỗi thiết bị ghi nhật ký riêng. | Đổi mật khẩu phải bền qua lần khởi động lại; yêu cầu "ghi log trên mỗi thiết bị". |

---

## 2. Cấu trúc thư mục

```text
FinalProject/
├── src/
│   ├── controller_main.c, menu*.c          # khởi động controller và các menu CLI
│   ├── client.c, discovery.c               # TCP client và quét UDP
│   ├── server.c, device_main.c              # vòng poll, khởi động device_sim
│   ├── device.c, device_runtime.c           # điều phối và chạy theo thời gian
│   ├── options.c, device_state.c, session.c # tham số, cấu hình và phiên xác thực
│   ├── sensor.c, pump.c, fertilizer.c, light.c
│   ├── protocol*.c, network.c, sensor_link.c # giao thức, socket và liên kết cảm biến
│   ├── garden.c, garden_store.c             # thao tác với vườn và lưu dữ liệu
│   ├── sqlite_store.c                      # lưu trữ SQLite khi dùng --db
│   ├── support.c, runtime.c                # dữ liệu đầu vào, đồng hồ và nhật ký
│   └── tests/                              # unit, integration và chịu tải
├── include/                               # header theo nhóm chức năng
├── docs/                                  # demo, kiểm thử và báo cáo
└── Makefile
```

Luồng điều khiển bắt đầu ở `menu_run()` trong `menu.c`, rồi đi qua `client.c` để gửi lệnh. Phía thiết bị, `server_step()` trong `server.c` đọc dữ liệu qua socket và gọi `device_handle_line()` trong `device.c`. Bộ điều phối xử lý các lệnh chung rồi gọi file của loại thiết bị tương ứng. Hàm tính ngưỡng, lịch và trạng thái vẫn nhận thời gian hoặc dữ liệu qua tham số để kiểm thử riêng.

---

## 3. Giao thức

### 3.1. Quy ước chung

- Văn bản ASCII, **mỗi thông điệp một dòng**, kết thúc bằng `\n` (chấp nhận `\r\n`). Tối đa **512 byte/dòng**; dài hơn → `202 BAD ARGUMENT` và bỏ phần thừa đến khi gặp `\n`.
- Các trường cách nhau **một dấu cách**. Mật khẩu / ID / token **không chứa khoảng trắng**.
- Số thực dùng dấu chấm (`12.5`), giờ dùng `HH:MM` 24 giờ.
- **ID thiết bị**: 1–16 ký tự `[A-Za-z0-9_-]`, duy nhất trong hệ thống (cấu hình lúc khởi động). **ID ứng dụng (controller)**: 16 ký tự hex ngẫu nhiên, sinh lần chạy đầu và lưu trong tệp hoặc SQLite.
- **Token**: 16 ký tự hex, lấy từ `/dev/urandom`.

### 3.2. Xử lý truyền dòng (TCP stream)

TCP là dòng byte, không giữ ranh giới thông điệp: một `recv()` có thể trả nửa dòng, hoặc nhiều dòng dính nhau. Mỗi kết nối có một `linebuf`:

```
recv() → append vào buf → lặp: tìm '\n' → cắt ra 1 dòng → xử lý → dịch phần còn lại lên đầu
```

Gửi dùng `net_send_all()` (lặp đến khi gửi đủ, xử lý `EINTR`/gửi một phần, dùng `MSG_NOSIGNAL`). Đây là phần "Xử lý truyền dòng" và được unit test với các ca: nửa dòng, nhiều dòng một lần, dòng quá dài, `\r\n`, byte rỗng.

### 3.3. Quét thiết bị (UDP, cổng 9999)

Mọi device bind UDP `:9999` với `SO_REUSEADDR` để nhiều thiết bị cùng máy cùng nghe.

```
controller → broadcast :  SCAN <app_id>\n
device     → unicast về : DEVICE <device_id> <type> <tcp_port>\n
```

`type` ∈ `SENSOR | PUMP | FERT | LIGHT`. Thông điệp sai định dạng bị bỏ qua (không trả lời).
Controller gom phản hồi trong **2 giây**, hiển thị loại + ID, người dùng chọn thêm vào vườn.

Mặc định controller gửi broadcast đến `255.255.255.255:9999`. Khi thử một cảm biến, có thể dùng unicast `127.0.0.1:9999`. Nếu nhiều thiết bị cùng nghe một cổng, bản tin unicast có thể chỉ đến một thiết bị. [demo.sh](demo.sh) dùng broadcast trên loopback `127.255.255.255:19999` để quét các thiết bị mẫu trên cùng máy.

### 3.4. Kết nối & xác thực (TCP)

```
C: CONNECT <app_id> <password>
S: 100 OK <token> <device_id> <type> <version>      (đúng mật khẩu)
S: 200 BAD PASSWORD                                  (sai mật khẩu)
```

- Thiết bị tạo token ngẫu nhiên, lưu `app_id → token`. Nếu `app_id` đã có token thì **cấp lại token cũ** (kết nối lại không làm mất phiên).
- Tối đa **16 ứng dụng** xác thực đồng thời/thiết bị; vượt quá → `205 TOO MANY APPS`.
- Sai mật khẩu liên tiếp **5 lần** từ cùng `app_id` → khóa 30 giây (giả lập thời gian), trả `206 LOCKED`. (Chống dò mật khẩu.)
- Mọi lệnh khác dạng: `<token> <LỆNH> [tham số...]`. Token sai/thiếu → `201 BAD TOKEN`. Đổi mật khẩu thành công sẽ **thu hồi mọi token khác** (trừ phiên đang đổi).

### 3.5. Phản hồi

`<mã> <TEXT> [dữ liệu dạng key=value ...]\n`

| Mã | Ý nghĩa |
|---|---|
| 100 | OK |
| 150 | Dòng đầu là `150 LOG <N>` hoặc `150 HISTORY <N>`, theo sau là N dòng dữ liệu |
| 200 | BAD PASSWORD |
| 201 | BAD TOKEN |
| 202 | BAD ARGUMENT (thiếu / sai kiểu / ngoài khoảng cho phép) |
| 203 | UNSUPPORTED (lệnh không áp dụng cho loại thiết bị này) |
| 204 | DEVICE OFF (thiết bị đang tắt, không nhận lệnh vận hành) |
| 205 | TOO MANY APPS |
| 206 | LOCKED |
| 300 | UNKNOWN COMMAND |
| 999 | UNKNOWN ERROR |

### 3.6. Bảng lệnh

**Lệnh chung (mọi loại thiết bị)**

| Lệnh | Tác dụng | Phản hồi thành công |
|---|---|---|
| `INFO` | Thông tin thiết bị | `100 OK id=.. type=.. version=.. uptime=..` |
| `STATUS` | Trạng thái hiện tại | `100 OK power=ON\|OFF ...` (tuỳ loại) |
| `PARAMS` | Toàn bộ tham số đang cài | `100 OK k1=v1 k2=v2 ...` |
| `POWER ON\|OFF` | Bật/tắt thiết bị | `100 OK` |
| `PASSWD <cũ> <mới>` | Đổi mật khẩu (mới: 4–32 ký tự) | `100 OK` / `200 BAD PASSWORD` |
| `LOG [n]` | n dòng log gần nhất (mặc định 20) | `150 LOG <N>` + N dòng |

**Cảm biến (`SENSOR`)**

| Lệnh | Tác dụng |
|---|---|
| `SET INTERVAL <T>` | Chu kỳ ghi dữ liệu T phút (1–1440) |
| `DATA` | Lần đo mới nhất: `100 OK ts=.. moisture=.. N=.. P=.. K=..` |
| `HISTORY [n]` | n lần đo gần nhất (`150 HISTORY <N>` + dòng) |
| `FEED WATER <lít>` | *(do bơm gọi)* cộng nước vào đất |
| `FEED NPK <gam_N> <gam_P> <gam_K>` | *(do bộ bón phân gọi)* cộng dinh dưỡng vào đất |

SENSOR đã triển khai: `HISTORY` mặc định 20 mẫu, giới hạn tối đa 100 mẫu mỗi phản hồi
để tương thích `CLIENT_MAX_MULTI_LINES=100`; vòng đệm nội bộ vẫn giữ 256 mẫu.
`DATA` và dữ liệu trong `STATUS` là mẫu đo gần nhất, không thay đổi ngay khi `FEED`.
`SET INTERVAL` lưu bền và bắt đầu chu kỳ mới từ thời điểm đặt; lần đo đầu được tạo
khi khởi tạo thiết bị. `POWER OFF` tạm dừng cả mô hình đất và việc đo; `POWER ON`
giữ lịch sử và bắt đầu chu kỳ mới, không tạo mẫu bù trong khoảng thời gian tắt.

**Bộ tưới (`PUMP`)**

| Lệnh | Tác dụng |
|---|---|
| `SET HMAX <%>` , `SET HMIN <%>` | Ngưỡng độ ẩm (ràng buộc `0 ≤ Hmin < Hmax ≤ 100`) |
| `SET SCHEDULE <HH:MM[,HH:MM...]\|NONE>` | Các giờ tưới cố định trong ngày |
| `SET VOLUME <lít>` | Lượng nước mỗi lần tưới |
| `SET SENSOR <host> <port> <mật_khẩu>` | Cảm biến để đọc độ ẩm |
| `PUMP <lít>` | **Điều khiển trực tiếp**: tưới ngay, không phụ thuộc lịch/ngưỡng |

**Bộ bón phân (`FERT`)**

| Lệnh | Tác dụng |
|---|---|
| `SET NMIN <v>` , `SET PMIN <v>` , `SET KMIN <v>` | Ngưỡng dinh dưỡng |
| `SET CONC <C>` | Nồng độ phân hòa nước, gam/lít |
| `SET VOLUME <V>` | Lượng nước tưới kèm, lít |
| `SET NPK_RATIO <n>:<p>:<k>` | Tỉ lệ N:P:K trong phân (mặc định 1:1:1) |
| `SET SENSOR <host> <port> <mật_khẩu>` | Cảm biến để đọc NPK |
| `FERTILIZE` | **Điều khiển trực tiếp**: bón ngay một lần |

**Đèn quang hợp (`LIGHT`)**

| Lệnh | Tác dụng |
|---|---|
| `SET WATT <P>` | Công suất phát sáng (0–400 W) |
| `SET SCHEDULE <HH:MM-HH:MM[,...]\|NONE>` | Khung giờ bật (cho phép qua nửa đêm, vd `22:00-02:00`) |
| `LIGHT ON\|OFF` | **Điều khiển trực tiếp**, ghi đè lịch cho tới mốc lịch tiếp theo |

### 3.7. Ví dụ một phiên

```
C: CONNECT 9f3a1c0b7d2e4a58 1234
S: 100 OK 5b1e77a09c3d4f21 P01 PUMP 1.0
C: 5b1e77a09c3d4f21 SET HMIN 30
S: 100 OK
C: 5b1e77a09c3d4f21 SET SCHEDULE 06:00,17:30
S: 100 OK
C: 5b1e77a09c3d4f21 PUMP 2.5
S: 100 OK watered=2.500
C: 5b1e77a09c3d4f21 SET HMIN 120
S: 202 BAD ARGUMENT invalid pump parameter
C: 5b1e77a09c3d4f21 LOG 2
S: 150 LOG 2
S: 2026-11-15 06:00:00 AUTO schedule watered=2.500 moisture=41.2
S: 2026-11-15 09:13:20 CMD app=9f3a1c0b PUMP watered=2.500
```

Ví dụ giả định bơm đã liên kết với cảm biến đang bật. Có thể thử thủ công bằng `nc 127.0.0.1 7002` rồi gõ lệnh.

---

## 4. Thiết kế phía thiết bị

### 4.1. Khởi tạo thông số (1đ)

```
device_sim --type pump --id P01 --port 7002 --password 1234 [--timescale 60] [--state-dir data/] [--log-dir logs/]
```

Các giá trị sau áp dụng khi khởi tạo thiết bị mới. Khi chạy `bash demo.sh`, cấu hình ban đầu lấy từ [dữ liệu mẫu](docs/DU_LIEU_DEMO.sql).

| Loại | Mặc định |
|---|---|
| SENSOR | T = 5 phút; đất khởi tạo ẩm 60 %, N=P=K=50 |
| PUMP | Hmin 30 %, Hmax 70 %, lịch `06:00,17:00`, 2 lít/lần |
| FERT | Nmin=Pmin=Kmin=20, C=5 g/l, V=1 lít |
| LIGHT | 100 W, lịch `06:00-10:00` |

Nếu có file trạng thái trong `--state-dir` (`<id>.state`) thì **ưu tiên giá trị trong file** (mật khẩu đã đổi, tham số đã chỉnh).

### 4.2. Event loop (`server.c`)

Một `poll()` theo dõi: socket UDP scan, socket TCP listen, các socket TCP client. `timeout` của `poll` = thời gian tới tick kế tiếp (tối đa 1 giây thật). Mỗi vòng:

1. [server_step()](src/server.c) gọi `device_tick()`, tính thời gian chờ rồi gọi `poll()`.
2. Khi `poll()` trả về, server cập nhật các tác vụ định kỳ và xử lý socket sẵn sàng. UDP nhận yêu cầu quét, TCP nhận kết nối hoặc đọc dữ liệu từng client.
3. Mỗi dòng hoàn chỉnh được chuyển tới [device_handle_line()](src/device.c). Server đóng kết nối khi client ngắt, gặp lỗi hoặc im lặng quá 120 giây.

Tối đa 64 kết nối đồng thời mỗi thiết bị (mảng `struct pollfd` cố định).

### 4.3. Quy tắc tự động (hàm thuần `*_tick`)

**Cảm biến** – mỗi T phút giả lập: cập nhật mô hình đất rồi lưu một mẫu vào vòng đệm 256 mẫu.
Mô hình đất đơn giản: độ ẩm giảm ~0.5 %/giờ, N/P/K giảm ~0.2/giờ; `FEED WATER x` làm ẩm tăng `x*8 %` (giới hạn 100); `FEED NPK` cộng dồn (giới hạn 100).

**Bơm tưới** – cả hai cơ chế chạy song song, mỗi tick:

```
h = độ ẩm đọc từ cảm biến
(a) nếu đúng một mốc trong SCHEDULE (mỗi mốc chỉ kích hoạt 1 lần/ngày) và h <= Hmax  → tưới VOLUME lít
(b) nếu h < Hmin                                                                    → tưới VOLUME lít
sau mỗi lần tưới: FEED WATER tới cảm biến, ghi log
chống tưới liên tục: giữa 2 lần tự động tối thiểu 10 phút giả lập
```

Bơm đã triển khai: tối đa 16 mốc lịch, VOLUME/PUMP trong (0, 1000000] lít.
Tick xét các mốc vừa đi qua trong ngày UTC hiện tại (để timescale cao không bỏ mốc),
gộp lịch và ngưỡng thành một lần tưới, bỏ lịch thời gian tắt bằng cách đặt lại mốc
khi POWER ON. Tưới trực tiếp không bị lịch/ngưỡng/cooldown chặn nhưng cũng bắt đầu
cooldown 10 phút cho tự động. Mốc bị HMAX/cooldown chặn được coi là đã xét.
DATA và FEED WATER dùng chung deadline CLOCK_MONOTONIC 1 giây/tick; token được
xác thực lại một lần khi nhận 201. Không thử lại FEED sau EOF/timeout vì không thể
biết cảm biến đã cấp nước chưa; áp dụng cooldown và chỉ cộng tổng lít khi nhận 100.
App_id của bơm là hex ngẫu nhiên 16 ký tự lưu trong state, được dùng lại sau restart.

**Bón phân** – nếu `N < Nmin` hoặc `P < Pmin` hoặc `K < Kmin`: bón một lần với nồng độ `C` g/l và `V` lít nước; lượng phân = `C*V` gam chia theo `NPK_RATIO`; gọi `FEED NPK` + `FEED WATER V` tới cảm biến. Cũng có cooldown 10 phút giả lập.

FERT đã triển khai: NMIN/PMIN/KMIN trong [0,100], CONC/VOLUME trong (0,1000000].
NPK_RATIO gồm ba số không âm <=1000000 và tổng >0, mặc định 1:1:1.
Tái sử dụng transport `sensor_link.c` cho DATA và FEED NPK/WATER với chung deadline
CLOCK_MONOTONIC 1 giây/tick, reauth một lần khi nhận 201; không retry lỗi mạng.
DATA chỉ được dùng khi đủ ba trường N/P/K hữu hạn [0,100], không trùng trường.
Mỗi phút giả lập (tối đa 1 giây thật) đọc lại cảm biến. Chỉ cấp nước khi NPK
được xác nhận 100; đây là hai lệnh riêng, không thể đảm bảo nguyên tử.
Mọi lần thử cấp phân áp dụng cooldown kể cả khi kết quả chưa xác định;
tổng từng chất/nước chỉ cộng khi lệnh tương ứng được xác nhận.
STATUS trả mẫu gần nhất, sensor_code, npk_code/water_code (0 = chưa gửi ở lần thử
gần nhất), watered/added_N/added_P/added_K và last_attempt; WARN ghi trường hợp
chưa hoàn tất. FERTILIZE bỏ qua ngưỡng/cooldown nhưng không chạy tick tự động
ngay trước chính lệnh này; vẫn bắt đầu lại cooldown cho tự động.
POWER OFF dừng hoạt động, bật lại không xóa cooldown. Cấu hình và FERT_APP_ID
lưu bền; tổng lượng, mốc cooldown và token liên kết được đặt lại sau restart.
SENSOR chỉ nhận IPv4 dạng số; mật khẩu không xuất hiện trong PARAMS/log.

**Đèn** – `light_is_on(now, schedule)` kiểm tra giờ hiện tại thuộc khung nào (xử lý khung qua nửa đêm). Khi trạng thái đổi → ghi log. Lệnh `LIGHT ON|OFF` đặt `override` đến khi chuyển mốc lịch tiếp theo.

LIGHT đã triển khai bằng `light.c`, gồm quy tắc lịch và xử lý lệnh.
WATT [0,400], mặc định 100; SCHEDULE mặc định 06:00-10:00, tối đa 8 khung.
Khung [đầu,cuối), giờ UTC; chấp nhận qua nửa đêm và chồng nhau (hợp các khung),
từ chối đầu=cuối và khung trùng. NONE nghĩa là không bật theo lịch.
LIGHT ON/OFF ghi đè tới mốc bắt đầu/kết thúc kế tiếp của bất kỳ khung nào,
kể cả mốc không đổi trạng thái của hợp lịch; đặt ngay mốc thì giữ tới mốc sau.
NONE không có mốc nên override giữ tới đổi lịch/nguồn/restart.
SET SCHEDULE hủy override và tính lại ngay; SET WATT giữ override.
POWER OFF tắt đầu ra và hủy override, POWER ON áp dụng trạng thái lịch tại giờ
hiện tại; lặp POWER cùng trạng thái giữ override. Restart khôi phục WATT/SCHEDULE,
không khôi phục override. WATT=0 hợp lệ với đầu ra ON (công suất phát bằng 0).
Tick từ chối thời gian lùi; bước nhảy tới tương lai áp dụng trạng thái đích.
Poll timeout được rút ngắn tới mốc lịch theo timescale, tối đa 1 giây thật.
STATUS gồm power/light/watt/override/until; log ghi thay đổi tự động và lệnh CMD.

Nếu thiết bị `POWER OFF`: không chạy quy tắc tự động, từ chối lệnh vận hành bằng `204`, nhưng vẫn trả lời `INFO`, `STATUS`, `PARAMS`, `LOG`, `POWER`, `PASSWD`.
Nếu bơm/bón phân không liên lạc được cảm biến: ghi log `WARN sensor unreachable`, bỏ qua tick, thử lại tick sau (không chặn quá 1 giây nhờ timeout kết nối).

### 4.4. Log (1đ)

Mỗi thiết bị ghi `logs/<device_id>.log`, mỗi dòng:

```
YYYY-MM-DD HH:MM:SS <NGUỒN> <nội dung>
```

`NGUỒN` ∈ `AUTH` (kết nối, sai mật khẩu, đổi mật khẩu), `CMD` (lệnh từ controller, kèm `app=<8 ký tự đầu app_id>`), `AUTO` (hành động tự động), `SYS` (khởi động/tắt), `WARN`.
Lệnh `LOG [n]` đọc lại n dòng cuối của file này.

---

## 5. Thiết kế Controller

### 5.1. Chức năng (menu CLI)

```
--- Quản lý vườn ---
1. Liệt kê danh sách vườn
2. Xem chi tiết vườn
3. Thêm vườn mới
4. Sửa thông tin vườn
5. Xóa vườn
6. Chọn vườn đang làm việc
0. Thoát
```

Mục `6` mở menu của vườn đã chọn. Từ đó, mục `1` xem chi tiết vườn, mục `2` quét thiết bị, mục `3` mở danh sách thiết bị. Chọn một thiết bị để kết nối, đổi mật khẩu, bật/tắt, đọc dữ liệu, thiết lập thông số, điều khiển, xem log hoặc xóa khỏi vườn. Phím `0` ở menu con quay lại một cấp. Phím `0` ở **Quản lý vườn** thoát controller.

Menu gọi `discovery.c` để quét UDP và `client.c` để giao tiếp TCP. Phần quản lý và lưu vườn dùng `garden.c` và `garden_store.c`.

### 5.2. Quản lý vườn (1đ)

Mô hình dữ liệu:

```
Garden { id, name, crop (loại cây), area (m²), note, devices[ ≤ 32 ] }
Device { device_id, type, host, port, token (có thể rỗng) }
```

Mặc định controller lưu vườn và ID ứng dụng trong `data/controller/gardens.txt` và `data/controller/app_id.txt`. Với `--db`, [sqlite_store.c](src/sqlite_store.c) lưu dữ liệu controller, cấu hình thiết bị và lịch sử đo trong SQLite.

Controller lưu token cho từng thiết bị. Khi tiến trình thiết bị khởi động lại, bảng phiên trong RAM bị xóa. Nếu token cũ bị từ chối (`201`), controller hỏi lại mật khẩu, gửi `CONNECT` và thử lại lệnh một lần. Tắt nguồn bằng `POWER OFF` vẫn giữ tiến trình và phiên xác thực.

### 5.3. Client TCP

`client.c` cung cấp API: `dev_connect()`, `dev_send_cmd(&conn, "SET HMIN 30", &reply)`, `dev_read_reply()` (dùng chung `linebuf`, hiểu phản hồi `150` nhiều dòng), timeout 3 giây mỗi lệnh. Chương trình hiển thị phản hồi thân thiện (dịch mã lỗi sang tiếng Việt).

---

## 6. Kiểm thử

| Lệnh | Nội dung kiểm tra |
|---|---|
| `make test` | Chạy unit test và integration test, bao gồm giao tiếp qua socket trên loopback. |
| `make coverage-unit` | Dùng GCC/gcov và [script đo độ bao phủ](src/tests/report_coverage.py) để kiểm tra tỷ lệ dòng được unit test thực thi phải lớn hơn 90%. |
| `make coverage` | Đo cả unit và integration test. Kết quả nằm ở `build/coverage/lines.txt`. Nếu có gcovr, Make tạo thêm báo cáo HTML. |
| `make loadtest` | Thử 32 ID ứng dụng riêng, các mức 16, 64 và 100 client, sau đó kiểm tra lệnh TCP bị chia nhỏ hoặc ghép chung. |

Xem [đặc tả từng ca](docs/USE_CASE_VA_UNIT_TEST.md), [kết quả và giới hạn](docs/DEMO_VA_KIEM_THU.md) và [mã kiểm thử tải](src/tests/load/loadtest.c).

---

## 7. Đối chiếu thang điểm

| Yêu cầu | Điểm | Nằm ở đâu |
|---|---|---|
| Xử lý truyền dòng | 1 | §3.2 `protocol.c` và `net_send_all()` trong `network.c` |
| Cơ chế vào/ra socket trên server | 2 | §4.2 `server.c` – `poll()` đa kết nối + UDP + timer |
| Xác thực truy cập điều khiển | 1 | §3.4 CONNECT, token, khóa chống dò |
| Khởi tạo các thông số cho thiết bị | 1 | §4.1 tham số dòng lệnh, mặc định, file trạng thái |
| Quét thiết bị | 2 | §3.3 UDP broadcast + §5.1 menu quét/thêm vào vườn |
| Kết nối thiết bị | 2 | §3.4 + §5.3 |
| Đổi mật khẩu | 1 | `PASSWD`, lưu bền, thu hồi token |
| Điều khiển bật tắt | 1 | `POWER ON\|OFF` |
| Thông số bộ tưới nước | 1 | `SET HMAX/HMIN/SCHEDULE/VOLUME` |
| Thông số bộ bón phân | 2 | `SET NMIN/PMIN/KMIN/CONC/VOLUME/NPK_RATIO` |
| Thông số đèn quang hợp | 1 | `SET WATT/SCHEDULE` |
| Điều khiển trực tiếp bên cạnh lịch | 1 | `PUMP`, `FERTILIZE`, `LIGHT` |
| Lấy thông tin/thông số mỗi loại thiết bị | 2 | `INFO`, `STATUS`, `PARAMS`, `DATA`, `HISTORY` |
| Ghi log trên mỗi thiết bị | 1 | §4.4 + lệnh `LOG` |
| Quản lý thông tin vườn cây | 1 | §5.2 |
