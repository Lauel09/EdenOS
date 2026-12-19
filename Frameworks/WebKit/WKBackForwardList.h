/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKBackForwardList_h
#define WKBackForwardList_h

#import <WebKit/WKFoundation.h>

NS_ASSUME_NONNULL_BEGIN

@class WKBackForwardListItem;

WK_EXTERN
@interface WKBackForwardList : NSObject

@property (nullable, nonatomic, readonly, strong) WKBackForwardListItem *currentItem;
@property (nullable, nonatomic, readonly, strong) WKBackForwardListItem *backItem;
@property (nullable, nonatomic, readonly, strong) WKBackForwardListItem *forwardItem;

- (nullable WKBackForwardListItem *)itemAtIndex:(NSInteger)index;

@property (nonatomic, readonly, copy) NSArray *backList;
@property (nonatomic, readonly, copy) NSArray *forwardList;

@end

NS_ASSUME_NONNULL_END

#endif /* WKBackForwardList_h */
