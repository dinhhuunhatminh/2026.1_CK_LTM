#ifndef DEVICE_LIGHT_H
#define DEVICE_LIGHT_H
#include "device.h"
int device_light_init(device_t *d, int64_t real_now_ms);
int device_light_tick(device_t *d, int64_t real_now_ms);
void device_light_power(device_t *d, int on, int64_t now_sec);
int device_light_command(device_t *d, const proto_cmd_t *cmd, const char *tag,
                         int64_t real_now_ms, char *out, size_t size);
#endif
