// SPDX-License-Identifier: MPL-2.0
// p1_live55_sparkle_autolayout_test.m
// Host-first differential parity test for P1-LIVE-55 (CoreAutoLayout):
//   1. Sparkle SUUpdatePermissionPrompt 4-row vertical layout constraint graph
//      (width=437, header icon+desc, checkbox row, button row >=101 & >=150)
//      verifying unclipped button frames and zero overlap.
//   2. Unsatisfiable required-constraint recovery (AM_UNBOUND / AM_UNSATISFIED)
//      without throwing or corrupting solver state after conflict removal.
//   3. Dynamic -[NSLayoutConstraint setPriority:] live updates on installed
//      optional constraints (priority inversion flips winning constraint live).
//   4. -[NSLayoutConstraint setPriority:] exception parity (<= 0, > 1000,
//      required <-> optional toggle while installed).
//   5. Live -[NSLayoutConstraint setConstant:] updates on installed constraints.
//   6. -[NSLayoutConstraint initWithCoder:] decoding of NSConstant,
//      NSConstantV2, NSSymbolicConstant ("NSSpace" superview vs sibling +
//      NSSymbolicConstantMultiplier), and NSShouldBeArchived.

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>

static int g_fails = 0;

static double clean_zero(double v) {
    return fabs(v) < 1e-6 ? 0.0 : v;
}

static void check_rect(const char *tag, NSRect r, double ex, double ey, double ew, double eh) {
    double x = clean_zero(r.origin.x);
    double y = clean_zero(r.origin.y);
    double w = clean_zero(r.size.width);
    double h = clean_zero(r.size.height);
    printf("CHECK %s: %.1f,%.1f,%.1f,%.1f\n", tag, x, y, w, h);
    if (fabs(x - ex) > 0.5 || fabs(y - ey) > 0.5 || fabs(w - ew) > 0.5 || fabs(h - eh) > 0.5) {
        fprintf(stderr, "FAIL %s: got (%.2f,%.2f,%.2f,%.2f) expected (%.2f,%.2f,%.2f,%.2f)\n", tag,
                x, y, w, h, ex, ey, ew, eh);
        g_fails++;
    }
}

static void check_double(const char *tag, double got, double expected) {
    double v = clean_zero(got);
    printf("CHECK %s: %.2f\n", tag, v);
    if (fabs(v - expected) > 1e-4) {
        fprintf(stderr, "FAIL %s: got %.6f expected %.6f\n", tag, v, expected);
        g_fails++;
    }
}

static void check_int(const char *tag, int got, int expected) {
    printf("CHECK %s: %d\n", tag, got);
    if (got != expected) {
        fprintf(stderr, "FAIL %s: got %d expected %d\n", tag, got, expected);
        g_fails++;
    }
}

static NSView *make_al_view(void) {
    NSView *v = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];
    [v setTranslatesAutoresizingMaskIntoConstraints:NO];
    return v;
}

static NSWindow *make_host_window(CGFloat w, CGFloat h) {
    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, w, h)
                                                styleMask:NSWindowStyleMaskTitled
                                                  backing:NSBackingStoreBuffered
                                                    defer:YES];
    return win;
}

static NSLayoutConstraint *pin_eq(id a, NSLayoutAttribute aa, id b, NSLayoutAttribute ba,
                                  CGFloat mult, CGFloat c, NSLayoutPriority prio) {
    NSLayoutConstraint *con = [NSLayoutConstraint constraintWithItem:a
                                                           attribute:aa
                                                           relatedBy:NSLayoutRelationEqual
                                                              toItem:b
                                                           attribute:ba
                                                          multiplier:mult
                                                            constant:c];
    [con setPriority:prio];
    return con;
}

static NSLayoutConstraint *pin_ge(id a, NSLayoutAttribute aa, id b, NSLayoutAttribute ba,
                                  CGFloat mult, CGFloat c, NSLayoutPriority prio) {
    NSLayoutConstraint *con =
        [NSLayoutConstraint constraintWithItem:a
                                     attribute:aa
                                     relatedBy:NSLayoutRelationGreaterThanOrEqual
                                        toItem:b
                                     attribute:ba
                                    multiplier:mult
                                      constant:c];
    [con setPriority:prio];
    return con;
}

// ---------------------------------------------------------------------------
// 1. Sparkle SUUpdatePermissionPrompt 4-row vertical layout (437pt wide)
// ---------------------------------------------------------------------------
static void test_sparkle_permission_prompt_layout(void) {
    NSWindow *win = make_host_window(437, 260);
    NSView *root = [win contentView];

    NSView *stackBox = make_al_view();
    NSView *headerRow = make_al_view();
    NSView *checkboxRow = make_al_view();
    NSView *buttonRow = make_al_view();
    NSView *profileRow = make_al_view();

    NSView *iconView = make_al_view();
    NSView *descView = make_al_view();
    NSView *checkView = make_al_view();
    NSView *btnDontCheck = make_al_view();
    NSView *btnCheck = make_al_view();
    NSView *profileView = make_al_view();

    [root addSubview:stackBox];
    [stackBox addSubview:headerRow];
    [stackBox addSubview:checkboxRow];
    [stackBox addSubview:buttonRow];
    [stackBox addSubview:profileRow];

    [headerRow addSubview:iconView];
    [headerRow addSubview:descView];
    [checkboxRow addSubview:checkView];
    [buttonRow addSubview:btnDontCheck];
    [buttonRow addSubview:btnCheck];
    [profileRow addSubview:profileView];

    [NSLayoutConstraint activateConstraints:@[
        // stackBox pinned to root
        pin_eq(stackBox, NSLayoutAttributeLeading, root, NSLayoutAttributeLeading, 1, 0, 1000),
        pin_eq(stackBox, NSLayoutAttributeTrailing, root, NSLayoutAttributeTrailing, 1, 0, 1000),
        pin_eq(stackBox, NSLayoutAttributeTop, root, NSLayoutAttributeTop, 1, 0, 1000),
        pin_eq(stackBox, NSLayoutAttributeBottom, root, NSLayoutAttributeBottom, 1, 0, 1000),
        pin_eq(stackBox, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 437,
               1000),

        // 4 rows stacked vertically, each 437pt wide, spacing=0
        pin_eq(headerRow, NSLayoutAttributeLeading, stackBox, NSLayoutAttributeLeading, 1, 0, 1000),
        pin_eq(headerRow, NSLayoutAttributeTrailing, stackBox, NSLayoutAttributeTrailing, 1, 0,
               1000),
        pin_eq(headerRow, NSLayoutAttributeTop, stackBox, NSLayoutAttributeTop, 1, 0, 1000),
        pin_eq(headerRow, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 437,
               1000),

        pin_eq(checkboxRow, NSLayoutAttributeLeading, stackBox, NSLayoutAttributeLeading, 1, 0,
               1000),
        pin_eq(checkboxRow, NSLayoutAttributeTrailing, stackBox, NSLayoutAttributeTrailing, 1, 0,
               1000),
        pin_eq(checkboxRow, NSLayoutAttributeTop, headerRow, NSLayoutAttributeBottom, 1, 0, 1000),
        pin_eq(checkboxRow, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 437,
               1000),

        pin_eq(buttonRow, NSLayoutAttributeLeading, stackBox, NSLayoutAttributeLeading, 1, 0, 1000),
        pin_eq(buttonRow, NSLayoutAttributeTrailing, stackBox, NSLayoutAttributeTrailing, 1, 0,
               1000),
        pin_eq(buttonRow, NSLayoutAttributeTop, checkboxRow, NSLayoutAttributeBottom, 1, 0, 1000),
        pin_eq(buttonRow, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 437,
               1000),

        pin_eq(profileRow, NSLayoutAttributeLeading, stackBox, NSLayoutAttributeLeading, 1, 0,
               1000),
        pin_eq(profileRow, NSLayoutAttributeTrailing, stackBox, NSLayoutAttributeTrailing, 1, 0,
               1000),
        pin_eq(profileRow, NSLayoutAttributeTop, buttonRow, NSLayoutAttributeBottom, 1, 0, 1000),
        pin_eq(profileRow, NSLayoutAttributeBottom, stackBox, NSLayoutAttributeBottom, 1, 0, 1000),
        pin_eq(profileRow, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 437,
               1000),

        // Header row: 23 + 64 + 19 + 311 + 20 = 437
        pin_eq(iconView, NSLayoutAttributeLeading, headerRow, NSLayoutAttributeLeading, 1, 23,
               1000),
        pin_eq(iconView, NSLayoutAttributeTop, headerRow, NSLayoutAttributeTop, 1, 20, 1000),
        pin_eq(iconView, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 64, 1000),
        pin_eq(iconView, NSLayoutAttributeHeight, nil, NSLayoutAttributeNotAnAttribute, 1, 64,
               1000),
        pin_eq(descView, NSLayoutAttributeLeading, iconView, NSLayoutAttributeTrailing, 1, 19,
               1000),
        pin_eq(descView, NSLayoutAttributeTrailing, headerRow, NSLayoutAttributeTrailing, 1, -20,
               1000),
        pin_eq(descView, NSLayoutAttributeTop, headerRow, NSLayoutAttributeTop, 1, 20, 1000),
        pin_eq(descView, NSLayoutAttributeHeight, nil, NSLayoutAttributeNotAnAttribute, 1, 80,
               1000),
        pin_eq(descView, NSLayoutAttributeBottom, headerRow, NSLayoutAttributeBottom, 1, -10, 1000),

        // Checkbox row: leading=105, trailing=-20, height=18, top=4, bottom=-4
        pin_eq(checkView, NSLayoutAttributeLeading, checkboxRow, NSLayoutAttributeLeading, 1, 105,
               1000),
        pin_eq(checkView, NSLayoutAttributeTrailing, checkboxRow, NSLayoutAttributeTrailing, 1, -20,
               1000),
        pin_eq(checkView, NSLayoutAttributeTop, checkboxRow, NSLayoutAttributeTop, 1, 4, 1000),
        pin_eq(checkView, NSLayoutAttributeBottom, checkboxRow, NSLayoutAttributeBottom, 1, -4,
               1000),
        pin_eq(checkView, NSLayoutAttributeHeight, nil, NSLayoutAttributeNotAnAttribute, 1, 18,
               1000),

        // Button row: Sparkle exact constraints (>=101, >=150, gap=14, trailing=-20, top=20, bottom=-20)
        // Plus content-hugging optional widths matching intrinsic button widths (101 & 150 @250)
        pin_ge(btnDontCheck, NSLayoutAttributeLeading, buttonRow, NSLayoutAttributeLeading, 1, 20,
               1000),
        pin_ge(btnDontCheck, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 101,
               1000),
        pin_eq(btnDontCheck, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 101,
               250),
        pin_eq(btnDontCheck, NSLayoutAttributeHeight, nil, NSLayoutAttributeNotAnAttribute, 1, 24,
               1000),
        pin_eq(btnDontCheck, NSLayoutAttributeTop, buttonRow, NSLayoutAttributeTop, 1, 20, 1000),
        pin_eq(btnDontCheck, NSLayoutAttributeBottom, buttonRow, NSLayoutAttributeBottom, 1, -20,
               1000),

        pin_eq(btnCheck, NSLayoutAttributeLeading, btnDontCheck, NSLayoutAttributeTrailing, 1, 14,
               1000),
        pin_eq(btnCheck, NSLayoutAttributeTrailing, buttonRow, NSLayoutAttributeTrailing, 1, -20,
               1000),
        pin_ge(btnCheck, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 150,
               1000),
        pin_eq(btnCheck, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 150, 250),
        pin_eq(btnCheck, NSLayoutAttributeHeight, nil, NSLayoutAttributeNotAnAttribute, 1, 24,
               1000),
        pin_eq(btnCheck, NSLayoutAttributeTop, buttonRow, NSLayoutAttributeTop, 1, 20, 1000),
        pin_eq(btnCheck, NSLayoutAttributeBottom, buttonRow, NSLayoutAttributeBottom, 1, -20, 1000),

        // Profile row
        pin_eq(profileView, NSLayoutAttributeLeading, profileRow, NSLayoutAttributeLeading, 1, 20,
               1000),
        pin_eq(profileView, NSLayoutAttributeTrailing, profileRow, NSLayoutAttributeTrailing, 1,
               -20, 1000),
        pin_eq(profileView, NSLayoutAttributeTop, profileRow, NSLayoutAttributeTop, 1, 0, 1000),
        pin_eq(profileView, NSLayoutAttributeBottom, profileRow, NSLayoutAttributeBottom, 1, 0,
               1000),
    ]];

    [win layoutIfNeeded];

    check_rect("sparkle_icon", [iconView frame], 23.0, 26.0, 64.0, 64.0);
    check_rect("sparkle_desc", [descView frame], 106.0, 10.0, 311.0, 80.0);
    check_rect("sparkle_checkbox", [checkView frame], 105.0, 4.0, 312.0, 18.0);
    check_rect("sparkle_btn_dont_check", [btnDontCheck frame], 152.0, 20.0, 101.0, 24.0);
    check_rect("sparkle_btn_check", [btnCheck frame], 267.0, 20.0, 150.0, 24.0);

    NSRect b1 = [btnDontCheck frame];
    NSRect b2 = [btnCheck frame];
    NSRect br = [buttonRow frame];
    int unclipped = (b1.origin.x >= 0.0 && NSMaxX(b1) <= br.size.width + 0.5 &&
                     b2.origin.x >= NSMaxX(b1) + 13.5 && NSMaxX(b2) <= br.size.width + 0.5 &&
                     b1.size.width >= 100.5 && b2.size.width >= 149.5)
                        ? 1
                        : 0;
    check_int("sparkle_buttons_unclipped", unclipped, 1);
}

// ---------------------------------------------------------------------------
// 2. Unsatisfiable required-constraint rollback & clean recovery
// ---------------------------------------------------------------------------
static void test_unsatisfiable_recovery(void) {
    NSWindow *win = make_host_window(300, 100);
    NSView *root = [win contentView];
    NSView *boxA = make_al_view();
    NSView *boxB = make_al_view();
    [root addSubview:boxA];
    [root addSubview:boxB];

    NSLayoutConstraint *wA =
        pin_eq(boxA, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 100, 1000);
    NSLayoutConstraint *wB =
        pin_eq(boxB, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 200, 1000);
    [NSLayoutConstraint activateConstraints:@[
        pin_eq(boxA, NSLayoutAttributeLeading, root, NSLayoutAttributeLeading, 1, 0, 1000),
        pin_eq(boxA, NSLayoutAttributeTop, root, NSLayoutAttributeTop, 1, 0, 1000),
        pin_eq(boxA, NSLayoutAttributeHeight, nil, NSLayoutAttributeNotAnAttribute, 1, 40, 1000),
        wA,
        pin_eq(boxB, NSLayoutAttributeLeading, boxA, NSLayoutAttributeTrailing, 1, 0, 1000),
        pin_eq(boxB, NSLayoutAttributeTop, root, NSLayoutAttributeTop, 1, 0, 1000),
        pin_eq(boxB, NSLayoutAttributeHeight, nil, NSLayoutAttributeNotAnAttribute, 1, 40, 1000),
        wB,
    ]];
    [win layoutIfNeeded];
    check_double("unsat_before_wA", [boxA frame].size.width, 100.0);

    // Add a conflicting required constraint (500 != 100) — must not throw/abort
    NSLayoutConstraint *conflict =
        pin_eq(boxA, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 500, 1000);
    int threw = 0;
    @try {
        [NSLayoutConstraint activateConstraints:@[ conflict ]];
        [win layoutIfNeeded];
    } @catch (NSException *ex) {
        (void)ex;
        threw = 1;
    }
    check_int("unsat_no_exception", threw, 0);

    // Remove conflicting constraint and verify full recovery
    [NSLayoutConstraint deactivateConstraints:@[ conflict ]];
    [win layoutIfNeeded];
    check_double("unsat_recovered_wA", [boxA frame].size.width, 100.0);
    check_double("unsat_recovered_wB", [boxB frame].size.width, 200.0);
}

// ---------------------------------------------------------------------------
// 3. Dynamic setPriority: live updates on installed optional constraints
// ---------------------------------------------------------------------------
static void test_dynamic_priority_updates(void) {
    NSWindow *win = make_host_window(400, 100);
    NSView *root = [win contentView];
    NSView *box = make_al_view();
    [root addSubview:box];

    NSLayoutConstraint *c1 =
        pin_eq(box, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 120, 250);
    NSLayoutConstraint *c2 =
        pin_eq(box, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 260, 500);
    [NSLayoutConstraint activateConstraints:@[
        pin_eq(box, NSLayoutAttributeLeading, root, NSLayoutAttributeLeading, 1, 0, 1000),
        pin_eq(box, NSLayoutAttributeTop, root, NSLayoutAttributeTop, 1, 0, 1000),
        pin_eq(box, NSLayoutAttributeHeight, nil, NSLayoutAttributeNotAnAttribute, 1, 40, 1000),
        c1,
        c2,
    ]];

    [win layoutIfNeeded];
    check_double("prio_initial_width", [box frame].size.width, 260.0);

    // Raise c1 priority above c2 while installed
    [c1 setPriority:750];
    [win layoutIfNeeded];
    check_double("prio_after_raise_c1", [box frame].size.width, 120.0);

    // Raise c2 priority above c1 while installed
    [c2 setPriority:800];
    [win layoutIfNeeded];
    check_double("prio_after_raise_c2", [box frame].size.width, 260.0);
}

// ---------------------------------------------------------------------------
// 4. setPriority: exception parity
// ---------------------------------------------------------------------------
static void test_priority_exceptions(void) {
    NSWindow *win = make_host_window(200, 100);
    NSView *root = [win contentView];
    NSView *box = make_al_view();
    [root addSubview:box];

    NSLayoutConstraint *reqC =
        pin_eq(box, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 80, 1000);
    NSLayoutConstraint *optC =
        pin_eq(box, NSLayoutAttributeHeight, nil, NSLayoutAttributeNotAnAttribute, 1, 40, 500);
    [NSLayoutConstraint activateConstraints:@[
        pin_eq(box, NSLayoutAttributeLeading, root, NSLayoutAttributeLeading, 1, 0, 1000),
        pin_eq(box, NSLayoutAttributeTop, root, NSLayoutAttributeTop, 1, 0, 1000),
        reqC,
        optC,
    ]];
    [win layoutIfNeeded];

    int exZero = 0;
    @try {
        [optC setPriority:0.0f];
    } @catch (NSException *ex) {
        exZero = (ex != nil) ? 1 : 0;
    }
    check_int("prio_ex_zero", exZero, 1);

    int exOver = 0;
    @try {
        [optC setPriority:1001.0f];
    } @catch (NSException *ex) {
        exOver = (ex != nil) ? 1 : 0;
    }
    check_int("prio_ex_over1000", exOver, 1);

    int exReqToOpt = 0;
    @try {
        [reqC setPriority:500.0f];
    } @catch (NSException *ex) {
        exReqToOpt = (ex != nil) ? 1 : 0;
    }
    check_int("prio_ex_req_to_opt", exReqToOpt, 0);

    int exOptToReq = 0;
    @try {
        [optC setPriority:1000.0f];
    } @catch (NSException *ex) {
        exOptToReq = (ex != nil) ? 1 : 0;
    }
    check_int("prio_ex_opt_to_req", exOptToReq, 0);
}

// ---------------------------------------------------------------------------
// 5. Live setConstant: updates
// ---------------------------------------------------------------------------
static void test_live_constant_updates(void) {
    NSWindow *win = make_host_window(400, 100);
    NSView *root = [win contentView];
    NSView *box = make_al_view();
    [root addSubview:box];

    NSLayoutConstraint *cW =
        pin_eq(box, NSLayoutAttributeWidth, nil, NSLayoutAttributeNotAnAttribute, 1, 100, 1000);
    [NSLayoutConstraint activateConstraints:@[
        pin_eq(box, NSLayoutAttributeLeading, root, NSLayoutAttributeLeading, 1, 0, 1000),
        pin_eq(box, NSLayoutAttributeTop, root, NSLayoutAttributeTop, 1, 0, 1000),
        pin_eq(box, NSLayoutAttributeHeight, nil, NSLayoutAttributeNotAnAttribute, 1, 40, 1000),
        cW,
    ]];

    [win layoutIfNeeded];
    check_double("const_step1", [box frame].size.width, 100.0);

    [cW setConstant:240.0];
    [win layoutIfNeeded];
    check_double("const_step2", [box frame].size.width, 240.0);

    [cW setConstant:160.0];
    [win layoutIfNeeded];
    check_double("const_step3", [box frame].size.width, 160.0);
}

// ---------------------------------------------------------------------------
// 6. NSLayoutConstraint -initWithCoder: parity (NSConstantV2 + NSSymbolicConstant)
// ---------------------------------------------------------------------------
@interface P1MockKeyedCoder : NSCoder
@property (nonatomic, strong) NSMutableDictionary *store;
@end

@implementation P1MockKeyedCoder
- (instancetype)initWithDictionary:(NSDictionary *)dict {
    self = [super init];
    if (self) {
        _store = [dict mutableCopy];
    }
    return self;
}
- (BOOL)allowsKeyedCoding {
    return YES;
}
- (BOOL)containsValueForKey:(NSString *)key {
    return _store[key] != nil;
}
- (id)decodeObjectForKey:(NSString *)key {
    return _store[key];
}
- (id)decodeObjectOfClass:(Class)aClass forKey:(NSString *)key {
    (void)aClass;
    return _store[key];
}
- (NSInteger)decodeIntegerForKey:(NSString *)key {
    return [_store[key] integerValue];
}
- (int)decodeIntForKey:(NSString *)key {
    return [_store[key] intValue];
}
- (int32_t)decodeInt32ForKey:(NSString *)key {
    return [_store[key] intValue];
}
- (int64_t)decodeInt64ForKey:(NSString *)key {
    return [_store[key] longLongValue];
}
- (double)decodeDoubleForKey:(NSString *)key {
    return [_store[key] doubleValue];
}
- (float)decodeFloatForKey:(NSString *)key {
    return [_store[key] floatValue];
}
- (BOOL)decodeBoolForKey:(NSString *)key {
    return [_store[key] boolValue];
}
@end

static void test_constraint_coding(void) {
    NSView *parent = make_al_view();
    NSView *childA = make_al_view();
    NSView *childB = make_al_view();
    [parent addSubview:childA];
    [parent addSubview:childB];

    // 6a. NSConstantV2 + NSPriority + NSShouldBeArchived
    P1MockKeyedCoder *cV2 = [[P1MockKeyedCoder alloc] initWithDictionary:@{
        @"NSFirstItem" : childA,
        @"NSFirstAttribute" : @(NSLayoutAttributeLeading),
        @"NSRelation" : @(NSLayoutRelationEqual),
        @"NSSecondItem" : parent,
        @"NSSecondAttribute" : @(NSLayoutAttributeLeading),
        @"NSMultiplier" : @(1.0),
        @"NSConstant" : @(23.0),
        @"NSConstantV2" : @(23.0),
        @"NSPriority" : @(750.0f),
        @"NSShouldBeArchived" : @YES,
    }];
    NSLayoutConstraint *decV2 =
        (NSLayoutConstraint *)[(id<NSCoding>)[NSLayoutConstraint alloc] initWithCoder:cV2];
    check_int("coder_v2_nonnil", decV2 != nil ? 1 : 0, 1);
    check_double("coder_v2_constant", decV2 ? [decV2 constant] : -1.0, 23.0);
    check_double("coder_v2_priority", decV2 ? [decV2 priority] : -1.0, 750.0);
    check_int("coder_v2_archived", (decV2 && [decV2 shouldBeArchived]) ? 1 : 0, 1);

    // 6b. NSSymbolicConstant = "NSSpace" (superview = 20pt, sibling = 8pt)
    P1MockKeyedCoder *cSuper = [[P1MockKeyedCoder alloc] initWithDictionary:@{
        @"NSFirstItem" : childA,
        @"NSFirstAttribute" : @(NSLayoutAttributeLeading),
        @"NSRelation" : @(NSLayoutRelationEqual),
        @"NSSecondItem" : parent,
        @"NSSecondAttribute" : @(NSLayoutAttributeLeading),
        @"NSMultiplier" : @(1.0),
        @"NSSymbolicConstant" : @"NSSpace",
        @"NSSymbolicConstantMultiplier" : @(1.0),
    }];
    NSLayoutConstraint *decSuper =
        (NSLayoutConstraint *)[(id<NSCoding>)[NSLayoutConstraint alloc] initWithCoder:cSuper];
    check_double("coder_space_superview", decSuper ? [decSuper constant] : -1.0, 20.0);

    P1MockKeyedCoder *cSib = [[P1MockKeyedCoder alloc] initWithDictionary:@{
        @"NSFirstItem" : childB,
        @"NSFirstAttribute" : @(NSLayoutAttributeLeading),
        @"NSRelation" : @(NSLayoutRelationEqual),
        @"NSSecondItem" : childA,
        @"NSSecondAttribute" : @(NSLayoutAttributeTrailing),
        @"NSMultiplier" : @(1.0),
        @"NSSymbolicConstant" : @"NSSpace",
        @"NSSymbolicConstantMultiplier" : @(1.5),
    }];
    NSLayoutConstraint *decSib =
        (NSLayoutConstraint *)[(id<NSCoding>)[NSLayoutConstraint alloc] initWithCoder:cSib];
    check_double("coder_space_sibling_1_5x", decSib ? [decSib constant] : -1.0, 12.0);
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        test_sparkle_permission_prompt_layout();
        test_unsatisfiable_recovery();
        test_dynamic_priority_updates();
        test_priority_exceptions();
        test_live_constant_updates();
        test_constraint_coding();
        printf("FAILS=%d\n", g_fails);
        printf("P1-LIVE-55-COREAUTOLAYOUT-PROBE-DONE\n");
    }
    return g_fails ? 1 : 0;
}
