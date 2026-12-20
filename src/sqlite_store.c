#include "sqlite_store.h"
#include "support.h"

#include <fcntl.h>
#include <limits.h>
#include <sqlite3.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char schema[] =
    "PRAGMA foreign_keys=ON;"
    "CREATE TABLE IF NOT EXISTS metadata(key TEXT PRIMARY KEY, value TEXT NOT NULL);"
    "CREATE TABLE IF NOT EXISTS gardens("
        "id INTEGER PRIMARY KEY, name TEXT NOT NULL, crop TEXT NOT NULL, "
        "area REAL NOT NULL, note TEXT NOT NULL);"
    "CREATE TABLE IF NOT EXISTS garden_devices("
        "garden_id INTEGER NOT NULL REFERENCES gardens(id) ON DELETE CASCADE, "
        "device_id TEXT NOT NULL, type TEXT NOT NULL, host TEXT NOT NULL, "
        "port INTEGER NOT NULL, token TEXT NOT NULL DEFAULT '', "
        "PRIMARY KEY(garden_id, device_id));"
    "CREATE TABLE IF NOT EXISTS device_settings("
        "device_id TEXT NOT NULL, key TEXT NOT NULL, value TEXT NOT NULL, "
        "PRIMARY KEY(device_id, key));"
    "CREATE TABLE IF NOT EXISTS sensor_samples("
        "device_id TEXT NOT NULL, ts INTEGER NOT NULL, moisture REAL NOT NULL, "
        "n REAL NOT NULL, p REAL NOT NULL, k REAL NOT NULL, PRIMARY KEY(device_id, ts));";

int sqlite_location(char *out, size_t size, const char *path) {
    int n = snprintf(out, size, "sqlite:%s", path);
    return path[0] && n > 0 && (size_t)n < size ? 0 : -1;
}

const char *sqlite_path(const char *location) {
    return location && strncmp(location, "sqlite:", 7) == 0 ? location + 7 : NULL;
}

static sqlite3 *open_db(const char *path) {
    sqlite3 *db = NULL;
    int fd = open(path, O_CREAT | O_RDWR, 0600);
    if (fd < 0) return NULL;
    close(fd);
    if (sqlite3_open_v2(path, &db, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK ||
        sqlite3_busy_timeout(db, 3000) != SQLITE_OK ||
        sqlite3_exec(db, schema, NULL, NULL, NULL) != SQLITE_OK) {
        sqlite3_close(db);
        return NULL;
    }
    return db;
}

static int write_sql(sqlite3 *db, char *sql) {
    int rc = sql ? sqlite3_exec(db, sql, NULL, NULL, NULL) : SQLITE_NOMEM;
    sqlite3_free(sql);
    return rc == SQLITE_OK ? 0 : -1;
}

static int finish_write(sqlite3 *db, int ok) {
    /* Đóng kết nối sẽ hủy giao dịch nếu bất kỳ lệnh ghi nào thất bại. */
    int rc = ok && sqlite3_exec(db, "COMMIT", NULL, NULL, NULL) == SQLITE_OK ? 0 : -1;
    sqlite3_close(db);
    return rc;
}

static sqlite3_stmt *query(sqlite3 *db, const char *sql, const char *key) {
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, NULL) != SQLITE_OK ||
        (key && sqlite3_bind_text(stmt, 1, key, -1, SQLITE_TRANSIENT) != SQLITE_OK)) {
        sqlite3_finalize(stmt);
        return NULL;
    }
    return stmt;
}

static const char *column_text(sqlite3_stmt *stmt, int column) {
    return (const char *)sqlite3_column_text(stmt, column);
}

int sqlite_appid(const char *path, char *out, size_t size) {
    char id[APPID_BUF_SIZE];
    sqlite3 *db = open_db(path);
    if (!db) return -1;

    int rc = -1;
    sqlite3_stmt *stmt = NULL;
    if (util_random_hex(id, APPID_LEN) == 0 &&
        write_sql(db, sqlite3_mprintf("INSERT OR IGNORE INTO metadata VALUES('app_id',%Q)", id)) == 0) {
        stmt = query(db, "SELECT value FROM metadata WHERE key='app_id'", NULL);
        if (stmt && sqlite3_step(stmt) == SQLITE_ROW && util_valid_hex(column_text(stmt, 0), APPID_LEN)) {
            rc = util_str_copy(out, size, column_text(stmt, 0));
        }
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return rc;
}

int sqlite_garden_save(const char *path, const garden_list_t *list) {
    sqlite3 *db = open_db(path);
    if (!db) return GARDEN_ERR;
    int ok = sqlite3_exec(db, "BEGIN IMMEDIATE; DELETE FROM gardens", NULL, NULL, NULL) == SQLITE_OK;
    for (int i = 0; ok && i < list->count; i++) {
        const garden_t *g = &list->items[i];
        ok = write_sql(db, sqlite3_mprintf("INSERT INTO gardens VALUES(%d,%Q,%Q,%!.17g,%Q)",
                                          g->id, g->name, g->crop, g->area, g->note)) == 0;
        for (int j = 0; ok && j < g->device_count; j++) {
            const garden_device_t *d = &g->devices[j];
            ok = write_sql(db, sqlite3_mprintf("INSERT INTO garden_devices VALUES(%d,%Q,%Q,%Q,%d,%Q)",
                g->id, d->device_id, proto_dev_type_str(d->type), d->host, d->port, d->token)) == 0;
        }
    }
    return finish_write(db, ok);
}

static int load_gardens(sqlite3 *db, garden_list_t *list) {
    sqlite3_stmt *stmt = query(db, "SELECT id,name,crop,area,note FROM gardens ORDER BY id", NULL);
    if (!stmt) return -1;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        sqlite3_int64 id = sqlite3_column_int64(stmt, 0);
        if (id <= 0 || id >= INT_MAX ||
            garden_add(list, column_text(stmt, 1), column_text(stmt, 2),
                       sqlite3_column_double(stmt, 3), column_text(stmt, 4), NULL) != 0) break;
        list->items[list->count - 1].id = (int)id;
    }
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return -1;
    if (list->count) list->next_id = list->items[list->count - 1].id + 1;
    return 0;
}

static int load_devices(sqlite3 *db, garden_list_t *list) {
    sqlite3_stmt *stmt = query(db, "SELECT garden_id,device_id,type,host,port,token "
                                   "FROM garden_devices ORDER BY rowid", NULL);
    if (!stmt) return -1;
    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        garden_t *g = garden_find(list, sqlite3_column_int(stmt, 0));
        if (garden_add_device(g, column_text(stmt, 1), proto_dev_type_from_str(column_text(stmt, 2)),
                              column_text(stmt, 3), sqlite3_column_int(stmt, 4), column_text(stmt, 5)) != 0) break;
    }
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? 0 : -1;
}

int sqlite_garden_load(const char *path, garden_list_t *list) {
    sqlite3 *db = open_db(path);
    if (!db) return GARDEN_ERR;
    garden_list_t loaded;
    garden_list_init(&loaded);
    int ok = sqlite3_exec(db, "BEGIN", NULL, NULL, NULL) == SQLITE_OK &&
             load_gardens(db, &loaded) == 0 && load_devices(db, &loaded) == 0;
    sqlite3_close(db);
    if (!ok) return GARDEN_ERR;
    *list = loaded;
    return list->count ? GARDEN_OK : GARDEN_NOT_FOUND;
}

int sqlite_settings_save(const char *path, const char *id, const store_t *store) {
    sqlite3 *db = open_db(path);
    if (!db) return STORE_ERR;
    int ok = sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL) == SQLITE_OK &&
             write_sql(db, sqlite3_mprintf("DELETE FROM device_settings WHERE device_id=%Q", id)) == 0 &&
             write_sql(db, sqlite3_mprintf("INSERT INTO device_settings VALUES(%Q,'password',%Q)",
                                         id, store->password)) == 0;
    for (int i = 0; ok && i < store->count; i++) {
        const store_kv_t *kv = &store->kv[i];
        ok = write_sql(db, sqlite3_mprintf("INSERT INTO device_settings VALUES(%Q,%Q,%Q)",
                                         id, kv->key, kv->value)) == 0;
    }
    return finish_write(db, ok);
}

int sqlite_settings_load(const char *path, const char *id, store_t *store) {
    sqlite3 *db = open_db(path);
    if (!db) return STORE_ERR;
    sqlite3_stmt *stmt = query(db, "SELECT key,value FROM device_settings WHERE device_id=?1", id);
    store_t loaded;
    store_init(&loaded);
    int rc = SQLITE_ERROR;
    while (stmt && (rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const char *key = column_text(stmt, 0);
        const char *val = column_text(stmt, 1);
        if (!key || (strcmp(key, "password") == 0 ? store_set_password(&loaded, val) :
                                                        store_set(&loaded, key, val)) != 0) break;
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    if (rc != SQLITE_DONE) return STORE_ERR;
    if (!loaded.password[0]) return loaded.count ? STORE_ERR : STORE_NOT_FOUND;
    *store = loaded;
    return STORE_OK;
}

int sqlite_samples_load(const char *path, const char *id, sensor_t *sensor) {
    sqlite3 *db = open_db(path);
    if (!db) return -1;
    sqlite3_stmt *stmt = query(db, "SELECT ts,moisture,n,p,k FROM sensor_samples "
                                   "WHERE device_id=?1 ORDER BY ts", id);
    int rc = SQLITE_ERROR;
    size_t count = 0;
    while (stmt && (rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        sensor_sample_t *sample = &sensor->history[count++ % SENSOR_HISTORY_CAP];
        sample->ts = sqlite3_column_int64(stmt, 0);
        sample->moisture = sqlite3_column_double(stmt, 1);
        sample->n = sqlite3_column_double(stmt, 2);
        sample->p = sqlite3_column_double(stmt, 3);
        sample->k = sqlite3_column_double(stmt, 4);
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    if (rc != SQLITE_DONE) return -1;
    if (!count) return 0;
    sensor->next = count % SENSOR_HISTORY_CAP;
    sensor->count = count < SENSOR_HISTORY_CAP ? count : SENSOR_HISTORY_CAP;
    const sensor_sample_t *sample = &sensor->history[(count - 1) % SENSOR_HISTORY_CAP];
    sensor->moisture = sample->moisture;
    sensor->n = sample->n;
    sensor->p = sample->p;
    sensor->k = sample->k;
    return 1;
}

int sqlite_samples_save(const char *path, const char *id, const sensor_t *sensor, size_t count) {
    sqlite3 *db = open_db(path);
    if (!db) return -1;
    int ok = sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL) == SQLITE_OK;
    size_t start = (sensor->next + SENSOR_HISTORY_CAP - count) % SENSOR_HISTORY_CAP;
    for (size_t i = 0; ok && i < count; i++) {
        const sensor_sample_t *s = &sensor->history[(start + i) % SENSOR_HISTORY_CAP];
        ok = write_sql(db, sqlite3_mprintf("INSERT OR REPLACE INTO sensor_samples "
                 "VALUES(%Q,%lld,%!.17g,%!.17g,%!.17g,%!.17g)", id, (long long)s->ts,
                 s->moisture, s->n, s->p, s->k)) == 0;
    }
    if (ok) {
        ok = write_sql(db, sqlite3_mprintf("DELETE FROM sensor_samples WHERE device_id=%Q AND ts < "
            "(SELECT min(ts) FROM (SELECT ts FROM sensor_samples WHERE device_id=%Q "
            "ORDER BY ts DESC LIMIT %d))", id, id, SENSOR_HISTORY_CAP)) == 0;
    }
    return finish_write(db, ok);
}
