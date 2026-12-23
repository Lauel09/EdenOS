// SPDX-License-Identifier: MPL-2.0
// p2_live49_window_cursor_probe.m -- Host Cocoa window & cursor aspect-ratio probe
// for P2-LIVE-46 / P2-LIVE-49.
//
// Build modes:
//   1. Dylib (DYLD_INSERT_LIBRARIES into QEMU Cocoa launcher):
//      clang -shared -fobjc-arc -framework Cocoa -framework QuartzCore \
//            -o libp2_live49_probe.dylib p2_live49_window_cursor_probe.m
//      Logs samples to $EDEN_WINDOW_CURSOR_PROBE_LOG (or $QPROBE).
//   2. Host CLI checker / self-test (-DEDEN_PROBE_MAIN):
//      clang -DEDEN_PROBE_MAIN -fobjc-arc -framework Cocoa -framework QuartzCore \
//            -o p2_live49_probe_tool p2_live49_window_cursor_probe.m
//      Subcommands:
//        --check-gui
//        --verify-log <file> [--min-w <W>] [--min-h <H>]
//        --self-test

#import <Cocoa/Cocoa.h>
#import <CoreGraphics/CoreGraphics.h>
#import <QuartzCore/QuartzCore.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef EDEN_PROBE_MAIN

static const char *probe_log_path(void) {
    const char *p = getenv("EDEN_WINDOW_CURSOR_PROBE_LOG");
    if (p == NULL || p[0] == '\0') {
        p = getenv("QPROBE");
    }
    return (p != NULL && p[0] != '\0') ? p : NULL;
}

__attribute__((constructor)) static void p2_live49_probe_init(void) {
    if (probe_log_path() == NULL) {
        return;
    }
    dispatch_async(dispatch_get_main_queue(), ^{
        [NSTimer
            scheduledTimerWithTimeInterval:1.0
                                   repeats:YES
                                     block:^(__unused NSTimer *timer) {
                                         const char *path = probe_log_path();
                                         if (path == NULL) {
                                             return;
                                         }
                                         FILE *f = fopen(path, "a");
                                         if (f == NULL) {
                                             return;
                                         }
                                         for (NSWindow *w in NSApp.windows) {
                                             NSView *v = w.contentView;
                                             if (v == nil ||
                                                 ![NSStringFromClass(v.class)
                                                     isEqualToString:@"QemuCocoaView"]) {
                                                 continue;
                                             }
                                             for (CALayer *c in v.layer.sublayers) {
                                                 if (c.bounds.size.width != 64.0) {
                                                     continue;
                                                 }
                                                 CGRect r = [c convertRect:c.bounds
                                                                   toLayer:v.superview.layer];
                                                 double ratio = (r.size.height > 0.0)
                                                                    ? (r.size.width / r.size.height)
                                                                    : 0.0;
                                                 const char *minFilter =
                                                     c.minificationFilter != nil
                                                         ? c.minificationFilter.UTF8String
                                                         : "none";
                                                 fprintf(f,
                                                         "content %.0fx%.0f bounds %.0fx%.0f "
                                                         "cursor %.2fx%.2f pt "
                                                         "ratio %.3f hidden %d min=%s mask=%lx\n",
                                                         v.frame.size.width, v.frame.size.height,
                                                         v.bounds.size.width, v.bounds.size.height,
                                                         r.size.width, r.size.height, ratio,
                                                         c.hidden ? 1 : 0, minFilter,
                                                         (unsigned long)w.styleMask);
                                             }
                                         }
                                         fflush(f);
                                         fclose(f);
                                     }];
    });
}

#else

typedef struct {
    double content_w;
    double content_h;
    double bounds_w;
    double bounds_h;
    double cursor_w;
    double cursor_h;
    double ratio;
    int hidden;
} ProbeSample;

static int parse_probe_line(const char *line, ProbeSample *out) {
    char min_filter[64];
    unsigned long mask = 0;
    int n = sscanf(
        line,
        "content %lfx%lf bounds %lfx%lf cursor %lfx%lf pt ratio %lf hidden %d min=%63s mask=%lx",
        &out->content_w, &out->content_h, &out->bounds_w, &out->bounds_h, &out->cursor_w,
        &out->cursor_h, &out->ratio, &out->hidden, min_filter, &mask);
    return (n >= 8) ? 1 : 0;
}

static int validate_sample(const ProbeSample *s, double min_w, double min_h, char *err,
                           size_t err_sz) {
    if (s->content_w <= 320.0 || s->content_h <= 200.0) {
        snprintf(err, err_sz, "window collapsed to zoom-to-fit size %.0fx%.0f pt", s->content_w,
                 s->content_h);
        return 0;
    }
    if (s->content_w + 0.5 < min_w || s->content_h + 0.5 < min_h) {
        snprintf(err, err_sz, "window %.0fx%.0f pt smaller than expected %.0fx%.0f pt",
                 s->content_w, s->content_h, min_w, min_h);
        return 0;
    }
    if (s->bounds_w > 0.0 && s->bounds_h > 0.0) {
        double sx = s->bounds_w / s->content_w;
        double sy = s->bounds_h / s->content_h;
        if (fabs(sx - sy) > 0.05) {
            snprintf(err, err_sz, "anisotropic content scaling sx=%.3f sy=%.3f", sx, sy);
            return 0;
        }
    }
    if (s->hidden != 0) {
        snprintf(err, err_sz, "cursor layer hidden (%d)", s->hidden);
        return 0;
    }
    if (s->cursor_w <= 0.0 || s->cursor_h <= 0.0 || fabs(s->ratio - 1.0) > 0.05) {
        snprintf(err, err_sz, "distorted cursor %.2fx%.2f pt (ratio=%.3f, expected ~1.000)",
                 s->cursor_w, s->cursor_h, s->ratio);
        return 0;
    }
    return 1;
}

static int verify_log_file(const char *path, double min_w, double min_h, int verbose) {
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        if (verbose) {
            fprintf(stderr, "probe-verify: cannot open %s\n", path);
        }
        return 1;
    }
    char line[512];
    int total = 0;
    int bad = 0;
    char err[256];
    while (fgets(line, sizeof(line), f) != NULL) {
        ProbeSample s;
        if (!parse_probe_line(line, &s)) {
            continue;
        }
        total++;
        if (!validate_sample(&s, min_w, min_h, err, sizeof(err))) {
            bad++;
            if (verbose && bad <= 5) {
                fprintf(stderr, "probe-verify FAIL (sample %d): %s\n", total, err);
            }
        }
    }
    fclose(f);
    if (total == 0) {
        if (verbose) {
            fprintf(stderr, "probe-verify FAIL: zero cursor samples in %s\n", path);
        }
        return 1;
    }
    if (bad > 0) {
        return 1;
    }
    if (verbose) {
        printf("probe-verify PASS: %d sample(s) valid (unscaled, cursor ratio ~1.000)\n", total);
    }
    return 0;
}

static int cmd_check_gui(void) {
    @autoreleasepool {
        CGDirectDisplayID did = CGMainDisplayID();
        if (did == 0) {
            printf("NO_GUI_SESSION (CGMainDisplayID=0)\n");
            return 1;
        }
        NSScreen *screen = [NSScreen mainScreen];
        if (screen == nil) {
            printf("NO_GUI_SESSION (NSScreen.mainScreen=nil)\n");
            return 1;
        }
        NSRect vis = screen.visibleFrame;
        CGFloat scale = screen.backingScaleFactor;
        printf("GUI_SESSION_OK visible=%.0fx%.0f scale=%.1f\n", vis.size.width, vis.size.height,
               scale);
        return 0;
    }
}

static int cmd_self_test(void) {
    ProbeSample s;
    char err[256];

    // Broken case 1: QEMU zoom-to-fit=on opens at 320x200 pt with distorted cursor.
    const char *broken_tiny = "content 320x200 bounds 2560x1600 cursor 11.40x8.00 pt ratio 1.425 "
                              "hidden 0 min=linear mask=f\n";
    if (!parse_probe_line(broken_tiny, &s) || validate_sample(&s, 640.0, 480.0, err, sizeof(err))) {
        fprintf(stderr, "SELF-TEST FAIL: broken zoom-to-fit 320x200 sample was not rejected\n");
        return 1;
    }
    printf("CHECK probe-catches-zoom-to-fit-320x200: PASS (%s)\n", err);

    // Broken case 2: Resized zoom-to-fit window with squashed cursor aspect ratio.
    const char *broken_ratio = "content 1280x800 bounds 2560x1600 cursor 26.50x33.10 pt ratio "
                               "0.801 hidden 0 min=linear mask=f\n";
    if (!parse_probe_line(broken_ratio, &s) ||
        validate_sample(&s, 640.0, 480.0, err, sizeof(err))) {
        fprintf(stderr, "SELF-TEST FAIL: distorted cursor ratio sample was not rejected\n");
        return 1;
    }
    printf("CHECK probe-catches-distorted-cursor: PASS (%s)\n", err);

    // Passing case: Unscaled 1280x800 pt (2560x1600 px @ 2x) with 1.000 cursor aspect ratio.
    const char *good_unscaled = "content 1280x800 bounds 2560x1600 cursor 32.00x32.00 pt ratio "
                                "1.000 hidden 0 min=linear mask=7\n";
    if (!parse_probe_line(good_unscaled, &s) ||
        !validate_sample(&s, 640.0, 480.0, err, sizeof(err))) {
        fprintf(stderr, "SELF-TEST FAIL: valid unscaled sample rejected: %s\n", err);
        return 1;
    }
    printf("CHECK probe-accepts-unscaled-1.000: PASS\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(
            stderr,
            "Usage: %s --check-gui | --self-test | --verify-log <file> [--min-w W] [--min-h H]\n",
            argv[0]);
        return 2;
    }
    if (strcmp(argv[1], "--check-gui") == 0) {
        return cmd_check_gui();
    }
    if (strcmp(argv[1], "--self-test") == 0) {
        return cmd_self_test();
    }
    if (strcmp(argv[1], "--verify-log") == 0 && argc >= 3) {
        const char *path = argv[2];
        double min_w = 640.0;
        double min_h = 480.0;
        for (int i = 3; i + 1 < argc; i += 2) {
            if (strcmp(argv[i], "--min-w") == 0) {
                min_w = atof(argv[i + 1]);
            } else if (strcmp(argv[i], "--min-h") == 0) {
                min_h = atof(argv[i + 1]);
            }
        }
        return verify_log_file(path, min_w, min_h, 1);
    }
    fprintf(stderr, "Unknown arguments\n");
    return 2;
}

#endif
