/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: EdenOS Project
 * Contributor email: dev@edenos.org
 * Year: 2026
 *
 * EdenIntelBacklightLogic.h - pure level maths and runtime method selection
 * for EdenIntelBacklight (Ice Lake 8086:8A56 laptop backlight, issue #415).
 *
 * Ported hardware definitions and sequencing rules:
 *   - upstream-src/drm-kmod/drivers/gpu/drm/i915/display/intel_backlight_regs.h
 *     (MIT, Intel i915 BXT/CNP/ICP PWM register offsets and bits)
 *   - upstream-src/drm-kmod/drivers/gpu/drm/i915/display/intel_backlight.c
 *     (MIT, CNP controller validity, frequency preservation, PWM level scaling)
 *   - OpenBSD sys/dev/acpi/acpivout.c rev 1.26 (ISC, _BCL skip/sort,
 *     _BQC clamp, _BCM nearest-level selection, notify 0x85..0x89)
 *   - FreeBSD sys/dev/acpica/acpi_video.c (BSD-2-Clause, _BCL validation,
 *     minimum non-zero brightness level, video notify handling)
 *
 * No IOKit dependencies: included by the kext and the host unit test.
 */

#ifndef _EDEN_INTEL_BACKLIGHT_LOGIC_H
#define _EDEN_INTEL_BACKLIGHT_LOGIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EIB_PCI_VENDOR_INTEL 0x8086U
#define EIB_PCI_DEVICE_ICE_LAKE_GPU 0x8A56U
#define EIB_PCI_MATCH_VALUE ((EIB_PCI_DEVICE_ICE_LAKE_GPU << 16) | EIB_PCI_VENDOR_INTEL)

/* BXT/CNP/ICP backlight PWM registers (intel_backlight_regs.h:87-103). */
#define EIB_REG_SOUTH_CHICKEN1 0x000C2000U
#define EIB_ICP_SECOND_PPS_IO_SELECT (1U << 2)

#define EIB_REG_BXT_BLC_PWM_CTL0 0x000C8250U
#define EIB_REG_BXT_BLC_PWM_FREQ0 0x000C8254U
#define EIB_REG_BXT_BLC_PWM_DUTY0 0x000C8258U
#define EIB_REG_BXT_BLC_PWM_CTL1 0x000C8350U
#define EIB_REG_BXT_BLC_PWM_FREQ1 0x000C8354U
#define EIB_REG_BXT_BLC_PWM_DUTY1 0x000C8358U

#define EIB_BXT_BLC_PWM_ENABLE (1U << 31)
#define EIB_BXT_BLC_PWM_POLARITY (1U << 29)

/* Logical brightness range exposed through IOGraphics' brightness parameter. */
#define EIB_LEVEL_MIN 0U
#define EIB_LEVEL_MAX 100U
#define EIB_LEVEL_RANGE (EIB_LEVEL_MAX - EIB_LEVEL_MIN)
#define EIB_KEY_STEPS 16U
#define EIB_KEY_STEP_LAST (EIB_KEY_STEPS - 1U)

/* Physical panel floor: the lowest logical level is never a dark panel. */
#define EIB_PWM_MIN_DUTY_DIVISOR 20U /* 5% of firmware PWM period, ceil */

/* Reject implausible firmware state instead of writing a register. */
#define EIB_PWM_FREQ_MIN 1000U
#define EIB_PWM_FREQ_MAX 0x00FFFFFFU

/* ACPI video notify codes (OpenBSD acpivout.c, FreeBSD acpi_video.c). */
#define EIB_NOTIFY_BRIGHTNESS_CYCLE 0x85U
#define EIB_NOTIFY_BRIGHTNESS_UP 0x86U
#define EIB_NOTIFY_BRIGHTNESS_DOWN 0x87U
#define EIB_NOTIFY_BRIGHTNESS_ZERO 0x88U
#define EIB_NOTIFY_DISPLAY_OFF 0x89U

/* ACPI _BCL presets occupy the first two package entries (ACPI spec B.6.2). */
#define EIB_BCL_PRESET_COUNT 2U
#define EIB_ACPI_MAX_LEVELS 128U

/* Hardware _BCL levels are not necessarily on the 0..100 logical scale. */
#define EIB_ACPI_VALUE_MAX 0xFFFFU

typedef enum {
    EIB_METHOD_NONE = 0,
    EIB_METHOD_PWM = 1,
    EIB_METHOD_ACPI = 2,
} eib_method_t;

typedef enum {
    EIB_REASON_NONE = 0,
    EIB_REASON_PWM_OK,
    EIB_REASON_ACPI_OK,
    EIB_REASON_PWM_ALL_ONES,
    EIB_REASON_PWM_CONTROLLER_INVALID,
    EIB_REASON_PWM_DISABLED,
    EIB_REASON_PWM_FREQ_ZERO,
    EIB_REASON_PWM_FREQ_RANGE,
    EIB_REASON_PWM_DUTY_RANGE,
    EIB_REASON_ACPI_BCL_BAD_TYPE,
    EIB_REASON_ACPI_BCL_TOO_SHORT,
    EIB_REASON_ACPI_BCL_BAD_LEVEL,
    EIB_REASON_ACPI_BCL_NO_READABLE_MIN,
    EIB_REASON_ACPI_BQC_INVALID,
} eib_reason_t;

typedef struct {
    uint32_t ctl[2];
    uint32_t freq[2];
    uint32_t duty[2];
    uint32_t south_chicken1;
} eib_pwm_regs_t;

typedef struct {
    bool valid;
    int controller;
    uint32_t ctl;
    uint32_t freq;
    uint32_t duty;
    uint32_t min_duty;
    uint32_t level;
    eib_reason_t reason;
} eib_pwm_choice_t;

typedef struct {
    bool valid;
    uint32_t levels[EIB_ACPI_MAX_LEVELS];
    size_t count;
    uint32_t min_level; /* smallest non-zero readable _BCL level */
    uint32_t max_level;
    uint32_t raw_bqc;       /* _BQC exactly as returned by firmware */
    uint32_t current_value; /* clamped _BQC */
    uint32_t current_level; /* 0..100 logical */
    eib_reason_t reason;
} eib_acpi_info_t;

typedef struct {
    eib_method_t method;
    eib_reason_t reason;
    eib_pwm_choice_t pwm;
} eib_choice_t;

static inline uint32_t eib_clamp_level(uint32_t level)
{
    if (level > EIB_LEVEL_MAX)
        return EIB_LEVEL_MAX;
    return level;
}

static inline uint32_t eib_pwm_min_duty(uint32_t freq)
{
    uint32_t min_duty = (freq + (EIB_PWM_MIN_DUTY_DIVISOR - 1U)) / EIB_PWM_MIN_DUTY_DIVISOR;
    if (min_duty == 0)
        min_duty = 1;
    if (min_duty > freq)
        min_duty = freq;
    return min_duty;
}

static inline uint32_t eib_pwm_duty_for_level(uint32_t level, uint32_t freq, uint32_t min_duty)
{
    uint64_t span;
    uint64_t duty;

    level = eib_clamp_level(level);
    if (freq == 0)
        return 0;
    if (min_duty == 0)
        min_duty = 1;
    if (min_duty > freq)
        min_duty = freq;
    span = (uint64_t)(freq - min_duty);
    duty = (uint64_t)min_duty + (span * (uint64_t)level + (EIB_LEVEL_RANGE / 2U)) / EIB_LEVEL_RANGE;
    if (duty > freq)
        duty = freq;
    if (duty < min_duty)
        duty = min_duty;
    return (uint32_t)duty;
}

static inline uint32_t eib_pwm_level_for_duty(uint32_t duty, uint32_t freq, uint32_t min_duty)
{
    uint64_t span;
    uint64_t num;

    if (freq == 0 || min_duty >= freq)
        return EIB_LEVEL_MIN;
    if (duty <= min_duty)
        return EIB_LEVEL_MIN;
    if (duty >= freq)
        return EIB_LEVEL_MAX;
    span = (uint64_t)(freq - min_duty);
    num = (uint64_t)(duty - min_duty) * EIB_LEVEL_RANGE;
    return (uint32_t)((num + (span / 2U)) / span);
}

/* Map 0..100 to the 16 macOS-like keyboard steps (0, 7, 13, ..., 100). */
static inline uint32_t eib_level_to_step(uint32_t level)
{
    uint32_t step;

    level = eib_clamp_level(level);
    step = (level * EIB_KEY_STEP_LAST + (EIB_LEVEL_RANGE / 2U)) / EIB_LEVEL_RANGE;
    if (step > EIB_KEY_STEP_LAST)
        step = EIB_KEY_STEP_LAST;
    return step;
}

static inline uint32_t eib_step_to_level(uint32_t step)
{
    if (step > EIB_KEY_STEP_LAST)
        step = EIB_KEY_STEP_LAST;
    return (step * EIB_LEVEL_RANGE + (EIB_KEY_STEP_LAST / 2U)) / EIB_KEY_STEP_LAST;
}

/*
 * direction > 0 steps up, direction < 0 steps down.  wrap is true only for
 * ACPI 0x85 (brightness cycle); ordinary brightness keys stop at the ends.
 */
static inline uint32_t eib_level_step(uint32_t level, int direction, bool wrap)
{
    uint32_t step = eib_level_to_step(level);

    if (direction > 0) {
        if (step < EIB_KEY_STEP_LAST)
            step++;
        else if (wrap)
            step = 0;
    } else if (direction < 0) {
        if (step > 0)
            step--;
        else if (wrap)
            step = EIB_KEY_STEP_LAST;
    }
    return eib_step_to_level(step);
}

static inline bool eib_controller_valid(uint32_t south_chicken1, int controller)
{
    if (controller == 0)
        return true;
    if (controller == 1)
        return (south_chicken1 & EIB_ICP_SECOND_PPS_IO_SELECT) != 0;
    return false;
}

static inline eib_reason_t eib_validate_pwm_regs(uint32_t ctl, uint32_t freq, uint32_t duty)
{
    if (ctl == 0xFFFFFFFFU || freq == 0xFFFFFFFFU || duty == 0xFFFFFFFFU)
        return EIB_REASON_PWM_ALL_ONES;
    if ((ctl & EIB_BXT_BLC_PWM_ENABLE) == 0)
        return EIB_REASON_PWM_DISABLED;
    if (freq == 0)
        return EIB_REASON_PWM_FREQ_ZERO;
    if (freq < EIB_PWM_FREQ_MIN || freq > EIB_PWM_FREQ_MAX)
        return EIB_REASON_PWM_FREQ_RANGE;
    if (duty > freq)
        return EIB_REASON_PWM_DUTY_RANGE;
    return EIB_REASON_NONE;
}

/*
 * Select BXT/CNP/ICP PWM controller 0 or 1 without writing anything.
 * Controller 1 exists on ICP only when SOUTH_CHICKEN1 selects the second
 * PPS I/O pin (i915 cnp_backlight_controller_is_valid()).
 */
static inline eib_pwm_choice_t eib_select_pwm(const eib_pwm_regs_t *regs)
{
    eib_pwm_choice_t out = {0};
    eib_reason_t first_reason = EIB_REASON_NONE;
    int first_valid = 0;

    out.reason = EIB_REASON_NONE;
    if (!regs)
        return out;

    for (int c = 0; c < 2; c++) {
        eib_reason_t reason;
        uint32_t min_duty;

        if (!eib_controller_valid(regs->south_chicken1, c)) {
            if (c == 0)
                first_reason = EIB_REASON_PWM_CONTROLLER_INVALID;
            continue;
        }
        first_valid = 1;
        reason = eib_validate_pwm_regs(regs->ctl[c], regs->freq[c], regs->duty[c]);
        if (reason == EIB_REASON_NONE) {
            min_duty = eib_pwm_min_duty(regs->freq[c]);
            out.valid = true;
            out.controller = c;
            out.ctl = regs->ctl[c];
            out.freq = regs->freq[c];
            out.duty = regs->duty[c];
            out.min_duty = min_duty;
            out.level = eib_pwm_level_for_duty(regs->duty[c], regs->freq[c], min_duty);
            out.reason = EIB_REASON_PWM_OK;
            return out;
        }
        if (first_reason == EIB_REASON_NONE)
            first_reason = reason;
    }

    if (!first_valid)
        first_reason = EIB_REASON_PWM_CONTROLLER_INVALID;
    out.reason = (first_reason == EIB_REASON_NONE) ? EIB_REASON_PWM_CONTROLLER_INVALID : first_reason;
    return out;
}

static inline void eib_acpi_sort(eib_acpi_info_t *info)
{
    for (size_t i = 1; i < info->count; i++) {
        uint32_t value = info->levels[i];
        size_t j = i;
        while (j > 0 && info->levels[j - 1] > value) {
            info->levels[j] = info->levels[j - 1];
            j--;
        }
        info->levels[j] = value;
    }
}

/*
 * Parse a _BCL package.  Preset entries 0 and 1 are skipped as OpenBSD
 * acpivout_get_bcl() does, then the remaining levels are sorted and the
 * smallest readable (non-zero) level becomes the physical minimum.
 */
static inline eib_acpi_info_t eib_parse_bcl(const int64_t *raw, size_t raw_count)
{
    eib_acpi_info_t info;

    memset(&info, 0, sizeof(info));
    if (!raw) {
        info.reason = EIB_REASON_ACPI_BCL_BAD_TYPE;
        return info;
    }
    if (raw_count <= EIB_BCL_PRESET_COUNT) {
        info.reason = EIB_REASON_ACPI_BCL_TOO_SHORT;
        return info;
    }
    for (size_t i = EIB_BCL_PRESET_COUNT; i < raw_count; i++) {
        if (raw[i] < 0 || raw[i] > (int64_t)EIB_ACPI_VALUE_MAX) {
            info.reason = EIB_REASON_ACPI_BCL_BAD_LEVEL;
            return info;
        }
        if (info.count >= EIB_ACPI_MAX_LEVELS) {
            info.reason = EIB_REASON_ACPI_BCL_BAD_TYPE;
            return info;
        }
        info.levels[info.count++] = (uint32_t)raw[i];
    }
    if (info.count < 2) {
        info.reason = EIB_REASON_ACPI_BCL_TOO_SHORT;
        return info;
    }
    eib_acpi_sort(&info);

    info.max_level = info.levels[info.count - 1];
    info.min_level = info.max_level;
    for (size_t i = 0; i < info.count; i++) {
        if (info.levels[i] == 0)
            continue;
        if (info.levels[i] < info.min_level)
            info.min_level = info.levels[i];
    }
    if (info.min_level == 0 || info.min_level >= info.max_level) {
        info.reason = EIB_REASON_ACPI_BCL_NO_READABLE_MIN;
        return info;
    }
    info.valid = true;
    info.reason = EIB_REASON_ACPI_OK;
    return info;
}

/* OpenBSD acpivout_find_brightness(): nearest allowed _BCL level. */
static inline uint32_t eib_acpi_snap(const eib_acpi_info_t *info, uint32_t value)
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

/* Map a _BQC value into 0..100 while keeping the panel readable. */
static inline uint32_t eib_acpi_value_to_level(const eib_acpi_info_t *info, uint32_t value)
{
    uint64_t scaled;

    if (!info || !info->valid)
        return EIB_LEVEL_MIN;
    if (value <= info->min_level)
        return EIB_LEVEL_MIN;
    if (value >= info->max_level)
        return EIB_LEVEL_MAX;
    scaled = (uint64_t)(value - info->min_level) * EIB_LEVEL_RANGE;
    scaled += (info->max_level - info->min_level) / 2U;
    return (uint32_t)(scaled / (info->max_level - info->min_level));
}

/* Logical 0..100 -> nearest readable _BCL level for _BCM. */
static inline uint32_t eib_acpi_level_to_value(const eib_acpi_info_t *info, uint32_t level)
{
    uint32_t target;

    level = eib_clamp_level(level);
    if (!info || !info->valid)
        return 0;
    target = info->min_level +
             ((info->max_level - info->min_level) * level + (EIB_LEVEL_RANGE / 2U)) / EIB_LEVEL_RANGE;
    if (target < info->min_level)
        target = info->min_level;
    if (target > info->max_level)
        target = info->max_level;
    return eib_acpi_snap(info, target);
}

static inline void eib_acpi_set_bqc(eib_acpi_info_t *info, uint32_t bqc)
{
    if (!info || !info->valid)
        return;
    info->raw_bqc = bqc;
    if (bqc < info->min_level)
        bqc = info->min_level;
    if (bqc > info->max_level)
        bqc = info->max_level;
    info->current_value = bqc;
    info->current_level = eib_acpi_value_to_level(info, bqc);
}

/*
 * Runtime method choice: firmware-configured PCH PWM wins when its registers
 * are sane; otherwise use ACPI video when _BCL is usable; otherwise nothing.
 * The caller must not modify either block when the result is EIB_METHOD_NONE.
 */
static inline eib_choice_t eib_choose_method(const eib_pwm_regs_t *regs, bool have_acpi,
                                             const eib_acpi_info_t *acpi_info)
{
    eib_choice_t out;

    memset(&out, 0, sizeof(out));
    out.pwm = eib_select_pwm(regs);
    if (out.pwm.valid) {
        out.method = EIB_METHOD_PWM;
        out.reason = EIB_REASON_PWM_OK;
        return out;
    }
    if (have_acpi && acpi_info && acpi_info->valid) {
        out.method = EIB_METHOD_ACPI;
        out.reason = EIB_REASON_ACPI_OK;
        return out;
    }
    out.method = EIB_METHOD_NONE;
    if (have_acpi && acpi_info && acpi_info->reason != EIB_REASON_NONE)
        out.reason = acpi_info->reason;
    else
        out.reason = out.pwm.reason;
    if (out.reason == EIB_REASON_NONE)
        out.reason = EIB_REASON_PWM_CONTROLLER_INVALID;
    return out;
}

static inline const char *eib_reason_string(eib_reason_t reason)
{
    switch (reason) {
    case EIB_REASON_PWM_OK:
        return "pwm-registers-valid";
    case EIB_REASON_ACPI_OK:
        return "acpi-bcl-valid";
    case EIB_REASON_PWM_ALL_ONES:
        return "pwm-register-all-ones";
    case EIB_REASON_PWM_CONTROLLER_INVALID:
        return "pwm-controller-invalid";
    case EIB_REASON_PWM_DISABLED:
        return "pwm-disabled";
    case EIB_REASON_PWM_FREQ_ZERO:
        return "pwm-freq-zero";
    case EIB_REASON_PWM_FREQ_RANGE:
        return "pwm-freq-out-of-range";
    case EIB_REASON_PWM_DUTY_RANGE:
        return "pwm-duty-out-of-range";
    case EIB_REASON_ACPI_BCL_BAD_TYPE:
        return "acpi-bcl-bad-type";
    case EIB_REASON_ACPI_BCL_TOO_SHORT:
        return "acpi-bcl-too-short";
    case EIB_REASON_ACPI_BCL_BAD_LEVEL:
        return "acpi-bcl-level-invalid";
    case EIB_REASON_ACPI_BCL_NO_READABLE_MIN:
        return "acpi-bcl-no-readable-minimum";
    case EIB_REASON_ACPI_BQC_INVALID:
        return "acpi-bqc-invalid";
    case EIB_REASON_NONE:
    default:
        return "none";
    }
}

#ifdef __cplusplus
}
#endif

#endif /* _EDEN_INTEL_BACKLIGHT_LOGIC_H */
