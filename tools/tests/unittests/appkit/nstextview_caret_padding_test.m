/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#import <Cocoa/Cocoa.h>
#include <math.h>
#include <stdio.h>

@interface NSTextView (EdenCaretProbe)
- (NSRect)_viewRectForCharacterRange:(NSRange)range;
@end

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(80, 80, 320, 120)
                                                    styleMask:NSWindowStyleMaskTitled
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        NSTextView *tv = [[NSTextView alloc] initWithFrame:NSMakeRect(10, 40, 260, 24)];
        tv.font = [NSFont systemFontOfSize:12.0];
        tv.string = @"Pulse";
        [win.contentView addSubview:tv];
        [win orderFrontRegardless];
        [tv setSelectedRange:NSMakeRange(5, 0)];

        NSLayoutManager *lm = tv.layoutManager;
        [lm ensureLayoutForTextContainer:tv.textContainer];
        NSRect used = [lm lineFragmentUsedRectForGlyphAtIndex:4 effectiveRange:NULL];
        CGFloat pad = tv.textContainer.lineFragmentPadding;
        CGFloat expectedX = NSMaxX(used) - pad + tv.textContainerOrigin.x;

        CGFloat caretX = expectedX;
        if ([tv respondsToSelector:@selector(_viewRectForCharacterRange:)]) {
            caretX = [tv _viewRectForCharacterRange:NSMakeRange(5, 0)].origin.x;
        } else {
            NSRect r = [lm boundingRectForGlyphRange:NSMakeRange(0, 5) inTextContainer:tv.textContainer];
            caretX = NSMaxX(r) + tv.textContainerOrigin.x;
        }

        if (fabs(caretX - expectedX) > 2.0) {
            fprintf(stderr, "FAIL: caretX=%.2f expected=%.2f (usedMaxX=%.2f pad=%.2f)\n",
                    caretX, expectedX, NSMaxX(used), pad);
            return 1;
        }
        printf("PASS: NSTextView end-of-line caret excludes trailing lineFragmentPadding (caretX=%.1f)\n", caretX);
        return 0;
    }
}
