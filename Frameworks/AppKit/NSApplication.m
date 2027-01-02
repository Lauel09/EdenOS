/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
 * Copyright (C) 2022-2026 Zoe Knox

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <sys/param.h>
#import <mach/mach.h>
extern void _objc_autoreleasePoolPrint(void);
#import <servers/bootstrap.h>
#import <Foundation/NSSocket_bsd.h>
#import <Foundation/NSSelectInputSource.h>
#import <Foundation/NSAppleEventManager.h>
#import <Foundation/NSAppleEventDescriptor.h>
#include <string.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSCell.h>
#import <AppKit/NSView+AutoLayout.h>

#import <AppKit/NSWindow-Private.h>
#import <AppKit/NSPanel.h>
#import <AppKit/NSMenu.h>
#import <AppKit/NSMenuItem.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSEvent_mouse.h>
#import <AppKit/NSModalSessionX.h>
#import <AppKit/NSNibLoading.h>
#import <AppKit/NSStoryboard.h>
#import <AppKit/NSWindowController.h>
#import <AppKit/NSViewController.h>
#import <AppKit/NSPopover.h>
#import <AppKit/NSScreen.h>
#import <AppKit/NSColorPanel.h>
#import <AppKit/NSHelpManager.h>
#import <AppKit/NSTextView.h>
#import <AppKit/NSDisplay.h>
#import <AppKit/NSPageLayout.h>
#import <AppKit/NSDocumentController.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSImageView.h>
#import <AppKit/NSSheetContext.h>
#import <AppKit/NSSystemInfoPanel.h>
#import <AppKit/NSAlert.h>
#import <AppKit/NSWorkspace.h>
#import <AppKit/NSDockTile.h>
#import <CoreGraphics/CGWindow.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSSpellChecker.h>
#import <AppKit/NSStatusItem.h>
#import "NSMenu.subproj/NSMenuBarView.h"
#import <objc/message.h>
#import <objc/runtime.h>
#import <CoreFoundation/CoreFoundation.h>
#import <SkyLight/SkyLight.h>
#import <CoreUI/HarmonyTheme.h>
#import <dispatch/dispatch.h>
#import <notify.h>
#import <os/lock.h>
#import <pthread.h>
#include <fcntl.h>

#include <fcntl.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/socket.h>
#include <stdlib.h>
#include <unistd.h>
#include <eden/HarmonyMetrics.h>
#include <eden/ScrollEvent.h>
#include "../../CoreServices/SystemUIServer/StatusBarIPC.h"
#include "../../CoreServices/SystemUIServer/AppMenuIPC.h"

@interface NSDisplay (EdenScreenRefresh)
- (void)_refreshScreens;
@end

extern const double NSAppKitVersionNumber;
const double NSAppKitVersionNumber = 2575.60;
NSString *const NSAppearanceNameAqua = @"NSAppearanceNameAqua";
NSString *const NSAppearanceNameDarkAqua = @"NSAppearanceNameDarkAqua";
NSString *const NSAppearanceNameVibrantDark = @"NSAppearanceNameVibrantDark";
NSString *const NSAppearanceNameVibrantLight = @"NSAppearanceNameVibrantLight";
NSString *const NSAppearanceNameAccessibilityHighContrastAqua = @"NSAppearanceNameAccessibilityAqua";
NSString *const NSAppearanceNameAccessibilityHighContrastDarkAqua = @"NSAppearanceNameAccessibilityDarkAqua";
NSString *const NSAppearanceNameAccessibilityHighContrastVibrantLight = @"NSAppearanceNameAccessibilityVibrantLight";
NSString *const NSAppearanceNameAccessibilityHighContrastVibrantDark = @"NSAppearanceNameAccessibilityVibrantDark";

typedef struct _EdenAppearanceTLS {
    NSAppearance *explicitAppearance;
    NSAppearance **drawingStack;
    size_t drawingDepth;
    size_t drawingCap;
} _EdenAppearanceTLS;

static pthread_once_t sAppearanceKeyOnce = PTHREAD_ONCE_INIT;
static pthread_key_t sAppearanceTLSKey;

static void _edenAppearanceTLSDestructor(void *ptr) {
    _EdenAppearanceTLS *tls = (_EdenAppearanceTLS *)ptr;
    if (!tls) return;
    [tls->explicitAppearance release];
    for (size_t i = 0; i < tls->drawingDepth; i++) {
        [tls->drawingStack[i] release];
    }
    free(tls->drawingStack);
    free(tls);
}

static void _edenAppearanceInitKey(void) {
    pthread_key_create(&sAppearanceTLSKey, _edenAppearanceTLSDestructor);
}

static _EdenAppearanceTLS *_edenAppearanceTLS(BOOL createIfMissing) {
    pthread_once(&sAppearanceKeyOnce, _edenAppearanceInitKey);
    _EdenAppearanceTLS *tls = (_EdenAppearanceTLS *)pthread_getspecific(sAppearanceTLSKey);
    if (!tls && createIfMissing) {
        tls = (_EdenAppearanceTLS *)calloc(1, sizeof(_EdenAppearanceTLS));
        if (tls) {
            pthread_setspecific(sAppearanceTLSKey, tls);
        }
    }
    return tls;
}

static BOOL _edenReadBoolPref(CFStringRef key, CFStringRef appID, BOOL defaultVal, BOOL *outFound) {
    if (outFound) *outFound = NO;
    CFPropertyListRef val = CFPreferencesCopyAppValue(key, appID);
    if (val == NULL) return defaultVal;
    BOOL res = defaultVal;
    if (CFGetTypeID(val) == CFBooleanGetTypeID()) {
        res = CFBooleanGetValue((CFBooleanRef)val) ? YES : NO;
        if (outFound) *outFound = YES;
    } else if (CFGetTypeID(val) == CFNumberGetTypeID()) {
        int iv = 0;
        if (CFNumberGetValue((CFNumberRef)val, kCFNumberIntType, &iv)) {
            res = (iv != 0);
            if (outFound) *outFound = YES;
        }
    } else if (CFGetTypeID(val) == CFStringGetTypeID()) {
        res = (CFStringCompare((CFStringRef)val, CFSTR("true"), kCFCompareCaseInsensitive) == kCFCompareEqualTo ||
               CFStringCompare((CFStringRef)val, CFSTR("yes"), kCFCompareCaseInsensitive) == kCFCompareEqualTo ||
               CFStringCompare((CFStringRef)val, CFSTR("1"), 0) == kCFCompareEqualTo);
        if (outFound) *outFound = YES;
    }
    CFRelease(val);
    return res;
}

@implementation NSAppearance
static os_unfair_lock sSystemAppearanceLock = OS_UNFAIR_LOCK_INIT;
static BOOL sSystemAppearanceInitialized = NO;
static BOOL sSystemAppearanceIsDark = NO;
static BOOL sSystemIncreaseContrast = NO;
static NSInteger sHarmonyThemeFamily = CUIHarmonyThemeFamilyModern;
static char sHarmonyThemeId[CUI_HARMONY_THEME_ID_MAX] = "modern";
static uint32_t sHarmonyThemeGeneration = 0;
static CGFloat sHarmonyMenuBarHeight = HM_MENUBAR_HEIGHT_PT;
static CGFloat sHarmonyMenuBarSelectionRadius = 12.0;
static CGFloat sHarmonyMenuBarSelectionInsetY = 3.0;
static NSInteger sHarmonyAccent = CUIHarmonyAccentTeal;
static BOOL sHarmonyBackdropBlur = NO;
static NSAppearance *sCachedAqua = nil;
static NSAppearance *sCachedDarkAqua = nil;
static NSAppearance *sCachedHCAqua = nil;
static NSAppearance *sCachedHCDarkAqua = nil;

+ (void)_refreshSystemAppearance {
    CFPreferencesAppSynchronize(kCFPreferencesAnyApplication);
    CFPreferencesAppSynchronize(CFSTR("org.edenos.Harmony"));
    CFPreferencesAppSynchronize(CFSTR("com.apple.universalaccess"));

    CFPropertyListRef style = CFPreferencesCopyAppValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication);
    BOOL isDark = NO;
    if (style != NULL) {
        if (CFGetTypeID(style) == CFStringGetTypeID()) {
            isDark = (CFStringCompare((CFStringRef)style, CFSTR("Dark"), kCFCompareCaseInsensitive) == kCFCompareEqualTo);
        }
        CFRelease(style);
    }

    char reqThemeId[CUI_HARMONY_THEME_ID_MAX] = "modern";
    CFPropertyListRef idVal = CFPreferencesCopyAppValue(CFSTR("ThemeId"), CFSTR("org.edenos.Harmony"));
    if (idVal != NULL) {
        if (CFGetTypeID(idVal) == CFStringGetTypeID()) {
            char buf[CUI_HARMONY_THEME_ID_MAX] = {0};
            if (CFStringGetCString((CFStringRef)idVal, buf, (CFIndex)sizeof(buf),
                                   kCFStringEncodingUTF8) &&
                buf[0] != '\0') {
                snprintf(reqThemeId, sizeof(reqThemeId), "%s", buf);
            }
        }
        CFRelease(idVal);
    } else {
        CFPropertyListRef famVal = CFPreferencesCopyAppValue(CFSTR("ThemeFamily"), CFSTR("org.edenos.Harmony"));
        if (famVal != NULL) {
            if (CFGetTypeID(famVal) == CFStringGetTypeID()) {
                char buf[CUI_HARMONY_THEME_ID_MAX] = {0};
                if (CFStringGetCString((CFStringRef)famVal, buf, (CFIndex)sizeof(buf),
                                       kCFStringEncodingUTF8) &&
                    buf[0] != '\0') {
                    snprintf(reqThemeId, sizeof(reqThemeId), "%s", buf);
                }
            }
            CFRelease(famVal);
        }
    }
    char resolvedThemeId[CUI_HARMONY_THEME_ID_MAX] = "modern";
    (void)CUIHarmonyThemeResolveId(reqThemeId, resolvedThemeId, sizeof(resolvedThemeId));
    NSInteger family = (NSInteger)CUIHarmonyThemeLegacyFamilyFromId(resolvedThemeId);
    CGFloat menuBarHeight = (CGFloat)HM_MENUBAR_HEIGHT_PT;
    double menuBarHeightVal = 0.0;
    if (CUIHarmonyThemeGetMetricForId(resolvedThemeId, "menuBarHeight", &menuBarHeightVal) &&
        menuBarHeightVal > 0.0)
        menuBarHeight = (CGFloat)menuBarHeightVal;
    CGFloat menuBarSelectionRadius = 12.0;
    double menuBarSelectionRadiusVal = 0.0;
    if (CUIHarmonyThemeGetMetricForId(resolvedThemeId, "menuBarSelectionRadius",
                                       &menuBarSelectionRadiusVal) &&
        menuBarSelectionRadiusVal >= 0.0)
        menuBarSelectionRadius = (CGFloat)menuBarSelectionRadiusVal;
    CGFloat menuBarSelectionInsetY = 3.0;
    double menuBarSelectionInsetYVal = 0.0;
    if (CUIHarmonyThemeGetMetricForId(resolvedThemeId, "menuBarSelectionInsetY",
                                       &menuBarSelectionInsetYVal) &&
        menuBarSelectionInsetYVal >= 0.0)
        menuBarSelectionInsetY = (CGFloat)menuBarSelectionInsetYVal;

    NSInteger accent = CUIHarmonyAccentTeal;
    CFPropertyListRef accVal = CFPreferencesCopyAppValue(CFSTR("AccentColor"), CFSTR("org.edenos.Harmony"));
    if (accVal != NULL) {
        if (CFGetTypeID(accVal) == CFStringGetTypeID()) {
            CFStringRef s = (CFStringRef)accVal;
            if (CFStringCompare(s, CFSTR("Sage"), kCFCompareCaseInsensitive) == kCFCompareEqualTo)
                accent = CUIHarmonyAccentSage;
            else if (CFStringCompare(s, CFSTR("Amber"), kCFCompareCaseInsensitive) == kCFCompareEqualTo)
                accent = CUIHarmonyAccentAmber;
            else if (CFStringCompare(s, CFSTR("Terracotta"), kCFCompareCaseInsensitive) == kCFCompareEqualTo)
                accent = CUIHarmonyAccentTerracotta;
            else if (CFStringCompare(s, CFSTR("Indigo"), kCFCompareCaseInsensitive) == kCFCompareEqualTo)
                accent = CUIHarmonyAccentIndigo;
            else if (CFStringCompare(s, CFSTR("Graphite"), kCFCompareCaseInsensitive) == kCFCompareEqualTo)
                accent = CUIHarmonyAccentGraphite;
            else
                accent = CUIHarmonyAccentTeal;
        }
        CFRelease(accVal);
    }

    BOOL foundBlur = NO;
    BOOL supportsBlur = CUIHarmonyThemeSupportsOptionForId(resolvedThemeId, "backdropBlur") ? YES : NO;
    BOOL defaultBlur = CUIHarmonyThemeDefaultBackdropBlurForId(resolvedThemeId) ? YES : NO;
    BOOL blurEnabled = _edenReadBoolPref(CFSTR("EnableBackdropBlur"), CFSTR("org.edenos.Harmony"), defaultBlur, &foundBlur);
    if (!foundBlur) {
        blurEnabled = defaultBlur;
    }
    if (!supportsBlur) {
        blurEnabled = NO;
    }

    BOOL foundHC = NO;
    BOOL increaseContrast = _edenReadBoolPref(CFSTR("IncreaseContrast"), CFSTR("org.edenos.Harmony"), NO, &foundHC);
    if (!foundHC) {
        increaseContrast = _edenReadBoolPref(CFSTR("increaseContrast"), CFSTR("com.apple.universalaccess"), NO, NULL);
    }

    os_unfair_lock_lock(&sSystemAppearanceLock);
    sSystemAppearanceIsDark = isDark;
    sSystemIncreaseContrast = increaseContrast;
    sHarmonyThemeFamily = family;
    snprintf(sHarmonyThemeId, sizeof(sHarmonyThemeId), "%s", resolvedThemeId);
    sHarmonyMenuBarHeight = menuBarHeight;
    sHarmonyMenuBarSelectionRadius = menuBarSelectionRadius;
    sHarmonyMenuBarSelectionInsetY = menuBarSelectionInsetY;
    sHarmonyThemeGeneration++;
    sHarmonyAccent = accent;
    sHarmonyBackdropBlur = blurEnabled;
    sSystemAppearanceInitialized = YES;
    os_unfair_lock_unlock(&sSystemAppearanceLock);
}

+ (void)_ensureSystemAppearanceInitialized {
    os_unfair_lock_lock(&sSystemAppearanceLock);
    BOOL inited = sSystemAppearanceInitialized;
    os_unfair_lock_unlock(&sSystemAppearanceLock);
    if (!inited) {
        [self _refreshSystemAppearance];
    }
}

+ (NSInteger)_harmonyThemeFamily {
    [self _ensureSystemAppearanceInitialized];
    os_unfair_lock_lock(&sSystemAppearanceLock);
    NSInteger v = sHarmonyThemeFamily;
    os_unfair_lock_unlock(&sSystemAppearanceLock);
    return v;
}

+ (NSString *)_harmonyThemeId {
    [self _ensureSystemAppearanceInitialized];
    char buf[CUI_HARMONY_THEME_ID_MAX];
    os_unfair_lock_lock(&sSystemAppearanceLock);
    snprintf(buf, sizeof(buf), "%s", sHarmonyThemeId);
    os_unfair_lock_unlock(&sSystemAppearanceLock);
    return [NSString stringWithUTF8String:buf];
}

+ (uint32_t)_harmonyThemeGeneration {
    [self _ensureSystemAppearanceInitialized];
    os_unfair_lock_lock(&sSystemAppearanceLock);
    uint32_t g = sHarmonyThemeGeneration;
    os_unfair_lock_unlock(&sSystemAppearanceLock);
    return g;
}

+ (CGFloat)_harmonyMenuBarHeight {
    [self _ensureSystemAppearanceInitialized];
    os_unfair_lock_lock(&sSystemAppearanceLock);
    CGFloat h = sHarmonyMenuBarHeight;
    os_unfair_lock_unlock(&sSystemAppearanceLock);
    return h;
}

+ (CGFloat)_harmonyMenuBarSelectionRadius {
    [self _ensureSystemAppearanceInitialized];
    os_unfair_lock_lock(&sSystemAppearanceLock);
    CGFloat v = sHarmonyMenuBarSelectionRadius;
    os_unfair_lock_unlock(&sSystemAppearanceLock);
    return v;
}

+ (CGFloat)_harmonyMenuBarSelectionInsetY {
    [self _ensureSystemAppearanceInitialized];
    os_unfair_lock_lock(&sSystemAppearanceLock);
    CGFloat v = sHarmonyMenuBarSelectionInsetY;
    os_unfair_lock_unlock(&sSystemAppearanceLock);
    return v;
}

static void _nsAppLoadRGBA(const char *tid, CUIHarmonyAppearance appCode,
                           CUIHarmonyAccent accent, const char *tok,
                           CGFloat out[4], CGFloat dr, CGFloat dg, CGFloat db, CGFloat da) {
    double r = dr, g = dg, b = db, a = da;
    (void)CUIHarmonyThemeCopyColorForId(tid, appCode, accent, tok, &r, &g, &b, &a);
    out[0] = (CGFloat)r;
    out[1] = (CGFloat)g;
    out[2] = (CGFloat)b;
    out[3] = (CGFloat)a;
}

#define NSAPP_CONTROL_THEME_CACHE_CAP 4

typedef struct {
    BOOL valid;
    uint32_t themeGen;
    uint64_t lruTick;
    char themeId[CUI_HARMONY_THEME_ID_MAX];
    CUIHarmonyAppearance appCode;
    CUIHarmonyAccent accent;
    NSHarmonyControlTheme data;
} _NSControlThemeCacheEntry;

static os_unfair_lock sControlThemeCacheLock = OS_UNFAIR_LOCK_INIT;
static _NSControlThemeCacheEntry sControlThemeCache[NSAPP_CONTROL_THEME_CACHE_CAP];
static uint64_t sControlThemeCacheClock = 0;

+ (void)_getHarmonyControlTheme:(NSHarmonyControlTheme *)outTheme
                  forAppearance:(NSAppearance *)appearance {
    if (!outTheme)
        return;
    [self _ensureSystemAppearanceInitialized];
    NSAppearance *eff = appearance ?: [NSAppearance currentDrawingAppearance];
    CUIHarmonyAppearance appCode = eff
        ? (CUIHarmonyAppearance)[eff _harmonyAppearanceCode]
        : CUIHarmonyAppearanceLight;

    char tid[CUI_HARMONY_THEME_ID_MAX];
    uint32_t themeGen = 0;
    CUIHarmonyAccent accent = CUIHarmonyAccentTeal;
    os_unfair_lock_lock(&sSystemAppearanceLock);
    snprintf(tid, sizeof(tid), "%s", sHarmonyThemeId);
    themeGen = sHarmonyThemeGeneration;
    accent = (CUIHarmonyAccent)sHarmonyAccent;
    os_unfair_lock_unlock(&sSystemAppearanceLock);

    os_unfair_lock_lock(&sControlThemeCacheLock);
    int victim = 0;
    uint64_t oldest = UINT64_MAX;
    for (int i = 0; i < NSAPP_CONTROL_THEME_CACHE_CAP; ++i) {
        if (sControlThemeCache[i].valid &&
            sControlThemeCache[i].themeGen == themeGen &&
            sControlThemeCache[i].appCode == appCode &&
            sControlThemeCache[i].accent == accent &&
            strcmp(sControlThemeCache[i].themeId, tid) == 0) {
            sControlThemeCache[i].lruTick = ++sControlThemeCacheClock;
            *outTheme = sControlThemeCache[i].data;
            os_unfair_lock_unlock(&sControlThemeCacheLock);
            return;
        }
        if (!sControlThemeCache[i].valid) {
            victim = i;
            oldest = 0;
        } else if (sControlThemeCache[i].lruTick < oldest) {
            oldest = sControlThemeCache[i].lruTick;
            victim = i;
        }
    }
    os_unfair_lock_unlock(&sControlThemeCacheLock);

    NSHarmonyControlTheme ct;
    memset(&ct, 0, sizeof(ct));
    char sval[CUI_HARMONY_STYLE_NAME_MAX] = {0};
    if (CUIHarmonyThemeGetStyleForId(tid, "button.style", sval, sizeof(sval)))
        ct.buttonClassic = (strcmp(sval, "classic") == 0);
    sval[0] = '\0';
    if (CUIHarmonyThemeGetStyleForId(tid, "menu.style", sval, sizeof(sval)))
        ct.menuClassic = (strcmp(sval, "classic") == 0);
    sval[0] = '\0';
    if (CUIHarmonyThemeGetStyleForId(tid, "popover.style", sval, sizeof(sval)))
        ct.popoverClassic = (strcmp(sval, "classic") == 0);
    sval[0] = '\0';
    if (CUIHarmonyThemeGetStyleForId(tid, "window.style", sval, sizeof(sval)))
        ct.windowClassic = (strcmp(sval, "classic") == 0);

    double mv = 6.0;
    ct.controlCornerRadius = CUIHarmonyThemeGetMetricForId(tid, "controlCornerRadius", &mv) ? (CGFloat)mv : 6.0;
    mv = 9.0;
    ct.menuCornerRadius = CUIHarmonyThemeGetMetricForId(tid, "menuCornerRadius", &mv) ? (CGFloat)mv : 9.0;
    mv = 12.0;
    ct.popoverCornerRadius = CUIHarmonyThemeGetMetricForId(tid, "popoverCornerRadius", &mv) ? (CGFloat)mv : 12.0;
    mv = 1.0;
    ct.borderWidth = CUIHarmonyThemeGetMetricForId(tid, "borderWidth", &mv) ? (CGFloat)mv : 1.0;

    _nsAppLoadRGBA(tid, appCode, accent, "controlButtonTopColor", ct.buttonTop, 1.0, 1.0, 1.0, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "controlButtonBottomColor", ct.buttonBottom, 0.92, 0.92, 0.92, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "controlButtonPressedTopColor", ct.buttonPressedTop, 0.84, 0.84, 0.84, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "controlButtonPressedBottomColor", ct.buttonPressedBottom, 0.78, 0.78, 0.78, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "controlButtonBorderColor", ct.buttonBorder, 0.60, 0.60, 0.60, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "controlButtonAccentTopColor", ct.buttonAccentTop, 0.06, 0.46, 0.43, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "controlButtonAccentBottomColor", ct.buttonAccentBottom, 0.06, 0.46, 0.43, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "controlButtonAccentBorderColor", ct.buttonAccentBorder, 0.0, 0.0, 0.0, 0.20);
    _nsAppLoadRGBA(tid, appCode, accent, "controlCheckTopColor", ct.checkTop, 0.06, 0.46, 0.43, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "controlCheckBottomColor", ct.checkBottom, 0.06, 0.46, 0.43, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "controlCheckGlyphColor", ct.checkGlyph, 1.0, 1.0, 1.0, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "controlFocusGlowInnerColor", ct.focusGlowInner, 0.06, 0.46, 0.43, 0.85);
    _nsAppLoadRGBA(tid, appCode, accent, "controlFocusGlowOuterColor", ct.focusGlowOuter, 0.06, 0.46, 0.43, 0.32);
    _nsAppLoadRGBA(tid, appCode, accent, "menuBackgroundColor", ct.menuBg, 0.98, 0.97, 0.95, 0.96);
    _nsAppLoadRGBA(tid, appCode, accent, "menuSelectionTopColor", ct.menuSelTop, 0.06, 0.46, 0.43, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "menuSelectionBottomColor", ct.menuSelBottom, 0.06, 0.46, 0.43, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "popoverBackgroundColor", ct.popoverBg, 0.96, 0.95, 0.93, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "controlSwitchOffTrackTopColor", ct.switchOffTop, 0.80, 0.80, 0.80, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "controlSwitchOffTrackBottomColor", ct.switchOffBottom, 0.88, 0.88, 0.88, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "controlSwitchThumbTopColor", ct.switchThumbTop, 1.0, 1.0, 1.0, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "controlSwitchThumbBottomColor", ct.switchThumbBottom, 0.92, 0.92, 0.92, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "titlebarBackgroundColor", ct.titlebarTop, 0.93, 0.93, 0.93, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "titlebarBottomColor", ct.titlebarBottom, 0.80, 0.80, 0.80, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "windowTitlebarSeparatorColor", ct.titlebarSep, 0.43, 0.43, 0.43, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "sidebarBackgroundColor", ct.sidebarBg, 0.87, 0.89, 0.92, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "separatorColor", ct.separator, 0.78, 0.78, 0.78, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "windowBackgroundColor", ct.windowBg, 0.93, 0.93, 0.93, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "selectedContentBackgroundColor", ct.selContentBg, 0.06, 0.46, 0.43, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "unemphasizedSelectedContentBackgroundColor", ct.unemphSelContentBg, 0.80, 0.78, 0.73, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "menuBarTopColor", ct.menuBarTop, 0.96, 0.96, 0.96, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "menuBarSeparatorColor", ct.menuBarSep, 0.0, 0.0, 0.0, 0.0);
    _nsAppLoadRGBA(tid, appCode, accent, "labelColor", ct.menuBarLabel, 0.11, 0.10, 0.09, 1.0);
    _nsAppLoadRGBA(tid, appCode, accent, "menuBarSelectionTopColor", ct.menuBarSelTop, 1.0, 1.0, 1.0, 0.35);
    _nsAppLoadRGBA(tid, appCode, accent, "menuBarSelectionTextColor", ct.menuBarSelText, 0.08, 0.07, 0.06, 1.0);

    os_unfair_lock_lock(&sControlThemeCacheLock);
    sControlThemeCache[victim].valid = YES;
    sControlThemeCache[victim].themeGen = themeGen;
    sControlThemeCache[victim].lruTick = ++sControlThemeCacheClock;
    snprintf(sControlThemeCache[victim].themeId, sizeof(sControlThemeCache[victim].themeId), "%s", tid);
    sControlThemeCache[victim].appCode = appCode;
    sControlThemeCache[victim].accent = accent;
    sControlThemeCache[victim].data = ct;
    os_unfair_lock_unlock(&sControlThemeCacheLock);

    *outTheme = ct;
}

+ (NSInteger)_harmonyAccent {
    [self _ensureSystemAppearanceInitialized];
    os_unfair_lock_lock(&sSystemAppearanceLock);
    NSInteger v = sHarmonyAccent;
    os_unfair_lock_unlock(&sSystemAppearanceLock);
    return v;
}

+ (BOOL)_harmonyBackdropBlurEnabled {
    [self _ensureSystemAppearanceInitialized];
    os_unfair_lock_lock(&sSystemAppearanceLock);
    BOOL v = sHarmonyBackdropBlur;
    os_unfair_lock_unlock(&sSystemAppearanceLock);
    return v;
}

+ (BOOL)_harmonyIncreaseContrastEnabled {
    [self _ensureSystemAppearanceInitialized];
    os_unfair_lock_lock(&sSystemAppearanceLock);
    BOOL v = sSystemIncreaseContrast;
    os_unfair_lock_unlock(&sSystemAppearanceLock);
    return v;
}

+ (NSAppearance *)_systemAppearance {
    [self _ensureSystemAppearanceInitialized];
    os_unfair_lock_lock(&sSystemAppearanceLock);
    BOOL isDark = sSystemAppearanceIsDark;
    BOOL isHC = sSystemIncreaseContrast;
    NSAppearance *result = nil;
    if (isDark) {
        if (isHC) {
            if (sCachedHCDarkAqua == nil)
                sCachedHCDarkAqua = [[self alloc] initWithName:NSAppearanceNameAccessibilityHighContrastDarkAqua];
            result = sCachedHCDarkAqua;
        } else {
            if (sCachedDarkAqua == nil)
                sCachedDarkAqua = [[self alloc] initWithName:NSAppearanceNameDarkAqua];
            result = sCachedDarkAqua;
        }
    } else {
        if (isHC) {
            if (sCachedHCAqua == nil)
                sCachedHCAqua = [[self alloc] initWithName:NSAppearanceNameAccessibilityHighContrastAqua];
            result = sCachedHCAqua;
        } else {
            if (sCachedAqua == nil)
                sCachedAqua = [[self alloc] initWithName:NSAppearanceNameAqua];
            result = sCachedAqua;
        }
    }
    os_unfair_lock_unlock(&sSystemAppearanceLock);
    return result;
}

- (NSInteger)_harmonyAppearanceCode {
    NSString *myName = [self name];
    BOOL isDark = ([myName rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location != NSNotFound);
    BOOL isHC = ([myName rangeOfString:@"HighContrast" options:NSCaseInsensitiveSearch].location != NSNotFound);
    if (!isHC && [NSAppearance _harmonyIncreaseContrastEnabled]) {
        isHC = YES;
    }
    if (isDark) {
        return isHC ? CUIHarmonyAppearanceHighContrastDark : CUIHarmonyAppearanceDark;
    }
    return isHC ? CUIHarmonyAppearanceHighContrastLight : CUIHarmonyAppearanceLight;
}

- (instancetype)initWithName:(NSString *)name {
    self = [super init];
    if (self) {
        _name = [name copy];
    }
    return self;
}
- (void)dealloc {
    [_name release];
    [super dealloc];
}
+ (NSAppearance *)appearanceNamed:(NSString *)name {
    return [[[self alloc] initWithName:(name ? name : NSAppearanceNameAqua)] autorelease];
}
+ (NSAppearance *)currentAppearance {
    _EdenAppearanceTLS *tls = _edenAppearanceTLS(NO);
    if (tls && tls->explicitAppearance != nil) {
        return tls->explicitAppearance;
    }
    if (NSApp != nil) {
        NSAppearance *appApp = [NSApp appearance];
        if (appApp != nil) return appApp;
    }
    return [self _systemAppearance];
}
+ (NSAppearance *)currentDrawingAppearance {
    _EdenAppearanceTLS *tls = _edenAppearanceTLS(NO);
    if (tls && tls->drawingDepth > 0) {
        return tls->drawingStack[tls->drawingDepth - 1];
    }
    return [self currentAppearance];
}
+ (void)setCurrentAppearance:(NSAppearance *)appearance {
    _EdenAppearanceTLS *tls = _edenAppearanceTLS(appearance != nil);
    if (!tls) return;
    if (tls->explicitAppearance != appearance) {
        [tls->explicitAppearance release];
        tls->explicitAppearance = [appearance retain];
    }
}
- (NSString *)name {
    return _name ? _name : NSAppearanceNameAqua;
}
- (BOOL)allowsVibrancy {
    NSString *myName = [self name];
    return ([myName rangeOfString:@"Vibrant" options:NSCaseInsensitiveSearch].location != NSNotFound);
}
- (BOOL)isEqual:(id)other {
    if (other == self) return YES;
    if (![other isKindOfClass:[NSAppearance class]]) return NO;
    return [[self name] isEqualToString:[(NSAppearance *)other name]];
}
- (NSUInteger)hash {
    return [[self name] hash];
}
- (NSString *)bestMatchFromAppearancesWithNames:(NSArray *)appearances {
    NSString *myName = [self name];
    if ([appearances containsObject:myName])
        return myName;
    BOOL isDark = ([myName rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location != NSNotFound);
    BOOL isHC = ([myName rangeOfString:@"HighContrast" options:NSCaseInsensitiveSearch].location != NSNotFound);
    if (isDark) {
        if (isHC && [appearances containsObject:NSAppearanceNameAccessibilityHighContrastDarkAqua])
            return NSAppearanceNameAccessibilityHighContrastDarkAqua;
        if (isHC && [appearances containsObject:NSAppearanceNameAccessibilityHighContrastVibrantDark])
            return NSAppearanceNameAccessibilityHighContrastVibrantDark;
        if ([appearances containsObject:NSAppearanceNameDarkAqua]) return NSAppearanceNameDarkAqua;
        if ([appearances containsObject:NSAppearanceNameVibrantDark]) return NSAppearanceNameVibrantDark;
    } else {
        if (isHC && [appearances containsObject:NSAppearanceNameAccessibilityHighContrastAqua])
            return NSAppearanceNameAccessibilityHighContrastAqua;
        if (isHC && [appearances containsObject:NSAppearanceNameAccessibilityHighContrastVibrantLight])
            return NSAppearanceNameAccessibilityHighContrastVibrantLight;
        if ([appearances containsObject:NSAppearanceNameAqua]) return NSAppearanceNameAqua;
        if ([appearances containsObject:NSAppearanceNameVibrantLight]) return NSAppearanceNameVibrantLight;
    }
    return [appearances count] > 0 ? [appearances objectAtIndex:0] : myName;
}
- (void)performAsCurrentDrawingAppearance:(void (^)(void))block {
    if (!block) return;
    _EdenAppearanceTLS *tls = _edenAppearanceTLS(YES);
    if (!tls) {
        block();
        return;
    }
    if (tls->drawingDepth >= tls->drawingCap) {
        size_t newCap = tls->drawingCap ? (tls->drawingCap * 2) : 8;
        NSAppearance **newStack = (NSAppearance **)realloc(tls->drawingStack, newCap * sizeof(NSAppearance *));
        if (!newStack) {
            block();
            return;
        }
        tls->drawingStack = newStack;
        tls->drawingCap = newCap;
    }
    tls->drawingStack[tls->drawingDepth++] = [self retain];
    @try {
        block();
    } @finally {
        if (tls->drawingDepth > 0) {
            NSAppearance *popped = tls->drawingStack[--tls->drawingDepth];
            tls->drawingStack[tls->drawingDepth] = nil;
            [popped release];
        }
    }
}
@end

@interface NSRunningApplication : NSObject {
    pid_t _pid;
    BOOL _active;
    BOOL _hidden;
    BOOL _terminated;
}
+ (NSRunningApplication *)currentApplication;
+ (NSRunningApplication *)runningApplicationWithProcessIdentifier:(pid_t)pid;
+ (NSArray *)runningApplicationsWithBundleIdentifier:(NSString *)bundleIdentifier;
- (BOOL)activateWithOptions:(NSUInteger)options;
- (BOOL)isActive;
- (BOOL)isHidden;
- (BOOL)isFinishedLaunching;
- (BOOL)isTerminated;
- (pid_t)processIdentifier;
- (NSInteger)activationPolicy;
- (NSString *)localizedName;
- (NSString *)bundleIdentifier;
- (NSURL *)bundleURL;
- (NSURL *)executableURL;
- (BOOL)unhide;
- (BOOL)hide;
- (BOOL)terminate;
- (BOOL)forceTerminate;
@end

@implementation NSRunningApplication
static NSRunningApplication *sCurrentRunningApp = nil;
- (instancetype)initWithPID:(pid_t)pid {
    self = [super init];
    if (self) {
        _pid = pid;
        _active = YES;
        _hidden = NO;
        _terminated = NO;
    }
    return self;
}
+ (NSRunningApplication *)currentApplication {
    if (!sCurrentRunningApp)
        sCurrentRunningApp = [[self alloc] initWithPID:getpid()];
    return sCurrentRunningApp;
}
+ (NSRunningApplication *)runningApplicationWithProcessIdentifier:(pid_t)pid {
    if (pid == getpid())
        return [self currentApplication];
    return [[[self alloc] initWithPID:pid] autorelease];
}
+ (NSArray *)runningApplicationsWithBundleIdentifier:(NSString *)bundleIdentifier {
    if (bundleIdentifier == nil) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Invalid parameter not satisfying: bundleIdentifier != nil"];
    }
    if ([bundleIdentifier length] == 0)
        return [NSArray array];
    NSRunningApplication *cur = [self currentApplication];
    NSString *curID = [cur bundleIdentifier];
    if (curID != nil && [curID isEqualToString:bundleIdentifier])
        return [NSArray arrayWithObject:cur];
    return [NSArray array];
}
- (BOOL)activateWithOptions:(NSUInteger)options { (void)options; _active = YES; _hidden = NO; return YES; }
- (BOOL)isActive { return _active; }
- (BOOL)isHidden { return _hidden; }
- (BOOL)isFinishedLaunching { return YES; }
- (BOOL)isTerminated { return _terminated; }
- (pid_t)processIdentifier { return _pid; }
- (NSInteger)activationPolicy {
    if (_pid == getpid() && NSApp != nil)
        return (NSInteger)[NSApp activationPolicy];
    return 0;
}
- (NSString *)localizedName { return [[NSProcessInfo processInfo] processName]; }
- (NSString *)bundleIdentifier { return [[NSBundle mainBundle] bundleIdentifier]; }
- (NSURL *)bundleURL { return [NSURL fileURLWithPath:[[NSBundle mainBundle] bundlePath]]; }
- (NSURL *)executableURL {
    NSString *p = [[NSBundle mainBundle] executablePath];
    return p ? [NSURL fileURLWithPath:p] : nil;
}
- (BOOL)unhide { _hidden = NO; return YES; }
- (BOOL)hide { _hidden = YES; return YES; }
- (BOOL)terminate { _terminated = YES; return YES; }
- (BOOL)forceTerminate { _terminated = YES; return YES; }
@end

static char kEdenAppAppearanceKey;
static char kEdenAppDockMenuKey;
static char kEdenAppServicesMenuKey;
static char kEdenAppServicesProviderKey;
static char kEdenAppServicesSendTypesKey;
static char kEdenAppServicesReturnTypesKey;
static char kEdenAppPreventOrderingKey;
static char kEdenAppCharacterPaletteKey;
static char kEdenAppAttentionRequestKey;
static char kEdenAppRemoteNotificationsRegisteredKey;
static char kEdenAppStatusItemsKey;
static NSApplicationActivationPolicy sEdenActivationPolicy = NSApplicationActivationPolicyRegular;
static NSUInteger sEdenPresentationOptions = 0;

@interface NSView (EdenAppearancePropagation)
- (void)viewDidChangeEffectiveAppearance;
- (void)_notifyEffectiveAppearanceChange;
- (void)_markNeedsDisplayForEffectiveAppearanceChange;
- (void)_propagateEffectiveAppearanceChange;
@end

@interface NSWindow (EdenTitlebarInvalidate)
- (void)_invalidateTitlebar;
- (BOOL)_edenHasFreshAppearanceFlush;
- (void)_edenInvalidateAppearanceFlush;
@end

@interface NSApplication (EdenAppearancePropagation)
- (void)_notifyEffectiveAppearanceChanged;
- (void)_notifyEffectiveAppearanceChangedForce:(BOOL)force;
- (int)_wakeUp;
@end

static os_unfair_lock sWindowsLock = OS_UNFAIR_LOCK_INIT;
static os_unfair_lock sAppearanceRefreshLock = OS_UNFAIR_LOCK_INIT;
static BOOL sAppearanceRefreshPending = NO;
static uint64_t sLastAppliedAppearanceSig = 0;

static uint64_t _edenAppearanceSignature(void);

static uint64_t _edenMixAppearanceSignature(uint64_t h, uint64_t v) {
    return h ^ (v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2));
}

static uint64_t _edenAppearanceSignature(void) {
    uint64_t h = 14695981039346656037ULL;
    h = _edenMixAppearanceSignature(h, (uint64_t)[NSAppearance _harmonyThemeFamily]);
    h = _edenMixAppearanceSignature(h, (uint64_t)[NSAppearance _harmonyAccent]);
    h = _edenMixAppearanceSignature(h, [NSAppearance _harmonyBackdropBlurEnabled] ? 1 : 0);
    h = _edenMixAppearanceSignature(h, [NSAppearance _harmonyIncreaseContrastEnabled] ? 1 : 0);
    h = _edenMixAppearanceSignature(
        h, (uint64_t)[[NSAppearance _systemAppearance] _harmonyAppearanceCode]);
    return h ? h : 1ULL;
}

/* Exposed to NSWindow.m so freshness compares both the system settings and
 * this window's own effective appearance (an app may override it). */
uint64_t _edenWindowAppearanceSignature(NSWindow *window);
uint64_t _edenWindowAppearanceSignature(NSWindow *window) {
    uint64_t h = _edenAppearanceSignature();
    NSAppearance *eff = (window != nil) ? [window effectiveAppearance] : nil;
    if (eff != nil) {
        h = _edenMixAppearanceSignature(h, (uint64_t)[eff _harmonyAppearanceCode]);
        NSString *name = [eff name];
        h = _edenMixAppearanceSignature(h, name ? (uint64_t)[name hash] : 0);
    }
    return h ? h : 1ULL;
}

static void _edenApplyAppearanceChangeOnMainThread(NSApplication *app) {
    if (app == nil) return;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSAppearance _refreshSystemAppearance];
    if ([app appearance] == nil) {
        [NSAppearance setCurrentAppearance:nil];
    }
    /* Distribution posts both the Darwin and distributed theme notifications;
     * skip duplicate callbacks that resolve to the same appearance state so
     * apps don't repaint every window twice per switch (#149). */
    if (_edenAppearanceSignature() == sLastAppliedAppearanceSig) {
        [pool release];
        return;
    }
    [app _notifyEffectiveAppearanceChanged];
    [pool release];
}

static void _edenAppearanceChangedCallback(CFNotificationCenterRef center,
                                           void *observer,
                                           CFNotificationName name,
                                           const void *object,
                                           CFDictionaryRef userInfo) {
    (void)center; (void)name; (void)object; (void)userInfo;
    NSApplication *app = (NSApplication *)observer;
    if (app == nil) return;
    /* Distributed notifications arrive on a libdispatch XPC worker queue;
     * coalesce bursts and hop to the main queue so AppKit/Onyx2D drawing
     * never races concurrently with main-thread rendering. */
    os_unfair_lock_lock(&sAppearanceRefreshLock);
    BOOL alreadyPending = sAppearanceRefreshPending;
    sAppearanceRefreshPending = YES;
    os_unfair_lock_unlock(&sAppearanceRefreshLock);
    if (alreadyPending) {
        return;
    }
    [app retain];
    dispatch_async(dispatch_get_main_queue(), ^{
        os_unfair_lock_lock(&sAppearanceRefreshLock);
        sAppearanceRefreshPending = NO;
        os_unfair_lock_unlock(&sAppearanceRefreshLock);
        _edenApplyAppearanceChangeOnMainThread(app);
        [app release];
    });
    [app _wakeUp];
}

static void _edenDispatchMenuActionToken(NSApplication *app, int token, SEL action) {
    if (app == nil || action == NULL)
        return;
    uint64_t targetPid = 0;
    (void)notify_get_state(token, &targetPid);
    if (targetPid > 0) {
        if ((pid_t)targetPid != getpid())
            return;
    } else if (![app isActive]) {
        return;
    }
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    if (![app sendAction:action to:nil from:nil]) {
        os_unfair_lock_lock(&sWindowsLock);
        NSArray *wins = [NSArray arrayWithArray:[app windows]];
        os_unfair_lock_unlock(&sWindowsLock);
        for (NSInteger i = (NSInteger)[wins count] - 1; i >= 0; i--) {
            NSWindow *w = [wins objectAtIndex:(NSUInteger)i];
            if ([w isVisible] && ![w isMiniaturized] && [w respondsToSelector:action]) {
                [app sendAction:action to:w from:nil];
                break;
            }
        }
    }
    [app _wakeUp];
    [pool release];
}

@class NSPopover;
@interface NSPopover (EdenEventRouting)
+ (void)_edenDismissPopoversForEvent:(NSEvent *)event;
+ (void)_edenNoteFocusedWindow:(NSWindow *)window;
+ (NSWindow *)_edenActivePopoverWindow;
@end

#include <signal.h>
#include <time.h>

#import <SkyLight/SkyLight.h>
#include <math.h>

extern void _appkit_skylight_origin_to_logical_origin(double slX, double slY,
                                                      NSSize logicalSize,
                                                      double physScreenH,
                                                      double backingScale,
                                                      NSPoint *outOrigin);

@interface NSWindow (EdenDragFocusSync)
-(BOOL)_syncOriginFromSkyLightX:(double)slX
                              y:(double)slY
                   screenHeight:(double)physScreenH
                   backingScale:(double)scale;
-(BOOL)_syncFrameFromSkyLight;
@end

void _appkit_reconcile_external_focus(uint32_t focusedWid, BOOL (^ownsWid)(uint32_t wid), uint32_t currentKeyWid, uint32_t currentMainWid, BOOL *outShouldResign, uint32_t *outShouldFocusWid);
__attribute__((visibility("default"))) void
_appkit_reconcile_external_focus(uint32_t focusedWid,
                                 BOOL (^ownsWid)(uint32_t wid),
                                 uint32_t currentKeyWid,
                                 uint32_t currentMainWid,
                                 BOOL *outShouldResign,
                                 uint32_t *outShouldFocusWid) {
    BOOL shouldResign = NO;
    uint32_t shouldFocus = 0;
    BOOL ownsFocused = (focusedWid != 0 && ownsWid != nil && ownsWid(focusedWid));
    if (!ownsFocused) {
        shouldResign = (currentKeyWid != 0 || currentMainWid != 0);
    } else if (focusedWid != currentKeyWid) {
        shouldFocus = focusedWid;
    }
    if (outShouldResign)
        *outShouldResign = shouldResign;
    if (outShouldFocusWid)
        *outShouldFocusWid = shouldFocus;
}
#include "../../CoreServices/SkyLightServer/CARenderProto.h"
#import "NSMenu.subproj/NSMenuBarView.h"
#import <AppKit/NSGraphicsContext.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include <IOKit/hid/IOHIDEventFieldDefs.h>
#include <IOKit/hidsystem/IOHIDEventSystemClient.h>
#include <IOKit/hidsystem/IOHIDServiceClient.h>
#include "IOHIDEvent.h"
#include "IOHIDEventSystemClientPrivate.h"

@interface NSDisplay (Phase4LiveInput)
-(void)_setModifierFlags:(NSUInteger)flags;
@end

NSString * const NSModalPanelRunLoopMode=@"NSModalPanelRunLoopMode";
NSString * const NSEventTrackingRunLoopMode=@"NSEventTrackingRunLoopMode";

NSString * const NSApplicationWillFinishLaunchingNotification=@"NSApplicationWillFinishLaunchingNotification";
NSString * const NSApplicationDidFinishLaunchingNotification=@"NSApplicationDidFinishLaunchingNotification";

NSString * const NSApplicationWillBecomeActiveNotification=@"NSApplicationWillBecomeActiveNotification";
NSString * const NSApplicationDidBecomeActiveNotification=@"NSApplicationDidBecomeActiveNotification";
NSString * const NSApplicationWillResignActiveNotification=@"NSApplicationWillResignActiveNotification";
NSString * const NSApplicationDidResignActiveNotification=@"NSApplicationDidResignActiveNotification";
NSString * const NSWorkspaceDidDeactivateApplicationNotification=@"NSWorkspaceDidDeactivateApplicationNotification";

NSString * const NSApplicationWillUpdateNotification=@"NSApplicationWillUpdateNotification";
NSString * const NSApplicationDidUpdateNotification=@"NSApplicationDidUpdateNotification";

NSString * const NSApplicationWillHideNotification=@"NSApplicationWillHideNotification";
NSString * const NSApplicationDidHideNotification=@"NSApplicationDidHideNotification";
NSString * const NSApplicationWillUnhideNotification=@"NSApplicationWillUnhideNotification";
NSString * const NSApplicationDidUnhideNotification=@"NSApplicationDidUnhideNotification";

NSString * const NSApplicationWillTerminateNotification=@"NSApplicationWillTerminateNotification";

NSString * const NSApplicationDidChangeScreenParametersNotification=@"NSApplicationDidChangeScreenParametersNotification";
NSString * const NSApplicationDidChangeOcclusionStateNotification=@"NSApplicationDidChangeOcclusionStateNotification";
NSString * const NSApplicationLaunchUserNotificationKey=@"NSApplicationLaunchUserNotificationKey";

@interface NSDocumentController(forward)
-(void)_updateRecentDocumentsMenu;
@end

@interface NSMenu(private)
-(NSMenu *)_menuWithName:(NSString *)name;
-(void)_setMenuName:(NSString *)name;
-(NSString *)_name;
@end

@interface NSDockTile(private)
-(id)initWithOwner:owner;
@end

@interface NSApplication (EdenOpenDocumentsPrivate)
- (BOOL)_edenHandleOpenDocumentsPaths:(NSArray *)paths;
@end

static NSArray *_edenOpenDocumentItemsFromAppleEvent(const AppleEvent *event) {
    if (event == NULL)
        return nil;
    AEDesc listDesc = {typeNull, NULL};
    if (AEGetParamDesc(event, keyDirectObject, typeAEList, &listDesc) != noErr) {
        return nil;
    }
    long count = 0;
    NSMutableArray *items = [NSMutableArray array];
    if (AECountItems(&listDesc, &count) == noErr) {
        for (long i = 1; i <= count; i++) {
            AEDesc item = {typeNull, NULL};
            if (AEGetNthDesc(&listDesc, i, typeWildCard, NULL, &item) != noErr) {
                continue;
            }
            Size size = AEGetDescDataSize(&item);
            if (size > 0 && size < 65536) {
                char *buf = (char *)malloc((size_t)size + 1);
                if (buf != NULL) {
                    if (AEGetDescData(&item, buf, size) == noErr) {
                        buf[size] = '\0';
                        NSString *value = [NSString stringWithUTF8String:buf];
                        if (value != nil) {
                            NSURL *url = [NSURL URLWithString:value];
                            if (url != nil)
                                [items addObject:url];
                            else
                                [items addObject:value];
                        }
                    }
                    free(buf);
                }
            }
            (void)AEDisposeDesc(&item);
        }
    }
    (void)AEDisposeDesc(&listDesc);
    return items;
}

static BOOL sEdenOpenedDocsFromAE = NO;

static OSErr _edenOpenDocumentsAppleEventHandler(const AppleEvent *event, AppleEvent *reply,
                                                 SRefCon refcon) {
    (void)reply;
    (void)refcon;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSApplication *app = NSApp;
    NSArray *items = _edenOpenDocumentItemsFromAppleEvent(event);
    if (app != nil && [items count] > 0) {
        if ([app _edenHandleOpenDocumentsPaths:items]) {
            sEdenOpenedDocsFromAE = YES;
        }
        [app _wakeUp];
    }
    [pool release];
    return noErr;
}

@implementation NSApplication

id NSApp=nil;

+(NSApplication *)sharedApplication {

   if(NSApp==nil){
      [[self alloc] init]; // NSApp must be nil inside init
   }

   return NSApp;
}

+ (void)detachDrawingThread:(SEL)selector toTarget:target withObject:object {
   [NSThread detachNewThreadSelector:selector toTarget:target withObject:object];
}

-(void)_showSplashImage {
   NSImage *image=[NSImage imageNamed:@"splash"];

   if(image!=nil){
    NSSize    imageSize=[image size];
    NSWindow *splash=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,imageSize.width,imageSize.height) styleMask:NSBorderlessWindowMask backing:NSBackingStoreBuffered defer:NO];
    [splash setLevel:NSFloatingWindowLevel];

    NSImageView *view=[[NSImageView alloc] initWithFrame:NSMakeRect(0,0,imageSize.width,imageSize.height)];

    [view setImage:image];
    [splash setContentView:view];
    [view release];
    [splash setReleasedWhenClosed:YES];
    [splash center];
    [splash orderFront:nil];
    [splash display];
   }
}

-(void)_closeSplashImage {
   int i;

   for(i=0;i<(int)[_windows count];i++){
    NSWindow *check=[_windows objectAtIndex:i];
    NSView   *contentView=[check contentView];

    if([contentView isKindOfClass:[NSImageView class]])
     if([[[(NSImageView *)contentView image] name] isEqual:@"splash"]){
      [check close];
      return;
     }
   }
}

/* ---- Phase 4 Live IOHIDEventSystemClient -> NSEvent bridge ---- */

typedef struct {
    int used;
    uint64_t sid;
    uint32_t btn;
} AppKitHIDSenderBtn;

typedef struct AppKitSkyLightWinInfo {
    uint32_t wid;
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
    int32_t level;
    uint32_t onscreen;
    uint32_t minimized;
    uint32_t titled;
    uint64_t z_order;
} AppKitSkyLightWinInfo;

typedef struct {
    NSApplication *app;
    NSDisplay *display;
    IOHIDEventSystemClientRef client;
    mach_port_t caPort;
    mach_port_t caReplyPort;
    uint32_t capturedWinNum;
    BOOL curInitialized;
    double curX;
    double curY;
    BOOL absInitialized;
    double absX;
    double absY;
    uint32_t prevBtnMask;
    AppKitHIDSenderBtn senderBtns[16];
    uint8_t modKeysDown;
    NSUInteger modFlags;
    NSTimeInterval lastClickTime;
    NSTimeInterval lastRightClickTime;
    unsigned clickCount;
    unsigned rightClickCount;
    uint64_t tabletSenders[16];
    int tabletSenderCount;
    uint64_t mouseSenders[16];
    int mouseSenderCount;
} AppKitHIDState;


__attribute__((visibility("default")))
uint32_t _appkit_topmost_wid_at_point(double x, double y, double backingScale, const AppKitSkyLightWinInfo *wins, uint32_t count);
uint32_t _appkit_topmost_wid_at_point(double x, double y, double backingScale,
                                      const AppKitSkyLightWinInfo *wins, uint32_t count) {
    if (wins == NULL || count == 0)
        return 0;
    double scale = (backingScale > 0.0) ? backingScale : 1.0;
    double tbH = (double)CA_TITLEBAR_HEIGHT * scale;
    uint32_t bestWid = 0;
    int32_t bestLevel = INT32_MIN;
    uint64_t bestZ = 0;
    BOOL found = NO;
    for (uint32_t i = 0; i < count; i++) {
        const AppKitSkyLightWinInfo *w = &wins[i];
        if (w->wid == 0 || !w->onscreen || w->minimized)
            continue;
        double topY = w->titled ? ((double)w->y - tbH) : (double)w->y;
        double botY = (double)w->y + (double)w->h;
        double leftX = (double)w->x;
        double rightX = (double)w->x + (double)w->w;
        if (x >= leftX && x < rightX && y >= topY && y < botY) {
            if (!found || w->level > bestLevel ||
                (w->level == bestLevel && w->z_order >= bestZ)) {
                bestWid = w->wid;
                bestLevel = w->level;
                bestZ = w->z_order;
                found = YES;
            }
        }
    }
    return bestWid;
}

__attribute__((visibility("default")))
BOOL _appkit_win_list_has_grab_blocker(const AppKitSkyLightWinInfo *wins, uint32_t count);
BOOL _appkit_win_list_has_grab_blocker(const AppKitSkyLightWinInfo *wins, uint32_t count) {
    if (wins == NULL || count == 0)
        return NO;
    for (uint32_t i = 0; i < count; i++) {
        if (wins[i].wid == CA_INPUT_GRAB_BLOCKER_WID && wins[i].onscreen && !wins[i].minimized)
            return YES;
    }
    return NO;
}

__attribute__((visibility("default")))
BOOL _appkit_should_deliver_pointer(double x, double y, double backingScale, BOOL shieldActive, BOOL processOwnsShield, uint32_t capturedWid, const AppKitSkyLightWinInfo *wins, uint32_t count, BOOL (^ownsWid)(uint32_t wid), uint32_t *outTargetWid);
BOOL _appkit_should_deliver_pointer(double x, double y, double backingScale,
                                    BOOL shieldActive, BOOL processOwnsShield,
                                    uint32_t capturedWid,
                                    const AppKitSkyLightWinInfo *wins, uint32_t count,
                                    BOOL (^ownsWid)(uint32_t wid),
                                    uint32_t *outTargetWid) {
    if (outTargetWid)
        *outTargetWid = 0;
    if (shieldActive && !processOwnsShield)
        return NO;
    if (capturedWid != 0) {
        if (ownsWid != NULL && ownsWid(capturedWid)) {
            if (outTargetWid)
                *outTargetWid = capturedWid;
            return YES;
        }
        return NO;
    }
    double scale = (backingScale > 0.0) ? backingScale : 1.0;
    double menuBarH = (double)[NSAppearance _harmonyMenuBarHeight] * scale;
    if (y < menuBarH && !processOwnsShield)
        return NO;
    uint32_t topWid = _appkit_topmost_wid_at_point(x, y, scale, wins, count);
    if (topWid != 0) {
        if (ownsWid != NULL && ownsWid(topWid)) {
            if (outTargetWid)
                *outTargetWid = topWid;
            return YES;
        }
        return NO;
    }
    return NO;
}

void _appkit_hid_physical_to_logical_screen_point(double physX, double physY, double physDispH, double backingScale, NSPoint *outScreenPt);
__attribute__((visibility("default"))) void
_appkit_hid_physical_to_logical_screen_point(double physX, double physY,
                                             double physDispH, double backingScale,
                                             NSPoint *outScreenPt) {
    double s = (backingScale >= 1.0 && backingScale <= 4.0) ? backingScale : 1.0;
    if (outScreenPt) {
        *outScreenPt = NSMakePoint(physX / s, (physDispH - physY) / s);
    }
}

void _appkit_hid_physical_to_logical_window_point(double physX, double physY, double physWinX, double physWinY, double physWinH, double backingScale, NSPoint *outWinPt);
__attribute__((visibility("default"))) void
_appkit_hid_physical_to_logical_window_point(double physX, double physY,
                                             double physWinX, double physWinY,
                                             double physWinH, double backingScale,
                                             NSPoint *outWinPt) {
    double s = (backingScale >= 1.0 && backingScale <= 4.0) ? backingScale : 1.0;
    if (outWinPt) {
        *outWinPt = NSMakePoint((physX - physWinX) / s, ((physWinY + physWinH) - physY) / s);
    }
}

__attribute__((visibility("default")))
BOOL _appkit_should_deliver_keyboard(BOOL shieldActive, BOOL processOwnsShield, BOOL switcherActive, uint32_t focusedWid, BOOL (^ownsWid)(uint32_t wid));
BOOL _appkit_should_deliver_keyboard(BOOL shieldActive, BOOL processOwnsShield,
                                     BOOL switcherActive, uint32_t focusedWid,
                                     BOOL (^ownsWid)(uint32_t wid)) {
    if (shieldActive && !processOwnsShield)
        return NO;
    if (switcherActive)
        return NO;
    if (focusedWid == 0)
        return NO;
    return (ownsWid != NULL) ? ownsWid(focusedWid) : NO;
}

static mach_port_t appkit_ca_ensure_port(AppKitHIDState *st) {
    if (st == NULL)
        return MACH_PORT_NULL;
    if (st->caPort != MACH_PORT_NULL)
        return st->caPort;
    mach_port_t port = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &port) == KERN_SUCCESS &&
        port != MACH_PORT_NULL) {
        st->caPort = port;
    }
    return st->caPort;
}

static BOOL appkit_ca_rpc(AppKitHIDState *st, mach_msg_header_t *req, mach_msg_size_t reqSize,
                          mach_msg_header_t *rep, mach_msg_size_t repBufSize,
                          mach_msg_id_t msgId) {
    mach_port_t srv = appkit_ca_ensure_port(st);
    if (srv == MACH_PORT_NULL)
        return NO;
    if (st->caReplyPort == MACH_PORT_NULL) {
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
                               &st->caReplyPort) != KERN_SUCCESS) {
            st->caReplyPort = MACH_PORT_NULL;
            return NO;
        }
    }
    req->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req->msgh_size = reqSize;
    req->msgh_remote_port = srv;
    req->msgh_local_port = st->caReplyPort;
    req->msgh_id = msgId;
    kern_return_t kr = mach_msg(req, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                reqSize, 0, MACH_PORT_NULL, 100, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        if (kr == MACH_SEND_INVALID_DEST) {
            mach_port_deallocate(mach_task_self(), st->caPort);
            st->caPort = MACH_PORT_NULL;
        }
        return NO;
    }
    kr = mach_msg(rep, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                  0, repBufSize, st->caReplyPort, 100, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        mach_port_destroy(mach_task_self(), st->caReplyPort);
        st->caReplyPort = MACH_PORT_NULL;
        return NO;
    }
    return YES;
}

static BOOL appkit_ca_query_stats(AppKitHIDState *st, BOOL *outShield, double *outScale) {
    ca_msg_comp_stats_req_t req;
    struct {
        ca_msg_comp_stats_rep_t rep;
        mach_msg_trailer_t trailer;
    } rcv;
    memset(&req, 0, sizeof(req));
    memset(&rcv, 0, sizeof(rcv));
    if (!appkit_ca_rpc(st, &req.header, sizeof(req), &rcv.rep.header, sizeof(rcv),
                       CA_MSG_COMP_STATS) || rcv.rep.status != 0)
        return NO;
    if (outShield)
        *outShield = (rcv.rep.shield_active != 0);
    if (outScale)
        *outScale = (rcv.rep.backing_scale > 0.0f) ? (double)rcv.rep.backing_scale : 1.0;
    return YES;
}

static BOOL appkit_ca_query_wm(AppKitHIDState *st, uint32_t *outFocusedWid,
                               BOOL *outSwitcherActive, double *outScale) {
    ca_msg_wm_query_req_t req;
    struct {
        ca_msg_wm_query_rep_t rep;
        mach_msg_trailer_t trailer;
    } rcv;
    memset(&req, 0, sizeof(req));
    memset(&rcv, 0, sizeof(rcv));
    if (!appkit_ca_rpc(st, &req.header, sizeof(req), &rcv.rep.header, sizeof(rcv),
                       CA_MSG_WM_QUERY) || rcv.rep.status != 0)
        return NO;
    if (outFocusedWid)
        *outFocusedWid = rcv.rep.focused_wid;
    if (outSwitcherActive)
        *outSwitcherActive = (rcv.rep.switcher_active != 0);
    if (outScale && rcv.rep.backing_scale > 0.0f)
        *outScale = (double)rcv.rep.backing_scale;
    return YES;
}

static BOOL appkit_ca_query_pointer(AppKitHIDState *st, SLSPointerState *out) {
    (void)st;
    return SLSGetPointerState(out) == kSLSErrorSuccess;
}

static BOOL appkit_ca_query_windows_at_point(AppKitHIDState *st, double x, double y,
                                             double backingScale, BOOL useQueryPoint,
                                             AppKitSkyLightWinInfo *outWins,
                                             uint32_t *outCount) {
    ca_msg_win_list_req_t req;
    struct {
        ca_msg_win_list_rep_t rep;
        mach_msg_trailer_t trailer;
    } rcv;
    memset(&req, 0, sizeof(req));
    memset(&rcv, 0, sizeof(rcv));
    req.flags = CA_WIN_LIST_FOR_INPUT | (useQueryPoint ? CA_WIN_LIST_HAS_QUERY_POINT : 0u);
    req.query_x = (int32_t)floor(x);
    req.query_y = (int32_t)floor(y);
    if (!appkit_ca_rpc(st, &req.header, sizeof(req), &rcv.rep.header, sizeof(rcv),
                       CA_MSG_WIN_LIST) || rcv.rep.status != 0)
        return NO;
    uint32_t n = rcv.rep.count;
    if (n > CA_WIN_LIST_MAX)
        n = CA_WIN_LIST_MAX;
    double scale = (backingScale > 0.0) ? backingScale : 1.0;
    double tbH = (double)CA_TITLEBAR_HEIGHT * scale;
    uint32_t hitCount = 0;
    for (uint32_t i = 0; i < n; i++) {
        const ca_win_info_t *src = &rcv.rep.wins[i];
        AppKitSkyLightWinInfo *dst = &outWins[i];
        dst->wid = src->wid;
        dst->x = src->x;
        dst->y = src->y;
        dst->w = src->w;
        dst->h = src->h;
        dst->level = src->level;
        dst->onscreen = src->onscreen;
        dst->minimized = src->minimized;
        dst->titled = src->titled;
        dst->z_order = (src->wid == CA_INPUT_GRAB_BLOCKER_WID) ? 0ULL : (uint64_t)(i + 1);
        if (src->wid != 0 && src->wid != CA_INPUT_GRAB_BLOCKER_WID &&
            src->onscreen && !src->minimized) {
            double topY = src->titled ? ((double)src->y - tbH) : (double)src->y;
            if (x >= (double)src->x && x < (double)src->x + (double)src->w &&
                y >= topY && y < (double)src->y + (double)src->h) {
                hitCount++;
            }
        }
    }
    if (hitCount >= 2) {
        for (uint32_t i = 0; i < n; i++) {
            AppKitSkyLightWinInfo *w = &outWins[i];
            if (w->wid == 0 || w->wid == CA_INPUT_GRAB_BLOCKER_WID ||
                !w->onscreen || w->minimized)
                continue;
            double topY = w->titled ? ((double)w->y - tbH) : (double)w->y;
            if (x >= (double)w->x && x < (double)w->x + (double)w->w &&
                y >= topY && y < (double)w->y + (double)w->h) {
                ca_msg_win_get_state_req_t sreq;
                struct {
                    ca_msg_win_state_rep_t rep;
                    mach_msg_trailer_t trailer;
                } srcv;
                memset(&sreq, 0, sizeof(sreq));
                memset(&srcv, 0, sizeof(srcv));
                sreq.wid = w->wid;
                if (appkit_ca_rpc(st, &sreq.header, sizeof(sreq),
                                  &srcv.rep.header, sizeof(srcv),
                                  CA_MSG_WIN_GET_STATE) && srcv.rep.status == 0) {
                    w->z_order = srcv.rep.z_order;
                }
            }
        }
    }
    *outCount = n;
    return YES;
}

static uint32_t appkit_hid_combine_buttons(AppKitHIDState *st, uint64_t sid, uint32_t btn) {
    int slot = -1;
    for(int i = 0; i < 16; i++) {
        if(st->senderBtns[i].used && st->senderBtns[i].sid == sid) {
            slot = i;
            break;
        }
        if(!st->senderBtns[i].used && slot < 0)
            slot = i;
    }
    if(slot >= 0) {
        st->senderBtns[slot].used = 1;
        st->senderBtns[slot].sid = sid;
        st->senderBtns[slot].btn = btn;
    }
    uint32_t combined = 0;
    for(int i = 0; i < 16; i++) {
        if(st->senderBtns[i].used)
            combined |= st->senderBtns[i].btn;
    }
    return combined;
}

static void appkit_hid_refresh_senders(AppKitHIDState *st) {
    if(st == NULL || st->client == NULL)
        return;
    st->tabletSenderCount = 0;
    st->mouseSenderCount = 0;
    CFArrayRef services = IOHIDEventSystemClientCopyServices(st->client);
    if(services == NULL)
        return;
    CFIndex n = CFArrayGetCount(services);
    for(CFIndex i = 0; i < n; i++) {
        IOHIDServiceClientRef s = (IOHIDServiceClientRef)(uintptr_t)CFArrayGetValueAtIndex(services, i);
        if(s == NULL)
            continue;
        CFTypeRef pPage = IOHIDServiceClientCopyProperty(s, CFSTR("DeviceUsagePage"));
        CFTypeRef pUsage = IOHIDServiceClientCopyProperty(s, CFSTR("DeviceUsage"));
        CFTypeRef pReg = IOHIDServiceClientCopyProperty(s, CFSTR("RegistryID"));
        CFTypeRef pProd = IOHIDServiceClientCopyProperty(s, CFSTR("Product"));
        int page = 0, usage = 0;
        int64_t regID = 0;
        char prod[64] = "";
        if(pPage && CFGetTypeID(pPage) == CFNumberGetTypeID())
            CFNumberGetValue((CFNumberRef)pPage, kCFNumberIntType, &page);
        if(pUsage && CFGetTypeID(pUsage) == CFNumberGetTypeID())
            CFNumberGetValue((CFNumberRef)pUsage, kCFNumberIntType, &usage);
        if(pReg && CFGetTypeID(pReg) == CFNumberGetTypeID())
            CFNumberGetValue((CFNumberRef)pReg, kCFNumberSInt64Type, &regID);
        if(pProd && CFGetTypeID(pProd) == CFStringGetTypeID())
            CFStringGetCString((CFStringRef)pProd, prod, sizeof(prod), kCFStringEncodingUTF8);
        if(pPage) CFRelease(pPage);
        if(pUsage) CFRelease(pUsage);
        if(pReg) CFRelease(pReg);
        if(pProd) CFRelease(pProd);
        if(regID != 0) {
            if((strstr(prod, "Tablet") != NULL || page == 0x0D || usage == 4 || usage == 5) &&
               st->tabletSenderCount < 16) {
                st->tabletSenders[st->tabletSenderCount++] = (uint64_t)regID;
            } else if((strstr(prod, "Mouse") != NULL || (page == 0x01 && usage == 2)) &&
                      st->mouseSenderCount < 16) {
                st->mouseSenders[st->mouseSenderCount++] = (uint64_t)regID;
            }
        }
    }
    CFRelease(services);
}

static BOOL appkit_hid_sender_in_list(const uint64_t *list, int count, uint64_t sid) {
    for(int i = 0; i < count; i++)
        if(list[i] == sid)
            return YES;
    return NO;
}

static void appkit_hid_map_usage_u16(uint32_t usage, BOOL shift, unsigned short *outKeyCode,
                                     unichar *outChar, unichar *outCharIg,
                                     NSUInteger *outExtraMods) {
    *outKeyCode = 0;
    *outChar = 0;
    *outCharIg = 0;
    if (outExtraMods != NULL)
        *outExtraMods = 0;
    if (usage >= 0x04 && usage <= 0x1D) {
        static const unsigned short letterKC[26] = {
            0x00, 0x0B, 0x08, 0x02, 0x0E, 0x03, 0x05, 0x04, 0x22, 0x26,
            0x28, 0x25, 0x2E, 0x2D, 0x1F, 0x23, 0x0C, 0x0F, 0x01, 0x11,
            0x20, 0x09, 0x0D, 0x07, 0x10, 0x06
        };
        unichar base = (unichar)('a' + (usage - 0x04));
        *outKeyCode = letterKC[usage - 0x04];
        *outCharIg = base;
        *outChar = shift ? (unichar)('A' + (usage - 0x04)) : base;
        return;
    }
    if (usage >= 0x1E && usage <= 0x27) {
        static const unsigned short numKC[10] = {
            0x12, 0x13, 0x14, 0x15, 0x17, 0x16, 0x1A, 0x1C, 0x19, 0x1D
        };
        static const char numBase[10]  = { '1','2','3','4','5','6','7','8','9','0' };
        static const char numShift[10] = { '!','@','#','$','%','^','&','*','(',')' };
        *outKeyCode = numKC[usage - 0x1E];
        *outCharIg = (unichar)numBase[usage - 0x1E];
        *outChar = (unichar)(shift ? numShift[usage - 0x1E] : numBase[usage - 0x1E]);
        return;
    }
    if (usage >= 0x3A && usage <= 0x45) {
        static const unsigned short fnKC[12] = {
            0x7A, 0x78, 0x63, 0x76, 0x60, 0x61,
            0x62, 0x64, 0x65, 0x6D, 0x67, 0x6F
        };
        unichar fnCh = (unichar)(NSF1FunctionKey + (usage - 0x3A));
        *outKeyCode = fnKC[usage - 0x3A];
        *outChar = fnCh;
        *outCharIg = fnCh;
        if (outExtraMods != NULL)
            *outExtraMods = NSFunctionKeyMask;
        return;
    }
    switch (usage) {
        case 0x28: *outKeyCode = 0x24; *outChar = '\r';   *outCharIg = '\r';   break;
        case 0x29: *outKeyCode = 0x35; *outChar = 0x1B;  *outCharIg = 0x1B;  break;
        case 0x2A: *outKeyCode = 0x33; *outChar = 0x7F;  *outCharIg = 0x7F;  break;
        case 0x2B: *outKeyCode = 0x30; *outChar = '\t';  *outCharIg = '\t';  break;
        case 0x2C: *outKeyCode = 0x31; *outChar = ' ';   *outCharIg = ' ';   break;
        case 0x2D: *outKeyCode = 0x1B; *outCharIg = '-'; *outChar = shift ? '_' : '-'; break;
        case 0x2E: *outKeyCode = 0x18; *outCharIg = '='; *outChar = shift ? '+' : '='; break;
        case 0x2F: *outKeyCode = 0x21; *outCharIg = '['; *outChar = shift ? '{' : '['; break;
        case 0x30: *outKeyCode = 0x1E; *outCharIg = ']'; *outChar = shift ? '}' : ']'; break;
        case 0x31: *outKeyCode = 0x2A; *outCharIg = '\\'; *outChar = shift ? '|' : '\\'; break;
        case 0x33: *outKeyCode = 0x29; *outCharIg = ';'; *outChar = shift ? ':' : ';'; break;
        case 0x34: *outKeyCode = 0x27; *outCharIg = '\''; *outChar = shift ? '"' : '\''; break;
        case 0x35: *outKeyCode = 0x32; *outCharIg = '`'; *outChar = shift ? '~' : '`'; break;
        case 0x36: *outKeyCode = 0x2B; *outCharIg = ','; *outChar = shift ? '<' : ','; break;
        case 0x37: *outKeyCode = 0x2F; *outCharIg = '.'; *outChar = shift ? '>' : '.'; break;
        case 0x38: *outKeyCode = 0x2C; *outCharIg = '/'; *outChar = shift ? '?' : '/'; break;
        case 0x49:
            *outKeyCode = 0x72;
            *outChar = NSHelpFunctionKey;
            *outCharIg = NSHelpFunctionKey;
            if (outExtraMods != NULL)
                *outExtraMods = NSFunctionKeyMask;
            break;
        case 0x4A:
            *outKeyCode = 0x73;
            *outChar = NSHomeFunctionKey;
            *outCharIg = NSHomeFunctionKey;
            if (outExtraMods != NULL)
                *outExtraMods = NSFunctionKeyMask;
            break;
        case 0x4B:
            *outKeyCode = 0x74;
            *outChar = NSPageUpFunctionKey;
            *outCharIg = NSPageUpFunctionKey;
            if (outExtraMods != NULL)
                *outExtraMods = NSFunctionKeyMask;
            break;
        case 0x4C:
            *outKeyCode = 0x75;
            *outChar = NSDeleteFunctionKey;
            *outCharIg = NSDeleteFunctionKey;
            if (outExtraMods != NULL)
                *outExtraMods = NSFunctionKeyMask;
            break;
        case 0x4D:
            *outKeyCode = 0x77;
            *outChar = NSEndFunctionKey;
            *outCharIg = NSEndFunctionKey;
            if (outExtraMods != NULL)
                *outExtraMods = NSFunctionKeyMask;
            break;
        case 0x4E:
            *outKeyCode = 0x79;
            *outChar = NSPageDownFunctionKey;
            *outCharIg = NSPageDownFunctionKey;
            if (outExtraMods != NULL)
                *outExtraMods = NSFunctionKeyMask;
            break;
        case 0x4F:
            *outKeyCode = 0x7C;
            *outChar = NSRightArrowFunctionKey;
            *outCharIg = NSRightArrowFunctionKey;
            if (outExtraMods != NULL)
                *outExtraMods = NSFunctionKeyMask | NSNumericPadKeyMask;
            break;
        case 0x50:
            *outKeyCode = 0x7B;
            *outChar = NSLeftArrowFunctionKey;
            *outCharIg = NSLeftArrowFunctionKey;
            if (outExtraMods != NULL)
                *outExtraMods = NSFunctionKeyMask | NSNumericPadKeyMask;
            break;
        case 0x51:
            *outKeyCode = 0x7D;
            *outChar = NSDownArrowFunctionKey;
            *outCharIg = NSDownArrowFunctionKey;
            if (outExtraMods != NULL)
                *outExtraMods = NSFunctionKeyMask | NSNumericPadKeyMask;
            break;
        case 0x52:
            *outKeyCode = 0x7E;
            *outChar = NSUpArrowFunctionKey;
            *outCharIg = NSUpArrowFunctionKey;
            if (outExtraMods != NULL)
                *outExtraMods = NSFunctionKeyMask | NSNumericPadKeyMask;
            break;
        default: break;
    }
}

__attribute__((visibility("default")))
BOOL _appkit_hid_update_modifiers(uint8_t *modKeysDown, uint32_t usage, BOOL down, NSUInteger *outModFlags, unsigned short *outKeyCode);
BOOL _appkit_hid_update_modifiers(uint8_t *modKeysDown, uint32_t usage, BOOL down,
                                  NSUInteger *outModFlags, unsigned short *outKeyCode) {
    if (usage < 0xE0 || usage > 0xE7)
        return NO;
    static const unsigned short modKC[8] = {
        0x3B, /* 0xE0 Left Control */
        0x38, /* 0xE1 Left Shift */
        0x3A, /* 0xE2 Left Option */
        0x37, /* 0xE3 Left Command */
        0x3E, /* 0xE4 Right Control */
        0x3C, /* 0xE5 Right Shift */
        0x3D, /* 0xE6 Right Option */
        0x36  /* 0xE7 Right Command */
    };
    uint8_t bit = (uint8_t)(1u << (usage - 0xE0));
    if (modKeysDown != NULL) {
        if (down)
            *modKeysDown |= bit;
        else
            *modKeysDown &= (uint8_t)~bit;
        if (outModFlags != NULL) {
            NSUInteger flags = *outModFlags & ~(NSControlKeyMask | NSShiftKeyMask |
                                                NSAlternateKeyMask | NSCommandKeyMask);
            if (*modKeysDown & 0x11u)
                flags |= NSControlKeyMask;
            if (*modKeysDown & 0x22u)
                flags |= NSShiftKeyMask;
            if (*modKeysDown & 0x44u)
                flags |= NSAlternateKeyMask;
            if (*modKeysDown & 0x88u)
                flags |= NSCommandKeyMask;
            *outModFlags = flags;
        }
    }
    if (outKeyCode != NULL)
        *outKeyCode = modKC[usage - 0xE0];
    return YES;
}

__attribute__((visibility("default")))
void _appkit_hid_translate_key_u16(uint32_t usage, NSUInteger modFlags, unsigned short *outKeyCode, unichar *outChar, unichar *outCharIg, BOOL *outHasChar, BOOL *outHasCharIg, NSUInteger *outEventModFlags);
void _appkit_hid_translate_key_u16(uint32_t usage, NSUInteger modFlags,
                                   unsigned short *outKeyCode,
                                   unichar *outChar, unichar *outCharIg,
                                   BOOL *outHasChar, BOOL *outHasCharIg,
                                   NSUInteger *outEventModFlags) {
    unsigned short kc = 0;
    unichar ch = 0, chIg = 0;
    NSUInteger extraMods = 0;
    BOOL shift = (modFlags & NSShiftKeyMask) != 0;
    appkit_hid_map_usage_u16(usage, shift, &kc, &ch, &chIg, &extraMods);
    BOOL hasChar = (ch != 0);
    BOOL hasCharIg = (chIg != 0);

    if ((modFlags & NSControlKeyMask) && !(modFlags & NSCommandKeyMask) && hasChar && ch < 0x80) {
        if (ch >= 'a' && ch <= 'z') {
            ch = (unichar)(ch - 'a' + 1);
        } else if (ch >= 'A' && ch <= 'Z') {
            ch = (unichar)(ch - 'A' + 1);
        } else if (ch == '@' || ch == ' ') {
            ch = 0x00;
        } else if (ch == '[') {
            ch = 0x1B;
        } else if (ch == '\\') {
            ch = 0x1C;
        } else if (ch == ']') {
            ch = 0x1D;
        } else if (ch == '^') {
            ch = 0x1E;
        } else if (ch == '_') {
            ch = 0x1F;
        } else if (ch == '?') {
            ch = 0x7F;
        }
    }

    if (outKeyCode != NULL)
        *outKeyCode = kc;
    if (outChar != NULL)
        *outChar = ch;
    if (outCharIg != NULL)
        *outCharIg = chIg;
    if (outHasChar != NULL)
        *outHasChar = hasChar;
    if (outHasCharIg != NULL)
        *outHasCharIg = hasCharIg;
    if (outEventModFlags != NULL)
        *outEventModFlags = modFlags | extraMods;
}

__attribute__((visibility("default")))
void _appkit_hid_translate_key(uint32_t usage, NSUInteger modFlags, unsigned short *outKeyCode, uint8_t *outChar, uint8_t *outCharIg, BOOL *outHasChar, BOOL *outHasCharIg);
void _appkit_hid_translate_key(uint32_t usage, NSUInteger modFlags,
                               unsigned short *outKeyCode,
                               uint8_t *outChar, uint8_t *outCharIg,
                               BOOL *outHasChar, BOOL *outHasCharIg) {
    unsigned short kc = 0;
    unichar ch = 0, chIg = 0;
    BOOL hasChar = NO, hasCharIg = NO;
    _appkit_hid_translate_key_u16(usage, modFlags, &kc, &ch, &chIg, &hasChar, &hasCharIg, NULL);
    if (outKeyCode != NULL)
        *outKeyCode = kc;
    if (outChar != NULL)
        *outChar = (hasChar && ch < 0x100) ? (uint8_t)ch : 0;
    if (outCharIg != NULL)
        *outCharIg = (hasCharIg && chIg < 0x100) ? (uint8_t)chIg : 0;
    if (outHasChar != NULL)
        *outHasChar = (hasChar && ch < 0x100);
    if (outHasCharIg != NULL)
        *outHasCharIg = (hasCharIg && chIg < 0x100);
}

__attribute__((visibility("default")))
BOOL _appkit_should_create_menubar_window(BOOL skyLightAvailable, BOOL hasMainMenu);
BOOL _appkit_should_create_menubar_window(BOOL skyLightAvailable, BOOL hasMainMenu) {
    return (!skyLightAvailable && hasMainMenu);
}

static BOOL appkit_system_owns_menubar(void) {
    mach_port_t port = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &port) == KERN_SUCCESS &&
        port != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), port);
        return YES;
    }
    return NO;
}

-(BOOL)_ownsShieldingWindow {
    os_unfair_lock_lock(&sWindowsLock);
    NSArray *wins = [NSArray arrayWithArray:_windows];
    os_unfair_lock_unlock(&sWindowsLock);
    for (NSWindow *w in wins) {
        if ([w isVisible] && [w level] >= CA_SHIELDING_WINDOW_LEVEL)
            return YES;
    }
    return NO;
}

-(NSWindow *)_highLevelPopupWindowAtScreenPoint:(NSPoint)screenPt {
    os_unfair_lock_lock(&sWindowsLock);
    NSArray *wins = [NSArray arrayWithArray:_windows];
    os_unfair_lock_unlock(&sWindowsLock);
    NSWindow *best = nil;
    NSInteger bestLevel = 19;
    unsigned bestSeq = 0;
    for (NSInteger i = (NSInteger)[wins count] - 1; i >= 0; i--) {
        NSWindow *w = [wins objectAtIndex:i];
        if (w == _menuBarWindow || ![w isVisible] || [w ignoresMouseEvents])
            continue;
        NSInteger lvl = [w level];
        if (lvl >= 20 && NSPointInRect(screenPt, [w frame])) {
            unsigned seq = [w _orderSeq];
            if (best == nil || lvl > bestLevel || (lvl == bestLevel && seq > bestSeq)) {
                best = w;
                bestLevel = lvl;
                bestSeq = seq;
            }
        }
    }
    return best;
}

-(NSWindow *)_windowForScreenPoint:(NSPoint)screenPt {
    if(_menuBarWindow != nil && [_menuBarWindow isVisible] &&
       NSPointInRect(screenPt, [_menuBarWindow frame])) {
        return _menuBarWindow;
    }
    NSWindow *best = nil;
    NSInteger bestLevel = NSIntegerMin;
    unsigned bestSeq = 0;
    os_unfair_lock_lock(&sWindowsLock);
    NSArray *wins = [NSArray arrayWithArray:_windows];
    os_unfair_lock_unlock(&sWindowsLock);
    for(NSInteger i = (NSInteger)[wins count] - 1; i >= 0; i--) {
        NSWindow *w = [wins objectAtIndex:i];
        if(![w isVisible] || [w ignoresMouseEvents])
            continue;
        if(NSPointInRect(screenPt, [w frame])) {
            NSInteger lvl = [w level];
            unsigned seq = [w _orderSeq];
            if(best == nil || lvl > bestLevel || (lvl == bestLevel && seq > bestSeq)) {
                best = w;
                bestLevel = lvl;
                bestSeq = seq;
            }
        }
    }
    return best;
}

/* Resolve the AppKit window under the HID pointer for both pointer and scroll
 * events, using SkyLight window hit-testing when available. */
static BOOL appkit_hid_lookup_window(AppKitHIDState *st, NSApplication *app,
                                     double backingScale, BOOL haveSL,
                                     BOOL shieldActive, BOOL processOwnsShield,
                                     BOOL blockOnOtherDrag, uint32_t activeCapture,
                                     BOOL allowKeyFallback, NSPoint screenPt,
                                     NSWindow **outWin, uint32_t *outTargetWid,
                                     AppKitSkyLightWinInfo *slWins, uint32_t *outSlCount,
                                     BOOL *outHaveList) {
    NSWindow *win = nil;
    BOOL deliver = NO;
    uint32_t targetWid = 0;
    uint32_t slCount = 0;
    BOOL haveList = NO;
    if(haveSL) {
        if((shieldActive && !processOwnsShield) || blockOnOtherDrag) {
            deliver = NO;
        } else {
            haveList = appkit_ca_query_windows_at_point(st, st->curX, st->curY,
                                                        backingScale, (activeCapture == 0),
                                                        slWins, &slCount);
            if(haveList) {
                BOOL (^ownsWid)(uint32_t) = ^BOOL(uint32_t wid) {
                    NSWindow *owned = [app windowWithWindowNumber:(NSInteger)wid];
                    return (owned != nil && owned != app->_menuBarWindow);
                };
                deliver = _appkit_should_deliver_pointer(st->curX, st->curY, backingScale,
                                                         shieldActive, processOwnsShield,
                                                         activeCapture, slWins, slCount,
                                                         ownsWid, &targetWid);
                if(deliver && targetWid != 0) {
                    win = [app windowWithWindowNumber:(NSInteger)targetWid];
                    if(win == nil)
                        deliver = NO;
                } else if(!deliver && activeCapture == 0 &&
                          !_appkit_win_list_has_grab_blocker(slWins, slCount) &&
                          (st->curY >= (double)[NSAppearance _harmonyMenuBarHeight] * backingScale || processOwnsShield)) {
                    NSWindow *popup = [app _highLevelPopupWindowAtScreenPoint:screenPt];
                    if(popup != nil) {
                        win = popup;
                        targetWid = (uint32_t)[popup windowNumber];
                        deliver = YES;
                    }
                }
            }
        }
    } else {
        win = [app _windowForScreenPoint:screenPt];
        if(win == nil && allowKeyFallback)
            win = [app keyWindow];
        if(win == nil && allowKeyFallback)
            win = [app mainWindow];
        deliver = (win != nil);
    }
    if(outWin) *outWin = win;
    if(outTargetWid) *outTargetWid = targetWid;
    if(outSlCount) *outSlCount = slCount;
    if(outHaveList) *outHaveList = haveList;
    return deliver;
}

static BOOL appkit_hid_natural_scroll_enabled(void) {
    static BOOL sCached = YES;
    static CFAbsoluteTime sLastCheck = 0.0;
    CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
    if (sLastCheck != 0.0 && (now - sLastCheck) < 5.0) {
        return sCached;
    }
    sLastCheck = now;
    CFPropertyListRef pv = CFPreferencesCopyValue(CFSTR("com.apple.swipescrolldirection"),
                                                  kCFPreferencesAnyApplication,
                                                  kCFPreferencesCurrentUser,
                                                  kCFPreferencesAnyHost);
    BOOL enabled = YES;
    if(pv != nil) {
        if(CFGetTypeID(pv) == CFBooleanGetTypeID())
            enabled = CFBooleanGetValue((CFBooleanRef)pv) ? YES : NO;
        CFRelease(pv);
    }
    sCached = enabled;
    return enabled;
}

static void appkit_iohid_callback(void *target, void *refcon, void *sender, IOHIDEventRef event) {
    (void)target;
    (void)sender;
    AppKitHIDState *st = (AppKitHIDState *)refcon;
    if(st == NULL || st->app == nil || event == NULL)
        return;

    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSApplication *app = st->app;
    NSDisplay *disp = (st->display != nil) ? st->display : [NSDisplay currentDisplay];

    IOHIDEventType type = IOHIDEventGetType(event);
    uint64_t sid = IOHIDEventGetSenderID(event);
    BOOL posted = NO;

    if(type == kIOHIDEventTypePointer) {
        CGDirectDisplayID did = SLMainDisplayID();
        double dispW = (did != 0) ? (double)SLDisplayPixelsWide(did) : 800.0;
        double dispH = (did != 0) ? (double)SLDisplayPixelsHigh(did) : 600.0;
        if(dispW <= 0.0) dispW = 800.0;
        if(dispH <= 0.0) dispH = 600.0;
        double rx = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerX);
        double ry = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerY);
        uint32_t rawBtn = (uint32_t)IOHIDEventGetIntegerValue(event, kIOHIDEventFieldPointerButtonMask);
        uint32_t btnMask = appkit_hid_combine_buttons(st, sid, rawBtn);

        BOOL isAbs = appkit_hid_sender_in_list(st->tabletSenders, st->tabletSenderCount, sid);
        BOOL isRel = appkit_hid_sender_in_list(st->mouseSenders, st->mouseSenderCount, sid);
        if(!isAbs && !isRel && sid != 0) {
            appkit_hid_refresh_senders(st);
            isAbs = appkit_hid_sender_in_list(st->tabletSenders, st->tabletSenderCount, sid);
            isRel = appkit_hid_sender_in_list(st->mouseSenders, st->mouseSenderCount, sid);
        }
        if(!isAbs && !isRel && rx >= 0.0 && rx <= 1.0 && ry >= 0.0 && ry <= 1.0 && (rx != 0.0 || ry != 0.0))
            isAbs = YES;

        double oldX = st->curX;
        double oldY = st->curY;
        SLSPointerState pstate;
        BOOL haveServerPointer = appkit_ca_query_pointer(st, &pstate);
        double pointerScale = 1.0;
        BOOL serverAssociated = YES;
        if (haveServerPointer) {
            pointerScale = (pstate.backing_scale >= 1.0) ? pstate.backing_scale : 1.0;
            serverAssociated = (pstate.associated != 0);
        }
        double moveDx = 0.0, moveDy = 0.0; /* movement in physical pixels */
        if(isAbs) {
            int32_t physW = (dispW > 1.0) ? (int32_t)(dispW - 1.0) : (int32_t)dispW;
            int32_t physH = (dispH > 1.0) ? (int32_t)(dispH - 1.0) : (int32_t)dispH;
            BOOL buttonOnlyZero = (rx == 0.0 && ry == 0.0 && btnMask != st->prevBtnMask &&
                                   (st->curX > 8.0 || st->curY > 8.0));
            if (!buttonOnlyZero) {
                double sampleX = (double)llround(rx * (double)physW);
                double sampleY = (double)llround(ry * (double)physH);
                if (st->absInitialized) {
                    moveDx = sampleX - st->absX;
                    moveDy = sampleY - st->absY;
                } else if (haveServerPointer) {
                    moveDx = sampleX - pstate.x * pointerScale;
                    moveDy = sampleY - pstate.y * pointerScale;
                } else if (st->curInitialized) {
                    moveDx = sampleX - oldX;
                    moveDy = sampleY - oldY;
                }
                st->absX = sampleX;
                st->absY = sampleY;
                st->absInitialized = YES;
                if (haveServerPointer && !serverAssociated) {
                    /* Disassociated: keep the anchored event location. */
                    st->curX = pstate.x * pointerScale;
                    st->curY = pstate.y * pointerScale;
                    st->curInitialized = YES;
                } else if (rx != 0.0 || ry != 0.0 || !st->curInitialized ||
                           btnMask == st->prevBtnMask) {
                    /* Absolute devices carry the event position.  Keep it for
                     * button transitions even when a following flick has moved
                     * the server pointer (P2-LIVE-43). */
                    st->curX = sampleX;
                    st->curY = sampleY;
                    st->curInitialized = YES;
                }
            }
        } else if(haveServerPointer) {
            if(!st->curInitialized) {
                oldX = pstate.x * pointerScale;
                oldY = pstate.y * pointerScale;
            }
            /* The server owns the pointer position; each HID event owns its
             * relative movement so queued events keep their own deltas. */
            st->curX = pstate.x * pointerScale;
            st->curY = pstate.y * pointerScale;
            st->curInitialized = YES;
            moveDx = rx;
            moveDy = ry;
        } else {
            if(!st->curInitialized) {
                st->curX = dispW * 0.5;
                st->curY = dispH * 0.5;
                oldX = st->curX;
                oldY = st->curY;
            }
            st->curX += rx;
            st->curY += ry;
            st->curInitialized = YES;
            moveDx = rx;
            moveDy = ry;
        }
        if(st->curX < 0.0) st->curX = 0.0;
        if(st->curY < 0.0) st->curY = 0.0;
        if(st->curX >= dispW) st->curX = dispW - 1.0;
        if(st->curY >= dispH) st->curY = dispH - 1.0;

        BOOL shieldActive = NO;
        double backingScale = 1.0;
        BOOL processOwnsShield = [app _ownsShieldingWindow];
        uint32_t prev = st->prevBtnMask;
        st->prevBtnMask = btnMask;
        int btnTransition = (((prev ^ btnMask) & 3) != 0);

        static BOOL sCachedHaveSL = NO;
        static BOOL sCachedShield = NO;
        static double sCachedScale = 1.0;
        static CFAbsoluteTime sStatsTime = 0.0;
        CFAbsoluteTime nowStats = CFAbsoluteTimeGetCurrent();
        BOOL haveSL = NO;
        if (!btnTransition && sStatsTime != 0.0 && (nowStats - sStatsTime) < 0.10) {
            haveSL = sCachedHaveSL;
            shieldActive = sCachedShield;
            backingScale = sCachedScale;
        } else {
            haveSL = appkit_ca_query_stats(st, &shieldActive, &backingScale);
            sCachedHaveSL = haveSL;
            sCachedShield = shieldActive;
            sCachedScale = backingScale;
            sStatsTime = nowStats;
        }
        if (!haveSL || backingScale < 1.0) {
            NSScreen *ms = [NSScreen mainScreen];
            backingScale = (ms != nil) ? (double)[ms backingScaleFactor] : 1.0;
            if (backingScale < 1.0)
                backingScale = 1.0;
        }
        if (haveServerPointer)
            backingScale = pointerScale;
        double dx = moveDx / backingScale;
        double dy = moveDy / backingScale;
        NSPoint screenPt = NSZeroPoint;
        _appkit_hid_physical_to_logical_screen_point(st->curX, st->curY, dispH, backingScale,
                                                     &screenPt);

        NSWindow *win = nil;
        AppKitSkyLightWinInfo slWins[CA_WIN_LIST_MAX];
        uint32_t slCount = 0;
        BOOL haveList = NO;
        uint32_t targetWid = 0;
        uint32_t activeCapture = ((prev & 3) != 0) ? st->capturedWinNum : 0;
        BOOL dragElsewhere = ((prev & 3) != 0 && st->capturedWinNum == 0);
        BOOL deliver = appkit_hid_lookup_window(st, app, backingScale, haveSL,
                                                shieldActive, processOwnsShield,
                                                dragElsewhere, activeCapture, NO,
                                                screenPt, &win, &targetWid,
                                                slWins, &slCount, &haveList);
        if (haveSL) {
            if (shieldActive && !processOwnsShield) {
                st->capturedWinNum = 0;
            } else if (dragElsewhere) {
                /* The press went to another app, so its drag and release do too. */
            } else if (haveList) {
                if (!(prev & 3) && (btnMask & 3)) {
                    st->capturedWinNum = deliver ? targetWid : 0;
                } else if ((btnMask & 3) == 0) {
                    st->capturedWinNum = 0;
                }
            } else {
                st->capturedWinNum = 0;
            }
        }

        if (haveSL && btnTransition) {
            uint32_t focusedWid = 0;
            BOOL switcherActive = NO;
            double wmScale = backingScale;
            if (appkit_ca_query_wm(st, &focusedWid, &switcherActive, &wmScale)) {
                dispatch_async(dispatch_get_main_queue(), ^{
                    [app _reconcileSkyLightFocus:focusedWid];
                });
                posted = YES;
            }
        }

        if (deliver && win != nil) {
            NSPoint loc = NSMakePoint(screenPt.x - [win frame].origin.x,
                                      screenPt.y - [win frame].origin.y);
            if (haveSL && haveList && targetWid != 0) {
                for (uint32_t i = 0; i < slCount; i++) {
                    if (slWins[i].wid == targetWid && slWins[i].w > 0 && slWins[i].h > 0) {
                        double slWinX = (double)slWins[i].x;
                        double slWinY = (double)slWins[i].y;
                        double slDispH = dispH;
                        double slScale = backingScale;
                        NSPoint syncedOrigin = NSZeroPoint;
                        _appkit_skylight_origin_to_logical_origin(
                            slWinX, slWinY, [win frame].size, slDispH, slScale, &syncedOrigin);
                        if (fabs((double)syncedOrigin.x - (double)[win frame].origin.x) >= 0.5 ||
                            fabs((double)syncedOrigin.y - (double)[win frame].origin.y) >= 0.5) {
                            NSWindow *syncWin = [win retain];
                            dispatch_async(dispatch_get_main_queue(), ^{
                                [syncWin _syncOriginFromSkyLightX:slWinX
                                                                y:slWinY
                                                     screenHeight:slDispH
                                                     backingScale:slScale];
                                [syncWin release];
                            });
                        }
                        _appkit_hid_physical_to_logical_window_point(
                            st->curX, st->curY, slWinX, slWinY,
                            (double)slWins[i].h, backingScale, &loc);
                        break;
                    }
                }
            }
            struct timespec ts;
            clock_gettime(CLOCK_MONOTONIC, &ts);
            NSTimeInterval now = (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;

            if(!(prev & 1) && (btnMask & 1)) {
                if((now - st->lastClickTime) > [disp doubleClickInterval])
                    st->clickCount = 1;
                else
                    st->clickCount++;
                st->lastClickTime = now;
                NSEvent *e = [NSEvent mouseEventWithType:NSLeftMouseDown
                                                location:loc
                                           modifierFlags:st->modFlags
                                                  window:win
                                              clickCount:st->clickCount
                                                  deltaX:dx
                                                  deltaY:dy];
                [disp postEvent:e atStart:NO];
                posted = YES;
            } else if((prev & 1) && !(btnMask & 1)) {
                NSEvent *e = [NSEvent mouseEventWithType:NSLeftMouseUp
                                                location:loc
                                           modifierFlags:st->modFlags
                                                  window:win
                                              clickCount:st->clickCount
                                                  deltaX:dx
                                                  deltaY:dy];
                [disp postEvent:e atStart:NO];
                posted = YES;
            } else if(!(prev & 2) && (btnMask & 2)) {
                if((now - st->lastRightClickTime) > [disp doubleClickInterval])
                    st->rightClickCount = 1;
                else
                    st->rightClickCount++;
                st->lastRightClickTime = now;
                NSEvent *e = [NSEvent mouseEventWithType:NSRightMouseDown
                                                location:loc
                                           modifierFlags:st->modFlags
                                                  window:win
                                              clickCount:st->rightClickCount
                                                  deltaX:dx
                                                  deltaY:dy];
                [disp postEvent:e atStart:NO];
                posted = YES;
            } else if((prev & 2) && !(btnMask & 2)) {
                NSEvent *e = [NSEvent mouseEventWithType:NSRightMouseUp
                                                location:loc
                                           modifierFlags:st->modFlags
                                                  window:win
                                              clickCount:st->rightClickCount
                                                  deltaX:dx
                                                  deltaY:dy];
                [disp postEvent:e atStart:NO];
                posted = YES;
            } else if(dx != 0.0 || dy != 0.0) {
                NSEventType mt = (btnMask & 1) ? NSLeftMouseDragged :
                                 ((btnMask & 2) ? NSRightMouseDragged : NSMouseMoved);
                NSEvent *e = [NSEvent mouseEventWithType:mt
                                                location:loc
                                           modifierFlags:st->modFlags
                                                  window:win
                                              clickCount:0
                                                  deltaX:dx
                                                  deltaY:dy];
                [disp postEvent:e atStart:NO];
                posted = YES;
            }
        }
    } else if(type == kIOHIDEventTypeKeyboard) {
        CFIndex page = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsagePage);
        CFIndex usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
        CFIndex down = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown);
        if(page == 0x07) {
            unsigned short modKeyCode = 0;
            BOOL isModKey = _appkit_hid_update_modifiers(&st->modKeysDown, (uint32_t)usage,
                                                         (down != 0), &st->modFlags, &modKeyCode);
            if (isModKey) {
                [disp _setModifierFlags:st->modFlags];
            }

            BOOL shieldActive = NO;
            double backingScale = 1.0;
            uint32_t focusedWid = 0;
            BOOL switcherActive = NO;
            BOOL processOwnsShield = [app _ownsShieldingWindow];
            BOOL haveSL = appkit_ca_query_stats(st, &shieldActive, &backingScale) &&
                          appkit_ca_query_wm(st, &focusedWid, &switcherActive, &backingScale);

            NSWindow *win = nil;
            BOOL deliverKey = NO;
            if (haveSL) {
                BOOL (^ownsWid)(uint32_t) = ^BOOL(uint32_t wid) {
                    NSWindow *owned = [app windowWithWindowNumber:(NSInteger)wid];
                    return (owned != nil && owned != app->_menuBarWindow);
                };
                deliverKey = _appkit_should_deliver_keyboard(shieldActive, processOwnsShield,
                                                             switcherActive, focusedWid, ownsWid);
                if (deliverKey) {
                    win = [app windowWithWindowNumber:(NSInteger)focusedWid];
                    if (win == nil && processOwnsShield)
                        win = [app keyWindow];
                    if (win == nil)
                        deliverKey = NO;
                }
            } else {
                win = [app keyWindow];
                if(win == nil) win = [app mainWindow];
                if(win == nil) {
                    os_unfair_lock_lock(&sWindowsLock);
                    NSArray *wins = [NSArray arrayWithArray:app->_windows];
                    os_unfair_lock_unlock(&sWindowsLock);
                    for(NSUInteger i = 0; i < [wins count]; i++) {
                        NSWindow *cand = [wins objectAtIndex:i];
                        if([cand isVisible] && [cand canBecomeKeyWindow]) {
                            win = cand;
                            break;
                        }
                    }
                }
                deliverKey = (win != nil);
            }

            if (deliverKey && win != nil) {
                if (isModKey) {
                    NSEvent *e = [NSEvent keyEventWithType:NSFlagsChanged
                                                  location:NSZeroPoint
                                             modifierFlags:st->modFlags
                                                    timestamp:0.0
                                                 windowNumber:[win windowNumber]
                                                      context:nil
                                                characters:@""
                               charactersIgnoringModifiers:@""
                                                 isARepeat:NO
                                                   keyCode:modKeyCode];
                    [disp postEvent:e atStart:NO];
                    posted = YES;
                } else {
                    unsigned short kc = 0;
                    unichar ch = 0, chIg = 0;
                    BOOL hasChar = NO, hasCharIg = NO;
                    NSUInteger eventMods = st->modFlags;
                    _appkit_hid_translate_key_u16((uint32_t)usage, st->modFlags,
                                                  &kc, &ch, &chIg, &hasChar, &hasCharIg,
                                                  &eventMods);
                    NSString *chars = hasChar
                        ? [NSString stringWithCharacters:&ch length:1]
                        : @"";
                    NSString *charsIg = hasCharIg
                        ? [NSString stringWithCharacters:&chIg length:1]
                        : @"";
                    NSEvent *e = [NSEvent keyEventWithType:(down ? NSKeyDown : NSKeyUp)
                                                  location:NSZeroPoint
                                             modifierFlags:eventMods
                                                    timestamp:0.0
                                                 windowNumber:[win windowNumber]
                                                      context:nil
                                                characters:chars
                               charactersIgnoringModifiers:charsIg
                                                 isARepeat:NO
                                                   keyCode:kc];
                    [disp postEvent:e atStart:NO];
                    posted = YES;
                }
            }
        }
    } else if(type == kIOHIDEventTypeScroll) {
        CGDirectDisplayID did = SLMainDisplayID();
        double dispW = (did != 0) ? (double)SLDisplayPixelsWide(did) : 800.0;
        double dispH = (did != 0) ? (double)SLDisplayPixelsHigh(did) : 600.0;
        if(dispW <= 0.0) dispW = 800.0;
        if(dispH <= 0.0) dispH = 600.0;
        double sx = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldScrollX);
        double sy = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldScrollY);
        int isPixels = (int)IOHIDEventGetIntegerValue(event, kIOHIDEventFieldScrollIsPixels);
        uint32_t options = (uint32_t)IOHIDEventGetEventFlags(event);
        eden_scroll_event_fields_t scrollFields;
        eden_scroll_decode(sx, sy, isPixels, options, &scrollFields);
        if(scrollFields.deliver) {
            SLSPointerState pstate;
            if(appkit_ca_query_pointer(st, &pstate)) {
                double ps = (pstate.backing_scale >= 1.0) ? pstate.backing_scale : 1.0;
                st->curX = pstate.x * ps;
                st->curY = pstate.y * ps;
                st->curInitialized = YES;
            } else if(!st->curInitialized) {
                st->curX = dispW * 0.5;
                st->curY = dispH * 0.5;
                st->curInitialized = YES;
            }
            if(st->curX < 0.0) st->curX = 0.0;
            if(st->curY < 0.0) st->curY = 0.0;
            if(st->curX >= dispW) st->curX = dispW - 1.0;
            if(st->curY >= dispH) st->curY = dispH - 1.0;
            BOOL shieldActive = NO;
            double backingScale = 1.0;
            BOOL processOwnsShield = [app _ownsShieldingWindow];
            BOOL haveSL = appkit_ca_query_stats(st, &shieldActive, &backingScale);
            if(!haveSL || backingScale < 1.0) {
                NSScreen *ms = [NSScreen mainScreen];
                backingScale = (ms != nil) ? (double)[ms backingScaleFactor] : 1.0;
                if(backingScale < 1.0)
                    backingScale = 1.0;
            }

            NSPoint screenPt = NSZeroPoint;
            _appkit_hid_physical_to_logical_screen_point(st->curX, st->curY, dispH, backingScale,
                                                         &screenPt);

            NSWindow *win = nil;
            AppKitSkyLightWinInfo slWins[CA_WIN_LIST_MAX];
            uint32_t slCount = 0;
            BOOL haveList = NO;
            uint32_t targetWid = 0;
            BOOL deliver = appkit_hid_lookup_window(st, app, backingScale, haveSL,
                                                    shieldActive, processOwnsShield,
                                                    NO, 0, YES, screenPt,
                                                    &win, &targetWid, slWins,
                                                    &slCount, &haveList);

            if(deliver && win != nil) {
                NSPoint loc = NSMakePoint(screenPt.x - [win frame].origin.x,
                                          screenPt.y - [win frame].origin.y);
                if(haveSL && haveList && targetWid != 0) {
                    for(uint32_t i = 0; i < slCount; i++) {
                        if(slWins[i].wid == targetWid && slWins[i].w > 0 && slWins[i].h > 0) {
                            _appkit_hid_physical_to_logical_window_point(
                                st->curX, st->curY, (double)slWins[i].x, (double)slWins[i].y,
                                (double)slWins[i].h, backingScale, &loc);
                            break;
                        }
                    }
                }
                NSEvent *e = EdenNSEventCreateScrollEvent(
                    loc, st->modFlags, win,
                    scrollFields.delta_x, scrollFields.delta_y,
                    scrollFields.scrolling_delta_x, scrollFields.scrolling_delta_y,
                    scrollFields.has_precise_deltas ? YES : NO,
                    (NSEventPhase)scrollFields.phase,
                    (NSEventPhase)scrollFields.momentum_phase,
                    appkit_hid_natural_scroll_enabled());
                if(e != nil) {
                    [disp postEvent:e atStart:NO];
                    posted = YES;
                }
            }
        }
    }

    if(posted)
        [app _wakeUp];
    [pool release];
}

-(void)hidEventLoop:(id)object {
    (void)object;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    IOHIDEventSystemClientRef client = IOHIDEventSystemClientCreateWithType(
        kCFAllocatorDefault, kIOHIDEventSystemClientTypeMonitor, NULL);
    if(client == NULL) {
        NSLog(@"AppKit: IOHIDEventSystemClientCreateWithType returned NULL (com.apple.iohideventsystem unavailable)");
        [pool release];
        return;
    }
    _hidClient = client;

    AppKitHIDState *st = (AppKitHIDState *)calloc(1, sizeof(AppKitHIDState));
    st->app = self;
    st->display = _display;
    st->client = client;

    appkit_hid_refresh_senders(st);

    IOHIDEventSystemClientRegisterEventCallback(client, appkit_iohid_callback, self, st);
    IOHIDEventSystemClientScheduleWithRunLoop(client, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    [pool release];
    CFRunLoopRun();
}

static void _appkitWakeSourcePerform(void *info) {
    (void)info;
}

static CFRunLoopSourceRef sAppWakeSource = NULL;
static dispatch_source_t sEdenTermSource = NULL;
static volatile sig_atomic_t sEdenTermPending = 0;
static volatile sig_atomic_t sEdenTerminating = 0;
static volatile sig_atomic_t sEdenTermReplyPending = 0;

static void _edenTermSignalHandler(int sig) {
    (void)sig;
    /* A real handler (not SIG_IGN) is reset to SIG_DFL across fork+exec, so
     * children such as shells and sleep still react to SIGTERM.  The dispatch
     * source below is the only place that sets sEdenTermPending and wakes. */
}

static void _edenNotifySessionQuitCanceled(void) {
    const char *path = "/var/run/eden-loginwindow.sock";
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return;
    struct timeval tv;
    tv.tv_sec = 1;
    tv.tv_usec = 0;
    (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, path, sizeof(addr.sun_path) - 1);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
        const char *cmd = "QUITCANCEL\n";
        size_t len = strlen(cmd);
        size_t off = 0;
        while (off < len) {
            ssize_t n = write(fd, cmd + off, len - off);
            if (n <= 0)
                break;
            off += (size_t)n;
        }
        if (off == len) {
            char reply[64];
            (void)read(fd, reply, sizeof(reply));
        }
    }
    close(fd);
}

static void _edenEnsureTerminateSignalSource(NSApplication *app) {
    if (sEdenTermSource != NULL)
        return;
    /* The session manager (loginwindow) asks applications to quit by sending
     * SIGTERM.  Install a real handler only when the application has not set
     * one of its own, then convert the signal into the normal Cocoa
     * termination path so documents can save and the delegate may cancel or
     * defer (NSTerminateLater). */
    struct sigaction oldact;
    memset(&oldact, 0, sizeof(oldact));
    if (sigaction(SIGTERM, NULL, &oldact) == 0 && oldact.sa_handler == SIG_DFL) {
        struct sigaction act;
        memset(&act, 0, sizeof(act));
        act.sa_handler = _edenTermSignalHandler;
        sigemptyset(&act.sa_mask);
        (void)sigaction(SIGTERM, &act, NULL);
    }
    sEdenTermSource = dispatch_source_create(DISPATCH_SOURCE_TYPE_SIGNAL, SIGTERM, 0,
                                             dispatch_get_main_queue());
    if (sEdenTermSource == NULL)
        return;
    dispatch_source_set_event_handler(sEdenTermSource, ^{
        sEdenTermPending = 1;
        [app _wakeUp];
    });
    dispatch_resume(sEdenTermSource);
}

-(CFRunLoopSourceRef)_wakeRunLoopSource {
    return sAppWakeSource;
}

-(int)_drainPipe {
    if(_machEventPipe[0] < 0)
        return 0;
    char junk[64];
    int total = 0;
    ssize_t n;
    while((n = read(_machEventPipe[0], junk, sizeof(junk))) > 0) {
        total += (int)n;
    }
    return total;
}

-(int)_wakeUp {
    int r = 0;
    if(_machEventPipe[1] >= 0) {
        ssize_t w = write(_machEventPipe[1], "\n", 2);
        if(w > 0)
            r = (int)w;
    }
    CFRunLoopSourceRef src = sAppWakeSource;
    if(src != NULL) {
        CFRunLoopSourceSignal(src);
        CFRunLoopWakeUp(CFRunLoopGetMain());
    }
    return r;
}

-(id)init {
    self = [super init];
    if (self == nil)
        return nil;
    if(NSApp)
        NSAssert(!NSApp, @"NSApplication is a singleton");
    NSApp=[self retain];
    signal(SIGPIPE, SIG_IGN);

    if(pipe(_machEventPipe) != 0) {
        NSLog(@"pipe: %s", strerror(errno));
        exit(-1);
    }
    for(int i = 0; i < 2; i++) {
        int fl = fcntl(_machEventPipe[i], F_GETFL, 0);
        if(fl >= 0)
            (void)fcntl(_machEventPipe[i], F_SETFL, fl | O_NONBLOCK);
    }
    _inputSource = [[NSSelectInputSource socketInputSourceWithSocket:
            [[NSSocket_bsd socketWithDescriptor:_machEventPipe[0]] retain]] retain];
    [_inputSource setSelectEventMask:NSSelectReadEvent];

    [NSRunLoop currentRunLoop];
    CFRunLoopRef mainRL = CFRunLoopGetMain();
    if(mainRL != NULL) {
        CFRunLoopAddCommonMode(mainRL, (CFStringRef)NSModalPanelRunLoopMode);
        CFRunLoopAddCommonMode(mainRL, (CFStringRef)NSEventTrackingRunLoopMode);
        if(sAppWakeSource == NULL) {
            CFRunLoopSourceContext wakeCtx;
            memset(&wakeCtx, 0, sizeof(wakeCtx));
            wakeCtx.version = 0;
            wakeCtx.perform = _appkitWakeSourcePerform;
            sAppWakeSource = CFRunLoopSourceCreate(kCFAllocatorDefault, 0, &wakeCtx);
        }
        if(sAppWakeSource != NULL) {
            CFRunLoopAddSource(mainRL, sAppWakeSource, kCFRunLoopCommonModes);
        }
    }
    _edenEnsureTerminateSignalSource(self);

    _hidClient = NULL;
    _menuBarWindow = nil;
    _display=[[NSDisplay currentDisplay] retain];
    _windows=[[NSMutableArray new] retain];
    _mainMenu=nil;
    _appleMenu=nil;

    NSBundle *mainBundle = [NSBundle mainBundle];
    bundleID = [[mainBundle bundleIdentifier] retain];
    if(bundleID == nil)
        bundleID = [[NSString stringWithFormat:@"unix.%u", getpid()] retain];

    (void)SLSMainConnectionID();
    [NSThread detachNewThreadSelector:@selector(hidEventLoop:) toTarget:self withObject:nil];

    _dockTile=[[NSDockTile alloc] initWithOwner:self];
    _modalStack=[NSMutableArray new];
    _lock=NSZoneMalloc(NULL,sizeof(pthread_mutex_t));
    pthread_mutex_init(_lock,NULL);

    _isActive = YES;
    CFNotificationCenterAddObserver(
        CFNotificationCenterGetDistributedCenter(),
        self,
        _edenAppearanceChangedCallback,
        CFSTR("AppleInterfaceThemeChangedNotification"),
        NULL,
        CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(
        CFNotificationCenterGetDistributedCenter(),
        self,
        _edenAppearanceChangedCallback,
        CFSTR("org.edenos.harmony.themeChanged"),
        NULL,
        CFNotificationSuspensionBehaviorDeliverImmediately);
    {
        static int sHarmonyNotifyToken = 0;
        static int sAppleNotifyToken = 0;
        static int sFocusNotifyToken = 0;
        static int sZoomMenuNotifyToken = 0;
        static int sArrangeMenuNotifyToken = 0;
        static int sReopenNotifyToken = 0;
        static int sDisplayGeometryNotifyToken = 0;
        if (sHarmonyNotifyToken == 0) {
            NSApplication *appRef = self;
            (void)notify_register_dispatch("org.edenos.harmony.themeChanged",
                                           &sHarmonyNotifyToken,
                                           dispatch_get_main_queue(),
                                           ^(int token) {
                (void)token;
                _edenAppearanceChangedCallback(NULL, appRef, CFSTR("org.edenos.harmony.themeChanged"), NULL, NULL);
            });
        }
        if (sAppleNotifyToken == 0) {
            NSApplication *appRef = self;
            (void)notify_register_dispatch("com.apple.Appearance.themeChanged",
                                           &sAppleNotifyToken,
                                           dispatch_get_main_queue(),
                                           ^(int token) {
                (void)token;
                _edenAppearanceChangedCallback(NULL, appRef, CFSTR("com.apple.Appearance.themeChanged"), NULL, NULL);
            });
        }
        if (sFocusNotifyToken == 0) {
            NSApplication *appRef = self;
            (void)notify_register_dispatch(kSLSFocusChangedNotification,
                                           &sFocusNotifyToken,
                                           dispatch_get_main_queue(),
                                           ^(int token) {
                (void)token;
                NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
                CGSConnectionID cid = SLSMainConnectionID();
                uint32_t focusedWid = 0;
                if (cid != 0 &&
                    SLSGetFocusedWindowIDCached(cid, &focusedWid) == kSLSErrorSuccess) {
                    [appRef _reconcileSkyLightFocus:focusedWid];
                }
                [appRef _wakeUp];
                [pool release];
            });
        }
        if (sZoomMenuNotifyToken == 0) {
            NSApplication *appRef = self;
            (void)notify_register_dispatch("org.edenos.appkit.menuAction.performZoom",
                                           &sZoomMenuNotifyToken,
                                           dispatch_get_main_queue(),
                                           ^(int token) {
                _edenDispatchMenuActionToken(appRef, token, @selector(performZoom:));
            });
        }
        if (sArrangeMenuNotifyToken == 0) {
            NSApplication *appRef = self;
            (void)notify_register_dispatch("org.edenos.appkit.menuAction.arrangeInFront",
                                           &sArrangeMenuNotifyToken,
                                           dispatch_get_main_queue(),
                                           ^(int token) {
                _edenDispatchMenuActionToken(appRef, token, @selector(arrangeInFront:));
            });
        }
        if (sReopenNotifyToken == 0) {
            NSApplication *appRef = self;
            char reopenTopic[96];
            snprintf(reopenTopic, sizeof(reopenTopic),
                     "org.edenos.appkit.reopenApplication.%d", (int)getpid());
            (void)notify_register_dispatch(reopenTopic,
                                           &sReopenNotifyToken,
                                           dispatch_get_main_queue(),
                                           ^(int token) {
                (void)token;
                NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
                [appRef _reopen];
                [appRef _wakeUp];
                [pool release];
            });
        }
        if (sDisplayGeometryNotifyToken == 0) {
            NSApplication *appRef = self;
            (void)notify_register_dispatch(kSLSDisplayGeometryChangedNotification,
                                           &sDisplayGeometryNotifyToken,
                                           dispatch_get_main_queue(),
                                           ^(int token) {
                (void)token;
                NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
                [[NSDisplay currentDisplay] _refreshScreens];
                [[NSNotificationCenter defaultCenter]
                    postNotificationName:NSApplicationDidChangeScreenParametersNotification
                                  object:appRef];
                [appRef _wakeUp];
                [pool release];
            });
        }
    }
    [[NSAppleEventManager sharedAppleEventManager]
        setEventHandler:self
            andSelector:@selector(_handleReopenAppleEvent:withReplyEvent:)
          forEventClass:(AEEventClass)0x61657674u /* kCoreEventClass ('aevt') */
             andEventID:(AEEventID)0x72617070u    /* kAEReopenApplication ('rapp') */];
    (void)AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments,
                                (AEEventHandlerUPP)_edenOpenDocumentsAppleEventHandler,
                                (SRefCon)self, false);
    [self _showSplashImage];
    return NSApp;
}

-(NSSelectInputSource *)inputSource {
    return _inputSource;
}

-(mach_port_t)_wsServicePort {
    return MACH_PORT_NULL;
}

-(void)dealloc {
    if(_menuBarWindow != nil) {
        [_menuBarWindow close];
        [_menuBarWindow release];
        _menuBarWindow = nil;
    }
    [_appleMenu release];
    _appleMenu = nil;
    [super dealloc];
}

-(NSGraphicsContext *)context {
   return [NSGraphicsContext currentContext];
}

-(id)delegate {
   return _delegate;
}

-(NSArray *)windows {
   return _windows;
}

-(NSWindow *)windowWithWindowNumber:(NSInteger)number {
   if(number <= 0)
    return nil;
   if(_menuBarWindow != nil && (uint32_t)[_menuBarWindow windowNumber] == (uint32_t)number)
    return _menuBarWindow;

   NSWindow *found = nil;
   os_unfair_lock_lock(&sWindowsLock);
   NSUInteger count = [_windows count];
   for(NSUInteger i = 0; i < count; i++){
    NSWindow *check = [_windows objectAtIndex:i];
    if((uint32_t)[check windowNumber] == (uint32_t)number) {
     found = [check retain];
     break;
    }
   }
   os_unfair_lock_unlock(&sWindowsLock);

   return [found autorelease];
}

-(NSMenu *)mainMenu {
   return _mainMenu;
}

-(NSMenu *)menu {
  return [self mainMenu];
}

-(NSMenu *)windowsMenu {
   if(_windowsMenu==nil) {
    _windowsMenu=[[NSApp mainMenu] _menuWithName:@"_NSWindowsMenu"];
    if (_windowsMenu && ![[[_windowsMenu itemArray] lastObject] isSeparatorItem])
     [_windowsMenu addItem:[NSMenuItem separatorItem]];
   }

   return _windowsMenu;
}

-(NSWindow *)mainWindow {
   return _mainWindow;
}

-(void)_setMainWindow:(NSWindow *)window {
   _mainWindow=window;
}

-(NSWindow *)keyWindow {
   return _keyWindow;
}

-(void)_setKeyWindow:(NSWindow *)window {
   _keyWindow=window;
}

-(NSImage *)applicationIconImage {
   return _applicationIconImage;
}

-(BOOL)isActiveExcludingWindow:(NSWindow *)exclude {
   int count=[_windows count];

   while(--count>=0){
    NSWindow *check=[_windows objectAtIndex:count];

    if(check==exclude)
     continue;

    if([check _isActive])
     return YES;
   }

   return _isActive;
}

-(BOOL)isActive {
   return [self isActiveExcludingWindow:nil];
}

-(BOOL)isHidden {
    return _isHidden;
}

-(BOOL)isRunning {
   return _isRunning;
}

-(BOOL)isFullKeyboardAccessEnabled {
   CFPropertyListRef val = CFPreferencesCopyAppValue(CFSTR("AppleKeyboardUIMode"),
                                                     kCFPreferencesAnyApplication);
   if (val == NULL) {
      return NO;
   }
   BOOL enabled = NO;
   if (CFGetTypeID(val) == CFNumberGetTypeID()) {
      int mode = 0;
      if (CFNumberGetValue((CFNumberRef)val, kCFNumberIntType, &mode)) {
         enabled = ((mode & 2) != 0);
      }
   } else if (CFGetTypeID(val) == CFStringGetTypeID()) {
      SInt32 mode = CFStringGetIntValue((CFStringRef)val);
      enabled = ((mode & 2) != 0);
   } else if (CFGetTypeID(val) == CFBooleanGetTypeID()) {
      enabled = CFBooleanGetValue((CFBooleanRef)val) ? YES : NO;
   }
   CFRelease(val);
   return enabled;
}

-(NSApplicationOcclusionState)occlusionState {
   if (_isHidden) {
      return 0;
   }
   os_unfair_lock_lock(&sWindowsLock);
   NSArray *wins = [NSArray arrayWithArray:_windows];
   os_unfair_lock_unlock(&sWindowsLock);
   for (NSWindow *w in wins) {
      if (w != _menuBarWindow && [w isVisible]) {
         return NSApplicationOcclusionStateVisible;
      }
   }
   return 0;
}

-(BOOL)isRegisteredForRemoteNotifications {
   return [objc_getAssociatedObject(self,&kEdenAppRemoteNotificationsRegisteredKey) boolValue];
}

-(void)registerForRemoteNotifications {
   objc_setAssociatedObject(self,&kEdenAppRemoteNotificationsRegisteredKey,
                            [NSNumber numberWithBool:YES],
                            OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   if([_delegate respondsToSelector:@selector(application:didRegisterForRemoteNotificationsWithDeviceToken:)])
      [_delegate application:self didRegisterForRemoteNotificationsWithDeviceToken:[NSData data]];
}

-(void)unregisterForRemoteNotifications {
   objc_setAssociatedObject(self,&kEdenAppRemoteNotificationsRegisteredKey,nil,
                            OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(NSWindow *)makeWindowsPerform:(SEL)selector inOrder:(BOOL)inOrder {
   if(selector==NULL)
    return nil;
   NSArray *candidates=inOrder ? [self orderedWindows] : [NSArray arrayWithArray:_windows];
   for(NSWindow *window in candidates){
    if(![window respondsToSelector:selector])
     continue;
    id (*perform)(id,SEL) = (id (*)(id,SEL))[window methodForSelector:selector];
    id result=perform(window,selector);
    if(result!=nil)
     return window;
   }
   return nil;
}

-(void)miniaturizeAll:sender {
   int count=[_windows count];

   while(--count>=0)
    [[_windows objectAtIndex:count] miniaturize:sender];
}

-(NSArray *)orderedDocuments {
   NSMutableArray *result=[NSMutableArray array];
   NSArray        *orderedWindows=[self orderedWindows];

   for(NSWindow *checkWindow in orderedWindows){
    NSDocument *checkDocument=[[checkWindow windowController] document];

    if(checkDocument!=nil)
     [result addObject:checkDocument];
   }

   return result;
}

-(NSArray *)orderedWindows {
  extern NSArray *CGSOrderedWindowNumbers(void);

  NSMutableArray *result=[NSMutableArray array];
  NSArray *numbers=CGSOrderedWindowNumbers();

  for(NSNumber *number in numbers){
   NSWindow *window=[self windowWithWindowNumber:[number integerValue]];

   if(window!=nil && ![window isKindOfClass:[NSPanel class]])
    [result addObject:window];
  }

  return result;
}

-(void)preventWindowOrdering {
   objc_setAssociatedObject(self,&kEdenAppPreventOrderingKey,[NSNumber numberWithBool:YES],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   [self performSelector:@selector(_edenClearPreventWindowOrdering) withObject:nil afterDelay:0.0];
}

-(void)_edenClearPreventWindowOrdering {
   objc_setAssociatedObject(self,&kEdenAppPreventOrderingKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

static void _edenRegisterDelegateNotification(id delegate, NSApplication *app,
                                              NSString *name, SEL selector) {
    if (delegate != nil && [delegate respondsToSelector:selector]) {
        [[NSNotificationCenter defaultCenter] addObserver:delegate
                                                 selector:selector
                                                     name:name
                                                   object:app];
    }
}

static void _edenUnregisterDelegateNotification(id delegate, NSApplication *app,
                                                NSString *name, SEL selector) {
    if (delegate != nil && [delegate respondsToSelector:selector]) {
        [[NSNotificationCenter defaultCenter] removeObserver:delegate
                                                         name:name
                                                       object:app];
    }
}

-(void)unregisterDelegate {
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationWillFinishLaunchingNotification, @selector(applicationWillFinishLaunching:));
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationDidFinishLaunchingNotification, @selector(applicationDidFinishLaunching:));
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationWillBecomeActiveNotification, @selector(applicationWillBecomeActive:));
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationDidBecomeActiveNotification, @selector(applicationDidBecomeActive:));
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationWillResignActiveNotification, @selector(applicationWillResignActive:));
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationDidResignActiveNotification, @selector(applicationDidResignActive:));
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationWillHideNotification, @selector(applicationWillHide:));
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationDidHideNotification, @selector(applicationDidHide:));
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationWillUnhideNotification, @selector(applicationWillUnhide:));
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationDidUnhideNotification, @selector(applicationDidUnhide:));
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationWillUpdateNotification, @selector(applicationWillUpdate:));
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationDidUpdateNotification, @selector(applicationDidUpdate:));
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationDidChangeScreenParametersNotification, @selector(applicationDidChangeScreenParameters:));
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationDidChangeOcclusionStateNotification, @selector(applicationDidChangeOcclusionState:));
    _edenUnregisterDelegateNotification(_delegate, self, NSApplicationWillTerminateNotification, @selector(applicationWillTerminate:));
}

-(void)registerDelegate {
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationWillFinishLaunchingNotification, @selector(applicationWillFinishLaunching:));
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationDidFinishLaunchingNotification, @selector(applicationDidFinishLaunching:));
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationWillBecomeActiveNotification, @selector(applicationWillBecomeActive:));
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationDidBecomeActiveNotification, @selector(applicationDidBecomeActive:));
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationWillResignActiveNotification, @selector(applicationWillResignActive:));
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationDidResignActiveNotification, @selector(applicationDidResignActive:));
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationWillHideNotification, @selector(applicationWillHide:));
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationDidHideNotification, @selector(applicationDidHide:));
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationWillUnhideNotification, @selector(applicationWillUnhide:));
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationDidUnhideNotification, @selector(applicationDidUnhide:));
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationWillUpdateNotification, @selector(applicationWillUpdate:));
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationDidUpdateNotification, @selector(applicationDidUpdate:));
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationDidChangeScreenParametersNotification, @selector(applicationDidChangeScreenParameters:));
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationDidChangeOcclusionStateNotification, @selector(applicationDidChangeOcclusionState:));
    _edenRegisterDelegateNotification(_delegate, self, NSApplicationWillTerminateNotification, @selector(applicationWillTerminate:));
}

-(void)setDelegate:delegate {
    if (delegate != _delegate) {
        [self unregisterDelegate];
        _delegate=delegate;
        [self registerDelegate];
    }
}

-(void)setMainMenu:(NSMenu *)menu {
   int i,count=[_windows count];

   [_mainMenu autorelease];
   _mainMenu=[menu retain];

   for(i=0;i<count;i++){
    NSWindow *window=[_windows objectAtIndex:i];

    if(![window isKindOfClass:[NSPanel class]])
     [window setMenu:_mainMenu];
   }

    [self sendMenusToWindowServer];
}

/* Make a copy of the menus with nil delegates and targets before
 * sending the menu tree to WindowServer. Otherwise it may reject
 * the menus because of unknown classes.
 * This function is recursive.
 */

-(void)_menuEnumerateAndChange:(NSMenu *)menu {
    NSArray *items = [menu itemArray];
    [menu setDelegate:nil];
    for(int i = 0; i < (int)[items count]; ++i) {
        NSMenuItem *item = [[items objectAtIndex:i] copy];
        [item setTarget:nil];
        [menu removeItemAtIndex:i];
        [menu insertItem:item atIndex:i];
        if([item hasSubmenu])
            [self _menuEnumerateAndChange:[item submenu]];
    }
}

-(void)_updateMenuBarWindow {
    if(!_appkit_should_create_menubar_window(appkit_system_owns_menubar(), (_mainMenu != nil))) {
        if(_menuBarWindow != nil) {
            [_menuBarWindow orderOut:nil];
            [_menuBarWindow close];
            [_menuBarWindow release];
            _menuBarWindow = nil;
        }
        return;
    }
    CGFloat dispW = 0.0;
    CGFloat dispH = 0.0;
    NSScreen *ms = [NSScreen mainScreen];
    if (ms != nil) {
        dispW = [ms frame].size.width;
        dispH = [ms frame].size.height;
    }
    if (dispW <= 0.0 || dispH <= 0.0) {
        CGDirectDisplayID did = SLMainDisplayID();
        CGFloat scale = (ms != nil && [ms backingScaleFactor] >= 1.0) ? [ms backingScaleFactor] : 1.0;
        dispW = (did != 0) ? (CGFloat)SLDisplayPixelsWide(did) / scale : 1280.0;
        dispH = (did != 0) ? (CGFloat)SLDisplayPixelsHigh(did) / scale : 800.0;
    }
    if (dispW <= 0.0)
        dispW = 1280.0;
    if (dispH <= 0.0)
        dispH = 800.0;
    CGFloat barH = 24.0;
    NSRect barFrame = NSMakeRect(0.0, dispH - barH, dispW, barH);

    if(_menuBarWindow == nil) {
        _menuBarWindow = [[NSWindow alloc] initWithContentRect:barFrame
                                                     styleMask:(NSBorderlessWindowMask | NSAppKitPrivateWindow)
                                                       backing:NSBackingStoreBuffered
                                                         defer:NO];
        [_menuBarWindow setLevel:NSMainMenuWindowLevel];
        [_menuBarWindow setOpaque:YES];
        [_menuBarWindow setHasShadow:NO];
        [_menuBarWindow setReleasedWhenClosed:NO];
        NSMenuBarView *barView = [[[NSMenuBarView alloc] initWithMenu:_mainMenu] autorelease];
        [barView setFrame:NSMakeRect(0.0, 0.0, dispW, barH)];
        [_menuBarWindow setContentView:barView];
    } else {
        NSMenuBarView *barView = (NSMenuBarView *)[_menuBarWindow contentView];
        [barView setMenu:_mainMenu];
    }
    [_menuBarWindow setFrame:barFrame display:YES];
    [_menuBarWindow orderFront:nil];
    [_menuBarWindow display];
}

/* ---- Standardized AppKit -> SystemUIServer Menu Tree IPC ---- */

typedef struct _EdenMenuUIDEntry {
    uint32_t uid;
    NSMenuItem *item;
    NSMenu *submenu;
} _EdenMenuUIDEntry;

static mach_port_t s_app_menu_cb_port = MACH_PORT_NULL;
static mach_port_t s_app_menu_sui_port = MACH_PORT_NULL;
static pthread_t s_app_menu_cb_thread;
static int s_app_menu_cb_started = 0;
static int s_app_menu_sui_ready_tok = -1;
static volatile uint32_t s_app_menu_generation = 0;
static volatile uint32_t s_eden_next_menu_item_uid = 0;
static char kEdenMenuItemUIDKey;
static BOOL s_app_menu_sync_pending = NO;
static volatile int s_app_menu_retry_pending = 0;
static uint32_t s_app_menu_retry_ms = 250;
static dispatch_queue_t s_app_menu_publish_queue = NULL;
static dispatch_once_t s_app_menu_publish_once;
static _EdenMenuUIDEntry *s_app_menu_uid_map = NULL;
static uint32_t s_app_menu_uid_count = 0;
static uint32_t s_app_menu_uid_cap = 0;

static uint32_t _eden_menu_item_lifetime_uid(NSMenuItem *item) {
    if (item == nil)
        return 0;
    NSNumber *num = (NSNumber *)objc_getAssociatedObject(item, &kEdenMenuItemUIDKey);
    if (num != nil)
        return [num unsignedIntValue];
    uint32_t uid = __sync_add_and_fetch(&s_eden_next_menu_item_uid, 1);
    if (uid == 0)
        uid = __sync_add_and_fetch(&s_eden_next_menu_item_uid, 1);
    objc_setAssociatedObject(item, &kEdenMenuItemUIDKey, [NSNumber numberWithUnsignedInt:uid],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    return uid;
}

static void _eden_schedule_menu_retry(uint32_t delay_ms) {
    if (!__sync_bool_compare_and_swap(&s_app_menu_retry_pending, 0, 1))
        return;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)delay_ms * (int64_t)NSEC_PER_MSEC),
                   dispatch_get_main_queue(), ^{
                       __sync_lock_release(&s_app_menu_retry_pending);
                       NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
                       if (NSApp != nil)
                           [NSApp _publishMainMenuToSystemUIServer];
                       [pool release];
                   });
    if (NSApp != nil)
        [NSApp _wakeUp];
}

static NSString *_eden_app_display_name(void) {
    NSBundle *mb = [NSBundle mainBundle];
    if (mb != nil) {
        id dn = [mb objectForInfoDictionaryKey:@"CFBundleDisplayName"];
        if ([dn isKindOfClass:[NSString class]] && [(NSString *)dn length] > 0)
            return (NSString *)dn;
        id bn = [mb objectForInfoDictionaryKey:@"CFBundleName"];
        if ([bn isKindOfClass:[NSString class]] && [(NSString *)bn length] > 0)
            return (NSString *)bn;
    }
    NSString *pn = [[NSProcessInfo processInfo] processName];
    return (pn != nil && [pn length] > 0) ? pn : @"Application";
}

static void _eden_uid_map_clear(void) {
    for (uint32_t i = 0; i < s_app_menu_uid_count; i++) {
        [s_app_menu_uid_map[i].item release];
        [s_app_menu_uid_map[i].submenu release];
        s_app_menu_uid_map[i].item = nil;
        s_app_menu_uid_map[i].submenu = nil;
    }
    s_app_menu_uid_count = 0;
}

static void _eden_uid_map_add(uint32_t uid, NSMenuItem *item, NSMenu *submenu) {
    if (s_app_menu_uid_count >= s_app_menu_uid_cap) {
        uint32_t ncap = (s_app_menu_uid_cap == 0) ? 256u : (s_app_menu_uid_cap * 2u);
        _EdenMenuUIDEntry *nmap = (_EdenMenuUIDEntry *)realloc(
            s_app_menu_uid_map, (size_t)ncap * sizeof(_EdenMenuUIDEntry));
        if (!nmap)
            return;
        s_app_menu_uid_map = nmap;
        s_app_menu_uid_cap = ncap;
    }
    s_app_menu_uid_map[s_app_menu_uid_count].uid = uid;
    s_app_menu_uid_map[s_app_menu_uid_count].item = [item retain];
    s_app_menu_uid_map[s_app_menu_uid_count].submenu = [submenu retain];
    s_app_menu_uid_count++;
}

static BOOL _eden_menu_belongs_to(NSMenu *menu, NSMenu *root) {
    if (menu == nil || root == nil)
        return NO;
    int depth = 0;
    for (NSMenu *cur = menu; cur != nil && depth < 16; cur = [cur supermenu], depth++) {
        if (cur == root)
            return YES;
    }
    return NO;
}

static void _eden_serialize_menu_recursive(NSMenu *menu, int32_t parent_idx, BOOL is_main_bar,
                                           int depth, sui_app_menu_node_t *nodes,
                                           uint32_t *node_count, uint32_t max_nodes) {
    if (menu == nil || depth > 12)
        return;
    NSArray *items = [menu itemArray];
    NSUInteger n = [items count];
    int32_t prev_sib = -1;

    for (NSUInteger i = 0; i < n; i++) {
        if (*node_count >= max_nodes)
            break;
        NSMenuItem *item = [items objectAtIndex:i];
        if (item == nil)
            continue;

        int32_t idx = (int32_t)(*node_count);
        (*node_count)++;
        sui_app_menu_node_t *nd = &nodes[idx];
        memset(nd, 0, sizeof(*nd));

        uint32_t uid = _eden_menu_item_lifetime_uid(item);
        nd->uid = uid;
        nd->parent_idx = parent_idx;
        nd->first_child_idx = -1;
        nd->next_sibling_idx = -1;

        if (prev_sib >= 0) {
            nodes[prev_sib].next_sibling_idx = idx;
        } else if (parent_idx >= 0) {
            nodes[parent_idx].first_child_idx = idx;
        }
        prev_sib = idx;

        BOOL isSep = [item isSeparatorItem];
        NSMenu *sub = [item hasSubmenu] ? [item submenu] : nil;
        uint32_t flags = 0;
        if (isSep)
            flags |= SUI_MENU_NODE_SEPARATOR;
        if (is_main_bar || (!isSep && [item isEnabled]))
            flags |= SUI_MENU_NODE_ENABLED;
        if ([item isHidden])
            flags |= SUI_MENU_NODE_HIDDEN;
        if (sub != nil)
            flags |= SUI_MENU_NODE_HAS_SUBMENU;
        if ([item isAlternate])
            flags |= SUI_MENU_NODE_ALTERNATE;
        if ([item respondsToSelector:@selector(isSectionHeader)] &&
            ((BOOL (*)(id, SEL))objc_msgSend)(item, @selector(isSectionHeader)))
            flags |= SUI_MENU_NODE_SECTION_HDR;
        nd->flags = flags;
        nd->state = (int32_t)[item state];
        nd->indentation = (uint32_t)[item indentationLevel];

        NSString *title = nil;
        if (is_main_bar && i == 0) {
            title = _eden_app_display_name();
        } else if (is_main_bar && sub != nil && [[sub title] length] > 0) {
            title = [sub title];
        } else {
            title = [item title];
        }
        if (title != nil) {
            const char *utf8 = [title UTF8String];
            if (utf8)
                strncpy(nd->title, utf8, SUI_MENU_NODE_TITLE_MAX - 1);
        }

        NSString *ke = [item keyEquivalent];
        if (ke != nil && [ke length] > 0) {
            const char *kutf8 = [ke UTF8String];
            if (kutf8)
                strncpy(nd->key_equiv, kutf8, SUI_MENU_NODE_KEY_MAX - 1);
            nd->key_mod_mask = (uint32_t)[item keyEquivalentModifierMask];
        }

        _eden_uid_map_add(uid, item, sub);

        if (sub != nil) {
            _eden_serialize_menu_recursive(sub, idx, NO, depth + 1, nodes, node_count, max_nodes);
        }
    }
}

static void *_eden_app_menu_cb_loop(void *arg) {
    (void)arg;
    union {
        mach_msg_header_t header;
        sui_msg_app_menu_activate_t act;
        sui_msg_app_menu_will_open_t will_open;
        sui_msg_app_menu_did_close_t did_close;
        mach_dead_name_notification_t dead_name;
        unsigned char raw[256];
    } buf;
    for (;;) {
        memset(&buf, 0, sizeof(buf));
        kern_return_t kr = mach_msg(&buf.header, MACH_RCV_MSG, 0, sizeof(buf), s_app_menu_cb_port,
                                    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS)
            break;
        if (buf.header.msgh_id == SUI_MSG_APP_MENU_ACTIVATE) {
            uint32_t uid = buf.act.item_uid;
            uint32_t gen = buf.act.generation;
            dispatch_async(dispatch_get_main_queue(), ^{
                NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
                if (NSApp != nil)
                    [NSApp _handleSystemMenuActivateUID:uid generation:gen];
                [pool release];
            });
            if (NSApp != nil)
                [NSApp _wakeUp];
        } else if (buf.header.msgh_id == SUI_MSG_APP_MENU_WILL_OPEN) {
            uint32_t uid = buf.will_open.menu_uid;
            uint32_t gen = buf.will_open.generation;
            dispatch_async(dispatch_get_main_queue(), ^{
                NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
                if (NSApp != nil)
                    [NSApp _handleSystemMenuWillOpenUID:uid generation:gen];
                [pool release];
            });
            if (NSApp != nil)
                [NSApp _wakeUp];
        } else if (buf.header.msgh_id == SUI_MSG_APP_MENU_DID_CLOSE) {
            uint32_t uid = buf.did_close.menu_uid;
            uint32_t gen = buf.did_close.generation;
            dispatch_async(dispatch_get_main_queue(), ^{
                NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
                if (NSApp != nil)
                    [NSApp _handleSystemMenuDidCloseUID:uid generation:gen];
                [pool release];
            });
            if (NSApp != nil)
                [NSApp _wakeUp];
        } else if (buf.header.msgh_id == MACH_NOTIFY_DEAD_NAME) {
            mach_port_t dead = buf.dead_name.not_port;
            if (s_app_menu_publish_queue != NULL) {
                dispatch_async(s_app_menu_publish_queue, ^{
                    if (s_app_menu_sui_port != MACH_PORT_NULL && s_app_menu_sui_port == dead) {
                        mach_port_deallocate(mach_task_self(), s_app_menu_sui_port);
                        s_app_menu_sui_port = MACH_PORT_NULL;
                    }
                    if (dead != MACH_PORT_NULL)
                        mach_port_deallocate(mach_task_self(), dead);
                    s_app_menu_retry_ms = 250;
                    _eden_schedule_menu_retry(300);
                });
            } else if (dead != MACH_PORT_NULL) {
                mach_port_deallocate(mach_task_self(), dead);
            }
        }
    }
    return NULL;
}

static mach_port_t _eden_app_menu_ensure_cb_port(void) {
    if (s_app_menu_cb_port != MACH_PORT_NULL)
        return s_app_menu_cb_port;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &s_app_menu_cb_port) !=
        KERN_SUCCESS)
        return MACH_PORT_NULL;
    mach_port_insert_right(mach_task_self(), s_app_menu_cb_port, s_app_menu_cb_port,
                           MACH_MSG_TYPE_MAKE_SEND);
    if (!s_app_menu_cb_started) {
        s_app_menu_cb_started = 1;
        pthread_create(&s_app_menu_cb_thread, NULL, _eden_app_menu_cb_loop, NULL);
        pthread_detach(s_app_menu_cb_thread);
    }
    return s_app_menu_cb_port;
}

-(void)_handleSystemMenuActivateUID:(uint32_t)uid generation:(uint32_t)gen {
    (void)gen;
    NSMenuItem *item = nil;
    for (uint32_t i = 0; i < s_app_menu_uid_count; i++) {
        if (s_app_menu_uid_map[i].uid == uid) {
            item = [[s_app_menu_uid_map[i].item retain] autorelease];
            break;
        }
    }
    if (item == nil)
        return;
    NSMenu *menu = [item menu];
    if (menu == nil || !_eden_menu_belongs_to(menu, _mainMenu))
        return;
    if (![item isEnabled] || [item isSeparatorItem])
        return;
    NSInteger idx = [menu indexOfItem:item];
    if (idx != NSNotFound && idx >= 0) {
        [menu performActionForItemAtIndex:idx];
    }
}

-(void)_handleSystemMenuWillOpenUID:(uint32_t)uid generation:(uint32_t)gen {
    (void)gen;
    NSMenu *targetMenu = nil;
    for (uint32_t i = 0; i < s_app_menu_uid_count; i++) {
        if (s_app_menu_uid_map[i].uid == uid) {
            targetMenu = [[s_app_menu_uid_map[i].submenu retain] autorelease];
            break;
        }
    }
    if (targetMenu != nil && _eden_menu_belongs_to(targetMenu, _mainMenu)) {
        if ([targetMenu respondsToSelector:@selector(_updateDirectItemsOnly)]) {
            [targetMenu performSelector:@selector(_updateDirectItemsOnly)];
        } else {
            [targetMenu update];
        }
        [self _publishMainMenuToSystemUIServer];
    }
}

-(void)_handleSystemMenuDidCloseUID:(uint32_t)uid generation:(uint32_t)gen {
    (void)gen;
    NSMenu *targetMenu = nil;
    for (uint32_t i = 0; i < s_app_menu_uid_count; i++) {
        if (s_app_menu_uid_map[i].uid == uid) {
            targetMenu = [[s_app_menu_uid_map[i].submenu retain] autorelease];
            break;
        }
    }
    if (targetMenu != nil) {
        id del = [targetMenu delegate];
        if (del != nil && [del respondsToSelector:@selector(menuDidClose:)]) {
            [del menuDidClose:targetMenu];
        }
    }
}

-(void)_scheduleMenuBarSync {
    if (s_app_menu_sync_pending)
        return;
    s_app_menu_sync_pending = YES;
    dispatch_async(dispatch_get_main_queue(), ^{
        s_app_menu_sync_pending = NO;
        if (NSApp != nil)
            [NSApp _publishMainMenuToSystemUIServer];
    });
    [self _wakeUp];
}

-(void)_publishMainMenuToSystemUIServer {
    if (_mainMenu == nil)
        return;
    mach_port_t cb = _eden_app_menu_ensure_cb_port();
    if (cb == MACH_PORT_NULL)
        return;

    sui_app_menu_node_t *nodes =
        (sui_app_menu_node_t *)calloc(SUI_MENU_MAX_NODES, sizeof(sui_app_menu_node_t));
    if (!nodes)
        return;

    _eden_uid_map_clear();
    uint32_t node_count = 0;
    _eden_serialize_menu_recursive(_mainMenu, -1, YES, 0, nodes, &node_count, SUI_MENU_MAX_NODES);
    uint32_t gen = __sync_add_and_fetch(&s_app_menu_generation, 1);

    char app_name_buf[SUI_MENU_APP_NAME_MAX];
    memset(app_name_buf, 0, sizeof(app_name_buf));
    NSString *appName = _eden_app_display_name();
    const char *an = [appName UTF8String];
    if (an)
        strncpy(app_name_buf, an, sizeof(app_name_buf) - 1);

    if (node_count > 0 && node_count < SUI_MENU_MAX_NODES) {
        sui_app_menu_node_t *shrunk = (sui_app_menu_node_t *)realloc(
            nodes, (size_t)node_count * sizeof(sui_app_menu_node_t));
        if (shrunk)
            nodes = shrunk;
    }

    dispatch_once(&s_app_menu_publish_once, ^{
        s_app_menu_publish_queue =
            dispatch_queue_create("org.edenos.appkit.menuPublish", DISPATCH_QUEUE_SERIAL);
        (void)notify_register_dispatch("org.edenos.systemuiserver.ready",
                                       &s_app_menu_sui_ready_tok, s_app_menu_publish_queue,
                                       ^(int tok) {
                                           (void)tok;
                                           if (s_app_menu_sui_port != MACH_PORT_NULL) {
                                               mach_port_deallocate(mach_task_self(),
                                                                    s_app_menu_sui_port);
                                               s_app_menu_sui_port = MACH_PORT_NULL;
                                           }
                                           s_app_menu_retry_ms = 250;
                                           dispatch_async(dispatch_get_main_queue(), ^{
                                               NSAutoreleasePool *pool =
                                                   [[NSAutoreleasePool alloc] init];
                                               if (NSApp != nil)
                                                   [NSApp _publishMainMenuToSystemUIServer];
                                               [pool release];
                                           });
                                           if (NSApp != nil)
                                               [NSApp _wakeUp];
                                       });
    });

    char *app_name_copy = strdup(app_name_buf);
    int32_t pid = (int32_t)getpid();

    dispatch_async(s_app_menu_publish_queue, ^{
        if (gen != s_app_menu_generation) {
            free(nodes);
            free(app_name_copy);
            return;
        }
        if (s_app_menu_sui_port == MACH_PORT_NULL) {
            mach_port_t srv = MACH_PORT_NULL;
            if (bootstrap_look_up(bootstrap_port, EDEN_SUI_SERVICE_NAME, &srv) == KERN_SUCCESS) {
                s_app_menu_sui_port = srv;
                mach_port_t prev = MACH_PORT_NULL;
                (void)mach_port_request_notification(mach_task_self(), s_app_menu_sui_port,
                                                     MACH_NOTIFY_DEAD_NAME, 0, cb,
                                                     MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
                if (prev != MACH_PORT_NULL)
                    mach_port_deallocate(mach_task_self(), prev);
            }
        }
        kern_return_t kr = KERN_FAILURE;
        if (s_app_menu_sui_port != MACH_PORT_NULL) {
            sui_msg_app_menu_publish_req_t req;
            memset(&req, 0, sizeof(req));
            req.header.msgh_bits =
                MACH_MSGH_BITS_COMPLEX | MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
            req.header.msgh_size = sizeof(req);
            req.header.msgh_remote_port = s_app_menu_sui_port;
            req.header.msgh_local_port = MACH_PORT_NULL;
            req.header.msgh_id = SUI_MSG_APP_MENU_PUBLISH;
            req.body.msgh_descriptor_count = 2;

            req.callback_port.name = cb;
            req.callback_port.disposition = MACH_MSG_TYPE_COPY_SEND;
            req.callback_port.type = MACH_MSG_PORT_DESCRIPTOR;

            req.nodes_ool.address = (void *)nodes;
            req.nodes_ool.size = (mach_msg_size_t)(node_count * sizeof(sui_app_menu_node_t));
            req.nodes_ool.deallocate = FALSE;
            req.nodes_ool.copy = MACH_MSG_VIRTUAL_COPY;
            req.nodes_ool.type = MACH_MSG_OOL_DESCRIPTOR;

            req.pid = pid;
            req.generation = gen;
            req.node_count = node_count;
            if (app_name_copy)
                strncpy(req.app_name, app_name_copy, SUI_MENU_APP_NAME_MAX - 1);

            kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0,
                          MACH_PORT_NULL, 200, MACH_PORT_NULL);
            if (kr == MACH_SEND_INVALID_DEST || kr == MACH_SEND_INVALID_RIGHT) {
                mach_port_deallocate(mach_task_self(), s_app_menu_sui_port);
                s_app_menu_sui_port = MACH_PORT_NULL;
            }
        }
        if (kr == KERN_SUCCESS) {
            s_app_menu_retry_ms = 250;
        } else {
            uint32_t delay = s_app_menu_retry_ms;
            if (s_app_menu_retry_ms < 2000)
                s_app_menu_retry_ms = (s_app_menu_retry_ms * 2 <= 2000) ? (s_app_menu_retry_ms * 2)
                                                                        : 2000;
            _eden_schedule_menu_retry(delay);
        }
        free(nodes);
        free(app_name_copy);
    });
}

-(void)sendMenusToWindowServer {
    [self _updateMenuBarWindow];
    [self _publishMainMenuToSystemUIServer];
}

- (void)addRecentItem:(NSURL *)url {
    if(url!=nil)
        [[NSDocumentController sharedDocumentController] noteNewRecentDocumentURL:url];
}

- (void)_addStatusItem:(NSStatusItem *)item {
    if(item==nil)
        return;
    NSMutableArray *items=objc_getAssociatedObject(self,&kEdenAppStatusItemsKey);
    if(items==nil){
        items=[NSMutableArray array];
        objc_setAssociatedObject(self,&kEdenAppStatusItemsKey,items,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    if(![items containsObject:item])
        [items addObject:item];
}

-(void)setMenu:(NSMenu *)menu {
   [self setMainMenu:menu];
}

-(void)setApplicationIconImage:(NSImage *)image {
   image=[image retain];
   [_applicationIconImage release];
   _applicationIconImage=image;

    [image setName: @"NSApplicationIcon"];
}

-(void)setWindowsMenu:(NSMenu *)menu {
   [_windowsMenu autorelease];
   _windowsMenu=[menu retain];
    [self sendMenusToWindowServer];
}


-(void)addWindowsItem:(NSWindow *)window title:(NSString *)title filename:(BOOL)isFilename {
    NSMenuItem *item;

    if ([[self windowsMenu] indexOfItemWithTarget:window andAction:@selector(makeKeyAndOrderFront:)] != -1)
        return;

    if (isFilename)
        title = [NSString stringWithFormat:@"%@  --  %@", [title lastPathComponent],[title stringByDeletingLastPathComponent]];

    item = [[[NSMenuItem alloc] initWithTitle:title action:@selector(makeKeyAndOrderFront:) keyEquivalent:@""] autorelease];
    [item setTarget:window];

    [[self windowsMenu] addItem:item];
    [self sendMenusToWindowServer];
}

-(void)changeWindowsItem:(NSWindow *)window title:(NSString *)title filename:(BOOL)isFilename {

    if ([title length] == 0) {
    // Windows with no name aren't in the Windows menu
        [self removeWindowsItem:window];
    } else {
        int itemIndex = [[self windowsMenu] indexOfItemWithTarget:window andAction:@selector(makeKeyAndOrderFront:)];

        if (itemIndex != -1) {
            NSMenuItem *item = [[self windowsMenu] itemAtIndex:itemIndex];

            if (isFilename)
                title = [NSString stringWithFormat:@"%@  --  %@",[title lastPathComponent], [title stringByDeletingLastPathComponent]];

            [item setTitle:title];
            [[self windowsMenu] itemChanged:item];
        }
        else
            [self addWindowsItem:window title:title filename:isFilename];
    }
    [self sendMenusToWindowServer];
}

-(void)removeWindowsItem:(NSWindow *)window {
    int itemIndex = [[self windowsMenu] indexOfItemWithTarget:window andAction:@selector(makeKeyAndOrderFront:)];

    if (itemIndex != -1) {
        [[self windowsMenu] removeItemAtIndex:itemIndex];

        if ([[[[self windowsMenu] itemArray] lastObject] isSeparatorItem]){
            [[self windowsMenu] removeItem:[[[self windowsMenu] itemArray] lastObject]];
          }
    }
    [self sendMenusToWindowServer];
}

-(void)updateWindowsItem:(NSWindow *)window {
   NSMenu *menu=[self windowsMenu];
   int     itemIndex=[[self windowsMenu] indexOfItemWithTarget:window andAction:@selector(makeKeyAndOrderFront:)];

   if(itemIndex!=-1){
    NSMenuItem *item=[menu itemAtIndex:itemIndex];
    [item setTitle:[window title]];
    [[self windowsMenu] itemChanged:item];
   }
    [self sendMenusToWindowServer];
}

- (BOOL)_edenHandleOpenDocumentsPaths:(NSArray *)openFiles {
    __block BOOL opened = NO;
    if ([openFiles count] == 0) {
        return NO;
    }

    BOOL handledByDelegate = NO;
    if (_delegate) {
        if ([_delegate respondsToSelector:@selector(application:openURLs:)]) {
            NSMutableArray *urls = [NSMutableArray arrayWithCapacity:[openFiles count]];
            for (id aFile in openFiles) {
                if ([aFile isKindOfClass:[NSURL class]]) {
                    [urls addObject:aFile];
                } else {
                    [urls addObject:[NSURL fileURLWithPath:aFile]];
                }
            }
            [_delegate application:self openURLs:urls];
            opened = YES;
            handledByDelegate = YES;
        } else if ([openFiles count] == 1 &&
                   [_delegate respondsToSelector:@selector(application:openFile:)]) {
            id only = [openFiles lastObject];
            NSString *path = nil;
            if ([only isKindOfClass:[NSURL class]]) {
                if ([(NSURL *)only isFileURL])
                    path = [(NSURL *)only path];
            } else {
                path = only;
            }
            if (path != nil && [_delegate application:self openFile:path]) {
                opened = YES;
            }
            handledByDelegate = YES;
        } else if ([_delegate respondsToSelector:@selector(application:openFiles:)]) {
            NSMutableArray *paths = [NSMutableArray arrayWithCapacity:[openFiles count]];
            for (id aFile in openFiles) {
                if ([aFile isKindOfClass:[NSURL class]]) {
                    if ([(NSURL *)aFile isFileURL]) {
                        NSString *path = [(NSURL *)aFile path];
                        if (path != nil)
                            [paths addObject:path];
                    }
                } else {
                    [paths addObject:aFile];
                }
            }
            [_delegate application:self openFiles:paths];
            opened = YES;
            handledByDelegate = YES;
        } else if ([_delegate respondsToSelector:@selector(application:openFile:)]) {
            for (id aFile in openFiles) {
                NSString *path = nil;
                if ([aFile isKindOfClass:[NSURL class]]) {
                    if ([(NSURL *)aFile isFileURL])
                        path = [(NSURL *)aFile path];
                } else {
                    path = aFile;
                }
                if (path != nil) {
                    opened |= [_delegate application:self openFile:path];
                }
            }
            handledByDelegate = YES;
        }
    }

    if (!handledByDelegate) {
        id types = [[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleDocumentTypes"];
        if ([types count] > 0) {
            NSDocumentController *controller = [NSDocumentController sharedDocumentController];
            for (id aFile in openFiles) {
                NSURL *url =
                    [aFile isKindOfClass:[NSURL class]] ? aFile : [NSURL fileURLWithPath:aFile];
                if (url != nil) {
                    [controller openDocumentWithContentsOfURL:url
                                                      display:YES
                                            completionHandler:^(NSDocument *document,
                                                                BOOL documentWasAlreadyOpen,
                                                                NSError *error) {
                                                (void)documentWasAlreadyOpen;
                                                (void)error;
                                                if (document != nil) {
                                                    opened = YES;
                                                }
                                            }];
                }
            }
        }
    }

    return opened;
}

- (BOOL)openFiles {
    id nsOpen = [[NSUserDefaults standardUserDefaults] objectForKey:@"NSOpen"];
    NSArray *openFiles = nil;
    if ([nsOpen isKindOfClass:[NSString class]] && [nsOpen length]) {
        openFiles = [NSArray arrayWithObject:nsOpen];
    } else if ([nsOpen isKindOfClass:[NSArray class]]) {
        openFiles = nsOpen;
    }
    [[NSUserDefaults standardUserDefaults] removeObjectForKey:@"NSOpen"];

    BOOL opened = [self _edenHandleOpenDocumentsPaths:openFiles];
    sEdenOpenedDocsFromAE = NO;
    if (_AEDrainPendingEvents() && sEdenOpenedDocsFromAE) {
        opened = YES;
    }
    return opened;
}

-(void)finishLaunching {
   NSAutoreleasePool *pool=[NSAutoreleasePool new];
   BOOL               needsUntitled=YES;

   NS_DURING
    [[NSNotificationCenter defaultCenter] postNotificationName: NSApplicationWillFinishLaunchingNotification object:self];
   NS_HANDLER
    [self reportException:localException];
   NS_ENDHANDLER

    // Load the application icon if we have one
    NSString* iconName = [[[NSBundle mainBundle] infoDictionary]
                          objectForKey:@"CFBundleIconFile"];
    if (iconName) {
        iconName = [iconName stringByAppendingPathExtension: @"icns"];
        NSImage* image = [NSImage imageNamed: iconName];
        [self setApplicationIconImage: image];
    }

    /* If there are no menus loaded (e.g. we have no nib), make sure we at least have
     * the application menu
     */
    if([self mainMenu] == nil)
        [self setMenu:[NSMenu new]];

// Give us a first event
   [NSTimer scheduledTimerWithTimeInterval:0.1 target:nil
     selector:NULL userInfo:nil repeats:NO];

   [self _closeSplashImage];

   NSDocumentController *controller = nil;
   id types=[[[NSBundle mainBundle]
         infoDictionary]
        objectForKey:@"CFBundleDocumentTypes"];
   if([types count] > 0)
       controller = [NSDocumentController sharedDocumentController];

   if ([self openFiles]) {
      needsUntitled = NO;
   }

   if (needsUntitled && _delegate &&
       ([_delegate respondsToSelector:@selector(applicationShouldOpenUntitledFile:)] ||
        [_delegate respondsToSelector:@selector(applicationOpenUntitledFile:)])) {
       NSMutableDictionary *aeThreadDict = [[NSThread currentThread] threadDictionary];
       NSString *aeKey = @"NSAppleEventManagerCurrentEvent";
       NSAppleEventDescriptor *priorEvent = [[aeThreadDict objectForKey:aeKey] retain];
       NSAppleEventDescriptor *oappEvent = [NSAppleEventDescriptor
           appleEventWithEventClass:(AEEventClass)0x61657674u /* kCoreEventClass ('aevt') */
                            eventID:(AEEventID)0x6f617070u    /* kAEOpenApplication ('oapp') */
                   targetDescriptor:[NSAppleEventDescriptor currentProcessDescriptor]
                           returnID:kAutoGenerateReturnID
                      transactionID:kAnyTransactionID];
       if (oappEvent != nil) {
           [aeThreadDict setObject:oappEvent forKey:aeKey];
       }
       @try {
           if ([_delegate respondsToSelector:@selector(applicationShouldOpenUntitledFile:)]) {
               needsUntitled = [_delegate applicationShouldOpenUntitledFile:self];
           }
           if (needsUntitled && [_delegate respondsToSelector:@selector(applicationOpenUntitledFile:)]) {
               needsUntitled = ![_delegate applicationOpenUntitledFile:self];
           }
       } @finally {
           if (priorEvent != nil) {
               [aeThreadDict setObject:priorEvent forKey:aeKey];
               [priorEvent release];
           } else {
               [aeThreadDict removeObjectForKey:aeKey];
           }
       }
   }

   if(needsUntitled && controller && ![controller documentClassForType:[controller defaultType]]) {
       needsUntitled = NO;
   }

   if(needsUntitled && controller) {
       [controller _updateRecentDocumentsMenu];
       [controller newDocument: self];
   }

   NS_DURING
    [[NSNotificationCenter defaultCenter] postNotificationName:NSApplicationDidFinishLaunchingNotification object:self];
   NS_HANDLER
    [self reportException:localException];
   NS_ENDHANDLER

   [pool release];
}

-(void)_checkForReleasedWindows {
   NSMutableArray *toRelease = nil;
   os_unfair_lock_lock(&sWindowsLock);
   int count = (int)[_windows count];
   while(--count >= 0){
    NSWindow *check = [_windows objectAtIndex:(NSUInteger)count];
    if([check retainCount] == 1){
     if(toRelease == nil)
      toRelease = [[NSMutableArray alloc] init];
     [toRelease addObject:check];
     [_windows removeObjectAtIndex:(NSUInteger)count];
    }
   }
   os_unfair_lock_unlock(&sWindowsLock);

   if(toRelease != nil) {
    for(NSWindow *check in toRelease) {
     if(check == _keyWindow)
      [self _setKeyWindow:nil];
     if(check == _mainWindow)
      [self _setMainWindow:nil];
    }
    [toRelease release];
   }
}

-(void)_checkForTerminate {
   if(_delegate == nil ||
      ![_delegate respondsToSelector:@selector(applicationShouldTerminateAfterLastWindowClosed:)])
       return;

   int  count=[_windows count];

   while(--count>=0){
    NSWindow *check=[_windows objectAtIndex:count];

    if(![check isKindOfClass:[NSPanel class]] && [check isVisible]){
     return;
    }
   }

   if([_delegate applicationShouldTerminateAfterLastWindowClosed:self])
       [self terminate:self];
}

-(void)_checkForAppActivation {
    if([self isActive])
        [_windows makeObjectsPerformSelector:@selector(_showForActivation)];
    else
        [_windows makeObjectsPerformSelector:@selector(_hideForDeactivation)];
}

-(void)run {

  static BOOL didlaunch = NO;
  NSAutoreleasePool *pool;

  _isRunning=YES;

  if (!didlaunch) {
    didlaunch = YES;
    @try {
      [self finishLaunching];
    } @catch (NSException *ex) {
      fprintf(stderr, "[AppKit] uncaught NSException in finishLaunching: %s: %s\n",
              [[ex name] UTF8String], [[ex reason] UTF8String]);
      @throw;
    }
  }

   while(_isRunning) {
    // There is another pool inside nextEventMatchingMask. Do we really need this one?
    pool = [NSAutoreleasePool new];
    NSEvent           *event = nil;

    if (sEdenTermPending && !sEdenTerminating && !sEdenTermReplyPending &&
        [self modalWindow] == nil) {
        sEdenTermPending = 0;
        sEdenTerminating = 1;
        [self terminate:self];
        sEdenTerminating = 0;
    }
    if (!_isRunning) {
        [pool release];
        break;
    }

    event=[self nextEventMatchingMask:NSAnyEventMask untilDate:[NSDate distantFuture] inMode:NSDefaultRunLoopMode dequeue:YES];

    if (sEdenTermPending && !sEdenTerminating && !sEdenTermReplyPending &&
        [self modalWindow] == nil) {
        sEdenTermPending = 0;
        sEdenTerminating = 1;
        [self terminate:self];
        sEdenTerminating = 0;
        event = nil;
    }
    if (!_isRunning) {
        [pool release];
        break;
    }

    if (event != nil) {
     @try {
      [self sendEvent:event];
     } @catch (NSException *ex) {
      fprintf(stderr, "[AppKit] uncaught NSException in sendEvent: %s: %s\n",
              [[ex name] UTF8String], [[ex reason] UTF8String]);
      [self reportException:ex];
     }
    }

    [self _checkForReleasedWindows];
    [self _checkForTerminate];
    [pool release];
   }
}

-(BOOL)_performKeyEquivalent:(NSEvent *)event {
    NSString *chars = [event charactersIgnoringModifiers];
    if ([chars length] > 0) {
    /* order is important here, views may want to handle the event before menu*/

        NSWindow *popoverKey = [NSPopover _edenActivePopoverWindow];
        if (popoverKey != nil && [popoverKey firstResponder] != popoverKey &&
            [popoverKey performKeyEquivalent:event])
            return YES;
        if([[self keyWindow] performKeyEquivalent:event])
            return YES;
        if([[self mainWindow] performKeyEquivalent:event])
            return YES;
        if([[self mainMenu] performKeyEquivalent:event])
            return YES;

        /* Standard macOS Command-key shortcuts fallback for unmodified Cocoa apps */
        NSUInteger mods = [event modifierFlags];
        if ((mods & NSCommandKeyMask) && !(mods & (NSControlKeyMask | NSAlternateKeyMask))) {
            NSString *lower = [chars lowercaseString];
            BOOL shift = (mods & NSShiftKeyMask) != 0;
            SEL action = NULL;
            id target = nil;
            if ([lower isEqualToString:@"q"] && !shift) {
                action = @selector(terminate:);
                target = self;
            } else if ([lower isEqualToString:@"h"] && !shift) {
                action = @selector(hide:);
                target = self;
            } else if ([lower isEqualToString:@"w"] && !shift) {
                action = @selector(performClose:);
            } else if ([lower isEqualToString:@"m"] && !shift) {
                action = @selector(performMiniaturize:);
            } else if ([lower isEqualToString:@"c"] && !shift) {
                action = @selector(copy:);
            } else if ([lower isEqualToString:@"v"] && !shift) {
                action = @selector(paste:);
            } else if ([lower isEqualToString:@"x"] && !shift) {
                action = @selector(cut:);
            } else if ([lower isEqualToString:@"a"] && !shift) {
                action = @selector(selectAll:);
            } else if ([lower isEqualToString:@"z"]) {
                action = shift ? @selector(redo:) : @selector(undo:);
            }
            if (action != NULL) {
                if ([self sendAction:action to:target from:self])
                    return YES;
            }
        }
    }
// documentation says to send it to all windows
   return NO;
}

-(BOOL)_handleMenuBarMouseDown:(NSEvent *)event {
   if(appkit_system_owns_menubar())
    return NO;
   if(_mainMenu==nil)
    return NO;
   if(![NSMenu menuBarVisible])
    return NO;

   NSWindow *window=[event window];
   NSPoint point=[event locationInWindow];
   NSRect screen=[[NSScreen mainScreen] frame];
   if(window!=nil){
    NSRect frame=[window frame];
    point=NSMakePoint(point.x+frame.origin.x,point.y+frame.origin.y);
   }
   if(point.y < NSMaxY(screen)-24.0 || point.y > NSMaxY(screen))
    return NO;

   NSMenuBarView *bar=[[[NSMenuBarView alloc] initWithMenu:_mainMenu] autorelease];
   [bar setFrameSize:NSMakeSize(NSWidth(screen),24.0)];
   NSPoint local=NSMakePoint(point.x-screen.origin.x,point.y-(NSMaxY(screen)-24.0));
   NSInteger index=[bar menuIndexAtPoint:local];
   if(index<0)
    return NO;

   [bar setHighlightedIndex:index];
   [_mainMenu _trackMenuBarItemAtIndex:index withEvent:event];
   return YES;
}

-(void)_reconcileSkyLightFocus:(uint32_t)focusedWid {
    NSWindow *curKey = [self keyWindow];
    NSWindow *curMain = [self mainWindow];
    uint32_t curKeyWid = (curKey != nil && curKey != _menuBarWindow)
                             ? (uint32_t)[curKey windowNumber]
                             : 0;
    uint32_t curMainWid = (curMain != nil && curMain != _menuBarWindow)
                              ? (uint32_t)[curMain windowNumber]
                              : 0;
    BOOL (^ownsWid)(uint32_t) = ^BOOL(uint32_t wid) {
        NSWindow *owned = [self windowWithWindowNumber:(NSInteger)wid];
        return (owned != nil && owned != self->_menuBarWindow && [owned isVisible]);
    };
    BOOL shouldResign = NO;
    uint32_t shouldFocusWid = 0;
    _appkit_reconcile_external_focus(focusedWid, ownsWid, curKeyWid, curMainWid,
                                     &shouldResign, &shouldFocusWid);
    if (shouldResign) {
        BOOL wasActive = _isActive;
        if (wasActive) {
            [[NSNotificationCenter defaultCenter]
                postNotificationName:NSApplicationWillResignActiveNotification
                              object:self];
            _isActive = NO;
        }
        NSWindow *oldKey = [curKey retain];
        NSWindow *oldMain = [curMain retain];
        if (oldKey != nil) {
            [self _setKeyWindow:nil];
            [oldKey resignKeyWindow];
        }
        if (oldMain != nil) {
            [self _setMainWindow:nil];
            [oldMain resignMainWindow];
        }
        if (oldKey != nil && [oldKey isVisible])
            [oldKey displayIfNeeded];
        if (oldMain != nil && oldMain != oldKey && [oldMain isVisible])
            [oldMain displayIfNeeded];
        [oldKey release];
        [oldMain release];
        if (wasActive) {
            [[NSNotificationCenter defaultCenter]
                postNotificationName:NSApplicationDidResignActiveNotification
                              object:self];
            NSRunningApplication *curApp = [NSRunningApplication currentApplication];
            NSDictionary *wsInfo = (curApp != nil)
                ? [NSDictionary dictionaryWithObject:curApp forKey:NSWorkspaceApplicationKey]
                : nil;
            [[[NSWorkspace sharedWorkspace] notificationCenter]
                postNotificationName:NSWorkspaceDidDeactivateApplicationNotification
                              object:[NSWorkspace sharedWorkspace]
                            userInfo:wsInfo];
        }
    } else if (shouldFocusWid != 0) {
        NSWindow *target = [self windowWithWindowNumber:(NSInteger)shouldFocusWid];
        if (target != nil && target != _menuBarWindow && [target isVisible]) {
            BOOL wasActive = _isActive;
            if (!wasActive) {
                [[NSNotificationCenter defaultCenter]
                    postNotificationName:NSApplicationWillBecomeActiveNotification
                                  object:self];
                _isActive = YES;
            }
            Class popoverWindowClass = NSClassFromString(@"_EdenPopoverWindow");
            BOOL isPopoverWindow = (popoverWindowClass != nil &&
                                    [target isKindOfClass:popoverWindowClass]);
            if (!isPopoverWindow && [target canBecomeKeyWindow])
                [target becomeKeyWindow];
            if (!isPopoverWindow && [target canBecomeMainWindow])
                [target becomeMainWindow];
            [target displayIfNeeded];
            if (!wasActive) {
                [[NSNotificationCenter defaultCenter]
                    postNotificationName:NSApplicationDidBecomeActiveNotification
                                  object:self];
            }
        }
    }
}

-(void)_pollSkyLightFocusIfNeeded {
    CGSConnectionID cid = SLSMainConnectionID();
    if (cid == 0)
        return;
    uint32_t focusedWid = 0;
    if (SLSGetFocusedWindowIDCached(cid, &focusedWid) == kSLSErrorSuccess) {
        [self _reconcileSkyLightFocus:focusedWid];
    }
}

-(void)sendEvent:(NSEvent *)event {
    if(event == nil)
        return;

    event = [(id)[NSEvent class] performSelector:@selector(_dispatchLocalMonitorsForEvent:) withObject:event];
    if(event == nil)
        return;

   if([event type]==NSMouseMoved || [event type]==NSLeftMouseDragged ||
      [event type]==NSRightMouseDragged || [event type]==NSOtherMouseDragged)
    [NSCursor setHiddenUntilMouseMoves:NO];

   if([event type]==NSLeftMouseDown && [self _handleMenuBarMouseDown:event])
    return;

   if([event type]==NSLeftMouseDown || [event type]==NSRightMouseDown ||
      [event type]==NSOtherMouseDown || [event type]==NSKeyDown)
    [NSPopover _edenDismissPopoversForEvent:event];

   if([event type]==NSLeftMouseDown){
    NSWindow *w=[event window];
    if(w!=nil && w!=_menuBarWindow){
     [w _syncFrameFromSkyLight];
     if(!_isActive){
      [[NSNotificationCenter defaultCenter] postNotificationName:NSApplicationWillBecomeActiveNotification object:self];
      _isActive = YES;
      [[NSNotificationCenter defaultCenter] postNotificationName:NSApplicationDidBecomeActiveNotification object:self];
     }
     Class popoverWindowClass = NSClassFromString(@"_EdenPopoverWindow");
     BOOL isPopoverWindow = (popoverWindowClass != nil && [w isKindOfClass:popoverWindowClass]);
     if(w==[self keyWindow] || isPopoverWindow || [w canBecomeKeyWindow])
      [NSPopover _edenNoteFocusedWindow:w];
     if(!isPopoverWindow && [w canBecomeKeyWindow] && w!=[self keyWindow]){
      [w makeKeyAndOrderFront:self];
     }
    }
   }

   if([event type]==NSKeyDown){
    unsigned modifierFlags=[event modifierFlags];

    if(modifierFlags&(NSCommandKeyMask|NSAlternateKeyMask))
     if([self _performKeyEquivalent:event])
      return;
   }

   NSWindow *targetWindow = [event window];
   NSEventType eventType = [event type];
   if (eventType == NSKeyDown || eventType == NSKeyUp || eventType == NSFlagsChanged) {
    NSWindow *popoverKey = [NSPopover _edenActivePopoverWindow];
    if (popoverKey != nil && [popoverKey firstResponder] != nil &&
        [popoverKey firstResponder] != popoverKey)
     targetWindow = popoverKey;
   }
   [targetWindow sendEvent:event];
}

// This method is used by NSWindow
-(void)_displayAllWindowsIfNeeded {
   [[NSApp windows] makeObjectsPerformSelector:@selector(displayIfNeeded)];
}

-(NSEvent *)nextEventMatchingMask:(NSUInteger)mask untilDate:(NSDate *)untilDate inMode:(NSString *)mode dequeue:(BOOL)dequeue {
   NSEvent *nextEvent=nil;
   BOOL wasRunning=_isRunning;

   do {
   NSAutoreleasePool *pool=[NSAutoreleasePool new];

   NS_DURING
    //[NSClassFromString(@"Win32RunningCopyPipe") performSelector:@selector(createRunningCopyPipe)];

    // This should happen before _makeSureIsOnAScreen so we don't reposition done windows
    [self _checkForReleasedWindows];

    [[NSApp windows] makeObjectsPerformSelector:@selector(_makeSureIsOnAScreen)];

    [self _pollSkyLightFocusIfNeeded];
    [self _checkForAppActivation];
     [self _displayAllWindowsIfNeeded];

     /* Non-blocking drain of ready CFRunLoopGetMain() sources/blocks before waiting;
      * NSDisplay's runMode:beforeDate: enters CFRunLoopRunSpecific with the real deadline
      * so kCFRunLoopBeforeWaiting (winit/Alacritty) fires without polling. */
     CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.0, true);
     if(wasRunning && !_isRunning) {
      [pool release];
      return nil;
     }

     nextEvent=[_display nextEventMatchingMask:mask untilDate:untilDate inMode:mode dequeue:dequeue];

     if(nextEvent != nil)
      [nextEvent retain];

     if([nextEvent type]==NSAppKitSystem){
      [nextEvent release];
      nextEvent=nil;
     }

   NS_HANDLER
    [self reportException:localException];
   NS_ENDHANDLER

   [pool release];
   if (sEdenTermPending && !sEdenTerminating && wasRunning && [_modalStack count] == 0) {
    return nil;
   }
   }while(nextEvent==nil && (!wasRunning || _isRunning) && [untilDate timeIntervalSinceNow]>0);

   if(nextEvent!=nil){
    pthread_mutex_lock(_lock);
     [_currentEvent release];
     _currentEvent=[nextEvent retain];
    pthread_mutex_unlock(_lock);
   }

   return [nextEvent autorelease];
}

-(NSEvent *)currentEvent {
   /* Apps do use currentEvent from secondary threads and it doesn't crash on OS X, so we need to be safe here too. */
   NSEvent *result;

    pthread_mutex_lock(_lock);
     result=[_currentEvent retain];
    pthread_mutex_unlock(_lock);

   return [result autorelease];
}

-(void)discardEventsMatchingMask:(NSUInteger)mask beforeEvent:(NSEvent *)event {
   [_display discardEventsMatchingMask:mask beforeEvent:event];
}

-(void)postEvent:(NSEvent *)event atStart:(BOOL)atStart {
   [_display postEvent:event atStart:atStart];
   [self _wakeUp];
}

-(id)_searchForAction:(SEL)action responder:target {
  // Search a responder chain

   while (target != nil) {

    if ([target respondsToSelector:action])
     return target;

    if([target respondsToSelector:@selector(nextResponder)])
     target = [target nextResponder];
    else
     break;
   }

   return nil;
}

-(id)_searchForAction:(SEL)action window:(NSWindow *)window {
 // Search a windows responder chain and window
 // The window check is done seperately from the responder chain
 // in case the responder chain is broken

// FIXME: should a windows delegate and windowController be checked if a window is found in a responder chain too ?
// Document based facts:
//  An NSWindow's next responder should be the window controller
//  An NSWindow's delegate should be the document
// - This probably means the windowController check is duplicative, but need to make the next responder is window controller

   id check=[self _searchForAction:action responder:[window firstResponder]];

   if(check!=nil)
    return check;

   if ([[window delegate] respondsToSelector:action])
    return [window delegate];

   if ([[window windowController] respondsToSelector:action])
    return [window windowController];

   return nil;
}

-(id)targetForAction:(SEL)action {
  return [self targetForAction:action to:nil from:nil];
}

-(id)targetForAction:(SEL)action to:target from:sender {
  if (target == nil)
    {
      NSWindow *popoverKey = [NSPopover _edenActivePopoverWindow];
      if (popoverKey != nil) {
        target = [self _searchForAction:action window:popoverKey];
        if (target)
          return target;
      }
      target = [self _searchForAction:action window:[self keyWindow]];
      if (target)
        return target;

      if ([self mainWindow] != [self keyWindow])
        {
          target = [self _searchForAction:action window:[self mainWindow]];
          if (target)
            return target;
        }
    }
  else
    {
      target = [self _searchForAction:action responder:target];
      if (target)
        return target;
    }

  NSDocumentController *documentController = [NSDocumentController sharedDocumentController];
  if ([[documentController currentDocument] respondsToSelector:action])
    return [documentController currentDocument];

  if([self respondsToSelector:action])
    return self;

  if([[self delegate] respondsToSelector:action])
    return [self delegate];

  if([documentController respondsToSelector:action])
    return documentController;

  return nil;
}

-(BOOL)sendAction:(SEL)action to:target from:sender {
  if([target respondsToSelector:action])
    {
      [target performSelector:action withObject:sender];
      return YES;
    }

  target=[self targetForAction:action to:target from:sender];
  if (target != nil)
    {
      [target performSelector:action withObject:sender];
      return YES;
    }

  return NO;
}

-(BOOL)tryToPerform:(SEL)selector with:object {
  if ([self respondsToSelector:selector])
    {
      [self performSelector:selector withObject:object];
      return YES;
    }

  if ([[self delegate] respondsToSelector:selector])
    {
      [[self delegate] performSelector:selector withObject:object];
      return YES;
    }

  return NO;
}

-(void)setWindowsNeedUpdate:(BOOL)value {
   _windowsNeedUpdate=value;
   if(value)
    [self performSelector:@selector(updateWindows) withObject:nil afterDelay:0.0];
}

-(void)updateWindows {
   [[NSNotificationCenter defaultCenter] postNotificationName:NSApplicationWillUpdateNotification object:self];
   [_windows makeObjectsPerformSelector:@selector(update)];
   [[NSNotificationCenter defaultCenter] postNotificationName:NSApplicationDidUpdateNotification object:self];
}

-(void)_edenPostOcclusionStateIfChanged {
   static NSApplicationOcclusionState sLastOcclusionState = 0;
   static BOOL sHasOcclusionState = NO;
   NSApplicationOcclusionState current = [self occlusionState];
   if (!sHasOcclusionState) {
      sHasOcclusionState = YES;
      sLastOcclusionState = current;
      return;
   }
   if (current != sLastOcclusionState) {
      sLastOcclusionState = current;
      [[NSNotificationCenter defaultCenter]
          postNotificationName:NSApplicationDidChangeOcclusionStateNotification
                        object:self];
   }
}

-(void)activate {
   [self activateIgnoringOtherApps:YES];
}

-(void)activateIgnoringOtherApps:(BOOL)flag {
   (void)flag;
   BOOL wasActive = _isActive;
   if(!wasActive) {
    [[NSNotificationCenter defaultCenter] postNotificationName:NSApplicationWillBecomeActiveNotification object:self];
    _isActive = YES;
   }
   [self _checkForAppActivation];
   NSWindow *key = [self keyWindow];
   if(key == nil) {
    NSArray *wins = [NSArray arrayWithArray:_windows];
    for(NSInteger i = (NSInteger)[wins count] - 1; i >= 0; i--) {
     NSWindow *w = [wins objectAtIndex:i];
     if(w != _menuBarWindow && [w isVisible] && [w canBecomeKeyWindow]) {
      key = w;
      break;
     }
    }
   }
   if(key != nil && [key isVisible])
    [key makeKeyAndOrderFront:self];
   if(!wasActive)
    [[NSNotificationCenter defaultCenter] postNotificationName:NSApplicationDidBecomeActiveNotification object:self];
}

-(void)deactivate {
   BOOL wasActive = _isActive;
   if (wasActive) {
       [[NSNotificationCenter defaultCenter]
           postNotificationName:NSApplicationWillResignActiveNotification
                         object:self];
       _isActive = NO;
   }
   NSWindow *oldKey = [[self keyWindow] retain];
   NSWindow *oldMain = [[self mainWindow] retain];
   if (oldKey != nil) {
       [self _setKeyWindow:nil];
       [oldKey resignKeyWindow];
   }
   if (oldMain != nil) {
       [self _setMainWindow:nil];
       [oldMain resignMainWindow];
   }
   [oldKey release];
   [oldMain release];
   if (wasActive) {
       [[NSNotificationCenter defaultCenter]
           postNotificationName:NSApplicationDidResignActiveNotification
                         object:self];
   }
   NSRunningApplication *curApp = [NSRunningApplication currentApplication];
   NSDictionary *wsInfo = (curApp != nil)
       ? [NSDictionary dictionaryWithObject:curApp forKey:NSWorkspaceApplicationKey]
       : nil;
   [[[NSWorkspace sharedWorkspace] notificationCenter]
       postNotificationName:NSWorkspaceDidDeactivateApplicationNotification
                     object:[NSWorkspace sharedWorkspace]
                   userInfo:wsInfo];
}

-(NSWindow *)modalWindow {
   return [[_modalStack lastObject] modalWindow];
}

-(BOOL)_isRunningModal {
   return [self modalWindow] != nil;
}

-(NSModalSession)beginModalSessionForWindow:(NSWindow *)window {
   NSModalSessionX *session=[NSModalSessionX sessionWithWindow:window];

   [_modalStack addObject:session];

   if(![window isVisible]){
    [window center];
   }
   [window makeKeyAndOrderFront:self];

   return (NSModalSession)session;
}

-(NSInteger)runModalSession:(NSModalSession)session {
    NSModalSessionX *modalSession = (NSModalSessionX *)session;
    while([modalSession stopCode]==NSRunContinuesResponse) {
        NSAutoreleasePool *pool=[NSAutoreleasePool new];
        /* A past untilDate makes nextEventMatchingMask: return nil at once, and the
         * caller's runMode: then sleeps with no HID input source registered, so the
         * click that should end the panel is only seen after the watchdog timer.
         * A short future window keeps the source registered while still letting the
         * loop re-check stopCode and run timers. */
        NSEvent           *event=[self nextEventMatchingMask:NSAnyEventMask untilDate:[NSDate dateWithTimeIntervalSinceNow:0.1] inMode:NSModalPanelRunLoopMode dequeue:YES];

        if(event==nil){
            [pool release];
            break;
        }

        NSWindow          *window=[event window];

        // in theory this could get weird, but all we want is the ESC-cancel keybinding, afaik NSApp doesn't respond to any other doCommandBySelectors...
        if([event type]==NSKeyDown && window == [modalSession modalWindow]) {
            if([window performKeyEquivalent:event]) {
                [pool release];
                continue;
            }
            [self interpretKeyEvents:[NSArray arrayWithObject:event]];
        }

        if(window==[modalSession modalWindow] || [window worksWhenModal])
            [self sendEvent:event];
        else if([event type]==NSLeftMouseDown)
            [[modalSession modalWindow] makeKeyAndOrderFront:self];
        else {
            // We need to preserve some events which are not processed in the modal loop and requeue them.
            // The particular case we need to handle is mouse down. run modal. then actually receive the mouse up when the modal is done.
            // So we know this works in Cocoa, save the mouse up here.
            // We don't want to save mouse moved or such.
            // There is kind of adhoc, probably a better way to do it, find out which combinations should work (e.g. mouse enter, do we get mouse exit?)
            if([[modalSession unprocessedEvents] count]==0){

                switch([event type]){

                    case NSLeftMouseUp:
                    case NSRightMouseUp:
                        [modalSession addUnprocessedEvent: event];
                        break;

                    default:
                        // don't save
                        break;
                }
            }
        }
        [pool release];
    }


    return [modalSession stopCode];
}

-(void)endModalSession:(NSModalSession)session {
    NSModalSessionX *modalSession = (NSModalSessionX *)session;
    if(modalSession!=[_modalStack lastObject])
        [NSException raise:NSInvalidArgumentException format:@"-[%@ %s] modal session %@ is not the current one %@",[self class],sel_getName(_cmd),modalSession,[_modalStack lastObject]];

    for(NSEvent *requeue in [modalSession unprocessedEvents]){
        [self postEvent:requeue atStart:YES];
    }

    [_modalStack removeLastObject];
}

-(void)stopModalWithCode:(NSInteger)code {
    // This should silently ignore any attempt to end a session when there is none.
   [[_modalStack lastObject] stopModalWithCode:code];
   [self _wakeUp];
}

-(void)_mainThreadRunModalForWindow:(NSMutableDictionary *)values {
   NSWindow *window=[values objectForKey:@"NSWindow"];

   NSModalSession session=[self beginModalSessionForWindow:window];
   NSInteger result;

   while((result=[NSApp runModalSession:session])==NSRunContinuesResponse){
    //NSDate *date = [NSDate dateWithTimeIntervalSinceNow:0.1];
    /* Bounded wait: the HID input source is only registered inside
     * nextEventMatchingMask:, so a distantFuture wait here would not wake
     * for a click until some timer fired. */
    [[NSRunLoop currentRunLoop] runMode:NSModalPanelRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
   }

   [self endModalSession:session];

   [values setObject:[NSNumber numberWithInteger:result] forKey:@"result"];
}

-(NSInteger)runModalForWindow:(NSWindow *)window {
   NSMutableDictionary *values=[NSMutableDictionary dictionary];

   [values setObject:window forKey:@"NSWindow"];

   [self performSelectorOnMainThread:@selector(_mainThreadRunModalForWindow:) withObject:values waitUntilDone:YES modes:[NSArray arrayWithObjects:NSDefaultRunLoopMode,NSModalPanelRunLoopMode,nil]];

   NSNumber *result=[values objectForKey:@"result"];

   return [result integerValue];
}


-(void)stopModal {
   [self stopModalWithCode:NSRunStoppedResponse];
}

-(void)abortModal {
   [self stopModalWithCode:NSRunAbortedResponse];
}

// cancel modal windows
-(void)cancel:sender {
    if ([self modalWindow] != nil)
        [self abortModal];
}

-(void)cancelOperation:(id)sender {
    NSWindow *mw = [self modalWindow];
    if (mw != nil) {
        if ([mw respondsToSelector:@selector(cancelOperation:)])
            [mw cancelOperation:sender];
        else if ([mw respondsToSelector:@selector(cancel:)])
            [mw performSelector:@selector(cancel:) withObject:sender];
        else
            [self abortModal];
    }
}

-(void)beginSheet:(NSWindow *)sheet modalForWindow:(NSWindow *)window modalDelegate:modalDelegate didEndSelector:(SEL)didEndSelector contextInfo:(void *)contextInfo {
    if ([[NSUserDefaults standardUserDefaults] boolForKey:@"NSRunAllSheetsAsModalPanel"]) {
        NSPoint windowCenter = NSMakePoint(NSMidX([window frame]), NSMidY([window frame]));
        NSPoint sheetCenter = NSMakePoint(NSMidX([sheet frame]), NSMidY([sheet frame]));
        NSPoint origin = [sheet frame].origin;
        origin.x += windowCenter.x - sheetCenter.x;
        origin.y += windowCenter.y - sheetCenter.y;
        [sheet setFrameOrigin:origin];
        NSSheetContext *context = [NSSheetContext sheetContextWithSheet:sheet modalDelegate:modalDelegate didEndSelector:didEndSelector contextInfo:contextInfo frame:[sheet frame]];
        [sheet _setSheetContext:context];
        [sheet setLevel:NSModalPanelWindowLevel];
        NSModalSession session = [self beginModalSessionForWindow:sheet];
        [context setModalSession:session];
        while ([NSApp runModalSession:session] == NSRunContinuesResponse) {
            [[NSRunLoop currentRunLoop] runMode:NSModalPanelRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        }
        [self endModalSession:session];
        return;
    }
    if (sheet == nil || window == nil)
        return;
    [window beginSheet:sheet completionHandler:^(NSInteger returnCode) {
        if (modalDelegate != nil && didEndSelector != NULL &&
            [modalDelegate respondsToSelector:didEndSelector]) {
            typedef void (*endfunction_t)(id, SEL, id, NSInteger, void *);
            ((endfunction_t)[modalDelegate methodForSelector:didEndSelector])(
                modalDelegate, didEndSelector, sheet, returnCode, contextInfo);
        }
    }];
}

-(void)endSheet:(NSWindow *)sheet returnCode:(NSInteger)returnCode {
    NSWindow *parent = [sheet sheetParent];
    if (parent != nil) {
        [parent endSheet:sheet returnCode:returnCode];
        return;
    }
    if ([[NSUserDefaults standardUserDefaults] boolForKey:@"NSRunAllSheetsAsModalPanel"]) {
        NSSheetContext *context = [sheet _sheetContext];
        NSModalSessionX *session = (NSModalSessionX *)[context modalSession];
        [session stopModalWithCode:NSRunStoppedResponse];
        typedef void (*endfunction_t)(id, SEL, id, NSInteger, void *);
        IMP function = [[context modalDelegate] methodForSelector:[context didEndSelector]];
        if (function != NULL) {
            ((endfunction_t)function)([context modalDelegate], [context didEndSelector],
                                      sheet, returnCode, [context contextInfo]);
        }
        [sheet _setSheetContext:nil];
        return;
    }
    NSArray *windows = [NSArray arrayWithArray:_windows];
    for (NSWindow *check in windows) {
        if ([check attachedSheet] == sheet) {
            [check endSheet:sheet returnCode:returnCode];
            return;
        }
    }
}

-(void)endSheet:(NSWindow *)sheet {
   [self endSheet:sheet returnCode:-1000];
}

-(void)reportException:(NSException *)exception {
   NSLog(@"NSApplication got exception: %@",exception);
}

-(void)_attentionTimer:(NSTimer *)timer {
   [_windows makeObjectsPerformSelector:@selector(_flashWindow)];
}

-(NSInteger)requestUserAttention:(NSRequestUserAttentionType)attentionType {
   (void)attentionType;
   [_attentionTimer invalidate];
   _attentionTimer=[NSTimer scheduledTimerWithTimeInterval:3 target:self selector:@selector(_attentionTimer:) userInfo:nil repeats:YES];
   NSInteger number=[objc_getAssociatedObject(self,&kEdenAppAttentionRequestKey) integerValue]+1;
   objc_setAssociatedObject(self,&kEdenAppAttentionRequestKey,[NSNumber numberWithInteger:number],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   return number;
}

-(void)cancelUserAttentionRequest:(NSInteger)requestNumber {
   NSInteger current=[objc_getAssociatedObject(self,&kEdenAppAttentionRequestKey) integerValue];
   if(requestNumber!=0 && requestNumber!=current)
    return;
   [_attentionTimer invalidate];
   _attentionTimer=nil;
   objc_setAssociatedObject(self,&kEdenAppAttentionRequestKey,nil,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(void)runPageLayout:sender {
   [[NSPageLayout pageLayout] runModal];
}

-(void)orderFrontColorPanel:(id)sender {
   [[NSColorPanel sharedColorPanel] orderFront:sender];
}

-(void)orderFrontCharacterPalette:sender {
   NSPanel *panel=objc_getAssociatedObject(self,&kEdenAppCharacterPaletteKey);
   if(panel==nil){
    panel=[[NSPanel alloc] initWithContentRect:NSMakeRect(160,160,420,320)
                                     styleMask:(NSTitledWindowMask|NSClosableWindowMask|NSResizableWindowMask)
                                       backing:NSBackingStoreBuffered
                                         defer:NO];
    [panel setTitle:@"Characters"];
    [panel setReleasedWhenClosed:NO];
    NSTextView *view=[[NSTextView alloc] initWithFrame:NSMakeRect(0,0,420,320)];
    NSMutableString *characters=[NSMutableString string];
    for(unichar c=0x20;c<0x250;c++){
     if(c==0x7F)
      continue;
     [characters appendFormat:@"%C ",c];
     if((c-0x20)%16==15)
      [characters appendString:@"\n"];
    }
    [view setString:characters];
    [view setEditable:NO];
    [panel setContentView:view];
    [view release];
    objc_setAssociatedObject(self,&kEdenAppCharacterPaletteKey,panel,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [panel release];
   }
   [panel makeKeyAndOrderFront:sender];
}

-(void)hide:sender {//deactivates the application and hides all windows
    if (!_isHidden)
    {
        [[NSNotificationCenter defaultCenter]postNotificationName:NSApplicationWillHideNotification object:self];
        [_windows makeObjectsPerformSelector:@selector(_forcedHideForDeactivation)];//do no use orderOut here ist causes the application to quit if no window is visible
        [[NSNotificationCenter defaultCenter]postNotificationName:NSApplicationDidHideNotification object:self];
    }
    _isHidden=YES;
    [self _edenPostOcclusionStateIfChanged];
}

-(void)hideOtherApplications:sender {
   (void)sender;
   [[NSWorkspace sharedWorkspace] hideOtherApplications];
}

-(void)unhide:sender
{

    if (_isHidden)
    {
        [[NSNotificationCenter defaultCenter]postNotificationName:NSApplicationWillUnhideNotification object:self];
        [_windows makeObjectsPerformSelector:@selector(_showForActivation)];//only shows previously hidden windows
        [[NSNotificationCenter defaultCenter]postNotificationName:NSApplicationDidUnhideNotification object:self];
    }
    _isHidden=NO;
    [self _edenPostOcclusionStateIfChanged];
    //[self activateIgnoringOtherApps:NO]

}

-(void)unhideAllApplications:sender {
   (void)sender;
   [self unhide:sender];
   [self activateIgnoringOtherApps:YES];
}

-(void)unhideWithoutActivation {
    if (_isHidden)
    {

        [[NSNotificationCenter defaultCenter]postNotificationName:NSApplicationWillUnhideNotification object:self];
        [_windows makeObjectsPerformSelector:@selector(_showForActivation)];//only shows previously hidden windows
        [[NSNotificationCenter defaultCenter]postNotificationName:NSApplicationDidUnhideNotification object:self];
    }
    _isHidden=NO;
    [self _edenPostOcclusionStateIfChanged];
}

-(void)stop:sender {
   if([_modalStack lastObject]!=nil){
    [self stopModal];
    return;
   }

   _isRunning=NO;
   [self _wakeUp];
}

-(void)terminate:sender
{
  [[NSDocumentController sharedDocumentController]
      reviewUnsavedDocumentsWithAlertTitle:nil
                                cancellable:YES
                                   delegate:self
                    didReviewAllSelector:@selector(_documentController:didCloseAll:contextInfo:)
                                       info:NULL];
}

-(void)_documentController:(NSDocumentController *)docController didCloseAll:(BOOL)didCloseAll contextInfo:(void *)info
{
  // callback method for terminate:
  if (didCloseAll)
    {
      if ([_delegate respondsToSelector:@selector(applicationShouldTerminate:)]) {
        NSApplicationTerminateReply reply = [_delegate applicationShouldTerminate:self];
        if (reply == NSTerminateNow)
          [self replyToApplicationShouldTerminate:YES];
        else if (reply == NSTerminateCancel)
          [self replyToApplicationShouldTerminate:NO];
        else if (reply == NSTerminateLater)
          /* The delegate will call replyToApplicationShouldTerminate: later. */
          sEdenTermReplyPending = 1;
      } else {
        [self replyToApplicationShouldTerminate:YES];
      }
    }
  else
    {
      /* A document refused to close (e.g. the user pressed Cancel in the
       * save-changes alert), so tell loginwindow to keep the session. */
      [self replyToApplicationShouldTerminate:NO];
    }
}

-(void)replyToApplicationShouldTerminate:(BOOL)terminate
{
  sEdenTermReplyPending = 0;
  if (terminate == YES)
    {
      [[NSNotificationCenter defaultCenter] postNotificationName:NSApplicationWillTerminateNotification object:self];

      //[NSClassFromString(@"Win32RunningCopyPipe") performSelector:@selector(invalidateRunningCopyPipe)];

      exit(0);
    }
  else
    {
      _edenNotifySessionQuitCanceled();
    }
}

-(void)replyToOpenOrPrint:(NSApplicationDelegateReply)reply {
   if(_delegate==nil || ![_delegate respondsToSelector:@selector(application:replyToOpenOrPrint:)])
    return;
   void (*function)(id,SEL,NSApplication *,NSApplicationDelegateReply) =
      (void (*)(id,SEL,NSApplication *,NSApplicationDelegateReply))[_delegate methodForSelector:@selector(application:replyToOpenOrPrint:)];
   function(_delegate,@selector(application:replyToOpenOrPrint:),self,reply);
}

-(void)arrangeInFront:sender {
    (void)sender;
    NSMenu *menu = [self windowsMenu];
    if (menu == nil)
        return;

    NSArray *windowsItems = [menu itemArray];
    NSMutableArray *visibleWindows = [NSMutableArray array];
    NSUInteger itemCount = [windowsItems count];

    for (NSUInteger i = 0; i < itemCount; ++i) {
        id target = [[windowsItems objectAtIndex:i] target];
        if ([target isKindOfClass:[NSWindow class]] &&
            target != _menuBarWindow &&
            [target isVisible] &&
            ![target isMiniaturized] &&
            [visibleWindows indexOfObjectIdenticalTo:target] == NSNotFound) {
            [visibleWindows addObject:target];
        }
    }

    NSUInteger count = [visibleWindows count];
    if (count == 0)
        return;

    [visibleWindows sortUsingComparator:^NSComparisonResult(id a, id b) {
        NSWindow *wa = (NSWindow *)a;
        NSWindow *wb = (NSWindow *)b;
        NSInteger la = [wa level];
        NSInteger lb = [wb level];
        if (la != lb)
            return (la < lb) ? NSOrderedAscending : NSOrderedDescending;
        unsigned sa = [wa _orderSeq];
        unsigned sb = [wb _orderSeq];
        if (sa != sb)
            return (sa < sb) ? NSOrderedAscending : NSOrderedDescending;
        return NSOrderedSame;
    }];

    NSWindow *first = [visibleWindows objectAtIndex:0];
    [first orderWindow:NSWindowAbove relativeTo:0];
    int prevNum = [first windowNumber];
    for (NSUInteger i = 1; i < count; ++i) {
        NSWindow *w = [visibleWindows objectAtIndex:i];
        [w orderWindow:NSWindowAbove relativeTo:prevNum];
        prevNum = [w windowNumber];
    }
}

-(void)setAppleMenu:(NSMenu *)menu {
   if(_appleMenu == menu)
      return;
   NSMenu *old = _appleMenu;
   _appleMenu = [menu retain];
   [old release];

   if (_appleMenu != nil && _mainMenu != nil) {
      BOOL alreadyInMain = NO;
      NSArray *topItems = [_mainMenu itemArray];
      for (NSUInteger i = 0; i < [topItems count]; i++) {
         NSMenuItem *it = [topItems objectAtIndex:i];
         if ([it submenu] == _appleMenu) {
            alreadyInMain = YES;
            break;
         }
      }
      if (!alreadyInMain) {
         if ([topItems count] > 0) {
            NSMenuItem *first = [topItems objectAtIndex:0];
            NSMenu *firstSub = [first submenu];
            if (firstSub != nil && [[firstSub _name] isEqualToString:@"NSAppleMenu"]) {
               [first setSubmenu:_appleMenu];
               [self _scheduleMenuBarSync];
               return;
            }
         }
         NSMenuItem *appleItem = [[NSMenuItem new] autorelease];
         [appleItem setTitle:_eden_app_display_name()];
         [appleItem setSubmenu:_appleMenu];
         [_mainMenu insertItem:appleItem atIndex:0];
      }
      [self _scheduleMenuBarSync];
   }
}

-(void)setDockMenu:(NSMenu *)menu {
   objc_setAssociatedObject(self, &kEdenAppDockMenuKey, menu, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(NSMenu *)servicesMenu {
   NSMenu *menu = objc_getAssociatedObject(self, &kEdenAppServicesMenuKey);
   if (menu != nil)
      return menu;
   return [[NSApp mainMenu] _menuWithName:@"_NSServicesMenu"];
}

-(void)setServicesMenu:(NSMenu *)menu {
   objc_setAssociatedObject(self, &kEdenAppServicesMenuKey, menu, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   if (menu != nil)
      [menu _setMenuName:@"_NSServicesMenu"];
   if (_mainMenu != nil)
      [self _scheduleMenuBarSync];
}

-(id)servicesProvider {
   return objc_getAssociatedObject(self,&kEdenAppServicesProviderKey);
}

-(void)setServicesProvider:provider {
   objc_setAssociatedObject(self,&kEdenAppServicesProviderKey,provider,OBJC_ASSOCIATION_ASSIGN);
}

-(void)registerServicesMenuSendTypes:(NSArray *)sendTypes returnTypes:(NSArray *)returnTypes {
   NSArray *sendCopy=sendTypes!=nil ? [NSArray arrayWithArray:sendTypes] : nil;
   NSArray *returnCopy=returnTypes!=nil ? [NSArray arrayWithArray:returnTypes] : nil;
   objc_setAssociatedObject(self,&kEdenAppServicesSendTypesKey,sendCopy,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   objc_setAssociatedObject(self,&kEdenAppServicesReturnTypesKey,returnCopy,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(id)validRequestorForSendType:(NSString *)sendType returnType:(NSString *)returnType {
   if(sendType!=nil){
    NSArray *sendTypes=objc_getAssociatedObject(self,&kEdenAppServicesSendTypesKey);
    if([sendTypes containsObject:sendType]){
     id provider=[self servicesProvider];
     if(provider!=nil)
      return provider;
     return self;
    }
   }
   if(returnType!=nil){
    NSArray *returnTypes=objc_getAssociatedObject(self,&kEdenAppServicesReturnTypesKey);
    if([returnTypes containsObject:returnType]){
     id provider=[self servicesProvider];
     if(provider!=nil)
      return provider;
     return self;
    }
   }
   return nil;
}


-(void)orderFrontStandardAboutPanel:sender {
   [self orderFrontStandardAboutPanelWithOptions:nil];
}

-(void)orderFrontStandardAboutPanelWithOptions:(NSDictionary *)options {
    NSSystemInfoPanel *standardAboutPanel = [[NSSystemInfoPanel
standardAboutPanel] retain];
   [standardAboutPanel showInfoPanel:self withOptions:options];

}

-(void)activateContextHelpMode:sender {
   (void)sender;
   [NSHelpManager setContextHelpModeActive:YES];
}

-(void)showGuessPanel:sender {
    [[[NSSpellChecker sharedSpellChecker] spellingPanel] makeKeyAndOrderFront: self];
}

-(void)showHelp:sender
{
    NSString *helpBookFolder = [[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleHelpBookFolder"];
    if(helpBookFolder != nil) {
        BOOL isDir;
        NSString *folder = [[NSBundle mainBundle] pathForResource:helpBookFolder ofType:nil];
        if(folder != nil && [[NSFileManager defaultManager] fileExistsAtPath:folder isDirectory:&isDir] && isDir) {
            NSBundle* helpBundle = [NSBundle bundleWithPath: folder];
            if (helpBundle) {
                NSString *helpBookName = [[helpBundle infoDictionary] objectForKey:@"CFBundleHelpTOCFile"];
                if(helpBookName != nil) {
                    NSString* helpFilePath = [helpBundle pathForResource: helpBookName ofType: nil];
                    if (helpFilePath) {
                        if([[NSWorkspace sharedWorkspace] openFile:helpFilePath withApplication:@"Help Viewer"]==YES) {
                            return;
                        }
                    }
                }
                // Perhaps there's an index.html file that'll be usable?
                NSString* helpFilePath = [helpBundle pathForResource: @"index" ofType: @"html"];
                if (helpFilePath) {
                    if([[NSWorkspace sharedWorkspace] openFile:helpFilePath withApplication:@"Help Viewer"]==YES) {
                        return;
                    }
                }
            }
        }
    }

   NSString *processName = [[NSProcessInfo processInfo] processName];
   NSAlert *alert = [[NSAlert alloc] init];
   [alert setMessageText: NSLocalizedStringFromTableInBundle(@"Help", nil, [NSBundle bundleForClass: [NSApplication class]], @"Help alert title")];
   [alert setInformativeText:[NSString stringWithFormat: NSLocalizedStringFromTableInBundle(@"Help isn't available for %@.", nil, [NSBundle bundleForClass: [NSApplication class]], @""), processName]];
   [alert runModal];
   [alert release];
}

-(NSDockTile *)dockTile {
   return _dockTile;
}

- (void)doCommandBySelector:(SEL)selector {
    if ([_delegate respondsToSelector:selector])
        [_delegate performSelector:selector withObject:nil];
    else
        [super doCommandBySelector:selector];
}

-(void)_addWindow:(NSWindow *)window {
   if(window == nil)
    return;
   os_unfair_lock_lock(&sWindowsLock);
   [_windows addObject:window];
   os_unfair_lock_unlock(&sWindowsLock);
}

-(void)_removeWindow:(NSWindow *)window {
   if(window == nil)
    return;
   if(_keyWindow == window)
    _keyWindow = nil;
   if(_mainWindow == window)
    _mainWindow = nil;
   os_unfair_lock_lock(&sWindowsLock);
   /* Avoid removeObject:'s retain/release of the argument: NSWindow -dealloc
    * reaches here for an object already deallocating. */
   NSUInteger index = [_windows indexOfObjectIdenticalTo:window];
   if(index != NSNotFound)
    [_windows removeObjectAtIndex:index];
   os_unfair_lock_unlock(&sWindowsLock);
}

-(void)_windowWillBecomeActive:(NSWindow *)window {
   [_attentionTimer invalidate];
   _attentionTimer=nil;

   if(![self isActive]){
    [[NSNotificationCenter defaultCenter] postNotificationName:NSApplicationWillBecomeActiveNotification object:self];
   }
}

-(void)_windowDidBecomeActive:(NSWindow *)window {
    if(![self isActiveExcludingWindow:window]){
        [[NSNotificationCenter defaultCenter] postNotificationName:NSApplicationDidBecomeActiveNotification object:self];
   }
}

-(void)_windowWillBecomeDeactive:(NSWindow *)window {
   if(![self isActiveExcludingWindow:window]){
       [[NSNotificationCenter defaultCenter] postNotificationName:NSApplicationWillResignActiveNotification object:self];
   }
}

-(void)_windowDidBecomeDeactive:(NSWindow *)window {
    if(![self isActive]){
        // Exposed menus are running tight event tracking loops and would remain visible when the app deactivates (making
        // the UI less than community minded) - unfortunately because they're in these tracking loops they're waiting
        // on events and even though they could receive the notification sent here they can't deal with it until an event is
        // received to let them proceed. This special event type was added to help them get unstuck and remove the menu on
        // deactivation
        NSEvent* appKitEvent = [NSEvent otherEventWithType: NSAppKitDefined location: NSZeroPoint modifierFlags: 0 timestamp: 0 windowNumber: 0 context: nil subtype: NSApplicationDeactivated data1: 0 data2: 0];
        [self postEvent: appKitEvent atStart: YES];

        [[NSNotificationCenter defaultCenter] postNotificationName:NSApplicationDidResignActiveNotification object:self];
        NSRunningApplication *curApp = [NSRunningApplication currentApplication];
        NSDictionary *wsInfo = (curApp != nil)
            ? [NSDictionary dictionaryWithObject:curApp forKey:NSWorkspaceApplicationKey]
            : nil;
        [[[NSWorkspace sharedWorkspace] notificationCenter]
            postNotificationName:NSWorkspaceDidDeactivateApplicationNotification
                          object:[NSWorkspace sharedWorkspace]
                        userInfo:wsInfo];
    }
}

-(BOOL)_hasVisibleWindows {
    os_unfair_lock_lock(&sWindowsLock);
    NSArray *wins = [NSArray arrayWithArray:_windows];
    os_unfair_lock_unlock(&sWindowsLock);
    for (NSWindow *w in wins) {
        if (w != _menuBarWindow && [w isVisible] && ![w isMiniaturized])
            return YES;
    }
    return NO;
}

-(void)_handleReopenAppleEvent:(NSAppleEventDescriptor *)event
                withReplyEvent:(NSAppleEventDescriptor *)replyEvent {
    (void)event;
    (void)replyEvent;
    [self _reopen];
}

//private method called when the application is reopened
-(void)_reopen {
    BOOL hasVisible = [self _hasVisibleWindows];
    NSMutableDictionary *aeThreadDict = [[NSThread currentThread] threadDictionary];
    NSString *aeKey = @"NSAppleEventManagerCurrentEvent";
    NSAppleEventDescriptor *existingEvent = [aeThreadDict objectForKey:aeKey];
    BOOL pushedEvent = NO;
    NSAppleEventDescriptor *priorEvent = nil;
    if (existingEvent == nil ||
        [existingEvent eventClass] != (AEEventClass)0x61657674u ||
        [existingEvent eventID] != (AEEventID)0x72617070u) {
        priorEvent = [existingEvent retain];
        NSAppleEventDescriptor *rappEvent = [NSAppleEventDescriptor
            appleEventWithEventClass:(AEEventClass)0x61657674u /* kCoreEventClass ('aevt') */
                             eventID:(AEEventID)0x72617070u    /* kAEReopenApplication ('rapp') */
                    targetDescriptor:[NSAppleEventDescriptor currentProcessDescriptor]
                            returnID:kAutoGenerateReturnID
                       transactionID:kAnyTransactionID];
        if (rappEvent != nil) {
            [aeThreadDict setObject:rappEvent forKey:aeKey];
            pushedEvent = YES;
        } else {
            [priorEvent release];
            priorEvent = nil;
        }
    }
    @try {
        BOOL doReopen = YES;
        if ([_delegate respondsToSelector:@selector(applicationShouldHandleReopen:hasVisibleWindows:)]) {
            doReopen = [_delegate applicationShouldHandleReopen:self hasVisibleWindows:hasVisible];
        }
        if (!doReopen)
            return;
        if (_isHidden)
            [self unhide:nil];
        [self activateIgnoringOtherApps:YES];
        if (!hasVisible && ![self _hasVisibleWindows]) {
            os_unfair_lock_lock(&sWindowsLock);
            NSArray *wins = [NSArray arrayWithArray:_windows];
            os_unfair_lock_unlock(&sWindowsLock);
            for (NSWindow *w in wins) {
                if (w != _menuBarWindow && [w isMiniaturized]) {
                    [w deminiaturize:self];
                    return;
                }
            }
            BOOL needsUntitled = YES;
            if ([_delegate respondsToSelector:@selector(applicationShouldOpenUntitledFile:)]) {
                needsUntitled = [_delegate applicationShouldOpenUntitledFile:self];
            }
            if (needsUntitled && [_delegate respondsToSelector:@selector(applicationOpenUntitledFile:)]) {
                needsUntitled = ![_delegate applicationOpenUntitledFile:self];
            }
            if (needsUntitled) {
                id types = [[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleDocumentTypes"];
                if ([types count] > 0) {
                    NSDocumentController *controller = [NSDocumentController sharedDocumentController];
                    if ([controller documentClassForType:[controller defaultType]]) {
                        [controller newDocument:self];
                    }
                }
            }
        }
    } @finally {
        if (pushedEvent) {
            if (priorEvent != nil) {
                [aeThreadDict setObject:priorEvent forKey:aeKey];
                [priorEvent release];
            } else {
                [aeThreadDict removeObjectForKey:aeKey];
            }
        }
    }
}

static os_unfair_lock sUISearchHandlersLock = OS_UNFAIR_LOCK_INIT;
static NSMutableArray *sUISearchHandlers = nil;

-(void)registerUserInterfaceItemSearchHandler:(id<NSUserInterfaceItemSearching>)handler {
    if(handler == nil)
        return;
    os_unfair_lock_lock(&sUISearchHandlersLock);
    if(sUISearchHandlers == nil)
        sUISearchHandlers = [[NSMutableArray alloc] init];
    if([sUISearchHandlers indexOfObjectIdenticalTo:handler] == NSNotFound)
        [sUISearchHandlers addObject:handler];
    os_unfair_lock_unlock(&sUISearchHandlersLock);
}

-(void)unregisterUserInterfaceItemSearchHandler:(id<NSUserInterfaceItemSearching>)handler {
    if(handler == nil)
        return;
    os_unfair_lock_lock(&sUISearchHandlersLock);
    if(sUISearchHandlers != nil) {
        NSUInteger idx = [sUISearchHandlers indexOfObjectIdenticalTo:handler];
        if(idx != NSNotFound)
            [sUISearchHandlers removeObjectAtIndex:idx];
    }
    os_unfair_lock_unlock(&sUISearchHandlersLock);
}

-(BOOL)searchString:(NSString *)searchString
inUserInterfaceItemString:(NSString *)stringToSearch
        searchRange:(NSRange)searchRange
         foundRange:(NSRange *)foundRange {
    if(searchString == nil || stringToSearch == nil || [searchString length] == 0) {
        if(foundRange != NULL)
            *foundRange = NSMakeRange(NSNotFound, 0);
        return NO;
    }
    NSUInteger len = [stringToSearch length];
    if(searchRange.location > len) {
        if(foundRange != NULL)
            *foundRange = NSMakeRange(NSNotFound, 0);
        return NO;
    }
    if(searchRange.location + searchRange.length > len)
        searchRange.length = len - searchRange.location;
    NSRange r = [stringToSearch rangeOfString:searchString
                                      options:(NSCaseInsensitiveSearch | NSDiacriticInsensitiveSearch)
                                        range:searchRange];
    if(foundRange != NULL)
        *foundRange = r;
    return (r.location != NSNotFound);
}


- (BOOL)setActivationPolicy:(NSApplicationActivationPolicy)policy {
    if (policy < NSApplicationActivationPolicyRegular ||
        policy > NSApplicationActivationPolicyProhibited) {
        return NO;
    }
    sEdenActivationPolicy = policy;
    CGSConnectionID cid = SLSMainConnectionID();
    if (cid != 0)
        (void)SLSSetApplicationActivationPolicy(cid, (int)policy);
    return YES;
}
- (NSApplicationActivationPolicy)activationPolicy { return sEdenActivationPolicy; }
- (NSAppearance *)appearance {
    return objc_getAssociatedObject(self, &kEdenAppAppearanceKey);
}
- (void)setAppearance:(NSAppearance *)appearance {
    objc_setAssociatedObject(self, &kEdenAppAppearanceKey, appearance, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [NSAppearance setCurrentAppearance:appearance];
    /* An explicit setAppearance: is never a duplicate notification. */
    [self _notifyEffectiveAppearanceChangedForce:YES];
}
- (NSAppearance *)effectiveAppearance {
    NSAppearance *app = [self appearance];
    return app ? app : [NSAppearance _systemAppearance];
}
- (void)_notifyEffectiveAppearanceChanged {
    [self _notifyEffectiveAppearanceChangedForce:NO];
}
- (void)_notifyEffectiveAppearanceChangedForce:(BOOL)force {
    if (![NSThread isMainThread]) {
        [self retain];
        dispatch_async(dispatch_get_main_queue(), ^{
            [self _notifyEffectiveAppearanceChangedForce:force];
            [self release];
        });
        [self _wakeUp];
        return;
    }
    sLastAppliedAppearanceSig = _edenAppearanceSignature();
    os_unfair_lock_lock(&sWindowsLock);
    NSArray *wins = [NSArray arrayWithArray:_windows];
    os_unfair_lock_unlock(&sWindowsLock);
    for (NSWindow *w in wins) {
        [w _updateVisualEffectBackdrop];
        /* If the app's own theme handler already rendered and presented a
         * frame for this appearance state, still deliver
         * viewDidChangeEffectiveAppearance, but skip the duplicate dirtiness
         * and repaint (#149). */
        if (!force && [w _edenHasFreshAppearanceFlush]) {
            [[w _backgroundView] _notifyEffectiveAppearanceChange];
            continue;
        }
        [w _edenInvalidateAppearanceFlush];
        [[w _backgroundView] _propagateEffectiveAppearanceChange];
        [w _invalidateTitlebar];
        /* Defer the repaint to the run loop's coalesced display pass so a
         * multi-window or multi-notification theme switch produces one
         * frame per window instead of one frame per notification (#149). */
        [w setViewsNeedDisplay:YES];
    }
    if (_menuBarWindow != nil) {
        [_menuBarWindow _updateVisualEffectBackdrop];
        if (!force && [_menuBarWindow _edenHasFreshAppearanceFlush]) {
            [[_menuBarWindow _backgroundView] _notifyEffectiveAppearanceChange];
        } else {
            [_menuBarWindow _edenInvalidateAppearanceFlush];
            [[_menuBarWindow _backgroundView] _propagateEffectiveAppearanceChange];
            [_menuBarWindow _invalidateTitlebar];
            [_menuBarWindow setViewsNeedDisplay:YES];
        }
    }
}
- (void)setPresentationOptions:(NSUInteger)options { sEdenPresentationOptions = options; }
- (NSUInteger)presentationOptions { return sEdenPresentationOptions; }
- (NSUInteger)currentSystemPresentationOptions { return sEdenPresentationOptions; }
@end


static void _NSApplicationUncaughtExceptionHandler(NSException *exception) {
    NSLog(@"*** Terminating app due to uncaught exception '%@', reason: '%@'",
          [exception name], [exception reason]);
}

BOOL NSApplicationLoad(void) {
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    [NSApplication sharedApplication];
    [pool drain];
    return YES;
}

int NSApplicationMain(int argc, const char *argv[]) {
    __NSInitializeProcess(argc, argv);

    if (NSGetUncaughtExceptionHandler() == NULL)
        NSSetUncaughtExceptionHandler(_NSApplicationUncaughtExceptionHandler);

    NSAutoreleasePool *pool=[NSAutoreleasePool new];
    NSBundle *bundle=[[NSBundle mainBundle] retain];
    Class     class=[bundle principalClass];
    NSDictionary *info=[bundle infoDictionary];
    NSString *storyboardFile=[info objectForKey:@"NSMainStoryboardFile"];
    NSString *nibFile=[info objectForKey:@"NSMainNibFile"];

    if (argc > 1) {
        NSMutableArray *arguments = [NSMutableArray arrayWithCapacity:argc-1];
        for (int i = 1; i < argc; i++)
            if (argv[i][0] != '-')
                [arguments addObject:[NSString stringWithUTF8String:argv[i]]];
            else if (argv[i][1] == '-' && argv[i][2] == '\0')
                break;
            else // (argv[i][0] == '-' && argv[i] != "--")
                if (strcmp(argv[i], "-NSOpen") != 0)
                    i++;

        if ((argc = [arguments count]))
            [[NSUserDefaults standardUserDefaults] setObject:((argc == 1) ? [arguments lastObject] : arguments) forKey:@"NSOpen"];
    }

//     [NSClassFromString(@"Win32RunningCopyPipe") performSelector:@selector(startRunningCopyPipe)];

    if(class==Nil)
        class=[NSApplication class];

    [[class sharedApplication] retain];

    if([storyboardFile length] > 0) {
        NSStoryboard *sb=[NSStoryboard storyboardWithName:storyboardFile bundle:bundle];
        if(sb != nil) {
            [sb _instantiateMainMenuWithOwner:NSApp];
            id initial=[[sb instantiateInitialController] retain];
            if([initial isKindOfClass:[NSWindowController class]]) {
                [(NSWindowController *)initial showWindow:nil];
            } else if([initial isKindOfClass:[NSViewController class]]) {
                NSWindow *win=[[NSWindow windowWithContentViewController:(NSViewController *)initial] retain];
                [win makeKeyAndOrderFront:nil];
            }
        } else {
            NSLog(@"Unable to load main storyboard %@", storyboardFile);
        }
    } else if([nibFile length] > 0) {
        nibFile=[nibFile stringByDeletingPathExtension];
        @try {
            if(![NSBundle loadNibNamed:nibFile owner:NSApp])
                NSLog(@"Unable to load main nib file %@",nibFile);
        } @catch (NSException *ex) {
            fprintf(stderr, "[AppKit] uncaught NSException in loadNibNamed: %s: %s\n",
                    [[ex name] UTF8String], [[ex reason] UTF8String]);
            @throw;
        }
    }

    [pool release];

    [NSApp run];

    [NSApp release];
    [bundle release];

    return 0;
}

void NSUpdateDynamicServices(void) {
}

BOOL NSPerformService(NSString *itemName, NSPasteboard *pasteboard) {
    (void)itemName;
    (void)pasteboard;
    return NO;
}

@implementation NSLocale (AppKitLanguageDirection)

+(NSUInteger)characterDirectionForLanguage:(NSString *)isoLangCode {
    if (isoLangCode == nil || [isoLangCode length] == 0) {
        return (NSUInteger)kCFLocaleLanguageDirectionLeftToRight;
    }
    const char *utf8 = [isoLangCode UTF8String];
    if (utf8 == NULL || utf8[0] == '\0') {
        return (NSUInteger)kCFLocaleLanguageDirectionLeftToRight;
    }
    CFStringRef cfLang = CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
    if (cfLang == NULL) {
        return (NSUInteger)kCFLocaleLanguageDirectionLeftToRight;
    }
    CFLocaleLanguageDirection dir = CFLocaleGetLanguageCharacterDirection(cfLang);
    CFRelease(cfLang);
    if (dir == kCFLocaleLanguageDirectionUnknown) {
        return (NSUInteger)kCFLocaleLanguageDirectionLeftToRight;
    }
    return (NSUInteger)dir;
}

+(NSUInteger)lineDirectionForLanguage:(NSString *)isoLangCode {
    if (isoLangCode == nil || [isoLangCode length] == 0) {
        return (NSUInteger)kCFLocaleLanguageDirectionTopToBottom;
    }
    const char *utf8 = [isoLangCode UTF8String];
    if (utf8 == NULL || utf8[0] == '\0') {
        return (NSUInteger)kCFLocaleLanguageDirectionTopToBottom;
    }
    CFStringRef cfLang = CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
    if (cfLang == NULL) {
        return (NSUInteger)kCFLocaleLanguageDirectionTopToBottom;
    }
    CFLocaleLanguageDirection dir = CFLocaleGetLanguageLineDirection(cfLang);
    CFRelease(cfLang);
    if (dir == kCFLocaleLanguageDirectionUnknown) {
        return (NSUInteger)kCFLocaleLanguageDirectionTopToBottom;
    }
    return (NSUInteger)dir;
}

@end

@interface NSApplication (AppKitUserInterfaceLayoutDirection)
-(NSUserInterfaceLayoutDirection)userInterfaceLayoutDirection;
@end

@implementation NSApplication (AppKitUserInterfaceLayoutDirection)

-(NSUserInterfaceLayoutDirection)userInterfaceLayoutDirection {
    CFArrayRef langs = CFLocaleCopyPreferredLanguages();
    if (langs != NULL) {
        NSUserInterfaceLayoutDirection result = NSUserInterfaceLayoutDirectionLeftToRight;
        if (CFArrayGetCount(langs) > 0) {
            CFTypeRef first = CFArrayGetValueAtIndex(langs, 0);
            if (first != NULL && CFGetTypeID(first) == CFStringGetTypeID()) {
                if (CFLocaleGetLanguageCharacterDirection((CFStringRef)first) ==
                    kCFLocaleLanguageDirectionRightToLeft) {
                    result = NSUserInterfaceLayoutDirectionRightToLeft;
                }
            }
        }
        CFRelease(langs);
        return result;
    }
    return NSUserInterfaceLayoutDirectionLeftToRight;
}

@end

static char kEdenCellLayoutDirKey;

@implementation NSCell (AppKitUserInterfaceLayoutDirection)

-(NSUserInterfaceLayoutDirection)userInterfaceLayoutDirection {
    NSNumber *v = objc_getAssociatedObject(self, &kEdenCellLayoutDirKey);
    if (v != nil) {
        return (NSUserInterfaceLayoutDirection)[v integerValue];
    }
    NSView *cv = [self controlView];
    if (cv != nil) {
        return [cv userInterfaceLayoutDirection];
    }
    if (NSApp != nil) {
        return [NSApp userInterfaceLayoutDirection];
    }
    return NSUserInterfaceLayoutDirectionLeftToRight;
}

-(void)setUserInterfaceLayoutDirection:(NSUserInterfaceLayoutDirection)direction {
    objc_setAssociatedObject(self, &kEdenCellLayoutDirKey,
                             [NSNumber numberWithInteger:(NSInteger)direction],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

@end
