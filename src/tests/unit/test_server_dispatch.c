/* Socket stubs drive server_step without real network I/O. */
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include "server.h"
#include "minitest.h"

enum { LISTENER = 10, UDP = 11, CLIENT = 12, SECOND = 13 };
static server_t server;
static device_t device;
static int64_t now;
static int tcp_result, udp_result, nonblock_error, pending_fd, ready_fd, poll_error;
static int closes[256], ticks, warnings, tcp_replies, udp_replies, fail_write, recv_error;
static const char *tcp_input;
static const char *udp_inputs[4];
static size_t udp_index;
static char last_reply[256];

int __wrap_net_tcp_listen(const char *host, int port, int backlog) {
    (void)host; (void)port; (void)backlog; return tcp_result;
}
int __wrap_net_udp_bind(const char *host, int port, int reuse) {
    (void)host; (void)port; (void)reuse; return udp_result;
}
int __wrap_net_set_nonblock(int fd, int enabled) {
    (void)enabled; return fd == nonblock_error ? -1 : 0;
}
int __wrap_net_bound_port(int fd) { return fd == LISTENER ? 7001 : 9999; }
int __wrap_net_tcp_accept(int fd, char *host, size_t size, int *port) {
    (void)fd; (void)host; (void)size; (void)port;
    int result = pending_fd;
    pending_fd = -1;
    return result;
}
void __wrap_net_close(int fd) {
    if (fd >= 0 && fd < (int)(sizeof closes / sizeof closes[0])) closes[fd]++;
}
int __wrap_poll(struct pollfd *fds, nfds_t count, int timeout) {
    (void)timeout;
    if (poll_error) {
        errno = poll_error; poll_error = 0; return -1;
    }
    for (nfds_t i = 0; i < count; i++) fds[i].revents = fds[i].fd == ready_fd ? POLLIN : 0;
    return ready_fd >= 0;
}
/* glibc may replace poll() with this checked entry point in optimized builds. */
int __wrap___poll_chk(struct pollfd *fds, nfds_t count, int timeout, size_t bytes) {
    if (count > bytes / sizeof *fds) { errno = EINVAL; return -1; }
    return __wrap_poll(fds, count, timeout);
}
ssize_t __wrap_recv(int fd, void *buffer, size_t size, int flags) {
    (void)fd; (void)flags;
    if (recv_error) { errno = recv_error; return -1; }
    if (!tcp_input) return 0;
    size_t length = strlen(tcp_input);
    if (length > size) return -1;
    memcpy(buffer, tcp_input, length);
    return (ssize_t)length;
}
ssize_t __wrap_recvfrom(int fd, void *buffer, size_t size, int flags,
                        struct sockaddr *from, socklen_t *from_len) {
    (void)fd; (void)flags; (void)from; (void)from_len;
    const char *line = udp_inputs[udp_index];
    if (!line || strlen(line) > size) { errno = EAGAIN; return -1; }
    udp_index++;
    memcpy(buffer, line, strlen(line));
    return (ssize_t)strlen(line);
}
static void save_reply(const void *buffer, size_t size) {
    size_t length = size < sizeof last_reply - 1 ? size : sizeof last_reply - 1;
    memcpy(last_reply, buffer, length);
    last_reply[length] = '\0';
}
ssize_t __wrap_sendto(int fd, const void *buffer, size_t size, int flags,
                      const struct sockaddr *address, socklen_t addr_len) {
    (void)fd; (void)flags; (void)address; (void)addr_len;
    udp_replies++; save_reply(buffer, size); return (ssize_t)size;
}
int __wrap_net_send_all(int fd, const void *buffer, size_t size) {
    (void)fd; tcp_replies++; save_reply(buffer, size); return fail_write ? -1 : 0;
}
int64_t __wrap_simclock_real_ms(void) { return now; }
int __wrap_device_tick(device_t *d, int64_t time) { (void)d; (void)time; ticks++; return 0; }
int __wrap_device_poll_timeout(const device_t *d, int64_t time, int requested) {
    (void)d; (void)time; return requested;
}
void __wrap_device_log(device_t *d, int64_t time, log_source_t source, const char *message) {
    (void)d; (void)time; (void)message;
    if (source == LOG_SRC_WARN) warnings++;
}
int __wrap_device_handle_line(device_t *d, const char *line, int64_t time, char *out, size_t size) {
    (void)d; (void)time; return snprintf(out, size, "100 OK %s\n", line);
}

static void reset(void) {
    memset(&device, 0, sizeof device);
    strcpy(device.id, "S01");
    device.type = DEV_SENSOR;
    memset(&server, 0, sizeof server);
    server.tcp_fd = server.udp_fd = -1;
    memset(closes, 0, sizeof closes);
    memset(udp_inputs, 0, sizeof udp_inputs);
    tcp_input = NULL; udp_index = 0;
    tcp_result = LISTENER; udp_result = UDP;
    nonblock_error = pending_fd = ready_fd = -1;
    poll_error = recv_error = fail_write = 0;
    ticks = warnings = tcp_replies = udp_replies = 0;
    now = 10000;
}

static void test_open_failure_releases_sockets(void) {
    ASSERT_EQ_INT(-1, server_open(NULL, &device, NULL, 0, 0));
    tcp_result = -1;
    ASSERT_EQ_INT(-1, server_open(&server, &device, NULL, 0, 0));
    ASSERT_TRUE(server.reply == NULL);
    tcp_result = LISTENER;
    nonblock_error = UDP;
    ASSERT_EQ_INT(-1, server_open(&server, &device, NULL, 0, 0));
    ASSERT_EQ_INT(1, closes[LISTENER]);
    ASSERT_EQ_INT(1, closes[UDP]);
    ASSERT_EQ_INT(-1, server_step(&server, 0));
}

static void test_poll_udp_and_partial_tcp(void) {
    ASSERT_EQ_INT(0, server_open(&server, &device, NULL, 0, 0));
    udp_inputs[0] = "ignored"; udp_inputs[1] = "SCAN app1\n";
    ready_fd = UDP; poll_error = EINTR;
    ASSERT_EQ_INT(0, server_step(&server, 0));
    ASSERT_EQ_INT(2, ticks);
    ASSERT_EQ_INT(1, udp_replies);
    ASSERT_STR_EQ("DEVICE S01 SENSOR 7001\n", last_reply);
    ready_fd = LISTENER; pending_fd = CLIENT;
    ASSERT_EQ_INT(0, server_step(&server, 0));
    ASSERT_EQ_INT(1, server.nclients);
    ready_fd = CLIENT; tcp_input = "PAR";
    ASSERT_EQ_INT(0, server_step(&server, 0));
    ASSERT_EQ_INT(0, tcp_replies);
    tcp_input = "T\nNEXT\n";
    ASSERT_EQ_INT(0, server_step(&server, 0));
    ASSERT_EQ_INT(2, tcp_replies);
    ASSERT_STR_EQ("100 OK NEXT\n", last_reply);
}

static void test_client_lifecycle_and_io_errors(void) {
    ASSERT_EQ_INT(0, server_open(&server, &device, NULL, 0, -1));
    ready_fd = LISTENER; pending_fd = CLIENT;
    ASSERT_EQ_INT(0, server_step(&server, 0));
    pending_fd = SECOND;
    ASSERT_EQ_INT(0, server_step(&server, 0));
    ready_fd = CLIENT; recv_error = EAGAIN;
    ASSERT_EQ_INT(0, server_step(&server, 0));
    ASSERT_EQ_INT(2, server.nclients);
    recv_error = 0;
    ASSERT_EQ_INT(0, server_step(&server, 0)); /* EOF of the first client */
    ASSERT_EQ_INT(1, server.nclients);
    ASSERT_EQ_INT(SECOND, server.clients[0].fd);
    ready_fd = SECOND; fail_write = 1; tcp_input = "ONE\nTWO\n";
    ASSERT_EQ_INT(0, server_step(&server, 0));
    ASSERT_EQ_INT(1, tcp_replies);
    ASSERT_EQ_INT(0, server.nclients);
    ASSERT_EQ_INT(1, closes[CLIENT]);
    ASSERT_EQ_INT(1, closes[SECOND]);
    poll_error = EIO;
    ASSERT_EQ_INT(-1, server_step(&server, 0));
}

static void test_capacity_and_idle_clients(void) {
    ASSERT_EQ_INT(0, server_open(&server, &device, NULL, 0, -1));
    ready_fd = LISTENER;
    for (int i = 0; i < SERVER_MAX_CLIENTS; i++) {
        pending_fd = 50 + i;
        ASSERT_EQ_INT(0, server_step(&server, 0));
    }
    pending_fd = 200;
    ASSERT_EQ_INT(0, server_step(&server, 0));
    ASSERT_EQ_INT(SERVER_MAX_CLIENTS, server.nclients);
    ASSERT_EQ_INT(1, closes[200]);
    ASSERT_EQ_INT(1, warnings);
    now += SERVER_IDLE_MS + 1;
    ready_fd = -1;
    ASSERT_EQ_INT(0, server_step(&server, 0));
    ASSERT_EQ_INT(0, server.nclients);
    ASSERT_EQ_INT(1, closes[50]);
}

static void test_bad_frame_recovers(void) {
    char input[540];
    memset(input, 'a', sizeof input);
    strcpy(input + sizeof input - 8, "\nNEXT\n");
    ASSERT_EQ_INT(0, server_open(&server, &device, NULL, 0, -1));
    ready_fd = LISTENER; pending_fd = CLIENT;
    ASSERT_EQ_INT(0, server_step(&server, 0));
    ready_fd = CLIENT; tcp_input = input;
    ASSERT_EQ_INT(0, server_step(&server, 0));
    ASSERT_EQ_INT(2, tcp_replies);
    ASSERT_STR_EQ("100 OK NEXT\n", last_reply);
    ASSERT_EQ_INT(1, server.nclients);
}

int main(void) {
    reset(); RUN_TEST(test_open_failure_releases_sockets); server_close(&server);
    reset(); RUN_TEST(test_poll_udp_and_partial_tcp); server_close(&server);
    reset(); RUN_TEST(test_client_lifecycle_and_io_errors); server_close(&server);
    reset(); RUN_TEST(test_capacity_and_idle_clients); server_close(&server);
    reset(); RUN_TEST(test_bad_frame_recovers); server_close(&server);
    return MT_SUMMARY();
}
