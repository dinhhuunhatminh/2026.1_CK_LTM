#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "device.h"
#include "minitest.h"

#define T0 1700000000000LL
static device_t dev;
static device_config_t cfg;
static char root[128], token[17], output[DEVICE_REPLY_MAX];

static int setup(void) {
    strcpy(root, "/tmp/sensor_device_XXXXXX");
    if (!mkdtemp(root)) return -1;
    memset(&cfg, 0, sizeof cfg);
    cfg.type = DEV_SENSOR;
    strcpy(cfg.id, "S01");
    strcpy(cfg.password, "1234");
    snprintf(cfg.state_dir, sizeof cfg.state_dir, "%s/state", root);
    snprintf(cfg.log_dir, sizeof cfg.log_dir, "%s/log", root);
    cfg.timescale = 1;
    if (device_init(&dev, &cfg, T0, NULL, 0) != 0) return -1;
    device_handle_line(&dev, "CONNECT app1 1234", T0, output, sizeof output);
    memcpy(token, output + 7, 16);
    token[16] = 0;
    return 0;
}

static void cleanup(void) {
    char path[300];
    snprintf(path, sizeof path, "%s/S01.state", cfg.state_dir); unlink(path);
    snprintf(path, sizeof path, "%s/S01.log", cfg.log_dir); unlink(path);
    rmdir(cfg.state_dir); rmdir(cfg.log_dir); rmdir(root);
}

static int ask_at(const char *cmd, int64_t sec) {
    char line[512];
    snprintf(line, sizeof line, "%s %s", token, cmd);
    if (device_handle_line(&dev, line, T0 + sec * 1000, output, sizeof output) < 0) return -1;
    return atoi(output);
}

static void test_sensor_commands_and_sample_log(void) {
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(100, ask_at("PARAMS", 0));
    ASSERT_STR_EQ("100 OK INTERVAL=5\n", output);
    ASSERT_EQ_INT(100, ask_at("DATA", 0));
    ASSERT_TRUE(strstr(output, "moisture=60.000 N=50.000 P=50.000 K=50.000") != NULL);
    ASSERT_EQ_INT(100, ask_at("FEED WATER 2", 0));
    ASSERT_EQ_INT(100, ask_at("FEED NPK 1 2 3", 0));
    ASSERT_EQ_INT(100, ask_at("SET INTERVAL 1", 0));
    ASSERT_EQ_INT(1, device_tick(&dev, T0 + 60000));
    ASSERT_EQ_INT(100, ask_at("DATA", 60));
    ASSERT_TRUE(strstr(output, "moisture=75.992 N=50.997 P=51.997 K=52.997") != NULL);
    ASSERT_EQ_INT(150, ask_at("HISTORY", 60));
    ASSERT_TRUE(strstr(output, "150 HISTORY 2\n") == output);
    ASSERT_EQ_INT(150, ask_at("HISTORY 1", 60));
    ASSERT_TRUE(strstr(output, "150 HISTORY 1\n") == output);
    ASSERT_EQ_INT(100, ask_at("STATUS", 60));
    ASSERT_TRUE(strstr(output, "power=ON ts=") != NULL);
    ASSERT_EQ_INT(150, ask_at("LOG 20", 60));
    ASSERT_TRUE(strstr(output, "AUTO sample moisture=") != NULL);
    ASSERT_TRUE(strstr(output, "CMD app=app1 FEED WATER 2") != NULL);
    ASSERT_TRUE(strstr(output, "CMD app=app1 FEED NPK 1 2 3") != NULL);
    ASSERT_TRUE(strstr(output, "CMD app=app1 SET INTERVAL 1") != NULL);
    cleanup();
}

static void test_power_pause_and_resume(void) {
    sensor_sample_t s;
    ASSERT_EQ_INT(0, setup());
    ask_at("SET INTERVAL 1", 0);
    ask_at("POWER OFF", 30);
    ASSERT_EQ_INT(0, device_tick(&dev, T0 + 3600000));
    ASSERT_EQ_INT(204, ask_at("DATA", 3600));
    ASSERT_EQ_INT(204, ask_at("HISTORY", 3600));
    ASSERT_EQ_INT(204, ask_at("SET INTERVAL 2", 3600));
    ASSERT_EQ_INT(204, ask_at("FEED WATER 2", 3600));
    ASSERT_EQ_INT(100, ask_at("STATUS", 3600));
    ASSERT_TRUE(strstr(output, "power=OFF") != NULL);
    ASSERT_EQ_INT(100, ask_at("PARAMS", 3600));
    ASSERT_EQ_INT(100, ask_at("POWER ON", 3600));
    ASSERT_EQ_INT(1, dev.sensor.count);
    ASSERT_EQ_INT(0, device_tick(&dev, T0 + 3659000));
    ASSERT_EQ_INT(1, device_tick(&dev, T0 + 3660000));
    sensor_latest(&dev.sensor, &s);
    ASSERT_EQ_INT(T0 / 1000 + 3660, s.ts);
    ASSERT_NEAR(60 - 0.5 * 90 / 3600, s.moisture, 1e-8);
    ask_at("POWER ON", 3661); /* ON khi đang bật không đặt lại lịch */
    ASSERT_EQ_INT(1, device_tick(&dev, T0 + 3720000));
    cleanup();
}

static void test_interval_persistence_and_legacy_state(void) {
    device_t restarted;
    char error[256];
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(100, ask_at("SET INTERVAL 1440", 0));
    ASSERT_EQ_INT(0, device_init(&restarted, &cfg, T0, error, sizeof error));
    ASSERT_EQ_INT(1440, restarted.sensor.interval_min);
    ASSERT_STR_EQ("1440", store_get(&restarted.store, "INTERVAL"));
    /* File trạng thái từ tuần 2 chỉ có mật khẩu vẫn dùng được. */
    store_init(&dev.store); store_set_password(&dev.store, "1234");
    ASSERT_EQ_INT(0, store_save(&dev.store, cfg.state_dir, cfg.id));
    ASSERT_EQ_INT(0, device_init(&restarted, &cfg, T0, error, sizeof error));
    ASSERT_EQ_INT(5, restarted.sensor.interval_min);
    const char *invalid[] = {"0", "1441", "abc", "nan", ""};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; i++) {
        store_set(&dev.store, "INTERVAL", invalid[i]);
        store_save(&dev.store, cfg.state_dir, cfg.id);
        ASSERT_EQ_INT(-2, device_init(&restarted, &cfg, T0, error, sizeof error));
        ASSERT_TRUE(strstr(error, "INTERVAL") != NULL);
    }
    cleanup();
}

static void test_invalid_args_and_save_rollback(void) {
    ASSERT_EQ_INT(0, setup());
    const char *bad[] = {"SET INTERVAL 0", "SET INTERVAL 1441", "SET INTERVAL nan",
        "FEED WATER -1", "FEED WATER nan", "FEED WATER inf", "FEED NPK 1 -1 1",
        "FEED NPK 1 1 nan", "FEED NPK inf 1 1", "HISTORY 0"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
        ASSERT_EQ_INT(202, ask_at(bad[i], 0));
    ASSERT_EQ_INT(5, dev.sensor.interval_min);
    ASSERT_NEAR(60, dev.sensor.moisture, 1e-9);
    char saved_dir[DEVICE_PATH_MAX];
    strcpy(saved_dir, dev.state_dir);
    snprintf(dev.state_dir, sizeof dev.state_dir, "%s/state/S01.state/child", root);
    ASSERT_EQ_INT(999, ask_at("SET INTERVAL 1", 0));
    ASSERT_EQ_INT(5, dev.sensor.interval_min);
    ASSERT_STR_EQ("5", store_get(&dev.store, "INTERVAL"));
    strcpy(dev.state_dir, saved_dir);
    ASSERT_EQ_INT(0, device_tick(NULL, T0));
    ASSERT_EQ_INT(0, device_tick(&dev, T0 - 1000));
    cleanup();
}

static void test_history_limit_and_small_output(void) {
    char line[128], tiny[8];
    ASSERT_EQ_INT(0, setup());
    ask_at("SET INTERVAL 1", 0);
    ASSERT_EQ_INT(256, device_tick(&dev, T0 + 60000000));
    ASSERT_EQ_INT(150, ask_at("HISTORY 10000", 60000));
    ASSERT_TRUE(strstr(output, "150 HISTORY 100\n") == output);
    int lines = 0, len = 0;
    for (const char *p = output; *p; p++) {
        if (*p == '\n') { ASSERT_TRUE(len <= 512); lines++; len = 0; }
        else len++;
    }
    ASSERT_EQ_INT(101, lines);
    snprintf(line, sizeof line, "%s HISTORY", token);
    ASSERT_EQ_INT(-1, device_handle_line(&dev, line, T0 + 60000000, tiny, sizeof tiny));
    ASSERT_EQ_INT(-1, device_handle_line(&dev, line, T0 + 60000000, output, 30));
    cleanup();
}

static void test_poll_deadlines(void) {
    ASSERT_EQ_INT(0, setup());
    dev.clock.timescale = 600;
    ASSERT_EQ_INT(500, device_poll_timeout(&dev, T0, -1));
    ASSERT_EQ_INT(100, device_poll_timeout(&dev, T0, 100));
    ASSERT_EQ_INT(0, device_poll_timeout(&dev, T0, 0));
    ASSERT_EQ_INT(0, device_poll_timeout(&dev, T0 + 500, 1000));
    ASSERT_EQ_INT(1, device_poll_timeout(&dev, T0 + 499, 1000));
    dev.power = 0;
    ASSERT_EQ_INT(1000, device_poll_timeout(&dev, T0, -1));
    ASSERT_EQ_INT(1000, device_poll_timeout(NULL, T0, 2000));
    cleanup();
}

int main(void) {
    RUN_TEST(test_sensor_commands_and_sample_log);
    RUN_TEST(test_power_pause_and_resume);
    RUN_TEST(test_interval_persistence_and_legacy_state);
    RUN_TEST(test_invalid_args_and_save_rollback);
    RUN_TEST(test_history_limit_and_small_output);
    RUN_TEST(test_poll_deadlines);
    return MT_SUMMARY();
}
