# Kịch bản kiểm thử Vườn tự động

Các bảng ghi **kết quả mong đợi** để đối chiếu khi chạy. Điền kết quả thực tế, thời điểm và bằng chứng khi nghiệm thu.

## Chuẩn bị trên Windows và Ubuntu/WSL

Trong Ubuntu, mở thư mục dự án, biên dịch và chạy các thiết bị trên cổng demo. Lần đầu, nếu thiếu `make` hoặc `gcc`, cài `build-essential` trong Ubuntu.

```bash
cd /mnt/d/2026.1/Thuc_hanh_lap_trinh_mang/FinalProject
make
trial=$(mktemp -d)
./build/device_sim --type sensor --id S01 --port 7001 --password 1234 --timescale 60 --state-dir "$trial/state" --log-dir "$trial/logs" &
sensor_pid=$!
./build/device_sim --type pump --id P01 --port 7002 --password 1234 --timescale 60 --state-dir "$trial/state" --log-dir "$trial/logs" &
pump_pid=$!
./build/device_sim --type fert --id F01 --port 7003 --password 1234 --timescale 60 --state-dir "$trial/state" --log-dir "$trial/logs" &
fert_pid=$!
./build/device_sim --type light --id L01 --port 7004 --password 1234 --timescale 60 --state-dir "$trial/state" --log-dir "$trial/logs" &
light_pid=$!
printf 'Dữ liệu kiểm thử: %s\n' "$trial"
```

Giữ tab Ubuntu mở. Dùng thư mục trạng thái này cho các ca kiểm tra khởi động lại. Để thử với dữ liệu sạch, hãy dừng các thiết bị, tạo mới `trial` và chạy lại khối lệnh. Nếu cổng báo đang bận, kiểm tra xem có phiên demo khác đang chạy trước khi khởi động thêm.

Mở tab Ubuntu thứ hai để điều khiển thiết bị.

```bash
cd /mnt/d/2026.1/Thuc_hanh_lap_trinh_mang/FinalProject
control_dir=$(mktemp -d)
./build/controller --data-dir "$control_dir"
```

Tạo vườn, quét rồi thêm `S01`, `P01`, `F01`, `L01`. Vào mục **Thiết bị trong vườn**, chọn thiết bị và dùng mật khẩu demo `1234`. Trong các bảng, `DATA` và `HISTORY` nằm trong menu thông tin của cảm biến. `PUMP`, `FERTILIZE` và `LIGHT` nằm ở **Điều khiển trực tiếp**. Dùng `PARAMS` để xác nhận giá trị đã lưu, `STATUS` để xem trạng thái và `LOG` để xác nhận hành động.

## Chạy thử nhanh cảm biến

1. Chọn `S01`, kết nối bằng mật khẩu `1234`, rồi chọn lệnh `DATA` trong menu thông tin thiết bị.
2. Kiểm tra phản hồi và các chỉ số độ ẩm, N, P, K. Dữ liệu khi vừa khởi động là khoảng **60%** và **50/50/50**, rồi giảm nhẹ theo thời gian giả lập.
3. Đặt **Chu kỳ đo** là `1`. Chờ vài giây thật, rồi bấm **Lịch sử đo**. Bạn sẽ thấy thêm mẫu. Với `--timescale 60`, một phút giả lập tương ứng một giây thật.
4. Nếu muốn minh họa sự thay đổi rõ hơn, thực hiện tiếp ca **P02**, rồi quay lại đọc cảm biến. Hãy ghi lại hai giá trị độ ẩm trước và sau.

## Lệnh chung trong controller

| Mã | Cách thử | Kết quả mong đợi |
|---|---|---|
| W01 | Trong controller, lần lượt chọn cảm biến, bơm, bộ bón phân và đèn. | Hiện đúng loại thiết bị và các thao tác, thông số tương ứng. |
| W02 | Thử mật khẩu `wrong` một lần, rồi nhập lại `1234`. | Lần đầu báo thiết bị từ chối kết nối. Lần sau đọc trạng thái được. |
| W03 | Khi một thiết bị đang tắt tiến trình, chọn thiết bị đó và xem trạng thái. Khởi động thiết bị rồi thử lại. | Controller báo lỗi kết nối. Khi chạy lại, thao tác thành công sau khi kết nối lại nếu token cũ hết hiệu lực. |
| W04 | Trên từng thiết bị đang chạy, bấm Trạng thái, Thông số, Nhật ký. | Trả đúng ID, trạng thái, thông số theo loại và các dòng log. Nhật ký không hiện mật khẩu. |
| W05 | Tắt nguồn trong controller, kiểm tra Trạng thái, rồi thử một thao tác vận hành phù hợp. Bật nguồn lại. | Trạng thái là `power=OFF`, lệnh vận hành bị từ chối với `204`; vẫn đọc được Trạng thái, Thông số và Nhật ký. Bật lại thì thao tác được. |
| W06 | Lưu một giá trị ngoài phạm vi, chẳng hạn công suất `401`. Xem Thông số sau đó. | Có phản hồi lỗi. Giá trị hợp lệ trước đó vẫn còn. |
| W07 | Nhập mục menu hoặc giá trị không hợp lệ rồi thử lại với giá trị đúng. | Menu báo lỗi và vẫn nhận thao tác hợp lệ tiếp theo. |

## Cảm biến và bơm tưới

Trước các ca P02–P05, chọn **Bơm tưới** và lưu **Cảm biến liên kết** là `127.0.0.1 7001 1234`. Đặt chu kỳ cảm biến là `1` và lưu lại mẫu trước khi tác động. Khi cần cách ly ca tưới trực tiếp, đặt lịch `NONE` và `HMIN=0`.

| Mã | Cách thử | Kết quả mong đợi |
|---|---|---|
| S01 | Đọc cảm biến mới, chờ thêm mẫu và xem Lịch sử đo. | `DATA` hiện mẫu mới nhất. Lịch sử có timestamp theo thứ tự cũ đến mới. Số liệu nằm trong phạm vi mô phỏng. |
| S02 | Đặt chu kỳ `1`, thử lưu `0` và `1441`. Khởi động lại với cùng thư mục state. | `1` được chấp nhận. `0` và `1441` bị từ chối. Chu kỳ đã lưu vẫn là `1` sau restart. |
| S03 | Quan sát lịch sử, tắt nguồn vài chu kỳ, bật lại và quan sát tiếp. | Không tạo mẫu trong khoảng tắt. Mẫu mới tiếp tục theo chu kỳ khi bật lại. |
| P01 | Lưu `HMIN=30`, `HMAX=70`, `VOLUME=1`. Thử `HMIN=70` và `VOLUME=0`. | Cấu hình hợp lệ lưu được. Ngưỡng bằng nhau và lượng tưới bằng 0 bị từ chối. |
| P02 | Tắt lịch và ngưỡng tự động như hướng dẫn, đọc độ ẩm, rồi bấm **Tưới ngay** với `1` lít. | Bơm báo đã tưới. Nhật ký có lệnh trực tiếp, độ ẩm tăng khoảng 8 điểm phần trăm ở mẫu kế tiếp nếu chưa chạm 100%. |
| P03 | Với đất khoảng 60%, lịch `NONE`, thể tích `1`, đặt `HMIN=65` và thoát controller. Mở lại để xem log và mẫu đo. | Bơm tự tưới khi độ ẩm dưới ngưỡng. Log có `AUTO low moisture`. Sau khi mẫu đo vượt 65%, bơm dừng tưới theo ngưỡng. |
| P04 | Kiểm tra riêng hai ca lịch với `HMIN=0`: đến mốc lịch khi độ ẩm bằng hoặc dưới `HMAX`, và khi vượt `HMAX`. Ưu tiên integration test cho điều kiện đúng bằng ngưỡng. | Trường hợp đầu tưới một lần tại mốc. Trường hợp vượt ngưỡng không tưới. Một mốc chỉ được xét một lần trong ngày UTC. |
| P05 | Dừng cảm biến hoặc đặt sai mật khẩu liên kết, thử tưới trực tiếp rồi khôi phục cảm biến. | Khi không liên lạc được, bơm báo lỗi hoặc ghi WARN. Tổng lượng tưới đã xác nhận không tăng nếu thiếu xác nhận. Sau khi khôi phục, có thể tưới lại. |
| P06 | Qua test tự động, xét hai lần tưới tự động cách nhau dưới 10 phút giả lập, rồi xét đúng mốc 10 phút khi đất vẫn khô. | Lần tự động thứ hai bị chặn trong khoảng chờ. Tới mốc đủ 10 phút thì có thể tưới lại. |

## Bộ bón phân NPK và đèn quang hợp

Trước các ca F01–F04, liên kết **Bộ bón phân** với `127.0.0.1 7001 1234`. Tạm dừng tưới tự động của bơm để dễ quy kết thay đổi độ ẩm. Tránh dùng số liệu đã gần giới hạn 100 khi so sánh trước và sau.

| Mã | Cách thử | Kết quả mong đợi |
|---|---|---|
| F01 | Đặt các ngưỡng 0, `CONC=6`, `VOLUME=1`, `NPK_RATIO=2:1:3`. Bấm **Bón phân ngay**. | Bón trực tiếp dù không thiếu chất. Khi cả hai lệnh được xác nhận, mẫu sau tăng N/P/K khoảng 2/1/3 và độ ẩm tăng khoảng 8 điểm, trước khi áp dụng giới hạn của mô hình. |
| F02 | Thử riêng từng lần chỉ N, P hoặc K dưới ngưỡng. Ví dụ mẫu mới khoảng 50, đặt `NMIN=55`, `PMIN=KMIN=0`. Quan sát log khi thoát rồi chạy lại controller. | Một chất dưới ngưỡng đủ kích hoạt bón tự động. Có log AUTO và cập nhật ở mẫu đo sau. Dùng test tự động để khoanh đúng thời điểm cooldown và trường hợp bằng ngưỡng. |
| F03 | Thử `NMIN=101`, `CONC=0` hoặc `NPK_RATIO=0:0:0`, sau đó kiểm tra Thông số. | Cấu hình sai bị từ chối và giữ các giá trị hợp lệ trước đó. |
| F04 | Chạy integration test cho phản hồi mất giữa hai lệnh cấp NPK và cấp nước. | Thiết bị ghi rõ kết quả từng bước. Chỉ cộng lượng được xác nhận, ghi WARN và áp dụng cooldown, không tự gửi lại liều chưa rõ kết quả. |
| L01 | Đặt công suất `150`, lịch `NONE`, rồi bấm **Bật đèn** và **Tắt đèn**. Kiểm tra trạng thái sau mỗi lần. | `light=ON` rồi `light=OFF`. `watt=150`. Có dấu hiệu override và log lệnh trực tiếp. |
| L02 | Thử lịch cùng ngày, qua nửa đêm và hai khung chồng nhau. Dùng integration test để điều khiển thời gian tới sát mốc. | Bật ở đầu khung, tắt ở cuối, xử lý qua nửa đêm và lấy hợp các khung chồng nhau. |
| L03 | Bật/tắt đèn trực tiếp khi có lịch, rồi tiến tới mốc đầu hoặc cuối khung tiếp theo. | Override hết hiệu lực tại mốc đó và đèn trở về trạng thái theo lịch. |
| L04 | Với override đang bật, đổi công suất, đổi lịch, thử tắt/bật nguồn và khởi động lại. | Đổi công suất giữ override. Đổi lịch hoặc tắt nguồn hủy override. Restart giữ công suất và lịch, không khôi phục override. |
| L05 | Thử lịch `06:00-06:00`, giờ sai, khung trùng hoặc công suất `401`. | Thiết bị từ chối và giữ cấu hình cũ. |

Để quan sát lịch thủ công dễ hơn, chạy thiết bị với `--timescale 1`, xem `date -u` trong Ubuntu rồi chọn mốc cách giờ hiện tại vài phút. Các ca bằng ngưỡng, qua nửa đêm và mốc chính xác ưu tiên dùng bộ test tự động.

## Controller dòng lệnh, giao thức và mạng

Dùng controller đã khởi động ở trên. Để thử lưu qua khởi động lại, chạy lại với cùng `--data-dir "$control_dir"`. Các ca giao thức chi tiết có thể chạy bằng bộ test hiện có thay cho việc gõ lệnh tay.

| Mã | Cách thử | Kết quả mong đợi |
|---|---|---|
| C01 | Quét UDP với bốn tiến trình đang chạy. Dừng một thiết bị rồi quét lại. | Danh sách có ID, loại, địa chỉ và cổng đúng. Thiết bị đã dừng không có trong lần quét mới. |
| C02 | Tạo hai vườn, đổi thông tin một vườn, thêm/xóa một thiết bị, thử thêm trùng ID, rồi thoát và mở lại controller dùng cùng thư mục dữ liệu. | Vườn và danh sách thiết bị lưu đúng. Thêm trùng bị từ chối. |
| C03 | Kết nối bằng mật khẩu đúng và sai. Kiểm tra dùng lại token hợp lệ và lỗi token thiếu hoặc sai. | Mật khẩu đúng trả token; sai nhận `200`. Lệnh dùng token thiếu hoặc sai nhận `201`. |
| C04 | Dùng hai phiên, đổi mật khẩu từ phiên A, rồi thử phiên B và kết nối lại. Chạy ca riêng với thiết bị demo hoặc đổi lại `1234` sau khi thử. | Token phiên B bị thu hồi. Mật khẩu cũ bị từ chối, mật khẩu mới hoạt động và tồn tại qua restart. |
| C05 | Chạy test nhiều lần nhập sai từ cùng app ID và mở khóa. | Sau chuỗi sai, phiên nhận `206 LOCKED` trong thời gian khóa. Sau khi hết hạn có thể kết nối lại. |
| N01 | Chạy ca trong `test_linebuf`, `test_device_server` và `make loadtest` để gửi một lệnh thành nhiều lần và nhiều lệnh cùng một lần. | Server ghép dòng thiếu, tách đúng các dòng hoàn chỉnh và trả phản hồi đúng thứ tự. |
| N02 | Chạy các ca dòng quá dài, lệnh sai tham số, lệnh không hỗ trợ hoặc client ngắt kết nối. | Server xử lý lỗi theo giao thức và vẫn phục vụ lệnh tiếp theo trên các kết nối còn hợp lệ. |
| N03 | Quan sát nhiều kết nối, mất kết nối hoặc hết hạn chờ cảm biến trong các integration test sẵn có. | Server tiếp tục phục vụ. Các kết quả chưa được xác nhận không được tính thành công. |

## Bộ kiểm thử tự động, coverage và tải

Chạy trong Ubuntu từ `FinalProject`.

```bash
make test
make coverage-unit
make coverage
make loadtest
```

- `make test` biên dịch và chạy unit test cùng integration test. Chờ dòng **TẤT CẢ TEST ĐẠT** và ghi lại số test đạt/lỗi từ đầu ra.
- `make coverage-unit` dùng Python 3 và GCC/gcov để đo dòng mã trong `src/` sau khi chỉ chạy bộ unit test. Lệnh trả lỗi nếu coverage không lớn hơn 90%.
- `make coverage` xuất `build/coverage/lines.txt` cho cả unit và integration test. Nếu có `gcovr`, lệnh cũng tạo `build/coverage/index.html`.
- `make loadtest` tự chạy thiết bị nội bộ. Đọc kết quả với 32 app ID riêng để kiểm tra giới hạn 16 phiên, rồi các mức 16, 64 và 100 client để quan sát giới hạn socket. Ghi riêng kết nối bị từ chối theo thiết kế và các lỗi bất thường.
- Ghi thông lượng (yêu cầu/giây), độ trễ trung bình, p95, lớn nhất, số kết nối và số lệnh thành công/thất bại. Kiểm tra cả phần stream gửi từng byte và gửi nhiều dòng. Xem số liệu và kết quả in ra thay vì chỉ dựa vào mã thoát của load test.

## Ghi bằng chứng và kết thúc

Chạy mỗi ca từ trạng thái đã biết. Các ca thay đổi mật khẩu, nguồn, lịch hoặc lượng nước có thể ảnh hưởng ca sau. Nếu cần thử lại từ đầu, dùng bộ thư mục state/log mới. Mẫu ghi form nghiệm thu:

| Mã ca | Thực tế | Đạt / lỗi / chưa chạy | Ảnh, log hoặc đầu ra |
|---|---|---|---|
| P02 | Độ ẩm trước …%, sau …% | … | Nhật ký bơm và hai mẫu cảm biến |

Trong tab Ubuntu đã khởi động các tiến trình ở đầu tài liệu, dừng chúng bằng `kill "$sensor_pid" "$pump_pid" "$fert_pid" "$light_pid"`. Nếu đã khởi động lại thiết bị, dùng PID mới của tiến trình mình vừa chạy.

Đọc thêm [hướng dẫn demo](DEMO_VA_KIEM_THU.md) và [kiến thức theo lecture notes](KIEN_THUC_BAO_CAO.md).
