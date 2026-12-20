#ifndef GARDEN_DEVICE_H
#define GARDEN_DEVICE_H

#include <stddef.h>
#include <stdint.h>
#include "support.h"
#include "protocol.h"
#include "device_types.h"
#include <stdio.h>

/*
 * device.h - lõi của một thiết bị mô phỏng: trạng thái và xử lý từng dòng lệnh.
 *
 * Bộ điều phối nhận và trả từng dòng văn bản. server.c quản lý socket từ
 * controller; sensor_link.c quản lý kết nối từ bơm hoặc bộ bón phân đến cảm biến.
 *
 * Lệnh chung cho mọi loại thiết bị (DESIGN.md mục 3.4, 3.6):
 *   CONNECT <app_id> <password>   -> 100 OK <token> <id> <type> <version>
 *   <token> INFO                  -> 100 OK id=.. type=.. version=.. uptime=..
 *   <token> STATUS                -> 100 OK power=ON|OFF
 *   <token> PARAMS                -> 100 OK k1=v1 k2=v2 ...
 *   <token> POWER ON|OFF          -> 100 OK
 *   <token> PASSWD <cũ> <mới>     -> 100 OK  (thu hồi mọi token khác, lưu file)
 *   <token> LOG [n]               -> 150 LOG <N> + N dòng
 *
 * SENSOR hỗ trợ SET INTERVAL, DATA, HISTORY, FEED WATER/NPK.
 * PUMP hỗ trợ SET HMIN/HMAX/SCHEDULE/VOLUME/SENSOR và PUMP <lít>.
 * FERT hỗ trợ các tham số NPK, SENSOR và FERTILIZE.
 * LIGHT hỗ trợ SET WATT/SCHEDULE và LIGHT ON/OFF.
 */



#define DEVICE_VERSION        "1.0"
#define DEVICE_ID_MAX         16
#define DEVICE_PATH_MAX       256
#define DEVICE_PASS_BUF       128    /* đủ chứa mật khẩu sai quy cách để báo lỗi rõ ràng */
#define DEVICE_REPLY_MAX      65536  /* bộ đệm phản hồi, đủ cho LOG tối đa */
#define DEVICE_LOG_MAX_LINES  100    /* LOG n bị giới hạn ở mức này */
#define DEVICE_HISTORY_MAX_LINES 100 /* tương thích bộ đọc nhiều dòng của client */

/* Cấu hình khởi tạo, thường lấy từ tham số dòng lệnh. */
typedef struct {
    dev_type_t type;
    char       id[DEVICE_ID_MAX + 1];
    char       password[DEVICE_PASS_BUF]; /* chỉ dùng khi chưa có file trạng thái */
    char       state_dir[DEVICE_PATH_MAX]; /* rỗng = không lưu trạng thái */
    char       log_dir[DEVICE_PATH_MAX];
    double     timescale;                  /* hệ số tăng tốc đồng hồ giả lập, > 0 */
} device_config_t;

typedef struct {
    dev_type_t type;
    char       id[DEVICE_ID_MAX + 1];
    store_t    store;   /* mật khẩu + tham số */
    session_t  sess;    /* ứng dụng đã xác thực */
    logger_t   log;
    simclock_t clock;
    sensor_t   sensor;
    size_t     pending_samples;
    pump_t     pump;
    sensor_link_t pump_link;
    int64_t    pump_next_check_ms;
    double     pump_moisture; /* -1 nếu chưa đọc được cảm biến */
    int        pump_sensor_code;
    fert_t     fert;
    sensor_link_t fert_link; /* transport cảm biến dùng chung với bơm */
    int64_t    fert_next_check_ms;
    double     fert_n, fert_p, fert_k; /* mẫu gần nhất, -1 nếu chưa đọc được */
    int        fert_sensor_code;
    int        fert_npk_code, fert_water_code; /* 0 = chưa gửi ở lần thử gần nhất */
    light_t    light;
    int        power;   /* 1 = bật, 0 = tắt */
    int64_t    start_sim_sec;
    char       state_dir[DEVICE_PATH_MAX];
} device_t;

/*
 * Khởi tạo thiết bị (DESIGN.md mục 4.1):
 *   - nếu <state_dir>/<id>.state tồn tại thì dùng giá trị trong file (mật khẩu đã
 *     đổi, tham số đã chỉnh) và bỏ qua cfg->password;
 *   - ngược lại dùng cfg->password (phải hợp lệ) và lưu trạng thái ban đầu.
 * Tạo thư mục log nếu chưa có và ghi dòng SYS khởi động.
 * Trả về 0 nếu thành công; -1 nếu tham số sai; -2 nếu lỗi trạng thái/mật khẩu/log.
 * Khi lỗi, err (nếu khác NULL) chứa thông báo cho người dùng.
 */
int device_init(device_t *d, const device_config_t *cfg, int64_t real_now_ms,
                char *err, size_t err_sz);

/*
 * Xử lý một dòng lệnh (không gồm '\n') và dựng phản hồi vào out (kết thúc '\n';
 * phản hồi nhiều dòng thì mỗi dòng kết thúc '\n').
 * Trả về số byte của phản hồi, hoặc -1 nếu tham số sai / bộ đệm không đủ.
 * Luôn có phản hồi cho mọi dòng, kể cả dòng sai cú pháp.
 */
int device_handle_line(device_t *d, const char *line, int64_t real_now_ms,
                       char *out, size_t out_sz);

/* Ghi một dòng log với giờ giả lập ứng với real_now_ms. msg không được là định dạng printf. */
void device_log(device_t *d, int64_t real_now_ms, log_source_t src, const char *msg);

/* Chạy tự động khi không có client: SENSOR trả số mẫu, PUMP/FERT trả số lần thành công. */
int device_tick(device_t *d, int64_t real_now_ms);

/* Giới hạn timeout poll theo mốc đo kế tiếp và tối đa 1 giây thật. */
int device_poll_timeout(const device_t *d, int64_t real_now_ms, int requested_ms);

/*
 * options.h - phân tích tham số dòng lệnh của device_sim.
 *
 *   device_sim --type sensor|pump|fert|light --id <ID> --port <cổng TCP>
 *              [--password <mật khẩu>] [--timescale <hệ số>]
 *              [--state-dir <thư mục>] [--log-dir <thư mục>]
 *              [--bind <IP>] [--scan-port <cổng UDP>]
 */



#define OPTIONS_BIND_MAX 64

typedef struct {
    device_config_t cfg;
    int             port;      /* cổng TCP */
    int             scan_port; /* cổng UDP quét, mặc định 9999 */
    char            bind_ip[OPTIONS_BIND_MAX];
    char            scan_bind_ip[OPTIONS_BIND_MAX];
} dev_options_t;

/*
 * Phân tích argv. Trả về:
 *   0  thành công, o đã điền (kèm giá trị mặc định cho tham số không có)
 *   1  người dùng yêu cầu --help / -h
 *  -1  lỗi; thông báo tiếng Việt nằm trong err
 */
int options_parse(int argc, char **argv, dev_options_t *o, char *err, size_t err_sz);

/* In hướng dẫn sử dụng ra f. */
void options_usage(FILE *f, const char *prog);

#endif
