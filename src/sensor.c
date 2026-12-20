#include "device_handlers.h"
#include "support.h"
#include "sqlite_store.h"
#include <float.h>
#include <stdio.h>
#include <math.h>
#include <string.h>

static double clamp(double v) {
    return v < 0.0 ? 0.0 : (v > 100.0 ? 100.0 : v);
}

static void advance_soil(sensor_t *s, int64_t now_sec) {
    double hours = (double)(now_sec - s->updated_sec) / 3600.0;
    s->moisture = clamp(s->moisture - hours * 0.5);
    s->n = clamp(s->n - hours * 0.2);
    s->p = clamp(s->p - hours * 0.2);
    s->k = clamp(s->k - hours * 0.2);
    s->updated_sec = now_sec;
}

static void record_sample(sensor_t *s, int64_t ts) {
    sensor_sample_t *sample = &s->history[s->next];
    sample->ts = ts;
    sample->moisture = s->moisture;
    sample->n = s->n;
    sample->p = s->p;
    sample->k = s->k;
    s->next = (s->next + 1) % SENSOR_HISTORY_CAP;
    if (s->count < SENSOR_HISTORY_CAP) {
        s->count++;
    }
}

int sensor_init(sensor_t *s, int64_t now_sec) {
    if (!s || now_sec < 0) {
        return -1;
    }
    memset(s, 0, sizeof *s);
    s->interval_min = SENSOR_DEFAULT_INTERVAL;
    s->moisture = 60.0;
    s->n = s->p = s->k = 50.0;
    s->updated_sec = s->measured_sec = now_sec;
    record_sample(s, now_sec);
    return 0;
}

int sensor_tick(sensor_t *s, int64_t now_sec) {
    int64_t interval, due;
    int recorded = 0;
    if (!s || now_sec < s->updated_sec || s->interval_min < 1 ||
        s->interval_min > SENSOR_MAX_INTERVAL) {
        return -1;
    }
    interval = (int64_t)s->interval_min * 60;
    due = (now_sec - s->measured_sec) / interval;
    if (due > SENSOR_HISTORY_CAP) {
        /* Các mốc bị bỏ chắc chắn sẽ bị ghi đè, không cần dựng từng mẫu. */
        s->measured_sec += (due - SENSOR_HISTORY_CAP) * interval;
        due = SENSOR_HISTORY_CAP;
    }
    for (int64_t i = 0; i < due; i++) {
        s->measured_sec += interval;
        advance_soil(s, s->measured_sec);
        record_sample(s, s->measured_sec);
        recorded++;
    }
    advance_soil(s, now_sec);
    return recorded;
}

int sensor_set_interval(sensor_t *s, int interval_min, int64_t now_sec) {
    if (interval_min < 1 || interval_min > SENSOR_MAX_INTERVAL ||
        sensor_tick(s, now_sec) < 0) {
        return -1;
    }
    s->interval_min = interval_min;
    s->measured_sec = now_sec;
    return 0;
}

int sensor_feed_water(sensor_t *s, double liters, int64_t now_sec) {
    if (!isfinite(liters) || liters < 0.0 || sensor_tick(s, now_sec) < 0) {
        return -1;
    }
    /* Chặn trước phép nhân để lượng hữu hạn rất lớn cũng không tràn. */
    s->moisture = liters >= 12.5 ? 100.0 : clamp(s->moisture + liters * 8.0);
    return 0;
}

int sensor_feed_npk(sensor_t *s, double n, double p, double k, int64_t now_sec) {
    if (!isfinite(n) || !isfinite(p) || !isfinite(k) || n < 0.0 || p < 0.0 ||
        k < 0.0 || sensor_tick(s, now_sec) < 0) {
        return -1;
    }
    s->n = n >= 100.0 ? 100.0 : clamp(s->n + n);
    s->p = p >= 100.0 ? 100.0 : clamp(s->p + p);
    s->k = k >= 100.0 ? 100.0 : clamp(s->k + k);
    return 0;
}

int sensor_latest(const sensor_t *s, sensor_sample_t *out) {
    if (!s || !out || s->count == 0) {
        return -1;
    }
    *out = s->history[(s->next + SENSOR_HISTORY_CAP - 1) % SENSOR_HISTORY_CAP];
    return 0;
}

size_t sensor_history(const sensor_t *s, sensor_sample_t *out, size_t cap) {
    size_t count, start;
    if (!s || !out || cap == 0) {
        return 0;
    }
    count = cap < s->count ? cap : s->count;
    start = (s->next + SENSOR_HISTORY_CAP - count) % SENSOR_HISTORY_CAP;
    for (size_t i = 0; i < count; i++) {
        out[i] = s->history[(start + i) % SENSOR_HISTORY_CAP];
    }
    return count;
}

/* Ghép với vòng lặp thiết bị và các lệnh đo, lịch sử, cấp nước/phân. */
int device_sensor_tick(device_t *d, int64_t real_now_ms) {
    int recorded;
    int64_t now;
    now = simclock_now_sec(&d->clock, real_now_ms);
    if (now < d->sensor.updated_sec) return 0; /* không chạy lùi nếu đồng hồ thật bị chỉnh */
    recorded = sensor_tick(&d->sensor, now);
    if (recorded > 0) {
        const char *db = sqlite_path(d->state_dir);
        if (db) {
            d->pending_samples += (size_t)recorded;
            if (d->pending_samples > d->sensor.count) d->pending_samples = d->sensor.count;
            if (sqlite_samples_save(db, d->id, &d->sensor, d->pending_samples) == 0) {
                d->pending_samples = 0;
            } else {
                log_write(&d->log, now, LOG_SRC_WARN, "cannot save sensor samples to SQLite");
            }
        }
        size_t start = (d->sensor.next + SENSOR_HISTORY_CAP - (size_t)recorded) % SENSOR_HISTORY_CAP;
        for (int i = 0; i < recorded; i++) {
            const sensor_sample_t *s = &d->sensor.history[(start + (size_t)i) % SENSOR_HISTORY_CAP];
            log_write(&d->log, s->ts, LOG_SRC_AUTO,
                      "sample moisture=%.3f N=%.3f P=%.3f K=%.3f", s->moisture, s->n, s->p, s->k);
        }
    }
    return recorded;
}

int device_sensor_command(device_t *d, const proto_cmd_t *cmd, const char *tag,
                          int64_t now, char *out, size_t sz) {
    if (cmd->type == CMD_SET) {
        int interval;
        store_t saved = d->store;
        if (util_parse_int(cmd->argv[1], 1, SENSOR_MAX_INTERVAL, &interval) != 0)
            return proto_format_reply(out, sz, PROTO_BAD_ARG, "INTERVAL must be 1-1440 minutes");
        if (store_set(&d->store, "INTERVAL", cmd->argv[1]) != 0 ||
            (d->state_dir[0] && store_save(&d->store, d->state_dir, d->id) != 0)) {
            d->store = saved;
            return proto_format_reply(out, sz, PROTO_UNKNOWN_ERR, "cannot save state");
        }
        sensor_set_interval(&d->sensor, interval, now);
        log_write(&d->log, now, LOG_SRC_CMD, "app=%s SET INTERVAL %d", tag, interval);
        return proto_format_reply(out, sz, PROTO_OK, NULL);
    }
    if (cmd->type == CMD_FEED) {
        double a, b, c;
        if (util_parse_double(cmd->argv[1], 0, DBL_MAX, &a) != 0)
            return proto_format_reply(out, sz, PROTO_BAD_ARG, NULL);
        if (strcmp(cmd->argv[0], "WATER") == 0) {
            sensor_feed_water(&d->sensor, a, now);
            log_write(&d->log, now, LOG_SRC_CMD, "app=%s FEED WATER %g", tag, a);
        } else {
            if (util_parse_double(cmd->argv[2], 0, DBL_MAX, &b) != 0 ||
                util_parse_double(cmd->argv[3], 0, DBL_MAX, &c) != 0)
                return proto_format_reply(out, sz, PROTO_BAD_ARG, NULL);
            sensor_feed_npk(&d->sensor, a, b, c, now);
            log_write(&d->log, now, LOG_SRC_CMD, "app=%s FEED NPK %g %g %g", tag, a, b, c);
        }
        return proto_format_reply(out, sz, PROTO_OK, NULL);
    }
    if (cmd->type == CMD_DATA) {
        sensor_sample_t s;
        if (sensor_latest(&d->sensor, &s) != 0)
            return proto_format_reply(out, sz, PROTO_UNKNOWN_ERR, "no sensor sample");
        return proto_format_replyf(out, sz, PROTO_OK,
            "ts=%lld moisture=%.3f N=%.3f P=%.3f K=%.3f",
            (long long)s.ts, s.moisture, s.n, s.p, s.k);
    }
    if (cmd->type == CMD_HISTORY) {
        sensor_sample_t samples[DEVICE_HISTORY_MAX_LINES];
        int want = 20, len, n;
        if (cmd->argc && util_parse_int(cmd->argv[0], 1, DEVICE_HISTORY_MAX_LINES, &want) != 0)
            want = DEVICE_HISTORY_MAX_LINES;
        int count = (int)sensor_history(&d->sensor, samples, (size_t)want);
        len = proto_format_multi_header(out, sz, "HISTORY", count);
        for (int i = 0; len >= 0 && i < count; i++) {
            sensor_sample_t *s = &samples[i];
            n = snprintf(out + len, sz - (size_t)len,
                "ts=%lld moisture=%.3f N=%.3f P=%.3f K=%.3f\n",
                (long long)s->ts, s->moisture, s->n, s->p, s->k);
            len = n < 0 || (size_t)n >= sz - (size_t)len ? -1 : len + n;
        }
        return len;
    }
    return proto_format_reply(out, sz, PROTO_UNSUPPORTED, NULL);
}
