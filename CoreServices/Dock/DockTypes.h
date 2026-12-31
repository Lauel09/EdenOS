/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockTypes.h -- Vocabulary shared by the Swift DockCore, the Objective-C
 * render/adapters and the C texture code.  This header is deliberately free
 * of EdenOS-only includes so Swift's Clang importer can read it while the
 * Objective-C side compiles it against the EdenOS SDK.
 */

#ifndef DOCK_TYPES_H
#define DOCK_TYPES_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Shared constants ---- */

#define DOCK_WINDOW_LEVEL 20
#define DOCK_SCHEMA_VERSION 1
#define DOCK_MAX_TILE_TEXT 160
#define DOCK_MAX_PATH_CHARS 1024
#define DOCK_MAX_BUNDLE_ID_CHARS 160
#define DOCK_MAX_HARMONY_ID_CHARS 48
#define DOCK_MAX_BADGE_CHARS 16

/* Tile kinds (plist tile-type is mapped to these in DockCore). */
enum {
    DOCK_TILE_KIND_APPLICATION = 0,
    DOCK_TILE_KIND_FOLDER = 1,
    DOCK_TILE_KIND_FILE = 2,
    DOCK_TILE_KIND_URL = 3,
    DOCK_TILE_KIND_MINIMIZED_WINDOW = 4,
    DOCK_TILE_KIND_TRASH = 5,
    DOCK_TILE_KIND_SEPARATOR = 6,
    DOCK_TILE_KIND_SPACER = 7,
    DOCK_TILE_KIND_FLEX_SPACER = 8,
    DOCK_TILE_KIND_SMALL_SPACER = 9,
    DOCK_TILE_KIND_UNKNOWN = 10
};

/* Sections of the bar, in visual order:
 * pinned apps -> recent apps -> others (folders/files/URLs/spacers) -> Trash. */
enum {
    DOCK_SECTION_APPLICATIONS = 0,
    DOCK_SECTION_RECENTS = 1,
    DOCK_SECTION_OTHERS = 2,
    DOCK_SECTION_SPECIAL = 3
};

enum {
    DOCK_ORIENTATION_BOTTOM = 0,
    DOCK_ORIENTATION_LEFT = 1,
    DOCK_ORIENTATION_RIGHT = 2
};

/* Folder tile viewAs / displayAs / arrangement value domains. */
enum {
    DOCK_STACK_VIEW_AUTOMATIC = 0,
    DOCK_STACK_VIEW_FAN = 1,
    DOCK_STACK_VIEW_GRID = 2,
    DOCK_STACK_VIEW_LIST = 3
};
enum {
    DOCK_STACK_DISPLAY_AS_STACK = 0,
    DOCK_STACK_DISPLAY_AS_FOLDER = 1
};
enum {
    DOCK_ARRANGE_NAME = 1,
    DOCK_ARRANGE_DATE_ADDED = 2,
    DOCK_ARRANGE_DATE_MODIFIED = 3,
    DOCK_ARRANGE_DATE_CREATED = 4,
    DOCK_ARRANGE_KIND = 5
};

/* Context-menu command numbers and folder command mappings. */
enum {
    DOCK_CMD_OPEN = 1000,
    DOCK_CMD_EMPTY_TRASH = 1001,
    DOCK_CMD_KEEP_IN_DOCK = 1002,
    DOCK_CMD_QUIT = 1003,
    DOCK_CMD_REMOVE_FROM_DOCK = 1004,
    DOCK_CMD_SHOW_IN_FINDER = 1005,
    DOCK_CMD_HIDE = 1006,
    DOCK_CMD_HIDE_OTHERS = 1007,
    DOCK_CMD_FORCE_QUIT = 1024,
    DOCK_CMD_OPEN_MINIMIZED = 1025,
    DOCK_CMD_OPEN_AT_LOGIN = 1034,
    DOCK_CMD_SHOW_ALL_WINDOWS = 1043,
    DOCK_CMD_SHOW_RECENTS = 1044
};
enum {
    DOCK_CMD_ARRANGE_NAME = 3001,       /* -> arrangement 1 */
    DOCK_CMD_ARRANGE_DATE_ADDED = 3002, /* -> arrangement 2 */
    DOCK_CMD_ARRANGE_DATE_CREATED = 3003, /* -> arrangement 4 */
    DOCK_CMD_ARRANGE_DATE_MODIFIED = 3004, /* -> arrangement 3 */
    DOCK_CMD_ARRANGE_KIND = 3006        /* -> arrangement 5 */
};
enum {
    DOCK_CMD_VIEW_AUTOMATIC = 6001, /* -> showas 0 */
    DOCK_CMD_VIEW_FAN = 6002,       /* -> showas 1 */
    DOCK_CMD_VIEW_GRID = 6003,      /* -> showas 2 */
    DOCK_CMD_VIEW_LIST = 6004       /* -> showas 3 */
};
enum {
    DOCK_CMD_DISPLAY_AS_FOLDER = 7001, /* -> displayas 1 */
    DOCK_CMD_DISPLAY_AS_STACK = 7002   /* -> displayas 0 */
};
/* Dock-background and Dock-menu commands.  They live in a separate range that
 * cannot collide with the tile and stack menu command IDs above. */
enum {
    DOCK_CMD_DOCK_AUTOHIDE = 5001,
    DOCK_CMD_DOCK_MAGNIFY = 5002,
    DOCK_CMD_DOCK_POSITION_LEFT = 5003,
    DOCK_CMD_DOCK_POSITION_BOTTOM = 5004,
    DOCK_CMD_DOCK_POSITION_RIGHT = 5005,
    DOCK_CMD_DOCK_SHOW_RECENTS = 5006,
    DOCK_CMD_DOCK_PREFERENCES = 5007
};
/* Stack list menus: DOCK_CMD_STACK_ITEM_BASE + index of the scanned entry. */
#define DOCK_CMD_STACK_ITEM_BASE 8000

/* ---- Geometry / colour value types -------------------------------------- */

typedef struct DockColor {
    double r, g, b, a; /* straight (non-premultiplied) sRGB, each 0..1 */
} DockColor;

typedef struct DockPoint {
    double x, y;
} DockPoint;

typedef struct DockSize {
    double width, height;
} DockSize;

typedef struct DockRect {
    double x, y, width, height;
} DockRect;

/* ---- Live Harmony theme snapshot consumed by textures and DockCore ------- */

typedef struct DockTheme {
    int32_t valid;
    int32_t dark;
    int32_t classic;        /* Harmony Classic: solid metallic, never blurs */
    int32_t backdropBlur;   /* HSUITheme.backdropBlurEnabled */
    int32_t reduceMotion;
    int32_t highContrast;
    int32_t family;         /* CUIHarmonyThemeFamily */
    int32_t accent;         /* CUIHarmonyAccent */
    char themeId[64];

    /* Text and strokes */
    DockColor label;
    DockColor secondaryLabel;
    DockColor shadow;
    DockColor separator;

    /* Shelf material */
    DockColor shelfBase;
    DockColor shelfHighlight;
    DockColor shelfShadow;
    DockColor shelfStroke;

    /* Hover label (cartouche) */
    DockColor labelBackground;
    DockColor labelStroke;

    /* Accent and state */
    DockColor accentFill;
    DockColor accentText;
    DockColor indicatorIdle;
    DockColor indicatorActive;

    /* Badge */
    DockColor badgeBackground;
    DockColor badgeText;

    /* Expanded stacks */
    DockColor stackBackground;
    DockColor stackStroke;

    /* Menu preview tokens (list stacks are real NSMenus; these are only used
     * when DockCore needs to describe a menu-styled surface). */
    DockColor menuBackground;
    DockColor menuSelectionTop;
    DockColor menuSelectionBottom;

    /* Metrics, logical points */
    double dockCornerRadius;
    double tooltipCornerRadius;
    double stackCornerRadius;
    double edgeMargin;
    double outerPad;
    double pillExtraCross;
    double baselineInset;
    double borderWidth;
    double spacingUnit;
    double captionFontSize;
    double bodyFontSize;
} DockTheme;

/* ---- Renderer input (produced by DockCore layout, in backing pixels) ----- */

enum {
    DOCK_ICON_SOURCE_GENERIC = 0,
    DOCK_ICON_SOURCE_APPLICATION = 1,
    DOCK_ICON_SOURCE_FILE = 2,
    DOCK_ICON_SOURCE_FOLDER = 3,
    DOCK_ICON_SOURCE_TRASH = 4,
    DOCK_ICON_SOURCE_MINIMIZED_WINDOW = 5,
    DOCK_ICON_SOURCE_URL = 6
};

enum {
    DOCK_ICON_FLAG_TRASH_FULL = 1 << 0,
    DOCK_ICON_FLAG_IS_PACKAGE = 1 << 1
};

#define DOCK_RENDER_TILE_HAS_BADGE (1u << 0)
#define DOCK_RENDER_TILE_IS_SEPARATOR (1u << 1)
#define DOCK_RENDER_TILE_PRESSED (1u << 2)
#define DOCK_RENDER_TILE_DRAGGING (1u << 3)
#define DOCK_RENDER_TILE_NO_SHELF (1u << 4)

typedef struct DockRenderTile {
    uint32_t tileID;
    int32_t kind;
    uint32_t flags;

    /* Pixel coordinates, top-left origin of the display's backing store. */
    double centerX, centerY;   /* icon quad centre (incl. bounce, press, auto-hide) */
    double drawSize;           /* icon quad edge length in pixels */
    double opacity;
    double pressScale;         /* extra scale applied on top of drawSize (spring) */

    /* Running indicator */
    double indicatorOpacity;
    double indicatorCenterX, indicatorCenterY;
    double indicatorDiameter;
    int32_t indicatorActive;

    /* Badge (optional) */
    double badgeOpacity;
    double badgeCenterX, badgeCenterY, badgeHeight;
    char badgeText[DOCK_MAX_BADGE_CHARS];

    /* Download / task progress (optional; < 0 hides it) */
    double progress;
    double progressOpacity;
    double progressCenterX, progressCenterY, progressWidth, progressHeight;

    /* Icon texture request.  The renderer hashes these fields into its cache
     * key and only consults them on a cache miss or key change. */
    int32_t iconSource;
    int32_t iconFamily;
    int32_t iconFlags;
    double iconPointSize;      /* logical size the texture is rendered for (max magnified size) */
    char iconPath[DOCK_MAX_PATH_CHARS];
    char iconHarmonyId[DOCK_MAX_HARMONY_ID_CHARS];
    char iconBundleID[DOCK_MAX_BUNDLE_ID_CHARS];
} DockRenderTile;

typedef struct DockRenderSeparator {
    double centerX, centerY;
    double width, height;      /* full pixel size of the hairline quad */
    double opacity;
    int32_t orientation;       /* 0 horizontal hairline (bottom dock), 1 vertical (side dock) */
} DockRenderSeparator;

typedef struct DockRenderBar {
    double shelfX, shelfY, shelfW, shelfH; /* pixel frame of the shelf layer */
    double shelfOpacity;
    double cornerRadius;       /* pixel corner radius for compositors that honour it */
    int32_t orientation;
    int32_t visible;
} DockRenderBar;

typedef struct DockRenderLabel {
    double centerX, centerY;   /* pixel centre of the hover label quad */
    double width, height;      /* pixel size of the label texture quad */
    double opacity;
    int32_t visible;
    char text[DOCK_MAX_TILE_TEXT];
} DockRenderLabel;

typedef struct DockRenderStackItem {
    uint32_t entryIndex;
    double centerX, centerY;   /* pixel centre of the item icon quad */
    double drawSize;           /* pixel edge length */
    double opacity;
    int32_t iconSource;
    int32_t iconFamily;
    int32_t iconFlags;
    double iconPointSize;
    double labelOpacity;       /* icons only; list stacks use NSMenu */
    char iconPath[DOCK_MAX_PATH_CHARS];
    char iconHarmonyId[DOCK_MAX_HARMONY_ID_CHARS];
    char iconBundleID[DOCK_MAX_BUNDLE_ID_CHARS];
} DockRenderStackItem;

typedef struct DockRenderStack {
    int32_t visible;
    int32_t viewAs;            /* DOCK_STACK_VIEW_FAN or _GRID */
    double panelX, panelY, panelW, panelH; /* pixel frame of the stack panel */
    double panelOpacity;
    double cornerRadius;       /* pixel radius */
    int32_t orientation;
    uint32_t itemCount;
    const DockRenderStackItem *items;
} DockRenderStack;

typedef struct DockRenderFrame {
    uint64_t generation;       /* monotonically increasing frame number */
    DockRenderBar bar;
    DockRenderLabel label;
    DockRenderStack stack;     /* stack.items may be NULL when hidden */
    uint32_t tileCount;
    const DockRenderTile *tiles;
    uint32_t separatorCount;
    const DockRenderSeparator *separators;
} DockRenderFrame;

/* ---- Small helpers shared across C/ObjC translation units --------------- */

static inline DockColor DockColorMake(double r, double g, double b, double a) {
    DockColor c;
    c.r = r;
    c.g = g;
    c.b = b;
    c.a = a;
    return c;
}

#ifdef __cplusplus
}
#endif

#endif /* DOCK_TYPES_H */
