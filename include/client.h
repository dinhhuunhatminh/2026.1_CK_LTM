#ifndef GARDEN_CLIENT_H
#define GARDEN_CLIENT_H

#include <stddef.h>
#include "protocol.h"
#include <stdio.h>
#include "garden.h"

/*
 * client.h - kết nối TCP từ controller tới thiết bị, xác thực, gửi lệnh và đọc phản hồi.
 *
 * Theo DESIGN.md mục 3.4, 3.5, 5.3:
 *   - dev_connect() gửi "CONNECT <app_id> <password>\n", đọc phản hồi
 *     "100 OK <token> <device_id> <type> <version>" và lưu token vào kết nối.
 *   - dev_send_cmd() tự động ghép "<token> <cmd_line>\n", gửi qua TCP và đọc
 *     phản hồi bằng dev_read_reply().
 *   - dev_read_reply() dùng linebuf để xử lý truyền dòng TCP, hỗ trợ cả phản hồi
 *     1 dòng và phản hồi nhiều dòng "150 <TAG> <N>\n" kèm N dòng dữ liệu.
 *   - Thời gian chờ mặc định mỗi lệnh: 3000 ms.
 */



#define CLIENT_DEFAULT_TIMEOUT_MS 3000
#define CLIENT_HOST_MAX           64
#define CLIENT_ID_MAX             16
#define CLIENT_VER_MAX            16
#define CLIENT_MAX_MULTI_LINES    100

typedef struct {
    int        fd;
    char       host[CLIENT_HOST_MAX + 1];
    int        port;
    int        timeout_ms;
    char       token[PROTO_MAX_TOKEN];
    char       device_id[CLIENT_ID_MAX + 1];
    dev_type_t type;
    char       version[CLIENT_VER_MAX + 1];
    linebuf_t  lb;
} dev_conn_t;

typedef struct {
    int  code;                                             /* mã phản hồi: 100, 150, 200... */
    int  is_multi;                                         /* 1 nếu code == 150 */
    char multi_tag[PROTO_MAX_TOKEN];                       /* nhãn sau 150, vd "LOG" */
    char detail[PROTO_MAX_LINE + 1];                       /* phần dữ liệu của phản hồi 1 dòng */
    int  line_count;                                       /* số dòng dữ liệu nhận được (0..100) */
    char lines[CLIENT_MAX_MULTI_LINES][PROTO_MAX_LINE + 1];/* các dòng dữ liệu của phản hồi 150 */
} dev_reply_t;

/* Khởi tạo cấu trúc kết nối ở trạng thái chưa mở (fd = -1). */
void dev_conn_init(dev_conn_t *conn);

/* Đóng kết nối TCP với thiết bị (an toàn khi gọi nhiều lần). */
void dev_close(dev_conn_t *conn);

/*
 * Mở kết nối TCP tới host:port với một token đã lưu sẵn (không gửi CONNECT).
 * Trả về 0 nếu mở socket thành công, -1 nếu lỗi.
 */
int dev_open_with_token(dev_conn_t *conn, const char *host, int port,
                        const char *token, int timeout_ms);

/*
 * Đọc một phản hồi hoàn chỉnh (1 dòng hoặc 150 kèm N dòng) từ kết nối conn.
 * Trả về 0 nếu đọc được phản hồi hợp lệ vào *reply,
 * NET_ERR_TIMEOUT (-2) nếu hết thời gian chờ, hoặc NET_ERR_IO (-1) nếu lỗi/mất kết nối.
 */
int dev_read_reply(dev_conn_t *conn, dev_reply_t *reply);

/*
 * Kết nối TCP tới host:port và xác thực bằng "CONNECT <app_id> <password>".
 *   - Nếu đúng mật khẩu (100 OK): lưu token, device_id, type, version vào *conn,
 *     ghi phản hồi vào *reply_out (nếu khác NULL) và trả về PROTO_OK (100).
 *   - Nếu thiết bị từ chối (200 BAD PASSWORD, 205 TOO MANY APPS, 206 LOCKED...):
 *     đóng socket, ghi phản hồi vào *reply_out và trả về đúng mã lỗi của giao thức.
 *   - Nếu lỗi mạng/timeout/tham số sai: đóng socket và trả về -1.
 */
int dev_connect(dev_conn_t *conn, const char *host, int port,
                const char *app_id, const char *password,
                int timeout_ms, dev_reply_t *reply_out);

/*
 * Gửi một lệnh đã xác thực (vd: "INFO", "SET HMIN 30", "LOG 5") tới thiết bị.
 * Hàm tự động ghép "<conn->token> <cmd_line>\n" rồi đọc phản hồi vào *reply.
 * Trả về mã phản hồi (100, 150, 201, 202, 203, 204...) nếu nhận được phản hồi hợp lệ,
 * hoặc -1 nếu lỗi mạng / chưa có token / hết thời gian chờ.
 */
int dev_send_cmd(dev_conn_t *conn, const char *cmd_line, dev_reply_t *reply);

/* Trả về thông báo tiếng Việt thân thiện ứng với mã phản hồi code (dùng proto_code_vi). */
const char *dev_strerror_vi(int code);

/*
 * scan.h - quét thiết bị qua UDP broadcast (DESIGN.md mục 3.3, 5.1).
 *
 * Quy trình:
 *   1. Mở socket UDP có bật SO_BROADCAST (net_udp_open_broadcast).
 *   2. Gửi một gói "SCAN <app_id>\n" tới target_ip:scan_port
 *      (mặc định: 255.255.255.255:9999).
 *   3. Thu gom các gói phản hồi "DEVICE <id> <type> <tcp_port>\n" trong
 *      khoảng thời gian timeout_ms (mặc định: 2000 ms), lấy địa chỉ IP nguồn
 *      từ recvfrom, bỏ qua gói sai định dạng và loại bỏ thiết bị trùng device_id.
 */



#define SCAN_DEFAULT_IP         "255.255.255.255"
#define SCAN_DEFAULT_PORT       9999
#define SCAN_DEFAULT_TIMEOUT_MS 2000
#define SCAN_ID_MAX             16
#define SCAN_HOST_MAX           64

typedef struct {
    char       device_id[SCAN_ID_MAX + 1];
    dev_type_t type;
    char       host[SCAN_HOST_MAX + 1];
    int        tcp_port;
} scan_device_t;

/*
 * Mở socket UDP broadcast và gửi thông điệp "SCAN <app_id>\n" tới target_ip:scan_port.
 *   target_ip : địa chỉ đích (NULL hoặc "" sẽ dùng SCAN_DEFAULT_IP "255.255.255.255").
 *   scan_port : cổng UDP đích (<= 0 sẽ dùng SCAN_DEFAULT_PORT 9999).
 *   app_id    : ID của controller (1..16 ký tự hợp lệ).
 * Trả về fd >= 0 để truyền tiếp cho scan_collect (người gọi đóng bằng net_close),
 * hoặc -1 nếu lỗi.
 */
int scan_send(const char *target_ip, int scan_port, const char *app_id);

/*
 * Thu gom các phản hồi DEVICE trên socket udp_fd trong tổng thời gian timeout_ms.
 *   timeout_ms  : thời gian chờ (ms); nếu < 0 sẽ dùng SCAN_DEFAULT_TIMEOUT_MS (2000 ms).
 *   results     : mảng nhận danh sách thiết bị quét được (đã khử trùng lặp device_id).
 *   max_results : số phần tử tối đa của mảng results (> 0).
 * Trả về số thiết bị tìm thấy (0..max_results), hoặc -1 nếu tham số sai.
 */
int scan_collect(int udp_fd, int timeout_ms, scan_device_t *results, int max_results);

/*
 * Hàm tiện ích trọn gói: gọi scan_send -> scan_collect -> net_close.
 * Trả về số thiết bị tìm thấy (>= 0), hoặc -1 nếu lỗi.
 */
int scan_devices(const char *target_ip, int scan_port, const char *app_id,
                 int timeout_ms, scan_device_t *results, int max_results);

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

/* Chạy màn hình Quản lý vườn. Mục 6 mở menu của vườn đã chọn. */
int menu_manage_gardens(menu_t *m);

/* Chạy mục "2. Quét thiết bị" và thêm thiết bị được chọn vào vườn hiện tại. */
int menu_scan_and_add(menu_t *m);

/*
 * Kết nối tới thiết bị d trong vườn g bằng mật khẩu đọc từ m->in.
 * Khi thành công (100 OK), lưu token trong cấu hình vườn, không lưu mật khẩu.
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

#endif
