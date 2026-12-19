#include "device_handlers.h"
#include <stdio.h>
#include "support.h"
#include <math.h>
#include <string.h>

void fert_init(fert_t *f) {
    if (!f) return;
    memset(f, 0, sizeof *f);
    f->nmin = f->pmin = f->kmin = 20;
    f->conc = 5; f->volume = 1;
    f->ratio_n = f->ratio_p = f->ratio_k = 1;
}

static int valid(double v, double max) {
    return isfinite(v) && v >= 0 && v <= max;
}

int fert_make_dose(const fert_t *f, fert_dose_t *out) {
    fert_dose_t dose;
    double sum, mass;
    if (!f || !out || !valid(f->conc, FERT_MAX_CONC) || f->conc == 0 ||
        !valid(f->volume, FERT_MAX_VOLUME) || f->volume == 0 ||
        !valid(f->ratio_n, FERT_MAX_RATIO) || !valid(f->ratio_p, FERT_MAX_RATIO) ||
        !valid(f->ratio_k, FERT_MAX_RATIO)) return -1;
    sum = f->ratio_n + f->ratio_p + f->ratio_k;
    mass = f->conc * f->volume;
    if (sum <= 0 || mass == 0) return -1;
    dose.water = f->volume;
    dose.n = mass * (f->ratio_n / sum);
    dose.p = mass * (f->ratio_p / sum);
    dose.k = mass * (f->ratio_k / sum);
    *out = dose;
    return 0;
}

int fert_set(fert_t *f, const char *key, const char *value) {
    fert_t next;
    fert_dose_t dose;
    double *target;
    if (!f || !key || !value) return -1;
    next = *f;
    if (strcmp(key, "NPK_RATIO") == 0) {
        char text[128], *first, *second;
        size_t len = strlen(value);
        if (len >= sizeof text) return -1;
        memcpy(text, value, len + 1);
        first = strchr(text, ':');
        if (!first) return -1;
        *first++ = '\0';
        second = strchr(first, ':');
        if (!second) return -1;
        *second++ = '\0';
        if (util_parse_double(text, 0, FERT_MAX_RATIO, &next.ratio_n) != 0 ||
            util_parse_double(first, 0, FERT_MAX_RATIO, &next.ratio_p) != 0 ||
            util_parse_double(second, 0, FERT_MAX_RATIO, &next.ratio_k) != 0) return -1;
    } else {
        double max = 100;
        if (strcmp(key, "NMIN") == 0) target = &next.nmin;
        else if (strcmp(key, "PMIN") == 0) target = &next.pmin;
        else if (strcmp(key, "KMIN") == 0) target = &next.kmin;
        else if (strcmp(key, "CONC") == 0) { target = &next.conc; max = FERT_MAX_CONC; }
        else if (strcmp(key, "VOLUME") == 0) { target = &next.volume; max = FERT_MAX_VOLUME; }
        else return -1;
        if (util_parse_double(value, 0, max, target) != 0) return -1;
    }
    if (fert_make_dose(&next, &dose) != 0) return -1;
    *f = next;
    return 0;
}

int fert_decide(const fert_t *f, int64_t now_sec, double n, double p, double k) {
    if (!f || now_sec < 0 || !valid(n, 100) || !valid(p, 100) || !valid(k, 100)) return 0;
    if (f->has_fertilized && (now_sec < f->last_fert_sec ||
        now_sec - f->last_fert_sec < FERT_COOLDOWN_SEC)) return 0;
    return n < f->nmin || p < f->pmin || k < f->kmin;
}

int fert_record(fert_t *f, int64_t now_sec, const fert_dose_t *dose) {
    fert_dose_t total;
    double mass;
    if (!f || !dose || now_sec < 0 ||
        (f->has_fertilized && now_sec < f->last_fert_sec) ||
        !valid(dose->water, FERT_MAX_VOLUME) || dose->water == 0 ||
        !valid(dose->n, FERT_MAX_CONC * FERT_MAX_VOLUME) ||
        !valid(dose->p, FERT_MAX_CONC * FERT_MAX_VOLUME) ||
        !valid(dose->k, FERT_MAX_CONC * FERT_MAX_VOLUME)) return -1;
    mass = dose->n + dose->p + dose->k;
    if (mass <= 0 || mass / dose->water > FERT_MAX_CONC) return -1;
    total.water = f->total.water + dose->water;
    total.n = f->total.n + dose->n;
    total.p = f->total.p + dose->p;
    total.k = f->total.k + dose->k;
    if (!isfinite(total.water) || !isfinite(total.n) || !isfinite(total.p) ||
        !isfinite(total.k)) return -1;
    f->total = total;
    f->has_fertilized = 1;
    f->last_fert_sec = now_sec;
    return 0;
}

/* Ghép với vòng lặp thiết bị: nạp cấu hình, chạy tự động và xử lý lệnh. */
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
            sensor_link_configure(&d->fert_link, host, port, password) != 0) return -1;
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
    int code = sensor_link_feed_npk_before(&d->fert_link, dose.n, dose.p, dose.k, deadline);
    d->fert_npk_code = code;
    if (code == 100) {
        d->fert.total.n += dose.n; d->fert.total.p += dose.p; d->fert.total.k += dose.k;
        code = sensor_link_water_before(&d->fert_link, dose.water, deadline);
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
    int64_t started = sensor_link_now_ms();
    double n, p, k;
    int code = sensor_link_nutrients_before(&d->fert_link, &n, &p, &k, started + 1000);
    d->fert_sensor_code = code;
    int result = 0;
    if (code != 100) {
        log_write(&d->log, now, LOG_SRC_WARN, "sensor unreachable or refused code=%d", code);
    } else {
        d->fert_n = n; d->fert_p = p; d->fert_k = k;
        if (fert_decide(&d->fert, now, n, p, k))
            result = apply(d, now, started + 1000, LOG_SRC_AUTO, "auto") == 100;
    }
    next_check(d, real_now_ms + sensor_link_now_ms() - started);
    return result;
}

int device_fert_command(device_t *d, const proto_cmd_t *cmd, const char *tag,
                        int64_t real_now_ms, char *out, size_t size) {
    int64_t now = simclock_now_sec(&d->clock, real_now_ms);
    if (cmd->type == CMD_SET) {
        fert_t next = d->fert;
        sensor_link_t link = d->fert_link;
        store_t saved = d->store;
        char value[STORE_VAL_MAX + 1];
        if (strcmp(cmd->argv[0], "SENSOR") == 0) {
            if (sensor_link_configure(&link, cmd->argv[1], cmd->argv[2], cmd->argv[3]) != 0)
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
        int64_t started = sensor_link_now_ms();
        int code = apply(d, now, started + 1000, LOG_SRC_CMD, tag);
        next_check(d, real_now_ms + sensor_link_now_ms() - started);
        return proto_format_replyf(out, size, code, "npk_code=%d water_code=%d",
                                    d->fert_npk_code, d->fert_water_code);
    }
    return proto_format_reply(out, size, 203, NULL);
}
