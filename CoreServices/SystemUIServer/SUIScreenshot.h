/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SUIScreenshot.h -- Lossless PNG screenshot capture and Desktop/USB mirror helpers (#509).
 */

#ifndef SUI_SCREENSHOT_H
#define SUI_SCREENSHOT_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SUI_SCREENSHOT_NOTIFY_NAME       "org.edenos.screenshot.capture"
#define SUI_SCREENSHOT_SAVED_NOTIFY_NAME "org.edenos.screenshot.saved"

/* Pure path, pixel-conversion, and lossless PNG helpers (host unit-testable). */
int SUIScreenshotFormatFilename(const struct tm *tm_info, int suffix, char *out, size_t out_sz);
int SUIScreenshotBuildDesktopPath(const char *home_dir, const struct tm *tm_info, int suffix,
                                  char *out, size_t out_sz);
int SUIScreenshotFindUSBDir(const char *volumes_root, char *out, size_t out_sz);
int SUIScreenshotEnsureDir(const char *path);

/* Stride-aware BGRA8888 -> RGB24 (3 Bpp) or RGBA32 (4 Bpp) conversion. */
int SUIScreenshotBGRAtoRGB(const uint8_t *bgra, size_t bpr, uint32_t w, uint32_t h,
                           uint8_t *out_rgb, size_t out_bpr);
int SUIScreenshotBGRAtoRGBA(const uint8_t *bgra, size_t bpr, uint32_t w, uint32_t h,
                            int force_opaque_alpha, uint8_t *out_rgba, size_t out_bpr);

/* Encode 8-bit RGB (bytes_per_pixel=3) or RGBA (bytes_per_pixel=4) to lossless PNG. */
int SUIScreenshotEncodePNGToMemory(const uint8_t *pixels, size_t bpr, uint32_t w, uint32_t h,
                                   uint32_t bytes_per_pixel, uint8_t **out_buf, size_t *out_len);
int SUIScreenshotWriteBufferAtomic(const char *path, const uint8_t *buf, size_t len);
int SUIScreenshotWriteBGRAAsPNG(const char *path, const uint8_t *bgra, size_t bpr, uint32_t w,
                                uint32_t h, size_t *out_bytes);

/* Save BGRA framebuffer to <home_dir>/Desktop/Screenshot YYYY-MM-DD at HH.MM.SS.png
 * (handling collisions) and mirror identically to a writable USB volume under
 * <volumes_root>/{EDENUSB,EDENDATA,*EDENUSB*}/Screenshots/ if mounted.
 * On live EdenOS, also posts SUI_SCREENSHOT_SAVED_NOTIFY_NAME so eden-laptop-log
 * can safely mount EDENUSB, mirror the PNG, fsync, and immediately unmount. */
int SUIScreenshotSaveToDesktopAndUSB(const uint8_t *bgra, size_t bpr, uint32_t w, uint32_t h,
                                     const char *home_dir, const char *volumes_root,
                                     const struct tm *tm_info, char *out_desktop_path,
                                     size_t desktop_sz, char *out_usb_path, size_t usb_sz,
                                     size_t *out_bytes);

#ifndef SUI_SCREENSHOT_HOST_ONLY
/* Live SkyLightServer display capture via CA_MSG_CAPTURE_CLIENT + IOSurfaceLookup.
 * Caller owns *out_bgra and frees it with free(). */
int SUIScreenshotCaptureDisplay(uint32_t *out_w, uint32_t *out_h, uint32_t *out_bpr,
                                uint8_t **out_bgra, uint64_t *out_nonblack_pixels);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SUI_SCREENSHOT_H */
