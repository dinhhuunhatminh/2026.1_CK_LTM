#include "garden_internal.h"
#include "support.h"
#include "sqlite_store.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <unistd.h>
#define MKDIR(p) mkdir((p), 0755)
#endif


#define GARDEN_PATH_MAX 512
#define GARDEN_LINE_MAX 512

static int ensure_dir(const char *dir) {
    char tmp[GARDEN_PATH_MAX];
    size_t len = strlen(dir);

    if (len == 0 || len >= sizeof tmp) {
        return -1;
    }
    memcpy(tmp, dir, len + 1);
    for (size_t i = 1; i < len; i++) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
            char saved = tmp[i];
            tmp[i] = '\0';
            (void)MKDIR(tmp);
            tmp[i] = saved;
        }
    }
    (void)MKDIR(tmp);
    return 0;
}

int garden_save(const garden_list_t *list, const char *dir) {
    char path[GARDEN_PATH_MAX];
    char tmp[GARDEN_PATH_MAX + 8];
    FILE *fp;
    int n;

    if (list == NULL || dir == NULL || dir[0] == '\0') {
        return -1;
    }
    const char *db = sqlite_path(dir);
    if (db) return sqlite_garden_save(db, list);
    n = snprintf(path, sizeof path, "%s/%s", dir, GARDEN_FILENAME);
    if (n < 0 || (size_t)n >= sizeof path || ensure_dir(dir) != 0) {
        return -1;
    }
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    fp = fopen(tmp, "w");
    if (fp == NULL) {
        return -1;
    }

    fprintf(fp, "# gardens v1\n");
    for (int i = 0; i < list->count; i++) {
        const garden_t *g = &list->items[i];
        fprintf(fp, "[GARDEN]\n");
        fprintf(fp, "id=%d\n", g->id);
        fprintf(fp, "name=%s\n", g->name);
        fprintf(fp, "crop=%s\n", g->crop);
        fprintf(fp, "area=%.6g\n", g->area);
        fprintf(fp, "note=%s\n", g->note);
        for (int j = 0; j < g->device_count; j++) {
            const garden_device_t *d = &g->devices[j];
            fprintf(fp, "device=%s|%s|%s|%d|%s\n",
                    d->device_id, proto_dev_type_str(d->type),
                    d->host, d->port, d->token);
        }
        fprintf(fp, "[/GARDEN]\n");
    }

    if (fflush(fp) != 0 || ferror(fp)) {
        fclose(fp);
        remove(tmp);
        return -1;
    }
    fclose(fp);
    remove(path);
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}

/* Phân tích dòng "device=<id>|<type>|<host>|<port>|<token>". */
static int parse_device_line(garden_t *g, char *val) {
    char *parts[5];
    char *p = val;
    int port = 0;
    dev_type_t dt;

    for (int i = 0; i < 4; i++) {
        char *bar = strchr(p, '|');
        if (bar == NULL) {
            return -1;
        }
        *bar = '\0';
        parts[i] = p;
        p = bar + 1;
    }
    parts[4] = p;
    if (strchr(parts[4], '|') != NULL) {
        return -1;
    }
    dt = proto_dev_type_from_str(parts[1]);
    if (util_parse_int(parts[3], 1, 65535, &port) != 0) {
        return -1;
    }
    return garden_add_device(g, parts[0], dt, parts[2], port, parts[4]);
}

int garden_load(garden_list_t *list, const char *dir) {
    char path[GARDEN_PATH_MAX];
    char line[GARDEN_LINE_MAX];
    garden_list_t tmp_list;
    garden_t cur;
    int in_block = 0;
    int has_id = 0, has_name = 0, has_crop = 0, has_area = 0;
    int bad = 0;
    FILE *fp;
    int n;

    if (list == NULL || dir == NULL || dir[0] == '\0') {
        return GARDEN_ERR;
    }
    const char *db = sqlite_path(dir);
    if (db) return sqlite_garden_load(db, list);
    n = snprintf(path, sizeof path, "%s/%s", dir, GARDEN_FILENAME);
    if (n < 0 || (size_t)n >= sizeof path) {
        return GARDEN_ERR;
    }
    fp = fopen(path, "r");
    if (fp == NULL) {
        if (errno == ENOENT) {
            garden_list_init(list);
            return GARDEN_NOT_FOUND;
        }
        return GARDEN_ERR;
    }

    garden_list_init(&tmp_list);
    memset(&cur, 0, sizeof cur);

    while (!bad && fgets(line, sizeof line, fp) != NULL) {
        size_t len = strlen(line);
        char *p;

        if (len == sizeof(line) - 1 && line[len - 1] != '\n') {
            bad = 1;
            break;
        }
        p = util_trim(line);
        if (*p == '\0' || *p == '#') {
            continue;
        }
        if (strcmp(p, "[GARDEN]") == 0) {
            if (in_block || tmp_list.count >= GARDEN_MAX_COUNT) {
                bad = 1;
                break;
            }
            in_block = 1;
            has_id = has_name = has_crop = has_area = 0;
            memset(&cur, 0, sizeof cur);
            continue;
        }
        if (strcmp(p, "[/GARDEN]") == 0) {
            if (!in_block || !has_id || !has_name || !has_crop || !has_area ||
                garden_validate_fields(cur.name, cur.crop, cur.area, cur.note) != 0 ||
                garden_find(&tmp_list, cur.id) != NULL) {
                bad = 1;
                break;
            }
            tmp_list.items[tmp_list.count++] = cur;
            if (cur.id >= tmp_list.next_id) {
                tmp_list.next_id = cur.id + 1;
            }
            in_block = 0;
            continue;
        }

        if (!in_block) {
            bad = 1;
            break;
        }
        {
            char *eq = strchr(p, '=');
            char *val;
            if (eq == NULL) {
                bad = 1;
                break;
            }
            *eq = '\0';
            val = eq + 1;
            if (strcmp(p, "id") == 0) {
                bad = (util_parse_int(val, 1, 1000000, &cur.id) != 0);
                has_id = 1;
            } else if (strcmp(p, "name") == 0) {
                bad = (util_str_copy(cur.name, sizeof cur.name, val) != 0);
                has_name = 1;
            } else if (strcmp(p, "crop") == 0) {
                bad = (util_str_copy(cur.crop, sizeof cur.crop, val) != 0);
                has_crop = 1;
            } else if (strcmp(p, "area") == 0) {
                bad = (util_parse_double(val, 0.001, 1e9, &cur.area) != 0);
                has_area = 1;
            } else if (strcmp(p, "note") == 0) {
                bad = (util_str_copy(cur.note, sizeof cur.note, val) != 0);
            } else if (strcmp(p, "device") == 0) {
                bad = (parse_device_line(&cur, val) != 0);
            } else {
                bad = 1;
            }
        }
    }
    fclose(fp);

    if (bad || in_block) {
        return GARDEN_ERR;
    }
    *list = tmp_list;
    return GARDEN_OK;
}

#define APPID_PATH_MAX 512

/* Tạo thư mục (bao gồm cả thư mục cha nếu chưa có). */
static int ensure_dir_recursive(const char *dir) {
    char tmp[APPID_PATH_MAX];
    size_t len = strlen(dir);

    if (len == 0 || len >= sizeof tmp) {
        return -1;
    }
    memcpy(tmp, dir, len + 1);
    for (size_t i = 1; i < len; i++) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
            char saved = tmp[i];
            tmp[i] = '\0';
            (void)MKDIR(tmp);
            tmp[i] = saved;
        }
    }
    (void)MKDIR(tmp);
    return 0;
}

static int try_read_existing(const char *path, char *out_id, size_t out_sz) {
    FILE *fp = fopen(path, "r");
    char buf[64];

    if (fp == NULL) {
        return -1;
    }
    if (fgets(buf, sizeof buf, fp) == NULL) {
        fclose(fp);
        return -1;
    }
    fclose(fp);
    util_trim(buf);
    if (!util_valid_hex(buf, APPID_LEN)) {
        return -1;
    }
    return util_str_copy(out_id, out_sz, buf);
}

int appid_get(const char *dir, char *out_id, size_t out_sz) {
    char path[APPID_PATH_MAX];
    char id[APPID_BUF_SIZE];
    FILE *fp;
    int n;

    if (dir == NULL || dir[0] == '\0' || out_id == NULL || out_sz < APPID_BUF_SIZE) {
        return -1;
    }
    const char *db = sqlite_path(dir);
    if (db) return sqlite_appid(db, out_id, out_sz);
    n = snprintf(path, sizeof path, "%s/%s", dir, APPID_FILENAME);
    if (n < 0 || (size_t)n >= sizeof path) {
        return -1;
    }
    if (try_read_existing(path, out_id, out_sz) == 0) {
        return 0;
    }
    if (ensure_dir_recursive(dir) != 0 || util_random_hex(id, APPID_LEN) != 0) {
        return -1;
    }
    fp = fopen(path, "w");
    if (fp == NULL) {
        return -1;
    }
    fprintf(fp, "%s\n", id);
    fclose(fp);
    return util_str_copy(out_id, out_sz, id);
}
