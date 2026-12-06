#ifndef DEVICE_FERT_H
#define DEVICE_FERT_H
#include "device.h"
int device_fert_init(device_t *d, int64_t real_now_ms);
int device_fert_tick(device_t *d, int64_t real_now_ms);
int device_fert_command(device_t *d, const proto_cmd_t *cmd, const char *tag,
                        int64_t real_now_ms, char *out, size_t size);
#endif
