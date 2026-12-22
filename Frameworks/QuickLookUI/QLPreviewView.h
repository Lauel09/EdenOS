/* SPDX-License-Identifier: MPL-2.0 */
#if !defined(__QUICKLOOKUI_QLPREVIEWVIEW__)
#define __QUICKLOOKUI_QLPREVIEWVIEW__

#import <AppKit/NSView.h>
#import <Foundation/Foundation.h>
#import "QLPreviewPanel.h"

typedef NS_ENUM(NSUInteger, QLPreviewViewStyle) {
    QLPreviewViewStyleNormal = 0,
    QLPreviewViewStyleCompact = 1,
};

__attribute__((visibility("default")))
@interface QLPreviewView : NSView

- (instancetype)initWithFrame:(NSRect)frame style:(QLPreviewViewStyle)style;
- (instancetype)initWithFrame:(NSRect)frame;

@property (retain) id<QLPreviewItem> previewItem;
- (void)refreshPreviewItem;

@property (retain) id displayState;
- (void)close;

@property BOOL shouldCloseWithWindow;
@property BOOL autostarts;

@end

#endif /* __QUICKLOOKUI_QLPREVIEWVIEW__ */
