#include "device_light.h"
#include <stdio.h>
#include <string.h>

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
