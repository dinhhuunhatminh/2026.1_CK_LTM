#ifndef SQLITE_STORE_H
#define SQLITE_STORE_H

#include "device_types.h"
#include "garden.h"

int sqlite_location(char *out, size_t size, const char *path);
const char *sqlite_path(const char *location);

int sqlite_appid(const char *path, char *out, size_t size);
int sqlite_garden_load(const char *path, garden_list_t *list);
int sqlite_garden_save(const char *path, const garden_list_t *list);
int sqlite_settings_load(const char *path, const char *id, store_t *store);
int sqlite_settings_save(const char *path, const char *id, const store_t *store);

int sqlite_samples_load(const char *path, const char *id, sensor_t *sensor);
int sqlite_samples_save(const char *path, const char *id, const sensor_t *sensor,
                        size_t count);

#endif
