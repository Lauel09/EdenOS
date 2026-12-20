/*
 * eden_vk_loader.h - EdenOS unified Vulkan 1.3 ICD loader & auto-selector.
 *
 * Selection order:
 *   1. $EDEN_VK_ICD (or $EDEN_VK_ICD_PATH) explicit override
 *   2. /usr/lib/libvulkan_virtio.dylib (Mesa Venus, when IOVirtIOGPU reports
 *      VIRTIO_GPU_F_RESOURCE_BLOB + CONTEXT_INIT + CAPSET_VENUS)
 *   3. /usr/lib/libvulkan_lvp.dylib (Mesa Lavapipe, if staged)
 *   4. /usr/lib/libvk_swiftshader.dylib (guaranteed dual-arch software fallback)
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef EDEN_VK_LOADER_H
#define EDEN_VK_LOADER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Returns 1 if IOVirtIOGPU advertises RESOURCE_BLOB + CONTEXT_INIT + CAPSET_VENUS. */
int eden_vk_loader_venus_available(void);

/* Returns the resolved path of the active Vulkan ICD (or "" if none loaded). */
const char *eden_vk_loader_selected_icd_path(void);

/* Returns short backend name: "venus", "lavapipe", "swiftshader", "custom", or "none". */
const char *eden_vk_loader_selected_icd_name(void);

/* Returns negotiated ICD interface version (typically 5). */
uint32_t eden_vk_loader_icd_version(void);

/* Forces re-evaluation of $EDEN_VK_ICD and ICD selection (for test harnesses
 * when no VkInstance is currently live). Returns 0 on success. */
int eden_vk_loader_reselect(void);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_VK_LOADER_H */
