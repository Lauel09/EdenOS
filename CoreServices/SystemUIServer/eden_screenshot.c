/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * eden_screenshot.c -- Standalone CLI trigger for headless lossless PNG capture (#509).
 *
 * Usage:
 *   eden-screenshot [output.png]   Capture live display to output.png (or Desktop + USB)
 *   eden-screenshot --notify       Trigger SystemUIServer capture via notify_post()
 */

#include "SUIScreenshot.h"

#include <limits.h>
#include <notify.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "--notify") == 0) {
        uint32_t st = notify_post(SUI_SCREENSHOT_NOTIFY_NAME);
        if (st != NOTIFY_STATUS_OK) {
            fprintf(stderr, "EDEN-SCREENSHOT: notify_post failed (%u)\n", st);
            return 1;
        }
        fprintf(stdout, "EDEN-SCREENSHOT: posted %s\n", SUI_SCREENSHOT_NOTIFY_NAME);
        return 0;
    }

    uint32_t w = 0, h = 0, bpr = 0;
    uint8_t *bgra = NULL;
    uint64_t nonblack = 0;
    if (SUIScreenshotCaptureDisplay(&w, &h, &bpr, &bgra, &nonblack) != 0 || bgra == NULL) {
        fprintf(stderr, "EDEN-SCREENSHOT: capture failed\n");
        return 1;
    }

    size_t png_bytes = 0;
    if (argc >= 2 && argv[1][0] != '\0') {
        if (SUIScreenshotWriteBGRAAsPNG(argv[1], bgra, bpr, w, h, &png_bytes) != 0) {
            fprintf(stderr, "EDEN-SCREENSHOT: failed writing %s\n", argv[1]);
            free(bgra);
            return 1;
        }
        fprintf(stdout,
                "EDEN-SCREENSHOT: ok path=%s w=%u h=%u bytes=%zu nonblack=%llu\n",
                argv[1], w, h, png_bytes, (unsigned long long)nonblack);
        free(bgra);
        return 0;
    }

    char desktop_path[PATH_MAX];
    char usb_path[PATH_MAX];
    if (SUIScreenshotSaveToDesktopAndUSB(bgra, bpr, w, h, NULL, "/Volumes", NULL, desktop_path,
                                         sizeof(desktop_path), usb_path, sizeof(usb_path),
                                         &png_bytes) != 0) {
        fprintf(stderr, "EDEN-SCREENSHOT: save failed\n");
        free(bgra);
        return 1;
    }
    fprintf(stdout,
            "EDEN-SCREENSHOT: ok desktop=%s usb=%s w=%u h=%u bytes=%zu nonblack=%llu\n",
            desktop_path, usb_path[0] ? usb_path : "(none)", w, h, png_bytes,
            (unsigned long long)nonblack);
    free(bgra);
    return 0;
}
