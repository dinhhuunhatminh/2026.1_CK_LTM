#include "menu_internal.h"
#include "support.h"

#include <string.h>

static int prompt_and_set_single(menu_t *m, garden_t *g, garden_device_t *d,
                                 const char *key, const char *prompt) {
    char val[128], cmd[256];

    fprintf(m->out, "%s: ", prompt);
    if (menu_read_line(m, val, sizeof val) != 0) return -1;
    if (val[0] == '\0' || strchr(val, ' ') != NULL) {
        fprintf(m->out, "Lỗi: giá trị không được rỗng hoặc chứa khoảng trắng.\n");
        return 0;
    }
    snprintf(cmd, sizeof cmd, "SET %s %s", key, val);
    menu_print_command_result(m, g, d, cmd);
    return 0;
}

static int prompt_and_set_sensor_link(menu_t *m, garden_t *g, garden_device_t *d) {
    char host[64], port_str[32], pw[64], cmd[256];

    fprintf(m->out, "IPv4 của cảm biến (vd 127.0.0.1): ");
    if (menu_read_line(m, host, sizeof host) != 0) return -1;
    fprintf(m->out, "Cổng TCP của cảm biến (vd 7001): ");
    if (menu_read_line(m, port_str, sizeof port_str) != 0) return -1;
    fprintf(m->out, "Mật khẩu của cảm biến: ");
    if (menu_read_line(m, pw, sizeof pw) != 0) return -1;

    if (host[0] == '\0' || port_str[0] == '\0' || pw[0] == '\0' ||
        strchr(host, ' ') != NULL || strchr(port_str, ' ') != NULL || strchr(pw, ' ') != NULL) {
        fprintf(m->out, "Lỗi: thông tin kết nối cảm biến không hợp lệ.\n");
        return 0;
    }
    snprintf(cmd, sizeof cmd, "SET SENSOR %s %s %s", host, port_str, pw);
    menu_print_command_result(m, g, d, cmd);
    return 0;
}

int menu_set_device_params(menu_t *m, garden_t *g, garden_device_t *d) {
    typedef struct {
        const char *label;
        const char *key;
        const char *prompt;
    } setting_t;
    static const setting_t sensor[] = {
        {"Chu kỳ ghi dữ liệu (INTERVAL)", "INTERVAL", "Nhập chu kỳ (1..1440 phút)"},
    };
    static const setting_t pump[] = {
        {"Ngưỡng độ ẩm dưới HMIN (%)", "HMIN", "Nhập HMIN (%)"},
        {"Ngưỡng độ ẩm trên HMAX (%)", "HMAX", "Nhập HMAX (%)"},
        {"Lịch tưới cố định SCHEDULE", "SCHEDULE", "Nhập SCHEDULE (vd 06:00,17:30 hoặc NONE)"},
        {"Lượng nước mỗi lần tưới VOLUME (lít)", "VOLUME", "Nhập VOLUME (lít)"},
        {"Cảm biến liên kết SENSOR", "SENSOR", NULL},
    };
    static const setting_t fertilizer[] = {
        {"Ngưỡng đạm tối thiểu NMIN", "NMIN", "Nhập NMIN"},
        {"Ngưỡng lân tối thiểu PMIN", "PMIN", "Nhập PMIN"},
        {"Ngưỡng kali tối thiểu KMIN", "KMIN", "Nhập KMIN"},
        {"Nồng độ phân hòa nước CONC (gam/lít)", "CONC", "Nhập CONC (g/l)"},
        {"Lượng nước tưới kèm VOLUME (lít)", "VOLUME", "Nhập VOLUME (lít)"},
        {"Tỉ lệ phân NPK_RATIO (n:p:k)", "NPK_RATIO", "Nhập NPK_RATIO (vd 1:1:1)"},
        {"Cảm biến liên kết SENSOR", "SENSOR", NULL},
    };
    static const setting_t light[] = {
        {"Công suất chiếu sáng WATT (0..400 W)", "WATT", "Nhập công suất WATT (W)"},
        {"Khung giờ bật SCHEDULE", "SCHEDULE", "Nhập SCHEDULE (vd 06:00-10:00 hoặc NONE)"},
    };
    const setting_t *settings;
    int count;
    char line[32];

    switch (d->type) {
        case DEV_SENSOR: settings = sensor; count = sizeof sensor / sizeof sensor[0]; break;
        case DEV_PUMP: settings = pump; count = sizeof pump / sizeof pump[0]; break;
        case DEV_FERT: settings = fertilizer; count = sizeof fertilizer / sizeof fertilizer[0]; break;
        case DEV_LIGHT: settings = light; count = sizeof light / sizeof light[0]; break;
        default: return 0;
    }

    for (;;) {
        int choice;
        fprintf(m->out, "\n--- Thiết lập thiết bị %s (%s) ---\n",
                d->device_id, proto_dev_type_str(d->type));
        for (int i = 0; i < count; i++) {
            fprintf(m->out, "%d. %s\n", i + 1, settings[i].label);
        }
        fprintf(m->out, "0. Quay lại menu thiết bị\nChọn: ");
        fflush(m->out);
        if (menu_read_line(m, line, sizeof line) != 0) return -1;
        if (strcmp(line, "0") == 0) return 0;
        if (util_parse_int(line, 1, count, &choice) != 0) {
            fprintf(m->out, "Lựa chọn không hợp lệ.\n");
            continue;
        }
        const setting_t *setting = &settings[choice - 1];
        int rc = setting->prompt ? prompt_and_set_single(m, g, d, setting->key, setting->prompt) :
                                   prompt_and_set_sensor_link(m, g, d);
        if (rc < 0) return rc;
    }
}

int menu_control_device(menu_t *m, garden_t *g, garden_device_t *d) {
    char val[64], cmd[128];

    if (d->type == DEV_PUMP) {
        fprintf(m->out, "Nhập lượng nước cần bơm ngay (lít): ");
        if (menu_read_line(m, val, sizeof val) != 0) return -1;
        if (val[0] == '\0' || strchr(val, ' ') != NULL) {
            fprintf(m->out, "Lỗi: lượng nước không hợp lệ.\n");
            return 0;
        }
        snprintf(cmd, sizeof cmd, "PUMP %s", val);
        menu_print_command_result(m, g, d, cmd);
        return 0;
    }
    if (d->type == DEV_FERT) {
        menu_print_command_result(m, g, d, "FERTILIZE");
        return 0;
    }
    if (d->type == DEV_LIGHT) {
        fprintf(m->out, "Điều khiển đèn trực tiếp (1/ON = Bật, 2/OFF = Tắt, 0 = Hủy): ");
        if (menu_read_line(m, val, sizeof val) != 0) return -1;
        if (strcmp(val, "0") == 0) return 0;
        if (strcmp(val, "1") == 0 || strcmp(val, "ON") == 0 || strcmp(val, "on") == 0) {
            menu_print_command_result(m, g, d, "LIGHT ON");
        } else if (strcmp(val, "2") == 0 || strcmp(val, "OFF") == 0 || strcmp(val, "off") == 0) {
            menu_print_command_result(m, g, d, "LIGHT OFF");
        } else {
            fprintf(m->out, "Lỗi: vui lòng chọn 1 (ON) hoặc 2 (OFF).\n");
        }
        return 0;
    }
    fprintf(m->out, "Thiết bị cảm biến (SENSOR) không có lệnh điều khiển trực tiếp.\n");
    return 0;
}

int menu_show_device_log(menu_t *m, garden_t *g, garden_device_t *d) {
    char n_str[32], cmd[64];
    int n = 20;

    fprintf(m->out, "Số dòng log muốn xem (để trống = 20): ");
    if (menu_read_line(m, n_str, sizeof n_str) != 0) return -1;
    if (n_str[0] == '\0') {
        menu_print_command_result(m, g, d, "LOG");
    } else if (util_parse_int(n_str, 1, 10000, &n) == 0) {
        snprintf(cmd, sizeof cmd, "LOG %d", n);
        menu_print_command_result(m, g, d, cmd);
    } else {
        fprintf(m->out, "Lỗi: số dòng log phải là số nguyên dương.\n");
    }
    return 0;
}
