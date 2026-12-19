#include "device_handlers.h"
#include <stdio.h>
#include "support.h"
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

/* Ghép với vòng lặp thiết bị: nạp cấu hình, chạy tự động và xử lý lệnh. */
int device_light_init(device_t *d, int64_t real_now_ms) {
    static const char *keys[] = {"WATT", "SCHEDULE"};
    static const char *defaults[] = {"100", "06:00-10:00"};
    light_init(&d->light);
    for (int i = 0; i < 2; i++) {
        if (!store_get(&d->store, keys[i]) && store_set(&d->store, keys[i], defaults[i]) != 0) return -1;
        if (light_set(&d->light, keys[i], store_get(&d->store, keys[i])) != 0) return -1;
    }
    return light_tick(&d->light, simclock_now_sec(&d->clock, real_now_ms)) < 0 ? -1 : 0;
}

int device_light_tick(device_t *d, int64_t real_now_ms) {
    int64_t now = simclock_now_sec(&d->clock, real_now_ms);
    int changed = light_tick(&d->light, now);
    if (changed > 0)
        log_write(&d->log, now, LOG_SRC_AUTO, "light=%s watt=%.3f", d->light.on ? "ON" : "OFF", d->light.watt);
    return changed > 0;
}

void device_light_power(device_t *d, int on, int64_t now_sec) {
    int before = d->light.on;
    d->light.override_active = 0; d->light.override_until_sec = -1;
    d->light.has_time = 0; d->light.on = 0;
    if (on) light_tick(&d->light, now_sec);
    if (before != d->light.on)
        log_write(&d->log, now_sec, LOG_SRC_CMD, "power light=%s", d->light.on ? "ON" : "OFF");
}

int device_light_command(device_t *d, const proto_cmd_t *cmd, const char *tag,
                         int64_t real_now_ms, char *out, size_t size) {
    int64_t now = simclock_now_sec(&d->clock, real_now_ms);
    if (cmd->type == CMD_SET) {
        light_t next = d->light;
        store_t saved = d->store;
        if (light_set(&next, cmd->argv[0], cmd->argv[1]) != 0 || light_tick(&next, now) < 0)
            return proto_format_reply(out, size, 202, "invalid light parameter or time");
        if (store_set(&d->store, cmd->argv[0], cmd->argv[1]) != 0 ||
            (d->state_dir[0] && store_save(&d->store, d->state_dir, d->id) != 0)) {
            d->store = saved;
            return proto_format_reply(out, size, 999, "cannot save state");
        }
        int changed = d->light.on != next.on;
        d->light = next;
        log_write(&d->log, now, LOG_SRC_CMD, "app=%s SET %s %s", tag, cmd->argv[0], cmd->argv[1]);
        if (changed) log_write(&d->log, now, LOG_SRC_CMD, "light=%s", next.on ? "ON" : "OFF");
        return proto_format_reply(out, size, 100, NULL);
    }
    if (cmd->type == CMD_LIGHT) {
        if (light_manual(&d->light, now, strcmp(cmd->argv[0], "ON") == 0) != 0)
            return proto_format_reply(out, size, 999, "clock moved backwards");
        log_write(&d->log, now, LOG_SRC_CMD, "app=%s LIGHT %s until=%lld", tag, cmd->argv[0],
                  (long long)d->light.override_until_sec);
        return proto_format_reply(out, size, 100, NULL);
    }
    return proto_format_reply(out, size, 203, NULL);
}
