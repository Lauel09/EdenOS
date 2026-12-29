/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockStyle.h"

#include <string.h>

static const dock_style_ops_t *const kDockStyles[] = {
    &kDockStylePill,
    &kDockStyleShelf,
};

const dock_style_ops_t *dock_style_resolve(const char *shape_name) {
    if (shape_name && shape_name[0] != '\0') {
        for (size_t i = 0; i < sizeof(kDockStyles) / sizeof(kDockStyles[0]); ++i) {
            if (strcmp(kDockStyles[i]->name, shape_name) == 0) {
                return kDockStyles[i];
            }
        }
    }
    return &kDockStylePill;
}

const dock_style_ops_t *dock_style_for_theme(const HSUITheme *theme) {
    if (!theme || !theme->valid)
        return &kDockStylePill;
    return dock_style_resolve(theme->styles.dockShape);
}
