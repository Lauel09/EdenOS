// SPDX-License-Identifier: MPL-2.0
// main.m -- Entry point for VisualShowcase.app (P7-VF5)

#import <Cocoa/Cocoa.h>
#import "VSAppController.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static VSSectionIndex parse_section(const char *s) {
    if (!s) return VSSectionOverview;
    if (strcasecmp(s, "typography") == 0) return VSSectionTypography;
    if (strcasecmp(s, "materials") == 0)  return VSSectionMaterials;
    if (strcasecmp(s, "controls") == 0)   return VSSectionControls;
    if (strcasecmp(s, "symbols") == 0)    return VSSectionSymbols;
    return VSSectionOverview;
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        BOOL darkMode = NO;
        BOOL switchLive = NO;
        BOOL headless = NO;
        double dwell = 3.0;
        VSSectionIndex section = VSSectionOverview;

        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
                const char *m = argv[++i];
                darkMode = (strcasecmp(m, "dark") == 0);
            } else if (strncmp(argv[i], "--mode=", 7) == 0) {
                darkMode = (strcasecmp(argv[i] + 7, "dark") == 0);
            } else if (strcmp(argv[i], "--switch-live") == 0) {
                switchLive = YES;
            } else if (strcmp(argv[i], "--headless") == 0) {
                headless = YES;
            } else if (strcmp(argv[i], "--dwell") == 0 && i + 1 < argc) {
                dwell = atof(argv[++i]);
                if (dwell < 0.2) dwell = 0.2;
            } else if (strcmp(argv[i], "--tab") == 0 && i + 1 < argc) {
                section = parse_section(argv[++i]);
            }
        }

        [NSApplication sharedApplication];
        VSAppController *controller = [[VSAppController alloc] init];
        controller.initialDarkMode = darkMode;
        controller.switchLive = switchLive;
        controller.headless = headless;
        controller.dwellSeconds = dwell;
        controller.initialSection = section;

        if (headless) {
            BOOL ok = [controller runGlyphAndSymbolSelfCheck];
            printf("VS_APPEARANCE=%s\n", darkMode ? "dark" : "light");
            printf("VS_SHOWCASE_READY\n");
            fflush(stdout);
            return ok ? 0 : 1;
        }

        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp setDelegate:controller];
        [NSApp run];
    }
    return 0;
}
