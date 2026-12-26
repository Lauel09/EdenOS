/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSWindowTabGroup — group of windows shown as one tabbed window. */
#ifndef EDEN_NS_WINDOW_TAB_GROUP_H
#define EDEN_NS_WINDOW_TAB_GROUP_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@class NSWindow;

@interface NSWindowTabGroup : NSObject

- (instancetype)initWithTabbingIdentifier:(NSString *)identifier;

@property (copy) NSString *identifier;
@property (readonly, copy) NSArray<NSWindow *> *windows;
@property (nullable, weak) NSWindow *selectedWindow;
@property (getter=isTabBarEnabled) BOOL tabBarEnabled;
@property BOOL shouldShowTabBarWithOneItem;
@property (readonly, getter=isTabBarVisible) BOOL tabBarVisible;
@property (getter=isOverviewVisible) BOOL overviewVisible;
@property BOOL allowsDraggingTabs;
@property BOOL allowsDetachingTabs;

- (void)addWindow:(NSWindow *)window;
- (void)insertWindow:(NSWindow *)window atIndex:(NSInteger)index;
- (void)removeWindow:(NSWindow *)window;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_WINDOW_TAB_GROUP_H */
