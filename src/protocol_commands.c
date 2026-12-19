#include "protocol_internal.h"

#include <ctype.h>
#include <string.h>

static proto_cmd_type_t cmd_type_from_str(const char *s) {
    if (strcmp(s, "CONNECT") == 0)   return CMD_CONNECT;
    if (strcmp(s, "INFO") == 0)      return CMD_INFO;
    if (strcmp(s, "STATUS") == 0)    return CMD_STATUS;
    if (strcmp(s, "PARAMS") == 0)    return CMD_PARAMS;
    if (strcmp(s, "POWER") == 0)     return CMD_POWER;
    if (strcmp(s, "PASSWD") == 0)    return CMD_PASSWD;
    if (strcmp(s, "LOG") == 0)       return CMD_LOG;
    if (strcmp(s, "SET") == 0)       return CMD_SET;
    if (strcmp(s, "DATA") == 0)      return CMD_DATA;
    if (strcmp(s, "HISTORY") == 0)   return CMD_HISTORY;
    if (strcmp(s, "FEED") == 0)      return CMD_FEED;
    if (strcmp(s, "PUMP") == 0)      return CMD_PUMP;
    if (strcmp(s, "FERTILIZE") == 0) return CMD_FERTILIZE;
    if (strcmp(s, "LIGHT") == 0)     return CMD_LIGHT;
    return CMD_NONE;
}

/* Kiểm tra chuỗi là số nguyên dương hợp lệ (trong khoảng 1..max_val). */

static int is_single_val_set_key(const char *key) {
    static const char *const keys[] = {
        "INTERVAL", "HMAX", "HMIN", "SCHEDULE", "VOLUME",
        "NMIN", "PMIN", "KMIN", "CONC", "NPK_RATIO", "WATT"
    };
    size_t i;

    for (i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        if (strcmp(key, keys[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

/*
 * Tách một dòng thành mảng các trường cách nhau bởi dấu cách/tab.
 * Bỏ '\r', '\n' ở cuối dòng. Trả về số trường (>= 0), hoặc -1 nếu dòng/trường quá dài.
 */

static int validate_cmd_args(const proto_cmd_t *cmd) {
    switch (cmd->type) {
    case CMD_INFO:
    case CMD_STATUS:
    case CMD_PARAMS:
    case CMD_DATA:
    case CMD_FERTILIZE:
        return (cmd->argc == 0) ? PROTO_OK : PROTO_BAD_ARG;

    case CMD_LOG:
    case CMD_HISTORY:
        if (cmd->argc == 0) {
            return PROTO_OK;
        }
        if (cmd->argc == 1 && proto_parse_positive_int(cmd->argv[0], 10000, NULL) == 0) {
            return PROTO_OK;
        }
        return PROTO_BAD_ARG;

    case CMD_POWER:
    case CMD_LIGHT:
        if (cmd->argc == 1 &&
            (strcmp(cmd->argv[0], "ON") == 0 || strcmp(cmd->argv[0], "OFF") == 0)) {
            return PROTO_OK;
        }
        return PROTO_BAD_ARG;

    case CMD_PASSWD:
        return (cmd->argc == 2) ? PROTO_OK : PROTO_BAD_ARG;

    case CMD_PUMP:
        return (cmd->argc == 1) ? PROTO_OK : PROTO_BAD_ARG;

    case CMD_FEED:
        if (cmd->argc == 2 && strcmp(cmd->argv[0], "WATER") == 0) {
            return PROTO_OK;
        }
        if (cmd->argc == 4 && strcmp(cmd->argv[0], "NPK") == 0) {
            return PROTO_OK;
        }
        return PROTO_BAD_ARG;

    case CMD_SET:
        if (cmd->argc < 2) {
            return PROTO_BAD_ARG;
        }
        if (strcmp(cmd->argv[0], "SENSOR") == 0) {
            return (cmd->argc == 4) ? PROTO_OK : PROTO_BAD_ARG;
        }
        if (is_single_val_set_key(cmd->argv[0])) {
            return (cmd->argc == 2) ? PROTO_OK : PROTO_BAD_ARG;
        }
        return PROTO_BAD_ARG;

    default:
        return PROTO_BAD_ARG;
    }
}

int proto_parse_cmd(const char *line, proto_cmd_t *out) {
    char toks[PROTO_RAW_TOKENS][PROTO_MAX_ARG];
    int ntoks;
    int i;
    proto_cmd_type_t ctype;

    if (line == NULL || out == NULL) {
        return PROTO_BAD_ARG;
    }
    memset(out, 0, sizeof *out);

    ntoks = proto_split_tokens(line, toks);
    if (ntoks < 0) {
        return PROTO_BAD_ARG;
    }
    if (ntoks == 0) {
        return PROTO_UNKNOWN_CMD;
    }

    if (strcmp(toks[0], "CONNECT") == 0) {
        if (ntoks != 3) {
            return PROTO_BAD_ARG;
        }
        out->type = CMD_CONNECT;
        out->argc = 2;
        strcpy(out->argv[0], toks[1]);
        strcpy(out->argv[1], toks[2]);
        return PROTO_OK;
    }

    if (ntoks == 1) {
        if (cmd_type_from_str(toks[0]) != CMD_NONE) {
            return PROTO_BAD_TOKEN;
        }
        return PROTO_UNKNOWN_CMD;
    }

    ctype = cmd_type_from_str(toks[1]);
    if (ctype == CMD_NONE || ctype == CMD_CONNECT) {
        if (cmd_type_from_str(toks[0]) != CMD_NONE) {
            return PROTO_BAD_TOKEN;
        }
        return PROTO_UNKNOWN_CMD;
    }

    if (strlen(toks[0]) >= PROTO_MAX_TOKEN) {
        return PROTO_BAD_TOKEN;
    }
    if (ntoks - 2 > PROTO_MAX_ARGS) {
        return PROTO_BAD_ARG;
    }

    out->type = ctype;
    strcpy(out->token, toks[0]);
    out->argc = ntoks - 2;
    for (i = 0; i < out->argc; i++) {
        strcpy(out->argv[i], toks[i + 2]);
    }

    return validate_cmd_args(out);
}

static int check_set_key_for_device(const char *key, dev_type_t dev_type) {
    switch (dev_type) {
    case DEV_SENSOR:
        return strcmp(key, "INTERVAL") == 0;
    case DEV_PUMP:
        return strcmp(key, "HMAX") == 0 ||
               strcmp(key, "HMIN") == 0 ||
               strcmp(key, "SCHEDULE") == 0 ||
               strcmp(key, "VOLUME") == 0 ||
               strcmp(key, "SENSOR") == 0;
    case DEV_FERT:
        return strcmp(key, "NMIN") == 0 ||
               strcmp(key, "PMIN") == 0 ||
               strcmp(key, "KMIN") == 0 ||
               strcmp(key, "CONC") == 0 ||
               strcmp(key, "VOLUME") == 0 ||
               strcmp(key, "NPK_RATIO") == 0 ||
               strcmp(key, "SENSOR") == 0;
    case DEV_LIGHT:
        return strcmp(key, "WATT") == 0 ||
               strcmp(key, "SCHEDULE") == 0;
    default:
        return 0;
    }
}

int proto_check_device(const proto_cmd_t *cmd, dev_type_t dev_type) {
    if (cmd == NULL || dev_type == DEV_NONE) {
        return PROTO_UNSUPPORTED;
    }

    switch (cmd->type) {
    case CMD_CONNECT:
    case CMD_INFO:
    case CMD_STATUS:
    case CMD_PARAMS:
    case CMD_POWER:
    case CMD_PASSWD:
    case CMD_LOG:
        return PROTO_OK;

    case CMD_DATA:
    case CMD_HISTORY:
    case CMD_FEED:
        return (dev_type == DEV_SENSOR) ? PROTO_OK : PROTO_UNSUPPORTED;

    case CMD_PUMP:
        return (dev_type == DEV_PUMP) ? PROTO_OK : PROTO_UNSUPPORTED;

    case CMD_FERTILIZE:
        return (dev_type == DEV_FERT) ? PROTO_OK : PROTO_UNSUPPORTED;

    case CMD_LIGHT:
        return (dev_type == DEV_LIGHT) ? PROTO_OK : PROTO_UNSUPPORTED;

    case CMD_SET:
        if (cmd->argc >= 1 && check_set_key_for_device(cmd->argv[0], dev_type)) {
            return PROTO_OK;
        }
        return PROTO_UNSUPPORTED;

    default:
        return PROTO_UNSUPPORTED;
    }
}
