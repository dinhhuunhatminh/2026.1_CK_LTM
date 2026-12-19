#include "support.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Đồng hồ giả lập */

int64_t simclock_real_ms(void) {
    struct timespec ts;

    if (timespec_get(&ts, TIME_UTC) == TIME_UTC) {
        return (int64_t)ts.tv_sec * 1000 + (int64_t)(ts.tv_nsec / 1000000L);
    }
    return (int64_t)time(NULL) * 1000;
}

int simclock_init(simclock_t *clk, int64_t real_now_ms,
                  int64_t sim_start_ms, double timescale) {
    if (clk == NULL || !isfinite(timescale) || timescale <= 0.0 || real_now_ms < 0) {
        return -1;
    }
    clk->start_real_ms = real_now_ms;
    clk->start_sim_ms  = (sim_start_ms > 0) ? sim_start_ms : real_now_ms;
    clk->timescale     = timescale;
    return 0;
}

int64_t simclock_now_ms(const simclock_t *clk, int64_t real_now_ms) {
    int64_t delta_real;

    if (clk == NULL) {
        return 0;
    }
    delta_real = real_now_ms - clk->start_real_ms;
    if (delta_real < 0) {
        delta_real = 0;
    }
    return clk->start_sim_ms + (int64_t)((double)delta_real * clk->timescale);
}

int64_t simclock_now_sec(const simclock_t *clk, int64_t real_now_ms) {
    return simclock_now_ms(clk, real_now_ms) / 1000;
}

int64_t simclock_to_real_ms(const simclock_t *clk, int64_t sim_delta_ms) {
    double scaled;

    if (clk == NULL || clk->timescale <= 0.0 || sim_delta_ms <= 0) {
        return 0;
    }
    scaled = ceil((double)sim_delta_ms / clk->timescale);
    return (int64_t)scaled;
}

int simclock_minute_of_day(int64_t sim_sec) {
    int64_t sec_in_day;

    if (sim_sec < 0) {
        return -1;
    }
    sec_in_day = sim_sec % 86400;
    return (int)(sec_in_day / 60);
}

/*
 * Đổi Unix timestamp (giây, >= 0) sang năm-tháng-ngày giờ:phút:giây UTC
 * theo thuật toán Howard Hinnant (không lệ thuộc gmtime_r/gmtime_s giữa POSIX và Windows).
 */
int simclock_format_time(int64_t sim_sec, char *buf, size_t sz) {
    int64_t days;
    int64_t rem;
    int64_t z;
    int64_t era;
    unsigned doe;
    unsigned yoe;
    int y;
    unsigned doy;
    unsigned mp;
    unsigned d;
    unsigned m;
    int hh;
    int mm;
    int ss;
    int n;

    if (buf == NULL || sz < 20 || sim_sec < 0) {
        return -1;
    }
    days = sim_sec / 86400;
    rem  = sim_sec % 86400;
    hh   = (int)(rem / 3600);
    mm   = (int)((rem % 3600) / 60);
    ss   = (int)(rem % 60);

    z   = days + 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = (unsigned)(z - era * 146097);
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y   = (int)yoe + (int)era * 400;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp  = (5 * doy + 2) / 153;
    d   = doy - (153 * mp + 2) / 5 + 1;
    m   = mp < 10 ? mp + 3 : mp - 9;
    y  += (m <= 2);

    n = snprintf(buf, sz, "%04d-%02u-%02u %02d:%02d:%02d",
                 y, m, d, hh, mm, ss);
    return (n == 19) ? 0 : -1;
}

/* Nhật ký */

const char *log_source_str(log_source_t src) {
    switch (src) {
    case LOG_SRC_AUTH: return "AUTH";
    case LOG_SRC_CMD:  return "CMD";
    case LOG_SRC_AUTO: return "AUTO";
    case LOG_SRC_SYS:  return "SYS";
    case LOG_SRC_WARN: return "WARN";
    default:           return "SYS";
    }
}

int log_init(logger_t *lg, const char *path) {
    size_t len;

    if (lg == NULL || path == NULL || path[0] == '\0') {
        return -1;
    }
    len = strlen(path);
    if (len >= LOG_MAX_PATH) {
        return -1;
    }
    memcpy(lg->path, path, len + 1);
    return 0;
}

int log_write(const logger_t *lg, int64_t sim_sec,
              log_source_t src, const char *fmt, ...) {
    char ts[32];
    char msg[LOG_MAX_LINE];
    va_list ap;
    FILE *fp;
    int n;

    if (lg == NULL || lg->path[0] == '\0' || fmt == NULL) {
        return -1;
    }
    if (simclock_format_time(sim_sec < 0 ? 0 : sim_sec, ts, sizeof ts) != 0) {
        return -1;
    }

    va_start(ap, fmt);
    n = vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    if (n < 0) {
        return -1;
    }

    fp = fopen(lg->path, "ab");
    if (fp == NULL) {
        return -1;
    }
    fprintf(fp, "%s %s %s\n", ts, log_source_str(src), msg);
    fclose(fp);
    return 0;
}

int log_tail(const logger_t *lg, char lines[][LOG_MAX_LINE], int max_lines) {
    FILE *fp;
    char buf[LOG_MAX_LINE];
    int total = 0;
    int count;
    int start;
    int i;

    if (lg == NULL || lg->path[0] == '\0' || lines == NULL || max_lines <= 0) {
        return -1;
    }
    fp = fopen(lg->path, "rb");
    if (fp == NULL) {
        return 0;
    }

    /* Đọc vòng tròn vào mảng lines[0..max_lines-1] */
    while (fgets(buf, sizeof buf, fp) != NULL) {
        size_t len = strlen(buf);
        while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) {
            len--;
        }
        buf[len] = '\0';
        strcpy(lines[total % max_lines], buf);
        total++;
    }
    fclose(fp);

    if (total <= max_lines) {
        return total;
    }

    /* Sắp xếp lại mảng vòng để dòng cũ nhất đứng ở vị trí 0 */
    count = max_lines;
    start = total % max_lines;
    if (start != 0) {
        char (*tmp)[LOG_MAX_LINE] = malloc((size_t)count * LOG_MAX_LINE);
        if (tmp != NULL) {
            for (i = 0; i < count; i++) {
                strcpy(tmp[i], lines[(start + i) % count]);
            }
            for (i = 0; i < count; i++) {
                strcpy(lines[i], tmp[i]);
            }
            free(tmp);
        }
    }
    return count;
}
