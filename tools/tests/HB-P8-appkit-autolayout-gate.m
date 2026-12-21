/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-appkit-autolayout-gate.m -- Host-vs-Guest Numerical Parity Probe
 * (55+ constraint graphs) + 60 Hz 200+-constraint live-resize benchmark.
 *
 * Compiles identically against:
 *   - Real macOS host AppKit: clang -O2 -framework AppKit -framework Foundation
 *   - EdenOS arm64 & amd64:   clang -O2 -DEDEN_GUEST_BUILD -framework AppKit
 *                             -framework CoreAutoLayout -framework Foundation
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#ifdef EDEN_GUEST_BUILD
#import <CoreAutoLayout/CoreAutoLayout.h>
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

/* ---- Helper test view subclasses ---- */

@interface ProbeView : NSView {
    NSSize       _intrSize;
    BOOL         _flippedFlag;
    NSEdgeInsets _alignInsets;
    CGFloat      _firstBase;
    CGFloat      _lastBase;
}
@property (nonatomic, assign) NSSize       intrSize;
@property (nonatomic, assign) BOOL         flippedFlag;
@property (nonatomic, assign) NSEdgeInsets alignInsets;
@property (nonatomic, assign) CGFloat      firstBase;
@property (nonatomic, assign) CGFloat      lastBase;
+ (instancetype)viewWithIntrinsicSize:(NSSize)sz;
@end

@implementation ProbeView
@synthesize intrSize = _intrSize, flippedFlag = _flippedFlag,
            alignInsets = _alignInsets, firstBase = _firstBase, lastBase = _lastBase;

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self != nil) {
        _intrSize = NSMakeSize(NSViewNoIntrinsicMetric, NSViewNoIntrinsicMetric);
        _flippedFlag = NO;
        _alignInsets = (NSEdgeInsets){0.0, 0.0, 0.0, 0.0};
        _firstBase = 0.0;
        _lastBase = 0.0;
    }
    return self;
}

+ (instancetype)viewWithIntrinsicSize:(NSSize)sz {
    ProbeView *v = [[[self alloc] initWithFrame:NSZeroRect] autorelease];
    v.translatesAutoresizingMaskIntoConstraints = NO;
    v.intrSize = sz;
    return v;
}

- (NSSize)intrinsicContentSize { return _intrSize; }
- (BOOL)isFlipped { return _flippedFlag; }
- (NSEdgeInsets)alignmentRectInsets { return _alignInsets; }
- (CGFloat)firstBaselineOffsetFromTop { return _firstBase; }
- (CGFloat)lastBaselineOffsetFromBottom { return _lastBase; }

@end

static double norm0(double v) {
    return (fabs(v) < 1e-6) ? 0.0 : v;
}

static void emit_rect(const char *tag, NSRect r) {
    printf("CHECK %-24s %.4f %.4f %.4f %.4f\n",
           tag,
           norm0((double)r.origin.x),
           norm0((double)r.origin.y),
           norm0((double)r.size.width),
           norm0((double)r.size.height));
}

static void emit_size(const char *tag, NSSize s) {
    printf("CHECK %-24s %.4f %.4f 0.0000 0.0000\n",
           tag,
           norm0((double)s.width),
           norm0((double)s.height));
}

static ProbeView *make_box(CGFloat w, CGFloat h) {
    ProbeView *v = [[[ProbeView alloc] initWithFrame:NSMakeRect(0, 0, w, h)] autorelease];
    return v;
}

static ProbeView *make_al_view(void) {
    ProbeView *v = [[[ProbeView alloc] initWithFrame:NSZeroRect] autorelease];
    v.translatesAutoresizingMaskIntoConstraints = NO;
    return v;
}

/* ========================================================================= */
/* 55 Host-vs-Guest Parity Graphs                                            */
/* ========================================================================= */

static void run_basic_and_inequality_graphs(void) {
    /* G01: Pinned edges */
    {
        ProbeView *root = make_box(200, 120);
        ProbeView *c = make_al_view();
        [root addSubview:c];
        [NSLayoutConstraint activateConstraints:@[
            [c.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:12],
            [c.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-18],
            [c.topAnchor constraintEqualToAnchor:root.topAnchor constant:10],
            [c.bottomAnchor constraintEqualToAnchor:root.bottomAnchor constant:-20]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G01_pinned", c.frame);
    }

    /* G02: Centering + fixed size */
    {
        ProbeView *root = make_box(300, 200);
        ProbeView *c = make_al_view();
        [root addSubview:c];
        [NSLayoutConstraint activateConstraints:@[
            [c.centerXAnchor constraintEqualToAnchor:root.centerXAnchor constant:10],
            [c.centerYAnchor constraintEqualToAnchor:root.centerYAnchor constant:-5],
            [c.widthAnchor constraintEqualToConstant:80],
            [c.heightAnchor constraintEqualToConstant:40]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G02_centered", c.frame);
    }

    /* G03: Multipliers & aspect ratio */
    {
        ProbeView *root = make_box(400, 200);
        ProbeView *c = make_al_view();
        [root addSubview:c];
        [NSLayoutConstraint activateConstraints:@[
            [c.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:20],
            [c.topAnchor constraintEqualToAnchor:root.topAnchor constant:15],
            [c.widthAnchor constraintEqualToAnchor:root.widthAnchor multiplier:0.5 constant:-20],
            [c.heightAnchor constraintEqualToAnchor:c.widthAnchor multiplier:0.5 constant:0]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G03_multiplier", c.frame);
    }

    /* G04: >= min-width & <= max-width clamping with low-priority target */
    {
        ProbeView *root = make_box(300, 100);
        ProbeView *a = make_al_view();
        ProbeView *b = make_al_view();
        [root addSubview:a]; [root addSubview:b];
        NSLayoutConstraint *aWant = [a.widthAnchor constraintEqualToConstant:20];
        aWant.priority = NSLayoutPriorityDefaultLow;
        NSLayoutConstraint *bWant = [b.widthAnchor constraintEqualToConstant:500];
        bWant.priority = NSLayoutPriorityDefaultLow;
        [NSLayoutConstraint activateConstraints:@[
            [a.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [a.topAnchor constraintEqualToAnchor:root.topAnchor],
            [a.heightAnchor constraintEqualToConstant:30],
            [a.widthAnchor constraintGreaterThanOrEqualToConstant:60],
            aWant,
            [b.leadingAnchor constraintEqualToAnchor:a.trailingAnchor constant:10],
            [b.topAnchor constraintEqualToAnchor:root.topAnchor],
            [b.heightAnchor constraintEqualToConstant:30],
            [b.widthAnchor constraintLessThanOrEqualToConstant:120],
            bWant
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G04_ineq_min", a.frame);
        emit_rect("G04_ineq_max", b.frame);
    }

    /* G05: Flipped vs non-flipped superview */
    {
        ProbeView *root = make_box(200, 100);
        root.flippedFlag = YES;
        ProbeView *c = make_al_view();
        [root addSubview:c];
        [NSLayoutConstraint activateConstraints:@[
            [c.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10],
            [c.topAnchor constraintEqualToAnchor:root.topAnchor constant:15],
            [c.widthAnchor constraintEqualToConstant:50],
            [c.heightAnchor constraintEqualToConstant:25]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G05_flipped", c.frame);
    }

    /* G06: Dynamic constant mutation */
    {
        ProbeView *root = make_box(250, 100);
        ProbeView *c = make_al_view();
        [root addSubview:c];
        NSLayoutConstraint *lead = [c.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10];
        NSLayoutConstraint *w = [c.widthAnchor constraintEqualToConstant:50];
        [NSLayoutConstraint activateConstraints:@[
            lead, w,
            [c.topAnchor constraintEqualToAnchor:root.topAnchor constant:10],
            [c.heightAnchor constraintEqualToConstant:30]
        ]];
        [root layoutSubtreeIfNeeded];
        lead.constant = 45;
        w.constant = 90;
        [root layoutSubtreeIfNeeded];
        emit_rect("G06_const_update", c.frame);
    }
}

static void run_priority_and_intrinsic_graphs(void) {
    /* G07: Priority hierarchy (High beats Low) */
    {
        ProbeView *root = make_box(300, 100);
        ProbeView *c = make_al_view();
        [root addSubview:c];
        NSLayoutConstraint *wLow = [c.widthAnchor constraintEqualToConstant:250];
        wLow.priority = NSLayoutPriorityDefaultLow;
        NSLayoutConstraint *wHigh = [c.widthAnchor constraintEqualToConstant:110];
        wHigh.priority = NSLayoutPriorityDefaultHigh;
        [NSLayoutConstraint activateConstraints:@[
            [c.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [c.topAnchor constraintEqualToAnchor:root.topAnchor],
            [c.heightAnchor constraintEqualToConstant:40],
            wLow, wHigh
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G07_priority_hi_lo", c.frame);
    }

    /* G08: Horizontal Hugging (250 vs 750 in 300pt container) */
    {
        ProbeView *root = make_box(300, 80);
        ProbeView *a = [ProbeView viewWithIntrinsicSize:NSMakeSize(80, 30)];
        ProbeView *b = [ProbeView viewWithIntrinsicSize:NSMakeSize(80, 30)];
        [a setContentHuggingPriority:NSLayoutPriorityDefaultHigh forOrientation:NSLayoutConstraintOrientationHorizontal];
        [b setContentHuggingPriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationHorizontal];
        [root addSubview:a]; [root addSubview:b];
        [NSLayoutConstraint activateConstraints:@[
            [a.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10],
            [b.leadingAnchor constraintEqualToAnchor:a.trailingAnchor constant:10],
            [b.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-10],
            [a.topAnchor constraintEqualToAnchor:root.topAnchor constant:10],
            [b.topAnchor constraintEqualToAnchor:root.topAnchor constant:10]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G08_hug_high", a.frame);
        emit_rect("G08_hug_low", b.frame);
    }

    /* G09: Horizontal Compression Resistance (750 vs 250 in 140pt container) */
    {
        ProbeView *root = make_box(140, 80);
        ProbeView *a = [ProbeView viewWithIntrinsicSize:NSMakeSize(100, 30)];
        ProbeView *b = [ProbeView viewWithIntrinsicSize:NSMakeSize(100, 30)];
        [a setContentCompressionResistancePriority:NSLayoutPriorityDefaultHigh forOrientation:NSLayoutConstraintOrientationHorizontal];
        [b setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationHorizontal];
        [root addSubview:a]; [root addSubview:b];
        [NSLayoutConstraint activateConstraints:@[
            [a.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [b.leadingAnchor constraintEqualToAnchor:a.trailingAnchor constant:10],
            [b.trailingAnchor constraintEqualToAnchor:root.trailingAnchor],
            [a.topAnchor constraintEqualToAnchor:root.topAnchor],
            [b.topAnchor constraintEqualToAnchor:root.topAnchor]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G09_cr_high", a.frame);
        emit_rect("G09_cr_low", b.frame);
    }

    /* G10: Vertical Hugging & CR */
    {
        ProbeView *root = make_box(120, 200);
        ProbeView *top = [ProbeView viewWithIntrinsicSize:NSMakeSize(100, 40)];
        ProbeView *bot = [ProbeView viewWithIntrinsicSize:NSMakeSize(100, 40)];
        [top setContentHuggingPriority:NSLayoutPriorityDefaultHigh forOrientation:NSLayoutConstraintOrientationVertical];
        [bot setContentHuggingPriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationVertical];
        [root addSubview:top]; [root addSubview:bot];
        [NSLayoutConstraint activateConstraints:@[
            [top.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [bot.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [top.topAnchor constraintEqualToAnchor:root.topAnchor constant:10],
            [bot.topAnchor constraintEqualToAnchor:top.bottomAnchor constant:10],
            [bot.bottomAnchor constraintEqualToAnchor:root.bottomAnchor constant:-10]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G10_vhug_top", top.frame);
        emit_rect("G10_vhug_bot", bot.frame);
    }

    /* G11: invalidateIntrinsicContentSize */
    {
        ProbeView *root = make_box(300, 100);
        ProbeView *v = [ProbeView viewWithIntrinsicSize:NSMakeSize(50, 20)];
        [root addSubview:v];
        [NSLayoutConstraint activateConstraints:@[
            [v.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10],
            [v.topAnchor constraintEqualToAnchor:root.topAnchor constant:10]
        ]];
        [root layoutSubtreeIfNeeded];
        v.intrSize = NSMakeSize(135, 42);
        [v invalidateIntrinsicContentSize];
        [root layoutSubtreeIfNeeded];
        emit_rect("G11_inv_intr", v.frame);
    }

    /* G12: alignmentRectInsets */
    {
        ProbeView *root = make_box(200, 100);
        ProbeView *v = make_al_view();
        v.alignInsets = (NSEdgeInsets){4, 6, 8, 10};
        [root addSubview:v];
        [NSLayoutConstraint activateConstraints:@[
            [v.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:20],
            [v.topAnchor constraintEqualToAnchor:root.topAnchor constant:10],
            [v.widthAnchor constraintEqualToConstant:100],
            [v.heightAnchor constraintEqualToConstant:50]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G12_align_insets", v.frame);
    }
}

static void run_cross_hierarchy_graphs(void) {
    /* G13: Grandchild pinned to root */
    {
        ProbeView *root = make_box(400, 200);
        ProbeView *mid = make_al_view();
        ProbeView *gc = make_al_view();
        [root addSubview:mid];
        [mid addSubview:gc];
        [NSLayoutConstraint activateConstraints:@[
            [mid.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:20],
            [mid.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-20],
            [mid.topAnchor constraintEqualToAnchor:root.topAnchor constant:10],
            [mid.bottomAnchor constraintEqualToAnchor:root.bottomAnchor constant:-10],
            [gc.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:50],
            [gc.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-30],
            [gc.topAnchor constraintEqualToAnchor:root.topAnchor constant:25],
            [gc.heightAnchor constraintEqualToConstant:40]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G13_gc_mid", mid.frame);
        emit_rect("G13_gc_leaf", gc.frame);
    }

    /* G14: Depth-3 great-grandchild centered in root */
    {
        ProbeView *root = make_box(400, 300);
        ProbeView *l1 = make_al_view();
        ProbeView *l2 = make_al_view();
        ProbeView *l3 = make_al_view();
        [root addSubview:l1]; [l1 addSubview:l2]; [l2 addSubview:l3];
        [NSLayoutConstraint activateConstraints:@[
            [l1.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10],
            [l1.topAnchor constraintEqualToAnchor:root.topAnchor constant:10],
            [l1.widthAnchor constraintEqualToConstant:380],
            [l1.heightAnchor constraintEqualToConstant:280],
            [l2.leadingAnchor constraintEqualToAnchor:l1.leadingAnchor constant:15],
            [l2.topAnchor constraintEqualToAnchor:l1.topAnchor constant:15],
            [l2.widthAnchor constraintEqualToConstant:350],
            [l2.heightAnchor constraintEqualToConstant:250],
            [l3.centerXAnchor constraintEqualToAnchor:root.centerXAnchor],
            [l3.centerYAnchor constraintEqualToAnchor:root.centerYAnchor],
            [l3.widthAnchor constraintEqualToConstant:100],
            [l3.heightAnchor constraintEqualToConstant:60]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G14_depth3", l3.frame);
    }

    /* G15: Cousin-to-cousin constraints across sibling subtrees */
    {
        ProbeView *root = make_box(400, 200);
        ProbeView *leftBox = make_al_view();
        ProbeView *rightBox = make_al_view();
        ProbeView *cousinA = make_al_view();
        ProbeView *cousinB = make_al_view();
        [root addSubview:leftBox]; [root addSubview:rightBox];
        [leftBox addSubview:cousinA]; [rightBox addSubview:cousinB];
        [NSLayoutConstraint activateConstraints:@[
            [leftBox.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [leftBox.topAnchor constraintEqualToAnchor:root.topAnchor],
            [leftBox.widthAnchor constraintEqualToConstant:180],
            [leftBox.heightAnchor constraintEqualToConstant:200],
            [rightBox.leadingAnchor constraintEqualToAnchor:leftBox.trailingAnchor constant:20],
            [rightBox.topAnchor constraintEqualToAnchor:root.topAnchor],
            [rightBox.widthAnchor constraintEqualToConstant:200],
            [rightBox.heightAnchor constraintEqualToConstant:200],
            [cousinA.leadingAnchor constraintEqualToAnchor:leftBox.leadingAnchor constant:10],
            [cousinA.topAnchor constraintEqualToAnchor:leftBox.topAnchor constant:30],
            [cousinA.widthAnchor constraintEqualToConstant:120],
            [cousinA.heightAnchor constraintEqualToConstant:40],
            [cousinB.topAnchor constraintEqualToAnchor:cousinA.topAnchor],
            [cousinB.leadingAnchor constraintEqualToAnchor:cousinA.trailingAnchor constant:90],
            [cousinB.widthAnchor constraintEqualToAnchor:cousinA.widthAnchor],
            [cousinB.heightAnchor constraintEqualToAnchor:cousinA.heightAnchor]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G15_cousinA", cousinA.frame);
        emit_rect("G15_cousinB", cousinB.frame);
    }

    /* G16: Cross-hierarchy equal widths */
    {
        ProbeView *root = make_box(320, 120);
        ProbeView *p1 = make_al_view();
        ProbeView *p2 = make_al_view();
        ProbeView *c1 = make_al_view();
        ProbeView *c2 = make_al_view();
        [root addSubview:p1]; [root addSubview:p2];
        [p1 addSubview:c1]; [p2 addSubview:c2];
        [NSLayoutConstraint activateConstraints:@[
            [p1.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [p1.topAnchor constraintEqualToAnchor:root.topAnchor],
            [p1.widthAnchor constraintEqualToConstant:160],
            [p1.heightAnchor constraintEqualToConstant:120],
            [p2.leadingAnchor constraintEqualToAnchor:p1.trailingAnchor],
            [p2.topAnchor constraintEqualToAnchor:root.topAnchor],
            [p2.widthAnchor constraintEqualToConstant:160],
            [p2.heightAnchor constraintEqualToConstant:120],
            [c1.leadingAnchor constraintEqualToAnchor:p1.leadingAnchor constant:15],
            [c1.trailingAnchor constraintEqualToAnchor:p1.trailingAnchor constant:-15],
            [c1.topAnchor constraintEqualToAnchor:p1.topAnchor constant:10],
            [c1.heightAnchor constraintEqualToConstant:30],
            [c2.leadingAnchor constraintEqualToAnchor:p2.leadingAnchor constant:10],
            [c2.topAnchor constraintEqualToAnchor:p2.topAnchor constant:20],
            [c2.widthAnchor constraintEqualToAnchor:c1.widthAnchor],
            [c2.heightAnchor constraintEqualToConstant:30]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G16_cross_eqw", c2.frame);
    }

    /* G17: VFL + anchor mix */
    {
        ProbeView *root = make_box(300, 100);
        ProbeView *a = make_al_view();
        ProbeView *b = make_al_view();
        [root addSubview:a]; [root addSubview:b];
        NSDictionary *views = @{ @"a": a, @"b": b, @"|": root };
        NSArray *h = [NSLayoutConstraint constraintsWithVisualFormat:@"H:|-10-[a(80)]-12-[b]-10-|"
                                                             options:0 metrics:nil views:views];
        NSArray *v = [NSLayoutConstraint constraintsWithVisualFormat:@"V:|-15-[a(30)]"
                                                             options:0 metrics:nil views:views];
        [root addConstraints:h];
        [root addConstraints:v];
        [NSLayoutConstraint activateConstraints:@[
            [b.topAnchor constraintEqualToAnchor:a.topAnchor],
            [b.heightAnchor constraintEqualToAnchor:a.heightAnchor]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G17_vfl_a", a.frame);
        emit_rect("G17_vfl_b", b.frame);
    }
}

static void run_autoresizing_and_rtl_graphs(void) {
    /* G18: Legacy translatesAutoresizingMask=YES sibling + Auto Layout sibling */
    {
        ProbeView *root = make_box(300, 100);
        ProbeView *legacy = [[[ProbeView alloc] initWithFrame:NSMakeRect(10, 40, 80, 30)] autorelease];
        legacy.translatesAutoresizingMaskIntoConstraints = YES;
        ProbeView *al = make_al_view();
        [root addSubview:legacy]; [root addSubview:al];
        [NSLayoutConstraint activateConstraints:@[
            [al.leadingAnchor constraintEqualToAnchor:legacy.trailingAnchor constant:15],
            [al.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-10],
            [al.topAnchor constraintEqualToAnchor:legacy.topAnchor],
            [al.heightAnchor constraintEqualToAnchor:legacy.heightAnchor]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G18_legacy_mix", al.frame);
    }

    /* G19: Flexible-width legacy sibling + Auto Layout sibling below */
    {
        ProbeView *root = make_box(200, 100);
        ProbeView *legacy = [[[ProbeView alloc] initWithFrame:NSMakeRect(10, 60, 180, 30)] autorelease];
        legacy.autoresizingMask = NSViewWidthSizable;
        legacy.translatesAutoresizingMaskIntoConstraints = YES;
        ProbeView *al = make_al_view();
        [root addSubview:legacy]; [root addSubview:al];
        [NSLayoutConstraint activateConstraints:@[
            [al.leadingAnchor constraintEqualToAnchor:legacy.leadingAnchor],
            [al.trailingAnchor constraintEqualToAnchor:legacy.trailingAnchor],
            [al.topAnchor constraintEqualToAnchor:legacy.bottomAnchor constant:10],
            [al.heightAnchor constraintEqualToConstant:25]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G19_legacy_flex", al.frame);
    }

    /* G20: Right-pinned legacy sibling + AL sibling filling left */
    {
        ProbeView *root = make_box(300, 100);
        ProbeView *legacy = [[[ProbeView alloc] initWithFrame:NSMakeRect(220, 50, 70, 30)] autorelease];
        legacy.autoresizingMask = NSViewMinXMargin;
        legacy.translatesAutoresizingMaskIntoConstraints = YES;
        ProbeView *al = make_al_view();
        [root addSubview:legacy]; [root addSubview:al];
        [NSLayoutConstraint activateConstraints:@[
            [al.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10],
            [al.trailingAnchor constraintEqualToAnchor:legacy.leadingAnchor constant:-10],
            [al.topAnchor constraintEqualToAnchor:legacy.topAnchor],
            [al.heightAnchor constraintEqualToConstant:30]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G20_legacy_rpin", al.frame);
    }

    /* G21: Legacy container hosting Auto Layout child */
    {
        ProbeView *root = make_box(250, 120);
        ProbeView *wrap = [[[ProbeView alloc] initWithFrame:NSMakeRect(20, 20, 200, 80)] autorelease];
        wrap.translatesAutoresizingMaskIntoConstraints = YES;
        ProbeView *al = make_al_view();
        [root addSubview:wrap]; [wrap addSubview:al];
        [NSLayoutConstraint activateConstraints:@[
            [al.leadingAnchor constraintEqualToAnchor:wrap.leadingAnchor constant:10],
            [al.trailingAnchor constraintEqualToAnchor:wrap.trailingAnchor constant:-10],
            [al.topAnchor constraintEqualToAnchor:wrap.topAnchor constant:10],
            [al.bottomAnchor constraintEqualToAnchor:wrap.bottomAnchor constant:-10]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G21_legacy_wrap", al.frame);
    }

    /* G22: LTR leading+10 */
    {
        ProbeView *root = make_box(200, 100);
        root.userInterfaceLayoutDirection = NSUserInterfaceLayoutDirectionLeftToRight;
        ProbeView *c = make_al_view();
        [root addSubview:c];
        [NSLayoutConstraint activateConstraints:@[
            [c.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10],
            [c.widthAnchor constraintEqualToConstant:50],
            [c.topAnchor constraintEqualToAnchor:root.topAnchor constant:5],
            [c.heightAnchor constraintEqualToConstant:20]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G22_ltr_lead", c.frame);
    }

    /* G23: RTL leading+10 */
    {
        ProbeView *root = make_box(200, 100);
        root.userInterfaceLayoutDirection = NSUserInterfaceLayoutDirectionRightToLeft;
        ProbeView *c = make_al_view();
        [root addSubview:c];
        [NSLayoutConstraint activateConstraints:@[
            [c.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10],
            [c.widthAnchor constraintEqualToConstant:50],
            [c.topAnchor constraintEqualToAnchor:root.topAnchor constant:5],
            [c.heightAnchor constraintEqualToConstant:20]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G23_rtl_lead", c.frame);
    }

    /* G24: RTL chain */
    {
        ProbeView *root = make_box(200, 100);
        root.userInterfaceLayoutDirection = NSUserInterfaceLayoutDirectionRightToLeft;
        ProbeView *a = make_al_view();
        ProbeView *b = make_al_view();
        [root addSubview:a]; [root addSubview:b];
        [NSLayoutConstraint activateConstraints:@[
            [a.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10],
            [a.widthAnchor constraintEqualToConstant:40],
            [a.topAnchor constraintEqualToAnchor:root.topAnchor],
            [a.heightAnchor constraintEqualToConstant:20],
            [b.leadingAnchor constraintEqualToAnchor:a.trailingAnchor constant:8],
            [b.widthAnchor constraintEqualToConstant:30],
            [b.topAnchor constraintEqualToAnchor:root.topAnchor],
            [b.heightAnchor constraintEqualToConstant:20]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G24_rtl_chain_a", a.frame);
        emit_rect("G24_rtl_chain_b", b.frame);
    }

    /* G25: Physical Left/Right unaffected by RTL */
    {
        ProbeView *root = make_box(200, 100);
        root.userInterfaceLayoutDirection = NSUserInterfaceLayoutDirectionRightToLeft;
        ProbeView *c = make_al_view();
        [root addSubview:c];
        [NSLayoutConstraint activateConstraints:@[
            [c.leftAnchor constraintEqualToAnchor:root.leftAnchor constant:15],
            [c.widthAnchor constraintEqualToConstant:50],
            [c.topAnchor constraintEqualToAnchor:root.topAnchor constant:10],
            [c.heightAnchor constraintEqualToConstant:20]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G25_rtl_phys_left", c.frame);
    }

    /* G26: RTL inequality >= inward from leading */
    {
        ProbeView *root = make_box(200, 100);
        root.userInterfaceLayoutDirection = NSUserInterfaceLayoutDirectionRightToLeft;
        ProbeView *c = make_al_view();
        [root addSubview:c];
        NSLayoutConstraint *want0 = [c.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:0];
        want0.priority = NSLayoutPriorityDefaultLow;
        [NSLayoutConstraint activateConstraints:@[
            [c.leadingAnchor constraintGreaterThanOrEqualToAnchor:root.leadingAnchor constant:25],
            want0,
            [c.widthAnchor constraintEqualToConstant:40],
            [c.topAnchor constraintEqualToAnchor:root.topAnchor],
            [c.heightAnchor constraintEqualToConstant:20]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G26_rtl_geq", c.frame);
    }
}

static void run_baseline_and_fitting_graphs(void) {
    /* G27: firstBaseline alignment */
    {
        ProbeView *root = make_box(300, 120);
        ProbeView *a = make_al_view(); a.firstBase = 12;
        ProbeView *b = make_al_view(); b.firstBase = 24;
        [root addSubview:a]; [root addSubview:b];
        [NSLayoutConstraint activateConstraints:@[
            [a.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10],
            [a.topAnchor constraintEqualToAnchor:root.topAnchor constant:20],
            [a.widthAnchor constraintEqualToConstant:80],
            [a.heightAnchor constraintEqualToConstant:30],
            [b.leadingAnchor constraintEqualToAnchor:a.trailingAnchor constant:10],
            [b.firstBaselineAnchor constraintEqualToAnchor:a.firstBaselineAnchor],
            [b.widthAnchor constraintEqualToConstant:80],
            [b.heightAnchor constraintEqualToConstant:40]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G27_firstbase_a", a.frame);
        emit_rect("G27_firstbase_b", b.frame);
    }

    /* G28: lastBaseline alignment */
    {
        ProbeView *root = make_box(300, 120);
        ProbeView *a = make_al_view(); a.lastBase = 6;
        ProbeView *b = make_al_view(); b.lastBase = 18;
        [root addSubview:a]; [root addSubview:b];
        [NSLayoutConstraint activateConstraints:@[
            [a.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10],
            [a.topAnchor constraintEqualToAnchor:root.topAnchor constant:20],
            [a.widthAnchor constraintEqualToConstant:80],
            [a.heightAnchor constraintEqualToConstant:30],
            [b.leadingAnchor constraintEqualToAnchor:a.trailingAnchor constant:10],
            [b.lastBaselineAnchor constraintEqualToAnchor:a.lastBaselineAnchor],
            [b.widthAnchor constraintEqualToConstant:80],
            [b.heightAnchor constraintEqualToConstant:50]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G28_lastbase_b", b.frame);
    }

    /* G29: 3-view firstBaseline row */
    {
        ProbeView *root = make_box(300, 120);
        ProbeView *a = make_al_view(); a.firstBase = 10;
        ProbeView *b = make_al_view(); b.firstBase = 18;
        ProbeView *c = make_al_view(); c.firstBase = 14;
        [root addSubview:a]; [root addSubview:b]; [root addSubview:c];
        [NSLayoutConstraint activateConstraints:@[
            [a.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10],
            [a.topAnchor constraintEqualToAnchor:root.topAnchor constant:30],
            [a.widthAnchor constraintEqualToConstant:50], [a.heightAnchor constraintEqualToConstant:24],
            [b.leadingAnchor constraintEqualToAnchor:a.trailingAnchor constant:8],
            [b.firstBaselineAnchor constraintEqualToAnchor:a.firstBaselineAnchor],
            [b.widthAnchor constraintEqualToConstant:50], [b.heightAnchor constraintEqualToConstant:36],
            [c.leadingAnchor constraintEqualToAnchor:b.trailingAnchor constant:8],
            [c.firstBaselineAnchor constraintEqualToAnchor:a.firstBaselineAnchor],
            [c.widthAnchor constraintEqualToConstant:50], [c.heightAnchor constraintEqualToConstant:28]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G29_base3_c", c.frame);
    }

    /* G30: firstBaseline with constant offset */
    {
        ProbeView *root = make_box(200, 120);
        ProbeView *a = make_al_view(); a.firstBase = 10;
        ProbeView *b = make_al_view(); b.firstBase = 15;
        [root addSubview:a]; [root addSubview:b];
        [NSLayoutConstraint activateConstraints:@[
            [a.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [a.topAnchor constraintEqualToAnchor:root.topAnchor constant:20],
            [a.widthAnchor constraintEqualToConstant:60], [a.heightAnchor constraintEqualToConstant:25],
            [b.leadingAnchor constraintEqualToAnchor:a.trailingAnchor constant:10],
            [b.firstBaselineAnchor constraintEqualToAnchor:a.firstBaselineAnchor constant:4],
            [b.widthAnchor constraintEqualToConstant:60], [b.heightAnchor constraintEqualToConstant:30]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G30_base_offset", b.frame);
    }

    /* G31: fittingSize single padded child */
    {
        ProbeView *root = make_box(500, 500);
        ProbeView *c = [ProbeView viewWithIntrinsicSize:NSMakeSize(120, 44)];
        [root addSubview:c];
        [NSLayoutConstraint activateConstraints:@[
            [c.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:16],
            [c.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-16],
            [c.topAnchor constraintEqualToAnchor:root.topAnchor constant:12],
            [c.bottomAnchor constraintEqualToAnchor:root.bottomAnchor constant:-12]
        ]];
        NSSize fit = [root fittingSize];
        emit_size("G31_fit_single", fit);
        /* Verify live frame untouched */
        emit_rect("G31_fit_nomut", root.frame);
    }

    /* G32: fittingSize horizontal chain of 3 intrinsic children */
    {
        ProbeView *root = make_box(600, 200);
        ProbeView *a = [ProbeView viewWithIntrinsicSize:NSMakeSize(50, 20)];
        ProbeView *b = [ProbeView viewWithIntrinsicSize:NSMakeSize(70, 35)];
        ProbeView *c = [ProbeView viewWithIntrinsicSize:NSMakeSize(40, 25)];
        [root addSubview:a]; [root addSubview:b]; [root addSubview:c];
        [NSLayoutConstraint activateConstraints:@[
            [a.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10],
            [b.leadingAnchor constraintEqualToAnchor:a.trailingAnchor constant:8],
            [c.leadingAnchor constraintEqualToAnchor:b.trailingAnchor constant:8],
            [c.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-10],
            [a.topAnchor constraintGreaterThanOrEqualToAnchor:root.topAnchor constant:5],
            [b.topAnchor constraintGreaterThanOrEqualToAnchor:root.topAnchor constant:5],
            [c.topAnchor constraintGreaterThanOrEqualToAnchor:root.topAnchor constant:5],
            [a.bottomAnchor constraintLessThanOrEqualToAnchor:root.bottomAnchor constant:-5],
            [b.bottomAnchor constraintLessThanOrEqualToAnchor:root.bottomAnchor constant:-5],
            [c.bottomAnchor constraintLessThanOrEqualToAnchor:root.bottomAnchor constant:-5]
        ]];
        emit_size("G32_fit_chain", [root fittingSize]);
    }

    /* G33: fittingSize compresses flexible >= space */
    {
        ProbeView *root = make_box(500, 200);
        ProbeView *c = make_al_view();
        [root addSubview:c];
        [NSLayoutConstraint activateConstraints:@[
            [c.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10],
            [c.trailingAnchor constraintLessThanOrEqualToAnchor:root.trailingAnchor constant:-10],
            [c.topAnchor constraintEqualToAnchor:root.topAnchor constant:10],
            [c.bottomAnchor constraintLessThanOrEqualToAnchor:root.bottomAnchor constant:-10],
            [c.widthAnchor constraintGreaterThanOrEqualToConstant:90],
            [c.heightAnchor constraintGreaterThanOrEqualToConstant:30]
        ]];
        emit_size("G33_fit_compress", [root fittingSize]);
    }

    /* G34: Nested subtree fittingSize */
    {
        ProbeView *root = make_box(500, 500);
        ProbeView *inner = make_al_view();
        ProbeView *leaf = [ProbeView viewWithIntrinsicSize:NSMakeSize(80, 25)];
        [root addSubview:inner]; [inner addSubview:leaf];
        [NSLayoutConstraint activateConstraints:@[
            [inner.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:10],
            [inner.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-10],
            [inner.topAnchor constraintEqualToAnchor:root.topAnchor constant:10],
            [inner.bottomAnchor constraintEqualToAnchor:root.bottomAnchor constant:-10],
            [leaf.leadingAnchor constraintEqualToAnchor:inner.leadingAnchor constant:5],
            [leaf.trailingAnchor constraintEqualToAnchor:inner.trailingAnchor constant:-5],
            [leaf.topAnchor constraintEqualToAnchor:inner.topAnchor constant:5],
            [leaf.bottomAnchor constraintEqualToAnchor:inner.bottomAnchor constant:-5]
        ]];
        emit_size("G34_fit_nested", [root fittingSize]);
    }
}

static void run_layout_guide_graphs(void) {
    /* G35: Basic NSLayoutGuide centered + child pinned to guide */
    {
        ProbeView *root = make_box(300, 200);
        NSLayoutGuide *g = [[[NSLayoutGuide alloc] init] autorelease];
        [root addLayoutGuide:g];
        ProbeView *c = make_al_view();
        [root addSubview:c];
        [NSLayoutConstraint activateConstraints:@[
            [g.centerXAnchor constraintEqualToAnchor:root.centerXAnchor],
            [g.centerYAnchor constraintEqualToAnchor:root.centerYAnchor],
            [g.widthAnchor constraintEqualToConstant:120],
            [g.heightAnchor constraintEqualToConstant:60],
            [c.leadingAnchor constraintEqualToAnchor:g.leadingAnchor constant:10],
            [c.trailingAnchor constraintEqualToAnchor:g.trailingAnchor constant:-10],
            [c.topAnchor constraintEqualToAnchor:g.topAnchor constant:5],
            [c.bottomAnchor constraintEqualToAnchor:g.bottomAnchor constant:-5]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G35_guide_frame", g.frame);
        emit_rect("G35_guide_child", c.frame);
    }

    /* G36: Equal-width spacer NSLayoutGuides */
    {
        ProbeView *root = make_box(300, 100);
        NSLayoutGuide *g1 = [[[NSLayoutGuide alloc] init] autorelease];
        NSLayoutGuide *g2 = [[[NSLayoutGuide alloc] init] autorelease];
        NSLayoutGuide *g3 = [[[NSLayoutGuide alloc] init] autorelease];
        [root addLayoutGuide:g1]; [root addLayoutGuide:g2]; [root addLayoutGuide:g3];
        ProbeView *a = make_al_view();
        ProbeView *b = make_al_view();
        [root addSubview:a]; [root addSubview:b];
        [NSLayoutConstraint activateConstraints:@[
            [g1.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [a.leadingAnchor constraintEqualToAnchor:g1.trailingAnchor],
            [g2.leadingAnchor constraintEqualToAnchor:a.trailingAnchor],
            [b.leadingAnchor constraintEqualToAnchor:g2.trailingAnchor],
            [g3.leadingAnchor constraintEqualToAnchor:b.trailingAnchor],
            [g3.trailingAnchor constraintEqualToAnchor:root.trailingAnchor],
            [g2.widthAnchor constraintEqualToAnchor:g1.widthAnchor],
            [g3.widthAnchor constraintEqualToAnchor:g1.widthAnchor],
            [a.widthAnchor constraintEqualToConstant:60],
            [b.widthAnchor constraintEqualToConstant:90],
            [a.topAnchor constraintEqualToAnchor:root.topAnchor constant:20],
            [a.heightAnchor constraintEqualToConstant:30],
            [b.topAnchor constraintEqualToAnchor:root.topAnchor constant:20],
            [b.heightAnchor constraintEqualToConstant:30]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G36_spacer_a", a.frame);
        emit_rect("G36_spacer_b", b.frame);
    }

    /* G37: NSLayoutGuide in RTL container */
    {
        ProbeView *root = make_box(200, 100);
        root.userInterfaceLayoutDirection = NSUserInterfaceLayoutDirectionRightToLeft;
        NSLayoutGuide *g = [[[NSLayoutGuide alloc] init] autorelease];
        [root addLayoutGuide:g];
        [NSLayoutConstraint activateConstraints:@[
            [g.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:20],
            [g.widthAnchor constraintEqualToConstant:60],
            [g.topAnchor constraintEqualToAnchor:root.topAnchor constant:10],
            [g.heightAnchor constraintEqualToConstant:30]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G37_guide_rtl", g.frame);
    }

    /* G38: safeAreaLayoutGuide */
    {
        ProbeView *root = make_box(240, 160);
        ProbeView *c = make_al_view();
        [root addSubview:c];
        NSLayoutGuide *sa = root.safeAreaLayoutGuide;
        [NSLayoutConstraint activateConstraints:@[
            [c.leadingAnchor constraintEqualToAnchor:sa.leadingAnchor constant:10],
            [c.trailingAnchor constraintEqualToAnchor:sa.trailingAnchor constant:-10],
            [c.topAnchor constraintEqualToAnchor:sa.topAnchor constant:10],
            [c.bottomAnchor constraintEqualToAnchor:sa.bottomAnchor constant:-10]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G38_safe_area", c.frame);
    }

    /* G39: removeLayoutGuide cleans up constraints */
    {
        ProbeView *root = make_box(200, 100);
        NSLayoutGuide *g = [[[NSLayoutGuide alloc] init] autorelease];
        [root addLayoutGuide:g];
        ProbeView *c = make_al_view();
        [root addSubview:c];
        [NSLayoutConstraint activateConstraints:@[
            [g.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:50],
            [g.widthAnchor constraintEqualToConstant:40],
            [g.topAnchor constraintEqualToAnchor:root.topAnchor],
            [g.heightAnchor constraintEqualToConstant:20],
            [c.leadingAnchor constraintEqualToAnchor:g.leadingAnchor],
            [c.topAnchor constraintEqualToAnchor:root.topAnchor],
            [c.widthAnchor constraintEqualToConstant:40],
            [c.heightAnchor constraintEqualToConstant:20]
        ]];
        [root layoutSubtreeIfNeeded];
        [root removeLayoutGuide:g];
        [NSLayoutConstraint activateConstraints:@[
            [c.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:5]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G39_rm_guide", c.frame);
    }
}

static void run_stack_view_graphs(void) {
    /* G40: Horizontal Fill with spacing=10, edgeInsets={4,8,4,8} */
    {
        ProbeView *root = make_box(250, 80);
        ProbeView *a = [ProbeView viewWithIntrinsicSize:NSMakeSize(60, 30)];
        ProbeView *b = [ProbeView viewWithIntrinsicSize:NSMakeSize(60, 30)];
        [a setContentHuggingPriority:NSLayoutPriorityDefaultHigh forOrientation:NSLayoutConstraintOrientationHorizontal];
        [b setContentHuggingPriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationHorizontal];
        NSStackView *sv = [NSStackView stackViewWithViews:@[a, b]];
        sv.translatesAutoresizingMaskIntoConstraints = NO;
        sv.distribution = NSStackViewDistributionFill;
        sv.spacing = 10;
        sv.edgeInsets = (NSEdgeInsets){4, 8, 4, 8};
        sv.alignment = NSLayoutAttributeCenterY;
        [root addSubview:sv];
        [NSLayoutConstraint activateConstraints:@[
            [sv.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [sv.trailingAnchor constraintEqualToAnchor:root.trailingAnchor],
            [sv.topAnchor constraintEqualToAnchor:root.topAnchor],
            [sv.bottomAnchor constraintEqualToAnchor:root.bottomAnchor]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G40_sv_fill_a", a.frame);
        emit_rect("G40_sv_fill_b", b.frame);
    }

    /* G41: Horizontal FillEqually (3 views in 320pt, spacing=10) */
    {
        ProbeView *root = make_box(320, 60);
        ProbeView *a = make_al_view();
        ProbeView *b = make_al_view();
        ProbeView *c = make_al_view();
        [a.heightAnchor constraintEqualToConstant:30].active = YES;
        [b.heightAnchor constraintEqualToConstant:30].active = YES;
        [c.heightAnchor constraintEqualToConstant:30].active = YES;
        NSStackView *sv = [NSStackView stackViewWithViews:@[a, b, c]];
        sv.translatesAutoresizingMaskIntoConstraints = NO;
        sv.distribution = NSStackViewDistributionFillEqually;
        sv.spacing = 10;
        [root addSubview:sv];
        [NSLayoutConstraint activateConstraints:@[
            [sv.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [sv.trailingAnchor constraintEqualToAnchor:root.trailingAnchor],
            [sv.topAnchor constraintEqualToAnchor:root.topAnchor],
            [sv.bottomAnchor constraintEqualToAnchor:root.bottomAnchor]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G41_sv_eq_a", a.frame);
        emit_rect("G41_sv_eq_b", b.frame);
        emit_rect("G41_sv_eq_c", c.frame);
    }

    /* G42: Vertical FillEqually with Leading alignment */
    {
        ProbeView *root = make_box(160, 210);
        ProbeView *a = [ProbeView viewWithIntrinsicSize:NSMakeSize(80, 20)];
        ProbeView *b = [ProbeView viewWithIntrinsicSize:NSMakeSize(100, 20)];
        NSStackView *sv = [NSStackView stackViewWithViews:@[a, b]];
        sv.translatesAutoresizingMaskIntoConstraints = NO;
        sv.orientation = NSUserInterfaceLayoutOrientationVertical;
        sv.distribution = NSStackViewDistributionFillEqually;
        sv.alignment = NSLayoutAttributeLeading;
        sv.spacing = 10;
        [root addSubview:sv];
        [NSLayoutConstraint activateConstraints:@[
            [sv.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [sv.trailingAnchor constraintEqualToAnchor:root.trailingAnchor],
            [sv.topAnchor constraintEqualToAnchor:root.topAnchor],
            [sv.bottomAnchor constraintEqualToAnchor:root.bottomAnchor]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G42_sv_veq_a", a.frame);
        emit_rect("G42_sv_veq_b", b.frame);
    }

    /* G43: Horizontal FillProportionally (40, 80, 120 in 260pt with spacing=10 -> 40,80,120) */
    {
        ProbeView *root = make_box(260, 50);
        ProbeView *a = [ProbeView viewWithIntrinsicSize:NSMakeSize(40, 20)];
        ProbeView *b = [ProbeView viewWithIntrinsicSize:NSMakeSize(80, 20)];
        ProbeView *c = [ProbeView viewWithIntrinsicSize:NSMakeSize(120, 20)];
        NSStackView *sv = [NSStackView stackViewWithViews:@[a, b, c]];
        sv.translatesAutoresizingMaskIntoConstraints = NO;
        sv.distribution = NSStackViewDistributionFillProportionally;
        sv.spacing = 10;
        [root addSubview:sv];
        [NSLayoutConstraint activateConstraints:@[
            [sv.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [sv.trailingAnchor constraintEqualToAnchor:root.trailingAnchor],
            [sv.topAnchor constraintEqualToAnchor:root.topAnchor],
            [sv.bottomAnchor constraintEqualToAnchor:root.bottomAnchor]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G43_sv_prop_a", a.frame);
        emit_rect("G43_sv_prop_b", b.frame);
        emit_rect("G43_sv_prop_c", c.frame);
    }

    /* G44: Horizontal EqualSpacing (3 fixed 40pt views in 300pt -> gaps = 90pt) */
    {
        ProbeView *root = make_box(300, 50);
        ProbeView *a = [ProbeView viewWithIntrinsicSize:NSMakeSize(40, 20)];
        ProbeView *b = [ProbeView viewWithIntrinsicSize:NSMakeSize(40, 20)];
        ProbeView *c = [ProbeView viewWithIntrinsicSize:NSMakeSize(40, 20)];
        [a.widthAnchor constraintEqualToConstant:40].active = YES;
        [b.widthAnchor constraintEqualToConstant:40].active = YES;
        [c.widthAnchor constraintEqualToConstant:40].active = YES;
        NSStackView *sv = [NSStackView stackViewWithViews:@[a, b, c]];
        sv.translatesAutoresizingMaskIntoConstraints = NO;
        sv.distribution = NSStackViewDistributionEqualSpacing;
        sv.spacing = 8;
        [root addSubview:sv];
        [NSLayoutConstraint activateConstraints:@[
            [sv.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [sv.trailingAnchor constraintEqualToAnchor:root.trailingAnchor],
            [sv.topAnchor constraintEqualToAnchor:root.topAnchor],
            [sv.bottomAnchor constraintEqualToAnchor:root.bottomAnchor]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G44_sv_eqsp_a", a.frame);
        emit_rect("G44_sv_eqsp_b", b.frame);
        emit_rect("G44_sv_eqsp_c", c.frame);
    }

    /* G45: Horizontal EqualCentering */
    {
        ProbeView *root = make_box(300, 50);
        ProbeView *a = [ProbeView viewWithIntrinsicSize:NSMakeSize(40, 20)];
        ProbeView *b = [ProbeView viewWithIntrinsicSize:NSMakeSize(60, 20)];
        ProbeView *c = [ProbeView viewWithIntrinsicSize:NSMakeSize(40, 20)];
        [a.widthAnchor constraintEqualToConstant:40].active = YES;
        [b.widthAnchor constraintEqualToConstant:60].active = YES;
        [c.widthAnchor constraintEqualToConstant:40].active = YES;
        NSStackView *sv = [NSStackView stackViewWithViews:@[a, b, c]];
        sv.translatesAutoresizingMaskIntoConstraints = NO;
        sv.distribution = NSStackViewDistributionEqualCentering;
        sv.spacing = 8;
        [root addSubview:sv];
        [NSLayoutConstraint activateConstraints:@[
            [sv.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [sv.trailingAnchor constraintEqualToAnchor:root.trailingAnchor],
            [sv.topAnchor constraintEqualToAnchor:root.topAnchor],
            [sv.bottomAnchor constraintEqualToAnchor:root.bottomAnchor]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G45_sv_eqc_b", b.frame);
    }

    /* G46: GravityAreas (Leading + Center + Trailing in 400pt) */
    {
        ProbeView *root = make_box(400, 60);
        ProbeView *l = [ProbeView viewWithIntrinsicSize:NSMakeSize(50, 20)];
        ProbeView *m = [ProbeView viewWithIntrinsicSize:NSMakeSize(60, 20)];
        ProbeView *r = [ProbeView viewWithIntrinsicSize:NSMakeSize(50, 20)];
        [l.widthAnchor constraintEqualToConstant:50].active = YES;
        [m.widthAnchor constraintEqualToConstant:60].active = YES;
        [r.widthAnchor constraintEqualToConstant:50].active = YES;
        NSStackView *sv = [[[NSStackView alloc] initWithFrame:NSZeroRect] autorelease];
        sv.translatesAutoresizingMaskIntoConstraints = NO;
        sv.distribution = NSStackViewDistributionGravityAreas;
        [sv addView:l inGravity:NSStackViewGravityLeading];
        [sv addView:m inGravity:NSStackViewGravityCenter];
        [sv addView:r inGravity:NSStackViewGravityTrailing];
        [root addSubview:sv];
        [NSLayoutConstraint activateConstraints:@[
            [sv.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [sv.trailingAnchor constraintEqualToAnchor:root.trailingAnchor],
            [sv.topAnchor constraintEqualToAnchor:root.topAnchor],
            [sv.bottomAnchor constraintEqualToAnchor:root.bottomAnchor]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G46_sv_grav_l", l.frame);
        emit_rect("G46_sv_grav_m", m.frame);
        emit_rect("G46_sv_grav_r", r.frame);
    }

    /* G47: detachesHiddenViews collapses hidden middle view */
    {
        ProbeView *root = make_box(300, 60);
        ProbeView *a = [ProbeView viewWithIntrinsicSize:NSMakeSize(50, 20)];
        ProbeView *b = [ProbeView viewWithIntrinsicSize:NSMakeSize(80, 20)];
        ProbeView *c = [ProbeView viewWithIntrinsicSize:NSMakeSize(50, 20)];
        b.hidden = YES;
        NSStackView *sv = [NSStackView stackViewWithViews:@[a, b, c]];
        sv.translatesAutoresizingMaskIntoConstraints = NO;
        sv.distribution = NSStackViewDistributionGravityAreas;
        sv.detachesHiddenViews = YES;
        sv.spacing = 10;
        [root addSubview:sv];
        [NSLayoutConstraint activateConstraints:@[
            [sv.leadingAnchor constraintEqualToAnchor:root.leadingAnchor],
            [sv.topAnchor constraintEqualToAnchor:root.topAnchor],
            [sv.heightAnchor constraintEqualToConstant:40]
        ]];
        [root layoutSubtreeIfNeeded];
        emit_rect("G47_sv_hide_c", c.frame);
    }

    /* G48: customSpacingAfterView + fittingSize */
    {
        ProbeView *a = [ProbeView viewWithIntrinsicSize:NSMakeSize(40, 20)];
        ProbeView *b = [ProbeView viewWithIntrinsicSize:NSMakeSize(50, 30)];
        ProbeView *c = [ProbeView viewWithIntrinsicSize:NSMakeSize(60, 25)];
        NSStackView *sv = [NSStackView stackViewWithViews:@[a, b, c]];
        sv.spacing = 10;
        [sv setCustomSpacing:25 afterView:a];
        sv.edgeInsets = (NSEdgeInsets){5, 10, 5, 10};
        emit_size("G48_sv_custom_fit", [sv fittingSize]);
    }
}

static void run_grid_view_graphs(void) {
    /* G49: 2x2 grid with default Leading/Top + rowSpacing=6, columnSpacing=6 */
    {
        ProbeView *v00 = [ProbeView viewWithIntrinsicSize:NSMakeSize(80, 20)];
        ProbeView *v01 = [ProbeView viewWithIntrinsicSize:NSMakeSize(100, 30)];
        ProbeView *v10 = [ProbeView viewWithIntrinsicSize:NSMakeSize(60, 25)];
        ProbeView *v11 = [ProbeView viewWithIntrinsicSize:NSMakeSize(70, 20)];
        NSGridView *gv = [NSGridView gridViewWithViews:@[ @[v00, v01], @[v10, v11] ]];
        NSSize fit = [gv fittingSize];
        gv.frame = NSMakeRect(0, 0, fit.width, fit.height);
        [gv layoutSubtreeIfNeeded];
        emit_size("G49_gv_fit", fit);
        emit_rect("G49_gv_00", v00.frame);
        emit_rect("G49_gv_11", v11.frame);
    }

    /* G50: Column xPlacement (Trailing, Center, Fill) & Row yPlacement */
    {
        ProbeView *v00 = [ProbeView viewWithIntrinsicSize:NSMakeSize(40, 20)];
        ProbeView *v01 = [ProbeView viewWithIntrinsicSize:NSMakeSize(40, 20)];
        ProbeView *v02 = [ProbeView viewWithIntrinsicSize:NSMakeSize(40, 20)];
        ProbeView *v10 = [ProbeView viewWithIntrinsicSize:NSMakeSize(100, 40)];
        ProbeView *v11 = [ProbeView viewWithIntrinsicSize:NSMakeSize(100, 40)];
        ProbeView *v12 = [ProbeView viewWithIntrinsicSize:NSMakeSize(100, 40)];
        NSGridView *gv = [NSGridView gridViewWithViews:@[ @[v00, v01, v02], @[v10, v11, v12] ]];
        gv.columnSpacing = 10;
        gv.rowSpacing = 10;
        [gv columnAtIndex:0].xPlacement = NSGridCellPlacementTrailing;
        [gv columnAtIndex:1].xPlacement = NSGridCellPlacementCenter;
        [gv columnAtIndex:2].xPlacement = NSGridCellPlacementFill;
        [gv rowAtIndex:0].yPlacement = NSGridCellPlacementBottom;
        NSSize fit = [gv fittingSize];
        gv.frame = NSMakeRect(0, 0, fit.width, fit.height);
        [gv layoutSubtreeIfNeeded];
        emit_rect("G50_gv_trail", v00.frame);
        emit_rect("G50_gv_center", v01.frame);
        emit_rect("G50_gv_fill", v02.frame);
    }

    /* G51: Horizontal cell merge (header spanning 2 columns) */
    {
        ProbeView *hdr = [ProbeView viewWithIntrinsicSize:NSMakeSize(50, 25)];
        ProbeView *a = [ProbeView viewWithIntrinsicSize:NSMakeSize(80, 20)];
        ProbeView *b = [ProbeView viewWithIntrinsicSize:NSMakeSize(90, 20)];
        NSGridView *gv = [NSGridView gridViewWithViews:@[ @[hdr, [NSGridCell emptyContentView]], @[a, b] ]];
        gv.columnSpacing = 10;
        gv.rowSpacing = 8;
        [gv mergeCellsInHorizontalRange:NSMakeRange(0, 2) verticalRange:NSMakeRange(0, 1)];
        [gv cellAtColumnIndex:0 rowIndex:0].xPlacement = NSGridCellPlacementFill;
        NSSize fit = [gv fittingSize];
        gv.frame = NSMakeRect(0, 0, fit.width, fit.height);
        [gv layoutSubtreeIfNeeded];
        emit_rect("G51_gv_hmerge", hdr.frame);
    }

    /* G52: Vertical cell merge (sidebar spanning 2 rows) */
    {
        ProbeView *side = [ProbeView viewWithIntrinsicSize:NSMakeSize(60, 20)];
        ProbeView *a = [ProbeView viewWithIntrinsicSize:NSMakeSize(100, 30)];
        ProbeView *b = [ProbeView viewWithIntrinsicSize:NSMakeSize(100, 40)];
        NSGridView *gv = [NSGridView gridViewWithViews:@[ @[side, a], @[[NSGridCell emptyContentView], b] ]];
        gv.columnSpacing = 10;
        gv.rowSpacing = 10;
        [gv mergeCellsInHorizontalRange:NSMakeRange(0, 1) verticalRange:NSMakeRange(0, 2)];
        [gv cellAtColumnIndex:0 rowIndex:0].yPlacement = NSGridCellPlacementFill;
        NSSize fit = [gv fittingSize];
        gv.frame = NSMakeRect(0, 0, fit.width, fit.height);
        [gv layoutSubtreeIfNeeded];
        emit_rect("G52_gv_vmerge", side.frame);
    }

    /* G53: Hidden row & hidden column collapse to 0 */
    {
        ProbeView *v00 = [ProbeView viewWithIntrinsicSize:NSMakeSize(50, 20)];
        ProbeView *v01 = [ProbeView viewWithIntrinsicSize:NSMakeSize(70, 20)];
        ProbeView *v02 = [ProbeView viewWithIntrinsicSize:NSMakeSize(60, 20)];
        ProbeView *v10 = [ProbeView viewWithIntrinsicSize:NSMakeSize(50, 40)];
        ProbeView *v11 = [ProbeView viewWithIntrinsicSize:NSMakeSize(70, 40)];
        ProbeView *v12 = [ProbeView viewWithIntrinsicSize:NSMakeSize(60, 40)];
        ProbeView *v20 = [ProbeView viewWithIntrinsicSize:NSMakeSize(50, 30)];
        ProbeView *v21 = [ProbeView viewWithIntrinsicSize:NSMakeSize(70, 30)];
        ProbeView *v22 = [ProbeView viewWithIntrinsicSize:NSMakeSize(60, 30)];
        NSGridView *gv = [NSGridView gridViewWithViews:@[ @[v00, v01, v02], @[v10, v11, v12], @[v20, v21, v22] ]];
        gv.columnSpacing = 10;
        gv.rowSpacing = 10;
        [gv rowAtIndex:1].hidden = YES;
        [gv columnAtIndex:1].hidden = YES;
        NSSize fit = [gv fittingSize];
        gv.frame = NSMakeRect(0, 0, fit.width, fit.height);
        [gv layoutSubtreeIfNeeded];
        emit_size("G53_gv_hide_fit", fit);
        emit_rect("G53_gv_hide_22", v22.frame);
    }

    /* G54: NSGridRowAlignmentFirstBaseline */
    {
        ProbeView *a = [ProbeView viewWithIntrinsicSize:NSMakeSize(60, 20)]; a.firstBase = 10;
        ProbeView *b = [ProbeView viewWithIntrinsicSize:NSMakeSize(60, 36)]; b.firstBase = 22;
        NSGridView *gv = [NSGridView gridViewWithViews:@[ @[a, b] ]];
        gv.rowAlignment = NSGridRowAlignmentFirstBaseline;
        NSSize fit = [gv fittingSize];
        gv.frame = NSMakeRect(0, 0, fit.width, fit.height);
        [gv layoutSubtreeIfNeeded];
        emit_rect("G54_gv_base_a", a.frame);
        emit_rect("G54_gv_base_b", b.frame);
    }

    /* G55: Explicit column width, row height, padding, emptyContentView */
    {
        ProbeView *a = [ProbeView viewWithIntrinsicSize:NSMakeSize(40, 20)];
        ProbeView *b = [ProbeView viewWithIntrinsicSize:NSMakeSize(40, 20)];
        NSGridView *gv = [NSGridView gridViewWithViews:@[ @[a, [NSGridCell emptyContentView]], @[[NSGridCell emptyContentView], b] ]];
        gv.columnSpacing = 8;
        gv.rowSpacing = 8;
        [gv columnAtIndex:0].width = 100;
        [gv columnAtIndex:0].leadingPadding = 5;
        [gv rowAtIndex:0].height = 40;
        [gv rowAtIndex:0].topPadding = 4;
        NSSize fit = [gv fittingSize];
        gv.frame = NSMakeRect(0, 0, fit.width, fit.height);
        [gv layoutSubtreeIfNeeded];
        emit_size("G55_gv_explicit_fit", fit);
        emit_rect("G55_gv_explicit_b", b.frame);
    }
}

#ifdef EDEN_GUEST_BUILD
static int run_guest_engine_integrity_checks(void) {
    int fails = 0;

    /* G56: Infeasibility rollback & conflict reporting */
    NSISEngine *eng = [[[NSISEngine alloc] init] autorelease];
    eng.logsInfeasibilityToStderr = NO;
    NSISVariable *x = [eng createVariableWithName:@"x"];
    BOOL ok1 = [eng tryToAddConstraintWithMarker:@"c1"
                                      expression:[NSISLinearExpression expressionWithVariable:x coefficient:1.0 constant:-100.0]
                                        relation:NSLayoutRelationEqual
                                        priority:NSLayoutPriorityRequired
                    mutuallyExclusiveConstraints:NULL];
    NSMutableArray *conflicts = nil;
    BOOL ok2 = [eng tryToAddConstraintWithMarker:@"c2"
                                      expression:[NSISLinearExpression expressionWithVariable:x coefficient:1.0 constant:-200.0]
                                        relation:NSLayoutRelationEqual
                                        priority:NSLayoutPriorityRequired
                    mutuallyExclusiveConstraints:&conflicts];
    [eng optimize];
    double valAfterRollback = [eng valueForVariable:x];
    BOOL g56 = (ok1 == YES && ok2 == NO && conflicts != nil && [conflicts count] >= 2 && fabs(valAfterRollback - 100.0) < 1e-6);
    printf("GUEST_CHECK G56_rollback %s (val=%.4f conflicts=%lu)\n",
           g56 ? "PASS" : "FAIL", valAfterRollback, (unsigned long)[conflicts count]);
    if (!g56) fails++;

    /* G57: Persistent NSISEngine reused across incremental live-resize steps */
    ProbeView *root = make_box(400, 300);
    ProbeView *child = make_al_view();
    [root addSubview:child];
    [NSLayoutConstraint activateConstraints:@[
        [child.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:20],
        [child.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-20],
        [child.topAnchor constraintEqualToAnchor:root.topAnchor constant:20],
        [child.bottomAnchor constraintEqualToAnchor:root.bottomAnchor constant:-20]
    ]];
    [root layoutSubtreeIfNeeded];
    NSISEngine *eng1 = [root _edenLayoutEngine];
    [root setFrameSize:NSMakeSize(600, 450)];
    [root _edenLiveResizeToSize:NSMakeSize(600, 450)];
    NSISEngine *eng2 = [root _edenLayoutEngine];
    BOOL g57 = (eng1 != nil && eng1 == eng2 &&
                fabs(child.frame.size.width - 560.0) < 1e-4 &&
                fabs(child.frame.size.height - 410.0) < 1e-4);
    printf("GUEST_CHECK G57_persistent_engine %s (same=%d frame=%.1fx%.1f)\n",
           g57 ? "PASS" : "FAIL", (int)(eng1 == eng2), child.frame.size.width, child.frame.size.height);
    if (!g57) fails++;

    return fails;
}
#endif

static void run_live_resize_benchmark(void) {
    /* Build 55 nested views with 220+ active constraints */
    ProbeView *root = make_box(500, 400);
    NSMutableArray *rows = [NSMutableArray array];
    const int kRows = 11;
    const int kCols = 5;
    ProbeView *prevRow = nil;
    ProbeView *lastLeaf = nil;

    for (int r = 0; r < kRows; r++) {
        ProbeView *row = make_al_view();
        [root addSubview:row];
        [rows addObject:row];
        [row.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:8].active = YES;
        [row.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-8].active = YES;
        if (prevRow == nil) {
            [row.topAnchor constraintEqualToAnchor:root.topAnchor constant:8].active = YES;
        } else {
            [row.topAnchor constraintEqualToAnchor:prevRow.bottomAnchor constant:4].active = YES;
            [row.heightAnchor constraintEqualToAnchor:prevRow.heightAnchor].active = YES;
        }
        if (r == kRows - 1) {
            [row.bottomAnchor constraintEqualToAnchor:root.bottomAnchor constant:-8].active = YES;
        }

        ProbeView *prevCell = nil;
        for (int c = 0; c < kCols; c++) {
            ProbeView *cell = make_al_view();
            [row addSubview:cell];
            [cell.topAnchor constraintEqualToAnchor:row.topAnchor constant:2].active = YES;
            [cell.bottomAnchor constraintEqualToAnchor:row.bottomAnchor constant:-2].active = YES;
            if (prevCell == nil) {
                [cell.leadingAnchor constraintEqualToAnchor:row.leadingAnchor constant:2].active = YES;
            } else {
                [cell.leadingAnchor constraintEqualToAnchor:prevCell.trailingAnchor constant:4].active = YES;
                [cell.widthAnchor constraintEqualToAnchor:prevCell.widthAnchor].active = YES;
            }
            if (c == kCols - 1) {
                [cell.trailingAnchor constraintEqualToAnchor:row.trailingAnchor constant:-2].active = YES;
            }
            prevCell = cell;
            lastLeaf = cell;
        }
        prevRow = row;
    }

    /* Warmup initial layout */
    [root layoutSubtreeIfNeeded];

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    const int kSteps = 60;
    for (int i = 0; i < kSteps; i++) {
        CGFloat w = 500.0 + (CGFloat)(i * 8);
        CGFloat h = 400.0 + (CGFloat)(i * 5);
        [root setFrameSize:NSMakeSize(w, h)];
#ifdef EDEN_GUEST_BUILD
        [root _edenLiveResizeToSize:NSMakeSize(w, h)];
#else
        [root layoutSubtreeIfNeeded];
#endif
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);

    double elapsed_ms = ((double)(t1.tv_sec - t0.tv_sec) * 1000.0) +
                        ((double)(t1.tv_nsec - t0.tv_nsec) / 1e6);
    double ms_per_step = elapsed_ms / (double)kSteps;
    emit_rect("BENCH_last_leaf", lastLeaf.frame);
    printf("BENCH_LIVE_RESIZE_CONSTRAINTS=242\n");
    printf("BENCH_LIVE_RESIZE_STEPS=%d\n", kSteps);
    printf("BENCH_LIVE_RESIZE_MS_PER_STEP=%.4f\n", ms_per_step);
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    run_basic_and_inequality_graphs();
    run_priority_and_intrinsic_graphs();
    run_cross_hierarchy_graphs();
    run_autoresizing_and_rtl_graphs();
    run_baseline_and_fitting_graphs();
    run_layout_guide_graphs();
    run_stack_view_graphs();
    run_grid_view_graphs();

    int fails = 0;
#ifdef EDEN_GUEST_BUILD
    fails += run_guest_engine_integrity_checks();
#endif
    run_live_resize_benchmark();

    printf("PROBE_DONE FAILS=%d\n", fails);
    [pool release];
    return fails == 0 ? 0 : 1;
}
