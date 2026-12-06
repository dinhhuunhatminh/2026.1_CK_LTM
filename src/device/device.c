#include "device.h"

#include <errno.h>
#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "util.h"
#include "device_pump.h"
#include "device_fert.h"
#include "device_light.h"

#define PARAMS_DETAIL_MAX 480 /* chừa chỗ cho "100 OK " để cả dòng không vượt 512 byte */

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

    d->power = 1;
    d->start_sim_sec = simclock_now_sec(&d->clock, real_now_ms);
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
    int recorded;
    int64_t now;
    if (!d || !d->power) return 0;
    if (d->type == DEV_PUMP) return device_pump_tick(d, real_now_ms);
    if (d->type == DEV_FERT) return device_fert_tick(d, real_now_ms);
    if (d->type == DEV_LIGHT) return device_light_tick(d, real_now_ms);
    if (d->type != DEV_SENSOR) return 0;
    now = simclock_now_sec(&d->clock, real_now_ms);
    if (now < d->sensor.updated_sec) return 0; /* không chạy lùi nếu đồng hồ thật bị chỉnh */
    recorded = sensor_tick(&d->sensor, now);
    if (recorded > 0) {
        size_t start = (d->sensor.next + SENSOR_HISTORY_CAP - (size_t)recorded) % SENSOR_HISTORY_CAP;
        for (int i = 0; i < recorded; i++) {
            const sensor_sample_t *s = &d->sensor.history[(start + (size_t)i) % SENSOR_HISTORY_CAP];
            log_write(&d->log, s->ts, LOG_SRC_AUTO,
                      "sample moisture=%.3f N=%.3f P=%.3f K=%.3f", s->moisture, s->n, s->p, s->k);
        }
    }
    return recorded;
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

/* Rút gọn app_id để ghi log; app_id sai định dạng không được đưa vào log. */
static void app_tag(const char *app_id, char out[9]) {
    if (app_id && util_valid_id(app_id, SESSION_ID_MAX)) {
        snprintf(out, 9, "%.8s", app_id);
    } else {
        snprintf(out, 9, "invalid");
    }
}

static int reply(char *out, size_t sz, int code, const char *detail) {
    return proto_format_reply(out, sz, code, detail);
}

static int do_connect(device_t *d, const proto_cmd_t *cmd, int64_t now,
                      char *out, size_t sz) {
    char token[SESSION_TOKEN_LEN + 1] = "";
    char tag[9];
    int ok = store_password_matches(&d->store, cmd->argv[1]);
    int rc = session_connect(&d->sess, cmd->argv[0], ok, now, token);

    app_tag(cmd->argv[0], tag);
    switch (rc) {
    case PROTO_OK:
        log_write(&d->log, now, LOG_SRC_AUTH, "app=%s connected", tag);
        return proto_format_replyf(out, sz, PROTO_OK, "%s %s %s %s", token, d->id,
                                   proto_dev_type_str(d->type), DEVICE_VERSION);
    case PROTO_BAD_PASSWORD:
        log_write(&d->log, now, LOG_SRC_AUTH, "app=%s wrong password", tag);
        break;
    case PROTO_LOCKED:
        log_write(&d->log, now, LOG_SRC_AUTH, "app=%s refused: locked after repeated failures", tag);
        break;
    case PROTO_TOO_MANY_APPS:
        log_write(&d->log, now, LOG_SRC_AUTH, "app=%s refused: too many apps", tag);
        break;
    default:
        break;
    }
    return reply(out, sz, rc, NULL);
}

static int do_info(const device_t *d, int64_t now, char *out, size_t sz) {
    return proto_format_replyf(out, sz, PROTO_OK, "id=%s type=%s version=%s uptime=%lld",
                               d->id, proto_dev_type_str(d->type), DEVICE_VERSION,
                               (long long)(now - d->start_sim_sec));
}

static int do_status(const device_t *d, char *out, size_t sz) {
    if (d->type == DEV_LIGHT) {
        return proto_format_replyf(out, sz, 100, "power=%s light=%s watt=%.3f override=%s until=%lld",
            d->power ? "ON" : "OFF", d->light.on ? "ON" : "OFF", d->light.watt,
            d->light.override_active ? "ON" : "OFF",
            (long long)(d->light.override_active ? d->light.override_until_sec : -1));
    }
    if (d->type == DEV_FERT) {
        return proto_format_replyf(out, sz, 100,
            "power=%s N=%.3f P=%.3f K=%.3f sensor_code=%d npk_code=%d water_code=%d "
            "watered=%.3f added_N=%.3f added_P=%.3f added_K=%.3f last_attempt=%lld",
            d->power ? "ON" : "OFF", d->fert_n, d->fert_p, d->fert_k,
            d->fert_sensor_code, d->fert_npk_code, d->fert_water_code,
            d->fert.total.water, d->fert.total.n, d->fert.total.p, d->fert.total.k,
            (long long)(d->fert.has_fertilized ? d->fert.last_fert_sec : -1));
    }
    if (d->type == DEV_PUMP) {
        return proto_format_replyf(out, sz, 100,
            "power=%s moisture=%.3f sensor_code=%d watered=%.3f last_water=%lld",
            d->power ? "ON" : "OFF", d->pump_moisture, d->pump_sensor_code,
            d->pump.total_liters, (long long)(d->pump.has_watered ? d->pump.last_water_sec : -1));
    }
    if (d->type == DEV_SENSOR) {
        sensor_sample_t s;
        sensor_latest(&d->sensor, &s);
        return proto_format_replyf(out, sz, PROTO_OK,
            "power=%s ts=%lld moisture=%.3f N=%.3f P=%.3f K=%.3f",
            d->power ? "ON" : "OFF", (long long)s.ts, s.moisture, s.n, s.p, s.k);
    }
    return proto_format_replyf(out, sz, PROTO_OK, "power=%s", d->power ? "ON" : "OFF");
}

static int do_params(const device_t *d, char *out, size_t sz) {
    char detail[PARAMS_DETAIL_MAX + 1];
    size_t len = 0;

    detail[0] = '\0';
    for (int i = 0; i < d->store.count; i++) {
        char item[STORE_KEY_MAX + STORE_VAL_MAX + 3];
        if (d->type == DEV_PUMP && strcmp(d->store.kv[i].key, "PUMP_APP_ID") == 0) continue;
        if (d->type == DEV_FERT && strcmp(d->store.kv[i].key, "FERT_APP_ID") == 0) continue;
        const char *value = d->store.kv[i].value;
        char endpoint[80];
        if ((d->type == DEV_PUMP || d->type == DEV_FERT) && strcmp(d->store.kv[i].key, "SENSOR") == 0) {
            const pump_link_t *link = d->type == DEV_PUMP ? &d->pump_link : &d->fert_link;
            snprintf(endpoint, sizeof endpoint, "%s:%d", link->host, link->port);
            value = endpoint; /* mật khẩu cảm biến không xuất hiện trong PARAMS */
        }
        int n = snprintf(item, sizeof item, "%s%s=%s", len ? " " : "",
                         d->store.kv[i].key, value);
        if (n < 0 || len + (size_t)n > PARAMS_DETAIL_MAX) {
            break; /* hết chỗ trong một dòng: bỏ phần còn lại */
        }
        memcpy(detail + len, item, (size_t)n + 1);
        len += (size_t)n;
    }
    return reply(out, sz, PROTO_OK, detail);
}

static int do_power(device_t *d, const proto_cmd_t *cmd, const char *tag, int64_t now,
                    char *out, size_t sz) {
    int on = (strcmp(cmd->argv[0], "ON") == 0);
    if (d->type == DEV_LIGHT && on != d->power) device_light_power(d, on, now);
    if (d->type == DEV_PUMP && on && !d->power) pump_resume(&d->pump, now);
    if (d->type == DEV_SENSOR && on && !d->power) {
        /* Không tạo mẫu hoặc làm đất suy giảm cho khoảng thời gian POWER OFF. */
        d->sensor.updated_sec = d->sensor.measured_sec = now;
    }
    d->power = on;
    log_write(&d->log, now, LOG_SRC_CMD, "app=%s POWER %s", tag, d->power ? "ON" : "OFF");
    return reply(out, sz, PROTO_OK, NULL);
}

static int do_passwd(device_t *d, const proto_cmd_t *cmd, const char *tag, int64_t now,
                     char *out, size_t sz) {
    char old_pw[STORE_PASS_MAX + 1];
    int revoked;

    if (!store_password_matches(&d->store, cmd->argv[0])) {
        log_write(&d->log, now, LOG_SRC_AUTH, "app=%s PASSWD refused: wrong old password", tag);
        return reply(out, sz, PROTO_BAD_PASSWORD, NULL);
    }
    memcpy(old_pw, d->store.password, sizeof old_pw);
    if (store_set_password(&d->store, cmd->argv[1]) != 0) {
        return reply(out, sz, PROTO_BAD_ARG, "new password must be 4-32 chars without spaces");
    }
    if (d->state_dir[0] && store_save(&d->store, d->state_dir, d->id) != 0) {
        memcpy(d->store.password, old_pw, sizeof old_pw); /* không lưu được: giữ mật khẩu cũ */
        log_write(&d->log, now, LOG_SRC_WARN, "app=%s PASSWD failed: cannot save state", tag);
        return reply(out, sz, PROTO_UNKNOWN_ERR, "cannot save state");
    }
    revoked = session_revoke_others(&d->sess, cmd->token);
    log_write(&d->log, now, LOG_SRC_AUTH, "app=%s password changed, revoked %d other session(s)",
              tag, revoked);
    return reply(out, sz, PROTO_OK, NULL);
}

static int do_log(device_t *d, const proto_cmd_t *cmd, char *out, size_t sz) {
    int want = 20;
    int got, len, n;
    char (*lines)[LOG_MAX_LINE];

    if (cmd->argc == 1 &&
        util_parse_int(cmd->argv[0], 1, DEVICE_LOG_MAX_LINES, &want) != 0) {
        want = DEVICE_LOG_MAX_LINES; /* n hợp lệ nhưng vượt mức cho phép: lấy mức tối đa */
    }
    lines = malloc((size_t)want * sizeof *lines);
    if (!lines) {
        return reply(out, sz, PROTO_UNKNOWN_ERR, NULL);
    }
    got = log_tail(&d->log, lines, want);
    if (got < 0) {
        free(lines);
        return reply(out, sz, PROTO_UNKNOWN_ERR, "cannot read log");
    }
    len = proto_format_multi_header(out, sz, "LOG", got);
    for (int i = 0; len >= 0 && i < got; i++) {
        n = snprintf(out + len, sz - (size_t)len, "%s\n", lines[i]);
        len = (n < 0 || (size_t)n >= sz - (size_t)len) ? -1 : len + n;
    }
    free(lines);
    return len;
}

static int do_sensor(device_t *d, const proto_cmd_t *cmd, const char *tag,
                     int64_t now, char *out, size_t sz) {
    if (cmd->type == CMD_SET) {
        int interval;
        store_t saved = d->store;
        if (util_parse_int(cmd->argv[1], 1, SENSOR_MAX_INTERVAL, &interval) != 0)
            return reply(out, sz, PROTO_BAD_ARG, "INTERVAL must be 1-1440 minutes");
        if (store_set(&d->store, "INTERVAL", cmd->argv[1]) != 0 ||
            (d->state_dir[0] && store_save(&d->store, d->state_dir, d->id) != 0)) {
            d->store = saved;
            return reply(out, sz, PROTO_UNKNOWN_ERR, "cannot save state");
        }
        sensor_set_interval(&d->sensor, interval, now);
        log_write(&d->log, now, LOG_SRC_CMD, "app=%s SET INTERVAL %d", tag, interval);
        return reply(out, sz, PROTO_OK, NULL);
    }
    if (cmd->type == CMD_FEED) {
        double a, b, c;
        if (util_parse_double(cmd->argv[1], 0, DBL_MAX, &a) != 0)
            return reply(out, sz, PROTO_BAD_ARG, NULL);
        if (strcmp(cmd->argv[0], "WATER") == 0) {
            sensor_feed_water(&d->sensor, a, now);
            log_write(&d->log, now, LOG_SRC_CMD, "app=%s FEED WATER %g", tag, a);
        } else {
            if (util_parse_double(cmd->argv[2], 0, DBL_MAX, &b) != 0 ||
                util_parse_double(cmd->argv[3], 0, DBL_MAX, &c) != 0)
                return reply(out, sz, PROTO_BAD_ARG, NULL);
            sensor_feed_npk(&d->sensor, a, b, c, now);
            log_write(&d->log, now, LOG_SRC_CMD, "app=%s FEED NPK %g %g %g", tag, a, b, c);
        }
        return reply(out, sz, PROTO_OK, NULL);
    }
    if (cmd->type == CMD_DATA) {
        sensor_sample_t s;
        sensor_latest(&d->sensor, &s);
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
    return reply(out, sz, PROTO_UNSUPPORTED, NULL);
}

int device_handle_line(device_t *d, const char *line, int64_t real_now_ms,
                       char *out, size_t out_sz) {
    proto_cmd_t cmd;
    const char *app;
    char tag[9];
    int64_t now;
    int rc;

    if (!d || !line || !out || out_sz == 0) {
        return -1;
    }
    now = simclock_now_sec(&d->clock, real_now_ms);
    rc = proto_parse_cmd(line, &cmd);
    if (!(d->type == DEV_FERT && rc == PROTO_OK && cmd.type == CMD_FERTILIZE))
        device_tick(d, real_now_ms);
    if (d->type == DEV_SENSOR && now < d->sensor.updated_sec)
        now = d->sensor.updated_sec;
    if (rc != PROTO_OK) {
        return reply(out, out_sz, rc, NULL);
    }
    if (cmd.type == CMD_CONNECT) {
        return do_connect(d, &cmd, now, out, out_sz);
    }

    app = session_validate(&d->sess, cmd.token);
    if (!app) {
        return reply(out, out_sz, PROTO_BAD_TOKEN, NULL);
    }
    app_tag(app, tag);
    if (proto_check_device(&cmd, d->type) != PROTO_OK) {
        return reply(out, out_sz, PROTO_UNSUPPORTED, NULL);
    }

    switch (cmd.type) {
    case CMD_INFO:   return do_info(d, now, out, out_sz);
    case CMD_STATUS: return do_status(d, out, out_sz);
    case CMD_PARAMS: return do_params(d, out, out_sz);
    case CMD_POWER:  return do_power(d, &cmd, tag, now, out, out_sz);
    case CMD_PASSWD: return do_passwd(d, &cmd, tag, now, out, out_sz);
    case CMD_LOG:    return do_log(d, &cmd, out, out_sz);
    default:
        /* Lệnh riêng của loại thiết bị: sẽ làm ở các commit dev_*. */
        if (!d->power) {
            return reply(out, out_sz, PROTO_DEVICE_OFF, NULL);
        }
        if (d->type == DEV_SENSOR) return do_sensor(d, &cmd, tag, now, out, out_sz);
        if (d->type == DEV_PUMP) return device_pump_command(d, &cmd, tag, real_now_ms, out, out_sz);
        if (d->type == DEV_FERT) return device_fert_command(d, &cmd, tag, real_now_ms, out, out_sz);
        if (d->type == DEV_LIGHT) return device_light_command(d, &cmd, tag, real_now_ms, out, out_sz);
        return reply(out, out_sz, PROTO_UNSUPPORTED, "not implemented yet");
    }
}
