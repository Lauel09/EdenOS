// SPDX-License-Identifier: MPL-2.0
//
// PDFView.h — High-DPI tiled PDF viewer NSView with EdenOS Harmony craft
// Copyright (C) 2026 EdenOS Contributors

#import <PDFKit/PDFKitPlatform.h>
#import <PDFKit/PDFDocument.h>
#import <PDFKit/PDFPage.h>

@class PDFView, PDFDestination, PDFSelection, PDFAction, PDFActionRemoteGoTo, PDFAnnotation;
@protocol PDFViewDelegate;

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, PDFDisplayMode) {
    kPDFDisplaySinglePage = 0,
    kPDFDisplaySinglePageContinuous = 1,
    kPDFDisplayTwoUp = 2,
    kPDFDisplayTwoUpContinuous = 3
};

typedef NS_ENUM(NSInteger, PDFDisplayDirection) {
    kPDFDisplayDirectionVertical = 0,
    kPDFDisplayDirectionHorizontal = 1
};

typedef NS_ENUM(NSInteger, PDFInterpolationQuality) {
    kPDFInterpolationQualityNone = 0,
    kPDFInterpolationQualityLow = 1,
    kPDFInterpolationQualityHigh = 2
};

PDFKIT_EXTERN NSNotificationName const PDFViewDocumentChangedNotification;
PDFKIT_EXTERN NSNotificationName const PDFViewChangedHistoryNotification;
PDFKIT_EXTERN NSNotificationName const PDFViewPageChangedNotification;
PDFKIT_EXTERN NSNotificationName const PDFViewScaleChangedNotification;
PDFKIT_EXTERN NSNotificationName const PDFViewAnnotationHitNotification;
PDFKIT_EXTERN NSNotificationName const PDFViewCopyPermissionNotification;
PDFKIT_EXTERN NSNotificationName const PDFViewPrintPermissionNotification;
PDFKIT_EXTERN NSNotificationName const PDFViewAnnotationWillHitNotification;
PDFKIT_EXTERN NSNotificationName const PDFViewSelectionChangedNotification;
PDFKIT_EXTERN NSNotificationName const PDFViewDisplayModeChangedNotification;
PDFKIT_EXTERN NSNotificationName const PDFViewDisplayBoxChangedNotification;
PDFKIT_EXTERN NSNotificationName const PDFViewVisiblePagesChangedNotification;

@protocol PDFViewDelegate <NSObject>
@optional
- (void)PDFViewWillClickOnLink:(PDFView *)sender withURL:(NSURL *)url;
- (void)PDFViewPerformFind:(PDFView *)sender;
- (void)PDFViewPerformGoToPage:(PDFView *)sender;
- (void)PDFViewPerformPrint:(PDFView *)sender;
@end

PDFKIT_EXPORT
@interface PDFView : PDFKitPlatformView

@property (nonatomic, strong, nullable) PDFDocument *document;
@property (nonatomic, readonly, nullable) PDFPage *currentPage;
@property (nonatomic, readonly, nullable) PDFDestination *currentDestination;
@property (nonatomic, readonly) NSArray<PDFPage *> *visiblePages;
@property (nonatomic) PDFDisplayMode displayMode;
@property (nonatomic) PDFDisplayDirection displayDirection;
@property (nonatomic) BOOL displaysPageBreaks;
@property (nonatomic) PDFKitPlatformEdgeInsets pageBreakMargins;
@property (nonatomic) PDFDisplayBox displayBox;
@property (nonatomic) BOOL displaysAsBook;
@property (nonatomic) BOOL displaysRTL;
@property (nonatomic, strong) PDFKitPlatformColor *backgroundColor;
@property (nonatomic) PDFInterpolationQuality interpolationQuality;
@property (nonatomic) BOOL pageShadowsEnabled;
@property (nonatomic, weak, nullable) id<PDFViewDelegate> delegate;

@property (nonatomic) CGFloat scaleFactor;
@property (nonatomic) CGFloat minScaleFactor;
@property (nonatomic) CGFloat maxScaleFactor;
@property (nonatomic) BOOL autoScales;
@property (nonatomic, readonly) CGFloat scaleFactorForSizeToFit;

@property (nonatomic, readonly) BOOL canGoToFirstPage;
@property (nonatomic, readonly) BOOL canGoToLastPage;
@property (nonatomic, readonly) BOOL canGoToNextPage;
@property (nonatomic, readonly) BOOL canGoToPreviousPage;
@property (nonatomic, readonly) BOOL canGoBack;
@property (nonatomic, readonly) BOOL canGoForward;
@property (nonatomic, readonly) BOOL canZoomIn;
@property (nonatomic, readonly) BOOL canZoomOut;

@property (nonatomic, strong, nullable) PDFSelection *currentSelection;
@property (nonatomic, copy, nullable) NSArray<PDFSelection *> *highlightedSelections;

- (void)goToFirstPage:(nullable id)sender;
- (void)goToLastPage:(nullable id)sender;
- (void)goToNextPage:(nullable id)sender;
- (void)goToPreviousPage:(nullable id)sender;
- (void)goBack:(nullable id)sender;
- (void)goForward:(nullable id)sender;
- (void)goToPage:(PDFPage *)page;
- (void)goToDestination:(PDFDestination *)destination;
- (void)goToSelection:(PDFSelection *)selection;
- (void)goToRect:(PDFRect)rect onPage:(PDFPage *)page;

- (void)zoomIn:(nullable id)sender;
- (void)zoomOut:(nullable id)sender;
- (void)performAction:(PDFAction *)action;

- (void)setCurrentSelection:(nullable PDFSelection *)selection animate:(BOOL)animate;
- (void)clearSelection;
- (void)selectAll:(nullable id)sender;
- (void)copy:(nullable id)sender;
- (void)scrollSelectionToVisible:(nullable id)sender;

- (nullable PDFPage *)pageForPoint:(PDFPoint)point nearest:(BOOL)nearest;
- (PDFPoint)convertPoint:(PDFPoint)point toPage:(PDFPage *)page;
- (PDFRect)convertRect:(PDFRect)rect toPage:(PDFPage *)page;
- (PDFPoint)convertPoint:(PDFPoint)point fromPage:(PDFPage *)page;
- (PDFRect)convertRect:(PDFRect)rect fromPage:(PDFPage *)page;

- (PDFAreaOfInterest)areaOfInterestForPoint:(PDFPoint)cursorLocation;
- (void)layoutDocumentView;

/* Diagnostics for bounded tiled backing-store verification. */
- (NSUInteger)_tileCacheMemoryUsage;
- (NSUInteger)_tileCacheByteLimit;

@end

NS_ASSUME_NONNULL_END
