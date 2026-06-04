#ifndef DEVICE_PLUGIN_H
#define DEVICE_PLUGIN_H

#include "protocol.h"

#define DEVICE_PLUGIN_ENTRY "device_plugin_entry"

typedef struct {
    const char *name;
    int (*init)(void);
    int (*handle)(const control_request_t *request, char *response, size_t response_size);
    void (*cleanup)(void);
} device_plugin_t;

typedef const device_plugin_t *(*device_plugin_entry_fn)(void);

#endif
