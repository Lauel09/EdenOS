/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextAttachmentViewProvider storage and hooks. */
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface NSTextAttachmentViewProvider (OraclePrivate)
- (void)setLocation:(id<NSTextLocation>)location;
@end

@interface OracleLocation : NSObject <NSTextLocation>
@property NSInteger value;
@end

@implementation OracleLocation
- (NSComparisonResult)compare:(id<NSTextLocation>)location {
    NSInteger other = [(OracleLocation *)location value];
    if (_value < other)
        return NSOrderedAscending;
    if (_value > other)
        return NSOrderedDescending;
    return NSOrderedSame;
}
- (BOOL)isEqual:(id)object {
    return
        [object isKindOfClass:[OracleLocation class]] && [(OracleLocation *)object value] == _value;
}
- (NSUInteger)hash {
    return (NSUInteger)_value;
}
@end

@interface OracleProvider : NSTextAttachmentViewProvider
@property BOOL loaded;
@end

@implementation OracleProvider
- (void)loadView {
    self.loaded = YES;
    self.view = [[NSView alloc] initWithFrame:CGRectZero];
}
@end

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSTextAttachment *attachment = [[NSTextAttachment alloc] init];
        OracleLocation *location = [[OracleLocation alloc] init];
        location.value = 4;

        NSTextAttachmentViewProvider *provider =
            [[NSTextAttachmentViewProvider alloc] initWithTextAttachment:attachment
                                                              parentView:nil
                                                       textLayoutManager:nil
                                                                location:location];
        check(provider.textAttachment == attachment, "text_attachment_stored");
        check(provider.textLayoutManager == nil, "text_layout_manager_nil");
        check(provider.location == location, "location_stored");
        check(provider.view == nil, "view_default_nil");
        check(!provider.tracksTextAttachmentViewBounds, "tracks_bounds_default_no");

        [provider loadView];
        check(provider.view == nil, "base_load_view_leaves_view_nil");

        CGRect bounds = [provider attachmentBoundsForAttributes:@{}
                                                       location:location
                                                  textContainer:nil
                                           proposedLineFragment:CGRectMake(0, 0, 100, 20)
                                                       position:CGPointZero];
        check(CGRectEqualToRect(bounds, CGRectZero), "base_attachment_bounds_zero");

        provider.tracksTextAttachmentViewBounds = YES;
        check(provider.tracksTextAttachmentViewBounds, "tracks_bounds_set");
        NSView *view = [[NSView alloc] initWithFrame:CGRectZero];
        provider.view = view;
        check(provider.view == view, "view_set");

        OracleLocation *location2 = [[OracleLocation alloc] init];
        location2.value = 9;
        [provider setLocation:location2];
        check(provider.location == location2, "location_set");

        OracleProvider *subclass = [[OracleProvider alloc] initWithTextAttachment:attachment
                                                                       parentView:nil
                                                                textLayoutManager:nil
                                                                         location:location];
        [subclass loadView];
        check(subclass.loaded && subclass.view != nil, "subclass_load_view_creates_view");
    }
    printf("SUMMARY appkit_nstextattachmentviewprovider_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
