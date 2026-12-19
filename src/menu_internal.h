#ifndef GARDEN_MENU_INTERNAL_H
#define GARDEN_MENU_INTERNAL_H

#include "client.h"

int menu_read_line(menu_t *menu, char *buffer, size_t size);
void menu_refresh_selection(menu_t *menu);
void menu_print_command_result(menu_t *menu, garden_t *garden, garden_device_t *device,
                               const char *command);
int menu_set_device_params(menu_t *menu, garden_t *garden, garden_device_t *device);
int menu_control_device(menu_t *menu, garden_t *garden, garden_device_t *device);
int menu_show_device_log(menu_t *menu, garden_t *garden, garden_device_t *device);

#endif
