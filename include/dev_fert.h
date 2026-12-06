/* Logic bón phân thuần; nhận thời gian giả lập, không socket/file. */
#ifndef DEV_FERT_H
#define DEV_FERT_H
#include <stdint.h>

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
#endif
