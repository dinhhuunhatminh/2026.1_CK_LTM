/* Quy tắc bơm thuần, giờ giả lập UTC. Không socket/file/đồng hồ hệ thống. */
#ifndef DEV_PUMP_H
#define DEV_PUMP_H
#include <stdint.h>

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
#endif
