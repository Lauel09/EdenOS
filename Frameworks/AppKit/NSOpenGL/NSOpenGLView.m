/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSOpenGLView.h>
#import <AppKit/NSOpenGLContext.h>
#import <AppKit/NSOpenGLPixelFormat.h>
#import <AppKit/NSRaise.h>
#import <Foundation/NSKeyedArchiver.h>
#import <objc/runtime.h>

static char kEdenOpenGLViewBestResKey;

@implementation NSOpenGLView

+ (NSOpenGLPixelFormat *)defaultPixelFormat {
        NSOpenGLPixelFormatAttribute attributes[] = {
                0
        };

        return [[[NSOpenGLPixelFormat alloc] initWithAttributes:attributes] autorelease];
}

- (id)initWithFrame:(NSRect)frame pixelFormat:(NSOpenGLPixelFormat *)pixelFormat {
        [super initWithFrame:frame];

        _pixelFormat = [pixelFormat retain];
        _context = nil;

        return self;
}

- (id)initWithFrame:(NSRect)frame {
        [super initWithFrame:frame];

        _pixelFormat = [[[self class] defaultPixelFormat] retain];
        _context = nil;

        return self;
}

- (id)initWithCoder:(NSCoder *)coder {
        [super initWithCoder:coder];

        if ([coder allowsKeyedCoding])
                _pixelFormat = [[coder decodeObjectForKey:@"NSPixelFormat"] retain];
        else
                _pixelFormat = [[[self class] defaultPixelFormat] retain];

        return self;
}

- (void)dealloc {
        [_context clearDrawable];
        [_pixelFormat release];
        [_context release];
        _pixelFormat = nil;
        _context = nil;
        [super dealloc];
}

- (BOOL)wantsBestResolutionOpenGLSurface {
        NSNumber *val = objc_getAssociatedObject(self, &kEdenOpenGLViewBestResKey);
        return (val != nil) ? [val boolValue] : YES;
}

- (void)setWantsBestResolutionOpenGLSurface:(BOOL)flag {
        BOOL normalized = flag ? YES : NO;
        BOOL prev = [self wantsBestResolutionOpenGLSurface];
        objc_setAssociatedObject(self, &kEdenOpenGLViewBestResKey,
                                 [NSNumber numberWithBool:normalized],
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        if (prev != normalized) {
                _needsReshape = YES;
                [self update];
        }
}

- (NSOpenGLPixelFormat *)pixelFormat {
        return _pixelFormat;
}

- (NSOpenGLContext *)openGLContext {
        if (_context == nil) {
                _context = [[NSOpenGLContext alloc] initWithFormat:_pixelFormat shareContext:nil];
                [_context setView:self];
                _needsReshape = YES;
        }

        return _context;
}

- (void) _setWindow:(NSWindow *)window {
        [super _setWindow:window];
        if (window == nil) {
                [_context clearDrawable];
        } else {
                [_context setView:self];
        }
}

- (void)setPixelFormat:(NSOpenGLPixelFormat *)pixelFormat {
        pixelFormat = [pixelFormat retain];
        [_pixelFormat release];
        _pixelFormat = pixelFormat;
}

- (void)setOpenGLContext:(NSOpenGLContext *)context {
        [_context clearDrawable];
        context = [context retain];
        [_context release];
        _context = context;
        [_context setView:self];
        _needsReshape = YES;
}

- (void)update {
        // we don't want to create the context if it doesn't exist
        [_context update];
}

- (void)reshape {
        [self update];
}

- (void)prepareOpenGL {
        // do nothing
}

- (BOOL)isOpaque {
        return YES;
}

-(void)viewDidHide {
        // reflect hidden setting
        [_context setView:self];
}

-(void)viewDidUnhide {
        // reflect hidden setting
        [_context setView:self];
}

- (void)viewDidChangeBackingProperties {
        _needsReshape = YES;
        [self update];
}

- (void)lockFocus {
        [super lockFocus];
        // create if needed
        NSOpenGLContext *context = [self openGLContext];
        void *cglCtx = [context CGLContextObj];
        if (cglCtx == NULL)
                return;

        CGLLockContext(cglCtx);
        [context setView:self];
        [context makeCurrentContext];

        if (_needsReshape) {
                [self reshape];
                _needsReshape = NO;
        }
}

- (void)unlockFocus {
        // Cocoa _does not_ flushBuffer
        // Single buffered contexts need to be updated somehow else
        void *cglCtx = [_context CGLContextObj];
        if (cglCtx != NULL)
                CGLUnlockContext(cglCtx);

        [super unlockFocus];
}

- (void)clearGLContext {
        [_context clearDrawable];
        [_context release];
        _context = nil;
}

- (void)setFrame:(NSRect)frame {
        [super setFrame:frame];
        _needsReshape = YES;
        [self update];
}

- (void)setBounds:(NSRect)bounds {
        [super setBounds:bounds];
        _needsReshape = YES;
        [self update];
}
@end
