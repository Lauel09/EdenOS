/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* WindowShadowPolicy.h -- Host-measured AppKit default shadow and active-state policy. */
#ifndef EDEN_WINDOW_SHADOW_POLICY_H
#define EDEN_WINDOW_SHADOW_POLICY_H

#include <stdint.h>

/* Host AppKit defaults measured for NSWindow/NSPanel style masks.
 * A transparent borderless panel still gets the host default; the compositor
 * draws its shadow from the published corner radius or content alpha shape. */
static inline int sl_window_default_has_shadow(int is_panel, uint32_t style_mask) {
    if (style_mask == 0u || (style_mask & 0x4000u) != 0u)
        return 0;
    if (style_mask == 0x10u)
        return 0;
    if ((style_mask & (0x80u | 0x800u | 0x2000u)) != 0u && (style_mask & 0xfu) == 0u)
        return is_panel ? 1 : 0;
    return 1;
}

/* Host macOS keeps a titled window active while a panel is key (main window),
 * and a titled non-utility panel uses the titled active shadow while key. */
static inline int sl_window_shadow_is_active(int is_key, int is_main) {
    return (is_key || is_main) ? 1 : 0;
}

#endif /* EDEN_WINDOW_SHADOW_POLICY_H */
