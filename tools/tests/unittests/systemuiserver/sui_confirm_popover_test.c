/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit test for the Restart / Shut Down confirmation popover.
 */

#include "Popups/SUIConfirmPopover.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Unit-test-only stub for CoreUI symbol rasterizer. */
CGImageRef CUICopyTintedSystemSymbolImage(CFStringRef symbolName, double pointSize, double scale,
                                          double r, double g, double b, double a) {
    (void)symbolName;
    (void)pointSize;
    (void)scale;
    (void)r;
    (void)g;
    (void)b;
    (void)a;
    return NULL;
}

typedef struct ConfirmRecorder {
    int confirm_calls;
    int cancel_calls;
    int last_action;
} ConfirmRecorder;

static void rec_on_confirm(void *ctx, int action) {
    ConfirmRecorder *r = (ConfirmRecorder *)ctx;
    r->confirm_calls++;
    r->last_action = action;
}

static void rec_on_cancel(void *ctx) {
    ConfirmRecorder *r = (ConfirmRecorder *)ctx;
    r->cancel_calls++;
}

static bool rects_overlap(HSUIRectPt a, HSUIRectPt b) {
    if (a.x + a.width <= b.x || b.x + b.width <= a.x)
        return false;
    if (a.y + a.height <= b.y || b.y + b.height <= a.y)
        return false;
    return true;
}

static void test_layout_and_render(void) {
    HSUITheme modernLight, classicDark;
    assert(HSUIThemeLoadFor(CUIHarmonyThemeFamilyModern, CUIHarmonyAppearanceLight,
                            CUIHarmonyAccentSage, false, false, &modernLight));
    assert(HSUIThemeLoadFor(CUIHarmonyThemeFamilyClassic, CUIHarmonyAppearanceDark,
                            CUIHarmonyAccentSage, false, false, &classicDark));

    ConfirmRecorder rec = {0};
    SUIConfirmBackendOps ops = {.ctx = &rec, .onConfirm = rec_on_confirm, .onCancel = rec_on_cancel};
    SUIConfirmPopoverConfig cfg = {.backend = &ops, .initialAction = SUI_CONFIRM_RESTART};
    SUIConfirmPopover *pop = SUIConfirmPopoverCreate(&cfg);
    assert(pop != NULL);
    assert(SUIConfirmPopoverGetAction(pop) == SUI_CONFIRM_RESTART);

    SUIPopoverProvider prov = SUIConfirmPopoverMakeProvider(pop);
    assert(prov.ctx == pop);
    assert(prov.onOpen && prov.onClose && prov.measure && prov.draw && prov.pointerDown &&
           prov.pointerMove && prov.keyDown);
    prov.onOpen(prov.ctx, NULL);

    int w = 0, h = 0;
    prov.measure(prov.ctx, &modernLight, &w, &h);
    assert(w == (int)SUI_CONFIRM_POPOVER_WIDTH_PT);
    assert(h >= 64);

    SUIConfirmLayout layout;
    assert(SUIConfirmPopoverGetLastLayout(pop, &layout));
    assert(layout.valid);
    assert(layout.cancelRectPt.width >= HM_MIN_HIT_TARGET_PT);
    assert(layout.cancelRectPt.height >= HM_MIN_HIT_TARGET_PT);
    assert(layout.acceptRectPt.width >= HM_MIN_HIT_TARGET_PT);
    assert(layout.acceptRectPt.height >= HM_MIN_HIT_TARGET_PT);
    assert(!rects_overlap(layout.cancelRectPt, layout.acceptRectPt));
    assert(layout.cancelRectPt.x >= layout.paddingXPt);
    assert(layout.acceptRectPt.x + layout.acceptRectPt.width <= layout.widthPt);
    assert(layout.acceptRectPt.y + layout.acceptRectPt.height <= layout.totalHeightPt);

    /* Draw both themes at 1x and 1.5x; the canvas must be filled (non-empty). */
    SUIConfirmLayout layouts[2];
    const HSUITheme *themes[2] = {&modernLight, &classicDark};
    double scales[2] = {1.0, 1.5};
    for (int ti = 0; ti < 2; ti++) {
        for (int si = 0; si < 2; si++) {
            prov.measure(prov.ctx, themes[ti], &w, &h);
            assert(SUIConfirmPopoverGetLastLayout(pop, &layouts[0]));
            int wpx = (int)(w * scales[si]);
            int hpx = (int)(h * scales[si]);
            size_t bpr = (size_t)wpx * 4u;
            uint8_t *pixels = (uint8_t *)calloc((size_t)hpx, bpr);
            assert(pixels != NULL);
            HSUICanvas canvas;
            assert(HSUICanvasInit(&canvas, pixels, wpx, hpx, bpr, scales[si]));
            prov.draw(prov.ctx, &canvas, themes[ti], w, h);
            size_t nonzero = 0;
            for (size_t i = 0; i < bpr * (size_t)hpx; i += 4) {
                if (pixels[i] || pixels[i + 1] || pixels[i + 2] || pixels[i + 3])
                    nonzero++;
            }
            assert(nonzero > (size_t)(wpx * hpx) / 2);
            free(pixels);
        }
    }

    prov.onClose(prov.ctx);
    SUIConfirmPopoverDestroy(pop);
    printf("[PASS] test_layout_and_render\n");
}

static void test_pointer_and_keyboard_actions(void) {
    HSUITheme theme;
    assert(HSUIThemeLoadFor(CUIHarmonyThemeFamilyModern, CUIHarmonyAppearanceLight,
                            CUIHarmonyAccentSage, false, false, &theme));

    ConfirmRecorder rec = {0};
    SUIConfirmBackendOps ops = {.ctx = &rec, .onConfirm = rec_on_confirm, .onCancel = rec_on_cancel};
    SUIConfirmPopoverConfig cfg = {.backend = &ops, .initialAction = SUI_CONFIRM_RESTART};
    SUIConfirmPopover *pop = SUIConfirmPopoverCreate(&cfg);
    assert(pop != NULL);
    SUIPopoverProvider prov = SUIConfirmPopoverMakeProvider(pop);

    SUIConfirmLayout layout;
    int w = 0, h = 0;

    /* Clicking the primary button confirms Restart. */
    prov.onOpen(prov.ctx, NULL);
    prov.measure(prov.ctx, &theme, &w, &h);
    assert(SUIConfirmPopoverGetLastLayout(pop, &layout));
    double ax = layout.acceptRectPt.x + layout.acceptRectPt.width / 2.0;
    double ay = layout.acceptRectPt.y + layout.acceptRectPt.height / 2.0;
    bool captured = true;
    (void)prov.pointerDown(prov.ctx, ax, ay, &captured);
    assert(rec.confirm_calls == 1);
    assert(rec.cancel_calls == 0);
    assert(rec.last_action == SUI_CONFIRM_RESTART);

    /* Clicking Cancel reports cancellation and never confirms. */
    SUIConfirmPopoverSetAction(pop, SUI_CONFIRM_SHUTDOWN);
    assert(SUIConfirmPopoverGetAction(pop) == SUI_CONFIRM_SHUTDOWN);
    prov.onOpen(prov.ctx, NULL);
    prov.measure(prov.ctx, &theme, &w, &h);
    assert(SUIConfirmPopoverGetLastLayout(pop, &layout));
    double cx = layout.cancelRectPt.x + layout.cancelRectPt.width / 2.0;
    double cy = layout.cancelRectPt.y + layout.cancelRectPt.height / 2.0;
    (void)prov.pointerDown(prov.ctx, cx, cy, &captured);
    assert(rec.cancel_calls == 1);
    assert(rec.confirm_calls == 1);

    /* Clicking the title text does nothing. */
    (void)prov.pointerDown(prov.ctx, layout.titleRectPt.x + 4.0,
                           layout.titleRectPt.y + 4.0, &captured);
    assert(rec.cancel_calls == 1 && rec.confirm_calls == 1);

    /* Hover changes are reported only when the target changes. */
    assert(prov.pointerMove(prov.ctx, ax, ay, false) == true);
    assert(prov.pointerMove(prov.ctx, ax, ay, false) == false);
    assert(prov.pointerMove(prov.ctx, 0.5, 0.5, false) == true);

    /* Enter with default focus (Cancel) cancels. */
    assert(prov.keyDown(prov.ctx, 0x28, 0) == true);
    assert(rec.cancel_calls == 2);
    assert(rec.confirm_calls == 1);

    /* Right arrow moves focus to the primary button; Return confirms Shut Down. */
    assert(prov.keyDown(prov.ctx, 0x4F, 0) == true);
    assert(prov.keyDown(prov.ctx, 0x28, 0) == true);
    assert(rec.confirm_calls == 2);
    assert(rec.last_action == SUI_CONFIRM_SHUTDOWN);

    /* Escape cancels. */
    assert(prov.keyDown(prov.ctx, 0x29, 0) == true);
    assert(rec.cancel_calls == 3);
    assert(rec.confirm_calls == 2);

    prov.onClose(prov.ctx);
    SUIConfirmPopoverDestroy(pop);
    printf("[PASS] test_pointer_and_keyboard_actions\n");
}

int main(void) {
    test_layout_and_render();
    test_pointer_and_keyboard_actions();
    printf("PASS: sui_confirm_popover_test\n");
    return 0;
}
