#include "menu_internal.h"
#include "support.h"

#include <stdbool.h>
#include <string.h>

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
    if (menu_read_line(m, pw, sizeof pw) != 0) {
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

void menu_print_command_result(menu_t *m, garden_t *g, garden_device_t *d, const char *cmd) {
    dev_reply_t rep;
    int rc = menu_send_device_cmd(m, g, d, cmd, &rep);
    print_reply(m, rc, &rep);
}

static int action_change_passwd(menu_t *m, garden_t *g, garden_device_t *d) {
    char old_pw[64], new_pw[64], cmd[192];

    fprintf(m->out, "Mật khẩu hiện tại: ");
    if (menu_read_line(m, old_pw, sizeof old_pw) != 0) return -1;
    fprintf(m->out, "Mật khẩu mới (4-32 ký tự, không dấu cách): ");
    if (menu_read_line(m, new_pw, sizeof new_pw) != 0) return -1;
    if (old_pw[0] == '\0' || new_pw[0] == '\0' ||
        strchr(old_pw, ' ') != NULL || strchr(new_pw, ' ') != NULL) {
        fprintf(m->out, "Lỗi: mật khẩu không được rỗng hoặc chứa khoảng trắng.\n");
        return 0;
    }
    snprintf(cmd, sizeof cmd, "PASSWD %s %s", old_pw, new_pw);
    menu_print_command_result(m, g, d, cmd);
    return 0;
}

static int action_power(menu_t *m, garden_t *g, garden_device_t *d) {
    char choice[32];

    fprintf(m->out, "Trạng thái nguồn (1/ON = Bật, 2/OFF = Tắt, 0 = Hủy): ");
    if (menu_read_line(m, choice, sizeof choice) != 0) return -1;
    if (strcmp(choice, "0") == 0) return 0;
    if (strcmp(choice, "1") == 0 || strcmp(choice, "ON") == 0 || strcmp(choice, "on") == 0) {
        menu_print_command_result(m, g, d, "POWER ON");
    } else if (strcmp(choice, "2") == 0 || strcmp(choice, "OFF") == 0 || strcmp(choice, "off") == 0) {
        menu_print_command_result(m, g, d, "POWER OFF");
    } else {
        fprintf(m->out, "Lỗi: vui lòng chọn 1 (ON) hoặc 2 (OFF).\n");
    }
    return 0;
}

static int action_view_info_data(menu_t *m, garden_t *g, garden_device_t *d) {
    static const char *const commands[] = {"INFO", "STATUS", "PARAMS", "DATA"};
    char line[32], cmd[64];

    for (;;) {
        int choice, n;
        bool sensor = d->type == DEV_SENSOR;
        fprintf(m->out,
                "\n--- Xem thông tin thiết bị %s (%s) ---\n"
                "1. Thông tin thiết bị (INFO)\n"
                "2. Trạng thái hiện tại (STATUS)\n"
                "3. Tham số cài đặt (PARAMS)\n",
                d->device_id, proto_dev_type_str(d->type));
        if (sensor) {
            fprintf(m->out, "4. Dữ liệu cảm biến mới nhất (DATA)\n"
                            "5. Lịch sử đo cảm biến (HISTORY)\n");
        }
        fprintf(m->out, "0. Quay lại menu thiết bị\nChọn: ");
        fflush(m->out);
        if (menu_read_line(m, line, sizeof line) != 0) return -1;
        if (strcmp(line, "0") == 0) return 0;

        if (util_parse_int(line, 1, sensor ? 5 : 3, &choice) != 0) {
            fprintf(m->out, "Lựa chọn không hợp lệ.\n");
        } else if (choice < 5) {
            menu_print_command_result(m, g, d, commands[choice - 1]);
        } else {
            fprintf(m->out, "Số mẫu lịch sử (Enter = 20, 0 = quay lại): ");
            fflush(m->out);
            if (menu_read_line(m, line, sizeof line) != 0) return -1;
            if (strcmp(line, "0") == 0) continue;
            if (line[0] == '\0') {
                menu_print_command_result(m, g, d, "HISTORY");
            } else if (util_parse_int(line, 1, 10000, &n) == 0) {
                snprintf(cmd, sizeof cmd, "HISTORY %d", n);
                menu_print_command_result(m, g, d, cmd);
            } else {
                fprintf(m->out, "Lỗi: số mẫu phải là số nguyên dương.\n");
            }
        }
    }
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
                "0. Quay lại danh sách thiết bị\n"
                "Chọn: ",
                d->device_id, proto_dev_type_str(d->type), d->host, d->port,
                d->token[0] ? "đã có token" : "chưa kết nối");
        fflush(m->out);
        if (menu_read_line(m, line, sizeof line) != 0 || strcmp(line, "0") == 0) {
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
            rc = menu_set_device_params(m, g, d);
        } else if (strcmp(line, "f") == 0) {
            rc = menu_control_device(m, g, d);
        } else if (strcmp(line, "g") == 0) {
            rc = menu_show_device_log(m, g, d);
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

    if (m == NULL) {
        return -1;
    }
    g = menu_current_garden(m);
    if (g == NULL) {
        fprintf(m->out, "Lỗi: vui lòng tạo hoặc chọn một vườn trước.\n");
        return 0;
    }
    for (;;) {
        int choice;
        fprintf(m->out, "\n--- Thiết bị trong vườn '%s' (#%d) ---\n", g->name, g->id);
        if (g->device_count == 0) {
            fprintf(m->out, "Vườn '%s' chưa có thiết bị nào. Quay lại để quét thiết bị.\n", g->name);
        }
        for (int i = 0; i < g->device_count; i++) {
            const garden_device_t *d = &g->devices[i];
            fprintf(m->out, "%d. %s (%s) - %s:%d [%s]\n",
                    i + 1, d->device_id, proto_dev_type_str(d->type), d->host, d->port,
                    d->token[0] ? "đã có token" : "chưa kết nối");
        }
        fprintf(m->out, "0. Quay lại menu vườn\nChọn: ");
        fflush(m->out);
        if (menu_read_line(m, line, sizeof line) != 0 || strcmp(line, "0") == 0) return 0;
        if (util_parse_int(line, 1, g->device_count, &choice) == 0) {
            device_action_loop(m, g, &g->devices[choice - 1]);
        } else {
            fprintf(m->out, "Lỗi: STT thiết bị không hợp lệ.\n");
        }
    }
}
