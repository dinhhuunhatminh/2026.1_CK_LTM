#include "menu_internal.h"
#include "support.h"

#include <string.h>

/* Đọc một dòng từ m->in, cắt khoảng trắng đầu/cuối. Trả về 0 hoặc -1 nếu EOF. */
int menu_read_line(menu_t *m, char *buf, size_t sz) {
    if (fgets(buf, (int)sz, m->in) == NULL) {
        return -1;
    }
    util_trim(buf);
    return 0;
}

void menu_refresh_selection(menu_t *m) {
    if (m->current_garden_id > 0 &&
        garden_find(&m->gardens, m->current_garden_id) != NULL) {
        return;
    }
    if (m->gardens.count > 0) {
        m->current_garden_id = m->gardens.items[0].id;
    } else {
        m->current_garden_id = 0;
    }
}

int menu_init(menu_t *m, const char *data_dir, FILE *in, FILE *out) {
    const char *dir = (data_dir && data_dir[0] != '\0') ? data_dir : GARDEN_DEFAULT_DIR;
    int rc;

    if (m == NULL) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    if (util_str_copy(m->data_dir, sizeof m->data_dir, dir) != 0) {
        return -1;
    }
    m->in = in ? in : stdin;
    m->out = out ? out : stdout;
    util_str_copy(m->scan_host, sizeof m->scan_host, SCAN_DEFAULT_IP);
    m->scan_port = SCAN_DEFAULT_PORT;
    m->scan_timeout_ms = SCAN_DEFAULT_TIMEOUT_MS;
    m->cmd_timeout_ms = CLIENT_DEFAULT_TIMEOUT_MS;

    if (appid_get(m->data_dir, m->app_id, sizeof m->app_id) != 0) {
        return -1;
    }
    garden_list_init(&m->gardens);
    rc = garden_load(&m->gardens, m->data_dir);
    if (rc == GARDEN_ERR) {
        fprintf(m->out, "Cảnh báo: file gardens.txt bị lỗi, khởi tạo danh sách vườn rỗng.\n");
        garden_list_init(&m->gardens);
    }
    menu_refresh_selection(m);
    return 0;
}

int menu_set_net_config(menu_t *m, const char *scan_host, int scan_port,
                        int scan_timeout_ms, int cmd_timeout_ms) {
    if (m == NULL) {
        return -1;
    }
    if (scan_host != NULL && scan_host[0] != '\0') {
        if (util_str_copy(m->scan_host, sizeof m->scan_host, scan_host) != 0) {
            return -1;
        }
    }
    if (scan_port > 0 && scan_port <= 65535) {
        m->scan_port = scan_port;
    }
    if (scan_timeout_ms >= 0) {
        m->scan_timeout_ms = scan_timeout_ms;
    }
    if (cmd_timeout_ms > 0) {
        m->cmd_timeout_ms = cmd_timeout_ms;
    }
    return 0;
}

garden_t *menu_current_garden(menu_t *m) {
    if (m == NULL) {
        return NULL;
    }
    menu_refresh_selection(m);
    return garden_find(&m->gardens, m->current_garden_id);
}

int menu_run(menu_t *m) {
    char line[64];

    if (m == NULL) {
        return -1;
    }
    for (;;) {
        garden_t *cur = menu_current_garden(m);
        fprintf(m->out,
                "\n=== Garden Controller (app_id: %s) ===\n"
                "Vườn hiện tại: %s (#%d)\n"
                "1. Quản lý vườn      (thêm / sửa / xóa / liệt kê / chi tiết)\n"
                "2. Quét thiết bị     (UDP broadcast, thêm vào vườn đang chọn)\n"
                "3. Thiết bị trong vườn\n"
                "0. Thoát\n"
                "Chọn: ",
                m->app_id,
                cur ? cur->name : "(chưa chọn)",
                cur ? cur->id : 0);
        fflush(m->out);

        if (menu_read_line(m, line, sizeof line) != 0) {
            break;
        }
        if (strcmp(line, "0") == 0) {
            fprintf(m->out, "Tạm biệt.\n");
            break;
        } else if (strcmp(line, "1") == 0) {
            menu_manage_gardens(m);
        } else if (strcmp(line, "2") == 0) {
            menu_scan_and_add(m);
        } else if (strcmp(line, "3") == 0) {
            menu_manage_devices(m);
        } else {
            fprintf(m->out, "Lựa chọn không hợp lệ, vui lòng chọn từ 0 đến 3.\n");
        }
    }
    return 0;
}
