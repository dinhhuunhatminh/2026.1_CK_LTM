#include "device_handlers.h"
#include "support.h"
#include "sqlite_store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PARAMS_DETAIL_MAX 480 /* chừa chỗ cho "100 OK " để cả dòng không vượt 512 byte */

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
        if (sensor_latest(&d->sensor, &s) != 0)
            return reply(out, sz, PROTO_UNKNOWN_ERR, "no sensor sample");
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
            const sensor_link_t *link = d->type == DEV_PUMP ? &d->pump_link : &d->fert_link;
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
    if (on != d->power && sqlite_path(d->state_dir)) {
        store_t saved = d->store;
        if (store_set(&d->store, "POWER", on ? "ON" : "OFF") != 0 ||
            store_save(&d->store, d->state_dir, d->id) != 0) {
            d->store = saved;
            return reply(out, sz, PROTO_UNKNOWN_ERR, "cannot save power");
        }
    }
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
        if (d->type == DEV_SENSOR) return device_sensor_command(d, &cmd, tag, now, out, out_sz);
        if (d->type == DEV_PUMP) return device_pump_command(d, &cmd, tag, real_now_ms, out, out_sz);
        if (d->type == DEV_FERT) return device_fert_command(d, &cmd, tag, real_now_ms, out, out_sz);
        if (d->type == DEV_LIGHT) return device_light_command(d, &cmd, tag, real_now_ms, out, out_sz);
        return reply(out, out_sz, PROTO_UNSUPPORTED, "not implemented yet");
    }
}
