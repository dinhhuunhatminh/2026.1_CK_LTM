#include "dev_sensor.h"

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
