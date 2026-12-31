/*
 * eden_vk_loader.c - EdenOS unified Vulkan 1.3 ICD loader & auto-selector.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include "eden_vk_loader.h"

#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <eden/EdenGPUInterface.h>

#ifndef EDEN_VK_LOADER_HOST_MOCK
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <sys/sysctl.h>
#endif
#include <vulkan/vulkan.h>

#define EDEN_EXPORT __attribute__((visibility("default")))

#define EDEN_ICD_PATH_LAVAPIPE    "/usr/lib/libvulkan_lvp.dylib"
#define EDEN_ICD_PATH_SWIFTSHADER "/usr/lib/libvk_swiftshader.dylib"
#define EDEN_VK_MAX_ACCELS        16u

typedef VkResult (VKAPI_PTR *PFN_vk_icdNegotiateLoaderICDInterfaceVersion)(uint32_t *pSupportedVersion);

typedef struct EdenVkLoaderState {
    pthread_mutex_t lock;
    int initialized;
    int accel_probed;
    int hw_available;
    int selected_is_hardware;
    eden_vk_accel_desc_t hw_accel;
    eden_vk_accel_probe_fn probe_fn;
    eden_vk_gpu_disabled_fn disabled_fn;
    void *probe_ctx;
    void *dl_handle;
    PFN_vkGetInstanceProcAddr icd_gipa;
    PFN_vkGetDeviceProcAddr icd_gdpa;
    uint32_t icd_version;
    char icd_path[256];
    char icd_name[32];
    VkInstance active_instance;
    VkDevice active_device;
} EdenVkLoaderState;

static EdenVkLoaderState g_vk = {
    .lock = PTHREAD_MUTEX_INITIALIZER,
    .initialized = 0,
    .accel_probed = 0,
    .hw_available = 0,
    .selected_is_hardware = 0,
    .probe_fn = NULL,
    .disabled_fn = NULL,
    .probe_ctx = NULL,
    .dl_handle = NULL,
    .icd_gipa = NULL,
    .icd_gdpa = NULL,
    .icd_version = 0,
    .icd_path = "",
    .icd_name = "none",
    .active_instance = VK_NULL_HANDLE,
    .active_device = VK_NULL_HANDLE,
};

static int default_gpu_disabled(void *ctx)
{
    (void)ctx;
    const char *env = getenv("EDEN_GPU");
    if (env && (strcmp(env, "off") == 0 || strcmp(env, "0") == 0))
        return 1;
#ifndef EDEN_VK_LOADER_HOST_MOCK
    char bootargs[512];
    size_t len = sizeof(bootargs) - 1u;
    if (sysctlbyname("kern.bootargs", bootargs, &len, NULL, 0) == 0) {
        bootargs[len] = '\0';
        if (strstr(bootargs, "eden_gpu=off") != NULL ||
            strstr(bootargs, "eden_gpu=0") != NULL)
            return 1;
    }
#endif
    return 0;
}

static int is_gpu_disabled_locked(void)
{
    if (g_vk.disabled_fn)
        return g_vk.disabled_fn(g_vk.probe_ctx) ? 1 : 0;
    return default_gpu_disabled(NULL);
}

#ifndef EDEN_VK_LOADER_HOST_MOCK
static void read_cf_string_prop(io_service_t svc, CFStringRef key, char *buf, size_t buf_sz)
{
    buf[0] = '\0';
    CFTypeRef ref = IORegistryEntryCreateCFProperty(svc, key, kCFAllocatorDefault, 0);
    if (!ref)
        return;
    if (CFGetTypeID(ref) == CFStringGetTypeID()) {
        (void)CFStringGetCString((CFStringRef)ref, buf, (CFIndex)buf_sz, kCFStringEncodingUTF8);
    }
    CFRelease(ref);
}

static int read_cf_bool_prop(io_service_t svc, CFStringRef key, int def_val)
{
    CFTypeRef ref = IORegistryEntryCreateCFProperty(svc, key, kCFAllocatorDefault, 0);
    if (!ref)
        return def_val;
    int val = def_val;
    if (CFGetTypeID(ref) == CFBooleanGetTypeID()) {
        val = CFBooleanGetValue((CFBooleanRef)ref) ? 1 : 0;
    } else if (CFGetTypeID(ref) == CFNumberGetTypeID()) {
        int32_t n = 0;
        if (CFNumberGetValue((CFNumberRef)ref, kCFNumberSInt32Type, &n))
            val = (n != 0) ? 1 : 0;
    }
    CFRelease(ref);
    return val;
}

static uint32_t read_cf_u32_prop(io_service_t svc, CFStringRef key, uint32_t def_val)
{
    CFTypeRef ref = IORegistryEntryCreateCFProperty(svc, key, kCFAllocatorDefault, 0);
    if (!ref)
        return def_val;
    uint32_t val = def_val;
    if (CFGetTypeID(ref) == CFNumberGetTypeID()) {
        int64_t n = 0;
        if (CFNumberGetValue((CFNumberRef)ref, kCFNumberSInt64Type, &n) && n >= 0)
            val = (uint32_t)n;
    }
    CFRelease(ref);
    return val;
}

static size_t default_probe_accelerators(void *ctx, eden_vk_accel_desc_t *out_list,
                                         size_t max_count)
{
    (void)ctx;
    if (!out_list || max_count == 0u)
        return 0u;

    CFMutableDictionaryRef match = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!match)
        return 0u;
    CFDictionarySetValue(match, CFSTR(EDEN_GPU_PROP_ACCEL), kCFBooleanTrue);

    io_iterator_t iter = IO_OBJECT_NULL;
    kern_return_t kr = IOServiceGetMatchingServices(kIOMasterPortDefault, match, &iter);
    if (kr != KERN_SUCCESS || iter == IO_OBJECT_NULL)
        return 0u;

    size_t count = 0u;
    io_service_t svc = IO_OBJECT_NULL;
    while (count < max_count && (svc = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
        eden_vk_accel_desc_t *d = &out_list[count];
        memset(d, 0, sizeof(*d));
        read_cf_string_prop(svc, CFSTR(EDEN_GPU_PROP_VK_ICD_PATH), d->icd_path,
                            sizeof(d->icd_path));
        read_cf_string_prop(svc, CFSTR(EDEN_GPU_PROP_VK_ICD_NAME), d->icd_name,
                            sizeof(d->icd_name));
        d->is_hardware = read_cf_bool_prop(svc, CFSTR(EDEN_GPU_PROP_IS_HARDWARE), 0);
        d->priority = read_cf_u32_prop(svc, CFSTR(EDEN_GPU_PROP_PRIORITY), 0u);
        IOObjectRelease(svc);
        if (d->icd_path[0] != '\0')
            count++;
    }
    IOObjectRelease(iter);
    return count;
}
#endif

static const char *classify_icd_name(const char *path)
{
    if (!path || !path[0])
        return "none";
    if (strstr(path, "intel") != NULL || strstr(path, "anv") != NULL)
        return "anv";
    if (strstr(path, "vulkan_virtio") != NULL || strstr(path, "venus") != NULL)
        return "venus";
    if (strstr(path, "vulkan_lvp") != NULL || strstr(path, "lavapipe") != NULL)
        return "lavapipe";
    if (strstr(path, "swiftshader") != NULL)
        return "swiftshader";
    return "custom";
}

static void probe_hw_accelerator_locked(void)
{
    g_vk.hw_available = 0;
    memset(&g_vk.hw_accel, 0, sizeof(g_vk.hw_accel));
    g_vk.accel_probed = 1;

    if (is_gpu_disabled_locked())
        return;

    eden_vk_accel_desc_t list[EDEN_VK_MAX_ACCELS];
    memset(list, 0, sizeof(list));
    size_t count = 0u;
    if (g_vk.probe_fn) {
        count = g_vk.probe_fn(g_vk.probe_ctx, list, EDEN_VK_MAX_ACCELS);
    }
#ifndef EDEN_VK_LOADER_HOST_MOCK
    else {
        count = default_probe_accelerators(NULL, list, EDEN_VK_MAX_ACCELS);
    }
#endif
    if (count > EDEN_VK_MAX_ACCELS)
        count = EDEN_VK_MAX_ACCELS;

    int best_idx = -1;
    for (size_t i = 0u; i < count; i++) {
        if (!list[i].is_hardware || list[i].icd_path[0] == '\0')
            continue;
        if (best_idx < 0 || list[i].priority > list[best_idx].priority)
            best_idx = (int)i;
    }

    if (best_idx >= 0) {
        g_vk.hw_accel = list[best_idx];
        if (g_vk.hw_accel.icd_name[0] == '\0') {
            snprintf(g_vk.hw_accel.icd_name, sizeof(g_vk.hw_accel.icd_name), "%s",
                     classify_icd_name(g_vk.hw_accel.icd_path));
        }
        g_vk.hw_available = 1;
    }
}

static int try_open_icd_locked(const char *path, const char *name_override, int is_hardware)
{
    if (!path || !path[0])
        return 0;

    void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h)
        return 0;

    PFN_vkGetInstanceProcAddr gipa =
        (PFN_vkGetInstanceProcAddr)dlsym(h, "vk_icdGetInstanceProcAddr");
    if (!gipa)
        gipa = (PFN_vkGetInstanceProcAddr)dlsym(h, "vkGetInstanceProcAddr");
    if (!gipa) {
        dlclose(h);
        return 0;
    }

    uint32_t icd_ver = 5;
    PFN_vk_icdNegotiateLoaderICDInterfaceVersion neg =
        (PFN_vk_icdNegotiateLoaderICDInterfaceVersion)dlsym(
            h, "vk_icdNegotiateLoaderICDInterfaceVersion");
    if (neg) {
        if (neg(&icd_ver) != VK_SUCCESS)
            icd_ver = 5;
    }

    PFN_vkGetDeviceProcAddr gdpa =
        (PFN_vkGetDeviceProcAddr)dlsym(h, "vkGetDeviceProcAddr");
    if (!gdpa)
        gdpa = (PFN_vkGetDeviceProcAddr)gipa(VK_NULL_HANDLE, "vkGetDeviceProcAddr");

    g_vk.dl_handle = h;
    g_vk.icd_gipa = gipa;
    g_vk.icd_gdpa = gdpa;
    g_vk.icd_version = icd_ver;
    g_vk.selected_is_hardware = is_hardware ? 1 : 0;
    snprintf(g_vk.icd_path, sizeof(g_vk.icd_path), "%s", path);
    snprintf(g_vk.icd_name, sizeof(g_vk.icd_name), "%s",
             (name_override && name_override[0]) ? name_override : classify_icd_name(path));
    return 1;
}

static void close_icd_locked(void)
{
    if (g_vk.dl_handle) {
        dlclose(g_vk.dl_handle);
        g_vk.dl_handle = NULL;
    }
    g_vk.icd_gipa = NULL;
    g_vk.icd_gdpa = NULL;
    g_vk.icd_version = 0;
    g_vk.selected_is_hardware = 0;
    g_vk.icd_path[0] = '\0';
    snprintf(g_vk.icd_name, sizeof(g_vk.icd_name), "none");
    g_vk.active_instance = VK_NULL_HANDLE;
    g_vk.active_device = VK_NULL_HANDLE;
}

static void ensure_icd_locked(void)
{
    if (g_vk.initialized && g_vk.icd_gipa)
        return;

    if (!g_vk.accel_probed)
        probe_hw_accelerator_locked();

    /* 1. Explicit override via $EDEN_VK_ICD (or legacy $EDEN_VK_ICD_PATH) */
    const char *env_icd = getenv("EDEN_VK_ICD");
    if (!env_icd || !env_icd[0])
        env_icd = getenv("EDEN_VK_ICD_PATH");
    if (env_icd && env_icd[0]) {
        const char *cls = classify_icd_name(env_icd);
        int env_hw = (strcmp(cls, "lavapipe") != 0 && strcmp(cls, "swiftshader") != 0);
        if (try_open_icd_locked(env_icd, NULL, env_hw)) {
            g_vk.initialized = 1;
            return;
        }
    }

    /* 2. Highest-priority hardware ICD from IORegistry EdenGPUAccelerator */
    if (g_vk.hw_available && !is_gpu_disabled_locked()) {
        if (try_open_icd_locked(g_vk.hw_accel.icd_path, g_vk.hw_accel.icd_name, 1)) {
            g_vk.initialized = 1;
            return;
        }
    }

    /* 3. Mesa Lavapipe software Vulkan 1.3 (if staged) */
    if (try_open_icd_locked(EDEN_ICD_PATH_LAVAPIPE, "lavapipe", 0)) {
        g_vk.initialized = 1;
        return;
    }

    /* 4. SwiftShader guaranteed software fallback */
    if (try_open_icd_locked(EDEN_ICD_PATH_SWIFTSHADER, "swiftshader", 0)) {
        g_vk.initialized = 1;
        return;
    }

    g_vk.initialized = 1;
}

static PFN_vkGetInstanceProcAddr get_icd_gipa(void)
{
    pthread_mutex_lock(&g_vk.lock);
    ensure_icd_locked();
    PFN_vkGetInstanceProcAddr fn = g_vk.icd_gipa;
    pthread_mutex_unlock(&g_vk.lock);
    return fn;
}

/* =========================================================================
 * Public EdenOS introspection API
 * ========================================================================= */

EDEN_EXPORT int eden_vk_loader_is_hardware(void)
{
    pthread_mutex_lock(&g_vk.lock);
    ensure_icd_locked();
    int hw = g_vk.selected_is_hardware;
    pthread_mutex_unlock(&g_vk.lock);
    return hw;
}

EDEN_EXPORT int eden_vk_loader_venus_available(void)
{
    pthread_mutex_lock(&g_vk.lock);
    if (!g_vk.accel_probed)
        probe_hw_accelerator_locked();
    int v = g_vk.hw_available;
    pthread_mutex_unlock(&g_vk.lock);
    return v;
}

EDEN_EXPORT int eden_vk_loader_gpu_disabled(void)
{
    pthread_mutex_lock(&g_vk.lock);
    int d = is_gpu_disabled_locked();
    pthread_mutex_unlock(&g_vk.lock);
    return d;
}

EDEN_EXPORT void eden_vk_loader_set_probe_hooks(eden_vk_accel_probe_fn accel_fn,
                                                eden_vk_gpu_disabled_fn disabled_fn,
                                                void *ctx)
{
    pthread_mutex_lock(&g_vk.lock);
    g_vk.probe_fn = accel_fn;
    g_vk.disabled_fn = disabled_fn;
    g_vk.probe_ctx = ctx;
    close_icd_locked();
    g_vk.initialized = 0;
    g_vk.accel_probed = 0;
    pthread_mutex_unlock(&g_vk.lock);
}

EDEN_EXPORT const char *eden_vk_loader_selected_icd_path(void)
{
    pthread_mutex_lock(&g_vk.lock);
    ensure_icd_locked();
    const char *p = g_vk.icd_path;
    pthread_mutex_unlock(&g_vk.lock);
    return p;
}

EDEN_EXPORT const char *eden_vk_loader_selected_icd_name(void)
{
    pthread_mutex_lock(&g_vk.lock);
    ensure_icd_locked();
    const char *n = g_vk.icd_name;
    pthread_mutex_unlock(&g_vk.lock);
    return n;
}

EDEN_EXPORT uint32_t eden_vk_loader_icd_version(void)
{
    pthread_mutex_lock(&g_vk.lock);
    ensure_icd_locked();
    uint32_t v = g_vk.icd_version;
    pthread_mutex_unlock(&g_vk.lock);
    return v;
}

EDEN_EXPORT int eden_vk_loader_reselect(void)
{
    pthread_mutex_lock(&g_vk.lock);
    close_icd_locked();
    g_vk.initialized = 0;
    g_vk.accel_probed = 0;
    ensure_icd_locked();
    int ok = (g_vk.icd_gipa != NULL) ? 0 : -1;
    pthread_mutex_unlock(&g_vk.lock);
    return ok;
}

/* =========================================================================
 * Core Vulkan 1.3 Loader Entrypoints
 * ========================================================================= */

EDEN_EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL
vkGetInstanceProcAddr(VkInstance instance, const char *pName)
{
    if (!pName)
        return NULL;
    if (strcmp(pName, "vkGetInstanceProcAddr") == 0)
        return (PFN_vkVoidFunction)vkGetInstanceProcAddr;
    if (strcmp(pName, "vkGetDeviceProcAddr") == 0)
        return (PFN_vkVoidFunction)vkGetDeviceProcAddr;
    if (strcmp(pName, "vkCreateInstance") == 0)
        return (PFN_vkVoidFunction)vkCreateInstance;
    if (strcmp(pName, "vkDestroyInstance") == 0)
        return (PFN_vkVoidFunction)vkDestroyInstance;
    if (strcmp(pName, "vkCreateDevice") == 0)
        return (PFN_vkVoidFunction)vkCreateDevice;
    if (strcmp(pName, "vkDestroyDevice") == 0)
        return (PFN_vkVoidFunction)vkDestroyDevice;

    PFN_vkGetInstanceProcAddr gipa = get_icd_gipa();
    if (!gipa)
        return NULL;
    return gipa(instance, pName);
}

EDEN_EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL
vkGetDeviceProcAddr(VkDevice device, const char *pName)
{
    if (!pName)
        return NULL;
    if (strcmp(pName, "vkGetDeviceProcAddr") == 0)
        return (PFN_vkVoidFunction)vkGetDeviceProcAddr;

    pthread_mutex_lock(&g_vk.lock);
    ensure_icd_locked();
    PFN_vkGetDeviceProcAddr gdpa = g_vk.icd_gdpa;
    PFN_vkGetInstanceProcAddr gipa = g_vk.icd_gipa;
    VkInstance inst = g_vk.active_instance;
    pthread_mutex_unlock(&g_vk.lock);

    if (gdpa && device != VK_NULL_HANDLE) {
        PFN_vkVoidFunction fn = gdpa(device, pName);
        if (fn)
            return fn;
    }
    if (gipa && inst != VK_NULL_HANDLE) {
        PFN_vkGetDeviceProcAddr inst_gdpa =
            (PFN_vkGetDeviceProcAddr)gipa(inst, "vkGetDeviceProcAddr");
        if (inst_gdpa && device != VK_NULL_HANDLE)
            return inst_gdpa(device, pName);
    }
    return NULL;
}

EDEN_EXPORT VKAPI_ATTR VkResult VKAPI_CALL
vkEnumerateInstanceVersion(uint32_t *pApiVersion)
{
    if (!pApiVersion)
        return VK_ERROR_INITIALIZATION_FAILED;
    PFN_vkGetInstanceProcAddr gipa = get_icd_gipa();
    if (!gipa)
        return VK_ERROR_INCOMPATIBLE_DRIVER;
    PFN_vkEnumerateInstanceVersion fn =
        (PFN_vkEnumerateInstanceVersion)gipa(VK_NULL_HANDLE, "vkEnumerateInstanceVersion");
    if (!fn) {
        *pApiVersion = VK_API_VERSION_1_0;
        return VK_SUCCESS;
    }
    return fn(pApiVersion);
}

EDEN_EXPORT VKAPI_ATTR VkResult VKAPI_CALL
vkEnumerateInstanceExtensionProperties(const char *pLayerName,
                                       uint32_t *pPropertyCount,
                                       VkExtensionProperties *pProperties)
{
    PFN_vkGetInstanceProcAddr gipa = get_icd_gipa();
    if (!gipa)
        return VK_ERROR_INCOMPATIBLE_DRIVER;
    PFN_vkEnumerateInstanceExtensionProperties fn =
        (PFN_vkEnumerateInstanceExtensionProperties)gipa(
            VK_NULL_HANDLE, "vkEnumerateInstanceExtensionProperties");
    if (!fn)
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    return fn(pLayerName, pPropertyCount, pProperties);
}

EDEN_EXPORT VKAPI_ATTR VkResult VKAPI_CALL
vkEnumerateInstanceLayerProperties(uint32_t *pPropertyCount,
                                   VkLayerProperties *pProperties)
{
    if (pPropertyCount)
        *pPropertyCount = 0;
    (void)pProperties;
    return VK_SUCCESS;
}

EDEN_EXPORT VKAPI_ATTR VkResult VKAPI_CALL
vkCreateInstance(const VkInstanceCreateInfo *pCreateInfo,
                 const VkAllocationCallbacks *pAllocator,
                 VkInstance *pInstance)
{
    pthread_mutex_lock(&g_vk.lock);
    ensure_icd_locked();
    PFN_vkGetInstanceProcAddr gipa = g_vk.icd_gipa;
    int is_hw = g_vk.selected_is_hardware;
    const char *env_override = getenv("EDEN_VK_ICD");
    int has_override = (env_override && env_override[0]);
    pthread_mutex_unlock(&g_vk.lock);

    if (!gipa)
        return VK_ERROR_INCOMPATIBLE_DRIVER;

    PFN_vkCreateInstance fn =
        (PFN_vkCreateInstance)gipa(VK_NULL_HANDLE, "vkCreateInstance");
    if (!fn)
        return VK_ERROR_INCOMPATIBLE_DRIVER;

    VkResult res = fn(pCreateInfo, pAllocator, pInstance);

    /* If an auto-selected hardware ICD fails to initialize or exposes 0 physical devices,
     * transparently fall back to Lavapipe/SwiftShader (unless explicitly overridden). */
    if (!has_override && is_hw) {
        int need_fallback = (res != VK_SUCCESS);
        if (!need_fallback && pInstance && *pInstance != VK_NULL_HANDLE) {
            PFN_vkEnumeratePhysicalDevices enum_pd =
                (PFN_vkEnumeratePhysicalDevices)gipa(*pInstance, "vkEnumeratePhysicalDevices");
            uint32_t pd_count = 0;
            if (!enum_pd || enum_pd(*pInstance, &pd_count, NULL) != VK_SUCCESS || pd_count == 0) {
                PFN_vkDestroyInstance destroy_fn =
                    (PFN_vkDestroyInstance)gipa(*pInstance, "vkDestroyInstance");
                if (destroy_fn)
                    destroy_fn(*pInstance, pAllocator);
                *pInstance = VK_NULL_HANDLE;
                need_fallback = 1;
            }
        }
        if (need_fallback) {
            pthread_mutex_lock(&g_vk.lock);
            close_icd_locked();
            if (!try_open_icd_locked(EDEN_ICD_PATH_LAVAPIPE, "lavapipe", 0))
                try_open_icd_locked(EDEN_ICD_PATH_SWIFTSHADER, "swiftshader", 0);
            g_vk.initialized = 1;
            gipa = g_vk.icd_gipa;
            pthread_mutex_unlock(&g_vk.lock);
            if (!gipa)
                return VK_ERROR_INCOMPATIBLE_DRIVER;
            fn = (PFN_vkCreateInstance)gipa(VK_NULL_HANDLE, "vkCreateInstance");
            if (!fn)
                return VK_ERROR_INCOMPATIBLE_DRIVER;
            res = fn(pCreateInfo, pAllocator, pInstance);
        }
    }

    if (res == VK_SUCCESS && pInstance) {
        pthread_mutex_lock(&g_vk.lock);
        g_vk.active_instance = *pInstance;
        PFN_vkGetDeviceProcAddr gdpa =
            (PFN_vkGetDeviceProcAddr)gipa(*pInstance, "vkGetDeviceProcAddr");
        if (gdpa)
            g_vk.icd_gdpa = gdpa;
        pthread_mutex_unlock(&g_vk.lock);
    }
    return res;
}

EDEN_EXPORT VKAPI_ATTR void VKAPI_CALL
vkDestroyInstance(VkInstance instance, const VkAllocationCallbacks *pAllocator)
{
    if (instance == VK_NULL_HANDLE)
        return;
    PFN_vkGetInstanceProcAddr gipa = get_icd_gipa();
    if (!gipa)
        return;
    PFN_vkDestroyInstance fn =
        (PFN_vkDestroyInstance)gipa(instance, "vkDestroyInstance");
    if (fn)
        fn(instance, pAllocator);
    pthread_mutex_lock(&g_vk.lock);
    if (g_vk.active_instance == instance)
        g_vk.active_instance = VK_NULL_HANDLE;
    pthread_mutex_unlock(&g_vk.lock);
}

EDEN_EXPORT VKAPI_ATTR VkResult VKAPI_CALL
vkCreateDevice(VkPhysicalDevice physicalDevice,
               const VkDeviceCreateInfo *pCreateInfo,
               const VkAllocationCallbacks *pAllocator,
               VkDevice *pDevice)
{
    pthread_mutex_lock(&g_vk.lock);
    ensure_icd_locked();
    PFN_vkGetInstanceProcAddr gipa = g_vk.icd_gipa;
    VkInstance inst = g_vk.active_instance;
    pthread_mutex_unlock(&g_vk.lock);

    if (!gipa)
        return VK_ERROR_INITIALIZATION_FAILED;
    PFN_vkCreateDevice fn = (PFN_vkCreateDevice)gipa(inst, "vkCreateDevice");
    if (!fn)
        return VK_ERROR_INITIALIZATION_FAILED;
    VkResult res = fn(physicalDevice, pCreateInfo, pAllocator, pDevice);
    if (res == VK_SUCCESS && pDevice) {
        pthread_mutex_lock(&g_vk.lock);
        g_vk.active_device = *pDevice;
        pthread_mutex_unlock(&g_vk.lock);
    }
    return res;
}

EDEN_EXPORT VKAPI_ATTR void VKAPI_CALL
vkDestroyDevice(VkDevice device, const VkAllocationCallbacks *pAllocator)
{
    if (device == VK_NULL_HANDLE)
        return;
    PFN_vkDestroyDevice fn = (PFN_vkDestroyDevice)vkGetDeviceProcAddr(device, "vkDestroyDevice");
    if (fn)
        fn(device, pAllocator);
    pthread_mutex_lock(&g_vk.lock);
    if (g_vk.active_device == device)
        g_vk.active_device = VK_NULL_HANDLE;
    pthread_mutex_unlock(&g_vk.lock);
}

/* =========================================================================
 * Direct-linked Vulkan 1.0 - 1.3 dispatch wrappers
 * ========================================================================= */

static PFN_vkVoidFunction resolve_inst_fn(const char *name)
{
    pthread_mutex_lock(&g_vk.lock);
    ensure_icd_locked();
    PFN_vkGetInstanceProcAddr gipa = g_vk.icd_gipa;
    VkInstance inst = g_vk.active_instance;
    pthread_mutex_unlock(&g_vk.lock);
    return gipa ? gipa(inst, name) : NULL;
}

static PFN_vkVoidFunction resolve_dev_fn(VkDevice dev, const char *name)
{
    if (dev != VK_NULL_HANDLE) {
        PFN_vkVoidFunction fn = vkGetDeviceProcAddr(dev, name);
        if (fn)
            return fn;
    }
    pthread_mutex_lock(&g_vk.lock);
    VkDevice active_dev = g_vk.active_device;
    pthread_mutex_unlock(&g_vk.lock);
    if (active_dev != VK_NULL_HANDLE) {
        PFN_vkVoidFunction fn = vkGetDeviceProcAddr(active_dev, name);
        if (fn)
            return fn;
    }
    return resolve_inst_fn(name);
}

#define VK_INST_DISPATCH_RET(ret_type, err_val, name, params, args) \
    EDEN_EXPORT VKAPI_ATTR ret_type VKAPI_CALL name params { \
        PFN_##name fn = (PFN_##name)resolve_inst_fn(#name); \
        return fn ? fn args : (err_val); \
    }

#define VK_INST_DISPATCH_VOID(name, params, args) \
    EDEN_EXPORT VKAPI_ATTR void VKAPI_CALL name params { \
        PFN_##name fn = (PFN_##name)resolve_inst_fn(#name); \
        if (fn) fn args; \
    }

#define VK_DEV_DISPATCH_RET(ret_type, err_val, name, dev_arg, params, args) \
    EDEN_EXPORT VKAPI_ATTR ret_type VKAPI_CALL name params { \
        PFN_##name fn = (PFN_##name)resolve_dev_fn(dev_arg, #name); \
        return fn ? fn args : (err_val); \
    }

#define VK_DEV_DISPATCH_VOID(name, dev_arg, params, args) \
    EDEN_EXPORT VKAPI_ATTR void VKAPI_CALL name params { \
        PFN_##name fn = (PFN_##name)resolve_dev_fn(dev_arg, #name); \
        if (fn) fn args; \
    }

/* Instance / PhysicalDevice */
VK_INST_DISPATCH_RET(VkResult, VK_ERROR_INITIALIZATION_FAILED, vkEnumeratePhysicalDevices,
    (VkInstance instance, uint32_t *pPhysicalDeviceCount, VkPhysicalDevice *pPhysicalDevices),
    (instance, pPhysicalDeviceCount, pPhysicalDevices))
VK_INST_DISPATCH_VOID(vkGetPhysicalDeviceProperties,
    (VkPhysicalDevice physicalDevice, VkPhysicalDeviceProperties *pProperties),
    (physicalDevice, pProperties))
VK_INST_DISPATCH_VOID(vkGetPhysicalDeviceProperties2,
    (VkPhysicalDevice physicalDevice, VkPhysicalDeviceProperties2 *pProperties),
    (physicalDevice, pProperties))
VK_INST_DISPATCH_VOID(vkGetPhysicalDeviceFeatures,
    (VkPhysicalDevice physicalDevice, VkPhysicalDeviceFeatures *pFeatures),
    (physicalDevice, pFeatures))
VK_INST_DISPATCH_VOID(vkGetPhysicalDeviceFeatures2,
    (VkPhysicalDevice physicalDevice, VkPhysicalDeviceFeatures2 *pFeatures),
    (physicalDevice, pFeatures))
VK_INST_DISPATCH_VOID(vkGetPhysicalDeviceMemoryProperties,
    (VkPhysicalDevice physicalDevice, VkPhysicalDeviceMemoryProperties *pMemoryProperties),
    (physicalDevice, pMemoryProperties))
VK_INST_DISPATCH_VOID(vkGetPhysicalDeviceMemoryProperties2,
    (VkPhysicalDevice physicalDevice, VkPhysicalDeviceMemoryProperties2 *pMemoryProperties),
    (physicalDevice, pMemoryProperties))
VK_INST_DISPATCH_VOID(vkGetPhysicalDeviceQueueFamilyProperties,
    (VkPhysicalDevice physicalDevice, uint32_t *pQueueFamilyPropertyCount, VkQueueFamilyProperties *pQueueFamilyProperties),
    (physicalDevice, pQueueFamilyPropertyCount, pQueueFamilyProperties))
VK_INST_DISPATCH_VOID(vkGetPhysicalDeviceFormatProperties,
    (VkPhysicalDevice physicalDevice, VkFormat format, VkFormatProperties *pFormatProperties),
    (physicalDevice, format, pFormatProperties))
VK_INST_DISPATCH_RET(VkResult, VK_ERROR_EXTENSION_NOT_PRESENT, vkEnumerateDeviceExtensionProperties,
    (VkPhysicalDevice physicalDevice, const char *pLayerName, uint32_t *pPropertyCount, VkExtensionProperties *pProperties),
    (physicalDevice, pLayerName, pPropertyCount, pProperties))

/* Device / Queue */
VK_DEV_DISPATCH_VOID(vkGetDeviceQueue, device,
    (VkDevice device, uint32_t queueFamilyIndex, uint32_t queueIndex, VkQueue *pQueue),
    (device, queueFamilyIndex, queueIndex, pQueue))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_DEVICE_LOST, vkQueueSubmit, VK_NULL_HANDLE,
    (VkQueue queue, uint32_t submitCount, const VkSubmitInfo *pSubmits, VkFence fence),
    (queue, submitCount, pSubmits, fence))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_DEVICE_LOST, vkQueueWaitIdle, VK_NULL_HANDLE,
    (VkQueue queue), (queue))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_DEVICE_LOST, vkDeviceWaitIdle, device,
    (VkDevice device), (device))

/* Memory */
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_DEVICE_MEMORY, vkAllocateMemory, device,
    (VkDevice device, const VkMemoryAllocateInfo *pAllocateInfo, const VkAllocationCallbacks *pAllocator, VkDeviceMemory *pMemory),
    (device, pAllocateInfo, pAllocator, pMemory))
VK_DEV_DISPATCH_VOID(vkFreeMemory, device,
    (VkDevice device, VkDeviceMemory memory, const VkAllocationCallbacks *pAllocator),
    (device, memory, pAllocator))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_MEMORY_MAP_FAILED, vkMapMemory, device,
    (VkDevice device, VkDeviceMemory memory, VkDeviceSize offset, VkDeviceSize size, VkMemoryMapFlags flags, void **ppData),
    (device, memory, offset, size, flags, ppData))
VK_DEV_DISPATCH_VOID(vkUnmapMemory, device,
    (VkDevice device, VkDeviceMemory memory), (device, memory))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkFlushMappedMemoryRanges, device,
    (VkDevice device, uint32_t memoryRangeCount, const VkMappedMemoryRange *pMemoryRanges),
    (device, memoryRangeCount, pMemoryRanges))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkInvalidateMappedMemoryRanges, device,
    (VkDevice device, uint32_t memoryRangeCount, const VkMappedMemoryRange *pMemoryRanges),
    (device, memoryRangeCount, pMemoryRanges))

/* Buffers & Images */
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_DEVICE_MEMORY, vkCreateBuffer, device,
    (VkDevice device, const VkBufferCreateInfo *pCreateInfo, const VkAllocationCallbacks *pAllocator, VkBuffer *pBuffer),
    (device, pCreateInfo, pAllocator, pBuffer))
VK_DEV_DISPATCH_VOID(vkDestroyBuffer, device,
    (VkDevice device, VkBuffer buffer, const VkAllocationCallbacks *pAllocator),
    (device, buffer, pAllocator))
VK_DEV_DISPATCH_VOID(vkGetBufferMemoryRequirements, device,
    (VkDevice device, VkBuffer buffer, VkMemoryRequirements *pMemoryRequirements),
    (device, buffer, pMemoryRequirements))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_DEVICE_MEMORY, vkBindBufferMemory, device,
    (VkDevice device, VkBuffer buffer, VkDeviceMemory memory, VkDeviceSize memoryOffset),
    (device, buffer, memory, memoryOffset))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_DEVICE_MEMORY, vkCreateImage, device,
    (VkDevice device, const VkImageCreateInfo *pCreateInfo, const VkAllocationCallbacks *pAllocator, VkImage *pImage),
    (device, pCreateInfo, pAllocator, pImage))
VK_DEV_DISPATCH_VOID(vkDestroyImage, device,
    (VkDevice device, VkImage image, const VkAllocationCallbacks *pAllocator),
    (device, image, pAllocator))
VK_DEV_DISPATCH_VOID(vkGetImageMemoryRequirements, device,
    (VkDevice device, VkImage image, VkMemoryRequirements *pMemoryRequirements),
    (device, image, pMemoryRequirements))
VK_DEV_DISPATCH_VOID(vkGetImageSubresourceLayout, device,
    (VkDevice device, VkImage image, const VkImageSubresource *pSubresource, VkSubresourceLayout *pLayout),
    (device, image, pSubresource, pLayout))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_DEVICE_MEMORY, vkBindImageMemory, device,
    (VkDevice device, VkImage image, VkDeviceMemory memory, VkDeviceSize memoryOffset),
    (device, image, memory, memoryOffset))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_DEVICE_MEMORY, vkCreateImageView, device,
    (VkDevice device, const VkImageViewCreateInfo *pCreateInfo, const VkAllocationCallbacks *pAllocator, VkImageView *pView),
    (device, pCreateInfo, pAllocator, pView))
VK_DEV_DISPATCH_VOID(vkDestroyImageView, device,
    (VkDevice device, VkImageView imageView, const VkAllocationCallbacks *pAllocator),
    (device, imageView, pAllocator))

/* Shaders, Pipelines, RenderPasses, Framebuffers, Descriptors, Samplers */
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkCreateShaderModule, device,
    (VkDevice device, const VkShaderModuleCreateInfo *pCreateInfo, const VkAllocationCallbacks *pAllocator, VkShaderModule *pShaderModule),
    (device, pCreateInfo, pAllocator, pShaderModule))
VK_DEV_DISPATCH_VOID(vkDestroyShaderModule, device,
    (VkDevice device, VkShaderModule shaderModule, const VkAllocationCallbacks *pAllocator),
    (device, shaderModule, pAllocator))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkCreatePipelineLayout, device,
    (VkDevice device, const VkPipelineLayoutCreateInfo *pCreateInfo, const VkAllocationCallbacks *pAllocator, VkPipelineLayout *pPipelineLayout),
    (device, pCreateInfo, pAllocator, pPipelineLayout))
VK_DEV_DISPATCH_VOID(vkDestroyPipelineLayout, device,
    (VkDevice device, VkPipelineLayout pipelineLayout, const VkAllocationCallbacks *pAllocator),
    (device, pipelineLayout, pAllocator))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkCreateRenderPass, device,
    (VkDevice device, const VkRenderPassCreateInfo *pCreateInfo, const VkAllocationCallbacks *pAllocator, VkRenderPass *pRenderPass),
    (device, pCreateInfo, pAllocator, pRenderPass))
VK_DEV_DISPATCH_VOID(vkDestroyRenderPass, device,
    (VkDevice device, VkRenderPass renderPass, const VkAllocationCallbacks *pAllocator),
    (device, renderPass, pAllocator))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkCreateFramebuffer, device,
    (VkDevice device, const VkFramebufferCreateInfo *pCreateInfo, const VkAllocationCallbacks *pAllocator, VkFramebuffer *pFramebuffer),
    (device, pCreateInfo, pAllocator, pFramebuffer))
VK_DEV_DISPATCH_VOID(vkDestroyFramebuffer, device,
    (VkDevice device, VkFramebuffer framebuffer, const VkAllocationCallbacks *pAllocator),
    (device, framebuffer, pAllocator))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkCreateGraphicsPipelines, device,
    (VkDevice device, VkPipelineCache pipelineCache, uint32_t createInfoCount, const VkGraphicsPipelineCreateInfo *pCreateInfos, const VkAllocationCallbacks *pAllocator, VkPipeline *pPipelines),
    (device, pipelineCache, createInfoCount, pCreateInfos, pAllocator, pPipelines))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkCreateComputePipelines, device,
    (VkDevice device, VkPipelineCache pipelineCache, uint32_t createInfoCount, const VkComputePipelineCreateInfo *pCreateInfos, const VkAllocationCallbacks *pAllocator, VkPipeline *pPipelines),
    (device, pipelineCache, createInfoCount, pCreateInfos, pAllocator, pPipelines))
VK_DEV_DISPATCH_VOID(vkDestroyPipeline, device,
    (VkDevice device, VkPipeline pipeline, const VkAllocationCallbacks *pAllocator),
    (device, pipeline, pAllocator))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkCreateDescriptorSetLayout, device,
    (VkDevice device, const VkDescriptorSetLayoutCreateInfo *pCreateInfo, const VkAllocationCallbacks *pAllocator, VkDescriptorSetLayout *pSetLayout),
    (device, pCreateInfo, pAllocator, pSetLayout))
VK_DEV_DISPATCH_VOID(vkDestroyDescriptorSetLayout, device,
    (VkDevice device, VkDescriptorSetLayout descriptorSetLayout, const VkAllocationCallbacks *pAllocator),
    (device, descriptorSetLayout, pAllocator))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkCreateDescriptorPool, device,
    (VkDevice device, const VkDescriptorPoolCreateInfo *pCreateInfo, const VkAllocationCallbacks *pAllocator, VkDescriptorPool *pDescriptorPool),
    (device, pCreateInfo, pAllocator, pDescriptorPool))
VK_DEV_DISPATCH_VOID(vkDestroyDescriptorPool, device,
    (VkDevice device, VkDescriptorPool descriptorPool, const VkAllocationCallbacks *pAllocator),
    (device, descriptorPool, pAllocator))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_POOL_MEMORY, vkAllocateDescriptorSets, device,
    (VkDevice device, const VkDescriptorSetAllocateInfo *pAllocateInfo, VkDescriptorSet *pDescriptorSets),
    (device, pAllocateInfo, pDescriptorSets))
VK_DEV_DISPATCH_VOID(vkUpdateDescriptorSets, device,
    (VkDevice device, uint32_t descriptorWriteCount, const VkWriteDescriptorSet *pDescriptorWrites, uint32_t descriptorCopyCount, const VkCopyDescriptorSet *pDescriptorCopies),
    (device, descriptorWriteCount, pDescriptorWrites, descriptorCopyCount, pDescriptorCopies))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkCreateSampler, device,
    (VkDevice device, const VkSamplerCreateInfo *pCreateInfo, const VkAllocationCallbacks *pAllocator, VkSampler *pSampler),
    (device, pCreateInfo, pAllocator, pSampler))
VK_DEV_DISPATCH_VOID(vkDestroySampler, device,
    (VkDevice device, VkSampler sampler, const VkAllocationCallbacks *pAllocator),
    (device, sampler, pAllocator))

/* Command Pools & Command Buffers */
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkCreateCommandPool, device,
    (VkDevice device, const VkCommandPoolCreateInfo *pCreateInfo, const VkAllocationCallbacks *pAllocator, VkCommandPool *pCommandPool),
    (device, pCreateInfo, pAllocator, pCommandPool))
VK_DEV_DISPATCH_VOID(vkDestroyCommandPool, device,
    (VkDevice device, VkCommandPool commandPool, const VkAllocationCallbacks *pAllocator),
    (device, commandPool, pAllocator))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkResetCommandPool, device,
    (VkDevice device, VkCommandPool commandPool, VkCommandPoolResetFlags flags),
    (device, commandPool, flags))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkAllocateCommandBuffers, device,
    (VkDevice device, const VkCommandBufferAllocateInfo *pAllocateInfo, VkCommandBuffer *pCommandBuffers),
    (device, pAllocateInfo, pCommandBuffers))
VK_DEV_DISPATCH_VOID(vkFreeCommandBuffers, device,
    (VkDevice device, VkCommandPool commandPool, uint32_t commandBufferCount, const VkCommandBuffer *pCommandBuffers),
    (device, commandPool, commandBufferCount, pCommandBuffers))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkBeginCommandBuffer, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, const VkCommandBufferBeginInfo *pBeginInfo),
    (commandBuffer, pBeginInfo))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkEndCommandBuffer, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer), (commandBuffer))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkResetCommandBuffer, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, VkCommandBufferResetFlags flags),
    (commandBuffer, flags))

/* Command recording */
VK_DEV_DISPATCH_VOID(vkCmdBeginRenderPass, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, const VkRenderPassBeginInfo *pRenderPassBegin, VkSubpassContents contents),
    (commandBuffer, pRenderPassBegin, contents))
VK_DEV_DISPATCH_VOID(vkCmdEndRenderPass, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer), (commandBuffer))
VK_DEV_DISPATCH_VOID(vkCmdBindPipeline, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, VkPipelineBindPoint pipelineBindPoint, VkPipeline pipeline),
    (commandBuffer, pipelineBindPoint, pipeline))
VK_DEV_DISPATCH_VOID(vkCmdSetViewport, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, uint32_t firstViewport, uint32_t viewportCount, const VkViewport *pViewports),
    (commandBuffer, firstViewport, viewportCount, pViewports))
VK_DEV_DISPATCH_VOID(vkCmdSetScissor, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, uint32_t firstScissor, uint32_t scissorCount, const VkRect2D *pScissors),
    (commandBuffer, firstScissor, scissorCount, pScissors))
VK_DEV_DISPATCH_VOID(vkCmdBindVertexBuffers, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, uint32_t firstBinding, uint32_t bindingCount, const VkBuffer *pBuffers, const VkDeviceSize *pOffsets),
    (commandBuffer, firstBinding, bindingCount, pBuffers, pOffsets))
VK_DEV_DISPATCH_VOID(vkCmdBindIndexBuffer, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset, VkIndexType indexType),
    (commandBuffer, buffer, offset, indexType))
VK_DEV_DISPATCH_VOID(vkCmdBindDescriptorSets, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, VkPipelineBindPoint pipelineBindPoint, VkPipelineLayout layout, uint32_t firstSet, uint32_t descriptorSetCount, const VkDescriptorSet *pDescriptorSets, uint32_t dynamicOffsetCount, const uint32_t *pDynamicOffsets),
    (commandBuffer, pipelineBindPoint, layout, firstSet, descriptorSetCount, pDescriptorSets, dynamicOffsetCount, pDynamicOffsets))
VK_DEV_DISPATCH_VOID(vkCmdPushConstants, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, VkPipelineLayout layout, VkShaderStageFlags stageFlags, uint32_t offset, uint32_t size, const void *pValues),
    (commandBuffer, layout, stageFlags, offset, size, pValues))
VK_DEV_DISPATCH_VOID(vkCmdDraw, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance),
    (commandBuffer, vertexCount, instanceCount, firstVertex, firstInstance))
VK_DEV_DISPATCH_VOID(vkCmdDrawIndexed, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance),
    (commandBuffer, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance))
VK_DEV_DISPATCH_VOID(vkCmdDispatch, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ),
    (commandBuffer, groupCountX, groupCountY, groupCountZ))
VK_DEV_DISPATCH_VOID(vkCmdPipelineBarrier, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, VkPipelineStageFlags srcStageMask, VkPipelineStageFlags dstStageMask, VkDependencyFlags dependencyFlags, uint32_t memoryBarrierCount, const VkMemoryBarrier *pMemoryBarriers, uint32_t bufferMemoryBarrierCount, const VkBufferMemoryBarrier *pBufferMemoryBarriers, uint32_t imageMemoryBarrierCount, const VkImageMemoryBarrier *pImageMemoryBarriers),
    (commandBuffer, srcStageMask, dstStageMask, dependencyFlags, memoryBarrierCount, pMemoryBarriers, bufferMemoryBarrierCount, pBufferMemoryBarriers, imageMemoryBarrierCount, pImageMemoryBarriers))
VK_DEV_DISPATCH_VOID(vkCmdCopyBuffer, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, VkBuffer srcBuffer, VkBuffer dstBuffer, uint32_t regionCount, const VkBufferCopy *pRegions),
    (commandBuffer, srcBuffer, dstBuffer, regionCount, pRegions))
VK_DEV_DISPATCH_VOID(vkCmdCopyImage, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, VkImage srcImage, VkImageLayout srcImageLayout, VkImage dstImage, VkImageLayout dstImageLayout, uint32_t regionCount, const VkImageCopy *pRegions),
    (commandBuffer, srcImage, srcImageLayout, dstImage, dstImageLayout, regionCount, pRegions))
VK_DEV_DISPATCH_VOID(vkCmdCopyBufferToImage, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, VkBuffer srcBuffer, VkImage dstImage, VkImageLayout dstImageLayout, uint32_t regionCount, const VkBufferImageCopy *pRegions),
    (commandBuffer, srcBuffer, dstImage, dstImageLayout, regionCount, pRegions))
VK_DEV_DISPATCH_VOID(vkCmdCopyImageToBuffer, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, VkImage srcImage, VkImageLayout srcImageLayout, VkBuffer dstBuffer, uint32_t regionCount, const VkBufferImageCopy *pRegions),
    (commandBuffer, srcImage, srcImageLayout, dstBuffer, regionCount, pRegions))
VK_DEV_DISPATCH_VOID(vkCmdBlitImage, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, VkImage srcImage, VkImageLayout srcImageLayout, VkImage dstImage, VkImageLayout dstImageLayout, uint32_t regionCount, const VkImageBlit *pRegions, VkFilter filter),
    (commandBuffer, srcImage, srcImageLayout, dstImage, dstImageLayout, regionCount, pRegions, filter))
VK_DEV_DISPATCH_VOID(vkCmdClearColorImage, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, VkImage image, VkImageLayout imageLayout, const VkClearColorValue *pColor, uint32_t rangeCount, const VkImageSubresourceRange *pRanges),
    (commandBuffer, image, imageLayout, pColor, rangeCount, pRanges))

/* Synchronization */
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkCreateFence, device,
    (VkDevice device, const VkFenceCreateInfo *pCreateInfo, const VkAllocationCallbacks *pAllocator, VkFence *pFence),
    (device, pCreateInfo, pAllocator, pFence))
VK_DEV_DISPATCH_VOID(vkDestroyFence, device,
    (VkDevice device, VkFence fence, const VkAllocationCallbacks *pAllocator),
    (device, fence, pAllocator))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkResetFences, device,
    (VkDevice device, uint32_t fenceCount, const VkFence *pFences),
    (device, fenceCount, pFences))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_DEVICE_LOST, vkWaitForFences, device,
    (VkDevice device, uint32_t fenceCount, const VkFence *pFences, VkBool32 waitAll, uint64_t timeout),
    (device, fenceCount, pFences, waitAll, timeout))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_DEVICE_LOST, vkGetFenceStatus, device,
    (VkDevice device, VkFence fence), (device, fence))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_OUT_OF_HOST_MEMORY, vkCreateSemaphore, device,
    (VkDevice device, const VkSemaphoreCreateInfo *pCreateInfo, const VkAllocationCallbacks *pAllocator, VkSemaphore *pSemaphore),
    (device, pCreateInfo, pAllocator, pSemaphore))
VK_DEV_DISPATCH_VOID(vkDestroySemaphore, device,
    (VkDevice device, VkSemaphore semaphore, const VkAllocationCallbacks *pAllocator),
    (device, semaphore, pAllocator))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_DEVICE_LOST, vkWaitSemaphores, device,
    (VkDevice device, const VkSemaphoreWaitInfo *pWaitInfo, uint64_t timeout),
    (device, pWaitInfo, timeout))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_DEVICE_LOST, vkSignalSemaphore, device,
    (VkDevice device, const VkSemaphoreSignalInfo *pSignalInfo),
    (device, pSignalInfo))
VK_DEV_DISPATCH_RET(VkResult, VK_ERROR_DEVICE_LOST, vkGetSemaphoreCounterValue, device,
    (VkDevice device, VkSemaphore semaphore, uint64_t *pValue),
    (device, semaphore, pValue))

/* Vulkan 1.3 dynamic rendering */
VK_DEV_DISPATCH_VOID(vkCmdBeginRendering, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer, const VkRenderingInfo *pRenderingInfo),
    (commandBuffer, pRenderingInfo))
VK_DEV_DISPATCH_VOID(vkCmdEndRendering, VK_NULL_HANDLE,
    (VkCommandBuffer commandBuffer), (commandBuffer))
