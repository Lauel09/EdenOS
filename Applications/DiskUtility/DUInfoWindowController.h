/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Cocoa/Cocoa.h>

@class DUDiskItem;

@interface DUInfoWindowController : NSWindowController <NSTableViewDataSource, NSTableViewDelegate>

- (void)updateWithDiskItem:(DUDiskItem *)item;

@end
