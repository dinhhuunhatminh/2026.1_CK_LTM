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
    strcpy(root, "/tmp/fert_device_XXXXXX");
    if (!mkdtemp(root)) return -1;
    memset(&cfg, 0, sizeof cfg);
    cfg.type = DEV_FERT; cfg.timescale = 1;
    strcpy(cfg.id, "F01"); strcpy(cfg.password, "1234");
    snprintf(cfg.state_dir, sizeof cfg.state_dir, "%s/state", root);
    snprintf(cfg.log_dir, sizeof cfg.log_dir, "%s/log", root);
    if (device_init(&dev, &cfg, T0, NULL, 0) != 0) return -1;
    device_handle_line(&dev, "CONNECT app 1234", T0, out, sizeof out);
    memcpy(token, out + 7, 16); token[16] = 0;
    return 0;
}
static void cleanup(void) {
    char path[300];
    snprintf(path, sizeof path, "%s/F01.state", cfg.state_dir); unlink(path);
    snprintf(path, sizeof path, "%s/F01.log", cfg.log_dir); unlink(path);
    rmdir(cfg.state_dir); rmdir(cfg.log_dir); rmdir(root);
}
static int ask(const char *command) {
    char line[512]; snprintf(line, sizeof line, "%s %s", token, command);
    if (device_handle_line(&dev, line, T0, out, sizeof out) < 0) return -1;
    return atoi(out);
}

static void test_config_restart_and_secrets(void) {
    device_t restarted;
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(100, ask("SET NMIN 70"));
    ASSERT_EQ_INT(100, ask("SET PMIN 60"));
    ASSERT_EQ_INT(100, ask("SET KMIN 40"));
    ASSERT_EQ_INT(100, ask("SET CONC 12"));
    ASSERT_EQ_INT(100, ask("SET VOLUME 2.5"));
    ASSERT_EQ_INT(100, ask("SET NPK_RATIO 2:1:3"));
    ASSERT_EQ_INT(100, ask("SET SENSOR 127.0.0.1 7001 sensor_secret"));
    ASSERT_EQ_INT(100, ask("PARAMS"));
    ASSERT_TRUE(strstr(out, "SENSOR=127.0.0.1:7001") != NULL);
    ASSERT_TRUE(strstr(out, "sensor_secret") == NULL);
    ASSERT_TRUE(strstr(out, "FERT_APP_ID") == NULL);
    ASSERT_EQ_INT(150, ask("LOG 20"));
    ASSERT_TRUE(strstr(out, "sensor_secret") == NULL);
    ASSERT_EQ_INT(0, device_init(&restarted, &cfg, T0, NULL, 0));
    ASSERT_NEAR(70, restarted.fert.nmin, 1e-9);
    ASSERT_NEAR(60, restarted.fert.pmin, 1e-9);
    ASSERT_NEAR(40, restarted.fert.kmin, 1e-9);
    ASSERT_NEAR(12, restarted.fert.conc, 1e-9);
    ASSERT_NEAR(2.5, restarted.fert.volume, 1e-9);
    ASSERT_NEAR(3, restarted.fert.ratio_k, 1e-9);
    ASSERT_STR_EQ(dev.fert_link.app_id, restarted.fert_link.app_id);
    ASSERT_STR_EQ("sensor_secret", restarted.fert_link.password);
    cleanup();
}

static void test_validation_power_and_unconfigured(void) {
    ASSERT_EQ_INT(0, setup());
    const char *bad[] = {"SET NMIN 101", "SET PMIN -1", "SET KMIN nan", "SET CONC 0",
        "SET VOLUME 0", "SET NPK_RATIO 0:0:0", "SET SENSOR localhost 7001 1234",
        "SET SENSOR 127.0.0.1 0 1234", "SET SENSOR 127.0.0.1 7001 abc"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) ASSERT_EQ_INT(202, ask(bad[i]));
    ASSERT_EQ_INT(999, ask("FERTILIZE"));
    ASSERT_EQ_INT(0, dev.fert.has_fertilized);
    ASSERT_EQ_INT(100, ask("POWER OFF"));
    ASSERT_EQ_INT(204, ask("FERTILIZE"));
    ASSERT_EQ_INT(204, ask("SET VOLUME 1"));
    ASSERT_EQ_INT(0, device_tick(&dev, T0 + 1000000));
    ASSERT_EQ_INT(100, ask("STATUS"));
    ASSERT_TRUE(strstr(out, "power=OFF") != NULL);
    ASSERT_TRUE(strstr(out, "last_attempt=-1") != NULL);
    ASSERT_EQ_INT(100, ask("PARAMS"));
    ASSERT_EQ_INT(100, ask("POWER ON"));
    ASSERT_EQ_INT(0, device_tick(&dev, T0 + 1000000));
    dev.fert.has_fertilized = 1; dev.fert.last_fert_sec = INT64_MAX;
    ASSERT_EQ_INT(999, ask("FERTILIZE"));
    cleanup();
}

static void test_save_failure_rollback(void) {
    char saved[DEVICE_PATH_MAX];
    ASSERT_EQ_INT(0, setup());
    strcpy(saved, dev.state_dir);
    snprintf(dev.state_dir, sizeof dev.state_dir, "%s/state/F01.state/child", root);
    ASSERT_EQ_INT(999, ask("SET CONC 12"));
    ASSERT_NEAR(5, dev.fert.conc, 1e-9);
    ASSERT_STR_EQ("5", store_get(&dev.store, "CONC"));
    ASSERT_EQ_INT(999, ask("SET SENSOR 127.0.0.1 7001 sensor_secret"));
    ASSERT_EQ_INT(0, dev.fert_link.port);
    strcpy(dev.state_dir, saved);
    cleanup();
}

static void test_corrupt_and_legacy_state(void) {
    device_t restarted;
    ASSERT_EQ_INT(0, setup());
    store_init(&dev.store); store_set_password(&dev.store, "1234");
    ASSERT_EQ_INT(0, store_save(&dev.store, cfg.state_dir, cfg.id));
    ASSERT_EQ_INT(0, device_init(&restarted, &cfg, T0, NULL, 0));
    const char *keys[] = {"NMIN", "PMIN", "KMIN", "CONC", "VOLUME", "NPK_RATIO", "FERT_APP_ID", "SENSOR"};
    const char *bad[] = {"101", "nan", "-1", "0", "0", "1:2", "broken", "127.0.0.1 7001"};
    for (int i = 0; i < 8; i++) {
        store_t s = restarted.store;
        store_set(&s, keys[i], bad[i]); store_save(&s, cfg.state_dir, cfg.id);
        ASSERT_EQ_INT(-2, device_init(&dev, &cfg, T0, NULL, 0));
    }
    cleanup();
}

int main(void) {
    RUN_TEST(test_config_restart_and_secrets); cleanup();
    RUN_TEST(test_validation_power_and_unconfigured); cleanup();
    RUN_TEST(test_save_failure_rollback); cleanup();
    RUN_TEST(test_corrupt_and_legacy_state); cleanup();
    return MT_SUMMARY();
}
