/* SPDX-License-Identifier: MPL-2.0 */
/*
 * WPEDisplayEden — WPEPlatform display backend for EdenOS (2x Retina IOSurface).
 */

#ifndef WPE_DISPLAY_EDEN_H
#define WPE_DISPLAY_EDEN_H

#include <glib-object.h>
#include <wpe/wpe-platform.h>

G_BEGIN_DECLS

#define WPE_TYPE_DISPLAY_EDEN (wpe_display_eden_get_type())
G_DECLARE_FINAL_TYPE(WPEDisplayEden, wpe_display_eden, WPE, DISPLAY_EDEN, WPEDisplay)

WPEDisplay *wpe_display_eden_new(void);

double wpe_display_eden_get_scale(WPEDisplayEden *display);

void wpe_display_eden_set_scale(WPEDisplayEden *display, double scale);

G_END_DECLS

#endif /* WPE_DISPLAY_EDEN_H */
