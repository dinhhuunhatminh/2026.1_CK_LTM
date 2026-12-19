#include "device.h"
#include "minitest.h"
#include "network.h"
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static pid_t child = -1;
static sensor_link_t peer_link;
/* Script peer: mỗi dòng là một kết nối. NULL phản hồi = nhận lệnh rồi đóng.
 * delay_ms áp dụng trước mỗi phản hồi để kiểm tra deadline chung. */
static int start_peer(const char **commands, const char **replies, int count, int delay_ms) {
    int listener = net_tcp_listen("127.0.0.1", 0, 8);
    if (listener < 0) return -1;
    char port[6]; snprintf(port, sizeof port, "%d", net_bound_port(listener));
    memset(&peer_link, 0, sizeof peer_link);
    strcpy(peer_link.app_id, "0123456789abcdef");
    if (sensor_link_configure(&peer_link, "127.0.0.1", port, "1234") != 0) return -1;
    strcpy(peer_link.token, "0123456789abcdef");
    child = fork();
    if (child == 0) {
        for (int i = 0; i < count; i++) {
            struct pollfd pfd = {listener, POLLIN, 0};
            if (poll(&pfd, 1, 2000) != 1) _exit(2);
            int fd = net_tcp_accept(listener, NULL, 0, NULL);
            char buf[512]; size_t used = 0;
            if (fd < 0) _exit(3);
            while (used < sizeof buf - 1) {
                if (net_recv_timeout(fd, buf + used, 1, 1000) != 1) _exit(4);
                if (buf[used++] == '\n') break;
            }
            buf[used] = 0;
            if (!strstr(buf, commands[i])) _exit(5);
            if (delay_ms) usleep((unsigned int)delay_ms * 1000);
            if (replies[i]) {
                /* Luôn tách phản hồi để kiểm tra xử lý stream. */
                net_send_all(fd, replies[i], 3);
                usleep(1000);
                net_send_str(fd, replies[i] + 3);
            }
            net_close(fd);
        }
        struct pollfd pfd = {listener, POLLIN, 0};
        if (poll(&pfd, 1, 100) > 0) _exit(6); /* không được tự retry FEED */
        net_close(listener); _exit(0);
    }
    net_close(listener);
    return child > 0 ? 0 : -1;
}
static int finish_peer(void) {
    int status = 0;
    if (child <= 0 || waitpid(child, &status, 0) < 0) return -1;
    child = -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
static void cleanup(void) {
    if (child > 0) { kill(child, SIGTERM); waitpid(child, NULL, 0); child = -1; }
}
static void prepare(device_t *d) {
    memset(d, 0, sizeof *d);
    d->type = DEV_FERT; d->power = 1;
    fert_init(&d->fert); d->fert_link = peer_link;
    simclock_init(&d->clock, 1000, 0, 1);
}

static void test_npk_parser_rejects_bad_data_atomically(void) {
    const char *bad[] = {"100 OK N=1 P=2\n", "100 OK N=nan P=2 K=3\n",
        "100 OK N=1 P=inf K=3\n", "100 OK N=1 P=2 K=101\n",
        "100 OK N=1 N=2 P=2 K=3\n", "100 OK N=1 P=2 K=-1\n",
        "100 OK N=1 P=2 P=3 K=4\n", "100 OK N=1 P=2 K=3 K=4\n"};
    const char *commands[] = {" DATA\n"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        const char *responses[] = {bad[i]};
        ASSERT_EQ_INT(0, start_peer(commands, responses, 1, 0));
        double n = -1, p = -1, k = -1;
        ASSERT_EQ_INT(999, sensor_link_nutrients_before(&peer_link, &n, &p, &k, sensor_link_now_ms() + 1000));
        ASSERT_NEAR(-1, n, 1e-9); ASSERT_NEAR(-1, p, 1e-9); ASSERT_NEAR(-1, k, 1e-9);
        ASSERT_EQ_INT(0, finish_peer());
    }
    double n, p, k;
    ASSERT_EQ_INT(999, sensor_link_nutrients_before(&peer_link, NULL, &p, &k, 0));
    ASSERT_EQ_INT(999, sensor_link_nutrients_before(&peer_link, &n, NULL, &k, 0));
    ASSERT_EQ_INT(999, sensor_link_nutrients_before(&peer_link, &n, &p, NULL, 0));
    ASSERT_EQ_INT(202, sensor_link_feed_npk_before(&peer_link, NAN, 1, 1, 0));
    ASSERT_EQ_INT(202, sensor_link_feed_npk_before(&peer_link, 1, -1, 1, 0));
    ASSERT_EQ_INT(202, sensor_link_feed_npk_before(&peer_link, 1, 1, 1e13, 0));
}

static void test_each_low_nutrient_and_cooldown(void) {
    const char *data[] = {"100 OK N=19 P=20 K=20\n", "100 OK N=20 P=19 K=20\n",
                         "100 OK N=20 P=20 K=19\n"};
    const char *commands[] = {" DATA\n", " FEED NPK ", " FEED WATER 1\n"};
    for (int i = 0; i < 3; i++) {
        const char *responses[] = {data[i], "100 OK\n", "100 OK\n"};
        device_t d;
        ASSERT_EQ_INT(0, start_peer(commands, responses, 3, 0));
        prepare(&d);
        ASSERT_EQ_INT(1, device_tick(&d, 2000));
        ASSERT_NEAR(1, d.fert.total.water, 1e-9);
        ASSERT_EQ_INT(0, fert_decide(&d.fert, d.fert.last_fert_sec + 599, 0, 0, 0));
        ASSERT_EQ_INT(1, fert_decide(&d.fert, d.fert.last_fert_sec + 600, 0, 0, 0));
        ASSERT_EQ_INT(0, finish_peer());
    }
}

static void test_partial_or_unconfirmed_feed_is_not_retried(void) {
    const char *commands[] = {" DATA\n", " FEED NPK ", " FEED WATER "};
    for (int mode = 0; mode < 3; mode++) {
        const char *responses[] = {"100 OK N=0 P=0 K=0\n", "100 OK\n", NULL};
        if (mode == 0) responses[1] = NULL;
        if (mode == 2) responses[2] = "204 DEVICE OFF\n";
        device_t d;
        ASSERT_EQ_INT(0, start_peer(commands, responses, mode == 0 ? 2 : 3, 0));
        prepare(&d);
        ASSERT_EQ_INT(0, device_tick(&d, 2000));
        ASSERT_TRUE(d.fert.has_fertilized);
        ASSERT_EQ_INT(0, fert_decide(&d.fert, 600, 0, 0, 0));
        ASSERT_NEAR(mode == 0 ? 0 : 5.0 / 3, d.fert.total.n, 1e-9);
        ASSERT_NEAR(0, d.fert.total.water, 1e-9);
        ASSERT_EQ_INT(mode == 0 ? 0 : mode == 1 ? 999 : 204, d.fert_water_code);
        ASSERT_EQ_INT(0, finish_peer());
    }
}

static void test_total_deadline_includes_both_feeds(void) {
    const char *commands[] = {" DATA\n", " FEED NPK ", " FEED WATER "};
    const char *responses[] = {"100 OK N=0 P=0 K=0\n", "100 OK\n", "100 OK\n"};
    device_t d;
    ASSERT_EQ_INT(0, start_peer(commands, responses, 3, 400));
    prepare(&d);
    int64_t started = sensor_link_now_ms();
    ASSERT_EQ_INT(0, device_tick(&d, 2000));
    int64_t elapsed = sensor_link_now_ms() - started;
    ASSERT_TRUE(elapsed >= 900 && elapsed < 1700);
    ASSERT_EQ_INT(100, d.fert_npk_code);
    ASSERT_EQ_INT(999, d.fert_water_code);
    ASSERT_NEAR(0, d.fert.total.water, 1e-9);
    ASSERT_EQ_INT(0, finish_peer());
}

static void test_direct_does_not_run_automatic_first(void) {
    const char *commands[] = {" FEED NPK ", " FEED WATER "};
    const char *responses[] = {"100 OK\n", "100 OK\n"};
    device_t d; char out[256];
    ASSERT_EQ_INT(0, start_peer(commands, responses, 2, 0));
    prepare(&d);
    char token[17];
    ASSERT_EQ_INT(100, session_connect(&d.sess, "app", 1, 0, token));
    char line[128]; snprintf(line, sizeof line, "%s FERTILIZE", token);
    ASSERT_TRUE(device_handle_line(&d, line, 2000, out, sizeof out) > 0);
    ASSERT_EQ_INT(100, atoi(out));
    ASSERT_NEAR(1, d.fert.total.water, 1e-9);
    ASSERT_EQ_INT(0, finish_peer());
}

int main(void) {
    RUN_TEST(test_npk_parser_rejects_bad_data_atomically); cleanup();
    RUN_TEST(test_each_low_nutrient_and_cooldown); cleanup();
    RUN_TEST(test_partial_or_unconfirmed_feed_is_not_retried); cleanup();
    RUN_TEST(test_total_deadline_includes_both_feeds); cleanup();
    RUN_TEST(test_direct_does_not_run_automatic_first); cleanup();
    return MT_SUMMARY();
}
