/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "HSUIStyle.h"

#include <string.h>

static const HSUIStyleOps *const kHSUIStyles[] = {
    &kHSUIStyleModern,
    &kHSUIStyleClassic,
};

const HSUIStyleOps *HSUIStyleResolve(const char *styleName) {
    if (styleName && styleName[0] != '\0') {
        for (size_t i = 0; i < sizeof(kHSUIStyles) / sizeof(kHSUIStyles[0]); ++i) {
            if (strcmp(kHSUIStyles[i]->name, styleName) == 0) {
                return kHSUIStyles[i];
            }
        }
    }
    return &kHSUIStyleModern;
}
