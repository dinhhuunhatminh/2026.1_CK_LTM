#include "protocol_internal.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

const char *proto_dev_type_str(dev_type_t type) {
    switch (type) {
    case DEV_SENSOR: return "SENSOR";
    case DEV_PUMP:   return "PUMP";
    case DEV_FERT:   return "FERT";
    case DEV_LIGHT:  return "LIGHT";
    default:         return "UNKNOWN";
    }
}

dev_type_t proto_dev_type_from_str(const char *s) {
    if (s == NULL) {
        return DEV_NONE;
    }
    if (strcmp(s, "SENSOR") == 0) return DEV_SENSOR;
    if (strcmp(s, "PUMP") == 0)   return DEV_PUMP;
    if (strcmp(s, "FERT") == 0)   return DEV_FERT;
    if (strcmp(s, "LIGHT") == 0)  return DEV_LIGHT;
    return DEV_NONE;
}

const char *proto_code_text(int code) {
    switch (code) {
    case PROTO_OK:            return "OK";
    case PROTO_MULTI:         return "MULTI";
    case PROTO_BAD_PASSWORD:  return "BAD PASSWORD";
    case PROTO_BAD_TOKEN:     return "BAD TOKEN";
    case PROTO_BAD_ARG:       return "BAD ARGUMENT";
    case PROTO_UNSUPPORTED:   return "UNSUPPORTED";
    case PROTO_DEVICE_OFF:    return "DEVICE OFF";
    case PROTO_TOO_MANY_APPS: return "TOO MANY APPS";
    case PROTO_LOCKED:        return "LOCKED";
    case PROTO_UNKNOWN_CMD:   return "UNKNOWN COMMAND";
    case PROTO_UNKNOWN_ERR:
    default:                  return "UNKNOWN ERROR";
    }
}

const char *proto_code_vi(int code) {
    switch (code) {
    case PROTO_OK:            return "Thành công";
    case PROTO_MULTI:         return "Thành công (nhiều dòng dữ liệu)";
    case PROTO_BAD_PASSWORD:  return "Sai mật khẩu";
    case PROTO_BAD_TOKEN:     return "Token không hợp lệ hoặc bị thiếu";
    case PROTO_BAD_ARG:       return "Tham số không hợp lệ";
    case PROTO_UNSUPPORTED:   return "Lệnh không hỗ trợ cho loại thiết bị này";
    case PROTO_DEVICE_OFF:    return "Thiết bị đang tắt";
    case PROTO_TOO_MANY_APPS: return "Vượt quá số ứng dụng xác thực tối đa";
    case PROTO_LOCKED:        return "Tạm khóa do nhập sai mật khẩu nhiều lần";
    case PROTO_UNKNOWN_CMD:   return "Lệnh không tồn tại";
    case PROTO_UNKNOWN_ERR:
    default:                  return "Lỗi không xác định";
    }
}

const char *proto_cmd_name(proto_cmd_type_t type) {
    switch (type) {
    case CMD_CONNECT:   return "CONNECT";
    case CMD_INFO:      return "INFO";
    case CMD_STATUS:    return "STATUS";
    case CMD_PARAMS:    return "PARAMS";
    case CMD_POWER:     return "POWER";
    case CMD_PASSWD:    return "PASSWD";
    case CMD_LOG:       return "LOG";
    case CMD_SET:       return "SET";
    case CMD_DATA:      return "DATA";
    case CMD_HISTORY:   return "HISTORY";
    case CMD_FEED:      return "FEED";
    case CMD_PUMP:      return "PUMP";
    case CMD_FERTILIZE: return "FERTILIZE";
    case CMD_LIGHT:     return "LIGHT";
    case CMD_NONE:
    default:            return "NONE";
    }
}

int proto_parse_positive_int(const char *s, int max_val, int *val_out) {
    char *end = NULL;
    long v;

    if (s == NULL || *s == '\0' || !isdigit((unsigned char)*s)) {
        return -1;
    }
    v = strtol(s, &end, 10);
    if (*end != '\0' || v <= 0 || v > max_val) {
        return -1;
    }
    if (val_out != NULL) {
        *val_out = (int)v;
    }
    return 0;
}

/* Kiểm tra tên khóa của lệnh SET (ngoài SENSOR được xử lý riêng). */

int proto_split_tokens(const char *line, char toks[PROTO_RAW_TOKENS][PROTO_MAX_ARG]) {
    size_t len = strlen(line);
    size_t i = 0;
    int count = 0;

    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
        len--;
    }
    if (len > PROTO_MAX_LINE) {
        return -1;
    }

    while (i < len) {
        size_t start;
        size_t tlen;

        while (i < len && (line[i] == ' ' || line[i] == '\t')) {
            i++;
        }
        if (i >= len) {
            break;
        }
        if (count >= PROTO_RAW_TOKENS) {
            return -1;
        }
        start = i;
        while (i < len && line[i] != ' ' && line[i] != '\t') {
            i++;
        }
        tlen = i - start;
        if (tlen >= PROTO_MAX_ARG) {
            return -1;
        }
        memcpy(toks[count], line + start, tlen);
        toks[count][tlen] = '\0';
        count++;
    }
    return count;
}

/* Ghép dòng TCP */

void linebuf_init(linebuf_t *lb) {
    if (lb == NULL) {
        return;
    }
    memset(lb, 0, sizeof *lb);
}

size_t linebuf_pending(const linebuf_t *lb) {
    if (lb == NULL) {
        return 0;
    }
    return lb->len;
}

/* Gọi callback cho dòng vừa kết thúc rồi dọn bộ đệm cho dòng kế tiếp. */
static void finish_line(linebuf_t *lb, linebuf_cb cb, void *ctx) {
    if (lb->too_long) {
        cb("", 0, LINEBUF_TOO_LONG, ctx);
    } else if (lb->bad_byte) {
        cb("", 0, LINEBUF_BAD_BYTE, ctx);
    } else {
        size_t len = lb->len;
        if (len > 0 && lb->data[len - 1] == '\r') {
            len--;
        }
        if (len > LINEBUF_MAX_LINE) {
            cb("", 0, LINEBUF_TOO_LONG, ctx);
        } else {
            lb->data[len] = '\0';
            cb(lb->data, len, LINEBUF_OK, ctx);
        }
    }
    lb->len = 0;
    lb->too_long = 0;
    lb->bad_byte = 0;
}

void linebuf_feed(linebuf_t *lb, const char *data, size_t n, linebuf_cb cb, void *ctx) {
    size_t i;

    if (lb == NULL || data == NULL || cb == NULL) {
        return;
    }
    for (i = 0; i < n; i++) {
        char c = data[i];

        if (c == '\n') {
            finish_line(lb, cb, ctx);
        } else if (lb->too_long) {
            /* đang bỏ phần thừa đến hết dòng */
        } else if (c == '\0') {
            lb->bad_byte = 1;
        } else if (lb->len < LINEBUF_MAX_LINE + 1) {
            /* +1 để chừa chỗ cho '\r' của "\r\n" sau dòng dài đúng MAX_LINE */
            lb->data[lb->len++] = c;
        } else {
            lb->too_long = 1;
            lb->len = 0;
        }
    }
}
