/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p1_hw3_hda_match_test.c -- Host ASan/UBSan unit test for P1-HW-3:
 *   1. Parses Kernel/Extensions/EdenIntelHDA/Info.plist and verifies IOKit
 *      IOPCIPrimaryMatch / IOPCIClassMatch behavior for Intel Ice Lake HDA
 *      (8086:34C8, class 0401), standard HDA (class 0403), and non-HDA
 *      class 0401 devices (must NOT match).
 *   2. Verifies real-hardware Ice Lake + Realtek ALC256 controller/codec
 *      helpers in EdenIntelHDA_regs.h.
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../Kernel/Extensions/EdenIntelHDA/EdenIntelHDA_regs.h"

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

static char *read_file_all(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long sz = ftell(f);
    if (sz <= 0 || sz > (1024L * 1024L)) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    char *buf = (char *)malloc((size_t)sz + 1U);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t n = fread(buf, 1U, (size_t)sz, f);
    fclose(f);
    buf[n] = '\0';
    return buf;
}

static int extract_plist_string(const char *xml, const char *key, char *out, size_t out_sz) {
    char key_tag[128];
    int kn = snprintf(key_tag, sizeof(key_tag), "<key>%s</key>", key);
    if (kn <= 0 || (size_t)kn >= sizeof(key_tag))
        return 0;

    const char *p = strstr(xml, key_tag);
    if (!p)
        return 0;
    p += (size_t)kn;

    const char *s = strstr(p, "<string>");
    if (!s)
        return 0;
    s += strlen("<string>");

    const char *e = strstr(s, "</string>");
    if (!e)
        return 0;

    size_t oi = 0;
    while (s < e && oi + 1U < out_sz) {
        if ((size_t)(e - s) >= 5U && memcmp(s, "&amp;", 5U) == 0) {
            out[oi++] = '&';
            s += 5U;
        } else {
            out[oi++] = *s++;
        }
    }
    out[oi] = '\0';
    return 1;
}

/*
 * Matches a 32-bit target value against an IOKit space-separated hex match
 * string (e.g. "0x26688086 0x34c88086" or "0x04030000&0xffff0000").
 */
static int iokit_hex_list_matches(const char *match_str, uint32_t target) {
    if (!match_str || !*match_str)
        return 0;

    const char *p = match_str;
    while (*p) {
        while (*p && isspace((unsigned char)*p))
            p++;
        if (!*p)
            break;

        const char *tok_start = p;
        while (*p && !isspace((unsigned char)*p))
            p++;
        size_t tok_len = (size_t)(p - tok_start);
        if (tok_len == 0 || tok_len >= 64U)
            continue;

        char tok[64];
        memcpy(tok, tok_start, tok_len);
        tok[tok_len] = '\0';

        uint32_t want = 0;
        uint32_t mask = 0xFFFFFFFFU;
        char *amp = strchr(tok, '&');
        if (amp) {
            *amp = '\0';
            mask = (uint32_t)strtoul(amp + 1, NULL, 16);
        }
        want = (uint32_t)strtoul(tok, NULL, 16);

        if ((target & mask) == (want & mask))
            return 1;
    }
    return 0;
}

static int pci_personality_matches(const char *primary_match, const char *class_match,
                                   uint16_t vendor_id, uint16_t device_id, uint32_t class_code24,
                                   int *matched_primary_out, int *matched_class_out) {
    uint32_t dev_ven = ((uint32_t)device_id << 16) | (uint32_t)vendor_id;
    uint32_t cls32 = (class_code24 & 0x00FFFFFFU) << 8;
    int mp = iokit_hex_list_matches(primary_match, dev_ven);
    int mc = iokit_hex_list_matches(class_match, cls32);
    if (matched_primary_out)
        *matched_primary_out = mp;
    if (matched_class_out)
        *matched_class_out = mc;
    return (mp || mc) ? 1 : 0;
}

static void test_info_plist_matching(const char *plist_path) {
    char *xml = read_file_all(plist_path);
    check(xml != NULL, "info_plist_readable");
    if (!xml)
        return;

    char primary_match[512];
    char class_match[512];
    int has_primary =
        extract_plist_string(xml, "IOPCIPrimaryMatch", primary_match, sizeof(primary_match));
    int has_class = extract_plist_string(xml, "IOPCIClassMatch", class_match, sizeof(class_match));
    check(has_primary, "info_plist_has_IOPCIPrimaryMatch");
    check(has_class, "info_plist_has_IOPCIClassMatch");
    free(xml);
    if (!has_primary || !has_class)
        return;

    printf("INFO IOPCIPrimaryMatch=\"%s\" IOPCIClassMatch=\"%s\"\n", primary_match, class_match);

    int mp = 0, mc = 0;

    /* 1. Intel Ice Lake HDA (8086:34C8, class 040100) MUST match via PrimaryMatch only */
    int icl =
        pci_personality_matches(primary_match, class_match, 0x8086U, 0x34C8U, 0x040100U, &mp, &mc);
    check(icl == 1 && mp == 1 && mc == 0, "icl_8086_34c8_matches_primary_only");

    /* 2. Existing QEMU ICH6 (8086:2668) & ICH9 (8086:293E) class 040300 match */
    int ich6 =
        pci_personality_matches(primary_match, class_match, 0x8086U, 0x2668U, 0x040300U, &mp, &mc);
    check(ich6 == 1 && mp == 1 && mc == 1, "ich6_8086_2668_matches");

    int ich9 =
        pci_personality_matches(primary_match, class_match, 0x8086U, 0x293EU, 0x040300U, &mp, &mc);
    check(ich9 == 1 && mp == 1 && mc == 1, "ich9_8086_293e_matches");

    /* 3. Standard non-Intel HDA (class 040300) MUST match via IOPCIClassMatch */
    int std_hda =
        pci_personality_matches(primary_match, class_match, 0x1022U, 0x15E3U, 0x040300U, &mp, &mc);
    check(std_hda == 1 && mp == 0 && mc == 1, "std_class_0403_matches");

    /* 4. Non-HDA PCI device with class 040100 MUST NOT match */
    int non_hda =
        pci_personality_matches(primary_match, class_match, 0x1234U, 0x5678U, 0x040100U, &mp, &mc);
    check(non_hda == 0 && mp == 0 && mc == 0, "non_hda_class_0401_rejected");

    /* 5. Legacy Intel AC97 audio (8086:2415, class 040100) MUST NOT match */
    int ac97 =
        pci_personality_matches(primary_match, class_match, 0x8086U, 0x2415U, 0x040100U, &mp, &mc);
    check(ac97 == 0 && mp == 0 && mc == 0, "intel_ac97_class_0401_rejected");
}

static void test_hardware_helpers(void) {
    /* Intel cAVS PCH detection */
    check(hda_is_intel_cavs_device(0x8086U, 0x34C8U) == 1, "cavs_detect_icl_34c8");
    check(hda_is_intel_cavs_device(0x8086U, 0x293EU) == 0, "cavs_detect_ich9_false");
    check(hda_is_intel_cavs_device(0x8086U, 0x2668U) == 0, "cavs_detect_ich6_false");
    check(hda_is_intel_cavs_device(0x10ECU, 0x34C8U) == 0, "cavs_detect_non_intel_false");

    /* CORB/RIRB size capability selection */
    uint8_t code = 0xFFU;
    uint16_t entries = 0U;
    check(hda_select_ring_size(0x40U, &code, &entries) == 1 && code == 0x02U && entries == 256U,
          "ring_size_256");
    check(hda_select_ring_size(0x70U, &code, &entries) == 1 && code == 0x02U && entries == 256U,
          "ring_size_prefers_256");
    check(hda_select_ring_size(0x20U, &code, &entries) == 1 && code == 0x01U && entries == 16U,
          "ring_size_16");
    check(hda_select_ring_size(0x10U, &code, &entries) == 1 && code == 0x00U && entries == 2U,
          "ring_size_2");
    check(hda_select_ring_size(0x00U, &code, &entries) == 0, "ring_size_zero_cap_rejected");
    check(hda_select_ring_size(0x40U, NULL, &entries) == 0, "ring_size_null_rejected");

    /* RIRB unsolicited response detection */
    check(hda_rirb_is_unsolicited(0x0000000010EC0256ULL) == 0, "rirb_solicited");
    check(hda_rirb_is_unsolicited(0x0000001000000001ULL) == 1, "rirb_unsolicited");

    /* AFG / widget D0 power-state actual-state check */
    check(hda_power_state_is_d0(0x00U) == 1, "power_state_d0_act");
    check(hda_power_state_is_d0(0x30U) == 0, "power_state_d3_act_d0_set");
    check(hda_power_state_is_d0(0x33U) == 0, "power_state_d3_act_d3_set");

    /* Amp gain unmute payloads (Realtek ALC256 & QEMU hda-duplex) */
    check(hda_amp_unmute_payload(0x00055757U, 1, 0U) == 0xB057U, "amp_alc256_dac_0db");
    check(hda_amp_unmute_payload(0x80000000U, 1, 0U) == 0xB000U, "amp_alc256_pin_mute_only");
    check(hda_amp_unmute_payload(0x80000000U, 0, 1U) == 0x7100U, "amp_alc256_mix_in_idx1");
    check(hda_amp_unmute_payload(0x00024A4AU, 1, 0U) == 0xB04AU, "amp_qemu_dac_0db");
    check(hda_amp_unmute_payload(0x00003F7FU, 1, 0U) == 0xB03FU, "amp_clamps_offset_to_numsteps");

    /* ALC256 pin priority, no-connect rejection, HP_EN, and EAPD */
    const uint32_t alc_unused_cfg = 0x411111F0U; /* Port Conn=1 (NONE), DefDev=Speaker */
    const uint32_t alc_spk_cfg = 0x90170110U;    /* Port Conn=2 (FIXED), DefDev=Speaker */
    const uint32_t alc_hp_cfg = 0x04211020U;     /* Port Conn=0 (JACK), DefDev=HP Out */
    const uint32_t qemu_line_cfg = 0x01014010U;  /* Port Conn=0 (JACK), DefDev=Line Out */
    const uint32_t alc_mic_cfg = 0x90A60130U;    /* Port Conn=2 (FIXED), DefDev=Mic In */

    const uint32_t spk_cap = HDA_PIN_CAP_OUT | HDA_PIN_CAP_EAPD;
    const uint32_t hp_cap = HDA_PIN_CAP_OUT | HDA_PIN_CAP_HP_DRV;
    const uint32_t line_cap = HDA_PIN_CAP_OUT;
    const uint32_t mic_cap = HDA_PIN_CAP_IN;

    check(hda_pin_output_priority(alc_unused_cfg, spk_cap) == 0U, "pin_unused_noconnect_rejected");
    check(hda_pin_output_priority(alc_spk_cfg, spk_cap) == 100U, "pin_alc256_int_speaker_top");
    check(hda_pin_output_priority(alc_hp_cfg, hp_cap) == 80U, "pin_alc256_hp_second");
    check(hda_pin_output_priority(qemu_line_cfg, line_cap) == 70U, "pin_qemu_line_out");
    check(hda_pin_output_priority(alc_mic_cfg, mic_cap) == 0U, "pin_mic_not_output");
    check(hda_pin_input_priority(alc_mic_cfg, mic_cap) == 100U, "pin_alc256_int_mic_top");
    check(hda_pin_input_priority(alc_unused_cfg, mic_cap) == 0U, "pin_unused_input_rejected");

    check(hda_pin_output_ctrl_byte(alc_spk_cfg, spk_cap) == HDA_PIN_OUT_EN,
          "pin_ctrl_speaker_out_en_only");
    check(hda_pin_output_ctrl_byte(alc_hp_cfg, hp_cap) == (HDA_PIN_OUT_EN | HDA_PIN_HP_EN),
          "pin_ctrl_hp_out_and_hp_en");
    check(hda_pin_output_ctrl_byte(alc_spk_cfg, spk_cap | HDA_PIN_CAP_HP_DRV) == HDA_PIN_OUT_EN,
          "pin_ctrl_speaker_ignores_hp_drv");
    check(hda_pin_needs_eapd(spk_cap) == 1, "pin_eapd_speaker_required");
    check(hda_pin_needs_eapd(hp_cap) == 0, "pin_eapd_hp_not_required");

    /* Verb and format encoding sanity */
    check(hda_make_verb(0U, 0x14U, HDA_VERB_SET_EAPD_BTLENABLE, HDA_EAPD_ENABLE) == 0x01470C02U,
          "verb_make_eapd_enable");
    check(hda_make_verb(0U, 0x02U, HDA_VERB_SET_AMP_GAIN_MUTE, 0xB057U) == 0x0023B057U,
          "verb_make_set_amp");
    check(hda_encode_format(48000U, 2U, 16U) == 0x0011U, "fmt_48k_2ch_16b");
    check(hda_encode_format(44100U, 2U, 24U) == 0x4031U, "fmt_44k1_2ch_24b");
}

int main(int argc, char **argv) {
    const char *plist_path =
        (argc > 1 && argv[1] && argv[1][0]) ? argv[1] : "Kernel/Extensions/EdenIntelHDA/Info.plist";

    test_info_plist_matching(plist_path);
    test_hardware_helpers();

    printf("CHECKS=%d FAILS=%d\n", g_checks, g_fails);
    return (g_fails == 0) ? 0 : 1;
}
