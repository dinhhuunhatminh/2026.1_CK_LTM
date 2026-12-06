#include "dev_light.h"
#include "util.h"
#include <string.h>

void light_init(light_t *l) {
    if (!l) return;
    memset(l, 0, sizeof *l);
    l->watt = 100; l->count = 1;
    l->start[0] = 360; l->end[0] = 600;
    l->override_until_sec = -1;
}

int light_set(light_t *l, const char *key, const char *value) {
    if (!l || !key || !value) return -1;
    if (strcmp(key, "WATT") == 0)
        return util_parse_double(value, 0, 400, &l->watt);
    if (strcmp(key, "SCHEDULE") != 0) return -1;
    light_t next = *l;
    size_t len = strlen(value);
    next.count = 0;
    if (strcmp(value, "NONE") != 0) {
        if (!len || len >= LIGHT_SCHEDULE_TEXT || (len + 1) % 12 != 0) return -1;
        for (size_t pos = 0; pos < len; pos += 12) {
            char start[6], end[6]; int a, b;
            memcpy(start, value + pos, 5); start[5] = 0;
            memcpy(end, value + pos + 6, 5); end[5] = 0;
            if (value[pos + 5] != '-' || (pos + 11 < len && value[pos + 11] != ',') ||
                util_parse_hhmm(start, &a) != 0 || util_parse_hhmm(end, &b) != 0 || a == b ||
                next.count == LIGHT_MAX_WINDOWS) return -1;
            for (int i = 0; i < next.count; i++)
                if (next.start[i] == a && next.end[i] == b) return -1;
            next.start[next.count] = a; next.end[next.count++] = b;
        }
    }
    next.override_active = 0; next.override_until_sec = -1;
    *l = next;
    return 0;
}

int light_scheduled_on(const light_t *l, int64_t now_sec) {
    if (!l || now_sec < 0) return 0;
    int minute = (int)(now_sec % 86400 / 60);
    for (int i = 0; i < l->count; i++) {
        int a = l->start[i], b = l->end[i];
        if (a < b ? minute >= a && minute < b : minute >= a || minute < b) return 1;
    }
    return 0;
}

int64_t light_next_boundary(const light_t *l, int64_t now_sec) {
    if (!l || now_sec < 0 || !l->count) return -1;
    int64_t best = 86400, day_sec = now_sec % 86400;
    for (int i = 0; i < l->count; i++) {
        int marks[] = {l->start[i], l->end[i]};
        for (int j = 0; j < 2; j++) {
            int64_t delta = marks[j] * 60 - day_sec;
            if (delta <= 0) delta += 86400;
            if (delta < best) best = delta;
        }
    }
    return best > INT64_MAX - now_sec ? -1 : now_sec + best;
}

int light_tick(light_t *l, int64_t now_sec) {
    if (!l || now_sec < 0 || (l->has_time && now_sec < l->last_sec)) return -1;
    int before = l->on;
    if (l->override_active && l->override_until_sec >= 0 && now_sec >= l->override_until_sec)
        l->override_active = 0;
    l->on = l->override_active ? l->override_on : light_scheduled_on(l, now_sec);
    l->last_sec = now_sec; l->has_time = 1;
    return before != l->on;
}

int light_manual(light_t *l, int64_t now_sec, int on) {
    if (!l || (on != 0 && on != 1) || now_sec < 0 ||
        (l->has_time && now_sec < l->last_sec)) return -1;
    l->override_active = 1; l->override_on = on;
    l->override_until_sec = light_next_boundary(l, now_sec);
    l->on = on; l->has_time = 1; l->last_sec = now_sec;
    return 0;
}
