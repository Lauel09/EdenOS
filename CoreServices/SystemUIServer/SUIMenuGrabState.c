/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "SUIMenuGrabState.h"

#include <string.h>

static void sui_menu_grab_clear_pending(SUIMenuGrabState *s) {
    s->pendingOutsideDismissGrabId = 0;
    s->pendingOutsideDismissDeadlineNs = 0;
}

static void sui_menu_grab_clear_recent(SUIMenuGrabState *s) {
    s->recentDismissValid = false;
    s->recentDismissGrabId = 0;
    s->recentDismissMenuIdx = -1;
    s->recentDismissHoverScrubbedIdx = -1;
    s->recentDismissDeadlineNs = 0;
}

static void sui_menu_grab_expire(SUIMenuGrabState *s, uint64_t nowNs) {
    if (s->pendingOutsideDismissGrabId != 0 && nowNs > s->pendingOutsideDismissDeadlineNs) {
        sui_menu_grab_clear_pending(s);
    }
    if (s->recentDismissValid && nowNs > s->recentDismissDeadlineNs) {
        sui_menu_grab_clear_recent(s);
    }
}

void SUIMenuGrabStateInit(SUIMenuGrabState *state) {
    if (!state) {
        return;
    }
    memset(state, 0, sizeof(*state));
    state->activeMenuIdx = -1;
    state->hoverScrubbedIdx = -1;
    state->recentDismissMenuIdx = -1;
    state->recentDismissHoverScrubbedIdx = -1;
}

void SUIMenuGrabStateOnExternalOpen(SUIMenuGrabState *state, int menuIdx, bool isHoverScrub) {
    if (!state || menuIdx < 0) {
        return;
    }
    sui_menu_grab_clear_recent(state);
    if (state->activeGrabId == 0) {
        state->activeGrabId = ++state->nextGrabId;
        sui_menu_grab_clear_pending(state);
    }
    state->activeMenuIdx = menuIdx;
    state->hoverScrubbedIdx = isHoverScrub ? menuIdx : -1;
}

void SUIMenuGrabStateClearHoverScrub(SUIMenuGrabState *state) {
    if (!state) {
        return;
    }
    state->hoverScrubbedIdx = -1;
}

void SUIMenuGrabStateOnExplicitClose(SUIMenuGrabState *state) {
    if (!state) {
        return;
    }
    state->activeGrabId = 0;
    state->activeMenuIdx = -1;
    state->hoverScrubbedIdx = -1;
    sui_menu_grab_clear_pending(state);
    sui_menu_grab_clear_recent(state);
}

SUIMenuGrabAction SUIMenuGrabStateOnMouseDown(SUIMenuGrabState *state, SUIMenuClickTarget target,
                                              int titleIdx, uint64_t nowNs) {
    if (!state) {
        return SUI_MENU_GRAB_ACTION_NONE;
    }
    sui_menu_grab_expire(state, nowNs);

    /* Case 1: A menu is currently open. */
    if (state->activeGrabId != 0 && state->activeMenuIdx >= 0) {
        sui_menu_grab_clear_recent(state);

        if (target != SUI_MENU_CLICK_TITLE || titleIdx < 0) {
            SUIMenuGrabStateOnExplicitClose(state);
            return SUI_MENU_GRAB_ACTION_CLOSE;
        }

        if (titleIdx == state->activeMenuIdx && titleIdx != state->hoverScrubbedIdx) {
            /* Normal click on the already-open title toggles the menu closed. */
            SUIMenuGrabStateOnExplicitClose(state);
            return SUI_MENU_GRAB_ACTION_CLOSE;
        }

        /*
         * Click on another menubar title, or click on a title that was just
         * entered via hover-scrub: keep/switch the menu open on a fresh grab ID
         * and bind a single-use suppression slot strictly to the previous grab.
         */
        uint64_t prevGrabId = state->activeGrabId;
        state->activeGrabId = ++state->nextGrabId;
        state->activeMenuIdx = titleIdx;
        state->hoverScrubbedIdx = -1;
        state->pendingOutsideDismissGrabId = prevGrabId;
        state->pendingOutsideDismissDeadlineNs = nowNs + SUI_MENU_GRAB_RACE_WINDOW_NS;
        return SUI_MENU_GRAB_ACTION_KEEP_OPEN_REGRAB;
    }

    /* Case 2: No menu is currently open. */
    if (target != SUI_MENU_CLICK_TITLE || titleIdx < 0) {
        /* Real outside click consumes any Order-B dismissal record immediately. */
        sui_menu_grab_clear_recent(state);
        return SUI_MENU_GRAB_ACTION_NONE;
    }

    bool wasRecent = state->recentDismissValid;
    int prevIdx = state->recentDismissMenuIdx;
    int prevHover = state->recentDismissHoverScrubbedIdx;
    /* Single-use: always consume recentDismiss on the first click after dismiss. */
    sui_menu_grab_clear_recent(state);

    if (wasRecent && titleIdx == prevIdx && titleIdx != prevHover) {
        /*
         * Order B same-title toggle: SkyLight already dismissed the menu for
         * this click before the HID left-down arrived. Keep it closed.
         */
        return SUI_MENU_GRAB_ACTION_NONE;
    }

    /*
     * Normal open from closed, Order B switch to another title, or Order B
     * click on a hover-scrubbed title: open titleIdx with a fresh grab ID.
     */
    state->activeGrabId = ++state->nextGrabId;
    state->activeMenuIdx = titleIdx;
    state->hoverScrubbedIdx = -1;
    sui_menu_grab_clear_pending(state);
    return SUI_MENU_GRAB_ACTION_OPEN_NEW;
}

SUIMenuGrabAction SUIMenuGrabStateOnGrabDismiss(SUIMenuGrabState *state, bool isOutsideClick,
                                                uint64_t nowNs, bool *outReacquireGrab) {
    if (outReacquireGrab) {
        *outReacquireGrab = false;
    }
    if (!state) {
        return SUI_MENU_GRAB_ACTION_NONE;
    }
    sui_menu_grab_expire(state, nowNs);

    if (state->activeGrabId == 0 || state->activeMenuIdx < 0) {
        /* Already closed (e.g. Order A same-title or outside click closed first). */
        return SUI_MENU_GRAB_ACTION_NONE;
    }

    if (isOutsideClick && state->pendingOutsideDismissGrabId != 0 &&
        state->pendingOutsideDismissGrabId < state->activeGrabId &&
        nowNs <= state->pendingOutsideDismissDeadlineNs) {
        /*
         * Stale OUTSIDE_CLICK dismissal for the superseded grab after an
         * Order-A title switch or post-hover click. Consume it once and
         * re-acquire the grab for the active menu.
         */
        sui_menu_grab_clear_pending(state);
        if (outReacquireGrab) {
            *outReacquireGrab = true;
        }
        return SUI_MENU_GRAB_ACTION_NONE;
    }

    /* Real dismissal (Order B outside click, or Esc / Lock / Replaced). */
    uint64_t dismissedGrabId = state->activeGrabId;
    int dismissedMenuIdx = state->activeMenuIdx;
    int dismissedHoverIdx = state->hoverScrubbedIdx;
    SUIMenuGrabStateOnExplicitClose(state);

    if (isOutsideClick) {
        state->recentDismissValid = true;
        state->recentDismissGrabId = dismissedGrabId;
        state->recentDismissMenuIdx = dismissedMenuIdx;
        state->recentDismissHoverScrubbedIdx = dismissedHoverIdx;
        state->recentDismissDeadlineNs = nowNs + SUI_MENU_GRAB_RACE_WINDOW_NS;
    }

    return SUI_MENU_GRAB_ACTION_CLOSE;
}
