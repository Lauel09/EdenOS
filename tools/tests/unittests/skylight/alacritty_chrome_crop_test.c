/* SPDX-License-Identifier: MPL-2.0
 * Host ASan/UBSan unit test for Alacritty P2 desktop defects:
 *   - P2-LIVE-22: HiDPI-scaled Alacritty surface crop (1x=28/0, 2x=56/0)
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

    /* 1x standard display: 28pt -> 28px top crop, 0px bottom crop */
    ca_alacritty_surface_crop(1, 600, "Alacritty", 1.0f, &top, &bot);
    assert(top == hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT, 1.0));
    assert(top == 28);
    assert(bot == 0);

    /* 2x Retina display: 28pt -> 56px top crop, 0px bottom crop */
    ca_alacritty_surface_crop(1, 1200, "Alacritty", 2.0f, &top, &bot);
    assert(top == hm_pt_to_px(HM_CSD_TITLEBAR_HEIGHT_PT, 2.0));
    assert(top == 56);
    assert(bot == 0);

    /* Case-insensitive substring match for dynamic shell window titles */
    ca_alacritty_surface_crop(1, 1000, "root@localhost - alacritty", 2.0f, &top, &bot);
    assert(top == 56);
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

static void test_alacritty_resize_crop_invariants(void) {
    /* P2-LIVE-25: Source crop rows & UV offset must depend ONLY on backing
     * surface height (surf_h), never on resized window height (rh). */
    int32_t top = 0, bot = 0;
    ca_alacritty_surface_crop(1, 1200, "Alacritty", 2.0f, &top, &bot);
    assert(top == 56 && bot == 0);

    uint32_t y0 = 0, span = 0;
    ca_surface_crop_src_rows(1200u, top, bot, &y0, &span);
    assert(y0 == 56u);
    assert(span == 1144u);

    /* Shrunk @2x surface after bottom-right resize (e.g. 900px) still crops
     * exact 56px NSThemeFrame chrome, never inflating to ~84px. */
    ca_alacritty_surface_crop(1, 900, "Alacritty", 2.0f, &top, &bot);
    assert(top == 56 && bot == 0);
    ca_surface_crop_src_rows(900u, top, bot, &y0, &span);
    assert(y0 == 56u);
    assert(span == 844u);

    float uv_off_y = 0.0f, uv_scale_y = 0.0f;
    ca_surface_crop_uv_y(1200u, 56, 0, &uv_off_y, &uv_scale_y);
    assert(fabsf(uv_off_y - (56.0f / 1200.0f)) < 1e-6f);
    assert(fabsf(uv_scale_y - (1144.0f / 1200.0f)) < 1e-6f);
    assert(fabsf((uv_off_y + uv_scale_y) - 1.0f) < 1e-6f);

    /* 1x surface crop */
    ca_surface_crop_src_rows(600u, 28, 0, &y0, &span);
    assert(y0 == 28u && span == 572u);
    ca_surface_crop_uv_y(600u, 28, 0, &uv_off_y, &uv_scale_y);
    assert(fabsf(uv_off_y - (28.0f / 600.0f)) < 1e-6f);
    assert(fabsf(uv_scale_y - (572.0f / 600.0f)) < 1e-6f);

    /* Zero crop is identity */
    ca_surface_crop_uv_y(1200u, 0, 0, &uv_off_y, &uv_scale_y);
    assert(uv_off_y == 0.0f && uv_scale_y == 1.0f);
}

static void test_window_menubar_clamp(void) {
    /* P1-LIVE-51: 1x (1280x800, 1920x1080) -> mb_h=26, tb_h=26 */
    /* Normal AppKit CSD window (Hex Fiend, titled=0, level=0) clamped to y >= 26 */
    assert(sls_clamp_window_y_below_menubar(0, 800, 600, 0, 0, 0, 1280, 800, 1.0f) == 26);
    assert(sls_clamp_window_y_below_menubar(-10, 800, 600, 0, 0, 0, 1920, 1080, 1.0f) == 26);
    assert(sls_clamp_window_y_below_menubar(100, 800, 600, 0, 0, 0, 1280, 800, 1.0f) == 100);

    /* Normal SSD window (titled=1, level=0) clamped to y >= 52 (mb_h + tb_h) */
    assert(sls_clamp_window_y_below_menubar(0, 800, 600, 1, 0, 0, 1280, 800, 1.0f) == 52);
    assert(sls_clamp_window_y_below_menubar(30, 800, 600, 1, 0, 0, 1920, 1080, 1.0f) == 52);
    assert(sls_clamp_window_y_below_menubar(80, 800, 600, 1, 0, 0, 1280, 800, 1.0f) == 80);

    /* 2x Retina (2560x1600) -> mb_h=52, tb_h=52 */
    /* Hex Fiend CSD window at y=0 clamped to y=52 */
    assert(sls_clamp_window_y_below_menubar(0, 1360, 1000, 0, 0, 0, 2560, 1600, 2.0f) == 52);
    assert(sls_clamp_window_y_below_menubar(24, 1360, 1000, 0, 0, 0, 2560, 1600, 2.0f) == 52);
    assert(sls_clamp_window_y_below_menubar(52, 1360, 1000, 0, 0, 0, 2560, 1600, 2.0f) == 52);
    /* SSD window at @2x clamped to y=104 */
    assert(sls_clamp_window_y_below_menubar(0, 1600, 1000, 1, 0, 0, 2560, 1600, 2.0f) == 104);
    assert(sls_clamp_window_y_below_menubar(60, 1600, 1000, 1, 0, 0, 2560, 1600, 2.0f) == 104);

    /* Exemptions: fullscreen, menubar_extra, level >= 20 (Dock/Status/Shield),
     * and thin untitled menu-bar strip */
    assert(sls_clamp_window_y_below_menubar(0, 2560, 1600, 0, 0, 0, 2560, 1600, 2.0f) == 0);
    assert(sls_clamp_window_y_below_menubar(0, 1280, 800, 0, 0, 0, 1280, 800, 1.0f) == 0);
    assert(sls_clamp_window_y_below_menubar(0, 2560, 52, 0, 1, 25, 2560, 1600, 2.0f) == 0);
    assert(sls_clamp_window_y_below_menubar(0, 800, 600, 0, 0, 20, 2560, 1600, 2.0f) == 0);
    assert(sls_clamp_window_y_below_menubar(0, 2560, 1600, 0, 0, 1000, 2560, 1600, 2.0f) == 0);
    assert(sls_clamp_window_y_below_menubar(0, 2560, 52, 0, 0, 0, 2560, 1600, 2.0f) == 0);
}

int main(void) {
    test_alacritty_surface_crop();
    test_alacritty_resize_crop_invariants();
    test_window_menubar_clamp();
    test_chrome_text_baseline();
    test_zsh_termcap_alacritty();
    printf("alacritty_chrome_crop_test: PASS\n");
    return 0;
}
