#include "device_fert.h"
#include "util.h"
#include <stdio.h>
#include <string.h>

static void next_check(device_t *d, int64_t real_now_ms) {
    int64_t delay = simclock_to_real_ms(&d->clock, 60000);
    if (delay > 1000) delay = 1000;
    if (delay < 1) delay = 1;
    d->fert_next_check_ms = real_now_ms + delay;
}

int device_fert_init(device_t *d, int64_t real_now_ms) {
    static const char *keys[] = {"NMIN", "PMIN", "KMIN", "CONC", "VOLUME", "NPK_RATIO"};
    static const char *defaults[] = {"20", "20", "20", "5", "1", "1:1:1"};
    fert_init(&d->fert);
    for (int i = 0; i < 6; i++) {
        if (!store_get(&d->store, keys[i]) && store_set(&d->store, keys[i], defaults[i]) != 0) return -1;
        if (fert_set(&d->fert, keys[i], store_get(&d->store, keys[i])) != 0) return -1;
    }
    const char *id = store_get(&d->store, "FERT_APP_ID");
    char generated[17];
    if (!id) {
        if (util_random_hex(generated, 16) != 0 || store_set(&d->store, "FERT_APP_ID", generated) != 0) return -1;
        id = store_get(&d->store, "FERT_APP_ID");
    }
    if (!util_valid_hex(id, 16)) return -1;
    strcpy(d->fert_link.app_id, id);
    const char *sensor = store_get(&d->store, "SENSOR");
    if (sensor) {
        char host[64], port[6], password[33], extra[2];
        if (sscanf(sensor, "%63s %5s %32s %1s", host, port, password, extra) != 3 ||
            pump_link_configure(&d->fert_link, host, port, password) != 0) return -1;
    }
    d->fert_n = d->fert_p = d->fert_k = -1;
    d->fert_sensor_code = 999;
    next_check(d, real_now_ms);
    return 0;
}

/* Hai FEED không nguyên tử: chỉ gửi WATER khi NPK đã xác nhận.
 * Bất kỳ lần thử nào có thể đã tới sensor đều áp dụng cooldown, không retry lỗi mạng.
 * Tổng từng chất/nước chỉ cộng khi nhận 100 cho chính lệnh đó. */
static int apply(device_t *d, int64_t now, int64_t deadline, log_source_t src, const char *tag) {
    fert_dose_t dose;
    d->fert_npk_code = d->fert_water_code = 0;
    if (fert_make_dose(&d->fert, &dose) != 0 || !d->fert_link.port) return 999;
    d->fert.has_fertilized = 1;
    d->fert.last_fert_sec = now;
    int code = pump_link_feed_npk_before(&d->fert_link, dose.n, dose.p, dose.k, deadline);
    d->fert_npk_code = code;
    if (code == 100) {
        d->fert.total.n += dose.n; d->fert.total.p += dose.p; d->fert.total.k += dose.k;
        code = pump_link_water_before(&d->fert_link, dose.water, deadline);
        d->fert_water_code = code;
        if (code == 100) d->fert.total.water += dose.water;
    }
    d->fert_sensor_code = code;
    if (d->fert_npk_code == 100 && d->fert_water_code == 100) {
        log_write(&d->log, now, src, "app=%s fertilized N=%.3f P=%.3f K=%.3f water=%.3f",
                  tag, dose.n, dose.p, dose.k, dose.water);
        return 100;
    }
    log_write(&d->log, now, LOG_SRC_WARN,
              "app=%s fertilize incomplete npk_code=%d water_code=%d; cooldown applied; no retry",
              tag, d->fert_npk_code, d->fert_water_code);
    return 999;
}

int device_fert_tick(device_t *d, int64_t real_now_ms) {
    if (!d->power || !d->fert_link.port || real_now_ms < d->fert_next_check_ms) return 0;
    int64_t now = simclock_now_sec(&d->clock, real_now_ms);
    int64_t started = pump_link_now_ms();
    double n, p, k;
    int code = pump_link_nutrients_before(&d->fert_link, &n, &p, &k, started + 1000);
    d->fert_sensor_code = code;
    int result = 0;
    if (code != 100) {
        log_write(&d->log, now, LOG_SRC_WARN, "sensor unreachable or refused code=%d", code);
    } else {
        d->fert_n = n; d->fert_p = p; d->fert_k = k;
        if (fert_decide(&d->fert, now, n, p, k))
            result = apply(d, now, started + 1000, LOG_SRC_AUTO, "auto") == 100;
    }
    next_check(d, real_now_ms + pump_link_now_ms() - started);
    return result;
}

int device_fert_command(device_t *d, const proto_cmd_t *cmd, const char *tag,
                        int64_t real_now_ms, char *out, size_t size) {
    int64_t now = simclock_now_sec(&d->clock, real_now_ms);
    if (cmd->type == CMD_SET) {
        fert_t next = d->fert;
        pump_link_t link = d->fert_link;
        store_t saved = d->store;
        char value[STORE_VAL_MAX + 1];
        if (strcmp(cmd->argv[0], "SENSOR") == 0) {
            if (pump_link_configure(&link, cmd->argv[1], cmd->argv[2], cmd->argv[3]) != 0)
                return proto_format_reply(out, size, 202, "SENSOR requires IPv4, port and password");
            snprintf(value, sizeof value, "%s %d %s", link.host, link.port, link.password);
        } else {
            if (fert_set(&next, cmd->argv[0], cmd->argv[1]) != 0)
                return proto_format_reply(out, size, 202, "invalid fertilizer parameter");
            strcpy(value, cmd->argv[1]);
        }
        if (store_set(&d->store, cmd->argv[0], value) != 0 ||
            (d->state_dir[0] && store_save(&d->store, d->state_dir, d->id) != 0)) {
            d->store = saved;
            return proto_format_reply(out, size, 999, "cannot save state");
        }
        d->fert = next; d->fert_link = link;
        next_check(d, real_now_ms);
        log_write(&d->log, now, LOG_SRC_CMD, "app=%s SET %s%s", tag, cmd->argv[0],
                  strcmp(cmd->argv[0], "SENSOR") == 0 ? " (credentials hidden)" : "");
        return proto_format_reply(out, size, 100, NULL);
    }
    if (cmd->type == CMD_FERTILIZE) {
        /* Không tự bón thêm ngay trước lệnh trực tiếp; caller bỏ tick FERTILIZE. */
        if (d->fert.has_fertilized && now < d->fert.last_fert_sec)
            return proto_format_reply(out, size, 999, "clock moved backwards");
        int64_t started = pump_link_now_ms();
        int code = apply(d, now, started + 1000, LOG_SRC_CMD, tag);
        next_check(d, real_now_ms + pump_link_now_ms() - started);
        return proto_format_replyf(out, size, code, "npk_code=%d water_code=%d",
                                    d->fert_npk_code, d->fert_water_code);
    }
    return proto_format_reply(out, size, 203, NULL);
}
