/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSWindowTab — per-window tab title, tooltip, icon and accessory state. */
#ifndef EDEN_NS_WINDOW_TAB_H
#define EDEN_NS_WINDOW_TAB_H

#import <Foundation/Foundation.h>

@class NSWindow, NSView, NSImage;

NS_ASSUME_NONNULL_BEGIN

@interface NSWindowTab : NSObject {
    NSString *_title;
    NSAttributedString *_attributedTitle;
    NSString *_toolTip;
    id _image;
    id _accessoryView;
    BOOL _showIcon;
    NSWindow *_window;
}

@property (nullable, copy) NSString *title;
@property (nullable, copy) NSAttributedString *attributedTitle;
@property (nullable, copy) NSString *toolTip;
@property (nullable, strong) id image;
@property (nullable, strong) id accessoryView;
@property BOOL showIcon;
@property (nullable, weak) id window;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_WINDOW_TAB_H */
