/* Tích hợp bơm với device/store và I/O tới cảm biến. */
#ifndef DEVICE_PUMP_H
#define DEVICE_PUMP_H
#include "device.h"
int device_pump_init(device_t *d, int64_t real_now_ms);
int device_pump_tick(device_t *d, int64_t real_now_ms);
int device_pump_command(device_t *d, const proto_cmd_t *cmd, const char *tag,
                        int64_t real_now_ms, char *out, size_t size);
#endif
