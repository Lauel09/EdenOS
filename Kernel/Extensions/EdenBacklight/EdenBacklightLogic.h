/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * EdenBacklightLogic.h - pure level, Intel PWM, VBT, ACPI video and event
 * logic for EdenBacklight (issue #415).  No IOKit dependencies.
 *
 * Ported rules and hardware definitions:
 *   - OpenBSD src sys/dev/pci/drm/i915/display/intel_backlight.c,
 *     intel_backlight_regs.h, intel_bios.c, intel_vbt_defs.h,
 *     intel_opregion.c, intel_pch.c, intel_pch.h, and
 *     include/drm/intel/pciids.h, commit
 *     856edbca5f7bed896a9209757efa0ad078091b80 (MIT, Copyright (c) 2021
 *     Intel Corporation).
 *   - OpenBSD src sys/dev/acpi/acpivout.c rev 1.26 2024/04/13 (ISC,
 *     Copyright (c) 2009 Paul Irofti): _BCL skip/sort, _BQC clamp, _BCM nearest level,
 *     notify 0x85..0x89.
 *   - FreeBSD src sys/dev/acpica/acpi_video.c, commit
 *     23ad750008374f8906f1afb68acc1d2a2a24a5c5 (BSD-2-Clause, Copyright
 *     (c) 2002-2003 Taku Yamamoto): _BCL levels, readable minimum, video notifications,
 *     _DOD/_ADR internal output classification.
 *   - FreeBSD sys/dev/backlight/backlight_if.m shape: one cached 0..100
 *     level, no write when unchanged (API shape only, no code copied).
 *
 * The safety rules (validated enabled controller, duty inside the firmware
 * period, readback/restore, Windows 8+ _BCM/_BQC proof) are stricter than
 * the references and are implemented here so host tests can cover them.
 */

#ifndef _EDEN_BACKLIGHT_LOGIC_H
#define _EDEN_BACKLIGHT_LOGIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define EB_PCI_VENDOR_INTEL 0x8086U

#define EB_LEVEL_MIN 0U
#define EB_LEVEL_MAX 100U
#define EB_LEVEL_RANGE (EB_LEVEL_MAX - EB_LEVEL_MIN)
#define EB_PWM_FLOOR_DIVISOR 20U /* 5% readable floor */
#define EB_PWM_FREQ_MIN 1000U
#define EB_PWM_FREQ_MAX 0x00FFFFFFU
#define EB_ACPI_MAX_LEVELS 128U
#define EB_ACPI_VALUE_MAX 0xFFFFU
#define EB_EVENT_DEDUPE_MS 500U

/* ACPI video notify codes (OpenBSD acpivout.c, FreeBSD acpi_video.c). */
#define EB_NOTIFY_BRIGHTNESS_CYCLE 0x85U
#define EB_NOTIFY_BRIGHTNESS_UP 0x86U
#define EB_NOTIFY_BRIGHTNESS_DOWN 0x87U
#define EB_NOTIFY_BRIGHTNESS_ZERO 0x88U
#define EB_NOTIFY_DISPLAY_OFF 0x89U

/* Intel backlight registers (intel_backlight_regs.h, i915_reg.h). */
#define EB_REG_BLC_PWM_CTL2 0x00061250U
#define EB_REG_BLC_PWM_CTL 0x00061254U
#define EB_REG_BLC_HIST_CTL 0x00061260U
#define EB_REG_BLC_PWM_CPU_CTL2 0x00048250U
#define EB_REG_BLC_PWM_CPU_CTL 0x00048254U
#define EB_REG_BLC_PWM_PCH_CTL1 0x000C8250U
#define EB_REG_BLC_PWM_PCH_CTL2 0x000C8254U
#define EB_REG_BXT_BLC_PWM_CTL0 0x000C8250U
#define EB_REG_BXT_BLC_PWM_FREQ0 0x000C8254U
#define EB_REG_BXT_BLC_PWM_DUTY0 0x000C8258U
#define EB_REG_BXT_BLC_PWM_CTL1 0x000C8350U
#define EB_REG_BXT_BLC_PWM_FREQ1 0x000C8354U
#define EB_REG_BXT_BLC_PWM_DUTY1 0x000C8358U
#define EB_REG_SOUTH_CHICKEN1 0x000C2000U
#define EB_REG_SOUTH_CHICKEN2 0x000C2004U
#define EB_REG_UTIL_PIN_CTL 0x00048400U
#define EB_REG_CBR1_VLV 0x00198400U
#define EB_VLV_REG_BLC_PWM_CTL2_A 0x00198250U
#define EB_VLV_REG_BLC_PWM_CTL_A 0x00198254U
#define EB_VLV_REG_BLC_PWM_CTL2_B 0x00198350U
#define EB_VLV_REG_BLC_PWM_CTL_B 0x00198354U
#define EB_VLV_DISPLAY_BASE 0x00180000U
#define EB_PCI_CONFIG_LBPC 0xF4U
#define EB_PCI_CONFIG_ASLS 0xFCU

#define EB_BLC_PWM_ENABLE (1U << 31)
#define EB_BLC_COMBINATION_MODE (1U << 30)
#define EB_BLC_LEGACY_MODE (1U << 16)
#define EB_BLC_POLARITY_I965 (1U << 28)
#define EB_BLC_POLARITY_PNV (1U << 0)
#define EB_BLC_PWM_CTL2_DUTY_MASK 0xFFFFU
#define EB_BLC_PWM_CTL2_DUTY_MASK_PNV 0xFFFEU
#define EB_BLC_PCH_PWM_ENABLE (1U << 31)
#define EB_BLC_PCH_OVERRIDE_ENABLE (1U << 30)
#define EB_BLC_PCH_POLARITY (1U << 29)
#define EB_BXT_PWM_ENABLE (1U << 31)
#define EB_BXT_PWM_POLARITY (1U << 29)
#define EB_UTIL_PIN_POLARITY (1U << 22)
#define EB_ICP_SECOND_PPS_IO_SELECT (1U << 2)
#define EB_SPT_PWM_GRANULARITY (1U << 0)
#define EB_LPT_PWM_GRANULARITY (1U << 5)
#define EB_CBR_PWM_CLOCK_MUX_SELECT (1U << 30)

/* VBT block 43 backlight control methods (intel_bios.h). */
typedef enum {
    EB_BACKLIGHT_PMIC = 0,
    EB_BACKLIGHT_LPSS = 1,
    EB_BACKLIGHT_DISPLAY_DDI = 2,
    EB_BACKLIGHT_DSI_DCS = 3,
    EB_BACKLIGHT_PANEL_DRIVER_INTERFACE = 4,
    EB_BACKLIGHT_VESA_EDP_AUX_INTERFACE = 5,
} eb_backlight_type_t;

typedef enum {
    EB_REASON_NONE = 0,
    EB_REASON_PWM_OK,
    EB_REASON_ACPI_OK,
    EB_REASON_PWM_ALL_ONES,
    EB_REASON_PWM_CONTROLLER_INVALID,
    EB_REASON_PWM_DISABLED,
    EB_REASON_PWM_FREQ_ZERO,
    EB_REASON_PWM_FREQ_RANGE,
    EB_REASON_PWM_DUTY_RANGE,
    EB_REASON_PWM_UNKNOWN_DEVICE,
    EB_REASON_PWM_PANEL_NOT_PWM,
    EB_REASON_PWM_VBT_INVALID,
    EB_REASON_PWM_CPU_MODE,
    EB_REASON_PWM_READBACK_MISMATCH,
    EB_REASON_PWM_NOT_VALIDATED,
    EB_REASON_PWM_NO_MMIO,
    EB_REASON_ACPI_BCL_BAD_TYPE,
    EB_REASON_ACPI_BCL_TOO_SHORT,
    EB_REASON_ACPI_BCL_BAD_LEVEL,
    EB_REASON_ACPI_BCL_NO_READABLE_MIN,
    EB_REASON_ACPI_BQC_INVALID,
    EB_REASON_ACPI_BQC_MISSING_WIN8,
    EB_REASON_ACPI_BQC_NOT_CHANGED,
    EB_REASON_ACPI_BCM_FAILED,
    EB_REASON_ACPI_VERIFY_FAILED,
    EB_REASON_ACPI_NO_ADAPTER,
    EB_REASON_ACPI_NO_OUTPUT,
    EB_REASON_ACPI_NOT_VALIDATED,
    EB_REASON_APPLE_DT_OK,
    EB_REASON_APPLE_NO_NODE,
    EB_REASON_APPLE_NO_BRIGHTNESS_PROP,
    EB_REASON_APPLE_BAD_RANGE,
    EB_REASON_APPLE_SMC_MISSING,
    EB_REASON_GMUX_DISCRETE_ACTIVE,
} eb_reason_t;

typedef enum {
    EB_METHOD_NONE = 0,
    EB_METHOD_INTEL = 1,
    EB_METHOD_ACPI = 2,
    EB_METHOD_APPLE_DT = 3,
} eb_method_t;

typedef enum {
    EB_INTEL_FAMILY_NONE = 0,
    EB_INTEL_FAMILY_I9XX,
    EB_INTEL_FAMILY_I965,
    EB_INTEL_FAMILY_VLV,
    EB_INTEL_FAMILY_PCH,
    EB_INTEL_FAMILY_LPT,
    EB_INTEL_FAMILY_SPT,
    EB_INTEL_FAMILY_BXT,
    EB_INTEL_FAMILY_CNP,
} eb_intel_family_t;

static inline uint32_t eb_clamp_level(uint32_t level)
{
    return level > EB_LEVEL_MAX ? EB_LEVEL_MAX : level;
}

static inline uint32_t eb_pwm_min_duty(uint32_t period)
{
    uint32_t min_duty = (period + (EB_PWM_FLOOR_DIVISOR - 1U)) /
                        EB_PWM_FLOOR_DIVISOR;
    if (min_duty == 0)
        min_duty = 1;
    if (period != 0 && min_duty > period)
        min_duty = period;
    return min_duty;
}

static inline uint32_t eb_pwm_duty_for_level(uint32_t level, uint32_t period,
                                             uint32_t min_duty)
{
    uint64_t span;
    uint64_t duty;

    level = eb_clamp_level(level);
    if (period == 0)
        return 0;
    if (min_duty == 0)
        min_duty = 1;
    if (min_duty > period)
        min_duty = period;
    span = (uint64_t)(period - min_duty);
    duty = (uint64_t)min_duty +
           (span * (uint64_t)level + (EB_LEVEL_RANGE / 2U)) / EB_LEVEL_RANGE;
    if (duty > period)
        duty = period;
    if (duty < min_duty)
        duty = min_duty;
    return (uint32_t)duty;
}

static inline uint32_t eb_pwm_level_for_duty(uint32_t duty, uint32_t period,
                                             uint32_t min_duty)
{
    uint64_t span;
    uint64_t num;

    if (period == 0 || min_duty >= period)
        return EB_LEVEL_MIN;
    if (duty <= min_duty)
        return EB_LEVEL_MIN;
    if (duty >= period)
        return EB_LEVEL_MAX;
    span = (uint64_t)(period - min_duty);
    num = (uint64_t)(duty - min_duty) * EB_LEVEL_RANGE;
    return (uint32_t)((num + (span / 2U)) / span);
}

/* ---------------- Intel platform, PCH, VBT and PWM ---------------- */

typedef struct {
    uint8_t display_ver;
    bool has_display;
    bool pnv, i915gm, i945gm, g4x;
    bool vlv, chv, bxt, glk;
    bool haswell, haswell_ult, haswell_ulx;
    bool broadwell, broadwell_ult, broadwell_ulx;
    bool ivybridge;
    bool skylake, kabylake, coffeelake, cometlake, rocketlake;
    bool icelake, elkhartlake, jasperlake, tigerlake;
    bool alderlake_s, alderlake_p, dg1, dg2;
    bool meteorlake, battlemage, lunarlake, pantherlake;
} eb_intel_platform_desc_t;

#include "EdenIntelIds.h"

typedef enum {
    EB_PCH_NOP = -1,
    EB_PCH_NONE = 0,
    EB_PCH_IBX = 1,
    EB_PCH_CPT = 2,
    EB_PCH_LPT_H = 3,
    EB_PCH_LPT_LP = 4,
    EB_PCH_SPT = 5,
    EB_PCH_CNP = 6,
    EB_PCH_ICP = 7,
    EB_PCH_TGP = 8,
    EB_PCH_ADP = 9,
    EB_PCH_DG1 = 1024,
    EB_PCH_DG2 = 1025,
    EB_PCH_MTL = 1026,
    EB_PCH_LNL = 1027,
} eb_intel_pch_t;

#define EB_PCH_IBX_ID 0x3B00U
#define EB_PCH_CPT_ID 0x1C00U
#define EB_PCH_PPT_ID 0x1E00U
#define EB_PCH_LPT_ID 0x8C00U
#define EB_PCH_LPT_LP_ID 0x9C00U
#define EB_PCH_WPT_ID 0x8C80U
#define EB_PCH_WPT_LP_ID 0x9C80U
#define EB_PCH_SPT_ID 0xA100U
#define EB_PCH_SPT_LP_ID 0x9D00U
#define EB_PCH_KBP_ID 0xA280U
#define EB_PCH_CNP_ID 0xA300U
#define EB_PCH_CNP_LP_ID 0x9D80U
#define EB_PCH_CMP_ID 0x0280U
#define EB_PCH_CMP2_ID 0x0680U
#define EB_PCH_CMP_V_ID 0xA380U
#define EB_PCH_ICP_ID 0x3480U
#define EB_PCH_ICP2_ID 0x3880U
#define EB_PCH_MCC_ID 0x4B00U
#define EB_PCH_TGP_ID 0xA080U
#define EB_PCH_TGP2_ID 0x4380U
#define EB_PCH_JSP_ID 0x4D80U
#define EB_PCH_ADP_ID 0x7A80U
#define EB_PCH_ADP2_ID 0x5180U
#define EB_PCH_ADP3_ID 0x7A00U
#define EB_PCH_ADP4_ID 0x5480U
#define EB_PCH_P2X_ID 0x7100U
#define EB_PCH_P3X_ID 0x7000U
#define EB_PCH_QEMU_ID 0x2900U
#define EB_PCH_DEVICE_ID_MASK 0xFF80U

static inline eb_intel_platform_desc_t
eb_intel_platform_desc(eb_platform_t platform)
{
    eb_intel_platform_desc_t d;

    memset(&d, 0, sizeof(d));
    d.has_display = true;
    switch (platform) {
    case EB_PLAT_GEN2:
        d.display_ver = 2;
        break;
    case EB_PLAT_I915G:
        d.display_ver = 3;
        break;
    case EB_PLAT_I915GM:
        d.display_ver = 3;
        d.i915gm = true;
        break;
    case EB_PLAT_I945G:
        d.display_ver = 3;
        break;
    case EB_PLAT_I945GM:
        d.display_ver = 3;
        d.i945gm = true;
        break;
    case EB_PLAT_G33:
        d.display_ver = 3;
        break;
    case EB_PLAT_PNV:
        d.display_ver = 3;
        d.pnv = true;
        break;
    case EB_PLAT_I965:
        d.display_ver = 4;
        break;
    case EB_PLAT_G4X:
        d.display_ver = 4;
        d.g4x = true;
        break;
    case EB_PLAT_ILK:
        d.display_ver = 5;
        break;
    case EB_PLAT_SNB:
        d.display_ver = 6;
        break;
    case EB_PLAT_IVB:
        d.display_ver = 7;
        d.ivybridge = true;
        break;
    case EB_PLAT_HSW:
        d.display_ver = 7;
        d.haswell = true;
        break;
    case EB_PLAT_HSW_ULT:
        d.display_ver = 7;
        d.haswell = true;
        d.haswell_ult = true;
        break;
    case EB_PLAT_HSW_ULX:
        d.display_ver = 7;
        d.haswell = true;
        d.haswell_ult = true;
        d.haswell_ulx = true;
        break;
    case EB_PLAT_VLV:
        d.display_ver = 7;
        d.vlv = true;
        break;
    case EB_PLAT_BDW:
        d.display_ver = 8;
        d.broadwell = true;
        break;
    case EB_PLAT_BDW_ULT:
        d.display_ver = 8;
        d.broadwell = true;
        d.broadwell_ult = true;
        break;
    case EB_PLAT_BDW_ULX:
        d.display_ver = 8;
        d.broadwell = true;
        d.broadwell_ult = true;
        d.broadwell_ulx = true;
        break;
    case EB_PLAT_CHV:
        d.display_ver = 8;
        d.chv = true;
        break;
    case EB_PLAT_SKL:
        d.display_ver = 9;
        d.skylake = true;
        break;
    case EB_PLAT_BXT:
        d.display_ver = 9;
        d.bxt = true;
        break;
    case EB_PLAT_GLK:
        d.display_ver = 10;
        d.glk = true;
        break;
    case EB_PLAT_KBL:
        d.display_ver = 9;
        d.kabylake = true;
        break;
    case EB_PLAT_CFL:
        d.display_ver = 9;
        d.coffeelake = true;
        break;
    case EB_PLAT_CML:
        d.display_ver = 9;
        d.cometlake = true;
        break;
    case EB_PLAT_CNL:
        d.display_ver = 10;
        d.coffeelake = true;
        break;
    case EB_PLAT_ICL:
        d.display_ver = 11;
        d.icelake = true;
        break;
    case EB_PLAT_EHL:
        d.display_ver = 11;
        d.elkhartlake = true;
        break;
    case EB_PLAT_JSL:
        d.display_ver = 11;
        d.jasperlake = true;
        break;
    case EB_PLAT_TGL:
        d.display_ver = 12;
        d.tigerlake = true;
        break;
    case EB_PLAT_RKL:
        d.display_ver = 12;
        d.rocketlake = true;
        break;
    case EB_PLAT_DG1:
        d.display_ver = 12;
        d.dg1 = true;
        break;
    case EB_PLAT_ADLS:
        d.display_ver = 12;
        d.alderlake_s = true;
        break;
    case EB_PLAT_ADLP:
        d.display_ver = 13;
        d.alderlake_p = true;
        break;
    case EB_PLAT_DG2:
        d.display_ver = 13;
        d.dg2 = true;
        break;
    case EB_PLAT_MTL:
        d.display_ver = 14;
        d.meteorlake = true;
        break;
    case EB_PLAT_LNL:
        d.display_ver = 20;
        d.lunarlake = true;
        break;
    case EB_PLAT_BMG:
        d.display_ver = 14;
        d.battlemage = true;
        break;
    case EB_PLAT_PTL:
        d.display_ver = 30;
        d.pantherlake = true;
        break;
    case EB_PLAT_PVC:
        d.has_display = false;
        break;
    case EB_PLAT_UNKNOWN:
    default:
        d.has_display = false;
        break;
    }
    return d;
}

static inline eb_intel_pch_t eb_intel_pch_type_from_id(uint16_t id)
{
    id &= EB_PCH_DEVICE_ID_MASK;
    switch (id) {
    case EB_PCH_IBX_ID:
        return EB_PCH_IBX;
    case EB_PCH_CPT_ID:
    case EB_PCH_PPT_ID:
        return EB_PCH_CPT;
    case EB_PCH_LPT_ID:
    case EB_PCH_WPT_ID:
        return EB_PCH_LPT_H;
    case EB_PCH_LPT_LP_ID:
    case EB_PCH_WPT_LP_ID:
        return EB_PCH_LPT_LP;
    case EB_PCH_SPT_ID:
    case EB_PCH_SPT_LP_ID:
    case EB_PCH_KBP_ID:
    case EB_PCH_CMP_V_ID:
        return EB_PCH_SPT;
    case EB_PCH_CNP_ID:
    case EB_PCH_CNP_LP_ID:
    case EB_PCH_CMP_ID:
    case EB_PCH_CMP2_ID:
        return EB_PCH_CNP;
    case EB_PCH_ICP_ID:
    case EB_PCH_ICP2_ID:
    case EB_PCH_JSP_ID:
        return EB_PCH_ICP;
    case EB_PCH_MCC_ID:
    case EB_PCH_TGP_ID:
    case EB_PCH_TGP2_ID:
        return EB_PCH_TGP;
    case EB_PCH_ADP_ID:
    case EB_PCH_ADP2_ID:
    case EB_PCH_ADP3_ID:
    case EB_PCH_ADP4_ID:
        return EB_PCH_ADP;
    default:
        return EB_PCH_NONE;
    }
}

static inline eb_intel_pch_t
eb_intel_pch_fake_for_south_display(const eb_intel_platform_desc_t *d)
{
    if (!d)
        return EB_PCH_NONE;
    if (d->display_ver >= 20)
        return EB_PCH_LNL;
    if (d->battlemage || d->meteorlake)
        return EB_PCH_MTL;
    if (d->dg2)
        return EB_PCH_DG2;
    if (d->dg1)
        return EB_PCH_DG1;
    return EB_PCH_NONE;
}

static inline eb_intel_pch_t
eb_intel_virt_detect_pch(const eb_intel_platform_desc_t *d)
{
    uint16_t id = 0;

    if (!d)
        return EB_PCH_NONE;
    if (d->alderlake_s || d->alderlake_p)
        id = EB_PCH_ADP_ID;
    else if (d->tigerlake || d->rocketlake)
        id = EB_PCH_TGP_ID;
    else if (d->jasperlake || d->elkhartlake)
        id = EB_PCH_MCC_ID;
    else if (d->icelake)
        id = EB_PCH_ICP_ID;
    else if (d->coffeelake || d->cometlake)
        id = EB_PCH_CNP_ID;
    else if (d->kabylake || d->skylake)
        id = EB_PCH_SPT_ID;
    else if (d->haswell_ult || d->broadwell_ult)
        id = EB_PCH_LPT_LP_ID;
    else if (d->haswell || d->broadwell)
        id = EB_PCH_LPT_ID;
    else if (d->display_ver == 6 || d->ivybridge)
        id = EB_PCH_CPT_ID;
    else if (d->display_ver == 5)
        id = EB_PCH_IBX_ID;
    if (!id)
        return EB_PCH_NONE;
    return eb_intel_pch_type_from_id(id);
}

static inline bool eb_intel_is_virt_pch(uint16_t id, uint16_t svendor,
                                        uint16_t sdevice)
{
    return id == EB_PCH_P2X_ID || id == EB_PCH_P3X_ID ||
           (id == EB_PCH_QEMU_ID && svendor == 0x1AF4U &&
            sdevice == 0x1100U);
}

static inline eb_intel_pch_t eb_intel_pch_detect(
    const eb_intel_platform_desc_t *d, bool isa_present, uint16_t isa_id,
    uint16_t isa_svendor, uint16_t isa_sdevice, bool is_guest)
{
    eb_intel_pch_t pch;
    uint16_t id;

    pch = eb_intel_pch_fake_for_south_display(d);
    if (pch != EB_PCH_NONE)
        return pch;
    if (isa_present) {
        id = isa_id & EB_PCH_DEVICE_ID_MASK;
        pch = eb_intel_pch_type_from_id(id);
        if (pch != EB_PCH_NONE)
            return pch;
        if (eb_intel_is_virt_pch(id, isa_svendor, isa_sdevice))
            return eb_intel_virt_detect_pch(d);
        return EB_PCH_NONE;
    }
    if (is_guest && d && d->has_display)
        return eb_intel_virt_detect_pch(d);
    return EB_PCH_NONE;
}

static inline eb_intel_family_t eb_intel_family_for(
    const eb_intel_platform_desc_t *d, eb_intel_pch_t pch)
{
    if (!d || !d->has_display)
        return EB_INTEL_FAMILY_NONE;
    if (d->glk || d->bxt)
        return EB_INTEL_FAMILY_BXT;
    if ((int)pch >= (int)EB_PCH_CNP)
        return EB_INTEL_FAMILY_CNP;
    if ((int)pch >= (int)EB_PCH_LPT_H) {
        if (pch == EB_PCH_LPT_H || pch == EB_PCH_LPT_LP)
            return EB_INTEL_FAMILY_LPT;
        return EB_INTEL_FAMILY_SPT;
    }
    if (pch != EB_PCH_NONE)
        return EB_INTEL_FAMILY_PCH;
    if (d->vlv || d->chv)
        return EB_INTEL_FAMILY_VLV;
    if (d->display_ver >= 5)
        return EB_INTEL_FAMILY_NONE;
    if (d->display_ver == 4)
        return EB_INTEL_FAMILY_I965;
    return EB_INTEL_FAMILY_I9XX;
}

static inline uint32_t eb_intel_cnp_num_controllers(eb_intel_pch_t pch)
{
    if ((int)pch >= (int)EB_PCH_MTL)
        return 2;
    if ((int)pch >= (int)EB_PCH_DG1)
        return 1;
    if ((int)pch >= (int)EB_PCH_ICP)
        return 2;
    return 1;
}

static inline bool eb_intel_cnp_controller_valid(eb_intel_pch_t pch,
                                                 uint32_t controller,
                                                 uint32_t south_chicken1)
{
    if (controller >= eb_intel_cnp_num_controllers(pch))
        return false;
    if (controller == 1 && (int)pch >= (int)EB_PCH_ICP &&
        (int)pch <= (int)EB_PCH_ADP)
        return (south_chicken1 & EB_ICP_SECOND_PPS_IO_SELECT) != 0;
    return true;
}

static inline uint32_t eb_intel_cnp_controller_for(eb_intel_pch_t pch,
                                                   uint32_t requested,
                                                   uint32_t south_chicken1)
{
    if (!eb_intel_cnp_controller_valid(pch, requested, south_chicken1))
        return 0;
    return requested;
}

typedef struct {
    bool valid;
    bool present;
    uint8_t panel_type;
    uint8_t entry_type;
    uint8_t backlight_type;
    uint8_t controller;
    uint32_t pwm_freq_hz;
    uint32_t min_brightness;
    bool active_low;
} eb_vbt_info_t;

static inline uint16_t eb_read_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static inline uint32_t eb_read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline eb_vbt_info_t eb_vbt_parse(const uint8_t *buf, size_t size)
{
    eb_vbt_info_t info;
    const uint8_t *block40 = NULL;
    const uint8_t *block43 = NULL;
    size_t size40 = 0, size43 = 0;
    uint32_t version, bdb_off, bdb_size, bdb_hdr, total;
    size_t off, end;

    memset(&info, 0, sizeof(info));
    if (!buf || size < 48 || memcmp(buf, "$VBT", 4) != 0)
        return info;
    version = eb_read_le16(buf + 20);
    total = eb_read_le16(buf + 24);
    if (total < 48 || (size_t)total > size)
        return info;
    bdb_off = eb_read_le32(buf + 28);
    if ((size_t)bdb_off + 22 > total)
        return info;
    bdb_hdr = eb_read_le16(buf + bdb_off + 18);
    bdb_size = eb_read_le16(buf + bdb_off + 20);
    if (bdb_hdr < 22 || bdb_size < bdb_hdr ||
        (size_t)bdb_off + bdb_size > total)
        return info;
    off = (size_t)bdb_off + bdb_hdr;
    end = (size_t)bdb_off + bdb_size;
    while (off + 3 <= end) {
        uint8_t id = buf[off];
        uint32_t bsize = eb_read_le16(buf + off + 1);
        const uint8_t *data = buf + off + 3;
        if (id == 53 && off + 8 <= end && buf[off + 3] >= 3)
            bsize = eb_read_le32(buf + off + 4);
        if (off + 3 + bsize > end)
            break;
        if (id == 40) {
            block40 = data;
            size40 = bsize;
        } else if (id == 43) {
            block43 = data;
            size43 = bsize;
        }
        off += 3 + bsize;
    }
    if (!block43 || size43 < 1 + 16 * 6 || block43[0] != 6)
        return info;

    info.valid = true;
    info.panel_type = 0;
    if (block40 && size40 >= 1 && block40[0] <= 0x0F)
        info.panel_type = block40[0];
    {
        size_t eoff = 1 + (size_t)info.panel_type * 6;
        uint8_t flags;
        if (eoff + 6 > size43) {
            info.valid = false;
            return info;
        }
        flags = block43[eoff];
        info.entry_type = flags & 0x03U;
        info.active_low = ((flags & 0x04U) != 0);
        info.pwm_freq_hz = eb_read_le16(block43 + eoff + 1);
        info.min_brightness = block43[eoff + 3];
        info.present = (info.entry_type == 2U);
    }
    info.backlight_type = EB_BACKLIGHT_DISPLAY_DDI;
    info.controller = 0;
    if (info.present && version >= 191) {
        size_t coff = 1 + 16 * 6 + 16 + info.panel_type;
        if (coff < size43) {
            uint8_t method = block43[coff];
            info.backlight_type = method & 0x0FU;
            info.controller = (method >> 4) & 0x0FU;
        }
    }
    if (info.present && version >= 234) {
        size_t loff = 1 + 16 * 6 + 16 + 16 + (size_t)info.panel_type * 4;
        size_t moff = 1 + 16 * 6 + 16 + 16 + 64 + (size_t)info.panel_type * 4;
        size_t poff = 1 + 16 * 6 + 16 + 16 + 64 + 64 + info.panel_type;
        if (moff + 2 <= size43) {
            uint32_t min_level = eb_read_le16(block43 + moff);
            bool scale = false;
            if (version >= 236 && poff < size43)
                scale = block43[poff] == 16;
            else if (loff + 2 <= size43)
                scale = eb_read_le16(block43 + loff) > 255;
            if (scale)
                min_level /= 255;
            if (min_level > 255)
                min_level = 255;
            info.min_brightness = min_level;
        }
    }
    return info;
}

static inline bool eb_vbt_is_pwm(const eb_vbt_info_t *vbt)
{
    return vbt && vbt->valid && vbt->present &&
           vbt->backlight_type == EB_BACKLIGHT_DISPLAY_DDI;
}

typedef struct {
    uint32_t pwm_ctl;
    uint32_t pwm_ctl2;
    uint32_t vlv_ctl[2];
    uint32_t vlv_ctl2[2];
    uint32_t cpu_ctl;
    uint32_t cpu_ctl2;
    uint32_t pch_ctl1;
    uint32_t pch_ctl2;
    uint32_t bxt_ctl[2];
    uint32_t bxt_freq[2];
    uint32_t bxt_duty[2];
    uint32_t south_chicken1;
    uint32_t south_chicken2;
    uint32_t cbr1;
    uint32_t util_pin;
    uint32_t lbpc;
} eb_intel_regs_t;

typedef struct {
    bool valid;
    bool read_regs;
    eb_intel_family_t family;
    uint8_t display_ver;
    uint32_t controller;
    uint32_t pipe;
    uint32_t period;
    uint32_t min_duty;
    uint32_t duty;
    uint32_t level;
    uint32_t lbpc;
    bool active_low;
    bool combination_mode;
    bool alternate_increment;
    bool util_pin_active_low;
    bool pnv;
    eb_reason_t reason;
} eb_intel_info_t;

static inline bool eb_is_all_ones(uint32_t value)
{
    return value == 0xFFFFFFFFU;
}

static inline eb_intel_info_t eb_intel_probe(
    eb_platform_t platform, eb_intel_pch_t pch, const eb_vbt_info_t *vbt,
    uint32_t pipe_hint, const eb_intel_regs_t *regs)
{
    eb_intel_info_t info;
    eb_intel_platform_desc_t d;
    uint32_t period = 0, duty = 0, raw_duty, lbpc = 0;
    bool enabled = false, combo = false, active_low = false;
    bool all_ones = false, cpu_mode = false, uses_gate = false;
    uint32_t c = 0;

    memset(&info, 0, sizeof(info));
    info.reason = EB_REASON_PWM_UNKNOWN_DEVICE;
    if (platform == EB_PLAT_UNKNOWN)
        return info;
    d = eb_intel_platform_desc(platform);
    if (!d.has_display)
        return info;
    info.family = eb_intel_family_for(&d, pch);
    if (info.family == EB_INTEL_FAMILY_NONE) {
        info.reason = EB_REASON_PWM_CONTROLLER_INVALID;
        return info;
    }
    info.display_ver = d.display_ver;
    info.pnv = d.pnv;
    if (!vbt || !vbt->valid) {
        info.reason = EB_REASON_PWM_VBT_INVALID;
        return info;
    }
    if (!eb_vbt_is_pwm(vbt)) {
        info.reason = EB_REASON_PWM_PANEL_NOT_PWM;
        return info;
    }
    if (info.family == EB_INTEL_FAMILY_BXT && vbt->controller > 1) {
        info.reason = EB_REASON_PWM_CONTROLLER_INVALID;
        return info;
    }
    if (!regs)
        return info;
    info.read_regs = true;
    info.reason = EB_REASON_NONE;

    switch (info.family) {
    case EB_INTEL_FAMILY_I9XX:
        if (eb_is_all_ones(regs->pwm_ctl)) {
            all_ones = true;
            break;
        }
        combo = (d.display_ver == 2 || d.i915gm || d.i945gm) &&
                (regs->pwm_ctl & EB_BLC_LEGACY_MODE) != 0;
        active_low = d.pnv && (regs->pwm_ctl & EB_BLC_POLARITY_PNV) != 0;
        period = (regs->pwm_ctl >> 17) & 0x7FFFU;
        if (combo) {
            lbpc = regs->lbpc;
            if (period != 0)
                period *= 0xFFU;
        }
        raw_duty = regs->pwm_ctl & EB_BLC_PWM_CTL2_DUTY_MASK;
        if (d.display_ver < 4)
            raw_duty >>= 1;
        if (combo)
            raw_duty *= lbpc;
        duty = raw_duty;
        enabled = duty != 0;
        break;
    case EB_INTEL_FAMILY_I965:
        if (eb_is_all_ones(regs->pwm_ctl) ||
            eb_is_all_ones(regs->pwm_ctl2)) {
            all_ones = true;
            break;
        }
        combo = (regs->pwm_ctl2 & EB_BLC_COMBINATION_MODE) != 0;
        active_low = (regs->pwm_ctl2 & EB_BLC_POLARITY_I965) != 0;
        enabled = (regs->pwm_ctl2 & EB_BLC_PWM_ENABLE) != 0;
        period = (regs->pwm_ctl >> 16) & 0xFFFFU;
        if (combo) {
            lbpc = regs->lbpc;
            if (period != 0)
                period *= 0xFFU;
        }
        duty = regs->pwm_ctl & EB_BLC_PWM_CTL2_DUTY_MASK;
        if (combo)
            duty *= lbpc;
        break;
    case EB_INTEL_FAMILY_VLV: {
        uint32_t pipe = pipe_hint <= 1 ? pipe_hint : 0;
        if (pipe_hint > 1) {
            for (uint32_t p = 0; p < 2; p++) {
                if (!eb_is_all_ones(regs->vlv_ctl[p]) &&
                    !eb_is_all_ones(regs->vlv_ctl2[p]) &&
                    (regs->vlv_ctl2[p] & EB_BLC_PWM_ENABLE) != 0) {
                    pipe = p;
                    break;
                }
            }
        }
        info.pipe = pipe;
        if (eb_is_all_ones(regs->vlv_ctl[pipe]) ||
            eb_is_all_ones(regs->vlv_ctl2[pipe])) {
            all_ones = true;
            break;
        }
        active_low = (regs->vlv_ctl2[pipe] & EB_BLC_POLARITY_I965) != 0;
        enabled = (regs->vlv_ctl2[pipe] & EB_BLC_PWM_ENABLE) != 0;
        period = (regs->vlv_ctl[pipe] >> 16) & 0xFFFFU;
        duty = regs->vlv_ctl[pipe] & EB_BLC_PWM_CTL2_DUTY_MASK;
        break;
    }
    case EB_INTEL_FAMILY_PCH:
        if (eb_is_all_ones(regs->pch_ctl1) ||
            eb_is_all_ones(regs->pch_ctl2) ||
            eb_is_all_ones(regs->cpu_ctl) ||
            eb_is_all_ones(regs->cpu_ctl2)) {
            all_ones = true;
            break;
        }
        active_low = (regs->pch_ctl1 & EB_BLC_PCH_POLARITY) != 0;
        enabled = (regs->cpu_ctl2 & EB_BLC_PWM_ENABLE) != 0 &&
                  (regs->pch_ctl1 & EB_BLC_PCH_PWM_ENABLE) != 0;
        period = (regs->pch_ctl2 >> 16) & 0xFFFFU;
        duty = regs->cpu_ctl & EB_BLC_PWM_CTL2_DUTY_MASK;
        break;
    case EB_INTEL_FAMILY_LPT:
    case EB_INTEL_FAMILY_SPT:
        if (eb_is_all_ones(regs->pch_ctl1) ||
            eb_is_all_ones(regs->pch_ctl2) ||
            eb_is_all_ones(info.family == EB_INTEL_FAMILY_LPT
                               ? regs->south_chicken2
                               : regs->south_chicken1)) {
            all_ones = true;
            break;
        }
        info.alternate_increment =
            (info.family == EB_INTEL_FAMILY_LPT
                 ? (regs->south_chicken2 & EB_LPT_PWM_GRANULARITY)
                 : (regs->south_chicken1 & EB_SPT_PWM_GRANULARITY)) != 0;
        active_low = (regs->pch_ctl1 & EB_BLC_PCH_POLARITY) != 0;
        enabled = (regs->pch_ctl1 & EB_BLC_PCH_PWM_ENABLE) != 0;
        if (info.family == EB_INTEL_FAMILY_LPT && enabled &&
            !(regs->pch_ctl1 & EB_BLC_PCH_OVERRIDE_ENABLE) &&
            (regs->cpu_ctl2 & EB_BLC_PWM_ENABLE))
            cpu_mode = true;
        period = (regs->pch_ctl2 >> 16) & 0xFFFFU;
        duty = regs->pch_ctl2 & EB_BLC_PWM_CTL2_DUTY_MASK;
        break;
    case EB_INTEL_FAMILY_BXT:
        c = vbt->controller;
        info.controller = c;
        if (eb_is_all_ones(regs->bxt_ctl[c]) ||
            eb_is_all_ones(regs->bxt_freq[c]) ||
            eb_is_all_ones(regs->bxt_duty[c]) ||
            (c == 1 && eb_is_all_ones(regs->util_pin))) {
            all_ones = true;
            break;
        }
        if (c == 1)
            info.util_pin_active_low =
                (regs->util_pin & EB_UTIL_PIN_POLARITY) != 0;
        active_low = (regs->bxt_ctl[c] & EB_BXT_PWM_POLARITY) != 0;
        enabled = (regs->bxt_ctl[c] & EB_BXT_PWM_ENABLE) != 0;
        period = regs->bxt_freq[c];
        duty = regs->bxt_duty[c];
        break;
    case EB_INTEL_FAMILY_CNP:
        c = eb_intel_cnp_controller_for(pch, vbt->controller,
                                        regs->south_chicken1);
        info.controller = c;
        uses_gate = (int)pch >= (int)EB_PCH_ICP &&
                    (int)pch <= (int)EB_PCH_ADP;
        if (eb_is_all_ones(regs->bxt_ctl[c]) ||
            eb_is_all_ones(regs->bxt_freq[c]) ||
            eb_is_all_ones(regs->bxt_duty[c]) ||
            (c == 1 && uses_gate && eb_is_all_ones(regs->south_chicken1))) {
            all_ones = true;
            break;
        }
        active_low = (regs->bxt_ctl[c] & EB_BXT_PWM_POLARITY) != 0;
        enabled = (regs->bxt_ctl[c] & EB_BXT_PWM_ENABLE) != 0;
        period = regs->bxt_freq[c];
        duty = regs->bxt_duty[c];
        info.lbpc = 0;
        (void)lbpc;
        break;
    case EB_INTEL_FAMILY_NONE:
    default:
        info.reason = EB_REASON_PWM_UNKNOWN_DEVICE;
        return info;
    }

    if (all_ones) {
        info.reason = EB_REASON_PWM_ALL_ONES;
        return info;
    }
    if (cpu_mode) {
        info.reason = EB_REASON_PWM_CPU_MODE;
        return info;
    }
    if (!enabled) {
        info.reason = EB_REASON_PWM_DISABLED;
        return info;
    }
    if (period == 0) {
        info.reason = EB_REASON_PWM_FREQ_ZERO;
        return info;
    }
    if (period < EB_PWM_FREQ_MIN || period > EB_PWM_FREQ_MAX) {
        info.reason = EB_REASON_PWM_FREQ_RANGE;
        return info;
    }
    if (duty > period) {
        info.reason = EB_REASON_PWM_DUTY_RANGE;
        return info;
    }
    info.active_low = active_low;
    info.combination_mode = combo;
    info.lbpc = combo ? (lbpc & 0xFFU) : 0;
    info.period = period;
    info.min_duty = eb_pwm_min_duty(period);
    info.duty = duty;
    info.level = eb_pwm_level_for_duty(duty, period, info.min_duty);
    info.valid = true;
    info.reason = EB_REASON_PWM_OK;
    return info;
}

typedef struct {
    bool valid;
    uint32_t field;
    uint32_t mask;
    uint32_t lbpc;
    bool write_lbpc;
    uint32_t raw_duty;
    uint32_t expected_duty;
    uint32_t target_duty;
    eb_reason_t reason;
} eb_intel_write_plan_t;

static inline uint32_t eb_intel_decode_duty(const eb_intel_info_t *info,
                                            uint32_t field, uint32_t lbpc)
{
    uint32_t d;

    if (!info)
        return 0;
    switch (info->family) {
    case EB_INTEL_FAMILY_I9XX:
    case EB_INTEL_FAMILY_I965:
        d = field & EB_BLC_PWM_CTL2_DUTY_MASK;
        if (info->display_ver < 4)
            d >>= 1;
        if (info->combination_mode)
            d *= (lbpc & 0xFFU);
        return d;
    case EB_INTEL_FAMILY_VLV:
    case EB_INTEL_FAMILY_PCH:
    case EB_INTEL_FAMILY_LPT:
    case EB_INTEL_FAMILY_SPT:
        return field & EB_BLC_PWM_CTL2_DUTY_MASK;
    case EB_INTEL_FAMILY_BXT:
    case EB_INTEL_FAMILY_CNP:
        return field;
    default:
        return 0;
    }
}

static inline eb_intel_write_plan_t
eb_intel_plan_duty(const eb_intel_info_t *info, uint32_t level)
{
    eb_intel_write_plan_t p;
    uint32_t target, raw, lbpc, effective;
    bool packed;

    memset(&p, 0, sizeof(p));
    p.reason = EB_REASON_PWM_NOT_VALIDATED;
    if (!info || !info->valid || info->period == 0)
        return p;
    target = eb_pwm_duty_for_level(level, info->period, info->min_duty);
    if (target < info->min_duty)
        target = info->min_duty;
    if (target > info->period)
        target = info->period;
    lbpc = info->lbpc;
    raw = target;
    if (info->combination_mode) {
        lbpc = (uint32_t)(((uint64_t)target * 0xFEU) / info->period + 1U);
        if (lbpc < 1)
            lbpc = 1;
        if (lbpc > 255)
            lbpc = 255;
        raw = target / lbpc;
        effective = raw * lbpc;
        if (effective < info->min_duty) {
            uint32_t bump = (info->min_duty + lbpc - 1U) / lbpc;
            if (bump > raw)
                raw = bump;
            effective = raw * lbpc;
        }
    } else {
        effective = raw;
    }
    if (raw == 0 || effective > info->period) {
        p.reason = EB_REASON_PWM_DUTY_RANGE;
        return p;
    }
    packed = (info->family == EB_INTEL_FAMILY_I9XX ||
              info->family == EB_INTEL_FAMILY_I965);
    if (packed) {
        if (info->display_ver < 4) {
            p.field = raw << 1;
            p.mask = EB_BLC_PWM_CTL2_DUTY_MASK_PNV;
        } else {
            p.field = raw;
            p.mask = EB_BLC_PWM_CTL2_DUTY_MASK;
        }
    } else if (info->family == EB_INTEL_FAMILY_VLV ||
               info->family == EB_INTEL_FAMILY_PCH ||
               info->family == EB_INTEL_FAMILY_LPT ||
               info->family == EB_INTEL_FAMILY_SPT) {
        p.field = raw;
        p.mask = EB_BLC_PWM_CTL2_DUTY_MASK;
    } else {
        p.field = raw;
        p.mask = 0xFFFFFFFFU;
    }
    p.lbpc = info->combination_mode ? lbpc : 0;
    p.write_lbpc = info->combination_mode && lbpc != (info->lbpc & 0xFFU);
    p.raw_duty = raw;
    p.expected_duty = effective;
    p.target_duty = target;
    p.valid = true;
    p.reason = EB_REASON_PWM_OK;
    return p;
}

/* ---------------- ACPI video data model ---------------- */

typedef struct {
    bool valid;
    bool bqc_ok;
    bool has_bqc;
    bool bqc_missing;
    bool bqc_is_index;
    bool bqc_index_from_high;
    bool descending;
    bool duplicates;
    bool missing_presets;
    uint32_t levels[EB_ACPI_MAX_LEVELS];
    size_t count;
    uint32_t min_level;
    uint32_t max_level;
    uint32_t raw_bqc;
    uint32_t current_value;
    uint32_t current_level;
    eb_reason_t reason;
} eb_acpi_info_t;

static inline eb_acpi_info_t eb_acpi_parse_bcl(const int64_t *raw,
                                               size_t raw_count)
{
    eb_acpi_info_t info;
    uint32_t seq[EB_ACPI_MAX_LEVELS];
    size_t seq_count = 0, i, j;
    bool nondec = true, noninc = true;
    size_t start = 0;
    bool descending = false;
    bool duplicates = false;

    memset(&info, 0, sizeof(info));
    if (!raw) {
        info.reason = EB_REASON_ACPI_BCL_BAD_TYPE;
        return info;
    }
    if (raw_count < 2 || raw_count > EB_ACPI_MAX_LEVELS + 2) {
        info.reason = EB_REASON_ACPI_BCL_TOO_SHORT;
        return info;
    }
    for (i = 0; i < raw_count; i++) {
        if (raw[i] < 0 || raw[i] > (int64_t)EB_ACPI_VALUE_MAX) {
            info.reason = EB_REASON_ACPI_BCL_BAD_LEVEL;
            return info;
        }
    }
    for (i = 1; i < raw_count; i++) {
        if (raw[i] < raw[i - 1])
            nondec = false;
        if (raw[i] > raw[i - 1])
            noninc = false;
    }
    if (nondec || noninc || raw_count <= 2) {
        info.missing_presets = true;
        start = 0;
    } else {
        info.missing_presets = false;
        start = 2;
        if (raw_count - start < 2) {
            info.reason = EB_REASON_ACPI_BCL_TOO_SHORT;
            return info;
        }
    }
    seq_count = raw_count - start;
    for (i = 0; i < seq_count; i++)
        seq[i] = (uint32_t)raw[start + i];

    descending = seq_count >= 2 && seq[0] > seq[seq_count - 1];
    for (i = 1; i < seq_count; i++) {
        uint32_t v = seq[i];
        j = i;
        while (j > 0 && seq[j - 1] > v) {
            seq[j] = seq[j - 1];
            j--;
        }
        seq[j] = v;
    }
    {
        size_t out = 0;
        for (i = 0; i < seq_count; i++) {
            if (out > 0 && seq[i] == seq[out - 1]) {
                duplicates = true;
                continue;
            }
            info.levels[out++] = seq[i];
        }
        info.count = out;
    }
    info.descending = descending;
    info.duplicates = duplicates;
    if (info.count < 2) {
        if (info.count == 1 && info.levels[0] == 0)
            info.reason = EB_REASON_ACPI_BCL_NO_READABLE_MIN;
        else
            info.reason = EB_REASON_ACPI_BCL_TOO_SHORT;
        return info;
    }
    info.max_level = info.levels[info.count - 1];
    info.min_level = info.max_level;
    for (i = 0; i < info.count; i++) {
        if (info.levels[i] == 0)
            continue;
        if (info.levels[i] < info.min_level)
            info.min_level = info.levels[i];
    }
    if (info.min_level == 0 || info.min_level >= info.max_level) {
        info.reason = EB_REASON_ACPI_BCL_NO_READABLE_MIN;
        return info;
    }
    info.valid = true;
    info.reason = EB_REASON_ACPI_OK;
    return info;
}

static inline uint32_t eb_acpi_snap(const eb_acpi_info_t *info, uint32_t value)
{
    if (!info || !info->valid || info->count == 0)
        return 0;
    if (value <= info->levels[0])
        return info->levels[0];
    for (size_t i = 0; i + 1 < info->count; i++) {
        uint32_t lo = info->levels[i];
        uint32_t hi = info->levels[i + 1];
        uint32_t mid = lo + (hi - lo) / 2U;
        if (value <= mid)
            return lo;
        if (value <= hi)
            return hi;
    }
    return info->levels[info->count - 1];
}

static inline uint32_t eb_acpi_value_to_level(const eb_acpi_info_t *info,
                                              uint32_t value)
{
    uint64_t scaled;

    if (!info || !info->valid)
        return EB_LEVEL_MIN;
    if (value <= info->min_level)
        return EB_LEVEL_MIN;
    if (value >= info->max_level)
        return EB_LEVEL_MAX;
    scaled = (uint64_t)(value - info->min_level) * EB_LEVEL_RANGE;
    scaled += (info->max_level - info->min_level) / 2U;
    return (uint32_t)(scaled / (info->max_level - info->min_level));
}

static inline uint32_t eb_acpi_level_to_value(const eb_acpi_info_t *info,
                                              uint32_t level)
{
    uint32_t target;

    level = eb_clamp_level(level);
    if (!info || !info->valid)
        return 0;
    target = info->min_level +
             ((info->max_level - info->min_level) * level +
              (EB_LEVEL_RANGE / 2U)) /
                 EB_LEVEL_RANGE;
    if (target < info->min_level)
        target = info->min_level;
    if (target > info->max_level)
        target = info->max_level;
    return eb_acpi_snap(info, target);
}

static inline uint32_t eb_acpi_clamp_value(const eb_acpi_info_t *info,
                                           uint32_t value)
{
    if (!info || !info->valid)
        return 0;
    if (value < info->min_level)
        value = info->min_level;
    if (value > info->max_level)
        value = info->max_level;
    return value;
}

static inline bool eb_acpi_level_supported(const eb_acpi_info_t *info,
                                           uint32_t value)
{
    if (!info)
        return false;
    for (size_t i = 0; i < info->count; i++) {
        if (info->levels[i] == value)
            return true;
    }
    return false;
}

/*
 * Resolve a raw _BQC/_BCQ value to a brightness value.  Firmware either
 * returns a value from _BCL or an index into the supported levels.  An index
 * follows the firmware's _BCL order, so a descending _BCL counts from the
 * bright end and an ascending _BCL from the dark end ("from either end").
 */
static inline eb_reason_t
eb_acpi_resolve_bqc_raw(const eb_acpi_info_t *info, uint32_t raw,
                        uint32_t *out_value, bool *out_is_index,
                        bool *out_from_high)
{
    uint32_t value;
    bool is_index = false, from_high = false;

    if (!info || !info->valid)
        return EB_REASON_ACPI_BQC_INVALID;
    if (out_is_index)
        *out_is_index = false;
    if (out_from_high)
        *out_from_high = false;
    if (eb_acpi_level_supported(info, raw)) {
        value = raw;
    } else if (raw < info->count) {
        size_t idx = raw;
        if (info->descending) {
            idx = info->count - 1 - idx;
            from_high = true;
        }
        value = info->levels[idx];
        is_index = true;
    } else if (raw <= info->max_level) {
        value = raw;
    } else {
        return EB_REASON_ACPI_BQC_INVALID;
    }
    if (out_value)
        *out_value = value;
    if (out_is_index)
        *out_is_index = is_index;
    if (out_from_high)
        *out_from_high = from_high;
    return EB_REASON_ACPI_OK;
}

static inline eb_reason_t
eb_acpi_resolve_bqc(const eb_acpi_info_t *info, uint32_t raw,
                    uint32_t *out_value, bool *out_is_index,
                    bool *out_from_high)
{
    uint32_t value = 0;
    eb_reason_t r = eb_acpi_resolve_bqc_raw(info, raw, &value, out_is_index,
                                            out_from_high);
    if (r != EB_REASON_ACPI_OK)
        return r;
    if (out_value)
        *out_value = eb_acpi_clamp_value(info, value);
    return EB_REASON_ACPI_OK;
}

static inline bool eb_acpi_bqc_below_min(const eb_acpi_info_t *info,
                                         uint32_t raw)
{
    uint32_t value = 0;
    if (eb_acpi_resolve_bqc_raw(info, raw, &value, NULL, NULL) !=
        EB_REASON_ACPI_OK)
        return false;
    return value < info->min_level;
}

static inline const char *eb_acpi_bqc_name(bool has_bqc, bool has_bcq)
{
    if (has_bqc)
        return "_BQC";
    if (has_bcq)
        return "_BCQ";
    return NULL;
}

static inline bool eb_acpi_apply_bqc(eb_acpi_info_t *info, bool has_bqc,
                                     uint32_t raw_bqc, bool win8_plus)
{
    uint32_t value = 0;
    bool is_index = false, from_high = false;
    eb_reason_t r;

    if (!info || !info->valid)
        return false;
    info->has_bqc = has_bqc;
    info->bqc_missing = !has_bqc;
    info->bqc_ok = false;
    info->raw_bqc = raw_bqc;
    if (!has_bqc) {
        if (win8_plus) {
            info->reason = EB_REASON_ACPI_BQC_MISSING_WIN8;
            return false;
        }
        info->current_value = info->max_level;
        info->current_level = EB_LEVEL_MAX;
        info->raw_bqc = info->max_level;
        info->bqc_ok = true;
        info->reason = EB_REASON_ACPI_OK;
        return true;
    }
    r = eb_acpi_resolve_bqc(info, raw_bqc, &value, &is_index, &from_high);
    if (r != EB_REASON_ACPI_OK) {
        info->reason = r;
        return false;
    }
    info->current_value = value;
    info->current_level = eb_acpi_value_to_level(info, value);
    info->bqc_is_index = is_index;
    info->bqc_index_from_high = from_high;
    info->bqc_ok = true;
    info->reason = EB_REASON_ACPI_OK;
    return true;
}

static inline void eb_acpi_set_bqc(eb_acpi_info_t *info, uint32_t value)
{
    if (!info || !info->valid)
        return;
    info->raw_bqc = value;
    info->current_value = eb_acpi_clamp_value(info, value);
    info->current_level = eb_acpi_value_to_level(info, info->current_value);
}

static inline bool eb_acpi_probe_plan(const eb_acpi_info_t *info,
                                      uint32_t *out_old_value,
                                      uint32_t *out_probe_value)
{
    uint32_t old_value;

    if (!info || !info->valid || !info->has_bqc || !info->bqc_ok)
        return false;
    old_value = eb_acpi_snap(info, eb_acpi_clamp_value(info, info->current_value));
    if (old_value < info->min_level)
        old_value = info->min_level;
    if (!out_old_value || !out_probe_value)
        return false;
    *out_old_value = old_value;
    *out_probe_value =
        (old_value == info->max_level) ? info->min_level : info->max_level;
    return *out_probe_value != old_value;
}

static inline bool eb_acpi_verify_value(const eb_acpi_info_t *info,
                                        uint32_t raw, uint32_t expected)
{
    uint32_t value = 0;
    eb_reason_t r = eb_acpi_resolve_bqc_raw(info, raw, &value, NULL, NULL);
    if (r != EB_REASON_ACPI_OK)
        return false;
    if (value < info->min_level || value > info->max_level)
        return false;
    return eb_acpi_snap(info, value) == expected;
}

static inline int eb_acpi_adr_rank(uint32_t adr, bool active)
{
    if ((adr & 0xFFFFU) == 0x0110U)
        return active ? 400 : 300;
    if ((adr & 0x0F00U) == 0x0400U)
        return active ? 350 : 250;
    return 0;
}

typedef struct {
    uint32_t adapter_index;
    uint32_t adr;
    bool active;
    bool has_bcl;
    bool has_bcm;
    bool in_dod; /* matches a _DOD entry */
} eb_acpi_candidate_t;

static inline int eb_acpi_candidate_score(const eb_acpi_candidate_t *c)
{
    int rank;

    if (!c || !c->has_bcl || !c->has_bcm)
        return 0;
    rank = eb_acpi_adr_rank(c->adr, c->active);
    if (rank == 0)
        return 0;
    if (c->in_dod)
        rank += 20;
    return rank;
}

/*
 * Pick one built-in panel output across every ACPI display adapter.  Returns -1
 * when all outputs are external or unusable.  Used to keep a two-GPU machine
 * on exactly one backlight.
 */
static inline int eb_acpi_pick_output(const eb_acpi_candidate_t *candidates,
                                      size_t count)
{
    int best = -1;
    int best_score = 0;

    if (!candidates)
        return -1;
    for (size_t i = 0; i < count; i++) {
        int score = eb_acpi_candidate_score(&candidates[i]);
        if (score > best_score) {
            best_score = score;
            best = (int)i;
        }
    }
    return best;
}

/* ---------------- Event dedupe and method choice ---------------- */

typedef enum {
    EB_EVENT_SOURCE_NONE = 0,
    EB_EVENT_SOURCE_HID = 1,
    EB_EVENT_SOURCE_ACPI = 2,
} eb_event_source_t;

typedef struct {
    bool has_last;
    eb_event_source_t source;
    int direction;
    uint64_t last_ms;
} eb_event_state_t;

static inline void eb_event_record(eb_event_state_t *state,
                                   eb_event_source_t source, int direction,
                                   uint64_t now_ms)
{
    if (!state)
        return;
    state->has_last = true;
    state->source = source;
    state->direction = direction;
    state->last_ms = now_ms;
}

static inline bool eb_event_accept(eb_event_state_t *state,
                                   eb_event_source_t source, int direction,
                                   uint64_t now_ms)
{
    if (!state)
        return false;
    if (direction != 0 && state->has_last &&
        state->direction == direction && state->source != source &&
        source != EB_EVENT_SOURCE_NONE &&
        state->source != EB_EVENT_SOURCE_NONE && now_ms >= state->last_ms &&
        now_ms - state->last_ms <= EB_EVENT_DEDUPE_MS)
        return false;
    eb_event_record(state, source, direction, now_ms);
    return true;
}

static inline bool eb_hw_level_differs(uint32_t hardware_level,
                                       uint32_t cached_level)
{
    return hardware_level != cached_level;
}

static inline bool eb_defer_to_intel(uint32_t vendor_id,
                                     bool intel_display_present)
{
    return vendor_id != EB_PCI_VENDOR_INTEL && intel_display_present;
}

static inline eb_method_t eb_choose_method(bool intel_valid, bool acpi_valid,
                                           eb_reason_t *reason)
{
    if (intel_valid) {
        if (reason)
            *reason = EB_REASON_PWM_OK;
        return EB_METHOD_INTEL;
    }
    if (acpi_valid) {
        if (reason)
            *reason = EB_REASON_ACPI_OK;
        return EB_METHOD_ACPI;
    }
    if (reason)
        *reason = EB_REASON_NONE;
    return EB_METHOD_NONE;
}

/* -------------------------------------------------------------------------
 * Clean-room Apple MacBook backlight & gmux discovery helpers (MPL-2.0).
 * References: OpenBSD aplsmc / DT conventions, FreeBSD / coreboot APP000B
 * gmux documentation, and public Aurora/Asahi Apple Silicon protocol notes.
 * Zero GPL code copied.
 * ------------------------------------------------------------------------- */

#define EB_APPLE_SMC_KEY_BKLT 0x424B4C54U /* 'BKLT' display backlight */
#define EB_APPLE_SMC_KEY_BLVL 0x626C766CU /* 'blvl' display backlight level */
#define EB_APPLE_SMC_KEY_LKSB 0x4C4B5342U /* 'LKSB' keyboard backlight */
#define EB_APPLE_LKSB_MAX 0x0FFFU
#define EB_APPLE_MAX_BRIGHTNESS 0x00FFFFFFU
#define EB_APPLE_GMUX_HID "APP000B"

typedef enum {
    EB_APPLE_COMPAT_NONE = 0,
    EB_APPLE_COMPAT_BACKLIGHT = 1,
    EB_APPLE_COMPAT_DISP0 = 2,
    EB_APPLE_COMPAT_DCP = 3,
    EB_APPLE_COMPAT_SMC = 4,
    EB_APPLE_COMPAT_CROSSBAR = 5,
} eb_apple_compat_kind_t;

typedef struct {
    bool present;
    uint32_t version_major;
    uint32_t version_minor;
    uint32_t max_brightness;
    uint32_t switch_display; /* 0 = discrete GPU active, 1 = integrated GPU active */
    bool owns_backlight;
} eb_gmux_info_t;

typedef struct {
    bool valid;
    eb_apple_compat_kind_t kind;
    bool has_smc;
    bool has_brightness_prop;
    uint32_t min_raw;
    uint32_t max_raw;
    uint32_t floor_raw;
    uint32_t current_raw;
} eb_apple_dt_info_t;

/* Match DeviceTree "compatible" strings used by Apple Silicon MacBooks. */
static inline eb_apple_compat_kind_t eb_apple_match_compatible(const char *compat)
{
    if (!compat || !compat[0])
        return EB_APPLE_COMPAT_NONE;
    if (strcmp(compat, "apple,backlight") == 0)
        return EB_APPLE_COMPAT_BACKLIGHT;
    if (strcmp(compat, "apple,disp0") == 0 ||
        strcmp(compat, "apple,m1-disp0") == 0)
        return EB_APPLE_COMPAT_DISP0;
    if (strcmp(compat, "apple,dcp") == 0 ||
        strcmp(compat, "apple,t8103-dcp") == 0 ||
        strcmp(compat, "apple,t8112-dcp") == 0 ||
        strcmp(compat, "apple,t8122-dcp") == 0 ||
        strcmp(compat, "apple,t6000-dcp") == 0 ||
        strcmp(compat, "apple,t6020-dcp") == 0)
        return EB_APPLE_COMPAT_DCP;
    if (strcmp(compat, "apple,smc") == 0)
        return EB_APPLE_COMPAT_SMC;
    if (strcmp(compat, "apple,display-crossbar") == 0)
        return EB_APPLE_COMPAT_CROSSBAR;
    return EB_APPLE_COMPAT_NONE;
}

/* Determine whether an Intel MacBook APP000B gmux blocks direct Intel iGPU PWM writes. */
static inline bool eb_gmux_blocks_intel_pwm(const eb_gmux_info_t *gmux,
                                            eb_reason_t *reason)
{
    if (!gmux || !gmux->present)
        return false;
    /* Discrete GPU muxed to the internal panel or gmux directly owning backlight. */
    if (gmux->owns_backlight || gmux->switch_display == 0U) {
        if (reason)
            *reason = EB_REASON_GMUX_DISCRETE_ACTIVE;
        return true;
    }
    return false;
}

static inline bool eb_apple_dt_validate(const eb_apple_dt_info_t *raw,
                                        eb_apple_dt_info_t *out,
                                        eb_reason_t *reason)
{
    if (!raw || !out)
        return false;
    memset(out, 0, sizeof(*out));
    if (raw->kind == EB_APPLE_COMPAT_NONE) {
        if (reason)
            *reason = EB_REASON_APPLE_NO_NODE;
        return false;
    }
    if (!raw->has_brightness_prop) {
        if (reason)
            *reason = EB_REASON_APPLE_NO_BRIGHTNESS_PROP;
        return false;
    }
    if (raw->max_raw == 0U || raw->max_raw > EB_APPLE_MAX_BRIGHTNESS ||
        raw->min_raw >= raw->max_raw) {
        if (reason)
            *reason = EB_REASON_APPLE_BAD_RANGE;
        return false;
    }
    if (raw->kind == EB_APPLE_COMPAT_DCP && !raw->has_smc) {
        /* DCP panel brightness still requires SMC/DCP endpoint on Apple Silicon. */
        if (reason)
            *reason = EB_REASON_APPLE_SMC_MISSING;
        return false;
    }
    *out = *raw;
    if (out->min_raw == 0U) {
        uint64_t f = ((uint64_t)out->max_raw + (EB_PWM_FLOOR_DIVISOR - 1U)) /
                     EB_PWM_FLOOR_DIVISOR;
        out->floor_raw = (f > 0U) ? (uint32_t)f : 1U;
    } else {
        out->floor_raw = out->min_raw;
    }
    if (out->floor_raw > out->max_raw)
        out->floor_raw = out->max_raw;
    if (out->current_raw < out->floor_raw)
        out->current_raw = out->floor_raw;
    if (out->current_raw > out->max_raw)
        out->current_raw = out->max_raw;
    out->valid = true;
    if (reason)
        *reason = EB_REASON_APPLE_DT_OK;
    return true;
}

static inline uint32_t eb_apple_level_to_raw(const eb_apple_dt_info_t *info,
                                             uint32_t level)
{
    uint32_t clamped = eb_clamp_level(level);
    if (!info || !info->valid || info->max_raw <= info->floor_raw)
        return 0U;
    uint64_t span = (uint64_t)(info->max_raw - info->floor_raw);
    uint64_t scaled = (span * (uint64_t)clamped + (EB_LEVEL_MAX / 2U)) /
                      EB_LEVEL_MAX;
    uint32_t raw = info->floor_raw + (uint32_t)scaled;
    return raw > info->max_raw ? info->max_raw : raw;
}

static inline uint32_t eb_apple_raw_to_level(const eb_apple_dt_info_t *info,
                                             uint32_t raw)
{
    if (!info || !info->valid || info->max_raw <= info->floor_raw)
        return 0U;
    if (raw <= info->floor_raw)
        return EB_LEVEL_MIN;
    if (raw >= info->max_raw)
        return EB_LEVEL_MAX;
    uint64_t span = (uint64_t)(info->max_raw - info->floor_raw);
    uint64_t off = (uint64_t)(raw - info->floor_raw);
    uint32_t level = (uint32_t)((off * EB_LEVEL_MAX + (span / 2U)) / span);
    return eb_clamp_level(level);
}

/* Encode/decode SMC 'LKSB' keyboard backlight (big-endian u16 in 0..0x0FFF). */
static inline void eb_apple_smc_encode_lksb(uint32_t level, uint8_t out_bytes[2])
{
    if (!out_bytes)
        return;
    uint32_t clamped = eb_clamp_level(level);
    uint16_t raw = (uint16_t)(((uint64_t)EB_APPLE_LKSB_MAX * clamped +
                               (EB_LEVEL_MAX / 2U)) /
                              EB_LEVEL_MAX);
    out_bytes[0] = (uint8_t)((raw >> 8) & 0xFFU);
    out_bytes[1] = (uint8_t)(raw & 0xFFU);
}

static inline uint32_t eb_apple_smc_decode_lksb(const uint8_t in_bytes[2])
{
    if (!in_bytes)
        return 0U;
    uint16_t raw = (uint16_t)(((uint16_t)in_bytes[0] << 8) | in_bytes[1]);
    if (raw > EB_APPLE_LKSB_MAX)
        raw = EB_APPLE_LKSB_MAX;
    return eb_clamp_level((uint32_t)(((uint64_t)raw * EB_LEVEL_MAX +
                                      (EB_APPLE_LKSB_MAX / 2U)) /
                                     EB_APPLE_LKSB_MAX));
}

/* Extended method selector supporting gmux safety deferral and Apple Silicon DT. */
static inline eb_method_t eb_choose_method_ext(bool intel_valid, bool acpi_valid,
                                               bool apple_dt_valid,
                                               bool gmux_blocks_intel,
                                               eb_reason_t *reason)
{
    if (apple_dt_valid) {
        if (reason)
            *reason = EB_REASON_APPLE_DT_OK;
        return EB_METHOD_APPLE_DT;
    }
    if (intel_valid && !gmux_blocks_intel) {
        if (reason)
            *reason = EB_REASON_PWM_OK;
        return EB_METHOD_INTEL;
    }
    if (acpi_valid) {
        if (reason)
            *reason = EB_REASON_ACPI_OK;
        return EB_METHOD_ACPI;
    }
    if (intel_valid && gmux_blocks_intel) {
        if (reason)
            *reason = EB_REASON_GMUX_DISCRETE_ACTIVE;
        return EB_METHOD_NONE;
    }
    if (reason)
        *reason = EB_REASON_NONE;
    return EB_METHOD_NONE;
}

static inline const char *eb_reason_string(eb_reason_t reason)
{
    switch (reason) {
    case EB_REASON_PWM_OK:
        return "pwm-registers-valid";
    case EB_REASON_ACPI_OK:
        return "acpi-bcl-valid";
    case EB_REASON_PWM_ALL_ONES:
        return "pwm-register-all-ones";
    case EB_REASON_PWM_CONTROLLER_INVALID:
        return "pwm-controller-invalid";
    case EB_REASON_PWM_DISABLED:
        return "pwm-disabled";
    case EB_REASON_PWM_FREQ_ZERO:
        return "pwm-freq-zero";
    case EB_REASON_PWM_FREQ_RANGE:
        return "pwm-freq-out-of-range";
    case EB_REASON_PWM_DUTY_RANGE:
        return "pwm-duty-out-of-range";
    case EB_REASON_PWM_UNKNOWN_DEVICE:
        return "pwm-unknown-intel-device";
    case EB_REASON_PWM_PANEL_NOT_PWM:
        return "pwm-panel-not-pwm";
    case EB_REASON_PWM_VBT_INVALID:
        return "pwm-vbt-invalid";
    case EB_REASON_PWM_CPU_MODE:
        return "pwm-cpu-override-mode";
    case EB_REASON_PWM_READBACK_MISMATCH:
        return "pwm-readback-mismatch";
    case EB_REASON_PWM_NOT_VALIDATED:
        return "pwm-not-validated";
    case EB_REASON_PWM_NO_MMIO:
        return "pwm-mmio-unavailable";
    case EB_REASON_ACPI_BCL_BAD_TYPE:
        return "acpi-bcl-bad-type";
    case EB_REASON_ACPI_BCL_TOO_SHORT:
        return "acpi-bcl-too-short";
    case EB_REASON_ACPI_BCL_BAD_LEVEL:
        return "acpi-bcl-level-invalid";
    case EB_REASON_ACPI_BCL_NO_READABLE_MIN:
        return "acpi-bcl-no-readable-minimum";
    case EB_REASON_ACPI_BQC_INVALID:
        return "acpi-bqc-invalid";
    case EB_REASON_ACPI_BQC_MISSING_WIN8:
        return "acpi-bqc-missing-win8";
    case EB_REASON_ACPI_BQC_NOT_CHANGED:
        return "acpi-bqc-not-changed";
    case EB_REASON_ACPI_BCM_FAILED:
        return "acpi-bcm-failed";
    case EB_REASON_ACPI_VERIFY_FAILED:
        return "acpi-verify-failed";
    case EB_REASON_ACPI_NO_ADAPTER:
        return "acpi-no-display-adapter";
    case EB_REASON_ACPI_NO_OUTPUT:
        return "acpi-no-internal-output";
    case EB_REASON_ACPI_NOT_VALIDATED:
        return "acpi-not-validated";
    case EB_REASON_APPLE_DT_OK:
        return "apple-dt-valid";
    case EB_REASON_APPLE_NO_NODE:
        return "apple-dt-node-missing";
    case EB_REASON_APPLE_NO_BRIGHTNESS_PROP:
        return "apple-dt-brightness-prop-missing";
    case EB_REASON_APPLE_BAD_RANGE:
        return "apple-dt-brightness-range-invalid";
    case EB_REASON_APPLE_SMC_MISSING:
        return "apple-smc-missing";
    case EB_REASON_GMUX_DISCRETE_ACTIVE:
        return "intel-gmux-discrete-or-owner";
    case EB_REASON_NONE:
    default:
        return "none";
    }
}

#endif /* _EDEN_BACKLIGHT_LOGIC_H */
