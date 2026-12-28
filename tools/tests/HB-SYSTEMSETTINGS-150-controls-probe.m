/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * HB-SYSTEMSETTINGS-150-controls-probe.m -- cross-process accessibility audit
 * of the System Settings Users & Login pane running as a non-root desktop user.
 * Checks that the two privileged controls are exposed as disabled, have visible
 * explanatory captions, and that invoking the password button opens no sheet. */

#import <Foundation/Foundation.h>
#import <ApplicationServices/ApplicationServices.h>
#import <HIServices/HIServices.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    int button_found;
    int button_enabled;
    AXUIElementRef button;
    int switch_found;
    int switch_enabled;
    int captions;
    int disabled_groups;
} ControlWalk;

static int ax_size(AXUIElementRef node, double *out_w, double *out_h) {
    CFTypeRef value = NULL;
    if (AXUIElementCopyAttributeValue(node, kAXSizeAttribute, &value) != kAXErrorSuccess ||
        !value || CFGetTypeID(value) != AXValueGetTypeID()) {
        if (value) CFRelease(value);
        return 0;
    }
    CGSize size = CGSizeZero;
    int ok = AXValueGetValue((AXValueRef)value, kAXValueCGSizeType, &size);
    CFRelease(value);
    if (ok && out_w && out_h) {
        *out_w = size.width;
        *out_h = size.height;
    }
    return ok;
}

static int cf_bool(CFTypeRef value) {
    if (!value) return -1;
    if (CFGetTypeID(value) == CFBooleanGetTypeID())
        return CFBooleanGetValue((CFBooleanRef)value) ? 1 : 0;
    if (CFGetTypeID(value) == CFNumberGetTypeID()) {
        int b = 0;
        CFNumberGetValue((CFNumberRef)value, kCFNumberIntType, &b);
        return b ? 1 : 0;
    }
    return -1;
}

static NSString *cf_string(CFTypeRef value) {
    if (!value) return nil;
    if (CFGetTypeID(value) == CFStringGetTypeID())
        return (__bridge NSString *)value;
    return nil;
}

static void walk_controls(AXUIElementRef node, ControlWalk *state, int depth) {
    if (!node || depth > 40) return;
    CFTypeRef role = NULL, title = NULL, value = NULL, enabled = NULL;
    AXUIElementCopyAttributeValue(node, kAXRoleAttribute, &role);
    AXUIElementCopyAttributeValue(node, kAXTitleAttribute, &title);
    AXUIElementCopyAttributeValue(node, kAXValueAttribute, &value);
    AXUIElementCopyAttributeValue(node, kAXEnabledAttribute, &enabled);
    NSString *roleStr = cf_string(role);
    NSString *titleStr = cf_string(title);
    NSString *valueStr = cf_string(value);
    int en = cf_bool(enabled);

    if ([roleStr isEqualToString:@"AXButton"] &&
        [titleStr isEqualToString:@"Change Password..."]) {
        state->button_found++;
        state->button_enabled = en;
        if (!state->button) state->button = (AXUIElementRef)CFRetain(node);
    } else if ([roleStr isEqualToString:@"AXGroup"] && en == 0) {
        state->disabled_groups++;
        double w = 0.0, h = 0.0;
        if (ax_size(node, &w, &h) && w >= 28.0 && w <= 60.0 && h >= 16.0 && h <= 32.0) {
            /* The auto-login switch is the small NSControl-backed group. */
            state->switch_found++;
            state->switch_enabled = en;
        }
    }
    if ([roleStr isEqualToString:@"AXStaticText"] && valueStr &&
        [valueStr rangeOfString:@"administrator privileges"].location != NSNotFound) {
        state->captions++;
    }

    CFTypeRef children = NULL;
    if (AXUIElementCopyAttributeValue(node, kAXChildrenAttribute, &children) == kAXErrorSuccess &&
        children && CFGetTypeID(children) == CFArrayGetTypeID()) {
        CFIndex n = CFArrayGetCount((CFArrayRef)children);
        for (CFIndex i = 0; i < n; i++) {
            AXUIElementRef child = (AXUIElementRef)CFArrayGetValueAtIndex((CFArrayRef)children, i);
            walk_controls(child, state, depth + 1);
        }
    }
    if (role) CFRelease(role);
    if (title) CFRelease(title);
    if (value) CFRelease(value);
    if (enabled) CFRelease(enabled);
    if (children) CFRelease(children);
}

static int window_count(AXUIElementRef app, int *change_password_windows) {
    int count = 0;
    if (change_password_windows) *change_password_windows = 0;
    CFTypeRef wins = NULL;
    if (AXUIElementCopyAttributeValue(app, kAXWindowsAttribute, &wins) != kAXErrorSuccess ||
        !wins || CFGetTypeID(wins) != CFArrayGetTypeID()) {
        if (wins) CFRelease(wins);
        return -1;
    }
    CFIndex n = CFArrayGetCount((CFArrayRef)wins);
    count = (int)n;
    for (CFIndex i = 0; i < n; i++) {
        AXUIElementRef win = (AXUIElementRef)CFArrayGetValueAtIndex((CFArrayRef)wins, i);
        CFTypeRef title = NULL;
        if (AXUIElementCopyAttributeValue(win, kAXTitleAttribute, &title) == kAXErrorSuccess &&
            title) {
            NSString *s = cf_string(title);
            if ([s isEqualToString:@"Change Password"] && change_password_windows)
                (*change_password_windows)++;
            CFRelease(title);
        }
    }
    CFRelease(wins);
    return count;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 2) {
            fprintf(stderr, "usage: %s <system-settings-pid>\n", argv[0]);
            return 2;
        }
        pid_t pid = (pid_t)atoi(argv[1]);
        if (pid <= 0) {
            fprintf(stderr, "invalid pid: %s\n", argv[1]);
            return 2;
        }
        AXUIElementRef app = AXUIElementCreateApplication(pid);
        if (!app) return 2;
        AXUIElementSetMessagingTimeout(app, 3.0f);

        ControlWalk state;
        memset(&state, 0, sizeof(state));
        /* Wait for the Users page controls to appear in the accessibility tree. */
        for (int attempt = 0; attempt < 50; attempt++) {
            memset(&state, 0, sizeof(state));
            walk_controls(app, &state, 0);
            if (state.button_found && state.switch_found && state.captions >= 2)
                break;
            if (state.button) {
                CFRelease(state.button);
                state.button = NULL;
            }
            usleep(200000);
        }

        int wins_before_changed = 0, wins_before = window_count(app, &wins_before_changed);
        int press_ok = 1;
        if (state.button) {
            if (AXUIElementPerformAction(state.button, kAXPressAction) == kAXErrorSuccess) {
                usleep(400000);
                int changed = 0;
                int wins_after = window_count(app, &changed);
                if (wins_after != wins_before || changed > 0 || wins_after < 0)
                    press_ok = 0;
            } else {
                press_ok = 0;
            }
            CFRelease(state.button);
        }

        int button_ok = (state.button_found == 1 && state.button_enabled == 0);
        int switch_ok = (state.switch_found == 1 && state.switch_enabled == 0);
        int caption_ok = (state.captions >= 2);
        int pass = button_ok && switch_ok && caption_ok && press_ok;
        printf("HB150-PROBE button_found=%d button_enabled=%d switch_found=%d "
               "switch_enabled=%d disabled_groups=%d captions=%d press_safe=%d\n",
               state.button_found, state.button_enabled, state.switch_found,
               state.switch_enabled, state.disabled_groups, state.captions, press_ok);
        printf("HB150-PROBE: %s\n", pass ? "PASS" : "FAIL");
        fflush(stdout);
        CFRelease(app);
        return pass ? 0 : 1;
    }
}
