/* Unit test cho menu CLI: quản lý vườn, quét UDP, kết nối lưu token và tự xác thực lại khi gặp 201. */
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

#include "menu.h"
#include "minitest.h"
#include "netutil.h"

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
                  "1\n"
                  "3\nVườn Sân Thượng\nCải ngọt\n25.5\nTưới sáng\n"
                  "3\nVườn Ban Công\nDâu tây\n12.0\n\n"
                  "1\n"
                  "2\n1\n"
                  "4\n1\nVườn Sân Thượng Mới\nXà lách\n30.0\nĐã sửa\n"
                  "6\n1\n"
                  "2\n\n"
                  "5\n2\n"
                  "0\n"
                  "0\n",
                  out, sizeof out, &m1);

    ASSERT_EQ_INT(1, m1.gardens.count);
    ASSERT_EQ_INT(1, m1.current_garden_id);
    ASSERT_STR_EQ("Vườn Sân Thượng Mới", m1.gardens.items[0].name);
    ASSERT_STR_EQ("Xà lách", m1.gardens.items[0].crop);
    ASSERT_NEAR(30.0, m1.gardens.items[0].area, 1e-6);
    ASSERT_TRUE(strstr(out, "Đã thêm vườn #1") != NULL);
    ASSERT_TRUE(strstr(out, "Đã cập nhật vườn #1") != NULL);
    ASSERT_TRUE(strstr(out, "Đã xóa vườn #2") != NULL);

    run_script_ex(dir, NULL, 0, "1\n1\n0\n0\n", out, sizeof out, &m2);
    ASSERT_STR_EQ(m1.app_id, m2.app_id);
    ASSERT_EQ_INT(1, m2.gardens.count);
    ASSERT_STR_EQ("Vườn Sân Thượng Mới", m2.gardens.items[0].name);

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
                  "2\n"
                  "3\n"
                  "1\n"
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
                  "0\n"
                  "3\n"
                  "0\n",
                  out, sizeof out, &m);

    ASSERT_EQ_INT(1, m.gardens.count);
    ASSERT_STR_EQ("Vườn Hợp Lệ", m.gardens.items[0].name);
    ASSERT_TRUE(strstr(out, "Cảnh báo: file gardens.txt bị lỗi") != NULL);
    ASSERT_TRUE(strstr(out, "Lỗi: vui lòng tạo hoặc chọn một vườn trước") != NULL);
    ASSERT_TRUE(strstr(out, "chưa có thiết bị nào") != NULL);

    ASSERT_EQ_INT(-1, menu_init(NULL, dir, stdin, stdout));
    ASSERT_EQ_INT(-1, menu_set_net_config(NULL, "127.0.0.1", 9999, 100, 100));
    ASSERT_NULL(menu_current_garden(NULL));
    ASSERT_EQ_INT(-1, menu_manage_gardens(NULL));
    ASSERT_EQ_INT(-1, menu_scan_and_add(NULL));
    ASSERT_EQ_INT(-1, menu_manage_devices(NULL));
    ASSERT_EQ_INT(-1, menu_connect_device(NULL, NULL, NULL));
    ASSERT_EQ_INT(-1, menu_send_device_cmd(NULL, NULL, NULL, NULL, NULL));
    ASSERT_EQ_INT(-1, menu_run(NULL));

    cleanup_dir(dir);
}

typedef struct {
    int udp_fd;
    int tcp_fd;
    int tcp_port;
} fake_dev_peer_t;

/*
 * Thiết bị giả phục vụ kịch bản quét + kết nối + thu hồi token 201:
 *   - Nhận 1 gói UDP SCAN -> trả lời DEVICE P01 PUMP <tcp_port>.
 *   - Phiên TCP 1: nhận CONNECT sai mật khẩu -> trả 200 BAD PASSWORD.
 *   - Phiên TCP 2: nhận CONNECT đúng ("1234") -> trả 100 OK tok1111111111111 P01 PUMP 1.0.
 *   - Phiên TCP 3: nhận "tok1111111111111 INFO" -> giả lập token hết hạn trả 201 BAD TOKEN.
 *   - Phiên TCP 4: nhận CONNECT lại ("newpass") -> trả 100 OK tok2222222222222 P01 PUMP 1.0.
 *   - Phiên TCP 5: nhận "tok2222222222222 INFO" -> trả 100 OK id=P01 type=PUMP version=1.0 uptime=10.
 */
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

    /*
     * Kịch bản:
     *   - Tạo vườn #1 (1 -> 3 -> "Vườn 1" -> "Rau" -> "20" -> "" -> 0)
     *   - Quét thiết bị (2) -> chọn thiết bị 1 để thêm vào vườn
     *   - Vào Thiết bị trong vườn (3) -> chọn thiết bị 1:
     *       + Chọn 'a' (Kết nối) với mật khẩu sai "wrongpw" -> báo 200 Sai mật khẩu
     *       + Chọn 'a' (Kết nối) với mật khẩu đúng "1234" -> lưu token tok1111111111111
     *       + Chọn 'd' (Xem INFO) -> server trả 201 BAD TOKEN -> menu tự hỏi lại mật khẩu
     *         -> nhập "newpass" -> lưu token mới tok2222222222222 và lấy được INFO!
     *       + Chọn 'h' (Xóa thiết bị khỏi vườn)
     *   - Thoát (0)
     */
    run_script_ex(dir, "127.0.0.1", scan_port,
                  "1\n3\nVườn 1\nRau\n20\n\n0\n"
                  "2\n1\n"
                  "3\n1\n"
                  "a\nwrongpw\n"
                  "a\n1234\n"
                  "d\nnewpass\n"
                  "h\n"
                  "0\n",
                  out, sizeof out, &m);

    pthread_join(th, NULL);
    net_close(peer.udp_fd);
    net_close(peer.tcp_fd);

    ASSERT_TRUE(strstr(out, "Đã thêm thiết bị P01 (PUMP) vào vườn #1") != NULL);
    ASSERT_TRUE(strstr(out, "Kết nối bị từ chối [200]: Sai mật khẩu") != NULL);
    ASSERT_TRUE(strstr(out, "Kết nối thành công tới P01 (PUMP)") != NULL);
    ASSERT_TRUE(strstr(out, "201:") != NULL);
    ASSERT_TRUE(strstr(out, "Phản hồi [100]: id=P01 type=PUMP version=1.0 uptime=10") != NULL);
    ASSERT_TRUE(strstr(out, "Đã xóa thiết bị P01 khỏi vườn #1") != NULL);
    ASSERT_EQ_INT(0, m.gardens.items[0].device_count);

    cleanup_dir(dir);
}

int main(void) {
    printf("test_menu\n");
    RUN_TEST(test_garden_crud_and_persistence_via_menu);
    RUN_TEST(test_invalid_inputs_do_not_exit_app);
    RUN_TEST(test_scan_connect_reauth_201_and_remove_device);
    return MT_SUMMARY();
}
