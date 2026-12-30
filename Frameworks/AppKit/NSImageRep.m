/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSImageRep.h>
#import <AppKit/NSBitmapImageRep.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSPDFImageRep.h>
#import <AppKit/NSPasteboard.h>
#import <AppKit/NSGraphicsContextFunctions.h>
#import <AppKit/NSRaise.h>
#import <objc/runtime.h>
#include <string.h>

NSString *const NSImageHintInterpolation = @"NSImageHintInterpolation";
NSString *const NSImageFrameCount = @"NSImageFrameCount";
NSString *const NSImageCurrentFrame = @"NSImageCurrentFrame";
NSString *const NSImageCurrentFrameDuration = @"NSImageCurrentFrameDuration";

NSString *const NSImageNameAddTemplate = @"NSAddTemplate";
NSString *const NSImageNameRemoveTemplate = @"NSRemoveTemplate";
NSString *const NSImageNameLockLockedTemplate = @"NSLockLockedTemplate";
NSString *const NSImageNameLockUnlockedTemplate = @"NSLockUnlockedTemplate";
NSString *const NSImageNameMenuOnStateTemplate = @"NSMenuOnStateTemplate";
NSString *const NSImageNameFollowLinkFreestandingTemplate = @"NSFollowLinkFreestandingTemplate";

@implementation NSImageRep

static NSMutableArray *_registeredClasses=nil;

+(void)initialize {
   if(self==[NSImageRep class]){
    _registeredClasses=[NSMutableArray new];
    [_registeredClasses addObject:[NSBitmapImageRep class]];
    [_registeredClasses addObject:[NSPDFImageRep class]];
	   
   }
}

+(NSArray *)registeredImageRepClasses {
   return _registeredClasses;
}

+(void)registerImageRepClass:(Class)class {
   [_registeredClasses addObject:class];
}

+(void)unregisterImageRepClass:(Class)class {
   [_registeredClasses removeObjectIdenticalTo:class];
}

+(NSArray *)imageFileTypes {
   NSMutableSet *result=[NSMutableSet set];
   int           i,count=[_registeredClasses count];
   
   for(i=0;i<count;i++){
    Class cls=[_registeredClasses objectAtIndex:i];
    
    [result addObjectsFromArray:[cls imageUnfilteredFileTypes]];
   }
   
   return [result allObjects];
}

+(NSArray *)imageUnfilteredFileTypes {
   return [NSArray array];
}

+(NSArray *)imagePasteboardTypes {
   NSMutableSet *result=[NSMutableSet set];
   int           i,count=[_registeredClasses count];
   
   for(i=0;i<count;i++){
    Class cls=[_registeredClasses objectAtIndex:i];
    
    [result addObjectsFromArray:[cls imageUnfilteredPasteboardTypes]];
   }
   
   return [result allObjects];
}

+(NSArray *)imageUnfilteredPasteboardTypes {
   return [NSArray array];
}

+(BOOL)canInitWithData:(NSData *)data {
   return NO;
}

+(BOOL)canInitWithPasteboard:(NSPasteboard *)pasteboard {
   NSString *available=[pasteboard availableTypeFromArray:[self imageUnfilteredPasteboardTypes]];
   
   return (available!=nil)?YES:NO;
}

+(Class)imageRepClassForData:(NSData *)data {
   int count=[_registeredClasses count];
   
   while(--count>=0){
    Class check=[_registeredClasses objectAtIndex:count];
    
    if([check canInitWithData:data])
     return check;
   }
   
   return nil;
}

+(Class)imageRepClassForFileType:(NSString *)type {
   int count=[_registeredClasses count];
   
   while(--count>=0){
    Class    checkClass=[_registeredClasses objectAtIndex:count];
    NSArray *types=[checkClass imageUnfilteredFileTypes];
    
    for(NSString *checkType in types)
     if([checkType caseInsensitiveCompare:type]==NSOrderedSame)
      return checkClass;
   }
   
   return nil;
}

+(Class)imageRepClassForPasteboardType:(NSString *)type {
   int count=[_registeredClasses count];
   
   while(--count>=0){
    Class    checkClass=[_registeredClasses objectAtIndex:count];
    NSArray *types=[checkClass imageUnfilteredPasteboardTypes];
    
    if([types containsObject:type])
     return checkClass;
   }
   
   return nil;
}

+(NSArray *)imageRepsWithContentsOfFile:(NSString *)path {
	// Try to guess which class to use from the path extension
   NSString *type=[path pathExtension];
   Class     class=[self imageRepClassForFileType:type];
	if (class == nil) {
		// Else use the content of the file to guess the class to use
		NSData *data=[NSData dataWithContentsOfFile:path];
		
		if(data==nil) {
			return nil;
		}
		
		if(self==[NSImageRep class]){    
			class=[self imageRepClassForData:data];
		}
		return [class imageRepsWithData:data];
	}
   return [class imageRepsWithContentsOfFile:path];
}

+(NSArray *)imageRepsWithContentsOfURL:(NSURL *)url {
   Class   class=self;
   NSData *data=[NSData dataWithContentsOfURL:url];
   
   if(data==nil)
    return nil;

   if(self==[NSImageRep class]){    
    if((class=[self imageRepClassForData:data])==nil)
     return nil;
   }
   
   return [class imageRepsWithData:data];
}

+(NSArray *)imageRepsWithPasteboard:(NSPasteboard *)pasteboard {
   NSArray *imageTypes=[self imagePasteboardTypes];
   NSArray *pbTypes=[pasteboard types];
   
   for(NSString *check in pbTypes){
    if([imageTypes containsObject:check]){
     NSData *data=[pasteboard dataForType:check];
     Class   class;
     
     if((class=[self imageRepClassForData:data])!=nil){
      NSArray *result;
     
      if((result=[class imageRepsWithData:data])!=nil)
       return result;
     }
    }
   }
   
   return nil;
}

+(id)imageRepWithContentsOfFile:(NSString *)path {
   Class   class=self;
   NSData *data=[NSData dataWithContentsOfFile:path];
   
   if(data==nil)
    return nil;
    
   if(self==[NSImageRep class]){
    NSString *type=[path pathExtension];

    if((class=[self imageRepClassForFileType:type])==nil)
     return nil;
   }

   return [class imageRepWithData:data];
}

+(id)imageRepWithContentsOfURL:(NSURL *)url {
   Class   class=self;
   NSData *data=[NSData dataWithContentsOfURL:url];
   
   if(data==nil)
    return nil;

   if(self==[NSImageRep class]){    
    if((class=[self imageRepClassForData:data])==nil)
     return nil;
   }
   
   return [class imageRepWithData:data];
}

+(id)imageRepWithPasteboard:(NSPasteboard *)pasteboard {
   NSArray *imageTypes=[self imagePasteboardTypes];
   NSArray *pbTypes=[pasteboard types];
   
   for(NSString *check in pbTypes){
    if([imageTypes containsObject:check]){
     NSData *data=[pasteboard dataForType:check];
     Class   class;
     
     if((class=[self imageRepClassForData:data])!=nil){
      NSArray *result;
     
      if((result=[class imageRepWithData:data])!=nil)
       return result;
     }
    }
   }
   
   return nil;
}

-(id)copyWithZone:(NSZone *)zone {
   NSImageRep *result=NSCopyObject(self,0,zone);
   result->_colorSpaceName=[_colorSpaceName copy];
   return result;
}

-(NSSize)size {
   return _size;
}

-(NSInteger)pixelsWide {
   return _pixelsWide;
}

-(NSInteger)pixelsHigh {
   return _pixelsHigh;
}

-(BOOL)isOpaque {
   return _isOpaque;
}

-(BOOL)hasAlpha {
   return _hasAlpha;
}

-(NSString *)colorSpaceName {
   return _colorSpaceName;
}

-(NSInteger)bitsPerSample {
   return _bitsPerSample;
}

-(void)setSize:(NSSize)value {
   _size=value;
}

-(void)setPixelsWide:(NSInteger)value {
   _pixelsWide=value;
}

-(void)setPixelsHigh:(NSInteger)value {
   _pixelsHigh=value;
}

-(void)setOpaque:(BOOL)value {
   _isOpaque=value;
}

-(void)setAlpha:(BOOL)value {
   _hasAlpha=value;
}

-(void)setColorSpaceName:(NSString *)value {
   value=[value copy];
   [_colorSpaceName release];
   _colorSpaceName=value;
}

-(void)setBitsPerSample:(NSInteger)value {
   _bitsPerSample=value;
}

-(BOOL)draw {
// do nothing
   return YES;
}

-(BOOL)drawAtPoint:(NSPoint)point {
   CGContextRef context=NSCurrentGraphicsPort();
   BOOL         result;
   
   CGContextSaveGState(context);
   CGContextTranslateCTM(context,point.x,point.y);
   result=[self draw];
   CGContextRestoreGState(context);
   
   return result;
}

-(BOOL)drawInRect:(NSRect)rect {
   CGContextRef context=NSCurrentGraphicsPort();
   NSSize       size=[self size];
   BOOL         result;
   
   CGContextSaveGState(context);
   CGContextTranslateCTM(context,rect.origin.x,rect.origin.y);
   CGContextScaleCTM(context,rect.size.width/size.width,rect.size.height/size.height);
   result=[self draw];
   CGContextRestoreGState(context);
   
   return result;
}

-(NSString *)description {
    return [NSString stringWithFormat:@"<%@[0x%lx] size: { %f, %f } colorSpace: %@ (%ldx%ld @ %ld bps) alpha: %@ opaque: %@>", 
        [self class], (unsigned long)self, _size.width, _size.height, _colorSpaceName, (long)_pixelsWide, (long)_pixelsHigh, (long)_bitsPerSample,
        _hasAlpha ? @"YES" : @"NO", _isOpaque ? @"YES" : @"NO"];
}

@end

static const char kEdenAnimatedImageSourceKey = 0;

static NSArray *_EdenParseGIFFrameDurations(NSData *data) {
    if (data == nil || [data length] < 14)
        return nil;
    const unsigned char *p = (const unsigned char *)[data bytes];
    NSUInteger len = [data length];
    if (!(p[0] == 'G' && p[1] == 'I' && p[2] == 'F' && p[3] == '8' &&
          (p[4] == '7' || p[4] == '9') && p[5] == 'a'))
        return nil;

    NSUInteger pos = 13;
    unsigned char packed = p[10];
    if (packed & 0x80) {
        NSUInteger gctSize = 3U * (1U << ((packed & 0x07) + 1));
        if (pos + gctSize > len)
            return nil;
        pos += gctSize;
    }

    NSMutableArray *durations = [NSMutableArray array];
    double pendingDelay = 0.1;

    while (pos < len) {
        unsigned char intro = p[pos++];
        if (intro == 0x3B) {
            break;
        } else if (intro == 0x21) {
            if (pos >= len)
                break;
            unsigned char label = p[pos++];
            if (label == 0xF9 && pos + 5 <= len && p[pos] == 4) {
                unsigned int cs = (unsigned int)p[pos + 2] | ((unsigned int)p[pos + 3] << 8);
                pendingDelay = (cs < 2) ? 0.1 : ((double)cs / 100.0);
                pos += 5;
                if (pos < len && p[pos] == 0)
                    pos++;
            } else {
                while (pos < len) {
                    unsigned char subLen = p[pos++];
                    if (subLen == 0)
                        break;
                    if (pos + subLen > len) {
                        pos = len;
                        break;
                    }
                    pos += subLen;
                }
            }
        } else if (intro == 0x2C) {
            if (pos + 9 > len)
                break;
            unsigned char lctPacked = p[pos + 8];
            pos += 9;
            if (lctPacked & 0x80) {
                NSUInteger lctSize = 3U * (1U << ((lctPacked & 0x07) + 1));
                if (pos + lctSize > len)
                    break;
                pos += lctSize;
            }
            if (pos >= len)
                break;
            pos++; /* LZW minimum code size */
            while (pos < len) {
                unsigned char subLen = p[pos++];
                if (subLen == 0)
                    break;
                if (pos + subLen > len) {
                    pos = len;
                    break;
                }
                pos += subLen;
            }
            [durations addObject:[NSNumber numberWithDouble:pendingDelay]];
            pendingDelay = 0.1;
        } else {
            break;
        }
    }

    return durations;
}

@interface _EdenAnimatedImageSource : NSObject {
@public
    CGImageSourceRef _source;
    size_t _frameCount;
    NSArray *_frameDurations;
}
- (id)initWithSource:(CGImageSourceRef)source count:(size_t)count durations:(NSArray *)durations;
- (double)durationForFrame:(size_t)index;
@end

@implementation _EdenAnimatedImageSource

- (id)initWithSource:(CGImageSourceRef)source count:(size_t)count durations:(NSArray *)durations {
    self = [super init];
    if (self != nil) {
        CFRetain(source);
        _source = source;
        _frameCount = count;
        _frameDurations = [durations copy];
    }
    return self;
}

- (void)dealloc {
    if (_source != NULL)
        CFRelease(_source);
    [_frameDurations release];
    [super dealloc];
}

- (double)durationForFrame:(size_t)index {
    if (_frameDurations != nil && index < [_frameDurations count]) {
        double d = [[_frameDurations objectAtIndex:index] doubleValue];
        return (d > 0.0) ? d : 0.1;
    }
    return 0.1;
}

@end

@implementation NSBitmapImageRep (_EdenAnimatedGIFFrames)

static void _EdenBitmapCopyCGImagePixels(NSBitmapImageRep *rep, CGImageRef cgImage) {
    if (rep == nil || cgImage == NULL)
        return;
    size_t w = CGImageGetWidth(cgImage);
    size_t h = CGImageGetHeight(cgImage);
    if ((int)w != [rep pixelsWide] || (int)h != [rep pixelsHigh])
        return;
    unsigned char *dst = [rep bitmapData];
    if (dst == NULL)
        return;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    if (cs == NULL)
        return;
    memset(dst, 0, (size_t)[rep bytesPerRow] * h);
    CGContextRef ctx = CGBitmapContextCreate(
        dst, w, h, 8, (size_t)[rep bytesPerRow], cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    if (ctx != NULL) {
        CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), cgImage);
        CGContextRelease(ctx);
    }
    CGColorSpaceRelease(cs);
}

- (id)_eden_initWithData:(NSData *)data {
    self = [self _eden_initWithData:data];
    if (self == nil || data == nil)
        return self;

    CGImageSourceRef src = CGImageSourceCreateWithData((CFDataRef)data, NULL);
    if (src != NULL) {
        size_t count = CGImageSourceGetCount(src);
        if (count > 1) {
            NSArray *durations = _EdenParseGIFFrameDurations(data);
            _EdenAnimatedImageSource *holder = [[_EdenAnimatedImageSource alloc]
                initWithSource:src count:count durations:durations];
            objc_setAssociatedObject(self, &kEdenAnimatedImageSourceKey, holder, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
            [_properties setObject:[NSNumber numberWithUnsignedInteger:(NSUInteger)count] forKey:NSImageFrameCount];
            [_properties setObject:[NSNumber numberWithUnsignedInteger:0] forKey:NSImageCurrentFrame];
            [_properties setObject:[NSNumber numberWithDouble:[holder durationForFrame:0]] forKey:NSImageCurrentFrameDuration];
            [holder release];
        }
        CFRelease(src);
    }
    return self;
}

- (void)_eden_setProperty:(NSString *)property withValue:(id)value {
    [self _eden_setProperty:property withValue:value];
    if (property == nil || ![property isEqualToString:NSImageCurrentFrame] || value == nil)
        return;

    _EdenAnimatedImageSource *holder = objc_getAssociatedObject(self, &kEdenAnimatedImageSourceKey);
    if (holder == nil || holder->_source == NULL || holder->_frameCount == 0)
        return;

    NSInteger requested = [value integerValue];
    if (requested < 0)
        requested = 0;
    if ((size_t)requested >= holder->_frameCount)
        requested = (NSInteger)(holder->_frameCount - 1);

    size_t idx = (size_t)requested;
    [_properties setObject:[NSNumber numberWithUnsignedInteger:(NSUInteger)idx] forKey:NSImageCurrentFrame];
    [_properties setObject:[NSNumber numberWithDouble:[holder durationForFrame:idx]] forKey:NSImageCurrentFrameDuration];

    CGImageRef frameImg = CGImageSourceCreateImageAtIndex(holder->_source, idx, NULL);
    if (frameImg != NULL) {
        _EdenBitmapCopyCGImagePixels(self, frameImg);
        if (_cgImage != NULL)
            CGImageRelease(_cgImage);
        _cgImage = frameImg;
    }
}

@end

static void _EdenPlotPixel(unsigned char *buf, int w, int h, int x, int y) {
    if (x < 0 || y < 0 || x >= w || y >= h)
        return;
    size_t off = ((size_t)y * (size_t)w + (size_t)x) * 4;
    buf[off + 0] = 0;
    buf[off + 1] = 0;
    buf[off + 2] = 0;
    buf[off + 3] = 255;
}

static void _EdenFillRect(unsigned char *buf, int w, int h, int rx, int ry, int rw, int rh) {
    for (int y = ry; y < ry + rh; y++) {
        for (int x = rx; x < rx + rw; x++) {
            _EdenPlotPixel(buf, w, h, x, y);
        }
    }
}

static NSImage *_EdenCreateTemplateImage(NSString *name) {
    int w = 18, h = 18;
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc]
        initWithBitmapDataPlanes:NULL
                      pixelsWide:w
                      pixelsHigh:h
                   bitsPerSample:8
                 samplesPerPixel:4
                        hasAlpha:YES
                        isPlanar:NO
                  colorSpaceName:NSCalibratedRGBColorSpace
                     bytesPerRow:w * 4
                    bitsPerPixel:32];
    if (rep == nil)
        return nil;

    unsigned char *buf = [rep bitmapData];
    memset(buf, 0, (size_t)w * (size_t)h * 4);

    if ([name isEqualToString:NSImageNameAddTemplate]) {
        _EdenFillRect(buf, w, h, 8, 3, 2, 12);
        _EdenFillRect(buf, w, h, 3, 8, 12, 2);
    } else if ([name isEqualToString:NSImageNameRemoveTemplate]) {
        _EdenFillRect(buf, w, h, 3, 8, 12, 2);
    } else if ([name isEqualToString:NSImageNameLockLockedTemplate]) {
        _EdenFillRect(buf, w, h, 4, 8, 10, 7);
        _EdenFillRect(buf, w, h, 6, 3, 2, 5);
        _EdenFillRect(buf, w, h, 10, 3, 2, 5);
        _EdenFillRect(buf, w, h, 6, 3, 6, 2);
    } else if ([name isEqualToString:NSImageNameLockUnlockedTemplate]) {
        _EdenFillRect(buf, w, h, 4, 8, 10, 7);
        _EdenFillRect(buf, w, h, 6, 3, 2, 5);
        _EdenFillRect(buf, w, h, 6, 3, 6, 2);
    } else if ([name isEqualToString:NSImageNameMenuOnStateTemplate]) {
        for (int i = 0; i < 4; i++)
            _EdenFillRect(buf, w, h, 3 + i, 9 + i, 2, 2);
        for (int i = 0; i < 8; i++)
            _EdenFillRect(buf, w, h, 6 + i, 12 - i, 2, 2);
    } else if ([name isEqualToString:NSImageNameFollowLinkFreestandingTemplate]) {
        _EdenFillRect(buf, w, h, 4, 8, 9, 2);
        for (int i = 0; i < 4; i++) {
            _EdenFillRect(buf, w, h, 9 + i, 5 + i, 2, 2);
            _EdenFillRect(buf, w, h, 9 + i, 11 - i, 2, 2);
        }
    } else {
        [rep release];
        return nil;
    }

    NSImage *img = [[NSImage alloc] initWithSize:NSMakeSize(w, h)];
    [img addRepresentation:rep];
    [rep release];
    [img setTemplate:YES];
    [img setName:name];
    return [img autorelease];
}

@implementation NSImage (_EdenTemplateImages)

+ (NSImage *)_eden_imageNamed:(NSString *)name {
    NSImage *img = [self _eden_imageNamed:name];
    if (img != nil || name == nil)
        return img;
    if ([name isEqualToString:NSImageNameAddTemplate] ||
        [name isEqualToString:NSImageNameRemoveTemplate] ||
        [name isEqualToString:NSImageNameLockLockedTemplate] ||
        [name isEqualToString:NSImageNameLockUnlockedTemplate] ||
        [name isEqualToString:NSImageNameMenuOnStateTemplate] ||
        [name isEqualToString:NSImageNameFollowLinkFreestandingTemplate]) {
        return _EdenCreateTemplateImage(name);
    }
    return nil;
}

@end

static void _EdenInstallImageRepHooks(void) {
    Method origInit = class_getInstanceMethod([NSBitmapImageRep class], @selector(initWithData:));
    Method hookInit = class_getInstanceMethod([NSBitmapImageRep class], @selector(_eden_initWithData:));
    if (origInit != NULL && hookInit != NULL)
        method_exchangeImplementations(origInit, hookInit);

    Method origSetProp = class_getInstanceMethod([NSBitmapImageRep class], @selector(setProperty:withValue:));
    Method hookSetProp = class_getInstanceMethod([NSBitmapImageRep class], @selector(_eden_setProperty:withValue:));
    if (origSetProp != NULL && hookSetProp != NULL)
        method_exchangeImplementations(origSetProp, hookSetProp);

    Method origNamed = class_getClassMethod([NSImage class], @selector(imageNamed:));
    Method hookNamed = class_getClassMethod([NSImage class], @selector(_eden_imageNamed:));
    if (origNamed != NULL && hookNamed != NULL)
        method_exchangeImplementations(origNamed, hookNamed);
}

@implementation NSImageRep (EdenHooks)
+ (void)load {
    _EdenInstallImageRepHooks();
}
@end
