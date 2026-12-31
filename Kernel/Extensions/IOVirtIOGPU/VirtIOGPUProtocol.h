/*
 * VirtIOGPUProtocol.h - VirtIO 1.1/1.2 Section 5.7 GPU Device Protocol &
 * IOVirtIOGPU user-client ABI.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#include <stdint.h>

/* User-client ABI version (bumped in P8-GPU-1 while keeping selectors 0..9 compatible) */
#define kVirtIOGPUProtocolVersion      2u

/* Feature bits (VirtIO 1.1/1.2 §5.7.3) */
#define VIRTIO_GPU_F_VIRGL             (1u << 0)
#define VIRTIO_GPU_F_EDID              (1u << 1)
#define VIRTIO_GPU_F_RESOURCE_UUID     (1u << 2)
#define VIRTIO_GPU_F_RESOURCE_BLOB     (1u << 3)
#define VIRTIO_GPU_F_CONTEXT_INIT      (1u << 4)

/* Device config offsets (VirtIO 1.1 §5.7.4) */
#define VIRTIO_GPU_CFG_EVENTS_READ     0x00
#define VIRTIO_GPU_CFG_EVENTS_CLEAR    0x04
#define VIRTIO_GPU_CFG_NUM_SCANOUTS    0x08
#define VIRTIO_GPU_CFG_NUM_CAPSETS     0x0C

#define VIRTIO_GPU_EVENT_DISPLAY       (1u << 0)
#define VIRTIO_GPU_MAX_SCANOUTS        16

/* Control header flags (VirtIO 1.1/1.2 §5.7.6.7) */
#define VIRTIO_GPU_FLAG_FENCE          (1u << 0)
#define VIRTIO_GPU_FLAG_INFO_RING_IDX  (1u << 1)

/* Shared memory region IDs (VirtIO 1.2 §5.7.6.10) */
#define VIRTIO_GPU_SHM_ID_HOST_VISIBLE 1

/* Blob resource memory types & flags (VirtIO 1.2 §5.7.6.7) */
#define VIRTIO_GPU_BLOB_MEM_GUEST              0x0001u
#define VIRTIO_GPU_BLOB_MEM_HOST3D             0x0002u
#define VIRTIO_GPU_BLOB_MEM_HOST3D_GUEST       0x0003u

#define VIRTIO_GPU_BLOB_FLAG_USE_MAPPABLE      0x0001u
#define VIRTIO_GPU_BLOB_FLAG_USE_SHAREABLE     0x0002u
#define VIRTIO_GPU_BLOB_FLAG_USE_CROSS_DEVICE  0x0004u

/* Map info cache attributes (VIRTIO_GPU_RESP_OK_MAP_INFO) */
#define VIRTIO_GPU_MAP_CACHE_MASK      0x0fu
#define VIRTIO_GPU_MAP_CACHE_NONE      0x00u
#define VIRTIO_GPU_MAP_CACHE_CACHED    0x01u
#define VIRTIO_GPU_MAP_CACHE_UNCACHED  0x02u
#define VIRTIO_GPU_MAP_CACHE_WC        0x03u

/* Maximum 3D command stream size supported by scatter-gather SUBMIT_3D (4 MiB) */
#define VIRTIO_GPU_MAX_SUBMIT_3D_SIZE  (4u * 1024u * 1024u)

/* Control / Cursor commands & responses (VirtIO 1.1/1.2 §5.7.6.7) */
enum virtio_gpu_ctrl_type {
    /* 2D & blob commands */
    VIRTIO_GPU_CMD_GET_DISPLAY_INFO        = 0x0100,
    VIRTIO_GPU_CMD_RESOURCE_CREATE_2D      = 0x0101,
    VIRTIO_GPU_CMD_RESOURCE_UNREF          = 0x0102,
    VIRTIO_GPU_CMD_SET_SCANOUT             = 0x0103,
    VIRTIO_GPU_CMD_RESOURCE_FLUSH          = 0x0104,
    VIRTIO_GPU_CMD_TRANSFER_TO_HOST_2D     = 0x0105,
    VIRTIO_GPU_CMD_RESOURCE_ATTACH_BACKING = 0x0106,
    VIRTIO_GPU_CMD_RESOURCE_DETACH_BACKING = 0x0107,
    VIRTIO_GPU_CMD_GET_CAPSET_INFO         = 0x0108,
    VIRTIO_GPU_CMD_GET_CAPSET              = 0x0109,
    VIRTIO_GPU_CMD_GET_EDID                = 0x010a,
    VIRTIO_GPU_CMD_RESOURCE_ASSIGN_UUID    = 0x010b,
    VIRTIO_GPU_CMD_RESOURCE_CREATE_BLOB    = 0x010c,
    VIRTIO_GPU_CMD_SET_SCANOUT_BLOB        = 0x010d,

    /* 3D & blob-map commands (when VIRGL / RESOURCE_BLOB negotiated) */
    VIRTIO_GPU_CMD_CTX_CREATE              = 0x0200,
    VIRTIO_GPU_CMD_CTX_DESTROY             = 0x0201,
    VIRTIO_GPU_CMD_CTX_ATTACH_RESOURCE     = 0x0202,
    VIRTIO_GPU_CMD_CTX_DETACH_RESOURCE     = 0x0203,
    VIRTIO_GPU_CMD_RESOURCE_CREATE_3D      = 0x0204,
    VIRTIO_GPU_CMD_TRANSFER_TO_HOST_3D     = 0x0205,
    VIRTIO_GPU_CMD_TRANSFER_FROM_HOST_3D   = 0x0206,
    VIRTIO_GPU_CMD_SUBMIT_3D               = 0x0207,
    VIRTIO_GPU_CMD_RESOURCE_MAP_BLOB       = 0x0208,
    VIRTIO_GPU_CMD_RESOURCE_UNMAP_BLOB     = 0x0209,

    /* Cursor commands (cursorq) */
    VIRTIO_GPU_CMD_UPDATE_CURSOR           = 0x0300,
    VIRTIO_GPU_CMD_MOVE_CURSOR             = 0x0301,

    /* Success responses */
    VIRTIO_GPU_RESP_OK_NODATA              = 0x1100,
    VIRTIO_GPU_RESP_OK_DISPLAY_INFO        = 0x1101,
    VIRTIO_GPU_RESP_OK_CAPSET_INFO         = 0x1102,
    VIRTIO_GPU_RESP_OK_CAPSET              = 0x1103,
    VIRTIO_GPU_RESP_OK_EDID                = 0x1104,
    VIRTIO_GPU_RESP_OK_RESOURCE_UUID       = 0x1105,
    VIRTIO_GPU_RESP_OK_MAP_INFO            = 0x1106,

    /* Error responses */
    VIRTIO_GPU_RESP_ERR_UNSPEC             = 0x1200,
    VIRTIO_GPU_RESP_ERR_OUT_OF_MEMORY      = 0x1201,
    VIRTIO_GPU_RESP_ERR_INVALID_SCANOUT_ID = 0x1202,
    VIRTIO_GPU_RESP_ERR_INVALID_RESOURCE_ID= 0x1203,
    VIRTIO_GPU_RESP_ERR_INVALID_CONTEXT_ID = 0x1204,
    VIRTIO_GPU_RESP_ERR_INVALID_PARAMETER  = 0x1205,
};

enum virtio_gpu_formats {
    VIRTIO_GPU_FORMAT_B8G8R8A8_UNORM = 1,
    VIRTIO_GPU_FORMAT_B8G8R8X8_UNORM = 2,
    VIRTIO_GPU_FORMAT_A8R8G8B8_UNORM = 3,
    VIRTIO_GPU_FORMAT_X8R8G8B8_UNORM = 4,
    VIRTIO_GPU_FORMAT_R8G8B8A8_UNORM = 67,
    VIRTIO_GPU_FORMAT_X8B8G8R8_UNORM = 68,
    VIRTIO_GPU_FORMAT_A8B8G8R8_UNORM = 121,
    VIRTIO_GPU_FORMAT_R8G8B8X8_UNORM = 134,
};

struct __attribute__((packed)) virtio_gpu_ctrl_hdr {
    uint32_t type;
    uint32_t flags;
    uint64_t fence_id;
    uint32_t ctx_id;
    uint8_t  ring_idx;
    uint8_t  padding[3];
};

struct __attribute__((packed)) virtio_gpu_rect {
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
};

struct __attribute__((packed)) virtio_gpu_display_one {
    struct virtio_gpu_rect r;
    uint32_t enabled;
    uint32_t flags;
};

struct __attribute__((packed)) virtio_gpu_resp_display_info {
    struct virtio_gpu_ctrl_hdr hdr;
    struct virtio_gpu_display_one pmodes[VIRTIO_GPU_MAX_SCANOUTS];
};

struct __attribute__((packed)) virtio_gpu_get_edid {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t scanout;
    uint32_t padding;
};

struct __attribute__((packed)) virtio_gpu_resp_edid {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t size;
    uint32_t padding;
    uint8_t  edid[1024];
};

struct __attribute__((packed)) virtio_gpu_resource_create_2d {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t resource_id;
    uint32_t format;
    uint32_t width;
    uint32_t height;
};

struct __attribute__((packed)) virtio_gpu_resource_unref {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t resource_id;
    uint32_t padding;
};

struct __attribute__((packed)) virtio_gpu_set_scanout {
    struct virtio_gpu_ctrl_hdr hdr;
    struct virtio_gpu_rect r;
    uint32_t scanout_id;
    uint32_t resource_id;
};

struct __attribute__((packed)) virtio_gpu_resource_flush {
    struct virtio_gpu_ctrl_hdr hdr;
    struct virtio_gpu_rect r;
    uint32_t resource_id;
    uint32_t padding;
};

struct __attribute__((packed)) virtio_gpu_transfer_to_host_2d {
    struct virtio_gpu_ctrl_hdr hdr;
    struct virtio_gpu_rect r;
    uint64_t offset;
    uint32_t resource_id;
    uint32_t padding;
};

struct __attribute__((packed)) virtio_gpu_mem_entry {
    uint64_t addr;
    uint32_t length;
    uint32_t padding;
};

struct __attribute__((packed)) virtio_gpu_resource_attach_backing {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t resource_id;
    uint32_t nr_entries;
    struct virtio_gpu_mem_entry entry;
};

struct __attribute__((packed)) virtio_gpu_resource_attach_backing_hdr {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t resource_id;
    uint32_t nr_entries;
};

struct __attribute__((packed)) virtio_gpu_resource_detach_backing {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t resource_id;
    uint32_t padding;
};

struct __attribute__((packed)) virtio_gpu_cursor_pos {
    uint32_t scanout_id;
    uint32_t x;
    uint32_t y;
    uint32_t padding;
};

struct __attribute__((packed)) virtio_gpu_update_cursor {
    struct virtio_gpu_ctrl_hdr hdr;
    struct virtio_gpu_cursor_pos pos;
    uint32_t resource_id;
    uint32_t hot_x;
    uint32_t hot_y;
    uint32_t padding;
};

/* 3D / Virgl / Venus / Blob protocol structs (VirtIO 1.1/1.2 §5.7.6.7) */
#define VIRTIO_GPU_CAPSET_VIRGL        1
#define VIRTIO_GPU_CAPSET_VIRGL2       2
#define VIRTIO_GPU_CAPSET_GFXSTREAM    3
#define VIRTIO_GPU_CAPSET_VENUS        4
#define VIRTIO_GPU_CAPSET_CROSS_DOMAIN 5

struct __attribute__((packed)) virtio_gpu_get_capset_info {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t capset_index;
    uint32_t padding;
};

struct __attribute__((packed)) virtio_gpu_resp_capset_info {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t capset_id;
    uint32_t capset_max_version;
    uint32_t capset_max_size;
    uint32_t padding;
};

struct __attribute__((packed)) virtio_gpu_get_capset {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t capset_id;
    uint32_t capset_version;
};

struct __attribute__((packed)) virtio_gpu_resp_capset {
    struct virtio_gpu_ctrl_hdr hdr;
    /* followed by capset_data[] */
};

struct __attribute__((packed)) virtio_gpu_ctx_create {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t nlen;
    uint32_t context_init;
    char     debug_name[64];
};

struct __attribute__((packed)) virtio_gpu_ctx_destroy {
    struct virtio_gpu_ctrl_hdr hdr;
};

struct __attribute__((packed)) virtio_gpu_ctx_resource {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t resource_id;
    uint32_t padding;
};

struct __attribute__((packed)) virtio_gpu_cmd_submit {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t size;
    uint32_t padding;
};

struct __attribute__((packed)) virtio_gpu_resource_create_blob {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t resource_id;
    uint32_t blob_mem;
    uint32_t blob_flags;
    uint32_t nr_entries;
    uint64_t blob_id;
    uint64_t size;
    /* followed by nr_entries * struct virtio_gpu_mem_entry if nr_entries > 0 */
};

struct __attribute__((packed)) virtio_gpu_set_scanout_blob {
    struct virtio_gpu_ctrl_hdr hdr;
    struct virtio_gpu_rect r;
    uint32_t scanout_id;
    uint32_t resource_id;
    uint32_t width;
    uint32_t height;
    uint32_t format;
    uint32_t padding;
    uint32_t strides[4];
    uint32_t offsets[4];
};

struct __attribute__((packed)) virtio_gpu_resource_map_blob {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t resource_id;
    uint32_t padding;
    uint64_t offset;
};

struct __attribute__((packed)) virtio_gpu_resp_map_info {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t map_info;
    uint32_t padding;
};

struct __attribute__((packed)) virtio_gpu_resource_unmap_blob {
    struct virtio_gpu_ctrl_hdr hdr;
    uint32_t resource_id;
    uint32_t padding;
};

/* User-client externalMethod selectors (IOVirtIOGPUUserClient / AccelUserClient)
 * Selectors 0..9 are 100% backward-compatible with L6 / SkyLightServer / Metal.
 * Selectors 10..21 are P8-GPU-1 extensions for Venus (vn_renderer_eden.c) & compositor. */
enum {
    kVirtIOGPUSelectorGetDisplayInfo        = 0,  /* out[7]: w, h, stride, fmt, virgl, edid_len, modes */
    kVirtIOGPUSelectorSetMode               = 1,  /* in[2]: w, h -> out[3]: w, h, stride */
    kVirtIOGPUSelectorFlush                 = 2,  /* in[4]: x, y, w, h -> out[0] */
    kVirtIOGPUSelectorUpdateCursor          = 3,  /* in[5]: x, y, hot_x, hot_y, visible -> out[0] */
    kVirtIOGPUSelectorMoveCursor            = 4,  /* in[2]: x, y -> out[0] */
    kVirtIOGPUSelectorAccelInfo             = 5,  /* out[4]: virgl3d, num_capsets, vram_bytes, scanouts */
    kVirtIOGPUSelectorGetCapsetInfo         = 6,  /* in[1]: index -> out[3]: id, max_ver, max_size */
    kVirtIOGPUSelectorCtxCreate3D           = 7,  /* in[2]: ctx_id, context_init -> out[1]: ctx_id */
    kVirtIOGPUSelectorCtxDestroy3D          = 8,  /* in[1]: ctx_id -> out[0] */
    kVirtIOGPUSelectorSubmit3D              = 9,  /* in[1]: ctx_id, structIn/Desc: cmds -> optional out[1]: fence_id */
    kVirtIOGPUSelectorGetFeatures           = 10, /* out[6]: negotiated, offered, shm_size, completed_fence, active_res, abi_ver */
    kVirtIOGPUSelectorGetCapset             = 11, /* in[2]: capset_id, capset_ver -> structOut: capset payload */
    kVirtIOGPUSelectorCreateBlob            = 12, /* in[4]: blob_mem, blob_flags, blob_id, size -> out[2]: res_id, aligned_size */
    kVirtIOGPUSelectorDestroyResource       = 13, /* in[1]: res_id -> out[0] */
    kVirtIOGPUSelectorMapBlob               = 14, /* in[2]: res_id, shm_offset -> out[2]: map_info, shm_offset */
    kVirtIOGPUSelectorUnmapBlob             = 15, /* in[1]: res_id -> out[0] */
    kVirtIOGPUSelectorAttachResource        = 16, /* in[2]: ctx_id, res_id -> out[0] */
    kVirtIOGPUSelectorDetachResource        = 17, /* in[2]: ctx_id, res_id -> out[0] */
    kVirtIOGPUSelectorSubmit3DEx            = 18, /* in[2]: ctx_id, flags; structIn/Desc: cmds -> out[1]: fence_id */
    kVirtIOGPUSelectorWaitFence             = 19, /* in[2]: fence_id, timeout_ms -> out[1]: completed_fence */
    kVirtIOGPUSelectorSetScanoutBlob        = 20, /* in[6]: scanout_id, res_id, w, h, fmt, stride -> out[0] */
    kVirtIOGPUSelectorSetRefreshSuppression = 21, /* in[1]: suppress (0/1) -> out[1]: prev_state */
    kVirtIOGPUSelectorSetCursorImage        = 22, /* in[2]: w, h; structIn/Desc: BGRA8888 -> out[0] */
    kVirtIOGPUSelectorGetCapabilities       = 23, /* EdenGPUInterface.h */
    kVirtIOGPUSelectorPageFlip              = 24, /* EdenGPUInterface.h */
    kVirtIOGPUSelectorWaitVBlank            = 25, /* EdenGPUInterface.h */
    kVirtIOGPUSelectorSyncCreate            = 26, /* in[1]: initial_val -> out[1]: sync_id */
    kVirtIOGPUSelectorSyncDestroy           = 27, /* in[1]: sync_id -> out[0] */
    kVirtIOGPUSelectorSyncSignal            = 28, /* in[2]: sync_id, value -> out[0] */
    kVirtIOGPUSelectorSyncWait              = 29, /* in[3]: sync_id, target, timeout_ms -> out[1]: completed */
    kVirtIOGPUSelectorSyncRead              = 30, /* in[1]: sync_id -> out[1]: completed */
    kVirtIOGPUSelectorImportResource        = 31, /* in[1]: res_id -> out[2]: res_id, size */
    kVirtIOGPUSelectorSyncImport            = 32, /* in[1]: sync_id -> out[1]: completed */
    kVirtIOGPUSelectorCount                 = 33
};
