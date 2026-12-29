/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * intel_icl_core.c - Pure-C Intel Gen11 (Ice Lake, 8086:8A56) display,
 * Forcewake MT, VBT panel timing, UEFI GOP readout, cursor, and ICP/CNP/TGP
 * South Display PWM backlight engine (`GPU-3`).
 */

#include "intel_icl_core.h"

#include <string.h>

#define FORCEWAKE_POLL_ITERS 500u
#define FORCEWAKE_POLL_USEC 10u

/* VBT/BDB constants (Intel Video BIOS Table specification) */
#define VBT_MIN_HEADER_SIZE 48u
#define BDB_MIN_HEADER_SIZE 26u
#define BDB_BLOCK_LVDS_OPTIONS 40u
#define BDB_BLOCK_LVDS_LFP_DATA 42u
#define BDB_BLOCK_LVDS_BACKLIGHT 43u
#define BDB_MAX_PANELS 16u

static const intel_icl_sku_t k_icl_skus[] = {
    {INTEL_DEV_ICL_U_GT1_8A56, 10u, 32u, "Intel UHD Graphics G1 (ICL-U)"},
    {INTEL_DEV_ICL_U_GT2_8A52, 20u, 64u, "Intel Iris Plus G7 (ICL-U)"},
    {INTEL_DEV_ICL_U_GT1_5_8A5A, 15u, 48u, "Intel Iris Plus G4 (ICL-U)"},
    {INTEL_DEV_ICL_U_GT1_8A58, 10u, 32u, "Intel UHD Graphics G1 (ICL-U)"},
    {INTEL_DEV_ICL_Y_GT1_5_8A5C, 15u, 48u, "Intel Iris Plus G4 (ICL-Y)"},
    {INTEL_DEV_ICL_Y_GT2_8A51, 20u, 64u, "Intel Iris Plus G7 (ICL-Y)"},
    {INTEL_DEV_ICL_Y_GT2_8A53, 20u, 64u, "Intel Iris Plus G7 (ICL-Y)"},
    {INTEL_DEV_ICL_Y_GT1_8A5D, 10u, 32u, "Intel UHD Graphics G1 (ICL-Y)"},
    {INTEL_DEV_ICL_U_GT0_5_8A71, 5u, 16u, "Intel UHD Graphics G0.5 (ICL-U)"},
};

static uint16_t read_le16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t mmio_read32(intel_icl_dev_t *dev, uint32_t offset) {
    if (dev == NULL || dev->mmio.read32 == NULL)
        return INTEL_MMIO_INVALID_READ32;
    return dev->mmio.read32(dev->mmio_ctx, offset);
}

static void mmio_write32(intel_icl_dev_t *dev, uint32_t offset, uint32_t value) {
    if (dev == NULL || dev->mmio.write32 == NULL)
        return;
    dev->mmio.write32(dev->mmio_ctx, offset, value);
}

static void mmio_udelay(intel_icl_dev_t *dev, uint32_t usec) {
    if (dev != NULL && dev->mmio.udelay != NULL)
        dev->mmio.udelay(dev->mmio_ctx, usec);
}

static uint32_t align_up_u32(uint32_t val, uint32_t align) {
    if (align == 0u)
        return val;
    return ((val + align - 1u) / align) * align;
}

static int validate_dims(uint32_t width, uint32_t height) {
    if (width < 320u || height < 200u)
        return EDEN_GPU_ERR_INVAL;
    if (width > EDEN_GPU_MAX_WIDTH || height > EDEN_GPU_MAX_HEIGHT)
        return EDEN_GPU_ERR_INVAL;
    return EDEN_GPU_OK;
}

const intel_icl_sku_t *intel_icl_lookup_sku(uint16_t vendor_id, uint16_t device_id) {
    size_t i;
    if (vendor_id != INTEL_PCI_VENDOR_ID)
        return NULL;
    for (i = 0; i < sizeof(k_icl_skus) / sizeof(k_icl_skus[0]); i++) {
        if (k_icl_skus[i].device_id == device_id)
            return &k_icl_skus[i];
    }
    return NULL;
}

intel_pch_type_t intel_icl_detect_pch(uint16_t pch_vendor_id, uint16_t pch_device_id) {
    uint16_t masked;
    if (pch_vendor_id != INTEL_PCI_VENDOR_ID)
        return INTEL_PCH_NONE;
    masked = (uint16_t)(pch_device_id & INTEL_PCH_DEVICE_ID_MASK);
    if (masked == INTEL_PCH_ICP_DEVICE_ID_TYPE)
        return INTEL_PCH_ICP;
    if (masked == INTEL_PCH_CNP_DEVICE_ID_TYPE)
        return INTEL_PCH_CNP;
    if (masked == INTEL_PCH_TGP_DEVICE_ID_TYPE)
        return INTEL_PCH_TGP;
    return INTEL_PCH_NONE;
}

/*
 * Parse Intel VBT ("$VBT") and BDB ("BIOS_DATA_BLOCK ") to extract native LFP
 * panel DTD timing (block 42) and backlight PWM frequency (block 43).
 * Strict bounds checks guarantee zero out-of-bounds reads on corrupt firmware.
 */
int intel_icl_parse_vbt(const uint8_t *vbt, size_t len, intel_vbt_panel_info_t *out_info) {
    uint32_t bdb_offset;
    uint16_t bdb_header_size;
    uint16_t bdb_size;
    size_t bdb_end;
    size_t pos;
    uint8_t panel_type = 0u;
    int found_dtd = 0;

    if (vbt == NULL || out_info == NULL)
        return EDEN_GPU_ERR_INVAL;
    memset(out_info, 0, sizeof(*out_info));

    if (len < VBT_MIN_HEADER_SIZE)
        return EDEN_GPU_ERR_INVAL;
    if (memcmp(vbt, "$VBT", 4) != 0)
        return EDEN_GPU_ERR_NOENT;

    bdb_offset = read_le32(vbt + 24u);
    if (bdb_offset < VBT_MIN_HEADER_SIZE || (size_t)bdb_offset + BDB_MIN_HEADER_SIZE > len)
        return EDEN_GPU_ERR_INVAL;
    if (memcmp(vbt + bdb_offset, "BIOS_DATA_BLOCK ", 16) != 0)
        return EDEN_GPU_ERR_NOENT;

    bdb_header_size = read_le16(vbt + bdb_offset + 18u);
    bdb_size = read_le16(vbt + bdb_offset + 20u);
    if (bdb_header_size < BDB_MIN_HEADER_SIZE || bdb_size <= bdb_header_size)
        return EDEN_GPU_ERR_INVAL;

    bdb_end = (size_t)bdb_offset + (size_t)bdb_size;
    if (bdb_end > len)
        bdb_end = len;

    /* Pass 1: find panel_type from block 40 (LVDS Options) if present */
    pos = (size_t)bdb_offset + (size_t)bdb_header_size;
    while (pos + 3u <= bdb_end) {
        uint8_t block_id = vbt[pos];
        uint16_t block_size = read_le16(vbt + pos + 1u);
        size_t data_off = pos + 3u;
        if (data_off + (size_t)block_size > bdb_end)
            break;
        if (block_id == BDB_BLOCK_LVDS_OPTIONS && block_size >= 1u) {
            panel_type = (uint8_t)(vbt[data_off] & 0x0Fu);
        }
        pos = data_off + (size_t)block_size;
    }

    /* Pass 2: parse LFP DTD timing (block 42) and PWM frequency (block 43) */
    pos = (size_t)bdb_offset + (size_t)bdb_header_size;
    while (pos + 3u <= bdb_end) {
        uint8_t block_id = vbt[pos];
        uint16_t block_size = read_le16(vbt + pos + 1u);
        size_t data_off = pos + 3u;
        if (data_off + (size_t)block_size > bdb_end)
            break;

        if (block_id == BDB_BLOCK_LVDS_LFP_DATA && block_size >= 18u) {
            /*
             * Compact Eden/VBT DTD layout: either a single 18-byte EDID DTD
             * directly at data_off, or 16 panel entries spaced evenly when
             * block_size >= 16 * 18.
             */
            size_t entry_stride = (block_size >= BDB_MAX_PANELS * 18u)
                                      ? ((size_t)block_size / BDB_MAX_PANELS)
                                      : (size_t)block_size;
            size_t dtd_off = data_off + ((size_t)panel_type * entry_stride);
            if (dtd_off + 18u > data_off + (size_t)block_size)
                dtd_off = data_off;

            {
                const uint8_t *dtd = vbt + dtd_off;
                uint32_t pclk_10khz = (uint32_t)read_le16(dtd);
                uint32_t hactive = (uint32_t)dtd[2] | (((uint32_t)(dtd[4] & 0xF0u)) << 4);
                uint32_t hblank = (uint32_t)dtd[3] | (((uint32_t)(dtd[4] & 0x0Fu)) << 8);
                uint32_t vactive = (uint32_t)dtd[5] | (((uint32_t)(dtd[7] & 0xF0u)) << 4);
                uint32_t vblank = (uint32_t)dtd[6] | (((uint32_t)(dtd[7] & 0x0Fu)) << 8);
                uint32_t htotal = hactive + hblank;
                uint32_t vtotal = vactive + vblank;

                if (validate_dims(hactive, vactive) == EDEN_GPU_OK && htotal > hactive &&
                    vtotal > vactive && pclk_10khz > 0u) {
                    uint64_t pclk_hz = (uint64_t)pclk_10khz * 10000ULL;
                    uint64_t total_px = (uint64_t)htotal * (uint64_t)vtotal;
                    uint32_t refresh_mhz = (uint32_t)((pclk_hz * 1000ULL) / total_px);
                    out_info->valid = 1;
                    out_info->width = hactive;
                    out_info->height = vactive;
                    out_info->htotal = htotal;
                    out_info->vtotal = vtotal;
                    out_info->pixel_clock_khz = pclk_10khz * 10u;
                    out_info->refresh_mhz = (refresh_mhz > 0u) ? refresh_mhz : 60000u;
                    out_info->panel_type = panel_type;
                    found_dtd = 1;
                }
            }
        } else if (block_id == BDB_BLOCK_LVDS_BACKLIGHT && block_size >= 6u) {
            /* Entry header (1 byte entry_size) + panel_type entries; PWM freq at +4 */
            uint8_t entry_sz = vbt[data_off];
            if (entry_sz >= 6u) {
                size_t ent_off = data_off + 1u + ((size_t)panel_type * (size_t)entry_sz);
                if (ent_off + 6u <= data_off + (size_t)block_size) {
                    out_info->pwm_freq_hz = (uint32_t)read_le16(vbt + ent_off + 4u);
                }
            }
        }

        pos = data_off + (size_t)block_size;
    }

    return found_dtd ? EDEN_GPU_OK : EDEN_GPU_ERR_NOENT;
}

int intel_icl_init(intel_icl_dev_t *dev, uint16_t vendor_id, uint16_t device_id,
                   uint16_t pch_device_id, const intel_mmio_ops_t *ops, void *mmio_ctx) {
    const intel_icl_sku_t *sku;

    if (dev == NULL || ops == NULL || ops->read32 == NULL || ops->write32 == NULL)
        return EDEN_GPU_ERR_INVAL;

    sku = intel_icl_lookup_sku(vendor_id, device_id);
    if (sku == NULL)
        return EDEN_GPU_ERR_NOENT;

    memset(dev, 0, sizeof(*dev));
    dev->initialized = 1;
    dev->mmio_healthy = 1;
    dev->pci_vendor_id = vendor_id;
    dev->pci_device_id = device_id;
    dev->sku = sku;
    dev->pch = intel_icl_detect_pch(INTEL_PCI_VENDOR_ID, pch_device_id);
    dev->mmio = *ops;
    dev->mmio_ctx = mmio_ctx;
    return EDEN_GPU_OK;
}

int intel_icl_forcewake_get(intel_icl_dev_t *dev) {
    uint32_t iter;
    uint32_t ack;

    if (dev == NULL || !dev->initialized)
        return EDEN_GPU_ERR_INVAL;
    if (!dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;

    if (dev->fw_render_ref > 0u) {
        dev->fw_render_ref++;
        return EDEN_GPU_OK;
    }

    ack = mmio_read32(dev, GEN11_FORCEWAKE_RENDER_ACK);
    if (ack == INTEL_MMIO_INVALID_READ32) {
        dev->mmio_healthy = 0;
        return EDEN_GPU_ERR_IO;
    }

    mmio_write32(dev, GEN11_FORCEWAKE_RENDER_MT, GEN11_FORCEWAKE_SET_VAL);

    for (iter = 0; iter < FORCEWAKE_POLL_ITERS; iter++) {
        ack = mmio_read32(dev, GEN11_FORCEWAKE_RENDER_ACK);
        if (ack == INTEL_MMIO_INVALID_READ32) {
            dev->mmio_healthy = 0;
            return EDEN_GPU_ERR_IO;
        }
        if ((ack & GEN11_FORCEWAKE_KERNEL_BIT) != 0u) {
            dev->fw_render_ref = 1u;
            return EDEN_GPU_OK;
        }
        mmio_udelay(dev, FORCEWAKE_POLL_USEC);
    }

    dev->fw_timeout_count++;
    return EDEN_GPU_ERR_TIMEDOUT;
}

int intel_icl_forcewake_put(intel_icl_dev_t *dev) {
    if (dev == NULL || !dev->initialized)
        return EDEN_GPU_ERR_INVAL;
    if (dev->fw_render_ref == 0u)
        return EDEN_GPU_OK;

    dev->fw_render_ref--;
    if (dev->fw_render_ref == 0u && dev->mmio_healthy) {
        mmio_write32(dev, GEN11_FORCEWAKE_RENDER_MT, GEN11_FORCEWAKE_CLR_VAL);
    }
    return EDEN_GPU_OK;
}

static void append_unique_mode(intel_icl_dev_t *dev, uint32_t w, uint32_t h, uint32_t refresh_mhz,
                               uint32_t flags) {
    uint32_t i;
    eden_gpu_mode_t *m;

    if (validate_dims(w, h) != EDEN_GPU_OK)
        return;
    for (i = 0; i < dev->mode_count; i++) {
        if (dev->modes[i].width == w && dev->modes[i].height == h) {
            dev->modes[i].flags |= flags;
            return;
        }
    }
    if (dev->mode_count >= EDEN_GPU_MAX_MODES)
        return;

    m = &dev->modes[dev->mode_count++];
    memset(m, 0, sizeof(*m));
    m->width = w;
    m->height = h;
    m->refresh_mhz = (refresh_mhz > 0u) ? refresh_mhz : 60000u;
    m->bpp = 32u;
    m->stride = align_up_u32(w * 4u, ICL_PLANE_STRIDE_UNIT_BYTES);
    m->pixel_format = EDEN_GPU_FMT_BGRA8888;
    m->flags = flags;
}

/*
 * Read active UEFI GOP pipe and primary plane configuration without touching
 * or blanking the live scanout surface. Returns EDEN_GPU_ERR_IO if BAR0 reads
 * 0xFFFFFFFF so EdenDRMKPI/SkyLightServer can immediately fall back to GOP.
 */
int intel_icl_readout_gop_state(intel_icl_dev_t *dev) {
    uint32_t p;

    if (dev == NULL || !dev->initialized)
        return EDEN_GPU_ERR_INVAL;
    if (!dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;

    for (p = 0; p < ICL_NUM_PIPES; p++) {
        uint32_t conf = mmio_read32(dev, ICL_PIPE_CONF(p));
        if (conf == INTEL_MMIO_INVALID_READ32) {
            dev->mmio_healthy = 0;
            return EDEN_GPU_ERR_IO;
        }
        if ((conf & ICL_PIPE_CONF_ENABLE) == 0u)
            continue;

        uint32_t plane_ctl = mmio_read32(dev, ICL_PLANE_CTL(p));
        uint32_t pipesrc = mmio_read32(dev, ICL_PIPESRC(p));
        uint32_t htotal_reg = mmio_read32(dev, ICL_HTOTAL(p));
        uint32_t vtotal_reg = mmio_read32(dev, ICL_VTOTAL(p));
        uint32_t stride_reg = mmio_read32(dev, ICL_PLANE_STRIDE(p));
        uint32_t surf_reg = mmio_read32(dev, ICL_PLANE_SURF(p));

        if (plane_ctl == INTEL_MMIO_INVALID_READ32 || pipesrc == INTEL_MMIO_INVALID_READ32) {
            dev->mmio_healthy = 0;
            return EDEN_GPU_ERR_IO;
        }

        uint32_t width = ((pipesrc >> 16) & 0xFFFFu) + 1u;
        uint32_t height = (pipesrc & 0xFFFFu) + 1u;
        if (validate_dims(width, height) != EDEN_GPU_OK)
            continue;

        uint32_t stride_bytes = (stride_reg & 0x3FFu) * ICL_PLANE_STRIDE_UNIT_BYTES;
        if (stride_bytes < width * 4u)
            stride_bytes = align_up_u32(width * 4u, ICL_PLANE_STRIDE_UNIT_BYTES);

        dev->pipe.pipe_index = p;
        dev->pipe.active = 1;
        dev->pipe.width = width;
        dev->pipe.height = height;
        dev->pipe.stride = stride_bytes;
        dev->pipe.bpp = 32u;
        dev->pipe.surf_ggtt_addr = surf_reg & ICL_PLANE_SURF_ADDR_MASK;
        dev->pipe.plane_ctl = plane_ctl;
        dev->pipe.htotal = ((htotal_reg >> 16) & 0xFFFFu) + 1u;
        dev->pipe.vtotal = ((vtotal_reg >> 16) & 0xFFFFu) + 1u;

        memset(&dev->active_mode, 0, sizeof(dev->active_mode));
        dev->active_mode.width = width;
        dev->active_mode.height = height;
        dev->active_mode.refresh_mhz = 60000u;
        dev->active_mode.stride = stride_bytes;
        dev->active_mode.bpp = 32u;
        dev->active_mode.pixel_format = EDEN_GPU_FMT_BGRA8888;
        dev->active_mode.flags = EDEN_GPU_MODE_FLAG_PREFERRED;

        intel_icl_populate_modes(dev, dev->vbt.valid ? &dev->vbt : NULL);
        return EDEN_GPU_OK;
    }

    return EDEN_GPU_ERR_NOENT;
}

void intel_icl_populate_modes(intel_icl_dev_t *dev, const intel_vbt_panel_info_t *vbt) {
    static const struct {
        uint32_t w;
        uint32_t h;
    } k_standard_modes[] = {
        {1920u, 1080u},
        {1600u, 900u},
        {1440u, 900u},
        {1366u, 768u},
        {1280u, 800u},
        {1280u, 720u},
        {1024u, 768u},
    };
    uint32_t max_w = 0u;
    uint32_t max_h = 0u;
    size_t i;

    if (dev == NULL)
        return;

    dev->mode_count = 0u;
    if (vbt != NULL && vbt->valid) {
        dev->vbt = *vbt;
        append_unique_mode(dev, vbt->width, vbt->height, vbt->refresh_mhz,
                           EDEN_GPU_MODE_FLAG_PREFERRED);
        max_w = vbt->width;
        max_h = vbt->height;
    }
    if (dev->pipe.active) {
        uint32_t flags = (dev->mode_count == 0u) ? EDEN_GPU_MODE_FLAG_PREFERRED : 0u;
        append_unique_mode(dev, dev->pipe.width, dev->pipe.height, 60000u, flags);
        if (dev->pipe.width > max_w)
            max_w = dev->pipe.width;
        if (dev->pipe.height > max_h)
            max_h = dev->pipe.height;
    }

    for (i = 0; i < sizeof(k_standard_modes) / sizeof(k_standard_modes[0]); i++) {
        if (max_w > 0u && max_h > 0u &&
            (k_standard_modes[i].w > max_w || k_standard_modes[i].h > max_h)) {
            continue;
        }
        append_unique_mode(dev, k_standard_modes[i].w, k_standard_modes[i].h, 60000u, 0u);
    }
}

int intel_icl_get_modes(const intel_icl_dev_t *dev, eden_gpu_mode_t *modes, uint32_t max_modes,
                        uint32_t *out_count) {
    uint32_t count;

    if (dev == NULL || !dev->initialized || out_count == NULL)
        return EDEN_GPU_ERR_INVAL;
    count = dev->mode_count;
    if (modes != NULL && count > max_modes)
        count = max_modes;
    if (modes != NULL && count > 0u)
        memcpy(modes, dev->modes, count * sizeof(eden_gpu_mode_t));
    *out_count = count;
    return EDEN_GPU_OK;
}

int intel_icl_set_mode(intel_icl_dev_t *dev, uint32_t width, uint32_t height,
                       uint32_t surf_ggtt_addr, eden_gpu_mode_t *out_active) {
    uint32_t p;
    uint32_t stride_bytes;
    uint32_t stride_chunks;
    uint32_t plane_ctl;
    uint32_t surf;
    int rc;

    if (dev == NULL || !dev->initialized)
        return EDEN_GPU_ERR_INVAL;
    if (!dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;
    if (validate_dims(width, height) != EDEN_GPU_OK)
        return EDEN_GPU_ERR_INVAL;
    if ((surf_ggtt_addr & ~ICL_PLANE_SURF_ADDR_MASK) != 0u)
        return EDEN_GPU_ERR_INVAL;

    rc = intel_icl_forcewake_get(dev);
    if (rc != EDEN_GPU_OK)
        return rc;

    p = dev->pipe.active ? dev->pipe.pipe_index : 0u;
    stride_bytes = align_up_u32(width * 4u, ICL_PLANE_STRIDE_UNIT_BYTES);
    stride_chunks = stride_bytes / ICL_PLANE_STRIDE_UNIT_BYTES;
    surf = (surf_ggtt_addr != 0u) ? surf_ggtt_addr : dev->pipe.surf_ggtt_addr;

    /* Program pipe source geometry and universal primary plane (linear XRGB8888) */
    mmio_write32(dev, ICL_PIPESRC(p), ((width - 1u) << 16) | (height - 1u));
    mmio_write32(dev, ICL_PLANE_POS(p), 0u);
    mmio_write32(dev, ICL_PLANE_OFFSET(p), 0u);
    mmio_write32(dev, ICL_PLANE_SIZE(p), ((height - 1u) << 16) | (width - 1u));
    mmio_write32(dev, ICL_PLANE_STRIDE(p), stride_chunks);

    plane_ctl = ICL_PLANE_CTL_ENABLE | ICL_PLANE_CTL_FORMAT_XRGB_8888 | ICL_PLANE_CTL_TILED_LINEAR;
    mmio_write32(dev, ICL_PLANE_CTL(p), plane_ctl);

    /* Ensure pipe is enabled before arming PLANE_SURF */
    {
        uint32_t conf = mmio_read32(dev, ICL_PIPE_CONF(p));
        if (conf == INTEL_MMIO_INVALID_READ32) {
            dev->mmio_healthy = 0;
            (void)intel_icl_forcewake_put(dev);
            return EDEN_GPU_ERR_IO;
        }
        if ((conf & ICL_PIPE_CONF_ENABLE) == 0u) {
            mmio_write32(dev, ICL_PIPE_CONF(p), conf | ICL_PIPE_CONF_ENABLE);
        }
    }

    /* Writing PLANE_SURF arms the double-buffered atomic update */
    mmio_write32(dev, ICL_PLANE_SURF(p), surf & ICL_PLANE_SURF_ADDR_MASK);
    (void)mmio_read32(dev, ICL_PLANE_SURF(p));

    (void)intel_icl_forcewake_put(dev);

    dev->pipe.pipe_index = p;
    dev->pipe.active = 1;
    dev->pipe.width = width;
    dev->pipe.height = height;
    dev->pipe.stride = stride_bytes;
    dev->pipe.bpp = 32u;
    dev->pipe.surf_ggtt_addr = surf & ICL_PLANE_SURF_ADDR_MASK;
    dev->pipe.plane_ctl = plane_ctl;

    memset(&dev->active_mode, 0, sizeof(dev->active_mode));
    dev->active_mode.width = width;
    dev->active_mode.height = height;
    dev->active_mode.refresh_mhz = dev->vbt.valid ? dev->vbt.refresh_mhz : 60000u;
    dev->active_mode.stride = stride_bytes;
    dev->active_mode.bpp = 32u;
    dev->active_mode.pixel_format = EDEN_GPU_FMT_BGRA8888;
    dev->flip_count++;

    if (out_active != NULL)
        *out_active = dev->active_mode;
    return EDEN_GPU_OK;
}

int intel_icl_flip_surface(intel_icl_dev_t *dev, uint32_t surf_ggtt_addr) {
    uint32_t p;

    if (dev == NULL || !dev->initialized)
        return EDEN_GPU_ERR_INVAL;
    if (!dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;
    if ((surf_ggtt_addr & ~ICL_PLANE_SURF_ADDR_MASK) != 0u)
        return EDEN_GPU_ERR_INVAL;
    if (dev->refresh_suppressed)
        return EDEN_GPU_OK;

    p = dev->pipe.active ? dev->pipe.pipe_index : 0u;
    mmio_write32(dev, ICL_PLANE_SURF(p), surf_ggtt_addr & ICL_PLANE_SURF_ADDR_MASK);
    (void)mmio_read32(dev, ICL_PLANE_SURF(p));
    dev->pipe.surf_ggtt_addr = surf_ggtt_addr & ICL_PLANE_SURF_ADDR_MASK;
    dev->flip_count++;
    return EDEN_GPU_OK;
}

static uint32_t encode_cursor_pos(uint32_t x, uint32_t y) {
    uint32_t cx = (x > 0x7FFFu) ? 0x7FFFu : x;
    uint32_t cy = (y > 0x7FFFu) ? 0x7FFFu : y;
    return (cy << 16) | cx;
}

int intel_icl_cursor_update(intel_icl_dev_t *dev, const eden_gpu_cursor_state_t *state,
                            uint32_t cursor_ggtt_addr) {
    uint32_t p;

    if (dev == NULL || !dev->initialized || state == NULL)
        return EDEN_GPU_ERR_INVAL;
    if (!dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;
    if ((cursor_ggtt_addr & ~ICL_PLANE_SURF_ADDR_MASK) != 0u)
        return EDEN_GPU_ERR_INVAL;

    p = dev->pipe.active ? dev->pipe.pipe_index : 0u;
    dev->cursor = *state;
    if (cursor_ggtt_addr != 0u)
        dev->cursor_ggtt_addr = cursor_ggtt_addr;

    if (!state->visible) {
        mmio_write32(dev, ICL_CUR_CTL(p), ICL_CUR_MODE_DISABLE);
        mmio_write32(dev, ICL_CUR_BASE(p), dev->cursor_ggtt_addr);
        return EDEN_GPU_OK;
    }

    mmio_write32(dev, ICL_CUR_POS(p), encode_cursor_pos(state->x, state->y));
    mmio_write32(dev, ICL_CUR_CTL(p), ICL_CUR_MODE_64_ARGB_AX);
    /* Writing CUR_BASE commits the cursor plane update */
    mmio_write32(dev, ICL_CUR_BASE(p), dev->cursor_ggtt_addr);
    return EDEN_GPU_OK;
}

int intel_icl_cursor_move(intel_icl_dev_t *dev, uint32_t x, uint32_t y) {
    uint32_t p;

    if (dev == NULL || !dev->initialized)
        return EDEN_GPU_ERR_INVAL;
    if (!dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;

    p = dev->pipe.active ? dev->pipe.pipe_index : 0u;
    dev->cursor.x = x;
    dev->cursor.y = y;
    mmio_write32(dev, ICL_CUR_POS(p), encode_cursor_pos(x, y));
    if (dev->cursor.visible) {
        mmio_write32(dev, ICL_CUR_BASE(p), dev->cursor_ggtt_addr);
    }
    return EDEN_GPU_OK;
}

/*
 * South Display PWM Backlight (ICP / CNP / TGP).
 * Preserves firmware PWM frequency & polarity; computes normalized brightness
 * on 0..EDEN_GPU_BRIGHTNESS_MAX_NORM (0..10000).
 */
int intel_icl_backlight_init(intel_icl_dev_t *dev) {
    uint32_t ctl1;
    uint32_t freq;
    uint32_t duty;
    uint32_t eff_duty;

    if (dev == NULL || !dev->initialized)
        return EDEN_GPU_ERR_INVAL;
    if (!dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;

    if (dev->pch == INTEL_PCH_NONE) {
        dev->backlight.supported = 0;
        return EDEN_GPU_ERR_UNSUP;
    }

    ctl1 = mmio_read32(dev, ICP_SBLC_PWM_CTL1);
    freq = mmio_read32(dev, ICP_SBLC_PWM_FREQ);
    duty = mmio_read32(dev, ICP_SBLC_PWM_DUTY);

    if (ctl1 == INTEL_MMIO_INVALID_READ32 || freq == INTEL_MMIO_INVALID_READ32 ||
        duty == INTEL_MMIO_INVALID_READ32) {
        dev->mmio_healthy = 0;
        return EDEN_GPU_ERR_IO;
    }

    if (freq == 0u) {
        freq = ICP_SBLC_DEFAULT_FREQ;
        mmio_write32(dev, ICP_SBLC_PWM_FREQ, freq);
    }
    if (duty > freq)
        duty = freq;

    dev->backlight.supported = 1;
    dev->backlight.enabled = ((ctl1 & ICP_SBLC_PWM_ENABLE) != 0u) ? 1 : 0;
    dev->backlight.active_low = ((ctl1 & ICP_SBLC_PWM_POLARITY_ACTIVE_LOW) != 0u) ? 1 : 0;
    dev->backlight.pwm_freq = freq;
    dev->backlight.pwm_duty = duty;

    eff_duty = dev->backlight.active_low ? (freq - duty) : duty;
    dev->backlight.normalized =
        (uint32_t)(((uint64_t)eff_duty * EDEN_GPU_BRIGHTNESS_MAX_NORM + (freq / 2u)) / freq);
    return EDEN_GPU_OK;
}

int intel_icl_get_brightness(intel_icl_dev_t *dev, eden_gpu_brightness_info_t *out_info) {
    uint32_t duty;
    uint32_t eff_duty;

    if (dev == NULL || !dev->initialized || out_info == NULL)
        return EDEN_GPU_ERR_INVAL;
    if (!dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;
    if (!dev->backlight.supported || dev->backlight.pwm_freq == 0u)
        return EDEN_GPU_ERR_UNSUP;

    duty = mmio_read32(dev, ICP_SBLC_PWM_DUTY);
    if (duty == INTEL_MMIO_INVALID_READ32) {
        dev->mmio_healthy = 0;
        return EDEN_GPU_ERR_IO;
    }
    if (duty > dev->backlight.pwm_freq)
        duty = dev->backlight.pwm_freq;

    dev->backlight.pwm_duty = duty;
    eff_duty = dev->backlight.active_low ? (dev->backlight.pwm_freq - duty) : duty;
    dev->backlight.normalized = (uint32_t)(((uint64_t)eff_duty * EDEN_GPU_BRIGHTNESS_MAX_NORM +
                                            (dev->backlight.pwm_freq / 2u)) /
                                           dev->backlight.pwm_freq);

    out_info->current_level = eff_duty;
    out_info->max_level = dev->backlight.pwm_freq;
    out_info->normalized = dev->backlight.normalized;
    out_info->supported = 1u;
    return EDEN_GPU_OK;
}

int intel_icl_set_brightness(intel_icl_dev_t *dev, uint32_t normalized_level) {
    uint32_t clamped;
    uint32_t eff_duty;
    uint32_t hw_duty;
    uint32_t ctl1;

    if (dev == NULL || !dev->initialized)
        return EDEN_GPU_ERR_INVAL;
    if (!dev->mmio_healthy)
        return EDEN_GPU_ERR_IO;
    if (!dev->backlight.supported || dev->backlight.pwm_freq == 0u)
        return EDEN_GPU_ERR_UNSUP;

    clamped = (normalized_level > EDEN_GPU_BRIGHTNESS_MAX_NORM) ? EDEN_GPU_BRIGHTNESS_MAX_NORM
                                                                : normalized_level;
    eff_duty = (uint32_t)(((uint64_t)clamped * dev->backlight.pwm_freq +
                           (EDEN_GPU_BRIGHTNESS_MAX_NORM / 2u)) /
                          EDEN_GPU_BRIGHTNESS_MAX_NORM);
    if (eff_duty > dev->backlight.pwm_freq)
        eff_duty = dev->backlight.pwm_freq;

    hw_duty = dev->backlight.active_low ? (dev->backlight.pwm_freq - eff_duty) : eff_duty;

    ctl1 = mmio_read32(dev, ICP_SBLC_PWM_CTL1);
    if (ctl1 == INTEL_MMIO_INVALID_READ32) {
        dev->mmio_healthy = 0;
        return EDEN_GPU_ERR_IO;
    }

    mmio_write32(dev, ICP_SBLC_PWM_DUTY, hw_duty);
    if (clamped > 0u && (ctl1 & ICP_SBLC_PWM_ENABLE) == 0u) {
        mmio_write32(dev, ICP_SBLC_PWM_CTL1, ctl1 | ICP_SBLC_PWM_ENABLE);
        dev->backlight.enabled = 1;
    }

    dev->backlight.pwm_duty = hw_duty;
    dev->backlight.normalized = clamped;
    return EDEN_GPU_OK;
}
