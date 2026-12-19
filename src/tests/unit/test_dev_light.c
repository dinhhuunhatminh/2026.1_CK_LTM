#include "device_types.h"
#include "minitest.h"
#include <string.h>

static void test_defaults_and_daily_edges(void) {
    light_t l; light_init(NULL); light_init(&l);
    ASSERT_NEAR(100, l.watt, 1e-9);
    ASSERT_EQ_INT(0, light_tick(&l, 21599));
    ASSERT_EQ_INT(1, light_tick(&l, 21600)); ASSERT_EQ_INT(1, l.on);
    ASSERT_EQ_INT(0, light_tick(&l, 35999));
    ASSERT_EQ_INT(1, light_tick(&l, 36000)); ASSERT_EQ_INT(0, l.on);
    ASSERT_EQ_INT(1, light_tick(&l, 86400 + 21600));
    ASSERT_EQ_INT(86400 + 36000, light_next_boundary(&l, 86400 + 21600));
    ASSERT_EQ_INT(-1, light_tick(&l, 0));
    ASSERT_EQ_INT(1, l.on);
    ASSERT_EQ_INT(-1, light_tick(NULL, 0));
    ASSERT_EQ_INT(-1, light_tick(&l, -1));
    ASSERT_EQ_INT(0, light_scheduled_on(NULL, 0));
    ASSERT_EQ_INT(0, light_scheduled_on(&l, -1));
    ASSERT_EQ_INT(-1, light_next_boundary(NULL, 0));
    ASSERT_EQ_INT(-1, light_next_boundary(&l, -1));
    ASSERT_EQ_INT(-1, light_next_boundary(&l, INT64_MAX));
}

static void test_overnight_overlap_and_jump(void) {
    light_t l; light_init(&l);
    ASSERT_EQ_INT(0, light_set(&l, "SCHEDULE", "22:00-02:00,01:00-03:00,06:00-10:00"));
    ASSERT_EQ_INT(1, light_scheduled_on(&l, 0));
    ASSERT_EQ_INT(1, light_scheduled_on(&l, 2 * 3600));
    ASSERT_EQ_INT(0, light_scheduled_on(&l, 3 * 3600));
    ASSERT_EQ_INT(0, light_scheduled_on(&l, 22 * 3600 - 1));
    ASSERT_EQ_INT(1, light_scheduled_on(&l, 22 * 3600));
    ASSERT_EQ_INT(1, light_tick(&l, 22 * 3600));
    ASSERT_EQ_INT(0, light_tick(&l, 86400 + 2 * 3600));
    ASSERT_EQ_INT(1, light_tick(&l, 7 * 86400 + 12 * 3600));
    ASSERT_EQ_INT(0, l.on); /* nhảy nhiều ngày chỉ áp dụng trạng thái đích */
    ASSERT_EQ_INT(0, light_set(&l, "SCHEDULE", "NONE"));
    ASSERT_EQ_INT(0, light_scheduled_on(&l, 0));
    ASSERT_EQ_INT(-1, light_next_boundary(&l, 0));
}

static void test_override_expiry_and_schedule_change(void) {
    light_t l; light_init(&l);
    ASSERT_EQ_INT(0, light_manual(&l, 21599, 0));
    ASSERT_EQ_INT(21600, l.override_until_sec);
    ASSERT_EQ_INT(1, light_tick(&l, 21600)); ASSERT_EQ_INT(0, l.override_active);
    ASSERT_EQ_INT(0, light_manual(&l, 21600, 0)); /* ngay mốc: giữ tới mốc sau */
    ASSERT_EQ_INT(36000, l.override_until_sec);
    ASSERT_EQ_INT(0, light_tick(&l, 35999)); ASSERT_EQ_INT(0, l.on);
    ASSERT_EQ_INT(0, light_set(&l, "WATT", "0"));
    ASSERT_EQ_INT(1, l.override_active);
    ASSERT_EQ_INT(0, light_tick(&l, 36000)); ASSERT_EQ_INT(0, l.override_active);
    ASSERT_EQ_INT(0, light_manual(&l, 36000, 1));
    ASSERT_EQ_INT(1, light_tick(&l, 3 * 86400 + 12 * 3600));
    ASSERT_EQ_INT(0, l.override_active); ASSERT_EQ_INT(0, l.on);
    ASSERT_EQ_INT(0, light_set(&l, "SCHEDULE", "NONE"));
    ASSERT_EQ_INT(0, light_manual(&l, 4 * 86400, 1));
    ASSERT_EQ_INT(-1, l.override_until_sec);
    ASSERT_EQ_INT(0, light_tick(&l, 10 * 86400)); ASSERT_EQ_INT(1, l.on);
    ASSERT_EQ_INT(0, light_set(&l, "SCHEDULE", "01:00-02:00"));
    ASSERT_EQ_INT(0, l.override_active);
    ASSERT_EQ_INT(1, light_tick(&l, 10 * 86400)); ASSERT_EQ_INT(0, l.on);
}

static void test_invalid_config_is_atomic_and_window_limit(void) {
    light_t l, before; light_init(&l); before = l;
    const char *bad[] = {"", "6:00-10:00", "24:00-01:00", "01:60-02:00",
        "01:00-24:00", "06:00-06:00", "06:00/10:00", "06:00-10:00,",
        "06:00-10:00;12:00-14:00", "06:00-10:00,06:00-10:00"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        ASSERT_EQ_INT(-1, light_set(&l, "SCHEDULE", bad[i]));
        ASSERT_EQ_INT(0, memcmp(&before, &l, sizeof l));
    }
    const char *watts[] = {"-1", "401", "nan", "inf", "abc", "1x"};
    for (size_t i = 0; i < sizeof watts / sizeof watts[0]; i++) {
        ASSERT_EQ_INT(-1, light_set(&l, "WATT", watts[i]));
        ASSERT_EQ_INT(0, memcmp(&before, &l, sizeof l));
    }
    ASSERT_EQ_INT(-1, light_set(NULL, "WATT", "1"));
    ASSERT_EQ_INT(-1, light_set(&l, NULL, "1"));
    ASSERT_EQ_INT(-1, light_set(&l, "WATT", NULL));
    ASSERT_EQ_INT(-1, light_set(&l, "HMIN", "1"));
    ASSERT_EQ_INT(-1, light_manual(NULL, 0, 1));
    ASSERT_EQ_INT(-1, light_manual(&l, -1, 1));
    ASSERT_EQ_INT(-1, light_manual(&l, 0, 2));
    ASSERT_EQ_INT(0, light_manual(&l, 10, 1)); before = l;
    ASSERT_EQ_INT(-1, light_manual(&l, 9, 0));
    ASSERT_EQ_INT(0, memcmp(&before, &l, sizeof l));
    const char *eight = "00:00-01:00,02:00-03:00,04:00-05:00,06:00-07:00,08:00-09:00,10:00-11:00,12:00-13:00,14:00-15:00";
    ASSERT_EQ_INT(0, light_set(&l, "SCHEDULE", eight));
    ASSERT_EQ_INT(8, l.count);
    char nine[120]; strcpy(nine, eight); strcat(nine, ",16:00-17:00");
    ASSERT_EQ_INT(-1, light_set(&l, "SCHEDULE", nine));
    ASSERT_EQ_INT(8, l.count);
    ASSERT_EQ_INT(0, light_set(&l, "WATT", "400"));
}

int main(void) {
    RUN_TEST(test_defaults_and_daily_edges);
    RUN_TEST(test_overnight_overlap_and_jump);
    RUN_TEST(test_override_expiry_and_schedule_change);
    RUN_TEST(test_invalid_config_is_atomic_and_window_limit);
    return MT_SUMMARY();
}
