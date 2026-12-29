/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/*
 * Host ASan/UBSan unit tests for HSUIControls:
 *   1. Single-pass layout -> drawing & hit-testing share the exact HSUILayoutResult,
 *      every interactive hitRectPt.height >= HM_MIN_HIT_TARGET_PT, non-interactive
 *      headers/separators never hit-test.
 *   2. Slider pointer capture: dragging FAR OUTSIDE the slider row vertically and
 *      horizontally keeps tracking until pointer up (clamped to [min, max]).
 *   3. Slider scroll wheel and Left/Right/Up/Down/Home/End arrow keys (Correction D).
 *   4. Switch toggle on release inside hit rect, cancel on release outside, Space/Return.
 *   5. Menu rows: hover/click, disabled row refusal, Up/Down/Return keyboard nav skipping
 *      separators & disabled rows (Correction D).
 *   6. Text field & secure password field (Corrections C & D):
 *      - Caret + Left/Right/Home/End/Backspace/Delete + paste through InsertText
 *        (strips CR/LF) + Return = submit + Esc = cancel + focus ring rendering.
 *      - Correction C: custom allocator verifies EVERY byte of the old buffer is wiped
 *        to 0x00 BEFORE free() is invoked on buffer growth (no realloc!) and on destroy.
 */

#include "HSUIControls.h"

#include <CoreGraphics/CoreGraphics.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Unit-test-only stub; the offscreen render matrix links real CoreUISymbols.m (Correction G). */
CGImageRef CUICopyTintedSystemSymbolImage(CFStringRef symbolName, double pointSize,
                                          double scaleFactor, double r, double g, double b,
                                          double a) {
    (void)symbolName;
    (void)pointSize;
    (void)scaleFactor;
    (void)r;
    (void)g;
    (void)b;
    (void)a;
    return NULL;
}

static HSUITheme load_test_theme(void) {
    HSUITheme theme;
    memset(&theme, 0, sizeof(theme));
    bool ok = HSUIThemeLoadFor(CUIHarmonyThemeFamilyModern, CUIHarmonyAppearanceLight,
                               CUIHarmonyAccentTeal, false, false, &theme);
    assert(ok && theme.valid);
    return theme;
}

typedef struct WipeAuditAllocator {
    int allocCalls;
    int freeCalls;
    int wipedFreeCalls;
    int nonZeroFreeCalls;
    size_t lastFreedSize;
} WipeAuditAllocator;

static void *audit_alloc(void *ctx, size_t size) {
    WipeAuditAllocator *a = (WipeAuditAllocator *)ctx;
    a->allocCalls++;
    void *p = malloc(size);
    assert(p != NULL);
    /* Poison newly allocated memory with 0xA5 so we verify init/grow zero-fills cleanly. */
    memset(p, 0xA5, size);
    return p;
}

static void audit_free(void *ctx, void *ptr, size_t size) {
    WipeAuditAllocator *a = (WipeAuditAllocator *)ctx;
    a->freeCalls++;
    a->lastFreedSize = size;
    const unsigned char *bytes = (const unsigned char *)ptr;
    bool allZero = true;
    for (size_t i = 0; i < size; i++) {
        if (bytes[i] != 0u) {
            allZero = false;
            break;
        }
    }
    if (allZero) {
        a->wipedFreeCalls++;
    } else {
        a->nonZeroFreeCalls++;
    }
    free(ptr);
}

static void test_secure_text_field_wipe_and_keyboard(void) {
    WipeAuditAllocator audit;
    memset(&audit, 0, sizeof(audit));
    HSUITextFieldAllocator alloc = {&audit, audit_alloc, audit_free};

    HSUITextFieldState tf;
    assert(HSUITextFieldInit(&tf, true, 256, &alloc));
    assert(audit.allocCalls == 1);
    assert(tf.capacity == HSUI_TEXTFIELD_DEFAULT_INITIAL_CAP);

    /* Insert initial password & verify caret + Left/Right + middle insert + paste stripping CR/LF. */
    assert(HSUITextFieldInsertText(&tf, "Super", 5));
    assert(tf.caretByteOffset == 5);
    HSUITextFieldMoveCaretLeft(&tf);
    HSUITextFieldMoveCaretLeft(&tf);
    assert(tf.caretByteOffset == 3);
    assert(HSUITextFieldInsertText(&tf, "X\nY\rZ", 5));
    assert(strcmp(HSUITextFieldGetText(&tf), "SupXYZer") == 0);
    assert(tf.caretByteOffset == 6);
    HSUITextFieldMoveCaretRight(&tf);
    assert(tf.caretByteOffset == 7);
    assert(HSUITextFieldDeleteBackward(&tf));
    assert(strcmp(HSUITextFieldGetText(&tf), "SupXYZr") == 0);
    HSUITextFieldMoveCaretHome(&tf);
    assert(tf.caretByteOffset == 0);
    assert(HSUITextFieldDeleteForward(&tf));
    assert(strcmp(HSUITextFieldGetText(&tf), "upXYZr") == 0);
    HSUITextFieldMoveCaretEnd(&tf);
    assert(tf.caretByteOffset == 6);

    /* Correction C: force buffer growth past 64 bytes -> MUST allocate new, copy, WIPE old, free old. */
    char longSecret[90];
    memset(longSecret, 'S', sizeof(longSecret));
    assert(HSUITextFieldInsertText(&tf, longSecret, sizeof(longSecret)));
    assert(tf.capacity >= 96);
    assert(audit.allocCalls == 2);
    assert(audit.freeCalls == 1);
    assert(audit.wipedFreeCalls == 1);
    assert(audit.nonZeroFreeCalls == 0);
    assert(audit.lastFreedSize == HSUI_TEXTFIELD_DEFAULT_INITIAL_CAP);

    /* Destroy must also wipe the grown buffer before freeing it. */
    HSUITextFieldDestroy(&tf);
    assert(audit.freeCalls == 2);
    assert(audit.wipedFreeCalls == 2);
    assert(audit.nonZeroFreeCalls == 0);
}

static void test_layout_hit_areas_slider_switch_menu_and_keys(void) {
    HSUITheme theme = load_test_theme();

    HSUITextFieldState pwField;
    assert(HSUITextFieldInit(&pwField, true, 128, NULL));

    HSUIPopoverItem items[9];
    memset(items, 0, sizeof(items));

    items[0].kind = HSUIControlKindHeader;
    items[0].itemId = 100;
    items[0].label = "Control Center";
    items[0].secondaryText = "Wi-Fi";

    items[1].kind = HSUIControlKindSwitch;
    items[1].itemId = 101;
    items[1].enabled = true;
    items[1].label = "Wi-Fi";
    items[1].checked = true;

    items[2].kind = HSUIControlKindSlider;
    items[2].itemId = 102;
    items[2].enabled = true;
    items[2].label = "Volume";
    items[2].secondaryText = "50%";
    items[2].sliderMin = 0.0;
    items[2].sliderMax = 100.0;
    items[2].sliderValue = 50.0;
    items[2].sliderStep = 5.0;

    items[3].kind = HSUIControlKindSeparator;
    items[3].itemId = 103;

    items[4].kind = HSUIControlKindMenuRow;
    items[4].itemId = 104;
    items[4].enabled = true;
    items[4].label = "Home Network";
    items[4].checked = true;
    items[4].shortcutText = "\xE2\x8C\x98"
                            "1";

    items[5].kind = HSUIControlKindMenuRow;
    items[5].itemId = 105;
    items[5].enabled = false; /* Disabled row MUST be skipped by Up/Down and refuse clicks */
    items[5].label = "Unavailable Network";

    items[6].kind = HSUIControlKindMenuRow;
    items[6].itemId = 106;
    items[6].enabled = true;
    items[6].label = "Other Networks";
    items[6].hasSubmenu = true;

    items[7].kind = HSUIControlKindTextField;
    items[7].itemId = 107;
    items[7].enabled = true;
    items[7].label = "Password";
    items[7].placeholder = "Enter password";
    items[7].textField = &pwField;

    items[8].kind = HSUIControlKindMenuRow;
    items[8].itemId = 108;
    items[8].enabled = true;
    items[8].label = "Disconnect";
    items[8].destructive = true;

    HSUILayoutResult layout;
    assert(HSUIPopoverLayoutCompute(&theme, HM_SHELL_SURFACE_POPOVER, 280.0, items, 9, &layout));
    assert(layout.valid && layout.itemCount == 9);
    assert(layout.totalHeightPt > 200.0);

    /* Verify every interactive control meets HM_MIN_HIT_TARGET_PT and non-interactive does not hit. */
    for (size_t i = 0; i < layout.itemCount; i++) {
        if (layout.items[i].interactive) {
            assert(layout.items[i].hitRectPt.height >= HM_MIN_HIT_TARGET_PT);
            HSUIPointPt center = {
                layout.items[i].hitRectPt.x + layout.items[i].hitRectPt.width * 0.5,
                layout.items[i].hitRectPt.y + layout.items[i].hitRectPt.height * 0.5};
            assert(HSUIControlsHitTest(&layout, center) == (int32_t)i);
        } else {
            HSUIPointPt center = {layout.items[i].framePt.x + layout.items[i].framePt.width * 0.5,
                                  layout.items[i].framePt.y + layout.items[i].framePt.height * 0.5};
            assert(HSUIControlsHitTest(&layout, center) == -1);
        }
    }

    HSUIControlsState st;
    HSUIControlsStateInit(&st);
    HSUIControlEvent ev;

    /* --- Test Switch: release outside cancels, release inside toggles --- */
    HSUIPointPt swPt = {layout.items[1].hitRectPt.x + 10.0,
                        layout.items[1].hitRectPt.y + layout.items[1].hitRectPt.height * 0.5};
    assert(HSUIControlsHandlePointerDown(&layout, items, &st, swPt, &ev));
    assert(!HSUIControlsHandlePointerUp(&layout, items, &st, (HSUIPointPt){-50.0, -50.0}, &ev));
    assert(items[1].checked == true); /* Cancelled */

    assert(HSUIControlsHandlePointerDown(&layout, items, &st, swPt, &ev));
    assert(HSUIControlsHandlePointerUp(&layout, items, &st, swPt, &ev));
    assert(ev.kind == HSUIControlEventSwitchToggled && ev.itemId == 101 && ev.boolValue == false);
    assert(items[1].checked == false);

    /* --- Test Slider: dragging FAR OUTSIDE its row keeps tracking until pointer up --- */
    HSUIRectPt track = layout.items[2].primaryRectPt;
    HSUIPointPt slMid = {track.x + track.width * 0.5,
                         layout.items[2].hitRectPt.y + layout.items[2].hitRectPt.height * 0.5};
    assert(HSUIControlsHandlePointerDown(&layout, items, &st, slMid, &ev));
    assert(st.capturedIndex == 2);
    assert(ev.kind == HSUIControlEventSliderChanged);
    assert(fabs(items[2].sliderValue - 50.0) < 1.0);

    /* Drag 500pt BELOW the popover and to 75% of track X -> slider MUST still update to ~75! */
    HSUIPointPt farBelow = {track.x + track.width * 0.75, layout.totalHeightPt + 500.0};
    assert(HSUIControlsHandlePointerMove(&layout, items, &st, farBelow, &ev));
    assert(ev.kind == HSUIControlEventSliderChanged && ev.itemId == 102);
    assert(fabs(items[2].sliderValue - 75.0) < 1.0);

    /* Drag far left of popover (-200pt X, -300pt Y) -> clamps cleanly to 0.0! */
    HSUIPointPt farLeft = {-200.0, -300.0};
    assert(HSUIControlsHandlePointerMove(&layout, items, &st, farLeft, &ev));
    assert(fabs(items[2].sliderValue - 0.0) < 1e-6);

    /* Pointer up far outside row releases capture cleanly and clamps to max (100.0) at x=+999. */
    assert(HSUIControlsHandlePointerUp(&layout, items, &st, (HSUIPointPt){999.0, 999.0}, &ev));
    assert(st.capturedIndex == -1);
    assert(fabs(items[2].sliderValue - 100.0) < 1e-6);

    /* --- Test Slider scroll wheel + arrow keys (Correction D) --- */
    assert(HSUIControlsHandleScroll(&layout, items, &st, slMid, 0.0, -2.0, &ev));
    assert(ev.kind == HSUIControlEventSliderChanged && fabs(items[2].sliderValue - 90.0) < 1e-6);

    st.focusedIndex = 2;
    assert(HSUIControlsHandleKeyDown(&layout, items, &st, HSUIKeyLeft, &ev));
    assert(ev.kind == HSUIControlEventSliderChanged && fabs(items[2].sliderValue - 85.0) < 1e-6);
    assert(HSUIControlsHandleKeyDown(&layout, items, &st, HSUIKeyRight, &ev));
    assert(ev.kind == HSUIControlEventSliderChanged && fabs(items[2].sliderValue - 90.0) < 1e-6);
    assert(HSUIControlsHandleKeyDown(&layout, items, &st, HSUIKeyHome, &ev));
    assert(fabs(items[2].sliderValue - 0.0) < 1e-6);
    assert(HSUIControlsHandleKeyDown(&layout, items, &st, HSUIKeyEnd, &ev));
    assert(fabs(items[2].sliderValue - 100.0) < 1e-6);

    /* --- Test Menu Row Up/Down/Return & Disabled Skipping (Correction D) --- */
    HSUIPointPt disabledPt = {layout.items[5].hitRectPt.x + 10.0,
                              layout.items[5].hitRectPt.y + layout.items[5].hitRectPt.height * 0.5};
    assert(!HSUIControlsHandlePointerDown(&layout, items, &st, disabledPt, &ev));

    st.focusedIndex = 4;
    /* Down from row 4 MUST skip disabled row 5 and land on row 6! */
    assert(HSUIControlsHandleKeyDown(&layout, items, &st, HSUIKeyDown, &ev));
    assert(ev.kind == HSUIControlEventFocusChanged && st.focusedIndex == 6);
    /* Return activates row 6! */
    assert(HSUIControlsHandleKeyDown(&layout, items, &st, HSUIKeyReturn, &ev));
    assert(ev.kind == HSUIControlEventMenuRowActivated && ev.itemId == 106);
    /* Up from row 6 skips disabled row 5 back to row 4! */
    assert(HSUIControlsHandleKeyDown(&layout, items, &st, HSUIKeyUp, &ev));
    assert(st.focusedIndex == 4);

    /* --- Test Text Field keyboard Submit (Return), Cancel (Esc), Paste (Insert) (Correction D) --- */
    HSUIPointPt tfPt = {layout.items[7].hitRectPt.x + 12.0,
                        layout.items[7].hitRectPt.y + layout.items[7].hitRectPt.height * 0.5};
    assert(HSUIControlsHandlePointerDown(&layout, items, &st, tfPt, &ev));
    assert(st.focusedIndex == 7);
    assert(HSUIControlsHandleTextInput(&layout, items, &st, "pass123", 7, &ev));
    assert(ev.kind == HSUIControlEventTextFieldChanged);
    assert(HSUIControlsHandleKeyDown(&layout, items, &st, HSUIKeyLeft, &ev));
    assert(pwField.caretByteOffset == 6);
    assert(HSUIControlsHandleKeyDown(&layout, items, &st, HSUIKeyReturn, &ev));
    assert(ev.kind == HSUIControlEventTextFieldSubmit && ev.itemId == 107);
    assert(HSUIControlsHandleKeyDown(&layout, items, &st, HSUIKeyEscape, &ev));
    assert(ev.kind == HSUIControlEventTextFieldCancel && ev.itemId == 107);

    /* --- Test Drawing consumes layout cleanly under ASan/UBSan at 1.5x --- */
    int32_t wPx = hm_pt_to_px(layout.widthPt, 1.5);
    int32_t hPx = hm_pt_to_px(layout.totalHeightPt, 1.5);
    size_t bpr = ((size_t)wPx * 4u + 63u) & ~63u;
    uint8_t *buf = (uint8_t *)calloc((size_t)hPx, bpr);
    assert(buf != NULL);
    HSUICanvas canvas;
    assert(HSUICanvasInit(&canvas, buf, wPx, hPx, bpr, 1.5));
    assert(HSUIControlsDraw(&canvas, &theme, items, &layout, &st));

    /* Verify non-empty drawing occurred across the popover. */
    size_t nonZeroPixels = 0;
    for (int32_t y = 0; y < hPx; y++) {
        const uint32_t *row = (const uint32_t *)(buf + (size_t)y * bpr);
        for (int32_t x = 0; x < wPx; x++) {
            if (row[x] != 0u) {
                nonZeroPixels++;
            }
        }
    }
    assert(nonZeroPixels > (size_t)(wPx * hPx) / 2u);

    free(buf);
    HSUITextFieldDestroy(&pwField);
}

static void test_menu_conditional_leading_gutter_and_separators(void) {
    const CUIHarmonyThemeFamily families[2] = {CUIHarmonyThemeFamilyModern,
                                               CUIHarmonyThemeFamilyClassic};
    const CUIHarmonyAppearance appearances[2] = {CUIHarmonyAppearanceLight,
                                                 CUIHarmonyAppearanceDark};
    const double scales[3] = {1.0, 1.5, 2.0};

    for (int f = 0; f < 2; f++) {
        for (int a = 0; a < 2; a++) {
            HSUITheme theme;
            assert(HSUIThemeLoadFor(families[f], appearances[a], CUIHarmonyAccentTeal, false, false,
                                    &theme));
            assert(theme.valid);

            /* 1. Plain menu with NO checkmarks or icons: leading gutter MUST NOT be reserved. */
            HSUIPopoverItem plainItems[5];
            memset(plainItems, 0, sizeof(plainItems));
            plainItems[0].kind = HSUIControlKindMenuRow;
            plainItems[0].itemId = 1;
            plainItems[0].enabled = true;
            plainItems[0].label = "Open";

            plainItems[1].kind = HSUIControlKindMenuRow;
            plainItems[1].itemId = 2;
            plainItems[1].enabled = true;
            plainItems[1].label = "Show in Finder";

            plainItems[2].kind = HSUIControlKindSeparator;
            plainItems[2].itemId = 3;

            plainItems[3].kind = HSUIControlKindMenuRow;
            plainItems[3].itemId = 4;
            plainItems[3].enabled = true;
            plainItems[3].label = "Keep in Dock";

            plainItems[4].kind = HSUIControlKindMenuRow;
            plainItems[4].itemId = 5;
            plainItems[4].enabled = true;
            plainItems[4].label = "Quit";

            HSUILayoutResult plainLayout;
            assert(HSUIPopoverLayoutCompute(&theme, HM_SHELL_SURFACE_MENU, 200.0, plainItems, 5,
                                            &plainLayout));
            for (size_t i = 0; i < 5; i++) {
                if (plainItems[i].kind != HSUIControlKindMenuRow) {
                    continue;
                }
                const HSUILayoutItem *li = &plainLayout.items[i];
                assert(li->iconRectPt.width == 0.0 && li->iconRectPt.height == 0.0);
                double leftInset = li->primaryRectPt.x - li->framePt.x;
                double rightInset = (li->framePt.x + li->framePt.width) -
                                    (li->primaryRectPt.x + li->primaryRectPt.width);
                assert(fabs(leftInset - HM_SPACING_SM_PT) < 1e-6);
                assert(fabs(rightInset - HM_SPACING_SM_PT) < 1e-6);
            }

            /* Separator logical spacing: equal above and below inside menu and popover. */
            {
                const HSUILayoutItem *prev = &plainLayout.items[1];
                const HSUILayoutItem *sep = &plainLayout.items[2];
                const HSUILayoutItem *next = &plainLayout.items[3];
                double abovePt = sep->primaryRectPt.y - (prev->framePt.y + prev->framePt.height);
                double belowPt =
                    next->framePt.y - (sep->primaryRectPt.y + sep->primaryRectPt.height);
                assert(fabs(abovePt - belowPt) < 1e-6);
            }
            {
                HSUILayoutResult popLayout;
                assert(HSUIPopoverLayoutCompute(&theme, HM_SHELL_SURFACE_POPOVER, 240.0, plainItems,
                                                5, &popLayout));
                const HSUILayoutItem *prev = &popLayout.items[1];
                const HSUILayoutItem *sep = &popLayout.items[2];
                const HSUILayoutItem *next = &popLayout.items[3];
                double abovePt = sep->primaryRectPt.y - (prev->framePt.y + prev->framePt.height);
                double belowPt =
                    next->framePt.y - (sep->primaryRectPt.y + sep->primaryRectPt.height);
                assert(fabs(abovePt - belowPt) < 1e-6);
            }

            /* 2. Menu with at least one checked row: leading column MUST be reserved on all rows. */
            HSUIPopoverItem checkedItems[3];
            memset(checkedItems, 0, sizeof(checkedItems));
            checkedItems[0].kind = HSUIControlKindMenuRow;
            checkedItems[0].itemId = 10;
            checkedItems[0].enabled = true;
            checkedItems[0].label = "Small";

            checkedItems[1].kind = HSUIControlKindMenuRow;
            checkedItems[1].itemId = 11;
            checkedItems[1].enabled = true;
            checkedItems[1].label = "Medium";
            checkedItems[1].checked = true;

            checkedItems[2].kind = HSUIControlKindMenuRow;
            checkedItems[2].itemId = 12;
            checkedItems[2].enabled = true;
            checkedItems[2].label = "Large";

            HSUILayoutResult checkedLayout;
            assert(HSUIPopoverLayoutCompute(&theme, HM_SHELL_SURFACE_MENU, 200.0, checkedItems, 3,
                                            &checkedLayout));
            double expectedTextX = checkedLayout.items[1].primaryRectPt.x;
            assert(expectedTextX - checkedLayout.items[1].framePt.x > 25.0);
            for (size_t i = 0; i < 3; i++) {
                assert(checkedLayout.items[i].iconRectPt.width > 0.0);
                assert(fabs(checkedLayout.items[i].primaryRectPt.x - expectedTextX) < 1e-6);
            }

            /* 3. Menu with at least one icon row: leading column MUST be reserved on all rows. */
            HSUIPopoverItem iconItems[2];
            memset(iconItems, 0, sizeof(iconItems));
            iconItems[0].kind = HSUIControlKindMenuRow;
            iconItems[0].itemId = 20;
            iconItems[0].enabled = true;
            iconItems[0].label = "Plain Row";

            iconItems[1].kind = HSUIControlKindMenuRow;
            iconItems[1].itemId = 21;
            iconItems[1].enabled = true;
            iconItems[1].label = "Settings...";
            iconItems[1].symbolName = "gearshape";

            HSUILayoutResult iconLayout;
            assert(HSUIPopoverLayoutCompute(&theme, HM_SHELL_SURFACE_MENU, 200.0, iconItems, 2,
                                            &iconLayout));
            assert(iconLayout.items[0].iconRectPt.width > 0.0);
            assert(iconLayout.items[1].iconRectPt.width > 0.0);
            assert(fabs(iconLayout.items[0].primaryRectPt.x - iconLayout.items[1].primaryRectPt.x) <
                   1e-6);

            /* 4. Rendered separator pixel symmetry at 1x, 1.5x, and 2x. */
            for (int s = 0; s < 3; s++) {
                double sc = scales[s];
                int32_t wPx = hm_pt_to_px(plainLayout.widthPt, sc);
                int32_t hPx = hm_pt_to_px(plainLayout.totalHeightPt, sc);
                size_t bpr = (size_t)wPx * 4u;
                uint8_t *buf = (uint8_t *)calloc((size_t)hPx, bpr);
                assert(buf != NULL);
                HSUICanvas canvas;
                assert(HSUICanvasInit(&canvas, buf, wPx, hPx, bpr, sc));
                HSUIControlsState st;
                HSUIControlsStateInit(&st);
                assert(HSUIControlsDraw(&canvas, &theme, plainItems, &plainLayout, &st));

                int32_t prevBotPx = hm_pt_to_px(
                    plainLayout.items[1].framePt.y + plainLayout.items[1].framePt.height, sc);
                int32_t nextTopPx = hm_pt_to_px(plainLayout.items[3].framePt.y, sc);
                int32_t xSample = wPx / 2;

                /* Reference background pixel immediately above the separator band. */
                uint32_t bgPx =
                    *(const uint32_t *)(buf + (size_t)prevBotPx * bpr + (size_t)xSample * 4u);
                int32_t sepFirstY = -1;
                int32_t sepLastY = -1;
                for (int32_t y = prevBotPx; y < nextTopPx; y++) {
                    uint32_t px = *(const uint32_t *)(buf + (size_t)y * bpr + (size_t)xSample * 4u);
                    if (px != bgPx) {
                        if (sepFirstY < 0) {
                            sepFirstY = y;
                        }
                        sepLastY = y;
                    }
                }
                assert(sepFirstY >= prevBotPx && sepLastY >= sepFirstY);
                int32_t abovePx = sepFirstY - prevBotPx;
                int32_t belowPx = nextTopPx - (sepLastY + 1);
                int32_t diffPx = abovePx - belowPx;
                if (diffPx < 0) {
                    diffPx = -diffPx;
                }
                if (sc == 1.0) {
                    assert(diffPx == 0);
                } else {
                    assert(diffPx <= 1);
                }

                /* 5. Classic bevel polarity (both Light and Dark): top inner highlight
                 * MUST be brighter than interior fill, bottom inner shadow MUST be darker. */
                if (theme.metrics.bevelStrength > 0.0) {
                    int32_t insetPx = (int32_t)ceil(1.0 * sc);
                    const uint8_t *bgBgra = buf + (size_t)prevBotPx * bpr + (size_t)xSample * 4u;
                    const uint8_t *topBgra = buf + (size_t)insetPx * bpr + (size_t)xSample * 4u;
                    const uint8_t *botBgra =
                        buf + (size_t)(hPx - 1 - insetPx) * bpr + (size_t)xSample * 4u;
                    int bgLuma = (int)bgBgra[2] * 299 + (int)bgBgra[1] * 587 + (int)bgBgra[0] * 114;
                    int topLuma =
                        (int)topBgra[2] * 299 + (int)topBgra[1] * 587 + (int)topBgra[0] * 114;
                    int botLuma =
                        (int)botBgra[2] * 299 + (int)botBgra[1] * 587 + (int)botBgra[0] * 114;
                    assert(topLuma > bgLuma);
                    assert(botLuma < bgLuma);
                }
                free(buf);
            }
        }
    }
}

int main(void) {
    test_secure_text_field_wipe_and_keyboard();
    test_layout_hit_areas_slider_switch_menu_and_keys();
    test_menu_conditional_leading_gutter_and_separators();
    printf(
        "PASS hsui_controls_test: layout/hit-areas/slider-drag/keys/secure-wipe/gutter/sep ok\n");
    return 0;
}
