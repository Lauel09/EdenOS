/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

// Original - Christopher Lloyd <cjwl@objc.net>
#import <AppKit/NSCustomImageRep.h>
#import <AppKit/NSGraphicsContext.h>
#import <AppKit/NSGraphicsContextFunctions.h>

@implementation NSCustomImageRep

- (instancetype)initWithSize:(NSSize)size
                     flipped:(BOOL)drawingHandlerShouldBeCalledWithFlippedContext
              drawingHandler:(BOOL (^)(NSRect dstRect))drawingHandler {
    self = [super init];
    if (self != nil) {
        [self setSize:size];
        _flipped = drawingHandlerShouldBeCalledWithFlippedContext;
        _drawingHandler = [drawingHandler copy];
    }
    return self;
}

- (BOOL (^)(NSRect))drawingHandler {
    return _drawingHandler;
}

- (id)initWithDrawSelector:(SEL)selector delegate:delegate {
    self = [super init];
    if (self != nil) {
        _drawSelector = selector;
        _delegate = delegate;
    }
    return self;
}

- (void)dealloc {
    [_drawingHandler release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    NSCustomImageRep *copy = [super copyWithZone:zone];
    if (copy != nil) {
        copy->_drawingHandler = [_drawingHandler copy];
    }
    return copy;
}

- (SEL)drawSelector {
    return _drawSelector;
}

- (id)delegate {
    return _delegate;
}

- (BOOL)drawInRect:(NSRect)rect {
    if (_drawingHandler != NULL) {
        NSGraphicsContext *curCtx = [NSGraphicsContext currentContext];
        CGContextRef cgCtx = curCtx ? [curCtx graphicsPort] : NULL;
        BOOL curFlipped = curCtx ? [curCtx isFlipped] : NO;
        BOOL needFlip = (_flipped != curFlipped);
        BOOL result = NO;

        [NSGraphicsContext saveGraphicsState];
        if (cgCtx != NULL) {
            CGContextSaveGState(cgCtx);
            if (needFlip) {
                CGContextTranslateCTM(cgCtx, 0.0, rect.origin.y * 2.0 + rect.size.height);
                CGContextScaleCTM(cgCtx, 1.0, -1.0);
                NSGraphicsContext *handlerCtx =
                    [NSGraphicsContext graphicsContextWithGraphicsPort:cgCtx flipped:_flipped];
                if (handlerCtx != nil) {
                    [NSGraphicsContext setCurrentContext:handlerCtx];
                }
            }
        }
        result = _drawingHandler(rect);
        if (cgCtx != NULL) {
            CGContextRestoreGState(cgCtx);
        }
        [NSGraphicsContext restoreGraphicsState];
        return result;
    }
    return [super drawInRect:rect];
}

- (BOOL)draw {
    if (_drawingHandler != NULL) {
        NSSize sz = [self size];
        return [self drawInRect:NSMakeRect(0.0, 0.0, sz.width, sz.height)];
    }
    if (_delegate != nil && _drawSelector != NULL) {
        [_delegate performSelector:_drawSelector withObject:self];
        return YES;
    }
    return NO;
}

@end
