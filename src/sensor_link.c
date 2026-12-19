#include "device_types.h"
#include "network.h"
#include "protocol.h"
#include "support.h"
#include <arpa/inet.h>
#include <errno.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>

int64_t sensor_link_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

int sensor_link_configure(sensor_link_t *link, const char *host, const char *port, const char *password) {
    struct in_addr addr; store_t check; int number;
    if (!link || !host || inet_pton(AF_INET, host, &addr) != 1 || addr.s_addr == 0 ||
        util_parse_int(port, 1, 65535, &number) != 0) return -1;
    store_init(&check);
    if (store_set_password(&check, password) != 0) return -1;
    strcpy(link->host, host);
    link->port = number;
    strcpy(link->password, password);
    link->token[0] = 0;
    return 0;
}

static int exchange(int fd, const char *line, proto_reply_t *reply, int64_t deadline) {
    size_t sent = 0, used = 0, len = strlen(line);
    char buf[PROTO_MAX_LINE + 1];
    while (sent < len) {
        int64_t left = deadline - sensor_link_now_ms();
        struct pollfd pfd = {fd, POLLOUT, 0};
        if (left <= 0) return 999;
        int rc = poll(&pfd, 1, (int)left);
        if (rc < 0 && errno == EINTR) continue;
        if (rc <= 0) return 999;
        ssize_t n = send(fd, line + sent, len - sent, MSG_NOSIGNAL);
        if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
        if (n <= 0) return 999;
        sent += (size_t)n;
    }
    while (used < sizeof buf - 1) {
        int64_t left = deadline - sensor_link_now_ms();
        if (left <= 0) return 999;
        int n = net_recv_timeout(fd, buf + used, 1, (int)left);
        if (n <= 0 || buf[used] == 0) return 999;
        if (buf[used++] == '\n') {
            buf[used] = 0;
            if (proto_parse_reply(buf, reply) != 0 || reply->is_multi) return 999;
            return reply->code;
        }
    }
    return 999;
}

static int authenticate(sensor_link_t *link, int fd, int64_t deadline) {
    char line[128], token[17], id[17], type[16], version[17], extra[2];
    proto_reply_t reply;
    snprintf(line, sizeof line, "CONNECT %s %s\n", link->app_id, link->password);
    int code = exchange(fd, line, &reply, deadline);
    if (code != 100) return code;
    if (sscanf(reply.detail, "%16s %16s %15s %16s %1s", token, id, type, version, extra) != 4 ||
        !util_valid_hex(token, 16) || !util_valid_id(id, 16) || strcmp(type, "SENSOR") != 0) return 999;
    strcpy(link->token, token);
    return 100;
}

static int request(sensor_link_t *link, const char *command, proto_reply_t *reply, int64_t deadline) {
    if (!link || !link->port || !util_valid_hex(link->app_id, 16)) return 999;
    int64_t left = deadline - sensor_link_now_ms();
    if (left <= 0) return 999;
    int fd = net_tcp_connect(link->host, link->port, (int)left);
    if (fd < 0) return 999;
    if (net_set_nonblock(fd, 1) != 0) { net_close(fd); return 999; }
    int code = link->token[0] ? 100 : authenticate(link, fd, deadline);
    char line[256];
    if (code == 100) {
        snprintf(line, sizeof line, "%s %s\n", link->token, command);
        code = exchange(fd, line, reply, deadline);
        if (code == 201) {
            link->token[0] = 0;
            code = authenticate(link, fd, deadline);
            if (code == 100) {
                snprintf(line, sizeof line, "%s %s\n", link->token, command);
                code = exchange(fd, line, reply, deadline);
            }
        }
    }
    net_close(fd);
    return code;
}

int sensor_link_read_before(sensor_link_t *link, double *moisture, int64_t deadline) {
    proto_reply_t reply;
    if (!moisture) return 999;
    int code = request(link, "DATA", &reply, deadline);
    if (code != 100) return code;
    /* Các trường tách bằng dấu cách; chỉ nhận đúng một moisture hữu hạn [0,100]. */
    char *save = NULL; int found = 0; double value;
    for (char *field = strtok_r(reply.detail, " ", &save); field; field = strtok_r(NULL, " ", &save)) {
        if (strncmp(field, "moisture=", 9) == 0) {
            if (found || util_parse_double(field + 9, 0, 100, &value) != 0) return 999;
            found = 1;
        }
    }
    if (!found) return 999;
    *moisture = value;
    return 100;
}

int sensor_link_water_before(sensor_link_t *link, double liters, int64_t deadline) {
    char command[64]; proto_reply_t reply;
    if (!(liters > 0 && liters <= 1000000)) return 202;
    snprintf(command, sizeof command, "FEED WATER %.17g", liters);
    return request(link, command, &reply, deadline);
}

int sensor_link_read(sensor_link_t *link, double *moisture) {
    return sensor_link_read_before(link, moisture, sensor_link_now_ms() + 1000);
}

int sensor_link_water(sensor_link_t *link, double liters) {
    return sensor_link_water_before(link, liters, sensor_link_now_ms() + 1000);
}

int sensor_link_nutrients_before(sensor_link_t *link, double *n, double *p, double *k, int64_t deadline) {
    proto_reply_t reply;
    double values[3] = {0}; int found[3] = {0};
    if (!n || !p || !k) return 999;
    int code = request(link, "DATA", &reply, deadline);
    if (code != 100) return code;
    char *save = NULL;
    for (char *field = strtok_r(reply.detail, " ", &save); field; field = strtok_r(NULL, " ", &save)) {
        const char *names[] = {"N=", "P=", "K="};
        for (int i = 0; i < 3; i++) {
            if (strncmp(field, names[i], 2) == 0) {
                if (found[i] || util_parse_double(field + 2, 0, 100, &values[i]) != 0) return 999;
                found[i] = 1;
            }
        }
    }
    if (!found[0] || !found[1] || !found[2]) return 999;
    *n = values[0]; *p = values[1]; *k = values[2];
    return 100;
}

int sensor_link_feed_npk_before(sensor_link_t *link, double n, double p, double k, int64_t deadline) {
    char command[128]; proto_reply_t reply;
    if (!isfinite(n) || !isfinite(p) || !isfinite(k) || n < 0 || p < 0 || k < 0 ||
        n > 1e12 || p > 1e12 || k > 1e12) return 202;
    snprintf(command, sizeof command, "FEED NPK %.17g %.17g %.17g", n, p, k);
    return request(link, command, &reply, deadline);
}
