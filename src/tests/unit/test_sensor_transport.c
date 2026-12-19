/* A scripted byte stream isolates transport handling and device decisions. */
#include <errno.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include "device.h"
#include "minitest.h"

#define TOKEN "0123456789abcdef"
#define AUTH "100 OK " TOKEN " S01 SENSOR 1.0\n"
typedef struct { const char *command; const char *reply; } turn_t;
static const turn_t *turns;
static size_t turn_count, turn_index;
static const char *reply;
static char written[256];
static size_t written_count;
static int mismatch, connect_fails, nonblock_fails, poll_result, send_fails, closes;

static void script(const turn_t *scenario, size_t count) {
    turns = scenario; turn_count = count; turn_index = 0;
    reply = NULL; written_count = 0;
    mismatch = connect_fails = nonblock_fails = send_fails = closes = 0;
    poll_result = 1;
}

int __wrap_net_tcp_connect(const char *host, int port, int timeout) {
    (void)host; (void)port; (void)timeout;
    return connect_fails ? -1 : 42;
}
int __wrap_net_set_nonblock(int fd, int enabled) {
    (void)fd; (void)enabled; return nonblock_fails ? -1 : 0;
}
void __wrap_net_close(int fd) { (void)fd; closes++; }
int __wrap_poll(struct pollfd *fds, nfds_t count, int timeout) {
    (void)fds; (void)count; (void)timeout;
    if (poll_result == -1) { poll_result = 1; errno = EINTR; return -1; }
    return poll_result;
}
ssize_t __wrap_send(int fd, const void *buffer, size_t size, int flags) {
    (void)fd; (void)flags;
    if (send_fails) { errno = EPIPE; return -1; }
    if (size > 3) size = 3; /* force partial writes */
    if (written_count + size >= sizeof written) { mismatch++; return -1; }
    memcpy(written + written_count, buffer, size);
    written_count += size;
    if (written[written_count - 1] == '\n') {
        written[written_count] = 0;
        if (turn_index >= turn_count || strcmp(written, turns[turn_index].command)) {
            mismatch++;
            errno = EIO;
            return -1;
        }
        reply = turns[turn_index++].reply;
        written_count = 0;
    }
    return (ssize_t)size;
}
int __wrap_net_recv_timeout(int fd, void *buffer, size_t size, int timeout) {
    (void)fd; (void)size; (void)timeout;
    if (!reply || !*reply) return 0;
    *(char *)buffer = *reply++;
    return 1;
}

static sensor_link_t link_with_token(int cached) {
    sensor_link_t link = {0};
    sensor_link_configure(&link, "127.0.0.1", "7001", "1234");
    strcpy(link.app_id, TOKEN);
    if (cached) strcpy(link.token, TOKEN);
    return link;
}

static void test_link_authentication_and_partial_writes(void) {
    const turn_t sequence[] = {
        {"CONNECT " TOKEN " 1234\n", AUTH},
        {TOKEN " DATA\n", "100 OK moisture=42.5\r\n"},
        {TOKEN " FEED WATER 2\n", "100 OK\n"},
    };
    sensor_link_t link = link_with_token(0);
    double humidity = 0;
    script(sequence, 3);
    poll_result = -1;
    ASSERT_EQ_INT(100, sensor_link_read(&link, &humidity));
    ASSERT_NEAR(42.5, humidity, 0.001);
    ASSERT_EQ_INT(100, sensor_link_water(&link, 2));
    ASSERT_EQ_INT(0, mismatch);
    ASSERT_EQ_INT(3, turn_index);
    ASSERT_EQ_INT(2, closes);
}

static void test_link_reconnects_only_for_explicit_token_rejection(void) {
    const turn_t sequence[] = {
        {TOKEN " FEED WATER 2\n", "201 BAD TOKEN\n"},
        {"CONNECT " TOKEN " 1234\n", "100 OK abcdef0123456789 S01 SENSOR 1.0\n"},
        {"abcdef0123456789 FEED WATER 2\n", NULL},
    };
    sensor_link_t link = link_with_token(1);
    script(sequence, 3);
    ASSERT_EQ_INT(999, sensor_link_water(&link, 2));
    ASSERT_STR_EQ("abcdef0123456789", link.token);
    ASSERT_EQ_INT(3, turn_index);
    ASSERT_EQ_INT(1, closes);
    ASSERT_EQ_INT(0, mismatch);
}

static void test_transport_errors_and_invalid_samples(void) {
    sensor_link_t link = link_with_token(1);
    double humidity = -1, n = -1, p = -1, k = -1;
    script(NULL, 0);
    ASSERT_EQ_INT(999, sensor_link_read_before(&link, &humidity, sensor_link_now_ms() - 1));
    connect_fails = 1;
    ASSERT_EQ_INT(999, sensor_link_read(&link, &humidity));
    ASSERT_EQ_INT(0, closes);
    connect_fails = 0; nonblock_fails = 1;
    ASSERT_EQ_INT(999, sensor_link_read(&link, &humidity));
    ASSERT_EQ_INT(1, closes);
    nonblock_fails = 0; poll_result = 0;
    ASSERT_EQ_INT(999, sensor_link_read(&link, &humidity));
    poll_result = 1; send_fails = 1;
    ASSERT_EQ_INT(999, sensor_link_read(&link, &humidity));
    ASSERT_EQ_INT(202, sensor_link_water(&link, 0));
    ASSERT_EQ_INT(202, sensor_link_feed_npk_before(&link, NAN, 1, 1, 0));
    const turn_t sequence[] = {
        {TOKEN " DATA\n", "100 OK moisture=10 moisture=12\n"},
        {TOKEN " DATA\n", "100 OK moisture=70\n"},
        {TOKEN " DATA\n", "100 OK N=1 N=3 P=2 K=3\n"},
        {TOKEN " DATA\n", "100 OK N=1 P=2\n"},
        {TOKEN " DATA\n", "not a response\n"},
        {TOKEN " DATA\n", "150 LOG 0\n"},
    };
    script(sequence, 6);
    ASSERT_EQ_INT(999, sensor_link_read(&link, &humidity));
    for (int i = 0; i < 5; i++)
        ASSERT_EQ_INT(999, sensor_link_nutrients_before(&link, &n, &p, &k, sensor_link_now_ms() + 1000));
    ASSERT_NEAR(-1, humidity, 0.001);
    ASSERT_NEAR(-1, n, 0.001);
    ASSERT_EQ_INT(0, mismatch);
}

static void test_pump_adapter_counts_only_confirmed_water(void) {
    device_t pump = {0};
    pump.type = DEV_PUMP; pump.power = 1; pump.pump_link = link_with_token(1);
    simclock_init(&pump.clock, 1000, 1000, 1);
    pump_init(&pump.pump);
    const turn_t sequence[] = {
        {TOKEN " DATA\n", "100 OK moisture=70\n"},
        {TOKEN " DATA\n", "100 OK moisture=10\n"},
        {TOKEN " FEED WATER 2\n", "100 OK\n"},
        {TOKEN " DATA\n", "100 OK moisture=10\n"},
        {TOKEN " FEED WATER 2\n", NULL},
        {TOKEN " DATA\n", NULL},
    };
    script(sequence, 6);
    ASSERT_EQ_INT(0, device_tick(&pump, 2000));
    ASSERT_EQ_INT(1, device_tick(&pump, 4000));
    ASSERT_EQ_INT(0, device_tick(&pump, 604000));
    ASSERT_NEAR(2, pump.pump.total_liters, 0.001);
    ASSERT_EQ_INT(999, pump.pump_sensor_code);
    ASSERT_EQ_INT(0, device_tick(&pump, 606000));
    ASSERT_EQ_INT(0, mismatch);
    ASSERT_EQ_INT(6, turn_index);
}

static void test_fert_adapter_tracks_partial_dose(void) {
    device_t fert = {0};
    fert.type = DEV_FERT; fert.power = 1; fert.fert_link = link_with_token(1);
    simclock_init(&fert.clock, 1000, 1000, 1);
    fert_init(&fert.fert);
    ASSERT_EQ_INT(0, fert_set(&fert.fert, "CONC", "6"));
    ASSERT_EQ_INT(0, fert_set(&fert.fert, "NPK_RATIO", "2:1:3"));
    const turn_t sequence[] = {
        {TOKEN " DATA\n", "100 OK N=10 P=50 K=50\n"},
        {TOKEN " FEED NPK 2 1 3\n", "100 OK\n"},
        {TOKEN " FEED WATER 1\n", NULL},
        {TOKEN " DATA\n", "100 OK N=10 P=50 K=50\n"},
        {TOKEN " DATA\n", "100 OK N=10 P=50 K=50\n"},
        {TOKEN " FEED NPK 2 1 3\n", "100 OK\n"},
        {TOKEN " FEED WATER 1\n", "100 OK\n"},
        {TOKEN " DATA\n", NULL},
    };
    script(sequence, 8);
    ASSERT_EQ_INT(0, device_tick(&fert, 2000));
    ASSERT_NEAR(2, fert.fert.total.n, 0.001);
    ASSERT_NEAR(0, fert.fert.total.water, 0.001);
    ASSERT_EQ_INT(999, fert.fert_water_code);
    ASSERT_EQ_INT(0, device_tick(&fert, 4000));
    ASSERT_EQ_INT(1, device_tick(&fert, 602000));
    ASSERT_NEAR(4, fert.fert.total.n, 0.001);
    ASSERT_NEAR(1, fert.fert.total.water, 0.001);
    ASSERT_EQ_INT(0, device_tick(&fert, 604000));
    ASSERT_EQ_INT(0, mismatch);
    ASSERT_EQ_INT(8, turn_index);
}

int main(void) {
    RUN_TEST(test_link_authentication_and_partial_writes);
    RUN_TEST(test_link_reconnects_only_for_explicit_token_rejection);
    RUN_TEST(test_transport_errors_and_invalid_samples);
    RUN_TEST(test_pump_adapter_counts_only_confirmed_water);
    RUN_TEST(test_fert_adapter_tracks_partial_dose);
    return MT_SUMMARY();
}
