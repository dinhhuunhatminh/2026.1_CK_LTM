#include "menu.h"

#include <stdio.h>
#include <string.h>

#include "util.h"

/* Đọc một dòng từ m->in, cắt khoảng trắng đầu/cuối. Trả về 0 hoặc -1 nếu EOF. */
static int read_trimmed_line(menu_t *m, char *buf, size_t sz) {
    if (fgets(buf, (int)sz, m->in) == NULL) {
        return -1;
    }
    util_trim(buf);
    return 0;
}

static void refresh_default_selection(menu_t *m) {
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
    m->cmd_timeout_ms = 3000;

    if (appid_get(m->data_dir, m->app_id, sizeof m->app_id) != 0) {
        return -1;
    }
    garden_list_init(&m->gardens);
    rc = garden_load(&m->gardens, m->data_dir);
    if (rc == GARDEN_ERR) {
        fprintf(m->out, "Cảnh báo: file gardens.txt bị lỗi, khởi tạo danh sách vườn rỗng.\n");
        garden_list_init(&m->gardens);
    }
    refresh_default_selection(m);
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
    refresh_default_selection(m);
    return garden_find(&m->gardens, m->current_garden_id);
}

static void do_list_gardens(menu_t *m) {
    char buf[4096];

    if (garden_format_list(&m->gardens, buf, sizeof buf) >= 0) {
        fprintf(m->out, "%s", buf);
    }
    if (m->current_garden_id > 0) {
        fprintf(m->out, "-> Vườn đang chọn: #%d\n", m->current_garden_id);
    }
}

static int do_view_garden_detail(menu_t *m) {
    char line[64];
    char buf[4096];
    int id = 0;
    const garden_t *g;

    fprintf(m->out, "Nhập ID vườn cần xem (để trống = vườn đang chọn): ");
    if (read_trimmed_line(m, line, sizeof line) != 0) {
        return -1;
    }
    if (line[0] == '\0') {
        id = m->current_garden_id;
    } else if (util_parse_int(line, 1, 1000000, &id) != 0) {
        fprintf(m->out, "Lỗi: ID vườn không hợp lệ.\n");
        return 0;
    }
    g = garden_find_const(&m->gardens, id);
    if (g == NULL) {
        fprintf(m->out, "Lỗi: không tìm thấy vườn #%d.\n", id);
        return 0;
    }
    if (garden_format_detail(g, buf, sizeof buf) >= 0) {
        fprintf(m->out, "%s", buf);
    }
    return 0;
}

static int do_add_garden(menu_t *m) {
    char name[GARDEN_NAME_MAX + 16];
    char crop[GARDEN_CROP_MAX + 16];
    char area_str[64];
    char note[GARDEN_NOTE_MAX + 16];
    double area = 0.0;
    int new_id = 0;

    fprintf(m->out, "Tên vườn: ");
    if (read_trimmed_line(m, name, sizeof name) != 0) return -1;
    fprintf(m->out, "Loại cây trồng: ");
    if (read_trimmed_line(m, crop, sizeof crop) != 0) return -1;
    fprintf(m->out, "Diện tích (m2): ");
    if (read_trimmed_line(m, area_str, sizeof area_str) != 0) return -1;
    fprintf(m->out, "Ghi chú (có thể để trống): ");
    if (read_trimmed_line(m, note, sizeof note) != 0) return -1;

    if (util_parse_double(area_str, 0.001, 1e9, &area) != 0) {
        fprintf(m->out, "Lỗi: diện tích phải là số dương hợp lệ.\n");
        return 0;
    }
    if (garden_add(&m->gardens, name, crop, area, note, &new_id) != 0) {
        fprintf(m->out, "Lỗi: không thể thêm vườn (kiểm tra lại tên/loại cây hoặc giới hạn số vườn).\n");
        return 0;
    }
    m->current_garden_id = new_id;
    if (garden_save(&m->gardens, m->data_dir) != 0) {
        fprintf(m->out, "Cảnh báo: không lưu được file gardens.txt.\n");
    }
    fprintf(m->out, "Đã thêm vườn #%d (%s) và chọn làm vườn hiện tại.\n", new_id, name);
    return 0;
}

static int do_update_garden(menu_t *m) {
    char id_str[64];
    char name[GARDEN_NAME_MAX + 16];
    char crop[GARDEN_CROP_MAX + 16];
    char area_str[64];
    char note[GARDEN_NOTE_MAX + 16];
    int id = 0;
    double area = 0.0;

    fprintf(m->out, "ID vườn cần sửa: ");
    if (read_trimmed_line(m, id_str, sizeof id_str) != 0) return -1;
    if (util_parse_int(id_str, 1, 1000000, &id) != 0 ||
        garden_find(&m->gardens, id) == NULL) {
        fprintf(m->out, "Lỗi: không tìm thấy vườn cần sửa.\n");
        return 0;
    }

    fprintf(m->out, "Tên vườn mới: ");
    if (read_trimmed_line(m, name, sizeof name) != 0) return -1;
    fprintf(m->out, "Loại cây trồng mới: ");
    if (read_trimmed_line(m, crop, sizeof crop) != 0) return -1;
    fprintf(m->out, "Diện tích mới (m2): ");
    if (read_trimmed_line(m, area_str, sizeof area_str) != 0) return -1;
    fprintf(m->out, "Ghi chú mới: ");
    if (read_trimmed_line(m, note, sizeof note) != 0) return -1;

    if (util_parse_double(area_str, 0.001, 1e9, &area) != 0 ||
        garden_update(&m->gardens, id, name, crop, area, note) != 0) {
        fprintf(m->out, "Lỗi: thông tin cập nhật không hợp lệ.\n");
        return 0;
    }
    (void)garden_save(&m->gardens, m->data_dir);
    fprintf(m->out, "Đã cập nhật vườn #%d.\n", id);
    return 0;
}

static int do_remove_garden(menu_t *m) {
    char id_str[64];
    int id = 0;

    fprintf(m->out, "ID vườn cần xóa: ");
    if (read_trimmed_line(m, id_str, sizeof id_str) != 0) return -1;
    if (util_parse_int(id_str, 1, 1000000, &id) != 0 ||
        garden_remove(&m->gardens, id) != 0) {
        fprintf(m->out, "Lỗi: không tìm thấy vườn cần xóa.\n");
        return 0;
    }
    refresh_default_selection(m);
    (void)garden_save(&m->gardens, m->data_dir);
    fprintf(m->out, "Đã xóa vườn #%d.\n", id);
    return 0;
}

static int do_select_garden(menu_t *m) {
    char id_str[64];
    int id = 0;
    garden_t *g;

    fprintf(m->out, "Nhập ID vườn muốn chọn: ");
    if (read_trimmed_line(m, id_str, sizeof id_str) != 0) return -1;
    if (util_parse_int(id_str, 1, 1000000, &id) != 0 ||
        (g = garden_find(&m->gardens, id)) == NULL) {
        fprintf(m->out, "Lỗi: không tìm thấy vườn.\n");
        return 0;
    }
    m->current_garden_id = g->id;
    fprintf(m->out, "Đã chọn vườn #%d (%s).\n", g->id, g->name);
    return 0;
}

int menu_manage_gardens(menu_t *m) {
    char line[64];

    if (m == NULL) {
        return -1;
    }
    for (;;) {
        int rc = 0;
        fprintf(m->out,
                "\n--- Quản lý vườn ---\n"
                "1. Liệt kê danh sách vườn\n"
                "2. Xem chi tiết vườn\n"
                "3. Thêm vườn mới\n"
                "4. Sửa thông tin vườn\n"
                "5. Xóa vườn\n"
                "6. Chọn vườn đang làm việc\n"
                "0. Quay lại\n"
                "Chọn: ");
        fflush(m->out);
        if (read_trimmed_line(m, line, sizeof line) != 0) {
            return 0;
        }
        if (strcmp(line, "0") == 0) {
            return 0;
        } else if (strcmp(line, "1") == 0) {
            do_list_gardens(m);
        } else if (strcmp(line, "2") == 0) {
            rc = do_view_garden_detail(m);
        } else if (strcmp(line, "3") == 0) {
            rc = do_add_garden(m);
        } else if (strcmp(line, "4") == 0) {
            rc = do_update_garden(m);
        } else if (strcmp(line, "5") == 0) {
            rc = do_remove_garden(m);
        } else if (strcmp(line, "6") == 0) {
            rc = do_select_garden(m);
        } else {
            fprintf(m->out, "Lựa chọn không hợp lệ, vui lòng chọn từ 0 đến 6.\n");
        }
        if (rc < 0) {
            return 0;
        }
    }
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

        if (read_trimmed_line(m, line, sizeof line) != 0) {
            break;
        }
        if (strcmp(line, "0") == 0) {
            fprintf(m->out, "Tạm biệt.\n");
            break;
        } else if (strcmp(line, "1") == 0) {
            menu_manage_gardens(m);
        } else if (strcmp(line, "2") == 0) {
            fprintf(m->out, "Chức năng quét thiết bị sẽ được tích hợp ở bước kế tiếp.\n");
        } else if (strcmp(line, "3") == 0) {
            fprintf(m->out, "Chức năng quản lý thiết bị trong vườn sẽ được tích hợp ở bước kế tiếp.\n");
        } else {
            fprintf(m->out, "Lựa chọn không hợp lệ, vui lòng chọn từ 0 đến 3.\n");
        }
    }
    return 0;
}
