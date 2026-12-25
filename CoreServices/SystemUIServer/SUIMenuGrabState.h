/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef SUI_MENU_GRAB_STATE_H
#define SUI_MENU_GRAB_STATE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Bounded window (250 ms) matching a single HID left-down click against the
 * SkyLight inputGrabDismissed notification that arrives on a separate channel.
 */
#define SUI_MENU_GRAB_RACE_WINDOW_NS 250000000ULL

typedef enum SUIMenuClickTarget {
    SUI_MENU_CLICK_OUTSIDE = 0,
    SUI_MENU_CLICK_TITLE = 1
} SUIMenuClickTarget;

typedef enum SUIMenuGrabAction {
    SUI_MENU_GRAB_ACTION_NONE = 0,
    SUI_MENU_GRAB_ACTION_OPEN_NEW = 1,
    SUI_MENU_GRAB_ACTION_KEEP_OPEN_REGRAB = 2,
    SUI_MENU_GRAB_ACTION_CLOSE = 3
} SUIMenuGrabAction;

/*
 * Grab-ID-tied coordination state between SystemUIServer's HID click stream
 * and SkyLightServer's asynchronous inputGrabDismissed notifications.
 *
 * Replaces the old monotonic ignore counter so:
 *  - Coalesced or dropped grab-dismiss notifications can never leave stale
 *    ignore credit that swallows a later real outside click.
 *  - Both arrival orders (HID click first vs inputGrabDismissed first) behave
 *    identically for same-title toggle, other-title switch, click after hover
 *    scrub, and real outside clicks.
 */
typedef struct SUIMenuGrabState {
    uint64_t nextGrabId;
    uint64_t activeGrabId;
    int activeMenuIdx;
    int hoverScrubbedIdx;

    /* Order A (HID click arrived before inputGrabDismissed): single grab ID
     * whose in-flight OUTSIDE_CLICK dismissal should be ignored once. */
    uint64_t pendingOutsideDismissGrabId;
    uint64_t pendingOutsideDismissDeadlineNs;

    /* Order B (inputGrabDismissed arrived before HID click): single-use record
     * of the dismissed grab so the paired HID click on the same title does not
     * immediately reopen the menu. */
    bool recentDismissValid;
    uint64_t recentDismissGrabId;
    int recentDismissMenuIdx;
    int recentDismissHoverScrubbedIdx;
    uint64_t recentDismissDeadlineNs;
} SUIMenuGrabState;

void SUIMenuGrabStateInit(SUIMenuGrabState *state);

/* Sync state when a menu opens or switches via IPC or hover scrub (no click). */
void SUIMenuGrabStateOnExternalOpen(SUIMenuGrabState *state, int menuIdx, bool isHoverScrub);

/* Clear hover-scrubbed title marker when pointer moves into menu/submenu rows. */
void SUIMenuGrabStateClearHoverScrub(SUIMenuGrabState *state);

/* Reset state when a menu closes explicitly (Esc, item activation, lock, etc.). */
void SUIMenuGrabStateOnExplicitClose(SUIMenuGrabState *state);

/*
 * Process an HID left-button down event outside the menu/submenu rows.
 *  - SUI_MENU_GRAB_ACTION_NONE: do nothing (e.g. Order B same-title toggle or
 *    click outside while already closed).
 *  - SUI_MENU_GRAB_ACTION_OPEN_NEW: open titleIdx and acquire input grab.
 *  - SUI_MENU_GRAB_ACTION_KEEP_OPEN_REGRAB: keep/switch to titleIdx and
 *    re-acquire input grab.
 *  - SUI_MENU_GRAB_ACTION_CLOSE: close the open menu and release input grab.
 */
SUIMenuGrabAction SUIMenuGrabStateOnMouseDown(SUIMenuGrabState *state, SUIMenuClickTarget target,
                                              int titleIdx, uint64_t nowNs);

/*
 * Process a SkyLight inputGrabDismissed notification for g_menu_wid.
 *  - SUI_MENU_GRAB_ACTION_CLOSE: close the menu without calling
 *    SLSReleaseInputGrab (SkyLight already released the grab). Do NOT call
 *    SUIMenuGrabStateOnExplicitClose() afterward; recentDismiss is armed for
 *    OUTSIDE_CLICK so Order B pairs with the trailing HID click.
 *  - SUI_MENU_GRAB_ACTION_NONE: keep current state. If *outReacquireGrab is
 *    true, caller should call SLSAcquireInputGrab() so the switched menu holds
 *    the live grab even if SkyLight processed the click after the first grab.
 */
SUIMenuGrabAction SUIMenuGrabStateOnGrabDismiss(SUIMenuGrabState *state, bool isOutsideClick,
                                                uint64_t nowNs, bool *outReacquireGrab);

#ifdef __cplusplus
}
#endif

#endif /* SUI_MENU_GRAB_STATE_H */
