/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * eden_drm_core.c - Pure C hardware-independent GPU driver registry,
 * automatic firmware fallback, GEM buffer manager, and fence sync (`GPU-2`).
 */

#include "eden_drm_core.h"

#include <string.h>

#define EDEN_DRM_PAGE_SIZE 4096ULL
#define EDEN_DRM_FALLBACK_VA_BASE 0x10000000ULL

static uint64_t align_up_u64(uint64_t val, uint64_t align) {
    if (align == 0ULL)
        align = EDEN_DRM_PAGE_SIZE;
    if (val > UINT64_MAX - (align - 1ULL))
        return 0ULL;
    return (val + align - 1ULL) & ~(align - 1ULL);
}

static void copy_name_trunc(char dst[32], const char *src) {
    size_t i = 0;
    if (src != NULL) {
        while (i < 31u && src[i] != '\0') {
            dst[i] = src[i];
            i++;
        }
    }
    while (i < 32u) {
        dst[i++] = '\0';
    }
}

static void select_best_provider(eden_drm_core_t *core) {
    int32_t best = -1;
    uint32_t best_prio = 0u;

    for (uint32_t i = 0u; i < EDEN_GPU_MAX_PROVIDERS; i++) {
        const eden_drm_provider_slot_t *slot = &core->providers[i];
        if (!slot->in_use || !slot->healthy)
            continue;
        if (best < 0 || slot->info.priority > best_prio) {
            best = (int32_t)i;
            best_prio = slot->info.priority;
        }
    }
    core->active_index = best;
}

static eden_drm_provider_slot_t *active_slot(eden_drm_core_t *core) {
    if (core == NULL || core->active_index < 0 ||
        (uint32_t)core->active_index >= EDEN_GPU_MAX_PROVIDERS) {
        return NULL;
    }
    eden_drm_provider_slot_t *slot = &core->providers[core->active_index];
    if (!slot->in_use || !slot->healthy)
        return NULL;
    return slot;
}

static eden_drm_provider_slot_t *find_provider_by_id(eden_drm_core_t *core,
                                                     uint32_t provider_id) {
    if (core == NULL || provider_id == 0u)
        return NULL;
    for (uint32_t i = 0u; i < EDEN_GPU_MAX_PROVIDERS; i++) {
        if (core->providers[i].in_use &&
            core->providers[i].provider_id == provider_id) {
            return &core->providers[i];
        }
    }
    return NULL;
}

static void release_gem_slot(eden_drm_core_t *core, eden_drm_gem_object_t *bo) {
    if (!bo->in_use)
        return;
    eden_drm_provider_slot_t *prov = find_provider_by_id(core, bo->provider_id);
    if (prov != NULL && prov->ops.gem_free != NULL) {
        prov->ops.gem_free(prov->ctx, bo->driver_priv, bo->gpu_va, bo->size);
    }
    memset(bo, 0, sizeof(*bo));
}

void eden_drm_core_init(eden_drm_core_t *core) {
    if (core == NULL)
        return;
    memset(core, 0, sizeof(*core));
    core->next_provider_id = 1u;
    core->active_index = -1;
    core->next_gem_handle = 1u;
    core->next_global_name = 100u;
    core->next_fallback_va = EDEN_DRM_FALLBACK_VA_BASE;
    core->next_ctx_id = 1u;
}

void eden_drm_core_destroy(eden_drm_core_t *core) {
    if (core == NULL)
        return;
    for (uint32_t i = 0u; i < EDEN_GPU_MAX_GEM_HANDLES; i++) {
        if (core->gems[i].in_use) {
            release_gem_slot(core, &core->gems[i]);
        }
    }
    memset(core, 0, sizeof(*core));
    core->active_index = -1;
}

int eden_drm_register_provider(eden_drm_core_t *core,
                               const eden_gpu_provider_desc_t *desc,
                               uint32_t *out_provider_id) {
    if (core == NULL || desc == NULL || desc->name == NULL ||
        desc->name[0] == '\0' || desc->ops == NULL) {
        return EDEN_GPU_ERR_INVAL;
    }

    int32_t free_idx = -1;
    for (uint32_t i = 0u; i < EDEN_GPU_MAX_PROVIDERS; i++) {
        if (!core->providers[i].in_use) {
            free_idx = (int32_t)i;
            break;
        }
    }
    if (free_idx < 0)
        return EDEN_GPU_ERR_NOSPC;

    eden_drm_provider_slot_t *slot = &core->providers[free_idx];
    memset(slot, 0, sizeof(*slot));
    slot->in_use = 1;
    slot->healthy = 1;
    slot->provider_id = core->next_provider_id++;
    if (core->next_provider_id == 0u)
        core->next_provider_id = 1u;

    slot->info.abi_version = EDEN_GPU_ABI_VERSION;
    slot->info.vendor = (uint32_t)desc->vendor;
    slot->info.pci_vendor_id = desc->pci_vendor_id;
    slot->info.pci_device_id = desc->pci_device_id;
    slot->info.priority = desc->priority;
    slot->info.caps = desc->caps;
    slot->info.active_width = desc->initial_mode.width;
    slot->info.active_height = desc->initial_mode.height;
    slot->info.active_stride = desc->initial_mode.stride;
    slot->info.active_bpp = desc->initial_mode.bpp;
    copy_name_trunc(slot->info.name, desc->name);

    slot->active_mode = desc->initial_mode;
    slot->ops = *desc->ops;
    slot->ctx = desc->ctx;

    if (slot->ops.get_modes != NULL) {
        eden_gpu_mode_t tmp[EDEN_GPU_MAX_MODES];
        uint32_t count = 0u;
        if (slot->ops.get_modes(slot->ctx, tmp, EDEN_GPU_MAX_MODES, &count) ==
            EDEN_GPU_OK) {
            slot->info.mode_count = count;
        }
    }

    select_best_provider(core);
    if (out_provider_id != NULL)
        *out_provider_id = slot->provider_id;
    return EDEN_GPU_OK;
}

int eden_drm_unregister_provider(eden_drm_core_t *core, uint32_t provider_id) {
    eden_drm_provider_slot_t *slot = find_provider_by_id(core, provider_id);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;

    int was_active = (core->active_index >= 0 &&
                      &core->providers[core->active_index] == slot);

    for (uint32_t i = 0u; i < EDEN_GPU_MAX_GEM_HANDLES; i++) {
        if (core->gems[i].in_use && core->gems[i].provider_id == provider_id) {
            release_gem_slot(core, &core->gems[i]);
        }
    }
    for (uint32_t i = 0u; i < EDEN_GPU_MAX_CONTEXTS; i++) {
        if (core->contexts[i].in_use &&
            core->contexts[i].provider_id == provider_id) {
            memset(&core->contexts[i], 0, sizeof(core->contexts[i]));
        }
    }

    memset(slot, 0, sizeof(*slot));
    select_best_provider(core);
    if (was_active && core->active_index >= 0) {
        core->fallback_count++;
    }
    return EDEN_GPU_OK;
}

int eden_drm_mark_provider_failed(eden_drm_core_t *core, uint32_t provider_id) {
    eden_drm_provider_slot_t *slot = find_provider_by_id(core, provider_id);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;

    int was_active = (core->active_index >= 0 &&
                      &core->providers[core->active_index] == slot);
    slot->healthy = 0;
    select_best_provider(core);
    if (was_active && core->active_index >= 0) {
        core->fallback_count++;
    }
    return EDEN_GPU_OK;
}

int eden_drm_get_active_capabilities(const eden_drm_core_t *core,
                                     eden_gpu_capabilities_t *out_caps) {
    if (core == NULL || out_caps == NULL)
        return EDEN_GPU_ERR_INVAL;
    if (core->active_index < 0 ||
        (uint32_t)core->active_index >= EDEN_GPU_MAX_PROVIDERS) {
        return EDEN_GPU_ERR_NOENT;
    }
    const eden_drm_provider_slot_t *slot = &core->providers[core->active_index];
    if (!slot->in_use || !slot->healthy)
        return EDEN_GPU_ERR_NOENT;

    *out_caps = slot->info;
    return EDEN_GPU_OK;
}

uint32_t eden_drm_get_active_provider_id(const eden_drm_core_t *core) {
    if (core == NULL || core->active_index < 0 ||
        (uint32_t)core->active_index >= EDEN_GPU_MAX_PROVIDERS) {
        return 0u;
    }
    const eden_drm_provider_slot_t *slot = &core->providers[core->active_index];
    if (!slot->in_use || !slot->healthy)
        return 0u;
    return slot->provider_id;
}

int eden_drm_validate_mode(uint32_t width, uint32_t height, uint32_t bpp) {
    if (width < 320u || width > EDEN_GPU_MAX_WIDTH)
        return EDEN_GPU_ERR_INVAL;
    if (height < 200u || height > EDEN_GPU_MAX_HEIGHT)
        return EDEN_GPU_ERR_INVAL;
    if (bpp != 0u && bpp != 16u && bpp != 24u && bpp != 32u)
        return EDEN_GPU_ERR_INVAL;
    return EDEN_GPU_OK;
}

int eden_drm_get_modes(eden_drm_core_t *core, eden_gpu_mode_t *modes,
                       uint32_t max_modes, uint32_t *out_count) {
    if (core == NULL || modes == NULL || max_modes == 0u || out_count == NULL)
        return EDEN_GPU_ERR_INVAL;
    eden_drm_provider_slot_t *slot = active_slot(core);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;
    if (slot->ops.get_modes == NULL) {
        if (slot->active_mode.width > 0u && slot->active_mode.height > 0u) {
            modes[0] = slot->active_mode;
            *out_count = 1u;
            return EDEN_GPU_OK;
        }
        *out_count = 0u;
        return EDEN_GPU_OK;
    }
    uint32_t capped = max_modes > EDEN_GPU_MAX_MODES ? EDEN_GPU_MAX_MODES : max_modes;
    int rc = slot->ops.get_modes(slot->ctx, modes, capped, out_count);
    if (rc == EDEN_GPU_OK) {
        slot->info.mode_count = *out_count;
    }
    return rc;
}

int eden_drm_set_mode(eden_drm_core_t *core, uint32_t width, uint32_t height,
                      eden_gpu_mode_t *out_active) {
    if (core == NULL)
        return EDEN_GPU_ERR_INVAL;
    int vrc = eden_drm_validate_mode(width, height, 32u);
    if (vrc != EDEN_GPU_OK)
        return vrc;

    eden_drm_provider_slot_t *slot = active_slot(core);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;
    if (slot->ops.set_mode == NULL)
        return EDEN_GPU_ERR_UNSUP;

    eden_gpu_mode_t next_mode;
    memset(&next_mode, 0, sizeof(next_mode));
    int rc = slot->ops.set_mode(slot->ctx, width, height, &next_mode);
    if (rc == EDEN_GPU_ERR_IO) {
        /* Fatal hardware mode-set error: demote failed provider and fall back */
        slot->consecutive_errors++;
        slot->healthy = 0;
        select_best_provider(core);
        eden_drm_provider_slot_t *fb = active_slot(core);
        if (fb != NULL) {
            core->fallback_count++;
            if (fb->ops.set_mode != NULL) {
                memset(&next_mode, 0, sizeof(next_mode));
                rc = fb->ops.set_mode(fb->ctx, width, height, &next_mode);
                if (rc == EDEN_GPU_OK) {
                    fb->active_mode = next_mode;
                    fb->info.active_width = next_mode.width;
                    fb->info.active_height = next_mode.height;
                    fb->info.active_stride = next_mode.stride;
                    fb->info.active_bpp = next_mode.bpp;
                    if (out_active != NULL)
                        *out_active = next_mode;
                    return EDEN_GPU_OK;
                }
            }
            /* Even if firmware fallback has fixed mode, report its live geometry */
            if (out_active != NULL)
                *out_active = fb->active_mode;
            return EDEN_GPU_OK;
        }
        return EDEN_GPU_ERR_IO;
    }

    if (rc != EDEN_GPU_OK)
        return rc;

    slot->consecutive_errors = 0u;
    slot->active_mode = next_mode;
    slot->info.active_width = next_mode.width;
    slot->info.active_height = next_mode.height;
    slot->info.active_stride = next_mode.stride;
    slot->info.active_bpp = next_mode.bpp;
    if (out_active != NULL)
        *out_active = next_mode;
    return EDEN_GPU_OK;
}

int eden_drm_flush_rect(eden_drm_core_t *core, const eden_gpu_rect_t *rect) {
    if (core == NULL || rect == NULL || rect->width == 0u || rect->height == 0u)
        return EDEN_GPU_ERR_INVAL;
    eden_drm_provider_slot_t *slot = active_slot(core);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;
    if (slot->ops.flush_rect == NULL)
        return EDEN_GPU_OK; /* Direct linear framebuffer needs no explicit flush */

    eden_gpu_rect_t clamped = *rect;
    if (slot->active_mode.width > 0u && slot->active_mode.height > 0u) {
        if (clamped.x >= slot->active_mode.width ||
            clamped.y >= slot->active_mode.height) {
            return EDEN_GPU_ERR_INVAL;
        }
        if (clamped.width > slot->active_mode.width - clamped.x)
            clamped.width = slot->active_mode.width - clamped.x;
        if (clamped.height > slot->active_mode.height - clamped.y)
            clamped.height = slot->active_mode.height - clamped.y;
    }
    return slot->ops.flush_rect(slot->ctx, &clamped);
}

int eden_drm_set_refresh_suppression(eden_drm_core_t *core, int suppress,
                                     int *out_prev) {
    if (core == NULL)
        return EDEN_GPU_ERR_INVAL;
    eden_drm_provider_slot_t *slot = active_slot(core);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;
    if (slot->ops.set_refresh_suppression == NULL) {
        if (out_prev != NULL)
            *out_prev = 0;
        return EDEN_GPU_ERR_UNSUP;
    }
    return slot->ops.set_refresh_suppression(slot->ctx, suppress ? 1 : 0, out_prev);
}

int eden_drm_cursor_update(eden_drm_core_t *core,
                           const eden_gpu_cursor_state_t *state) {
    if (core == NULL || state == NULL)
        return EDEN_GPU_ERR_INVAL;
    eden_drm_provider_slot_t *slot = active_slot(core);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;
    if (slot->ops.cursor_update == NULL)
        return EDEN_GPU_ERR_UNSUP;
    return slot->ops.cursor_update(slot->ctx, state);
}

int eden_drm_cursor_move(eden_drm_core_t *core, uint32_t x, uint32_t y) {
    if (core == NULL)
        return EDEN_GPU_ERR_INVAL;
    eden_drm_provider_slot_t *slot = active_slot(core);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;
    if (slot->ops.cursor_move == NULL)
        return EDEN_GPU_ERR_UNSUP;
    return slot->ops.cursor_move(slot->ctx, x, y);
}

int eden_drm_cursor_set_image(eden_drm_core_t *core,
                              const uint32_t *bgra_pixels, uint32_t width,
                              uint32_t height) {
    if (core == NULL || bgra_pixels == NULL || width == 0u || height == 0u ||
        width > EDEN_GPU_CURSOR_DIM || height > EDEN_GPU_CURSOR_DIM) {
        return EDEN_GPU_ERR_INVAL;
    }
    eden_drm_provider_slot_t *slot = active_slot(core);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;
    if (slot->ops.cursor_set_image == NULL)
        return EDEN_GPU_ERR_UNSUP;
    return slot->ops.cursor_set_image(slot->ctx, bgra_pixels, width, height);
}

int eden_drm_get_brightness(eden_drm_core_t *core,
                            eden_gpu_brightness_info_t *out_info) {
    if (core == NULL || out_info == NULL)
        return EDEN_GPU_ERR_INVAL;
    memset(out_info, 0, sizeof(*out_info));
    eden_drm_provider_slot_t *slot = active_slot(core);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;
    if ((slot->info.caps & EDEN_GPU_CAP_BACKLIGHT) == 0ULL ||
        slot->ops.get_brightness == NULL) {
        return EDEN_GPU_ERR_UNSUP;
    }
    return slot->ops.get_brightness(slot->ctx, out_info);
}

int eden_drm_set_brightness(eden_drm_core_t *core, uint32_t normalized_level) {
    if (core == NULL)
        return EDEN_GPU_ERR_INVAL;
    eden_drm_provider_slot_t *slot = active_slot(core);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;
    if ((slot->info.caps & EDEN_GPU_CAP_BACKLIGHT) == 0ULL ||
        slot->ops.set_brightness == NULL) {
        return EDEN_GPU_ERR_UNSUP;
    }
    if (normalized_level > EDEN_GPU_BRIGHTNESS_MAX_NORM)
        normalized_level = EDEN_GPU_BRIGHTNESS_MAX_NORM;
    return slot->ops.set_brightness(slot->ctx, normalized_level);
}

int eden_drm_gem_alloc(eden_drm_core_t *core, uint32_t owner_client,
                       const eden_gpu_gem_alloc_req_t *req,
                       eden_gpu_gem_alloc_resp_t *out_resp) {
    if (core == NULL || req == NULL || out_resp == NULL || req->size == 0ULL ||
        req->size > EDEN_GPU_MAX_BO_SIZE) {
        return EDEN_GPU_ERR_INVAL;
    }
    eden_drm_provider_slot_t *slot = active_slot(core);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;
    if ((slot->info.caps & EDEN_GPU_CAP_GEM_MEMORY) == 0ULL)
        return EDEN_GPU_ERR_UNSUP;

    uint64_t align = req->alignment;
    if (align == 0ULL)
        align = EDEN_DRM_PAGE_SIZE;
    if ((align & (align - 1ULL)) != 0ULL)
        return EDEN_GPU_ERR_INVAL;
    if (align < EDEN_DRM_PAGE_SIZE)
        align = EDEN_DRM_PAGE_SIZE;

    uint64_t aligned = align_up_u64(req->size, align);
    if (aligned == 0ULL || aligned > EDEN_GPU_MAX_BO_SIZE)
        return EDEN_GPU_ERR_INVAL;

    int32_t free_idx = -1;
    for (uint32_t i = 0u; i < EDEN_GPU_MAX_GEM_HANDLES; i++) {
        if (!core->gems[i].in_use) {
            free_idx = (int32_t)i;
            break;
        }
    }
    if (free_idx < 0)
        return EDEN_GPU_ERR_NOSPC;

    uint64_t gpu_va = 0ULL;
    void *driver_priv = NULL;
    if (slot->ops.gem_alloc != NULL) {
        int rc = slot->ops.gem_alloc(slot->ctx, aligned, req->flags, &gpu_va,
                                     &driver_priv);
        if (rc != EDEN_GPU_OK)
            return rc;
    } else {
        gpu_va = align_up_u64(core->next_fallback_va, align);
        core->next_fallback_va = gpu_va + aligned;
    }

    eden_drm_gem_object_t *bo = &core->gems[free_idx];
    memset(bo, 0, sizeof(*bo));
    bo->in_use = 1;
    bo->handle = core->next_gem_handle++;
    if (core->next_gem_handle == 0u)
        core->next_gem_handle = 1u;
    bo->refcount = 1u;
    bo->flags = req->flags;
    bo->owner_client = owner_client;
    bo->provider_id = slot->provider_id;
    bo->size = aligned;
    bo->gpu_va = gpu_va;
    bo->driver_priv = driver_priv;

    out_resp->handle = bo->handle;
    out_resp->reserved = 0u;
    out_resp->aligned_size = aligned;
    out_resp->gpu_va = gpu_va;
    return EDEN_GPU_OK;
}

static eden_drm_gem_object_t *find_gem_handle(eden_drm_core_t *core,
                                              uint32_t owner_client,
                                              uint32_t handle) {
    if (core == NULL || handle == 0u)
        return NULL;
    for (uint32_t i = 0u; i < EDEN_GPU_MAX_GEM_HANDLES; i++) {
        eden_drm_gem_object_t *bo = &core->gems[i];
        if (bo->in_use && bo->handle == handle &&
            (owner_client == 0u || bo->owner_client == owner_client)) {
            return bo;
        }
    }
    return NULL;
}

int eden_drm_gem_free(eden_drm_core_t *core, uint32_t owner_client,
                      uint32_t handle) {
    eden_drm_gem_object_t *bo = find_gem_handle(core, owner_client, handle);
    if (bo == NULL)
        return EDEN_GPU_ERR_NOENT;
    if (bo->refcount > 1u) {
        bo->refcount--;
        return EDEN_GPU_OK;
    }
    release_gem_slot(core, bo);
    return EDEN_GPU_OK;
}

int eden_drm_gem_map(eden_drm_core_t *core, uint32_t owner_client,
                     uint32_t handle, uint64_t *out_gpu_va,
                     uint64_t *out_size) {
    eden_drm_gem_object_t *bo = find_gem_handle(core, owner_client, handle);
    if (bo == NULL)
        return EDEN_GPU_ERR_NOENT;
    if ((bo->flags & EDEN_GPU_GEM_CPU_MAPPABLE) == 0u)
        return EDEN_GPU_ERR_UNSUP;
    bo->map_count++;
    if (out_gpu_va != NULL)
        *out_gpu_va = bo->gpu_va;
    if (out_size != NULL)
        *out_size = bo->size;
    return EDEN_GPU_OK;
}

int eden_drm_gem_unmap(eden_drm_core_t *core, uint32_t owner_client,
                       uint32_t handle) {
    eden_drm_gem_object_t *bo = find_gem_handle(core, owner_client, handle);
    if (bo == NULL)
        return EDEN_GPU_ERR_NOENT;
    if (bo->map_count == 0u)
        return EDEN_GPU_ERR_INVAL;
    bo->map_count--;
    return EDEN_GPU_OK;
}

int eden_drm_gem_export(eden_drm_core_t *core, uint32_t owner_client,
                        uint32_t handle, uint32_t *out_global_name) {
    if (out_global_name == NULL)
        return EDEN_GPU_ERR_INVAL;
    eden_drm_gem_object_t *bo = find_gem_handle(core, owner_client, handle);
    if (bo == NULL)
        return EDEN_GPU_ERR_NOENT;
    if (bo->global_name == 0u) {
        bo->global_name = core->next_global_name++;
        if (core->next_global_name == 0u)
            core->next_global_name = 100u;
    }
    *out_global_name = bo->global_name;
    return EDEN_GPU_OK;
}

int eden_drm_gem_import(eden_drm_core_t *core, uint32_t owner_client,
                        uint32_t global_name, uint32_t *out_handle,
                        uint64_t *out_size) {
    if (core == NULL || global_name == 0u || out_handle == NULL)
        return EDEN_GPU_ERR_INVAL;
    for (uint32_t i = 0u; i < EDEN_GPU_MAX_GEM_HANDLES; i++) {
        eden_drm_gem_object_t *bo = &core->gems[i];
        if (bo->in_use && bo->global_name == global_name) {
            bo->refcount++;
            (void)owner_client;
            *out_handle = bo->handle;
            if (out_size != NULL)
                *out_size = bo->size;
            return EDEN_GPU_OK;
        }
    }
    return EDEN_GPU_ERR_NOENT;
}

int eden_drm_ctx_create(eden_drm_core_t *core, uint32_t owner_client,
                        uint32_t flags, uint32_t *out_ctx_id) {
    if (core == NULL || out_ctx_id == NULL)
        return EDEN_GPU_ERR_INVAL;
    eden_drm_provider_slot_t *slot = active_slot(core);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;
    if ((slot->info.caps & EDEN_GPU_CAP_EXECBUF) == 0ULL)
        return EDEN_GPU_ERR_UNSUP;

    for (uint32_t i = 0u; i < EDEN_GPU_MAX_CONTEXTS; i++) {
        if (!core->contexts[i].in_use) {
            core->contexts[i].in_use = 1;
            core->contexts[i].ctx_id = core->next_ctx_id++;
            if (core->next_ctx_id == 0u)
                core->next_ctx_id = 1u;
            core->contexts[i].owner_client = owner_client;
            core->contexts[i].flags = flags;
            core->contexts[i].provider_id = slot->provider_id;
            *out_ctx_id = core->contexts[i].ctx_id;
            return EDEN_GPU_OK;
        }
    }
    return EDEN_GPU_ERR_NOSPC;
}

int eden_drm_ctx_destroy(eden_drm_core_t *core, uint32_t owner_client,
                         uint32_t ctx_id) {
    if (core == NULL || ctx_id == 0u)
        return EDEN_GPU_ERR_INVAL;
    for (uint32_t i = 0u; i < EDEN_GPU_MAX_CONTEXTS; i++) {
        if (core->contexts[i].in_use && core->contexts[i].ctx_id == ctx_id &&
            (owner_client == 0u || core->contexts[i].owner_client == owner_client)) {
            memset(&core->contexts[i], 0, sizeof(core->contexts[i]));
            return EDEN_GPU_OK;
        }
    }
    return EDEN_GPU_ERR_NOENT;
}

int eden_drm_execbuf(eden_drm_core_t *core, uint32_t owner_client,
                     const eden_gpu_execbuf_req_t *req,
                     eden_gpu_execbuf_resp_t *out_resp) {
    if (core == NULL || req == NULL || out_resp == NULL || req->batch_len == 0u)
        return EDEN_GPU_ERR_INVAL;
    eden_drm_provider_slot_t *slot = active_slot(core);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;
    if ((slot->info.caps & EDEN_GPU_CAP_EXECBUF) == 0ULL ||
        slot->ops.execbuf == NULL) {
        return EDEN_GPU_ERR_UNSUP;
    }

    int ctx_found = 0;
    for (uint32_t i = 0u; i < EDEN_GPU_MAX_CONTEXTS; i++) {
        if (core->contexts[i].in_use &&
            core->contexts[i].ctx_id == req->ctx_id &&
            core->contexts[i].provider_id == slot->provider_id &&
            (owner_client == 0u ||
             core->contexts[i].owner_client == owner_client)) {
            ctx_found = 1;
            break;
        }
    }
    if (!ctx_found)
        return EDEN_GPU_ERR_NOENT;

    eden_drm_gem_object_t *bo =
        find_gem_handle(core, owner_client, req->batch_handle);
    if (bo == NULL || bo->provider_id != slot->provider_id)
        return EDEN_GPU_ERR_NOENT;
    if ((uint64_t)req->batch_offset + (uint64_t)req->batch_len > bo->size)
        return EDEN_GPU_ERR_INVAL;

    uint64_t next_seqno = core->last_submitted_seqno + 1ULL;
    int rc = slot->ops.execbuf(slot->ctx, req, bo->gpu_va + req->batch_offset,
                               next_seqno);
    if (rc != EDEN_GPU_OK)
        return rc;

    core->last_submitted_seqno = next_seqno;
    out_resp->fence_seqno = next_seqno;
    return EDEN_GPU_OK;
}

void eden_drm_signal_fence(eden_drm_core_t *core, uint64_t completed_seqno) {
    if (core == NULL)
        return;
    if (completed_seqno > core->last_completed_seqno)
        core->last_completed_seqno = completed_seqno;
}

int eden_drm_fence_poll(eden_drm_core_t *core, uint64_t seqno,
                        eden_gpu_fence_status_t *out_status) {
    if (core == NULL || out_status == NULL)
        return EDEN_GPU_ERR_INVAL;

    eden_drm_provider_slot_t *slot = active_slot(core);
    if (slot != NULL && slot->ops.poll_fence != NULL) {
        uint64_t hw_seqno = 0ULL;
        if (slot->ops.poll_fence(slot->ctx, &hw_seqno) == EDEN_GPU_OK &&
            hw_seqno > core->last_completed_seqno) {
            core->last_completed_seqno = hw_seqno;
        }
    }

    out_status->requested_seqno = seqno;
    out_status->completed_seqno = core->last_completed_seqno;
    out_status->signaled =
        (seqno == 0ULL || core->last_completed_seqno >= seqno) ? 1u : 0u;
    out_status->error = EDEN_GPU_OK;
    return EDEN_GPU_OK;
}

int eden_drm_report_hang_and_reset(eden_drm_core_t *core) {
    if (core == NULL)
        return EDEN_GPU_ERR_INVAL;
    eden_drm_provider_slot_t *slot = active_slot(core);
    if (slot == NULL)
        return EDEN_GPU_ERR_NOENT;

    slot->active_hangs++;
    if (slot->ops.reset_engine != NULL) {
        int rc = slot->ops.reset_engine(slot->ctx);
        if (rc == EDEN_GPU_OK) {
            slot->reset_count++;
            /* Complete pending fences so waiters unblock cleanly after reset */
            if (core->last_submitted_seqno > core->last_completed_seqno)
                core->last_completed_seqno = core->last_submitted_seqno;
            return EDEN_GPU_OK;
        }
    }

    /* Reset failed or unsupported: demote hung provider and fall back */
    slot->healthy = 0;
    select_best_provider(core);
    if (core->active_index >= 0) {
        core->fallback_count++;
        return EDEN_GPU_ERR_RESET;
    }
    return EDEN_GPU_ERR_IO;
}

int eden_drm_get_reset_stats(const eden_drm_core_t *core,
                             eden_gpu_reset_stats_t *out_stats) {
    if (core == NULL || out_stats == NULL)
        return EDEN_GPU_ERR_INVAL;
    memset(out_stats, 0, sizeof(*out_stats));
    out_stats->fallback_count = core->fallback_count;
    for (uint32_t i = 0u; i < EDEN_GPU_MAX_PROVIDERS; i++) {
        if (core->providers[i].in_use) {
            out_stats->reset_count += core->providers[i].reset_count;
            out_stats->active_hangs += core->providers[i].active_hangs;
        }
    }
    return EDEN_GPU_OK;
}

void eden_drm_cleanup_client(eden_drm_core_t *core, uint32_t owner_client) {
    if (core == NULL || owner_client == 0u)
        return;
    for (uint32_t i = 0u; i < EDEN_GPU_MAX_CONTEXTS; i++) {
        if (core->contexts[i].in_use &&
            core->contexts[i].owner_client == owner_client) {
            memset(&core->contexts[i], 0, sizeof(core->contexts[i]));
        }
    }
    for (uint32_t i = 0u; i < EDEN_GPU_MAX_GEM_HANDLES; i++) {
        if (core->gems[i].in_use &&
            core->gems[i].owner_client == owner_client) {
            release_gem_slot(core, &core->gems[i]);
        }
    }
}
