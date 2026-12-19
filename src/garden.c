#include "garden_internal.h"
#include "support.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int printable_text(const char *s, size_t max_len, int allow_empty) {
    size_t n;

    if (s == NULL) {
        return allow_empty;
    }
    n = strlen(s);
    if (n == 0) {
        return allow_empty;
    }
    if (n > max_len) {
        return 0;
    }
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c == 0x7f) {
            return 0;
        }
    }
    return 1;
}

static int valid_host_or_token(const char *s, size_t max_len, int allow_empty) {
    if (!printable_text(s, max_len, allow_empty)) {
        return 0;
    }
    if (s == NULL) {
        return 1;
    }
    return strchr(s, ' ') == NULL && strchr(s, '|') == NULL;
}

void garden_list_init(garden_list_t *list) {
    if (list != NULL) {
        memset(list, 0, sizeof *list);
        list->next_id = 1;
    }
}

int garden_validate_fields(const char *name, const char *crop,
                                  double area, const char *note) {
    if (!printable_text(name, GARDEN_NAME_MAX, 0) ||
        !printable_text(crop, GARDEN_CROP_MAX, 0) ||
        !printable_text(note, GARDEN_NOTE_MAX, 1) ||
        !isfinite(area) || area <= 0.0) {
        return -1;
    }
    return 0;
}

int garden_add(garden_list_t *list, const char *name, const char *crop,
               double area, const char *note, int *id_out) {
    garden_t *g;

    if (list == NULL || list->count >= GARDEN_MAX_COUNT ||
        garden_validate_fields(name, crop, area, note) != 0) {
        return -1;
    }
    if (list->next_id <= 0) {
        list->next_id = 1;
    }
    g = &list->items[list->count++];
    memset(g, 0, sizeof *g);
    g->id = list->next_id++;
    util_str_copy(g->name, sizeof g->name, name);
    util_str_copy(g->crop, sizeof g->crop, crop);
    g->area = area;
    util_str_copy(g->note, sizeof g->note, note ? note : "");
    if (id_out != NULL) {
        *id_out = g->id;
    }
    return 0;
}

garden_t *garden_find(garden_list_t *list, int garden_id) {
    if (list == NULL || garden_id <= 0) {
        return NULL;
    }
    for (int i = 0; i < list->count; i++) {
        if (list->items[i].id == garden_id) {
            return &list->items[i];
        }
    }
    return NULL;
}

const garden_t *garden_find_const(const garden_list_t *list, int garden_id) {
    if (list == NULL || garden_id <= 0) {
        return NULL;
    }
    for (int i = 0; i < list->count; i++) {
        if (list->items[i].id == garden_id) {
            return &list->items[i];
        }
    }
    return NULL;
}

int garden_update(garden_list_t *list, int garden_id, const char *name,
                  const char *crop, double area, const char *note) {
    garden_t *g = garden_find(list, garden_id);

    if (g == NULL || garden_validate_fields(name, crop, area, note) != 0) {
        return -1;
    }
    util_str_copy(g->name, sizeof g->name, name);
    util_str_copy(g->crop, sizeof g->crop, crop);
    g->area = area;
    util_str_copy(g->note, sizeof g->note, note ? note : "");
    return 0;
}

int garden_remove(garden_list_t *list, int garden_id) {
    if (list == NULL || garden_id <= 0) {
        return -1;
    }
    for (int i = 0; i < list->count; i++) {
        if (list->items[i].id == garden_id) {
            for (int j = i; j < list->count - 1; j++) {
                list->items[j] = list->items[j + 1];
            }
            list->count--;
            return 0;
        }
    }
    return -1;
}

garden_device_t *garden_find_device(garden_t *g, const char *device_id) {
    if (g == NULL || device_id == NULL || device_id[0] == '\0') {
        return NULL;
    }
    for (int i = 0; i < g->device_count; i++) {
        if (strcmp(g->devices[i].device_id, device_id) == 0) {
            return &g->devices[i];
        }
    }
    return NULL;
}

int garden_add_device(garden_t *g, const char *device_id, dev_type_t type,
                      const char *host, int port, const char *token) {
    garden_device_t *d;

    if (g == NULL || g->device_count >= GARDEN_MAX_DEVICES ||
        !util_valid_id(device_id, GARDEN_ID_MAX) || type == DEV_NONE ||
        !valid_host_or_token(host, GARDEN_HOST_MAX, 0) ||
        port <= 0 || port > 65535 ||
        !valid_host_or_token(token, GARDEN_TOKEN_MAX, 1)) {
        return -1;
    }
    if (garden_find_device(g, device_id) != NULL) {
        return -1; /* không trùng device_id trong cùng vườn */
    }
    d = &g->devices[g->device_count++];
    memset(d, 0, sizeof *d);
    util_str_copy(d->device_id, sizeof d->device_id, device_id);
    d->type = type;
    util_str_copy(d->host, sizeof d->host, host);
    d->port = port;
    util_str_copy(d->token, sizeof d->token, token ? token : "");
    return 0;
}

int garden_remove_device(garden_t *g, const char *device_id) {
    if (g == NULL || device_id == NULL) {
        return -1;
    }
    for (int i = 0; i < g->device_count; i++) {
        if (strcmp(g->devices[i].device_id, device_id) == 0) {
            for (int j = i; j < g->device_count - 1; j++) {
                g->devices[j] = g->devices[j + 1];
            }
            g->device_count--;
            return 0;
        }
    }
    return -1;
}

int garden_set_device_token(garden_t *g, const char *device_id, const char *token) {
    garden_device_t *d = garden_find_device(g, device_id);

    if (d == NULL || !valid_host_or_token(token, GARDEN_TOKEN_MAX, 1)) {
        return -1;
    }
    util_str_copy(d->token, sizeof d->token, token ? token : "");
    return 0;
}

int garden_format_list(const garden_list_t *list, char *buf, size_t sz) {
    size_t len = 0;

    if (list == NULL || buf == NULL || sz == 0) {
        return -1;
    }
    if (list->count == 0) {
        int n = snprintf(buf, sz, "(chưa có vườn nào)\n");
        return (n < 0 || (size_t)n >= sz) ? -1 : n;
    }
    for (int i = 0; i < list->count; i++) {
        const garden_t *g = &list->items[i];
        int n = snprintf(buf + len, sz - len,
                         "[#%d] %s | cây: %s | %.1f m2 | %d thiết bị\n",
                         g->id, g->name, g->crop, g->area, g->device_count);
        if (n < 0 || (size_t)n >= sz - len) {
            return -1;
        }
        len += (size_t)n;
    }
    return (int)len;
}

int garden_format_detail(const garden_t *g, char *buf, size_t sz) {
    size_t len = 0;
    int n;

    if (g == NULL || buf == NULL || sz == 0) {
        return -1;
    }
    n = snprintf(buf, sz,
                 "Vườn #%d: %s\nLoại cây: %s\nDiện tích: %.1f m2\nGhi chú: %s\nThiết bị (%d):\n",
                 g->id, g->name, g->crop, g->area, g->note, g->device_count);
    if (n < 0 || (size_t)n >= sz) {
        return -1;
    }
    len = (size_t)n;
    for (int i = 0; i < g->device_count; i++) {
        const garden_device_t *d = &g->devices[i];
        n = snprintf(buf + len, sz - len, "  - %s (%s) %s:%d [%s]\n",
                     d->device_id, proto_dev_type_str(d->type), d->host, d->port,
                     d->token[0] ? "đã có token" : "chưa kết nối");
        if (n < 0 || (size_t)n >= sz - len) {
            return -1;
        }
        len += (size_t)n;
    }
    return (int)len;
}
