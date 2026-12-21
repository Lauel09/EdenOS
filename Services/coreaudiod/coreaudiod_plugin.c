/* SPDX-License-Identifier: MPL-2.0 */
/*
 * coreaudiod_plugin.c -- C-COM AudioServerPlugIn host for /Library/Audio/Plug-Ins/HAL/.
 */

#include "coreaudiod_plugin.h"

#include <dirent.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static ca_plugin_notify_fn g_notify_cb = NULL;

typedef struct {
    uint32_t mSelector;
    uint32_t mScope;
    uint32_t mElement;
} ca_plugin_addr_t;

static int32_t host_properties_changed(const AudioServerPlugInHostInterface *inHost,
                                       uint32_t inObjectID,
                                       uint32_t inNumberAddresses,
                                       const void *inAddresses) {
    (void)inHost;
    if (g_notify_cb && inAddresses) {
        const ca_plugin_addr_t *addrs = (const ca_plugin_addr_t *)inAddresses;
        for (uint32_t i = 0; i < inNumberAddresses; i++) {
            g_notify_cb(inObjectID, addrs[i].mSelector, addrs[i].mScope, addrs[i].mElement);
        }
    }
    return 0;
}

static int32_t host_copy_from_storage(const AudioServerPlugInHostInterface *inHost,
                                      const void *inKey,
                                      const void **outData) {
    (void)inHost; (void)inKey;
    if (outData) *outData = NULL;
    return 0;
}

static int32_t host_write_to_storage(const AudioServerPlugInHostInterface *inHost,
                                     const void *inKey,
                                     const void *inData) {
    (void)inHost; (void)inKey; (void)inData;
    return 0;
}

static int32_t host_delete_from_storage(const AudioServerPlugInHostInterface *inHost,
                                        const void *inKey) {
    (void)inHost; (void)inKey;
    return 0;
}

static int32_t host_request_config_change(const AudioServerPlugInHostInterface *inHost,
                                          uint32_t inDeviceObjectID,
                                          uint64_t inChangeAction,
                                          void *inChangeInfo) {
    (void)inHost; (void)inDeviceObjectID; (void)inChangeAction; (void)inChangeInfo;
    return 0;
}

static const AudioServerPlugInHostInterface g_host_iface = {
    .PropertiesChanged                = host_properties_changed,
    .CopyFromStorage                  = host_copy_from_storage,
    .WriteToStorage                   = host_write_to_storage,
    .DeleteFromStorage                = host_delete_from_storage,
    .RequestDeviceConfigurationChange = host_request_config_change,
};

typedef void *(*ca_plugin_factory_fn)(void *allocator, const void *requested_type_uuid);

static bool try_load_plugin_binary(const char *bin_path, const char *display_name,
                                   ca_loaded_plugin_t *slot) {
    void *dl = dlopen(bin_path, RTLD_LAZY | RTLD_LOCAL);
    if (!dl) return false;

    const char *factory_syms[] = {
        "AudioServerPlugInFactory",
        "EdenAudioServerPlugInFactory",
        "NullAudio_Create",
        NULL
    };
    ca_plugin_factory_fn factory = NULL;
    for (int i = 0; factory_syms[i]; i++) {
        factory = (ca_plugin_factory_fn)dlsym(dl, factory_syms[i]);
        if (factory) break;
    }
    if (!factory) {
        dlclose(dl);
        return false;
    }

    AudioServerPlugInDriverRef drv = (AudioServerPlugInDriverRef)factory(NULL, NULL);
    if (!drv || !*drv) {
        dlclose(dl);
        return false;
    }

    if ((*drv)->Initialize) {
        if ((*drv)->Initialize(drv, &g_host_iface) != 0) {
            if ((*drv)->Release) (*drv)->Release(drv);
            dlclose(dl);
            return false;
        }
    }

    memset(slot, 0, sizeof(*slot));
    slot->dl_handle = dl;
    slot->driver    = drv;
    snprintf(slot->name, sizeof(slot->name), "%s", display_name);
    snprintf(slot->path, sizeof(slot->path), "%s", bin_path);
    return true;
}

uint32_t ca_plugin_host_scan(const char *dir_path,
                             ca_loaded_plugin_t *out_plugins,
                             uint32_t max_plugins,
                             ca_plugin_notify_fn notify_cb) {
    g_notify_cb = notify_cb;
    if (!dir_path || !out_plugins || max_plugins == 0) return 0;

    DIR *d = opendir(dir_path);
    if (!d) return 0;

    uint32_t loaded = 0;
    struct dirent *ent;
    while (loaded < max_plugins && (ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        size_t len = strlen(ent->d_name);
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);

        struct stat st;
        if (stat(full, &st) != 0) continue;

        if (S_ISDIR(st.st_mode) && len > 7 && strcmp(ent->d_name + len - 7, ".driver") == 0) {
            char stem[128];
            size_t slen = len - 7;
            if (slen >= sizeof(stem)) slen = sizeof(stem) - 1;
            memcpy(stem, ent->d_name, slen);
            stem[slen] = '\0';

            char bin_path[768];
            snprintf(bin_path, sizeof(bin_path), "%s/Contents/MacOS/%s", full, stem);
            if (try_load_plugin_binary(bin_path, stem, &out_plugins[loaded])) {
                fprintf(stderr, "coreaudiod: loaded AudioServerPlugIn '%s' (%s)\n",
                        stem, bin_path);
                loaded++;
            }
        } else if (S_ISREG(st.st_mode) && len > 6 && strcmp(ent->d_name + len - 6, ".dylib") == 0) {
            if (try_load_plugin_binary(full, ent->d_name, &out_plugins[loaded])) {
                fprintf(stderr, "coreaudiod: loaded AudioServerPlugIn '%s'\n", full);
                loaded++;
            }
        }
    }

    closedir(d);
    return loaded;
}

void ca_plugin_host_unload_all(ca_loaded_plugin_t *plugins, uint32_t count) {
    if (!plugins) return;
    for (uint32_t i = 0; i < count; i++) {
        if (plugins[i].driver && *plugins[i].driver && (*plugins[i].driver)->Release) {
            (*plugins[i].driver)->Release(plugins[i].driver);
        }
        if (plugins[i].dl_handle) {
            dlclose(plugins[i].dl_handle);
        }
        memset(&plugins[i], 0, sizeof(plugins[i]));
    }
}
