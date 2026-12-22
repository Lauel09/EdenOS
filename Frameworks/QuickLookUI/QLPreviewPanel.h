/* SPDX-License-Identifier: MPL-2.0 */
#if !defined(__QUICKLOOKUI_QLPREVIEWPANEL__)
#define __QUICKLOOKUI_QLPREVIEWPANEL__

#import <AppKit/NSApplication.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSPanel.h>
#import <AppKit/NSScreen.h>
#import <AppKit/NSWindow.h>
#import <Foundation/Foundation.h>

@protocol QLPreviewItem <NSObject>
@required
@property (readonly) NSURL *previewItemURL;
@optional
@property (readonly) NSString *previewItemTitle;
@property (readonly) id previewItemDisplayState;
@end

@interface NSURL (QLPreviewConvenienceAdditions) <QLPreviewItem>
@end

@class QLPreviewPanel;

@protocol QLPreviewPanelDataSource
- (NSInteger)numberOfPreviewItemsInPreviewPanel:(QLPreviewPanel *)panel;
- (id<QLPreviewItem>)previewPanel:(QLPreviewPanel *)panel previewItemAtIndex:(NSInteger)index;
@end

@protocol QLPreviewPanelDelegate <NSObject>
@optional
- (BOOL)previewPanel:(QLPreviewPanel *)panel handleEvent:(NSEvent *)event;
- (NSRect)previewPanel:(QLPreviewPanel *)panel
    sourceFrameOnScreenForPreviewItem:(id<QLPreviewItem>)item;
- (id)previewPanel:(QLPreviewPanel *)panel
    transitionImageForPreviewItem:(id<QLPreviewItem>)item
                      contentRect:(NSRect *)contentRect;
@end

@interface NSObject (QLPreviewPanelController)
- (BOOL)acceptsPreviewPanelControl:(QLPreviewPanel *)panel;
- (void)beginPreviewPanelControl:(QLPreviewPanel *)panel;
- (void)endPreviewPanelControl:(QLPreviewPanel *)panel;
@end

__attribute__((visibility("default")))
@interface QLPreviewPanel : NSPanel

+ (QLPreviewPanel *)sharedPreviewPanel;
+ (BOOL)sharedPreviewPanelExists;

@property (readonly) id currentController;
- (void)updateController;

@property (assign) id<QLPreviewPanelDataSource> dataSource;
- (void)reloadData;
- (void)refreshCurrentPreviewItem;

@property NSInteger currentPreviewItemIndex;
@property (readonly) id<QLPreviewItem> currentPreviewItem;
@property (retain) id displayState;
@property (assign) id delegate;

- (BOOL)enterFullScreenMode:(NSScreen *)screen withOptions:(NSDictionary *)options;
- (void)exitFullScreenModeWithOptions:(NSDictionary *)options;
@property (readonly, getter=isInFullScreenMode) BOOL inFullScreenMode;

@end

#endif /* __QUICKLOOKUI_QLPREVIEWPANEL__ */
