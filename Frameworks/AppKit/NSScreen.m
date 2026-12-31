/*
 * Copyright (c) 2006-2007 Christopher J. W. Lloyd
 * Copyright (C) 2022-2025 Zoe Knox <zoe@ravynsoft.com>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 */

// Original - Christopher Lloyd <cjwl@objc.net>
#import <AppKit/NSScreen.h>
#import <AppKit/NSDisplay.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSWindow.h>
#import <Onyx2D/O2ColorSpace.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>

extern int SLSGetDisplayBackingScaleFactor(unsigned int display, double *outScale);

NSString * const NSScreenColorSpaceDidChangeNotification = @"NSScreenColorSpaceDidChangeNotification";

static CGFloat _edenEnvBackingScale(void) {
    const char *env = getenv("EDEN_BACKING_SCALE");
    if (!env || !*env)
        env = getenv("EDEN_HIDPI_SCALE");
    if (!env || !*env)
        env = getenv("EDEN_HIDPI");
    if (env && *env) {
        double v = atof(env);
        if (v >= 1.0 && v <= 4.0)
            return (CGFloat)v;
    }
    return 1.0;
}

void _appkit_screen_logical_frames(CGRect physFrame, CGRect physVisFrame, double scale, CGRect *outFrame, CGRect *outVisFrame);
__attribute__((visibility("default"))) void
_appkit_screen_logical_frames(CGRect physFrame, CGRect physVisFrame, double scale,
                              CGRect *outFrame, CGRect *outVisFrame) {
    double s = (scale >= 1.0 && scale <= 4.0) ? scale : 1.0;
    double menuBarInset = physFrame.size.height - physVisFrame.size.height;
    if (menuBarInset < 0.0)
        menuBarInset = 0.0;
    CGRect logicalFrame = CGRectMake(physFrame.origin.x / s, physFrame.origin.y / s,
                                     physFrame.size.width / s, physFrame.size.height / s);
    double visH = logicalFrame.size.height - menuBarInset;
    if (visH < 0.0)
        visH = 0.0;
    CGRect logicalVis = CGRectMake(physVisFrame.origin.x / s, physVisFrame.origin.y / s,
                                   physVisFrame.size.width / s, visH);
    if (outFrame)
        *outFrame = logicalFrame;
    if (outVisFrame)
        *outVisFrame = logicalVis;
}

static NSDictionary *_edenBuildDeviceDescription(NSSize logicalSize,
                                                 CGFloat scale,
                                                 NSWindowDepth depth,
                                                 CGDirectDisplayID displayID) {
    CGDirectDisplayID resolvedID = displayID;
    if (resolvedID == 0)
        resolvedID = CGMainDisplayID();
    if (resolvedID == 0)
        resolvedID = 1;
    CGFloat dpi = 72.0 * ((scale >= 1.0) ? scale : 1.0);
    NSString *csName = NSColorSpaceFromDepth(depth);
    if (csName == nil)
        csName = NSCalibratedRGBColorSpace;
    int bps = (int)(depth & 0xFF);
    if (bps <= 0)
        bps = 8;
    return [NSDictionary
        dictionaryWithObjects:@[
            [NSNumber numberWithBool:YES],
            [NSValue valueWithSize:logicalSize],
            [NSValue valueWithSize:NSMakeSize(dpi, dpi)],
            csName,
            [NSNumber numberWithInt:bps],
            [NSNumber numberWithUnsignedInt:(unsigned int)resolvedID]
        ] forKeys:@[
            @"NSDeviceIsScreen", @"NSDeviceSize", @"NSDeviceResolution",
            @"NSDeviceColorSpaceName", @"NSDeviceBitsPerSample", @"NSScreenNumber"
        ]];
}

@implementation NSScreen

@synthesize minimumRefreshInterval = _minimumRefreshInterval;

-(id)initWithFrame:(NSRect)frame visibleFrame:(NSRect)visibleFrame {
    self = [super init];
    if (self == nil)
        return nil;
    _frame = frame;
    _visibleFrame = visibleFrame;
    _depth = 0x0208; /* 8 bps NSCalibratedRGBColorSpace */
    _colorSpace = [[NSColorSpace sRGBColorSpace] retain];
    _backingScaleFactor = _edenEnvBackingScale();
    _maximumPotentialExtendedDynamicRangeColorComponentValue = 1.0;
    _maximumExtendedDynamicRangeColorComponentValue = 1.0;
    _maximumReferenceExtendedDynamicRangeColorComponentValue = 0.0;
    _maximumFramesPerSecond = 60;
    _minimumRefreshInterval = 1.0 / (double)_maximumFramesPerSecond;
    _safeAreaInsets = NSEdgeInsetsZero;
    _deviceDescription = [_edenBuildDeviceDescription(_frame.size, _backingScaleFactor,
                                                      _depth, CGMainDisplayID()) retain];
    _localizedName = [@"Built-in Display" copy];
    return self;
}

/*
 * Internal API used by NSDisplay to set up the properties of the screen.
 * Experiments show that 'depth' is the Bits Per Sample (component) in the lowest byte
 * and a colorspace number in the higher 24 bits. The only valid values found through
 * enumerating this 24 bits are:
 * 2025-01-05 12:14:13.821 foo[7386:982302] [0x8] bpp 0 bps 8 cs NSCalibratedBlackColorSpace
 * 2025-01-05 12:14:13.821 foo[7386:982302] [0x108] bpp 8 bps 8 cs NSCalibratedWhiteColorSpace
 * 2025-01-05 12:14:13.821 foo[7386:982302] [0x208] bpp 24 bps 8 cs NSCalibratedRGBColorSpace
 * 2025-01-05 12:14:13.821 foo[7386:982302] [0x508] bpp 0 bps 8 cs NSDeviceCMYKColorSpace
 * 2025-01-05 12:14:13.821 foo[7386:982302] [0x608] bpp 0 bps 8 cs NSDeviceRGBColorSpace
 * 2025-01-05 12:21:34.925 foo[7386:982302] [0xffffff08] bpp 0 bps 8 cs NSCustomColorSpace
 */
-(void)_propertiesFromMode:(CGDisplayModeRef)mode colorSpace:(CGColorSpaceRef)cs displayID:(CGDirectDisplayID)displayID {
    _depth = 8; // I think component size is always 8 bits
    if (cs != NULL) {
        [_colorSpace release];
        _colorSpace = [[NSColorSpace alloc] initWithCGColorSpace:cs];
        switch(CGColorSpaceGetModel(cs)) {
            case kCGColorSpaceModelMonochrome:
                // This could be either CalibratedWhite or CalibratedBlack. Prefer
                // spaces where 1.0 = white since that's how RGB behaves.
                _depth |= 0x0100; break; // NSCalibratedWhiteColorSpace
            case kCGColorSpaceModelRGB:
                if(O2ColorSpaceIsPlatformRGB((O2ColorSpaceRef)cs))
                    _depth |= 0x0200; // NSCalibratedRGBColorSpace
                else
                    _depth |= 0x0600; // NSDeviceRGBColorSpace
                break;
            case kCGColorSpaceModelCMYK:
                _depth |= 0x0508; break; // NSDeviceCMYKColorSpace
            default:
                _depth |= 0xffffff00; break; // NSCustomColorSpace
        }
    } else {
        [_colorSpace release];
        _colorSpace = [[NSColorSpace sRGBColorSpace] retain];
        _depth |= 0x0200; // Safe default: NSCalibratedRGBColorSpace
    }

    double resolvedScale = (double)_edenEnvBackingScale();
    double skyScale = 0.0;
    if (SLSGetDisplayBackingScaleFactor((unsigned int)displayID, &skyScale) == 0 &&
        skyScale >= 1.0 && skyScale <= 4.0) {
        resolvedScale = skyScale;
    } else if (mode != NULL && resolvedScale <= 1.0) {
        size_t modeW = CGDisplayModeGetWidth(mode);
        size_t modeH = CGDisplayModeGetHeight(mode);
        if (modeW >= 2560u && modeH >= 1440u)
            resolvedScale = 2.0;
    } else if (mode == NULL && resolvedScale <= 1.0 &&
               _frame.size.width >= 2560.0 && _frame.size.height >= 1440.0) {
        resolvedScale = 2.0;
    }
    _backingScaleFactor = (CGFloat)resolvedScale;
    _appkit_screen_logical_frames(_frame, _visibleFrame, resolvedScale, &_frame, &_visibleFrame);

    double hz = (mode != NULL) ? CGDisplayModeGetRefreshRate(mode) : 0.0;
    if (hz >= 1.0 && hz <= 1000.0) {
        _maximumFramesPerSecond = (NSInteger)llround(hz);
        _minimumRefreshInterval = 1.0 / hz;
    } else {
        _maximumFramesPerSecond = 60;
        _minimumRefreshInterval = 1.0 / (double)_maximumFramesPerSecond;
    }
    _safeAreaInsets = NSEdgeInsetsZero;

    free((void *)(uintptr_t)_supportedWindowDepths);
    unsigned int *p = malloc(sizeof(int)*2);
    if (p != NULL) {
        p[0] = (unsigned int)_depth;
        p[1] = 0;
    }
    _supportedWindowDepths = (const NSWindowDepth *)p;

    [_deviceDescription release];
    _deviceDescription = [_edenBuildDeviceDescription(_frame.size, _backingScaleFactor,
                                                      _depth, displayID) retain];
    [_localizedName release];
    _localizedName = [@"Built-in Display" copy];
}

-(void)_edenRefreshWithFrame:(NSRect)frame visibleFrame:(NSRect)visibleFrame
                        mode:(CGDisplayModeRef)mode colorSpace:(CGColorSpaceRef)cs
                   displayID:(CGDirectDisplayID)displayID {
    _frame = frame;
    _visibleFrame = visibleFrame;
    [self _propertiesFromMode:mode colorSpace:cs displayID:displayID];
}

+(NSScreen *)mainScreen {
   NSScreen *result=[[NSApp keyWindow] screen];

   if(result==nil){
    NSArray *screens=[self screens];
    if([screens count]>0)
     result=[screens objectAtIndex:0];
   }
   return result;
}

+(NSScreen *)deepestScreen {
    NSArray *screens = [self screens];

    // This function must always return a screen
    if(screens == nil || [screens count] == 0)
        return [[[NSScreen alloc] initWithFrame:NSZeroRect visibleFrame:NSZeroRect] autorelease];

    NSScreen *result = [screens objectAtIndex:0];
    for(size_t i = 1; i < [screens count]; i++) {
        NSScreen *s = [screens objectAtIndex:i];
        int bpp = NSBitsPerPixelFromDepth([s depth]);
        if(bpp > NSBitsPerPixelFromDepth([result depth]))
            result = s;
    }

    return result;
}

+(NSArray *)screens {
   return [[NSDisplay currentDisplay] screens];
}

+(BOOL)screensHaveSeparateSpaces {
    NSDictionary *spaces = [[NSUserDefaults standardUserDefaults] persistentDomainForName:@"com.apple.spaces"];
    id spans = [spaces objectForKey:@"spans-displays"];
    BOOL separate = spans != nil ? ![spans boolValue] : YES;
    return separate; // FIXME: implement spaces
}

-(void)dealloc {
    [_deviceDescription release];
    [_colorSpace release];
    [_localizedName release];
    free((void *)(uintptr_t)_supportedWindowDepths);
    [super dealloc];
}

// FIXME: remove - deprecated from 10.6
-(CGFloat)userSpaceScaleFactor {
   return 1.0;
}

-(NSTimeInterval)minimumRefreshInterval {
    if (_minimumRefreshInterval > 0.0 && isfinite(_minimumRefreshInterval))
        return _minimumRefreshInterval;
    NSInteger fps = (_maximumFramesPerSecond >= 1 && _maximumFramesPerSecond <= 1000)
                        ? _maximumFramesPerSecond
                        : 60;
    return 1.0 / (double)fps;
}

-(BOOL)canRepresentDisplayGamut:(NSDisplayGamut)displayGamut {
   return YES; // FIXME
}

-(void)_setBackingScaleFactor:(CGFloat)scale {
    if (scale < 1.0) scale = 1.0;
    if (scale > 4.0) scale = 4.0;
    _backingScaleFactor = scale;
}

extern NSRect _appkit_align_rect_with_options(NSRect rect, NSAlignmentOptions options);

-(NSRect)backingAlignedRect:(NSRect)rect options:(NSAlignmentOptions)options {
    NSRect backing = [self convertRectToBacking:rect];
    NSRect aligned = _appkit_align_rect_with_options(backing, options);
    return [self convertRectFromBacking:aligned];
}

-(NSRect)convertRectFromBacking:(NSRect)rect {
    CGFloat s = (_backingScaleFactor >= 1.0) ? _backingScaleFactor : 1.0;
    return NSMakeRect(rect.origin.x / s, rect.origin.y / s,
                      rect.size.width / s, rect.size.height / s);
}

-(NSRect)convertRectToBacking:(NSRect)rect {
    CGFloat s = (_backingScaleFactor >= 1.0) ? _backingScaleFactor : 1.0;
    return NSMakeRect(rect.origin.x * s, rect.origin.y * s,
                      rect.size.width * s, rect.size.height * s);
}

-(id)description {
   return [NSString stringWithFormat:@"< %@ - frame %@, visible %@>", [super description], NSStringFromRect(_frame), NSStringFromRect(_visibleFrame)];
}

@end
