/* Logic đèn thuần; thời gian là giây giả lập UTC, không I/O. */
#ifndef DEV_LIGHT_H
#define DEV_LIGHT_H
#include <stdint.h>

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
#endif
