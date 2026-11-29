/*
 * menu.h - giao diện điều khiển dòng lệnh (CLI menu) của controller.
 *
 * Thiết kế theo DESIGN.md mục 5.1, 5.2:
 *   - Tách toàn bộ luồng đọc/ghi giao diện qua cặp luồng FILE *in và FILE *out
 *     để có thể kiểm thử tự động toàn bộ menu bằng file/stream giả mà không cần
 *     nhập tay từ bàn phím.
 *   - Dữ liệu nhập sai định dạng hoặc thao tác lỗi đều in thông báo tiếng Việt
 *     và quay lại menu chứ không làm thoát chương trình.
 */
#ifndef MENU_H
#define MENU_H

#include <stdio.h>

#include "appid.h"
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

/* Chạy menu con "1. Quản lý vườn" cho tới khi người dùng chọn 0 hoặc hết dữ liệu nhập. */
int menu_manage_gardens(menu_t *m);

/*
 * Chạy vòng lặp menu chính của controller cho tới khi người dùng chọn "0. Thoát"
 * hoặc gặp EOF trên luồng nhập. Trả về 0 khi kết thúc bình thường, -1 nếu tham số sai.
 */
int menu_run(menu_t *m);

#endif /* MENU_H */
