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
 * Ported from FreeBSD sys/dev/sound/pci/hda/hdac.c (hdac_devices[]),
 * sys/dev/sound/pci/hda/hdaa.c (hdaa_audio_as_parse, hdaa_hpredir_handler),
 * and sys/dev/sound/pci/hda/hdaa_patches.c (hdaa_patch_direct, SVN r351231).
 */

#include "freebsd_hda_codec.h"

#include <string.h>

/*
 * Ported controller table from FreeBSD sys/dev/sound/pci/hda/hdac.c
 * covering Intel ICH6/ICH9 (QEMU + legacy) and Intel cAVS PCH controllers
 * (Cannon Lake, Ice Lake, Comet Lake, Tiger Lake, Alder Lake).
 */
static const freebsd_hda_ctrl_t g_freebsd_hda_ctrls[] = {
    {
        HDA_INTEL_ICH6,
        "Intel 82801G (ICH6/ICH7)",
        HDAC_QUIRK_64BIT | HDAC_QUIRK_TCSEL_ZERO | HDAC_QUIRK_SNOOP_ENABLE,
    },
    {
        HDA_INTEL_ICH9,
        "Intel 82801I (ICH9)",
        HDAC_QUIRK_64BIT | HDAC_QUIRK_TCSEL_ZERO | HDAC_QUIRK_SNOOP_ENABLE,
    },
    {
        HDA_INTEL_CNLK,
        "Intel Cannon Lake-LP cAVS",
        HDAC_QUIRK_64BIT | HDAC_QUIRK_MSI | HDAC_QUIRK_TCSEL_ZERO | HDAC_QUIRK_SNOOP_ENABLE |
            HDAC_QUIRK_CAVS_CGCTL,
    },
    {
        HDA_INTEL_ICLLP,
        "Intel Ice Lake-LP cAVS",
        HDAC_QUIRK_64BIT | HDAC_QUIRK_MSI | HDAC_QUIRK_TCSEL_ZERO | HDAC_QUIRK_SNOOP_ENABLE |
            HDAC_QUIRK_CAVS_CGCTL,
    },
    {
        HDA_INTEL_CMLLP,
        "Intel Comet Lake-LP cAVS",
        HDAC_QUIRK_64BIT | HDAC_QUIRK_MSI | HDAC_QUIRK_TCSEL_ZERO | HDAC_QUIRK_SNOOP_ENABLE |
            HDAC_QUIRK_CAVS_CGCTL,
    },
    {
        HDA_INTEL_TGLLP,
        "Intel Tiger Lake-LP cAVS",
        HDAC_QUIRK_64BIT | HDAC_QUIRK_MSI | HDAC_QUIRK_TCSEL_ZERO | HDAC_QUIRK_SNOOP_ENABLE |
            HDAC_QUIRK_CAVS_CGCTL,
    },
    {
        HDA_INTEL_ADLLP,
        "Intel Alder Lake-LP cAVS",
        HDAC_QUIRK_64BIT | HDAC_QUIRK_MSI | HDAC_QUIRK_TCSEL_ZERO | HDAC_QUIRK_SNOOP_ENABLE |
            HDAC_QUIRK_CAVS_CGCTL,
    },
};

const freebsd_hda_ctrl_t *freebsd_hda_ctrl_table(size_t *count_out) {
    if (count_out)
        *count_out = sizeof(g_freebsd_hda_ctrls) / sizeof(g_freebsd_hda_ctrls[0]);
    return g_freebsd_hda_ctrls;
}

const freebsd_hda_ctrl_t *freebsd_hda_find_ctrl(uint16_t vendor_id, uint16_t device_id) {
    uint32_t model = ((uint32_t)device_id << 16U) | (uint32_t)vendor_id;
    size_t count = sizeof(g_freebsd_hda_ctrls) / sizeof(g_freebsd_hda_ctrls[0]);
    for (size_t i = 0; i < count; i++) {
        if (g_freebsd_hda_ctrls[i].model == model)
            return &g_freebsd_hda_ctrls[i];
    }
    return NULL;
}

void freebsd_hda_parse_pin_config(uint32_t cfg_default, freebsd_hda_pin_cfg_t *out) {
    if (!out)
        return;

    out->connectivity = (uint8_t)((cfg_default & HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_MASK) >>
                                  HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_SHIFT);
    out->location = (uint8_t)((cfg_default & HDA_CONFIG_DEFAULTCONF_LOCATION_MASK) >>
                              HDA_CONFIG_DEFAULTCONF_LOCATION_SHIFT);
    out->device = (uint8_t)((cfg_default & HDA_CONFIG_DEFAULTCONF_DEVICE_MASK) >>
                            HDA_CONFIG_DEFAULTCONF_DEVICE_SHIFT);
    out->conn_type = (uint8_t)((cfg_default & HDA_CONFIG_DEFAULTCONF_CONNECTION_TYPE_MASK) >>
                               HDA_CONFIG_DEFAULTCONF_CONNECTION_TYPE_SHIFT);
    out->color = (uint8_t)((cfg_default & HDA_CONFIG_DEFAULTCONF_COLOR_MASK) >>
                           HDA_CONFIG_DEFAULTCONF_COLOR_SHIFT);
    out->misc = (uint8_t)((cfg_default & HDA_CONFIG_DEFAULTCONF_MISC_MASK) >>
                          HDA_CONFIG_DEFAULTCONF_MISC_SHIFT);
    out->association = (uint8_t)((cfg_default & HDA_CONFIG_DEFAULTCONF_ASSOCIATION_MASK) >>
                                 HDA_CONFIG_DEFAULTCONF_ASSOCIATION_SHIFT);
    out->sequence = (uint8_t)((cfg_default & HDA_CONFIG_DEFAULTCONF_SEQUENCE_MASK) >>
                              HDA_CONFIG_DEFAULTCONF_SEQUENCE_SHIFT);
    out->no_presence = (uint8_t)((out->misc & HDA_CONFIG_DEFAULTCONF_MISC_NO_PRESENCE) != 0U);
}

static int freebsd_hda_device_is_digital(uint8_t device) {
    return (device == HDA_CONFIG_DEFAULTCONF_DEVICE_SPDIF_OUT ||
            device == HDA_CONFIG_DEFAULTCONF_DEVICE_DIGITAL_OTHER_OUT ||
            device == HDA_CONFIG_DEFAULTCONF_DEVICE_SPDIF_IN ||
            device == HDA_CONFIG_DEFAULTCONF_DEVICE_DIGITAL_OTHER_IN)
               ? 1
               : 0;
}

static freebsd_hda_as_dir_t freebsd_hda_pin_direction(uint8_t device, uint32_t pin_cap) {
    switch (device) {
    case HDA_CONFIG_DEFAULTCONF_DEVICE_LINE_OUT:
    case HDA_CONFIG_DEFAULTCONF_DEVICE_SPEAKER:
    case HDA_CONFIG_DEFAULTCONF_DEVICE_HP_OUT:
    case HDA_CONFIG_DEFAULTCONF_DEVICE_SPDIF_OUT:
    case HDA_CONFIG_DEFAULTCONF_DEVICE_DIGITAL_OTHER_OUT:
        if ((pin_cap & HDA_PARAM_PIN_CAP_OUTPUT_CAP) != 0U)
            return FREEBSD_HDA_AS_DIR_OUT;
        return FREEBSD_HDA_AS_DIR_NONE;
    case HDA_CONFIG_DEFAULTCONF_DEVICE_LINE_IN:
    case HDA_CONFIG_DEFAULTCONF_DEVICE_AUX:
    case HDA_CONFIG_DEFAULTCONF_DEVICE_CD:
    case HDA_CONFIG_DEFAULTCONF_DEVICE_MIC_IN:
    case HDA_CONFIG_DEFAULTCONF_DEVICE_SPDIF_IN:
    case HDA_CONFIG_DEFAULTCONF_DEVICE_DIGITAL_OTHER_IN:
        if ((pin_cap & HDA_PARAM_PIN_CAP_INPUT_CAP) != 0U)
            return FREEBSD_HDA_AS_DIR_IN;
        return FREEBSD_HDA_AS_DIR_NONE;
    default:
        return FREEBSD_HDA_AS_DIR_NONE;
    }
}

uint8_t freebsd_hda_pin_output_ctrl(uint32_t cfg_default, uint32_t pin_cap) {
    freebsd_hda_pin_cfg_t pc;
    freebsd_hda_parse_pin_config(cfg_default, &pc);

    uint8_t ctrl = HDA_CMD_SET_PIN_WIDGET_CTRL_OUT_ENABLE;
    if (pc.device == HDA_CONFIG_DEFAULTCONF_DEVICE_HP_OUT &&
        (pin_cap & HDA_PARAM_PIN_CAP_HEADPHONE_CAP) != 0U) {
        ctrl |= HDA_CMD_SET_PIN_WIDGET_CTRL_HPHN_ENABLE;
    }
    return ctrl;
}

uint8_t freebsd_hda_pin_input_ctrl(uint32_t cfg_default, uint32_t pin_cap) {
    freebsd_hda_pin_cfg_t pc;
    freebsd_hda_parse_pin_config(cfg_default, &pc);

    uint8_t ctrl = HDA_CMD_SET_PIN_WIDGET_CTRL_IN_ENABLE;
    if (pc.device == HDA_CONFIG_DEFAULTCONF_DEVICE_MIC_IN) {
        if ((pin_cap & HDA_PARAM_PIN_CAP_VREF_CTRL_80) != 0U)
            ctrl |= HDA_CMD_SET_PIN_WIDGET_CTRL_VREF_ENABLE_80;
        else if ((pin_cap & HDA_PARAM_PIN_CAP_VREF_CTRL_50) != 0U)
            ctrl |= HDA_CMD_SET_PIN_WIDGET_CTRL_VREF_ENABLE_50;
    }
    return ctrl;
}

int freebsd_hda_pin_needs_eapd(uint32_t pin_cap, uint32_t quirks) {
    (void)quirks;
    return ((pin_cap & HDA_PARAM_PIN_CAP_EAPD_CAP) != 0U) ? 1 : 0;
}

int freebsd_hda_pin_has_jack_sense(uint32_t cfg_default, uint32_t pin_cap) {
    freebsd_hda_pin_cfg_t pc;
    freebsd_hda_parse_pin_config(cfg_default, &pc);

    if (pc.connectivity != HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_JACK &&
        pc.connectivity != HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_BOTH) {
        return 0;
    }
    if (pc.no_presence != 0U)
        return 0;
    return ((pin_cap & HDA_PARAM_PIN_CAP_PRESENCE_DETECT_CAP) != 0U) ? 1 : 0;
}

static const freebsd_hda_widget_t *find_widget_by_nid(const freebsd_hda_widget_t *widgets,
                                                      uint32_t count, uint8_t nid) {
    for (uint32_t i = 0; i < count; i++) {
        if (widgets[i].nid == nid)
            return &widgets[i];
    }
    return NULL;
}

static uint32_t score_out_pin(const freebsd_hda_pin_cfg_t *pc) {
    if (pc->connectivity == HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_NONE || pc->association == 0U)
        return 0U;
    if (pc->device == HDA_CONFIG_DEFAULTCONF_DEVICE_SPEAKER) {
        return (pc->connectivity == HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_FIXED) ? 100U : 90U;
    }
    if (pc->device == HDA_CONFIG_DEFAULTCONF_DEVICE_HP_OUT)
        return 80U;
    if (pc->device == HDA_CONFIG_DEFAULTCONF_DEVICE_LINE_OUT)
        return 70U;
    return 0U;
}

static uint32_t score_in_pin(const freebsd_hda_pin_cfg_t *pc) {
    if (pc->connectivity == HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_NONE || pc->association == 0U)
        return 0U;
    if (pc->device == HDA_CONFIG_DEFAULTCONF_DEVICE_MIC_IN) {
        return (pc->connectivity == HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_FIXED) ? 100U : 90U;
    }
    if (pc->device == HDA_CONFIG_DEFAULTCONF_DEVICE_LINE_IN)
        return 70U;
    if (pc->device == HDA_CONFIG_DEFAULTCONF_DEVICE_AUX ||
        pc->device == HDA_CONFIG_DEFAULTCONF_DEVICE_CD) {
        return 50U;
    }
    return 0U;
}

/*
 * Ported from FreeBSD hdaa_audio_as_parse() (sys/dev/sound/pci/hda/hdaa.c):
 * Groups active pins into associations (as=1..15) ordered by sequence (0..15),
 * detects FreeBSD headphone redirection (seq=15 HP_OUT sharing an output AS),
 * and selects primary output, secondary headphone, and primary input pins.
 */
int freebsd_hda_audio_as_parse(const freebsd_hda_widget_t *widgets, uint32_t widget_count,
                               uint32_t codec_id, freebsd_hda_route_t *route) {
    if (!route)
        return 0;

    memset(route, 0, sizeof(*route));
    if (!widgets || widget_count == 0U)
        return 0;

    uint32_t limit =
        (widget_count > FREEBSD_HDA_MAX_WIDGETS) ? FREEBSD_HDA_MAX_WIDGETS : widget_count;

    if (codec_id == HDA_CODEC_ALC256 || codec_id == HDA_CODEC_ALC285) {
        route->quirks |= HDAA_QUIRK_IVREF80;
    }

    /* Pass 1: Build association table per FreeBSD hdaa_audio_as_parse() */
    for (uint32_t i = 0; i < limit; i++) {
        const freebsd_hda_widget_t *w = &widgets[i];
        if (w->nid == 0U || w->wtype != FREEBSD_HDA_WTYPE_PIN_COMPLEX)
            continue;

        freebsd_hda_pin_cfg_t pc;
        freebsd_hda_parse_pin_config(w->cfg_default, &pc);

        if (pc.connectivity == HDA_CONFIG_DEFAULTCONF_CONNECTIVITY_NONE)
            continue;
        if (pc.association == 0U || pc.association >= FREEBSD_HDA_MAX_AS)
            continue;

        freebsd_hda_as_dir_t dir = freebsd_hda_pin_direction(pc.device, w->pin_cap);
        if (dir == FREEBSD_HDA_AS_DIR_NONE)
            continue;

        int is_dig = freebsd_hda_device_is_digital(pc.device);
        freebsd_hda_as_t *as = &route->as[pc.association];

        if (!as->enable) {
            as->enable = 1U;
            as->as_id = pc.association;
            as->dir = (uint8_t)dir;
            as->digital = (uint8_t)is_dig;
            route->as_count++;
        } else {
            if (as->dir != (uint8_t)dir) {
                as->mixed = 1U;
                continue;
            }
            if (as->digital != (uint8_t)is_dig)
                continue;
        }

        if (pc.sequence < FREEBSD_HDA_MAX_SEQ && as->pins[pc.sequence] == 0U) {
            as->pins[pc.sequence] = w->nid;
            as->pincnt++;
        }

        /*
         * FreeBSD hdaa.c headphone redirection rule:
         * In an analog output association, a Headphone Out pin at sequence 15
         * (0x0f) redirects the association's speaker output on jack insertion.
         */
        if (dir == FREEBSD_HDA_AS_DIR_OUT && !is_dig &&
            pc.device == HDA_CONFIG_DEFAULTCONF_DEVICE_HP_OUT && pc.sequence == 15U &&
            as->hpredir == 0U) {
            as->hpredir = w->nid;
        }
    }

    /* Pass 2: Select best analog output pin, headphone pin, and input pin */
    uint32_t best_out_score = 0U;
    uint32_t best_hp_score = 0U;
    uint32_t best_in_score = 0U;

    for (uint8_t a = 1U; a < FREEBSD_HDA_MAX_AS; a++) {
        const freebsd_hda_as_t *as = &route->as[a];
        if (!as->enable || as->digital)
            continue;

        if (as->dir == FREEBSD_HDA_AS_DIR_OUT) {
            for (uint8_t s = 0U; s < FREEBSD_HDA_MAX_SEQ; s++) {
                uint8_t nid = as->pins[s];
                if (nid == 0U)
                    continue;
                const freebsd_hda_widget_t *w = find_widget_by_nid(widgets, limit, nid);
                if (!w)
                    continue;

                freebsd_hda_pin_cfg_t pc;
                freebsd_hda_parse_pin_config(w->cfg_default, &pc);

                /* If this pin is the association's hpredir HP jack, record it as HP */
                if (as->hpredir == nid && as->pincnt > 1U) {
                    if (route->hp_pin_nid == 0U || best_hp_score < 95U) {
                        route->hp_pin_nid = nid;
                        route->hp_pin_ctrl = freebsd_hda_pin_output_ctrl(w->cfg_default, w->pin_cap);
                        route->hp_pin_eapd =
                            (uint8_t)freebsd_hda_pin_needs_eapd(w->pin_cap, route->quirks);
                        route->hp_jack_sense =
                            (uint8_t)freebsd_hda_pin_has_jack_sense(w->cfg_default, w->pin_cap);
                        best_hp_score = 95U;
                    }
                    continue;
                }

                uint32_t sc = score_out_pin(&pc);
                if (sc > best_out_score) {
                    /* Demote previous best to secondary HP if it was an HP pin */
                    if (route->out_pin_nid != 0U && route->hp_pin_nid == 0U) {
                        const freebsd_hda_widget_t *prev =
                            find_widget_by_nid(widgets, limit, route->out_pin_nid);
                        if (prev) {
                            freebsd_hda_pin_cfg_t ppc;
                            freebsd_hda_parse_pin_config(prev->cfg_default, &ppc);
                            if (ppc.device == HDA_CONFIG_DEFAULTCONF_DEVICE_HP_OUT) {
                                route->hp_pin_nid = prev->nid;
                                route->hp_pin_ctrl =
                                    freebsd_hda_pin_output_ctrl(prev->cfg_default, prev->pin_cap);
                                route->hp_pin_eapd = (uint8_t)freebsd_hda_pin_needs_eapd(
                                    prev->pin_cap, route->quirks);
                                route->hp_jack_sense = (uint8_t)freebsd_hda_pin_has_jack_sense(
                                    prev->cfg_default, prev->pin_cap);
                                best_hp_score = best_out_score;
                            }
                        }
                    }
                    route->out_as_id = a;
                    route->out_pin_nid = nid;
                    route->out_pin_ctrl = freebsd_hda_pin_output_ctrl(w->cfg_default, w->pin_cap);
                    route->out_pin_eapd =
                        (uint8_t)freebsd_hda_pin_needs_eapd(w->pin_cap, route->quirks);
                    best_out_score = sc;
                } else if (pc.device == HDA_CONFIG_DEFAULTCONF_DEVICE_HP_OUT &&
                           nid != route->out_pin_nid && sc > best_hp_score) {
                    route->hp_pin_nid = nid;
                    route->hp_pin_ctrl = freebsd_hda_pin_output_ctrl(w->cfg_default, w->pin_cap);
                    route->hp_pin_eapd =
                        (uint8_t)freebsd_hda_pin_needs_eapd(w->pin_cap, route->quirks);
                    route->hp_jack_sense =
                        (uint8_t)freebsd_hda_pin_has_jack_sense(w->cfg_default, w->pin_cap);
                    best_hp_score = sc;
                }
            }
        } else if (as->dir == FREEBSD_HDA_AS_DIR_IN) {
            for (uint8_t s = 0U; s < FREEBSD_HDA_MAX_SEQ; s++) {
                uint8_t nid = as->pins[s];
                if (nid == 0U)
                    continue;
                const freebsd_hda_widget_t *w = find_widget_by_nid(widgets, limit, nid);
                if (!w)
                    continue;

                freebsd_hda_pin_cfg_t pc;
                freebsd_hda_parse_pin_config(w->cfg_default, &pc);

                uint32_t sc = score_in_pin(&pc);
                if (sc > best_in_score) {
                    route->in_as_id = a;
                    route->in_pin_nid = nid;
                    route->in_pin_ctrl = freebsd_hda_pin_input_ctrl(w->cfg_default, w->pin_cap);
                    best_in_score = sc;
                }
            }
        }
    }

    return (route->out_pin_nid != 0U || route->in_pin_nid != 0U) ? 1 : 0;
}

uint32_t freebsd_hda_read_coef(uint8_t cad, uint8_t nid, uint16_t idx,
                               freebsd_hda_verb_fn send_verb, void *ctx, int *ok_out) {
    if (ok_out)
        *ok_out = 0;
    if (!send_verb)
        return 0U;

    if (!send_verb(ctx, HDA_CMD_SET_COEFF_INDEX(cad, nid, idx), NULL))
        return 0U;

    uint32_t val = 0U;
    if (!send_verb(ctx, HDA_CMD_GET_PROCESSING_COEFF(cad, nid), &val))
        return 0U;

    if (ok_out)
        *ok_out = 1;
    return val;
}

int freebsd_hda_write_coef(uint8_t cad, uint8_t nid, uint16_t idx, uint16_t val,
                           freebsd_hda_verb_fn send_verb, void *ctx) {
    if (!send_verb)
        return 0;

    if (!send_verb(ctx, HDA_CMD_SET_COEFF_INDEX(cad, nid, idx), NULL))
        return 0;
    if (!send_verb(ctx, HDA_CMD_SET_PROCESSING_COEFF(cad, nid, val), NULL))
        return 0;
    return 1;
}

/*
 * Direct port of FreeBSD hdaa_patch_direct() from sys/dev/sound/pci/hda/hdaa_patches.c
 * (SVN r351231): enables ALC256/ALC285 vendor COEF 0x20:0x46 bits 0x3000 to
 * fix muffled/silent headphone and internal speaker output on ALC256 laptops.
 */
int freebsd_hda_patch_direct(uint8_t cad, uint32_t codec_id, uint32_t subvendor_id,
                             freebsd_hda_verb_fn send_verb, void *ctx) {
    (void)subvendor_id;
    if (!send_verb)
        return 0;

    switch (codec_id) {
    case HDA_CODEC_ALC256:
    case HDA_CODEC_ALC285: {
        int ok = 0;
        uint32_t val = freebsd_hda_read_coef(cad, 0x20U, 0x46U, send_verb, ctx, &ok);
        if (!ok)
            return 0;
        if (!freebsd_hda_write_coef(cad, 0x20U, 0x46U, (uint16_t)((val & 0xffffU) | 0x3000U),
                                    send_verb, ctx)) {
            return 0;
        }
        return 1;
    }
    default:
        return 0;
    }
}

/*
 * Ported from FreeBSD hdaa_hpredir_handler() (sys/dev/sound/pci/hda/hdaa.c):
 * Redirects output between internal speakers and headphone jack by toggling
 * PIN_WIDGET_CTRL OUT_ENABLE (and EAPD when present) on presence change.
 */
int freebsd_hda_jack_sense_apply(uint8_t cad, freebsd_hda_route_t *route, int hp_present,
                                 freebsd_hda_verb_fn send_verb, void *ctx) {
    if (!route || !send_verb || route->hp_pin_nid == 0U || route->hp_jack_sense == 0U)
        return 0;

    int plugged = ((route->quirks & HDAA_QUIRK_SENSEINV) != 0U) ? (hp_present == 0)
                                                                : (hp_present != 0);
    uint8_t spk_nid = route->out_pin_nid;
    uint8_t hp_nid = route->hp_pin_nid;

    if (plugged) {
        if (spk_nid != 0U && spk_nid != hp_nid) {
            if (!send_verb(ctx, HDA_CMD_SET_PIN_WIDGET_CTRL(cad, spk_nid, 0x00U), NULL))
                return 0;
            if (route->out_pin_eapd != 0U) {
                uint8_t eapd_off =
                    ((route->quirks & HDAA_QUIRK_EAPDINV) != 0U)
                        ? HDA_CMD_SET_EAPD_BTL_ENABLE_EAPD
                        : 0x00U;
                if (!send_verb(ctx, HDA_CMD_SET_EAPD_BTL_ENABLE(cad, spk_nid, eapd_off), NULL))
                    return 0;
            }
        }
        if (!send_verb(ctx, HDA_CMD_SET_PIN_WIDGET_CTRL(cad, hp_nid, route->hp_pin_ctrl), NULL))
            return 0;
        if (route->hp_pin_eapd != 0U) {
            uint8_t eapd_on =
                ((route->quirks & HDAA_QUIRK_EAPDINV) != 0U)
                    ? 0x00U
                    : HDA_CMD_SET_EAPD_BTL_ENABLE_EAPD;
            if (!send_verb(ctx, HDA_CMD_SET_EAPD_BTL_ENABLE(cad, hp_nid, eapd_on), NULL))
                return 0;
        }
    } else {
        if (!send_verb(ctx, HDA_CMD_SET_PIN_WIDGET_CTRL(cad, hp_nid, 0x00U), NULL))
            return 0;
        if (route->hp_pin_eapd != 0U) {
            uint8_t eapd_off =
                ((route->quirks & HDAA_QUIRK_EAPDINV) != 0U)
                    ? HDA_CMD_SET_EAPD_BTL_ENABLE_EAPD
                    : 0x00U;
            if (!send_verb(ctx, HDA_CMD_SET_EAPD_BTL_ENABLE(cad, hp_nid, eapd_off), NULL))
                return 0;
        }
        if (spk_nid != 0U && spk_nid != hp_nid) {
            if (!send_verb(ctx, HDA_CMD_SET_PIN_WIDGET_CTRL(cad, spk_nid, route->out_pin_ctrl),
                           NULL)) {
                return 0;
            }
            if (route->out_pin_eapd != 0U) {
                uint8_t eapd_on =
                    ((route->quirks & HDAA_QUIRK_EAPDINV) != 0U)
                        ? 0x00U
                        : HDA_CMD_SET_EAPD_BTL_ENABLE_EAPD;
                if (!send_verb(ctx, HDA_CMD_SET_EAPD_BTL_ENABLE(cad, spk_nid, eapd_on), NULL))
                    return 0;
            }
        }
    }

    route->hp_plugged = (uint8_t)(plugged ? 1U : 0U);
    return 1;
}

int freebsd_hda_jack_sense_poll(uint8_t cad, freebsd_hda_route_t *route,
                                freebsd_hda_verb_fn send_verb, void *ctx) {
    if (!route || !send_verb || route->hp_pin_nid == 0U || route->hp_jack_sense == 0U)
        return 0;

    uint32_t sense = 0U;
    if (!send_verb(ctx, HDA_CMD_GET_PIN_SENSE(cad, route->hp_pin_nid), &sense))
        return 0;

    int present = ((sense & HDA_CMD_GET_PIN_SENSE_PRESENCE_DETECT) != 0U) ? 1 : 0;
    return freebsd_hda_jack_sense_apply(cad, route, present, send_verb, ctx);
}

int freebsd_hda_jack_sense_init(uint8_t cad, freebsd_hda_route_t *route,
                                freebsd_hda_verb_fn send_verb, void *ctx) {
    if (!route || !send_verb || route->hp_pin_nid == 0U || route->hp_jack_sense == 0U)
        return 0;

    route->hp_unsol_tag = FREEBSD_HDA_HP_UNSOL_TAG;
    uint8_t payload =
        (uint8_t)(HDA_CMD_SET_UNSOLICITED_RESPONSE_ENABLE |
                  (route->hp_unsol_tag & HDA_CMD_SET_UNSOLICITED_RESPONSE_TAG_MASK));
    if (!send_verb(ctx, HDA_CMD_SET_UNSOLICITED_RESPONSE(cad, route->hp_pin_nid, payload), NULL))
        return 0;

    return freebsd_hda_jack_sense_poll(cad, route, send_verb, ctx);
}

int freebsd_hda_unsol_is_hp_event(const freebsd_hda_route_t *route, uint8_t cad,
                                  uint64_t rirb_entry) {
    if (!route || route->hp_pin_nid == 0U || route->hp_jack_sense == 0U ||
        route->hp_unsol_tag == 0U) {
        return 0;
    }

    uint32_t resp_ex = (uint32_t)(rirb_entry >> 32U);
    if ((resp_ex & HDA_RIRB_RESPONSE_EX_UNSOLICITED) == 0U)
        return 0;
    if ((resp_ex & HDA_RIRB_RESPONSE_EX_SDATA_IN_MASK) != (uint32_t)(cad & 0x0fU))
        return 0;

    uint32_t resp = (uint32_t)(rirb_entry & 0xffffffffU);
    return (HDA_RIRB_UNSOL_TAG(resp) == route->hp_unsol_tag) ? 1 : 0;
}
