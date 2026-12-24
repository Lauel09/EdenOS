/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p1_hw3_hda_match_test.c -- Host ASan/UBSan unit test for P1-HW-3:
 *   1. Parses Kernel/Extensions/EdenIntelHDA/Info.plist and verifies every PCI
 *      ID in the FreeBSD controller table (freebsd_hda_ctrl_table) is matched
 *      by IOPCIPrimaryMatch, while non-HDA class 0401 devices are rejected.
 *   2. Verifies real-hardware controller/codec helpers in EdenIntelHDA_regs.h
 *      and the FreeBSD-ported controller quirk table, pin association parser,
 *      ALC256 COEF quirk, and jack-sense redirection logic.
 *
 * Copyright (C) 2026 Siddharth Upadhyay.
 */

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../Kernel/Extensions/EdenIntelHDA/EdenIntelHDA_regs.h"
#include "../../../../Kernel/Extensions/EdenIntelHDA/freebsd_hda/freebsd_hda_codec.c"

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

    /* 1. Every PCI ID in the FreeBSD controller table MUST be matched by IOPCIPrimaryMatch */
    size_t ctrl_count = 0;
    const freebsd_hda_ctrl_t *ctrls = freebsd_hda_ctrl_table(&ctrl_count);
    check(ctrls != NULL && ctrl_count == 7U, "freebsd_ctrl_table_has_7_entries");

    for (size_t i = 0; i < ctrl_count; i++) {
        uint16_t vid = (uint16_t)(ctrls[i].model & 0xFFFFU);
        uint16_t did = (uint16_t)((ctrls[i].model >> 16U) & 0xFFFFU);
        int is_cavs = ((ctrls[i].quirks & HDAC_QUIRK_CAVS_CGCTL) != 0U) ? 1 : 0;
        uint32_t cls = is_cavs ? 0x040100U : 0x040300U;
        int matched = pci_personality_matches(primary_match, class_match, vid, did, cls, &mp, &mc);
        char cname[96];
        snprintf(cname, sizeof(cname), "plist_matches_ctrl_0x%08x", ctrls[i].model);
        check(matched == 1 && mp == 1 && (is_cavs ? (mc == 0) : (mc == 1)), cname);
    }

    /* 2. Standard non-Intel HDA (class 040300) MUST match via IOPCIClassMatch */
    int std_hda =
        pci_personality_matches(primary_match, class_match, 0x1022U, 0x15E3U, 0x040300U, &mp, &mc);
    check(std_hda == 1 && mp == 0 && mc == 1, "std_class_0403_matches");

    /* 3. Non-HDA PCI device with class 040100 MUST NOT match */
    int non_hda =
        pci_personality_matches(primary_match, class_match, 0x1234U, 0x5678U, 0x040100U, &mp, &mc);
    check(non_hda == 0 && mp == 0 && mc == 0, "non_hda_class_0401_rejected");

    /* 4. Legacy Intel AC97 audio (8086:2415, class 040100) MUST NOT match */
    int ac97 =
        pci_personality_matches(primary_match, class_match, 0x8086U, 0x2415U, 0x040100U, &mp, &mc);
    check(ac97 == 0 && mp == 0 && mc == 0, "intel_ac97_class_0401_rejected");
}

static void test_hardware_helpers(void) {
    /* FreeBSD hdac.c controller table lookup & quirks */
    const freebsd_hda_ctrl_t *icl = freebsd_hda_find_ctrl(0x8086U, 0x34C8U);
    const freebsd_hda_ctrl_t *cml = freebsd_hda_find_ctrl(0x8086U, 0x38C8U);
    const freebsd_hda_ctrl_t *cnl = freebsd_hda_find_ctrl(0x8086U, 0x9DC8U);
    const freebsd_hda_ctrl_t *tgl = freebsd_hda_find_ctrl(0x8086U, 0xA0C8U);
    const freebsd_hda_ctrl_t *adl = freebsd_hda_find_ctrl(0x8086U, 0x51C8U);
    const freebsd_hda_ctrl_t *ich9 = freebsd_hda_find_ctrl(0x8086U, 0x293EU);
    const freebsd_hda_ctrl_t *ich6 = freebsd_hda_find_ctrl(0x8086U, 0x2668U);
    const freebsd_hda_ctrl_t *unk = freebsd_hda_find_ctrl(0x10ECU, 0x34C8U);

    check(icl != NULL && (icl->quirks & HDAC_QUIRK_CAVS_CGCTL) != 0U &&
              (icl->quirks & HDAC_QUIRK_TCSEL_ZERO) != 0U &&
              (icl->quirks & HDAC_QUIRK_SNOOP_ENABLE) != 0U,
          "freebsd_ctrl_icl_34c8_cavs");
    check(cml != NULL && (cml->quirks & HDAC_QUIRK_CAVS_CGCTL) != 0U, "freebsd_ctrl_cml_38c8_cavs");
    check(cnl != NULL && (cnl->quirks & HDAC_QUIRK_CAVS_CGCTL) != 0U, "freebsd_ctrl_cnl_9dc8_cavs");
    check(tgl != NULL && (tgl->quirks & HDAC_QUIRK_CAVS_CGCTL) != 0U, "freebsd_ctrl_tgl_a0c8_cavs");
    check(adl != NULL && (adl->quirks & HDAC_QUIRK_CAVS_CGCTL) != 0U, "freebsd_ctrl_adl_51c8_cavs");
    check(ich9 != NULL && (ich9->quirks & HDAC_QUIRK_CAVS_CGCTL) == 0U &&
              (ich9->quirks & HDAC_QUIRK_TCSEL_ZERO) != 0U,
          "freebsd_ctrl_ich9_non_cavs");
    check(ich6 != NULL && (ich6->quirks & HDAC_QUIRK_CAVS_CGCTL) == 0U,
          "freebsd_ctrl_ich6_non_cavs");
    check(unk == NULL, "freebsd_ctrl_unknown_null");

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

    /* FreeBSD pin output control & EAPD helpers */
    const uint32_t alc_spk_cfg = 0x90170110U;
    const uint32_t alc_hp_cfg = 0x04211020U;
    const uint32_t spk_cap = HDA_PARAM_PIN_CAP_OUTPUT_CAP | HDA_PARAM_PIN_CAP_EAPD_CAP;
    const uint32_t hp_cap = HDA_PARAM_PIN_CAP_OUTPUT_CAP | HDA_PARAM_PIN_CAP_HEADPHONE_CAP;

    check(freebsd_hda_pin_output_ctrl(alc_spk_cfg, spk_cap) ==
              HDA_CMD_SET_PIN_WIDGET_CTRL_OUT_ENABLE,
          "pin_ctrl_speaker_out_en_only");
    check(freebsd_hda_pin_output_ctrl(alc_hp_cfg, hp_cap) ==
              (HDA_CMD_SET_PIN_WIDGET_CTRL_OUT_ENABLE | HDA_CMD_SET_PIN_WIDGET_CTRL_HPHN_ENABLE),
          "pin_ctrl_hp_out_and_hp_en");
    check(freebsd_hda_pin_output_ctrl(alc_spk_cfg, spk_cap | HDA_PARAM_PIN_CAP_HEADPHONE_CAP) ==
              HDA_CMD_SET_PIN_WIDGET_CTRL_OUT_ENABLE,
          "pin_ctrl_speaker_ignores_hp_drv");
    check(freebsd_hda_pin_needs_eapd(spk_cap, 0U) == 1, "pin_eapd_speaker_required");
    check(freebsd_hda_pin_needs_eapd(hp_cap, 0U) == 0, "pin_eapd_hp_not_required");

    /* Verb and format encoding sanity */
    check(hda_make_verb(0U, 0x14U, HDA_VERB_SET_EAPD_BTLENABLE, HDA_EAPD_ENABLE) == 0x01470C02U,
          "verb_make_eapd_enable");
    check(hda_make_verb(0U, 0x02U, HDA_VERB_SET_AMP_GAIN_MUTE, 0xB057U) == 0x0023B057U,
          "verb_make_set_amp");
    check(hda_encode_format(48000U, 2U, 16U) == 0x0011U, "fmt_48k_2ch_16b");
    check(hda_encode_format(44100U, 2U, 24U) == 0x4031U, "fmt_44k1_2ch_24b");
}

typedef struct mock_verb_log {
    uint32_t verbs[16];
    uint32_t count;
    uint32_t coef_read_val;
    uint32_t pin_sense_val;
    int fail_next;
} mock_verb_log_t;

static int mock_send_verb(void *ctx, uint32_t verb, uint32_t *resp_out) {
    mock_verb_log_t *log = (mock_verb_log_t *)ctx;
    if (!log || log->fail_next)
        return 0;
    if (log->count < 16U)
        log->verbs[log->count++] = verb;
    if (resp_out) {
        uint32_t verb_hi = (verb >> 16U) & 0x0fU;
        uint32_t verb12 = (verb >> 8U) & 0xfffU;
        if (verb_hi == 0x0cU)
            *resp_out = log->coef_read_val;
        else if (verb12 == HDA_CMD_VERB_GET_PIN_SENSE)
            *resp_out = log->pin_sense_val;
        else
            *resp_out = 0U;
    }
    return 1;
}

static void test_freebsd_hda_alc256_and_qemu(void) {
    /* 1. Realtek ALC256 (0x10ec0256) topology: Speaker + seq=15 HP hpredir + Mic + assoc=0 */
    freebsd_hda_widget_t alc256[7];
    memset(alc256, 0, sizeof(alc256));

    alc256[0].nid = 0x02U;
    alc256[0].wtype = FREEBSD_HDA_WTYPE_AUDIO_OUT;

    /* Unused pin (connectivity=NONE) */
    alc256[1].nid = 0x17U;
    alc256[1].wtype = FREEBSD_HDA_WTYPE_PIN_COMPLEX;
    alc256[1].cfg_default = 0x411111f0U;
    alc256[1].pin_cap = HDA_PARAM_PIN_CAP_OUTPUT_CAP;

    /* Disabled association-0 speaker pin (must be ignored by FreeBSD parser) */
    alc256[2].nid = 0x1bU;
    alc256[2].wtype = FREEBSD_HDA_WTYPE_PIN_COMPLEX;
    alc256[2].cfg_default = 0x90170100U;
    alc256[2].pin_cap = HDA_PARAM_PIN_CAP_OUTPUT_CAP | HDA_PARAM_PIN_CAP_EAPD_CAP;

    /* Internal speaker (assoc=1, seq=0, fixed, EAPD) */
    alc256[3].nid = 0x14U;
    alc256[3].wtype = FREEBSD_HDA_WTYPE_PIN_COMPLEX;
    alc256[3].cfg_default = 0x90170110U;
    alc256[3].pin_cap = HDA_PARAM_PIN_CAP_OUTPUT_CAP | HDA_PARAM_PIN_CAP_EAPD_CAP;

    /* Combo headphone jack (assoc=1, seq=15 -> FreeBSD hpredir, HP_DRV + presence detect) */
    alc256[4].nid = 0x21U;
    alc256[4].wtype = FREEBSD_HDA_WTYPE_PIN_COMPLEX;
    alc256[4].cfg_default = 0x0421101fU;
    alc256[4].pin_cap = HDA_PARAM_PIN_CAP_OUTPUT_CAP | HDA_PARAM_PIN_CAP_HEADPHONE_CAP |
                        HDA_PARAM_PIN_CAP_PRESENCE_DETECT_CAP;

    /* Internal mic (assoc=3, seq=0, fixed, VREF80) */
    alc256[5].nid = 0x12U;
    alc256[5].wtype = FREEBSD_HDA_WTYPE_PIN_COMPLEX;
    alc256[5].cfg_default = 0x90a60130U;
    alc256[5].pin_cap = HDA_PARAM_PIN_CAP_INPUT_CAP | HDA_PARAM_PIN_CAP_VREF_CTRL_80;

    /* Digital SPDIF pin (assoc=4, seq=0) must not override analog output */
    alc256[6].nid = 0x1eU;
    alc256[6].wtype = FREEBSD_HDA_WTYPE_PIN_COMPLEX;
    alc256[6].cfg_default = 0x18460040U;
    alc256[6].pin_cap = HDA_PARAM_PIN_CAP_OUTPUT_CAP;

    freebsd_hda_route_t route;
    int ok = freebsd_hda_audio_as_parse(alc256, 7U, HDA_CODEC_ALC256, &route);
    check(ok == 1, "freebsd_alc256_parse_ok");
    check(route.out_as_id == 1U && route.out_pin_nid == 0x14U, "freebsd_alc256_speaker_selected");
    check(route.out_pin_ctrl == HDA_CMD_SET_PIN_WIDGET_CTRL_OUT_ENABLE,
          "freebsd_alc256_speaker_ctrl");
    check(route.out_pin_eapd == 1U, "freebsd_alc256_speaker_eapd");
    check(route.as[1].hpredir == 0x21U, "freebsd_alc256_hpredir_seq15");
    check(route.hp_pin_nid == 0x21U, "freebsd_alc256_hp_selected");
    check(route.hp_pin_ctrl ==
              (HDA_CMD_SET_PIN_WIDGET_CTRL_OUT_ENABLE | HDA_CMD_SET_PIN_WIDGET_CTRL_HPHN_ENABLE),
          "freebsd_alc256_hp_ctrl");
    check(route.hp_jack_sense == 1U, "freebsd_alc256_hp_jack_sense");
    check(route.in_as_id == 3U && route.in_pin_nid == 0x12U, "freebsd_alc256_mic_selected");
    check(route.in_pin_ctrl ==
              (HDA_CMD_SET_PIN_WIDGET_CTRL_IN_ENABLE | HDA_CMD_SET_PIN_WIDGET_CTRL_VREF_ENABLE_80),
          "freebsd_alc256_mic_vref80");
    check((route.quirks & HDAA_QUIRK_IVREF80) != 0U, "freebsd_alc256_quirk_ivref80");

    /* FreeBSD hdaa_patch_direct() ALC256 COEF 0x20:0x46 |= 0x3000 quirk */
    mock_verb_log_t vlog;
    memset(&vlog, 0, sizeof(vlog));
    vlog.coef_read_val = 0x0004U;
    int patched = freebsd_hda_patch_direct(0U, HDA_CODEC_ALC256, 0U, mock_send_verb, &vlog);
    check(patched == 1 && vlog.count == 4U, "freebsd_alc256_patch_direct_applied");
    check(vlog.verbs[0] == HDA_CMD_SET_COEFF_INDEX(0U, 0x20U, 0x46U), "freebsd_alc256_coef_idx1");
    check(vlog.verbs[1] == HDA_CMD_GET_PROCESSING_COEFF(0U, 0x20U), "freebsd_alc256_coef_read");
    check(vlog.verbs[2] == HDA_CMD_SET_COEFF_INDEX(0U, 0x20U, 0x46U), "freebsd_alc256_coef_idx2");
    check(vlog.verbs[3] == HDA_CMD_SET_PROCESSING_COEFF(0U, 0x20U, 0x3004U),
          "freebsd_alc256_coef_write_or_3000");

    /* FreeBSD hdaa.c jack-sense redirection: init (unplugged) -> plug -> unplug -> unsol match */
    memset(&vlog, 0, sizeof(vlog));
    vlog.pin_sense_val = 0x00000000U; /* unplugged initially */
    int js_init = freebsd_hda_jack_sense_init(0U, &route, mock_send_verb, &vlog);
    check(js_init == 1 && route.hp_plugged == 0U && route.hp_unsol_tag == FREEBSD_HDA_HP_UNSOL_TAG,
          "freebsd_jack_sense_init_unplugged");
    check(vlog.count == 5U && vlog.verbs[0] == HDA_CMD_SET_UNSOLICITED_RESPONSE(
                                                   0U, 0x21U,
                                                   HDA_CMD_SET_UNSOLICITED_RESPONSE_ENABLE |
                                                       FREEBSD_HDA_HP_UNSOL_TAG),
          "freebsd_jack_sense_unsol_enable_verb");
    check(vlog.verbs[1] == HDA_CMD_GET_PIN_SENSE(0U, 0x21U), "freebsd_jack_sense_poll_verb");
    check(vlog.verbs[2] == HDA_CMD_SET_PIN_WIDGET_CTRL(0U, 0x21U, 0x00U),
          "freebsd_jack_sense_unplugged_hp_muted");
    check(vlog.verbs[3] ==
              HDA_CMD_SET_PIN_WIDGET_CTRL(0U, 0x14U, HDA_CMD_SET_PIN_WIDGET_CTRL_OUT_ENABLE),
          "freebsd_jack_sense_unplugged_spk_active");
    check(vlog.verbs[4] == HDA_CMD_SET_EAPD_BTL_ENABLE(0U, 0x14U, HDA_CMD_SET_EAPD_BTL_ENABLE_EAPD),
          "freebsd_jack_sense_unplugged_spk_eapd_on");

    /* Headphone plugged: mute speaker + EAPD off, enable HP */
    memset(&vlog, 0, sizeof(vlog));
    vlog.pin_sense_val = HDA_CMD_GET_PIN_SENSE_PRESENCE_DETECT;
    int js_plug = freebsd_hda_jack_sense_poll(0U, &route, mock_send_verb, &vlog);
    check(js_plug == 1 && route.hp_plugged == 1U, "freebsd_jack_sense_plugged_state");
    check(vlog.count == 4U && vlog.verbs[0] == HDA_CMD_GET_PIN_SENSE(0U, 0x21U),
          "freebsd_jack_sense_plugged_sense_verb");
    check(vlog.verbs[1] == HDA_CMD_SET_PIN_WIDGET_CTRL(0U, 0x14U, 0x00U),
          "freebsd_jack_sense_plugged_spk_muted");
    check(vlog.verbs[2] == HDA_CMD_SET_EAPD_BTL_ENABLE(0U, 0x14U, 0x00U),
          "freebsd_jack_sense_plugged_spk_eapd_off");
    check(vlog.verbs[3] == HDA_CMD_SET_PIN_WIDGET_CTRL(0U, 0x21U,
                                                       HDA_CMD_SET_PIN_WIDGET_CTRL_OUT_ENABLE |
                                                           HDA_CMD_SET_PIN_WIDGET_CTRL_HPHN_ENABLE),
          "freebsd_jack_sense_plugged_hp_active");

    /* Headphone unplugged again: mute HP, unmute speaker + EAPD on */
    memset(&vlog, 0, sizeof(vlog));
    vlog.pin_sense_val = 0x00000000U;
    int js_unplug = freebsd_hda_jack_sense_poll(0U, &route, mock_send_verb, &vlog);
    check(js_unplug == 1 && route.hp_plugged == 0U && vlog.count == 4U &&
              vlog.verbs[1] == HDA_CMD_SET_PIN_WIDGET_CTRL(0U, 0x21U, 0x00U) &&
              vlog.verbs[2] ==
                  HDA_CMD_SET_PIN_WIDGET_CTRL(0U, 0x14U, HDA_CMD_SET_PIN_WIDGET_CTRL_OUT_ENABLE),
          "freebsd_jack_sense_unplug_restores_spk");

    /* Unsolicited RIRB entry tag + codec matching */
    uint64_t hp_unsol_entry = ((uint64_t)(HDA_RIRB_RESPONSE_EX_UNSOLICITED | 0U) << 32U) |
                              ((uint64_t)FREEBSD_HDA_HP_UNSOL_TAG << 26U);
    uint64_t wrong_tag_entry =
        ((uint64_t)(HDA_RIRB_RESPONSE_EX_UNSOLICITED | 0U) << 32U) | ((uint64_t)0x05U << 26U);
    uint64_t wrong_cad_entry = ((uint64_t)(HDA_RIRB_RESPONSE_EX_UNSOLICITED | 2U) << 32U) |
                               ((uint64_t)FREEBSD_HDA_HP_UNSOL_TAG << 26U);
    uint64_t solicited_entry = ((uint64_t)FREEBSD_HDA_HP_UNSOL_TAG << 26U);
    check(freebsd_hda_unsol_is_hp_event(&route, 0U, hp_unsol_entry) == 1,
          "freebsd_unsol_matches_hp_event");
    check(freebsd_hda_unsol_is_hp_event(&route, 0U, wrong_tag_entry) == 0,
          "freebsd_unsol_rejects_wrong_tag");
    check(freebsd_hda_unsol_is_hp_event(&route, 0U, wrong_cad_entry) == 0,
          "freebsd_unsol_rejects_wrong_cad");
    check(freebsd_hda_unsol_is_hp_event(&route, 0U, solicited_entry) == 0,
          "freebsd_unsol_rejects_solicited");

    /* 2. QEMU hda-duplex topology (no HP jack sense -> jack-sense helpers are no-ops) */
    freebsd_hda_widget_t qemu[4];
    memset(qemu, 0, sizeof(qemu));
    qemu[0].nid = 0x02U;
    qemu[0].wtype = FREEBSD_HDA_WTYPE_AUDIO_OUT;
    qemu[1].nid = 0x03U;
    qemu[1].wtype = FREEBSD_HDA_WTYPE_PIN_COMPLEX;
    qemu[1].cfg_default = 0x01014010U; /* Jack Line Out, assoc=1, seq=0 */
    qemu[1].pin_cap = HDA_PARAM_PIN_CAP_OUTPUT_CAP;
    qemu[2].nid = 0x04U;
    qemu[2].wtype = FREEBSD_HDA_WTYPE_AUDIO_IN;
    qemu[3].nid = 0x05U;
    qemu[3].wtype = FREEBSD_HDA_WTYPE_PIN_COMPLEX;
    qemu[3].cfg_default = 0x01813020U; /* Jack Line In, assoc=2, seq=0 */
    qemu[3].pin_cap = HDA_PARAM_PIN_CAP_INPUT_CAP;

    ok = freebsd_hda_audio_as_parse(qemu, 4U, 0x1af40022U, &route);
    check(ok == 1, "freebsd_qemu_duplex_parse_ok");
    check(route.out_pin_nid == 0x03U && route.hp_pin_nid == 0U, "freebsd_qemu_duplex_out_pin");
    check(route.in_pin_nid == 0x05U && route.in_pin_ctrl == HDA_CMD_SET_PIN_WIDGET_CTRL_IN_ENABLE,
          "freebsd_qemu_duplex_in_pin");

    memset(&vlog, 0, sizeof(vlog));
    patched = freebsd_hda_patch_direct(0U, 0x1af40022U, 0U, mock_send_verb, &vlog);
    check(patched == 0 && vlog.count == 0U, "freebsd_qemu_duplex_no_alc_quirk");

    memset(&vlog, 0, sizeof(vlog));
    check(freebsd_hda_jack_sense_init(0U, &route, mock_send_verb, &vlog) == 0 && vlog.count == 0U,
          "freebsd_qemu_duplex_jack_sense_noop");

    /* 3. Malformed / empty / oversized graphs (ASan/UBSan safety) */
    check(freebsd_hda_audio_as_parse(NULL, 0U, 0U, &route) == 0, "freebsd_null_widgets_safe");
    check(freebsd_hda_audio_as_parse(qemu, 0U, 0U, &route) == 0, "freebsd_empty_widgets_safe");
    check(freebsd_hda_audio_as_parse(qemu, 4U, 0U, NULL) == 0, "freebsd_null_route_safe");

    freebsd_hda_widget_t malformed[3];
    memset(malformed, 0, sizeof(malformed));
    malformed[0].nid = 0x00U;
    malformed[0].wtype = FREEBSD_HDA_WTYPE_PIN_COMPLEX;
    malformed[0].cfg_default = 0x90170110U;
    malformed[0].pin_cap = HDA_PARAM_PIN_CAP_OUTPUT_CAP;
    malformed[1].nid = 0x10U;
    malformed[1].wtype = FREEBSD_HDA_WTYPE_PIN_COMPLEX;
    malformed[1].cfg_default = 0x411111f0U;
    malformed[1].pin_cap = HDA_PARAM_PIN_CAP_OUTPUT_CAP;
    malformed[2].nid = 0x11U;
    malformed[2].wtype = FREEBSD_HDA_WTYPE_PIN_COMPLEX;
    malformed[2].cfg_default = 0x90170100U; /* assoc=0 */
    malformed[2].pin_cap = HDA_PARAM_PIN_CAP_OUTPUT_CAP;
    check(freebsd_hda_audio_as_parse(malformed, 3U, HDA_CODEC_ALC256, &route) == 0,
          "freebsd_malformed_all_ignored");
    check(freebsd_hda_patch_direct(0U, HDA_CODEC_ALC256, 0U, NULL, NULL) == 0,
          "freebsd_patch_direct_null_fn_safe");
    check(freebsd_hda_jack_sense_init(0U, NULL, mock_send_verb, &vlog) == 0,
          "freebsd_jack_sense_null_route_safe");
}

int main(int argc, char **argv) {
    const char *plist_path =
        (argc > 1 && argv[1] && argv[1][0]) ? argv[1] : "Kernel/Extensions/EdenIntelHDA/Info.plist";

    test_info_plist_matching(plist_path);
    test_hardware_helpers();
    test_freebsd_hda_alc256_and_qemu();

    printf("CHECKS=%d FAILS=%d\n", g_checks, g_fails);
    return (g_fails == 0) ? 0 : 1;
}
