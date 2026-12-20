#include <stdio.h>
#include <string.h>
#include "client.h"
#include "support.h"
#include "sqlite_store.h"

/*
 * main.c - điểm vào của ứng dụng điều khiển vườn cây (controller).
 *
 * Tham số tùy chọn:
 *   --data-dir <dir>   thư mục lưu app_id.txt và gardens.txt (mặc định: data/controller)
 *   --db <file>        lưu cấu hình controller bằng SQLite
 *   --scan-host <ip>   địa chỉ đích quét UDP (mặc định: 255.255.255.255)
 *   --scan-port <port> cổng UDP quét thiết bị (mặc định: 9999)
 *   --help             in hướng dẫn sử dụng
 */


static void print_usage(const char *prog) {
    printf("Cách dùng: %s [--data-dir <thư_mục> | --db <file>] [--scan-host <ip>] [--scan-port <cổng>]\n",
           prog);
}

int main(int argc, char **argv) {
    const char *data_dir = GARDEN_DEFAULT_DIR;
    const char *scan_host = SCAN_DEFAULT_IP;
    int scan_port = SCAN_DEFAULT_PORT;
    menu_t menu;
    char db_location[sizeof menu.data_dir];

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else if (strcmp(argv[i], "--data-dir") == 0 && i + 1 < argc) {
            data_dir = argv[++i];
        } else if (strcmp(argv[i], "--db") == 0 && i + 1 < argc) {
            if (sqlite_location(db_location, sizeof db_location, argv[++i]) != 0) {
                fprintf(stderr, "Lỗi: đường dẫn --db không hợp lệ.\n");
                return 1;
            }
            data_dir = db_location;
        } else if (strcmp(argv[i], "--scan-host") == 0 && i + 1 < argc) {
            scan_host = argv[++i];
        } else if (strcmp(argv[i], "--scan-port") == 0 && i + 1 < argc) {
            if (util_parse_int(argv[++i], 1, 65535, &scan_port) != 0) {
                fprintf(stderr, "Lỗi: --scan-port không hợp lệ.\n");
                return 1;
            }
        } else {
            fprintf(stderr, "Tham số không hợp lệ: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }

    if (menu_init(&menu, data_dir, stdin, stdout) != 0) {
        fprintf(stderr, "Lỗi: không khởi tạo được dữ liệu controller trong '%s'.\n", data_dir);
        return 1;
    }
    menu_set_net_config(&menu, scan_host, scan_port, SCAN_DEFAULT_TIMEOUT_MS, 3000);
    return menu_run(&menu);
}
