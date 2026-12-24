/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2006 Stephane E. Potvin <sepotvin@videotron.ca>
 * Copyright (c) 2006 Ariff Abdullah <ariff@FreeBSD.org>
 * Copyright (c) 2008-2012 Alexander Motin <mav@FreeBSD.org>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 * Ported subset of FreeBSD sys/dev/sound/pci/hda/{hdac_reg.h,hdac.h,hdaa.h}
 * from upstream freebsd-src (main, incl. SVN r351231 ALC256 quirk).
 */

#ifndef _FREEBSD_HDA_HDAC_REG_H_
#define _FREEBSD_HDA_HDAC_REG_H_

#include <stdint.h>

/* ---- PCI Controller IDs (FreeBSD hdac.h / hdac.c) ---- */
#define HDA_INTEL_ICH6 0x26688086U
#define HDA_INTEL_ICH9 0x293e8086U
#define HDA_INTEL_CNLK 0x9dc88086U  /* Cannon Lake-LP cAVS */
#define HDA_INTEL_ICLLP 0x34c88086U /* Ice Lake-LP cAVS */
#define HDA_INTEL_CMLLP 0x38c88086U /* Comet Lake-LP cAVS */
#define HDA_INTEL_TGLLP 0xa0c88086U /* Tiger Lake-LP cAVS */
#define HDA_INTEL_ADLLP 0x51c88086U /* Alder Lake-LP cAVS */

/* ---- Controller Quirk Flags (FreeBSD hdac.h / hdac.c) ---- */
#define HDAC_QUIRK_64BIT (1U << 0)        /* 64-bit DMA addressing supported */
#define HDAC_QUIRK_DMAPOS (1U << 1)       /* DMA position buffer supported */
#define HDAC_QUIRK_MSI (1U << 2)          /* MSI supported */
#define HDAC_QUIRK_NO_SNOOP (1U << 3)     /* Controller lacks cache-coherent snoop */
#define HDAC_QUIRK_SNOOP_ENABLE (1U << 4) /* Clear PCIe DEVC NSNPEN (0x78 bit 11) */
#define HDAC_QUIRK_TCSEL_ZERO (1U << 5)   /* Force Intel PCH TCSEL (0x44[2:0]) to TC0 */
#define HDAC_QUIRK_CAVS_CGCTL (1U << 6)   /* Disable cAVS CGCTL MISCBDCGE during reset */

/* ---- Codec Vendor/Device IDs (FreeBSD hdac.h) ---- */
#define HDA_CODEC_ALC255 0x10ec0255U
#define HDA_CODEC_ALC256 0x10ec0256U
#define HDA_CODEC_ALC285 0x10ec0285U
#define HDA_MATCH_ALL 0xffffffffU

/* ---- HDA Command Construction (FreeBSD hdac_reg.h) ---- */
#define HDA_CMD_CAD_SHIFT 28U
#define HDA_CMD_NID_SHIFT 20U

#define HDA_CMD_12BIT(cad, nid, verb, payload)                                                     \
    ((((uint32_t)(cad) & 0x0fU) << HDA_CMD_CAD_SHIFT) |                                            \
     (((uint32_t)(nid) & 0xffU) << HDA_CMD_NID_SHIFT) | (((uint32_t)(verb) & 0xfffU) << 8U) |      \
     ((uint32_t)(payload) & 0xffU))

#define HDA_CMD_4BIT(cad, nid, verb, payload)                                                      \
    ((((uint32_t)(cad) & 0x0fU) << HDA_CMD_CAD_SHIFT) |                                            \
     (((uint32_t)(nid) & 0xffU) << HDA_CMD_NID_SHIFT) | (((uint32_t)(verb) & 0xf00U) << 8U) |      \
     ((uint32_t)(payload) & 0xffffU))

/* ---- HDA Codec Verbs (FreeBSD hdac_reg.h) ---- */
#define HDA_CMD_VERB_GET_PARAMETER 0xf00U
#define HDA_CMD_VERB_GET_CONN_SELECT_CONTROL 0xf01U
#define HDA_CMD_VERB_SET_CONN_SELECT_CONTROL 0x701U
#define HDA_CMD_VERB_GET_CONN_LIST_ENTRY 0xf02U
#define HDA_CMD_VERB_GET_PROCESSING_COEFF 0xc00U
#define HDA_CMD_VERB_SET_PROCESSING_COEFF 0x400U
#define HDA_CMD_VERB_GET_COEFF_INDEX 0xd00U
#define HDA_CMD_VERB_SET_COEFF_INDEX 0x500U
#define HDA_CMD_VERB_SET_POWER_STATE 0x705U
#define HDA_CMD_VERB_GET_POWER_STATE 0xf05U
#define HDA_CMD_VERB_SET_CONV_STREAM_CHAN 0x706U
#define HDA_CMD_VERB_GET_PIN_WIDGET_CTRL 0xf07U
#define HDA_CMD_VERB_SET_PIN_WIDGET_CTRL 0x707U
#define HDA_CMD_VERB_GET_UNSOLICITED_RESPONSE 0xf08U
#define HDA_CMD_VERB_SET_UNSOLICITED_RESPONSE 0x708U
#define HDA_CMD_VERB_GET_PIN_SENSE 0xf09U
#define HDA_CMD_VERB_GET_EAPD_BTL_ENABLE 0xf0cU
#define HDA_CMD_VERB_SET_EAPD_BTL_ENABLE 0x70cU
#define HDA_CMD_VERB_GET_CONFIGURATION_DEFAULT 0xf1cU
#define HDA_CMD_VERB_SET_CONV_FMT 0x200U
#define HDA_CMD_VERB_SET_AMP_GAIN_MUTE 0x300U

#define HDA_CMD_SET_COEFF_INDEX(cad, nid, payload)                                                 \
    HDA_CMD_4BIT((cad), (nid), HDA_CMD_VERB_SET_COEFF_INDEX, (payload))
#define HDA_CMD_GET_PROCESSING_COEFF(cad, nid)                                                     \
    HDA_CMD_4BIT((cad), (nid), HDA_CMD_VERB_GET_PROCESSING_COEFF, 0U)
#define HDA_CMD_SET_PROCESSING_COEFF(cad, nid, payload)                                            \
    HDA_CMD_4BIT((cad), (nid), HDA_CMD_VERB_SET_PROCESSING_COEFF, (payload))
#define HDA_CMD_GET_CONFIGURATION_DEFAULT(cad, nid)                                                \
    HDA_CMD_12BIT((cad), (nid), HDA_CMD_VERB_GET_CONFIGURATION_DEFAULT, 0U)
#define HDA_CMD_GET_PIN_SENSE(cad, nid) HDA_CMD_12BIT((cad), (nid), HDA_CMD_VERB_GET_PIN_SENSE, 0U)
#define HDA_CMD_SET_PIN_WIDGET_CTRL(cad, nid, payload)                                             \
    HDA_CMD_12BIT((cad), (nid), HDA_CMD_VERB_SET_PIN_WIDGET_CTRL, (payload))
#define HDA_CMD_SET_UNSOLICITED_RESPONSE(cad, nid, payload)                                        \
    HDA_CMD_12BIT((cad), (nid), HDA_CMD_VERB_SET_UNSOLICITED_RESPONSE, (payload))
#define HDA_CMD_SET_EAPD_BTL_ENABLE(cad, nid, payload)                                             \
    HDA_CMD_12BIT((cad), (nid), HDA_CMD_VERB_SET_EAPD_BTL_ENABLE, (payload))

/* ---- Unsolicited Response Bits (FreeBSD hdac_reg.h) ---- */
#define HDA_CMD_SET_UNSOLICITED_RESPONSE_ENABLE 0x80U
#define HDA_CMD_SET_UNSOLICITED_RESPONSE_TAG_MASK 0x3fU
#define HDA_RIRB_RESPONSE_EX_SDATA_IN_MASK 0x0000000fU
#define HDA_RIRB_RESPONSE_EX_UNSOLICITED 0x00000010U
#define HDA_RIRB_UNSOL_TAG(resp) (((uint32_t)(resp) >> 26U) & 0x3fU)

/* ---- Pin Capabilities (HDA_PARAM_PIN_CAP) ---- */
#define HDA_PARAM_PIN_CAP_IMP_SENSE_CAP 0x00000001U
#define HDA_PARAM_PIN_CAP_TRIGGER_REQD 0x00000002U
#define HDA_PARAM_PIN_CAP_PRESENCE_DETECT_CAP 0x00000004U
#define HDA_PARAM_PIN_CAP_HEADPHONE_CAP 0x00000008U
#define HDA_PARAM_PIN_CAP_OUTPUT_CAP 0x00000010U
#define HDA_PARAM_PIN_CAP_INPUT_CAP 0x00000020U
#define HDA_PARAM_PIN_CAP_BALANCED_IO_PINS 0x00000040U
#define HDA_PARAM_PIN_CAP_VREF_CTRL_HIZ 0x00000100U
#define HDA_PARAM_PIN_CAP_VREF_CTRL_50 0x00000200U
#define HDA_PARAM_PIN_CAP_VREF_CTRL_80 0x00001000U
#define HDA_PARAM_PIN_CAP_VREF_CTRL_100 0x00002000U
#define HDA_PARAM_PIN_CAP_EAPD_CAP 0x00010000U

/* ---- Pin Widget Control Bits (FreeBSD hdac_reg.h) ---- */
#define HDA_CMD_SET_PIN_WIDGET_CTRL_VREF_ENABLE_MASK 0x07U
#define HDA_CMD_SET_PIN_WIDGET_CTRL_VREF_ENABLE_HIZ 0x00U
#define HDA_CMD_SET_PIN_WIDGET_CTRL_VREF_ENABLE_50 0x01U
#define HDA_CMD_SET_PIN_WIDGET_CTRL_VREF_ENABLE_80 0x04U
#define HDA_CMD_SET_PIN_WIDGET_CTRL_VREF_ENABLE_100 0x05U
#define HDA_CMD_SET_PIN_WIDGET_CTRL_IN_ENABLE 0x20U
#define HDA_CMD_SET_PIN_WIDGET_CTRL_OUT_ENABLE 0x40U
#define HDA_CMD_SET_PIN_WIDGET_CTRL_HPHN_ENABLE 0x80U

/* ---- EAPD/BTL Enable & Pin Sense Bits ---- */
#define HDA_CMD_SET_EAPD_BTL_ENABLE_BTL 0x01U
#define HDA_CMD_SET_EAPD_BTL_ENABLE_EAPD 0x02U
#define HDA_CMD_GET_PIN_SENSE_PRESENCE_DETECT 0x80000000U

/* ---- Pin Configuration Default Decoding (FreeBSD hdac_reg.h) ---- */
#define HDA_CONFIG_DEFAULTCONF_SEQUENCE_MASK 0x0000000fU
#define HDA_CONFIG_DEFAULTCONF_SEQUENCE_SHIFT 0U

#define HDA_CONFIG_DEFAULTCONF_ASSOCIATION_MASK 0x000000f0U
#define HDA_CONFIG_DEFAULTCONF_ASSOCIATION_SHIFT 4U

#define HDA_CONFIG_DEFAULTCONF_MISC_MASK 0x00000f00U
#define HDA_CONFIG_DEFAULTCONF_MISC_SHIFT 8U
#define HDA_CONFIG_DEFAULTCONF_MISC_NO_PRESENCE 0x01U

#define HDA_CONFIG_DEFAULTCONF_COLOR_MASK 0x0000f000U
#define HDA_CONFIG_DEFAULTCONF_COLOR_SHIFT 12U

#define HDA_CONFIG_DEFAULTCONF_CONNECTION_TYPE_MASK 0x000f0000U
#define HDA_CONFIG_DEFAULTCONF_CONNECTION_TYPE_SHIFT 16U

#define HDA_CONFIG_DEFAULTCONF_DEVICE_MASK 0x00f00000U
#define HDA_CONFIG_DEFAULTCONF_DEVICE_SHIFT 20U
#define HDA_CONFIG_DEFAULTCONF_DEVICE_LINE_OUT 0x00U
#define HDA_CONFIG_DEFAULTCONF_DEVICE_SPEAKER 0x01U
#define HDA_CONFIG_DEFAULTCONF_DEVICE_HP_OUT 0x02U
#define HDA_CONFIG_DEFAULTCONF_DEVICE_CD 0x03U
#define HDA_CONFIG_DEFAULTCONF_DEVICE_SPDIF_OUT 0x04U
#define HDA_CONFIG_DEFAULTCONF_DEVICE_DIGITAL_OTHER_OUT 0x05U
#define HDA_CONFIG_DEFAULTCONF_DEVICE_MODEM_LINE 0x06U
#define HDA_CONFIG_DEFAULTCONF_DEVICE_MODEM_HANDSET 0x07U
#define HDA_CONFIG_DEFAULTCONF_DEVICE_LINE_IN 0x08U
#define HDA_CONFIG_DEFAULTCONF_DEVICE_AUX 0x09U
#define HDA_CONFIG_DEFAULTCONF_DEVICE_MIC_IN 0x0aU
#define HDA_CONFIG_DEFAULTCONF_DEVICE_TELEPHONY 0x0bU
#define HDA_CONFIG_DEFAULTCONF_DEVICE_SPDIF_IN 0x0cU
#define HDA_CONFIG_DEFAULTCONF_DEVICE_DIGITAL_OTHER_IN 0x0dU
#define HDA_CONFIG_DEFAULTCONF_DEVICE_OTHER 0x0fU

#define HDA_CONFIG_DEFAULTCONF_LOCATION_MASK 0x3f000000U
#define HDA_CONFIG_DEFAULTCONF_LOCATION_SHIFT 24U

#define HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_MASK 0xc0000000U
#define HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_SHIFT 30U
#define HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_JACK 0x00U
#define HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_NONE 0x01U
#define HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_FIXED 0x02U
#define HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_BOTH 0x03U

/* ---- Quirk Flags (FreeBSD hdaa.h) ---- */
#define HDAA_QUIRK_SOFTPCMVOL (1U << 0)
#define HDAA_QUIRK_FIXEDRATE (1U << 1)
#define HDAA_QUIRK_FORCESTEREO (1U << 2)
#define HDAA_QUIRK_EAPDINV (1U << 3)
#define HDAA_QUIRK_SENSEINV (1U << 4)
#define HDAA_QUIRK_IVREF50 (1U << 8)
#define HDAA_QUIRK_IVREF80 (1U << 9)
#define HDAA_QUIRK_IVREF100 (1U << 10)
#define HDAA_QUIRK_OVREF50 (1U << 11)
#define HDAA_QUIRK_OVREF80 (1U << 12)
#define HDAA_QUIRK_OVREF100 (1U << 13)
#define HDAA_QUIRK_IVREF (HDAA_QUIRK_IVREF50 | HDAA_QUIRK_IVREF80 | HDAA_QUIRK_IVREF100)
#define HDAA_QUIRK_OVREF (HDAA_QUIRK_OVREF50 | HDAA_QUIRK_OVREF80 | HDAA_QUIRK_OVREF100)

#endif /* _FREEBSD_HDA_HDAC_REG_H_ */
