// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// nscolor_control_tint_test.m
// Found by ticket APP-VLC-11.
// Differential macOS / EdenOS parity test for APPKIT-NSCOLOR-CONTROL-TINT:
//   - NSControlTint constants (NSDefaultControlTint, NSBlueControlTint,
//     NSGraphiteControlTint, NSClearControlTint)
//   - +[NSColor currentControlTint]
//   - +[NSColor colorForControlTint:] across all valid tints + out-of-range fallback

#import <AppKit/AppKit.h>
#import <math.h>
#import <stdio.h>

static int g_fails = 0;

static void check_int(const char *key, long actual, long expected) {
    printf("CHECK %s: %ld\n", key, actual);
    if (actual != expected) {
        printf("FAIL: %s expected=%ld actual=%ld\n", key, expected, actual);
        g_fails++;
    }
}

static void check_str(const char *key, NSString *actual, NSString *expected) {
    const char *act = actual ? [actual UTF8String] : "(null)";
    const char *exp = expected ? [expected UTF8String] : "(null)";
    printf("CHECK %s: %s\n", key, act);
    if (!actual || !expected || ![actual isEqualToString:expected]) {
        printf("FAIL: %s expected=%s actual=%s\n", key, exp, act);
        g_fails++;
    }
}

static void check_color(const char *prefix, NSColor *c, NSString *expectedName, double expR,
                        double expG, double expB, double expA) {
    char key[128];

    snprintf(key, sizeof(key), "%s_nonnil", prefix);
    check_int(key, c != nil ? 1 : 0, 1);
    if (!c) {
        return;
    }

    snprintf(key, sizeof(key), "%s_is_nscolor", prefix);
    check_int(key, [c isKindOfClass:[NSColor class]] ? 1 : 0, 1);

    snprintf(key, sizeof(key), "%s_type", prefix);
    check_int(key, (long)[c type], (long)NSColorTypeCatalog);

    if ([c type] == NSColorTypeCatalog) {
        snprintf(key, sizeof(key), "%s_catalog", prefix);
        check_str(key, [c catalogNameComponent], @"System");

        snprintf(key, sizeof(key), "%s_name", prefix);
        check_str(key, [c colorNameComponent], expectedName);
    }

    NSColor *srgb = [c colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    snprintf(key, sizeof(key), "%s_srgb_nonnil", prefix);
    check_int(key, srgb != nil ? 1 : 0, 1);
    if (!srgb) {
        return;
    }

    CGFloat r = -1, g = -1, b = -1, a = -1;
    [srgb getRed:&r green:&g blue:&b alpha:&a];

    /* Round to 8-bit sRGB channels (0..255) for exact host/guest parity. */
    long r255 = lround((double)r * 255.0);
    long g255 = lround((double)g * 255.0);
    long b255 = lround((double)b * 255.0);
    long a255 = lround((double)a * 255.0);

    long er255 = lround(expR * 255.0);
    long eg255 = lround(expG * 255.0);
    long eb255 = lround(expB * 255.0);
    long ea255 = lround(expA * 255.0);

    snprintf(key, sizeof(key), "%s_rgba255", prefix);
    printf("CHECK %s: %ld,%ld,%ld,%ld\n", key, r255, g255, b255, a255);
    if (labs(r255 - er255) > 1 || labs(g255 - eg255) > 1 || labs(b255 - eb255) > 1 ||
        labs(a255 - ea255) > 1) {
        printf("FAIL: %s expected=%ld,%ld,%ld,%ld actual=%ld,%ld,%ld,%ld\n", key, er255, eg255,
               eb255, ea255, r255, g255, b255, a255);
        g_fails++;
    }
}

int main(void) {
    @autoreleasepool {
        /* 1. Verify SDK enum constants */
        check_int("const_default", (long)NSDefaultControlTint, 0);
        check_int("const_blue", (long)NSBlueControlTint, 1);
        check_int("const_graphite", (long)NSGraphiteControlTint, 6);
        check_int("const_clear", (long)NSClearControlTint, 7);

        /* 2. Verify notification constant */
        check_str("notif_control_tint", NSControlTintDidChangeNotification,
                  @"NSControlTintDidChangeNotification");

        /* 3. Verify selector availability */
        BOOL hasCurrent = [NSColor respondsToSelector:@selector(currentControlTint)];
        BOOL hasColorFor = [NSColor respondsToSelector:@selector(colorForControlTint:)];
        check_int("responds_currentControlTint", hasCurrent ? 1 : 0, 1);
        check_int("responds_colorForControlTint", hasColorFor ? 1 : 0, 1);

        NSControlTint current = NSBlueControlTint;
        if (hasCurrent) {
            current = [NSColor currentControlTint];
            BOOL validTint = (current == NSBlueControlTint || current == NSGraphiteControlTint);
            check_int("currentControlTint_valid", validTint ? 1 : 0, 1);
        }

        if (hasColorFor) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
            NSColor *cDefault = [NSColor colorForControlTint:NSDefaultControlTint];
            NSColor *cBlue = [NSColor colorForControlTint:NSBlueControlTint];
            NSColor *cGraphite = [NSColor colorForControlTint:NSGraphiteControlTint];
            NSColor *cClear = [NSColor colorForControlTint:NSClearControlTint];
            NSColor *cInvalid2 = [NSColor colorForControlTint:(NSControlTint)2];
            NSColor *cInvalid99 = [NSColor colorForControlTint:(NSControlTint)99];
#pragma clang diagnostic pop

            /* +colorForControlTint:NSDefaultControlTint must follow the current
             * accent tint rather than hardcoding blue. */
            NSColor *expectedDefault = (current == NSGraphiteControlTint) ? cGraphite : cBlue;
            check_int("tint_default_follows_current", [cDefault isEqual:expectedDefault] ? 1 : 0,
                      1);
            check_int("tint_default_name_matches_current",
                      [(current == NSGraphiteControlTint ? @"graphiteControlTintColor"
                                                         : @"blueControlTintColor")
                          isEqualToString:[cDefault colorNameComponent] ?: @""]
                          ? 1
                          : 0,
                      1);
            check_color("tint_blue", cBlue, @"blueControlTintColor", 155.0 / 255.0, 193.0 / 255.0,
                        232.0 / 255.0, 1.0);
            check_color("tint_graphite", cGraphite, @"graphiteControlTintColor", 186.0 / 255.0,
                        193.0 / 255.0, 204.0 / 255.0, 1.0);
            check_color("tint_clear", cClear, @"clearControlTintColor", 209.0 / 255.0,
                        209.0 / 255.0, 209.0 / 255.0, 1.0);
            check_color("tint_invalid_2", cInvalid2, @"clearControlTintColor", 209.0 / 255.0,
                        209.0 / 255.0, 209.0 / 255.0, 1.0);
            check_color("tint_invalid_99", cInvalid99, @"clearControlTintColor", 209.0 / 255.0,
                        209.0 / 255.0, 209.0 / 255.0, 1.0);

            /* Equality invariants */
            check_int("default_equals_current_tint", [cDefault isEqual:expectedDefault] ? 1 : 0, 1);
            check_int("invalid2_equals_clear", [cInvalid2 isEqual:cClear] ? 1 : 0, 1);
            check_int("invalid99_equals_clear", [cInvalid99 isEqual:cClear] ? 1 : 0, 1);
        }

        printf("FAILS=%d\n", g_fails);
        printf("APPKIT-NSCOLOR-CONTROL-TINT-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
