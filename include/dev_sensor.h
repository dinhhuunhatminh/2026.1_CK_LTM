/* Logic cảm biến thuần: thời gian tính bằng giây giả lập, không dùng socket/file. */
#ifndef DEV_SENSOR_H
#define DEV_SENSOR_H

#include <stddef.h>
#include <stdint.h>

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

#endif /* DEV_SENSOR_H */
