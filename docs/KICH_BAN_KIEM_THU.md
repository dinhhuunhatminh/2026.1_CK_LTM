# Kịch bản kiểm thử Vườn tự động

Các bảng ghi **kết quả mong đợi** để đối chiếu khi chạy. Điền kết quả thực tế, thời điểm và bằng chứng khi nghiệm thu.

## Chuẩn bị trên Windows và Ubuntu/WSL

### Mở nhanh với dữ liệu mẫu

Chạy từ thư mục `FinalProject` trong Ubuntu/WSL:

```bash
bash demo.sh data/kiem-thu.sqlite3
```

Script biên dịch chương trình, nạp bốn vườn mẫu vào SQLite lần đầu, khởi động tám thiết bị rồi mở màn hình **Quản lý vườn**. Dùng `data/kiem-thu.sqlite3` để thử các ca bên dưới và `bash demo.sh` để mở bản demo riêng. Bấm `1` để xem danh sách vườn. Bấm `6` và nhập ID để vào menu vườn, rồi bấm `3` để mở danh sách thiết bị. Mật khẩu ban đầu là `1234`.

| ID | Vườn | Trạng thái để demo |
| --- | --- | --- |
| `1` | `Vuon Demo` · Cà chua · 10 m² | Có `S01`, `P01`, `F01`, `L01`. Tưới và bón theo lệnh thủ công để tiện đo trước và sau. |
| `2` | `Vuon Tuoi Tu Dong` · Dưa leo · 24 m² | `S02` đo mỗi 2 phút giả lập. `P02` tự tưới 1,5 lít khi độ ẩm dưới 65%. `L02` sáng theo lịch ở công suất 220 W. |
| `3` | `Vuon Bao Tri` · Rau cải · 12 m² | `S03` có tên trong danh sách nhưng cảm biến đang ngắt kết nối. `L03` vẫn trả lời `STATUS` với `power=OFF` và có thể bật lại bằng mục `c`. |
| `4` | `Vuon Moi` · Xà lách · 6 m² | Chưa có thiết bị. Dùng để demo danh sách trống hoặc thêm thiết bị. |

Để xem tưới tự động, bấm `6` → `2` để vào vườn tưới tự động, rồi chọn `3` → `2` → `g` và nhấn Enter để xem log của `P02`. Nếu chưa có dòng `AUTO low moisture`, xem `d` → `2` để kiểm tra `sensor_code=100` và độ ẩm, rồi bấm `3` để đối chiếu với `HMIN`. Bơm chỉ tự tưới theo ngưỡng khi độ ẩm thấp hơn `HMIN` và đã hết thời gian chờ giữa hai lần tưới. Để phân biệt mất kết nối với tắt nguồn qua menu, quay về **Quản lý vườn**, bấm `6` → `3` để vào vườn bảo trì. Thử `a` trên `S03` để thấy lỗi kết nối, rồi dùng `d` → `2` trên `L03` để xem `power=OFF`.

### Cấu hình vườn 1 cho các ca kiểm thử

| Dữ liệu ban đầu | Giá trị |
| --- | --- |
| `S01` | Độ ẩm ban đầu `60%`, N/P/K `50/50/50`, chu kỳ đo 1 phút giả lập. |
| `P01` | Đã liên kết `S01`, lượng tưới `1` lít, `HMIN=0`, `SCHEDULE=NONE`. |
| `F01` | Đã liên kết `S01`, các ngưỡng N/P/K bằng `0`, `CONC=6`, `VOLUME=1`, `NPK_RATIO=2:1:3`. |
| `L01` | Công suất `150 W`, lịch `NONE`. |

Phím `0` quay lại từng cấp. Từ menu thiết bị, thứ tự là **Danh sách thiết bị → Menu vườn → Quản lý vườn**. Bấm `0` ở **Quản lý vườn** để thoát controller và dừng các thiết bị do script khởi động. Với lệnh trên, dữ liệu nằm ở `data/kiem-thu.sqlite3` và log ở `data/kiem-thu-logs/`. Dùng lại cùng file để tiếp tục với dữ liệu đã sửa. Muốn thử lại từ đầu, truyền tên file chưa tồn tại, ví dụ `bash demo.sh data/kiem-thu-lan-2.sqlite3`.

Sau khi xem một mục trong `d` hoặc sửa một thông số trong `e`, bạn vẫn ở menu đó. Bấm `0` để về menu thiết bị. Trong màn hình kết quả quét, chọn lần lượt các thiết bị cần thêm, rồi bấm `0` để về menu vườn.

### Thử bốn thiết bị trong vườn 1

Mỗi ca dưới đây bắt đầu ở menu `Vuon Demo`. Từ **Quản lý vườn**, bấm `6` → `1` để vào menu này. Bấm Enter sau mỗi phím hoặc giá trị. Khi controller hỏi mật khẩu, nhập `1234`. Trong danh sách thiết bị của vườn, các số `1`, `2`, `3`, `4` lần lượt là cảm biến, máy bơm, bộ bón phân và đèn.

#### S01 — Đọc cảm biến và xem lịch sử

1. Bấm `3` → `1` → `d` → `4` để đọc `DATA`. Ghi lại `ts`, `moisture`, `N`, `P`, `K` từ phản hồi `[100]`.
2. Đợi khoảng 3 giây. Ngay trong menu **Xem thông tin thiết bị**, bấm `5`. Khi được hỏi số mẫu, nhập `3`.
3. Kiểm tra lịch sử có các mẫu gần nhất theo thứ tự thời gian từ cũ đến mới. Bấm `0` ba lần để về menu vườn.

#### Máy bơm P01 — Tưới 1 lít và so sánh độ ẩm (ca P02)

1. Bấm `3` → `1` → `d` → `4`. Ghi lại `ts` và `moisture` trước khi tưới, rồi bấm `0` hai lần để về danh sách thiết bị.
2. Từ danh sách thiết bị, bấm `2` → `f`. Khi được hỏi số lít, nhập `1`. Kiểm tra phản hồi có `watered=1.000`, rồi bấm `0`.
3. Đợi khoảng 2 giây để cảm biến có mẫu mới. Từ danh sách thiết bị, bấm `1` → `d` → `4` và ghi lại `ts` cùng độ ẩm sau tưới. Mẫu sau phải có `ts` mới hơn và độ ẩm tăng khoảng **8 điểm phần trăm** nếu chưa chạm `100%`. Ghi cả hai kết quả, rồi bấm `0` ba lần để về menu vườn.

#### F01 — Bón phân và so sánh NPK

1. Bấm `3` → `1` → `d` → `4` để ghi mẫu `ts`, `moisture`, `N`, `P`, `K` ngay trước khi bón. Bấm `0` hai lần để về danh sách thiết bị.
2. Từ danh sách thiết bị, bấm `3` → `f` để bón một liều theo cấu hình. Kiểm tra phản hồi `[100]`. Có thể bấm `g` và Enter để xem log, tìm dòng `fertilized N=2.000 P=1.000 K=3.000 water=1.000`. Bấm `0`.
3. Đợi khoảng 2 giây, rồi từ danh sách thiết bị bấm `1` → `d` → `4` và ghi mẫu mới. So với mẫu trước, N/P/K tăng xấp xỉ `2/1/3` và độ ẩm tăng khoảng **8 điểm phần trăm** nếu các giá trị chưa chạm giới hạn. Bấm `0` ba lần để về menu vườn.

#### L01 — Bật và tắt đèn

1. Bấm `3` → `4` → `f` → `1` để bật đèn. Bấm `d` → `2` để xem `STATUS`. Kiểm tra `light=ON` và `watt=150.000`.
2. Bấm `0` để về menu thiết bị, rồi bấm `f` → `2` để tắt đèn. Bấm `d` → `2` lần nữa. Kiểm tra `light=OFF`. Lưu hai phản hồi làm bằng chứng.
3. Bấm `0` ba lần để về menu vườn. Nếu đã thử xong, bấm `0` để về **Quản lý vườn** rồi bấm `0` để thoát và dừng demo.

### Khởi động thủ công với danh sách vườn trống

Dùng cách này cho các ca cần tự quét và thêm thiết bị, mở lại controller với cùng dữ liệu, hoặc dừng riêng từng thiết bị.

Trong Ubuntu, mở thư mục dự án, biên dịch và chạy các thiết bị trên cổng demo. Lần đầu, cài `build-essential` và `libsqlite3-dev` nếu Ubuntu còn thiếu.

```bash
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

`mktemp -d` tạo thư mục tạm để tách dữ liệu kiểm thử. Dấu `&` chạy thiết bị ở chế độ nền. Biến `$!` chứa mã tiến trình vừa mở để dừng đúng thiết bị khi kết thúc.

Giữ tab Ubuntu mở. Dùng thư mục trạng thái này cho các ca kiểm tra khởi động lại. Để thử với dữ liệu sạch, hãy dừng các thiết bị, tạo mới `trial` và chạy lại khối lệnh. Nếu cổng báo đang bận, kiểm tra xem có phiên demo khác đang chạy trước khi khởi động thêm.

Mở tab Ubuntu thứ hai tại thư mục dự án để điều khiển thiết bị.

```bash
control_dir=$(mktemp -d)
./build/controller --data-dir "$control_dir"
```

Tạo vườn bằng mục `3`, rồi dùng mục `6` để vào vườn vừa tạo. Quét rồi thêm `S01`, `P01`, `F01`, `L01`. Vào mục **Thiết bị trong vườn**, chọn thiết bị và dùng mật khẩu demo `1234`. Trong các bảng, `DATA` và `HISTORY` nằm trong menu thông tin của cảm biến. `PUMP`, `FERTILIZE` và `LIGHT` nằm ở **Điều khiển trực tiếp**. Dùng `PARAMS` để xác nhận giá trị đã lưu, `STATUS` để xem trạng thái và `LOG` để xác nhận hành động.

## Chạy thử nhanh cảm biến

1. Chọn `S01`, kết nối bằng mật khẩu `1234`, rồi chọn lệnh `DATA` trong menu thông tin thiết bị.
2. Kiểm tra phản hồi và các chỉ số độ ẩm, N, P, K. Dữ liệu khi vừa khởi động là khoảng **60%** và **50/50/50**, rồi giảm nhẹ theo thời gian giả lập.
3. Bấm `0` để về menu thiết bị rồi bấm `e` → `1` và đặt **Chu kỳ đo** là `1`. Bấm `0` để về menu thiết bị. Chờ vài giây thật rồi bấm `d` → `5` để xem **Lịch sử đo**. Với `--timescale 60`, một phút giả lập tương ứng một giây thật.
4. Nếu muốn minh họa sự thay đổi rõ hơn, thực hiện tiếp ca **P02**, rồi quay lại đọc cảm biến. Hãy ghi lại hai giá trị độ ẩm trước và sau.

Từ đây, cột đầu tiên là **mã ca kiểm thử**. Ví dụ, ca `P02` kiểm tra tưới thủ công và có thể chạy trên bơm `P01` của vườn 1.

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

Trước các ca P02–P05, chọn **Bơm tưới** và kiểm tra **Cảm biến liên kết**. Dữ liệu SQLite ở vườn `1` đã liên kết `S01` qua cổng `17001`. Nếu chạy thủ công theo lệnh ở trên, nhập `127.0.0.1`, cổng `7001`, mật khẩu `1234`. Đặt chu kỳ cảm biến là `1` và lưu mẫu trước khi tác động. Khi thử tưới trực tiếp, đặt lịch `NONE` và `HMIN=0`.

| Mã | Cách thử | Kết quả mong đợi |
|---|---|---|
| S01 | Đọc cảm biến mới, chờ thêm mẫu và xem Lịch sử đo. | `DATA` hiện mẫu mới nhất. Lịch sử có timestamp theo thứ tự cũ đến mới. Số liệu nằm trong phạm vi mô phỏng. |
| S02 | Đặt chu kỳ `1`, thử lưu `0` và `1441`. Khởi động lại với cùng thư mục state. | `1` được chấp nhận. `0` và `1441` bị từ chối. Chu kỳ đã lưu vẫn là `1` sau restart. |
| S03 | Quan sát lịch sử, tắt nguồn vài chu kỳ, bật lại và quan sát tiếp. | Không tạo mẫu trong khoảng tắt. Mẫu mới tiếp tục theo chu kỳ khi bật lại. |
| P01 | Lưu `HMIN=30`, `HMAX=70`, `VOLUME=1`. Thử `HMIN=70` và `VOLUME=0`. | Cấu hình hợp lệ lưu được. Ngưỡng bằng nhau và lượng tưới bằng 0 bị từ chối. |
| P02 | Tắt lịch và ngưỡng tự động như hướng dẫn, đọc độ ẩm, rồi bấm **Tưới ngay** với `1` lít. | Bơm báo đã tưới. Nhật ký có lệnh trực tiếp, độ ẩm tăng khoảng 8 điểm phần trăm ở mẫu kế tiếp nếu chưa chạm 100%. |
| P03 | Chạy thủ công để thiết bị vẫn hoạt động khi thoát controller. Với đất khoảng 60%, lịch `NONE`, thể tích `1`, đặt `HMIN=65` và thoát controller. Mở lại để xem log và mẫu đo. | Bơm tự tưới khi độ ẩm dưới ngưỡng. Log có `AUTO low moisture`. Sau khi mẫu đo vượt 65%, bơm dừng tưới theo ngưỡng. |
| P04 | Kiểm tra riêng hai ca lịch với `HMIN=0`: đến mốc lịch khi độ ẩm bằng hoặc dưới `HMAX`, và khi vượt `HMAX`. Ưu tiên integration test cho điều kiện đúng bằng ngưỡng. | Trường hợp đầu tưới một lần tại mốc. Trường hợp vượt ngưỡng không tưới. Một mốc chỉ được xét một lần trong ngày UTC. |
| P05 | Dừng cảm biến hoặc đặt sai mật khẩu liên kết, thử tưới trực tiếp rồi khôi phục cảm biến. | Khi không liên lạc được, bơm báo lỗi hoặc ghi WARN. Tổng lượng tưới đã xác nhận không tăng nếu thiếu xác nhận. Sau khi khôi phục, có thể tưới lại. |
| P06 | Qua test tự động, xét hai lần tưới tự động cách nhau dưới 10 phút giả lập, rồi xét đúng mốc 10 phút khi đất vẫn khô. | Lần tự động thứ hai bị chặn trong khoảng chờ. Tới mốc đủ 10 phút thì có thể tưới lại. |

## Bộ bón phân NPK và đèn quang hợp

Trước các ca F01–F04, kiểm tra **Bộ bón phân** đã liên kết `S01`. Vườn `1` trong SQLite dùng cổng `17001`. Với lệnh chạy thủ công ở trên, nhập `127.0.0.1`, cổng `7001`, mật khẩu `1234`. Tạm dừng tưới tự động của bơm để dễ đối chiếu độ ẩm. Tránh dùng số liệu đã gần giới hạn 100 khi so sánh trước và sau.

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

Nếu chạy bằng `bash demo.sh`, thoát từ **Quản lý vườn** để script dừng các thiết bị. Nếu chạy thủ công theo khối lệnh nền, trong tab Ubuntu đã khởi động các tiến trình, dừng chúng bằng `kill "$sensor_pid" "$pump_pid" "$fert_pid" "$light_pid"`. Nếu đã khởi động lại thiết bị, dùng PID mới của tiến trình mình vừa chạy.

Đọc thêm [hướng dẫn demo](DEMO_VA_KIEM_THU.md) và [kiến thức theo lecture notes](KIEN_THUC_BAO_CAO.md).
