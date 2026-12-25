/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef HARMONY_SHELL_UI_CONTROLS_H
#define HARMONY_SHELL_UI_CONTROLS_H

#include "HSUICanvas.h"
#include "HSUITheme.h"

#include <eden/HarmonyMetrics.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * Secure / Plain Text Field Buffer (Never reallocs; wipes old memory)
 * ========================================================================== */

#define HSUI_TEXTFIELD_DEFAULT_INITIAL_CAP 64u
#define HSUI_TEXTFIELD_DEFAULT_MAX_BYTES 4096u

/*
 * Optional allocator hooks for HSUITextFieldState (NULL = standard malloc/free).
 * Primarily allows unit tests to verify under ASan that old buffers are fully
 * zero-wiped BEFORE freeFn() is called on grow, clear, or destroy.
 */
typedef struct HSUITextFieldAllocator {
    void *ctx;
    void *(*allocFn)(void *ctx, size_t size);
    void (*freeFn)(void *ctx, void *ptr, size_t size);
} HSUITextFieldAllocator;

typedef struct HSUITextFieldState {
    char *buffer; /* Heap buffer; NEVER grown via realloc(). */
    size_t byteLen;
    size_t capacity;
    size_t maxBytes;
    size_t caretByteOffset;
    bool secure; /* Masks display with U+2022; never logs plaintext. */
    HSUITextFieldAllocator allocator;
} HSUITextFieldState;

/* Initialize a text field buffer (allocator may be NULL). */
bool HSUITextFieldInit(HSUITextFieldState *field, bool secure, size_t maxBytes,
                       const HSUITextFieldAllocator *allocator);

/* Securely wipe and free all memory held by field. Safe to call multiple times. */
void HSUITextFieldDestroy(HSUITextFieldState *field);

/* Securely wipe contents and reset caret to 0 (keeps capacity allocated). */
void HSUITextFieldClear(HSUITextFieldState *field);

/* Insert UTF-8 text (including paste) at caretByteOffset. Strips CR/LF for
 * single-line shell fields. Grows via alloc-new -> copy -> wipe-old -> free-old
 * (NEVER realloc). Returns false if maxBytes or allocation fails. */
bool HSUITextFieldInsertText(HSUITextFieldState *field, const char *utf8, size_t byteLen);

/* Caret movement & editing (UTF-8 codepoint boundary aware). */
void HSUITextFieldMoveCaretLeft(HSUITextFieldState *field);
void HSUITextFieldMoveCaretRight(HSUITextFieldState *field);
void HSUITextFieldMoveCaretHome(HSUITextFieldState *field);
void HSUITextFieldMoveCaretEnd(HSUITextFieldState *field);
bool HSUITextFieldDeleteBackward(HSUITextFieldState *field);
bool HSUITextFieldDeleteForward(HSUITextFieldState *field);

/* Read-only pointer to current NUL-terminated UTF-8 text (empty string if empty). */
const char *HSUITextFieldGetText(const HSUITextFieldState *field);

/* ==========================================================================
 * Popover / Menu Control Items
 * ========================================================================== */

typedef enum HSUIControlKind {
    HSUIControlKindHeader = 0,
    HSUIControlKindSeparator = 1,
    HSUIControlKindSwitch = 2,
    HSUIControlKindSlider = 3,
    HSUIControlKindMenuRow = 4,
    HSUIControlKindTextField = 5
} HSUIControlKind;

typedef struct HSUIPopoverItem {
    HSUIControlKind kind;
    int32_t itemId;
    bool enabled;

    const char *label;         /* Primary text (Header, Switch, Slider, MenuRow, TextField) */
    const char *secondaryText; /* Subtitle / value readout / secondary menu text */
    const char *shortcutText;  /* MenuRow shortcut (supports ⌘⇧⌥⌃ glyphs) */
    const char *symbolName;    /* Optional CoreUI symbol name */
    const char *placeholder;   /* TextField placeholder when empty */

    bool checked;     /* Switch on/off OR MenuRow checkmark */
    bool hasSubmenu;  /* MenuRow trailing chevron */
    bool destructive; /* MenuRow destructive tint (uses theme systemRed) */

    double sliderValue; /* Slider current value */
    double sliderMin;   /* Slider min (if max <= min, defaults to [0.0, 1.0]) */
    double sliderMax;   /* Slider max */
    double sliderStep;  /* Keyboard / scroll step (if <= 0, defaults to 5% of range) */

    HSUITextFieldState *textField; /* Required for HSUIControlKindTextField */
} HSUIPopoverItem;

/* ==========================================================================
 * Single-Pass Layout Result (Shared by Drawing & Hit Testing)
 * ========================================================================== */

#define HSUI_LAYOUT_MAX_ITEMS 64u

typedef struct HSUILayoutItem {
    HSUIControlKind kind;
    int32_t itemId;
    bool enabled;
    bool interactive;

    HSUIRectPt framePt;         /* Full row bounding box in popover-local points */
    HSUIRectPt hitRectPt;       /* Interactive hit box (height >= HM_MIN_HIT_TARGET_PT) */
    HSUIRectPt iconRectPt;      /* Leading symbol or checkmark box */
    HSUIRectPt primaryRectPt;   /* Primary label / slider track / text field input box */
    HSUIRectPt secondaryRectPt; /* Switch pill / secondary label / shortcut box */
    HSUIRectPt accessoryRectPt; /* Trailing submenu chevron / slider value box */
    double knobRadiusPt;        /* Slider thumb radius (0 for non-sliders) */
} HSUILayoutItem;

typedef struct HSUILayoutResult {
    bool valid;
    uint32_t surfaceKind; /* HM_SHELL_SURFACE_POPOVER or HM_SHELL_SURFACE_MENU */
    double widthPt;
    double totalHeightPt;
    double cornerRadiusPt;
    double paddingXPt;
    double paddingYPt;
    size_t itemCount;
    HSUILayoutItem items[HSUI_LAYOUT_MAX_ITEMS];
} HSUILayoutResult;

/* Compute popover or menu layout strictly from theme metrics + HarmonyMetrics.h.
 * Both HSUIControlsDraw() and HSUIControlsHitTest() consume this exact struct. */
bool HSUIPopoverLayoutCompute(const HSUITheme *theme, uint32_t surfaceKind, double widthPt,
                              const HSUIPopoverItem *items, size_t itemCount,
                              HSUILayoutResult *outLayout);

/* ==========================================================================
 * Interaction State & Input Events
 * ========================================================================== */

typedef enum HSUIKeyCode {
    HSUIKeyNone = 0,
    HSUIKeyLeft = 1,
    HSUIKeyRight = 2,
    HSUIKeyUp = 3,
    HSUIKeyDown = 4,
    HSUIKeyReturn = 5,
    HSUIKeyEscape = 6,
    HSUIKeyBackspace = 7,
    HSUIKeyDelete = 8,
    HSUIKeySpace = 9,
    HSUIKeyHome = 10,
    HSUIKeyEnd = 11,
    HSUIKeyTab = 12
} HSUIKeyCode;

typedef enum HSUIControlEventKind {
    HSUIControlEventNone = 0,
    HSUIControlEventSwitchToggled = 1,
    HSUIControlEventSliderChanged = 2,
    HSUIControlEventMenuRowActivated = 3,
    HSUIControlEventTextFieldChanged = 4,
    HSUIControlEventTextFieldSubmit = 5,
    HSUIControlEventTextFieldCancel = 6,
    HSUIControlEventFocusChanged = 7,
    HSUIControlEventDismissRequested = 8
} HSUIControlEventKind;

typedef struct HSUIControlEvent {
    HSUIControlEventKind kind;
    int32_t itemIndex; /* -1 if none */
    int32_t itemId;
    bool boolValue;     /* Switch new state */
    double doubleValue; /* Slider new value */
} HSUIControlEvent;

typedef struct HSUIControlsState {
    int32_t hoveredIndex;  /* -1 if none */
    int32_t focusedIndex;  /* -1 if none */
    int32_t capturedIndex; /* -1 if none (pointer capture for slider drag / switch press) */
    bool pointerDown;
    bool caretVisible; /* Defaults to true when initialized via HSUIControlsStateInit */
} HSUIControlsState;

void HSUIControlsStateInit(HSUIControlsState *state);

/* Hit-test strictly against layout->items[i].hitRectPt. Returns item index or -1. */
int32_t HSUIControlsHitTest(const HSUILayoutResult *layout, HSUIPointPt pt);

/* Pointer interaction (uses layout->items[i].hitRectPt and primaryRectPt). */
bool HSUIControlsHandlePointerDown(const HSUILayoutResult *layout, HSUIPopoverItem *items,
                                   HSUIControlsState *state, HSUIPointPt pt,
                                   HSUIControlEvent *outEvent);

bool HSUIControlsHandlePointerMove(const HSUILayoutResult *layout, HSUIPopoverItem *items,
                                   HSUIControlsState *state, HSUIPointPt pt,
                                   HSUIControlEvent *outEvent);

bool HSUIControlsHandlePointerUp(const HSUILayoutResult *layout, HSUIPopoverItem *items,
                                 HSUIControlsState *state, HSUIPointPt pt,
                                 HSUIControlEvent *outEvent);

/* Scroll wheel interaction (adjusts hovered or focused slider). */
bool HSUIControlsHandleScroll(const HSUILayoutResult *layout, HSUIPopoverItem *items,
                              HSUIControlsState *state, HSUIPointPt pt, double deltaX,
                              double deltaY, HSUIControlEvent *outEvent);

/* Keyboard interaction (TextField caret/Left/Right/Return/Esc, Slider Left/Right/Up/Down,
 * MenuRow Up/Down/Return, Switch Space/Return). */
bool HSUIControlsHandleKeyDown(const HSUILayoutResult *layout, HSUIPopoverItem *items,
                               HSUIControlsState *state, HSUIKeyCode key,
                               HSUIControlEvent *outEvent);

/* Text input / paste routed to currently focused TextField via HSUITextFieldInsertText(). */
bool HSUIControlsHandleTextInput(const HSUILayoutResult *layout, HSUIPopoverItem *items,
                                 HSUIControlsState *state, const char *utf8, size_t byteLen,
                                 HSUIControlEvent *outEvent);

/* ==========================================================================
 * Drawing (Strictly Consumes HSUILayoutResult + Live HSUITheme)
 * ========================================================================== */

bool HSUIControlsDraw(HSUICanvas *canvas, const HSUITheme *theme, const HSUIPopoverItem *items,
                      const HSUILayoutResult *layout, const HSUIControlsState *state);

#ifdef __cplusplus
}
#endif

#endif /* HARMONY_SHELL_UI_CONTROLS_H */
