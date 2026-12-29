/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * intel_icl_regs.h - Intel Gen11 (Ice Lake) BAR0 MMIO, South Display PWM,
 * Display Pipe/Plane/Cursor, GGTT PTE, and RCS0 Execlist register definitions.
 *
 * Register offsets and bitfields follow the Intel Programmer's Reference Manual
 * (Gen11 / Ice Lake) and OpenBSD drm/i915 reference headers (ISC/MIT).
 */

#ifndef EDEN_INTEL_ICL_REGS_H
#define EDEN_INTEL_ICL_REGS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* PCI Vendor & Gen11 Ice Lake Device IDs */
#define INTEL_PCI_VENDOR_ID 0x8086u

#define INTEL_DEV_ICL_U_GT1_8A56 0x8A56u /* Primary reference laptop SKU */
#define INTEL_DEV_ICL_U_GT2_8A52 0x8A52u
#define INTEL_DEV_ICL_U_GT1_5_8A5A 0x8A5Au
#define INTEL_DEV_ICL_U_GT1_8A58 0x8A58u
#define INTEL_DEV_ICL_Y_GT1_5_8A5C 0x8A5Cu
#define INTEL_DEV_ICL_Y_GT2_8A51 0x8A51u
#define INTEL_DEV_ICL_Y_GT2_8A53 0x8A53u
#define INTEL_DEV_ICL_Y_GT1_8A5D 0x8A5Du
#define INTEL_DEV_ICL_U_GT0_5_8A71 0x8A71u

/* South Display PCH ISA bridge (00:1f.0) Device ID masks */
#define INTEL_PCH_DEVICE_ID_MASK 0xFF80u
#define INTEL_PCH_ICP_DEVICE_ID_TYPE 0x3480u /* Ice Lake PCH (ICP) */
#define INTEL_PCH_CNP_DEVICE_ID_TYPE 0xA300u /* Cannon Point PCH (CNP) */
#define INTEL_PCH_TGP_DEVICE_ID_TYPE 0xA080u /* Tiger Point PCH (TGP) */

/* Closed / unmapped MMIO BAR sentinel */
#define INTEL_MMIO_INVALID_READ32 0xFFFFFFFFu

/* Gen11 Multi-Threaded Forcewake registers */
#define GEN11_FORCEWAKE_RENDER_MT 0x00A278u
#define GEN11_FORCEWAKE_RENDER_ACK 0x000D84u
#define GEN11_FORCEWAKE_BLITTER_MT 0x00A188u
#define GEN11_FORCEWAKE_BLITTER_ACK 0x000D88u
#define GEN11_FORCEWAKE_MEDIA_VDBOX0_MT 0x00A540u
#define GEN11_FORCEWAKE_MEDIA_VDBOX0_ACK 0x000D50u

#define GEN11_FORCEWAKE_KERNEL_BIT 0x0001u
#define GEN11_FORCEWAKE_MASK_SHIFT 16u
#define GEN11_FORCEWAKE_SET_VAL ((GEN11_FORCEWAKE_KERNEL_BIT << GEN11_FORCEWAKE_MASK_SHIFT) | GEN11_FORCEWAKE_KERNEL_BIT)
#define GEN11_FORCEWAKE_CLR_VAL (GEN11_FORCEWAKE_KERNEL_BIT << GEN11_FORCEWAKE_MASK_SHIFT)

/* Gen11 Display Pipes (Pipe A = 0, Pipe B = 1, Pipe C = 2) */
#define ICL_NUM_PIPES 3u
#define ICL_PIPE_STRIDE 0x001000u

#define ICL_HTOTAL(p) (0x060000u + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_HBLANK(p) (0x060004u + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_HSYNC(p) (0x060008u + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_VTOTAL(p) (0x06000Cu + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_VBLANK(p) (0x060010u + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_VSYNC(p) (0x060014u + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_PIPESRC(p) (0x06001Cu + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_TRANS_DDI_FUNC_CTL(p) (0x060400u + ((uint32_t)(p) * ICL_PIPE_STRIDE))

#define ICL_PIPE_SCANLINE(p) (0x070000u + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_PIPE_CONF(p) (0x070008u + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_PIPE_CONF_ENABLE (1u << 31)
#define ICL_PIPE_CONF_STATE (1u << 30)

/* Gen11 Universal Plane 1 (Primary Scanout Plane per Pipe) */
#define ICL_PLANE_CTL(p) (0x070180u + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_PLANE_STRIDE(p) (0x070188u + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_PLANE_POS(p) (0x07018Cu + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_PLANE_SIZE(p) (0x070190u + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_PLANE_SURF(p) (0x07019Cu + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_PLANE_OFFSET(p) (0x0701A4u + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_PLANE_SURFLIVE(p) (0x0701ACu + ((uint32_t)(p) * ICL_PIPE_STRIDE))

#define ICL_PLANE_CTL_ENABLE (1u << 31)
#define ICL_PLANE_CTL_FORMAT_MASK (0x1Fu << 23)
#define ICL_PLANE_CTL_FORMAT_XRGB_8888 (0x04u << 24)
#define ICL_PLANE_CTL_FORMAT_ARGB_8888 (0x06u << 24)
#define ICL_PLANE_CTL_TILED_LINEAR 0u
#define ICL_PLANE_STRIDE_UNIT_BYTES 64u
#define ICL_PLANE_SURF_ADDR_MASK 0xFFFFF000u

/* Gen11 Hardware Cursor Plane per Pipe */
#define ICL_CUR_CTL(p) (0x070080u + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_CUR_BASE(p) (0x070084u + ((uint32_t)(p) * ICL_PIPE_STRIDE))
#define ICL_CUR_POS(p) (0x070088u + ((uint32_t)(p) * ICL_PIPE_STRIDE))

#define ICL_CUR_MODE_DISABLE 0x00u
#define ICL_CUR_MODE_64_ARGB_AX 0x27u
#define ICL_CUR_POS_SIGN_BIT (1u << 15)

/* South Display (ICP/CNP/TGP) Backlight PWM & Panel Power Sequencing */
#define ICP_SDEISR 0x0C4000u
#define ICP_SDEIMR 0x0C4004u
#define ICP_SDEIIR 0x0C4008u
#define ICP_SDEIER 0x0C400Cu

#define ICP_PP_STATUS 0x0C7200u
#define ICP_PP_CONTROL 0x0C7204u
#define ICP_PP_ON (1u << 31)
#define ICP_PP_VDD_FORCE (1u << 3)
#define ICP_PP_BACKLIGHT_ENABLE (1u << 2)
#define ICP_PP_POWER_TARGET_ON (1u << 0)

#define ICP_SBLC_PWM_CTL1 0x0C8250u
#define ICP_SBLC_PWM_FREQ 0x0C8254u
#define ICP_SBLC_PWM_DUTY 0x0C8258u
#define ICP_SBLC_PWM2_CTL1 0x0C8350u
#define ICP_SBLC_PWM2_FREQ 0x0C8354u
#define ICP_SBLC_PWM2_DUTY 0x0C8358u

#define ICP_SBLC_PWM_ENABLE (1u << 31)
#define ICP_SBLC_PWM_POLARITY_ACTIVE_LOW (1u << 29)
#define ICP_SBLC_DEFAULT_FREQ 0x00001000u /* Safe default if firmware left freq=0 */

/* Gen11 Global GTT (GGTT) in BAR0 + 8 MiB */
#define GEN11_GGTT_MMIO_OFFSET 0x00800000u
#define GEN11_GGTT_PAGE_SIZE 4096u
#define GEN11_GGTT_PAGE_SHIFT 12u
#define GEN11_GGTT_PTE_PRESENT (1ULL << 0)
#define GEN11_GGTT_PTE_CACHE_LLC (1ULL << 1)
#define GEN11_GGTT_PTE_ADDR_MASK 0x0000007FFFFFF000ULL

/* Render Command Streamer (RCS0) MMIO registers */
#define RCS0_MMIO_BASE 0x002000u
#define RCS0_RING_TAIL (RCS0_MMIO_BASE + 0x030u)
#define RCS0_RING_HEAD (RCS0_MMIO_BASE + 0x034u)
#define RCS0_RING_START (RCS0_MMIO_BASE + 0x038u)
#define RCS0_RING_CTL (RCS0_MMIO_BASE + 0x03Cu)
#define RCS0_ACTHD_UDW (RCS0_MMIO_BASE + 0x05Cu)
#define RCS0_INSTDONE (RCS0_MMIO_BASE + 0x06Cu)
#define RCS0_ACTHD (RCS0_MMIO_BASE + 0x074u)
#define RCS0_RING_HWS_PGA (RCS0_MMIO_BASE + 0x080u)
#define RCS0_RING_MI_MODE (RCS0_MMIO_BASE + 0x09Cu)
#define RCS0_RING_EXECLIST_STATUS_LO (RCS0_MMIO_BASE + 0x234u)
#define RCS0_RING_EXECLIST_STATUS_HI (RCS0_MMIO_BASE + 0x238u)
#define RCS0_RING_MODE_GEN7 (RCS0_MMIO_BASE + 0x29Cu)
#define RCS0_RING_EXECLIST_SQ_LO (RCS0_MMIO_BASE + 0x510u)
#define RCS0_RING_EXECLIST_SQ_HI (RCS0_MMIO_BASE + 0x514u)
#define RCS0_RING_EXECLIST_CONTROL (RCS0_MMIO_BASE + 0x550u)

#define RING_CTL_ENABLE (1u << 0)
#define RING_CTL_SIZE_MASK 0x001FF000u
#define RING_MI_MODE_STOP_RING (1u << 8)
#define RING_MI_MODE_IDLE (1u << 9)
#define RING_MI_MODE_MASK_SHIFT 16u
#define GFX_RUN_LIST_ENABLE (1u << 15)
#define EL_CTRL_LOAD (1u << 0)

/* Gen6+ Graphics Device Reset register */
#define GEN6_GDRST 0x00941Cu
#define GEN6_GRDOM_FULL (1u << 0)
#define GEN6_GRDOM_RENDER (1u << 1)
#define GEN6_GRDOM_BLT (1u << 2)
#define GEN6_GRDOM_MEDIA (1u << 3)

/* Intel Command Streamer MI / 3D opcodes (Gen11) */
#define MI_NOOP 0x00000000u
#define MI_USER_INTERRUPT (0x02u << 23)
#define MI_ARB_CHECK (0x05u << 23)
#define MI_BATCH_BUFFER_END (0x0Au << 23)
#define MI_STORE_DATA_IMM (0x20u << 23)
#define MI_STORE_DATA_IMM_USE_GGTT (1u << 22)
#define MI_BATCH_BUFFER_START (0x31u << 23)
#define MI_BATCH_NON_SECURE_I965 (1u << 8)

/* 3DSTATE PIPE_CONTROL (6-dword Gen11 form) */
#define GFX_OP_PIPE_CONTROL ((0x3u << 29) | (0x3u << 27) | (0x2u << 24) | 4u)
#define PIPE_CONTROL_CS_STALL (1u << 20)
#define PIPE_CONTROL_QW_WRITE (1u << 14)
#define PIPE_CONTROL_RENDER_TARGET_CACHE_FLUSH (1u << 12)
#define PIPE_CONTROL_DC_FLUSH_ENABLE (1u << 5)
#define PIPE_CONTROL_GLOBAL_GTT_IVB (1u << 2)

/* Hardware Status Page (HWSP) dword index for monotonic render fence seqno */
#define INTEL_HWSP_SEQNO_DWORD 0x20u
#define INTEL_HWSP_SEQNO_BYTE_OFFSET (INTEL_HWSP_SEQNO_DWORD * 4u)

#ifdef __cplusplus
}
#endif

#endif /* EDEN_INTEL_ICL_REGS_H */
