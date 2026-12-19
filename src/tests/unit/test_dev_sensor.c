#include <float.h>
#include <math.h>
#include <string.h>

#include "device_types.h"
#include "minitest.h"

static void test_defaults_and_first_sample(void) {
    sensor_t s;
    sensor_sample_t sample, history[4];
    ASSERT_EQ_INT(0, sensor_init(&s, 1000));
    ASSERT_EQ_INT(5, s.interval_min);
    ASSERT_EQ_INT(0, sensor_latest(&s, &sample));
    ASSERT_EQ_INT(1000, sample.ts);
    ASSERT_NEAR(60.0, sample.moisture, 1e-9);
    ASSERT_NEAR(50.0, sample.n, 1e-9);
    ASSERT_NEAR(50.0, sample.p, 1e-9);
    ASSERT_NEAR(50.0, sample.k, 1e-9);
    ASSERT_EQ_INT(1, sensor_history(&s, history, 4));
    ASSERT_EQ_INT(1000, history[0].ts);
}

static void test_sampling_boundaries_and_decay(void) {
    sensor_t s;
    sensor_sample_t sample, history[20];
    sensor_init(&s, 0);
    ASSERT_EQ_INT(0, sensor_tick(&s, 299));
    sensor_latest(&s, &sample);
    ASSERT_EQ_INT(0, sample.ts); /* DATA chỉ thay đổi khi đến chu kỳ đo */
    ASSERT_EQ_INT(1, sensor_tick(&s, 300));
    ASSERT_EQ_INT(0, sensor_tick(&s, 300)); /* không đo lặp cùng thời điểm */
    ASSERT_EQ_INT(11, sensor_tick(&s, 3600));
    ASSERT_EQ_INT(13, sensor_history(&s, history, 20));
    for (int i = 0; i < 13; i++) {
        ASSERT_EQ_INT(i * 300, history[i].ts);
        ASSERT_NEAR(60.0 - i / 24.0, history[i].moisture, 1e-8);
    }
    sensor_latest(&s, &sample);
    ASSERT_NEAR(59.5, sample.moisture, 1e-8);
    ASSERT_NEAR(49.8, sample.n, 1e-8);
    ASSERT_NEAR(49.8, sample.p, 1e-8);
    ASSERT_NEAR(49.8, sample.k, 1e-8);
}

static void test_interval_change_resets_schedule(void) {
    sensor_t s;
    sensor_sample_t sample;
    sensor_init(&s, 0);
    ASSERT_EQ_INT(0, sensor_set_interval(&s, 1, 310));
    sensor_latest(&s, &sample);
    ASSERT_EQ_INT(300, sample.ts); /* đo hết mốc cũ trước khi đổi */
    ASSERT_EQ_INT(0, sensor_tick(&s, 369));
    ASSERT_EQ_INT(1, sensor_tick(&s, 370));
    sensor_latest(&s, &sample);
    ASSERT_EQ_INT(370, sample.ts);
    ASSERT_EQ_INT(0, sensor_set_interval(&s, 1440, 370));
    ASSERT_EQ_INT(0, sensor_tick(&s, 86769));
    ASSERT_EQ_INT(1, sensor_tick(&s, 86770));
}

static void test_feed_preserves_measurements_until_next_cycle(void) {
    sensor_t s;
    sensor_sample_t sample;
    sensor_init(&s, 0);
    ASSERT_EQ_INT(0, sensor_feed_water(&s, 2.0, 300));
    ASSERT_EQ_INT(0, sensor_feed_npk(&s, 1.0, 2.0, 3.0, 300));
    sensor_latest(&s, &sample);
    ASSERT_NEAR(60.0 - 0.5 / 12, sample.moisture, 1e-8);
    ASSERT_NEAR(76.0 - 0.5 / 12, s.moisture, 1e-8);
    ASSERT_EQ_INT(1, sensor_tick(&s, 600));
    sensor_latest(&s, &sample);
    ASSERT_NEAR(76.0 - 0.5 / 6, sample.moisture, 1e-8);
    ASSERT_NEAR(51.0 - 0.2 / 6, sample.n, 1e-8);
    ASSERT_NEAR(52.0 - 0.2 / 6, sample.p, 1e-8);
    ASSERT_NEAR(53.0 - 0.2 / 6, sample.k, 1e-8);
    ASSERT_EQ_INT(0, sensor_feed_water(&s, 0, 600));
    ASSERT_EQ_INT(0, sensor_feed_npk(&s, 0, 0, 0, 600));
}

static void test_soil_limits_and_large_inputs(void) {
    sensor_t s;
    sensor_init(&s, 0);
    ASSERT_EQ_INT(0, sensor_feed_water(&s, 10.0, 0));
    ASSERT_NEAR(100.0, s.moisture, 1e-9);
    ASSERT_EQ_INT(0, sensor_feed_npk(&s, 60, 70, 80, 0));
    ASSERT_NEAR(100, s.n, 1e-9);
    ASSERT_NEAR(100, s.p, 1e-9);
    ASSERT_NEAR(100, s.k, 1e-9);
    ASSERT_EQ_INT(256, sensor_tick(&s, 3600LL * 1000));
    ASSERT_NEAR(0, s.moisture, 1e-9);
    ASSERT_NEAR(0, s.n, 1e-9);
    ASSERT_NEAR(0, s.p, 1e-9);
    ASSERT_NEAR(0, s.k, 1e-9);
    ASSERT_EQ_INT(0, sensor_feed_water(&s, DBL_MAX, s.updated_sec));
    ASSERT_EQ_INT(0, sensor_feed_npk(&s, DBL_MAX, DBL_MAX, DBL_MAX, s.updated_sec));
    ASSERT_NEAR(100, s.moisture, 1e-9);
    ASSERT_NEAR(100, s.n, 1e-9);
    ASSERT_NEAR(100, s.p, 1e-9);
    ASSERT_NEAR(100, s.k, 1e-9);
}

static void test_ring_buffer_retains_newest_in_order(void) {
    sensor_t s;
    sensor_sample_t samples[SENSOR_HISTORY_CAP], tail[2], latest;
    sensor_init(&s, 0);
    sensor_set_interval(&s, 1, 0);
    for (int i = 1; i <= 300; i++) {
        ASSERT_EQ_INT(1, sensor_tick(&s, i * 60));
    }
    ASSERT_EQ_INT(256, sensor_history(&s, samples, SENSOR_HISTORY_CAP));
    for (int i = 0; i < SENSOR_HISTORY_CAP; i++) {
        ASSERT_EQ_INT((45 + i) * 60, samples[i].ts);
    }
    ASSERT_EQ_INT(2, sensor_history(&s, tail, 2));
    ASSERT_EQ_INT(299 * 60, tail[0].ts);
    ASSERT_EQ_INT(300 * 60, tail[1].ts);
    sensor_latest(&s, &latest);
    ASSERT_EQ_INT(tail[1].ts, latest.ts);
}

static void test_large_time_jump_matches_regular_ticks(void) {
    sensor_t fast, slow;
    sensor_sample_t a[SENSOR_HISTORY_CAP], b[SENSOR_HISTORY_CAP];
    sensor_init(&fast, 0);
    sensor_init(&slow, 0);
    ASSERT_EQ_INT(256, sensor_tick(&fast, 300 * 400 + 17));
    for (int i = 1; i <= 400; i++) {
        sensor_tick(&slow, i * 300);
    }
    sensor_tick(&slow, 300 * 400 + 17);
    ASSERT_EQ_INT(256, sensor_history(&fast, a, SENSOR_HISTORY_CAP));
    ASSERT_EQ_INT(256, sensor_history(&slow, b, SENSOR_HISTORY_CAP));
    for (int i = 0; i < SENSOR_HISTORY_CAP; i++) {
        ASSERT_EQ_INT(a[i].ts, b[i].ts);
        ASSERT_NEAR(a[i].moisture, b[i].moisture, 1e-8);
        ASSERT_NEAR(a[i].n, b[i].n, 1e-8);
    }
    /* Bước nhảy rất lớn vẫn chỉ giữ 256 mẫu, không lặp hàng tỷ chu kỳ. */
    ASSERT_EQ_INT(256, sensor_tick(&fast, INT64_MAX));
    ASSERT_EQ_INT(0, sensor_tick(&fast, INT64_MAX));
    ASSERT_NEAR(0, fast.moisture, 1e-9);
}

static void test_invalid_input_does_not_change_state(void) {
    sensor_t s, before;
    sensor_sample_t sample;
    sensor_init(&s, 100);
    before = s;
    ASSERT_EQ_INT(-1, sensor_init(NULL, 0));
    ASSERT_EQ_INT(-1, sensor_init(&s, -1));
    ASSERT_EQ_INT(-1, sensor_tick(NULL, 0));
    ASSERT_EQ_INT(-1, sensor_tick(&s, 99));
    ASSERT_EQ_INT(-1, sensor_set_interval(&s, 0, 100));
    ASSERT_EQ_INT(-1, sensor_set_interval(&s, 1441, 100));
    ASSERT_EQ_INT(-1, sensor_set_interval(NULL, 5, 100));
    ASSERT_EQ_INT(-1, sensor_set_interval(&s, 5, 99));
    ASSERT_EQ_INT(-1, sensor_feed_water(NULL, 1, 100));
    ASSERT_EQ_INT(-1, sensor_feed_water(&s, -1, 100));
    ASSERT_EQ_INT(-1, sensor_feed_water(&s, NAN, 100));
    ASSERT_EQ_INT(-1, sensor_feed_water(&s, INFINITY, 100));
    ASSERT_EQ_INT(-1, sensor_feed_water(&s, 1, 99));
    ASSERT_EQ_INT(-1, sensor_feed_npk(NULL, 1, 1, 1, 100));
    ASSERT_EQ_INT(-1, sensor_feed_npk(&s, -1, 1, 1, 100));
    ASSERT_EQ_INT(-1, sensor_feed_npk(&s, 1, -1, 1, 100));
    ASSERT_EQ_INT(-1, sensor_feed_npk(&s, 1, 1, -1, 100));
    ASSERT_EQ_INT(-1, sensor_feed_npk(&s, NAN, 1, 1, 100));
    ASSERT_EQ_INT(-1, sensor_feed_npk(&s, 1, INFINITY, 1, 100));
    ASSERT_EQ_INT(-1, sensor_feed_npk(&s, 1, 1, NAN, 100));
    ASSERT_EQ_INT(-1, sensor_feed_npk(&s, 1, 1, 1, 99));
    ASSERT_EQ_INT(0, memcmp(&before, &s, sizeof s));
    ASSERT_EQ_INT(-1, sensor_latest(NULL, &sample));
    ASSERT_EQ_INT(-1, sensor_latest(&s, NULL));
    ASSERT_EQ_INT(0, sensor_history(NULL, &sample, 1));
    ASSERT_EQ_INT(0, sensor_history(&s, NULL, 1));
    ASSERT_EQ_INT(0, sensor_history(&s, &sample, 0));
    memset(&s, 0, sizeof s);
    ASSERT_EQ_INT(-1, sensor_latest(&s, &sample));
    ASSERT_EQ_INT(0, sensor_history(&s, &sample, 1));
    ASSERT_EQ_INT(-1, sensor_tick(&s, 100));
    s.interval_min = 1441;
    ASSERT_EQ_INT(-1, sensor_tick(&s, 100));
}

int main(void) {
    printf("test_dev_sensor\n");
    RUN_TEST(test_defaults_and_first_sample);
    RUN_TEST(test_sampling_boundaries_and_decay);
    RUN_TEST(test_interval_change_resets_schedule);
    RUN_TEST(test_feed_preserves_measurements_until_next_cycle);
    RUN_TEST(test_soil_limits_and_large_inputs);
    RUN_TEST(test_ring_buffer_retains_newest_in_order);
    RUN_TEST(test_large_time_jump_matches_regular_ticks);
    RUN_TEST(test_invalid_input_does_not_change_state);
    return MT_SUMMARY();
}
