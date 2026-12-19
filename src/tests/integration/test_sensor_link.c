#include "device_types.h"
#include "device.h"
#include "network.h"
#include "minitest.h"
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

static pid_t child;
static sensor_link_t peer_link;

/* Peer giả chỉ xử lý một kết nối; mode dùng để kiểm tra parser/deadline/EOF. */
static int start_peer(int mode) {
    int listener = net_tcp_listen("127.0.0.1", 0, 2);
    if (listener < 0) return -1;
    char port[6]; snprintf(port, sizeof port, "%d", net_bound_port(listener));
    memset(&peer_link, 0, sizeof peer_link);
    strcpy(peer_link.app_id, "0123456789abcdef");
    if (sensor_link_configure(&peer_link, "127.0.0.1", port, "1234") != 0) return -1;
    child = fork();
    if (child == 0) {
        int fd = net_tcp_accept(listener, NULL, 0, NULL);
        char buf[512];
        if (fd < 0 || net_recv_timeout(fd, buf, sizeof buf, 1000) <= 0) _exit(1);
        if (mode == 0) net_send_str(fd, "200 BAD PASSWORD\n");
        else if (mode == 1) net_send_str(fd, "100 OK invalid S01 SENSOR 1.0\n");
        else if (mode == 2) net_send_str(fd, "100 OK 0123456789abcdef P01 PUMP 1.0\n");
        else if (mode == 3) {
            for (int i = 0; i < 12; i++) {
                if (send(fd, "1", 1, MSG_NOSIGNAL) <= 0) break;
                usleep(200000);
            }
        } else {
            net_send_str(fd, "100 OK 0123456789abcdef S01 SENSOR 1.0\n");
            if (net_recv_timeout(fd, buf, sizeof buf, 1000) > 0) {
                if (mode == 4) net_send_str(fd, "100 OK ts=1 N=50\n");
                if (mode == 5) net_send_str(fd, "100 OK moisture=nan\n");
                if (mode == 6) net_send_str(fd, "100 OK moisture=60 moisture=61\n");
                if (mode == 7) {
                    net_send_str(fd, "100 OK mois"); usleep(10000);
                    net_send_str(fd, "ture=42.5\r\n");
                }
                if (mode == 8) { memset(buf, 'x', sizeof buf); net_send_all(fd, buf, sizeof buf); }
                if (mode == 9) net_send_all(fd, "100 OK\0ignored\n", 15);
                if (mode == 10) net_send_str(fd, "150 HISTORY 0\n");
                if (mode == 12) net_send_str(fd, "100 OK moisture=20\n");
                /* mode 11: FEED nhận rồi đóng, không trả lời; không được gửi lại. */
            }
        }
        net_close(fd);
        if (mode == 12) {
            /* DATA xong, FEED trên kết nối kế tiếp đã nhận nhưng mất phản hồi. */
            fd = net_tcp_accept(listener, NULL, 0, NULL);
            if (fd >= 0) { net_recv_timeout(fd, buf, sizeof buf, 1000); net_close(fd); }
        }
        net_close(listener); _exit(0);
    }
    net_close(listener);
    return child > 0 ? 0 : -1;
}

static void stop_peer(void) {
    if (child > 0) { kill(child, SIGTERM); waitpid(child, NULL, 0); child = -1; }
}

static void test_invalid_arguments(void) {
    sensor_link_t p = {0}; double h;
    ASSERT_EQ_INT(-1, sensor_link_configure(NULL, "127.0.0.1", "1", "1234"));
    ASSERT_EQ_INT(-1, sensor_link_configure(&p, NULL, "1", "1234"));
    ASSERT_EQ_INT(-1, sensor_link_configure(&p, "localhost", "1", "1234"));
    ASSERT_EQ_INT(-1, sensor_link_configure(&p, "127.0.0.1", "0", "1234"));
    ASSERT_EQ_INT(-1, sensor_link_configure(&p, "127.0.0.1", "1", "abc"));
    ASSERT_EQ_INT(999, sensor_link_read(NULL, &h));
    ASSERT_EQ_INT(999, sensor_link_read(&p, NULL));
    ASSERT_EQ_INT(999, sensor_link_read(&p, &h));
    ASSERT_EQ_INT(202, sensor_link_water(&p, 0));
    ASSERT_EQ_INT(202, sensor_link_water(&p, 1000001));
}

static void test_bad_replies_and_fragmented_valid_data(void) {
    for (int mode = 0; mode <= 10; mode++) {
        if (mode == 3) continue;
        ASSERT_EQ_INT(0, start_peer(mode));
        double h = -1;
        int code = sensor_link_read(&peer_link, &h);
        ASSERT_EQ_INT(mode == 0 ? 200 : mode == 7 ? 100 : 999, code);
        if (mode == 7) ASSERT_NEAR(42.5, h, 1e-9);
        else ASSERT_NEAR(-1, h, 1e-9);
        stop_peer();
    }
}

static void test_total_deadline_and_expired_budget(void) {
    double h;
    ASSERT_EQ_INT(0, start_peer(3));
    int64_t started = sensor_link_now_ms();
    ASSERT_EQ_INT(999, sensor_link_read(&peer_link, &h));
    int64_t elapsed = sensor_link_now_ms() - started;
    ASSERT_TRUE(elapsed >= 900 && elapsed < 1700);
    stop_peer();
    ASSERT_EQ_INT(0, start_peer(7));
    ASSERT_EQ_INT(999, sensor_link_read_before(&peer_link, &h, sensor_link_now_ms() - 1));
    stop_peer();
}

static void test_feed_reply_lost_is_not_retried(void) {
    ASSERT_EQ_INT(0, start_peer(11));
    ASSERT_EQ_INT(999, sensor_link_water(&peer_link, 2));
    stop_peer();
}

static void test_automatic_unconfirmed_feed_applies_cooldown(void) {
    device_t pump = {0};
    ASSERT_EQ_INT(0, start_peer(12));
    pump.type = DEV_PUMP; pump.power = 1;
    pump_init(&pump.pump);
    sensor_link_t connection = peer_link;
    pump.pump_link = connection;
    simclock_init(&pump.clock, 1000, 1000000, 1);
    ASSERT_EQ_INT(0, device_tick(&pump, 2000));
    ASSERT_TRUE(pump.pump.has_watered);
    ASSERT_NEAR(0, pump.pump.total_liters, 1e-9);
    ASSERT_EQ_INT(999, pump.pump_sensor_code);
    ASSERT_EQ_INT(PUMP_NONE, pump_decide(&pump.pump, 1002, 20));
    stop_peer();
}

int main(void) {
    RUN_TEST(test_invalid_arguments);
    RUN_TEST(test_bad_replies_and_fragmented_valid_data);
    stop_peer();
    RUN_TEST(test_total_deadline_and_expired_budget);
    stop_peer();
    RUN_TEST(test_feed_reply_lost_is_not_retried);
    stop_peer();
    RUN_TEST(test_automatic_unconfirmed_feed_applies_cooldown);
    stop_peer();
    return MT_SUMMARY();
}
