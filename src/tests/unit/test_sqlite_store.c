#include "minitest.h"
#include "../../sqlite_store.h"

#include <stdlib.h>
#include <unistd.h>

static void test_catalog_survives_failed_save(void) {
    char path[] = "/tmp/vuon_sqlite_catalog_XXXXXX";
    char location[128], appid[APPID_BUF_SIZE], reopened[APPID_BUF_SIZE];
    int fd = mkstemp(path), id;
    garden_list_t list, loaded;

    ASSERT_TRUE(fd >= 0);
    close(fd);
    ASSERT_EQ_INT(0, sqlite_location(location, sizeof location, path));
    ASSERT_EQ_INT(0, appid_get(location, appid, sizeof appid));
    ASSERT_EQ_INT(GARDEN_NOT_FOUND, garden_load(&list, location));
    ASSERT_EQ_INT(0, garden_add(&list, "Vuon cua O'Neil", "Ca chua", 9.75, "Demo", &id));
    garden_t *garden = garden_find(&list, id);
    ASSERT_NOT_NULL(garden);
    ASSERT_EQ_INT(0, garden_add_device(garden, "S01", DEV_SENSOR, "127.0.0.1", 17001, ""));
    ASSERT_EQ_INT(0, garden_add_device(garden, "P01", DEV_PUMP, "127.0.0.1", 17002, ""));
    ASSERT_EQ_INT(0, garden_save(&list, location));

    /* Bản ghi trùng khóa làm giao dịch thất bại sau khi đã xóa bản cũ. */
    list.items[1] = list.items[0];
    list.count = 2;
    ASSERT_EQ_INT(GARDEN_ERR, garden_save(&list, location));
    ASSERT_EQ_INT(GARDEN_OK, garden_load(&loaded, location));
    ASSERT_EQ_INT(1, loaded.count);
    ASSERT_STR_EQ("Vuon cua O'Neil", loaded.items[0].name);
    ASSERT_STR_EQ("S01", loaded.items[0].devices[0].device_id);
    ASSERT_STR_EQ("P01", loaded.items[0].devices[1].device_id);
    ASSERT_EQ_INT(0, appid_get(location, reopened, sizeof reopened));
    ASSERT_STR_EQ(appid, reopened);
    unlink(path);
}

static void test_device_settings_are_isolated(void) {
    char path[] = "/tmp/vuon_sqlite_state_XXXXXX";
    char location[128];
    int fd = mkstemp(path);
    store_t store, reopened;

    ASSERT_TRUE(fd >= 0);
    close(fd);
    ASSERT_EQ_INT(0, sqlite_location(location, sizeof location, path));
    ASSERT_EQ_INT(STORE_NOT_FOUND, store_load(&reopened, location, "S01"));
    store_init(&store);
    ASSERT_EQ_INT(0, store_set_password(&store, "1234"));
    ASSERT_EQ_INT(0, store_set(&store, "POWER", "OFF"));
    ASSERT_EQ_INT(STORE_OK, store_save(&store, location, "S01"));
    ASSERT_EQ_INT(0, store_set_password(&store, "5678"));
    ASSERT_EQ_INT(0, store_set(&store, "POWER", "ON"));
    ASSERT_EQ_INT(STORE_OK, store_save(&store, location, "S02"));
    ASSERT_EQ_INT(STORE_OK, store_load(&reopened, location, "S01"));
    ASSERT_TRUE(store_password_matches(&reopened, "1234"));
    ASSERT_STR_EQ("OFF", store_get(&reopened, "POWER"));
    ASSERT_EQ_INT(STORE_OK, store_load(&reopened, location, "S02"));
    ASSERT_TRUE(store_password_matches(&reopened, "5678"));
    unlink(path);
}

static void test_samples_restore_latest_for_the_right_sensor(void) {
    char path[] = "/tmp/vuon_sqlite_samples_XXXXXX";
    int fd = mkstemp(path);
    sensor_t sensor, reopened;
    sensor_sample_t latest;

    ASSERT_TRUE(fd >= 0);
    close(fd);
    ASSERT_EQ_INT(0, sensor_init(&sensor, 600));
    ASSERT_EQ_INT(0, sensor_set_interval(&sensor, 1, 600));
    ASSERT_EQ_INT(2, sensor_tick(&sensor, 720));
    ASSERT_EQ_INT(0, sqlite_samples_save(path, "S01", &sensor, sensor.count));
    ASSERT_EQ_INT(0, sensor_init(&reopened, 900));
    ASSERT_EQ_INT(0, sqlite_samples_load(path, "S02", &reopened));
    ASSERT_EQ_INT(1, sqlite_samples_load(path, "S01", &reopened));
    ASSERT_EQ_INT(3, reopened.count);
    ASSERT_EQ_INT(0, sensor_latest(&reopened, &latest));
    ASSERT_EQ_INT(720, latest.ts);
    ASSERT_TRUE(reopened.moisture < 60.0);
    unlink(path);
}

int main(void) {
    RUN_TEST(test_catalog_survives_failed_save);
    RUN_TEST(test_device_settings_are_isolated);
    RUN_TEST(test_samples_restore_latest_for_the_right_sensor);
    return MT_SUMMARY();
}
