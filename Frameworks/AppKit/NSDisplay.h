/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
   Copyright (C) 2022-2024 Zoe Knox <zoe@ravynsoft.com>

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE. */

#import <Foundation/Foundation.h>
#import <AppKit/NSFont.h>

@class NSEvent, NSColor, NSPasteboard, NSDraggingManager, NSPrintInfo, NSView, NSWindow, NSSavePanel, NSOpenPanel, CGWindow;

@interface NSDisplay : NSObject {
    NSMutableArray *_eventQueue;
    NSMutableArray *_screens;
    uint32_t _depth;
    NSPoint pointerPos;
    NSDraggingManager *_draggingManager;
}

+ (NSDisplay *)currentDisplay;

/* YES once the display connection is live.  NSDisplay's -init fetches the
 * screen geometry synchronously from WindowServer (CGMainDisplayID et al.),
 * so the display is ready as soon as -init returns. */
- (BOOL)isReady;

- (NSArray *)screens;
- (uint32_t)depth;

- (NSPasteboard *)pasteboardWithName:(NSString *)name;

- (NSDraggingManager *)draggingManager;

- (NSColor *)colorWithName:(NSString *)colorName;
- (void)_addSystemColor:(NSColor *)result forName:(NSString *)colorName;

- (NSTimeInterval)textCaretBlinkInterval;
- (float)doubleClickInterval;

- (void)hideCursor;
- (void)unhideCursor;

- (id)cursorWithName:(NSString *)name;
- (void)setCursor:(id)cursor;

- (NSEvent *)nextEventMatchingMask:(NSUInteger)mask untilDate:(NSDate *)untilDate inMode:(NSString *)mode dequeue:(BOOL)dequeue;

- (void)discardEventsMatchingMask:(NSUInteger)mask beforeEvent:(NSEvent *)event;

- (void)postEvent:(NSEvent *)event atStart:(BOOL)atStart;

- (BOOL)containsAndRemovePeriodicEvents;

- (unsigned)modifierForDefault:(NSString *)key:(unsigned)standard;

- (void)beep;

- (NSSet *)allFontFamilyNames;
- (NSArray *)fontTypefacesForFamilyName:(NSString *)name;

/* Font enumeration is CoreText data, not display data: these class methods
 * work without a WindowServer (offscreen rendering, CLI tools). */
+ (NSSet *)fontFamilyNames;
+ (NSArray *)fontTypefacesForFamilyName:(NSString *)name;

- (float)scrollerWidth;

- (NSInteger)runModalPageLayoutWithPrintInfo:(NSPrintInfo *)printInfo;
- (NSInteger)runModalPrintPanelWithPrintInfoDictionary:(NSMutableDictionary *)attributes;

- (CGContextRef)graphicsPortForPrintOperationWithView:(NSView *)view printInfo:(NSPrintInfo *)printInfo pageRange:(NSRange)pageRange;

- (NSInteger)savePanel:(NSSavePanel *)savePanel runModalForDirectory:(NSString *)directory file:(NSString *)file;
- (NSInteger)openPanel:(NSOpenPanel *)openPanel runModalForDirectory:(NSString *)directory file:(NSString *)file types:(NSArray *)types;

- (void)beginSheetForSavePanel:(NSSavePanel *)savePanel modalForWindow:(NSWindow *)window modalDelegate:(id)delegate didEndSelector:(SEL)selector contextInfo:(void *)info;
- (void)beginSheetForOpenPanel:(NSOpenPanel *)openPanel modalForWindow:(NSWindow *)window modalDelegate:(id)delegate didEndSelector:(SEL)selector contextInfo:(void *)info;

- (NSPoint)mouseLocation;
- (NSUInteger)currentModifierFlags;

@end
