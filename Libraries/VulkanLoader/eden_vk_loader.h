/*
 * eden_vk_loader.h - EdenOS unified Vulkan 1.3 ICD loader & auto-selector.
 *
 * Selection order:
 *   1. $EDEN_VK_ICD (or $EDEN_VK_ICD_PATH) explicit override
 *   2. Highest-priority hardware ICD discovered via IORegistry
 *      EdenGPUAccelerator (VulkanICDPath, IsHardware=true, EdenGPUPriority),
 *      unless disabled by eden_gpu=off (boot-arg or $EDEN_GPU=off)
 *   3. /usr/lib/libvulkan_lvp.dylib (Mesa Lavapipe, if staged)
 *   4. /usr/lib/libvk_swiftshader.dylib (guaranteed dual-arch software fallback)
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef EDEN_VK_LOADER_H
#define EDEN_VK_LOADER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct eden_vk_accel_desc {
    char icd_path[256];
    char icd_name[32];
    int is_hardware;
    uint32_t priority;
} eden_vk_accel_desc_t;

typedef size_t (*eden_vk_accel_probe_fn)(void *ctx, eden_vk_accel_desc_t *out_list,
                                         size_t max_count);
typedef int (*eden_vk_gpu_disabled_fn)(void *ctx);

/* Returns 1 if the selected Vulkan ICD is a hardware accelerator ICD. */
int eden_vk_loader_is_hardware(void);

/* Backward-compatible alias for eden_vk_loader_is_hardware(). */
int eden_vk_loader_venus_available(void);

/* Returns 1 if eden_gpu=off is active (env EDEN_GPU=off or kern.bootargs). */
int eden_vk_loader_gpu_disabled(void);

/* Returns the resolved path of the active Vulkan ICD (or "" if none loaded). */
const char *eden_vk_loader_selected_icd_path(void);

/* Returns short backend name (e.g. "anv", "venus", "lavapipe", "swiftshader", "custom", "none"). */
const char *eden_vk_loader_selected_icd_name(void);

/* Returns negotiated ICD interface version (typically 5). */
uint32_t eden_vk_loader_icd_version(void);

/* Forces re-evaluation of $EDEN_VK_ICD, eden_gpu=off, and IORegistry discovery
 * (for test harnesses when no VkInstance is currently live). Returns 0 on success. */
int eden_vk_loader_reselect(void);

/* Test hook: override IORegistry EdenGPUAccelerator discovery and/or eden_gpu=off check.
 * Pass NULL to restore default IOKit/sysctl probing. */
void eden_vk_loader_set_probe_hooks(eden_vk_accel_probe_fn accel_fn,
                                    eden_vk_gpu_disabled_fn disabled_fn,
                                    void *ctx);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_VK_LOADER_H */
