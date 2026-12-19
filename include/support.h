#ifndef GARDEN_SUPPORT_H
#define GARDEN_SUPPORT_H

#include <stddef.h>
#include <stdint.h>

/*
 * util.h - các hàm tiện ích dùng chung: sinh hex ngẫu nhiên, xử lý chuỗi,
 *          chuyển đổi số và giờ HH:MM có kiểm tra lỗi.
 */


/*
 * Sinh chuỗi gồm hex_len ký tự hex thường ('0'..'9', 'a'..'f') từ nguồn ngẫu nhiên
 * hệ thống (/dev/urandom). Bộ đệm buf phải có kích thước ít nhất hex_len + 1 byte.
 * Trả về 0 nếu thành công, -1 nếu lỗi.
 */
int util_random_hex(char *buf, size_t hex_len);

/*
 * Giống util_random_hex nhưng đọc byte ngẫu nhiên từ đường dẫn file bất kỳ
 * (dùng để kiểm thử các nhánh lỗi đọc file).
 */
int util_random_hex_from_file(const char *path, char *buf, size_t hex_len);

/* Cắt khoảng trắng (' ', '\t', '\r', '\n') ở đầu và cuối chuỗi ngay tại chỗ. */
char *util_trim(char *s);

/* Sao chép chuỗi an toàn vào dst (kích thước dst_sz). Trả về 0 nếu vừa, -1 nếu bị cắt/lỗi. */
int util_str_copy(char *dst, size_t dst_sz, const char *src);

/*
 * Kiểm tra ID hợp lệ theo DESIGN.md mục 3.1:
 *   độ dài 1..max_len, chỉ gồm [A-Za-z0-9_-].
 * Trả về 1 nếu hợp lệ, 0 nếu không hợp lệ.
 */
int util_valid_id(const char *s, size_t max_len);

/* Kiểm tra chuỗi có phải đúng hex_len ký tự thập lục phân [0-9a-fA-F] hay không. */
int util_valid_hex(const char *s, size_t hex_len);

/*
 * Đổi chuỗi sang số nguyên trong đoạn [min_val, max_val].
 * Trả về 0 nếu hợp lệ (ghi kết quả vào *out), -1 nếu sai định dạng hoặc ngoài khoảng.
 */
int util_parse_int(const char *s, int min_val, int max_val, int *out);

/*
 * Đổi chuỗi sang số thực double trong đoạn [min_val, max_val].
 * Trả về 0 nếu hợp lệ (ghi kết quả vào *out), -1 nếu sai định dạng, NaN/Inf hoặc ngoài khoảng.
 */
int util_parse_double(const char *s, double min_val, double max_val, double *out);

/*
 * Đổi chuỗi giờ 24h "HH:MM" (00:00..23:59) sang tổng số phút trong ngày (0..1439).
 * Trả về 0 nếu hợp lệ, -1 nếu sai định dạng.
 */
int util_parse_hhmm(const char *s, int *minutes_out);

/* Đổi số phút trong ngày (0..1439) thành chuỗi "HH:MM". Trả về 0 hoặc -1. */
int util_format_hhmm(int minutes, char *buf, size_t sz);

/*
 * simclock.h - đồng hồ giả lập có hệ số tăng tốc (timescale).
 *
 * Mục đích (DESIGN.md mục 1 D6):
 *   - Các quy tắc tự động (chu kỳ cảm biến T phút, lịch tưới 06:00, lịch đèn...)
 *     nhận thời gian giả lập qua tham số để có thể chạy nhanh gấp 60x-3600x khi
 *     demo và kiểm thử tức thời trong unit test mà không cần sleep thật.
 */


typedef struct {
    int64_t start_real_ms; /* mốc thời gian thật lúc khởi tạo (ms từ epoch) */
    int64_t start_sim_ms;  /* mốc thời gian giả lập lúc khởi tạo (ms từ epoch) */
    double  timescale;     /* hệ số tăng tốc (> 0, mặc định 1.0) */
} simclock_t;

/* Lấy thời gian thực hiện tại của hệ thống tính bằng mili-giây từ Unix epoch. */
int64_t simclock_real_ms(void);

/*
 * Khởi tạo đồng hồ giả lập.
 *   real_now_ms  : mốc thời gian thật ban đầu (ms).
 *   sim_start_ms : mốc thời gian giả lập ban đầu (ms); nếu <= 0 sẽ lấy bằng real_now_ms.
 *   timescale    : hệ số tăng tốc (> 0.0).
 * Trả về 0 nếu thành công, -1 nếu clk == NULL hoặc timescale <= 0.
 */
int simclock_init(simclock_t *clk, int64_t real_now_ms,
                  int64_t sim_start_ms, double timescale);

/* Tính thời gian giả lập hiện tại (mili-giây) ứng với thời điểm thật real_now_ms. */
int64_t simclock_now_ms(const simclock_t *clk, int64_t real_now_ms);

/* Tính thời gian giả lập hiện tại (giây) ứng với thời điểm thật real_now_ms. */
int64_t simclock_now_sec(const simclock_t *clk, int64_t real_now_ms);

/*
 * Đổi một khoảng thời gian giả lập sim_delta_ms sang thời gian chờ thực tế (ms)
 * để truyền vào poll() timeout. Luôn >= 0.
 */
int64_t simclock_to_real_ms(const simclock_t *clk, int64_t sim_delta_ms);

/*
 * Lấy số phút trong ngày (0..1439, tính theo UTC) từ giây giả lập sim_sec.
 * Trả về -1 nếu sim_sec < 0.
 */
int simclock_minute_of_day(int64_t sim_sec);

/*
 * Định dạng giây giả lập sim_sec thành chuỗi "YYYY-MM-DD HH:MM:SS" (UTC).
 * Bộ đệm buf cần ít nhất 20 byte. Trả về 0 nếu thành công, -1 nếu lỗi.
 */
int simclock_format_time(int64_t sim_sec, char *buf, size_t sz);

/*
 * log.h - ghi và đọc lại file log hoạt động trên từng thiết bị.
 *
 * Quy ước (DESIGN.md mục 4.4):
 *   Mỗi dòng có dạng:
 *     YYYY-MM-DD HH:MM:SS <NGUỒN> <nội dung>
 *   với NGUỒN thuộc: AUTH, CMD, AUTO, SYS, WARN.
 */


#define LOG_MAX_PATH 256
#define LOG_MAX_LINE 512

typedef enum {
    LOG_SRC_AUTH = 0, /* kết nối, sai mật khẩu, đổi mật khẩu */
    LOG_SRC_CMD,      /* lệnh từ controller */
    LOG_SRC_AUTO,     /* hành động tự động (tưới, bón, đèn, đo) */
    LOG_SRC_SYS,      /* khởi động, tắt thiết bị */
    LOG_SRC_WARN      /* cảnh báo (vd: không liên lạc được cảm biến) */
} log_source_t;

typedef struct {
    char path[LOG_MAX_PATH];
} logger_t;

/* Trả về chuỗi tên nguồn log ("AUTH", "CMD", "AUTO", "SYS", "WARN"). */
const char *log_source_str(log_source_t src);

/* Khởi tạo logger ghi vào đường dẫn file path. Trả về 0 hoặc -1. */
int log_init(logger_t *lg, const char *path);

/*
 * Ghi một dòng log có mốc thời gian sim_sec (giây) vào cuối file.
 * Trả về 0 nếu thành công, -1 nếu lỗi.
 */
int log_write(const logger_t *lg, int64_t sim_sec,
              log_source_t src, const char *fmt, ...);

/*
 * Đọc lại tối đa max_lines dòng cuối cùng của file log vào mảng lines.
 * Mỗi phần tử lines[i] đã được cắt bỏ '\r', '\n' ở cuối.
 * Trả về số dòng đọc được (0..max_lines), hoặc -1 nếu tham số không hợp lệ.
 */
int log_tail(const logger_t *lg, char lines[][LOG_MAX_LINE], int max_lines);

#endif
