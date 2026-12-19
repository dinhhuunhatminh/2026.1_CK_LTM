#include "device_types.h"
#include "minitest.h"
#include <math.h>
#include <string.h>

static void test_config_validation(void) {
    pump_t p, before; char schedule[96];
    pump_init(NULL); pump_init(&p);
    ASSERT_NEAR(30, p.hmin, 1e-9); ASSERT_NEAR(70, p.hmax, 1e-9);
    ASSERT_NEAR(2, p.volume, 1e-9);
    ASSERT_EQ_INT(0, pump_format_schedule(&p, schedule, sizeof schedule));
    ASSERT_STR_EQ("06:00,17:00", schedule);
    before = p;
    const char *bad[] = {"", "6:00", "24:00", "06:60", "06:00,", "06:00,06:00", "06:00;17:00"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        ASSERT_EQ_INT(-1, pump_set(&p, "SCHEDULE", bad[i]));
        ASSERT_EQ_INT(0, memcmp(&before, &p, sizeof p));
    }
    ASSERT_EQ_INT(-1, pump_set(&p, "HMIN", "70"));
    ASSERT_EQ_INT(-1, pump_set(&p, "HMAX", "30"));
    ASSERT_EQ_INT(-1, pump_set(&p, "HMIN", "nan"));
    ASSERT_EQ_INT(-1, pump_set(&p, "HMAX", "101"));
    ASSERT_EQ_INT(-1, pump_set(&p, "VOLUME", "0"));
    ASSERT_EQ_INT(-1, pump_set(&p, "VOLUME", "inf"));
    ASSERT_EQ_INT(-1, pump_set(&p, "UNKNOWN", "1"));
    ASSERT_EQ_INT(-1, pump_set(NULL, "HMIN", "1"));
    ASSERT_EQ_INT(-1, pump_set(&p, NULL, "1"));
    ASSERT_EQ_INT(-1, pump_set(&p, "HMIN", NULL));
    ASSERT_EQ_INT(0, pump_set(&p, "HMIN", "0"));
    ASSERT_EQ_INT(0, pump_set(&p, "HMAX", "100"));
    ASSERT_EQ_INT(0, pump_set(&p, "VOLUME", "1.25"));
    ASSERT_EQ_INT(0, pump_set(&p, "SCHEDULE", "NONE"));
    ASSERT_EQ_INT(0, pump_format_schedule(&p, schedule, sizeof schedule));
    ASSERT_STR_EQ("NONE", schedule);
    ASSERT_EQ_INT(-1, pump_format_schedule(&p, schedule, 2));
    ASSERT_EQ_INT(-1, pump_format_schedule(NULL, schedule, 96));
    ASSERT_EQ_INT(-1, pump_format_schedule(&p, NULL, 96));
    ASSERT_EQ_INT(-1, pump_format_schedule(&p, schedule, 0));
    ASSERT_EQ_INT(0, pump_set(&p, "SCHEDULE", "00:00,23:59"));
    ASSERT_EQ_INT(-1, pump_format_schedule(&p, schedule, 5));
}

static void test_schedule_thresholds_and_cooldown(void) {
    pump_t p; pump_init(&p);
    ASSERT_EQ_INT(PUMP_NONE, pump_decide(&p, 359 * 60, 50));
    ASSERT_EQ_INT(PUMP_SCHEDULE, pump_decide(&p, 360 * 60, 70)); /* Hmax được tưới */
    ASSERT_EQ_INT(0, pump_record(&p, 360 * 60, 2));
    ASSERT_EQ_INT(PUMP_NONE, pump_decide(&p, 360 * 60 + 1, 20));
    ASSERT_EQ_INT(PUMP_NONE, pump_decide(&p, 360 * 60 + 599, 20));
    ASSERT_EQ_INT(PUMP_LOW, pump_decide(&p, 360 * 60 + 600, 29.9));
    ASSERT_EQ_INT(PUMP_NONE, pump_decide(&p, 360 * 60 + 600, 30)); /* Hmin không tưới */
    ASSERT_EQ_INT(PUMP_NONE, pump_decide(&p, 360 * 60 - 1, 20)); /* thời gian lùi */
    ASSERT_EQ_INT(PUMP_NONE, pump_decide(&p, 1020 * 60, 70.1));
    ASSERT_EQ_INT(PUMP_NONE, pump_decide(&p, 1020 * 60 + 1, 50)); /* mốc đã bị Hmax chặn */
    ASSERT_EQ_INT(PUMP_SCHEDULE, pump_decide(&p, 86400 + 360 * 60, 50));
    ASSERT_EQ_INT(PUMP_NONE, pump_decide(&p, 86400 + 360 * 60 + 1, 50));
    ASSERT_NEAR(2, p.total_liters, 1e-9);
    pump_init(&p);
    ASSERT_EQ_INT(PUMP_NONE, pump_decide(&p, INT64_MAX, 100));
    pump_init(&p);
    ASSERT_EQ_INT(PUMP_LOW, pump_decide(&p, 360 * 60, 10)); /* hai cơ chế chỉ một lần */
    pump_record(&p, 360 * 60, 2);
    ASSERT_EQ_INT(PUMP_NONE, pump_decide(&p, 360 * 60 + 1, 10));
}

static void test_schedule_changes_and_no_backfill(void) {
    pump_t p; pump_init(&p);
    ASSERT_EQ_INT(PUMP_SCHEDULE, pump_decide(&p, 360 * 60, 60));
    ASSERT_EQ_INT(0, pump_set(&p, "SCHEDULE", "17:00,06:00"));
    ASSERT_EQ_INT(PUMP_NONE, pump_decide(&p, 360 * 60 + 1, 60));
    ASSERT_EQ_INT(PUMP_SCHEDULE, pump_decide(&p, 86400 + 361 * 60, 60));
    pump_resume(&p, 2 * 86400 + 361 * 60); /* như bật lại sau 06:00: không tưới bù */
    ASSERT_EQ_INT(PUMP_NONE, pump_decide(&p, 2 * 86400 + 362 * 60, 60));
    pump_init(&p);
    ASSERT_EQ_INT(0, pump_set(&p, "SCHEDULE", "00:00,23:59"));
    ASSERT_EQ_INT(PUMP_SCHEDULE, pump_decide(&p, 86399, 60));
    ASSERT_EQ_INT(PUMP_SCHEDULE, pump_decide(&p, 86400, 60));
    ASSERT_EQ_INT(0, pump_set(&p, "SCHEDULE", "NONE"));
    ASSERT_EQ_INT(PUMP_LOW, pump_decide(&p, 90000, 20));
}

static void test_invalid_measurements_and_record(void) {
    pump_t p; pump_init(&p);
    pump_resume(NULL, 0); pump_resume(&p, -1);
    ASSERT_EQ_INT(0, pump_decide(NULL, 0, 10));
    ASSERT_EQ_INT(0, pump_decide(&p, -1, 10));
    ASSERT_EQ_INT(0, pump_decide(&p, 0, NAN));
    ASSERT_EQ_INT(0, pump_decide(&p, 0, -1));
    ASSERT_EQ_INT(0, pump_decide(&p, 0, 101));
    ASSERT_EQ_INT(-1, pump_record(NULL, 0, 1));
    ASSERT_EQ_INT(-1, pump_record(&p, -1, 1));
    ASSERT_EQ_INT(-1, pump_record(&p, 0, NAN));
    ASSERT_EQ_INT(-1, pump_record(&p, 0, 0));
    ASSERT_EQ_INT(-1, pump_record(&p, 0, 1000001));
    ASSERT_EQ_INT(0, pump_record(&p, 100, 1));
    ASSERT_EQ_INT(-1, pump_record(&p, 99, 1));
    ASSERT_EQ_INT(0, pump_record(&p, 101, 1)); /* trực tiếp không bị cooldown */
    ASSERT_NEAR(2, p.total_liters, 1e-9);
}

int main(void) {
    RUN_TEST(test_config_validation);
    RUN_TEST(test_schedule_thresholds_and_cooldown);
    RUN_TEST(test_schedule_changes_and_no_backfill);
    RUN_TEST(test_invalid_measurements_and_record);
    return MT_SUMMARY();
}
