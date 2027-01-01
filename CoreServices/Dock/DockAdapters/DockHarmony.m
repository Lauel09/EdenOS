/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockHarmony.m -- HarmonyShellUI theme bridge.
 *
 * Subscribes to HSUIThemeObserver (notify-driven, zero polling) and maps the
 * live Harmony palette + Dock metrics into the plain C DockTheme snapshot
 * consumed by DockCore and the texture/icon rasterizers.  No colour here is
 * hardcoded when a live theme is available: everything comes from the
 * resolved HSUITheme tokens; the only literals are alpha/emphasis tweaks.
 */

#import "DockHarmony.h"
#import "HarmonyShellUI/HSUITheme.h"
#import <pthread.h>

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static HSUIThemeObserver *g_observer = NULL;
static dispatch_queue_t g_queue = NULL;
static void (^g_handler)(void) = NULL;
static DockTheme g_current;
static uint64_t g_generation = 0;
static BOOL g_hasTheme = NO;

/* ---- Colour helpers ------------------------------------------------------ */

static DockColor dock_color_from_hsui(HSUIColor c, double alphaScale) {
    double a = c.a * alphaScale;
    if (a < 0.0) a = 0.0;
    if (a > 1.0) a = 1.0;
    DockColor out;
    out.r = c.r < 0 ? 0 : (c.r > 1 ? 1 : c.r);
    out.g = c.g < 0 ? 0 : (c.g > 1 ? 1 : c.g);
    out.b = c.b < 0 ? 0 : (c.b > 1 ? 1 : c.b);
    out.a = a;
    return out;
}

static DockColor dock_color_mix(DockColor a, DockColor b, double t) {
    DockColor o;
    o.r = a.r + (b.r - a.r) * t;
    o.g = a.g + (b.g - a.g) * t;
    o.b = a.b + (b.b - a.b) * t;
    o.a = a.a + (b.a - a.a) * t;
    return o;
}

static DockColor dock_color_alpha(DockColor c, double alpha) {
    c.a = alpha < 0 ? 0 : (alpha > 1 ? 1 : alpha);
    return c;
}

/* ---- HSUITheme -> DockTheme --------------------------------------------- */

static void dock_harmony_map(const HSUITheme *t, DockTheme *out) {
    memset(out, 0, sizeof(*out));
    out->valid = t->valid ? 1 : 0;
    out->dark = t->dark ? 1 : 0;
    out->classic = (t->family == CUIHarmonyThemeFamilyClassic) ? 1 : 0;
    out->backdropBlur = t->backdropBlurEnabled ? 1 : 0;
    out->reduceMotion = t->reduceMotion ? 1 : 0;
    out->highContrast = t->highContrast ? 1 : 0;
    out->family = (int32_t)t->family;
    out->accent = (int32_t)t->accent;
    strlcpy(out->themeId, t->themeId, sizeof(out->themeId));

    const HSUIThemePalette *p = &t->palette;
    const HSUIThemeMetrics *m = &t->metrics;

    /* Text + strokes */
    out->label = dock_color_from_hsui(p->label, 1.0);
    out->secondaryLabel = dock_color_from_hsui(p->secondaryLabel, 1.0);
    out->shadow = DockColorMake(0.0, 0.0, 0.0, t->dark ? 0.55 : 0.32);
    out->separator = dock_color_from_hsui(p->separator, t->highContrast ? 0.85 : 0.55);

    /* Shelf material: Harmony window/titlebar tokens.  Classic family is the
     * solid metallic look and never blurs; Modern family is translucent and
     * only opts into blur when the theme enables backdrop blur. */
    DockColor winBg = dock_color_from_hsui(p->windowBackground, 1.0);
    DockColor titleTop = dock_color_from_hsui(p->titlebarBackground, 1.0);
    DockColor titleBottom = dock_color_from_hsui(p->titlebarBottom, 1.0);
    DockColor ctrlTop = dock_color_from_hsui(p->controlButtonTop, 1.0);
    DockColor ctrlBottom = dock_color_from_hsui(p->controlButtonBottom, 1.0);
    DockColor ctrlBorder = dock_color_from_hsui(p->controlButtonBorder, 1.0);
    if (out->classic) {
        out->shelfBase = dock_color_alpha(dock_color_mix(ctrlTop, titleBottom, 0.45), 0.90);
        out->shelfHighlight = dock_color_alpha(dock_color_mix(ctrlTop, titleTop, 0.4), 0.96);
        out->shelfShadow = dock_color_alpha(dock_color_mix(ctrlBottom, winBg, 0.35), 0.94);
        out->shelfStroke = dock_color_alpha(ctrlBorder, t->highContrast ? 0.95 : 0.72);
    } else if (t->highContrast) {
        out->shelfBase = dock_color_alpha(dock_color_mix(titleTop, winBg, 0.35), 0.90);
        out->shelfHighlight = dock_color_alpha(dock_color_mix(titleTop, ctrlTop, 0.25), 0.92);
        out->shelfShadow = dock_color_alpha(dock_color_mix(titleBottom, winBg, 0.5), 0.94);
        out->shelfStroke = dock_color_alpha(dock_color_mix(dock_color_from_hsui(p->separator, 1.0),
                                                          dock_color_from_hsui(p->label, 1.0), 0.25),
                                            0.85);
    } else {
        /* Modern FluidTouch Dock: leave interior completely transparent so
         * SkyLightServer's SL_BACKDROP_MATERIAL_DOCK renders FluidTouch optical
         * glass directly behind the icons, while DockRenderService draws a
         * single crisp luminous glass rim. */
        out->shelfBase = DockColorMake(1.0, 1.0, 1.0, 0.0);
        out->shelfHighlight = DockColorMake(1.0, 1.0, 1.0, 0.0);
        out->shelfShadow = DockColorMake(1.0, 1.0, 1.0, 0.0);
        out->shelfStroke = DockColorMake(1.0, 1.0, 1.0, t->dark ? 0.26 : 0.34);
    }

    /* Hover label cartouche */
    out->labelBackground = dock_color_alpha(dock_color_from_hsui(p->menuBackground, 1.0),
                                            t->dark ? 0.94 : 0.95);
    out->labelStroke = dock_color_alpha(dock_color_from_hsui(p->separator, 1.0), 0.45);

    /* Accent + state */
    out->accentFill = dock_color_from_hsui(p->accent, 1.0);
    out->accentText = dock_color_from_hsui(p->accentText, 1.0);
    out->indicatorIdle = dock_color_alpha(dock_color_from_hsui(p->label, 1.0), 0.45);
    out->indicatorActive = dock_color_from_hsui(p->label, 0.92);

    /* Badge */
    out->badgeBackground = dock_color_from_hsui(p->systemRed, 1.0);
    out->badgeText = DockColorMake(1.0, 1.0, 1.0, 1.0);

    /* Expanded stacks */
    out->stackBackground = dock_color_alpha(dock_color_from_hsui(p->menuBackground, 1.0),
                                           t->dark ? 0.88 : 0.90);
    out->stackStroke = dock_color_alpha(dock_color_from_hsui(p->separator, 1.0), 0.55);

    /* Menu surface tokens (informational; list menus are real NSMenus) */
    out->menuBackground = dock_color_from_hsui(p->menuBackground, 1.0);
    out->menuSelectionTop = dock_color_from_hsui(p->menuSelectionTop, 1.0);
    out->menuSelectionBottom = dock_color_from_hsui(p->menuSelectionBottom, 1.0);

    /* Metrics (logical points), straight from Harmony's dock metrics. */
    out->dockCornerRadius = m->dockCornerRadius > 0 ? m->dockCornerRadius : 21.0;
    out->tooltipCornerRadius = m->tooltipCornerRadius > 0 ? m->tooltipCornerRadius : 8.0;
    out->stackCornerRadius = m->stackCornerRadius > 0 ? m->stackCornerRadius : 12.0;
    out->edgeMargin = m->dockEdgeMargin >= 0 ? m->dockEdgeMargin : 6.0;
    out->outerPad = m->dockOuterPad >= 0 ? m->dockOuterPad : 4.0;
    out->pillExtraCross = m->dockPillExtraCross >= 0 ? m->dockPillExtraCross : 6.0;
    out->baselineInset = m->dockBaselineInset > 0 ? m->dockBaselineInset : 12.0;
    out->borderWidth = m->borderWidth > 0 ? m->borderWidth : 1.0;
    out->spacingUnit = m->spacingUnit > 0 ? m->spacingUnit : 8.0;
    out->captionFontSize = m->captionFontSize > 0 ? m->captionFontSize : 11.0;
    out->bodyFontSize = m->bodyFontSize > 0 ? m->bodyFontSize : 13.0;
}

/* ---- Observer callback (runs on g_queue) -------------------------------- */

static void dock_harmony_observer_cb(const HSUITheme *theme, void *ctx) {
    (void)ctx;
    if (theme == NULL || !theme->valid) {
        return;
    }
    DockTheme mapped;
    dock_harmony_map(theme, &mapped);

    void (^handler)(void) = nil;
    pthread_mutex_lock(&g_lock);
    g_current = mapped;
    g_generation++;
    g_hasTheme = YES;
    handler = g_handler;
    pthread_mutex_unlock(&g_lock);

    if (handler != nil) {
        dispatch_async(dispatch_get_main_queue(), ^{
            handler();
        });
    }
}

/* ---- Service ------------------------------------------------------------- */

@implementation DockHarmonyService

+ (instancetype)sharedService {
    static DockHarmonyService *shared = nil;
    if (shared == nil) {
        shared = [[DockHarmonyService alloc] init];
    }
    return shared;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        HSUITheme fallback;
        if (HSUIThemeLoadFallback(&fallback, false, false)) {
            DockTheme mapped;
            dock_harmony_map(&fallback, &mapped);
            pthread_mutex_lock(&g_lock);
            g_current = mapped;
            g_generation++;
            g_hasTheme = YES;
            pthread_mutex_unlock(&g_lock);
        }
    }
    return self;
}

- (DockTheme)currentTheme {
    DockTheme out;
    pthread_mutex_lock(&g_lock);
    out = g_current;
    pthread_mutex_unlock(&g_lock);
    return out;
}

- (uint64_t)themeGeneration {
    pthread_mutex_lock(&g_lock);
    uint64_t g = g_generation;
    pthread_mutex_unlock(&g_lock);
    return g;
}

- (BOOL)startObservingWithHandler:(void (^)(void))handler {
    pthread_mutex_lock(&g_lock);
    g_handler = handler;
    HSUIThemeObserver *existing = g_observer;
    if (existing == NULL && g_queue == NULL) {
        g_queue = dispatch_queue_create("org.edenos.dock.theme", DISPATCH_QUEUE_SERIAL);
    }
    pthread_mutex_unlock(&g_lock);

    if (existing == NULL) {
        dispatch_queue_t q = g_queue;
        HSUIThemeObserver *obs = HSUIThemeObserverCreate(q, dock_harmony_observer_cb, NULL);
        if (obs == NULL) {
            /* Live theme unavailable: publish the documented Modern fallback
             * (dark flag from system appearance prefs) so the Dock still
             * renders with valid tokens.  The caller sees NO. */
            HSUITheme fb;
            bool dark = false;
            HSUIThemePreferences prefs;
            memset(&prefs, 0, sizeof(prefs));
            if (HSUIThemeReadSystemPreferences(&prefs)) {
                dark = (prefs.appearance == CUIHarmonyAppearanceDark ||
                        prefs.appearance == CUIHarmonyAppearanceHighContrastDark);
            }
            if (HSUIThemeLoadFallback(&fb, dark, false)) {
                DockTheme mapped;
                dock_harmony_map(&fb, &mapped);
                pthread_mutex_lock(&g_lock);
                g_current = mapped;
                g_generation++;
                g_hasTheme = YES;
                pthread_mutex_unlock(&g_lock);
            }
            return NO;
        }
        pthread_mutex_lock(&g_lock);
        if (g_observer == NULL) {
            g_observer = obs;
            obs = NULL;
        }
        pthread_mutex_unlock(&g_lock);
        if (obs != NULL) {
            HSUIThemeObserverDestroy(obs);
        }
        HSUITheme snap;
        if (HSUIThemeObserverGetCurrent(g_observer, &snap) && snap.valid) {
            DockTheme mapped;
            dock_harmony_map(&snap, &mapped);
            pthread_mutex_lock(&g_lock);
            g_current = mapped;
            g_generation++;
            g_hasTheme = YES;
            pthread_mutex_unlock(&g_lock);
        }
    }
    return YES;
}

- (void)stopObserving {
    pthread_mutex_lock(&g_lock);
    HSUIThemeObserver *obs = g_observer;
    g_observer = NULL;
    g_handler = nil;
    pthread_mutex_unlock(&g_lock);
    if (obs != NULL) {
        HSUIThemeObserverDestroy(obs);
    }
}

- (void)refreshNow {
    pthread_mutex_lock(&g_lock);
    HSUIThemeObserver *obs = g_observer;
    pthread_mutex_unlock(&g_lock);
    if (obs != NULL) {
        (void)HSUIThemeObserverRefreshNow(obs);
    }
}

@end
