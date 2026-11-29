#include "dev_pump.h"
#include "util.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

void pump_init(pump_t *p) {
    if (!p) return;
    memset(p, 0, sizeof *p);
    p->hmin = 30; p->hmax = 70; p->volume = 2;
    p->schedule_count = 2;
    p->schedule[0] = 360; p->schedule[1] = 1020;
    for (int i = 0; i < PUMP_MAX_SCHEDULE; i++) p->fired_day[i] = -1;
}

void pump_resume(pump_t *p, int64_t now_sec) {
    if (!p || now_sec < 0) return;
    p->has_checked = 1; p->last_check_sec = now_sec;
}

int pump_set(pump_t *p, const char *key, const char *value) {
    double v;
    if (!p || !key || !value) return -1;
    if (strcmp(key, "SCHEDULE") == 0) {
        pump_t next = *p;
        size_t len = strlen(value);
        next.schedule_count = 0;
        if (strcmp(value, "NONE") != 0) {
            if (!len || len >= PUMP_SCHEDULE_TEXT || (len + 1) % 6 != 0) return -1;
            for (size_t pos = 0; pos < len; pos += 6) {
                char time[6]; int minute;
                memcpy(time, value + pos, 5); time[5] = 0;
                if (util_parse_hhmm(time, &minute) != 0 ||
                    (pos + 5 < len && value[pos + 5] != ',') ||
                    next.schedule_count == PUMP_MAX_SCHEDULE) return -1;
                for (int i = 0; i < next.schedule_count; i++)
                    if (next.schedule[i] == minute) return -1;
                next.schedule[next.schedule_count++] = minute;
            }
        }
        /* Giữ dấu mốc đã xét nếu người dùng đổi thứ tự/thêm giờ trong cùng ngày. */
        for (int i = 0; i < next.schedule_count; i++) {
            next.fired_day[i] = -1;
            for (int j = 0; j < p->schedule_count; j++)
                if (next.schedule[i] == p->schedule[j]) next.fired_day[i] = p->fired_day[j];
        }
        *p = next;
        return 0;
    }
    if (strcmp(key, "VOLUME") == 0) {
        if (util_parse_double(value, 0, PUMP_MAX_VOLUME, &v) != 0 || v <= 0) return -1;
        p->volume = v;
    } else if (strcmp(key, "HMIN") == 0) {
        if (util_parse_double(value, 0, 100, &v) != 0 || v >= p->hmax) return -1;
        p->hmin = v;
    } else if (strcmp(key, "HMAX") == 0) {
        if (util_parse_double(value, 0, 100, &v) != 0 || v <= p->hmin) return -1;
        p->hmax = v;
    } else return -1;
    return 0;
}

int pump_format_schedule(const pump_t *p, char *out, unsigned int size) {
    size_t used = 0;
    if (!p || !out || !size) return -1;
    if (!p->schedule_count) {
        int n = snprintf(out, size, "NONE");
        return n >= 0 && (unsigned int)n < size ? 0 : -1;
    }
    for (int i = 0; i < p->schedule_count; i++) {
        int n = snprintf(out + used, size - used, "%s%02d:%02d", i ? "," : "",
                         p->schedule[i] / 60, p->schedule[i] % 60);
        if (n < 0 || (size_t)n >= size - used) return -1;
        used += (size_t)n;
    }
    return 0;
}

int pump_decide(pump_t *p, int64_t now_sec, double moisture) {
    int scheduled = 0;
    if (!p || now_sec < 0 || !isfinite(moisture) || moisture < 0 || moisture > 100) return 0;
    if (p->has_checked && now_sec < p->last_check_sec) return 0;
    for (int i = 0; i < p->schedule_count; i++) {
        int64_t since = now_sec % 86400 - p->schedule[i] * 60;
        int due = since >= 0 && (since < 60 ||
                  (p->has_checked && p->last_check_sec < now_sec - since));
        if (due && p->fired_day[i] != now_sec / 86400) {
            scheduled = 1;
            p->fired_day[i] = now_sec / 86400;
        }
    }
    pump_resume(p, now_sec);
    if (p->has_watered && (now_sec < p->last_water_sec || now_sec - p->last_water_sec < PUMP_COOLDOWN_SEC))
        return PUMP_NONE;
    if (moisture < p->hmin) return PUMP_LOW;
    return scheduled && moisture <= p->hmax ? PUMP_SCHEDULE : PUMP_NONE;
}

int pump_record(pump_t *p, int64_t now_sec, double liters) {
    if (!p || now_sec < 0 || !isfinite(liters) || liters <= 0 || liters > PUMP_MAX_VOLUME ||
        (p->has_watered && now_sec < p->last_water_sec)) return -1;
    p->has_watered = 1;
    p->last_water_sec = now_sec;
    p->total_liters += liters;
    return 0;
}
