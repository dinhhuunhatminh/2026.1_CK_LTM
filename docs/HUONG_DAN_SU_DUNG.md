# Hướng dẫn sử dụng FinalProject

## Demo với dữ liệu SQLite

Trong Ubuntu/WSL, chạy từ thư mục `FinalProject`:

```bash
bash demo.sh
```

Lần đầu, nếu thiếu công cụ hoặc thư viện SQLite, cài bằng `sudo apt update && sudo apt install build-essential libsqlite3-dev python3 util-linux`.

Demo mở màn hình **Quản lý vườn**. Chọn `1` để xem bốn vườn mẫu, hoặc chọn `6` rồi nhập ID để vào menu của một vườn. Trong menu vườn, chọn `1` để xem chi tiết, `2` để quét thiết bị hoặc `3` để mở danh sách thiết bị. Mật khẩu ban đầu của các thiết bị là `1234`.

Ở màn hình **Quản lý vườn**, `0` thoát chương trình. Ở menu con, `0` quay lại một cấp. Ví dụ, từ menu một thiết bị, bấm `0` để về danh sách thiết bị, bấm `0` tiếp để về menu vườn, rồi bấm `0` lần nữa để về **Quản lý vườn**.

Trong **Xem thông tin** (`d`) và **Thiết lập** (`e`), chương trình hiển thị lại cùng menu sau mỗi thao tác. Bạn có thể xem nhiều mục hoặc đổi nhiều thông số liên tiếp. Bấm `0` khi muốn về menu thiết bị. Kết quả quét cũng giữ nguyên sau khi thêm một thiết bị để bạn có thể thêm tiếp từ cùng danh sách.

Danh sách vườn, thiết bị, cấu hình, nguồn bật/tắt và lịch sử cảm biến được lưu trong `data/demo.sqlite3`. Bạn có thể thay đổi trực tiếp bằng menu rồi thoát và chạy lại `bash demo.sh` để tiếp tục. Nhật ký sự kiện nằm trong `data/demo-logs/`.

Nếu cần một bản dữ liệu gốc để diễn tập lại, dùng `bash demo.sh data/demo-lan-2.sqlite3`. Lần đầu dùng tên file mới, script sẽ nạp lại dữ liệu từ [DU_LIEU_DEMO.sql](DU_LIEU_DEMO.sql).

Xem [cách chuyển vườn và thử dữ liệu mẫu](KICH_BAN_KIEM_THU.md#mở-nhanh-với-dữ-liệu-mẫu).

Khi thoát demo, script dừng các thiết bị đã mở. Lần chạy sau, nếu token cũ bị từ chối, nhập lại mật khẩu của thiết bị. Muốn tắt riêng controller và giữ thiết bị chạy, dùng cách thủ công dưới đây.

## 1. Chạy thử một cảm biến

Mở hai cửa sổ Ubuntu/WSL tại thư mục chứa `Makefile`. Nếu đang ở PowerShell hoặc CMD trên Windows, gõ `wsl` trong mỗi cửa sổ trước.

### Cửa sổ 1 — Chạy cảm biến

```bash
make
./build/device_sim --type sensor --id S01 --port 7001 --password 1234
```

Nếu Ubuntu báo thiếu `make`, GCC hoặc `sqlite3.h`, chạy `sudo apt update && sudo apt install build-essential libsqlite3-dev` rồi chạy lại `make`.

`make` biên dịch mã nguồn thành `build/device_sim` và `build/controller`. Chạy lại `make` khi đổi mã nguồn hoặc khi thư mục `build/` chưa có. Giữ cửa sổ cảm biến mở để nó tiếp tục lắng nghe.

| Tham số | Ý nghĩa |
| --- | --- |
| `--type sensor` | Chọn loại thiết bị là cảm biến. |
| `--id S01` | Đặt mã thiết bị hiển thị trong menu. |
| `--port 7001` | Đặt cổng TCP của thiết bị. |
| `--password 1234` | Đặt mật khẩu demo ở lần chạy đầu. Lần sau thiết bị dùng mật khẩu đã lưu trong `data/S01.state`. |

### Cửa sổ 2 — Chạy controller

```bash
./build/controller --scan-host 127.0.0.1
```

`--scan-host 127.0.0.1` gửi yêu cầu quét UDP đến cùng máy. Cổng quét mặc định là `9999`. Sau khi tìm thấy `S01`, controller kết nối TCP đến cổng `7001` để gửi lệnh.

## 2. Đọc thử độ ẩm và NPK

Nhấn Enter sau mỗi lựa chọn hoặc giá trị nhập.

1. Ở **Quản lý vườn**, chọn `3` **Thêm vườn mới**. Nhập lần lượt `Vuon Demo`, `Ca chua`, `10`. Nhấn Enter ở ô ghi chú để bỏ qua.
2. Chọn `6` rồi nhập ID vườn vừa tạo. Trong menu vườn, chọn `2` **Quét thiết bị**. Khi thấy `S01`, nhập số thứ tự của nó để thêm vào vườn, rồi bấm `0` để về menu vườn.
3. Trong menu vườn, chọn `3` **Thiết bị trong vườn**, nhập số thứ tự của `S01`, rồi chọn `a` **Kết nối**. Nhập mật khẩu `1234` nếu đây là cảm biến mới tạo.
4. Chọn `d` để mở menu thông tin thiết bị, rồi chọn `4` **Dữ liệu cảm biến mới nhất**. Kết quả gồm thời điểm đo `ts`, độ ẩm `moisture` và các giá trị `N`, `P`, `K`.

Để kết thúc, dùng `0` để lùi về **Quản lý vườn**, rồi bấm `0` để thoát controller. Sang cửa sổ cảm biến và nhấn `Ctrl+C`.

## 3. Thử các thiết bị khác

Giữ cảm biến `S01` chạy. Từ thư mục `FinalProject`, chạy mỗi lệnh trong một cửa sổ Ubuntu/WSL riêng.

```bash
./build/device_sim --type pump --id P01 --port 7002 --password 1234
./build/device_sim --type fert --id F01 --port 7003 --password 1234
./build/device_sim --type light --id L01 --port 7004 --password 1234
```

Khi chạy nhiều thiết bị, mở controller bằng `./build/controller` để dùng UDP broadcast mặc định. Có thể chọn thêm từng thiết bị từ cùng danh sách kết quả quét. Sau khi kết nối bằng mục `a`, bạn có thể thử các thao tác sau.

| Thiết bị | Thao tác thử |
| --- | --- |
| Máy bơm `P01` | Chọn `e` → `5` để liên kết cảm biến. Nhập `127.0.0.1`, `7001` và mật khẩu của `S01` lần lượt theo câu hỏi. Bấm `0` để về menu thiết bị, rồi chọn `f` và nhập `1` để tưới 1 lít. |
| Bộ bón phân `F01` | Chọn `e` → `7` để liên kết `S01` với cùng địa chỉ, cổng và mật khẩu. Bấm `0` để về menu thiết bị, rồi chọn `f` để bón theo liều đã cấu hình. |
| Đèn `L01` | Chọn `f` rồi nhập `1` để bật hoặc `2` để tắt. Xem trạng thái bằng `d` → `2`. |

## 4. Khi chạy gặp lỗi

| Hiện tượng | Cách kiểm tra |
| --- | --- |
| Báo không tìm thấy `./build/device_sim` hoặc `./build/controller` | Kiểm tra đang ở thư mục `FinalProject`, rồi chạy `make` và xem có lỗi biên dịch không. |
| Quét không thấy cảm biến trong bài thử một thiết bị | Kiểm tra cửa sổ `device_sim` vẫn đang chạy. Mở controller với `--scan-host 127.0.0.1` trong cùng môi trường WSL. |
| Báo không mở được cổng | Kiểm tra có cửa sổ `device_sim` cũ đang dùng cổng đó không. Nếu có, nhấn `Ctrl+C` ở cửa sổ cũ. |
| Mật khẩu `1234` bị từ chối | Nếu `S01` đã từng đổi mật khẩu, nhập mật khẩu đã lưu. Tham số `--password` chỉ đặt mật khẩu khi tạo trạng thái lần đầu. |

Để chạy test tự động, dùng `make test`. Để thử nhiều client đồng thời, dùng `make loadtest`. Xem [kịch bản kiểm thử chi tiết](KICH_BAN_KIEM_THU.md) để biết kết quả mong đợi của từng bài.
