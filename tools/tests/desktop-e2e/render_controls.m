/* SPDX-License-Identifier: MPL-2.0 */
/* Draws the two control windows for render_review.py with the host's AppKit:
 *   render_controls good|bad <word> <out.png>
 * "good" is a correct editor window. "bad" repeats the MacVim bug (P1-LIVE-64/65):
 * a proportional font in fixed-width cells, drawn too low, last line cut off. */
#import <Cocoa/Cocoa.h>

@interface ControlView : NSView {
@public
    BOOL _bad;
    NSArray<NSString *> *_lines;
}
@end

@implementation ControlView
- (BOOL)isFlipped {
    return YES;
}
- (void)drawRect:(NSRect)rect {
    const CGFloat cellW = 7, cellH = 15;
    [[NSColor whiteColor] set];
    NSRectFill(rect);
    NSFont *font = _bad ? [NSFont fontWithName:@"Helvetica" size:12]
                        : [NSFont fontWithName:@"Menlo-Regular" size:11];
    NSDictionary *attrs =
        @{NSFontAttributeName : font, NSForegroundColorAttributeName : [NSColor blackColor]};
    for (NSUInteger row = 0; row < _lines.count; row++) {
        CGFloat y = 1 + row * cellH + (_bad ? 7 : 0);
        NSString *line = _lines[row];
        if (!_bad) {
            [line drawAtPoint:NSMakePoint(4, y) withAttributes:attrs];
            continue;
        }
        for (NSUInteger col = 0; col < line.length; col++)
            [[line substringWithRange:NSMakeRange(col, 1)] drawAtPoint:NSMakePoint(4 + col * cellW, y)
                                                        withAttributes:attrs];
    }
}
@end

int main(int argc, const char **argv) {
    @autoreleasepool {
        if (argc != 4 || (strcmp(argv[1], "good") != 0 && strcmp(argv[1], "bad") != 0)) {
            fprintf(stderr, "usage: render_controls good|bad <word> <out.png>\n");
            return 2;
        }
        [NSApplication sharedApplication];
        NSRect frame = NSMakeRect(0, 0, 578, 362);
        NSWindow *window =
            [[NSWindow alloc] initWithContentRect:frame
                                        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                                  NSWindowStyleMaskMiniaturizable |
                                                  NSWindowStyleMaskResizable
                                          backing:NSBackingStoreBuffered
                                            defer:NO];
        window.title = @"notes.txt";
        window.appearance = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
        ControlView *view = [[ControlView alloc] initWithFrame:frame];
        view->_bad = strcmp(argv[1], "bad") == 0;
        NSMutableArray *lines = [NSMutableArray
            arrayWithObjects:@"The quick brown fox jumps over the lazy dog.",
                             [NSString stringWithFormat:@"Reference word: %s", argv[2]], nil];
        while (lines.count < 23)
            [lines addObject:@"~"];
        [lines addObject:@"\"notes.txt\" 2 lines, 71 bytes"];
        view->_lines = lines;
        window.contentView = view;

        NSView *chrome = view.superview;
        [chrome layoutSubtreeIfNeeded];
        NSBitmapImageRep *rep = [chrome bitmapImageRepForCachingDisplayInRect:chrome.bounds];
        [chrome cacheDisplayInRect:chrome.bounds toBitmapImageRep:rep];
        NSData *png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        return [png writeToFile:[NSString stringWithUTF8String:argv[3]] atomically:YES] ? 0 : 1;
    }
}
