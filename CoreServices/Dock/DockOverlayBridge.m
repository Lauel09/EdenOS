/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockOverlayBridge.h"

#include <stdlib.h>
#include <string.h>

struct dock_overlay_bridge {
    HSUIOverlayCoordinator *coord;
    dock_overlay_dismiss_cb on_dismiss;
    dock_overlay_lock_cb on_lock_changed;
    void *ctx;
    dock_overlay_kind_t active_kind;
    uint64_t active_id;
    uint64_t active_tag;
};

static void dock_bridge_dismiss_trampoline(uint64_t overlay_id, HSUIOverlayDismissReason reason,
                                           void *user_ctx) {
    dock_overlay_bridge_t *b = (dock_overlay_bridge_t *)user_ctx;
    if (!b)
        return;
    if (b->active_id == 0u || b->active_id != overlay_id)
        return;
    dock_overlay_kind_t kind = b->active_kind;
    uint64_t tag = b->active_tag;
    b->active_kind = DOCK_OVERLAY_NONE;
    b->active_id = 0u;
    b->active_tag = 0u;
    if (b->on_dismiss)
        b->on_dismiss(kind, reason, tag, b->ctx);
}

static void dock_bridge_lock_trampoline(bool locked, void *user_ctx) {
    dock_overlay_bridge_t *b = (dock_overlay_bridge_t *)user_ctx;
    if (!b)
        return;
    if (b->on_lock_changed)
        b->on_lock_changed(locked, b->ctx);
}

dock_overlay_bridge_t *dock_overlay_bridge_create(
    dispatch_queue_t queue, const HSUIOverlayTransport *transport, const char *overlay_opened_topic,
    const char *shield_state_topic, const char *input_grab_dismissed_topic,
    dock_overlay_dismiss_cb on_dismiss, dock_overlay_lock_cb on_lock_changed, void *ctx) {
    if (!queue)
        return NULL;
    dock_overlay_bridge_t *b = (dock_overlay_bridge_t *)calloc(1, sizeof(*b));
    if (!b)
        return NULL;
    b->on_dismiss = on_dismiss;
    b->on_lock_changed = on_lock_changed;
    b->ctx = ctx;

    HSUIOverlayCoordinatorConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.callbackQueue = queue;
    cfg.transport = transport;
    cfg.overlayOpenedTopic = overlay_opened_topic;
    cfg.shieldStateTopic = shield_state_topic;
    cfg.inputGrabDismissedTopic = input_grab_dismissed_topic;
    cfg.lockStateCallback = dock_bridge_lock_trampoline;
    cfg.lockStateContext = b;

    b->coord = HSUIOverlayCoordinatorCreate(&cfg);
    if (!b->coord) {
        free(b);
        return NULL;
    }
    return b;
}

void dock_overlay_bridge_destroy(dock_overlay_bridge_t *bridge) {
    if (!bridge)
        return;
    if (bridge->coord) {
        HSUIOverlayCoordinatorDestroy(bridge->coord);
        bridge->coord = NULL;
    }
    bridge->active_kind = DOCK_OVERLAY_NONE;
    bridge->active_id = 0u;
    bridge->active_tag = 0u;
    free(bridge);
}

bool dock_overlay_bridge_open(dock_overlay_bridge_t *bridge, dock_overlay_kind_t kind,
                              CGRect screen_rect_pt, uint32_t window_id, uint64_t tag) {
    if (!bridge || !bridge->coord || kind == DOCK_OVERLAY_NONE)
        return false;
    if (HSUIOverlayCoordinatorIsLocked(bridge->coord))
        return false;

    uint64_t oid = 0u;
    if (!HSUIOverlayCoordinatorBeginOverlay(bridge->coord, screen_rect_pt,
                                            dock_bridge_dismiss_trampoline, bridge, &oid)) {
        return false;
    }
    bridge->active_kind = kind;
    bridge->active_id = oid;
    bridge->active_tag = tag;

    if (window_id != 0u) {
        (void)HSUIOverlayCoordinatorAcquireInputGrab(bridge->coord, oid, window_id,
                                                     HSUI_INPUT_GRAB_WINDOW_ONLY);
    }
    return true;
}

bool dock_overlay_bridge_close(dock_overlay_bridge_t *bridge, dock_overlay_kind_t kind,
                               uint64_t tag) {
    if (!bridge || !bridge->coord)
        return false;
    if (kind != DOCK_OVERLAY_NONE) {
        if (bridge->active_kind != kind || bridge->active_id == 0u)
            return false;
        if (tag != 0u && bridge->active_tag != tag)
            return false;
        return HSUIOverlayCoordinatorDismiss(bridge->coord, bridge->active_id);
    }
    return HSUIOverlayCoordinatorDismiss(bridge->coord, 0u);
}

bool dock_overlay_bridge_escape(dock_overlay_bridge_t *bridge) {
    if (!bridge || !bridge->coord)
        return false;
    return HSUIOverlayCoordinatorHandleEscape(bridge->coord);
}

bool dock_overlay_bridge_is_locked(const dock_overlay_bridge_t *bridge) {
    if (!bridge || !bridge->coord)
        return false;
    return HSUIOverlayCoordinatorIsLocked(bridge->coord);
}

dock_overlay_kind_t dock_overlay_bridge_active_kind(const dock_overlay_bridge_t *bridge) {
    if (!bridge || !bridge->coord || !HSUIOverlayCoordinatorIsActive(bridge->coord))
        return DOCK_OVERLAY_NONE;
    return bridge->active_kind;
}
