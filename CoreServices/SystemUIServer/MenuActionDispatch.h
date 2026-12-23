/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_SYSTEMUISERVER_MENU_ACTION_DISPATCH_H
#define EDEN_SYSTEMUISERVER_MENU_ACTION_DISPATCH_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define SUI_HID_PAGE_KEYBOARD 0x07u
#define SUI_HID_USAGE_LEFT_SHIFT 0xE1u
#define SUI_HID_USAGE_LEFT_GUI 0xE3u

#define SUI_MOD_CMD (1u << 0)
#define SUI_MOD_SHIFT (1u << 1)

typedef struct {
    uint32_t usage;
    uint32_t mods;
} sui_menu_hid_action_t;

typedef int (*sui_hid_emit_fn)(uint32_t usage_page, uint32_t usage, int down, void *ctx);

static inline uint32_t sui_hid_usage_from_ascii(unsigned char ch) {
    if (ch >= 'A' && ch <= 'Z') {
        return 0x04u + (uint32_t)(ch - 'A');
    }
    if (ch >= 'a' && ch <= 'z') {
        return 0x04u + (uint32_t)(ch - 'a');
    }
    if (ch >= '1' && ch <= '9') {
        return 0x1Eu + (uint32_t)(ch - '1');
    }
    if (ch == '0') {
        return 0x27u;
    }
    if (ch == ',') {
        return 0x36u;
    }
    return 0u;
}

static inline int sui_menu_parse_shortcut(const char *shortcut, sui_menu_hid_action_t *out) {
    const unsigned char *p = (const unsigned char *)shortcut;
    uint32_t mods = 0u;
    uint32_t usage = 0u;

    if (!shortcut || !out || shortcut[0] == '\0') {
        return 0;
    }

    while (*p != '\0') {
        if (p[0] == 0xE2u && p[1] == 0x8Cu && p[2] == 0x98u) {
            /* UTF-8 U+2318 PLACE OF INTEREST SIGN (⌘) */
            mods |= SUI_MOD_CMD;
            p += 3;
            continue;
        }
        if (p[0] == 0xE2u && p[1] == 0x87u && p[2] == 0xA7u) {
            /* UTF-8 U+21E7 UPWARDS WHITE ARROW (⇧) */
            mods |= SUI_MOD_SHIFT;
            p += 3;
            continue;
        }
        if (*p == ' ') {
            p++;
            continue;
        }
        if (p[1] == '\0') {
            usage = sui_hid_usage_from_ascii(*p);
        }
        break;
    }

    if (usage == 0u || (mods & SUI_MOD_CMD) == 0u) {
        return 0;
    }
    out->usage = usage;
    out->mods = mods;
    return 1;
}

static inline int sui_menu_lookup_hid_action(int menu_idx, const char *label, const char *shortcut,
                                             int is_submenu, sui_menu_hid_action_t *out) {
    static const struct {
        const char *label;
        uint32_t usage;
        uint32_t mods;
    } kLabelMap[] = {
        {"Open...", 0x12u, SUI_MOD_CMD},
        {"Close Window", 0x1Au, SUI_MOD_CMD},
        {"New Window", 0x11u, SUI_MOD_CMD},
        {"New Tab", 0x17u, SUI_MOD_CMD},
        {"Copy", 0x06u, SUI_MOD_CMD},
        {"Cut", 0x1Bu, SUI_MOD_CMD},
        {"Paste", 0x19u, SUI_MOD_CMD},
        {"Undo", 0x1Du, SUI_MOD_CMD},
        {"Redo", 0x1Du, SUI_MOD_CMD | SUI_MOD_SHIFT},
        {"Select All", 0x04u, SUI_MOD_CMD},
        {"Minimize", 0x10u, SUI_MOD_CMD},
        {"Settings...", 0x36u, SUI_MOD_CMD},
        {"as Icons", 0x1Eu, SUI_MOD_CMD},
        {"as List", 0x1Fu, SUI_MOD_CMD},
        {"Find...", 0x09u, SUI_MOD_CMD},
        {"Find Next", 0x0Au, SUI_MOD_CMD},
    };
    size_t i;

    if (!out) {
        return 0;
    }
    out->usage = 0u;
    out->mods = 0u;

    /* Eden system menu (idx == 0) is handled internally by SystemUIServer. */
    if (!is_submenu && menu_idx == 0) {
        return 0;
    }

    if (sui_menu_parse_shortcut(shortcut, out)) {
        return 1;
    }

    if (!label || label[0] == '\0') {
        return 0;
    }

    for (i = 0; i < sizeof(kLabelMap) / sizeof(kLabelMap[0]); i++) {
        if (strcmp(label, kLabelMap[i].label) == 0) {
            out->usage = kLabelMap[i].usage;
            out->mods = kLabelMap[i].mods;
            return 1;
        }
    }

    if (strncmp(label, "Hide ", 5) == 0 && label[5] != '\0') {
        out->usage = 0x0Bu; /* H */
        out->mods = SUI_MOD_CMD;
        return 1;
    }
    if (strncmp(label, "Quit ", 5) == 0 && label[5] != '\0') {
        out->usage = 0x14u; /* Q */
        out->mods = SUI_MOD_CMD;
        return 1;
    }

    return 0;
}

static inline int sui_menu_dispatch_hid_sequence(const sui_menu_hid_action_t *act,
                                                 sui_hid_emit_fn emit, void *ctx) {
    int cmd_down = 0;
    int shift_down = 0;
    int key_down = 0;
    int ok = 1;

    if (!act || !emit || act->usage == 0u) {
        return 0;
    }

    if ((act->mods & SUI_MOD_CMD) != 0u) {
        if (emit(SUI_HID_PAGE_KEYBOARD, SUI_HID_USAGE_LEFT_GUI, 1, ctx)) {
            cmd_down = 1;
        } else {
            ok = 0;
        }
    }

    if (ok && (act->mods & SUI_MOD_SHIFT) != 0u) {
        if (emit(SUI_HID_PAGE_KEYBOARD, SUI_HID_USAGE_LEFT_SHIFT, 1, ctx)) {
            shift_down = 1;
        } else {
            ok = 0;
        }
    }

    if (ok) {
        if (emit(SUI_HID_PAGE_KEYBOARD, act->usage, 1, ctx)) {
            key_down = 1;
        } else {
            ok = 0;
        }
    }

    /* Always unwind every pressed key and modifier in reverse order. */
    if (key_down) {
        if (!emit(SUI_HID_PAGE_KEYBOARD, act->usage, 0, ctx)) {
            ok = 0;
        }
    }
    if (shift_down) {
        if (!emit(SUI_HID_PAGE_KEYBOARD, SUI_HID_USAGE_LEFT_SHIFT, 0, ctx)) {
            ok = 0;
        }
    }
    if (cmd_down) {
        if (!emit(SUI_HID_PAGE_KEYBOARD, SUI_HID_USAGE_LEFT_GUI, 0, ctx)) {
            ok = 0;
        }
    }

    return ok;
}

#endif /* EDEN_SYSTEMUISERVER_MENU_ACTION_DISPATCH_H */
