#ifndef DEVICE_MANAGER_H
#define DEVICE_MANAGER_H

#include "protocol.h"

#define MAX_DEVICE_PLUGINS 8

typedef struct {
    void *handle;
    const void *plugin;
    const char *name;
} loaded_device_t;

typedef struct {
    loaded_device_t devices[MAX_DEVICE_PLUGINS];
    int count;
} device_manager_t;

int device_manager_load(device_manager_t *manager, const char *plugin_dir);
int device_manager_dispatch(device_manager_t *manager, const control_request_t *request, char *response, size_t response_size);
void device_manager_cleanup(device_manager_t *manager);

#endif
