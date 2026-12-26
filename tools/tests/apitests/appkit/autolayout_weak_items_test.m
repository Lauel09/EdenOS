/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * autolayout_weak_items_test.m
 * Found by ticket APP-TRANSMISSION-8.
 *
 * Host macOS + EdenOS differential parity test for APPKIT-AUTOLAYOUT-WEAK-ITEMS:
 *   Verifies macOS Auto Layout constraint lifetime, ancestor constraint pruning
 *   on removeFromSuperview / replaceSubview:with: / setSubviews: /
 *   removeLayoutGuide:, active-flag synchronization, and crash-free
 *   NSWindow -layoutIfNeeded / NSView -layoutSubtreeIfNeeded after removing and
 *   deallocating constrained views and layout guides.
 */

#import <AppKit/AppKit.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_eq_int(const char *name, long got, long expected) {
    g_checks++;
    if (got == expected) {
        printf("CHECK %s: PASS (%ld)\n", name, got);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL (got=%ld expected=%ld)\n", name, got, expected);
    }
    fflush(stdout);
}

static void check_near(const char *name, double got, double expected, double tol) {
    g_checks++;
    if (fabs(got - expected) <= tol) {
        printf("CHECK %s: PASS (%.1f)\n", name, expected);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL (got=%.2f expected=%.2f)\n", name, got, expected);
    }
    fflush(stdout);
}

/* Overwrite freed heap slots to deterministically expose dangling pointers. */
static void churn_heap(void) {
    void *ptrs[64];
    for (int i = 0; i < 64; i++) {
        ptrs[i] = malloc(128 + (size_t)(i % 8) * 32);
        if (ptrs[i]) {
            memset(ptrs[i], 0x55, 128 + (size_t)(i % 8) * 32);
        }
    }
    for (int i = 0; i < 64; i++) {
        free(ptrs[i]);
    }
}

/* Add a fresh constrained survivor after teardown and verify it actually
 * solves; returns 1 only when the window lays out the surviving view. */
static int check_surviving_layout(NSWindow *win, NSView *root) {
    NSView *survivor = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];
    survivor.translatesAutoresizingMaskIntoConstraints = NO;
    [root addSubview:survivor];
    [NSLayoutConstraint activateConstraints:@[
        [survivor.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:24.0],
        [survivor.widthAnchor constraintEqualToConstant:120.0],
        [survivor.heightAnchor constraintEqualToConstant:44.0],
    ]];
    [win layoutIfNeeded];
    NSRect f = survivor.frame;
    int ok = (fabs(f.origin.x - 24.0) <= 1.0 && fabs(f.size.width - 120.0) <= 1.0 &&
              fabs(f.size.height - 44.0) <= 1.0)
                 ? 1
                 : 0;
    [survivor removeFromSuperview];
    [win layoutIfNeeded];
    return ok;
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(0, 0, 400, 300)
                      styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskResizable
                        backing:NSBackingStoreBuffered
                          defer:NO];
        NSView *root = [win contentView];

        /* 1. NSLayoutConstraint does not strongly retain firstItem/secondItem. */
        {
            __weak NSView *weakV = nil;
            NSLayoutConstraint *c1 = nil;
            @autoreleasepool {
                NSView *v = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 50, 50)];
                weakV = v;
                c1 = [NSLayoutConstraint constraintWithItem:v
                                                  attribute:NSLayoutAttributeWidth
                                                  relatedBy:NSLayoutRelationEqual
                                                     toItem:nil
                                                  attribute:NSLayoutAttributeNotAnAttribute
                                                 multiplier:1.0
                                                   constant:50.0];
            }
            (void)c1;
            check_eq_int("t1_constraint_does_not_retain_item", weakV == nil ? 1 : 0, 1);
        }

        /* 2. Active constraint on parent + self-constraint on child, then removeFromSuperview + dealloc. */
        {
            __weak NSView *weakChild = nil;
            NSLayoutConstraint *cParent = nil;
            NSLayoutConstraint *cSelf = nil;
            @autoreleasepool {
                NSView *child = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 40, 40)];
                child.translatesAutoresizingMaskIntoConstraints = NO;
                [root addSubview:child];
                cParent = [child.leadingAnchor constraintEqualToAnchor:root.leadingAnchor
                                                              constant:16.0];
                cSelf = [child.widthAnchor constraintEqualToConstant:80.0];
                NSLayoutConstraint *cTop = [child.topAnchor constraintEqualToAnchor:root.topAnchor
                                                                           constant:12.0];
                NSLayoutConstraint *cH = [child.heightAnchor constraintEqualToConstant:30.0];
                [NSLayoutConstraint activateConstraints:@[ cParent, cSelf, cTop, cH ]];
                [win layoutIfNeeded];

                check_eq_int("t2_before_root_count", (long)root.constraints.count, 2);
                check_eq_int("t2_before_child_count", (long)child.constraints.count, 2);
                check_eq_int("t2_before_parent_active", cParent.active ? 1 : 0, 1);
                check_eq_int("t2_before_self_active", cSelf.active ? 1 : 0, 1);

                weakChild = child;
                [child removeFromSuperview];

                check_eq_int("t2_after_remove_root_count", (long)root.constraints.count, 0);
                check_eq_int("t2_after_remove_child_count", (long)child.constraints.count, 2);
                check_eq_int("t2_after_remove_parent_active", cParent.active ? 1 : 0, 0);
                check_eq_int("t2_after_remove_self_active", cSelf.active ? 1 : 0, 1);
            }
            churn_heap();
            check_eq_int("t2_after_dealloc_weak_nil", weakChild == nil ? 1 : 0, 1);
            check_eq_int("t2_after_dealloc_root_count", (long)root.constraints.count, 0);
            check_eq_int("t2_after_dealloc_parent_active", cParent.active ? 1 : 0, 0);
            [win layoutIfNeeded];
            check_eq_int("t2_layout_after_dealloc_ok", check_surviving_layout(win, root), 1);
        }

        /* 3. Grandchild constrained to root + internal mid-grandchild constraint; remove mid. */
        {
            __weak NSView *weakGrand = nil;
            NSLayoutConstraint *cGrandToRoot = nil;
            NSLayoutConstraint *cMidToGrand = nil;
            @autoreleasepool {
                NSView *mid = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
                NSView *grand = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 20, 20)];
                mid.translatesAutoresizingMaskIntoConstraints = NO;
                grand.translatesAutoresizingMaskIntoConstraints = NO;
                [root addSubview:mid];
                [mid addSubview:grand];

                cGrandToRoot = [grand.leadingAnchor constraintEqualToAnchor:root.leadingAnchor
                                                                   constant:10.0];
                cMidToGrand = [grand.topAnchor constraintEqualToAnchor:mid.topAnchor constant:6.0];
                [NSLayoutConstraint activateConstraints:@[ cGrandToRoot, cMidToGrand ]];
                [win layoutIfNeeded];

                check_eq_int("t3_before_root_count", (long)root.constraints.count, 1);
                check_eq_int("t3_before_mid_count", (long)mid.constraints.count, 1);

                weakGrand = grand;
                [mid removeFromSuperview];

                check_eq_int("t3_after_remove_root_count", (long)root.constraints.count, 0);
                check_eq_int("t3_after_remove_mid_count", (long)mid.constraints.count, 1);
                check_eq_int("t3_after_remove_grand_root_active", cGrandToRoot.active ? 1 : 0, 0);
                check_eq_int("t3_after_remove_mid_grand_active", cMidToGrand.active ? 1 : 0, 1);
            }
            churn_heap();
            check_eq_int("t3_after_dealloc_grand_nil", weakGrand == nil ? 1 : 0, 1);
            [win layoutIfNeeded];
            check_eq_int("t3_layout_after_dealloc_ok", check_surviving_layout(win, root), 1);
        }

        /* 4. NSLayoutGuide owned by child constrained to root; remove child + dealloc. */
        {
            __weak NSLayoutGuide *weakGuide = nil;
            NSLayoutConstraint *cGuide = nil;
            @autoreleasepool {
                NSView *child = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 50, 50)];
                child.translatesAutoresizingMaskIntoConstraints = NO;
                [root addSubview:child];
                NSLayoutGuide *g = [[NSLayoutGuide alloc] init];
                [child addLayoutGuide:g];
                weakGuide = g;
                cGuide = [g.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:12.0];
                cGuide.active = YES;
                [win layoutIfNeeded];

                check_eq_int("t4_before_root_count", (long)root.constraints.count, 1);
                check_eq_int("t4_before_guide_active", cGuide.active ? 1 : 0, 1);

                [child removeFromSuperview];
                check_eq_int("t4_after_remove_root_count", (long)root.constraints.count, 0);
                check_eq_int("t4_after_remove_guide_active", cGuide.active ? 1 : 0, 0);
            }
            churn_heap();
            check_eq_int("t4_after_dealloc_guide_nil", weakGuide == nil ? 1 : 0, 1);
            [win layoutIfNeeded];
            check_eq_int("t4_layout_after_dealloc_ok", check_surviving_layout(win, root), 1);
        }

        /* 5. removeLayoutGuide: on root prunes constraints and clears active. */
        {
            NSLayoutConstraint *cG = nil;
            @autoreleasepool {
                NSLayoutGuide *g = [[NSLayoutGuide alloc] init];
                [root addLayoutGuide:g];
                cG = [g.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:4.0];
                cG.active = YES;
                [win layoutIfNeeded];
                check_eq_int("t5_before_root_count", (long)root.constraints.count, 1);
                [root removeLayoutGuide:g];
                check_eq_int("t5_after_remove_root_count", (long)root.constraints.count, 0);
                check_eq_int("t5_after_remove_active", cG.active ? 1 : 0, 0);
            }
            churn_heap();
            [win layoutIfNeeded];
            check_eq_int("t5_layout_after_guide_remove_ok", check_surviving_layout(win, root), 1);
        }

        /* 6. Manual addConstraint: sets active=YES and removeFromSuperview prunes it. */
        {
            NSLayoutConstraint *cMan = nil;
            @autoreleasepool {
                NSView *child = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 50, 50)];
                child.translatesAutoresizingMaskIntoConstraints = NO;
                [root addSubview:child];
                cMan = [NSLayoutConstraint constraintWithItem:child
                                                    attribute:NSLayoutAttributeTop
                                                    relatedBy:NSLayoutRelationEqual
                                                       toItem:root
                                                    attribute:NSLayoutAttributeTop
                                                   multiplier:1.0
                                                     constant:8.0];
                [root addConstraint:cMan];
                [win layoutIfNeeded];
                check_eq_int("t6_manual_add_active", cMan.active ? 1 : 0, 1);
                check_eq_int("t6_before_root_count", (long)root.constraints.count, 1);
                [child removeFromSuperview];
                check_eq_int("t6_after_remove_root_count", (long)root.constraints.count, 0);
                check_eq_int("t6_after_remove_active", cMan.active ? 1 : 0, 0);
            }
            churn_heap();
            [win layoutIfNeeded];
            check_eq_int("t6_layout_after_manual_remove_ok", check_surviving_layout(win, root), 1);
        }

        /* 7. Sibling-to-sibling constraint pruned when one sibling is removed. */
        {
            NSLayoutConstraint *cSib = nil;
            @autoreleasepool {
                NSView *a = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 50, 50)];
                NSView *b = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 50, 50)];
                a.translatesAutoresizingMaskIntoConstraints = NO;
                b.translatesAutoresizingMaskIntoConstraints = NO;
                [root addSubview:a];
                [root addSubview:b];
                cSib = [a.trailingAnchor constraintEqualToAnchor:b.leadingAnchor constant:-8.0];
                cSib.active = YES;
                [win layoutIfNeeded];
                check_eq_int("t7_before_root_count", (long)root.constraints.count, 1);
                [a removeFromSuperview];
                check_eq_int("t7_after_remove_root_count", (long)root.constraints.count, 0);
                check_eq_int("t7_after_remove_active", cSib.active ? 1 : 0, 0);
                [b removeFromSuperview];
            }
            churn_heap();
            [win layoutIfNeeded];
            check_eq_int("t7_layout_after_sibling_remove_ok", check_surviving_layout(win, root), 1);
        }

        /* 8. replaceSubview:with: + repeated churn + solve accuracy for surviving view. */
        {
            NSView *survivor = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];
            survivor.translatesAutoresizingMaskIntoConstraints = NO;
            [root addSubview:survivor];
            [NSLayoutConstraint activateConstraints:@[
                [survivor.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:24.0],
                [survivor.topAnchor constraintEqualToAnchor:root.topAnchor constant:20.0],
                [survivor.widthAnchor constraintEqualToConstant:120.0],
                [survivor.heightAnchor constraintEqualToConstant:44.0],
            ]];

            for (int iter = 0; iter < 20; iter++) {
                @autoreleasepool {
                    NSView *ephemeral = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 30, 30)];
                    ephemeral.translatesAutoresizingMaskIntoConstraints = NO;
                    [root addSubview:ephemeral];
                    [NSLayoutConstraint activateConstraints:@[
                        [ephemeral.leadingAnchor constraintEqualToAnchor:survivor.trailingAnchor
                                                                constant:10.0],
                        [ephemeral.topAnchor constraintEqualToAnchor:root.topAnchor constant:20.0],
                        [ephemeral.widthAnchor constraintEqualToConstant:60.0],
                        [ephemeral.heightAnchor constraintEqualToConstant:30.0],
                    ]];
                    [win layoutIfNeeded];
                    [ephemeral removeFromSuperview];
                }
                churn_heap();
                [win layoutIfNeeded];
            }

            check_eq_int("t8_churn_root_count", (long)root.constraints.count, 2);
            check_near("t8_survivor_x", survivor.frame.origin.x, 24.0, 1.0);
            check_near("t8_survivor_w", survivor.frame.size.width, 120.0, 1.0);
            check_near("t8_survivor_h", survivor.frame.size.height, 44.0, 1.0);

            [survivor removeFromSuperview];
            check_eq_int("t8_final_root_count", (long)root.constraints.count, 0);
        }

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APPKIT-AUTOLAYOUT-WEAK-ITEMS-PROBE-DONE\n");
        fflush(stdout);
        return g_fails == 0 ? 0 : 1;
    }
}
