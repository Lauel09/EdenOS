/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_OVERLAY_BRIDGE_H
#define DOCK_OVERLAY_BRIDGE_H

#include <CoreGraphics/CoreGraphics.h>
#include <HarmonyShellUI/HSUIOverlayCoordinator.h>
#include <dispatch/dispatch.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum dock_overlay_kind {
    DOCK_OVERLAY_NONE = 0,
    DOCK_OVERLAY_CTX = 1,
    DOCK_OVERLAY_STACK = 2
} dock_overlay_kind_t;

typedef void (*dock_overlay_dismiss_cb)(dock_overlay_kind_t kind, HSUIOverlayDismissReason reason,
                                        uint64_t tag, void *ctx);
typedef void (*dock_overlay_lock_cb)(bool locked, void *ctx);

typedef struct dock_overlay_bridge dock_overlay_bridge_t;

/* Create a Dock overlay bridge backed by HSUIOverlayCoordinator on `queue`.
 * All mutators and callbacks must run on `queue`. */
dock_overlay_bridge_t *dock_overlay_bridge_create(
    dispatch_queue_t queue, const HSUIOverlayTransport *transport, const char *overlay_opened_topic,
    const char *shield_state_topic, const char *input_grab_dismissed_topic,
    dock_overlay_dismiss_cb on_dismiss, dock_overlay_lock_cb on_lock_changed, void *ctx);

/* Destroy the bridge and dismiss any active overlay with HSUI_OVERLAY_DISMISS_SHUTDOWN.
 * Must be called on `queue`. */
void dock_overlay_bridge_destroy(dock_overlay_bridge_t *bridge);

/* Register an open context menu or stack popover and acquire a window-only modal
 * input grab (HSUI_INPUT_GRAB_WINDOW_ONLY) so outside clicks dismiss it without
 * leaking to windows underneath (including the Dock icon bar itself).
 * Returns false if locked or if overlay registration fails. */
bool dock_overlay_bridge_open(dock_overlay_bridge_t *bridge, dock_overlay_kind_t kind,
                              CGRect screen_rect_pt, uint32_t window_id, uint64_t tag);

/* Dismiss the active overlay manually and release its modal input grab.
 * If kind != DOCK_OVERLAY_NONE, only dismisses if active kind matches (and if
 * tag != 0, active tag also matches). */
bool dock_overlay_bridge_close(dock_overlay_bridge_t *bridge, dock_overlay_kind_t kind,
                               uint64_t tag);

/* Dismiss the active overlay via Escape and release its modal input grab. */
bool dock_overlay_bridge_escape(dock_overlay_bridge_t *bridge);

bool dock_overlay_bridge_is_locked(const dock_overlay_bridge_t *bridge);
dock_overlay_kind_t dock_overlay_bridge_active_kind(const dock_overlay_bridge_t *bridge);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_OVERLAY_BRIDGE_H */
