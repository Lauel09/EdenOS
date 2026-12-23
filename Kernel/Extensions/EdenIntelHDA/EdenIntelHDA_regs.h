/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenIntelHDA_regs.h -- Intel High Definition Audio (HDA) 1.0a controller
 * MMIO register definitions, BDL layout, and codec verb helpers.
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#ifndef _EDEN_INTEL_HDA_REGS_H_
#define _EDEN_INTEL_HDA_REGS_H_

#include <stdint.h>

/* ---- Global Controller Registers (BAR0 MMIO) ---- */
#define HDA_REG_GCAP        0x00  /* 16-bit: Global Capabilities */
#define HDA_REG_VMIN        0x02  /* 8-bit:  Minor Version */
#define HDA_REG_VMAJ        0x03  /* 8-bit:  Major Version */
#define HDA_REG_OUTPAY      0x04  /* 16-bit: Output Payload Capability */
#define HDA_REG_INPAY       0x06  /* 16-bit: Input Payload Capability */
#define HDA_REG_GCTL        0x08  /* 32-bit: Global Control */
#define HDA_REG_WAKEEN      0x0C  /* 16-bit: Wake Enable */
#define HDA_REG_STATESTS    0x0E  /* 16-bit: State Change Status (codec bitmask) */
#define HDA_REG_GSTS        0x10  /* 16-bit: Global Status */
#define HDA_REG_INTCTL      0x20  /* 32-bit: Interrupt Control */
#define HDA_REG_INTSTS      0x24  /* 32-bit: Interrupt Status */
#define HDA_REG_WALCLK      0x30  /* 32-bit: Wall Clock Counter */
#define HDA_REG_SSYNC       0x38  /* 32-bit: Stream Synchronization */

/* CORB (Command Output Ring Buffer) */
#define HDA_REG_CORBLBASE   0x40  /* 32-bit */
#define HDA_REG_CORBUBASE   0x44  /* 32-bit */
#define HDA_REG_CORBWP      0x48  /* 16-bit */
#define HDA_REG_CORBRP      0x4A  /* 16-bit */
#define HDA_REG_CORBCTL     0x4C  /* 8-bit */
#define HDA_REG_CORBSTS     0x4D  /* 8-bit */
#define HDA_REG_CORBSIZE    0x4E  /* 8-bit */

/* RIRB (Response Input Ring Buffer) */
#define HDA_REG_RIRBLBASE   0x50  /* 32-bit */
#define HDA_REG_RIRBUBASE   0x54  /* 32-bit */
#define HDA_REG_RIRBWP      0x58  /* 16-bit */
#define HDA_REG_RINTCNT     0x5A  /* 16-bit */
#define HDA_REG_RIRBCTL     0x5C  /* 8-bit */
#define HDA_REG_RIRBSTS     0x5D  /* 8-bit */
#define HDA_REG_RIRBSIZE    0x5E  /* 8-bit */

/* Immediate Command Interface */
#define HDA_REG_ICW         0x60  /* 32-bit: Immediate Command Write */
#define HDA_REG_IRR         0x64  /* 32-bit: Immediate Response Read */
#define HDA_REG_ICS         0x68  /* 16-bit: Immediate Command Status */

/* ---- Bitfields ---- */
#define HDA_GCTL_CRST       (1U << 0)  /* Controller Reset (1 = active) */
#define HDA_GCTL_FCNTRL     (1U << 1)  /* Flush Control */
#define HDA_GCTL_UNSOL      (1U << 8)  /* Accept Unsolicited Response */

#define HDA_INTCTL_GIE      (1U << 31) /* Global Interrupt Enable */
#define HDA_INTCTL_CIE      (1U << 30) /* Controller Interrupt Enable */

#define HDA_CORBRP_RST      (1U << 15)
#define HDA_CORBCTL_RUN     (1U << 1)
#define HDA_CORBSTS_CMEI    (1U << 0)
#define HDA_RIRBWP_RST      (1U << 15)
#define HDA_RIRBCTL_DMAEN   (1U << 1)
#define HDA_RIRBCTL_INTCTL  (1U << 0)
#define HDA_RIRBSTS_RINTFL  (1U << 0)
#define HDA_RIRBSTS_RIRBOIS (1U << 2)
#define HDA_RIRB_EX_UNSOL   (1U << 4)

#define HDA_ICS_ICB         (1U << 0)  /* Immediate Command Busy */
#define HDA_ICS_IRV         (1U << 1)  /* Immediate Result Valid */

/* ---- PCI Config Space Registers (Intel PCH HDA) ---- */
#define HDA_PCI_VENDOR_INTEL            0x8086U
#define HDA_PCI_DEV_ICL_HDA             0x34C8U
#define HDA_PCI_REG_TCSEL               0x44U /* 8-bit: Traffic Class Select */
#define HDA_PCI_TCSEL_MASK              0x07U
#define HDA_PCI_REG_CGCTL               0x48U /* 32-bit: Clock Gating Control (Intel cAVS) */
#define HDA_PCI_CGCTL_MISCBDCGE         (1U << 6)
#define HDA_PCI_REG_DEVC                0x78U /* 16-bit: PCIe Device Control */
#define HDA_PCI_DEVC_NSNPEN             (1U << 11) /* No Snoop Enable */

/* ---- Stream Descriptor Register Offsets (base = 0x80 + idx * 0x20) ---- */
#define HDA_SD_BASE(idx)    (0x80U + ((uint32_t)(idx) * 0x20U))
#define HDA_SD_CTL          0x00  /* 24-bit (read/write as 32-bit with STS in top byte) */
#define HDA_SD_STS          0x03  /* 8-bit */
#define HDA_SD_LPIB         0x04  /* 32-bit: Link Position in Current Buffer */
#define HDA_SD_CBL          0x08  /* 32-bit: Cyclic Buffer Length */
#define HDA_SD_LVI          0x0C  /* 16-bit: Last Valid Index */
#define HDA_SD_FIFOS        0x10  /* 16-bit: FIFO Size */
#define HDA_SD_FMT          0x12  /* 16-bit: Stream Format */
#define HDA_SD_BDPL         0x18  /* 32-bit: BDL Pointer Lower */
#define HDA_SD_BDPU         0x1C  /* 32-bit: BDL Pointer Upper */

#define HDA_SD_CTL_SRST     (1U << 0)  /* Stream Reset */
#define HDA_SD_CTL_RUN      (1U << 1)  /* Stream Run */
#define HDA_SD_CTL_IOCE     (1U << 2)  /* Interrupt on Completion Enable */
#define HDA_SD_CTL_FEIE     (1U << 3)  /* FIFO Error Interrupt Enable */
#define HDA_SD_CTL_DEIE     (1U << 4)  /* Descriptor Error Interrupt Enable */
#define HDA_SD_CTL_STRM_SHIFT 20

#define HDA_SD_STS_BCIS     (1U << 2)  /* Buffer Completion Interrupt Status */
#define HDA_SD_STS_FIFOE    (1U << 3)  /* FIFO Error */
#define HDA_SD_STS_DESE     (1U << 4)  /* Descriptor Error */
#define HDA_SD_STS_FIFORDY  (1U << 5)
#define HDA_SD_STS_CLEAR    (HDA_SD_STS_BCIS | HDA_SD_STS_FIFOE | HDA_SD_STS_DESE)

/* ---- Buffer Descriptor List Entry (16 bytes, 128-byte aligned array) ---- */
typedef struct __attribute__((packed)) hda_bdl_entry {
    uint64_t addr;
    uint32_t length;
    uint32_t ioc;     /* bit 0 = Interrupt on Completion */
} hda_bdl_entry_t;

/* ---- HDA Codec Verbs ---- */
#define HDA_VERB_GET_PARAM              0xF00U
#define HDA_VERB_GET_CONN_SEL           0xF01U
#define HDA_VERB_GET_CONN_LIST          0xF02U
#define HDA_VERB_GET_POWER_STATE        0xF05U
#define HDA_VERB_GET_PIN_WIDGET_CTRL    0xF07U
#define HDA_VERB_GET_EAPD_BTLENABLE     0xF0CU
#define HDA_VERB_SET_STREAM_FORMAT      0x200U
#define HDA_VERB_SET_AMP_GAIN_MUTE      0x300U
#define HDA_VERB_SET_CONN_SEL           0x701U
#define HDA_VERB_SET_POWER_STATE        0x705U
#define HDA_VERB_SET_CHANNEL_STREAMID   0x706U
#define HDA_VERB_SET_PIN_WIDGET_CTRL    0x707U
#define HDA_VERB_SET_EAPD_BTLENABLE     0x70CU
#define HDA_VERB_GET_CONFIG_DEFAULT     0xF1CU

/* Codec Parameters (HDA_VERB_GET_PARAM payload) */
#define HDA_PARAM_VENDOR_ID             0x00U
#define HDA_PARAM_SUB_NODE_COUNT        0x04U
#define HDA_PARAM_FUNC_GROUP_TYPE       0x05U
#define HDA_PARAM_AUDIO_WIDGET_CAP      0x09U
#define HDA_PARAM_PIN_CAP               0x0CU
#define HDA_PARAM_IN_AMP_CAP            0x0DU
#define HDA_PARAM_CONN_LIST_LEN         0x0EU
#define HDA_PARAM_OUT_AMP_CAP           0x12U

/* Audio Widget Capabilities bits */
#define HDA_WCAP_IN_AMP                 (1U << 1)
#define HDA_WCAP_OUT_AMP                (1U << 2)
#define HDA_WCAP_AMP_OVR                (1U << 3)
#define HDA_WCAP_CONN_LIST              (1U << 8)
#define HDA_WCAP_POWER                  (1U << 10)

/* Widget Types (bits 23:20 of AUDIO_WIDGET_CAP) */
#define HDA_WIDGET_AUDIO_OUT            0x0U
#define HDA_WIDGET_AUDIO_IN             0x1U
#define HDA_WIDGET_AUDIO_MIX            0x2U
#define HDA_WIDGET_AUDIO_SEL            0x3U
#define HDA_WIDGET_PIN_COMPLEX          0x4U

/* Pin Capabilities bits (HDA_PARAM_PIN_CAP) */
#define HDA_PIN_CAP_HP_DRV              (1U << 3)
#define HDA_PIN_CAP_OUT                 (1U << 4)
#define HDA_PIN_CAP_IN                  (1U << 5)
#define HDA_PIN_CAP_EAPD                (1U << 16)

/* Pin Configuration Default fields */
#define HDA_PIN_CONN_JACK               0x0U
#define HDA_PIN_CONN_NONE               0x1U
#define HDA_PIN_CONN_FIXED              0x2U
#define HDA_PIN_CONN_BOTH               0x3U

#define HDA_PIN_DEV_LINE_OUT            0x0U
#define HDA_PIN_DEV_SPEAKER             0x1U
#define HDA_PIN_DEV_HP_OUT              0x2U
#define HDA_PIN_DEV_LINE_IN             0x8U
#define HDA_PIN_DEV_MIC_IN              0xAU

/* Pin Widget Control bits */
#define HDA_PIN_IN_EN                   (1U << 5)
#define HDA_PIN_OUT_EN                  (1U << 6)
#define HDA_PIN_HP_EN                   (1U << 7)

/* EAPD/BTL Enable bits */
#define HDA_EAPD_ENABLE                 (1U << 1)

static inline int hda_is_intel_cavs_device(uint16_t vendor, uint16_t device)
{
    if (vendor != HDA_PCI_VENDOR_INTEL)
        return 0;
    return (device == HDA_PCI_DEV_ICL_HDA || device == 0x38C8U ||
            device == 0x9DC8U || device == 0xA0C8U || device == 0x51C8U);
}

static inline int hda_select_ring_size(uint8_t szcap_reg,
                                       uint8_t *size_code_out,
                                       uint16_t *entries_out)
{
    if (!size_code_out || !entries_out)
        return 0;
    if (szcap_reg & 0x40U) {
        *size_code_out = 0x02U;
        *entries_out   = 256U;
        return 1;
    }
    if (szcap_reg & 0x20U) {
        *size_code_out = 0x01U;
        *entries_out   = 16U;
        return 1;
    }
    if (szcap_reg & 0x10U) {
        *size_code_out = 0x00U;
        *entries_out   = 2U;
        return 1;
    }
    return 0;
}

static inline int hda_rirb_is_unsolicited(uint64_t rirb_entry)
{
    return ((((uint32_t)(rirb_entry >> 32)) & HDA_RIRB_EX_UNSOL) != 0U) ? 1 : 0;
}

static inline int hda_power_state_is_d0(uint32_t pwr_resp)
{
    return ((pwr_resp & 0xF0U) == 0U) ? 1 : 0;
}

static inline uint16_t hda_amp_unmute_payload(uint32_t amp_cap, int is_output, uint8_t index)
{
    uint8_t offset    = (uint8_t)(amp_cap & 0x7FU);
    uint8_t num_steps = (uint8_t)((amp_cap >> 8) & 0x7FU);
    uint8_t gain      = (offset <= num_steps) ? offset : num_steps;
    uint16_t ctrl     = is_output
        ? 0xB000U
        : (uint16_t)(0x7000U | (((uint16_t)(index & 0x0FU)) << 8));
    return (uint16_t)(ctrl | (uint16_t)(gain & 0x7FU));
}

static inline uint32_t hda_pin_output_priority(uint32_t cfg_default, uint32_t pin_cap)
{
    uint32_t port_conn = (cfg_default >> 30) & 0x03U;
    uint32_t def_dev   = (cfg_default >> 20) & 0x0FU;
    if (port_conn == HDA_PIN_CONN_NONE)
        return 0U;
    if ((pin_cap & HDA_PIN_CAP_OUT) == 0U)
        return 0U;
    if (def_dev == HDA_PIN_DEV_SPEAKER)
        return (port_conn == HDA_PIN_CONN_FIXED) ? 100U : 90U;
    if (def_dev == HDA_PIN_DEV_HP_OUT)
        return 80U;
    if (def_dev == HDA_PIN_DEV_LINE_OUT)
        return 70U;
    return 0U;
}

static inline uint32_t hda_pin_input_priority(uint32_t cfg_default, uint32_t pin_cap)
{
    uint32_t port_conn = (cfg_default >> 30) & 0x03U;
    uint32_t def_dev   = (cfg_default >> 20) & 0x0FU;
    if (port_conn == HDA_PIN_CONN_NONE)
        return 0U;
    if ((pin_cap & HDA_PIN_CAP_IN) == 0U)
        return 0U;
    if (def_dev == HDA_PIN_DEV_MIC_IN)
        return (port_conn == HDA_PIN_CONN_FIXED) ? 100U : 90U;
    if (def_dev == HDA_PIN_DEV_LINE_IN)
        return 70U;
    return 0U;
}

static inline uint8_t hda_pin_output_ctrl_byte(uint32_t cfg_default, uint32_t pin_cap)
{
    uint8_t ctrl = HDA_PIN_OUT_EN;
    uint32_t def_dev = (cfg_default >> 20) & 0x0FU;
    if (def_dev == HDA_PIN_DEV_HP_OUT && (pin_cap & HDA_PIN_CAP_HP_DRV) != 0U)
        ctrl |= HDA_PIN_HP_EN;
    return ctrl;
}

static inline int hda_pin_needs_eapd(uint32_t pin_cap)
{
    return ((pin_cap & HDA_PIN_CAP_EAPD) != 0U) ? 1 : 0;
}

static inline uint32_t hda_make_verb(uint8_t cad, uint8_t nid, uint32_t verb, uint32_t payload)
{
    if (verb < 0x10U) {
        /* 4-bit verb + 16-bit payload (e.g. SET_STREAM_FORMAT=0x2, SET_AMP_GAIN_MUTE=0x3) */
        return ((uint32_t)cad << 28) | ((uint32_t)nid << 20) |
               ((verb & 0xFU) << 16) | (payload & 0xFFFFU);
    }
    if ((verb & 0xF00U) == 0x200U || (verb & 0xF00U) == 0x300U) {
        return ((uint32_t)cad << 28) | ((uint32_t)nid << 20) |
               (((verb >> 8) & 0xFU) << 16) | (payload & 0xFFFFU);
    }
    /* 12-bit verb + 8-bit payload */
    return ((uint32_t)cad << 28) | ((uint32_t)nid << 20) |
           ((verb & 0xFFFU) << 8) | (payload & 0xFFU);
}

static inline uint16_t hda_encode_format(uint32_t sample_rate, uint32_t channels, uint32_t bits)
{
    uint16_t fmt = 0;
    /* Base rate (bit 14): 0 = 48kHz, 1 = 44.1kHz; Mult (13:11); Div (10:8) */
    switch (sample_rate) {
    case 8000U:   fmt |= (5U << 8); break;                 /* 48k / 6 */
    case 11025U:  fmt |= (1U << 14) | (3U << 8); break;    /* 44.1k / 4 */
    case 16000U:  fmt |= (2U << 8); break;                 /* 48k / 3 */
    case 22050U:  fmt |= (1U << 14) | (1U << 8); break;    /* 44.1k / 2 */
    case 32000U:  fmt |= (1U << 11) | (2U << 8); break;    /* 48k * 2 / 3 */
    case 44100U:  fmt |= (1U << 14); break;                /* 44.1k */
    case 88200U:  fmt |= (1U << 14) | (1U << 11); break;   /* 44.1k * 2 */
    case 96000U:  fmt |= (1U << 11); break;                /* 48k * 2 */
    case 176400U: fmt |= (1U << 14) | (3U << 11); break;   /* 44.1k * 4 */
    case 192000U: fmt |= (3U << 11); break;                /* 48k * 4 */
    case 48000U:
    default:      break;                                   /* 48k */
    }
    /* Bits per sample (bits 6:4): 001=16, 011=24, 100=32 */
    if (bits == 24U)
        fmt |= (3U << 4);
    else if (bits == 32U)
        fmt |= (4U << 4);
    else
        fmt |= (1U << 4); /* 16-bit */
    /* Channels - 1 */
    if (channels > 0 && channels <= 16)
        fmt |= (uint16_t)(channels - 1U);
    return fmt;
}

#endif /* _EDEN_INTEL_HDA_REGS_H_ */
