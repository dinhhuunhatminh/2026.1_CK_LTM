/*
 * Unit test cho menu CLI đầy đủ:
 *   - Quản lý vườn (CRUD + lưu/đọc file).
 *   - Quét UDP, kết nối lưu token, tự xác thực lại khi nhận 201 BAD TOKEN.
 *   - Các thao tác thiết bị: INFO/STATUS/PARAMS/DATA/HISTORY/LOG, PASSWD, POWER,
 *     SET theo từng loại (SENSOR, PUMP, FERT, LIGHT) và điều khiển trực tiếp
 *     (PUMP, FERTILIZE, LIGHT), bao gồm cả hiển thị lỗi 203 tiếng Việt khi
 *     thiết bị FERT/LIGHT chưa triển khai.
 */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;
#define RMDIR(p) _rmdir(p)
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#define RMDIR(p) rmdir(p)
#endif

#include "client.h"
#include "minitest.h"
#include "network.h"

static void cleanup_dir(const char *dir) {
    char path[256];
    snprintf(path, sizeof path, "%s/%s", dir, APPID_FILENAME);
    remove(path);
    snprintf(path, sizeof path, "%s/%s", dir, GARDEN_FILENAME);
    remove(path);
    snprintf(path, sizeof path, "%s/%s.tmp", dir, GARDEN_FILENAME);
    remove(path);
    RMDIR(dir);
}

static void run_script_ex(const char *dir, const char *scan_host, int scan_port,
                          const char *input_script, char *out_buf, size_t out_sz,
                          menu_t *m_out) {
    const char *in_file = "test_menu_in.tmp";
    const char *out_file = "test_menu_out.tmp";
    FILE *fin, *fout;
    menu_t m;
    size_t n;

    fin = fopen(in_file, "w");
    ASSERT_NOT_NULL(fin);
    fputs(input_script, fin);
    fclose(fin);

    fin = fopen(in_file, "r");
    fout = fopen(out_file, "w");
    ASSERT_NOT_NULL(fin);
    ASSERT_NOT_NULL(fout);

    ASSERT_EQ_INT(0, menu_init(&m, dir, fin, fout));
    if (scan_port > 0) {
        menu_set_net_config(&m, scan_host, scan_port, 120, 1000);
    } else {
        menu_set_net_config(&m, scan_host, 0, 50, 500);
    }
    ASSERT_EQ_INT(0, menu_run(&m));

    fclose(fin);
    fclose(fout);

    fout = fopen(out_file, "r");
    ASSERT_NOT_NULL(fout);
    n = fread(out_buf, 1, out_sz - 1, fout);
    out_buf[n] = '\0';
    fclose(fout);

    remove(in_file);
    remove(out_file);
    if (m_out != NULL) {
        *m_out = m;
    }
}

static void test_garden_crud_and_persistence_via_menu(void) {
    const char *dir = "test_menu_data.tmp";
    char out[8192];
    menu_t m1, m2;

    cleanup_dir(dir);
    run_script_ex(dir, NULL, 0,
                  "1\n"
                  "3\nVườn Sân Thượng\nCải ngọt\n25.5\nTưới sáng\n"
                  "3\nVườn Ban Công\nDâu tây\n12.0\n\n"
                  "1\n"
                  "2\n1\n"
                  "4\n1\nVườn Sân Thượng Mới\nXà lách\n30.0\nĐã sửa\n"
                  "6\n1\n1\n0\n"
                  "2\n\n"
                  "5\n2\n"
                  "0\n",
                  out, sizeof out, &m1);

    ASSERT_EQ_INT(1, m1.gardens.count);
    ASSERT_EQ_INT(1, m1.current_garden_id);
    ASSERT_STR_EQ("Vườn Sân Thượng Mới", m1.gardens.items[0].name);
    ASSERT_STR_EQ("Xà lách", m1.gardens.items[0].crop);
    ASSERT_NEAR(30.0, m1.gardens.items[0].area, 1e-6);
    ASSERT_TRUE(strstr(out, "--- Quản lý vườn ---") == out + 1);
    ASSERT_TRUE(strstr(out, "--- Vườn đang làm việc: Vườn Sân Thượng Mới (#1) ---") != NULL);
    ASSERT_TRUE(strstr(out, "0. Quay lại quản lý vườn") != NULL);
    ASSERT_TRUE(strstr(out, "Tạm biệt.") != NULL);

    run_script_ex(dir, NULL, 0, "1\n0\n", out, sizeof out, &m2);
    ASSERT_STR_EQ(m1.app_id, m2.app_id);
    ASSERT_EQ_INT(1, m2.gardens.count);

    cleanup_dir(dir);
}

static void test_invalid_inputs_do_not_exit_app(void) {
    const char *dir = "test_menu_invalid.tmp";
    char path[256];
    FILE *fp;
    char out[8192];
    menu_t m;

    cleanup_dir(dir);
    ASSERT_EQ_INT(0, menu_init(&m, dir, stdin, stdout));
    snprintf(path, sizeof path, "%s/%s", dir, GARDEN_FILENAME);
    fp = fopen(path, "w");
    ASSERT_NOT_NULL(fp);
    fputs("corrupted_line_outside_block\n", fp);
    fclose(fp);

    run_script_ex(dir, "127.0.0.1", 0,
                  "99\n"
                  "abc\n"
                  "9\n"
                  "2\nxyz\n"
                  "2\n99\n"
                  "3\nVườn Lỗi\nCây\n-5\n\n"
                  "3\n\nCây\n10\n\n"
                  "4\n88\n"
                  "5\n77\n"
                  "6\n66\n"
                  "3\nVườn Hợp Lệ\nCà chua\n18.5\nOK\n"
                  "4\n1\nTên\nCây\nabc\n\n"
                  "6\n1\n3\n0\n0\n0\n",
                  out, sizeof out, &m);

    ASSERT_EQ_INT(1, m.gardens.count);
    ASSERT_STR_EQ("Vườn Hợp Lệ", m.gardens.items[0].name);
    ASSERT_TRUE(strstr(out, "Cảnh báo: file gardens.txt bị lỗi") != NULL);
    ASSERT_TRUE(strstr(out, "chưa có thiết bị nào") != NULL);

    cleanup_dir(dir);
}

typedef struct {
    int udp_fd;
    int tcp_fd;
    int tcp_port;
} fake_dev_peer_t;

static void *fake_device_thread(void *arg) {
    fake_dev_peer_t *p = (fake_dev_peer_t *)arg;
    struct sockaddr_in from;
    socklen_t flen = (socklen_t)sizeof(from);
    char buf[256];
    char reply[128];

    memset(&from, 0, sizeof from);
#ifdef _WIN32
    if (recvfrom((SOCKET)p->udp_fd, buf, (int)(sizeof(buf) - 1), 0,
                 (struct sockaddr *)&from, &flen) > 0) {
        int n = snprintf(reply, sizeof reply, "DEVICE P01 PUMP %d\n", p->tcp_port);
        sendto((SOCKET)p->udp_fd, reply, n, 0, (struct sockaddr *)&from, flen);
    }
#else
    if (recvfrom(p->udp_fd, buf, sizeof(buf) - 1, 0,
                 (struct sockaddr *)&from, &flen) > 0) {
        int n = snprintf(reply, sizeof reply, "DEVICE P01 PUMP %d\n", p->tcp_port);
        (void)sendto(p->udp_fd, reply, (size_t)n, 0, (struct sockaddr *)&from, flen);
    }
#endif

    for (int step = 0; step < 5; step++) {
        int cfd = net_tcp_accept(p->tcp_fd, NULL, 0, NULL);
        if (cfd < 0) break;
        int r = net_recv_timeout(cfd, buf, sizeof(buf) - 1, 1500);
        if (r > 0) {
            buf[r] = '\0';
            if (strstr(buf, "CONNECT ") == buf) {
                if (strstr(buf, " 1234\n") != NULL) {
                    net_send_str(cfd, "100 OK tok1111111111111 P01 PUMP 1.0\n");
                } else if (strstr(buf, " newpass\n") != NULL) {
                    net_send_str(cfd, "100 OK tok2222222222222 P01 PUMP 1.0\n");
                } else {
                    net_send_str(cfd, "200 BAD PASSWORD\n");
                }
            } else if (strstr(buf, "tok1111111111111 ") == buf) {
                net_send_str(cfd, "201 BAD TOKEN\n");
            } else if (strstr(buf, "tok2222222222222 ") == buf) {
                net_send_str(cfd, "100 OK id=P01 type=PUMP version=1.0 uptime=10\n");
            }
        }
        net_close(cfd);
    }
    return NULL;
}

static void test_scan_connect_reauth_201_and_remove_device(void) {
    const char *dir = "test_menu_scan_conn.tmp";
    fake_dev_peer_t peer;
    pthread_t th;
    char out[8192];
    menu_t m;
    int scan_port;

    cleanup_dir(dir);
    peer.udp_fd = net_udp_bind("127.0.0.1", 0, 1);
    peer.tcp_fd = net_tcp_listen("127.0.0.1", 0, 8);
    ASSERT_TRUE(peer.udp_fd >= 0 && peer.tcp_fd >= 0);
    scan_port = net_bound_port(peer.udp_fd);
    peer.tcp_port = net_bound_port(peer.tcp_fd);

    ASSERT_EQ_INT(0, pthread_create(&th, NULL, fake_device_thread, &peer));

    run_script_ex(dir, "127.0.0.1", scan_port,
                  "3\nVườn 1\nRau\n20\n\n6\n1\n"
                  "2\n1\n1\n0\n"
                  "3\n1\n"
                  "a\nwrongpw\n"
                  "a\n1234\n"
                  "d\n1\nnewpass\n0\n"
                  "h\n0\n0\n0\n",
                  out, sizeof out, &m);

    pthread_join(th, NULL);
    net_close(peer.udp_fd);
    net_close(peer.tcp_fd);

    ASSERT_TRUE(strstr(out, "Đã thêm thiết bị P01 (PUMP) vào vườn #1") != NULL);
    ASSERT_TRUE(strstr(out, "thiết bị P01 đã có trong vườn") != NULL);
    ASSERT_TRUE(strstr(out, "Kết nối bị từ chối [200]: Sai mật khẩu") != NULL);
    ASSERT_TRUE(strstr(out, "201:") != NULL);
    ASSERT_TRUE(strstr(out, "id=P01 type=PUMP version=1.0 uptime=10") != NULL);
    ASSERT_EQ_INT(0, m.gardens.items[0].device_count);

    cleanup_dir(dir);
}

/*
 * Thiết bị TCP giả đa năng:
 *   - Chấp nhận N kết nối lệnh liên tiếp (mỗi lệnh 1 kết nối từ menu_send_device_cmd).
 *   - Với FERT/LIGHT giả lập trả về 203 UNSUPPORTED not implemented yet cho lệnh
 *     SET CONC / LIGHT ON để kiểm tra hiển thị lỗi 203 tiếng Việt rõ ràng, hoặc
 *     trả về 100 OK / 150 LOG / 150 HISTORY cho các lệnh còn lại.
 */
typedef struct {
    int tcp_fd;
    int max_reqs;
} mock_multi_srv_t;

static void *mock_multi_server(void *arg) {
    mock_multi_srv_t *s = (mock_multi_srv_t *)arg;
    char buf[256];

    for (int i = 0; i < s->max_reqs; i++) {
        int cfd = net_tcp_accept(s->tcp_fd, NULL, 0, NULL);
        if (cfd < 0) break;
        int n = net_recv_timeout(cfd, buf, sizeof(buf) - 1, 1500);
        if (n > 0) {
            buf[n] = '\0';
            if (strstr(buf, " HISTORY") != NULL) {
                net_send_str(cfd, "150 HISTORY 2\nts=1 moisture=60.0 N=50 P=50 K=50\nts=2 moisture=59.5 N=49 P=49 K=49\n");
            } else if (strstr(buf, " LOG") != NULL) {
                net_send_str(cfd, "150 LOG 1\n2026-11-29 12:00:00 SYS started\n");
            } else if (strstr(buf, " DATA") != NULL) {
                net_send_str(cfd, "100 OK ts=2 moisture=59.5 N=49 P=49 K=49\n");
            } else if (strstr(buf, " STATUS") != NULL) {
                net_send_str(cfd, "100 OK power=ON\n");
            } else if (strstr(buf, " PARAMS") != NULL) {
                net_send_str(cfd, "100 OK HMIN=30 HMAX=70\n");
            } else if (strstr(buf, " PUMP ") != NULL) {
                net_send_str(cfd, "100 OK watered=2.500\n");
            } else if (strstr(buf, " FERTILIZE") != NULL ||
                       strstr(buf, " LIGHT ") != NULL ||
                       strstr(buf, " SET NMIN") != NULL ||
                       strstr(buf, " SET WATT") != NULL) {
                net_send_str(cfd, "203 UNSUPPORTED not implemented yet\n");
            } else {
                net_send_str(cfd, "100 OK\n");
            }
        }
        net_close(cfd);
    }
    return NULL;
}

static void test_all_device_types_menus_and_203_unsupported(void) {
    const char *dir = "test_menu_all_devs.tmp";
    mock_multi_srv_t srv;
    pthread_t th;
    garden_list_t list;
    garden_t *g;
    int gid = 0, port;
    char out[16384];

    cleanup_dir(dir);
    srv.tcp_fd = net_tcp_listen("127.0.0.1", 0, 16);
    ASSERT_TRUE(srv.tcp_fd >= 0);
    port = net_bound_port(srv.tcp_fd);
    /* SENSOR 4 + PUMP 11 + FERT 2 + LIGHT 2; SENSOR f không gửi lệnh mạng.
     * Đợi 20 yêu cầu sẽ treo pthread_join vì kịch bản chỉ gửi 19. */
    srv.max_reqs = 19;

    /* Tạo sẵn 1 vườn chứa đủ 4 loại thiết bị (SENSOR, PUMP, FERT, LIGHT) đã có token */
    garden_list_init(&list);
    ASSERT_EQ_INT(0, garden_add(&list, "Vườn Đủ Thiết Bị", "Rau", 50.0, "", &gid));
    g = garden_find(&list, gid);
    ASSERT_EQ_INT(0, garden_add_device(g, "S01", DEV_SENSOR, "127.0.0.1", port, "tok_sensor_12345"));
    ASSERT_EQ_INT(0, garden_add_device(g, "P01", DEV_PUMP,   "127.0.0.1", port, "tok_pump_1234567"));
    ASSERT_EQ_INT(0, garden_add_device(g, "F01", DEV_FERT,   "127.0.0.1", port, "tok_fert_1234567"));
    ASSERT_EQ_INT(0, garden_add_device(g, "L01", DEV_LIGHT,  "127.0.0.1", port, "tok_light_123456"));
    ASSERT_EQ_INT(0, garden_save(&list, dir));

    ASSERT_EQ_INT(0, pthread_create(&th, NULL, mock_multi_server, &srv));

    /*
     * Kịch bản đi qua đầy đủ các lệnh của cả 4 loại thiết bị:
     *   1) SENSOR (thiết bị 1):
     *      - d -> 4 (DATA), d -> 5 -> 2 (HISTORY 2)
     *      - e -> 1 -> 10 (SET INTERVAL 10)
     *      - f (điều khiển trực tiếp -> báo không áp dụng cho SENSOR)
     *      - g -> 5 (LOG 5)
     *   2) PUMP (thiết bị 2):
     *      - b -> 1234 -> 5678 (PASSWD)
     *      - c -> ON (POWER ON), c -> OFF (POWER OFF)
     *      - d -> 2 (STATUS), d -> 3 (PARAMS)
     *      - e -> 1 -> 35 (SET HMIN 35), e -> 2 -> 75 (SET HMAX 75),
     *        e -> 3 -> 06:00,17:00 (SET SCHEDULE), e -> 4 -> 2.5 (SET VOLUME),
     *        e -> 5 -> 127.0.0.1 -> 7001 -> 1234 (SET SENSOR)
     *      - f -> 2.5 (PUMP 2.5)
     *   3) FERT (thiết bị 3):
     *      - e -> 1 -> 20 (SET NMIN 20 -> nhận 203 UNSUPPORTED)
     *      - f (FERTILIZE -> nhận 203 UNSUPPORTED)
     *   4) LIGHT (thiết bị 4):
     *      - e -> 1 -> 150 (SET WATT 150 -> nhận 203 UNSUPPORTED)
     *      - f -> ON (LIGHT ON -> nhận 203 UNSUPPORTED)
     */
    run_script_ex(dir, "127.0.0.1", 0,
                  /* SENSOR */
                  "6\n1\n3\n1\n"
                  "d\n4\n9\n5\n0\n5\n2\n0\n"
                  "e\n1\n10\n0\n"
                  "f\n"
                  "g\n5\n"
                  "0\n"
                  /* PUMP */
                  "2\n"
                  "b\n1234\n5678\n"
                  "c\n0\n"
                  "c\nON\n"
                  "c\nOFF\n"
                  "d\n2\n3\n0\n"
                  "e\n1\n35\n2\n75\n3\n06:00,17:00\n4\n2.5\n5\n127.0.0.1\n7001\n1234\n0\n"
                  "f\n2.5\n"
                  "0\n"
                  /* FERT */
                  "3\n"
                  "e\n1\n20\n0\n"
                  "f\n"
                  "0\n"
                  /* LIGHT */
                  "4\n"
                  "e\n1\n150\n0\n"
                  "f\n0\n"
                  "f\nON\n"
                  "0\n0\n0\n0\n",
                  out, sizeof out, NULL);

    pthread_join(th, NULL);
    net_close(srv.tcp_fd);

    ASSERT_TRUE(strstr(out, "Phản hồi [150 HISTORY] (2 dòng)") != NULL);
    ASSERT_TRUE(strstr(out, "Phản hồi [150 LOG] (1 dòng)") != NULL);
    ASSERT_TRUE(strstr(out, "Thiết bị cảm biến (SENSOR) không có lệnh điều khiển trực tiếp") != NULL);
    ASSERT_TRUE(strstr(out, "watered=2.500") != NULL);
    ASSERT_TRUE(strstr(out, "Lỗi [203] Lệnh không hỗ trợ cho loại thiết bị này: not implemented yet") != NULL);
    ASSERT_TRUE(strstr(out, "0. Quay lại danh sách thiết bị") != NULL);
    ASSERT_TRUE(strstr(out, "0. Quay lại menu vườn") != NULL);

    cleanup_dir(dir);
}

int main(void) {
    printf("test_menu\n");
    RUN_TEST(test_garden_crud_and_persistence_via_menu);
    RUN_TEST(test_invalid_inputs_do_not_exit_app);
    RUN_TEST(test_scan_connect_reauth_201_and_remove_device);
    RUN_TEST(test_all_device_types_menus_and_203_unsupported);
    return MT_SUMMARY();
}
