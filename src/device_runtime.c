#include "device_handlers.h"
#include "support.h"
#include "sqlite_store.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

static void set_err(char *err, size_t sz, const char *fmt, const char *arg) {
    if (err && sz > 0) {
        snprintf(err, sz, fmt, arg ? arg : "");
    }
}

int device_init(device_t *d, const device_config_t *cfg, int64_t real_now_ms,
                char *err, size_t err_sz) {
    char path[DEVICE_PATH_MAX + DEVICE_ID_MAX + 8];
    int loaded = 0;

    if (!d || !cfg) {
        return -1;
    }
    if (cfg->type == DEV_NONE || !util_valid_id(cfg->id, DEVICE_ID_MAX) ||
        cfg->timescale <= 0 || cfg->log_dir[0] == '\0') {
        set_err(err, err_sz, "tham số thiết bị không hợp lệ%s", "");
        return -1;
    }

    memset(d, 0, sizeof *d);
    d->type = cfg->type;
    util_str_copy(d->id, sizeof d->id, cfg->id);
    store_init(&d->store);
    session_init(&d->sess);
    if (simclock_init(&d->clock, real_now_ms, 0, cfg->timescale) != 0 ||
        util_str_copy(d->state_dir, sizeof d->state_dir, cfg->state_dir) != 0) {
        set_err(err, err_sz, "tham số thiết bị không hợp lệ%s", "");
        return -1;
    }

    if (d->state_dir[0]) {
        int rc = store_load(&d->store, d->state_dir, d->id);
        if (rc == STORE_ERR) {
            set_err(err, err_sz, "file trạng thái bị hỏng: %s", d->state_dir);
            return -2;
        }
        loaded = (rc == STORE_OK);
    }
    if (!loaded) {
        if (store_set_password(&d->store, cfg->password) != 0) {
            set_err(err, err_sz,
                    "cần --password hợp lệ (4-32 ký tự, không có dấu cách)%s", "");
            return -2;
        }
    }
    if (d->type == DEV_SENSOR) {
        const char *value = store_get(&d->store, "INTERVAL");
        int interval = SENSOR_DEFAULT_INTERVAL;
        if ((value && util_parse_int(value, 1, SENSOR_MAX_INTERVAL, &interval) != 0) ||
            sensor_init(&d->sensor, simclock_now_sec(&d->clock, real_now_ms)) != 0 ||
            sensor_set_interval(&d->sensor, interval,
                                simclock_now_sec(&d->clock, real_now_ms)) != 0 ||
            (!value && store_set(&d->store, "INTERVAL", "5") != 0)) {
            set_err(err, err_sz, "tham số INTERVAL trong trạng thái cảm biến không hợp lệ%s", "");
            return -2;
        }
        const char *db = sqlite_path(d->state_dir);
        if (db) {
            int restored = sqlite_samples_load(db, d->id, &d->sensor);
            sensor_sample_t latest;
            if (restored < 0 || sensor_latest(&d->sensor, &latest) != 0 ||
                latest.ts < 0 || latest.ts >= INT64_MAX / 1000 ||
                (!restored && sqlite_samples_save(db, d->id, &d->sensor, 1) != 0)) {
                set_err(err, err_sz, "không nạp được lịch sử cảm biến từ SQLite%s", "");
                return -2;
            }
            if (latest.ts > real_now_ms / 1000) d->clock.start_sim_ms = latest.ts * 1000;
            d->sensor.measured_sec = d->sensor.updated_sec = d->clock.start_sim_ms / 1000;
        }
    }
    if (d->type == DEV_PUMP && device_pump_init(d, real_now_ms) != 0) {
        set_err(err, err_sz, "tham số bơm trong file trạng thái không hợp lệ%s", "");
        return -2;
    }
    if (d->type == DEV_FERT && device_fert_init(d, real_now_ms) != 0) {
        set_err(err, err_sz, "tham số bón phân trong file trạng thái không hợp lệ%s", "");
        return -2;
    }
    if (d->type == DEV_LIGHT && device_light_init(d, real_now_ms) != 0) {
        set_err(err, err_sz, "tham số đèn trong file trạng thái không hợp lệ%s", "");
        return -2;
    }
    if (!loaded || d->type == DEV_PUMP || d->type == DEV_FERT || d->type == DEV_LIGHT) {
        if (d->state_dir[0] && store_save(&d->store, d->state_dir, d->id) != 0) {
            set_err(err, err_sz, "không ghi được file trạng thái trong: %s", d->state_dir);
            return -2;
        }
    }

    if (mkdir(cfg->log_dir, 0755) != 0 && errno != EEXIST) {
        set_err(err, err_sz, "không tạo được thư mục log: %s", cfg->log_dir);
        return -2;
    }
    if (snprintf(path, sizeof path, "%s/%s.log", cfg->log_dir, d->id) >= (int)sizeof path ||
        log_init(&d->log, path) != 0) {
        set_err(err, err_sz, "không mở được file log trong: %s", cfg->log_dir);
        return -2;
    }

    d->start_sim_sec = simclock_now_sec(&d->clock, real_now_ms);
    const char *saved_power = sqlite_path(d->state_dir) ? store_get(&d->store, "POWER") : NULL;
    d->power = !saved_power || strcmp(saved_power, "OFF") != 0;
    if (!d->power && d->type == DEV_LIGHT) device_light_power(d, 0, d->start_sim_sec);
    if (log_write(&d->log, d->start_sim_sec, LOG_SRC_SYS, "started type=%s id=%s timescale=%g%s",
                  proto_dev_type_str(d->type), d->id, cfg->timescale,
                  loaded ? " (state loaded)" : "") != 0) {
        set_err(err, err_sz, "không ghi được file log trong: %s", cfg->log_dir);
        return -2; /* log_init không mở file, nên phải thử ghi để phát hiện thư mục không ghi được */
    }
    return 0;
}

void device_log(device_t *d, int64_t real_now_ms, log_source_t src, const char *msg) {
    if (d && msg) {
        log_write(&d->log, simclock_now_sec(&d->clock, real_now_ms), src, "%s", msg);
    }
}

int device_tick(device_t *d, int64_t real_now_ms) {
    if (!d || !d->power) return 0;
    switch (d->type) {
    case DEV_SENSOR: return device_sensor_tick(d, real_now_ms);
    case DEV_PUMP:   return device_pump_tick(d, real_now_ms);
    case DEV_FERT:   return device_fert_tick(d, real_now_ms);
    case DEV_LIGHT:  return device_light_tick(d, real_now_ms);
    default:         return 0;
    }
}

int device_poll_timeout(const device_t *d, int64_t real_now_ms, int requested_ms) {
    int wait = requested_ms < 0 || requested_ms > 1000 ? 1000 : requested_ms;
    if (d && d->type == DEV_LIGHT && d->power) {
        int64_t ms = simclock_now_ms(&d->clock, real_now_ms);
        int64_t boundary = light_next_boundary(&d->light, ms / 1000);
        if (boundary >= 0) {
            int64_t delay = simclock_to_real_ms(&d->clock, (boundary - ms / 1000) * 1000 - ms % 1000);
            if (delay < wait) wait = (int)delay;
        }
    }
    if (d && d->type == DEV_FERT && d->power && d->fert_link.port) {
        int64_t left = d->fert_next_check_ms - real_now_ms;
        if (left < 0) left = 0;
        if (left < wait) wait = (int)left;
    }
    if (d && d->type == DEV_PUMP && d->power && d->pump_link.port) {
        int64_t left = d->pump_next_check_ms - real_now_ms;
        if (left < 0) left = 0;
        if (left < wait) wait = (int)left;
    }
    if (d && d->type == DEV_SENSOR && d->power) {
        int64_t ms = simclock_now_ms(&d->clock, real_now_ms);
        int64_t remaining = (int64_t)d->sensor.interval_min * 60 -
                            (ms / 1000 - d->sensor.measured_sec);
        int64_t delay = remaining <= 0 ? 0 :
            simclock_to_real_ms(&d->clock, remaining * 1000 - ms % 1000);
        if (delay < wait) wait = (int)delay;
    }
    return wait;
}
