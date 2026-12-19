#include "client.h"
#include "device.h"
#include "minitest.h"
#include "network.h"
#include "server.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static char root[128], out[DEVICE_REPLY_MAX], token[17];
static device_t fert, sensor;
static device_config_t cfg;
static server_t sensor_server;
static pid_t child = -1;
static dev_conn_t conn;
static dev_reply_t reply;
static int64_t t0;

static int ask(const char *command) {
    char line[512]; snprintf(line, sizeof line, "%s %s", token, command);
    if (device_handle_line(&fert, line, t0, out, sizeof out) < 0) return -1;
    return atoi(out);
}
static int setup(void) {
    strcpy(root, "/tmp/fert_sensor_XXXXXX");
    if (!mkdtemp(root)) return -1;
    memset(&cfg, 0, sizeof cfg);
    cfg.type = DEV_SENSOR; cfg.timescale = 600;
    strcpy(cfg.id, "S01"); strcpy(cfg.password, "1234");
    snprintf(cfg.state_dir, sizeof cfg.state_dir, "%s/state", root);
    snprintf(cfg.log_dir, sizeof cfg.log_dir, "%s/log", root);
    if (device_init(&sensor, &cfg, simclock_real_ms(), NULL, 0) != 0 ||
        server_open(&sensor_server, &sensor, "127.0.0.1", 0, -1) != 0) return -1;
    child = fork();
    if (child < 0) return -1;
    if (child == 0) {
        for (;;) if (server_step(&sensor_server, 5) != 0) _exit(1);
    }
    int port = sensor_server.tcp_port;
    server_close(&sensor_server);
    if (dev_connect(&conn, "127.0.0.1", port, "aaaaaaaaaaaaaaaa", "1234", 1000, &reply) != 100 ||
        dev_send_cmd(&conn, "SET INTERVAL 1", &reply) != 100) return -1;
    cfg.type = DEV_FERT; cfg.timescale = 1; strcpy(cfg.id, "F01");
    t0 = simclock_real_ms();
    if (device_init(&fert, &cfg, t0, NULL, 0) != 0) return -1;
    device_handle_line(&fert, "CONNECT controller 1234", t0, out, sizeof out);
    memcpy(token, out + 7, 16); token[16] = 0;
    char command[128]; snprintf(command, sizeof command, "SET SENSOR 127.0.0.1 %d 1234", port);
    return ask(command) == 100 ? 0 : -1;
}
static void cleanup(void) {
    dev_close(&conn);
    if (child > 0) { kill(child, SIGTERM); waitpid(child, NULL, 0); child = -1; }
    char path[300];
    const char *ids[] = {"F01", "S01"};
    for (int i = 0; i < 2; i++) {
        snprintf(path, sizeof path, "%s/%s.state", cfg.state_dir, ids[i]); unlink(path);
        snprintf(path, sizeof path, "%s/%s.log", cfg.log_dir, ids[i]); unlink(path);
    }
    rmdir(cfg.state_dir); rmdir(cfg.log_dir); rmdir(root);
}
static double measured(const char *key) {
    if (dev_send_cmd(&conn, "DATA", &reply) != 100) return -1;
    char *value = strstr(reply.detail, key);
    return value ? atof(value + strlen(key)) : -1;
}

static void test_closed_loop_and_cooldown_without_controller(void) {
    server_t server;
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(100, ask("SET NMIN 55"));
    double before_n = measured("N="), before_h = measured("moisture=");
    ASSERT_TRUE(before_n > 45 && before_n < 55);
    ASSERT_EQ_INT(0, server_open(&server, &fert, "127.0.0.1", 0, -1));
    fert.fert_next_check_ms = 0;
    ASSERT_EQ_INT(0, server_step(&server, 0));
    ASSERT_EQ_INT(0, server.nclients);
    ASSERT_NEAR(1, fert.fert.total.water, 1e-9);
    ASSERT_NEAR(5.0 / 3, fert.fert.total.n, 1e-9);
    server_close(&server);
    ASSERT_EQ_INT(0, device_tick(&fert, t0 + 599000));
    ASSERT_NEAR(1, fert.fert.total.water, 1e-9);
    double after = before_n;
    for (int i = 0; i < 30 && after < before_n + 1; i++) { usleep(20000); after = measured("N="); }
    ASSERT_TRUE(after > before_n + 1);
    ASSERT_TRUE(measured("moisture=") > before_h + 6);
    ASSERT_EQ_INT(150, ask("LOG 20"));
    ASSERT_TRUE(strstr(out, "AUTO app=auto fertilized") != NULL);
}

static void test_direct_reauth_restart_and_power(void) {
    device_t restarted;
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(100, ask("SET NPK_RATIO 2:1:3"));
    ASSERT_EQ_INT(100, ask("SET CONC 12"));
    ASSERT_EQ_INT(100, ask("FERTILIZE"));
    ASSERT_NEAR(4, fert.fert.total.n, 1e-9);
    ASSERT_NEAR(2, fert.fert.total.p, 1e-9);
    ASSERT_NEAR(6, fert.fert.total.k, 1e-9);
    char first[17]; strcpy(first, fert.fert_link.token);
    ASSERT_EQ_INT(100, dev_send_cmd(&conn, "PASSWD 1234 1234", &reply));
    ASSERT_EQ_INT(100, ask("FERTILIZE"));
    ASSERT_TRUE(strcmp(first, fert.fert_link.token) != 0);
    ASSERT_NEAR(2, fert.fert.total.water, 1e-9);
    ASSERT_EQ_INT(0, device_init(&restarted, &cfg, t0, NULL, 0));
    ASSERT_STR_EQ(fert.fert_link.app_id, restarted.fert_link.app_id);
    double n, p, k;
    ASSERT_EQ_INT(100, sensor_link_nutrients_before(&restarted.fert_link, &n, &p, &k, sensor_link_now_ms() + 1000));
    ASSERT_EQ_INT(100, ask("POWER OFF"));
    ASSERT_EQ_INT(204, ask("FERTILIZE"));
    ASSERT_EQ_INT(0, device_tick(&fert, t0 + 1000000));
    ASSERT_EQ_INT(100, ask("POWER ON"));
    ASSERT_EQ_INT(100, ask("STATUS"));
    ASSERT_TRUE(strstr(out, "npk_code=100 water_code=100") != NULL);
}

static void test_sensor_off_bad_password_and_disconnect(void) {
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(100, dev_send_cmd(&conn, "POWER OFF", &reply));
    ASSERT_EQ_INT(999, ask("FERTILIZE"));
    ASSERT_EQ_INT(204, fert.fert_npk_code);
    ASSERT_EQ_INT(0, fert.fert_water_code);
    ASSERT_NEAR(0, fert.fert.total.n, 1e-9);
    ASSERT_EQ_INT(0, device_tick(&fert, t0 + 2000));
    ASSERT_EQ_INT(204, fert.fert_sensor_code);
    ASSERT_EQ_INT(100, dev_send_cmd(&conn, "POWER ON", &reply));
    char command[128]; snprintf(command, sizeof command, "SET SENSOR 127.0.0.1 %d wrongpass", fert.fert_link.port);
    ASSERT_EQ_INT(100, ask(command));
    ASSERT_EQ_INT(999, ask("FERTILIZE"));
    ASSERT_EQ_INT(200, fert.fert_npk_code);
    kill(child, SIGTERM); waitpid(child, NULL, 0); child = -1;
    ASSERT_EQ_INT(999, ask("FERTILIZE"));
    ASSERT_NEAR(0, fert.fert.total.water, 1e-9);
}

static void test_direct_command_over_tcp_does_not_double_feed(void) {
    server_t server;
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(100, ask("SET NMIN 60"));
    ASSERT_EQ_INT(0, server_open(&server, &fert, "127.0.0.1", 0, -1));
    int fd = net_tcp_connect("127.0.0.1", server.tcp_port, 1000);
    ASSERT_TRUE(fd >= 0);
    char line[128], buf[256];
    snprintf(line, sizeof line, "%s FERTILIZE\n", token);
    ASSERT_EQ_INT(0, net_send_str(fd, line));
    server_step(&server, 0); server_step(&server, 10);
    int count = net_recv_timeout(fd, buf, sizeof buf - 1, 1000);
    ASSERT_TRUE(count > 0); buf[count] = 0;
    ASSERT_STR_EQ("100 OK npk_code=100 water_code=100\n", buf);
    ASSERT_NEAR(1, fert.fert.total.water, 1e-9);
    net_close(fd); server_close(&server);
}

int main(void) {
    RUN_TEST(test_closed_loop_and_cooldown_without_controller); cleanup();
    RUN_TEST(test_direct_reauth_restart_and_power); cleanup();
    RUN_TEST(test_sensor_off_bad_password_and_disconnect); cleanup();
    RUN_TEST(test_direct_command_over_tcp_does_not_double_feed); cleanup();
    return MT_SUMMARY();
}
