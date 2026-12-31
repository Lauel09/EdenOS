/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * eden_boot_splash.h -- Minimal Apple-style graphical UEFI boot splash
 * (native 1:1 HD veined EdenOS fig-leaf logo + ultra-thin pill loading bar
 * + pre-rasterized thin-font boot-options UI) for x86_64 and arm64 EFI stubs.
 *
 * Freestanding: no libc dependencies; writes directly to the 32-bpp linear
 * GOP framebuffer (BGRX / RGBX — monochrome grayscale values are identical
 * in both channel orders).
 */

#ifndef EDEN_BOOT_SPLASH_H
#define EDEN_BOOT_SPLASH_H

#include "eden_boot_logo.h"

typedef struct {
    UINT8 Blue;
    UINT8 Green;
    UINT8 Red;
    UINT8 Reserved;
} EDEN_GOP_BLT_PIXEL;

typedef EFI_STATUS (EFIAPI *EDEN_GOP_BLT_FN)(
    void *This,
    EDEN_GOP_BLT_PIXEL *BltBuffer,
    UINT32 BltOperation,
    UINTN SourceX,
    UINTN SourceY,
    UINTN DestinationX,
    UINTN DestinationY,
    UINTN Width,
    UINTN Height,
    UINTN Delta);

typedef struct {
    UINT64 fb_base;
    UINT32 fb_pitch;
    UINT32 fb_w;
    UINT32 fb_h;
    UINT32 logo_x;
    UINT32 logo_y;
    UINT32 bar_x;
    UINT32 bar_y;
    UINT32 bar_w;
    UINT32 bar_h;
    void *gop;
    EDEN_GOP_BLT_FN gop_blt;
    int active;
} eden_splash_t;

static inline void eden_splash_set_gop(eden_splash_t *s, void *gop, EDEN_GOP_BLT_FN blt)
{
    if (!s) return;
    s->gop = gop;
    s->gop_blt = blt;
}

static inline UINT32 eden_splash_gray(UINT8 v)
{
    return ((UINT32)v << 16) | ((UINT32)v << 8) | (UINT32)v;
}

static void eden_splash_fill_rect(const eden_splash_t *s, UINT32 x, UINT32 y,
                                  UINT32 w, UINT32 h, UINT8 gray)
{
    volatile UINT32 *fb;
    UINT32 px, row, col;
    UINT64 px64;
    if (!s || !s->active || !s->fb_base) return;
    if (x >= s->fb_w || y >= s->fb_h) return;
    if (x + w > s->fb_w) w = s->fb_w - x;
    if (y + h > s->fb_h) h = s->fb_h - y;
    if (w == 0 || h == 0) return;

    /* Prefer UEFI GOP Blt(EfiBltVideoFill=0) for large clears: on bare-metal
     * laptops where the linear framebuffer is mapped UC, firmware Blt is
     * orders of magnitude faster than millions of 32-bit MMIO stores. */
    if (s->gop && s->gop_blt && (UINT64)w * (UINT64)h >= 16384ULL) {
        EDEN_GOP_BLT_PIXEL fill;
        fill.Blue = gray;
        fill.Green = gray;
        fill.Red = gray;
        fill.Reserved = 0;
        if (!EFI_ERROR(s->gop_blt(s->gop, &fill, 0 /* EfiBltVideoFill */,
                                  0, 0, x, y, w, h, 0))) {
            return;
        }
    }

    fb = (volatile UINT32 *)(UINTN)s->fb_base;
    px = eden_splash_gray(gray);
    px64 = ((UINT64)px << 32) | (UINT64)px;
    for (row = 0; row < h; row++) {
        volatile UINT32 *dst = fb + (UINTN)(y + row) * (UINTN)s->fb_pitch + x;
        col = 0;
        if ((((UINTN)dst) & 7u) != 0 && col < w) {
            dst[col++] = px;
        }
        while (col + 2u <= w) {
            *(volatile UINT64 *)(dst + col) = px64;
            col += 2u;
        }
        if (col < w) {
            dst[col] = px;
        }
    }
}

static void eden_splash_draw_pill(const eden_splash_t *s, UINT32 x, UINT32 y,
                                  UINT32 w, UINT32 h, UINT8 gray)
{
    volatile UINT32 *fb;
    UINT32 px, row, col, r;
    if (!s || !s->active || !s->fb_base || w == 0 || h == 0) return;
    fb = (volatile UINT32 *)(UINTN)s->fb_base;
    px = eden_splash_gray(gray);
    r = h / 2;
    for (row = 0; row < h; row++) {
        UINT32 inset = 0;
        if (r > 0) {
            int dy = (int)row - (int)r;
            if (dy < 0) dy = -dy;
            if (h <= 4 && (row == 0 || row == h - 1)) {
                inset = 1;
            } else if ((UINT32)dy >= r) {
                inset = r;
            } else {
                UINT32 r2 = r * r;
                UINT32 dy2 = (UINT32)(dy * dy);
                UINT32 dx = 0;
                while ((dx + 1) * (dx + 1) <= r2 - dy2) dx++;
                inset = (r > dx) ? (r - dx) : 0;
            }
        }
        if (y + row >= s->fb_h) break;
        for (col = inset; col + inset < w; col++) {
            if (x + col < s->fb_w) {
                fb[(UINTN)(y + row) * (UINTN)s->fb_pitch + (x + col)] = px;
            }
        }
    }
}

/* Blit an RLE-encoded 8-bit grayscale alpha sprite 1:1 with smooth blending
 * over a solid grayscale background (bg_gray -> fg_gray). */
static void eden_splash_blit_rle(const eden_splash_t *s, UINT32 dx, UINT32 dy,
                                 const unsigned char *rle, UINT32 rle_len,
                                 UINT32 sw, UINT32 sh,
                                 UINT8 fg_gray, UINT8 bg_gray)
{
    volatile UINT32 *fb;
    UINT32 idx = 0, pos = 0, total;
    if (!s || !s->active || !s->fb_base || !rle) return;
    fb = (volatile UINT32 *)(UINTN)s->fb_base;
    total = sw * sh;

    while (idx + 1 < rle_len && pos < total) {
        UINT32 run = rle[idx++];
        UINT8 a = rle[idx++];
        if (a == 0) {
            pos += run;
            continue;
        }
        UINT8 out_g = (UINT8)(((UINT32)bg_gray * (255u - (UINT32)a) +
                               (UINT32)fg_gray * (UINT32)a + 127u) / 255u);
        UINT32 px = eden_splash_gray(out_g);
        while (run-- > 0 && pos < total) {
            UINT32 lx = pos % sw;
            UINT32 ly = pos / sw;
            if (dx + lx < s->fb_w && dy + ly < s->fb_h) {
                fb[(UINTN)(dy + ly) * (UINTN)s->fb_pitch + (dx + lx)] = px;
            }
            pos++;
        }
    }
}

static void eden_splash_blit_centered(const eden_splash_t *s, UINT32 dy,
                                      const unsigned char *rle, UINT32 rle_len,
                                      UINT32 sw, UINT32 sh,
                                      UINT8 fg_gray, UINT8 bg_gray)
{
    UINT32 dx;
    if (!s || !s->active) return;
    dx = (s->fb_w > sw) ? ((s->fb_w - sw) / 2) : 0;
    eden_splash_blit_rle(s, dx, dy, rle, rle_len, sw, sh, fg_gray, bg_gray);
}

static void eden_splash_progress(const eden_splash_t *s, UINT32 pct)
{
    UINT32 fill_w;
    if (!s || !s->active) return;
    if (pct > 100) pct = 100;
    eden_splash_draw_pill(s, s->bar_x, s->bar_y, s->bar_w, s->bar_h, 0x34);
    fill_w = (s->bar_w * pct) / 100;
    if (fill_w >= s->bar_h) {
        eden_splash_draw_pill(s, s->bar_x, s->bar_y, fill_w, s->bar_h, 0xEE);
    } else if (fill_w > 0) {
        eden_splash_draw_pill(s, s->bar_x, s->bar_y, s->bar_h, s->bar_h, 0xEE);
    }
}

static void eden_splash_clear_hint(const eden_splash_t *s)
{
    UINT32 y0;
    if (!s || !s->active) return;
    y0 = (s->fb_h > 64) ? (s->fb_h - 64) : 0;
    eden_splash_fill_rect(s, 0, y0, s->fb_w, s->fb_h - y0, 0x00);
}

static void eden_splash_begin(eden_splash_t *s, UINT64 fb_base, UINT32 pitch,
                              UINT32 w, UINT32 h, int show_hint)
{
    if (!s) return;
    s->active = 0;
    if (!fb_base || w < 320 || h < 240 || pitch < w) return;

    s->fb_base = fb_base;
    s->fb_pitch = pitch;
    s->fb_w = w;
    s->fb_h = h;
    s->logo_x = (w > EDEN_BOOT_LOGO_W) ? ((w - EDEN_BOOT_LOGO_W) / 2) : 0;
    s->logo_y = (h * 44 / 100 > EDEN_BOOT_LOGO_H / 2)
                    ? (h * 44 / 100 - EDEN_BOOT_LOGO_H / 2)
                    : 24;

    /* Apple-style ultra-thin progress bar: 4 px tall, ~20% width (220..380 px). */
    s->bar_w = (w * 20) / 100;
    if (s->bar_w < 220) s->bar_w = 220;
    if (s->bar_w > 380) s->bar_w = 380;
    if (s->bar_w > w - 64) s->bar_w = w - 64;
    s->bar_h = 4;
    s->bar_x = (w - s->bar_w) / 2;
    s->bar_y = s->logo_y + EDEN_BOOT_LOGO_H + 78;
    if (s->bar_y + 72 >= h) s->bar_y = h - 72;
    s->active = 1;

    eden_splash_fill_rect(s, 0, 0, w, h, 0x00);
    eden_splash_blit_rle(s, s->logo_x, s->logo_y, gEDEN_BOOT_LOGORLE,
                         EDEN_BOOT_LOGO_RLE_LEN, EDEN_BOOT_LOGO_W, EDEN_BOOT_LOGO_H,
                         0xFF, 0x00);
    eden_splash_progress(s, 4);

    if (show_hint) {
        UINT32 hy = (h > 46) ? (h - 46) : (h - 24);
        eden_splash_blit_centered(s, hy, gEDEN_TXT_HINTRLE, EDEN_TXT_HINT_RLE_LEN,
                                  EDEN_TXT_HINT_W, EDEN_TXT_HINT_H, 0x78, 0x00);
    }
}

static void eden_splash_draw_menu(const eden_splash_t *s, int selected)
{
    UINT32 y0, pill_w, pill_h, pill_x, row0_y, row1_y, footer_y;
    if (!s || !s->active) return;

    y0 = s->logo_y + EDEN_BOOT_LOGO_H + 36;
    if (y0 < s->fb_h) {
        eden_splash_fill_rect(s, 0, y0, s->fb_w, s->fb_h - y0, 0x00);
    }

    eden_splash_blit_centered(s, y0, gEDEN_TXT_TITLERLE, EDEN_TXT_TITLE_RLE_LEN,
                              EDEN_TXT_TITLE_W, EDEN_TXT_TITLE_H, 0x90, 0x00);

    pill_w = 228;
    if (pill_w > s->fb_w - 40) pill_w = s->fb_w - 40;
    pill_h = 30;
    pill_x = (s->fb_w - pill_w) / 2;
    row0_y = y0 + 34;
    row1_y = row0_y + 38;

    if (selected == 0) {
        eden_splash_draw_pill(s, pill_x, row0_y, pill_w, pill_h, 0x24);
    } else {
        eden_splash_draw_pill(s, pill_x, row1_y, pill_w, pill_h, 0x24);
    }

    eden_splash_blit_centered(s, row0_y + (pill_h - EDEN_TXT_NORMAL_H) / 2,
                              gEDEN_TXT_NORMALRLE, EDEN_TXT_NORMAL_RLE_LEN,
                              EDEN_TXT_NORMAL_W, EDEN_TXT_NORMAL_H,
                              selected == 0 ? 0xFF : 0x84,
                              selected == 0 ? 0x24 : 0x00);

    eden_splash_blit_centered(s, row1_y + (pill_h - EDEN_TXT_DEBUG_H) / 2,
                              gEDEN_TXT_DEBUGRLE, EDEN_TXT_DEBUG_RLE_LEN,
                              EDEN_TXT_DEBUG_W, EDEN_TXT_DEBUG_H,
                              selected == 1 ? 0xFF : 0x84,
                              selected == 1 ? 0x24 : 0x00);

    footer_y = (s->fb_h > 46) ? (s->fb_h - 46) : (s->fb_h - 24);
    eden_splash_blit_centered(s, footer_y, gEDEN_TXT_MENU_HINTRLE, EDEN_TXT_MENU_HINT_RLE_LEN,
                              EDEN_TXT_MENU_HINT_W, EDEN_TXT_MENU_HINT_H, 0x68, 0x00);
}

static void eden_splash_restore_bar(const eden_splash_t *s, UINT32 pct)
{
    UINT32 y0;
    if (!s || !s->active) return;
    y0 = s->logo_y + EDEN_BOOT_LOGO_H + 24;
    if (y0 < s->fb_h) {
        eden_splash_fill_rect(s, 0, y0, s->fb_w, s->fb_h - y0, 0x00);
    }
    eden_splash_progress(s, pct);
}

#endif /* EDEN_BOOT_SPLASH_H */
