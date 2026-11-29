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

int menu_scan_and_add(menu_t *m) {
    scan_device_t found[GARDEN_MAX_DEVICES];
    char line[64];
    int choice = 0;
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

    fprintf(m->out, "Tìm thấy %d thiết bị:\n", n);
    for (int i = 0; i < n; i++) {
        int exists = (garden_find_device(g, found[i].device_id) != NULL);
        fprintf(m->out, "  %d. %s (%s) - %s:%d [%s]\n",
                i + 1, found[i].device_id, proto_dev_type_str(found[i].type),
                found[i].host, found[i].tcp_port,
                exists ? "đã có trong vườn" : "mới");
    }
    fprintf(m->out, "Nhập STT thiết bị muốn thêm vào vườn '%s' (0 để bỏ qua): ", g->name);
    fflush(m->out);
    if (read_trimmed_line(m, line, sizeof line) != 0 ||
        strcmp(line, "0") == 0 || line[0] == '\0') {
        return 0;
    }
    if (util_parse_int(line, 1, n, &choice) != 0) {
        fprintf(m->out, "Lỗi: STT thiết bị không hợp lệ.\n");
        return 0;
    }
    {
        const scan_device_t *sd = &found[choice - 1];
        if (garden_find_device(g, sd->device_id) != NULL) {
            fprintf(m->out, "Lỗi: thiết bị %s đã có trong vườn #%d.\n", sd->device_id, g->id);
            return 0;
        }
        if (garden_add_device(g, sd->device_id, sd->type, sd->host, sd->tcp_port, NULL) != 0) {
            fprintf(m->out, "Lỗi: không thể thêm thiết bị %s vào vườn.\n", sd->device_id);
            return 0;
        }
        (void)garden_save(&m->gardens, m->data_dir);
        fprintf(m->out, "Đã thêm thiết bị %s (%s) vào vườn #%d (%s).\n",
                sd->device_id, proto_dev_type_str(sd->type), g->id, g->name);
    }
    return 0;
}

int menu_connect_device(menu_t *m, garden_t *g, garden_device_t *d) {
    char pw[128];
    dev_conn_t conn;
    dev_reply_t rep;
    int rc;

    if (m == NULL || g == NULL || d == NULL) {
        return -1;
    }
    fprintf(m->out, "Nhập mật khẩu cho thiết bị %s (%s:%d): ",
            d->device_id, d->host, d->port);
    fflush(m->out);
    if (read_trimmed_line(m, pw, sizeof pw) != 0) {
        return -1;
    }
    if (pw[0] == '\0' || strchr(pw, ' ') != NULL) {
        fprintf(m->out, "Lỗi: mật khẩu không được rỗng hoặc chứa khoảng trắng.\n");
        return PROTO_BAD_ARG;
    }

    rc = dev_connect(&conn, d->host, d->port, m->app_id, pw, m->cmd_timeout_ms, &rep);
    if (rc < 0) {
        fprintf(m->out, "Lỗi: không kết nối được tới thiết bị %s (%s:%d).\n",
                d->device_id, d->host, d->port);
        return -1;
    }
    if (rc != PROTO_OK) {
        fprintf(m->out, "Kết nối bị từ chối [%d]: %s\n", rc, dev_strerror_vi(rc));
        return rc;
    }

    d->type = conn.type;
    (void)garden_set_device_token(g, d->device_id, conn.token);
    (void)garden_save(&m->gardens, m->data_dir);
    dev_close(&conn);
    fprintf(m->out, "Kết nối thành công tới %s (%s). Đã lưu token phiên làm việc.\n",
            d->device_id, proto_dev_type_str(d->type));
    return PROTO_OK;
}

static int send_once_with_saved_token(menu_t *m, const garden_device_t *d,
                                      const char *cmd_line, dev_reply_t *rep) {
    dev_conn_t conn;
    int rc;

    if (dev_open_with_token(&conn, d->host, d->port, d->token, m->cmd_timeout_ms) != 0) {
        fprintf(m->out, "Lỗi: không mở được kết nối TCP tới %s (%s:%d).\n",
                d->device_id, d->host, d->port);
        return -1;
    }
    rc = dev_send_cmd(&conn, cmd_line, rep);
    dev_close(&conn);
    if (rc < 0) {
        fprintf(m->out, "Lỗi: mất kết nối hoặc hết thời gian chờ phản hồi từ %s.\n",
                d->device_id);
    }
    return rc;
}

int menu_send_device_cmd(menu_t *m, garden_t *g, garden_device_t *d,
                         const char *cmd_line, dev_reply_t *rep) {
    int rc;

    if (m == NULL || g == NULL || d == NULL || cmd_line == NULL || rep == NULL) {
        return -1;
    }
    if (d->token[0] == '\0') {
        fprintf(m->out, "Thiết bị %s chưa có token, cần xác thực mật khẩu trước.\n",
                d->device_id);
        rc = menu_connect_device(m, g, d);
        if (rc != PROTO_OK) {
            return rc;
        }
    }

    rc = send_once_with_saved_token(m, d, cmd_line, rep);
    if (rc == PROTO_BAD_TOKEN) {
        fprintf(m->out, "Token của thiết bị %s không hợp lệ hoặc đã bị thu hồi [201: %s].\n",
                d->device_id, dev_strerror_vi(PROTO_BAD_TOKEN));
        (void)garden_set_device_token(g, d->device_id, NULL);
        (void)garden_save(&m->gardens, m->data_dir);
        rc = menu_connect_device(m, g, d);
        if (rc != PROTO_OK) {
            return rc;
        }
        rc = send_once_with_saved_token(m, d, cmd_line, rep);
    }
    return rc;
}

static void print_reply(menu_t *m, int rc, const dev_reply_t *rep) {
    if (rc < 0) {
        return;
    }
    if (rc == PROTO_MULTI) {
        fprintf(m->out, "Phản hồi [150 %s] (%d dòng):\n", rep->multi_tag, rep->line_count);
        for (int i = 0; i < rep->line_count; i++) {
            fprintf(m->out, "  %s\n", rep->lines[i]);
        }
        return;
    }
    if (rc == PROTO_OK) {
        if (rep->detail[0]) {
            fprintf(m->out, "Phản hồi [100] (%s): %s\n", dev_strerror_vi(rc), rep->detail);
        } else {
            fprintf(m->out, "Phản hồi [100]: %s.\n", dev_strerror_vi(rc));
        }
        return;
    }
    if (rep->detail[0]) {
        fprintf(m->out, "Lỗi [%d] %s: %s\n", rc, dev_strerror_vi(rc), rep->detail);
    } else {
        fprintf(m->out, "Lỗi [%d]: %s\n", rc, dev_strerror_vi(rc));
    }
}

static void run_and_print_cmd(menu_t *m, garden_t *g, garden_device_t *d, const char *cmd) {
    dev_reply_t rep;
    int rc = menu_send_device_cmd(m, g, d, cmd, &rep);
    print_reply(m, rc, &rep);
}

static int action_change_passwd(menu_t *m, garden_t *g, garden_device_t *d) {
    char old_pw[64], new_pw[64], cmd[192];

    fprintf(m->out, "Mật khẩu hiện tại: ");
    if (read_trimmed_line(m, old_pw, sizeof old_pw) != 0) return -1;
    fprintf(m->out, "Mật khẩu mới (4-32 ký tự, không dấu cách): ");
    if (read_trimmed_line(m, new_pw, sizeof new_pw) != 0) return -1;
    if (old_pw[0] == '\0' || new_pw[0] == '\0' ||
        strchr(old_pw, ' ') != NULL || strchr(new_pw, ' ') != NULL) {
        fprintf(m->out, "Lỗi: mật khẩu không được rỗng hoặc chứa khoảng trắng.\n");
        return 0;
    }
    snprintf(cmd, sizeof cmd, "PASSWD %s %s", old_pw, new_pw);
    run_and_print_cmd(m, g, d, cmd);
    return 0;
}

static int action_power(menu_t *m, garden_t *g, garden_device_t *d) {
    char choice[32];

    fprintf(m->out, "Trạng thái nguồn (1/ON = Bật, 2/OFF = Tắt): ");
    if (read_trimmed_line(m, choice, sizeof choice) != 0) return -1;
    if (strcmp(choice, "1") == 0 || strcmp(choice, "ON") == 0 || strcmp(choice, "on") == 0) {
        run_and_print_cmd(m, g, d, "POWER ON");
    } else if (strcmp(choice, "2") == 0 || strcmp(choice, "OFF") == 0 || strcmp(choice, "off") == 0) {
        run_and_print_cmd(m, g, d, "POWER OFF");
    } else {
        fprintf(m->out, "Lỗi: vui lòng chọn 1 (ON) hoặc 2 (OFF).\n");
    }
    return 0;
}

static int action_view_info_data(menu_t *m, garden_t *g, garden_device_t *d) {
    char choice[32], n_str[32], cmd[64];
    int n = 20;

    fprintf(m->out,
            "\n--- Xem thông tin thiết bị %s (%s) ---\n"
            "1. Thông tin thiết bị (INFO)\n"
            "2. Trạng thái hiện tại (STATUS)\n"
            "3. Tham số cài đặt (PARAMS)\n"
            "4. Dữ liệu cảm biến mới nhất (DATA)\n"
            "5. Lịch sử đo cảm biến (HISTORY)\n"
            "0. Quay lại\n"
            "Chọn: ",
            d->device_id, proto_dev_type_str(d->type));
    fflush(m->out);
    if (read_trimmed_line(m, choice, sizeof choice) != 0) return -1;

    if (strcmp(choice, "0") == 0) {
        return 0;
    } else if (strcmp(choice, "1") == 0) {
        run_and_print_cmd(m, g, d, "INFO");
    } else if (strcmp(choice, "2") == 0) {
        run_and_print_cmd(m, g, d, "STATUS");
    } else if (strcmp(choice, "3") == 0) {
        run_and_print_cmd(m, g, d, "PARAMS");
    } else if (strcmp(choice, "4") == 0) {
        run_and_print_cmd(m, g, d, "DATA");
    } else if (strcmp(choice, "5") == 0) {
        fprintf(m->out, "Số mẫu lịch sử muốn xem (để trống = 20): ");
        if (read_trimmed_line(m, n_str, sizeof n_str) != 0) return -1;
        if (n_str[0] == '\0') {
            run_and_print_cmd(m, g, d, "HISTORY");
        } else if (util_parse_int(n_str, 1, 10000, &n) == 0) {
            snprintf(cmd, sizeof cmd, "HISTORY %d", n);
            run_and_print_cmd(m, g, d, cmd);
        } else {
            fprintf(m->out, "Lỗi: số mẫu phải là số nguyên dương.\n");
        }
    } else {
        fprintf(m->out, "Lựa chọn không hợp lệ.\n");
    }
    return 0;
}

static int prompt_and_set_single(menu_t *m, garden_t *g, garden_device_t *d,
                                 const char *key, const char *prompt) {
    char val[128], cmd[256];

    fprintf(m->out, "%s: ", prompt);
    if (read_trimmed_line(m, val, sizeof val) != 0) return -1;
    if (val[0] == '\0' || strchr(val, ' ') != NULL) {
        fprintf(m->out, "Lỗi: giá trị không được rỗng hoặc chứa khoảng trắng.\n");
        return 0;
    }
    snprintf(cmd, sizeof cmd, "SET %s %s", key, val);
    run_and_print_cmd(m, g, d, cmd);
    return 0;
}

static int prompt_and_set_sensor_link(menu_t *m, garden_t *g, garden_device_t *d) {
    char host[64], port_str[32], pw[64], cmd[256];

    fprintf(m->out, "IPv4 của cảm biến (vd 127.0.0.1): ");
    if (read_trimmed_line(m, host, sizeof host) != 0) return -1;
    fprintf(m->out, "Cổng TCP của cảm biến (vd 7001): ");
    if (read_trimmed_line(m, port_str, sizeof port_str) != 0) return -1;
    fprintf(m->out, "Mật khẩu của cảm biến: ");
    if (read_trimmed_line(m, pw, sizeof pw) != 0) return -1;

    if (host[0] == '\0' || port_str[0] == '\0' || pw[0] == '\0' ||
        strchr(host, ' ') != NULL || strchr(port_str, ' ') != NULL || strchr(pw, ' ') != NULL) {
        fprintf(m->out, "Lỗi: thông tin kết nối cảm biến không hợp lệ.\n");
        return 0;
    }
    snprintf(cmd, sizeof cmd, "SET SENSOR %s %s %s", host, port_str, pw);
    run_and_print_cmd(m, g, d, cmd);
    return 0;
}

static int action_set_params(menu_t *m, garden_t *g, garden_device_t *d) {
    char choice[32];

    if (d->type == DEV_SENSOR) {
        fprintf(m->out,
                "\n--- Thiết lập cảm biến %s ---\n"
                "1. Chu kỳ ghi dữ liệu T phút (SET INTERVAL)\n"
                "0. Quay lại\nChọn: ",
                d->device_id);
        if (read_trimmed_line(m, choice, sizeof choice) != 0) return -1;
        if (strcmp(choice, "1") == 0) {
            return prompt_and_set_single(m, g, d, "INTERVAL", "Nhập chu kỳ T (1..1440 phút)");
        }
        return 0;
    }

    if (d->type == DEV_PUMP) {
        fprintf(m->out,
                "\n--- Thiết lập bộ tưới nước %s ---\n"
                "1. Ngưỡng độ ẩm dưới HMIN (%%)\n"
                "2. Ngưỡng độ ẩm trên HMAX (%%)\n"
                "3. Lịch tưới cố định SCHEDULE (HH:MM,... hoặc NONE)\n"
                "4. Lượng nước mỗi lần tưới VOLUME (lít)\n"
                "5. Cảm biến liên kết SENSOR (host port password)\n"
                "0. Quay lại\nChọn: ",
                d->device_id);
        if (read_trimmed_line(m, choice, sizeof choice) != 0) return -1;
        if (strcmp(choice, "1") == 0) return prompt_and_set_single(m, g, d, "HMIN", "Nhập HMIN (%)");
        if (strcmp(choice, "2") == 0) return prompt_and_set_single(m, g, d, "HMAX", "Nhập HMAX (%)");
        if (strcmp(choice, "3") == 0) return prompt_and_set_single(m, g, d, "SCHEDULE", "Nhập SCHEDULE (vd 06:00,17:30 hoặc NONE)");
        if (strcmp(choice, "4") == 0) return prompt_and_set_single(m, g, d, "VOLUME", "Nhập VOLUME (lít)");
        if (strcmp(choice, "5") == 0) return prompt_and_set_sensor_link(m, g, d);
        return 0;
    }

    if (d->type == DEV_FERT) {
        fprintf(m->out,
                "\n--- Thiết lập bộ bón phân NPK %s ---\n"
                "1. Ngưỡng đạm tối thiểu NMIN\n"
                "2. Ngưỡng lân tối thiểu PMIN\n"
                "3. Ngưỡng kali tối thiểu KMIN\n"
                "4. Nồng độ phân hòa nước CONC (gam/lít)\n"
                "5. Lượng nước tưới kèm VOLUME (lít)\n"
                "6. Tỉ lệ phân NPK_RATIO (n:p:k)\n"
                "7. Cảm biến liên kết SENSOR (host port password)\n"
                "0. Quay lại\nChọn: ",
                d->device_id);
        if (read_trimmed_line(m, choice, sizeof choice) != 0) return -1;
        if (strcmp(choice, "1") == 0) return prompt_and_set_single(m, g, d, "NMIN", "Nhập NMIN");
        if (strcmp(choice, "2") == 0) return prompt_and_set_single(m, g, d, "PMIN", "Nhập PMIN");
        if (strcmp(choice, "3") == 0) return prompt_and_set_single(m, g, d, "KMIN", "Nhập KMIN");
        if (strcmp(choice, "4") == 0) return prompt_and_set_single(m, g, d, "CONC", "Nhập CONC (g/l)");
        if (strcmp(choice, "5") == 0) return prompt_and_set_single(m, g, d, "VOLUME", "Nhập VOLUME (lít)");
        if (strcmp(choice, "6") == 0) return prompt_and_set_single(m, g, d, "NPK_RATIO", "Nhập NPK_RATIO (vd 1:1:1)");
        if (strcmp(choice, "7") == 0) return prompt_and_set_sensor_link(m, g, d);
        return 0;
    }

    if (d->type == DEV_LIGHT) {
        fprintf(m->out,
                "\n--- Thiết lập đèn quang hợp %s ---\n"
                "1. Công suất chiếu sáng WATT (0..400 W)\n"
                "2. Khung giờ bật SCHEDULE (HH:MM-HH:MM,... hoặc NONE)\n"
                "0. Quay lại\nChọn: ",
                d->device_id);
        if (read_trimmed_line(m, choice, sizeof choice) != 0) return -1;
        if (strcmp(choice, "1") == 0) return prompt_and_set_single(m, g, d, "WATT", "Nhập công suất WATT (W)");
        if (strcmp(choice, "2") == 0) return prompt_and_set_single(m, g, d, "SCHEDULE", "Nhập SCHEDULE (vd 06:00-10:00 hoặc NONE)");
        return 0;
    }
    return 0;
}

static int action_direct_control(menu_t *m, garden_t *g, garden_device_t *d) {
    char val[64], cmd[128];

    if (d->type == DEV_PUMP) {
        fprintf(m->out, "Nhập lượng nước cần bơm ngay (lít): ");
        if (read_trimmed_line(m, val, sizeof val) != 0) return -1;
        if (val[0] == '\0' || strchr(val, ' ') != NULL) {
            fprintf(m->out, "Lỗi: lượng nước không hợp lệ.\n");
            return 0;
        }
        snprintf(cmd, sizeof cmd, "PUMP %s", val);
        run_and_print_cmd(m, g, d, cmd);
        return 0;
    }
    if (d->type == DEV_FERT) {
        run_and_print_cmd(m, g, d, "FERTILIZE");
        return 0;
    }
    if (d->type == DEV_LIGHT) {
        fprintf(m->out, "Điều khiển đèn trực tiếp (1/ON = Bật, 2/OFF = Tắt): ");
        if (read_trimmed_line(m, val, sizeof val) != 0) return -1;
        if (strcmp(val, "1") == 0 || strcmp(val, "ON") == 0 || strcmp(val, "on") == 0) {
            run_and_print_cmd(m, g, d, "LIGHT ON");
        } else if (strcmp(val, "2") == 0 || strcmp(val, "OFF") == 0 || strcmp(val, "off") == 0) {
            run_and_print_cmd(m, g, d, "LIGHT OFF");
        } else {
            fprintf(m->out, "Lỗi: vui lòng chọn 1 (ON) hoặc 2 (OFF).\n");
        }
        return 0;
    }
    fprintf(m->out, "Thiết bị cảm biến (SENSOR) không có lệnh điều khiển trực tiếp.\n");
    return 0;
}

static int action_view_log(menu_t *m, garden_t *g, garden_device_t *d) {
    char n_str[32], cmd[64];
    int n = 20;

    fprintf(m->out, "Số dòng log muốn xem (để trống = 20): ");
    if (read_trimmed_line(m, n_str, sizeof n_str) != 0) return -1;
    if (n_str[0] == '\0') {
        run_and_print_cmd(m, g, d, "LOG");
    } else if (util_parse_int(n_str, 1, 10000, &n) == 0) {
        snprintf(cmd, sizeof cmd, "LOG %d", n);
        run_and_print_cmd(m, g, d, cmd);
    } else {
        fprintf(m->out, "Lỗi: số dòng log phải là số nguyên dương.\n");
    }
    return 0;
}

static void device_action_loop(menu_t *m, garden_t *g, garden_device_t *d) {
    char line[64];

    for (;;) {
        int rc = 0;

        fprintf(m->out,
                "\n--- Thiết bị %s (%s) @ %s:%d [%s] ---\n"
                "a. Kết nối (nhập mật khẩu)      b. Đổi mật khẩu\n"
                "c. Bật/Tắt                       d. Xem thông tin / thông số / trạng thái / dữ liệu\n"
                "e. Thiết lập thông số            f. Điều khiển trực tiếp (tưới / bón / đèn)\n"
                "g. Xem log thiết bị              h. Xóa thiết bị khỏi vườn\n"
                "0. Quay lại\n"
                "Chọn: ",
                d->device_id, proto_dev_type_str(d->type), d->host, d->port,
                d->token[0] ? "đã có token" : "chưa kết nối");
        fflush(m->out);
        if (read_trimmed_line(m, line, sizeof line) != 0 || strcmp(line, "0") == 0) {
            return;
        }
        if (strcmp(line, "a") == 0) {
            (void)menu_connect_device(m, g, d);
        } else if (strcmp(line, "b") == 0) {
            rc = action_change_passwd(m, g, d);
        } else if (strcmp(line, "c") == 0) {
            rc = action_power(m, g, d);
        } else if (strcmp(line, "d") == 0) {
            rc = action_view_info_data(m, g, d);
        } else if (strcmp(line, "e") == 0) {
            rc = action_set_params(m, g, d);
        } else if (strcmp(line, "f") == 0) {
            rc = action_direct_control(m, g, d);
        } else if (strcmp(line, "g") == 0) {
            rc = action_view_log(m, g, d);
        } else if (strcmp(line, "h") == 0) {
            char removed_id[GARDEN_ID_MAX + 1];
            util_str_copy(removed_id, sizeof removed_id, d->device_id);
            if (garden_remove_device(g, removed_id) == 0) {
                (void)garden_save(&m->gardens, m->data_dir);
                fprintf(m->out, "Đã xóa thiết bị %s khỏi vườn #%d.\n", removed_id, g->id);
            }
            return;
        } else {
            fprintf(m->out, "Lựa chọn không hợp lệ.\n");
        }
        if (rc < 0) {
            return;
        }
    }
}

int menu_manage_devices(menu_t *m) {
    garden_t *g;
    char line[64];
    int choice = 0;

    if (m == NULL) {
        return -1;
    }
    g = menu_current_garden(m);
    if (g == NULL) {
        fprintf(m->out, "Lỗi: vui lòng tạo hoặc chọn một vườn trước.\n");
        return 0;
    }
    if (g->device_count == 0) {
        fprintf(m->out, "Vườn '%s' chưa có thiết bị nào. Hãy dùng mục '2. Quét thiết bị'.\n",
                g->name);
        return 0;
    }

    fprintf(m->out, "\n--- Thiết bị trong vườn '%s' (#%d) ---\n", g->name, g->id);
    for (int i = 0; i < g->device_count; i++) {
        const garden_device_t *d = &g->devices[i];
        fprintf(m->out, "  %d. %s (%s) - %s:%d [%s]\n",
                i + 1, d->device_id, proto_dev_type_str(d->type), d->host, d->port,
                d->token[0] ? "đã có token" : "chưa kết nối");
    }
    fprintf(m->out, "Chọn STT thiết bị (0 để quay lại): ");
    fflush(m->out);
    if (read_trimmed_line(m, line, sizeof line) != 0 ||
        strcmp(line, "0") == 0 || line[0] == '\0') {
        return 0;
    }
    if (util_parse_int(line, 1, g->device_count, &choice) != 0) {
        fprintf(m->out, "Lỗi: STT thiết bị không hợp lệ.\n");
        return 0;
    }
    device_action_loop(m, g, &g->devices[choice - 1]);
    return 0;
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
            menu_scan_and_add(m);
        } else if (strcmp(line, "3") == 0) {
            menu_manage_devices(m);
        } else {
            fprintf(m->out, "Lựa chọn không hợp lệ, vui lòng chọn từ 0 đến 3.\n");
        }
    }
    return 0;
}
