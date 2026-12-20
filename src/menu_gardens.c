#include "menu_internal.h"
#include "support.h"

#include <string.h>

static void do_list_gardens(menu_t *m) {
    char buf[8192];

    if (garden_format_list(&m->gardens, buf, sizeof buf) >= 0) {
        fprintf(m->out, "%s", buf);
    }
    if (m->current_garden_id > 0) {
        fprintf(m->out, "-> Vườn đang chọn: #%d\n", m->current_garden_id);
    }
}

static void print_garden_detail(menu_t *m, const garden_t *g) {
    char buf[8192];

    if (garden_format_detail(g, buf, sizeof buf) >= 0) {
        fprintf(m->out, "%s", buf);
    }
}

static int do_view_garden_detail(menu_t *m) {
    char line[64];
    int id = 0;
    const garden_t *g;

    fprintf(m->out, "Nhập ID vườn cần xem (để trống = vườn đang chọn): ");
    if (menu_read_line(m, line, sizeof line) != 0) {
        return -1;
    }
    if (strcmp(line, "0") == 0) return 0;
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
    print_garden_detail(m, g);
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
    if (menu_read_line(m, name, sizeof name) != 0) return -1;
    fprintf(m->out, "Loại cây trồng: ");
    if (menu_read_line(m, crop, sizeof crop) != 0) return -1;
    fprintf(m->out, "Diện tích (m2): ");
    if (menu_read_line(m, area_str, sizeof area_str) != 0) return -1;
    fprintf(m->out, "Ghi chú (có thể để trống): ");
    if (menu_read_line(m, note, sizeof note) != 0) return -1;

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
    if (menu_read_line(m, id_str, sizeof id_str) != 0) return -1;
    if (util_parse_int(id_str, 1, 1000000, &id) != 0 ||
        garden_find(&m->gardens, id) == NULL) {
        fprintf(m->out, "Lỗi: không tìm thấy vườn cần sửa.\n");
        return 0;
    }

    fprintf(m->out, "Tên vườn mới: ");
    if (menu_read_line(m, name, sizeof name) != 0) return -1;
    fprintf(m->out, "Loại cây trồng mới: ");
    if (menu_read_line(m, crop, sizeof crop) != 0) return -1;
    fprintf(m->out, "Diện tích mới (m2): ");
    if (menu_read_line(m, area_str, sizeof area_str) != 0) return -1;
    fprintf(m->out, "Ghi chú mới: ");
    if (menu_read_line(m, note, sizeof note) != 0) return -1;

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
    if (menu_read_line(m, id_str, sizeof id_str) != 0) return -1;
    if (util_parse_int(id_str, 1, 1000000, &id) != 0 ||
        garden_remove(&m->gardens, id) != 0) {
        fprintf(m->out, "Lỗi: không tìm thấy vườn cần xóa.\n");
        return 0;
    }
    menu_refresh_selection(m);
    (void)garden_save(&m->gardens, m->data_dir);
    fprintf(m->out, "Đã xóa vườn #%d.\n", id);
    return 0;
}

static int work_in_garden(menu_t *m, const garden_t *g) {
    char line[64];

    for (;;) {
        fprintf(m->out,
                "\n--- Vườn đang làm việc: %s (#%d) ---\n"
                "1. Xem chi tiết vườn\n"
                "2. Quét thiết bị\n"
                "3. Thiết bị trong vườn\n"
                "0. Quay lại quản lý vườn\n"
                "Chọn: ", g->name, g->id);
        fflush(m->out);
        if (menu_read_line(m, line, sizeof line) != 0) return -1;

        if (strcmp(line, "0") == 0) return 0;
        if (strcmp(line, "1") == 0) {
            print_garden_detail(m, g);
        } else if (strcmp(line, "2") == 0) {
            menu_scan_and_add(m);
        } else if (strcmp(line, "3") == 0) {
            menu_manage_devices(m);
        } else {
            fprintf(m->out, "Lựa chọn không hợp lệ, vui lòng chọn từ 0 đến 3.\n");
        }
    }
}

static int do_select_garden(menu_t *m) {
    char id_str[64];
    int id = 0;
    garden_t *g;

    do_list_gardens(m);
    if (m->gardens.count == 0) return 0;
    fprintf(m->out, "Nhập ID vườn muốn chọn (0 để quay lại): ");
    fflush(m->out);
    if (menu_read_line(m, id_str, sizeof id_str) != 0) return -1;
    if (strcmp(id_str, "0") == 0) return 0;
    if (util_parse_int(id_str, 1, 1000000, &id) != 0 ||
        (g = garden_find(&m->gardens, id)) == NULL) {
        fprintf(m->out, "Lỗi: không tìm thấy vườn.\n");
        return 0;
    }
    m->current_garden_id = g->id;
    fprintf(m->out, "Đã chọn vườn #%d (%s).\n", g->id, g->name);
    return work_in_garden(m, g);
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
                "0. Thoát\n"
                "Chọn: ");
        fflush(m->out);
        if (menu_read_line(m, line, sizeof line) != 0) {
            return 0;
        }
        if (strcmp(line, "0") == 0) {
            fprintf(m->out, "Tạm biệt.\n");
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

int menu_scan_and_add(menu_t *m) {
    scan_device_t found[GARDEN_MAX_DEVICES];
    char line[64];
    int n;
    garden_t *g;

    if (m == NULL) {
        return -1;
    }
    g = menu_current_garden(m);
    if (g == NULL) {
        fprintf(m->out, "Lỗi: vui lòng tạo hoặc chọn một vườn trước khi quét thiết bị.\n");
        return 0;
    }

    fprintf(m->out, "Đang quét thiết bị qua UDP (%s:%d)...\n", m->scan_host, m->scan_port);
    fflush(m->out);
    n = scan_devices(m->scan_host, m->scan_port, m->app_id,
                     m->scan_timeout_ms, found, GARDEN_MAX_DEVICES);
    if (n < 0) {
        fprintf(m->out, "Lỗi: không thể thực hiện quét thiết bị.\n");
        return 0;
    }
    if (n == 0) {
        fprintf(m->out, "Không tìm thấy thiết bị nào.\n");
        return 0;
    }

    for (;;) {
        int choice;
        fprintf(m->out, "Tìm thấy %d thiết bị:\n", n);
        for (int i = 0; i < n; i++) {
            int exists = garden_find_device(g, found[i].device_id) != NULL;
            fprintf(m->out, "  %d. %s (%s) - %s:%d [%s]\n",
                    i + 1, found[i].device_id, proto_dev_type_str(found[i].type),
                    found[i].host, found[i].tcp_port,
                    exists ? "đã có trong vườn" : "mới");
        }
        fprintf(m->out, "Nhập STT thiết bị muốn thêm vào vườn '%s' (0 để quay lại): ", g->name);
        fflush(m->out);
        if (menu_read_line(m, line, sizeof line) != 0 ||
            strcmp(line, "0") == 0 || line[0] == '\0') return 0;
        if (util_parse_int(line, 1, n, &choice) != 0) {
            fprintf(m->out, "Lỗi: STT thiết bị không hợp lệ.\n");
            continue;
        }
        const scan_device_t *sd = &found[choice - 1];
        if (garden_find_device(g, sd->device_id) != NULL) {
            fprintf(m->out, "Lỗi: thiết bị %s đã có trong vườn #%d.\n", sd->device_id, g->id);
            continue;
        }
        if (garden_add_device(g, sd->device_id, sd->type, sd->host, sd->tcp_port, NULL) != 0) {
            fprintf(m->out, "Lỗi: không thể thêm thiết bị %s vào vườn.\n", sd->device_id);
            continue;
        }
        if (garden_save(&m->gardens, m->data_dir) != 0) {
            (void)garden_remove_device(g, sd->device_id);
            fprintf(m->out, "Lỗi: không lưu được thiết bị %s vào vườn.\n", sd->device_id);
            continue;
        }
        fprintf(m->out, "Đã thêm thiết bị %s (%s) vào vườn #%d (%s).\n",
                sd->device_id, proto_dev_type_str(sd->type), g->id, g->name);
    }
}
