/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../../../CoreServices/SkyLightServer/CARenderProto.h"
#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"

static int g_fails = 0;

#define EXPECT_EQ(a, b, msg)                                                                       \
    do {                                                                                           \
        if ((a) != (b)) {                                                                          \
            fprintf(stderr, "FAIL: %s (got %llu, expected %llu)\n", (msg),                         \
                    (unsigned long long)(a), (unsigned long long)(b));                             \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

#define EXPECT_STREQ(a, b, msg)                                                                    \
    do {                                                                                           \
        if (strcmp((a), (b)) != 0) {                                                               \
            fprintf(stderr, "FAIL: %s (got \"%s\", expected \"%s\")\n", (msg), (a), (b));          \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

typedef struct fake_notify {
    int next_tok;
    int fail_ensure;
    int fail_set;
    int fail_post;
    int ensure_calls;
    int set_calls;
    int post_calls;
    int cancel_calls;
    int last_cancelled_tok;
    uint64_t published_state;
    int has_published_state;
} fake_notify_t;

static int fake_ensure(const void *ctx, int *tok_io) {
    fake_notify_t *f = (fake_notify_t *)(uintptr_t)ctx;
    f->ensure_calls++;
    if (f->fail_ensure)
        return -1;
    *tok_io = ++f->next_tok;
    return 0;
}

static int fake_set_state(const void *ctx, int tok, uint64_t state) {
    (void)tok;
    fake_notify_t *f = (fake_notify_t *)(uintptr_t)ctx;
    f->set_calls++;
    if (f->fail_set)
        return -1;
    f->published_state = state;
    f->has_published_state = 1;
    return 0;
}

static int fake_post(const void *ctx) {
    fake_notify_t *f = (fake_notify_t *)(uintptr_t)ctx;
    f->post_calls++;
    if (f->fail_post)
        return -1;
    return 0;
}

static void fake_cancel(const void *ctx, int tok) {
    fake_notify_t *f = (fake_notify_t *)(uintptr_t)ctx;
    f->cancel_calls++;
    f->last_cancelled_tok = tok;
}

static const sls_topic_counter_ops_t k_fake_ops = {
    .ensure_token = fake_ensure,
    .set_state = fake_set_state,
    .post = fake_post,
    .cancel_token = fake_cancel,
};

int main(void) {
    /* Verify canonical topic strings defined in CARenderProto.h. */
    EXPECT_STREQ(CA_WINDOW_LIST_NOTIFY_NAME, "org.edenos.skylight.windowListChanged",
                 "windowListChanged topic");
    EXPECT_STREQ(CA_DISPLAY_GEOMETRY_NOTIFY_NAME, "org.edenos.skylight.displayGeometryChanged",
                 "displayGeometryChanged topic");
    EXPECT_STREQ(CA_MENUBAR_STATE_NOTIFY_NAME, "org.edenos.skylight.menuBarStateChanged",
                 "menuBarStateChanged topic");
    EXPECT_STREQ(CA_OVERLAY_OPENED_NOTIFY_NAME, "org.edenos.harmony.overlayOpened",
                 "overlayOpened topic");

    /* Startup seed sets state=0 without posting. */
    fake_notify_t fn;
    memset(&fn, 0, sizeof(fn));
    sls_topic_counter_t tc;
    sls_topic_counter_init(&tc, -1);

    EXPECT_EQ(sls_topic_counter_seed_zero(&tc, -1, &k_fake_ops, &fn), 0, "seed_zero succeeds");
    EXPECT_EQ(fn.ensure_calls, 1, "seed opens token");
    EXPECT_EQ(fn.set_calls, 1, "seed sets state");
    EXPECT_EQ(fn.post_calls, 0, "seed does not post");
    EXPECT_EQ(fn.published_state, 0u, "seed writes generation 0");
    EXPECT_EQ(tc.seq, 0u, "seq stays 0 after seed");

    /* Monotonic bump + publish reuses token and posts on every transition. */
    EXPECT_EQ(sls_topic_counter_bump_and_publish(&tc, -1, &k_fake_ops, &fn), 0, "bump 1 ok");
    EXPECT_EQ(tc.seq, 1u, "seq == 1");
    EXPECT_EQ(fn.published_state, 1u, "published == 1");
    EXPECT_EQ(fn.post_calls, 1, "post_calls == 1");
    EXPECT_EQ(fn.ensure_calls, 1, "reuses cached token");

    EXPECT_EQ(sls_topic_counter_bump_and_publish(&tc, -1, &k_fake_ops, &fn), 0, "bump 2 ok");
    EXPECT_EQ(tc.seq, 2u, "seq == 2");
    EXPECT_EQ(fn.published_state, 2u, "published == 2");
    EXPECT_EQ(fn.post_calls, 2, "post_calls == 2");

    /* Failure on notify_post cancels stale token, still advances seq, and recovers next publish. */
    fn.fail_post = 1;
    EXPECT_EQ(sls_topic_counter_bump_and_publish(&tc, -1, &k_fake_ops, &fn), -1,
              "bump 3 fails on post");
    EXPECT_EQ(tc.seq, 3u, "seq still advances on failure");
    EXPECT_EQ(tc.token, -1, "token invalidated on failure");
    EXPECT_EQ(fn.cancel_calls, 1, "stale token cancelled");
    EXPECT_EQ(fn.last_cancelled_tok, 1, "cancelled token 1");

    fn.fail_post = 0;
    EXPECT_EQ(sls_topic_counter_bump_and_publish(&tc, -1, &k_fake_ops, &fn), 0,
              "bump 4 recovers with fresh token");
    EXPECT_EQ(tc.seq, 4u, "seq == 4");
    EXPECT_EQ(tc.token, 2, "re-opened token 2");
    EXPECT_EQ(fn.published_state, 4u, "published == 4 after recovery");
    EXPECT_EQ(fn.ensure_calls, 2, "ensure called twice");

    /* Failure during seed_zero cancels token cleanly. */
    fake_notify_t fn2;
    memset(&fn2, 0, sizeof(fn2));
    fn2.fail_set = 1;
    sls_topic_counter_t tc2;
    sls_topic_counter_init(&tc2, -1);
    EXPECT_EQ(sls_topic_counter_seed_zero(&tc2, -1, &k_fake_ops, &fn2), -1,
              "seed_zero fails cleanly on set_state error");
    EXPECT_EQ(tc2.token, -1, "token reset on seed failure");
    EXPECT_EQ(fn2.cancel_calls, 1, "token cancelled on seed failure");

    /* Exact windowListChanged snapshot diffing: repeated identical orderFront publishes nothing. */
    sls_winlist_source_t src[3];
    memset(src, 0, sizeof(src));
    src[0].used = 1;
    src[0].wid = 10u;
    src[0].has_surface = 1;
    src[0].onscreen = 1;
    src[0].level = 0;
    src[0].titled = 1;
    src[0].z_order = 1u;
    src[0].title = "Back";

    src[1].used = 1;
    src[1].wid = 20u;
    src[1].has_surface = 1;
    src[1].onscreen = 1;
    src[1].level = 0;
    src[1].titled = 1;
    src[1].z_order = 5u;
    src[1].title = "Front";

    sls_winlist_snapshot_t before, after;
    sls_winlist_snapshot_build(src, 2u, 20u, &before);

    /* Repeated orderFront on already-topmost focused window only bumps z_order (5 -> 6). */
    src[1].z_order = 6u;
    sls_winlist_snapshot_build(src, 2u, 20u, &after);
    fake_notify_t fn3;
    memset(&fn3, 0, sizeof(fn3));
    sls_topic_counter_t tc3;
    sls_topic_counter_init(&tc3, -1);
    if (sls_winlist_snapshot_changed(&before, &after))
        (void)sls_topic_counter_bump_and_publish(&tc3, -1, &k_fake_ops, &fn3);
    EXPECT_EQ(fn3.post_calls, 0, "repeated identical orderFront publishes nothing");

    /* Adding a level >= 20 popup does not change the level < 20 list or focus. */
    src[2].used = 1;
    src[2].wid = 30u;
    src[2].has_surface = 1;
    src[2].onscreen = 1;
    src[2].level = 101;
    src[2].z_order = 7u;
    src[2].title = "Popup";
    sls_winlist_snapshot_build(src, 3u, 20u, &after);
    EXPECT_EQ(sls_winlist_snapshot_changed(&before, &after), 0,
              "high-level popup does not spuriously publish windowListChanged");

    /* Order change (wid 10 raised above wid 20). */
    src[0].z_order = 10u;
    sls_winlist_snapshot_build(src, 2u, 20u, &after);
    EXPECT_EQ(sls_winlist_snapshot_changed(&before, &after), 1, "order change triggers publish");
    src[0].z_order = 1u;

    /* Visibility (onscreen) change. */
    src[0].onscreen = 0;
    sls_winlist_snapshot_build(src, 2u, 20u, &after);
    EXPECT_EQ(sls_winlist_snapshot_changed(&before, &after), 1,
              "visibility change triggers publish");
    src[0].onscreen = 1;

    /* Minimized change. */
    src[0].minimized = 1;
    sls_winlist_snapshot_build(src, 2u, 20u, &after);
    EXPECT_EQ(sls_winlist_snapshot_changed(&before, &after), 1,
              "minimized change triggers publish");
    src[0].minimized = 0;

    /* Level change. */
    src[0].level = 3;
    sls_winlist_snapshot_build(src, 2u, 20u, &after);
    EXPECT_EQ(sls_winlist_snapshot_changed(&before, &after), 1, "level change triggers publish");
    src[0].level = 0;

    /* Title change. */
    src[1].title = "Front (Edited)";
    sls_winlist_snapshot_build(src, 2u, 20u, &after);
    EXPECT_EQ(sls_winlist_snapshot_changed(&before, &after), 1, "title change triggers publish");
    src[1].title = "Front";

    /* Focus change. */
    sls_winlist_snapshot_build(src, 2u, 10u, &after);
    EXPECT_EQ(sls_winlist_snapshot_changed(&before, &after), 1, "focus change triggers publish");

    /* Membership change (remove wid 10). */
    src[0].used = 0;
    sls_winlist_snapshot_build(src, 2u, 20u, &after);
    EXPECT_EQ(sls_winlist_snapshot_changed(&before, &after), 1,
              "membership change triggers publish");

    if (g_fails == 0)
        printf("shell_notify_topics_test: PASS\n");
    return g_fails ? 1 : 0;
}
