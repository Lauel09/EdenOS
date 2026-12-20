/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-DSK-2-notifications-a11y-probe.m
 * End-to-end guest probe for Work Package P8-DSK-2:
 *   1. usernoted (SQLite WAL) + UserNotifications.framework (UNUserNotificationCenter,
 *      FREEDOM auth, immediate & timed triggers, delivered/pending list, removal,
 *      interactive action response, DND + notifyd key com.edenos.focus.dnd)
 *   2. Legacy Foundation NSUserNotification / NSUserNotificationCenter bridged to usernoted
 *   3. CFUserNotificationDisplayNotice / com.apple.UNCUserNotification Mach service
 *   4. AppKit NSAccessibility* canonical @"AX*" wire constants audit
 *   5. HIServices FREEDOM trust (AXAPIEnabled, AXIsProcessTrusted, AXIsProcessTrustedWithOptions)
 *   6. Cross-process AXUIElement + AXValue + AXObserver + AppKit NSAccessibilityServer
 */

#import <Foundation/Foundation.h>
#import <Foundation/NSUserNotification.h>
#import <UserNotifications/UserNotifications.h>
#import <AppKit/AppKit.h>
#import <AppKit/NSAccessibilityServer.h>
#import <ApplicationServices/ApplicationServices.h>
#import <HIServices/HIServices.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreFoundation/CFUserNotification.h>

#include <notify.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static int g_fails = 0;

static void check_cond(int ok, const char *name, const char *detail) {
    if (ok) {
        printf("P8DSK2-PASS %s %s\n", name, detail ? detail : "");
    } else {
        printf("P8DSK2-FAIL %s %s\n", name, detail ? detail : "");
        g_fails++;
    }
    fflush(stdout);
}

/* ============================================================================
 * Part 1: UNUserNotificationCenter delegate
 * ============================================================================ */

@interface P8UNDelegate : NSObject <UNUserNotificationCenterDelegate> {
    BOOL _gotResponse;
    NSString *_lastActionID;
    NSString *_lastNotifID;
    NSString *_lastUserText;
}
@property (nonatomic, readonly) BOOL gotResponse;
@property (nonatomic, readonly) NSString *lastActionID;
@property (nonatomic, readonly) NSString *lastNotifID;
@property (nonatomic, readonly) NSString *lastUserText;
@end

@implementation P8UNDelegate
@synthesize gotResponse = _gotResponse;
@synthesize lastActionID = _lastActionID;
@synthesize lastNotifID = _lastNotifID;
@synthesize lastUserText = _lastUserText;

- (void)userNotificationCenter:(UNUserNotificationCenter *)center
didReceiveNotificationResponse:(UNNotificationResponse *)response
         withCompletionHandler:(void (^)(void))completionHandler {
    (void)center;
    _gotResponse = YES;
    _lastActionID = [[response actionIdentifier] copy];
    _lastNotifID = [[[[response notification] request] identifier] copy];
    if ([response isKindOfClass:[UNTextInputNotificationResponse class]]) {
        _lastUserText = [[(UNTextInputNotificationResponse *)response userText] copy];
    }
    if (completionHandler) completionHandler();
}
@end

static void test_notifications(void) {
    @autoreleasepool {
        UNUserNotificationCenter *center = [UNUserNotificationCenter currentNotificationCenter];
        P8UNDelegate *del = [[P8UNDelegate alloc] init];
        [center setDelegate:del];
        [center removeAllDeliveredNotifications];
        [center removeAllPendingNotificationRequests];

        /* 1. FREEDOM Authorization */
        __block BOOL authGranted = NO;
        __block BOOL authCalled = NO;
        __block NSError *authErr = nil;
        [center requestAuthorizationWithOptions:(UNAuthorizationOptionAlert | UNAuthorizationOptionBadge | UNAuthorizationOptionSound)
                              completionHandler:^(BOOL granted, NSError *error) {
            authGranted = granted;
            authErr = error;
            authCalled = YES;
        }];
        check_cond(authCalled && authGranted && authErr == nil,
                   "UN-AUTH", "freedom_granted=1");

        __block UNAuthorizationStatus authStatus = UNAuthorizationStatusNotDetermined;
        [center getNotificationSettingsWithCompletionHandler:^(UNNotificationSettings *settings) {
            if (settings) authStatus = [settings authorizationStatus];
        }];
        check_cond(authStatus == UNAuthorizationStatusAuthorized,
                   "UN-SETTINGS", "status=authorized");

        /* 2. Immediate delivery + delivered list */
        UNMutableNotificationContent *c1 = [[UNMutableNotificationContent alloc] init];
        [c1 setTitle:@"Hello Eden"];
        [c1 setSubtitle:@"P8-DSK-2"];
        [c1 setBody:@"Immediate notification body"];
        [c1 setBadge:[NSNumber numberWithInt:3]];
        [c1 setUserInfo:[NSDictionary dictionaryWithObject:@"v1" forKey:@"k1"]];
        UNNotificationRequest *r1 = [UNNotificationRequest requestWithIdentifier:@"p8-imm-1"
                                                                         content:c1
                                                                         trigger:nil];
        __block NSError *addErr1 = (NSError *)0x1;
        [center addNotificationRequest:r1 withCompletionHandler:^(NSError *error) {
            addErr1 = error;
        }];

        __block BOOL foundImm = NO;
        __block BOOL immContentOk = NO;
        [center getDeliveredNotificationsWithCompletionHandler:^(NSArray *notes) {
            for (UNNotification *n in notes) {
                if ([[[n request] identifier] isEqualToString:@"p8-imm-1"]) {
                    foundImm = YES;
                    UNNotificationContent *cnt = [[n request] content];
                    if ([[cnt title] isEqualToString:@"Hello Eden"] &&
                        [[cnt body] isEqualToString:@"Immediate notification body"]) {
                        immContentOk = YES;
                    }
                }
            }
        }];
        check_cond(addErr1 == nil && foundImm && immContentOk,
                   "UN-IMMEDIATE", "id=p8-imm-1");

        /* Check SQLite WAL DB exists on disk */
        struct stat st;
        int db_ok = (stat("/var/db/usernoted/notifications.db", &st) == 0 && st.st_size > 0);
        check_cond(db_ok, "USERNOTED-SQLITE-WAL", "path=/var/db/usernoted/notifications.db");

        /* 3. Interactive action response callback */
        BOOL trigOk = [center triggerActionIdentifier:@"reply"
                            forNotificationIdentifier:@"p8-imm-1"
                                             userText:@"Ack from P8-DSK-2"];
        check_cond(trigOk && [del gotResponse] &&
                   [[del lastActionID] isEqualToString:@"reply"] &&
                   [[del lastNotifID] isEqualToString:@"p8-imm-1"] &&
                   [[del lastUserText] isEqualToString:@"Ack from P8-DSK-2"],
                   "UN-ACTION-CALLBACK", "action=reply");

        /* 4. Timed trigger: pending -> promoted to delivered */
        UNMutableNotificationContent *c2 = [[UNMutableNotificationContent alloc] init];
        [c2 setTitle:@"Timed Eden"];
        [c2 setBody:@"Fired after 0.4s"];
        UNTimeIntervalNotificationTrigger *tr =
            [UNTimeIntervalNotificationTrigger triggerWithTimeInterval:0.4 repeats:NO];
        UNNotificationRequest *r2 = [UNNotificationRequest requestWithIdentifier:@"p8-timer-1"
                                                                         content:c2
                                                                         trigger:tr];
        __block NSError *addErr2 = (NSError *)0x1;
        [center addNotificationRequest:r2 withCompletionHandler:^(NSError *error) {
            addErr2 = error;
        }];

        __block BOOL inPendingBefore = NO;
        [center getPendingNotificationRequestsWithCompletionHandler:^(NSArray *reqs) {
            for (UNNotificationRequest *rq in reqs) {
                if ([[rq identifier] isEqualToString:@"p8-timer-1"]) inPendingBefore = YES;
            }
        }];

        usleep(900000); /* 0.9s -> allow usernoted timer thread to promote */

        __block BOOL inPendingAfter = NO;
        [center getPendingNotificationRequestsWithCompletionHandler:^(NSArray *reqs) {
            for (UNNotificationRequest *rq in reqs) {
                if ([[rq identifier] isEqualToString:@"p8-timer-1"]) inPendingAfter = YES;
            }
        }];
        __block BOOL inDeliveredAfter = NO;
        [center getDeliveredNotificationsWithCompletionHandler:^(NSArray *notes) {
            for (UNNotification *n in notes) {
                if ([[[n request] identifier] isEqualToString:@"p8-timer-1"]) inDeliveredAfter = YES;
            }
        }];
        check_cond(addErr2 == nil && inPendingBefore && !inPendingAfter && inDeliveredAfter,
                   "UN-TIMER-PROMOTE", "pending_to_delivered=1");

        /* 5. Remove delivered notification */
        [center removeDeliveredNotificationsWithIdentifiers:[NSArray arrayWithObject:@"p8-imm-1"]];
        __block BOOL stillHasImm = NO;
        [center getDeliveredNotificationsWithCompletionHandler:^(NSArray *notes) {
            for (UNNotification *n in notes) {
                if ([[[n request] identifier] isEqualToString:@"p8-imm-1"]) stillHasImm = YES;
            }
        }];
        check_cond(!stillHasImm, "UN-REMOVE", "removed=p8-imm-1");

        /* 6. Do-Not-Disturb + notifyd com.edenos.focus.dnd key */
        int ntok = -1;
        uint64_t nstate = 99;
        notify_register_check("com.edenos.focus.dnd", &ntok);

        BOOL setOn = [UNUserNotificationCenter setDoNotDisturbEnabled:YES];
        BOOL readOn = [UNUserNotificationCenter isDoNotDisturbEnabled];
        if (ntok >= 0) notify_get_state(ntok, &nstate);
        uint64_t stateWhenOn = nstate;

        UNMutableNotificationContent *c3 = [[UNMutableNotificationContent alloc] init];
        [c3 setTitle:@"Suppressed Title"];
        [c3 setBody:@"Delivered while DND on"];
        UNNotificationRequest *r3 = [UNNotificationRequest requestWithIdentifier:@"p8-dnd-1"
                                                                         content:c3
                                                                         trigger:nil];
        [center addNotificationRequest:r3 withCompletionHandler:nil];
        __block BOOL dndPersisted = NO;
        [center getDeliveredNotificationsWithCompletionHandler:^(NSArray *notes) {
            for (UNNotification *n in notes) {
                if ([[[n request] identifier] isEqualToString:@"p8-dnd-1"]) dndPersisted = YES;
            }
        }];

        BOOL setOff = [UNUserNotificationCenter setDoNotDisturbEnabled:NO];
        BOOL readOff = [UNUserNotificationCenter isDoNotDisturbEnabled];
        if (ntok >= 0) notify_get_state(ntok, &nstate);
        uint64_t stateWhenOff = nstate;
        if (ntok >= 0) notify_cancel(ntok);

        check_cond(setOn && readOn && stateWhenOn == 1 && dndPersisted &&
                   setOff && !readOff && stateWhenOff == 0,
                   "UN-DND-NOTIFYD", "dnd_on=1 dnd_off=0 persisted=1");

        [center removeAllDeliveredNotifications];

        /* 7. Legacy Foundation NSUserNotification / NSUserNotificationCenter */
        NSUserNotificationCenter *legacy = [NSUserNotificationCenter defaultUserNotificationCenter];
        NSUserNotification *un = [[NSUserNotification alloc] init];
        [un setIdentifier:@"p8-nsun-1"];
        [un setTitle:@"Legacy Title"];
        [un setInformativeText:@"Legacy Body"];
        [legacy deliverNotification:un];

        NSArray *deliv = [legacy deliveredNotifications];
        BOOL foundLegacy = NO;
        for (NSUserNotification *item in deliv) {
            if ([[item identifier] isEqualToString:@"p8-nsun-1"] &&
                [[item title] isEqualToString:@"Legacy Title"]) {
                foundLegacy = YES;
            }
        }
        [legacy removeDeliveredNotification:un];
        NSArray *delivAfter = [legacy deliveredNotifications];
        BOOL removedLegacy = YES;
        for (NSUserNotification *item in delivAfter) {
            if ([[item identifier] isEqualToString:@"p8-nsun-1"]) removedLegacy = NO;
        }
        check_cond(foundLegacy && removedLegacy, "NSUSERNOTIFICATION-BRIDGE", "id=p8-nsun-1");

        /* 8. CFUserNotificationDisplayNotice (com.apple.UNCUserNotification) */
        SInt32 cfErr = CFUserNotificationDisplayNotice(
            1.0,
            kCFUserNotificationNoteAlertLevel,
            NULL, NULL, NULL,
            CFSTR("CF Notice Header"),
            CFSTR("CF Notice Message"),
            CFSTR("OK"));
        check_cond(cfErr == 0, "CFUSERNOTIFICATION-NOTICE", "rc=0");
    }
}

/* ============================================================================
 * Part 2: NSAccessibility Wire Constants + FREEDOM Trust Audit
 * ============================================================================ */

static void test_a11y_constants_and_trust(void) {
    @autoreleasepool {
        struct {
            NSString *val;
            const char *expected;
        } checks[] = {
            { NSAccessibilityApplicationRole, "AXApplication" },
            { NSAccessibilitySystemWideRole, "AXSystemWide" },
            { NSAccessibilityWindowRole, "AXWindow" },
            { NSAccessibilityButtonRole, "AXButton" },
            { NSAccessibilityTextFieldRole, "AXTextField" },
            { NSAccessibilityTextAreaRole, "AXTextArea" },
            { NSAccessibilityStaticTextRole, "AXStaticText" },
            { NSAccessibilityCheckBoxRole, "AXCheckBox" },
            { NSAccessibilityRadioButtonRole, "AXRadioButton" },
            { NSAccessibilitySliderRole, "AXSlider" },
            { NSAccessibilityScrollAreaRole, "AXScrollArea" },
            { NSAccessibilityTableRole, "AXTable" },
            { NSAccessibilityMenuBarRole, "AXMenuBar" },
            { NSAccessibilityMenuRole, "AXMenu" },
            { NSAccessibilityMenuItemRole, "AXMenuItem" },
            { NSAccessibilityStandardWindowSubrole, "AXStandardWindow" },
            { NSAccessibilityRoleAttribute, "AXRole" },
            { NSAccessibilitySubroleAttribute, "AXSubrole" },
            { NSAccessibilityRoleDescriptionAttribute, "AXRoleDescription" },
            { NSAccessibilityTitleAttribute, "AXTitle" },
            { NSAccessibilityValueAttribute, "AXValue" },
            { NSAccessibilityEnabledAttribute, "AXEnabled" },
            { NSAccessibilityFocusedAttribute, "AXFocused" },
            { NSAccessibilityParentAttribute, "AXParent" },
            { NSAccessibilityChildrenAttribute, "AXChildren" },
            { NSAccessibilityWindowsAttribute, "AXWindows" },
            { NSAccessibilityMainWindowAttribute, "AXMainWindow" },
            { NSAccessibilityFocusedWindowAttribute, "AXFocusedWindow" },
            { NSAccessibilityFocusedUIElementAttribute, "AXFocusedUIElement" },
            { NSAccessibilityPositionAttribute, "AXPosition" },
            { NSAccessibilitySizeAttribute, "AXSize" },
            { NSAccessibilityPressAction, "AXPress" },
            { NSAccessibilityConfirmAction, "AXConfirm" },
            { NSAccessibilityCancelAction, "AXCancel" },
            { NSAccessibilityRaiseAction, "AXRaise" },
            { NSAccessibilityValueChangedNotification, "AXValueChanged" },
            { NSAccessibilityFocusedUIElementChangedNotification, "AXFocusedUIElementChanged" },
            { NSAccessibilityFocusedWindowChangedNotification, "AXFocusedWindowChanged" },
            { NSAccessibilityMainWindowChangedNotification, "AXMainWindowChanged" },
            { NSAccessibilityWindowCreatedNotification, "AXWindowCreated" },
            { NSAccessibilityUIElementDestroyedNotification, "AXUIElementDestroyed" }
        };

        int bad = 0;
        int total = (int)(sizeof(checks) / sizeof(checks[0]));
        for (int i = 0; i < total; i++) {
            const char *got = checks[i].val ? [checks[i].val UTF8String] : "(null)";
            if (strcmp(got, checks[i].expected) != 0) {
                fprintf(stderr, "AXCONST mismatch[%d]: expected=%s got=%s\n", i, checks[i].expected, got);
                bad++;
            }
        }
        char detail[64];
        snprintf(detail, sizeof(detail), "checked=%d bad=%d", total, bad);
        check_cond(bad == 0, "AX-WIRE-CONSTANTS", detail);

        /* FREEDOM trust policy */
        Boolean apiOn = AXAPIEnabled();
        Boolean trusted = AXIsProcessTrusted();
        CFStringRef keys[1] = { kAXTrustedCheckOptionPrompt };
        CFBooleanRef vals[1] = { kCFBooleanTrue };
        CFDictionaryRef opts = CFDictionaryCreate(
            kCFAllocatorDefault, (const void **)keys, (const void **)vals, 1,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        Boolean trustedOpts = AXIsProcessTrustedWithOptions(opts);
        CFRelease(opts);

        check_cond(apiOn && trusted && trustedOpts, "AX-FREEDOM-TRUST", "api=1 trusted=1 opts=1");
    }
}

/* ============================================================================
 * Part 3: Cross-Process A11y Host (child process)
 * ============================================================================ */

@interface P8AXHostTarget : NSObject {
    NSString *_clickPath;
    int _clicks;
}
- (id)initWithClickPath:(NSString *)path;
- (void)buttonPressed:(id)sender;
@end

@implementation P8AXHostTarget
- (id)initWithClickPath:(NSString *)path {
    self = [super init];
    if (self) {
        _clickPath = [path copy];
        _clicks = 0;
    }
    return self;
}
- (void)buttonPressed:(id)sender {
    (void)sender;
    _clicks++;
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "clicks=%d\n", _clicks);
    int fd = open([_clickPath UTF8String], O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        if (n > 0) (void)write(fd, buf, (size_t)n);
        close(fd);
    }
}
@end

static volatile sig_atomic_t g_host_stop = 0;
static void host_sig_handler(int sig) { (void)sig; g_host_stop = 1; }

static int run_a11y_host(const char *readyPath, const char *clickPath) {
    signal(SIGTERM, host_sig_handler);
    signal(SIGINT, host_sig_handler);
    @autoreleasepool {
        [NSApplication sharedApplication];

        NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 420, 260)
                                                    styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                                      backing:NSBackingStoreBuffered
                                                        defer:YES];
        [win setTitle:@"P8-DSK-2 AX Window"];

        NSView *content = [win contentView];
        P8AXHostTarget *target = [[P8AXHostTarget alloc] initWithClickPath:[NSString stringWithUTF8String:clickPath]];

        NSButton *btn = [[NSButton alloc] initWithFrame:NSMakeRect(20, 20, 140, 36)];
        [btn setTitle:@"Click Me"];
        [btn setTarget:target];
        [btn setAction:@selector(buttonPressed:)];
        [content addSubview:btn];

        NSTextField *tf = [[NSTextField alloc] initWithFrame:NSMakeRect(20, 80, 260, 28)];
        [tf setEditable:YES];
        [tf setStringValue:@"Initial"];
        [content addSubview:tf];

        NSAccessibilityServerStart();
        NSAccessibilityServerMarkFocused();

        int fd = open(readyPath, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0) {
            char buf[32];
            int n = snprintf(buf, sizeof(buf), "%d\n", (int)getpid());
            if (n > 0) (void)write(fd, buf, (size_t)n);
            close(fd);
        }

        while (!g_host_stop) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        }
    }
    return 0;
}

/* ============================================================================
 * Part 4: Cross-Process A11y Inspector (parent process)
 * ============================================================================ */

static int g_obs_fired = 0;
static int g_obs_matched_val_changed = 0;
static void *g_obs_refcon_seen = NULL;

static void inspector_ax_callback(AXObserverRef observer, AXUIElementRef element,
                                  CFStringRef notification, void *refcon) {
    (void)observer;
    (void)element;
    g_obs_fired++;
    g_obs_refcon_seen = refcon;
    if (notification && CFEqual(notification, kAXValueChangedNotification)) {
        g_obs_matched_val_changed = 1;
    }
}

static AXUIElementRef find_by_role(AXUIElementRef root, CFStringRef wantedRole, int depth) {
    if (!root || depth > 8) return NULL;
    CFTypeRef role = NULL;
    if (AXUIElementCopyAttributeValue(root, kAXRoleAttribute, &role) == kAXErrorSuccess && role) {
        int match = (CFGetTypeID(role) == CFStringGetTypeID() && CFEqual(role, wantedRole));
        CFRelease(role);
        if (match) {
            CFRetain(root);
            return root;
        }
    }
    CFTypeRef children = NULL;
    if (AXUIElementCopyAttributeValue(root, kAXChildrenAttribute, &children) == kAXErrorSuccess && children) {
        if (CFGetTypeID(children) == CFArrayGetTypeID()) {
            CFIndex n = CFArrayGetCount((CFArrayRef)children);
            for (CFIndex i = 0; i < n; i++) {
                AXUIElementRef child = (AXUIElementRef)CFArrayGetValueAtIndex((CFArrayRef)children, i);
                AXUIElementRef hit = find_by_role(child, wantedRole, depth + 1);
                if (hit) {
                    CFRelease(children);
                    return hit;
                }
            }
        }
        CFRelease(children);
    }
    return NULL;
}

static void test_cross_process_a11y(const char *selfPath) {
    char readyPath[128], clickPath[128];
    snprintf(readyPath, sizeof(readyPath), "/tmp/p8dsk2-ax-ready-%d", (int)getpid());
    snprintf(clickPath, sizeof(clickPath), "/tmp/p8dsk2-ax-click-%d", (int)getpid());
    unlink(readyPath);
    unlink(clickPath);

    char *argv[] = { (char *)selfPath, (char *)"--a11y-host", readyPath, clickPath, NULL };
    pid_t hostPid = 0;
    int sp = posix_spawn(&hostPid, selfPath, NULL, NULL, argv, environ);
    if (sp != 0 || hostPid <= 0) {
        check_cond(0, "AX-HOST-SPAWN", "posix_spawn_failed");
        return;
    }

    /* Wait up to 5s for host ready file */
    int ready = 0;
    for (int i = 0; i < 100; i++) {
        struct stat st;
        if (stat(readyPath, &st) == 0 && st.st_size > 0) {
            ready = 1;
            break;
        }
        usleep(50000);
    }
    check_cond(ready, "AX-HOST-READY", ready ? "started=1" : "timeout");
    if (!ready) {
        kill(hostPid, SIGTERM);
        waitpid(hostPid, NULL, 0);
        return;
    }

    /* 1. SystemWide -> FocusedApplication -> PID matches hostPid */
    AXUIElementRef sysWide = AXUIElementCreateSystemWide();
    CFTypeRef sysRole = NULL;
    AXError err = AXUIElementCopyAttributeValue(sysWide, kAXRoleAttribute, &sysRole);
    int sysRoleOk = (err == kAXErrorSuccess && sysRole && CFEqual(sysRole, kAXSystemWideRole));
    if (sysRole) CFRelease(sysRole);

    CFTypeRef focusedApp = NULL;
    err = AXUIElementCopyAttributeValue(sysWide, kAXFocusedApplicationAttribute, &focusedApp);
    pid_t gotPid = 0;
    if (err == kAXErrorSuccess && focusedApp && CFGetTypeID(focusedApp) == AXUIElementGetTypeID()) {
        AXUIElementGetPid((AXUIElementRef)focusedApp, &gotPid);
    }
    check_cond(sysRoleOk && gotPid == hostPid, "AX-SYSWIDE-FOCUSED-APP",
               (gotPid == hostPid) ? "pid_match=1" : "pid_mismatch");

    if (!focusedApp || gotPid != hostPid) {
        if (focusedApp) CFRelease(focusedApp);
        CFRelease(sysWide);
        kill(hostPid, SIGTERM);
        waitpid(hostPid, NULL, 0);
        return;
    }

    /* 2. Walk App -> Windows -> Children -> AXButton & AXTextField */
    AXUIElementRef appElem = (AXUIElementRef)focusedApp;
    CFTypeRef wins = NULL;
    AXUIElementRef winElem = NULL;
    int winTitleOk = 0;
    if (AXUIElementCopyAttributeValue(appElem, kAXWindowsAttribute, &wins) == kAXErrorSuccess &&
        wins && CFGetTypeID(wins) == CFArrayGetTypeID() && CFArrayGetCount((CFArrayRef)wins) > 0) {
        winElem = (AXUIElementRef)CFRetain(CFArrayGetValueAtIndex((CFArrayRef)wins, 0));
        CFTypeRef wtitle = NULL;
        if (AXUIElementCopyAttributeValue(winElem, kAXTitleAttribute, &wtitle) == kAXErrorSuccess && wtitle) {
            winTitleOk = CFEqual(wtitle, CFSTR("P8-DSK-2 AX Window"));
            CFRelease(wtitle);
        }
    }
    if (wins) CFRelease(wins);

    AXUIElementRef btnElem = winElem ? find_by_role(winElem, kAXButtonRole, 0) : NULL;
    AXUIElementRef tfElem = winElem ? find_by_role(winElem, kAXTextFieldRole, 0) : NULL;

    int btnTitleOk = 0;
    int btnGeomOk = 0;
    if (btnElem) {
        CFTypeRef bt = NULL;
        if (AXUIElementCopyAttributeValue(btnElem, kAXTitleAttribute, &bt) == kAXErrorSuccess && bt) {
            btnTitleOk = CFEqual(bt, CFSTR("Click Me"));
            CFRelease(bt);
        }
        CFTypeRef posV = NULL, szV = NULL;
        if (AXUIElementCopyAttributeValue(btnElem, kAXPositionAttribute, &posV) == kAXErrorSuccess &&
            AXUIElementCopyAttributeValue(btnElem, kAXSizeAttribute, &szV) == kAXErrorSuccess &&
            posV && szV &&
            CFGetTypeID(posV) == AXValueGetTypeID() && CFGetTypeID(szV) == AXValueGetTypeID()) {
            struct { double x, y; } pt = {0, 0};
            struct { double w, h; } sz = {0, 0};
            if (AXValueGetValue((AXValueRef)posV, kAXValueCGPointType, &pt) &&
                AXValueGetValue((AXValueRef)szV, kAXValueCGSizeType, &sz) &&
                sz.w > 100.0 && sz.h > 20.0) {
                btnGeomOk = 1;
            }
        }
        if (posV) CFRelease(posV);
        if (szV) CFRelease(szV);
    }

    check_cond(winTitleOk && btnElem && btnTitleOk && btnGeomOk && tfElem,
               "AX-TREE-WALK-AND-VALUE", "window=1 button=1 geom=1 textfield=1");

    /* 3. Perform AXPress on button -> verify host target/action fired */
    int pressOk = 0;
    if (btnElem) {
        if (AXUIElementPerformAction(btnElem, kAXPressAction) == kAXErrorSuccess) {
            for (int i = 0; i < 40; i++) {
                struct stat st;
                if (stat(clickPath, &st) == 0 && st.st_size > 0) {
                    pressOk = 1;
                    break;
                }
                usleep(25000);
            }
        }
    }
    check_cond(pressOk, "AX-PERFORM-PRESS", "host_action_fired=1");

    /* 4. AXObserver + AXUIElementSetAttributeValue on NSTextField */
    int settableOk = 0;
    int setReadbackOk = 0;
    int obsOk = 0;
    if (tfElem) {
        Boolean isSettable = false;
        if (AXUIElementIsAttributeSettable(tfElem, kAXValueAttribute, &isSettable) == kAXErrorSuccess && isSettable) {
            settableOk = 1;
        }

        AXObserverRef obs = NULL;
        void *magicRefcon = (void *)0x50384158ULL;
        if (AXObserverCreate(hostPid, inspector_ax_callback, &obs) == kAXErrorSuccess && obs) {
            CFRunLoopSourceRef src = AXObserverGetRunLoopSource(obs);
            CFRunLoopAddSource(CFRunLoopGetCurrent(), src, kCFRunLoopDefaultMode);
            if (AXObserverAddNotification(obs, tfElem, kAXValueChangedNotification, magicRefcon) == kAXErrorSuccess) {
                if (AXUIElementSetAttributeValue(tfElem, kAXValueAttribute, CFSTR("Updated by AX")) == kAXErrorSuccess) {
                    CFTypeRef nv = NULL;
                    if (AXUIElementCopyAttributeValue(tfElem, kAXValueAttribute, &nv) == kAXErrorSuccess && nv) {
                        setReadbackOk = CFEqual(nv, CFSTR("Updated by AX"));
                        CFRelease(nv);
                    }
                }
                /* Pump runloop up to 1.0s for AXObserver callback */
                for (int i = 0; i < 20 && !g_obs_fired; i++) {
                    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
                }
                obsOk = (g_obs_fired > 0 && g_obs_matched_val_changed && g_obs_refcon_seen == magicRefcon);
                AXObserverRemoveNotification(obs, tfElem, kAXValueChangedNotification);
            }
            CFRunLoopRemoveSource(CFRunLoopGetCurrent(), src, kCFRunLoopDefaultMode);
            CFRelease(obs);
        }
    }
    check_cond(settableOk && setReadbackOk && obsOk,
               "AX-SET-VALUE-AND-OBSERVER", "settable=1 readback=1 observer=1");

    if (tfElem) CFRelease(tfElem);
    if (btnElem) CFRelease(btnElem);
    if (winElem) CFRelease(winElem);
    CFRelease(appElem);
    CFRelease(sysWide);

    kill(hostPid, SIGTERM);
    waitpid(hostPid, NULL, 0);
    unlink(readyPath);
    unlink(clickPath);
}

int main(int argc, char **argv) {
    if (argc >= 4 && strcmp(argv[1], "--a11y-host") == 0) {
        return run_a11y_host(argv[2], argv[3]);
    }

    test_notifications();
    test_a11y_constants_and_trust();
    test_cross_process_a11y(argv[0]);

    printf("P8DSK2-PROBE-SUMMARY fails=%d\n", g_fails);
    fflush(stdout);
    return (g_fails == 0) ? 0 : 1;
}
