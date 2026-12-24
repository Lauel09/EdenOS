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
 * Ported FreeBSD sys/dev/sound/pci/hda/{hdac.c,hdaa.c,hdaa_patches.c}
 * controller quirk table, codec/pin association parser, jack-sense
 * redirection, and direct quirk helper (kernel + host testable).
 */

#ifndef _FREEBSD_HDA_CODEC_H_
#define _FREEBSD_HDA_CODEC_H_

#include <stddef.h>
#include <stdint.h>

#include "hdac_reg.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FREEBSD_HDA_MAX_WIDGETS 64U
#define FREEBSD_HDA_MAX_CONNS 16U
#define FREEBSD_HDA_MAX_AS 16U
#define FREEBSD_HDA_MAX_SEQ 16U
#define FREEBSD_HDA_HP_UNSOL_TAG 0x01U

#define FREEBSD_HDA_WTYPE_AUDIO_OUT 0x0U
#define FREEBSD_HDA_WTYPE_AUDIO_IN 0x1U
#define FREEBSD_HDA_WTYPE_AUDIO_MIX 0x2U
#define FREEBSD_HDA_WTYPE_AUDIO_SEL 0x3U
#define FREEBSD_HDA_WTYPE_PIN_COMPLEX 0x4U

/* Modeled on FreeBSD hdac_devices[] in sys/dev/sound/pci/hda/hdac.c */
typedef struct freebsd_hda_ctrl {
    uint32_t model; /* ((uint32_t)device_id << 16) | vendor_id */
    const char *desc;
    uint32_t quirks;
} freebsd_hda_ctrl_t;

typedef enum freebsd_hda_as_dir {
    FREEBSD_HDA_AS_DIR_NONE = 0,
    FREEBSD_HDA_AS_DIR_OUT = 1,
    FREEBSD_HDA_AS_DIR_IN = 2,
} freebsd_hda_as_dir_t;

typedef struct freebsd_hda_pin_cfg {
    uint8_t connectivity;
    uint8_t location;
    uint8_t device;
    uint8_t conn_type;
    uint8_t color;
    uint8_t misc;
    uint8_t association;
    uint8_t sequence;
    uint8_t no_presence;
} freebsd_hda_pin_cfg_t;

typedef struct freebsd_hda_widget {
    uint8_t nid;
    uint8_t wtype;
    uint32_t wcap;
    uint32_t pin_cap;
    uint32_t cfg_default;
    uint8_t conn_count;
    uint8_t conns[FREEBSD_HDA_MAX_CONNS];
} freebsd_hda_widget_t;

/* Modeled on FreeBSD struct hdaa_audio_as (sys/dev/sound/pci/hda/hdaa.h) */
typedef struct freebsd_hda_as {
    uint8_t enable;
    uint8_t as_id;
    uint8_t dir;
    uint8_t digital;
    uint8_t mixed;
    uint8_t pincnt;
    uint8_t hpredir; /* Headphone redirection pin NID (seq=15 HP in output AS) */
    uint8_t pins[FREEBSD_HDA_MAX_SEQ];
} freebsd_hda_as_t;

typedef struct freebsd_hda_route {
    freebsd_hda_as_t as[FREEBSD_HDA_MAX_AS];
    uint8_t as_count;

    uint8_t out_as_id;
    uint8_t out_pin_nid;
    uint8_t out_pin_ctrl;
    uint8_t out_pin_eapd;

    uint8_t hp_pin_nid;
    uint8_t hp_pin_ctrl;
    uint8_t hp_pin_eapd;
    uint8_t hp_jack_sense;
    uint8_t hp_unsol_tag;
    uint8_t hp_plugged;

    uint8_t in_as_id;
    uint8_t in_pin_nid;
    uint8_t in_pin_ctrl;

    uint32_t quirks;
} freebsd_hda_route_t;

/* Transport callback returning 1 on success, 0 on failure */
typedef int (*freebsd_hda_verb_fn)(void *ctx, uint32_t verb, uint32_t *resp_out);

/* Controller table & quirk lookup (FreeBSD hdac.c) */
const freebsd_hda_ctrl_t *freebsd_hda_ctrl_table(size_t *count_out);
const freebsd_hda_ctrl_t *freebsd_hda_find_ctrl(uint16_t vendor_id, uint16_t device_id);

void freebsd_hda_parse_pin_config(uint32_t cfg_default, freebsd_hda_pin_cfg_t *out);

uint8_t freebsd_hda_pin_output_ctrl(uint32_t cfg_default, uint32_t pin_cap);
uint8_t freebsd_hda_pin_input_ctrl(uint32_t cfg_default, uint32_t pin_cap);
int freebsd_hda_pin_needs_eapd(uint32_t pin_cap, uint32_t quirks);
int freebsd_hda_pin_has_jack_sense(uint32_t cfg_default, uint32_t pin_cap);

int freebsd_hda_audio_as_parse(const freebsd_hda_widget_t *widgets, uint32_t widget_count,
                               uint32_t codec_id, freebsd_hda_route_t *route);

uint32_t freebsd_hda_read_coef(uint8_t cad, uint8_t nid, uint16_t idx,
                               freebsd_hda_verb_fn send_verb, void *ctx, int *ok_out);
int freebsd_hda_write_coef(uint8_t cad, uint8_t nid, uint16_t idx, uint16_t val,
                           freebsd_hda_verb_fn send_verb, void *ctx);

/* Direct port of FreeBSD hdaa_patch_direct() for ALC256/ALC285 COEF quirks */
int freebsd_hda_patch_direct(uint8_t cad, uint32_t codec_id, uint32_t subvendor_id,
                             freebsd_hda_verb_fn send_verb, void *ctx);

/* Direct port of FreeBSD hdaa_hpredir_handler() jack-sense redirection (hdaa.c) */
int freebsd_hda_jack_sense_apply(uint8_t cad, freebsd_hda_route_t *route, int hp_present,
                                 freebsd_hda_verb_fn send_verb, void *ctx);
int freebsd_hda_jack_sense_poll(uint8_t cad, freebsd_hda_route_t *route,
                                freebsd_hda_verb_fn send_verb, void *ctx);
int freebsd_hda_jack_sense_init(uint8_t cad, freebsd_hda_route_t *route,
                                freebsd_hda_verb_fn send_verb, void *ctx);
int freebsd_hda_unsol_is_hp_event(const freebsd_hda_route_t *route, uint8_t cad,
                                  uint64_t rirb_entry);

#ifdef __cplusplus
}
#endif

#endif /* _FREEBSD_HDA_CODEC_H_ */
