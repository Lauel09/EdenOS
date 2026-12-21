// SPDX-License-Identifier: MPL-2.0
//
// PDFKitConstants.m — Exported Apple-ABI-compatible PDFKit constants & Harmony colors
// Copyright (C) 2026 EdenOS Contributors

#import "PDFKitInternal.h"
#import <float.h>

/* PDFDestination */
const CGFloat kPDFDestinationUnspecifiedValue = FLT_MAX;

/* PDFDocument notifications (exact Apple macOS runtime string values) */
NSNotificationName const PDFDocumentDidUnlockNotification = @"PDFDocumentDidUnlock";
NSNotificationName const PDFDocumentDidBeginFindNotification = @"PDFDidBeginDocumentFind";
NSNotificationName const PDFDocumentDidEndFindNotification = @"PDFDidEndDocumentFind";
NSNotificationName const PDFDocumentDidBeginPageFindNotification = @"PDFDidBeginPageFind";
NSNotificationName const PDFDocumentDidEndPageFindNotification = @"PDFDidEndPageFind";
NSNotificationName const PDFDocumentDidFindMatchNotification = @"PDFDidFindMatch";
NSNotificationName const PDFDocumentDidBeginWriteNotification = @"PDFDidBeginDocumentWrite";
NSNotificationName const PDFDocumentDidEndWriteNotification = @"PDFDidEndDocumentWrite";
NSNotificationName const PDFDocumentDidBeginPageWriteNotification = @"PDFDidBeginPageWrite";
NSNotificationName const PDFDocumentDidEndPageWriteNotification = @"PDFDidEndPageWrite";

NSString *const PDFDocumentFoundSelectionKey = @"PDFDocumentFoundSelection";
NSString *const PDFDocumentPageIndexKey = @"PDFDocumentPageIndex";

/* PDFDocument attributes */
PDFDocumentAttribute const PDFDocumentTitleAttribute = @"Title";
PDFDocumentAttribute const PDFDocumentAuthorAttribute = @"Author";
PDFDocumentAttribute const PDFDocumentSubjectAttribute = @"Subject";
PDFDocumentAttribute const PDFDocumentCreatorAttribute = @"Creator";
PDFDocumentAttribute const PDFDocumentProducerAttribute = @"Producer";
PDFDocumentAttribute const PDFDocumentCreationDateAttribute = @"CreationDate";
PDFDocumentAttribute const PDFDocumentModificationDateAttribute = @"ModDate";
PDFDocumentAttribute const PDFDocumentKeywordsAttribute = @"Keywords";

/* PDFDocument write options */
PDFDocumentWriteOption const PDFDocumentOwnerPasswordOption = @"PDFDocumentOwnerPasswordOption";
PDFDocumentWriteOption const PDFDocumentUserPasswordOption = @"PDFDocumentUserPasswordOption";

/* PDFAnnotation subtypes */
PDFAnnotationSubtype const PDFAnnotationSubtypeText = @"/Text";
PDFAnnotationSubtype const PDFAnnotationSubtypeLink = @"/Link";
PDFAnnotationSubtype const PDFAnnotationSubtypeFreeText = @"/FreeText";
PDFAnnotationSubtype const PDFAnnotationSubtypeLine = @"/Line";
PDFAnnotationSubtype const PDFAnnotationSubtypeSquare = @"/Square";
PDFAnnotationSubtype const PDFAnnotationSubtypeCircle = @"/Circle";
PDFAnnotationSubtype const PDFAnnotationSubtypeHighlight = @"/Highlight";
PDFAnnotationSubtype const PDFAnnotationSubtypeUnderline = @"/Underline";
PDFAnnotationSubtype const PDFAnnotationSubtypeStrikeOut = @"/StrikeOut";
PDFAnnotationSubtype const PDFAnnotationSubtypeInk = @"/Ink";
PDFAnnotationSubtype const PDFAnnotationSubtypeStamp = @"/Stamp";
PDFAnnotationSubtype const PDFAnnotationSubtypePopup = @"/Popup";
PDFAnnotationSubtype const PDFAnnotationSubtypeWidget = @"/Widget";

/* PDFAnnotation keys */
PDFAnnotationKey const PDFAnnotationKeyColor = @"/C";
PDFAnnotationKey const PDFAnnotationKeyContents = @"/Contents";
PDFAnnotationKey const PDFAnnotationKeyFlags = @"/F";
PDFAnnotationKey const PDFAnnotationKeyDate = @"/M";
PDFAnnotationKey const PDFAnnotationKeyName = @"/NM";
PDFAnnotationKey const PDFAnnotationKeyPage = @"/P";
PDFAnnotationKey const PDFAnnotationKeyRect = @"/Rect";
PDFAnnotationKey const PDFAnnotationKeySubtype = @"/Subtype";
PDFAnnotationKey const PDFAnnotationKeyAction = @"/A";
PDFAnnotationKey const PDFAnnotationKeyDestination = @"/Dest";
PDFAnnotationKey const PDFAnnotationKeyBorder = @"/Border";
PDFAnnotationKey const PDFAnnotationKeyQuadPoints = @"/QuadPoints";

/* PDFView notifications */
NSNotificationName const PDFViewDocumentChangedNotification = @"PDFViewChangedDocument";
NSNotificationName const PDFViewChangedHistoryNotification = @"PDFViewChangedHistory";
NSNotificationName const PDFViewPageChangedNotification = @"PDFViewChangedPage";
NSNotificationName const PDFViewScaleChangedNotification = @"PDFViewScaleChanged";
NSNotificationName const PDFViewAnnotationHitNotification = @"PDFViewAnnotationHit";
NSNotificationName const PDFViewCopyPermissionNotification = @"PDFViewCopyPermission";
NSNotificationName const PDFViewPrintPermissionNotification = @"PDFViewPrintPermission";
NSNotificationName const PDFViewAnnotationWillHitNotification = @"PDFViewAnnotationWillHit";
NSNotificationName const PDFViewSelectionChangedNotification = @"PDFViewSelectionChanged";
NSNotificationName const PDFViewDisplayModeChangedNotification = @"PDFViewDisplayModeChanged";
NSNotificationName const PDFViewDisplayBoxChangedNotification = @"PDFViewDisplayBoxChanged";
NSNotificationName const PDFViewVisiblePagesChangedNotification = @"PDFViewVisiblePagesChanged";

/* PDFThumbnailView notifications */
NSString *const PDFThumbnailViewDocumentEditedNotification = @"PDFThumbnailViewDocumentEditedNotification";

@interface NSAppearance (PDFKitEdenHarmony)
+ (NSAppearance *)_systemAppearance;
@end

/* EdenOS Harmony appearance helpers */
BOOL PDFKitIsDarkAppearance(NSView * _Nullable view) {
    NSAppearance *app = nil;
    if (view && [view respondsToSelector:@selector(effectiveAppearance)]) {
        app = [view effectiveAppearance];
    }
    if (!app && [NSAppearance respondsToSelector:@selector(currentDrawingAppearance)]) {
        app = [NSAppearance currentDrawingAppearance];
    }
    if (!app) {
        app = [NSAppearance currentAppearance];
    }
    if (!app && [NSAppearance respondsToSelector:@selector(_systemAppearance)]) {
        app = [NSAppearance _systemAppearance];
    }
    NSString *name = [app name];
    if (!name) return NO;
    return ([name rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location != NSNotFound);
}

/* Warm sunlit alabaster (#F6F5F1) Light / Deep forest-basalt (#141716) Dark */
NSColor *PDFKitHarmonyCanvasColor(BOOL dark) {
    if (dark) {
        return [NSColor colorWithCalibratedRed:0x14 / 255.0
                                         green:0x17 / 255.0
                                          blue:0x16 / 255.0
                                         alpha:1.0];
    }
    return [NSColor colorWithCalibratedRed:0xF6 / 255.0
                                     green:0xF5 / 255.0
                                      blue:0xF1 / 255.0
                                     alpha:1.0];
}

/* Subtle tinted sidebar surface (#EDEBE5 Light / #1A1E1D Dark) — no heavy blur */
NSColor *PDFKitHarmonySidebarColor(BOOL dark) {
    if (dark) {
        return [NSColor colorWithCalibratedRed:0x1A / 255.0
                                         green:0x1E / 255.0
                                          blue:0x1D / 255.0
                                         alpha:1.0];
    }
    return [NSColor colorWithCalibratedRed:0xED / 255.0
                                     green:0xEB / 255.0
                                      blue:0xE5 / 255.0
                                     alpha:1.0];
}

/* Eden Emerald (#1F7A63) Light / Eden Jade (#34B391) Dark */
NSColor *PDFKitHarmonyAccentColor(BOOL dark) {
    if (dark) {
        return [NSColor colorWithCalibratedRed:0x34 / 255.0
                                         green:0xB3 / 255.0
                                          blue:0x91 / 255.0
                                         alpha:1.0];
    }
    return [NSColor colorWithCalibratedRed:0x1F / 255.0
                                     green:0x7A / 255.0
                                      blue:0x63 / 255.0
                                     alpha:1.0];
}

NSColor *PDFKitHarmonySelectionFillColor(BOOL dark, BOOL active) {
    CGFloat alpha = active ? (dark ? 0.36 : 0.28) : (dark ? 0.20 : 0.16);
    if (dark) {
        return [NSColor colorWithCalibratedRed:0x34 / 255.0
                                         green:0xB3 / 255.0
                                          blue:0x91 / 255.0
                                         alpha:alpha];
    }
    return [NSColor colorWithCalibratedRed:0x1F / 255.0
                                     green:0x7A / 255.0
                                      blue:0x63 / 255.0
                                     alpha:alpha];
}

NSColor *PDFKitHarmonyHairlineColor(BOOL dark) {
    if (dark) {
        return [NSColor colorWithCalibratedWhite:1.0 alpha:0.14];
    }
    return [NSColor colorWithCalibratedWhite:0.0 alpha:0.12];
}

NSColor *PDFKitHarmonySecondaryLabelColor(BOOL dark) {
    if (dark) {
        return [NSColor colorWithCalibratedRed:0x9A / 255.0
                                         green:0xA6 / 255.0
                                          blue:0xA1 / 255.0
                                         alpha:1.0];
    }
    return [NSColor colorWithCalibratedRed:0x52 / 255.0
                                     green:0x58 / 255.0
                                      blue:0x55 / 255.0
                                     alpha:1.0];
}
