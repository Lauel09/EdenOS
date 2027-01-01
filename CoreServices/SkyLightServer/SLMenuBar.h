/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */
#ifndef EDEN_SLMENUBAR_H
#define EDEN_SLMENUBAR_H

#include <stdint.h>
#include "SLBackdropBlur.h"

void sl_menubar_draw_classic_bgra(uint8_t *base, uint32_t stride, int clip_x0, int clip_y0,
                                  int clip_x1, int clip_y1, int bar_w, int bar_h,
                                  const sl_harmony_theme_data_t *td, int dark);

void sl_menubar_draw_shadow_bgra(uint8_t *base, uint32_t stride, int clip_x0, int clip_y0,
                                 int clip_x1, int clip_y1, int fb_w, int fb_h, int bar_h,
                                 int shadow_h, const sl_harmony_theme_data_t *td, int dark);

#endif
