# Use case và kiểm thử FinalProject

Tài liệu đối chiếu hệ thống chăm sóc vườn cây tự động với [đề bài](../De_bai.md). Phần use case mô tả mục tiêu, điều kiện và kết quả cần thấy. Phần kiểm thử chỉ ra tệp mã kiểm thử đang có trong dự án. Để chạy demo từng bước, dùng [hướng dẫn sử dụng](HUONG_DAN_SU_DUNG.md) và [kịch bản kiểm thử](KICH_BAN_KIEM_THU.md).

## 1. Phạm vi và tác nhân

| Tác nhân hoặc thành phần | Vai trò |
| --- | --- |
| Người dùng | Thao tác trên menu dòng lệnh để quản lý vườn, tìm và điều khiển thiết bị. |
| Controller | Lưu vườn và thông tin thiết bị, quét UDP, kết nối TCP, xác thực và gửi lệnh. |
| Cảm biến | Ghi mẫu độ ẩm và N/P/K theo chu kỳ, cung cấp mẫu mới nhất và lịch sử qua TCP. |
| Bộ tưới, bộ bón phân, đèn | Nhận lệnh điều khiển. Bộ tưới và bộ bón phân đọc cảm biến để quyết định khi nào tự chạy. Đèn dùng lịch và đồng hồ mô phỏng. |
| Đồng hồ mô phỏng | Kích hoạt chu kỳ đo, các mốc lịch và thời gian chờ giữa hai lần tự động. |

Thiết bị có ID riêng. Controller tạo và lưu `app_id`. Quét thiết bị dùng UDP, còn xác thực và các lệnh điều khiển dùng TCP. Demo mở cùng các chương trình này và dùng `data/demo.sqlite3` để lưu danh sách vườn, thông số và lịch sử mẫu. Menu bắt đầu ở **Quản lý vườn**. Chọn `6` và nhập ID để vào một vườn. Phím `0` ở menu gốc dùng để thoát, còn ở menu con dùng để quay lại một cấp.

## 2. Đặc tả use case

### 2.1. Khởi động, quản lý vườn và tìm thiết bị

| Mã | Use case | Điều kiện và luồng chính | Kết quả mong đợi và luồng thay thế |
| --- | --- | --- | --- |
| UC01 | Khởi động hệ thống | Chạy controller và các tiến trình `device_sim` muốn dùng. Cấp loại, ID và cổng TCP cho thiết bị. Lần đầu chạy một thiết bị mới, cấp mật khẩu hợp lệ. | Controller tạo hoặc nạp `app_id`. Thiết bị nạp thông số đã lưu hoặc dùng giá trị mặc định. Thiếu tham số bắt buộc, ID sai hoặc cổng không mở được thì báo lỗi khi khởi động. |
| UC02 | Liệt kê và xem chi tiết vườn | Tại **Quản lý vườn**, chọn `1` để liệt kê hoặc `2` rồi nhập ID để xem một vườn. | Hiện ID, tên, loại cây, diện tích, ghi chú và thiết bị theo màn hình tương ứng. ID không tồn tại báo lỗi. Danh sách rỗng báo chưa có vườn. |
| UC03 | Thêm vườn | Chọn `3`, nhập tên, loại cây, diện tích và ghi chú. | Vườn được cấp ID riêng và xuất hiện trong danh sách. Tên hoặc dữ liệu không hợp lệ bị từ chối. |
| UC04 | Sửa thông tin vườn | Chọn `4`, nhập ID vườn và thông tin mới. | Thông tin mới hiển thị và danh sách thiết bị của vườn giữ nguyên. ID không tồn tại hoặc diện tích sai thì chương trình báo lỗi. |
| UC05 | Xóa vườn | Chọn `5`, nhập ID vườn cần xóa. | Vườn không còn trong danh sách của controller. Thiết bị mô phỏng vẫn chạy và có thể còn trong vườn khác. ID không tồn tại báo lỗi. |
| UC06 | Chọn vườn và duyệt menu | Chọn `6`, nhập ID. Trong menu vườn, chọn `1` xem chi tiết, `2` quét, `3` xem thiết bị. | Các thao tác chạy trong vườn đã chọn. Mục chi tiết trong menu vườn dùng ngay vườn hiện tại. `0` lùi từng cấp, chỉ thoát chương trình ở **Quản lý vườn**. |
| UC07 | Quét thiết bị | Trong menu vườn, chọn `2`. Controller gửi yêu cầu UDP và chờ phản hồi. | Hiện các thiết bị trả lời cùng ID, loại, địa chỉ và cổng TCP. Thiết bị dừng tiến trình không trả lời. Một lượt quét có thể không tìm thấy thiết bị. |
| UC08 | Thêm hoặc gỡ thiết bị trong vườn | Chọn số thứ tự ngay trong kết quả quét để thêm. Để gỡ, mở thiết bị trong vườn rồi chọn `h`. | Có thể thêm nhiều thiết bị từ cùng kết quả quét. Cùng một ID không được thêm trùng trong một vườn. Gỡ khỏi một vườn không tắt tiến trình hoặc xóa thiết bị khỏi vườn khác. |

### 2.2. Xác thực, nguồn, đọc dữ liệu và lưu trạng thái

| Mã | Use case | Điều kiện và luồng chính | Kết quả mong đợi và luồng thay thế |
| --- | --- | --- | --- |
| UC09 | Kết nối và tái xác thực | Mở một thiết bị còn chạy, chọn `a` và nhập mật khẩu. Controller gửi `CONNECT` kèm `app_id`. | Mật khẩu đúng trả `100`, token và thông tin thiết bị. Sai mật khẩu trả `200`. Khi một lệnh bị từ chối với `201`, controller hỏi mật khẩu để lấy token và thử lại lệnh một lần. |
| UC10 | Đổi mật khẩu thiết bị | Tại menu thiết bị, chọn `b`, nhập mật khẩu cũ và mới. Thử kết nối lại bằng từng mật khẩu. | Mật khẩu mới được lưu và mật khẩu cũ bị từ chối. Nếu dùng hai `app_id`, phiên khác mất hiệu lực sau khi đổi. Nhập sai mật khẩu cũ không làm thay đổi cấu hình. |
| UC11 | Bật hoặc tắt nguồn mô phỏng | Trên thiết bị đã xác thực, chọn `c`, chọn bật hoặc tắt. Đọc `STATUS` để kiểm tra. | Hiện `power=ON` hoặc `power=OFF`. Khi tắt, thiết bị vẫn trả lời `STATUS`, `PARAMS` và `LOG`. Lệnh vận hành riêng như `DATA` của cảm biến đang tắt trả `204`. |
| UC12 | Xem thông tin và tham số thiết bị | Mở `d`, lần lượt chọn `INFO`, `STATUS` và `PARAMS` trên cảm biến, bơm, bộ bón phân và đèn. | Controller hiện thông tin đúng loại và giữ nguyên menu xem thông tin sau mỗi lượt. Thông số liên kết cảm biến hiện địa chỉ và cổng, còn mật khẩu không xuất hiện trong phản hồi. |
| UC13 | Đọc mẫu mới nhất và lịch sử | Trên cảm biến đang bật, vào `d`, chọn `4` để đọc `DATA` và `5` để xem `HISTORY`. | `DATA` trả mẫu gần nhất, gồm `ts`, `moisture`, `N`, `P`, `K`. `HISTORY` trả các mẫu gần nhất từ cũ đến mới và giới hạn mỗi phản hồi ở 100 mẫu. |
| UC14 | Đổi chu kỳ ghi mẫu | Trên cảm biến, vào `e` → `1`, nhập `INTERVAL` từ 1 đến 1440 phút mô phỏng. Xem lại `PARAMS` và `HISTORY`. | Khoảng cách giữa các mẫu mới theo chu kỳ đã chọn. `0` và `1441` bị từ chối, cấu hình hợp lệ được giữ lại. |
| UC25 | Xem nhật ký thiết bị | Chọn `g`, nhập số dòng hoặc Enter để lấy 20 dòng gần nhất. | `150 LOG` trả danh sách theo thứ tự ghi, tối đa 100 dòng mỗi lần. `CMD` ghi thao tác người dùng, `AUTO` ghi hành động tự động và `WARN` ghi cảnh báo. Nhật ký đầy đủ của demo nằm trong `data/demo-logs/`. |
| UC26 | Mở lại với dữ liệu đã lưu | Thay đổi thông tin vườn hoặc thông số thiết bị, thoát rồi chạy `bash demo.sh` với cùng file SQLite. | Thông tin đã lưu được nạp lại, gồm danh sách vườn, thiết bị, cấu hình, trạng thái nguồn và lịch sử mẫu của bản SQLite. Phiên xác thực trong tiến trình thiết bị được tạo lại khi tiến trình khởi động. |

### 2.3. Tưới nước, bón phân và chiếu sáng

| Mã | Use case | Điều kiện và luồng chính | Kết quả mong đợi và luồng thay thế |
| --- | --- | --- | --- |
| UC15 | Thiết lập bộ tưới | Trong `e`, nhập `HMIN`, `HMAX`, `SCHEDULE`, `VOLUME` và địa chỉ cảm biến liên kết. | Cấu hình hợp lệ được lưu. Bắt buộc `0 ≤ HMIN < HMAX ≤ 100` và thể tích mỗi lần tưới phải dương. Ví dụ `HMIN=76` bị từ chối khi `HMAX=75`. |
| UC16 | Tưới thủ công | Bơm và cảm biến liên kết đang bật. Đọc mẫu trước, chọn `f` trên bơm và nhập `1` lít. Đọc mẫu tiếp theo. | Bơm trả `watered=1.000` khi cảm biến xác nhận. Độ ẩm mô phỏng tăng khoảng 8 điểm phần trăm trước khi chạm giới hạn, có thể chênh nhẹ do đất tiếp tục khô theo thời gian. |
| UC17 | Tưới tự động theo độ ẩm | Bơm đọc được cảm biến. Đặt độ ẩm dưới `HMIN` và chờ một lần kiểm tra. | Bơm tự tưới theo `VOLUME` và ghi `AUTO low moisture`. Khi độ ẩm bằng hoặc cao hơn `HMIN`, điều kiện này không kích hoạt. |
| UC18 | Tưới tự động theo lịch | Đặt `HMIN=0` để cô lập cơ chế theo lịch. Chọn một mốc giờ và quan sát khi độ ẩm lần lượt ở dưới hoặc bằng `HMAX`, rồi ở trên `HMAX`. | Ở hoặc dưới ngưỡng, đến giờ tưới thì ghi `AUTO schedule` và cập nhật lượng đã tưới. Trên ngưỡng, bỏ qua mốc và giữ `watered` cùng `last_water`. Bơm áp dụng khoảng chờ 10 phút mô phỏng giữa các lần tưới tự động. |
| UC19 | Thiết lập bộ bón phân | Trong `e`, đặt `NMIN`, `PMIN`, `KMIN`, `CONC` (g/lít), `VOLUME` (lít) và cảm biến liên kết. Có thể đặt thêm `NPK_RATIO`. | Cấu hình hợp lệ được lưu. Tổng liều bằng `CONC × VOLUME`, rồi được chia theo tỉ lệ N:P:K. Các giá trị như `CONC=0` hoặc tỉ lệ `0:0:0` bị từ chối. |
| UC20 | Bón phân thủ công | Bộ bón phân và cảm biến đang bật và đã liên kết. Cấu hình `CONC=6`, `VOLUME=1`, `NPK_RATIO=2:1:3`, rồi chọn `f`. | Khi cả hai bước thành công, thiết bị cấp 2 g N, 1 g P, 3 g K và 1 lít nước mô phỏng. Log ghi `CMD`. Nếu chỉ xác nhận được một phần, trạng thái và log phản ánh kết quả từng lệnh. |
| UC21 | Bón phân tự động | Để một chỉ số dưới ngưỡng tương ứng, ví dụ N dưới `NMIN` với hai ngưỡng còn lại bằng 0. Chờ thiết bị tự đọc cảm biến. | Một trong ba chất dưới ngưỡng đủ để kích hoạt liều đã cài. Log ghi `AUTO ... fertilized`. Bằng ngưỡng chưa kích hoạt. Khoảng chờ giữa hai lần bón tự động là 10 phút mô phỏng. |
| UC22 | Thiết lập đèn | Trong `e`, đặt `WATT` từ 0 đến 400 và `SCHEDULE` theo khung giờ hoặc `NONE`. | Công suất và lịch hợp lệ được lưu. Giờ sai, khung có mốc bắt đầu bằng mốc kết thúc hoặc công suất ngoài phạm vi bị từ chối. |
| UC23 | Bật hoặc tắt đèn thủ công | Khi đèn đang có nguồn, chọn `f`, bật hoặc tắt. Xem `STATUS` sau mỗi lần. | `light` đổi giữa `ON` và `OFF`. `power` vẫn là `ON` khi chỉ đổi trạng thái chiếu sáng. Nếu có lịch, chế độ thủ công hết hiệu lực ở mốc lịch tiếp theo. |
| UC24 | Chiếu sáng theo lịch | Đặt công suất và một khung giờ, giữ `power=ON`, quan sát trước, trong và sau khung. | Đèn bật khi vào khung và tắt khi ra khỏi khung. Log ghi `AUTO light=ON` hoặc `AUTO light=OFF`. Khung qua nửa đêm được tính theo giờ mô phỏng UTC. |

## 3. Đối chiếu tiêu chí chấm điểm

| Tiêu chí trong đề bài | Use case hoặc phạm vi kiểm thử | Bằng chứng trong mã kiểm thử |
| --- | --- | --- |
| Xử lý truyền dòng · 1 điểm | Chia một dòng thành nhiều lần nhận, nhận nhiều dòng cùng lúc, phục hồi sau dòng sai. | `test_linebuf`, `test_proto`, `test_device_server`, `loadtest`. |
| I/O socket trên server · 2 điểm | `poll()` theo dõi socket TCP, UDP, client và mốc chạy định kỳ. | `test_server_dispatch`, `test_netutil`, `test_device_server`. |
| Xác thực truy cập điều khiển · 1 điểm | UC01, UC09, UC10. Dùng đúng token, khóa sau nhiều lần sai và thu hồi phiên khác. | `test_appid`, `test_session`, `test_device`, `test_controller_device`. |
| Khởi tạo thông số thiết bị · 1 điểm | UC01, UC26. Đọc tham số chạy, dùng mặc định và nạp lại cấu hình. | `test_options`, `test_store`, `test_sqlite_store`, các nhóm `test_*_device`. |
| Quét thiết bị · 2 điểm | UC07, UC08. | `test_scan_client`, `test_menu`, `test_device_server`. |
| Kết nối thiết bị · 2 điểm | UC09. | `test_session`, `test_device`, `test_controller_device`. |
| Đổi mật khẩu · 1 điểm | UC10. | `test_device`, `test_device_server`, `test_controller_device`. |
| Điều khiển bật/tắt · 1 điểm | UC11. | `test_device`, `test_sensor_device`, `test_light_server`, `test_controller_device`. |
| Thiết lập bộ tưới · 1 điểm | UC15, UC17, UC18. | `test_dev_pump`, `test_pump_device`, `test_pump_sensor`. |
| Thiết lập bộ bón phân · 2 điểm | UC19, UC21. | `test_dev_fert`, `test_fert_device`, `test_fert_sensor`, `test_fert_link`. |
| Thiết lập đèn quang hợp · 1 điểm | UC22, UC24. | `test_dev_light`, `test_light_device`, `test_light_server`. |
| Điều khiển trực tiếp · 1 điểm | UC16, UC20, UC23. | `test_menu`, `test_controller_device`, `test_pump_sensor`, `test_fert_sensor`, `test_light_server`. |
| Lấy thông tin và thông số 4 loại thiết bị · 2 điểm | UC12, UC13, UC14. | `test_device`, `test_menu`, `test_sensor_device`, các nhóm `test_*_device`. |
| Ghi log hoạt động · 1 điểm | UC25 và log của các ca tưới, bón, đèn. | `test_log`, `test_device`, `test_sensor_device`, các ca tích hợp thiết bị. |
| Quản lý thông tin vườn cây · 1 điểm | UC02–UC08, UC26. | `test_garden`, `test_menu`, `test_sqlite_store`, `test_controller_device`. |

Yêu cầu **coverage unit > 90%** và **kiểm thử chịu tải** được kiểm tra bằng lệnh build. Repo công khai, tiến độ commit, báo cáo, slide và mã nguồn là các đầu việc nộp bài. Bảng use case không dùng để xác nhận các đầu việc đó đã hoàn tất.

## 4. Danh mục unit test hiện có

Các test nằm trong [`src/tests/unit/`](../src/tests/unit/). Số ca bên dưới là số hàm được đăng ký chạy. Nhóm unit có cả kiểm tra logic thuần và các kiểm tra thành phần nhỏ với socket loopback hoặc hàm mạng được thay thế để điều khiển đầu vào.

| Tệp | Số ca | Nội dung kiểm tra |
| --- | ---: | --- |
| [test_appid.c](../src/tests/unit/test_appid.c) | 3 | Sinh và đọc lại ID ứng dụng, file ID rỗng hoặc hỏng, đường dẫn lỗi. |
| [test_dev_fert.c](../src/tests/unit/test_dev_fert.c) | 4 | Tính liều từ nồng độ, thể tích và tỉ lệ, xét ngưỡng và khoảng chờ, xử lý dữ liệu đo sai. |
| [test_dev_light.c](../src/tests/unit/test_dev_light.c) | 4 | Mốc bật/tắt, lịch qua nửa đêm, lịch chồng nhau, kết thúc điều khiển thủ công và lịch sai. |
| [test_dev_pump.c](../src/tests/unit/test_dev_pump.c) | 4 | Ngưỡng tưới, điều kiện `HMAX` đúng mốc lịch, khoảng chờ, đổi lịch và số đo sai. |
| [test_dev_sensor.c](../src/tests/unit/test_dev_sensor.c) | 8 | Chu kỳ đo, mẫu đầu tiên, bộ đệm vòng, biến đổi độ ẩm và NPK, giới hạn số đo. |
| [test_device.c](../src/tests/unit/test_device.c) | 17 | Khởi tạo, xác thực, token, khóa, đổi mật khẩu, `INFO`/`STATUS`/`PARAMS`/`POWER` và `LOG`. |
| [test_fert_device.c](../src/tests/unit/test_fert_device.c) | 4 | Lưu và nạp thông số bộ bón phân, ẩn mật khẩu cảm biến, dữ liệu sai và giữ cấu hình khi lưu thất bại. |
| [test_garden.c](../src/tests/unit/test_garden.c) | 4 | Thêm, xem, sửa, xóa vườn, thêm thiết bị, kiểm tra giới hạn và đọc file vườn hỏng. |
| [test_light_device.c](../src/tests/unit/test_light_device.c) | 4 | Đổi công suất và lịch, bật/tắt nguồn, nạp lại cấu hình và lỗi lưu. |
| [test_linebuf.c](../src/tests/unit/test_linebuf.c) | 19 | Dòng chia nhỏ, nhiều dòng cùng lúc, CRLF, byte NUL, độ dài tối đa và phục hồi sau lỗi. |
| [test_log.c](../src/tests/unit/test_log.c) | 2 | Tạo logger, ghi nguồn sự kiện và lấy số dòng cuối. |
| [test_menu.c](../src/tests/unit/test_menu.c) | 4 | Quản lý vườn, nhập sai, quét và chống trùng, xác thực lại `201`, dùng liên tiếp các mục trong menu thiết bị. |
| [test_minitest.c](../src/tests/unit/test_minitest.c) | 5 | Kiểm tra các hàm so sánh và báo lỗi của bộ chạy test. |
| [test_netutil.c](../src/tests/unit/test_netutil.c) | 3 | TCP loopback, gửi đủ dữ liệu, chờ đọc, UDP loopback và tùy chọn broadcast. |
| [test_options.c](../src/tests/unit/test_options.c) | 9 | Phân tích tham số chạy, giá trị mặc định, trợ giúp, giá trị và tùy chọn sai. |
| [test_proto.c](../src/tests/unit/test_proto.c) | 10 | Cú pháp lệnh, mã phản hồi, lệnh theo loại thiết bị và thông điệp quét. |
| [test_pump_device.c](../src/tests/unit/test_pump_device.c) | 4 | Đọc và ghi cấu hình bơm, khởi động lại, phản hồi khi tắt nguồn hoặc chưa liên kết cảm biến. |
| [test_scan_client.c](../src/tests/unit/test_scan_client.c) | 2 | Loại phản hồi quét trùng hoặc sai, đọc phản hồi TCP bị chia nhiều phần. |
| [test_sensor_device.c](../src/tests/unit/test_sensor_device.c) | 6 | Lệnh cảm biến, log mẫu đo, tạm dừng khi tắt nguồn, lưu chu kỳ và giới hạn lịch sử. |
| [test_sensor_transport.c](../src/tests/unit/test_sensor_transport.c) | 5 | Xác thực giữa thiết bị và cảm biến, gửi không hết lần đầu, lỗi dữ liệu, xác nhận tưới và bón từng phần. |
| [test_server_dispatch.c](../src/tests/unit/test_server_dispatch.c) | 5 | Điều phối `poll()`, lỗi socket, vòng đời client và xử lý gói TCP/UDP. |
| [test_session.c](../src/tests/unit/test_session.c) | 15 | Tạo và dùng lại token, giới hạn phiên, mật khẩu sai, hết hạn khóa và thu hồi phiên. |
| [test_simclock.c](../src/tests/unit/test_simclock.c) | 4 | Đổi giữa giờ thật và giờ mô phỏng, tính phút trong ngày và định dạng UTC. |
| [test_sqlite_store.c](../src/tests/unit/test_sqlite_store.c) | 3 | Giao dịch vườn không mất dữ liệu khi lỗi, cấu hình giữa thiết bị độc lập, nạp lại mẫu đúng cảm biến. |
| [test_store.c](../src/tests/unit/test_store.c) | 16 | Kiểm tra giá trị, mật khẩu, lưu và đọc lại file trạng thái, file hỏng và lỗi đường dẫn. |
| [test_util.c](../src/tests/unit/test_util.c) | 5 | Hỗ trợ sinh ID, thao tác chuỗi, đọc số và kiểm tra định dạng giờ. |
| **Tổng** | **169** | **26 tệp test** |

Xem [mô tả từng ca unit test](#7-mô-tả-từng-ca-unit-test) để tra dữ liệu, thao tác và kết quả cho từng hàm.

### Các ca biên cần nêu khi bảo vệ

| Ca | Đầu vào hoặc tình huống | Kết quả cần kiểm tra | Tệp chính |
| --- | --- | --- | --- |
| UT-01 | Một lệnh gửi qua nhiều lần đọc hoặc nhiều lệnh tới cùng lúc | Mỗi dòng đầy đủ được xử lý đúng một lần và đúng thứ tự. | `test_linebuf.c` |
| UT-02 | Mật khẩu sai liên tiếp, token sai, đổi mật khẩu trong một phiên | Khóa và mở khóa đúng thời gian mô phỏng. Đổi mật khẩu thu hồi token của phiên khác. | `test_session.c`, `test_device.c` |
| UT-03 | `INTERVAL=0`, `INTERVAL=1441`, đổi nguồn cảm biến | Tham số sai bị từ chối. Khi tắt nguồn, cảm biến dừng ghi mẫu. | `test_sensor_device.c` |
| UT-04 | Độ ẩm bằng `HMIN`, bằng `HMAX` khi đúng lịch, hoặc vượt `HMAX` | Bằng `HMIN` chưa kích hoạt tưới theo ngưỡng. Đến giờ, mức `HMAX` được tưới, còn cao hơn thì bỏ qua. | `test_dev_pump.c` |
| UT-05 | Thử `CONC=6`, `VOLUME=1`, tỉ lệ `2:1:3` và thử riêng tỉ lệ có tổng bằng 0 | Cấu hình hợp lệ cho liều 2/1/3 và 1 lít nước. Tỉ lệ tổng bằng 0 bị từ chối. | `test_dev_fert.c` |
| UT-06 | Đèn có lịch qua nửa đêm và người dùng thay đổi trạng thái trước mốc lịch | Kiểm tra trạng thái tại biên và hết hiệu lực điều khiển thủ công ở mốc lịch tiếp theo. | `test_dev_light.c` |
| UT-07 | Lưu danh sách vườn chứa hai bản ghi trùng khóa | Giao dịch thất bại, dữ liệu vườn đã lưu trước đó còn nguyên. | `test_sqlite_store.c` |
| UT-08 | Đi qua nhiều lựa chọn trong `d` và `e`, thêm lại cùng một thiết bị | Có thể thao tác tiếp trong menu hiện tại. Thiết bị trùng bị từ chối. | `test_menu.c` |

## 5. Integration test và kiểm thử tải

| Tệp integration | Số ca | Phạm vi |
| --- | ---: | --- |
| [test_controller_device.c](../src/tests/integration/test_controller_device.c) | 5 | Controller quét, kết nối, nhận thông tin, đổi mật khẩu, tái xác thực và thao tác thiết bị qua menu. |
| [test_device_server.c](../src/tests/integration/test_device_server.c) | 12 | UDP, phiên TCP, dòng gộp/chia, lỗi giao thức, giới hạn client, timeout và chu kỳ đọc cảm biến. |
| [test_fert_link.c](../src/tests/integration/test_fert_link.c) | 5 | Đọc NPK, từng ngưỡng độc lập, bón được một phần, deadline và chống gửi bón trùng. |
| [test_fert_sensor.c](../src/tests/integration/test_fert_sensor.c) | 4 | Bộ bón phân và cảm biến phối hợp thủ công, tự động và khi kết nối lỗi. |
| [test_light_server.c](../src/tests/integration/test_light_server.c) | 3 | Lệnh đèn qua TCP, lịch khi controller vắng mặt, nguồn và khởi động lại. |
| [test_pump_sensor.c](../src/tests/integration/test_pump_sensor.c) | 5 | Bơm theo ngưỡng và lịch, tưới tay, cấu hình liên kết sai và khởi động lại. |
| [test_sensor_link.c](../src/tests/integration/test_sensor_link.c) | 5 | Dữ liệu phản hồi lỗi hoặc chia nhỏ, giới hạn thời gian và lần tưới chưa xác nhận. |
| **Tổng** | **39** | **7 tệp test** |

Bài [kiểm thử tải](../src/tests/load/loadtest.c) đo nhiều client đồng thời. Lượt nghiệm thu đã ghi nhận ở mức 64 client có 3.200 lệnh thành công và không có lệnh lỗi. Ở mức yêu cầu 100 client, có 64 kết nối thành công và 36 kết nối bị từ chối theo giới hạn socket. Bài tải cũng kiểm tra gửi từng byte và gửi 20 lệnh trong cùng một lần. [Kết quả và chỉ số chịu tải](DEMO_VA_KIEM_THU.md#3-kiểm-thử-chịu-tải-srctestsloadloadtestc)

## 6. Cách chạy và ghi kết quả

Chạy trong thư mục `FinalProject` trên Ubuntu/WSL:

```bash
make unit           # Chỉ unit test
make test           # Unit test và integration test
make coverage-unit  # Coverage dòng của unit test, yêu cầu lớn hơn 90%
make coverage       # Coverage dòng của unit test và integration test
make loadtest       # Kiểm thử tải TCP
```

Lượt nghiệm thu gần nhất được ghi trong [tài liệu demo và kiểm thử](DEMO_VA_KIEM_THU.md#4-kết-quả-kiểm-thử-trên-ubuntuwsl2) có **169 unit test + 39 integration test = 208 ca đạt**. Coverage dòng là **91,38%** với unit test và **92,11%** với unit + integration. Load test đạt. Đây là kết quả đã ghi nhận cho lượt chạy đó.

Khi nghiệm thu thủ công, dùng [kịch bản kiểm thử](KICH_BAN_KIEM_THU.md) và ghi riêng kết quả quan sát được. Ví dụ với UC18, lưu `STATUS` trước và sau giờ tưới, độ ẩm lúc kiểm tra và dòng `AUTO schedule` nếu có. Với UC21, lưu mẫu NPK trước và sau cùng dòng `AUTO ... fertilized`. Nhật ký cho biết hệ thống đã thực hiện hành động gì, còn mẫu đo cho thấy kết quả mô phỏng thay đổi ra sao.

## 7. Mô tả từng ca unit test

Mỗi hàng chỉ ra hàm kiểm thử, dữ liệu chuẩn bị, thao tác và kết quả được kiểm tra. Tên hàm dẫn tới dòng khai báo để có thể xem các phép `ASSERT_*` cụ thể.

### `test_appid.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_generate_and_persist`](../src/tests/unit/test_appid.c#L34) | Gọi `appid_get()` hai lần trên thư mục con chưa tồn tại. | Lần đầu tạo thư mục và ID 16 ký tự hex. Lần sau đọc lại đúng ID đó. |
| [`test_corrupted_or_empty_file_regenerates`](../src/tests/unit/test_appid.c#L55) | Ghi lần lượt tệp ID rỗng, chuỗi không phải hex và chuỗi hex quá ngắn rồi gọi `appid_get()`. | Mỗi tệp lỗi được thay bằng một ID đúng định dạng. |
| [`test_invalid_args_and_unwritable_dir`](../src/tests/unit/test_appid.c#L82) | Gọi `appid_get()` với đường dẫn hoặc đầu ra `NULL`, đường dẫn rỗng hoặc quá dài, bộ đệm thiếu chỗ, hoặc đường dẫn thư mục bị một tệp chặn. | Trả `-1` cho các trường hợp sai hoặc không thể ghi. |

### `test_dev_fert.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_defaults_and_mass`](../src/tests/unit/test_dev_fert.c#L6) | Khởi tạo bộ bón phân, tính liều mặc định rồi thay đổi nồng độ, thể tích và tỉ lệ. | Mặc định các ngưỡng là 20. Khối lượng phân bằng nồng độ nhân thể tích và được chia đúng theo tỉ lệ. |
| [`test_configuration_atomicity`](../src/tests/unit/test_dev_fert.c#L29) | Gửi các giá trị số sai và tỉ lệ N:P:K sai, gồm tỉ lệ tổng bằng 0. | Từ chối và giữ nguyên cấu hình trước đó. |
| [`test_thresholds_and_cooldown`](../src/tests/unit/test_dev_fert.c#L66) | Thử từng chất ngay bằng và ngay dưới ngưỡng, sau đó kiểm tra khoảng chờ sau một lần bón. | Một chất dưới ngưỡng đủ kích hoạt. Trong thời gian chờ, quyết định tự bón bị chặn. |
| [`test_invalid_readings_and_doses`](../src/tests/unit/test_dev_fert.c#L89) | Truyền số đo ngoài biên, thời điểm sai hoặc cấu hình liều không hợp lệ. | Số đo sai không kích hoạt bón. Liều sai không tính được. |

### `test_dev_light.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_defaults_and_daily_edges`](../src/tests/unit/test_dev_light.c#L5) | Khởi tạo đèn, chạy light_tick ngay trước và tại đầu hoặc cuối lịch mặc định. | Công suất ban đầu là 100 W. Đèn bật lúc 06:00, tắt lúc 10:00 và áp dụng lại lịch vào ngày sau. |
| [`test_overnight_overlap_and_jump`](../src/tests/unit/test_dev_light.c#L25) | Đặt lịch qua nửa đêm có khung chồng nhau rồi kiểm tra ở nhiều mốc cách nhau. | Đèn sáng trong hợp các khung giờ và chuyển đúng trạng thái khi qua biên. |
| [`test_override_expiry_and_schedule_change`](../src/tests/unit/test_dev_light.c#L42) | Điều khiển tay trước hoặc đúng một mốc rồi đổi lịch. | Chế độ tay hết ở mốc kế tiếp và thay đổi lịch được áp dụng. |
| [`test_invalid_config_is_atomic_and_window_limit`](../src/tests/unit/test_dev_light.c#L65) | Thử lịch sai, quá số khung cho phép và công suất ngoài phạm vi. | Từ chối các thiết lập sai và giữ cấu hình cũ. |

### `test_dev_pump.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_config_validation`](../src/tests/unit/test_dev_pump.c#L6) | Khởi tạo bơm, thử thay HMIN, HMAX, lượng nước và SCHEDULE bằng giá trị hợp lệ hoặc sai. | Giá trị hợp lệ được nhận. Ngưỡng bằng nhau, lượng nước sai và lịch sai bị từ chối. |
| [`test_schedule_thresholds_and_cooldown`](../src/tests/unit/test_dev_pump.c#L43) | Thử ngay trước giờ tưới, đúng giờ ở HMAX, trên HMAX và hai phía của mốc chờ 600 giây. | Đúng giờ ở HMAX được tưới. Trên HMAX bị bỏ qua. Tưới theo ngưỡng chỉ được xét lại khi hết khoảng chờ. |
| [`test_schedule_changes_and_no_backfill`](../src/tests/unit/test_dev_pump.c#L66) | Đổi lịch sau khi đã tưới, nhảy sang ngày khác và khởi động lại sau giờ hẹn. | Lịch cũ không gây tưới lặp và giờ đã qua không được tưới bù khi khởi động lại. |
| [`test_invalid_measurements_and_record`](../src/tests/unit/test_dev_pump.c#L82) | Truyền độ ẩm NaN, âm, vượt 100, thời điểm âm hoặc lượng nước không hợp lệ. | Bơm không quyết định tưới từ số đo sai và không ghi nhận lần tưới sai. |

### `test_dev_sensor.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_defaults_and_first_sample`](../src/tests/unit/test_dev_sensor.c#L8) | Khởi tạo mô hình cảm biến và đọc mẫu đầu tiên. | Có mẫu đo ngay với độ ẩm 60 và N/P/K đều 50. |
| [`test_sampling_boundaries_and_decay`](../src/tests/unit/test_dev_sensor.c#L23) | Gọi sensor_tick ở các mốc trước và đúng chu kỳ, sau đó chờ qua nhiều mốc. | Mẫu chỉ được ghi tại các mốc đến hạn và các chỉ số giảm theo thời gian mô phỏng. |
| [`test_interval_change_resets_schedule`](../src/tests/unit/test_dev_sensor.c#L45) | Đổi INTERVAL giữa hai lần ghi mẫu rồi tiếp tục tick. | Lịch ghi mẫu tính lại từ thời điểm đổi chu kỳ. |
| [`test_feed_preserves_measurements_until_next_cycle`](../src/tests/unit/test_dev_sensor.c#L61) | Cấp nước và NPK giữa hai lần đo, rồi hỏi mẫu mới nhất trước và sau chu kỳ. | Mẫu cũ còn nguyên trước kỳ đo, tác động xuất hiện ở mẫu tiếp theo. |
| [`test_soil_limits_and_large_inputs`](../src/tests/unit/test_dev_sensor.c#L80) | Cấp lượng nước hoặc dinh dưỡng lớn và chạy mô phỏng đến khi chỉ số giảm. | Các chỉ số được giữ trong phạm vi 0 đến 100 và xử lý được đầu vào lớn. |
| [`test_ring_buffer_retains_newest_in_order`](../src/tests/unit/test_dev_sensor.c#L102) | Ghi nhiều hơn dung lượng bộ đệm vòng và đọc lịch sử. | Chỉ giữ các mẫu mới nhất và trả theo thứ tự thời gian từ cũ đến mới. |
| [`test_large_time_jump_matches_regular_ticks`](../src/tests/unit/test_dev_sensor.c#L121) | So sánh một bước nhảy thời gian lớn với nhiều lần tick nhỏ. | Phần lịch sử còn giữ và số đo cuối tương đương. |
| [`test_invalid_input_does_not_change_state`](../src/tests/unit/test_dev_sensor.c#L144) | Gọi các hàm bằng thời điểm, chu kỳ hoặc lượng cấp sai rồi so trạng thái. | Thao tác lỗi bị từ chối và trạng thái không đổi. |

### `test_device.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_init_ok_creates_state_and_log`](../src/tests/unit/test_device.c#L95) | Khởi động P01 với cấu hình và đường dẫn ghi hợp lệ. | Nguồn mặc định bật, lưu được mật khẩu ban đầu và ghi dòng khởi động. |
| [`test_init_rejects_bad_input`](../src/tests/unit/test_device.c#L109) | Khởi tạo bằng cấu hình hoặc đối số không hợp lệ. | Trả mã lỗi và ghi thông báo khi có bộ đệm nhận lỗi. |
| [`test_init_without_state_dir`](../src/tests/unit/test_device.c#L135) | Khởi tạo thiết bị với thư mục trạng thái rỗng và thử kết nối. | Thiết bị vẫn chạy và xác thực được trong phiên hiện tại. |
| [`test_init_state_and_log_errors`](../src/tests/unit/test_device.c#L145) | Khởi tạo với tệp trạng thái hỏng hoặc đường dẫn nhật ký bị chặn. | Khởi tạo thất bại và thông báo chỉ ra nơi gặp lỗi. |
| [`test_init_uses_saved_state`](../src/tests/unit/test_device.c#L188) | Đổi cấu hình và mật khẩu, rồi khởi động lại với tham số mật khẩu ban đầu. | Thiết bị ưu tiên cấu hình và mật khẩu đã lưu. |
| [`test_connect_flow`](../src/tests/unit/test_device.c#L215) | Kết nối với mật khẩu đúng và sai, rồi kết nối lại. | Mật khẩu đúng trả token cùng ID, loại, phiên bản. Sai mật khẩu trả 200. |
| [`test_lockout_and_expiry`](../src/tests/unit/test_device.c#L232) | Nhập sai nhiều lần từ cùng một app_id rồi thử ngay và sau hạn khóa. | App bị khóa nhận 206, app khác vẫn vào được và app cũ được mở khóa sau thời hạn. |
| [`test_too_many_apps`](../src/tests/unit/test_device.c#L248) | Xác thực đến giới hạn số app rồi thử thêm một app. | Các phiên trong giới hạn được nhận. Phiên vượt giới hạn nhận 205. |
| [`test_token_required_and_syntax_errors`](../src/tests/unit/test_device.c#L260) | Gửi lệnh thiếu token, token sai hoặc cú pháp không hợp lệ. | Trả mã lỗi giao thức tương ứng, gồm 201 khi thiếu hoặc sai token. |
| [`test_info_status_and_power`](../src/tests/unit/test_device.c#L280) | Gọi INFO, STATUS và POWER trên S01 ở các trạng thái nguồn. | INFO trả đúng ID, loại, phiên bản, uptime. STATUS phản ánh nguồn và POWER đổi trạng thái. |
| [`test_device_specific_commands`](../src/tests/unit/test_device.c#L305) | Gửi lệnh cho loại thiết bị khác và đọc dữ liệu khi cảm biến đang tắt. | Lệnh không áp dụng trả 203, lệnh vận hành khi tắt trả 204. |
| [`test_params`](../src/tests/unit/test_device.c#L324) | Đọc PARAMS của bơm, kể cả khi có nhiều tham số dài. | Giá trị mặc định đúng và phản hồi không vượt giới hạn một dòng. |
| [`test_passwd`](../src/tests/unit/test_device.c#L351) | Kết nối hai app, thử đổi mật khẩu với đầu vào sai rồi đổi hợp lệ. | Đổi sai bị từ chối. Đổi thành công giữ phiên đang yêu cầu và thu hồi phiên còn lại. |
| [`test_passwd_save_failure_keeps_old_password`](../src/tests/unit/test_device.c#L379) | Làm nơi lưu trạng thái không ghi được rồi gửi yêu cầu đổi mật khẩu. | Trả 999 và mật khẩu cũ vẫn dùng được. |
| [`test_log_command`](../src/tests/unit/test_device.c#L395) | Tạo các sự kiện khởi động, xác thực và điều khiển rồi gửi LOG. | Phản hồi 150 ghi đúng số dòng và có các nguồn sự kiện đã tạo. |
| [`test_log_many_lines_and_errors`](../src/tests/unit/test_device.c#L426) | Tạo hơn 100 dòng log, yêu cầu số lượng lớn rồi thử đường dẫn log lỗi. | Tối đa 100 dòng được trả. Khi không đọc được log, thiết bị báo lỗi. |
| [`test_output_buffer_too_small`](../src/tests/unit/test_device.c#L446) | Gọi hàm xử lý lệnh với bộ đệm phản hồi quá nhỏ hoặc con trỏ bắt buộc NULL. | Hàm báo lỗi -1. |

### `test_fert_device.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_config_restart_and_secrets`](../src/tests/unit/test_fert_device.c#L37) | Đổi cấu hình và liên kết cảm biến của bộ bón phân rồi khởi động lại. | Tham số được nạp lại. PARAMS chỉ hiện điểm cuối của cảm biến và không lộ mật khẩu. |
| [`test_validation_power_and_unconfigured`](../src/tests/unit/test_fert_device.c#L65) | Thử tham số sai, điều khiển khi tắt nguồn hoặc khi chưa có cảm biến liên kết. | Thiết bị trả lỗi tương ứng và không báo bón thành công. |
| [`test_save_failure_rollback`](../src/tests/unit/test_fert_device.c#L88) | Làm đường dẫn lưu trạng thái không ghi được rồi đổi thông số. | Báo lỗi và phục hồi cấu hình trước khi thay đổi. |
| [`test_corrupt_and_legacy_state`](../src/tests/unit/test_fert_device.c#L102) | Khởi động từ tệp cấu hình thiếu trường mới hoặc chứa giá trị hỏng. | Tệp cũ dùng được với giá trị mặc định cần thiết. Cấu hình hỏng bị từ chối. |

### `test_garden.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_garden_crud_and_formatting`](../src/tests/unit/test_garden.c#L36) | Thêm, tìm, sửa, xóa vườn rồi định dạng phần thông tin. | Danh sách phản ánh đúng dữ liệu, ID và trạng thái sau các thao tác CRUD. |
| [`test_devices_in_garden_and_limits`](../src/tests/unit/test_garden.c#L94) | Thêm và gỡ thiết bị, thử trùng ID, sai dữ liệu hoặc vượt giới hạn. | Thiết bị hợp lệ được lưu đúng, các trường hợp sai bị từ chối. |
| [`test_save_and_load_roundtrip`](../src/tests/unit/test_garden.c#L147) | Lưu danh sách gồm vườn và thiết bị rồi đọc vào danh sách khác. | Các trường vườn và thiết bị nạp lại đúng. |
| [`test_corrupted_files_rejected`](../src/tests/unit/test_garden.c#L191) | Đọc tệp thiếu trường, chưa đóng khối hoặc có dòng thiết bị sai. | Trả GARDEN_ERR và giữ nguyên danh sách đã có. |

### `test_light_device.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_parameters_restart_and_override_reset`](../src/tests/unit/test_light_device.c#L37) | Đặt công suất và lịch, tạo chế độ tay rồi khởi động lại. | Công suất và lịch được giữ. Chế độ tay của phiên trước được đặt lại. |
| [`test_schedule_override_and_power`](../src/tests/unit/test_light_device.c#L57) | Thử lịch, điều khiển tay và bật/tắt nguồn qua giao thức thiết bị. | Trạng thái chiếu sáng đúng theo lịch hoặc lệnh tay còn hiệu lực. Tắt nguồn hủy chế độ tay. |
| [`test_validation_and_save_failure_rollback`](../src/tests/unit/test_light_device.c#L89) | Gửi cấu hình sai hoặc làm tệp lưu không ghi được. | Phản hồi lỗi và cấu hình đang dùng không bị thay ngoài ý muốn. |
| [`test_poll_timeout_and_corrupt_legacy_state`](../src/tests/unit/test_light_device.c#L116) | Thử timeout theo mốc đèn và khởi động từ trạng thái cũ hoặc hỏng. | Timeout phù hợp mốc tiếp theo. Trạng thái cũ hợp lệ được nạp và cấu hình hỏng bị từ chối. |

### `test_linebuf.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_one_complete_line`](../src/tests/unit/test_linebuf.c#L37) | Đưa một dòng đã kết thúc bằng LF. | Callback nhận đúng một dòng và bỏ ký tự xuống dòng. |
| [`test_line_split_across_feeds`](../src/tests/unit/test_linebuf.c#L48) | Chia nội dung một dòng thành nhiều lần feed. | Callback chỉ nhận dòng khi có ký tự kết thúc. |
| [`test_multiple_lines_in_one_chunk`](../src/tests/unit/test_linebuf.c#L62) | Đưa nhiều dòng hoàn chỉnh trong một lần feed. | Callback nhận đủ các dòng theo thứ tự. |
| [`test_complete_lines_plus_partial_tail`](../src/tests/unit/test_linebuf.c#L72) | Đưa dòng hoàn chỉnh kèm phần đuôi chưa kết thúc. | Các dòng hoàn chỉnh được trả ngay và phần đuôi được giữ cho lượt sau. |
| [`test_crlf_is_stripped`](../src/tests/unit/test_linebuf.c#L83) | Đưa dòng dùng CRLF. | Callback nhận nội dung đã bỏ CR và LF cuối dòng. |
| [`test_cr_and_lf_in_separate_feeds`](../src/tests/unit/test_linebuf.c#L93) | Gửi CR và LF tách ở hai lần feed. | Vẫn nhận đúng một dòng và bỏ CR cuối. |
| [`test_lone_cr_in_middle_is_kept`](../src/tests/unit/test_linebuf.c#L103) | Đưa CR đơn nằm giữa nội dung. | CR ở giữa dòng được giữ lại. |
| [`test_byte_by_byte`](../src/tests/unit/test_linebuf.c#L112) | Gửi lần lượt mỗi byte của một dòng. | Dòng được ghép đúng và chỉ được báo một lần. |
| [`test_empty_line`](../src/tests/unit/test_linebuf.c#L125) | Gửi một LF tạo dòng rỗng. | Callback nhận một dòng rỗng hợp lệ. |
| [`test_zero_length_feed_is_noop`](../src/tests/unit/test_linebuf.c#L136) | Gọi feed với độ dài 0. | Không phát sinh dòng hoặc làm mất dữ liệu đang chờ. |
| [`test_max_length_line_ok`](../src/tests/unit/test_linebuf.c#L144) | Gửi dòng có độ dài đúng giới hạn và kết thúc LF. | Dòng được chấp nhận. |
| [`test_max_length_line_with_crlf_ok`](../src/tests/unit/test_linebuf.c#L157) | Gửi dòng có độ dài đúng giới hạn và kết thúc CRLF. | Dòng được chấp nhận và bỏ phần kết thúc. |
| [`test_one_over_max_is_too_long`](../src/tests/unit/test_linebuf.c#L169) | Gửi dòng dài hơn giới hạn một byte với LF. | Callback nhận trạng thái dòng quá dài. |
| [`test_one_over_max_with_crlf_is_too_long`](../src/tests/unit/test_linebuf.c#L182) | Gửi dòng dài hơn giới hạn một byte với CRLF. | Callback nhận trạng thái dòng quá dài. |
| [`test_too_long_reported_once_then_recovers`](../src/tests/unit/test_linebuf.c#L193) | Gửi một dòng quá dài qua nhiều lần, rồi gửi dòng hợp lệ. | Báo lỗi một lần cho dòng sai và xử lý được dòng sau. |
| [`test_nul_byte_rejected_then_recovers`](../src/tests/unit/test_linebuf.c#L211) | Đưa byte NUL trong một dòng rồi gửi dòng hợp lệ. | Dòng chứa NUL bị báo lỗi và bộ nhận phục hồi ở dòng sau. |
| [`test_too_long_wins_over_nul`](../src/tests/unit/test_linebuf.c#L222) | Đưa một dòng vừa quá dài vừa chứa NUL. | Lỗi quá dài được ưu tiên. |
| [`test_null_arguments_are_ignored`](../src/tests/unit/test_linebuf.c#L233) | Gọi feed với các đối số NULL trong các trường hợp test. | Hàm bỏ qua lời gọi không hợp lệ và không báo dòng mới. |
| [`test_init_clears_pending_data`](../src/tests/unit/test_linebuf.c#L244) | Feed một phần dòng rồi khởi tạo lại bộ đệm. | Nội dung chưa hoàn tất của lần trước bị xóa. |

### `test_log.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_log_sources_and_init`](../src/tests/unit/test_log.c#L8) | Đổi các mã nguồn nhật ký thành chữ và thử khởi tạo logger với đường dẫn không hợp lệ. | AUTH, CMD, AUTO, SYS và WARN đúng tên. Đầu vào sai bị từ chối. |
| [`test_log_write_and_tail`](../src/tests/unit/test_log.c#L31) | Ghi các sự kiện có mốc khác nhau, rồi đọc số dòng cuối. | Dòng log có thời gian, nguồn và nội dung đúng. Yêu cầu đọc lấy các dòng mới nhất theo thứ tự ghi. |

### `test_menu.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_garden_crud_and_persistence_via_menu`](../src/tests/unit/test_menu.c#L88) | Dùng đầu vào giả lập để thêm, đọc, sửa, chọn và xóa vườn, rồi mở lại controller. | Menu phản ánh CRUD đúng và dữ liệu vườn còn sau khi nạp lại. |
| [`test_invalid_inputs_do_not_exit_app`](../src/tests/unit/test_menu.c#L124) | Nhập lựa chọn, ID, diện tích hoặc tệp danh sách sai rồi tiếp tục thao tác hợp lệ. | Chương trình hiển thị lỗi nhưng vẫn nhận lệnh tiếp theo. |
| [`test_scan_connect_reauth_201_and_remove_device`](../src/tests/unit/test_menu.c#L216) | Quét thiết bị giả, thêm trùng, thử mật khẩu sai, buộc nhận 201 rồi gỡ thiết bị. | Thêm trùng bị chặn. Controller hỏi lại mật khẩu khi token bị từ chối và gỡ được thiết bị theo yêu cầu. |
| [`test_all_device_types_menus_and_203_unsupported`](../src/tests/unit/test_menu.c#L305) | Gửi nhiều lựa chọn liên tiếp trong các menu thiết bị, kể cả phản hồi giả lập 203. | Controller giữ menu con, gửi đúng lệnh cho bốn loại và giải thích được mã không hỗ trợ. |

### `test_minitest.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_assert_true_false`](../src/tests/unit/test_minitest.c#L4) | Kiểm tra một biểu thức đúng và một biểu thức sai với ASSERT_TRUE và ASSERT_FALSE. | Cả hai biểu thức được bộ chạy test đánh giá đúng. |
| [`test_assert_eq_int`](../src/tests/unit/test_minitest.c#L9) | So sánh 2 + 2 với 4 và kiểm tra số nguyên âm. | ASSERT_EQ_INT nhận đúng cả số dương lẫn số âm. |
| [`test_assert_str_eq`](../src/tests/unit/test_minitest.c#L14) | So sánh hai chuỗi giống nhau và hai chuỗi rỗng. | ASSERT_STR_EQ xác nhận cả hai cặp khớp. |
| [`test_assert_null`](../src/tests/unit/test_minitest.c#L19) | Truyền một con trỏ NULL và một con trỏ hợp lệ cho hai phép kiểm tương ứng. | ASSERT_NULL và ASSERT_NOT_NULL đánh giá đúng. |
| [`test_assert_near`](../src/tests/unit/test_minitest.c#L26) | So sánh 0.1 + 0.2 với 0.3 bằng sai số 1e-9. | ASSERT_NEAR chấp nhận chênh lệch dấu phẩy động nằm trong dung sai. |

### `test_netutil.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_invalid_arguments`](../src/tests/unit/test_netutil.c#L25) | Gọi các hàm mạng bằng socket không hợp lệ, địa chỉ sai hoặc cổng ngoài phạm vi. | Các hàm trả lỗi thay vì tiếp tục với đầu vào sai. |
| [`test_tcp_loopback_send_all_and_recv_timeout`](../src/tests/unit/test_netutil.c#L60) | Mở TCP loopback trên cổng được cấp, kết nối, truyền dữ liệu và thử chờ khi không có dữ liệu. | Hai phía truyền nhận được nội dung và thao tác đọc trả đúng trạng thái khi hết thời gian chờ. |
| [`test_udp_loopback_and_broadcast_socket`](../src/tests/unit/test_netutil.c#L130) | Mở UDP loopback, thử dùng lại cổng và tạo socket broadcast. | Có thể nhận datagram đúng nội dung và dùng tùy chọn socket theo yêu cầu. |

### `test_options.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_minimal_options_and_defaults`](../src/tests/unit/test_options.c#L25) | Chỉ truyền --type pump, --id P01 và --port 7002. | Nhận đúng loại, ID, cổng và điền các tùy chọn còn lại theo mặc định. |
| [`test_all_options`](../src/tests/unit/test_options.c#L39) | Truyền đầy đủ nhóm tham số của ca kiểm thử, gồm nguồn dữ liệu, log, mật khẩu và hệ số thời gian. | Các trường cấu hình nhận đúng giá trị tương ứng. |
| [`test_type_is_case_insensitive`](../src/tests/unit/test_options.c#L58) | Truyền tên loại thiết bị có chữ hoa lẫn chữ thường. | Vẫn ánh xạ sang loại thiết bị tương ứng. |
| [`test_help`](../src/tests/unit/test_options.c#L66) | Truyền --help hoặc -h. | Hàm phân tích trả 1 để báo cần in trợ giúp. |
| [`test_missing_required`](../src/tests/unit/test_options.c#L72) | Lần lượt bỏ --type, --id hoặc --port. | Trả lỗi và thông báo đúng tùy chọn bắt buộc còn thiếu. |
| [`test_invalid_values`](../src/tests/unit/test_options.c#L83) | Thử loại không tồn tại, ID sai, cổng ngoài phạm vi hoặc hệ số không hợp lệ. | Phân tích đối số thất bại. |
| [`test_too_long_strings`](../src/tests/unit/test_options.c#L98) | Truyền chuỗi vượt giới hạn cho mật khẩu, thư mục hoặc địa chỉ bind. | Tham số quá dài bị từ chối. |
| [`test_unknown_option_and_missing_value`](../src/tests/unit/test_options.c#L108) | Truyền tùy chọn lạ, bỏ giá trị của tùy chọn hoặc truyền argv sai. | Hàm trả lỗi và nêu tùy chọn liên quan khi có. |
| [`test_usage_text`](../src/tests/unit/test_options.c#L118) | Gọi options_usage và đọc nội dung in ra. | Văn bản trợ giúp có tham số loại thiết bị và cổng quét mặc định 9999. |

### `test_proto.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_dev_type_conversions`](../src/tests/unit/test_proto.c#L7) | Đổi mã loại thiết bị sang chuỗi và đổi ngược các tên hợp lệ hoặc lạ. | SENSOR, PUMP, FERT và LIGHT ánh xạ đúng, giá trị lạ được xử lý theo mã không xác định. |
| [`test_code_tables_and_cmd_names`](../src/tests/unit/test_proto.c#L22) | Tra các mã phản hồi và tên lệnh. | Mã xác định sinh đúng tên giao thức và giá trị ngoài danh sách được xử lý. |
| [`test_parse_connect`](../src/tests/unit/test_proto.c#L66) | Phân tích CONNECT có app_id, mật khẩu và CRLF. Thử thêm các dạng thiếu hoặc thừa tham số. | Dạng đúng cho CMD_CONNECT cùng hai tham số. Dạng sai trả lỗi. |
| [`test_parse_common_commands`](../src/tests/unit/test_proto.c#L81) | Phân tích các lệnh chung như INFO, STATUS, POWER, PARAMS, PASSWD hoặc LOG. | Nhận đúng token, loại lệnh và số đối số của từng lệnh. |
| [`test_parse_device_specific_commands`](../src/tests/unit/test_proto.c#L125) | Phân tích các lệnh riêng như DATA, HISTORY, FEED, PUMP, FERTILIZE và LIGHT. | Lệnh và tham số hợp lệ được nhận, đối số thừa hoặc sai bị từ chối. |
| [`test_parse_set_commands`](../src/tests/unit/test_proto.c#L166) | Phân tích các biến thể SET cho cảm biến, bơm, bộ bón và đèn. | Nhận đúng dạng đối số và trả lỗi khi thiếu hoặc sai khuôn dạng. |
| [`test_parse_errors_and_edge_cases`](../src/tests/unit/test_proto.c#L196) | Thử lệnh rỗng, con trỏ NULL, token thiếu, tên lạ và các đầu vào biên. | Parser trả mã lỗi phù hợp và không nhận nhầm lệnh. |
| [`test_check_device_support`](../src/tests/unit/test_proto.c#L228) | Đối chiếu lệnh hợp lệ với các loại thiết bị có hoặc không hỗ trợ. | Loại hỗ trợ trả PROTO_OK, trường hợp còn lại trả PROTO_UNSUPPORTED. |
| [`test_format_and_parse_reply`](../src/tests/unit/test_proto.c#L282) | Tạo rồi phân tích phản hồi thông thường và phản hồi nhiều dòng, sau đó thử dữ liệu lỗi. | Mã, nội dung và tiêu đề nhiều dòng được phân tích đúng. Dạng sai bị từ chối. |
| [`test_scan_and_device_messages`](../src/tests/unit/test_proto.c#L332) | Định dạng và phân tích SCAN cùng DEVICE, rồi thử dữ liệu quét sai. | Trích đúng app_id, ID, loại và cổng hợp lệ. Thông điệp sai bị loại. |

### `test_pump_device.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_parameters_restart_and_secret_redaction`](../src/tests/unit/test_pump_device.c#L37) | Đổi thông số bơm và liên kết cảm biến, khởi động lại rồi đọc PARAMS. | Cấu hình mới được nạp lại. Thông tin liên kết hiện host và cổng mà không lộ mật khẩu. |
| [`test_validation_power_and_unconfigured_sensor`](../src/tests/unit/test_pump_device.c#L61) | Thử giá trị lỗi, lệnh PUMP khi tắt nguồn và khi chưa cấu hình cảm biến liên kết. | Các trường hợp bị từ chối theo trạng thái, không xác nhận đã tưới. |
| [`test_save_failure_rolls_back_all_configuration`](../src/tests/unit/test_pump_device.c#L82) | Đổi cấu hình trong lúc đường dẫn trạng thái không ghi được. | Báo lỗi và hoàn nguyên thông số, cấu hình liên kết đã thay đổi. |
| [`test_corrupt_and_legacy_state`](../src/tests/unit/test_pump_device.c#L96) | Khởi động từ dữ liệu cũ thiếu trường mới hoặc trạng thái hỏng. | Dữ liệu cũ hợp lệ nạp được với mặc định, dữ liệu hỏng bị từ chối. |

### `test_scan_client.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_scan_dedup_and_garbage_packets`](../src/tests/unit/test_scan_client.c#L67) | Gửi bản tin quét đến IP/cổng sai và nhận xen kẽ các bản tin DEVICE hợp lệ, trùng và sai. | Đầu vào sai bị từ chối. Kết quả chỉ giữ thiết bị hợp lệ và loại trùng. |
| [`test_client_split_lines_and_errors`](../src/tests/unit/test_scan_client.c#L142) | Cho client TCP làm việc với đầu vào sai, phản hồi bị chia nhỏ hoặc phản hồi lỗi từ thiết bị giả. | Client ghép và đọc đúng phản hồi hợp lệ, chuyển mã lỗi và xử lý tình huống giao tiếp thất bại. |

### `test_sensor_device.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_sensor_commands_and_sample_log`](../src/tests/unit/test_sensor_device.c#L45) | Khởi động cảm biến, lấy PARAMS và DATA, tạo tác động rồi xem HISTORY và LOG. | Chu kỳ mặc định đúng, mẫu và lịch sử có đúng số liệu, hoạt động đo được ghi log. |
| [`test_power_pause_and_resume`](../src/tests/unit/test_sensor_device.c#L71) | Tắt nguồn, cho thời gian trôi qua và thử các lệnh riêng của cảm biến, sau đó bật lại. | Không ghi mẫu khi tắt, lệnh riêng trả 204, sau khi bật mẫu tiếp tục theo chu kỳ. |
| [`test_interval_persistence_and_legacy_state`](../src/tests/unit/test_sensor_device.c#L96) | Đặt INTERVAL bằng 1440, khởi động lại và thử nạp trạng thái cũ. | Chu kỳ đã lưu được nạp lại, trạng thái cũ thiếu INTERVAL dùng giá trị mặc định. |
| [`test_invalid_args_and_save_rollback`](../src/tests/unit/test_sensor_device.c#L119) | Gửi SET hoặc FEED sai rồi tạo lỗi ghi tệp khi đổi chu kỳ. | Đối số sai trả 202. Lỗi lưu trả 999 và giữ trạng thái trước đó. |
| [`test_history_limit_and_small_output`](../src/tests/unit/test_sensor_device.c#L140) | Tạo lịch sử dài, hỏi HISTORY 10000 và thử bộ đệm phản hồi nhỏ. | Tối đa 100 mẫu được trả. Bộ đệm thiếu chỗ làm lời gọi báo lỗi. |
| [`test_poll_deadlines`](../src/tests/unit/test_sensor_device.c#L159) | Đặt đồng hồ ở các thời điểm trước và tới hạn ghi mẫu rồi gọi hàm tính timeout. | Thời gian chờ tôn trọng yêu cầu gọi và thời điểm mẫu kế tiếp. |

### `test_sensor_transport.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_link_authentication_and_partial_writes`](../src/tests/unit/test_sensor_transport.c#L75) | Mô phỏng phiên xác thực, gửi TCP chỉ được một phần mỗi lần, sau đó đọc độ ẩm và gửi lệnh cấp nước. | Xác thực và gửi đủ dữ liệu, phân tích đúng độ ẩm 42,5 và nhận mã 100 khi tưới thành công. |
| [`test_link_reconnects_only_for_explicit_token_rejection`](../src/tests/unit/test_sensor_transport.c#L93) | Mô phỏng phản hồi từ chối token rồi một lỗi giao tiếp khác trong lúc cấp nước. | Liên kết chỉ tái xác thực khi có từ chối token rõ ràng và không tự gửi lại thao tác chưa rõ kết quả. |
| [`test_transport_errors_and_invalid_samples`](../src/tests/unit/test_sensor_transport.c#L108) | Thử deadline đã qua, lỗi truyền nhận và phản hồi chứa số đo sai. | Trả mã lỗi 999 và dọn socket theo trạng thái lỗi. |
| [`test_pump_adapter_counts_only_confirmed_water`](../src/tests/unit/test_sensor_transport.c#L142) | Chạy bơm qua các lượt không xác nhận được và một lượt tưới được xác nhận. | Tổng nước chỉ cộng lượng được xác nhận, trạng thái liên kết phản ánh lượt đọc lỗi. |
| [`test_fert_adapter_tracks_partial_dose`](../src/tests/unit/test_sensor_transport.c#L166) | Mô phỏng bón NPK được xác nhận nhưng phần cấp nước thất bại. | Cộng lượng NPK đã xác nhận và giữ tổng nước ở 0. |

### `test_server_dispatch.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_open_failure_releases_sockets`](../src/tests/unit/test_server_dispatch.c#L113) | Giả lập việc mở socket TCP hoặc UDP thất bại ở từng bước. | Server báo lỗi và đóng các tài nguyên đã mở. |
| [`test_poll_udp_and_partial_tcp`](../src/tests/unit/test_server_dispatch.c#L126) | Cho poll nhận bản tin UDP và các mẩu TCP của một dòng. | Server trả bản tin khám phá, ghép dòng TCP và tiếp tục gọi xử lý thiết bị. |
| [`test_client_lifecycle_and_io_errors`](../src/tests/unit/test_server_dispatch.c#L146) | Giả lập client đến, đọc lỗi, đóng kết nối và lỗi nhập/xuất. | Server cập nhật danh sách client, dọn các socket lỗi và giữ các client còn hoạt động. |
| [`test_capacity_and_idle_clients`](../src/tests/unit/test_server_dispatch.c#L169) | Thêm client vượt giới hạn và để một client im lặng đến hạn. | Client vượt giới hạn bị từ chối, client quá hạn bị đóng. |
| [`test_bad_frame_recovers`](../src/tests/unit/test_server_dispatch.c#L188) | Đưa frame lỗi trước một dòng lệnh hợp lệ. | Server trả lỗi cho frame hỏng và trả lời đúng lệnh tiếp theo. |

### `test_session.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_connect_ok_returns_valid_token`](../src/tests/unit/test_session.c#L13) | Kết nối bằng app_id và mật khẩu hợp lệ. | Tạo token đúng định dạng và dùng được token để tìm lại app_id. |
| [`test_reconnect_returns_same_token`](../src/tests/unit/test_session.c#L23) | Kết nối lại cùng app_id trong cùng phiên thiết bị. | Trả token đã cấp cho app đó. |
| [`test_two_apps_get_different_tokens`](../src/tests/unit/test_session.c#L32) | Kết nối hai app_id khác nhau. | Mỗi app có token riêng và được tra cứu đúng. |
| [`test_validate_rejects_bad_tokens`](../src/tests/unit/test_session.c#L43) | Thử xác thực bằng token sai hoặc không hợp lệ. | Không tìm được phiên tương ứng. |
| [`test_wrong_password`](../src/tests/unit/test_session.c#L55) | Kết nối với mật khẩu sai. | Trả mã 200 và không cấp token sử dụng được. |
| [`test_bad_arguments`](../src/tests/unit/test_session.c#L63) | Truyền dữ liệu bắt buộc NULL hoặc app_id sai định dạng. | Trả lỗi tham số theo hợp đồng của hàm. |
| [`test_too_many_apps`](../src/tests/unit/test_session.c#L77) | Kết nối đủ 16 app rồi yêu cầu thêm một app mới. | App vượt giới hạn nhận mã 205. |
| [`test_lock_after_five_failures`](../src/tests/unit/test_session.c#L91) | Nhập sai mật khẩu 5 lần từ cùng một app. | App đó bị khóa và không thể tiếp tục xác thực ngay. |
| [`test_lock_expires_after_30_seconds`](../src/tests/unit/test_session.c#L107) | Thử lại khi chưa hết và ngay sau thời hạn khóa 30 giây mô phỏng. | Còn trong hạn bị từ chối. Hết hạn có thể xác thực lại. |
| [`test_lock_expired_then_fail_counter_restarts`](../src/tests/unit/test_session.c#L120) | Sau khi hết khóa, nhập sai trở lại. | Lượt sai mới bắt đầu đếm lại và được khóa khi đạt ngưỡng. |
| [`test_success_resets_fail_counter`](../src/tests/unit/test_session.c#L135) | Nhập đúng một lần sau chuỗi sai chưa đủ khóa rồi thử nhập sai tiếp. | Lần đúng xóa chuỗi sai trước đó. |
| [`test_is_locked_edge_cases`](../src/tests/unit/test_session.c#L149) | Truy vấn trạng thái khóa với các app và tham số ở trường hợp biên. | Chỉ app có bản ghi khóa còn hạn mới được coi là đang khóa. |
| [`test_fail_table_evicts_oldest`](../src/tests/unit/test_session.c#L157) | Ghi nhận lỗi cho nhiều app đến khi bảng theo dõi đầy. | Bản ghi cũ nhất bị thay khi cần chỗ theo dõi app mới. |
| [`test_revoke_others_keeps_one`](../src/tests/unit/test_session.c#L173) | Thu hồi các phiên khác và truyền token cần giữ. | Token được giữ vẫn hợp lệ, các token còn lại bị vô hiệu. |
| [`test_revoke_all_and_reconnect_gets_new_token`](../src/tests/unit/test_session.c#L187) | Thu hồi toàn bộ phiên rồi kết nối lại. | Các token cũ mất hiệu lực và kết nối lại được cấp token mới. |

### `test_simclock.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_init_and_advance`](../src/tests/unit/test_simclock.c#L5) | Khởi tạo bằng hệ số hoặc thời điểm sai, rồi chạy đồng hồ với hệ số 60. | Cấu hình sai bị từ chối. Đồng hồ hợp lệ tiến theo tỉ lệ thời gian đã chọn. |
| [`test_to_real_ms`](../src/tests/unit/test_simclock.c#L32) | Chuyển khoảng thời gian mô phỏng sang thời gian thật, kể cả giá trị nhỏ, 0 và âm. | Chia theo hệ số, có xử lý làm tròn và các giá trị không dương. |
| [`test_minute_of_day_and_format`](../src/tests/unit/test_simclock.c#L43) | Tính phút trong ngày và định dạng timestamp, có mốc 06:30:45 UTC và Unix epoch. | Tính đúng phút và sinh chuỗi UTC đúng định dạng. |
| [`test_real_ms`](../src/tests/unit/test_simclock.c#L63) | Đọc đồng hồ hệ thống hai lần. | Giá trị là timestamp mili giây hợp lệ và lần sau không nhỏ hơn lần trước trong ca thử. |

### `test_sqlite_store.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_catalog_survives_failed_save`](../src/tests/unit/test_sqlite_store.c#L7) | Lưu một vườn có hai thiết bị, sau đó thử lưu danh sách có hai bản ghi cùng ID. | Giao dịch lỗi bị hủy toàn bộ, danh sách cũ và app_id còn nguyên. |
| [`test_device_settings_are_isolated`](../src/tests/unit/test_sqlite_store.c#L39) | Lưu mật khẩu và POWER riêng cho hai thiết bị rồi đọc lại từng ID. | Cấu hình không lẫn giữa hai thiết bị và thiết bị chưa lưu báo chưa có dữ liệu. |
| [`test_samples_restore_latest_for_the_right_sensor`](../src/tests/unit/test_sqlite_store.c#L64) | Ghi lịch sử của S01 vào SQLite rồi khôi phục cho S02 và S01. | S02 không lấy nhầm mẫu. S01 nhận đúng số mẫu và timestamp mới nhất. |

### `test_store.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_set_get_and_override`](../src/tests/unit/test_store.c#L43) | Đặt giá trị mới, ghi đè một khóa và đọc lại các khóa có dữ liệu rỗng hoặc chứa khoảng trắng bên trong. | Ghi đè không làm tăng số khóa và giá trị hợp lệ được giữ nguyên. |
| [`test_set_rejects_invalid`](../src/tests/unit/test_store.c#L59) | Đưa khóa, giá trị sai, dài quá giới hạn, NULL hoặc chứa ký tự điều khiển. | Từ chối và giữ bảng cấu hình. |
| [`test_table_full`](../src/tests/unit/test_store.c#L84) | Điền đầy bảng rồi thử thêm khóa mới và ghi đè khóa cũ. | Thêm mới thất bại, ghi đè khóa cũ vẫn được. |
| [`test_password_rules`](../src/tests/unit/test_store.c#L97) | Thử mật khẩu đúng phạm vi, rỗng, quá ngắn/dài hoặc chứa ký tự không hợp lệ. | Chỉ mật khẩu đúng quy tắc được nhận và có thể so khớp. |
| [`test_save_and_load_roundtrip`](../src/tests/unit/test_store.c#L120) | Lưu cấu hình và mật khẩu xuống tệp rồi tạo cấu trúc mới để nạp lại. | Giá trị sau khi đọc khớp cấu hình đã lưu. |
| [`test_save_overwrites_and_creates_dir`](../src/tests/unit/test_store.c#L149) | Lưu khi thư mục chưa có rồi lưu đè với dữ liệu mới. | Tạo được thư mục và lần sau đọc đúng dữ liệu mới. |
| [`test_load_not_found_keeps_store`](../src/tests/unit/test_store.c#L168) | Gọi store_load khi không có tệp trạng thái. | Trả STORE_NOT_FOUND và giữ giá trị đang có trong bộ nhớ. |
| [`test_load_accepts_comments_blank_and_crlf`](../src/tests/unit/test_store.c#L178) | Nạp tệp có chú thích, dòng trống và xuống dòng CRLF. | Bỏ qua chú thích và dòng trống, đọc đúng các cặp khóa–giá trị. |
| [`test_load_duplicate_key_last_wins`](../src/tests/unit/test_store.c#L191) | Nạp tệp có cùng khóa được ghi nhiều lần. | Giá trị ở dòng cuối cùng của khóa được giữ. |
| [`test_load_corrupt_files`](../src/tests/unit/test_store.c#L214) | Nạp các tệp trạng thái sai cú pháp hoặc thiếu trường mật khẩu. | Trả STORE_ERR và không nạp dữ liệu không hợp lệ. |
| [`test_load_too_many_entries_is_corrupt`](../src/tests/unit/test_store.c#L231) | Nạp tệp chứa nhiều khóa hơn sức chứa. | Xem tệp là không hợp lệ và trả STORE_ERR. |
| [`test_load_directory_instead_of_file`](../src/tests/unit/test_store.c#L243) | Tạo thư mục thay cho tệp trạng thái rồi gọi load. | Trả lỗi đọc trạng thái. |
| [`test_invalid_arguments`](../src/tests/unit/test_store.c#L254) | Truyền con trỏ NULL, ID hoặc đường dẫn không hợp lệ cho các hàm lưu/đọc. | Hàm báo lỗi thay vì thao tác tệp. |
| [`test_save_requires_password`](../src/tests/unit/test_store.c#L274) | Thử lưu khi cấu trúc chưa có mật khẩu. | Từ chối ghi tệp trạng thái. |
| [`test_save_fails_when_dir_is_a_file`](../src/tests/unit/test_store.c#L282) | Dùng một tệp thường thay cho thư mục lưu. | Phát hiện không thể ghi và trả lỗi. |
| [`test_save_fails_when_path_too_long`](../src/tests/unit/test_store.c#L297) | Dùng đường dẫn vượt giới hạn bộ đệm. | Ghi thất bại và không tạo trạng thái ở đường dẫn bị cắt ngắn. |

### `test_util.c`

| Hàm kiểm thử | Dữ liệu và thao tác | Kết quả được kiểm tra |
| --- | --- | --- |
| [`test_random_hex`](../src/tests/unit/test_util.c#L8) | Gọi hàm sinh chuỗi hex với độ dài hợp lệ và tham số sai. | Trường hợp hợp lệ trả chuỗi hex đúng độ dài và kết thúc NUL. Trường hợp sai báo lỗi. |
| [`test_trim_and_str_copy`](../src/tests/unit/test_util.c#L41) | Cắt khoảng trắng và sao chép chuỗi vào bộ đệm đủ hoặc thiếu chỗ. | Trim giữ đúng nội dung. Sao chép xử lý giới hạn bộ đệm theo hợp đồng. |
| [`test_valid_id_and_hex`](../src/tests/unit/test_util.c#L66) | Kiểm tra ID và chuỗi hex đúng/sai định dạng hoặc độ dài. | Chỉ dữ liệu đúng bộ ký tự và độ dài yêu cầu được nhận. |
| [`test_parse_int_and_double`](../src/tests/unit/test_util.c#L85) | Phân tích chuỗi số nguyên và số thực ở trong/ngoài miền cho phép. | Trả đúng giá trị hợp lệ và từ chối chuỗi sai hoặc vượt miền. |
| [`test_hhmm`](../src/tests/unit/test_util.c#L120) | Phân tích giờ hợp lệ và sai theo định dạng HH:MM. | Giờ đúng được đổi sang phút trong ngày, giờ sai bị từ chối. |
