#include "device_pump.h"
#include "util.h"
#include <stdio.h>
#include <string.h>

static void next_check(device_t *d, int64_t real_now_ms) {
    int64_t delay = simclock_to_real_ms(&d->clock, 60000);
    if (delay > 1000) delay = 1000;
    if (delay < 1) delay = 1;
    d->pump_next_check_ms = real_now_ms + delay;
}

int device_pump_init(device_t *d, int64_t real_now_ms) {
    static const char *keys[] = {"HMIN", "HMAX", "VOLUME", "SCHEDULE"};
    static const char *defaults[] = {"30", "70", "2", "06:00,17:00"};
    pump_init(&d->pump);
    pump_resume(&d->pump, simclock_now_sec(&d->clock, real_now_ms));
    for (int i = 0; i < 4; i++) {
        if (!store_get(&d->store, keys[i]) && store_set(&d->store, keys[i], defaults[i]) != 0) return -1;
    }
    if (util_parse_double(store_get(&d->store, "HMIN"), 0, 100, &d->pump.hmin) != 0 ||
        util_parse_double(store_get(&d->store, "HMAX"), 0, 100, &d->pump.hmax) != 0 ||
        d->pump.hmin >= d->pump.hmax ||
        pump_set(&d->pump, "VOLUME", store_get(&d->store, "VOLUME")) != 0 ||
        pump_set(&d->pump, "SCHEDULE", store_get(&d->store, "SCHEDULE")) != 0) return -1;

    const char *id = store_get(&d->store, "PUMP_APP_ID");
    char generated[17];
    if (!id) {
        if (util_random_hex(generated, 16) != 0 || store_set(&d->store, "PUMP_APP_ID", generated) != 0) return -1;
        id = store_get(&d->store, "PUMP_APP_ID");
    }
    if (!util_valid_hex(id, 16)) return -1;
    strcpy(d->pump_link.app_id, id);
    const char *sensor = store_get(&d->store, "SENSOR");
    if (sensor) {
        char host[64], port[6], password[33], extra[2];
        if (sscanf(sensor, "%63s %5s %32s %1s", host, port, password, extra) != 3 ||
            pump_link_configure(&d->pump_link, host, port, password) != 0) return -1;
    }
    d->pump_moisture = -1;
    d->pump_sensor_code = 999;
    next_check(d, real_now_ms);
    return 0;
}

int device_pump_tick(device_t *d, int64_t real_now_ms) {
    if (!d->power || !d->pump_link.port || real_now_ms < d->pump_next_check_ms) return 0;
    int64_t now = simclock_now_sec(&d->clock, real_now_ms);
    int64_t started = pump_link_now_ms();
    double moisture;
    int code = pump_link_read_before(&d->pump_link, &moisture, started + 1000);
    next_check(d, real_now_ms + pump_link_now_ms() - started);
    d->pump_sensor_code = code;
    if (code != 100) {
        log_write(&d->log, now, LOG_SRC_WARN, "sensor unreachable or refused code=%d", code);
        return 0;
    }
    d->pump_moisture = moisture;
    pump_t next = d->pump;
    int reason = pump_decide(&next, now, moisture);
    if (!reason) { d->pump = next; return 0; }
    code = pump_link_water_before(&d->pump_link, next.volume, started + 1000);
    next_check(d, real_now_ms + pump_link_now_ms() - started);
    d->pump_sensor_code = code;
    if (code != 100) {
        /* Có thể FEED đã tới đích nhưng mất phản hồi: cooldown cả lần không rõ kết quả. */
        double confirmed = d->pump.total_liters;
        pump_record(&d->pump, now, next.volume);
        d->pump.total_liters = confirmed; /* tổng chỉ tính lần được xác nhận */
        log_write(&d->log, now, LOG_SRC_WARN, "automatic watering unconfirmed code=%d; cooldown applied", code);
        return 0;
    }
    pump_record(&next, now, next.volume);
    d->pump = next;
    log_write(&d->log, now, LOG_SRC_AUTO, "%s watered=%.3f moisture=%.3f",
              reason == PUMP_LOW ? "low moisture" : "schedule", next.volume, moisture);
    return 1;
}

int device_pump_command(device_t *d, const proto_cmd_t *cmd, const char *tag,
                        int64_t real_now_ms, char *out, size_t size) {
    int64_t now = simclock_now_sec(&d->clock, real_now_ms);
    if (cmd->type == CMD_SET) {
        pump_t next = d->pump;
        pump_link_t link = d->pump_link;
        store_t saved = d->store;
        char value[STORE_VAL_MAX + 1];
        if (strcmp(cmd->argv[0], "SENSOR") == 0) {
            if (pump_link_configure(&link, cmd->argv[1], cmd->argv[2], cmd->argv[3]) != 0)
                return proto_format_reply(out, size, 202, "SENSOR requires IPv4, port and password");
            snprintf(value, sizeof value, "%s %d %s", link.host, link.port, link.password);
        } else {
            if (pump_set(&next, cmd->argv[0], cmd->argv[1]) != 0)
                return proto_format_reply(out, size, 202, "invalid pump parameter");
            strcpy(value, cmd->argv[1]);
        }
        if (store_set(&d->store, cmd->argv[0], value) != 0 ||
            (d->state_dir[0] && store_save(&d->store, d->state_dir, d->id) != 0)) {
            d->store = saved;
            return proto_format_reply(out, size, 999, "cannot save state");
        }
        d->pump = next; d->pump_link = link;
        next_check(d, real_now_ms);
        log_write(&d->log, now, LOG_SRC_CMD, "app=%s SET %s%s", tag, cmd->argv[0],
                  strcmp(cmd->argv[0], "SENSOR") == 0 ? " (credentials hidden)" : "");
        return proto_format_reply(out, size, 100, NULL);
    }
    if (cmd->type == CMD_PUMP) {
        double liters;
        if (util_parse_double(cmd->argv[0], 0, PUMP_MAX_VOLUME, &liters) != 0 || liters <= 0)
            return proto_format_reply(out, size, 202, "PUMP volume must be positive");
        int code = pump_link_water(&d->pump_link, liters);
        d->pump_sensor_code = code;
        if (code != 100) {
            if (d->pump_link.port) {
                double confirmed = d->pump.total_liters;
                pump_record(&d->pump, now, liters);
                d->pump.total_liters = confirmed;
            }
            log_write(&d->log, now, LOG_SRC_WARN, "app=%s PUMP unconfirmed code=%d", tag, code);
            return proto_format_replyf(out, size, 999, "sensor unavailable or refused code=%d", code);
        }
        pump_record(&d->pump, now, liters);
        log_write(&d->log, now, LOG_SRC_CMD, "app=%s PUMP watered=%.3f", tag, liters);
        return proto_format_replyf(out, size, 100, "watered=%.3f", liters);
    }
    return proto_format_reply(out, size, 203, NULL);
}
