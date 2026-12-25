/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>
#include "HSUIOverlayCoordinator.h"

#if !defined(HSUI_HOST_TEST)
#include <SkyLight/SkyLight.h>
#endif

#include <notify.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static _Atomic uint32_t g_hsui_overlay_gen = 0;

/* ========================================================================= */
/* Default Darwin notifyd transport (zero polling timers, zero dlopen)       */
/* ========================================================================= */

static uint32_t hsui_default_register_dispatch(void *context, const char *topic, int *outToken,
                                               dispatch_queue_t queue,
                                               HSUIOverlayNotifyHandler handler,
                                               void *handlerContext) {
    (void)context;
    if (!topic || !outToken || !queue || !handler) {
        return NOTIFY_STATUS_INVALID_NAME;
    }
    return notify_register_dispatch(topic, outToken, queue, ^(int token) {
        handler(token, handlerContext);
    });
}

static uint32_t hsui_default_cancel_token(void *context, int token) {
    (void)context;
    return notify_cancel(token);
}

static uint32_t hsui_default_set_state(void *context, int token, uint64_t state) {
    (void)context;
    return notify_set_state(token, state);
}

static uint32_t hsui_default_get_state(void *context, int token, uint64_t *outState) {
    (void)context;
    return notify_get_state(token, outState);
}

static uint32_t hsui_default_post_topic(void *context, const char *topic) {
    (void)context;
    if (!topic) {
        return NOTIFY_STATUS_INVALID_NAME;
    }
    return notify_post(topic);
}

static pid_t hsui_default_get_pid(void *context) {
    (void)context;
    return getpid();
}

#if !defined(HSUI_HOST_TEST)
static bool hsui_default_acquire_input_grab(void *context, uint32_t windowId, uint32_t grabFlags) {
    (void)context;
    if (windowId == 0u) {
        return false;
    }
    return SLSAcquireInputGrab(SLSMainConnectionID(), (CGSWindowID)windowId, grabFlags) ==
           kSLSErrorSuccess;
}

static void hsui_default_release_input_grab(void *context, uint32_t windowId) {
    (void)context;
    if (windowId == 0u) {
        return;
    }
    (void)SLSReleaseInputGrab(SLSMainConnectionID(), (CGSWindowID)windowId);
}
#endif

HSUIOverlayTransport HSUIOverlayTransportDefault(void) {
    HSUIOverlayTransport t;
    memset(&t, 0, sizeof(t));
    t.context = NULL;
    t.registerDispatch = hsui_default_register_dispatch;
    t.cancelToken = hsui_default_cancel_token;
    t.setState = hsui_default_set_state;
    t.getState = hsui_default_get_state;
    t.postTopic = hsui_default_post_topic;
    t.getPid = hsui_default_get_pid;
#if !defined(HSUI_HOST_TEST)
    t.acquireInputGrab = hsui_default_acquire_input_grab;
    t.releaseInputGrab = hsui_default_release_input_grab;
#endif
    return t;
}

/* ========================================================================= */
/* Coordinator internals                                                     */
/* ========================================================================= */

struct HSUIOverlayCoordinator {
    _Atomic uint32_t refCount;
    dispatch_queue_t queue;
    HSUIOverlayTransport transport;
    char *overlayOpenedTopic;
    char *shieldStateTopic;
    char *inputGrabDismissedTopic;

    int overlayToken;
    bool hasOverlayToken;
    int shieldToken;
    bool hasShieldToken;
    int grabDismissToken;
    bool hasGrabDismissToken;

    bool destroyed;
    bool locked;
    bool active;
    bool replacing;
    uint64_t activeId;
    uint32_t activeGrabWid;
    bool hasActiveGrab;
    CGRect activeRectPt;
    HSUIOverlayDismissCallback dismissCallback;
    void *dismissContext;

    HSUIOverlayLockStateCallback lockStateCallback;
    void *lockStateContext;
};

static void hsui_overlay_retain(HSUIOverlayCoordinator *coord) {
    if (!coord) {
        return;
    }
    atomic_fetch_add_explicit(&coord->refCount, 1u, memory_order_relaxed);
}

static void hsui_overlay_release(HSUIOverlayCoordinator *coord) {
    if (!coord) {
        return;
    }
    if (atomic_fetch_sub_explicit(&coord->refCount, 1u, memory_order_acq_rel) == 1u) {
        free(coord->overlayOpenedTopic);
        coord->overlayOpenedTopic = NULL;
        free(coord->shieldStateTopic);
        coord->shieldStateTopic = NULL;
        free(coord->inputGrabDismissedTopic);
        coord->inputGrabDismissedTopic = NULL;
        dispatch_queue_t q = coord->queue;
        coord->queue = NULL;
        free(coord);
        if (q) {
            dispatch_release(q);
        }
    }
}

static uint64_t hsui_next_overlay_token_id(HSUIOverlayCoordinator *coord) {
    pid_t pid =
        coord->transport.getPid ? coord->transport.getPid(coord->transport.context) : getpid();
    uint32_t gen = atomic_fetch_add_explicit(&g_hsui_overlay_gen, 1u, memory_order_relaxed) + 1u;
    if (gen == 0u) {
        gen = atomic_fetch_add_explicit(&g_hsui_overlay_gen, 1u, memory_order_relaxed) + 1u;
    }
    return ((uint64_t)(uint32_t)pid << 32) | (uint64_t)gen;
}

static bool hsui_dismiss_active_locked_safe(HSUIOverlayCoordinator *coord,
                                            HSUIOverlayDismissReason reason,
                                            bool releaseGrabInServer) {
    if (!coord || !coord->active) {
        return false;
    }
    uint64_t oldId = coord->activeId;
    uint32_t grabWid = coord->hasActiveGrab ? coord->activeGrabWid : 0u;
    HSUIOverlayDismissCallback cb = coord->dismissCallback;
    void *ctx = coord->dismissContext;

    coord->active = false;
    coord->activeId = 0;
    coord->activeGrabWid = 0u;
    coord->hasActiveGrab = false;
    coord->activeRectPt = CGRectZero;
    coord->dismissCallback = NULL;
    coord->dismissContext = NULL;

    if (releaseGrabInServer && grabWid != 0u && coord->transport.releaseInputGrab) {
        coord->transport.releaseInputGrab(coord->transport.context, grabWid);
    }

    if (cb) {
        cb(oldId, reason, ctx);
    }
    return true;
}

static void hsui_on_overlay_opened_notify(int token, void *handlerContext) {
    HSUIOverlayCoordinator *coord = (HSUIOverlayCoordinator *)handlerContext;
    if (!coord || coord->destroyed || !coord->active || !coord->transport.getState) {
        return;
    }
    hsui_overlay_retain(coord);
    uint64_t remoteState = 0;
    if (coord->transport.getState(coord->transport.context, token, &remoteState) ==
            NOTIFY_STATUS_OK &&
        remoteState != 0 && remoteState != coord->activeId) {
        (void)hsui_dismiss_active_locked_safe(coord, HSUI_OVERLAY_DISMISS_REPLACED_REMOTE, true);
    }
    hsui_overlay_release(coord);
}

static void hsui_on_input_grab_dismissed_notify(int token, void *handlerContext) {
    HSUIOverlayCoordinator *coord = (HSUIOverlayCoordinator *)handlerContext;
    if (!coord || coord->destroyed || !coord->active || !coord->hasActiveGrab ||
        !coord->transport.getState) {
        return;
    }
    hsui_overlay_retain(coord);
    uint64_t state = 0;
    if (coord->transport.getState(coord->transport.context, token, &state) == NOTIFY_STATUS_OK &&
        state != 0) {
        uint32_t wid = (uint32_t)(state & 0xffffffffu);
        uint32_t grabReason = (uint32_t)(state >> 32);
        if (wid != 0u && coord->hasActiveGrab && wid == coord->activeGrabWid) {
            HSUIOverlayDismissReason reason = HSUI_OVERLAY_DISMISS_OUTSIDE_CLICK;
            switch (grabReason) {
            case HSUI_GRAB_DISMISS_OUTSIDE_CLICK:
                reason = HSUI_OVERLAY_DISMISS_OUTSIDE_CLICK;
                break;
            case HSUI_GRAB_DISMISS_SHIELD:
                reason = HSUI_OVERLAY_DISMISS_LOCKED;
                break;
            case HSUI_GRAB_DISMISS_REPLACED:
                reason = HSUI_OVERLAY_DISMISS_REPLACED_REMOTE;
                break;
            default:
                reason = HSUI_OVERLAY_DISMISS_MANUAL;
                break;
            }
            /* Server already released the grab before publishing the notification. */
            (void)hsui_dismiss_active_locked_safe(coord, reason, false);
        }
    }
    hsui_overlay_release(coord);
}

static void hsui_on_shield_state_notify(int token, void *handlerContext) {
    HSUIOverlayCoordinator *coord = (HSUIOverlayCoordinator *)handlerContext;
    if (!coord || coord->destroyed || !coord->transport.getState) {
        return;
    }
    hsui_overlay_retain(coord);
    uint64_t state = 0;
    if (coord->transport.getState(coord->transport.context, token, &state) != NOTIFY_STATUS_OK) {
        hsui_overlay_release(coord);
        return;
    }

    bool nowLocked = (state != 0);
    bool wasLocked = coord->locked;

    /*
     * Commit locked = true BEFORE dismissing any active overlay so that any
     * re-entrant attempt by the dismiss callback to open another overlay is
     * immediately refused.
     */
    coord->locked = nowLocked;

    if (nowLocked) {
        while (coord->active && !coord->destroyed) {
            (void)hsui_dismiss_active_locked_safe(coord, HSUI_OVERLAY_DISMISS_LOCKED, true);
        }
    }

    if (!coord->destroyed && wasLocked != nowLocked && coord->lockStateCallback) {
        HSUIOverlayLockStateCallback lockCb = coord->lockStateCallback;
        void *lockCtx = coord->lockStateContext;
        lockCb(nowLocked, lockCtx);
    }
    hsui_overlay_release(coord);
}

static char *hsui_strdup_or_null(const char *s) {
    if (!s) {
        return NULL;
    }
    size_t len = strlen(s);
    char *copy = (char *)malloc(len + 1u);
    if (!copy) {
        return NULL;
    }
    memcpy(copy, s, len + 1u);
    return copy;
}

/* ========================================================================= */
/* Public API                                                                */
/* ========================================================================= */

HSUIOverlayCoordinator *HSUIOverlayCoordinatorCreate(const HSUIOverlayCoordinatorConfig *config) {
    if (!config || !config->callbackQueue) {
        return NULL;
    }

    HSUIOverlayTransport transport =
        config->transport ? *config->transport : HSUIOverlayTransportDefault();
    if (!transport.registerDispatch || !transport.cancelToken || !transport.setState ||
        !transport.getState || !transport.postTopic) {
        return NULL;
    }

    const char *overlayTopic = (config->overlayOpenedTopic && config->overlayOpenedTopic[0] != '\0')
                                   ? config->overlayOpenedTopic
                                   : HSUI_OVERLAY_OPENED_TOPIC;

    /*
     * Guard against accidentally wiring the stateless lock-request topic as
     * shieldStateTopic.
     */
    if (config->shieldStateTopic &&
        strcmp(config->shieldStateTopic, "org.edenos.loginwindow.lockScreen") == 0) {
        fprintf(
            stderr,
            "HSUIOverlayCoordinator: refusing stateless lockScreen topic as shieldStateTopic\n");
        return NULL;
    }

    HSUIOverlayCoordinator *coord =
        (HSUIOverlayCoordinator *)calloc(1u, sizeof(HSUIOverlayCoordinator));
    if (!coord) {
        return NULL;
    }

    atomic_init(&coord->refCount, 1u);
    coord->queue = config->callbackQueue;
    dispatch_retain(coord->queue);
    coord->transport = transport;
    coord->overlayToken = NOTIFY_TOKEN_INVALID;
    coord->shieldToken = NOTIFY_TOKEN_INVALID;
    coord->grabDismissToken = NOTIFY_TOKEN_INVALID;
    coord->lockStateCallback = config->lockStateCallback;
    coord->lockStateContext = config->lockStateContext;

    coord->overlayOpenedTopic = hsui_strdup_or_null(overlayTopic);
    if (!coord->overlayOpenedTopic) {
        HSUIOverlayCoordinatorDestroy(coord);
        return NULL;
    }

    if (config->shieldStateTopic && config->shieldStateTopic[0] != '\0') {
        coord->shieldStateTopic = hsui_strdup_or_null(config->shieldStateTopic);
        if (!coord->shieldStateTopic) {
            HSUIOverlayCoordinatorDestroy(coord);
            return NULL;
        }
    }

    if (config->inputGrabDismissedTopic && config->inputGrabDismissedTopic[0] != '\0') {
        coord->inputGrabDismissedTopic = hsui_strdup_or_null(config->inputGrabDismissedTopic);
        if (!coord->inputGrabDismissedTopic) {
            HSUIOverlayCoordinatorDestroy(coord);
            return NULL;
        }
    }

    uint32_t rc = coord->transport.registerDispatch(
        coord->transport.context, coord->overlayOpenedTopic, &coord->overlayToken, coord->queue,
        hsui_on_overlay_opened_notify, coord);
    if (rc != NOTIFY_STATUS_OK) {
        fprintf(stderr, "HSUIOverlayCoordinator: registerDispatch('%s') failed (rc=%u)\n",
                coord->overlayOpenedTopic, rc);
        HSUIOverlayCoordinatorDestroy(coord);
        return NULL;
    }
    coord->hasOverlayToken = true;

    if (coord->shieldStateTopic) {
        rc = coord->transport.registerDispatch(coord->transport.context, coord->shieldStateTopic,
                                               &coord->shieldToken, coord->queue,
                                               hsui_on_shield_state_notify, coord);
        if (rc != NOTIFY_STATUS_OK) {
            fprintf(stderr, "HSUIOverlayCoordinator: registerDispatch('%s') failed (rc=%u)\n",
                    coord->shieldStateTopic, rc);
            HSUIOverlayCoordinatorDestroy(coord);
            return NULL;
        }
        coord->hasShieldToken = true;

        /*
         * Read current shield state immediately at registration so a process
         * that launches while the screen is already locked is suppressed.
         */
        uint64_t initialState = 0;
        if (coord->transport.getState(coord->transport.context, coord->shieldToken,
                                      &initialState) == NOTIFY_STATUS_OK &&
            initialState != 0) {
            coord->locked = true;
        }
    }

    if (coord->inputGrabDismissedTopic) {
        rc = coord->transport.registerDispatch(
            coord->transport.context, coord->inputGrabDismissedTopic, &coord->grabDismissToken,
            coord->queue, hsui_on_input_grab_dismissed_notify, coord);
        if (rc != NOTIFY_STATUS_OK) {
            fprintf(stderr, "HSUIOverlayCoordinator: registerDispatch('%s') failed (rc=%u)\n",
                    coord->inputGrabDismissedTopic, rc);
            HSUIOverlayCoordinatorDestroy(coord);
            return NULL;
        }
        coord->hasGrabDismissToken = true;
    }

    return coord;
}

void HSUIOverlayCoordinatorDestroy(HSUIOverlayCoordinator *coord) {
    if (!coord || coord->destroyed) {
        return;
    }
    coord->destroyed = true;
    hsui_overlay_retain(coord);

    bool hadTokens = coord->hasShieldToken || coord->hasOverlayToken || coord->hasGrabDismissToken;

    if (coord->hasGrabDismissToken) {
        (void)coord->transport.cancelToken(coord->transport.context, coord->grabDismissToken);
        coord->hasGrabDismissToken = false;
        coord->grabDismissToken = NOTIFY_TOKEN_INVALID;
    }
    if (coord->hasShieldToken) {
        (void)coord->transport.cancelToken(coord->transport.context, coord->shieldToken);
        coord->hasShieldToken = false;
        coord->shieldToken = NOTIFY_TOKEN_INVALID;
    }
    if (coord->hasOverlayToken) {
        (void)coord->transport.cancelToken(coord->transport.context, coord->overlayToken);
        coord->hasOverlayToken = false;
        coord->overlayToken = NOTIFY_TOKEN_INVALID;
    }

    while (coord->active) {
        (void)hsui_dismiss_active_locked_safe(coord, HSUI_OVERLAY_DISMISS_SHUTDOWN, true);
    }

    dispatch_queue_t q = coord->queue;
    if (hadTokens && q) {
        /*
         * Any notification block already queued on the serial callbackQueue
         * before cancelToken() runs ahead of this block in FIFO order, sees
         * coord->destroyed == true, and exits without touching freed memory.
         * Topic strings and coord stay alive until the last in-flight caller
         * and this deferred owner release have both completed.
         */
        dispatch_retain(q);
        dispatch_async(q, ^{
            hsui_overlay_release(coord);
            dispatch_release(q);
        });
    } else {
        hsui_overlay_release(coord);
    }

    hsui_overlay_release(coord);
}

bool HSUIOverlayCoordinatorBeginOverlay(HSUIOverlayCoordinator *coord, CGRect screenRectPt,
                                        HSUIOverlayDismissCallback dismissCallback,
                                        void *userContext, uint64_t *outOverlayId) {
    if (outOverlayId) {
        *outOverlayId = 0;
    }
    if (!coord || coord->destroyed || coord->locked || coord->replacing) {
        return false;
    }

    hsui_overlay_retain(coord);

    /*
     * Refuse any re-entrant BeginOverlay from inside a REPLACED_LOCAL dismiss
     * callback by setting coord->replacing before dismissing. The outer
     * BeginOverlay request wins, every opened overlay receives exactly one
     * dismiss callback, and a callback that tries to reopen itself cannot loop.
     */
    if (coord->active) {
        coord->replacing = true;
        (void)hsui_dismiss_active_locked_safe(coord, HSUI_OVERLAY_DISMISS_REPLACED_LOCAL, true);
        coord->replacing = false;
        if (coord->destroyed || coord->locked) {
            hsui_overlay_release(coord);
            return false;
        }
    }

    uint64_t newId = hsui_next_overlay_token_id(coord);
    coord->active = true;
    coord->activeId = newId;
    coord->activeRectPt = screenRectPt;
    coord->dismissCallback = dismissCallback;
    coord->dismissContext = userContext;

    if (outOverlayId) {
        *outOverlayId = newId;
    }

    if (coord->hasOverlayToken) {
        (void)coord->transport.setState(coord->transport.context, coord->overlayToken, newId);
        (void)coord->transport.postTopic(coord->transport.context, coord->overlayOpenedTopic);
    }
    hsui_overlay_release(coord);
    return true;
}

void HSUIOverlayCoordinatorUpdateRect(HSUIOverlayCoordinator *coord, uint64_t overlayId,
                                      CGRect screenRectPt) {
    if (!coord || coord->destroyed || !coord->active) {
        return;
    }
    if (overlayId != 0 && coord->activeId != overlayId) {
        return;
    }
    coord->activeRectPt = screenRectPt;
}

bool HSUIOverlayCoordinatorAcquireInputGrab(HSUIOverlayCoordinator *coord, uint64_t overlayId,
                                            uint32_t windowId, uint32_t grabFlags) {
    if (!coord || coord->destroyed || !coord->active || coord->locked || windowId == 0u) {
        return false;
    }
    if (overlayId != 0 && coord->activeId != overlayId) {
        return false;
    }
    if (coord->hasActiveGrab && coord->activeGrabWid != windowId &&
        coord->transport.releaseInputGrab) {
        coord->transport.releaseInputGrab(coord->transport.context, coord->activeGrabWid);
        coord->hasActiveGrab = false;
        coord->activeGrabWid = 0u;
    }
    if (coord->transport.acquireInputGrab) {
        if (!coord->transport.acquireInputGrab(coord->transport.context, windowId, grabFlags)) {
            return false;
        }
    }
    coord->activeGrabWid = windowId;
    coord->hasActiveGrab = true;
    return true;
}

bool HSUIOverlayCoordinatorDismiss(HSUIOverlayCoordinator *coord, uint64_t overlayId) {
    if (!coord || coord->destroyed || !coord->active) {
        return false;
    }
    if (overlayId != 0 && coord->activeId != overlayId) {
        return false;
    }
    hsui_overlay_retain(coord);
    bool dismissed = hsui_dismiss_active_locked_safe(coord, HSUI_OVERLAY_DISMISS_MANUAL, true);
    hsui_overlay_release(coord);
    return dismissed;
}

bool HSUIOverlayCoordinatorHandleEscape(HSUIOverlayCoordinator *coord) {
    if (!coord || coord->destroyed || !coord->active) {
        return false;
    }
    hsui_overlay_retain(coord);
    bool dismissed = hsui_dismiss_active_locked_safe(coord, HSUI_OVERLAY_DISMISS_ESCAPE, true);
    hsui_overlay_release(coord);
    return dismissed;
}

bool HSUIOverlayCoordinatorHandleOutsideClick(HSUIOverlayCoordinator *coord,
                                              CGPoint screenPointPt) {
    if (!coord || coord->destroyed || !coord->active) {
        return false;
    }
    if (CGRectContainsPoint(coord->activeRectPt, screenPointPt)) {
        return false;
    }
    hsui_overlay_retain(coord);
    bool dismissed =
        hsui_dismiss_active_locked_safe(coord, HSUI_OVERLAY_DISMISS_OUTSIDE_CLICK, true);
    hsui_overlay_release(coord);
    return dismissed;
}

bool HSUIOverlayCoordinatorIsActive(const HSUIOverlayCoordinator *coord) {
    return (coord && !coord->destroyed) ? coord->active : false;
}

uint64_t HSUIOverlayCoordinatorActiveId(const HSUIOverlayCoordinator *coord) {
    return (coord && !coord->destroyed && coord->active) ? coord->activeId : 0;
}

bool HSUIOverlayCoordinatorIsLocked(const HSUIOverlayCoordinator *coord) {
    return (coord && !coord->destroyed) ? coord->locked : false;
}

dispatch_queue_t HSUIOverlayCoordinatorQueue(const HSUIOverlayCoordinator *coord) {
    return (coord && !coord->destroyed) ? coord->queue : NULL;
}
