#ifndef DEVICE_HANDLERS_H
#define DEVICE_HANDLERS_H
#include "device.h"

/* Giao diện nội bộ giữa bộ điều phối và từng loại thiết bị. */
int device_sensor_tick(device_t *d, int64_t real_now_ms);
int device_sensor_command(device_t *d, const proto_cmd_t *cmd, const char *tag,
                          int64_t now_sec, char *out, size_t size);

int device_pump_init(device_t *d, int64_t real_now_ms);
int device_pump_tick(device_t *d, int64_t real_now_ms);
int device_pump_command(device_t *d, const proto_cmd_t *cmd, const char *tag,
                        int64_t real_now_ms, char *out, size_t size);

int device_fert_init(device_t *d, int64_t real_now_ms);
int device_fert_tick(device_t *d, int64_t real_now_ms);
int device_fert_command(device_t *d, const proto_cmd_t *cmd, const char *tag,
                        int64_t real_now_ms, char *out, size_t size);

int device_light_init(device_t *d, int64_t real_now_ms);
int device_light_tick(device_t *d, int64_t real_now_ms);
void device_light_power(device_t *d, int on, int64_t now_sec);
int device_light_command(device_t *d, const proto_cmd_t *cmd, const char *tag,
                         int64_t real_now_ms, char *out, size_t size);
#endif
