#include "device_types.h"
#include "minitest.h"
#include <math.h>
#include <string.h>

static void test_defaults_and_mass(void) {
    fert_t f; fert_dose_t d;
    fert_init(NULL); fert_init(&f);
    ASSERT_NEAR(20, f.nmin, 1e-9);
    ASSERT_NEAR(20, f.pmin, 1e-9); ASSERT_NEAR(20, f.kmin, 1e-9);
    ASSERT_EQ_INT(0, fert_make_dose(&f, &d));
    ASSERT_NEAR(1, d.water, 1e-9); ASSERT_NEAR(5.0 / 3, d.n, 1e-9);
    ASSERT_NEAR(5.0 / 3, d.p, 1e-9); ASSERT_NEAR(5.0 / 3, d.k, 1e-9);
    ASSERT_EQ_INT(0, fert_set(&f, "CONC", "12"));
    ASSERT_EQ_INT(0, fert_set(&f, "VOLUME", "2.5"));
    ASSERT_EQ_INT(0, fert_set(&f, "NPK_RATIO", "2:1:3"));
    ASSERT_EQ_INT(0, fert_make_dose(&f, &d));
    ASSERT_NEAR(10, d.n, 1e-9); ASSERT_NEAR(5, d.p, 1e-9);
    ASSERT_NEAR(15, d.k, 1e-9); ASSERT_NEAR(2.5, d.water, 1e-9);
    ASSERT_EQ_INT(0, fert_set(&f, "NPK_RATIO", "0:1:0"));
    ASSERT_EQ_INT(0, fert_make_dose(&f, &d));
    ASSERT_NEAR(0, d.n, 1e-9); ASSERT_NEAR(30, d.p, 1e-9);
    ASSERT_NEAR(0, d.k, 1e-9);
    ASSERT_EQ_INT(0, fert_set(&f, "NPK_RATIO", "0.5:1.5:1"));
    ASSERT_EQ_INT(0, fert_make_dose(&f, &d));
    ASSERT_NEAR(30, d.n + d.p + d.k, 1e-9);
}

static void test_configuration_atomicity(void) {
    fert_t f, before;
    const char *keys[] = {"NMIN", "PMIN", "KMIN", "CONC", "VOLUME"};
    const char *bad[] = {"", "abc", "-1", "nan", "inf", "1e999", " 2", "2x"};
    const char *ratios[] = {"", "1", "1:2", "1:2:3:4", ":1:2", "1::2", "1:2:",
        "0:0:0", "-1:2:3", "nan:1:1", "1:inf:1", "1:1:1000001", "1:2: 3"};
    fert_init(&f); before = f;
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        for (size_t j = 0; j < sizeof bad / sizeof bad[0]; j++) {
            ASSERT_EQ_INT(-1, fert_set(&f, keys[i], bad[j]));
            ASSERT_EQ_INT(0, memcmp(&f, &before, sizeof f));
        }
        ASSERT_EQ_INT(-1, fert_set(&f, keys[i], "1000001"));
    }
    for (size_t i = 0; i < sizeof ratios / sizeof ratios[0]; i++) {
        ASSERT_EQ_INT(-1, fert_set(&f, "NPK_RATIO", ratios[i]));
        ASSERT_EQ_INT(0, memcmp(&f, &before, sizeof f));
    }
    char long_ratio[150]; memset(long_ratio, '1', sizeof long_ratio); long_ratio[149] = 0;
    ASSERT_EQ_INT(-1, fert_set(&f, "NPK_RATIO", long_ratio));
    ASSERT_EQ_INT(-1, fert_set(&f, "CONC", "0"));
    ASSERT_EQ_INT(-1, fert_set(&f, "VOLUME", "0"));
    ASSERT_EQ_INT(-1, fert_set(&f, "NMIN", "100.01"));
    ASSERT_EQ_INT(-1, fert_set(&f, "SENSOR", "x"));
    ASSERT_EQ_INT(-1, fert_set(NULL, "NMIN", "1"));
    ASSERT_EQ_INT(-1, fert_set(&f, NULL, "1"));
    ASSERT_EQ_INT(-1, fert_set(&f, "NMIN", NULL));
    ASSERT_EQ_INT(0, fert_set(&f, "NMIN", "0"));
    ASSERT_EQ_INT(0, fert_set(&f, "PMIN", "100"));
    ASSERT_EQ_INT(0, fert_set(&f, "KMIN", "12.5"));
    ASSERT_EQ_INT(0, fert_set(&f, "CONC", "1000000"));
    ASSERT_EQ_INT(0, fert_set(&f, "VOLUME", "1000000"));
    fert_dose_t d;
    ASSERT_EQ_INT(0, fert_make_dose(&f, &d));
    ASSERT_NEAR(1e12, d.n + d.p + d.k, 0.001);
}

static void test_thresholds_and_cooldown(void) {
    fert_t f; fert_dose_t d;
    fert_init(&f); fert_make_dose(&f, &d);
    ASSERT_EQ_INT(0, fert_decide(&f, 0, 20, 20, 20));
    ASSERT_EQ_INT(1, fert_decide(&f, 0, 19.9, 20, 20));
    ASSERT_EQ_INT(1, fert_decide(&f, 0, 20, 19.9, 20));
    ASSERT_EQ_INT(1, fert_decide(&f, 0, 20, 20, 19.9));
    ASSERT_EQ_INT(1, fert_decide(&f, 0, 0, 0, 0));
    ASSERT_EQ_INT(0, f.has_fertilized); /* quyết định không tự ghi nhận */
    ASSERT_EQ_INT(0, fert_record(&f, 100, &d));
    ASSERT_EQ_INT(0, fert_decide(&f, 99, 0, 0, 0));
    ASSERT_EQ_INT(0, fert_decide(&f, 699, 0, 0, 0));
    ASSERT_EQ_INT(1, fert_decide(&f, 700, 0, 0, 0));
    ASSERT_EQ_INT(0, fert_record(&f, 101, &d)); /* trực tiếp bỏ qua cooldown */
    ASSERT_EQ_INT(0, fert_decide(&f, 700, 0, 0, 0));
    ASSERT_EQ_INT(1, fert_decide(&f, 701, 0, 0, 0));
    ASSERT_NEAR(2, f.total.water, 1e-9);
    ASSERT_NEAR(10, f.total.n + f.total.p + f.total.k, 1e-9);
    ASSERT_EQ_INT(1, fert_decide(&f, INT64_MAX, 0, 0, 0));
    ASSERT_EQ_INT(0, fert_record(&f, INT64_MAX, &d));
    ASSERT_EQ_INT(0, fert_decide(&f, INT64_MAX, 0, 0, 0));
}

static void test_invalid_readings_and_doses(void) {
    fert_t f, before; fert_dose_t d, saved = {1, 1, 1, 1};
    fert_init(&f); before = f;
    double bad[] = {-1, 101, NAN, INFINITY};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        ASSERT_EQ_INT(0, fert_decide(&f, 0, bad[i], 0, 0));
        ASSERT_EQ_INT(0, fert_decide(&f, 0, 0, bad[i], 0));
        ASSERT_EQ_INT(0, fert_decide(&f, 0, 0, 0, bad[i]));
    }
    ASSERT_EQ_INT(0, fert_decide(NULL, 0, 0, 0, 0));
    ASSERT_EQ_INT(0, fert_decide(&f, -1, 0, 0, 0));
    ASSERT_EQ_INT(-1, fert_make_dose(NULL, &d));
    ASSERT_EQ_INT(-1, fert_make_dose(&f, NULL));
    f.conc = NAN; d = saved;
    ASSERT_EQ_INT(-1, fert_make_dose(&f, &d));
    ASSERT_EQ_INT(0, memcmp(&d, &saved, sizeof d));
    f = before; f.volume = 0;
    ASSERT_EQ_INT(-1, fert_make_dose(&f, &d));
    f = before; f.ratio_n = -1;
    ASSERT_EQ_INT(-1, fert_make_dose(&f, &d));
    f = before; f.ratio_p = INFINITY;
    ASSERT_EQ_INT(-1, fert_make_dose(&f, &d));
    f = before; f.ratio_k = NAN;
    ASSERT_EQ_INT(-1, fert_make_dose(&f, &d));
    f = before;
    ASSERT_EQ_INT(-1, fert_record(NULL, 0, &saved));
    ASSERT_EQ_INT(-1, fert_record(&f, 0, NULL));
    ASSERT_EQ_INT(-1, fert_record(&f, -1, &saved));
    fert_dose_t invalid[] = {{0,1,1,1}, {1000001,1,1,1}, {1,-1,1,1},
        {1,1,NAN,1}, {1,1,1,INFINITY}, {1,0,0,0}, {1,1000001,0,0}};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; i++) {
        ASSERT_EQ_INT(-1, fert_record(&f, 0, &invalid[i]));
        ASSERT_EQ_INT(0, memcmp(&f, &before, sizeof f));
    }
    ASSERT_EQ_INT(0, fert_record(&f, 100, &saved)); before = f;
    ASSERT_EQ_INT(-1, fert_record(&f, 99, &saved));
    ASSERT_EQ_INT(0, memcmp(&f, &before, sizeof f));
    d = saved;
    /* Tổng không hữu hạn phải bị từ chối, không tiếp tục cộng dồn. */
    f.total.n = INFINITY;
    ASSERT_EQ_INT(-1, fert_record(&f, 101, &d));
}

int main(void) {
    RUN_TEST(test_defaults_and_mass);
    RUN_TEST(test_configuration_atomicity);
    RUN_TEST(test_thresholds_and_cooldown);
    RUN_TEST(test_invalid_readings_and_doses);
    return MT_SUMMARY();
}
