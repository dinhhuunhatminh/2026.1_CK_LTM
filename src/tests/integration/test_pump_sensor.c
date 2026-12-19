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
static device_t pump;
static device_config_t cfg;
static server_t sensor_server;
static device_t sensor;
static pid_t child = -1;
static dev_conn_t sensor_conn;
static dev_reply_t reply;
static int64_t t0;

static int ask(const char *command) {
    char line[512]; snprintf(line, sizeof line, "%s %s", token, command);
    if (device_handle_line(&pump, line, t0, out, sizeof out) < 0) return -1;
    return atoi(out);
}

static int setup(void) {
    strcpy(root, "/tmp/pump_sensor_XXXXXX");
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
    if (dev_connect(&sensor_conn, "127.0.0.1", port, "aaaaaaaaaaaaaaaa", "1234", 1000, &reply) != 100)
        return -1;
    if (dev_send_cmd(&sensor_conn, "SET INTERVAL 1", &reply) != 100) return -1;
    cfg.type = DEV_PUMP; cfg.timescale = 1; strcpy(cfg.id, "P01");
    t0 = simclock_real_ms();
    if (device_init(&pump, &cfg, t0, NULL, 0) != 0) return -1;
    device_handle_line(&pump, "CONNECT controller 1234", t0, out, sizeof out);
    memcpy(token, out + 7, 16); token[16] = 0;
    ask("SET SCHEDULE NONE");
    char command[128]; snprintf(command, sizeof command, "SET SENSOR 127.0.0.1 %d 1234", port);
    return ask(command) == 100 ? 0 : -1;
}

static void cleanup(void) {
    dev_close(&sensor_conn);
    if (child > 0) { kill(child, SIGTERM); waitpid(child, NULL, 0); child = -1; }
    char path[300];
    snprintf(path, sizeof path, "%s/P01.state", cfg.state_dir); unlink(path);
    snprintf(path, sizeof path, "%s/S01.state", cfg.state_dir); unlink(path);
    snprintf(path, sizeof path, "%s/P01.log", cfg.log_dir); unlink(path);
    snprintf(path, sizeof path, "%s/S01.log", cfg.log_dir); unlink(path);
    rmdir(cfg.state_dir); rmdir(cfg.log_dir); rmdir(root);
}

static double measured_moisture(void) {
    if (dev_send_cmd(&sensor_conn, "DATA", &reply) != 100) return -1;
    char *value = strstr(reply.detail, "moisture=");
    return value ? atof(value + 9) : -1;
}

static void test_automatic_watering_closed_loop_and_cooldown(void) {
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(100, ask("SET HMIN 65"));
    double before = measured_moisture();
    ASSERT_TRUE(before > 55 && before < 65);
    ASSERT_EQ_INT(1, device_tick(&pump, t0 + 2000));
    ASSERT_NEAR(2, pump.pump.total_liters, 1e-9);
    ASSERT_EQ_INT(0, device_tick(&pump, t0 + 4000));
    ASSERT_NEAR(2, pump.pump.total_liters, 1e-9);
    double after = before;
    for (int i = 0; i < 30 && after < before + 10; i++) { usleep(20000); after = measured_moisture(); }
    ASSERT_TRUE(after > before + 10);
    ASSERT_EQ_INT(150, ask("LOG 20"));
    ASSERT_TRUE(strstr(out, "AUTO low moisture watered=2.000") != NULL);
    cleanup();
}

static void test_direct_watering_token_reauth_and_restart(void) {
    device_t restarted;
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(100, ask("PUMP 1.5"));
    ASSERT_TRUE(strstr(out, "watered=1.500") != NULL);
    char first[17]; strcpy(first, pump.pump_link.token);
    ASSERT_EQ_INT(100, dev_send_cmd(&sensor_conn, "PASSWD 1234 1234", &reply));
    ASSERT_EQ_INT(100, ask("PUMP 1")); /* token cũ nhận 201 -> CONNECT -> cấp nước một lần */
    ASSERT_TRUE(strcmp(first, pump.pump_link.token) != 0);
    ASSERT_NEAR(2.5, pump.pump.total_liters, 1e-9);
    ASSERT_EQ_INT(0, device_init(&restarted, &cfg, t0, NULL, 0));
    ASSERT_STR_EQ(pump.pump_link.app_id, restarted.pump_link.app_id);
    ASSERT_EQ_INT(100, sensor_link_water(&restarted.pump_link, 0.5));
    ASSERT_EQ_INT(100, ask("POWER OFF"));
    ASSERT_EQ_INT(204, ask("PUMP 1"));
    ASSERT_EQ_INT(0, device_tick(&pump, t0 + 1000000));
    cleanup();
}

static void test_sensor_off_wrong_password_and_disconnect(void) {
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(100, dev_send_cmd(&sensor_conn, "POWER OFF", &reply));
    ASSERT_EQ_INT(999, ask("PUMP 1"));
    ASSERT_TRUE(strstr(out, "code=204") != NULL);
    ASSERT_NEAR(0, pump.pump.total_liters, 1e-9);
    ASSERT_EQ_INT(100, ask("SET HMIN 65"));
    ASSERT_EQ_INT(0, device_tick(&pump, t0 + 2000));
    ASSERT_EQ_INT(204, pump.pump_sensor_code);
    ASSERT_EQ_INT(100, dev_send_cmd(&sensor_conn, "POWER ON", &reply));
    char command[128]; snprintf(command, sizeof command, "SET SENSOR 127.0.0.1 %d wrongpass", pump.pump_link.port);
    ASSERT_EQ_INT(100, ask(command));
    ASSERT_EQ_INT(999, ask("PUMP 1"));
    ASSERT_TRUE(strstr(out, "code=200") != NULL);
    kill(child, SIGTERM); waitpid(child, NULL, 0); child = -1;
    ASSERT_EQ_INT(999, ask("PUMP 1"));
    ASSERT_NEAR(0, pump.pump.total_liters, 1e-9);
    cleanup();
}

static void test_schedule_and_server_timer_without_controller(void) {
    server_t server;
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(100, ask("SET SCHEDULE 06:00"));
    /* Đặt đồng hồ bơm tại đúng 06:00, độ ẩm ~60 <= Hmax. */
    pump.clock.start_sim_ms = 21600LL * 1000;
    pump_resume(&pump.pump, 21600);
    pump.pump_next_check_ms = 0;
    ASSERT_EQ_INT(0, server_open(&server, &pump, "127.0.0.1", 0, -1));
    ASSERT_EQ_INT(0, server_step(&server, 0));
    ASSERT_EQ_INT(0, server.nclients);
    ASSERT_NEAR(2, pump.pump.total_liters, 1e-9);
    ASSERT_EQ_INT(0, server_step(&server, 0));
    ASSERT_NEAR(2, pump.pump.total_liters, 1e-9);
    server_close(&server);
    cleanup();
}

static void test_pump_endpoint_over_tcp(void) {
    server_t server;
    ASSERT_EQ_INT(0, setup());
    ASSERT_EQ_INT(0, server_open(&server, &pump, "127.0.0.1", 0, -1));
    int fd = net_tcp_connect("127.0.0.1", server.tcp_port, 1000);
    ASSERT_TRUE(fd >= 0);
    char line[128], buf[256];
    snprintf(line, sizeof line, "%s PUMP 0.75\n", token);
    ASSERT_EQ_INT(0, net_send_str(fd, line));
    server_step(&server, 0); server_step(&server, 10);
    int n = net_recv_timeout(fd, buf, sizeof buf - 1, 1000);
    ASSERT_TRUE(n > 0); buf[n] = 0;
    ASSERT_STR_EQ("100 OK watered=0.750\n", buf);
    ASSERT_NEAR(0.75, pump.pump.total_liters, 1e-9);
    net_close(fd); server_close(&server);
    cleanup();
}

int main(void) {
    RUN_TEST(test_automatic_watering_closed_loop_and_cooldown);
    cleanup();
    RUN_TEST(test_direct_watering_token_reauth_and_restart);
    cleanup();
    RUN_TEST(test_sensor_off_wrong_password_and_disconnect);
    cleanup();
    RUN_TEST(test_schedule_and_server_timer_without_controller);
    cleanup();
    RUN_TEST(test_pump_endpoint_over_tcp);
    cleanup();
    return MT_SUMMARY();
}
