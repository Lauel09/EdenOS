/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * intel_icl_core.h - Pure-C Intel Gen11 (Ice Lake, 8086:8A56) display,
 * Forcewake MT, VBT panel timing, UEFI GOP readout, cursor, and ICP/CNP/TGP
 * South Display PWM backlight engine (`GPU-3`).
 */

#ifndef EDEN_INTEL_ICL_CORE_H
#define EDEN_INTEL_ICL_CORE_H

#include <stddef.h>
#include <stdint.h>

#include "eden/EdenGPUInterface.h"
#include "intel_icl_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct intel_mmio_ops {
    uint32_t (*read32)(void *ctx, uint32_t offset);
    void (*write32)(void *ctx, uint32_t offset, uint32_t value);
    uint64_t (*read64)(void *ctx, uint32_t offset);
    void (*write64)(void *ctx, uint32_t offset, uint64_t value);
    void (*udelay)(void *ctx, uint32_t usec);
} intel_mmio_ops_t;

typedef struct intel_icl_sku {
    uint16_t device_id;
    uint8_t gt_tier_x10; /* 5 = GT0.5, 10 = GT1, 15 = GT1.5, 20 = GT2 */
    uint8_t eu_count;
    const char *name;
} intel_icl_sku_t;

typedef enum intel_pch_type {
    INTEL_PCH_NONE = 0,
    INTEL_PCH_ICP = 1, /* Ice Lake PCH */
    INTEL_PCH_CNP = 2, /* Cannon Point PCH */
    INTEL_PCH_TGP = 3, /* Tiger Point PCH */
} intel_pch_type_t;

typedef struct intel_vbt_panel_info {
    int valid;
    uint32_t width;
    uint32_t height;
    uint32_t refresh_mhz;
    uint32_t pixel_clock_khz;
    uint32_t htotal;
    uint32_t vtotal;
    uint32_t pwm_freq_hz;
    uint8_t panel_type;
} intel_vbt_panel_info_t;

typedef struct intel_pipe_state {
    uint32_t pipe_index;
    int active;
    uint32_t width;
    uint32_t height;
    uint32_t stride;
    uint32_t bpp;
    uint32_t surf_ggtt_addr;
    uint32_t plane_ctl;
    uint32_t htotal;
    uint32_t vtotal;
} intel_pipe_state_t;

typedef struct intel_backlight_state {
    int supported;
    int enabled;
    int active_low;
    uint32_t pwm_freq;
    uint32_t pwm_duty;
    uint32_t normalized; /* 0..EDEN_GPU_BRIGHTNESS_MAX_NORM */
} intel_backlight_state_t;

typedef struct intel_icl_dev {
    int initialized;
    int mmio_healthy;
    uint16_t pci_vendor_id;
    uint16_t pci_device_id;
    const intel_icl_sku_t *sku;
    intel_pch_type_t pch;

    intel_mmio_ops_t mmio;
    void *mmio_ctx;

    uint32_t fw_render_ref;
    uint32_t fw_timeout_count;
    uint32_t flip_count;
    int refresh_suppressed;

    intel_vbt_panel_info_t vbt;
    intel_pipe_state_t pipe;
    eden_gpu_cursor_state_t cursor;
    uint32_t cursor_ggtt_addr;
    intel_backlight_state_t backlight;

    eden_gpu_mode_t modes[EDEN_GPU_MAX_MODES];
    uint32_t mode_count;
    eden_gpu_mode_t active_mode;
} intel_icl_dev_t;

/* SKU & PCH identification */
const intel_icl_sku_t *intel_icl_lookup_sku(uint16_t vendor_id, uint16_t device_id);
intel_pch_type_t intel_icl_detect_pch(uint16_t pch_vendor_id, uint16_t pch_device_id);

/* Intel VBT / BDB parser (bounds-checked, host & kernel safe) */
int intel_icl_parse_vbt(const uint8_t *vbt, size_t len, intel_vbt_panel_info_t *out_info);

/* Lifecycle & Forcewake MT */
int intel_icl_init(intel_icl_dev_t *dev, uint16_t vendor_id, uint16_t device_id,
                   uint16_t pch_device_id, const intel_mmio_ops_t *ops, void *mmio_ctx);
int intel_icl_forcewake_get(intel_icl_dev_t *dev);
int intel_icl_forcewake_put(intel_icl_dev_t *dev);

/* GOP readout, mode list, mode setting, atomic flip, cursor */
int intel_icl_readout_gop_state(intel_icl_dev_t *dev);
void intel_icl_populate_modes(intel_icl_dev_t *dev, const intel_vbt_panel_info_t *vbt);
int intel_icl_get_modes(const intel_icl_dev_t *dev, eden_gpu_mode_t *modes, uint32_t max_modes,
                        uint32_t *out_count);
int intel_icl_set_mode(intel_icl_dev_t *dev, uint32_t width, uint32_t height,
                       uint32_t surf_ggtt_addr, eden_gpu_mode_t *out_active);
int intel_icl_flip_surface(intel_icl_dev_t *dev, uint32_t surf_ggtt_addr);
int intel_icl_cursor_update(intel_icl_dev_t *dev, const eden_gpu_cursor_state_t *state,
                            uint32_t cursor_ggtt_addr);
int intel_icl_cursor_move(intel_icl_dev_t *dev, uint32_t x, uint32_t y);

/* South Display (ICP/CNP/TGP) PWM backlight */
int intel_icl_backlight_init(intel_icl_dev_t *dev);
int intel_icl_get_brightness(intel_icl_dev_t *dev, eden_gpu_brightness_info_t *out_info);
int intel_icl_set_brightness(intel_icl_dev_t *dev, uint32_t normalized_level);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_INTEL_ICL_CORE_H */
