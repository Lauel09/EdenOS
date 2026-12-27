// SPDX-License-Identifier: MPL-2.0
// Differential parity test for APP-SUBLIME-TEXT-10:
// NSResponder & NSWindow restorable state APIs (sublime-text 4215).
// Strictly macOS-clean: builds and passes against stock host MacOSX.sdk.

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <stdio.h>

static int g_fails = 0;

static void check_int(const char *name, long long actual, long long expected) {
    printf("CHECK %s %lld\n", name, actual);
    if (actual != expected) {
        fprintf(stderr, "FAIL: %s actual=%lld expected=%lld\n", name, actual, expected);
        g_fails++;
    }
}

static void check_str(const char *name, const char *actual, const char *expected) {
    const char *a = actual ? actual : "(null)";
    printf("CHECK %s %s\n", name, a);
    if (strcmp(a, expected) != 0) {
        fprintf(stderr, "FAIL: %s actual=%s expected=%s\n", name, a, expected);
        g_fails++;
    }
}

@interface P10MockCoder : NSCoder {
    NSMutableDictionary *_store;
}
@property (nonatomic, readonly) NSMutableDictionary *store;
@end

@implementation P10MockCoder

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _store = [[NSMutableDictionary alloc] init];
    }
    return self;
}

- (NSMutableDictionary *)store {
    return _store;
}

- (BOOL)allowsKeyedCoding {
    return YES;
}

- (BOOL)requiresSecureCoding {
    return YES;
}

- (void)encodeObject:(id)obj forKey:(NSString *)key {
    if (obj != nil && key != nil) {
        [_store setObject:obj forKey:key];
    }
}

- (id)decodeObjectForKey:(NSString *)key {
    return key ? [_store objectForKey:key] : nil;
}

- (id)decodeObjectOfClass:(Class)cls forKey:(NSString *)key {
    id v = [self decodeObjectForKey:key];
    return [v isKindOfClass:cls] ? v : nil;
}

- (id)decodeObjectOfClasses:(NSSet<Class> *)classes forKey:(NSString *)key {
    id v = [self decodeObjectForKey:key];
    if (v == nil)
        return nil;
    for (Class c in classes) {
        if ([v isKindOfClass:c])
            return v;
    }
    return nil;
}

- (void)encodeBool:(BOOL)b forKey:(NSString *)key {
    if (key != nil) {
        [_store setObject:[NSNumber numberWithBool:b] forKey:key];
    }
}

- (BOOL)decodeBoolForKey:(NSString *)key {
    return [[_store objectForKey:key] boolValue];
}

- (void)encodeInteger:(NSInteger)i forKey:(NSString *)key {
    if (key != nil) {
        [_store setObject:[NSNumber numberWithInteger:i] forKey:key];
    }
}

- (NSInteger)decodeIntegerForKey:(NSString *)key {
    return [[_store objectForKey:key] integerValue];
}

- (void)encodeDouble:(double)d forKey:(NSString *)key {
    if (key != nil) {
        [_store setObject:[NSNumber numberWithDouble:d] forKey:key];
    }
}

- (double)decodeDoubleForKey:(NSString *)key {
    return [[_store objectForKey:key] doubleValue];
}

- (void)encodeRect:(NSRect)r forKey:(NSString *)key {
    if (key != nil) {
        [_store setObject:[NSValue valueWithRect:r] forKey:key];
    }
}

- (NSRect)decodeRectForKey:(NSString *)key {
    NSValue *v = [_store objectForKey:key];
    return v ? [v rectValue] : NSZeroRect;
}

- (BOOL)containsValueForKey:(NSString *)key {
    return key != nil && [_store objectForKey:key] != nil;
}

@end

@interface P10RestorationClass : NSObject <NSWindowRestoration>
@end

@implementation P10RestorationClass

+ (void)restoreWindowWithIdentifier:(NSUserInterfaceItemIdentifier)identifier
                              state:(NSCoder *)state
                  completionHandler:(void (^)(NSWindow *, NSError *))completionHandler {
    (void)identifier;
    (void)state;
    if (completionHandler != nil) {
        completionHandler(nil, nil);
    }
}

@end

@interface P10WindowDelegate : NSObject <NSWindowDelegate>
@property (nonatomic, assign) int willEncodeCount;
@property (nonatomic, assign) int didDecodeCount;
@property (nonatomic, copy) NSString *decodedNote;
@end

@implementation P10WindowDelegate

- (void)window:(NSWindow *)window willEncodeRestorableState:(NSCoder *)state {
    (void)window;
    self.willEncodeCount++;
    [state encodeObject:@"delegate-state-ok" forKey:@"p10DelegateNote"];
}

- (void)window:(NSWindow *)window didDecodeRestorableState:(NSCoder *)state {
    (void)window;
    self.didDecodeCount++;
    self.decodedNote = [state decodeObjectOfClass:[NSString class] forKey:@"p10DelegateNote"];
}

@end

@interface P10PXWindow : NSWindow
@property (nonatomic, copy) NSString *sessionTag;
@end

@implementation P10PXWindow

- (void)encodeRestorableStateWithCoder:(NSCoder *)coder {
    [super encodeRestorableStateWithCoder:coder];
    if (self.sessionTag != nil) {
        [coder encodeObject:self.sessionTag forKey:@"p10SessionTag"];
    }
}

- (void)restoreStateWithCoder:(NSCoder *)coder {
    [super restoreStateWithCoder:coder];
    self.sessionTag = [coder decodeObjectOfClass:[NSString class] forKey:@"p10SessionTag"];
}

@end

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        // 1. NSResponder class & instance restorable state APIs
        NSArray *respKP = [NSResponder restorableStateKeyPaths];
        check_int("resp_kp_nonnil", respKP != nil ? 1 : 0, 1);
        check_int("resp_kp_count", (long long)[respKP count], 0);

        NSArray *respAllowed = [NSResponder allowedClassesForRestorableStateKeyPath:@"anyKey"];
        check_int("resp_allowed_count", (long long)[respAllowed count], 0);

        NSResponder *resp = [[NSResponder alloc] init];
        check_int("resp_responds_encode",
                  [resp respondsToSelector:@selector(encodeRestorableStateWithCoder:)] ? 1 : 0, 1);
        check_int(
            "resp_responds_encode_bg",
            [resp respondsToSelector:@selector(encodeRestorableStateWithCoder:backgroundQueue:)]
                ? 1
                : 0,
            1);
        check_int("resp_responds_restore",
                  [resp respondsToSelector:@selector(restoreStateWithCoder:)] ? 1 : 0, 1);
        check_int("resp_responds_invalidate",
                  [resp respondsToSelector:@selector(invalidateRestorableState)] ? 1 : 0, 1);

        P10MockCoder *respCoder = [[P10MockCoder alloc] init];
        NSOperationQueue *bgQueue = [[NSOperationQueue alloc] init];
        [resp encodeRestorableStateWithCoder:respCoder];
        [resp encodeRestorableStateWithCoder:respCoder backgroundQueue:bgQueue];
        [bgQueue waitUntilAllOperationsAreFinished];
        [resp restoreStateWithCoder:respCoder];
        [resp invalidateRestorableState];
        check_int("resp_ops_ok", 1, 1);

        // 2. NSWindow restorable / restorationClass / snapshot restoration
        NSWindow *wTitled = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(120, 140, 360, 240)
                      styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                        backing:NSBackingStoreBuffered
                          defer:NO];
        NSWindow *wBorderless = [[NSWindow alloc] initWithContentRect:NSMakeRect(120, 140, 360, 240)
                                                            styleMask:NSWindowStyleMaskBorderless
                                                              backing:NSBackingStoreBuffered
                                                                defer:NO];

        // 2a. NSWindow titlebar and background-movement settings
        [wTitled setTitlebarAppearsTransparent:YES];
        check_int("win_titlebar_transparent_yes", [wTitled titlebarAppearsTransparent] ? 1 : 0, 1);
        [wTitled setTitlebarAppearsTransparent:NO];
        check_int("win_titlebar_transparent_no", [wTitled titlebarAppearsTransparent] ? 1 : 0, 0);

        [wTitled setTitleVisibility:NSWindowTitleHidden];
        check_int("win_title_visibility_hidden", [wTitled titleVisibility], NSWindowTitleHidden);
        [wTitled setTitleVisibility:NSWindowTitleVisible];
        check_int("win_title_visibility_visible", [wTitled titleVisibility], NSWindowTitleVisible);

        [wTitled setMovableByWindowBackground:YES];
        check_int("win_movable_by_background_yes", [wTitled isMovableByWindowBackground] ? 1 : 0,
                  1);
        [wTitled setMovableByWindowBackground:NO];
        check_int("win_movable_by_background_no", [wTitled isMovableByWindowBackground] ? 1 : 0,
                  0);

        // 2b. NSWindow restorable / restorationClass / snapshot restoration
        check_int("win_titled_restorable_default", [wTitled isRestorable] ? 1 : 0, 1);
        check_int("win_borderless_restorable_default", [wBorderless isRestorable] ? 1 : 0, 0);

        [wTitled setRestorable:NO];
        check_int("win_titled_set_restorable_no", [wTitled isRestorable] ? 1 : 0, 0);
        [wTitled setRestorable:YES];
        check_int("win_titled_set_restorable_yes", [wTitled isRestorable] ? 1 : 0, 1);

        [wBorderless setRestorable:YES];
        check_int("win_borderless_set_restorable_yes", [wBorderless isRestorable] ? 1 : 0, 1);

        check_int("win_restoration_class_default_nil", [wTitled restorationClass] == Nil ? 1 : 0,
                  1);
        [wTitled setRestorationClass:[P10RestorationClass class]];
        check_int("win_restoration_class_set",
                  [wTitled restorationClass] == [P10RestorationClass class] ? 1 : 0, 1);
        [wTitled setRestorationClass:Nil];
        check_int("win_restoration_class_cleared", [wTitled restorationClass] == Nil ? 1 : 0, 1);

        [wTitled disableSnapshotRestoration];
        [wTitled disableSnapshotRestoration];
        [wTitled enableSnapshotRestoration];
        [wTitled enableSnapshotRestoration];
        [wTitled invalidateRestorableState];
        check_int("win_snapshot_ops_ok", 1, 1);

        // 3. Subclass (PXWindow pattern) encodeRestorableStateWithCoder: / restoreStateWithCoder:
        P10PXWindow *px1 = [[P10PXWindow alloc]
            initWithContentRect:NSMakeRect(100, 120, 400, 300)
                      styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [px1 setTitle:@"Sublime Restorable"];
        px1.sessionTag = @"sublime-4215-session";
        P10WindowDelegate *del1 = [[P10WindowDelegate alloc] init];
        [px1 setDelegate:del1];

        P10MockCoder *winCoder = [[P10MockCoder alloc] init];
        [px1 encodeRestorableStateWithCoder:winCoder];
        check_int("px_delegate_will_encode", del1.willEncodeCount, 1);
        check_int("px_encoded_frame_key", [winCoder containsValueForKey:@"NSWindowFrame"] ? 1 : 0,
                  1);
        check_int("px_encoded_style_key", [winCoder containsValueForKey:@"NSStyleMask"] ? 1 : 0, 1);
        check_int("px_encoded_title_key", [winCoder containsValueForKey:@"NSTitle"] ? 1 : 0, 1);

        P10PXWindow *px2 = [[P10PXWindow alloc]
            initWithContentRect:NSMakeRect(60, 60, 200, 150)
                      styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                        backing:NSBackingStoreBuffered
                          defer:NO];
        P10WindowDelegate *del2 = [[P10WindowDelegate alloc] init];
        [px2 setDelegate:del2];

        [px2 restoreStateWithCoder:winCoder];
        check_int("px_delegate_did_decode", del2.didDecodeCount, 1);
        check_str("px_delegate_note", [del2.decodedNote UTF8String], "delegate-state-ok");
        check_str("px_session_tag", [px2.sessionTag UTF8String], "sublime-4215-session");
    }

    printf("FAILS=%d\n", g_fails);
    printf("APP-SUBLIME-TEXT-10-PROBE-DONE\n");
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
