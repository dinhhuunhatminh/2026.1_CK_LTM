#include "device.h"
#include "minitest.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static device_t dev;
static device_config_t cfg;
static char root[128], token[17], out[DEVICE_REPLY_MAX];
static int64_t now_ms;
static int setup(void) {
    strcpy(root, "/tmp/light_device_XXXXXX");
    if (!mkdtemp(root)) return -1;
    memset(&cfg, 0, sizeof cfg); cfg.type = DEV_LIGHT; cfg.timescale = 1;
    strcpy(cfg.id, "L01"); strcpy(cfg.password, "1234");
    snprintf(cfg.state_dir, sizeof cfg.state_dir, "%s/state", root);
    snprintf(cfg.log_dir, sizeof cfg.log_dir, "%s/log", root);
    now_ms = 0;
    if (device_init(&dev, &cfg, now_ms, NULL, 0) != 0) return -1;
    device_handle_line(&dev, "CONNECT app 1234", now_ms, out, sizeof out);
    memcpy(token, out + 7, 16); token[16] = 0;
    return 0;
}
static void cleanup(void) {
    char path[300];
    snprintf(path, sizeof path, "%s/L01.state", cfg.state_dir); unlink(path);
    snprintf(path, sizeof path, "%s/L01.log", cfg.log_dir); unlink(path);
    rmdir(cfg.state_dir); rmdir(cfg.log_dir); rmdir(root);
}
static int ask(const char *command) {
    char line[512]; snprintf(line, sizeof line, "%s %s", token, command);
    if (device_handle_line(&dev, line, now_ms, out, sizeof out) < 0) return -1;
    return atoi(out);
}

static void test_parameters_restart_and_override_reset(void) {
    device_t restarted;
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(100, ask("SET WATT 175.5"));
    ASSERT_EQ_INT(100, ask("SET SCHEDULE 22:00-02:00,06:00-10:00"));
    ASSERT_EQ_INT(1, dev.light.on); /* 00:00 thuộc khung qua nửa đêm */
    ASSERT_EQ_INT(100, ask("LIGHT OFF"));
    ASSERT_EQ_INT(100, ask("PARAMS"));
    ASSERT_TRUE(strstr(out, "WATT=175.5") != NULL);
    ASSERT_TRUE(strstr(out, "SCHEDULE=22:00-02:00,06:00-10:00") != NULL);
    ASSERT_EQ_INT(0, device_init(&restarted, &cfg, 0, NULL, 0));
    ASSERT_NEAR(175.5, restarted.light.watt, 1e-9);
    ASSERT_EQ_INT(2, restarted.light.count);
    ASSERT_EQ_INT(0, restarted.light.override_active);
    ASSERT_EQ_INT(1, restarted.light.on);
    ASSERT_EQ_INT(150, ask("LOG 20"));
    ASSERT_TRUE(strstr(out, "SET WATT 175.5") != NULL);
    ASSERT_TRUE(strstr(out, "LIGHT OFF until=7200") != NULL);
}

static void test_schedule_override_and_power(void) {
    ASSERT_EQ_INT(0, setup());
    now_ms = 21600000;
    ASSERT_EQ_INT(1, device_tick(&dev, now_ms));
    ASSERT_EQ_INT(100, ask("STATUS"));
    ASSERT_TRUE(strstr(out, "power=ON light=ON watt=100.000 override=OFF") != NULL);
    ASSERT_EQ_INT(100, ask("LIGHT OFF"));
    ASSERT_EQ_INT(1, dev.light.override_active);
    ASSERT_EQ_INT(100, ask("POWER ON")); /* nguồn không đổi: giữ override */
    ASSERT_EQ_INT(1, dev.light.override_active);
    now_ms = 35999000;
    ASSERT_EQ_INT(0, device_tick(&dev, now_ms));
    ASSERT_EQ_INT(0, dev.light.on);
    now_ms = 36000000;
    ASSERT_EQ_INT(0, device_tick(&dev, now_ms));
    ASSERT_EQ_INT(0, dev.light.override_active);
    ASSERT_EQ_INT(100, ask("LIGHT ON"));
    ASSERT_EQ_INT(100, ask("POWER OFF"));
    ASSERT_EQ_INT(0, dev.light.on); ASSERT_EQ_INT(0, dev.light.override_active);
    ASSERT_EQ_INT(204, ask("LIGHT ON"));
    ASSERT_EQ_INT(204, ask("SET WATT 50"));
    ASSERT_EQ_INT(100, ask("STATUS"));
    ASSERT_TRUE(strstr(out, "power=OFF light=OFF") != NULL);
    now_ms = (86400LL + 21600) * 1000;
    ASSERT_EQ_INT(0, device_tick(&dev, now_ms));
    ASSERT_EQ_INT(100, ask("POWER ON"));
    ASSERT_EQ_INT(1, dev.light.on);
    ASSERT_EQ_INT(150, ask("LOG 100"));
    ASSERT_TRUE(strstr(out, "AUTO light=ON") != NULL);
    ASSERT_TRUE(strstr(out, "power light=OFF") != NULL);
}

static void test_validation_and_save_failure_rollback(void) {
    ASSERT_EQ_INT(0, setup());
    const char *bad[] = {"SET WATT -1", "SET WATT 401", "SET WATT nan", "SET SCHEDULE 06:00-06:00",
        "SET SCHEDULE 24:00-01:00", "SET SCHEDULE 06:00-10:00,", "LIGHT INVALID"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) ASSERT_EQ_INT(202, ask(bad[i]));
    ASSERT_EQ_INT(203, ask("FERTILIZE"));
    ASSERT_EQ_INT(100, ask("LIGHT ON"));
    char saved[DEVICE_PATH_MAX]; strcpy(saved, dev.state_dir);
    snprintf(dev.state_dir, sizeof dev.state_dir, "%s/state/L01.state/child", root);
    ASSERT_EQ_INT(999, ask("SET WATT 50"));
    ASSERT_NEAR(100, dev.light.watt, 1e-9);
    ASSERT_STR_EQ("100", store_get(&dev.store, "WATT"));
    ASSERT_EQ_INT(999, ask("SET SCHEDULE NONE"));
    ASSERT_EQ_INT(1, dev.light.override_active);
    ASSERT_STR_EQ("06:00-10:00", store_get(&dev.store, "SCHEDULE"));
    strcpy(dev.state_dir, saved);
    ASSERT_EQ_INT(100, ask("SET WATT 0"));
    ASSERT_EQ_INT(1, dev.light.on); /* trạng thái bật với công suất 0 là hợp lệ */
    ASSERT_EQ_INT(100, ask("SET SCHEDULE NONE"));
    ASSERT_EQ_INT(0, dev.light.on); ASSERT_EQ_INT(0, dev.light.override_active);
    ASSERT_EQ_INT(100, ask("LIGHT ON"));
    ASSERT_EQ_INT(-1, dev.light.override_until_sec);
    dev.light.last_sec = INT64_MAX;
    ASSERT_EQ_INT(999, ask("LIGHT OFF"));
    ASSERT_EQ_INT(202, ask("SET WATT 5"));
}

static void test_poll_timeout_and_corrupt_legacy_state(void) {
    device_t restarted;
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(1000, device_poll_timeout(&dev, 0, 5000));
    ASSERT_EQ_INT(100, device_poll_timeout(&dev, 0, 100));
    dev.clock.timescale = 600;
    ASSERT_EQ_INT(1, device_poll_timeout(&dev, 35999, 1000)); /* 0.6 giây giả lập tới 06:00 */
    dev.clock.timescale = 1;
    store_init(&dev.store); store_set_password(&dev.store, "1234");
    ASSERT_EQ_INT(0, store_save(&dev.store, cfg.state_dir, cfg.id));
    ASSERT_EQ_INT(0, device_init(&restarted, &cfg, 0, NULL, 0));
    ASSERT_NEAR(100, restarted.light.watt, 1e-9);
    const char *keys[] = {"WATT", "SCHEDULE"};
    const char *bad[] = {"401", "06:00-06:00"};
    for (int i = 0; i < 2; i++) {
        store_t s = restarted.store;
        store_set(&s, keys[i], bad[i]); store_save(&s, cfg.state_dir, cfg.id);
        ASSERT_EQ_INT(-2, device_init(&dev, &cfg, 0, NULL, 0));
    }
}

int main(void) {
    RUN_TEST(test_parameters_restart_and_override_reset); cleanup();
    RUN_TEST(test_schedule_override_and_power); cleanup();
    RUN_TEST(test_validation_and_save_failure_rollback); cleanup();
    RUN_TEST(test_poll_timeout_and_corrupt_legacy_state); cleanup();
    return MT_SUMMARY();
}
