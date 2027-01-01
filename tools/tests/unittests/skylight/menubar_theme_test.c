/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../CoreServices/SkyLightServer/SLMenuBar.c"

static uint8_t px_b(const uint8_t *base, uint32_t stride, int x, int y) {
    return base[(size_t)y * stride + (size_t)x * 4u + 0u];
}

static uint8_t px_g(const uint8_t *base, uint32_t stride, int x, int y) {
    return base[(size_t)y * stride + (size_t)x * 4u + 1u];
}

static uint8_t px_r(const uint8_t *base, uint32_t stride, int x, int y) {
    return base[(size_t)y * stride + (size_t)x * 4u + 2u];
}

static uint8_t px_a(const uint8_t *base, uint32_t stride, int x, int y) {
    return base[(size_t)y * stride + (size_t)x * 4u + 3u];
}

int main(void) {
    sl_harmony_theme_data_t td;
    memset(&td, 0, sizeof(td));
    td.menu_bar_classic = 1;
    td.menu_bar_height_pt = 22.0f;
    const uint8_t ltop[4] = {200, 180, 160, 255};
    const uint8_t lbot[4] = {100, 110, 120, 255};
    const uint8_t lsep[4] = {20, 30, 40, 255};
    const uint8_t lcrown[4] = {255, 255, 255, 185};
    const uint8_t dtop[4] = {90, 80, 70, 255};
    const uint8_t dbot[4] = {40, 50, 60, 255};
    const uint8_t dsep[4] = {5, 10, 15, 255};
    const uint8_t hcltop[4] = {240, 240, 240, 255};
    const uint8_t hclbot[4] = {210, 210, 210, 255};
    const uint8_t hclsep[4] = {10, 10, 10, 255};
    const uint8_t hcdtop[4] = {60, 60, 60, 255};
    const uint8_t hcdbot[4] = {30, 30, 30, 255};
    const uint8_t hcdsep[4] = {250, 250, 250, 255};
    const uint8_t shadow[4] = {0, 0, 0, 40};
    memcpy(td.menu_bar_top[0], ltop, 4);
    memcpy(td.menu_bar_bottom[0], lbot, 4);
    memcpy(td.menu_bar_separator[0], lsep, 4);
    memcpy(td.menu_bar_crown[0], lcrown, 4);
    memcpy(td.menu_bar_shadow[0], shadow, 4);
    memcpy(td.menu_bar_top[1], dtop, 4);
    memcpy(td.menu_bar_bottom[1], dbot, 4);
    memcpy(td.menu_bar_separator[1], dsep, 4);
    memcpy(td.menu_bar_top[2], hcltop, 4);
    memcpy(td.menu_bar_bottom[2], hclbot, 4);
    memcpy(td.menu_bar_separator[2], hclsep, 4);
    memcpy(td.menu_bar_top[3], hcdtop, 4);
    memcpy(td.menu_bar_bottom[3], hcdbot, 4);
    memcpy(td.menu_bar_separator[3], hcdsep, 4);

    int w = 16;
    int h = 44;
    uint32_t stride = (uint32_t)w * 4u;
    uint8_t *buf = (uint8_t *)calloc(1, (size_t)stride * (size_t)h);
    assert(buf != NULL);

    sl_menubar_draw_classic_bgra(buf, stride, 0, 0, w, h, w, h, &td, 0);
    assert(px_a(buf, stride, 0, 0) == 255);
    assert(px_a(buf, stride, w - 1, h - 1) == 255);
    assert(px_r(buf, stride, 5, 2) > px_r(buf, stride, 5, 20));
    assert(px_r(buf, stride, 5, 20) > px_r(buf, stride, 5, h - 1));
    uint8_t top_plain_r = (uint8_t)((200 * 1 * 43) / 43);
    assert(px_r(buf, stride, 5, 0) > top_plain_r);
    assert(px_b(buf, stride, 5, h - 1) == 40);
    memset(buf, 0, (size_t)stride * (size_t)h);
    sl_menubar_draw_classic_bgra(buf, stride, 2, 3, 8, 10, w, h, &td, 0);
    assert(px_a(buf, stride, 1, 3) == 0);
    assert(px_a(buf, stride, 8, 3) == 0);
    assert(px_a(buf, stride, 3, 2) == 0);
    assert(px_a(buf, stride, 3, 10) == 0);
    assert(px_a(buf, stride, 3, 3) == 255);
    assert(px_a(buf, stride, 7, 9) == 255);

    memset(buf, 0, (size_t)stride * (size_t)h);
    sl_menubar_draw_classic_bgra(buf, stride, 0, 0, w, h, w, h, &td, 1);
    assert(px_r(buf, stride, 4, 0) < 100);
    assert(px_g(buf, stride, 4, 0) == 80);
    assert(px_b(buf, stride, 4, h - 1) == 15);
    assert(px_a(buf, stride, 4, h - 1) == 255);

    /* High contrast light & dark select indices 2 and 3. */
    td.high_contrast = 1;
    memset(buf, 0, (size_t)stride * (size_t)h);
    sl_menubar_draw_classic_bgra(buf, stride, 0, 0, w, h, w, h, &td, 0);
    assert(px_r(buf, stride, 4, 0) == 240);
    assert(px_b(buf, stride, 4, h - 1) == 10);

    memset(buf, 0, (size_t)stride * (size_t)h);
    sl_menubar_draw_classic_bgra(buf, stride, 0, 0, w, h, w, h, &td, 1);
    assert(px_r(buf, stride, 4, 0) == 60);
    assert(px_b(buf, stride, 4, h - 1) == 250);

    /* Drop shadow below menu bar fades out with y. */
    td.high_contrast = 0;
    memset(buf, 200, (size_t)stride * (size_t)h);
    sl_menubar_draw_shadow_bgra(buf, stride, 0, 0, w, 4, w, h, 0, 4, &td, 0);
    assert(px_r(buf, stride, 4, 0) < 200);
    assert(px_r(buf, stride, 4, 0) < px_r(buf, stride, 4, 3));
    assert(px_r(buf, stride, 4, 4) == 200);

    free(buf);
    printf("PASS menubar_theme_test\n");
    return 0;
}
