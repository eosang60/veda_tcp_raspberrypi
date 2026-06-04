#include "device_manager.h"

#include "device_plugin.h"

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

static const char *plugin_files[] = {
    "libled.so",
    "libbuzzer.so",
    "liblight.so",
    "libsevenseg.so"
};

static int load_one(device_manager_t *manager, const char *plugin_dir, const char *file_name)
{
    char path[256];
    void *handle;
    device_plugin_entry_fn entry;
    const device_plugin_t *plugin;

    if (manager->count >= MAX_DEVICE_PLUGINS) {
        return -1;
    }

    snprintf(path, sizeof(path), "%s/%s", plugin_dir, file_name);
    handle = dlopen(path, RTLD_NOW | RTLD_GLOBAL);
    if (handle == NULL) {
        fprintf(stderr, "[server] dlopen failed: %s: %s\n", path, dlerror());
        return -1;
    }

    entry = (device_plugin_entry_fn)dlsym(handle, DEVICE_PLUGIN_ENTRY);
    if (entry == NULL) {
        fprintf(stderr, "[server] plugin entry missing: %s\n", path);
        dlclose(handle);
        return -1;
    }

    plugin = entry();
    if (plugin == NULL || plugin->handle == NULL) {
        fprintf(stderr, "[server] plugin invalid: %s\n", path);
        dlclose(handle);
        return -1;
    }

    if (plugin->init != NULL && plugin->init() != 0) {
        fprintf(stderr, "[server] plugin init failed: %s\n", plugin->name);
        dlclose(handle);
        return -1;
    }

    manager->devices[manager->count].handle = handle;
    manager->devices[manager->count].plugin = plugin;
    manager->devices[manager->count].name = plugin->name;
    manager->count++;

    printf("[server] loaded device plugin: %s\n", plugin->name);
    return 0;
}

int device_manager_load(device_manager_t *manager, const char *plugin_dir)
{
    if (manager == NULL || plugin_dir == NULL) {
        return -1;
    }

    memset(manager, 0, sizeof(*manager));

    for (size_t i = 0; i < sizeof(plugin_files) / sizeof(plugin_files[0]); i++) {
        (void)load_one(manager, plugin_dir, plugin_files[i]);
    }

    return manager->count > 0 ? 0 : -1;
}

int device_manager_dispatch(device_manager_t *manager, const control_request_t *request, char *response, size_t response_size)
{
    const device_plugin_t *plugin;

    if (manager == NULL || request == NULL || response == NULL) {
        return -1;
    }

    for (int i = 0; i < manager->count; i++) {
        plugin = (const device_plugin_t *)manager->devices[i].plugin;
        if (plugin->handle(request, response, response_size)) {
            return 0;
        }
    }

    protocol_response(response, response_size, 0, "unknown command. %s", protocol_help());
    return 0;
}

void device_manager_cleanup(device_manager_t *manager)
{
    const device_plugin_t *plugin;

    if (manager == NULL) {
        return;
    }

    for (int i = 0; i < manager->count; i++) {
        plugin = (const device_plugin_t *)manager->devices[i].plugin;
        if (plugin != NULL && plugin->cleanup != NULL) {
            plugin->cleanup();
        }
        if (manager->devices[i].handle != NULL) {
            dlclose(manager->devices[i].handle);
        }
    }

    memset(manager, 0, sizeof(*manager));
}
