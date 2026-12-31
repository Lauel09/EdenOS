/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <math.h>
#import <AppKit/NSCachedImageRep.h>
@interface NSWindow (EdenCachedImagePrivate)
- (void)addEntriesToDeviceDictionary:(NSDictionary *)entries;
@end

#import <AppKit/NSGraphicsContextFunctions.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSGraphicsContext.h>
#import <CoreGraphics/CGWindow.h>
#import <AppKit/NSWindow-Private.h>

static void _ensureCachedWindowContextScale(NSWindow *window) {
   if (window == nil)
      return;
   if (([window styleMask] & NSAppKitPrivateWindow) == 0 && [window isVisible])
      return;

   CGFloat scale = [window backingScaleFactor];
   if (scale <= 1.0)
      return;

   NSGraphicsContext *prevContext = [NSGraphicsContext currentContext];
   CGContextRef ctx = [window cgContext];
   if ([NSGraphicsContext currentContext] != prevContext)
      [NSGraphicsContext setCurrentContext:prevContext];
   if (ctx == NULL)
      return;

   NSSize frameSize = [window frame].size;
   if (frameSize.width <= 0.0 || frameSize.height <= 0.0)
      return;

   size_t pixW = CGBitmapContextGetWidth(ctx);
   size_t pixH = CGBitmapContextGetHeight(ctx);
   CGFloat actualScaleX = (CGFloat)pixW / frameSize.width;
   CGFloat actualScaleY = (CGFloat)pixH / frameSize.height;
   if (actualScaleX < 1.25 || actualScaleY < 1.25)
      return;

   CGAffineTransform ctm = CGContextGetCTM(ctx);
   if (fabs(ctm.a - 1.0) < 0.01 && fabs(ctm.d - 1.0) < 0.01 &&
       fabs(ctm.b) < 0.01 && fabs(ctm.c) < 0.01) {
      CGContextScaleCTM(ctx, scale, scale);
   }
}

@implementation NSCachedImageRep

-(id)initWithWindow:(NSWindow *)window rect:(NSRect)rect {
   _size=rect.size;
   _window=[window retain];
   _origin=rect.origin;

// this is a little broken, the windows get resized to larger size when on-screen
	if([[NSUserDefaults standardUserDefaults] boolForKey:@"NSShowAllWindows"])
    [_window orderFront:nil];
   _ensureCachedWindowContextScale(_window);
   return self;
}

-(id)initWithSize:(NSSize)size depth:(NSWindowDepth)windowDepth separate:(BOOL)separateWindow alpha:(BOOL)hasAlpha {
// FIXME: Implement shared caches, but also update NSImage to handle caching in them

	int styleMask = NSBorderlessWindowMask;
	if([[NSUserDefaults standardUserDefaults] boolForKey:@"NSShowAllWindows"] == NO) {
		styleMask |= NSAppKitPrivateWindow;
	}
	NSWindow *window=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,size.width,size.height) styleMask:styleMask backing:NSBackingStoreBuffered defer:NO];

   NSDictionary *entries=[NSDictionary dictionaryWithObject:@"Onyx" forKey:@"CGContext"];
   
   [window addEntriesToDeviceDictionary:entries];
   
   [self initWithWindow:window rect:NSMakeRect(0,0,size.width,size.height)];
   
   [window release];
   
   return self;
}

-(void)dealloc {
   [_window release];
   [super dealloc];
}

-(NSWindow *)window {
   _ensureCachedWindowContextScale(_window);
   return _window;
}

-(NSRect)rect {
   return NSMakeRect(_origin.x,_origin.y,_size.width,_size.height);
}

-(BOOL)drawAtPoint:(NSPoint)point {
   return [self drawInRect:NSMakeRect(point.x, point.y, _size.width, _size.height)];
}

-(BOOL)drawInRect:(NSRect)rect {
   if (_window == nil)
      return NO;
   CGContextRef srcPort = [[_window graphicsContext] graphicsPort];
   if (srcPort == NULL)
      return NO;
   CGImageRef imageRef = CGBitmapContextCreateImage(srcPort);
   if (imageRef == NULL)
      return NO;

   CGContextDrawImage(NSCurrentGraphicsPort(), rect, imageRef);

   CGImageRelease(imageRef);

   return YES;
}

- (BOOL)draw
{
	return [self drawInRect:[self rect]];
}
@end
