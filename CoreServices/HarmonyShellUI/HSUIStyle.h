/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef HARMONY_SHELL_UI_STYLE_H
#define HARMONY_SHELL_UI_STYLE_H

#include "HSUICanvas.h"
#include "HSUIControls.h"
#include "HSUITheme.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Stateless HarmonyShellUI style interface for menus, popovers, and buttons.
 *
 * A style receives geometry and theme values and performs drawing only; it
 * keeps no mutable state and no copy of user settings.
 */
typedef struct HSUIStyleOps {
    const char *name;

    /* Draw popover or menu background chrome (fill, border, rim/bevel). */
    void (*drawSurfaceChrome)(HSUICanvas *canvas, const HSUITheme *theme,
                              const HSUILayoutResult *layout);

    /* Draw inner rim or bevel accent on an already-filled surface or card. */
    void (*drawSurfaceAccent)(HSUICanvas *canvas, const HSUITheme *theme, HSUIRectPt bounds,
                              double radiusPt);

    /* Draw recessed text-field chrome accent inside a control box. */
    void (*drawTextFieldAccent)(HSUICanvas *canvas, const HSUITheme *theme, HSUIRectPt box,
                                double radiusPt);

    /* Draw button/card raised bevel or highlight accent when not active. */
    void (*drawButtonAccent)(HSUICanvas *canvas, const HSUITheme *theme, HSUIRectPt box,
                             double radiusPt, bool active);

    /* Corner radius for a pill/day badge of side `sidePt` (e.g. clock today pill). */
    double (*pillBadgeRadiusPt)(const HSUITheme *theme, double sidePt);
} HSUIStyleOps;

extern const HSUIStyleOps kHSUIStyleModern;
extern const HSUIStyleOps kHSUIStyleClassic;

/* Resolve a style by name ("modern" | "classic"). Unknown names fall back to modern. */
const HSUIStyleOps *HSUIStyleResolve(const char *styleName);

#ifdef __cplusplus
}
#endif

#endif /* HARMONY_SHELL_UI_STYLE_H */
