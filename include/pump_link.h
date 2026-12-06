#ifndef PUMP_LINK_H
#define PUMP_LINK_H
#include <stdint.h>

typedef struct {
    char host[64];
    int port;
    char password[33];
    char app_id[17];
    char token[17];
} pump_link_t;

/* Chỉ IPv4 dạng số, tránh DNS chặn event loop. Password giống quy tắc store. */
int pump_link_configure(pump_link_t *link, const char *host, const char *port, const char *password);
/* Mỗi giao dịch có deadline tổng 1000ms thật (connect, auth, DATA/FEED).
 * Không thử lại FEED sau lỗi mạng vì có thể cảm biến đã cấp nước.
 * Trả mã giao thức hoặc 999; token 201 được CONNECT lại đúng một lần. */
int pump_link_read(pump_link_t *link, double *moisture);
int pump_link_water(pump_link_t *link, double liters);
/* Deadline CLOCK_MONOTONIC, dùng chung cho DATA + FEED trong một tick tự động. */
int64_t pump_link_now_ms(void);
int pump_link_read_before(pump_link_t *link, double *moisture, int64_t deadline);
int pump_link_water_before(pump_link_t *link, double liters, int64_t deadline);
/* Dùng chung transport với FERT; chỉ xuất N/P/K khi cả ba trường hợp lệ. */
int pump_link_nutrients_before(pump_link_t *link, double *n, double *p, double *k, int64_t deadline);
int pump_link_feed_npk_before(pump_link_t *link, double n, double p, double k, int64_t deadline);
#endif
