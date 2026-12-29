/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit test for EdenIntelBacklightLogic.h: PWM level maths, readable
 * minimum, 16-step key maths, ACPI _BCL/_BQC level mapping, and runtime
 * method selection from fake register and ACPI data.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../Kernel/Extensions/EdenIntelBacklight/EdenIntelBacklightLogic.h"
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
    uint32_t min_duty = eib_pwm_min_duty(freq);
    uint32_t prev = 0;

    check(min_duty == freq / 20U, "pwm_min_duty_is_five_percent");
    check(eib_pwm_duty_for_level(0U, freq, min_duty) == min_duty,
          "pwm_zero_level_uses_readable_floor");
    check(eib_pwm_duty_for_level(100U, freq, min_duty) == freq, "pwm_max_level_uses_full_period");
    check(eib_pwm_duty_for_level(255U, freq, min_duty) == freq, "pwm_level_is_clamped_to_range");
    check(eib_pwm_level_for_duty(min_duty, freq, min_duty) == EIB_LEVEL_MIN,
          "pwm_min_duty_reads_as_zero_logical");
    check(eib_pwm_level_for_duty(freq, freq, min_duty) == EIB_LEVEL_MAX,
          "pwm_full_duty_reads_as_max_logical");
    check(eib_pwm_min_duty(1U) == 1U, "pwm_tiny_period_stays_nonzero");

    for (uint32_t level = 0; level <= EIB_LEVEL_MAX; level++) {
        uint32_t duty = eib_pwm_duty_for_level(level, freq, min_duty);
        uint32_t back = eib_pwm_level_for_duty(duty, freq, min_duty);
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
    int32_t min = (int32_t)EIB_LEVEL_MIN;
    int32_t max = (int32_t)EIB_LEVEL_MAX;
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

static void test_pwm_validation_and_choice(void) {
    eib_pwm_regs_t regs;
    eib_pwm_choice_t pwm;
    eib_pwm_regs_t copy;
    eib_choice_t choice;
    int64_t raw[] = {90, 50, 0, 20, 50, 80, 100};
    eib_acpi_info_t acpi = eib_parse_bcl(raw, sizeof(raw) / sizeof(raw[0]));
    eib_acpi_info_t acpi_bad = eib_parse_bcl(NULL, 0);

    memset(&regs, 0, sizeof(regs));
    regs.ctl[0] = EIB_BXT_BLC_PWM_ENABLE;
    regs.freq[0] = 20000U;
    regs.duty[0] = 10500U;
    regs.ctl[1] = 0xFFFFFFFFU;
    regs.freq[1] = 0xFFFFFFFFU;
    regs.duty[1] = 0xFFFFFFFFU;

    check(eib_validate_pwm_regs(regs.ctl[0], regs.freq[0], regs.duty[0]) == EIB_REASON_NONE,
          "pwm_regs_validate_ok");
    check(eib_validate_pwm_regs(0xFFFFFFFFU, regs.freq[0], regs.duty[0]) == EIB_REASON_PWM_ALL_ONES,
          "pwm_regs_reject_all_ones");
    check(eib_validate_pwm_regs(0, regs.freq[0], regs.duty[0]) == EIB_REASON_PWM_DISABLED,
          "pwm_regs_reject_disabled");
    check(eib_validate_pwm_regs(regs.ctl[0], 0, 0) == EIB_REASON_PWM_FREQ_ZERO,
          "pwm_regs_reject_zero_freq");
    check(eib_validate_pwm_regs(regs.ctl[0], 500, 100) == EIB_REASON_PWM_FREQ_RANGE,
          "pwm_regs_reject_low_freq");
    check(eib_validate_pwm_regs(regs.ctl[0], regs.freq[0], 20001U) == EIB_REASON_PWM_DUTY_RANGE,
          "pwm_regs_reject_duty_above_period");

    copy = regs;
    pwm = eib_select_pwm(&regs);
    check(pwm.valid, "pwm_controller0_selected");
    check(pwm.controller == 0, "pwm_controller0_index");
    check(pwm.freq == 20000U, "pwm_selection_preserves_firmware_freq");
    check(pwm.level >= 49 && pwm.level <= 51, "pwm_selection_reads_current_level");
    check(memcmp(&regs, &copy, sizeof(regs)) == 0, "pwm_selection_reads_only");

    regs.ctl[0] = 0;
    pwm = eib_select_pwm(&regs);
    check(!pwm.valid && pwm.reason == EIB_REASON_PWM_DISABLED,
          "pwm_invalid_controller0_does_not_pick_masked_controller1");
    regs.south_chicken1 |= EIB_ICP_SECOND_PPS_IO_SELECT;
    regs.ctl[1] = EIB_BXT_BLC_PWM_ENABLE;
    regs.freq[1] = 20000U;
    regs.duty[1] = 10500U;
    pwm = eib_select_pwm(&regs);
    check(pwm.valid && pwm.controller == 1 && pwm.freq == 20000U,
          "pwm_controller1_valid_when_second_pps_selected");

    memset(&regs, 0, sizeof(regs));
    regs.ctl[0] = 0xFFFFFFFFU;
    regs.freq[0] = 0xFFFFFFFFU;
    regs.duty[0] = 0xFFFFFFFFU;
    regs.ctl[1] = 0xFFFFFFFFU;
    regs.freq[1] = 0xFFFFFFFFU;
    regs.duty[1] = 0xFFFFFFFFU;
    memset(&choice, 0, sizeof(choice));
    {
        eib_pwm_choice_t bad_pwm = eib_select_pwm(&regs);
        eib_choice_t c = eib_choose_method(&regs, false, NULL);
        check(!bad_pwm.valid && bad_pwm.reason == EIB_REASON_PWM_ALL_ONES, "pwm_all_ones_invalid");
        check(c.method == EIB_METHOD_NONE && c.reason == EIB_REASON_PWM_ALL_ONES,
              "no_method_when_pwm_and_acpi_invalid");
    }
    choice = eib_choose_method(&regs, true, &acpi);
    check(choice.method == EIB_METHOD_ACPI && choice.reason == EIB_REASON_ACPI_OK,
          "acpi_fallback_when_pwm_invalid");
    choice = eib_choose_method(&regs, true, &acpi_bad);
    check(choice.method == EIB_METHOD_NONE && choice.reason == EIB_REASON_ACPI_BCL_BAD_TYPE,
          "invalid_acpi_fallback_reports_acpi_reason");

    regs.ctl[0] = EIB_BXT_BLC_PWM_ENABLE;
    regs.freq[0] = 20000U;
    regs.duty[0] = 10500U;
    choice = eib_choose_method(&regs, true, &acpi);
    check(choice.method == EIB_METHOD_PWM && choice.reason == EIB_REASON_PWM_OK,
          "pwm_wins_when_both_valid");
}

static void test_acpi_levels(void) {
    int64_t raw_bad_type[] = {90, 50, -1, 50};
    int64_t raw_short[] = {90, 50, 60};
    int64_t raw_no_min[] = {0, 0, 0, 100};
    int64_t raw_zero[] = {0, 0, 0, 0};
    int64_t raw_scaled[] = {90, 50, 128, 0, 255};
    eib_acpi_info_t info = eib_parse_bcl(raw_bad_type, 4);
    eib_acpi_info_t short_info = eib_parse_bcl(raw_short, 3);
    eib_acpi_info_t no_min = eib_parse_bcl(raw_no_min, 4);
    eib_acpi_info_t zero = eib_parse_bcl(raw_zero, 4);
    eib_acpi_info_t scaled = eib_parse_bcl(raw_scaled, 5);

    check(!info.valid && info.reason == EIB_REASON_ACPI_BCL_BAD_LEVEL,
          "acpi_rejects_negative_bcl_entry");
    check(!short_info.valid && short_info.reason == EIB_REASON_ACPI_BCL_TOO_SHORT,
          "acpi_rejects_fewer_than_two_usable_levels");
    check(!no_min.valid && no_min.reason == EIB_REASON_ACPI_BCL_NO_READABLE_MIN,
          "acpi_rejects_zero_only_minimum");
    check(!zero.valid && zero.reason == EIB_REASON_ACPI_BCL_NO_READABLE_MIN,
          "acpi_rejects_all_zero_levels");
    check(scaled.valid && scaled.min_level == 128U && scaled.max_level == 255U,
          "acpi_accepts_non_100_scaled_levels");
    check(eib_acpi_value_to_level(&scaled, 128U) == EIB_LEVEL_MIN &&
              eib_acpi_value_to_level(&scaled, 255U) == EIB_LEVEL_MAX,
          "acpi_scaled_levels_map_to_logical_range");

    {
        int64_t raw[] = {90, 50, 100, 0, 50, 20, 80};
        eib_acpi_info_t acpi = eib_parse_bcl(raw, sizeof(raw) / sizeof(raw[0]));
        check(acpi.valid, "acpi_bcl_valid");
        check(acpi.count == 5U, "acpi_skips_two_presets");
        check(acpi.min_level == 20U && acpi.max_level == 100U,
              "acpi_sorts_and_finds_readable_minimum");
        check(acpi.levels[0] == 0U && acpi.levels[1] == 20U && acpi.levels[4] == 100U,
              "acpi_levels_are_sorted");
        check(eib_acpi_snap(&acpi, 35U) == 20U, "acpi_snap_low_midpoint");
        check(eib_acpi_snap(&acpi, 36U) == 50U, "acpi_snap_high_midpoint");
        check(eib_acpi_snap(&acpi, 1U) == 0U, "acpi_snap_below_range");
        check(eib_acpi_snap(&acpi, 255U) == 100U, "acpi_snap_above_range");
        check(eib_acpi_level_to_value(&acpi, 0U) == 20U, "acpi_logical_zero_maps_to_readable_min");
        check(eib_acpi_level_to_value(&acpi, 100U) == 100U, "acpi_logical_max_maps_to_bcl_max");
        check(eib_acpi_level_to_value(&acpi, 50U) == 50U, "acpi_mid_level_maps_to_nearest_allowed");
        check(eib_acpi_value_to_level(&acpi, 20U) == 0U, "acpi_min_value_reads_as_zero");
        check(eib_acpi_value_to_level(&acpi, 100U) == 100U, "acpi_max_value_reads_as_max");

        eib_acpi_set_bqc(&acpi, 0U);
        check(acpi.raw_bqc == 0U && acpi.current_value == 20U && acpi.current_level == 0U,
              "acpi_bqc_zero_clamped_to_readable_min");
        eib_acpi_set_bqc(&acpi, 120U);
        check(acpi.raw_bqc == 120U && acpi.current_value == 100U && acpi.current_level == 100U,
              "acpi_bqc_above_max_clamped");
        eib_acpi_set_bqc(&acpi, 60U);
        check(acpi.current_value == 60U && acpi.current_level == 50U,
              "acpi_bqc_maps_to_logical_level");
    }

    check(eib_reason_string(EIB_REASON_PWM_OK) != NULL &&
              eib_reason_string(EIB_REASON_ACPI_OK) != NULL &&
              eib_reason_string(EIB_REASON_ACPI_BCL_NO_READABLE_MIN) != NULL,
          "reason_strings_exist");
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
    for (unsigned int i = 0; i < 64; i++) {
        check(IODisplayBrightnessQueuePop(&queue, &action) == 1 && action == (int32_t)(i % 3) + 1,
              "queue_pop_before_wrap");
    }
    for (unsigned int i = 0; i < 64; i++)
        IODisplayBrightnessQueuePush(&queue, kIODisplayBrightnessActionCycle);
    for (unsigned int i = 0; i < 64; i++) {
        check(IODisplayBrightnessQueuePop(&queue, &action) == 1 &&
                  action == (int32_t)((i + 64) % 3) + 1,
              "queue_pop_after_wrap");
    }
    for (unsigned int i = 0; i < 64; i++) {
        check(IODisplayBrightnessQueuePop(&queue, &action) == 1 &&
                  action == kIODisplayBrightnessActionCycle,
              "queue_wrapped_actions");
    }
    check(queue.count == 0, "queue_empty_after_wrap");
}

int main(void) {
    test_pwm_math();
    test_key_steps();
    test_pwm_validation_and_choice();
    test_acpi_levels();
    test_action_queue_order();
    printf("SUMMARY checks=%d fails=%d\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
