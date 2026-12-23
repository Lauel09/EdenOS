/* SPDX-License-Identifier: MPL-2.0
 * tools/tests/unittests/systemuiserver/p2_live29_unlock_strip_test.c
 *
 * Host macOS ASan/UBSan unit test for P2-LIVE-29:
 * Proves the pre-fix SystemUIServer lock/unlock state machine violates the
 * post-unlock bare-clock-flash invariants (orders out g_wid on lock and orders
 * above before rendering on unlock), and proves the post-fix StatusStripLockState.h
 * state machine satisfies all invariants across lock/unlock, input suppression,
 * repeated cycles, and theme-change-while-locked transitions.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../CoreServices/SystemUIServer/StatusStripLockState.h"

typedef struct mock_compositor {
    int seq;
    int locked_at_dismiss;
    int locked_at_materials;
    int locked_at_render;
    int locked_at_write_ready;

    int dismiss_seq;
    int order_out_seq;
    int materials_seq;
    int render_seq;
    int order_above_seq;
    int write_ready_seq;

    int dismiss_calls;
    int order_out_calls;
    int materials_calls;
    int render_calls;
    int order_above_calls;
    int write_ready_calls;

    int strip_ordered_in; /* mirrors SkyLightServer desk->has_status_bar */
    int popover_open;
    int menu_open;
    int hover_active;
    int dark_mode;
    int rendered_dark_mode;
    int rendered_has_all_icons; /* Sound + Wi-Fi + Appearance + Clock */
    sui_lock_state_t *state_ref;
} mock_compositor_t;

static void mock_reset_step_seqs(mock_compositor_t *m) {
    m->dismiss_seq = 0;
    m->order_out_seq = 0;
    m->materials_seq = 0;
    m->render_seq = 0;
    m->order_above_seq = 0;
    m->write_ready_seq = 0;
}

static void mock_init(mock_compositor_t *m, sui_lock_state_t *st) {
    memset(m, 0, sizeof(*m));
    m->strip_ordered_in = 1;
    m->rendered_has_all_icons = 1;
    m->state_ref = st;
}

static void cb_dismiss(void *ctx) {
    mock_compositor_t *m = (mock_compositor_t *)ctx;
    m->dismiss_seq = ++m->seq;
    m->dismiss_calls++;
    m->locked_at_dismiss = m->state_ref ? m->state_ref->locked : -1;
    m->popover_open = 0;
    m->menu_open = 0;
    /* Only clears hover pill on surface if surface is still drawable (unlocked). */
    if (m->locked_at_dismiss == 0)
        m->hover_active = 0;
}

static void cb_materials(void *ctx) {
    mock_compositor_t *m = (mock_compositor_t *)ctx;
    m->materials_seq = ++m->seq;
    m->materials_calls++;
    m->locked_at_materials = m->state_ref ? m->state_ref->locked : -1;
}

static void cb_render(void *ctx) {
    mock_compositor_t *m = (mock_compositor_t *)ctx;
    m->render_seq = ++m->seq;
    m->render_calls++;
    m->locked_at_render = m->state_ref ? m->state_ref->locked : -1;
    if (m->locked_at_render == 0) {
        m->rendered_dark_mode = m->dark_mode;
        m->rendered_has_all_icons = 1;
    }
}

static void cb_order_above(void *ctx) {
    mock_compositor_t *m = (mock_compositor_t *)ctx;
    m->order_above_seq = ++m->seq;
    m->order_above_calls++;
    m->strip_ordered_in = 1;
}

static void cb_order_out(void *ctx) {
    mock_compositor_t *m = (mock_compositor_t *)ctx;
    m->order_out_seq = ++m->seq;
    m->order_out_calls++;
    m->strip_ordered_in = 0;
}

static void cb_write_ready(void *ctx) {
    mock_compositor_t *m = (mock_compositor_t *)ctx;
    m->write_ready_seq = ++m->seq;
    m->write_ready_calls++;
    m->locked_at_write_ready = m->state_ref ? m->state_ref->locked : -1;
}

static const sui_lock_ops_t kMockOps = {
    .dismiss_overlays = cb_dismiss,
    .refresh_materials = cb_materials,
    .render_strip = cb_render,
    .order_strip_above = cb_order_above,
    .order_strip_out = cb_order_out,
    .write_ready = cb_write_ready,
};

/* Exact reproduction of the pre-fix sui_set_locked_locked() behavior in SystemUIServer.m */
static void prefix_buggy_transition(sui_lock_state_t *st, int want_locked,
                                    const sui_lock_ops_t *ops, void *ctx) {
    int want = want_locked ? 1 : 0;
    if (st->locked == want)
        return;
    if (want) {
        st->locked = 1;
        ops->dismiss_overlays(ctx);
        ops->order_strip_out(ctx);
        st->strip_ordered_in = 0;
        ops->write_ready(ctx);
    } else {
        st->locked = 0;
        ops->order_strip_above(ctx);
        st->strip_ordered_in = 1;
        ops->refresh_materials(ctx);
        ops->render_strip(ctx);
    }
}

/* Evaluates the P2-LIVE-29 invariants on a lock/unlock cycle.
 * Returns 0 on pass, non-zero bitmask of violated invariants on failure. */
static int check_cycle_invariants(const mock_compositor_t *after_lock,
                                  const mock_compositor_t *after_unlock) {
    int errs = 0;
    /* Invariant 1: Lock must NOT order out g_wid (prevents bare fallback clock flash). */
    if (after_lock->order_out_calls != 0 || !after_lock->strip_ordered_in)
        errs |= 1;
    /* Invariant 2: Lock must clear hover highlight before locking. */
    if (after_lock->hover_active != 0)
        errs |= 2;
    /* Invariant 3: Unlock must refresh materials and render BEFORE OrderAbove. */
    if (after_unlock->materials_seq <= 0 || after_unlock->render_seq <= 0 ||
        after_unlock->order_above_seq <= 0)
        errs |= 4;
    if (!(after_unlock->materials_seq < after_unlock->render_seq &&
          after_unlock->render_seq < after_unlock->order_above_seq))
        errs |= 8;
    /* Invariant 4: Unlock must render with latest theme and full icon strip. */
    if (after_unlock->rendered_dark_mode != after_unlock->dark_mode ||
        !after_unlock->rendered_has_all_icons)
        errs |= 16;
    return errs;
}

static int g_fails = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL: %s (%s:%d)\n", (msg), __FILE__, __LINE__);                      \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

static void test_prefix_bug_fails_invariants(void) {
    sui_lock_state_t st;
    mock_compositor_t m;
    sui_lock_state_init(&st, 1);
    mock_init(&m, &st);
    m.popover_open = 1;
    m.menu_open = 1;
    m.hover_active = 1;

    prefix_buggy_transition(&st, 1, &kMockOps, &m);
    mock_compositor_t snap_lock = m;
    CHECK(snap_lock.order_out_calls == 1, "pre-fix ordered out g_wid on lock");
    CHECK(snap_lock.strip_ordered_in == 0,
          "pre-fix dropped desk->has_status_bar -> SkyLightServer bare-clock flash");

    mock_reset_step_seqs(&m);
    prefix_buggy_transition(&st, 0, &kMockOps, &m);
    mock_compositor_t snap_unlock = m;
    CHECK(snap_unlock.order_above_seq < snap_unlock.render_seq,
          "pre-fix ordered above before rendering on unlock");

    int errs = check_cycle_invariants(&snap_lock, &snap_unlock);
    CHECK((errs & 1) != 0, "pre-fix must fail invariant 1 (ordered out g_wid)");
    CHECK((errs & 2) != 0, "pre-fix must fail invariant 2 (stale hover under shield)");
    CHECK((errs & 8) != 0, "pre-fix must fail invariant 3 (OrderAbove before render)");
}

static void test_postfix_lock_and_unlock(void) {
    sui_lock_state_t st;
    mock_compositor_t m;
    sui_lock_state_init(&st, 1);
    mock_init(&m, &st);
    m.popover_open = 1;
    m.menu_open = 1;
    m.hover_active = 1;

    int changed = sui_lock_transition(&st, 1, &kMockOps, &m);
    mock_compositor_t snap_lock = m;

    CHECK(changed == 1, "lock transition should report state change");
    CHECK(st.locked == 1, "state should be locked");
    CHECK(st.strip_ordered_in == 1, "state must keep strip ordered-in under shield");
    CHECK(m.strip_ordered_in == 1, "compositor desk->has_status_bar stays 1 while shielded");
    CHECK(m.order_out_calls == 0, "post-fix must never call order_strip_out on lock");
    CHECK(m.popover_open == 0 && m.menu_open == 0, "popovers and menus dismissed on lock");
    CHECK(m.hover_active == 0, "hover pill cleared before locked=1");
    CHECK(m.locked_at_dismiss == 0, "dismiss_overlays ran while drawable");
    CHECK(m.locked_at_write_ready == 1, "write_ready published locked=1");

    /* Simulate SkyLightServer dropping the lock shield BEFORE SystemUIServer wakes up:
     * because strip_ordered_in remained 1, SkyLightServer composites the live strip
     * instead of its bare fallback HH:MM clock. */
    CHECK(m.strip_ordered_in == 1, "first post-unlock frame keeps full status strip");

    mock_reset_step_seqs(&m);
    changed = sui_lock_transition(&st, 0, &kMockOps, &m);
    mock_compositor_t snap_unlock = m;

    CHECK(changed == 1, "unlock transition should report state change");
    CHECK(st.locked == 0, "state should be unlocked");
    CHECK(m.locked_at_materials == 0, "refresh_materials ran unlocked");
    CHECK(m.locked_at_render == 0, "render_strip ran unlocked");
    CHECK(m.materials_seq < m.render_seq, "refresh_materials precedes render_strip");
    CHECK(m.render_seq < m.order_above_seq, "render_strip precedes order_strip_above");
    CHECK(check_cycle_invariants(&snap_lock, &snap_unlock) == 0,
          "post-fix lock/unlock cycle must satisfy all P2-LIVE-29 invariants");
}

static void test_input_suppression_while_locked(void) {
    sui_lock_state_t st;
    sui_lock_state_init(&st, 1);

    CHECK(sui_lock_input_allowed(NULL) == 0, "NULL state must block input");
    CHECK(sui_lock_input_allowed(&st) == 1, "unlocked state allows input");

    mock_compositor_t m;
    mock_init(&m, &st);
    (void)sui_lock_transition(&st, 1, &kMockOps, &m);
    CHECK(sui_lock_input_allowed(&st) == 0, "locked state must block pointer/click/menu/IPC input");

    /* Simulate guarded click/menu/popover/IPC handlers while locked */
    int leaked_actions = 0;
    for (int i = 0; i < 4; i++) {
        if (sui_lock_input_allowed(&st))
            leaked_actions++;
    }
    CHECK(leaked_actions == 0, "zero input actions leak while locked");

    (void)sui_lock_transition(&st, 0, &kMockOps, &m);
    CHECK(sui_lock_input_allowed(&st) == 1, "unlocked state restores input handling");
}

static void test_repeated_cycles_and_theme_change_while_locked(void) {
    sui_lock_state_t st;
    mock_compositor_t m;
    sui_lock_state_init(&st, 1);
    mock_init(&m, &st);

    /* Redundant no-op unlock while already unlocked */
    CHECK(sui_lock_transition(&st, 0, &kMockOps, &m) == 0, "redundant unlock is a no-op");
    CHECK(m.render_calls == 0 && m.order_above_calls == 0, "no-op unlock invokes no callbacks");

    for (uint32_t cycle = 1; cycle <= 5; cycle++) {
        mock_reset_step_seqs(&m);
        m.popover_open = 1;
        m.hover_active = 1;

        CHECK(sui_lock_transition(&st, 1, &kMockOps, &m) == 1, "cycle lock transitions");
        CHECK(sui_lock_transition(&st, 1, &kMockOps, &m) == 0, "redundant lock is a no-op");
        mock_compositor_t snap_lock = m;

        /* Flip Light <-> Dark appearance while shielded */
        m.dark_mode = !m.dark_mode;
        sui_lock_note_theme_change(&st);
        CHECK(st.theme_dirty_while_locked == 1, "theme dirty flag set while locked");
        CHECK(m.rendered_dark_mode != m.dark_mode, "surface not flushed while shielded");

        mock_reset_step_seqs(&m);
        CHECK(sui_lock_transition(&st, 0, &kMockOps, &m) == 1, "cycle unlock transitions");
        mock_compositor_t snap_unlock = m;

        CHECK(st.theme_dirty_while_locked == 0, "theme dirty flag cleared on unlock");
        CHECK(m.rendered_dark_mode == m.dark_mode,
              "unlock renders updated theme before OrderAbove");
        CHECK(check_cycle_invariants(&snap_lock, &snap_unlock) == 0,
              "every repeated cycle with theme change satisfies all invariants");
        CHECK(st.lock_count == cycle && st.unlock_count == cycle, "cycle counters match");
    }

    CHECK(m.order_out_calls == 0, "zero order_strip_out calls across all 5 cycles");
}

int main(void) {
    test_prefix_bug_fails_invariants();
    test_postfix_lock_and_unlock();
    test_input_suppression_while_locked();
    test_repeated_cycles_and_theme_change_while_locked();

    if (g_fails == 0) {
        printf("PASS: p2_live29_unlock_strip_test (FAILS=0)\n");
        return 0;
    }
    fprintf(stderr, "FAIL: p2_live29_unlock_strip_test (FAILS=%d)\n", g_fails);
    return 1;
}
