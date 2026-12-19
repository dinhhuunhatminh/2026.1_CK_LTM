#ifndef GARDEN_DEVICE_TYPES_H
#define GARDEN_DEVICE_TYPES_H

#include <stddef.h>
#include <stdint.h>

/* Logic cảm biến thuần: thời gian tính bằng giây giả lập, không dùng socket/file. */


#define SENSOR_HISTORY_CAP 256
#define SENSOR_DEFAULT_INTERVAL 5
#define SENSOR_MAX_INTERVAL 1440

typedef struct {
    int64_t ts;
    double moisture;
    double n, p, k;
} sensor_sample_t;

typedef struct {
    int interval_min;
    double moisture;
    double n, p, k;
    int64_t updated_sec;
    int64_t measured_sec; /* mốc lập lịch đo, đổi chu kỳ sẽ đặt lại mốc này */
    size_t count;
    size_t next;
    sensor_sample_t history[SENSOR_HISTORY_CAP];
} sensor_t;

/* Khởi tạo đất ẩm 60%, N=P=K=50, chu kỳ 5 phút và một mẫu tại now_sec >= 0. */
int sensor_init(sensor_t *s, int64_t now_sec);

/*
 * Cập nhật đất và lấy mẫu tại từng mốc chu kỳ tới now_sec.
 * Độ ẩm giảm 0.5%/giờ, N/P/K giảm 0.2/giờ; mọi giá trị giới hạn [0,100].
 * Khi nhảy thời gian xa, chỉ dựng tối đa 256 mẫu mới nhất để giới hạn công việc.
 * Trả số mẫu mới được giữ (0..256), -1 nếu NULL hoặc thời gian lùi.
 */
int sensor_tick(sensor_t *s, int64_t now_sec);

/* Đo hết các mốc cũ rồi đổi chu kỳ 1..1440 phút; chu kỳ mới bắt đầu từ now_sec. */
int sensor_set_interval(sensor_t *s, int interval_min, int64_t now_sec);

/*
 * Cập nhật tới now_sec trước khi cấp nước/phân; chưa làm thay đổi mẫu đã đo.
 * Nước tăng 8% độ ẩm/lít; NPK cộng trực tiếp từng lượng vào chỉ số tương ứng.
 * Lượng cấp phải hữu hạn và >= 0. Trả 0 hoặc -1, lỗi không đổi trạng thái.
 */
int sensor_feed_water(sensor_t *s, double liters, int64_t now_sec);
int sensor_feed_npk(sensor_t *s, double n, double p, double k, int64_t now_sec);

/* Sao chép lần đo gần nhất; trả 0 hoặc -1 nếu tham số sai/chưa có mẫu. */
int sensor_latest(const sensor_t *s, sensor_sample_t *out);

/* Lấy tối đa cap mẫu mới nhất, theo thứ tự cũ -> mới. Trả số mẫu đã chép. */
size_t sensor_history(const sensor_t *s, sensor_sample_t *out, size_t cap);

/* Quy tắc bơm thuần, giờ giả lập UTC. Không socket/file/đồng hồ hệ thống. */

#define PUMP_MAX_SCHEDULE 16
#define PUMP_SCHEDULE_TEXT 96
#define PUMP_COOLDOWN_SEC 600
#define PUMP_MAX_VOLUME 1000000.0

typedef struct {
    double hmin, hmax, volume;
    int schedule[PUMP_MAX_SCHEDULE];
    int schedule_count;
    int64_t fired_day[PUMP_MAX_SCHEDULE];
    int has_checked;
    int64_t last_check_sec;
    int has_watered;
    int64_t last_water_sec;
    double total_liters;
} pump_t;

enum { PUMP_NONE = 0, PUMP_LOW = 1, PUMP_SCHEDULE = 2 };

void pump_init(pump_t *p);
/* Đặt mốc bắt đầu/tiếp tục để không tưới bù khoảng thời gian POWER OFF. */
void pump_resume(pump_t *p, int64_t now_sec);
/* SET chỉ đổi trạng thái khi toàn bộ tham số hợp lệ. */
int pump_set(pump_t *p, const char *key, const char *value);
int pump_format_schedule(const pump_t *p, char *out, unsigned int size);
/*
 * Đánh dấu mốc lịch trong phút hiện tại đã xét, kể cả khi bị HMAX/cooldown chặn.
 * Xét mốc vừa đi qua trong ngày hiện tại để không bỏ giờ khi timescale cao.
 * Lịch + HMIN cùng đúng vẫn chỉ trả một quyết định.
 * Caller dùng bản sao rồi chỉ áp dụng sau khi cấp nước thành công hoặc quyết định NONE.
 */
int pump_decide(pump_t *p, int64_t now_sec, double moisture);
/* Ghi nhận cấp nước thành công. Tưới trực tiếp bỏ qua điều kiện/cooldown,
 * nhưng sau đó tưới tự động vẫn phải chờ 10 phút để tránh tưới chồng. */
int pump_record(pump_t *p, int64_t now_sec, double liters);

/* Logic bón phân thuần; nhận thời gian giả lập, không socket/file. */

#define FERT_COOLDOWN_SEC 600
#define FERT_MAX_VOLUME 1000000.0
#define FERT_MAX_CONC 1000000.0
#define FERT_MAX_RATIO 1000000.0

typedef struct {
    double water, n, p, k; /* lít nước và gam từng chất */
} fert_dose_t;

typedef struct {
    double nmin, pmin, kmin, conc, volume;
    double ratio_n, ratio_p, ratio_k;
    int has_fertilized;
    int64_t last_fert_sec;
    fert_dose_t total;
} fert_t;

/* Mặc định: ngưỡng 20, C=5 g/l, V=1 lít, N:P:K=1:1:1. */
void fert_init(fert_t *f);
/* Ngưỡng [0,100], C/V > 0; tỉ lệ không âm, có ít nhất một chất > 0.
 * Trả 0 hoặc -1; lỗi không thay đổi trạng thái. */
int fert_set(fert_t *f, const char *key, const char *value);
/* C*V gam chia theo tỉ lệ. Không xét ngưỡng/cooldown: dùng cho bón trực tiếp. */
int fert_make_dose(const fert_t *f, fert_dose_t *out);
/* Trả 1 khi một chỉ số < ngưỡng và hết cooldown, 0 nếu không nên bón.
 * Dữ liệu ngoài [0,100], NaN/Inf hoặc thời gian âm/lùi đều không kích hoạt.
 * Không thay đổi trạng thái; caller chỉ ghi nhận sau khi xử lý cấp phân/nước. */
int fert_decide(const fert_t *f, int64_t now_sec, double n, double p, double k);
/* Ghi nhận liều thực tế đã cấp, kể cả trực tiếp; bắt đầu lại cooldown.
 * Không chặn bón trực tiếp trong cooldown. Lỗi trả -1, giữ nguyên trạng thái.
 * Khi kết quả mạng chưa xác định, caller cần xử lý chống gửi lặp ở tầng I/O. */
int fert_record(fert_t *f, int64_t now_sec, const fert_dose_t *dose);

/* Logic đèn thuần; thời gian là giây giả lập UTC, không I/O. */

#define LIGHT_MAX_WINDOWS 8
#define LIGHT_SCHEDULE_TEXT 96
typedef struct {
    double watt;
    int start[LIGHT_MAX_WINDOWS], end[LIGHT_MAX_WINDOWS], count;
    int on, override_active, override_on;
    int64_t override_until_sec; /* -1: không có mốc lịch kế tiếp */
    int has_time;
    int64_t last_sec;
} light_t;

void light_init(light_t *l); /* 100 W, 06:00-10:00 */
/* WATT [0,400], SCHEDULE NONE hoặc tối đa 8 khung HH:MM-HH:MM.
 * Cho phép qua nửa đêm/chồng nhau; từ chối đầu=cuối và khung trùng.
 * Lỗi không đổi trạng thái. Đổi lịch hợp lệ hủy override; caller tick để áp dụng. */
int light_set(light_t *l, const char *key, const char *value);
int light_scheduled_on(const light_t *l, int64_t now_sec);
/* Mốc đầu/cuối bất kỳ khung nào sau now, hoặc -1 nếu không có/không biểu diễn được. */
int64_t light_next_boundary(const light_t *l, int64_t now_sec);
/* Trả 1 nếu trạng thái đổi, 0 nếu giữ nguyên, -1 nếu NULL/giờ âm/lùi. */
int light_tick(light_t *l, int64_t now_sec);
/* Điều khiển trực tiếp tới mốc kế tiếp (NONE: giữ tới đổi lịch/nguồn/restart).
 * Đổi công suất giữ override. Trả 0 hoặc -1, lỗi không đổi trạng thái. */
int light_manual(light_t *l, int64_t now_sec, int on);

typedef struct {
    char host[64];
    int port;
    char password[33];
    char app_id[17];
    char token[17];
} sensor_link_t;

/* Chỉ IPv4 dạng số, tránh DNS chặn event loop. Password giống quy tắc store. */
int sensor_link_configure(sensor_link_t *link, const char *host, const char *port, const char *password);
/* Mỗi giao dịch có deadline tổng 1000ms thật (connect, auth, DATA/FEED).
 * Không thử lại FEED sau lỗi mạng vì có thể cảm biến đã cấp nước.
 * Trả mã giao thức hoặc 999; token 201 được CONNECT lại đúng một lần. */
int sensor_link_read(sensor_link_t *link, double *moisture);
int sensor_link_water(sensor_link_t *link, double liters);
/* Deadline CLOCK_MONOTONIC, dùng chung cho DATA + FEED trong một tick tự động. */
int64_t sensor_link_now_ms(void);
int sensor_link_read_before(sensor_link_t *link, double *moisture, int64_t deadline);
int sensor_link_water_before(sensor_link_t *link, double liters, int64_t deadline);
/* Dùng chung transport với FERT; chỉ xuất N/P/K khi cả ba trường hợp lệ. */
int sensor_link_nutrients_before(sensor_link_t *link, double *n, double *p, double *k, int64_t deadline);
int sensor_link_feed_npk_before(sensor_link_t *link, double n, double p, double k, int64_t deadline);

/*
 * store.h - lưu và đọc trạng thái bền của một thiết bị (mật khẩu, tham số).
 *
 * Theo DESIGN.md mục 4.1: nếu có file <state_dir>/<device_id>.state thì giá trị
 * trong file được ưu tiên hơn mặc định. Nhờ vậy mật khẩu đã đổi và tham số đã
 * chỉnh còn nguyên sau khi khởi động lại thiết bị.
 *
 * Định dạng file (văn bản, mỗi dòng một cặp khóa=giá trị):
 *
 *     # device state v1
 *     password=1234
 *     HMIN=30
 *     SCHEDULE=06:00,17:00
 *
 *   - Dòng trống và dòng bắt đầu bằng '#' bị bỏ qua; chấp nhận "\r\n".
 *   - Khóa: 1..STORE_KEY_MAX ký tự [A-Za-z0-9_.-]. Khóa "password" dành riêng cho mật khẩu.
 *   - Giá trị: tối đa STORE_VAL_MAX ký tự in được (cho phép dấu cách), không có xuống dòng.
 *
 * Ghi file an toàn: ghi ra <file>.tmp với quyền 0600 rồi rename, nên file đang có
 * không bao giờ bị ghi dở nếu tiến trình chết giữa chừng. Mật khẩu lưu dạng văn
 * bản (đồ án không dùng thư viện mật mã), nên file chỉ cho chủ sở hữu đọc.
 *
 * Module chỉ làm việc với file, không dùng mạng và không đọc đồng hồ.
 */

#define STORE_MAX_KV    32  /* số tham số tối đa */
#define STORE_KEY_MAX   32
#define STORE_VAL_MAX   128
#define STORE_PASS_MIN  4
#define STORE_PASS_MAX  32
#define STORE_LINE_MAX  256 /* độ dài tối đa một dòng trong file */

/* Mã trả về của store_load. */
#define STORE_OK         0
#define STORE_ERR       (-1) /* lỗi hoặc file hỏng */
#define STORE_NOT_FOUND  1   /* chưa có file trạng thái (lần chạy đầu) */

typedef struct {
    char key[STORE_KEY_MAX + 1];
    char value[STORE_VAL_MAX + 1];
} store_kv_t;

typedef struct {
    char       password[STORE_PASS_MAX + 1]; /* rỗng nếu chưa đặt */
    int        count;
    store_kv_t kv[STORE_MAX_KV];
} store_t;

/* Đưa về trạng thái rỗng (chưa có mật khẩu, không có tham số). */
void store_init(store_t *s);

/*
 * Đặt mật khẩu. Hợp lệ khi dài STORE_PASS_MIN..STORE_PASS_MAX ký tự in được,
 * không chứa khoảng trắng. Trả về 0 nếu thành công, -1 nếu không hợp lệ.
 */
int store_set_password(store_t *s, const char *password);

/* Mật khẩu có khớp không (1 = khớp, 0 = sai hoặc chưa đặt mật khẩu). */
int store_password_matches(const store_t *s, const char *password);

/*
 * Đặt hoặc ghi đè tham số. Trả về 0 nếu thành công, -1 nếu khóa/giá trị không
 * hợp lệ, khóa là "password", hoặc bảng đã đầy (STORE_MAX_KV tham số).
 */
int store_set(store_t *s, const char *key, const char *value);

/* Lấy giá trị tham số, NULL nếu không có. */
const char *store_get(const store_t *s, const char *key);

/*
 * Ghi trạng thái ra <dir>/<device_id>.state (tạo thư mục dir nếu chưa có).
 * device_id phải qua util_valid_id (chặn đường dẫn kiểu "../x"). Cần có mật khẩu.
 * Trả về 0 nếu thành công, -1 nếu lỗi.
 */
int store_save(const store_t *s, const char *dir, const char *device_id);

/*
 * Đọc trạng thái từ <dir>/<device_id>.state.
 * Trả về STORE_OK (đã nạp vào *s), STORE_NOT_FOUND (không có file, *s giữ nguyên)
 * hoặc STORE_ERR (file hỏng hoặc lỗi đọc, *s giữ nguyên).
 */
int store_load(store_t *s, const char *dir, const char *device_id);

/*
 * session.h - bảng ứng dụng đã xác thực của một thiết bị: app_id <-> token,
 *             giới hạn số ứng dụng và khóa chống dò mật khẩu.
 *
 * Quy tắc (DESIGN.md mục 3.4):
 *   - Mật khẩu đúng: thiết bị cấp token ngẫu nhiên 16 ký tự hex gắn với app_id.
 *     Nếu app_id đã có token thì cấp lại token cũ (kết nối lại không mất phiên).
 *   - Tối đa SESSION_MAX_APPS ứng dụng xác thực đồng thời; vượt quá -> 205.
 *   - Sai mật khẩu SESSION_MAX_FAILS lần liên tiếp từ cùng app_id -> khóa
 *     SESSION_LOCK_SEC giây (giờ giả lập), trả 206 kể cả khi sau đó nhập đúng.
 *   - Đổi mật khẩu thành công: thu hồi mọi token khác (session_revoke_others).
 *
 * Module này không đọc đồng hồ và không so mật khẩu: server truyền vào thời gian
 * hiện tại (giây) và kết quả so khớp mật khẩu (password_ok), nên test được bằng
 * giá trị cho trước, không cần mạng.
 */


#define SESSION_MAX_APPS   16 /* số ứng dụng xác thực đồng thời */
#define SESSION_MAX_TRACK  32 /* số app_id được theo dõi đếm lần sai mật khẩu */
#define SESSION_MAX_FAILS   5 /* số lần sai liên tiếp thì bị khóa */
#define SESSION_LOCK_SEC   30 /* thời gian khóa (giây) */
#define SESSION_ID_MAX     16 /* độ dài tối đa app_id */
#define SESSION_TOKEN_LEN  16 /* độ dài token (ký tự hex) */

typedef struct {
    int  used;
    char app_id[SESSION_ID_MAX + 1];
    char token[SESSION_TOKEN_LEN + 1];
} session_app_t;

/* Bộ đếm lần sai mật khẩu của một app_id. */
typedef struct {
    int     used;
    char    app_id[SESSION_ID_MAX + 1];
    int     fails;        /* số lần sai liên tiếp hiện tại */
    int64_t locked_until; /* 0 nếu không bị khóa, ngược lại là mốc mở khóa (giây) */
    int64_t last_sec;     /* lần sai gần nhất, để thay thế bản ghi cũ nhất khi đầy */
} session_fail_t;

typedef struct {
    session_app_t  apps[SESSION_MAX_APPS];
    session_fail_t fails[SESSION_MAX_TRACK];
} session_t;

/* Đưa bảng về trạng thái rỗng. */
void session_init(session_t *s);

/*
 * Xử lý một yêu cầu CONNECT.
 *   app_id      : ID ứng dụng (1..16 ký tự [A-Za-z0-9_-]).
 *   password_ok : 1 nếu mật khẩu đã được server so khớp đúng, 0 nếu sai.
 *   now_sec     : thời gian hiện tại (giây, giờ giả lập).
 *   token_out   : bộ đệm >= SESSION_TOKEN_LEN + 1 byte, nhận token khi thành công.
 * Trả về mã phản hồi của giao thức:
 *   PROTO_OK (100)            thành công, token_out có giá trị
 *   PROTO_BAD_PASSWORD (200)  sai mật khẩu (cộng dồn số lần sai)
 *   PROTO_BAD_ARG (202)       tham số NULL hoặc app_id sai định dạng
 *   PROTO_TOO_MANY_APPS (205) đã đủ SESSION_MAX_APPS ứng dụng và app_id này chưa có
 *   PROTO_LOCKED (206)        app_id đang bị khóa
 *   PROTO_UNKNOWN_ERR (999)   không sinh được token ngẫu nhiên
 */
int session_connect(session_t *s, const char *app_id, int password_ok,
                    int64_t now_sec, char *token_out);

/*
 * Kiểm tra token. Trả về app_id gắn với token nếu hợp lệ, NULL nếu token
 * sai định dạng, không tồn tại hoặc đã bị thu hồi.
 */
const char *session_validate(const session_t *s, const char *token);

/* Có đang bị khóa tại thời điểm now_sec không (1 = đang khóa, 0 = không). */
int session_is_locked(const session_t *s, const char *app_id, int64_t now_sec);

/*
 * Thu hồi mọi token trừ token keep_token (NULL nghĩa là thu hồi tất cả).
 * Ứng dụng bị thu hồi phải CONNECT lại. Trả về số token đã thu hồi.
 */
int session_revoke_others(session_t *s, const char *keep_token);

/* Số ứng dụng đang được xác thực. */
int session_count(const session_t *s);

#endif
