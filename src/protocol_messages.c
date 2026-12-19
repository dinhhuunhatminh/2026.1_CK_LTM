#include "protocol_internal.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int proto_format_reply(char *buf, size_t sz, int code, const char *detail) {
    const char *text;
    int n;

    if (buf == NULL || sz == 0) {
        return -1;
    }
    text = proto_code_text(code);
    if (detail == NULL || detail[0] == '\0') {
        n = snprintf(buf, sz, "%d %s\n", code, text);
    } else {
        n = snprintf(buf, sz, "%d %s %s\n", code, text, detail);
    }
    if (n < 0 || (size_t)n >= sz) {
        return -1;
    }
    return n;
}

int proto_format_replyf(char *buf, size_t sz, int code, const char *fmt, ...) {
    char detail[PROTO_MAX_LINE + 1];
    va_list ap;
    int n;

    if (fmt == NULL || fmt[0] == '\0') {
        return proto_format_reply(buf, sz, code, NULL);
    }
    va_start(ap, fmt);
    n = vsnprintf(detail, sizeof detail, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= sizeof detail) {
        return -1;
    }
    return proto_format_reply(buf, sz, code, detail);
}

int proto_format_multi_header(char *buf, size_t sz, const char *tag, int count) {
    int n;

    if (buf == NULL || sz == 0 || tag == NULL || tag[0] == '\0' || count < 0) {
        return -1;
    }
    n = snprintf(buf, sz, "%d %s %d\n", PROTO_MULTI, tag, count);
    if (n < 0 || (size_t)n >= sz) {
        return -1;
    }
    return n;
}

int proto_parse_reply(const char *line, proto_reply_t *out) {
    char clean[PROTO_MAX_LINE + 1];
    size_t len;
    const char *p;
    char *end = NULL;
    long code;

    if (line == NULL || out == NULL) {
        return -1;
    }
    memset(out, 0, sizeof *out);

    len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
        len--;
    }
    if (len == 0 || len > PROTO_MAX_LINE) {
        return -1;
    }
    memcpy(clean, line, len);
    clean[len] = '\0';

    if (!isdigit((unsigned char)clean[0])) {
        return -1;
    }
    code = strtol(clean, &end, 10);
    if (code < 100 || code > 999 || *end != ' ') {
        return -1;
    }
    out->code = (int)code;
    p = end + 1;
    while (*p == ' ') {
        p++;
    }
    if (*p == '\0') {
        return -1;
    }

    if (out->code == PROTO_MULTI) {
        char toks[PROTO_RAW_TOKENS][PROTO_MAX_ARG];
        int ntoks = proto_split_tokens(p, toks);
        int cnt = 0;

        if (ntoks != 2) {
            return -1;
        }
        if (strcmp(toks[1], "0") != 0 && proto_parse_positive_int(toks[1], 100000, &cnt) != 0) {
            return -1;
        }
        if (strlen(toks[0]) >= PROTO_MAX_TOKEN) {
            return -1;
        }
        out->is_multi = 1;
        strcpy(out->multi_tag, toks[0]);
        out->multi_count = cnt;
        return 0;
    }

    /* Các mã phản hồi 1 dòng: bỏ phần TEXT chuẩn của mã nếu khớp, giữ phần detail. */
    {
        const char *std_text = proto_code_text(out->code);
        size_t std_len = strlen(std_text);

        if (strncmp(p, std_text, std_len) == 0 &&
            (p[std_len] == '\0' || p[std_len] == ' ')) {
            p += std_len;
            while (*p == ' ') {
                p++;
            }
        }
        strcpy(out->detail, p);
    }
    return 0;
}

int proto_format_scan(char *buf, size_t sz, const char *app_id) {
    int n;

    if (buf == NULL || sz == 0 || app_id == NULL || app_id[0] == '\0') {
        return -1;
    }
    n = snprintf(buf, sz, "SCAN %s\n", app_id);
    if (n < 0 || (size_t)n >= sz) {
        return -1;
    }
    return n;
}

int proto_parse_scan(const char *line, char *app_id, size_t app_id_sz) {
    char toks[PROTO_RAW_TOKENS][PROTO_MAX_ARG];
    int ntoks;

    if (line == NULL || app_id == NULL || app_id_sz == 0) {
        return -1;
    }
    ntoks = proto_split_tokens(line, toks);
    if (ntoks != 2 || strcmp(toks[0], "SCAN") != 0) {
        return -1;
    }
    if (strlen(toks[1]) >= app_id_sz) {
        return -1;
    }
    strcpy(app_id, toks[1]);
    return 0;
}

int proto_format_device(char *buf, size_t sz, const char *device_id,
                        dev_type_t type, int tcp_port) {
    const char *tstr;
    int n;

    if (buf == NULL || sz == 0 || device_id == NULL || device_id[0] == '\0' ||
        tcp_port <= 0 || tcp_port > 65535) {
        return -1;
    }
    tstr = proto_dev_type_str(type);
    if (strcmp(tstr, "UNKNOWN") == 0) {
        return -1;
    }
    n = snprintf(buf, sz, "DEVICE %s %s %d\n", device_id, tstr, tcp_port);
    if (n < 0 || (size_t)n >= sz) {
        return -1;
    }
    return n;
}

int proto_parse_device(const char *line, char *device_id, size_t id_sz,
                       dev_type_t *type, int *tcp_port) {
    char toks[PROTO_RAW_TOKENS][PROTO_MAX_ARG];
    int ntoks;
    dev_type_t dt;
    int port = 0;

    if (line == NULL || device_id == NULL || id_sz == 0 ||
        type == NULL || tcp_port == NULL) {
        return -1;
    }
    ntoks = proto_split_tokens(line, toks);
    if (ntoks != 4 || strcmp(toks[0], "DEVICE") != 0) {
        return -1;
    }
    if (strlen(toks[1]) >= id_sz) {
        return -1;
    }
    dt = proto_dev_type_from_str(toks[2]);
    if (dt == DEV_NONE) {
        return -1;
    }
    if (proto_parse_positive_int(toks[3], 65535, &port) != 0) {
        return -1;
    }
    strcpy(device_id, toks[1]);
    *type = dt;
    *tcp_port = port;
    return 0;
}
