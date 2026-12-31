/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * eden_hidd_fnkeys.h -- Clean-room USB HID Consumer, Apple MacBook TopCase /
 * VendorKeyboard, and Fn-key translation logic shared between
 * Kernel/Extensions/IOHIDFamily/hidd/eden-hidd.c, CoreServices/SystemUIServer,
 * and host ASan/UBSan unit tests.
 *
 * Protocol references (clean-room, zero GPL code copied):
 *   - USB HID Usage Tables 1.5 (Consumer Page 0x0C, Keyboard Page 0x07).
 *   - AppleHIDUsageTables.h already in this repository (APSL-2.0 constants).
 *   - OpenBSD ukbd(4) / hidkbd(4) Fn-layer behavior (ISC/BSD) and public
 *     Apple Silicon (Asahi/Aurora) top-case HID usage conventions.
 */

#ifndef _EDEN_HIDD_FNKEYS_H_
#define _EDEN_HIDD_FNKEYS_H_

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* HID Usage Pages */
#define EDEN_HID_PAGE_KEYBOARD 0x0007U
#define EDEN_HID_PAGE_CONSUMER 0x000CU
#define EDEN_HID_PAGE_APPLE_TOPCASE 0x00FFU
#define EDEN_HID_PAGE_APPLE_VENDOR_KBD 0xFF01U

/* Apple USB / SPI / Bluetooth keyboard Vendor ID */
#define EDEN_HID_VENDOR_APPLE 0x05ACU

/* Standard USB HID Keyboard/Keypad F1..F12 usages (page 0x07) */
#define EDEN_HID_KEY_F1 0x003AU
#define EDEN_HID_KEY_F2 0x003BU
#define EDEN_HID_KEY_F3 0x003CU
#define EDEN_HID_KEY_F4 0x003DU
#define EDEN_HID_KEY_F5 0x003EU
#define EDEN_HID_KEY_F6 0x003FU
#define EDEN_HID_KEY_F7 0x0040U
#define EDEN_HID_KEY_F8 0x0041U
#define EDEN_HID_KEY_F9 0x0042U
#define EDEN_HID_KEY_F10 0x0043U
#define EDEN_HID_KEY_F11 0x0044U
#define EDEN_HID_KEY_F12 0x0045U

/* USB HID Consumer Page (0x0C) usages */
#define EDEN_HID_CSMR_BRIGHTNESS_UP 0x006FU
#define EDEN_HID_CSMR_BRIGHTNESS_DOWN 0x0070U
#define EDEN_HID_CSMR_KBD_BRIGHT_UP 0x0079U
#define EDEN_HID_CSMR_KBD_BRIGHT_DOWN 0x007AU
#define EDEN_HID_CSMR_FAST_FORWARD 0x00B3U
#define EDEN_HID_CSMR_REWIND 0x00B4U
#define EDEN_HID_CSMR_NEXT_TRACK 0x00B5U
#define EDEN_HID_CSMR_PREV_TRACK 0x00B6U
#define EDEN_HID_CSMR_EJECT 0x00B8U
#define EDEN_HID_CSMR_PLAY_PAUSE 0x00CDU
#define EDEN_HID_CSMR_MUTE 0x00E2U
#define EDEN_HID_CSMR_VOLUME_UP 0x00E9U
#define EDEN_HID_CSMR_VOLUME_DOWN 0x00EAU
#define EDEN_HID_CSMR_AC_SEARCH 0x0221U
#define EDEN_HID_CSMR_AC_SHOW_ALL_WINDOWS 0x029FU
#define EDEN_HID_CSMR_AC_LAUNCHPAD 0x02A2U

/* Apple Vendor Top Case Page (0x00FF) usages */
#define EDEN_HID_AV_TOPCASE_FN 0x0003U
#define EDEN_HID_AV_TOPCASE_BRIGHT_UP 0x0004U
#define EDEN_HID_AV_TOPCASE_BRIGHT_DOWN 0x0005U
#define EDEN_HID_AV_TOPCASE_VID_MIRROR 0x0006U
#define EDEN_HID_AV_TOPCASE_ILLUM_TOGGLE 0x0007U
#define EDEN_HID_AV_TOPCASE_ILLUM_UP 0x0008U
#define EDEN_HID_AV_TOPCASE_ILLUM_DOWN 0x0009U

/* Apple Vendor Keyboard Page (0xFF01) usages */
#define EDEN_HID_AV_KBD_SPOTLIGHT 0x0001U
#define EDEN_HID_AV_KBD_DASHBOARD 0x0002U
#define EDEN_HID_AV_KBD_FUNCTION 0x0003U
#define EDEN_HID_AV_KBD_LAUNCHPAD 0x0004U
#define EDEN_HID_AV_KBD_EXPOSE_ALL 0x0010U
#define EDEN_HID_AV_KBD_EXPOSE_DESKTOP 0x0011U
#define EDEN_HID_AV_KBD_BRIGHT_UP 0x0020U
#define EDEN_HID_AV_KBD_BRIGHT_DOWN 0x0021U

/* NX_KEYTYPE values matching ev_keymap.h */
#define EDEN_NX_KEYTYPE_NONE (-1)
#define EDEN_NX_KEYTYPE_SOUND_UP 0
#define EDEN_NX_KEYTYPE_SOUND_DOWN 1
#define EDEN_NX_KEYTYPE_BRIGHTNESS_UP 2
#define EDEN_NX_KEYTYPE_BRIGHTNESS_DOWN 3
#define EDEN_NX_KEYTYPE_MUTE 7
#define EDEN_NX_KEYTYPE_EJECT 14
#define EDEN_NX_KEYTYPE_VIDMIRROR 15
#define EDEN_NX_KEYTYPE_PLAY 16
#define EDEN_NX_KEYTYPE_NEXT 17
#define EDEN_NX_KEYTYPE_PREVIOUS 18
#define EDEN_NX_KEYTYPE_FAST 19
#define EDEN_NX_KEYTYPE_REWIND 20
#define EDEN_NX_KEYTYPE_ILLUMINATION_UP 21
#define EDEN_NX_KEYTYPE_ILLUMINATION_DOWN 22
#define EDEN_NX_KEYTYPE_ILLUMINATION_TOGGLE 23

typedef enum eden_hidd_media_action {
    EDEN_MEDIA_NONE = 0,
    EDEN_MEDIA_FN_MODIFIER,
    EDEN_MEDIA_BRIGHTNESS_DOWN,
    EDEN_MEDIA_BRIGHTNESS_UP,
    EDEN_MEDIA_MISSION_CONTROL,
    EDEN_MEDIA_LAUNCHPAD,
    EDEN_MEDIA_SPOTLIGHT,
    EDEN_MEDIA_KBD_BRIGHTNESS_DOWN,
    EDEN_MEDIA_KBD_BRIGHTNESS_UP,
    EDEN_MEDIA_KBD_BRIGHTNESS_TOGGLE,
    EDEN_MEDIA_PREV_TRACK,
    EDEN_MEDIA_PLAY_PAUSE,
    EDEN_MEDIA_NEXT_TRACK,
    EDEN_MEDIA_FAST_FORWARD,
    EDEN_MEDIA_REWIND,
    EDEN_MEDIA_MUTE,
    EDEN_MEDIA_VOLUME_DOWN,
    EDEN_MEDIA_VOLUME_UP,
    EDEN_MEDIA_EJECT,
    EDEN_MEDIA_VIDEO_MIRROR,
} eden_hidd_media_action_t;

/* Per-daemon Fn-key translation state (com.apple.keyboard.fnState). */
typedef struct eden_hidd_fn_state {
    bool fn_held;
    bool fn_standard_fkeys; /* false = MacBook media primary, true = F1..F12 primary */
    uint8_t active_fkey_media[12];
} eden_hidd_fn_state_t;

static inline void eden_hidd_fn_state_init(eden_hidd_fn_state_t *st, bool fn_standard_fkeys) {
    if (!st)
        return;
    memset(st, 0, sizeof(*st));
    st->fn_standard_fkeys = fn_standard_fkeys;
}

/* Return canonical NX_KEYTYPE_* for a media action, or EDEN_NX_KEYTYPE_NONE. */
static inline int eden_hidd_media_to_nx_keytype(eden_hidd_media_action_t act) {
    switch (act) {
    case EDEN_MEDIA_VOLUME_UP:
        return EDEN_NX_KEYTYPE_SOUND_UP;
    case EDEN_MEDIA_VOLUME_DOWN:
        return EDEN_NX_KEYTYPE_SOUND_DOWN;
    case EDEN_MEDIA_BRIGHTNESS_UP:
        return EDEN_NX_KEYTYPE_BRIGHTNESS_UP;
    case EDEN_MEDIA_BRIGHTNESS_DOWN:
        return EDEN_NX_KEYTYPE_BRIGHTNESS_DOWN;
    case EDEN_MEDIA_MUTE:
        return EDEN_NX_KEYTYPE_MUTE;
    case EDEN_MEDIA_EJECT:
        return EDEN_NX_KEYTYPE_EJECT;
    case EDEN_MEDIA_VIDEO_MIRROR:
        return EDEN_NX_KEYTYPE_VIDMIRROR;
    case EDEN_MEDIA_PLAY_PAUSE:
        return EDEN_NX_KEYTYPE_PLAY;
    case EDEN_MEDIA_NEXT_TRACK:
        return EDEN_NX_KEYTYPE_NEXT;
    case EDEN_MEDIA_PREV_TRACK:
        return EDEN_NX_KEYTYPE_PREVIOUS;
    case EDEN_MEDIA_FAST_FORWARD:
        return EDEN_NX_KEYTYPE_FAST;
    case EDEN_MEDIA_REWIND:
        return EDEN_NX_KEYTYPE_REWIND;
    case EDEN_MEDIA_KBD_BRIGHTNESS_UP:
        return EDEN_NX_KEYTYPE_ILLUMINATION_UP;
    case EDEN_MEDIA_KBD_BRIGHTNESS_DOWN:
        return EDEN_NX_KEYTYPE_ILLUMINATION_DOWN;
    case EDEN_MEDIA_KBD_BRIGHTNESS_TOGGLE:
        return EDEN_NX_KEYTYPE_ILLUMINATION_TOGGLE;
    default:
        return EDEN_NX_KEYTYPE_NONE;
    }
}

/* Canonical (usagePage, usage) emitted onto the HID stream for a media action. */
static inline bool eden_hidd_media_to_canonical_usage(eden_hidd_media_action_t act,
                                                      uint16_t *out_page, uint16_t *out_usage) {
    if (!out_page || !out_usage)
        return false;
    switch (act) {
    case EDEN_MEDIA_BRIGHTNESS_DOWN:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_BRIGHTNESS_DOWN;
        return true;
    case EDEN_MEDIA_BRIGHTNESS_UP:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_BRIGHTNESS_UP;
        return true;
    case EDEN_MEDIA_MISSION_CONTROL:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_AC_SHOW_ALL_WINDOWS;
        return true;
    case EDEN_MEDIA_LAUNCHPAD:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_AC_LAUNCHPAD;
        return true;
    case EDEN_MEDIA_SPOTLIGHT:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_AC_SEARCH;
        return true;
    case EDEN_MEDIA_KBD_BRIGHTNESS_DOWN:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_KBD_BRIGHT_DOWN;
        return true;
    case EDEN_MEDIA_KBD_BRIGHTNESS_UP:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_KBD_BRIGHT_UP;
        return true;
    case EDEN_MEDIA_KBD_BRIGHTNESS_TOGGLE:
        *out_page = EDEN_HID_PAGE_APPLE_TOPCASE;
        *out_usage = EDEN_HID_AV_TOPCASE_ILLUM_TOGGLE;
        return true;
    case EDEN_MEDIA_PREV_TRACK:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_PREV_TRACK;
        return true;
    case EDEN_MEDIA_PLAY_PAUSE:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_PLAY_PAUSE;
        return true;
    case EDEN_MEDIA_NEXT_TRACK:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_NEXT_TRACK;
        return true;
    case EDEN_MEDIA_FAST_FORWARD:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_FAST_FORWARD;
        return true;
    case EDEN_MEDIA_REWIND:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_REWIND;
        return true;
    case EDEN_MEDIA_MUTE:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_MUTE;
        return true;
    case EDEN_MEDIA_VOLUME_DOWN:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_VOLUME_DOWN;
        return true;
    case EDEN_MEDIA_VOLUME_UP:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_VOLUME_UP;
        return true;
    case EDEN_MEDIA_EJECT:
        *out_page = EDEN_HID_PAGE_CONSUMER;
        *out_usage = EDEN_HID_CSMR_EJECT;
        return true;
    case EDEN_MEDIA_VIDEO_MIRROR:
        *out_page = EDEN_HID_PAGE_APPLE_TOPCASE;
        *out_usage = EDEN_HID_AV_TOPCASE_VID_MIRROR;
        return true;
    default:
        return false;
    }
}

/* Direct lookup for Consumer (0x0C), Apple TopCase (0x00FF), and VendorKbd (0xFF01). */
static inline eden_hidd_media_action_t eden_hidd_map_special_usage(uint16_t usage_page,
                                                                   uint16_t usage) {
    if (usage_page == EDEN_HID_PAGE_CONSUMER) {
        switch (usage) {
        case EDEN_HID_CSMR_BRIGHTNESS_UP:
            return EDEN_MEDIA_BRIGHTNESS_UP;
        case EDEN_HID_CSMR_BRIGHTNESS_DOWN:
            return EDEN_MEDIA_BRIGHTNESS_DOWN;
        case EDEN_HID_CSMR_KBD_BRIGHT_UP:
            return EDEN_MEDIA_KBD_BRIGHTNESS_UP;
        case EDEN_HID_CSMR_KBD_BRIGHT_DOWN:
            return EDEN_MEDIA_KBD_BRIGHTNESS_DOWN;
        case EDEN_HID_CSMR_VOLUME_UP:
            return EDEN_MEDIA_VOLUME_UP;
        case EDEN_HID_CSMR_VOLUME_DOWN:
            return EDEN_MEDIA_VOLUME_DOWN;
        case EDEN_HID_CSMR_MUTE:
            return EDEN_MEDIA_MUTE;
        case EDEN_HID_CSMR_PLAY_PAUSE:
            return EDEN_MEDIA_PLAY_PAUSE;
        case EDEN_HID_CSMR_NEXT_TRACK:
            return EDEN_MEDIA_NEXT_TRACK;
        case EDEN_HID_CSMR_PREV_TRACK:
            return EDEN_MEDIA_PREV_TRACK;
        case EDEN_HID_CSMR_FAST_FORWARD:
            return EDEN_MEDIA_FAST_FORWARD;
        case EDEN_HID_CSMR_REWIND:
            return EDEN_MEDIA_REWIND;
        case EDEN_HID_CSMR_EJECT:
            return EDEN_MEDIA_EJECT;
        case EDEN_HID_CSMR_AC_SEARCH:
            return EDEN_MEDIA_SPOTLIGHT;
        case EDEN_HID_CSMR_AC_SHOW_ALL_WINDOWS:
            return EDEN_MEDIA_MISSION_CONTROL;
        case EDEN_HID_CSMR_AC_LAUNCHPAD:
            return EDEN_MEDIA_LAUNCHPAD;
        default:
            return EDEN_MEDIA_NONE;
        }
    }
    if (usage_page == EDEN_HID_PAGE_APPLE_TOPCASE) {
        switch (usage) {
        case EDEN_HID_AV_TOPCASE_FN:
            return EDEN_MEDIA_FN_MODIFIER;
        case EDEN_HID_AV_TOPCASE_BRIGHT_UP:
            return EDEN_MEDIA_BRIGHTNESS_UP;
        case EDEN_HID_AV_TOPCASE_BRIGHT_DOWN:
            return EDEN_MEDIA_BRIGHTNESS_DOWN;
        case EDEN_HID_AV_TOPCASE_VID_MIRROR:
            return EDEN_MEDIA_VIDEO_MIRROR;
        case EDEN_HID_AV_TOPCASE_ILLUM_TOGGLE:
            return EDEN_MEDIA_KBD_BRIGHTNESS_TOGGLE;
        case EDEN_HID_AV_TOPCASE_ILLUM_UP:
            return EDEN_MEDIA_KBD_BRIGHTNESS_UP;
        case EDEN_HID_AV_TOPCASE_ILLUM_DOWN:
            return EDEN_MEDIA_KBD_BRIGHTNESS_DOWN;
        default:
            return EDEN_MEDIA_NONE;
        }
    }
    if (usage_page == EDEN_HID_PAGE_APPLE_VENDOR_KBD) {
        switch (usage) {
        case EDEN_HID_AV_KBD_SPOTLIGHT:
            return EDEN_MEDIA_SPOTLIGHT;
        case EDEN_HID_AV_KBD_FUNCTION:
            return EDEN_MEDIA_FN_MODIFIER;
        case EDEN_HID_AV_KBD_LAUNCHPAD:
            return EDEN_MEDIA_LAUNCHPAD;
        case EDEN_HID_AV_KBD_EXPOSE_ALL:
            return EDEN_MEDIA_MISSION_CONTROL;
        case EDEN_HID_AV_KBD_BRIGHT_UP:
            return EDEN_MEDIA_BRIGHTNESS_UP;
        case EDEN_HID_AV_KBD_BRIGHT_DOWN:
            return EDEN_MEDIA_BRIGHTNESS_DOWN;
        default:
            return EDEN_MEDIA_NONE;
        }
    }
    return EDEN_MEDIA_NONE;
}

/* Classic MacBook F1..F12 media row mapping (used on Apple keyboards or Fn+F1..F12). */
static inline eden_hidd_media_action_t eden_hidd_map_macbook_fkey(uint16_t usage) {
    switch (usage) {
    case EDEN_HID_KEY_F1:
        return EDEN_MEDIA_BRIGHTNESS_DOWN;
    case EDEN_HID_KEY_F2:
        return EDEN_MEDIA_BRIGHTNESS_UP;
    case EDEN_HID_KEY_F3:
        return EDEN_MEDIA_MISSION_CONTROL;
    case EDEN_HID_KEY_F4:
        return EDEN_MEDIA_LAUNCHPAD;
    case EDEN_HID_KEY_F5:
        return EDEN_MEDIA_KBD_BRIGHTNESS_DOWN;
    case EDEN_HID_KEY_F6:
        return EDEN_MEDIA_KBD_BRIGHTNESS_UP;
    case EDEN_HID_KEY_F7:
        return EDEN_MEDIA_PREV_TRACK;
    case EDEN_HID_KEY_F8:
        return EDEN_MEDIA_PLAY_PAUSE;
    case EDEN_HID_KEY_F9:
        return EDEN_MEDIA_NEXT_TRACK;
    case EDEN_HID_KEY_F10:
        return EDEN_MEDIA_MUTE;
    case EDEN_HID_KEY_F11:
        return EDEN_MEDIA_VOLUME_DOWN;
    case EDEN_HID_KEY_F12:
        return EDEN_MEDIA_VOLUME_UP;
    default:
        return EDEN_MEDIA_NONE;
    }
}

/*
 * Stateful translation of a keyboard/consumer/vendor key event.
 * - Updates st->fn_held on Apple Fn press/release.
 * - Tracks F1..F12 key-down mode per key so releasing Fn before releasing an F-key
 *   still sends matching key-up for the mode used on key-down.
 * - Apple keyboards (vendor_id == 0x05AC) follow st->fn_standard_fkeys; non-Apple
 *   keyboards default to literal F1..F12 unless Fn is explicitly held.
 */
static inline eden_hidd_media_action_t eden_hidd_fn_process_key(eden_hidd_fn_state_t *st,
                                                                uint32_t vendor_id,
                                                                uint16_t usage_page,
                                                                uint16_t usage, bool down,
                                                                uint16_t *out_page,
                                                                uint16_t *out_usage) {
    if (out_page)
        *out_page = usage_page;
    if (out_usage)
        *out_usage = usage;

    eden_hidd_media_action_t special = eden_hidd_map_special_usage(usage_page, usage);
    if (special == EDEN_MEDIA_FN_MODIFIER) {
        if (st)
            st->fn_held = down;
        return EDEN_MEDIA_FN_MODIFIER;
    }
    if (special != EDEN_MEDIA_NONE) {
        uint16_t cpage = usage_page;
        uint16_t cusage = usage;
        if (eden_hidd_media_to_canonical_usage(special, &cpage, &cusage)) {
            if (out_page)
                *out_page = cpage;
            if (out_usage)
                *out_usage = cusage;
        }
        return special;
    }

    if (usage_page == EDEN_HID_PAGE_KEYBOARD && usage >= EDEN_HID_KEY_F1 &&
        usage <= EDEN_HID_KEY_F12) {
        unsigned idx = (unsigned)(usage - EDEN_HID_KEY_F1);
        bool is_apple = (vendor_id == EDEN_HID_VENDOR_APPLE);
        bool media_mode = false;
        if (down) {
            if (is_apple) {
                bool std_fkeys = st ? st->fn_standard_fkeys : false;
                bool fn = st ? st->fn_held : false;
                media_mode = std_fkeys ? fn : !fn;
            } else {
                media_mode = st ? st->fn_held : false;
            }
            if (st)
                st->active_fkey_media[idx] = media_mode ? 1u : 0u;
        } else if (st) {
            media_mode = (st->active_fkey_media[idx] != 0u);
            st->active_fkey_media[idx] = 0u;
        }
        if (media_mode) {
            eden_hidd_media_action_t act = eden_hidd_map_macbook_fkey(usage);
            uint16_t cpage = usage_page;
            uint16_t cusage = usage;
            if (act != EDEN_MEDIA_NONE &&
                eden_hidd_media_to_canonical_usage(act, &cpage, &cusage)) {
                if (out_page)
                    *out_page = cpage;
                if (out_usage)
                    *out_usage = cusage;
                return act;
            }
        }
    }

    return EDEN_MEDIA_NONE;
}

#ifdef __cplusplus
}
#endif

#endif /* _EDEN_HIDD_FNKEYS_H_ */
