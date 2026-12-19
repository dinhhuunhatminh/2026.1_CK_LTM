#include "device.h"
#include "minitest.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define T0 1700000000000LL
static device_t dev;
static device_config_t cfg;
static char root[128], token[17], out[DEVICE_REPLY_MAX];
static int setup(void) {
    strcpy(root, "/tmp/pump_device_XXXXXX");
    if (!mkdtemp(root)) return -1;
    memset(&cfg, 0, sizeof cfg);
    cfg.type = DEV_PUMP; cfg.timescale = 1;
    strcpy(cfg.id, "P01"); strcpy(cfg.password, "1234");
    snprintf(cfg.state_dir, sizeof cfg.state_dir, "%s/state", root);
    snprintf(cfg.log_dir, sizeof cfg.log_dir, "%s/log", root);
    if (device_init(&dev, &cfg, T0, NULL, 0) != 0) return -1;
    device_handle_line(&dev, "CONNECT app 1234", T0, out, sizeof out);
    memcpy(token, out + 7, 16); token[16] = 0;
    return 0;
}
static void cleanup(void) {
    char path[300];
    snprintf(path, sizeof path, "%s/P01.state", cfg.state_dir); unlink(path);
    snprintf(path, sizeof path, "%s/P01.log", cfg.log_dir); unlink(path);
    rmdir(cfg.state_dir); rmdir(cfg.log_dir); rmdir(root);
}
static int ask(const char *command) {
    char line[512]; snprintf(line, sizeof line, "%s %s", token, command);
    if (device_handle_line(&dev, line, T0, out, sizeof out) < 0) return -1;
    return atoi(out);
}

static void test_parameters_restart_and_secret_redaction(void) {
    device_t restarted;
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(100, ask("SET HMAX 95"));
    ASSERT_EQ_INT(100, ask("SET HMIN 80"));
    ASSERT_EQ_INT(100, ask("SET VOLUME 1.25"));
    ASSERT_EQ_INT(100, ask("SET SCHEDULE 00:00,23:59"));
    ASSERT_EQ_INT(100, ask("SET SENSOR 127.0.0.1 7001 secret_pass"));
    ASSERT_EQ_INT(100, ask("PARAMS"));
    ASSERT_TRUE(strstr(out, "SENSOR=127.0.0.1:7001") != NULL);
    ASSERT_TRUE(strstr(out, "secret_pass") == NULL);
    ASSERT_TRUE(strstr(out, "PUMP_APP_ID") == NULL);
    ASSERT_EQ_INT(150, ask("LOG 20"));
    ASSERT_TRUE(strstr(out, "secret_pass") == NULL);
    ASSERT_EQ_INT(0, device_init(&restarted, &cfg, T0, NULL, 0));
    ASSERT_NEAR(80, restarted.pump.hmin, 1e-9);
    ASSERT_NEAR(95, restarted.pump.hmax, 1e-9);
    ASSERT_NEAR(1.25, restarted.pump.volume, 1e-9);
    ASSERT_EQ_INT(2, restarted.pump.schedule_count);
    ASSERT_STR_EQ("secret_pass", restarted.pump_link.password);
    ASSERT_STR_EQ(dev.pump_link.app_id, restarted.pump_link.app_id);
    cleanup();
}

static void test_validation_power_and_unconfigured_sensor(void) {
    ASSERT_EQ_INT(0, setup());
    const char *bad[] = {"SET HMIN 70", "SET HMAX 30", "SET VOLUME -1",
        "SET SCHEDULE 06:00,", "SET SENSOR localhost 7001 1234",
        "SET SENSOR 0.0.0.0 7001 1234", "SET SENSOR 127.0.0.1 0 1234",
        "SET SENSOR 127.0.0.1 7001 abc", "PUMP 0", "PUMP nan", "PUMP 1000001"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) ASSERT_EQ_INT(202, ask(bad[i]));
    ASSERT_EQ_INT(999, ask("PUMP 2"));
    ASSERT_NEAR(0, dev.pump.total_liters, 1e-9);
    ASSERT_EQ_INT(100, ask("POWER OFF"));
    ASSERT_EQ_INT(204, ask("PUMP 2"));
    ASSERT_EQ_INT(204, ask("SET VOLUME 1"));
    ASSERT_EQ_INT(0, device_tick(&dev, T0 + 1000000));
    ASSERT_EQ_INT(100, ask("STATUS"));
    ASSERT_TRUE(strstr(out, "power=OFF") != NULL);
    ASSERT_EQ_INT(100, ask("PARAMS"));
    ASSERT_EQ_INT(100, ask("POWER ON"));
    ASSERT_EQ_INT(0, device_tick(&dev, T0 + 1000000));
    cleanup();
}

static void test_save_failure_rolls_back_all_configuration(void) {
    char saved[DEVICE_PATH_MAX];
    ASSERT_EQ_INT(0, setup());
    strcpy(saved, dev.state_dir);
    snprintf(dev.state_dir, sizeof dev.state_dir, "%s/state/P01.state/child", root);
    ASSERT_EQ_INT(999, ask("SET VOLUME 3"));
    ASSERT_NEAR(2, dev.pump.volume, 1e-9);
    ASSERT_STR_EQ("2", store_get(&dev.store, "VOLUME"));
    ASSERT_EQ_INT(999, ask("SET SENSOR 127.0.0.1 7001 secret_pass"));
    ASSERT_EQ_INT(0, dev.pump_link.port);
    strcpy(dev.state_dir, saved);
    cleanup();
}

static void test_corrupt_and_legacy_state(void) {
    device_t restarted;
    ASSERT_EQ_INT(0, setup());
    store_init(&dev.store); store_set_password(&dev.store, "1234");
    store_save(&dev.store, cfg.state_dir, cfg.id);
    ASSERT_EQ_INT(0, device_init(&restarted, &cfg, T0, NULL, 0));
    const char *keys[] = {"HMIN", "HMAX", "VOLUME", "SCHEDULE", "PUMP_APP_ID", "SENSOR"};
    const char *bad[] = {"80", "10", "0", "25:00", "broken", "127.0.0.1 7001"};
    for (int i = 0; i < 6; i++) {
        store_t s = restarted.store;
        store_set(&s, keys[i], bad[i]); store_save(&s, cfg.state_dir, cfg.id);
        ASSERT_EQ_INT(-2, device_init(&dev, &cfg, T0, NULL, 0));
    }
    cleanup();
}

int main(void) {
    RUN_TEST(test_parameters_restart_and_secret_redaction);
    RUN_TEST(test_validation_power_and_unconfigured_sensor);
    RUN_TEST(test_save_failure_rolls_back_all_configuration);
    RUN_TEST(test_corrupt_and_legacy_state);
    return MT_SUMMARY();
}
