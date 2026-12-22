/* SPDX-License-Identifier: MPL-2.0
 * Host ASan/UBSan unit test for Alacritty P2 desktop defects:
 *   - P2-LIVE-22: HiDPI-scaled Alacritty surface crop (1x=32/0, 2x=64/0)
 *   - P2-LIVE-1:  Optical cap-height titlebar baseline centering (1x=26px, 2x=52px)
 *   - P2-LIVE-15: zsh built-in termcap entry for TERM=alacritty & clear-screen (cl)
 */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "CARenderServerCore.h"

/* Include zsh's built-in termcap implementation directly to verify tgetent/tgetstr
 * for TERM=alacritty and TERM=alacritty-direct without relying on host ncurses. */
#include "../../../../BSD/usr.bin/zsh/eden/termcap.c"

static void test_alacritty_surface_crop(void) {
    int32_t top = -1, bot = -1;

    /* 1x standard display: 32pt -> 32px top crop, 0px bottom crop */
    ca_alacritty_surface_crop(1, 600, "Alacritty", 1.0f, &top, &bot);
    assert(top == 32);
    assert(bot == 0);

    /* 2x Retina display: 32pt -> 64px top crop, 0px bottom crop */
    ca_alacritty_surface_crop(1, 1200, "Alacritty", 2.0f, &top, &bot);
    assert(top == 64);
    assert(bot == 0);

    /* Case-insensitive substring match for dynamic shell window titles */
    ca_alacritty_surface_crop(1, 1000, "root@localhost - alacritty", 2.0f, &top, &bot);
    assert(top == 64);
    assert(bot == 0);

    /* Non-Alacritty titled windows must not be cropped */
    ca_alacritty_surface_crop(1, 1200, "Filer", 2.0f, &top, &bot);
    assert(top == 0);
    assert(bot == 0);

    /* Untitled windows and tiny windows below min height must not be cropped */
    ca_alacritty_surface_crop(0, 1200, "Alacritty", 2.0f, &top, &bot);
    assert(top == 0);
    assert(bot == 0);

    ca_alacritty_surface_crop(1, 160, "Alacritty", 2.0f, &top, &bot);
    assert(top == 0);
    assert(bot == 0);
}

static void test_chrome_text_baseline(void) {
    /* 1x titlebar (26px) with Inter-SemiBold 13pt metrics (Quartz bottom-up) */
    double y1 = ca_chrome_text_baseline_y(26.0, 12.59, 3.14, 9.46);
    assert(fabs(y1 - 8.27) < 0.02);
    assert(y1 >= 3.14 + 0.5);
    assert(y1 + 12.59 <= 26.0 - 0.5);
    assert(fabs((y1 + 9.46 * 0.5) - 13.0) < 0.02);

    /* 2x Retina titlebar (52px) with Inter-SemiBold 26pt metrics */
    double y2 = ca_chrome_text_baseline_y(52.0, 25.19, 6.27, 18.92);
    assert(fabs(y2 - 16.54) < 0.02);
    assert(y2 >= 6.27 + 0.5);
    assert(y2 + 25.19 <= 52.0 - 0.5);
    assert(fabs((y2 + 18.92 * 0.5) - 26.0) < 0.02);

    /* Helvetica-like fallback (asc=10.0, desc=3.0, cap=9.33) centers cap height cleanly */
    double yh = ca_chrome_text_baseline_y(26.0, 10.0, 3.0, 9.33);
    assert(fabs((yh + 9.33 * 0.5) - 13.0) < 0.02);

    /* Fallback when capHeight is unavailable (0.0) */
    double yf = ca_chrome_text_baseline_y(26.0, 12.0, 3.0, 0.0);
    assert(fabs(yf - 8.5) < 0.02);
}

static void test_zsh_termcap_alacritty(void) {
    char tbuf[1024];
    char area_buf[256];
    char *area = area_buf;

    assert(tgetent(tbuf, "alacritty") == 1);
    char *cl = tgetstr((char *)"cl", &area);
    assert(cl != NULL);
    assert(strcmp(cl, "\033[H\033[2J") == 0);

    char *cm = tgetstr((char *)"cm", &area);
    assert(cm != NULL && cm[0] == '\033');

    assert(tgetent(tbuf, "alacritty-direct") == 1);
    area = area_buf;
    cl = tgetstr((char *)"cl", &area);
    assert(cl != NULL);
    assert(strcmp(cl, "\033[H\033[2J") == 0);
}

int main(void) {
    test_alacritty_surface_crop();
    test_chrome_text_baseline();
    test_zsh_termcap_alacritty();
    printf("alacritty_chrome_crop_test: PASS\n");
    return 0;
}
