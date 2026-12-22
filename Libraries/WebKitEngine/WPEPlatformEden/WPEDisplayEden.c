/* SPDX-License-Identifier: MPL-2.0 */
/*
 * WPEDisplayEden & WPEToplevelEden implementation.
 */

#include "WPEDisplayEden.h"

#include "WPEViewEden.h"
#include <gio/gio.h>

/* ---- Internal WPEToplevelEden ---- */

#define WPE_TYPE_TOPLEVEL_EDEN (wpe_toplevel_eden_get_type())
G_DECLARE_FINAL_TYPE(WPEToplevelEden, wpe_toplevel_eden, WPE, TOPLEVEL_EDEN, WPEToplevel)

struct _WPEToplevelEden {
    WPEToplevel parent;
};

G_DEFINE_FINAL_TYPE(WPEToplevelEden, wpe_toplevel_eden, WPE_TYPE_TOPLEVEL)

static gboolean resize_view_cb(WPEToplevel *toplevel, WPEView *view, gpointer user_data)
{
    (void)user_data;
    int width = 0;
    int height = 0;
    wpe_toplevel_get_size(toplevel, &width, &height);
    wpe_view_resized(view, width, height);
    return FALSE;
}

static gboolean wpe_toplevel_eden_resize(WPEToplevel *toplevel, int width, int height)
{
    wpe_toplevel_resized(toplevel, width, height);
    wpe_toplevel_foreach_view(toplevel, resize_view_cb, NULL);
    return TRUE;
}

static gboolean wpe_toplevel_eden_set_fullscreen(WPEToplevel *toplevel, gboolean fullscreen)
{
    WPEToplevelState state = wpe_toplevel_get_state(toplevel);
    if (fullscreen)
        state = (WPEToplevelState)(state | WPE_TOPLEVEL_STATE_FULLSCREEN);
    else
        state = (WPEToplevelState)(state & ~WPE_TOPLEVEL_STATE_FULLSCREEN);
    wpe_toplevel_state_changed(toplevel, state);
    return TRUE;
}

static void wpe_toplevel_eden_constructed(GObject *object)
{
    G_OBJECT_CLASS(wpe_toplevel_eden_parent_class)->constructed(object);
    WPEToplevel *toplevel = WPE_TOPLEVEL(object);
    wpe_toplevel_state_changed(toplevel, WPE_TOPLEVEL_STATE_ACTIVE);

    WPEDisplay *display = wpe_toplevel_get_display(toplevel);
    double scale = WPE_IS_DISPLAY_EDEN(display)
                       ? wpe_display_eden_get_scale(WPE_DISPLAY_EDEN(display))
                       : 2.0;
    wpe_toplevel_scale_changed(toplevel, scale);
}

static void wpe_toplevel_eden_class_init(WPEToplevelEdenClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    object_class->constructed = wpe_toplevel_eden_constructed;

    WPEToplevelClass *toplevel_class = WPE_TOPLEVEL_CLASS(klass);
    toplevel_class->resize = wpe_toplevel_eden_resize;
    toplevel_class->set_fullscreen = wpe_toplevel_eden_set_fullscreen;
}

static void wpe_toplevel_eden_init(WPEToplevelEden *self)
{
    (void)self;
}

/* ---- WPEDisplayEden ---- */

struct _WPEDisplayEden {
    WPEDisplay parent;
    double scale;
};

G_DEFINE_FINAL_TYPE_WITH_CODE(
    WPEDisplayEden,
    wpe_display_eden,
    WPE_TYPE_DISPLAY,
    if (g_io_extension_point_lookup(WPE_DISPLAY_EXTENSION_POINT_NAME)) {
        g_io_extension_point_implement(WPE_DISPLAY_EXTENSION_POINT_NAME, g_define_type_id, "eden",
                                       100);
    })

static gboolean wpe_display_eden_connect(WPEDisplay *display, GError **error)
{
    (void)display;
    (void)error;
    return TRUE;
}

static WPEView *wpe_display_eden_create_view(WPEDisplay *display)
{
    return WPE_VIEW(g_object_new(WPE_TYPE_VIEW_EDEN, "display", display, NULL));
}

static WPEToplevel *wpe_display_eden_create_toplevel(WPEDisplay *display, guint max_views)
{
    return WPE_TOPLEVEL(
        g_object_new(WPE_TYPE_TOPLEVEL_EDEN, "display", display, "max-views", max_views, NULL));
}

static gpointer wpe_display_eden_get_egl_display(WPEDisplay *display, GError **error)
{
    (void)display;
    g_set_error_literal(error, WPE_EGL_ERROR, WPE_EGL_ERROR_NOT_AVAILABLE,
                        "WPEDisplayEden uses Skia CPU + IOSurface BGRA8 path");
    return NULL;
}

static void wpe_display_eden_class_init(WPEDisplayEdenClass *klass)
{
    WPEDisplayClass *display_class = WPE_DISPLAY_CLASS(klass);
    display_class->connect = wpe_display_eden_connect;
    display_class->create_view = wpe_display_eden_create_view;
    display_class->create_toplevel = wpe_display_eden_create_toplevel;
    display_class->get_egl_display = wpe_display_eden_get_egl_display;
}

static void wpe_display_eden_init(WPEDisplayEden *self)
{
    self->scale = 2.0;
}

WPEDisplay *wpe_display_eden_new(void)
{
    return WPE_DISPLAY(g_object_new(WPE_TYPE_DISPLAY_EDEN, NULL));
}

double wpe_display_eden_get_scale(WPEDisplayEden *display)
{
    g_return_val_if_fail(WPE_IS_DISPLAY_EDEN(display), 2.0);
    return display->scale;
}

void wpe_display_eden_set_scale(WPEDisplayEden *display, double scale)
{
    g_return_if_fail(WPE_IS_DISPLAY_EDEN(display));
    if (scale > 0.0)
        display->scale = scale;
}
