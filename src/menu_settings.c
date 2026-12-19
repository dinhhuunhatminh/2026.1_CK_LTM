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
    char choice[32];

    if (d->type == DEV_SENSOR) {
        fprintf(m->out,
                "\n--- Thiết lập cảm biến %s ---\n"
                "1. Chu kỳ ghi dữ liệu T phút (SET INTERVAL)\n"
                "0. Quay lại\nChọn: ",
                d->device_id);
        if (menu_read_line(m, choice, sizeof choice) != 0) return -1;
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
        if (menu_read_line(m, choice, sizeof choice) != 0) return -1;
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
        if (menu_read_line(m, choice, sizeof choice) != 0) return -1;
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
        if (menu_read_line(m, choice, sizeof choice) != 0) return -1;
        if (strcmp(choice, "1") == 0) return prompt_and_set_single(m, g, d, "WATT", "Nhập công suất WATT (W)");
        if (strcmp(choice, "2") == 0) return prompt_and_set_single(m, g, d, "SCHEDULE", "Nhập SCHEDULE (vd 06:00-10:00 hoặc NONE)");
        return 0;
    }
    return 0;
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
        fprintf(m->out, "Điều khiển đèn trực tiếp (1/ON = Bật, 2/OFF = Tắt): ");
        if (menu_read_line(m, val, sizeof val) != 0) return -1;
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
