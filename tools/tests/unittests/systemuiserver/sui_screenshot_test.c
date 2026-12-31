/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * sui_screenshot_test.c -- Host ASan/UBSan unit tests for lossless screenshot
 * helpers, PNG round-trip fidelity, Desktop/USB mirroring, and Cmd+Shift+S (#509).
 */

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

#define SUI_SCREENSHOT_HOST_ONLY 1
#include "../../../../CoreServices/SystemUIServer/SUIScreenshot.h"
#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"

static int g_checks = 0;
static int g_fails = 0;

static void check_cond(int cond, const char *label) {
    g_checks++;
    if (!cond) {
        g_fails++;
        fprintf(stderr, "FAIL: %s\n", label);
    }
}

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint8_t *read_entire_file(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp)
        return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long sz = ftell(fp);
    if (sz < 0 || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return NULL;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) {
        fclose(fp);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    if (got != (size_t)sz) {
        free(buf);
        return NULL;
    }
    *out_len = (size_t)sz;
    return buf;
}

static int verify_png_and_pixels(const uint8_t *png, size_t png_len, uint32_t expect_w,
                                 uint32_t expect_h, uint8_t expect_ctype,
                                 const uint8_t *expect_rgb, size_t expect_bpr) {
    static const uint8_t kSig[8] = {0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au};
    if (!png || png_len < 8u + 25u + 12u + 12u)
        return 0;
    if (memcmp(png, kSig, 8) != 0)
        return 0;

    size_t off = 8;
    int saw_ihdr = 0, saw_idat = 0, saw_iend = 0;
    uint8_t *idat = NULL;
    size_t idat_len = 0;

    while (off + 12u <= png_len) {
        uint32_t clen = read_be32(png + off);
        if (off + 12u + clen > png_len) {
            free(idat);
            return 0;
        }
        const uint8_t *tag = png + off + 4;
        const uint8_t *data = png + off + 8;
        uint32_t file_crc = read_be32(png + off + 8 + clen);
        uLong calc_crc = crc32(0L, Z_NULL, 0);
        calc_crc = crc32(calc_crc, tag, 4u + clen);
        if ((uint32_t)calc_crc != file_crc) {
            free(idat);
            return 0;
        }

        if (memcmp(tag, "IHDR", 4) == 0) {
            if (clen != 13u || read_be32(data) != expect_w || read_be32(data + 4) != expect_h ||
                data[8] != 8u || data[9] != expect_ctype || data[10] != 0u || data[11] != 0u ||
                data[12] != 0u) {
                free(idat);
                return 0;
            }
            saw_ihdr = 1;
        } else if (memcmp(tag, "IDAT", 4) == 0) {
            uint8_t *grown = (uint8_t *)realloc(idat, idat_len + clen);
            if (!grown) {
                free(idat);
                return 0;
            }
            idat = grown;
            memcpy(idat + idat_len, data, clen);
            idat_len += clen;
            saw_idat = 1;
        } else if (memcmp(tag, "IEND", 4) == 0) {
            if (clen != 0u) {
                free(idat);
                return 0;
            }
            saw_iend = 1;
            off += 12u;
            break;
        }
        off += 12u + clen;
    }

    if (!saw_ihdr || !saw_idat || !saw_iend || off != png_len) {
        free(idat);
        return 0;
    }

    size_t bpp = (expect_ctype == 6u) ? 4u : 3u;
    size_t row_bytes = (size_t)expect_w * bpp;
    uLongf raw_len = (uLongf)((size_t)expect_h * (row_bytes + 1u));
    uint8_t *raw = (uint8_t *)malloc((size_t)raw_len);
    if (!raw) {
        free(idat);
        return 0;
    }
    int zrc = uncompress((Bytef *)raw, &raw_len, (const Bytef *)idat, (uLong)idat_len);
    free(idat);
    if (zrc != Z_OK || raw_len != (uLongf)((size_t)expect_h * (row_bytes + 1u))) {
        free(raw);
        return 0;
    }

    int ok = 1;
    for (uint32_t y = 0; y < expect_h; y++) {
        const uint8_t *row = raw + (size_t)y * (row_bytes + 1u);
        if (row[0] != 0u) {
            ok = 0;
            break;
        }
        if (memcmp(row + 1, expect_rgb + (size_t)y * expect_bpr, row_bytes) != 0) {
            ok = 0;
            break;
        }
    }
    free(raw);
    return ok;
}

static void test_filename_and_paths(void) {
    struct tm t;
    memset(&t, 0, sizeof(t));
    t.tm_year = 126; /* 2026 */
    t.tm_mon = 11;   /* Dec */
    t.tm_mday = 31;
    t.tm_hour = 9;
    t.tm_min = 5;
    t.tm_sec = 7;

    char buf[256];
    check_cond(SUIScreenshotFormatFilename(&t, 0, buf, sizeof(buf)) == 0, "format filename rc");
    check_cond(strcmp(buf, "Screenshot 2026-12-31 at 09.05.07.png") == 0,
               "format filename exact");

    check_cond(SUIScreenshotFormatFilename(&t, 2, buf, sizeof(buf)) == 0,
               "format filename suffix rc");
    check_cond(strcmp(buf, "Screenshot 2026-12-31 at 09.05.07-2.png") == 0,
               "format filename suffix exact");

    check_cond(SUIScreenshotBuildDesktopPath("/Users/alice/", &t, 0, buf, sizeof(buf)) == 0,
               "desktop path rc");
    check_cond(
        strcmp(buf, "/Users/alice/Desktop/Screenshot 2026-12-31 at 09.05.07.png") == 0,
        "desktop path trimmed trailing slash");

    check_cond(SUIScreenshotFormatFilename(NULL, 0, buf, sizeof(buf)) == -1,
               "format filename rejects NULL");
    check_cond(SUIScreenshotFormatFilename(&t, 0, buf, 10) == -1,
               "format filename rejects tiny buffer");
}

static void test_bgra_conversion_and_png_roundtrip(void) {
    /* 4x3 image with padded BGRA stride (24 bytes/row instead of 16). */
    const uint32_t w = 4, h = 3;
    const size_t bgra_bpr = 24;
    uint8_t bgra[24 * 3];
    memset(bgra, 0xAA, sizeof(bgra));

    uint8_t expect_rgb[4 * 3 * 3];
    uint8_t expect_rgba[4 * 3 * 4];
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint8_t r = (uint8_t)(20u * x + 10u * y);
            uint8_t g = (uint8_t)(100u + 15u * x);
            uint8_t b = (uint8_t)(250u - 30u * x - 20u * y);
            uint8_t a = (uint8_t)(y == 1 ? 0x00u : 0x80u);
            uint8_t *p = bgra + (size_t)y * bgra_bpr + (size_t)x * 4u;
            p[0] = b;
            p[1] = g;
            p[2] = r;
            p[3] = a;

            uint8_t *prgb = expect_rgb + (size_t)y * (w * 3u) + (size_t)x * 3u;
            prgb[0] = r;
            prgb[1] = g;
            prgb[2] = b;

            uint8_t *prgba = expect_rgba + (size_t)y * (w * 4u) + (size_t)x * 4u;
            prgba[0] = r;
            prgba[1] = g;
            prgba[2] = b;
            prgba[3] = 0xFFu;
        }
    }

    uint8_t rgb[4 * 3 * 3];
    uint8_t rgba[4 * 3 * 4];
    check_cond(SUIScreenshotBGRAtoRGB(bgra, bgra_bpr, w, h, rgb, w * 3u) == 0,
               "BGRA->RGB rc");
    check_cond(memcmp(rgb, expect_rgb, sizeof(expect_rgb)) == 0,
               "BGRA->RGB exact no R/B swap and ignores stride padding");

    check_cond(SUIScreenshotBGRAtoRGBA(bgra, bgra_bpr, w, h, 1, rgba, w * 4u) == 0,
               "BGRA->RGBA opaque rc");
    check_cond(memcmp(rgba, expect_rgba, sizeof(expect_rgba)) == 0,
               "BGRA->RGBA opaque exact");

    uint8_t *png_rgb = NULL;
    size_t png_rgb_len = 0;
    check_cond(SUIScreenshotEncodePNGToMemory(rgb, w * 3u, w, h, 3u, &png_rgb, &png_rgb_len) == 0,
               "encode RGB PNG rc");
    check_cond(verify_png_and_pixels(png_rgb, png_rgb_len, w, h, 2u, expect_rgb, w * 3u),
               "RGB PNG signature + CRCs + lossless pixel round-trip");
    free(png_rgb);

    uint8_t *png_rgba = NULL;
    size_t png_rgba_len = 0;
    check_cond(
        SUIScreenshotEncodePNGToMemory(rgba, w * 4u, w, h, 4u, &png_rgba, &png_rgba_len) == 0,
        "encode RGBA PNG rc");
    check_cond(verify_png_and_pixels(png_rgba, png_rgba_len, w, h, 6u, expect_rgba, w * 4u),
               "RGBA PNG signature + CRCs + lossless pixel round-trip");
    free(png_rgba);
}

static void test_desktop_and_usb_mirror(void) {
    char root[] = "/tmp/sui_ss_test_XXXXXX";
    check_cond(mkdtemp(root) != NULL, "mkdtemp root");

    char home[PATH_MAX], vols[PATH_MAX], usb[PATH_MAX], usb_alt[PATH_MAX];
    snprintf(home, sizeof(home), "%s/home", root);
    snprintf(vols, sizeof(vols), "%s/Volumes", root);
    snprintf(usb, sizeof(usb), "%s/RAVYNUSB", vols);
    snprintf(usb_alt, sizeof(usb_alt), "%s/my-ravynusb-ext", vols);

    char found[PATH_MAX];
    check_cond(SUIScreenshotFindUSBDir(vols, found, sizeof(found)) == -1,
               "find USB returns -1 when Volumes missing");

    check_cond(SUIScreenshotEnsureDir(usb_alt) == 0, "create alt USB dir");
    check_cond(SUIScreenshotFindUSBDir(vols, found, sizeof(found)) == 0,
               "find USB matches case-insensitive RAVYNUSB");
    char expect_alt[PATH_MAX];
    snprintf(expect_alt, sizeof(expect_alt), "%s/Screenshots", usb_alt);
    check_cond(strcmp(found, expect_alt) == 0, "find USB alt path exact");

    check_cond(SUIScreenshotEnsureDir(usb) == 0, "create preferred RAVYNUSB dir");
    check_cond(SUIScreenshotFindUSBDir(vols, found, sizeof(found)) == 0,
               "find USB matches preferred RAVYNUSB");
    char expect_pref[PATH_MAX];
    snprintf(expect_pref, sizeof(expect_pref), "%s/Screenshots", usb);
    check_cond(strcmp(found, expect_pref) == 0, "find USB prefers exact RAVYNUSB");

    const uint32_t w = 3, h = 2;
    uint8_t bgra[3 * 2 * 4];
    uint8_t expect_rgb[3 * 2 * 3];
    for (uint32_t i = 0; i < w * h; i++) {
        uint8_t r = (uint8_t)(255u - i * 30u);
        uint8_t g = (uint8_t)(i * 40u);
        uint8_t b = (uint8_t)(80u + i * 15u);
        bgra[i * 4 + 0] = b;
        bgra[i * 4 + 1] = g;
        bgra[i * 4 + 2] = r;
        bgra[i * 4 + 3] = 255u;
        expect_rgb[i * 3 + 0] = r;
        expect_rgb[i * 3 + 1] = g;
        expect_rgb[i * 3 + 2] = b;
    }

    struct tm t;
    memset(&t, 0, sizeof(t));
    t.tm_year = 126;
    t.tm_mon = 0;
    t.tm_mday = 15;
    t.tm_hour = 14;
    t.tm_min = 30;
    t.tm_sec = 0;

    char dpath1[PATH_MAX], upath1[PATH_MAX];
    size_t bytes1 = 0;
    check_cond(SUIScreenshotSaveToDesktopAndUSB(bgra, w * 4u, w, h, home, vols, &t, dpath1,
                                                sizeof(dpath1), upath1, sizeof(upath1),
                                                &bytes1) == 0,
               "save desktop+USB #1 rc");
    check_cond(strstr(dpath1, "/Desktop/Screenshot 2026-01-15 at 14.30.00.png") != NULL,
               "desktop path #1");
    check_cond(strstr(upath1, "/RAVYNUSB/Screenshots/Screenshot 2026-01-15 at 14.30.00.png") !=
                   NULL,
               "USB mirror path #1");

    size_t dlen = 0, ulen = 0;
    uint8_t *dbuf = read_entire_file(dpath1, &dlen);
    uint8_t *ubuf = read_entire_file(upath1, &ulen);
    check_cond(dbuf != NULL && ubuf != NULL && dlen == bytes1 && ulen == bytes1 &&
                   memcmp(dbuf, ubuf, dlen) == 0,
               "desktop and USB PNG bytes identical");
    check_cond(verify_png_and_pixels(dbuf, dlen, w, h, 2u, expect_rgb, w * 3u),
               "saved desktop PNG lossless pixel match");
    free(dbuf);
    free(ubuf);

    /* Second capture at same timestamp must pick -1.png instead of overwriting. */
    char dpath2[PATH_MAX], upath2[PATH_MAX];
    size_t bytes2 = 0;
    check_cond(SUIScreenshotSaveToDesktopAndUSB(bgra, w * 4u, w, h, home, vols, &t, dpath2,
                                                sizeof(dpath2), upath2, sizeof(upath2),
                                                &bytes2) == 0,
               "save desktop+USB #2 collision rc");
    check_cond(strstr(dpath2, "14.30.00-1.png") != NULL, "desktop collision suffix -1");
    check_cond(strstr(upath2, "14.30.00-1.png") != NULL, "USB collision suffix -1");

    /* Cleanup temp tree. */
    char cmd[PATH_MAX + 32];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", root);
    (void)system(cmd);
}

static void test_cmd_shift_s_hotkey(void) {
    sls_switcher_state_t st;
    memset(&st, 0, sizeof(st));
    int consumed = 0;

    /* Cmd + S (without Shift) must NOT trigger screenshot. */
    (void)sls_switcher_handle_key(&st, 0xE3u, 1, 0, 2, &consumed); /* Left Cmd down */
    sls_switcher_key_action_t act = sls_switcher_handle_key(&st, 0x16u, 1, 0, 2, &consumed);
    check_cond(act == SLS_SW_ACT_NONE && consumed == 0, "Cmd+S does not trigger screenshot");

    /* Cmd + Shift + S MUST trigger SLS_SW_ACT_SCREENSHOT and consume key-down + key-up. */
    (void)sls_switcher_handle_key(&st, 0xE1u, 1, 0, 2, &consumed); /* Left Shift down */
    act = sls_switcher_handle_key(&st, 0x16u, 1, 0, 2, &consumed);
    check_cond(act == SLS_SW_ACT_SCREENSHOT && consumed == 1,
               "Cmd+Shift+S triggers SLS_SW_ACT_SCREENSHOT");

    act = sls_switcher_handle_key(&st, 0x16u, 0, 0, 2, &consumed);
    check_cond(act == SLS_SW_ACT_SWALLOW && consumed == 1,
               "Cmd+Shift+S swallows matching S key-up");

    /* Ctrl + Cmd + Shift + S must NOT trigger screenshot. */
    (void)sls_switcher_handle_key(&st, 0xE0u, 1, 0, 2, &consumed);
    act = sls_switcher_handle_key(&st, 0x16u, 1, 0, 2, &consumed);
    check_cond(act == SLS_SW_ACT_NONE && consumed == 0,
               "Ctrl+Cmd+Shift+S does not trigger screenshot");
    (void)sls_switcher_handle_key(&st, 0xE0u, 0, 0, 2, &consumed);

    /* Shield active blocks Cmd+Shift+S. */
    act = sls_switcher_handle_key(&st, 0x16u, 1, 1, 2, &consumed);
    check_cond(act == SLS_SW_ACT_SHIELD_BLOCKED && consumed == 1,
               "shield blocks Cmd+Shift+S");

    /* Shield active still lets Cmd+S (no shift) pass through. */
    (void)sls_switcher_handle_key(&st, 0xE1u, 0, 1, 2, &consumed); /* Shift up */
    act = sls_switcher_handle_key(&st, 0x16u, 1, 1, 2, &consumed);
    check_cond(act == SLS_SW_ACT_NONE && consumed == 0,
               "shield does not block plain Cmd+S");
}

int main(void) {
    test_filename_and_paths();
    test_bgra_conversion_and_png_roundtrip();
    test_desktop_and_usb_mirror();
    test_cmd_shift_s_hotkey();
    printf("sui_screenshot_test: %d checks, %d failures\n", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
