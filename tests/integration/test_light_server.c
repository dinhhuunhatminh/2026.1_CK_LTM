#include "device.h"
#include "server.h"
#include "netutil.h"
#include "minitest.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static device_t dev;
static server_t srv;
static device_config_t cfg;
static int fd = -1;
static char root[128], token[17], out[DEVICE_REPLY_MAX];
static int64_t day;
static int setup(void) {
    strcpy(root, "/tmp/light_server_XXXXXX");
    if (!mkdtemp(root)) return -1;
    memset(&cfg, 0, sizeof cfg); cfg.type = DEV_LIGHT; cfg.timescale = 1;
    strcpy(cfg.id, "L01"); strcpy(cfg.password, "1234");
    snprintf(cfg.state_dir, sizeof cfg.state_dir, "%s/state", root);
    snprintf(cfg.log_dir, sizeof cfg.log_dir, "%s/log", root);
    int64_t now = simclock_real_ms();
    if (device_init(&dev, &cfg, now, NULL, 0) != 0) return -1;
    day = (now / 1000 / 86400 + 1) * 86400;
    /* Mốc tương lai cố định trong ngày UTC để test không phụ thuộc giờ máy. */
    simclock_init(&dev.clock, now, (day + 21599) * 1000, 1);
    device_tick(&dev, now);
    return server_open(&srv, &dev, "127.0.0.1", 0, -1);
}
static void cleanup(void) {
    net_close(fd); fd = -1;
    server_close(&srv);
    char path[300];
    snprintf(path, sizeof path, "%s/L01.state", cfg.state_dir); unlink(path);
    snprintf(path, sizeof path, "%s/L01.log", cfg.log_dir); unlink(path);
    rmdir(cfg.state_dir); rmdir(cfg.log_dir); rmdir(root);
}
static int exchange(const char *command, int lines) {
    if (net_send_str(fd, command) != 0) return -1;
    size_t used = 0; int got = 0;
    int64_t deadline = simclock_real_ms() + 2000;
    while (got < lines && used < sizeof out - 1 && simclock_real_ms() < deadline) {
        if (server_step(&srv, 5) != 0) return -1;
        int n = net_recv_timeout(fd, out + used, sizeof out - 1 - used, 5);
        if (n > 0) {
            for (int i = 0; i < n; i++) if (out[used + (size_t)i] == '\n') got++;
            used += (size_t)n;
        } else if (n != NET_ERR_TIMEOUT) return -1;
    }
    out[used] = 0;
    return got >= lines ? atoi(out) : -1;
}
static int ask(const char *command) {
    char line[512]; snprintf(line, sizeof line, "%s %s\n", token, command);
    return exchange(line, 1);
}
static int connect_controller(void) {
    fd = net_tcp_connect("127.0.0.1", srv.tcp_port, 1000);
    if (fd < 0 || exchange("CONNECT controller 1234\n", 1) != 100) return -1;
    memcpy(token, out + 7, 16); token[16] = 0;
    return 0;
}
static void jump(int64_t sec) {
    simclock_init(&dev.clock, simclock_real_ms(), sec * 1000, 1);
}

static void test_tcp_commands_stream_and_override_expiry(void) {
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(0, connect_controller());
    ASSERT_TRUE(strstr(out, "L01 LIGHT 1.0") != NULL);
    ASSERT_EQ_INT(100, ask("SET WATT 150"));
    ASSERT_EQ_INT(100, ask("SET SCHEDULE 06:00-10:00,22:00-02:00"));
    ASSERT_EQ_INT(100, ask("LIGHT ON"));
    ASSERT_EQ_INT(100, ask("STATUS"));
    ASSERT_TRUE(strstr(out, "light=ON watt=150.000 override=ON") != NULL);
    jump(day + 21600);
    ASSERT_EQ_INT(0, server_step(&srv, 0));
    ASSERT_EQ_INT(100, ask("STATUS"));
    ASSERT_TRUE(strstr(out, "light=ON watt=150.000 override=OFF") != NULL);
    /* Một lệnh bị tách ở TCP, hai lệnh tiếp theo cùng một gói. */
    char first[64], rest[256];
    snprintf(first, sizeof first, "%s LI", token);
    ASSERT_EQ_INT(0, net_send_str(fd, first));
    server_step(&srv, 5);
    snprintf(rest, sizeof rest, "GHT OFF\n%s STATUS\n", token);
    ASSERT_EQ_INT(100, exchange(rest, 2));
    ASSERT_TRUE(strstr(out, "light=OFF") != NULL);
    jump(day + 36000);
    ASSERT_EQ_INT(0, server_step(&srv, 0));
    ASSERT_EQ_INT(0, dev.light.override_active);
    ASSERT_EQ_INT(202, ask("SET SCHEDULE 06:00-06:00"));
    ASSERT_EQ_INT(203, ask("FERTILIZE"));
    ASSERT_EQ_INT(100, ask("PARAMS"));
    ASSERT_TRUE(strstr(out, "WATT=150") != NULL);
    ASSERT_EQ_INT(150, ask("LOG 1"));
    /* LOG có dòng thứ hai chưa đọc: kết thúc kết nối ở cleanup. */
}

static void test_timer_without_clients_and_power_resume(void) {
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(0, srv.nclients); ASSERT_EQ_INT(0, dev.light.on);
    jump(day + 21600);
    ASSERT_EQ_INT(0, server_step(&srv, 0));
    ASSERT_EQ_INT(1, dev.light.on);
    jump(day + 36000);
    ASSERT_EQ_INT(0, server_step(&srv, 0));
    ASSERT_EQ_INT(0, dev.light.on);
    ASSERT_EQ_INT(0, connect_controller());
    ASSERT_EQ_INT(100, ask("LIGHT ON"));
    ASSERT_EQ_INT(100, ask("POWER OFF"));
    ASSERT_EQ_INT(0, dev.light.on);
    ASSERT_EQ_INT(204, ask("LIGHT ON"));
    jump(day + 86400 + 21600);
    ASSERT_EQ_INT(0, server_step(&srv, 0));
    ASSERT_EQ_INT(0, dev.light.on);
    ASSERT_EQ_INT(100, ask("POWER ON"));
    ASSERT_EQ_INT(1, dev.light.on);
    ASSERT_EQ_INT(0, dev.light.override_active);
}

static void test_restart_and_authentication(void) {
    ASSERT_EQ_INT(0, setup()); ASSERT_EQ_INT(0, connect_controller());
    ASSERT_EQ_INT(100, ask("SET WATT 400"));
    ASSERT_EQ_INT(100, ask("SET SCHEDULE NONE"));
    ASSERT_EQ_INT(100, ask("LIGHT ON"));
    ASSERT_EQ_INT(100, ask("PASSWD 1234 newpass"));
    net_close(fd); fd = -1; server_close(&srv);
    ASSERT_EQ_INT(0, device_init(&dev, &cfg, simclock_real_ms(), NULL, 0));
    ASSERT_EQ_INT(0, dev.light.on); ASSERT_EQ_INT(0, dev.light.override_active);
    ASSERT_NEAR(400, dev.light.watt, 1e-9);
    ASSERT_EQ_INT(0, server_open(&srv, &dev, "127.0.0.1", 0, -1));
    fd = net_tcp_connect("127.0.0.1", srv.tcp_port, 1000); ASSERT_TRUE(fd >= 0);
    ASSERT_EQ_INT(200, exchange("CONNECT controller 1234\n", 1));
    ASSERT_EQ_INT(201, ask("LIGHT ON"));
    ASSERT_EQ_INT(100, exchange("CONNECT controller newpass\n", 1));
    memcpy(token, out + 7, 16); token[16] = 0;
    ASSERT_EQ_INT(100, ask("LIGHT ON"));
    ASSERT_EQ_INT(1, dev.light.on);
}

int main(void) {
    RUN_TEST(test_tcp_commands_stream_and_override_expiry); cleanup();
    RUN_TEST(test_timer_without_clients_and_power_resume); cleanup();
    RUN_TEST(test_restart_and_authentication); cleanup();
    return MT_SUMMARY();
}
