/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef EDEN_HSUI_OVERLAY_COORDINATOR_H
#define EDEN_HSUI_OVERLAY_COORDINATOR_H

#include <CoreGraphics/CoreGraphics.h>
#include <dispatch/dispatch.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Cross-process Darwin notifyd topic posted whenever any Harmony shell process
 * opens a menu or popover. Its 64-bit state encodes:
 *   ((uint64_t)(uint32_t)pid << 32) | (uint64_t)generation
 * so recipients can tell whether a notification came from another overlay
 * without polling timers.
 */
#define HSUI_OVERLAY_OPENED_TOPIC "org.edenos.harmony.overlayOpened"

/**
 * SkyLightServer modal input-grab dismissal topic. Its 64-bit state packs
 * ((uint64_t)reason << 32) | (uint64_t)windowId.
 */
#define HSUI_INPUT_GRAB_DISMISSED_TOPIC "org.edenos.skylight.inputGrabDismissed"

/* Modal input-grab flags matching SkyLight.h (kSLSInputGrab*). */
#define HSUI_INPUT_GRAB_DEFAULT 0u
#define HSUI_INPUT_GRAB_WINDOW_ONLY (1u << 0)

/* Modal input-grab dismissal reasons matching SkyLight.h (kSLSGrabDismiss*). */
#define HSUI_GRAB_DISMISS_OUTSIDE_CLICK 1u
#define HSUI_GRAB_DISMISS_SHIELD 2u
#define HSUI_GRAB_DISMISS_OWNER_EXIT 3u
#define HSUI_GRAB_DISMISS_WINDOW_CLOSED 4u
#define HSUI_GRAB_DISMISS_REPLACED 5u
#define HSUI_GRAB_DISMISS_SESSION_RESET 6u

typedef enum HSUIOverlayDismissReason {
    HSUI_OVERLAY_DISMISS_MANUAL = 0,
    HSUI_OVERLAY_DISMISS_REPLACED_LOCAL = 1,
    HSUI_OVERLAY_DISMISS_REPLACED_REMOTE = 2,
    HSUI_OVERLAY_DISMISS_ESCAPE = 3,
    HSUI_OVERLAY_DISMISS_OUTSIDE_CLICK = 4,
    HSUI_OVERLAY_DISMISS_LOCKED = 5,
    HSUI_OVERLAY_DISMISS_SHUTDOWN = 6
} HSUIOverlayDismissReason;

/**
 * Callback fired when the active overlay is dismissed.
 *
 * Queue contract: ALL callbacks (dismissCallback and lockStateCallback) execute
 * exclusively on the single dispatch_queue_t passed to
 * HSUIOverlayCoordinatorCreate(). Callers should also invoke coordinator
 * mutators on that queue.
 */
typedef void (*HSUIOverlayDismissCallback)(uint64_t overlayId, HSUIOverlayDismissReason reason,
                                           void *userContext);

/**
 * Optional callback fired on the coordinator's callbackQueue whenever the
 * screen lock shield state changes.
 */
typedef void (*HSUIOverlayLockStateCallback)(bool locked, void *userContext);

/**
 * Notification callback signature used by HSUIOverlayTransport.
 */
typedef void (*HSUIOverlayNotifyHandler)(int token, void *handlerContext);

/**
 * Notification transport vtable backing cross-process overlay coordination and
 * lock-screen shield state observation.
 *
 * Lock-state contract:
 *   "org.edenos.loginwindow.lockScreen" is a stateless lock REQUEST and MUST
 *   NOT be used to read lock state. Lock state (1 = locked, 0 = unlocked) is
 *   observed through this transport via the configured shieldStateTopic (once
 *   the stateful shield-state topic lands in SkyLight/loginwindow) or via a
 *   custom transport in tests. The coordinator reads the current shield state
 *   immediately at registration so a process starting while locked is
 *   suppressed from opening overlays.
 */
typedef struct HSUIOverlayTransport {
    void *context;
    uint32_t (*registerDispatch)(void *context, const char *topic, int *outToken,
                                 dispatch_queue_t queue, HSUIOverlayNotifyHandler handler,
                                 void *handlerContext);
    uint32_t (*cancelToken)(void *context, int token);
    uint32_t (*setState)(void *context, int token, uint64_t state);
    uint32_t (*getState)(void *context, int token, uint64_t *outState);
    uint32_t (*postTopic)(void *context, const char *topic);
    pid_t (*getPid)(void *context);
    /* Optional modal input-grab hooks (wired to SLSAcquireInputGrab /
     * SLSReleaseInputGrab in HSUIOverlayTransportDefault()). */
    bool (*acquireInputGrab)(void *context, uint32_t windowId, uint32_t grabFlags);
    void (*releaseInputGrab)(void *context, uint32_t windowId);
} HSUIOverlayTransport;

typedef struct HSUIOverlayCoordinatorConfig {
    /**
     * Required serial queue on which ALL callbacks run. Must not be NULL.
     */
    dispatch_queue_t callbackQueue;

    /**
     * Optional notification transport. NULL selects the default Darwin notifyd
     * transport (zero polling timers, zero dlopen).
     */
    const HSUIOverlayTransport *transport;

    /**
     * Optional cross-process overlay-opened topic name.
     * NULL defaults to HSUI_OVERLAY_OPENED_TOPIC.
     */
    const char *overlayOpenedTopic;

    /**
     * Optional stateful lock-shield topic name carrying 1 (locked) / 0
     * (unlocked) via notify_get_state(). Leave NULL until the stateful
     * shield-state topic lands; NEVER pass "org.edenos.loginwindow.lockScreen".
     */
    const char *shieldStateTopic;

    /**
     * Optional SkyLight modal input-grab dismissal topic carrying
     * ((reason << 32) | wid) via notify_get_state(), e.g.
     * HSUI_INPUT_GRAB_DISMISSED_TOPIC. When non-NULL, compositor dismissal of
     * the grabbed window automatically dismisses the active overlay on
     * callbackQueue.
     */
    const char *inputGrabDismissedTopic;

    /**
     * Optional callback invoked on callbackQueue when lock state transitions.
     */
    HSUIOverlayLockStateCallback lockStateCallback;
    void *lockStateContext;
} HSUIOverlayCoordinatorConfig;

typedef struct HSUIOverlayCoordinator HSUIOverlayCoordinator;

/**
 * Returns the default Darwin notifyd transport vtable.
 */
HSUIOverlayTransport HSUIOverlayTransportDefault(void);

/**
 * Creates a coordinator bound to config->callbackQueue.
 * Returns NULL if config is NULL, config->callbackQueue is NULL, or topic
 * registration fails.
 *
 * If shieldStateTopic is non-NULL, the coordinator immediately reads its
 * current state at registration time; a non-zero state suppresses overlays
 * right away.
 */
HSUIOverlayCoordinator *HSUIOverlayCoordinatorCreate(const HSUIOverlayCoordinatorConfig *config);

/**
 * Dismisses any active overlay (with HSUI_OVERLAY_DISMISS_SHUTDOWN), cancels
 * notification registrations, and frees the coordinator.
 * Must be called on callbackQueue (or once no callbacks are in flight).
 */
void HSUIOverlayCoordinatorDestroy(HSUIOverlayCoordinator *coord);

/**
 * Opens a new overlay with the given screen-space bounds (in points).
 *
 * - If the coordinator is currently locked, this is refused immediately and
 *   returns false (including if called re-entrantly from a lock-dismissal
 *   callback, because locked=true is committed BEFORE dismissing).
 * - If another overlay is already active on this coordinator, it is dismissed
 *   first with HSUI_OVERLAY_DISMISS_REPLACED_LOCAL. Re-entrant calls to
 *   HSUIOverlayCoordinatorBeginOverlay() from inside a replacement dismiss
 *   callback are refused (returning false with *outOverlayId set to 0) so the
 *   outer request wins and a reopening callback cannot loop without end.
 * - Broadcasts the new overlay token on overlayOpenedTopic so other processes
 *   dismiss their active menus/popovers.
 */
bool HSUIOverlayCoordinatorBeginOverlay(HSUIOverlayCoordinator *coord, CGRect screenRectPt,
                                        HSUIOverlayDismissCallback dismissCallback,
                                        void *userContext, uint64_t *outOverlayId);

/**
 * Updates the active overlay's screen-space bounds (e.g. after auto-resize).
 * Ignored if overlayId does not match the currently active overlay.
 */
void HSUIOverlayCoordinatorUpdateRect(HSUIOverlayCoordinator *coord, uint64_t overlayId,
                                      CGRect screenRectPt);

/**
 * Acquires a SkyLight modal input grab for the active overlay's window.
 * Call after showing the window so outside clicks are swallowed by
 * SkyLightServer without reaching windows underneath.
 *
 * Pass HSUI_INPUT_GRAB_DEFAULT (0) for multi-window shell hosts whose own
 * strip/submenu windows stay inside the grab, or HSUI_INPUT_GRAB_WINDOW_ONLY
 * (1 << 0) for an app popup that must dismiss on clicks in its own main window.
 * The coordinator automatically releases the grab when the overlay is
 * dismissed, replaced, locked, or destroyed.
 */
bool HSUIOverlayCoordinatorAcquireInputGrab(HSUIOverlayCoordinator *coord, uint64_t overlayId,
                                            uint32_t windowId, uint32_t grabFlags);

/**
 * Dismisses the active overlay manually with HSUI_OVERLAY_DISMISS_MANUAL.
 * Pass overlayId == 0 to dismiss whichever overlay is active, or a specific
 * overlayId to dismiss only if it is still the active overlay.
 * Returns true if an overlay was dismissed.
 */
bool HSUIOverlayCoordinatorDismiss(HSUIOverlayCoordinator *coord, uint64_t overlayId);

/**
 * Dismisses the active overlay with HSUI_OVERLAY_DISMISS_ESCAPE.
 * Returns true if an active overlay was dismissed.
 */
bool HSUIOverlayCoordinatorHandleEscape(HSUIOverlayCoordinator *coord);

/**
 * Tests a pointer-down point (in screen points) against the active overlay's
 * screenRectPt. If the point falls outside the rect, dismisses the active
 * overlay with HSUI_OVERLAY_DISMISS_OUTSIDE_CLICK and returns true. Returns
 * false if no overlay is active or the click landed inside the overlay.
 *
 * When a modal input grab is acquired via HSUIOverlayCoordinatorAcquireInputGrab
 * and inputGrabDismissedTopic is configured, SkyLightServer swallows outside
 * clicks before they reach windows underneath and posts the dismissal topic.
 */
bool HSUIOverlayCoordinatorHandleOutsideClick(HSUIOverlayCoordinator *coord, CGPoint screenPointPt);

/**
 * Query helpers.
 */
bool HSUIOverlayCoordinatorIsActive(const HSUIOverlayCoordinator *coord);
uint64_t HSUIOverlayCoordinatorActiveId(const HSUIOverlayCoordinator *coord);
bool HSUIOverlayCoordinatorIsLocked(const HSUIOverlayCoordinator *coord);
dispatch_queue_t HSUIOverlayCoordinatorQueue(const HSUIOverlayCoordinator *coord);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_HSUI_OVERLAY_COORDINATOR_H */
