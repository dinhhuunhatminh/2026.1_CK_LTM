/*
 * Integration test: kết hợp các module phía controller (appid, garden, scan, client)
 * với thiết bị thật (device_t + server_t) chạy trên 127.0.0.1.
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "garden.h"
#include "client.h"
#include "device.h"
#include "garden.h"
#include "client.h"
#include "minitest.h"
#include "client.h"
#include "server.h"

static device_t g_dev;
static server_t g_srv;
static char     g_root[128];
static volatile int g_running = 0;
static pthread_t g_thread;

static void *server_loop(void *arg) {
    (void)arg;
    while (g_running) {
        server_step(&g_srv, 5);
    }
    return NULL;
}

static int start_real_device(dev_type_t type, const char *id, const char *pw) {
    device_config_t cfg;

    snprintf(g_root, sizeof g_root, "/tmp/ctrldev_test_XXXXXX");
    if (mkdtemp(g_root) == NULL) {
        g_root[0] = '\0';
        return -1;
    }
    memset(&cfg, 0, sizeof cfg);
    cfg.type = type;
    snprintf(cfg.id, sizeof cfg.id, "%s", id);
    snprintf(cfg.password, sizeof cfg.password, "%s", pw);
    snprintf(cfg.state_dir, sizeof cfg.state_dir, "%s/state", g_root);
    snprintf(cfg.log_dir, sizeof cfg.log_dir, "%s/log", g_root);
    cfg.timescale = 1.0;

    if (device_init(&g_dev, &cfg, 1700000000000LL, NULL, 0) != 0) {
        return -1;
    }
    if (server_open(&g_srv, &g_dev, "127.0.0.1", 0, 0) != 0) {
        return -1;
    }
    g_running = 1;
    if (pthread_create(&g_thread, NULL, server_loop, NULL) != 0) {
        g_running = 0;
        server_close(&g_srv);
        return -1;
    }
    return 0;
}

static void stop_real_device(void) {
    char cmd[200];

    if (g_running) {
        g_running = 0;
        pthread_join(g_thread, NULL);
    }
    server_close(&g_srv);
    if (g_root[0]) {
        snprintf(cmd, sizeof cmd, "rm -rf '%s'", g_root);
        if (system(cmd) != 0) {
            /* chỉ dọn thư mục tạm */
        }
        g_root[0] = '\0';
    }
}

static void test_scan_connect_commands_and_garden_persist(void) {
    char ctrl_dir[160];
    char app_id[APPID_BUF_SIZE];
    scan_device_t found[8];
    garden_list_t gardens, loaded;
    garden_t *g;
    int gid = 0;
    dev_conn_t conn;
    dev_reply_t rep;
    int n;

    ASSERT_EQ_INT(0, start_real_device(DEV_PUMP, "P01", "1234"));
    snprintf(ctrl_dir, sizeof ctrl_dir, "%s/ctrl", g_root);

    /* 1. Sinh app_id cho controller */
    ASSERT_EQ_INT(0, appid_get(ctrl_dir, app_id, sizeof app_id));

    /* 2. Quét thiết bị qua UDP trên cổng scan của server */
    n = scan_devices("127.0.0.1", g_srv.scan_port, app_id, 150, found, 8);
    ASSERT_EQ_INT(1, n);
    ASSERT_STR_EQ("P01", found[0].device_id);
    ASSERT_EQ_INT(DEV_PUMP, found[0].type);
    ASSERT_EQ_INT(g_srv.tcp_port, found[0].tcp_port);

    /* 3. Tạo vườn và thêm thiết bị vừa quét được vào vườn */
    garden_list_init(&gardens);
    ASSERT_EQ_INT(0, garden_add(&gardens, "Vườn Thử Nghiệm", "Cải xanh", 20.0, "", &gid));
    g = garden_find(&gardens, gid);
    ASSERT_NOT_NULL(g);
    ASSERT_EQ_INT(0, garden_add_device(g, found[0].device_id, found[0].type,
                                       found[0].host, found[0].tcp_port, NULL));

    /* 4. Kết nối sai mật khẩu -> 200 BAD PASSWORD */
    ASSERT_EQ_INT(PROTO_BAD_PASSWORD,
                  dev_connect(&conn, found[0].host, found[0].tcp_port,
                              app_id, "sai_mk", 1000, &rep));

    /* 5. Kết nối đúng mật khẩu -> 100 OK, lưu lại token vào vườn */
    ASSERT_EQ_INT(PROTO_OK,
                  dev_connect(&conn, found[0].host, found[0].tcp_port,
                              app_id, "1234", 1000, &rep));
    ASSERT_STR_EQ("P01", conn.device_id);
    ASSERT_EQ_INT(DEV_PUMP, conn.type);
    ASSERT_EQ_INT(0, garden_set_device_token(g, "P01", conn.token));
    ASSERT_EQ_INT(0, garden_save(&gardens, ctrl_dir));
    ASSERT_EQ_INT(GARDEN_OK, garden_load(&loaded, ctrl_dir));
    ASSERT_STR_EQ(conn.token, garden_find_device(garden_find(&loaded, gid), "P01")->token);

    /* 6. Gửi các lệnh chung: INFO, STATUS, POWER OFF, POWER ON, LOG */
    ASSERT_EQ_INT(PROTO_OK, dev_send_cmd(&conn, "INFO", &rep));
    ASSERT_TRUE(strstr(rep.detail, "id=P01") != NULL);

    ASSERT_EQ_INT(PROTO_OK, dev_send_cmd(&conn, "POWER OFF", &rep));
    ASSERT_EQ_INT(PROTO_OK, dev_send_cmd(&conn, "STATUS", &rep));
    ASSERT_TRUE(strstr(rep.detail, "power=OFF moisture=") == rep.detail);

    ASSERT_EQ_INT(PROTO_OK, dev_send_cmd(&conn, "POWER ON", &rep));
    ASSERT_EQ_INT(PROTO_MULTI, dev_send_cmd(&conn, "LOG 5", &rep));
    ASSERT_EQ_INT(1, rep.is_multi);
    ASSERT_STR_EQ("LOG", rep.multi_tag);
    ASSERT_TRUE(rep.line_count >= 3);

    dev_close(&conn);
    stop_real_device();
}

static void test_passwd_change_revokes_other_app_token(void) {
    dev_conn_t c1, c2;
    dev_reply_t rep;
    char saved_tok2[PROTO_MAX_TOKEN];

    ASSERT_EQ_INT(0, start_real_device(DEV_SENSOR, "S01", "1234"));

    /* Hai ứng dụng cùng xác thực vào thiết bị S01 */
    ASSERT_EQ_INT(PROTO_OK,
                  dev_connect(&c1, "127.0.0.1", g_srv.tcp_port,
                              "1111111111111111", "1234", 1000, &rep));
    ASSERT_EQ_INT(PROTO_OK,
                  dev_connect(&c2, "127.0.0.1", g_srv.tcp_port,
                              "2222222222222222", "1234", 1000, &rep));
    strcpy(saved_tok2, c2.token);
    dev_close(&c2);

    /* Ứng dụng 1 đổi mật khẩu -> thu hồi token của ứng dụng 2 */
    ASSERT_EQ_INT(PROTO_OK, dev_send_cmd(&c1, "PASSWD 1234 newpass99", &rep));

    /* Ứng dụng 2 mở lại kết nối bằng token cũ đã lưu -> bị từ chối 201 BAD TOKEN */
    ASSERT_EQ_INT(0, dev_open_with_token(&c2, "127.0.0.1", g_srv.tcp_port, saved_tok2, 1000));
    ASSERT_EQ_INT(PROTO_BAD_TOKEN, dev_send_cmd(&c2, "INFO", &rep));
    dev_close(&c2);

    /* Ứng dụng 2 kết nối lại bằng mật khẩu mới -> thành công và dùng được bình thường */
    ASSERT_EQ_INT(PROTO_OK,
                  dev_connect(&c2, "127.0.0.1", g_srv.tcp_port,
                              "2222222222222222", "newpass99", 1000, &rep));
    ASSERT_EQ_INT(PROTO_OK, dev_send_cmd(&c2, "INFO", &rep));

    ASSERT_EQ_INT(PROTO_OK, dev_send_cmd(&c2, "SET INTERVAL 1", &rep));
    ASSERT_EQ_INT(PROTO_OK, dev_send_cmd(&c2, "FEED WATER 2", &rep));
    ASSERT_EQ_INT(PROTO_OK, dev_send_cmd(&c2, "FEED NPK 1 2 3", &rep));
    ASSERT_EQ_INT(PROTO_OK, dev_send_cmd(&c2, "DATA", &rep));
    ASSERT_TRUE(strstr(rep.detail, "moisture=") != NULL);
    ASSERT_EQ_INT(PROTO_MULTI, dev_send_cmd(&c2, "HISTORY 10000", &rep));
    ASSERT_STR_EQ("HISTORY", rep.multi_tag);
    ASSERT_EQ_INT(100, rep.line_count);
    ASSERT_EQ_INT(PROTO_OK, dev_send_cmd(&c2, "PARAMS", &rep));
    ASSERT_STR_EQ("INTERVAL=1", rep.detail);

    dev_close(&c1);
    dev_close(&c2);
    stop_real_device();
}

static void test_menu_scan_connect_and_reauth_with_real_device(void) {
    char ctrl_dir[160], in_path[180], out_path[180];
    char out_buf[8192];
    FILE *fin, *fout;
    menu_t m;
    dev_conn_t other;
    dev_reply_t rep;
    garden_t *g;
    garden_device_t *d;
    size_t n;

    ASSERT_EQ_INT(0, start_real_device(DEV_PUMP, "P01", "1234"));
    snprintf(ctrl_dir, sizeof ctrl_dir, "%s/menu_ctrl", g_root);
    snprintf(in_path, sizeof in_path, "%s/menu_in.txt", g_root);
    snprintf(out_path, sizeof out_path, "%s/menu_out.txt", g_root);

    /*
     * Phiên 1 qua menu: tạo vườn #1, quét UDP lấy P01, kết nối bằng mật khẩu "1234"
     * để lưu token vào gardens.txt.
     */
    fin = fopen(in_path, "w");
    ASSERT_NOT_NULL(fin);
    fputs("1\n3\nVườn Thực Tế\nCà chua\n30\n\n0\n"
          "2\n1\n"
          "3\n1\na\n1234\n0\n"
          "0\n", fin);
    fclose(fin);

    fin = fopen(in_path, "r");
    fout = fopen(out_path, "w");
    ASSERT_EQ_INT(0, menu_init(&m, ctrl_dir, fin, fout));
    menu_set_net_config(&m, "127.0.0.1", g_srv.scan_port, 150, 1000);
    ASSERT_EQ_INT(0, menu_run(&m));
    fclose(fin);
    fclose(fout);

    g = menu_current_garden(&m);
    ASSERT_NOT_NULL(g);
    d = garden_find_device(g, "P01");
    ASSERT_NOT_NULL(d);
    ASSERT_TRUE(strlen(d->token) == 16);

    /* Một ứng dụng khác đổi mật khẩu thiết bị sang "5678" làm token đã lưu bị thu hồi (201) */
    ASSERT_EQ_INT(PROTO_OK,
                  dev_connect(&other, "127.0.0.1", g_srv.tcp_port,
                              "abcdef0123456789", "1234", 1000, &rep));
    ASSERT_EQ_INT(PROTO_OK, dev_send_cmd(&other, "PASSWD 1234 5678", &rep));
    dev_close(&other);

    /*
     * Phiên 2 qua menu: nạp lại gardens.txt với token cũ, chọn xem INFO ('d' -> '1') ->
     * bị 201 BAD TOKEN -> menu tự yêu cầu mật khẩu mới ("5678"), lưu token mới và trả về INFO.
     * Tiếp tục thiết lập thông số bơm (SET HMIN 35, SET SCHEDULE 06:30,17:30) và xem PARAMS, LOG.
     */
    fin = fopen(in_path, "w");
    ASSERT_NOT_NULL(fin);
    fputs("3\n1\n"
          "d\n1\n5678\n"
          "e\n1\n35\n"
          "e\n3\n06:30,17:30\n"
          "d\n3\n"
          "g\n3\n"
          "0\n0\n", fin);
    fclose(fin);

    fin = fopen(in_path, "r");
    fout = fopen(out_path, "w");
    ASSERT_EQ_INT(0, menu_init(&m, ctrl_dir, fin, fout));
    menu_set_net_config(&m, "127.0.0.1", g_srv.scan_port, 150, 1000);
    ASSERT_EQ_INT(0, menu_run(&m));
    fclose(fin);
    fclose(fout);

    fout = fopen(out_path, "r");
    n = fread(out_buf, 1, sizeof(out_buf) - 1, fout);
    out_buf[n] = '\0';
    fclose(fout);

    ASSERT_TRUE(strstr(out_buf, "201:") != NULL);
    ASSERT_TRUE(strstr(out_buf, "id=P01 type=PUMP") != NULL);
    ASSERT_TRUE(strstr(out_buf, "HMIN=35") != NULL);
    ASSERT_TRUE(strstr(out_buf, "SCHEDULE=06:30,17:30") != NULL);
    ASSERT_TRUE(strstr(out_buf, "Phản hồi [150 LOG]") != NULL);

    stop_real_device();
}

typedef struct {
    server_t     srv;
    volatile int running;
    pthread_t    th;
} bg_srv_t;

static void *bg_server_loop(void *arg) {
    bg_srv_t *bg = (bg_srv_t *)arg;
    while (bg->running) {
        server_step(&bg->srv, 5);
    }
    return NULL;
}

static void test_menu_fert_with_real_device(void) {
    device_t s_dev;
    bg_srv_t s_bg;
    device_config_t scfg;
    char ctrl_dir[160], in_path[180], out_path[180];
    char out_buf[16384];
    FILE *fin, *fout;
    menu_t m;
    size_t n;

    ASSERT_EQ_INT(0, start_real_device(DEV_FERT, "F01", "1234"));
    memset(&scfg, 0, sizeof scfg);
    scfg.type = DEV_SENSOR;
    snprintf(scfg.id, sizeof scfg.id, "S01");
    snprintf(scfg.password, sizeof scfg.password, "1234");
    snprintf(scfg.state_dir, sizeof scfg.state_dir, "%s/s_state", g_root);
    snprintf(scfg.log_dir, sizeof scfg.log_dir, "%s/s_log", g_root);
    scfg.timescale = 1.0;
    ASSERT_EQ_INT(0, device_init(&s_dev, &scfg, 1700000000000LL, NULL, 0));
    ASSERT_EQ_INT(0, server_open(&s_bg.srv, &s_dev, "127.0.0.1", 0, -1));
    s_bg.running = 1;
    ASSERT_EQ_INT(0, pthread_create(&s_bg.th, NULL, bg_server_loop, &s_bg));

    snprintf(ctrl_dir, sizeof ctrl_dir, "%s/fert_ctrl", g_root);
    snprintf(in_path, sizeof in_path, "%s/fert_in.txt", g_root);
    snprintf(out_path, sizeof out_path, "%s/fert_out.txt", g_root);

    /*
     * Kịch bản menu với FERT thật + SENSOR thật:
     *   - Tạo vườn #1 -> quét UDP lấy F01 -> vào thiết bị F01
     *   - Kết nối mật khẩu "1234"
     *   - Thiết lập thông số hợp lệ: NMIN=55, CONC=6, VOLUME=1, NPK_RATIO=2:1:3, SENSOR
     *   - Thử thông số sai (NMIN=-5) -> nhận 202 BAD ARGUMENT
     *   - Bón phân trực tiếp (f) -> 100 OK npk_code=100 water_code=100
     *   - Xem STATUS, PARAMS, LOG 5
     *   - POWER OFF -> thử bón trực tiếp (f) -> 204 DEVICE OFF -> POWER ON
     */
    fin = fopen(in_path, "w");
    ASSERT_NOT_NULL(fin);
    fprintf(fin,
            "1\n3\nVườn Bón Phân\nHoa hồng\n25\n\n0\n"
            "2\n1\n"
            "3\n1\n"
            "a\n1234\n"
            "e\n1\n55\n"
            "e\n4\n6\n"
            "e\n5\n1\n"
            "e\n6\n2:1:3\n"
            "e\n7\n127.0.0.1\n%d\n1234\n"
            "e\n1\n-5\n"
            "f\n"
            "d\n2\n"
            "d\n3\n"
            "g\n5\n"
            "c\nOFF\n"
            "f\n"
            "c\nON\n"
            "0\n0\n",
            s_bg.srv.tcp_port);
    fclose(fin);

    fin = fopen(in_path, "r");
    fout = fopen(out_path, "w");
    ASSERT_NOT_NULL(fin);
    ASSERT_NOT_NULL(fout);
    ASSERT_EQ_INT(0, menu_init(&m, ctrl_dir, fin, fout));
    menu_set_net_config(&m, "127.0.0.1", g_srv.scan_port, 150, 2000);
    ASSERT_EQ_INT(0, menu_run(&m));
    fclose(fin);
    fclose(fout);

    fout = fopen(out_path, "r");
    ASSERT_NOT_NULL(fout);
    n = fread(out_buf, 1, sizeof(out_buf) - 1, fout);
    out_buf[n] = '\0';
    fclose(fout);

    ASSERT_TRUE(strstr(out_buf, "Đã thêm thiết bị F01 (FERT)") != NULL);
    ASSERT_TRUE(strstr(out_buf, "Kết nối thành công tới F01 (FERT)") != NULL);
    ASSERT_TRUE(strstr(out_buf, "Lỗi [202]") != NULL);
    ASSERT_TRUE(strstr(out_buf, "npk_code=100 water_code=100") != NULL);
    ASSERT_TRUE(strstr(out_buf, "added_N=2.000 added_P=1.000 added_K=3.000") != NULL);
    ASSERT_TRUE(strstr(out_buf, "NMIN=55") != NULL);
    ASSERT_TRUE(strstr(out_buf, "NPK_RATIO=2:1:3") != NULL);
    ASSERT_TRUE(strstr(out_buf, "Phản hồi [150 LOG]") != NULL);
    ASSERT_TRUE(strstr(out_buf, "Lỗi [204]") != NULL);

    s_bg.running = 0;
    pthread_join(s_bg.th, NULL);
    server_close(&s_bg.srv);
    stop_real_device();
}

static void test_menu_light_with_real_device(void) {
    char ctrl_dir[160], in_path[180], out_path[180];
    char out_buf[16384];
    FILE *fin, *fout;
    menu_t m;
    size_t n;

    ASSERT_EQ_INT(0, start_real_device(DEV_LIGHT, "L01", "1234"));
    snprintf(ctrl_dir, sizeof ctrl_dir, "%s/light_ctrl", g_root);
    snprintf(in_path, sizeof in_path, "%s/light_in.txt", g_root);
    snprintf(out_path, sizeof out_path, "%s/light_out.txt", g_root);

    /*
     * Kịch bản menu với LIGHT thật:
     *   - Tạo vườn #1 -> quét UDP lấy L01 -> vào thiết bị L01
     *   - Kết nối mật khẩu "1234"
     *   - Thiết lập WATT=150, SCHEDULE=06:00-10:00,22:00-02:00
     *   - Thử WATT=999 -> nhận 202 BAD ARGUMENT
     *   - Bật đèn trực tiếp (LIGHT ON) -> xem STATUS (light=ON override=ON)
     *   - Tắt đèn trực tiếp (LIGHT OFF) -> xem STATUS (light=OFF)
     *   - Xem PARAMS, LOG 5
     *   - POWER OFF -> thử LIGHT ON -> nhận 204 DEVICE OFF -> POWER ON
     */
    fin = fopen(in_path, "w");
    ASSERT_NOT_NULL(fin);
    fputs("1\n3\nVườn Đèn\nLan\n15\n\n0\n"
          "2\n1\n"
          "3\n1\n"
          "a\n1234\n"
          "e\n1\n150\n"
          "e\n2\n06:00-10:00,22:00-02:00\n"
          "e\n1\n999\n"
          "f\nON\n"
          "d\n2\n"
          "f\nOFF\n"
          "d\n2\n"
          "d\n3\n"
          "g\n5\n"
          "c\nOFF\n"
          "f\nON\n"
          "c\nON\n"
          "0\n0\n", fin);
    fclose(fin);

    fin = fopen(in_path, "r");
    fout = fopen(out_path, "w");
    ASSERT_NOT_NULL(fin);
    ASSERT_NOT_NULL(fout);
    ASSERT_EQ_INT(0, menu_init(&m, ctrl_dir, fin, fout));
    menu_set_net_config(&m, "127.0.0.1", g_srv.scan_port, 150, 1000);
    ASSERT_EQ_INT(0, menu_run(&m));
    fclose(fin);
    fclose(fout);

    fout = fopen(out_path, "r");
    ASSERT_NOT_NULL(fout);
    n = fread(out_buf, 1, sizeof(out_buf) - 1, fout);
    out_buf[n] = '\0';
    fclose(fout);

    ASSERT_TRUE(strstr(out_buf, "Đã thêm thiết bị L01 (LIGHT)") != NULL);
    ASSERT_TRUE(strstr(out_buf, "Kết nối thành công tới L01 (LIGHT)") != NULL);
    ASSERT_TRUE(strstr(out_buf, "Lỗi [202]") != NULL);
    ASSERT_TRUE(strstr(out_buf, "light=ON watt=150.000 override=ON") != NULL);
    ASSERT_TRUE(strstr(out_buf, "light=OFF watt=150.000 override=ON") != NULL);
    ASSERT_TRUE(strstr(out_buf, "WATT=150") != NULL);
    ASSERT_TRUE(strstr(out_buf, "SCHEDULE=06:00-10:00,22:00-02:00") != NULL);
    ASSERT_TRUE(strstr(out_buf, "Phản hồi [150 LOG]") != NULL);
    ASSERT_TRUE(strstr(out_buf, "Lỗi [204]") != NULL);

    stop_real_device();
}

int main(void) {
    printf("test_controller_device\n");
    RUN_TEST(test_scan_connect_commands_and_garden_persist);
    RUN_TEST(test_passwd_change_revokes_other_app_token);
    RUN_TEST(test_menu_scan_connect_and_reauth_with_real_device);
    RUN_TEST(test_menu_fert_with_real_device);
    RUN_TEST(test_menu_light_with_real_device);
    return MT_SUMMARY();
}
