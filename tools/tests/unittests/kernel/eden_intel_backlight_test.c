/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit test for EdenBacklightLogic.h: level maths, Intel families,
 * PCH/VBT selection, ACPI _BCL/_BQC handling and Windows 8 proof, method
 * choice, event dedupe and the IOGraphics brightness queue.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../Kernel/Extensions/EdenBacklight/EdenBacklightLogic.h"
#include "../../../../Kernel/Extensions/IOGraphics/IOGraphicsFamily/IOKit/graphics/IOGraphicsBrightness.h"

static int g_checks = 0;
static int g_fails = 0;

static void check(int cond, const char *name) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static void test_pwm_math(void) {
    uint32_t freq = 20000U;
    uint32_t min_duty = eb_pwm_min_duty(freq);
    uint32_t prev = 0;

    check(min_duty == freq / 20U, "pwm_min_duty_is_five_percent");
    check(eb_pwm_duty_for_level(0U, freq, min_duty) == min_duty,
          "pwm_zero_level_uses_readable_floor");
    check(eb_pwm_duty_for_level(100U, freq, min_duty) == freq, "pwm_max_level_uses_full_period");
    check(eb_pwm_duty_for_level(255U, freq, min_duty) == freq, "pwm_level_is_clamped_to_range");
    check(eb_pwm_level_for_duty(min_duty, freq, min_duty) == EB_LEVEL_MIN,
          "pwm_min_duty_reads_as_zero_logical");
    check(eb_pwm_level_for_duty(freq, freq, min_duty) == EB_LEVEL_MAX,
          "pwm_full_duty_reads_as_max_logical");
    check(eb_pwm_min_duty(1U) == 1U, "pwm_tiny_period_stays_nonzero");

    for (uint32_t level = 0; level <= EB_LEVEL_MAX; level++) {
        uint32_t duty = eb_pwm_duty_for_level(level, freq, min_duty);
        uint32_t back = eb_pwm_level_for_duty(duty, freq, min_duty);
        int delta = (int)back - (int)level;
        if (duty < min_duty || duty > freq || duty < prev)
            check(0, "pwm_duty_monotonic_and_bounded");
        if (delta < -1 || delta > 1)
            check(0, "pwm_level_roundtrip_within_one");
        prev = duty;
    }
    check(prev == freq, "pwm_duty_loop_reaches_full_period");
}

static void test_key_steps(void) {
    int32_t min = (int32_t)EB_LEVEL_MIN;
    int32_t max = (int32_t)EB_LEVEL_MAX;
    int32_t prev = min;
    int32_t level;

    for (int step = 0; step <= 15; step++) {
        level = (int32_t)(min + ((int64_t)step * (max - min) + 7) / 15);
        if (level < prev)
            check(0, "key_steps_are_monotonic");
        if (IODisplayBrightnessStepValue(level, min, max, 0, 0) != level)
            check(0, "key_level_step_roundtrip");
        prev = level;
    }
    check(prev == max, "key_top_step_is_100");
    check(IODisplayBrightnessStepValue(min, min, max, -1, 0) == min, "key_bottom_step_is_0");
    check(IODisplayBrightnessStepValue(0, min, max, +1, 0) == 7, "key_up_from_zero_is_first_step");
    check(IODisplayBrightnessStepValue(7, min, max, +1, 0) == 13, "key_up_steps_to_second_step");
    check(IODisplayBrightnessStepValue(100, min, max, +1, 0) == 100, "key_up_clamps_at_max");
    check(IODisplayBrightnessStepValue(0, min, max, -1, 0) == 0, "key_down_clamps_at_min");
    check(IODisplayBrightnessStepValue(100, min, max, -1, 0) == 93, "key_down_from_max");
    check(IODisplayBrightnessStepValue(100, min, max, +1, 1) == 0, "acpi_cycle_wraps_from_max");
    check(IODisplayBrightnessStepValue(0, min, max, -1, 1) == 100, "acpi_cycle_wrap_down");
    check(IODisplayBrightnessStepValue(99, min, max, 0, 0) == 100, "key_step_input_is_clamped");
    check(IODisplayBrightnessStepValue(50, min, max, 0, 0) == 53, "key_mid_value_snaps_to_step");
}

static void put16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xff);
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xff);
    p[1] = (uint8_t)((v >> 8) & 0xff);
    p[2] = (uint8_t)((v >> 16) & 0xff);
    p[3] = (uint8_t)(v >> 24);
}

/* Build a minimal VBT: header, BDB, LFP options block 40 and block 43. */
static size_t build_vbt(uint8_t *buf, size_t cap, uint16_t version, uint8_t panel_type,
                        uint8_t entry_type, bool active_low, uint16_t pwm_freq, uint8_t min_br,
                        uint8_t method_type, uint8_t controller, bool with_method) {
    size_t off = 0, bdb, block;
    const size_t block43_size = 280;

    memset(buf, 0, cap);
    if (cap < 512 + block43_size)
        return 0;
    memcpy(buf, "$VBT", 4);
    put16(buf + 20, version);
    put16(buf + 22, 48);
    put32(buf + 28, 48);
    bdb = 48;
    memcpy(buf + bdb, "BIOS_DATA_BLOCK", 15);
    put16(buf + bdb + 16, version);
    put16(buf + bdb + 18, 22);
    block = bdb + 22;

    /* Block 40: LFP options with panel type in byte 0. */
    buf[block] = 40;
    put16(buf + block + 1, 1);
    buf[block + 3] = panel_type;
    block += 3 + 1;

    /* Block 43: LFP backlight control data. */
    buf[block] = 43;
    put16(buf + block + 1, (uint16_t)block43_size);
    {
        uint8_t *d = buf + block + 3;
        size_t eoff = 1 + (size_t)panel_type * 6;
        d[0] = 6;
        d[eoff] = (uint8_t)((entry_type & 3U) | (active_low ? 4U : 0U));
        put16(d + eoff + 1, pwm_freq);
        d[eoff + 3] = min_br;
        if (with_method)
            d[113 + panel_type] = (uint8_t)((controller << 4) | (method_type & 0x0f));
        /* version >= 234 brightness level/min fields */
        put16(d + 129 + (size_t)panel_type * 4, 255);
        put16(d + 193 + (size_t)panel_type * 4, (uint16_t)min_br);
        d[257 + panel_type] = 8;
    }
    block += 3 + block43_size;
    off = block;
    put16(buf + 24, (uint16_t)off);
    put16(buf + bdb + 20, (uint16_t)(off - bdb));
    return off;
}

static eb_vbt_info_t good_vbt(uint8_t panel_type, uint8_t controller) {
    uint8_t buf[1024];
    size_t n = build_vbt(buf, sizeof(buf), 200, panel_type, 2, true, 200, 20,
                         EB_BACKLIGHT_DISPLAY_DDI, controller, true);
    return eb_vbt_parse(buf, n);
}

static void test_ids_vbt_and_pch(void) {
    eb_vbt_info_t vbt, nonpwm, aux, old;
    uint8_t buf[1024];
    size_t n;
    eb_intel_platform_desc_t d;
    eb_intel_pch_t pch;
    const uint8_t *good_path = (const uint8_t *)1; /* non-NULL fake path marker */

    check(eb_intel_platform_for_device(0x8A56) == EB_PLAT_ICL,
          "intel_8086_8a56_maps_to_icelake_from_pciids");
    check(eb_intel_platform_for_device(0x1234) == EB_PLAT_UNKNOWN,
          "unknown_upstream_id_is_unknown");
    check(eb_intel_platform_for_device(0x7D40) == EB_PLAT_MTL, "meteorlake_id_maps_from_pciids");
    check(eb_intel_platform_for_device(0x6420) == EB_PLAT_LNL, "lunarlake_id_maps_from_pciids");
    check(eb_intel_platform_for_device(0x56A0) == EB_PLAT_DG2, "dg2_id_maps_from_pciids");
    check(eb_intel_platform_for_device(0xE202) == EB_PLAT_BMG, "battlemage_id_maps_from_pciids");

    d = eb_intel_platform_desc(EB_PLAT_SKL);
    pch = eb_intel_pch_detect(&d, true, 0x9D00, 0, 0, false);
    check(pch == EB_PCH_SPT, "pch_detect_sunrisepoint_from_isa_bridge");
    check(eb_intel_family_for(&d, pch) == EB_INTEL_FAMILY_SPT, "family_spt_from_pch_spt");
    d = eb_intel_platform_desc(EB_PLAT_ICL);
    pch = eb_intel_pch_detect(&d, true, 0x3480, 0, 0, false);
    check(pch == EB_PCH_ICP, "pch_detect_icelake_from_isa_bridge");
    check(eb_intel_family_for(&d, pch) == EB_INTEL_FAMILY_CNP, "family_cnp_from_pch_icp");
    d = eb_intel_platform_desc(EB_PLAT_TGL);
    pch = eb_intel_pch_detect(&d, false, 0, 0, 0, true);
    check(pch == EB_PCH_TGP, "virtual_pch_guess_tigerlake_is_tgp");
    d = eb_intel_platform_desc(EB_PLAT_SKL);
    pch = eb_intel_pch_detect(&d, true, 0x7100, 0, 0, false);
    check(pch == EB_PCH_SPT, "virtual_p2x_pch_uses_platform_guess");
    check(eb_intel_platform_desc(EB_PLAT_PVC).has_display == false, "pvc_has_no_display");

    n = build_vbt(buf, sizeof(buf), 200, 3, 2, true, 200, 40, EB_BACKLIGHT_DISPLAY_DDI, 1, true);
    vbt = eb_vbt_parse(buf, n);
    check(vbt.valid && vbt.present && vbt.panel_type == 3 && vbt.pwm_freq_hz == 200 &&
              vbt.min_brightness == 40 && vbt.active_low &&
              vbt.backlight_type == EB_BACKLIGHT_DISPLAY_DDI && vbt.controller == 1,
          "vbt_parses_lfp_options_and_block43_ddi");
    check(eb_vbt_is_pwm(&vbt), "vbt_pwm_ddi_is_native_pwm");

    n = build_vbt(buf, sizeof(buf), 200, 0, 0, false, 200, 20, EB_BACKLIGHT_DISPLAY_DDI, 0, true);
    nonpwm = eb_vbt_parse(buf, n);
    check(nonpwm.valid && !nonpwm.present && !eb_vbt_is_pwm(&nonpwm),
          "vbt_non_pwm_entry_is_not_pwm");
    {
        eb_intel_regs_t regs;
        eb_intel_info_t info;
        memset(&regs, 0, sizeof(regs));
        info = eb_intel_probe(EB_PLAT_ICL, EB_PCH_ICP, &nonpwm, 0, &regs);
        check(!info.valid && !info.read_regs && info.reason == EB_REASON_PWM_PANEL_NOT_PWM,
              "non_pwm_vbt_reads_no_pwm_registers");
    }

    n = build_vbt(buf, sizeof(buf), 200, 0, 2, false, 200, 20, EB_BACKLIGHT_VESA_EDP_AUX_INTERFACE,
                  0, true);
    aux = eb_vbt_parse(buf, n);
    check(aux.valid && aux.present && aux.backlight_type == EB_BACKLIGHT_VESA_EDP_AUX_INTERFACE &&
              !eb_vbt_is_pwm(&aux),
          "vbt_aux_backlight_is_not_native_pwm");

    n = build_vbt(buf, sizeof(buf), 190, 0, 2, false, 200, 20, EB_BACKLIGHT_VESA_EDP_AUX_INTERFACE,
                  1, true);
    old = eb_vbt_parse(buf, n);
    check(old.valid && old.present && old.backlight_type == EB_BACKLIGHT_DISPLAY_DDI &&
              old.controller == 0,
          "vbt_pre_191_defaults_to_ddi_controller0");
    (void)good_path;
}

static void test_intel_families(void) {
    eb_vbt_info_t vbt = good_vbt(0, 0);
    eb_vbt_info_t vbt1 = good_vbt(0, 1);
    eb_intel_regs_t regs;
    eb_intel_info_t info;
    eb_intel_write_plan_t plan;
    eb_intel_platform_desc_t d;

    /* Unknown device: pure probe refuses and says no register read. */
    memset(&regs, 0, sizeof(regs));
    info = eb_intel_probe(EB_PLAT_UNKNOWN, EB_PCH_NONE, &vbt, 0, &regs);
    check(!info.valid && !info.read_regs && info.reason == EB_REASON_PWM_UNKNOWN_DEVICE,
          "unknown_intel_id_zero_register_access");

    /* Gen3 i9xx: packed period[30:17] and duty[15:0], <<1 for ver<4. */
    memset(&regs, 0, sizeof(regs));
    regs.pwm_ctl = (10000U << 17) | (5250U << 1);
    info = eb_intel_probe(EB_PLAT_I915G, EB_PCH_NONE, &vbt, 0, &regs);
    check(info.valid && info.family == EB_INTEL_FAMILY_I9XX && info.period == 10000U &&
              info.duty == 5250U && info.level >= 49 && info.level <= 51,
          "i9xx_packed_period_and_shifted_duty");
    plan = eb_intel_plan_duty(&info, 0);
    check(plan.valid && plan.mask == 0xfffeU && plan.field == 1000U && plan.expected_duty == 500U,
          "i9xx_encode_keeps_pnv_polarity_bit");
    plan = eb_intel_plan_duty(&info, 100);
    check(plan.valid && plan.field == 20000U &&
              eb_intel_decode_duty(&info, plan.field, info.lbpc) == 10000U,
          "i9xx_full_duty_roundtrip");

    /* Gen2 combination mode with LBPC in PCI config. */
    memset(&regs, 0, sizeof(regs));
    regs.pwm_ctl = (100U << 17) | (50U << 1) | EB_BLC_LEGACY_MODE;
    regs.lbpc = 100;
    info = eb_intel_probe(EB_PLAT_GEN2, EB_PCH_NONE, &vbt, 0, &regs);
    check(info.valid && info.combination_mode && info.period == 25500U && info.lbpc == 100U &&
              info.duty == 5000U,
          "i9xx_combination_mode_period_and_lbpc_read");
    plan = eb_intel_plan_duty(&info, 50);
    check(plan.valid &&
              plan.lbpc ==
                  (((uint32_t)(1275 + (((25500 - 1275) * 50 + 50) / 100))) * 0xfeU / 25500U + 1U) &&
              plan.write_lbpc && plan.mask == 0xfffeU && plan.expected_duty <= info.period &&
              plan.expected_duty >= info.min_duty,
          "i9xx_combination_mode_lbpc_and_duty_formula");

    /* PNV polarity bit 0 is read, never used to invert duty. */
    memset(&regs, 0, sizeof(regs));
    regs.pwm_ctl = (10000U << 17) | (5000U << 1) | EB_BLC_POLARITY_PNV;
    info = eb_intel_probe(EB_PLAT_PNV, EB_PCH_NONE, &vbt, 0, &regs);
    check(info.valid && info.active_low && info.duty == 5000U, "pnv_active_low_polarity_bit");

    /* Gen4 i965: period[31:16], duty[15:0], combo bit 30, polarity bit 28. */
    memset(&regs, 0, sizeof(regs));
    regs.pwm_ctl = (20000U << 16) | 10000U;
    regs.pwm_ctl2 = EB_BLC_PWM_ENABLE | EB_BLC_POLARITY_I965;
    info = eb_intel_probe(EB_PLAT_I965, EB_PCH_NONE, &vbt, 0, &regs);
    check(info.valid && info.family == EB_INTEL_FAMILY_I965 && info.period == 20000U &&
              info.duty == 10000U && info.active_low,
          "i965_period_duty_enable_and_polarity");
    plan = eb_intel_plan_duty(&info, 25);
    check(plan.valid && plan.mask == 0xffffU &&
              eb_intel_decode_duty(&info, plan.field, 0) >= 5500U &&
              eb_intel_decode_duty(&info, plan.field, 0) <= 6500U,
          "i965_encode_duty_field");
    memset(&regs, 0, sizeof(regs));
    regs.pwm_ctl = (100U << 16) | 50U;
    regs.pwm_ctl2 = EB_BLC_PWM_ENABLE | EB_BLC_COMBINATION_MODE;
    regs.lbpc = 100;
    info = eb_intel_probe(EB_PLAT_I965, EB_PCH_NONE, &vbt, 0, &regs);
    check(info.valid && info.combination_mode && info.period == 25500U && info.duty == 5000U,
          "i965_combination_mode");

    /* Valleyview: pipe A/B registers, low 16 duty, ctl2 enable/polarity. */
    memset(&regs, 0, sizeof(regs));
    regs.vlv_ctl[0] = (1000U << 16) | 500U;
    regs.vlv_ctl2[0] = EB_BLC_PWM_ENABLE;
    regs.vlv_ctl[1] = (20000U << 16) | 10000U;
    regs.vlv_ctl2[1] = EB_BLC_PWM_ENABLE | EB_BLC_POLARITY_I965;
    info = eb_intel_probe(EB_PLAT_VLV, EB_PCH_NONE, &vbt, 1, &regs);
    check(info.valid && info.family == EB_INTEL_FAMILY_VLV && info.pipe == 1U &&
              info.period == 20000U && info.duty == 10000U && info.active_low,
          "vlv_pipe_b_period_duty_polarity");
    plan = eb_intel_plan_duty(&info, 50);
    check(plan.valid && plan.mask == 0xffffU && plan.field == 10500U, "vlv_duty_uses_low16");

    /* PCH split (ILK/SNB/IVB): CPU_CTL duty, PCH_CTL2 period, both enables. */
    memset(&regs, 0, sizeof(regs));
    regs.pch_ctl1 = EB_BLC_PCH_PWM_ENABLE | EB_BLC_PCH_POLARITY;
    regs.pch_ctl2 = 20000U << 16;
    regs.cpu_ctl2 = EB_BLC_PWM_ENABLE;
    regs.cpu_ctl = 10000U;
    info = eb_intel_probe(EB_PLAT_IVB, EB_PCH_CPT, &vbt, 0, &regs);
    check(info.valid && info.family == EB_INTEL_FAMILY_PCH && info.period == 20000U &&
              info.duty == 10000U && info.active_low,
          "pch_split_period_duty_and_enables");
    regs.cpu_ctl2 = 0;
    info = eb_intel_probe(EB_PLAT_IVB, EB_PCH_CPT, &vbt, 0, &regs);
    check(!info.valid && info.reason == EB_REASON_PWM_DISABLED, "pch_split_requires_cpu_enable");

    /* LPT/SPT pack period and duty in PCH_CTL2, granularity in chicken reg. */
    memset(&regs, 0, sizeof(regs));
    regs.pch_ctl1 = EB_BLC_PCH_PWM_ENABLE | EB_BLC_PCH_POLARITY;
    regs.pch_ctl2 = (20000U << 16) | 10000U;
    regs.south_chicken2 = EB_LPT_PWM_GRANULARITY;
    info = eb_intel_probe(EB_PLAT_HSW, EB_PCH_LPT_H, &vbt, 0, &regs);
    check(info.valid && info.family == EB_INTEL_FAMILY_LPT && info.period == 20000U &&
              info.duty == 10000U && info.alternate_increment && info.active_low,
          "lpt_packed_period_duty_and_granularity");
    plan = eb_intel_plan_duty(&info, 25);
    check(plan.valid && plan.mask == 0xffffU && plan.field >= 5500U && plan.field <= 6500U,
          "lpt_encode_duty_only");
    regs.cpu_ctl2 = EB_BLC_PWM_ENABLE; /* CPU mode, no override */
    info = eb_intel_probe(EB_PLAT_HSW, EB_PCH_LPT_H, &vbt, 0, &regs);
    check(!info.valid && info.reason == EB_REASON_PWM_CPU_MODE,
          "lpt_cpu_mode_rejected_without_writes");
    regs.south_chicken1 = EB_SPT_PWM_GRANULARITY;
    regs.cpu_ctl2 = 0;
    info = eb_intel_probe(EB_PLAT_SKL, EB_PCH_SPT, &vbt, 0, &regs);
    check(info.valid && info.family == EB_INTEL_FAMILY_SPT && info.alternate_increment,
          "spt_granularity_in_south_chicken1");

    /* Broxton/GeminiLake: separate ctl/freq/duty, controller from VBT. */
    memset(&regs, 0, sizeof(regs));
    regs.bxt_ctl[0] = EB_BXT_PWM_ENABLE;
    regs.bxt_freq[0] = 20000U;
    regs.bxt_duty[0] = 10000U;
    regs.bxt_ctl[1] = EB_BXT_PWM_ENABLE | EB_BXT_PWM_POLARITY;
    regs.bxt_freq[1] = 19200U;
    regs.bxt_duty[1] = 9600U;
    regs.util_pin = EB_UTIL_PIN_POLARITY;
    info = eb_intel_probe(EB_PLAT_BXT, EB_PCH_NONE, &vbt1, 0, &regs);
    check(info.valid && info.family == EB_INTEL_FAMILY_BXT && info.controller == 1U &&
              info.period == 19200U && info.duty == 9600U && info.active_low &&
              info.util_pin_active_low,
          "bxt_controller1_util_pin_and_duty");
    plan = eb_intel_plan_duty(&info, 100);
    check(plan.valid && plan.mask == 0xffffffffU && plan.field == 19200U,
          "bxt_encode_full_duty_register");
    regs.util_pin = 0xffffffffU;
    info = eb_intel_probe(EB_PLAT_BXT, EB_PCH_NONE, &vbt1, 0, &regs);
    check(!info.valid && info.reason == EB_REASON_PWM_ALL_ONES,
          "bxt_controller1_rejects_all_ones_util_pin");

    /* CNP on Ice Lake 8086:8A56: controller 1 needs PPS mux bit 2. */
    memset(&regs, 0, sizeof(regs));
    regs.south_chicken1 = EB_ICP_SECOND_PPS_IO_SELECT;
    regs.bxt_ctl[1] = EB_BXT_PWM_ENABLE | EB_BXT_PWM_POLARITY;
    regs.bxt_freq[1] = 20000U;
    regs.bxt_duty[1] = 10500U;
    info = eb_intel_probe(EB_PLAT_ICL, EB_PCH_ICP, &vbt1, 0, &regs);
    check(info.valid && info.family == EB_INTEL_FAMILY_CNP && info.controller == 1U &&
              info.period == 20000U && info.duty == 10500U && info.level >= 49 && info.level <= 51,
          "icelake_8a56_controller1_same_level_result");
    regs.south_chicken1 = 0;
    info = eb_intel_probe(EB_PLAT_ICL, EB_PCH_ICP, &vbt1, 0, &regs);
    check(!info.valid && info.reason == EB_REASON_PWM_DISABLED,
          "icelake_controller1_without_pps_mux_falls_back_to_disabled_controller0");
    regs.bxt_ctl[0] = EB_BXT_PWM_ENABLE;
    regs.bxt_freq[0] = 20000U;
    regs.bxt_duty[0] = 10500U;
    info = eb_intel_probe(EB_PLAT_ICL, EB_PCH_ICP, &vbt1, 0, &regs);
    check(info.valid && info.controller == 0U && info.level >= 49 && info.level <= 51,
          "icelake_invalid_controller1_assumes_controller0");
    plan = eb_intel_plan_duty(&info, 0);
    check(plan.valid && plan.field == 1000U && plan.mask == 0xffffffffU,
          "icelake_cnp_encode_floor_duty");

    /* All-ones registers reject every family. */
    memset(&regs, 0, sizeof(regs));
    regs.bxt_ctl[0] = 0xffffffffU;
    regs.bxt_freq[0] = 0xffffffffU;
    regs.bxt_duty[0] = 0xffffffffU;
    info = eb_intel_probe(EB_PLAT_ICL, EB_PCH_ICP, &vbt, 0, &regs);
    check(!info.valid && info.reason == EB_REASON_PWM_ALL_ONES, "all_ones_pwm_registers_rejected");

    /* All-ones registers are rejected in every family. */
    {
        eb_intel_regs_t ones;
        memset(&ones, 0, sizeof(ones));
        ones.pwm_ctl = 0xffffffffU;
        ones.pwm_ctl2 = 0xffffffffU;
        info = eb_intel_probe(EB_PLAT_I915GM, EB_PCH_NONE, &vbt, 0, &ones);
        check(!info.valid && info.reason == EB_REASON_PWM_ALL_ONES,
              "all_ones_i9xx_cpu_registers_rejected");
        memset(&ones, 0, sizeof(ones));
        ones.pwm_ctl = 0xffffffffU;
        ones.pwm_ctl2 = 0xffffffffU;
        info = eb_intel_probe(EB_PLAT_I965, EB_PCH_NONE, &vbt, 0, &ones);
        check(!info.valid && info.reason == EB_REASON_PWM_ALL_ONES,
              "all_ones_i965_registers_rejected");
        memset(&ones, 0, sizeof(ones));
        ones.vlv_ctl[0] = 0xffffffffU;
        ones.vlv_ctl2[0] = 0xffffffffU;
        info = eb_intel_probe(EB_PLAT_VLV, EB_PCH_NONE, &vbt, 0, &ones);
        check(!info.valid && info.reason == EB_REASON_PWM_ALL_ONES,
              "all_ones_vlv_registers_rejected");
        memset(&ones, 0, sizeof(ones));
        ones.pch_ctl1 = 0xffffffffU;
        ones.pch_ctl2 = 0xffffffffU;
        ones.cpu_ctl = 0xffffffffU;
        ones.cpu_ctl2 = 0xffffffffU;
        info = eb_intel_probe(EB_PLAT_SNB, EB_PCH_CPT, &vbt, 0, &ones);
        check(!info.valid && info.reason == EB_REASON_PWM_ALL_ONES,
              "all_ones_pch_split_registers_rejected");
        memset(&ones, 0, sizeof(ones));
        ones.pch_ctl1 = 0xffffffffU;
        ones.pch_ctl2 = 0xffffffffU;
        info = eb_intel_probe(EB_PLAT_HSW, EB_PCH_LPT_H, &vbt, 0, &ones);
        check(!info.valid && info.reason == EB_REASON_PWM_ALL_ONES,
              "all_ones_lpt_registers_rejected");
        memset(&ones, 0, sizeof(ones));
        ones.pch_ctl1 = 0xffffffffU;
        ones.pch_ctl2 = 0xffffffffU;
        info = eb_intel_probe(EB_PLAT_SKL, EB_PCH_SPT, &vbt, 0, &ones);
        check(!info.valid && info.reason == EB_REASON_PWM_ALL_ONES,
              "all_ones_spt_registers_rejected");
    }

    /* Windows 8 GMD / fake PCH selection. */
    d = eb_intel_platform_desc(EB_PLAT_MTL);
    info = eb_intel_probe(EB_PLAT_MTL, EB_PCH_MTL, &vbt1, 0, &regs);
    (void)d;
    check(eb_intel_family_for(&d, EB_PCH_MTL) == EB_INTEL_FAMILY_CNP,
          "meteorlake_fake_pch_uses_cnp_family");
    check(eb_intel_pch_fake_for_south_display(&d) == EB_PCH_MTL, "meteorlake_fake_pch_type");
}

static void test_acpi_levels(void) {
    int64_t raw_bad_type[] = {90, 50, -1, 50};
    int64_t raw_short[] = {90, 50, 60};
    int64_t raw_no_min[] = {0, 0, 0, 100};
    int64_t raw_zero[] = {0, 0, 0, 0};
    int64_t raw_scaled[] = {90, 50, 128, 0, 255};
    eb_acpi_info_t info = eb_acpi_parse_bcl(raw_bad_type, 4);
    eb_acpi_info_t short_info = eb_acpi_parse_bcl(raw_short, 3);
    eb_acpi_info_t no_min = eb_acpi_parse_bcl(raw_no_min, 4);
    eb_acpi_info_t zero = eb_acpi_parse_bcl(raw_zero, 4);
    eb_acpi_info_t scaled = eb_acpi_parse_bcl(raw_scaled, 5);

    check(!info.valid && info.reason == EB_REASON_ACPI_BCL_BAD_LEVEL,
          "acpi_rejects_negative_bcl_entry");
    check(!short_info.valid && short_info.reason == EB_REASON_ACPI_BCL_TOO_SHORT,
          "acpi_rejects_fewer_than_two_usable_levels");
    check(!no_min.valid && no_min.reason == EB_REASON_ACPI_BCL_NO_READABLE_MIN,
          "acpi_rejects_zero_only_minimum");
    check(!zero.valid && zero.reason == EB_REASON_ACPI_BCL_NO_READABLE_MIN,
          "acpi_rejects_all_zero_levels");
    check(scaled.valid && scaled.min_level == 128U && scaled.max_level == 255U,
          "acpi_accepts_non_100_scaled_levels");
    check(eb_acpi_value_to_level(&scaled, 128U) == EB_LEVEL_MIN &&
              eb_acpi_value_to_level(&scaled, 255U) == EB_LEVEL_MAX,
          "acpi_scaled_levels_map_to_logical_range");

    {
        int64_t raw[] = {90, 50, 100, 0, 50, 20, 80};
        eb_acpi_info_t acpi = eb_acpi_parse_bcl(raw, sizeof(raw) / sizeof(raw[0]));
        check(acpi.valid, "acpi_bcl_valid");
        check(acpi.count == 5U, "acpi_skips_two_presets");
        check(acpi.min_level == 20U && acpi.max_level == 100U,
              "acpi_sorts_and_finds_readable_minimum");
        check(acpi.levels[0] == 0U && acpi.levels[1] == 20U && acpi.levels[4] == 100U,
              "acpi_levels_are_sorted");
        check(eb_acpi_snap(&acpi, 35U) == 20U, "acpi_snap_low_midpoint");
        check(eb_acpi_snap(&acpi, 36U) == 50U, "acpi_snap_high_midpoint");
        check(eb_acpi_snap(&acpi, 1U) == 0U, "acpi_snap_below_range");
        check(eb_acpi_snap(&acpi, 255U) == 100U, "acpi_snap_above_range");
        check(eb_acpi_level_to_value(&acpi, 0U) == 20U, "acpi_logical_zero_maps_to_readable_min");
        check(eb_acpi_level_to_value(&acpi, 100U) == 100U, "acpi_logical_max_maps_to_bcl_max");
        check(eb_acpi_level_to_value(&acpi, 50U) == 50U, "acpi_mid_level_maps_to_nearest_allowed");
        check(eb_acpi_value_to_level(&acpi, 20U) == 0U, "acpi_min_value_reads_as_zero");
        check(eb_acpi_value_to_level(&acpi, 100U) == 100U, "acpi_max_value_reads_as_max");

        eb_acpi_set_bqc(&acpi, 0U);
        check(acpi.raw_bqc == 0U && acpi.current_value == 20U && acpi.current_level == 0U,
              "acpi_bqc_zero_clamped_to_readable_min");
        eb_acpi_set_bqc(&acpi, 120U);
        check(acpi.raw_bqc == 120U && acpi.current_value == 100U && acpi.current_level == 100U,
              "acpi_bqc_above_max_clamped");
        eb_acpi_set_bqc(&acpi, 60U);
        check(acpi.current_value == 60U && acpi.current_level == 50U,
              "acpi_bqc_maps_to_logical_level");
    }

    /* Descending order and duplicate levels are normalized. */
    {
        int64_t raw[] = {100, 50, 100, 80, 80, 20, 0};
        eb_acpi_info_t desc = eb_acpi_parse_bcl(raw, sizeof(raw) / sizeof(raw[0]));
        check(desc.valid && desc.descending && desc.duplicates && desc.count == 4U &&
                  desc.levels[0] == 0U && desc.levels[3] == 100U,
              "acpi_descending_and_duplicate_bcl_normalized");
        check(desc.min_level == 20U && desc.max_level == 100U, "acpi_descending_readable_minimum");
    }

    /* Missing AC/battery presets: a monotonic package is all levels. */
    {
        int64_t raw[] = {0, 20, 50, 80, 100};
        eb_acpi_info_t miss = eb_acpi_parse_bcl(raw, sizeof(raw) / sizeof(raw[0]));
        int64_t raw_desc[] = {100, 80, 50, 20, 0};
        eb_acpi_info_t miss_desc = eb_acpi_parse_bcl(raw_desc, 5);
        check(miss.valid && miss.missing_presets && miss.count == 5U && miss.min_level == 20U &&
                  miss.max_level == 100U,
              "acpi_missing_presets_ascending_keeps_all_levels");
        check(miss_desc.valid && miss_desc.missing_presets && miss_desc.descending &&
                  miss_desc.count == 5U && miss_desc.min_level == 20U,
              "acpi_missing_presets_descending_keeps_all_levels");
    }
}

static void test_acpi_bqc_and_proof(void) {
    int64_t raw_asc[] = {50, 50, 0, 10, 20, 30, 40, 50};
    int64_t raw_desc[] = {100, 50, 100, 80, 60, 40, 20, 0};
    eb_acpi_info_t asc = eb_acpi_parse_bcl(raw_asc, 8);
    eb_acpi_info_t desc = eb_acpi_parse_bcl(raw_desc, 8);
    eb_acpi_info_t copy;
    uint32_t value = 0, old_value = 0, probe = 0;
    bool is_index = false, from_high = false;
    bool ok;

    check(asc.valid && !asc.descending && asc.count == 6U, "acpi_ascending_levels");
    check(desc.valid && desc.descending && desc.count == 6U, "acpi_descending_levels");

    check(eb_acpi_bqc_name(true, true) != NULL && strcmp(eb_acpi_bqc_name(true, true), "_BQC") == 0,
          "acpi_bqc_preferred_over_bcq_alias");
    check(strcmp(eb_acpi_bqc_name(false, true), "_BCQ") == 0,
          "acpi_bcq_alias_used_when_bqc_missing");
    check(eb_acpi_bqc_name(false, false) == NULL, "acpi_no_bqc_when_both_missing");

    /* Index style counted from the dark end on an ascending _BCL. */
    check(eb_acpi_resolve_bqc(&asc, 2U, &value, &is_index, &from_high) == EB_REASON_ACPI_OK &&
              is_index && !from_high && value == 20U,
          "acpi_bqc_index_from_low_end");
    check(eb_acpi_resolve_bqc(&asc, 5U, &value, &is_index, &from_high) == EB_REASON_ACPI_OK &&
              is_index && !from_high && value == 50U,
          "acpi_bqc_index_at_low_end_last");

    /* The same index on a descending _BCL counts from the bright end. */
    check(eb_acpi_resolve_bqc(&desc, 2U, &value, &is_index, &from_high) == EB_REASON_ACPI_OK &&
              is_index && from_high && value == 60U,
          "acpi_bqc_index_from_high_end");
    check(eb_acpi_resolve_bqc(&desc, 5U, &value, &is_index, &from_high) == EB_REASON_ACPI_OK &&
              is_index && from_high && value == 20U,
          "acpi_bqc_index_at_high_end_last");

    /* Value-style _BQC is accepted, including clamping. */
    check(eb_acpi_resolve_bqc(&asc, 30U, &value, &is_index, &from_high) == EB_REASON_ACPI_OK &&
              !is_index && value == 30U,
          "acpi_bqc_value_style");
    check(eb_acpi_resolve_bqc(&asc, 1U, &value, &is_index, &from_high) == EB_REASON_ACPI_OK &&
              is_index && value == 10U,
          "acpi_bqc_small_index_not_clamped_as_value");

    /* Old firmware without _BQC keeps the last written level. */
    copy = asc;
    ok = eb_acpi_apply_bqc(&copy, false, 0U, false);
    check(ok && copy.bqc_ok && copy.bqc_missing && !copy.has_bqc &&
              copy.current_level == EB_LEVEL_MAX,
          "acpi_old_firmware_missing_bqc_accepts_cached_level");
    eb_acpi_set_bqc(&copy, 30U);
    check(copy.current_value == 30U && copy.current_level == 50U,
          "acpi_missing_bqc_keeps_last_written_level");

    /* Windows 8+ without _BQC is rejected. */
    copy = asc;
    ok = eb_acpi_apply_bqc(&copy, false, 0U, true);
    check(!ok && copy.reason == EB_REASON_ACPI_BQC_MISSING_WIN8, "acpi_win8_missing_bqc_rejected");

    /* Windows 8+ proof: write a different supported level, read it back,
     * reject an unchanged _BQC, and restore the old level. */
    copy = asc;
    check(eb_acpi_apply_bqc(&copy, true, 30U, true) && copy.current_level == 50U,
          "acpi_bqc_apply_value");
    check(eb_acpi_probe_plan(&copy, &old_value, &probe) && old_value == 30U && probe == 50U,
          "acpi_win8_proof_plan_different_levels");
    check(eb_acpi_verify_value(&copy, 50U, probe), "acpi_win8_proof_reports_new_level");
    check(!eb_acpi_verify_value(&copy, 30U, probe), "acpi_win8_proof_rejects_unchanged_bqc");
    check(!eb_acpi_verify_value(&copy, 0xFFFFU, probe), "acpi_win8_proof_rejects_invalid_bqc");
    check(!eb_acpi_verify_value(&copy, 20U, probe), "acpi_win8_proof_rejects_wrong_new_level");
    /* Index-style readback (5 == 50 on ascending levels) also proves. */
    check(eb_acpi_verify_value(&copy, 5U, probe), "acpi_win8_proof_index_readback_maps_to_value");
    {
        int64_t raw2[] = {50, 50, 0, 10, 20, 30, 40, 50};
        eb_acpi_info_t asc2 = eb_acpi_parse_bcl(raw2, 8);
        copy = asc2;
        check(eb_acpi_apply_bqc(&copy, true, 50U, false) && copy.current_level == 100U,
              "acpi_win8_proof_top_start");
        check(eb_acpi_probe_plan(&copy, &old_value, &probe) && old_value == 50U && probe == 10U,
              "acpi_win8_proof_from_top_restores_and_probes_min");
    }

    /* A raw _BQC value below the readable minimum cannot prove a write. */
    {
        int64_t raw_below[] = {50, 50, 10, 0, 20, 30, 40, 50};
        eb_acpi_info_t below = eb_acpi_parse_bcl(raw_below, 8);
        check(below.valid && below.min_level == 10U, "acpi_below_min_bcl_valid");
        check(eb_acpi_bqc_below_min(&below, 0U), "acpi_bqc_zero_is_below_readable_min");
        check(!eb_acpi_verify_value(&below, 0U, 10U), "acpi_win8_proof_rejects_raw_below_min");
    }

    /* Runtime mismatch helper: resolve values and snap robustly. */
    copy = desc;
    check(eb_acpi_apply_bqc(&copy, true, 60U, true) && copy.current_level == 50U,
          "acpi_descending_bqc_value");
    check(eb_acpi_verify_value(&copy, 100U, 100U), "acpi_descending_verify_max");
}

static void test_choice_and_events(void) {
    eb_acpi_candidate_t cands[4];
    int picked;
    eb_event_state_t events;
    eb_reason_t reason;
    eb_method_t method;

    method = eb_choose_method(true, true, &reason);
    check(method == EB_METHOD_INTEL && reason == EB_REASON_PWM_OK, "native_pwm_wins_over_acpi");
    method = eb_choose_method(false, true, &reason);
    check(method == EB_METHOD_ACPI && reason == EB_REASON_ACPI_OK,
          "acpi_fallback_when_pwm_invalid");
    method = eb_choose_method(false, false, &reason);
    check(method == EB_METHOD_NONE, "no_method_attaches_nothing");

    check(eb_defer_to_intel(0x10DE, true), "nvidia_acpi_defers_when_intel_present");
    check(eb_defer_to_intel(0x1002, true), "amd_acpi_defers_when_intel_present");
    check(!eb_defer_to_intel(0x8086, true), "intel_never_defers_to_itself");
    check(!eb_defer_to_intel(0x10DE, false), "nvidia_acpi_attaches_without_intel");
    check(!eb_defer_to_intel(0x1002, false), "amd_acpi_attaches_without_intel");
    check(eb_defer_to_intel(0x1002, true), "amd_acpi_defers_when_intel_present");

    memset(cands, 0, sizeof(cands));
    cands[0].adapter_index = 0;
    cands[0].adr = 0x0300; /* external */
    cands[0].active = true;
    cands[0].has_bcl = true;
    cands[0].has_bcm = true;
    cands[0].in_dod = true;
    cands[1].adapter_index = 1;
    cands[1].adr = 0x0400 | 0x10; /* internal DFP */
    cands[1].active = true;
    cands[1].has_bcl = true;
    cands[1].has_bcm = true;
    cands[1].in_dod = true;
    cands[2].adapter_index = 1;
    cands[2].adr = 0x0300;
    cands[2].active = true;
    cands[2].has_bcl = true;
    cands[2].has_bcm = true;
    cands[2].in_dod = true;
    picked = eb_acpi_pick_output(cands, 3);
    check(picked == 1, "two_gpu_acpi_picks_one_internal_panel");
    check(eb_acpi_pick_output(cands, 1) == -1, "external_only_output_not_chosen");
    cands[1].has_bcm = false;
    picked = eb_acpi_pick_output(cands, 3);
    check(picked == -1, "missing_bcm_rejected");

    memset(&events, 0, sizeof(events));
    check(eb_event_accept(&events, EB_EVENT_SOURCE_HID, +1, 1000), "event_first_key_accepted");
    check(!eb_event_accept(&events, EB_EVENT_SOURCE_ACPI, +1, 1200),
          "event_same_direction_cross_source_deduped");
    check(eb_event_accept(&events, EB_EVENT_SOURCE_HID, +1, 1300),
          "event_same_source_key_steps_again");
    check(!eb_event_accept(&events, EB_EVENT_SOURCE_ACPI, +1, 1500),
          "event_cross_source_still_deduped_after_second_key");
    check(eb_event_accept(&events, EB_EVENT_SOURCE_ACPI, -1, 1600),
          "event_opposite_direction_accepted");
    check(eb_event_accept(&events, EB_EVENT_SOURCE_HID, -1, 2500),
          "event_cross_source_after_window_accepted");
    check(eb_hw_level_differs(56U, 50U), "hardware_mismatch_detected");
    check(!eb_hw_level_differs(50U, 50U), "hardware_match_steps_once");
    {
        eb_event_state_t one;
        int32_t start = 50;
        int32_t stepped = IODisplayBrightnessStepValue(start, 0, 100, +1, 0);
        int32_t again;
        memset(&one, 0, sizeof(one));
        check(eb_event_accept(&one, EB_EVENT_SOURCE_HID, +1, 5000),
              "one_key_press_hid_first_accepted");
        check(!eb_event_accept(&one, EB_EVENT_SOURCE_ACPI, +1, 5200),
              "one_key_press_acpi_duplicate_rejected");
        again = IODisplayBrightnessStepValue(start, 0, 100, +1, 0);
        check(again == stepped && stepped > start, "one_key_press_steps_once");
    }
}

static void test_action_queue_order(void) {
    IODisplayBrightnessQueue queue;
    int32_t action = 0;
    const int32_t sequence[] = {
        kIODisplayBrightnessActionStepUp,     kIODisplayBrightnessActionStepDown,
        kIODisplayBrightnessActionStepUp,     kIODisplayBrightnessActionStepUp,
        kIODisplayBrightnessActionCycle,      kIODisplayBrightnessActionSetMinimum,
        kIODisplayBrightnessActionSetMaximum, kIODisplayBrightnessActionStepUp,
    };
    const int count = (int)(sizeof(sequence) / sizeof(sequence[0]));

    IODisplayBrightnessQueueInit(&queue);
    for (int i = 0; i < count; i++)
        check(IODisplayBrightnessQueuePush(&queue, sequence[i]) == 1, "queue_push");
    check(queue.count == (unsigned int)count, "queue_count_after_push");
    for (int i = 0; i < count; i++) {
        check(IODisplayBrightnessQueuePop(&queue, &action) == 1 && action == sequence[i],
              "queue_preserves_fifo_order_and_duplicates");
    }
    check(IODisplayBrightnessQueuePop(&queue, &action) == 0 && queue.count == 0, "queue_pop_empty");

    for (unsigned int i = 0; i < kIODisplayBrightnessQueueCapacity; i++)
        IODisplayBrightnessQueuePush(&queue, (int32_t)(i % 3) + 1);
    check(IODisplayBrightnessQueuePush(&queue, kIODisplayBrightnessActionStepUp) == 0,
          "queue_rejects_when_full");
    for (unsigned int i = 0; i < 64; i++)
        check(IODisplayBrightnessQueuePop(&queue, &action) == 1 && action == (int32_t)(i % 3) + 1,
              "queue_pop_before_wrap");
    for (unsigned int i = 0; i < 64; i++)
        IODisplayBrightnessQueuePush(&queue, kIODisplayBrightnessActionCycle);
    for (unsigned int i = 0; i < 64; i++)
        check(IODisplayBrightnessQueuePop(&queue, &action) == 1 &&
                  action == (int32_t)((i + 64) % 3) + 1,
              "queue_pop_after_wrap");
    for (unsigned int i = 0; i < 64; i++)
        check(IODisplayBrightnessQueuePop(&queue, &action) == 1 &&
                  action == kIODisplayBrightnessActionCycle,
              "queue_wrapped_actions");
    check(queue.count == 0, "queue_empty_after_wrap");
}

static void test_apple_macbook_and_gmux(void) {
    eb_reason_t reason = EB_REASON_NONE;
    eb_gmux_info_t gmux;
    eb_apple_dt_info_t raw, valid;
    uint8_t lksb[2] = {0, 0};

    /* Apple Silicon DT compatible strings */
    check(eb_apple_match_compatible("apple,backlight") == EB_APPLE_COMPAT_BACKLIGHT,
          "apple_compat_backlight");
    check(eb_apple_match_compatible("apple,disp0") == EB_APPLE_COMPAT_DISP0, "apple_compat_disp0");
    check(eb_apple_match_compatible("apple,m1-disp0") == EB_APPLE_COMPAT_DISP0,
          "apple_compat_m1_disp0");
    check(eb_apple_match_compatible("apple,t8103-dcp") == EB_APPLE_COMPAT_DCP,
          "apple_compat_t8103_dcp");
    check(eb_apple_match_compatible("apple,t8112-dcp") == EB_APPLE_COMPAT_DCP,
          "apple_compat_t8112_dcp");
    check(eb_apple_match_compatible("apple,t6000-dcp") == EB_APPLE_COMPAT_DCP,
          "apple_compat_t6000_dcp");
    check(eb_apple_match_compatible("apple,smc") == EB_APPLE_COMPAT_SMC, "apple_compat_smc");
    check(eb_apple_match_compatible("virtio,mmio") == EB_APPLE_COMPAT_NONE,
          "apple_compat_rejects_virtio");

    /* Intel MacBook APP000B gmux safety deferral */
    memset(&gmux, 0, sizeof(gmux));
    check(!eb_gmux_blocks_intel_pwm(&gmux, &reason), "gmux_absent_allows_intel");
    gmux.present = true;
    gmux.switch_display = 1;
    gmux.owns_backlight = false;
    check(!eb_gmux_blocks_intel_pwm(&gmux, &reason), "gmux_igpu_owner_allows_intel");
    gmux.switch_display = 0;
    reason = EB_REASON_NONE;
    check(eb_gmux_blocks_intel_pwm(&gmux, &reason) && reason == EB_REASON_GMUX_DISCRETE_ACTIVE,
          "gmux_dgpu_active_blocks_intel");
    gmux.switch_display = 1;
    gmux.owns_backlight = true;
    reason = EB_REASON_NONE;
    check(eb_gmux_blocks_intel_pwm(&gmux, &reason) && reason == EB_REASON_GMUX_DISCRETE_ACTIVE,
          "gmux_backlight_owner_blocks_intel");

    /* Extended method selection */
    check(eb_choose_method_ext(true, false, false, true, &reason) == EB_METHOD_NONE &&
              reason == EB_REASON_GMUX_DISCRETE_ACTIVE,
          "choose_ext_gmux_blocks_intel_no_acpi");
    check(eb_choose_method_ext(true, true, false, true, &reason) == EB_METHOD_ACPI &&
              reason == EB_REASON_ACPI_OK,
          "choose_ext_gmux_falls_back_to_acpi");
    check(eb_choose_method_ext(false, false, true, false, &reason) == EB_METHOD_APPLE_DT &&
              reason == EB_REASON_APPLE_DT_OK,
          "choose_ext_prefers_apple_dt");

    /* Apple DT validation & error paths */
    memset(&raw, 0, sizeof(raw));
    check(!eb_apple_dt_validate(&raw, &valid, &reason) && reason == EB_REASON_APPLE_NO_NODE,
          "apple_dt_rejects_empty_node");
    raw.kind = EB_APPLE_COMPAT_BACKLIGHT;
    check(!eb_apple_dt_validate(&raw, &valid, &reason) &&
              reason == EB_REASON_APPLE_NO_BRIGHTNESS_PROP,
          "apple_dt_rejects_missing_brightness_prop");
    raw.has_brightness_prop = true;
    raw.min_raw = 500;
    raw.max_raw = 100;
    check(!eb_apple_dt_validate(&raw, &valid, &reason) && reason == EB_REASON_APPLE_BAD_RANGE,
          "apple_dt_rejects_inverted_range");
    raw.kind = EB_APPLE_COMPAT_DCP;
    raw.min_raw = 0;
    raw.max_raw = 4095;
    raw.has_smc = false;
    check(!eb_apple_dt_validate(&raw, &valid, &reason) && reason == EB_REASON_APPLE_SMC_MISSING,
          "apple_dt_dcp_requires_smc");
    raw.has_smc = true;
    raw.current_raw = 0;
    check(eb_apple_dt_validate(&raw, &valid, &reason) && reason == EB_REASON_APPLE_DT_OK,
          "apple_dt_valid_dcp_with_smc");
    check(valid.floor_raw == 205, "apple_dt_five_percent_floor");
    check(eb_apple_level_to_raw(&valid, 0) == valid.floor_raw, "apple_dt_level_zero_uses_floor");
    check(eb_apple_level_to_raw(&valid, 100) == 4095, "apple_dt_level_max_uses_max");
    check(eb_apple_raw_to_level(&valid, valid.floor_raw) == 0, "apple_dt_floor_reads_zero");
    check(eb_apple_raw_to_level(&valid, 4095) == 100, "apple_dt_max_reads_100");
    check(eb_apple_raw_to_level(&valid, eb_apple_level_to_raw(&valid, 50)) == 50,
          "apple_dt_midpoint_roundtrip");

    /* SMC 'LKSB' keyboard backlight big-endian encoding */
    eb_apple_smc_encode_lksb(0, lksb);
    check(lksb[0] == 0 && lksb[1] == 0 && eb_apple_smc_decode_lksb(lksb) == 0,
          "apple_smc_lksb_zero");
    eb_apple_smc_encode_lksb(100, lksb);
    check(lksb[0] == 0x0F && lksb[1] == 0xFF && eb_apple_smc_decode_lksb(lksb) == 100,
          "apple_smc_lksb_full");
    eb_apple_smc_encode_lksb(50, lksb);
    check(eb_apple_smc_decode_lksb(lksb) == 50, "apple_smc_lksb_mid_roundtrip");
}

int main(void) {
    test_pwm_math();
    test_key_steps();
    test_ids_vbt_and_pch();
    test_intel_families();
    test_acpi_levels();
    test_acpi_bqc_and_proof();
    test_choice_and_events();
    test_action_queue_order();
    test_apple_macbook_and_gmux();
    printf("SUMMARY checks=%d fails=%d\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
