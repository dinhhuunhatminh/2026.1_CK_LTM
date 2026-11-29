/*
 * menu.h - giao diện điều khiển dòng lệnh (CLI menu) của controller.
 *
 * Thiết kế theo DESIGN.md mục 5.1, 5.2, 5.3:
 *   - Tách toàn bộ luồng đọc/ghi giao diện qua cặp luồng FILE *in và FILE *out
 *     để có thể kiểm thử tự động toàn bộ menu bằng file/stream giả mà không cần
 *     nhập tay từ bàn phím.
 *   - Đầy đủ chức năng: quản lý vườn, quét UDP, kết nối lưu token, tự xác thực lại
 *     khi nhận 201 BAD TOKEN, xem INFO/STATUS/PARAMS/DATA/HISTORY/LOG, đổi mật khẩu
 *     PASSWD, bật/tắt POWER, thiết lập SET và điều khiển trực tiếp PUMP/FERTILIZE/LIGHT.
 */
#ifndef MENU_H
#define MENU_H

#include <stdio.h>

#include "appid.h"
#include "client.h"
#include "garden.h"
#include "scan.h"

#define MENU_PATH_MAX 256

typedef struct {
    char          data_dir[MENU_PATH_MAX];
    char          app_id[APPID_BUF_SIZE];
    garden_list_t gardens;
    int           current_garden_id; /* 0 nếu chưa chọn vườn nào */
    char          scan_host[SCAN_HOST_MAX + 1];
    int           scan_port;
    int           scan_timeout_ms;
    int           cmd_timeout_ms;
    FILE         *in;
    FILE         *out;
} menu_t;

/*
 * Khởi tạo trạng thái controller menu:
 *   - Đọc hoặc sinh mới app_id trong data_dir.
 *   - Đọc danh sách vườn từ <data_dir>/gardens.txt (nếu đã có).
 *   - Gán luồng nhập/xuất in, out (nếu truyền NULL sẽ dùng stdin / stdout).
 * Trả về 0 nếu thành công, -1 nếu lỗi.
 */
int menu_init(menu_t *m, const char *data_dir, FILE *in, FILE *out);

/* Cấu hình địa chỉ/cổng UDP quét thiết bị và timeout (dùng cho tham số CLI hoặc test). */
int menu_set_net_config(menu_t *m, const char *scan_host, int scan_port,
                        int scan_timeout_ms, int cmd_timeout_ms);

/* Lấy con trỏ tới vườn đang được chọn làm việc (NULL nếu chưa có). */
garden_t *menu_current_garden(menu_t *m);

/* Chạy menu con "1. Quản lý vườn". */
int menu_manage_gardens(menu_t *m);

/* Chạy mục "2. Quét thiết bị" và thêm thiết bị được chọn vào vườn hiện tại. */
int menu_scan_and_add(menu_t *m);

/*
 * Kết nối tới thiết bị d trong vườn g bằng mật khẩu đọc từ m->in.
 * Khi thành công (100 OK), lưu token vào thiết bị và ghi gardens.txt (không lưu mật khẩu).
 * Trả về PROTO_OK (100), mã lỗi giao thức (200, 205, 206...) hoặc -1 nếu lỗi mạng/EOF.
 */
int menu_connect_device(menu_t *m, garden_t *g, garden_device_t *d);

/*
 * Gửi lệnh cmd_line tới thiết bị d bằng token đã lưu.
 *   - Nếu chưa có token, tự động gọi menu_connect_device để hỏi mật khẩu.
 *   - Nếu thiết bị trả về 201 BAD TOKEN (token bị thu hồi khi đổi mật khẩu),
 *     tự động xóa token cũ, yêu cầu người dùng nhập lại mật khẩu để CONNECT lại,
 *     sau đó gửi lại lệnh cmd_line một lần.
 * Trả về mã phản hồi của giao thức (100, 150, 200...) hoặc -1 nếu lỗi.
 */
int menu_send_device_cmd(menu_t *m, garden_t *g, garden_device_t *d,
                         const char *cmd_line, dev_reply_t *rep);

/*
 * Chạy mục "3. Thiết bị trong vườn":
 *   a. Kết nối (nhập mật khẩu)      b. Đổi mật khẩu (PASSWD)
 *   c. Bật/Tắt (POWER)              d. Xem INFO / STATUS / PARAMS / DATA / HISTORY
 *   e. Thiết lập thông số (SET)     f. Điều khiển trực tiếp (PUMP / FERTILIZE / LIGHT)
 *   g. Xem log thiết bị (LOG)       h. Xóa thiết bị khỏi vườn
 */
int menu_manage_devices(menu_t *m);

/*
 * Chạy vòng lặp menu chính của controller cho tới khi người dùng chọn "0. Thoát"
 * hoặc gặp EOF trên luồng nhập. Trả về 0 khi kết thúc bình thường, -1 nếu tham số sai.
 */
int menu_run(menu_t *m);

#endif /* MENU_H */
