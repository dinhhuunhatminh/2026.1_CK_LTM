# Kiến thức lập trình mạng trong đồ án Vườn tự động

Đồ án gồm các tiến trình C mô phỏng thiết bị và một ứng dụng điều khiển CLI. Phần mạng cốt lõi dùng **UDP để tìm thiết bị**, **TCP để đọc và điều khiển thiết bị**, và **`poll()` để một tiến trình phục vụ nhiều socket**.

Nguồn đối chiếu là bài giảng IT4062 *Thực hành Lập trình mạng* của Đại học Bách khoa Hà Nội, file `IT4062_ThuchanhLapTrinhMang_LectureNotes_1.pdf` của môn học. Các số trang bên dưới theo số in trong giáo trình.

## 1. Kiến thức trong lecture notes và nơi đọc code

| Mục trong giáo trình | Áp dụng trong dự án | Nơi đọc code |
|---|---|---|
| §1.1.4, tr. 9 — Mô hình client-server | Khi nhận lệnh, `device_sim` là server và controller CLI là client. Khi bơm hoặc bộ bón phân hỏi cảm biến, chúng đổi vai thành TCP client của cảm biến. | [main thiết bị](../src/device/main.c), [client CLI](../src/controller/client.c), [liên kết cảm biến](../src/device/pump_link.c) |
| §1.2, tr. 11 — Môi trường Ubuntu/Linux | Build chương trình C bằng GCC và Make, chạy qua Ubuntu hoặc WSL. Các lệnh `make test` và `make coverage` dùng chung quy trình biên dịch. | [Makefile](../Makefile), [README](../README.md) |
| §2.1–2.2, tr. 15–16 — Socket và cấu trúc địa chỉ | Sử dụng socket IPv4. `127.0.0.1` là địa chỉ loopback để các tiến trình trên máy giao tiếp. Cổng 7001–7004 phân biệt bốn thiết bị trong demo. | [netutil.c](../src/common/netutil.c), [options.c](../src/device/options.c) |
| §2.3, tr. 22 — TCP server/client | Phía server dùng `socket → bind → listen → accept`. Phía client dùng `socket → connect`. Sau kết nối, hai bên gửi và nhận byte bằng `send` và `recv`. | [netutil.c](../src/common/netutil.c), [server.c](../src/device/server.c), [client.c](../src/controller/client.c) |
| §2.4, tr. 41 — UDP sender/receiver | CLI bật broadcast, gửi `SCAN <app_id>` đến cổng khám phá mặc định 9999. Mỗi thiết bị nhận bằng `recvfrom` và trả riêng về địa chỉ nguồn bằng `sendto`; CLI gom kết quả trong thời hạn chờ và lọc ID trùng. | [scan_send và scan_collect](../src/controller/scan.c), [serve_scan](../src/device/server.c) |
| §3.1, tr. 48 — Chế độ socket | Socket mới được `accept` đặt nonblocking. Hàm kết nối có timeout sử dụng trạng thái sẵn sàng và kiểm tra kết quả kết nối. Khi `recv` trả 0 thì bên kia đã đóng luồng gửi. | [net_set_nonblock và net_tcp_connect](../src/common/netutil.c), [accept_clients và serve_client](../src/device/server.c) |
| §3.5, tr. 84 — Ghép kênh; phần `poll()` bắt đầu tr. 96 | Một vòng lặp theo dõi socket UDP, socket TCP nghe kết nối và socket của từng client. Khi timeout hoặc sau vòng xử lý, chương trình chạy các công việc định kỳ của thiết bị; timeout được điều chỉnh theo mốc mô phỏng. | [server_step](../src/device/server.c), [device_tick và device_poll_timeout](../src/device/device.c) |
| §4.1 và §4.3, tr. 104 và 113 — Giao thức ứng dụng và giao thức tự định nghĩa | Đồ án quy định cú pháp, ranh giới dòng, trạng thái xác thực và mã phản hồi. Lệnh và dữ liệu mẫu dùng giao thức văn bản do nhóm định nghĩa. | [proto.c](../src/common/proto.c), [linebuf.c](../src/common/linebuf.c), [giao thức trong DESIGN](../DESIGN.md) |
| §3.4, tr. 71 — Đa luồng | Bài kiểm thử tải dùng `pthread_create` để giả lập nhiều client. Các luồng này thuộc chương trình tạo tải. Server mô phỏng chính dùng event loop `poll()`. | [loadtest.c](../tests/load/loadtest.c), [server.c](../src/device/server.c) |

## 2. Lần theo code khi đọc cảm biến từ controller

```text
Controller CLI ── TCP/giao thức đồ án ──> SENSOR :7001
                                               │
                                    device_handle_line()
                                               │
                                       Mẫu đo gần nhất
```

1. Trong [menu.c](../src/controller/menu.c), chọn thiết bị cảm biến rồi dùng mục đọc `DATA` trong menu thông tin.
2. [client.c](../src/controller/client.c) mở TCP tới cổng 7001. Khi cần kết nối, client gửi `CONNECT <app_id> <password>`, nhận token và thông tin thiết bị. Lệnh `DATA` được gửi kèm token đã lưu trong controller.
3. Trong [server.c](../src/device/server.c), `server_step()` phát hiện socket sẵn sàng. `serve_client()` gọi `recv()` và truyền byte vào `linebuf_feed()`. Khi đủ một dòng, callback `on_line()` chuyển dòng đến `device_handle_line()`.
4. [device.c](../src/device/device.c) đọc cú pháp bằng parser. Với `CONNECT`, nó kiểm tra mật khẩu và gọi module [session](../src/device/session.c). Với lệnh có token, nó kiểm tra token và loại thiết bị trước khi chuyển tiếp.
5. Khi nhận `<token> DATA`, nhánh cảm biến đọc mẫu gần nhất bằng `sensor_latest()` trong [dev_sensor.c](../src/device/dev_sensor.c), rồi dựng phản hồi `100 OK` có `moisture=`, `N=`, `P=`, `K=`. Controller đọc dòng phản hồi và hiển thị trong terminal.

**Điểm dễ nhầm khi báo cáo**. Bấm Đọc cảm biến lấy **mẫu gần nhất**. Chính đồng hồ giả lập và `device_tick()` tạo mẫu theo chu kỳ. Sau tưới hoặc bón, mẫu tiếp theo mới phản ánh lượng nước và dinh dưỡng vừa cấp.

## 3. Những phần nên hiểu để trả lời phản biện

### TCP và ranh giới dòng

TCP chuyển một luồng byte có thứ tự. Một lần `recv()` có thể lấy nửa lệnh, nhiều lệnh, hoặc cả dòng đầu và một phần dòng sau. Project chọn dấu xuống dòng `\n` để phân cách. Ví dụ đọc lần đầu thấy `<token> DA`, lần sau thấy `TA\n<token> STATUS\n`; `linebuf` ghép thành hai dòng hoàn chỉnh. Mỗi client có buffer riêng. Chiều gửi dùng `net_send_all()` để xử lý trường hợp chỉ gửi được một phần.

Phản hồi nhiều dòng dùng phần đầu như `150 HISTORY 10`, sau đó là đúng 10 dòng dữ liệu. Controller đọc theo số dòng được công bố. Mã `100` và `150` ở đây thuộc giao thức riêng của đồ án.

### UDP để quét, TCP để thao tác

Khi quét, CLI chưa biết thiết bị nào đang hoạt động nên gửi một gói broadcast để các thiết bị cùng nghe. Phản hồi chứa ID, loại và **cổng TCP** cần dùng sau đó. UDP giữ ranh giới datagram nhưng có thể mất gói, nên CLI đợi đến timeout và hiển thị những thiết bị đã trả lời. TCP sử dụng địa chỉ cụ thể đã biết và hỗ trợ luồng lệnh có xác thực.

### Ghép kênh, giới hạn và timeout

`poll()` báo socket nào có sự kiện để vòng lặp xử lý socket đó. Khi có thiết bị mới kết nối, server nhận qua socket lắng nghe rồi theo dõi socket mới cho kết nối đó. Khi client gửi lệnh, luồng xử lý đi vào `serve_client()`. Vòng lặp cũng gọi logic định kỳ để hệ thống vẫn chạy khi người dùng đóng giao diện.

Mỗi tiến trình thiết bị có giới hạn **64 socket client đồng thời** và **16 app ID đã xác thực**. Một app ID có thể mở nhiều kết nối. Ca tạo tải phân biệt hai giới hạn này. Bơm và bộ bón phân có hạn chờ khi liên lạc với cảm biến. Trong thời gian chờ, tiến trình vẫn có thể phải trì hoãn vòng lặp đang thực hiện. Đây là lý do nên đo độ trễ khi tăng số client.

### Xác thực và lưu trạng thái

`CONNECT` dùng mật khẩu và app ID để lấy token. Các lệnh điều khiển mang token ở đầu. Đổi mật khẩu thu hồi token các phiên khác. Cấu hình và mật khẩu được lưu qua restart, còn bảng phiên token của thiết bị nằm trong bộ nhớ. Mật khẩu và token trên kết nối thiết bị dùng giao thức văn bản của đồ án. Đây là xác thực ở tầng ứng dụng.

### Tự động hóa và kiểm thử

- **Cảm biến** cập nhật mô hình đất, lấy mẫu theo chu kỳ và giữ lịch sử. Đọc thêm [dev_sensor.c](../src/device/dev_sensor.c).
- **Bơm** so sánh độ ẩm với ngưỡng, xét giờ lịch và cooldown. Adapter hỏi dữ liệu cảm biến rồi gửi `FEED WATER` qua TCP. Đọc thêm [dev_pump.c](../src/device/dev_pump.c) và [device_pump.c](../src/device/device_pump.c).
- **Bộ bón phân** xét từng ngưỡng, tính khối lượng theo nồng độ nhân thể tích, chia theo tỉ lệ NPK. Adapter gửi `FEED NPK` rồi `FEED WATER` sau khi nhận xác nhận bước đầu. Hai bước có thể có kết quả khác nhau; log và cooldown giúp nhận biết và tránh tự gửi lặp ngay sau lỗi. Đọc thêm [dev_fert.c](../src/device/dev_fert.c) và [device_fert.c](../src/device/device_fert.c).
- **Đèn** so giờ giả lập với các khung, xử lý cả qua nửa đêm, áp dụng điều khiển trực tiếp tới mốc lịch kế tiếp. Đọc thêm [dev_light.c](../src/device/dev_light.c) và [device_light.c](../src/device/device_light.c).

Việc truyền thời điểm và dữ liệu mẫu vào các module logic giúp unit test đi thẳng tới mốc cần thử. Integration test kiểm tra thiết bị qua TCP thật trên loopback. Load test tạo nhiều client, đo thông lượng và độ trễ. [Kịch bản kiểm thử](KICH_BAN_KIEM_THU.md)

## 4. Cách trình bày trong khoảng hai phút

> Nhóm em mô phỏng bốn thiết bị, mỗi thiết bị chạy trong một tiến trình C. Controller quét bằng UDP broadcast để biết thiết bị nào đang hoạt động và cổng TCP của nó. Để đọc hay điều khiển, client mở TCP, gửi CONNECT với mật khẩu và app ID để nhận token, rồi gửi lệnh mang token. Vì TCP truyền luồng byte, nhóm dùng bộ đệm riêng cho mỗi client để ghép và tách lệnh theo dấu xuống dòng. Server dùng poll để phục vụ nhiều client và vẫn xử lý công việc định kỳ. Em sẽ demo đọc cảm biến, tưới một lít và đọc lại mẫu sau để thấy độ ẩm tăng.

Khi demo, chuẩn bị hai mẫu cảm biến trước và sau một lần tưới, kèm log xác nhận. Nếu được hỏi sâu, mở ba hàm theo trình tự `server_step → linebuf_feed → device_handle_line`, rồi chỉ ra `sensor_latest` lấy mẫu ở cuối luồng.
