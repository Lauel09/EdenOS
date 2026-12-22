/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGWindowLevel.h>
#import <CoreGraphics/CGImage.h>
#include <CoreFoundation/CFArray.h>
#include <CoreFoundation/CFDictionary.h>

@class O2Context, CGEvent;

typedef enum {
    CGSBackingStoreRetained = 0,
    CGSBackingStoreNonretained = 1,
    CGSBackingStoreBuffered = 2
} CGSBackingStoreType;

typedef uint32_t CGWindowID;
#define kCGNullWindowID ((CGWindowID)0)

CGRect CGInsetRectForNativeWindowBorder(CGRect frame, unsigned styleMask);
CGRect CGOutsetRectForNativeWindowBorder(CGRect frame, unsigned styleMask);

/* CGWindow public API (W4 item 6), implemented over SkyLight.  Key strings
 * and option bits match Apple's CGWindow.h (host probe: w4-windowinfo-probe). */
typedef unsigned int CGWindowListOption;
enum {
    kCGWindowListOptionAll = 0,
    kCGWindowListOptionOnScreenOnly = (1 << 0),
    kCGWindowListOptionOnScreenAboveWindow = (1 << 1),
    kCGWindowListOptionOnScreenBelowWindow = (1 << 2),
    kCGWindowListOptionIncludingWindow = (1 << 3),
    kCGWindowListExcludeDesktopElements = (1 << 4)
};

typedef uint32_t CGWindowImageOption;
enum {
    kCGWindowImageDefault = 0,
    kCGWindowImageBoundsIgnoreFraming = (1 << 0),
    kCGWindowImageShouldBeOpaque = (1 << 1),
    kCGWindowImageOnlyShadows = (1 << 2),
    kCGWindowImageBestResolution = (1 << 3),
    kCGWindowImageNominalResolution = (1 << 4)
};

extern CFStringRef kCGWindowNumber, kCGWindowStoreType, kCGWindowLayer,
    kCGWindowBounds, kCGWindowSharingState, kCGWindowAlpha, kCGWindowOwnerPID,
    kCGWindowMemoryUsage, kCGWindowWorkspace, kCGWindowOwnerName, kCGWindowName,
    kCGWindowIsOnscreen, kCGWindowBackingLocationVideoMemory;
CFArrayRef CGWindowListCopyWindowInfo(CGWindowListOption option, CGWindowID relativeToWindow);
CFArrayRef CGWindowListCreate(CGWindowListOption option, CGWindowID relativeToWindow);
CFArrayRef CGWindowListCreateDescriptionFromArray(CFArrayRef windowArray);
CGImageRef CGWindowListCreateImage(CGRect screenBounds, CGWindowListOption listOption,
    CGWindowID windowID, CGWindowImageOption imageOption);
CGImageRef CGWindowListCreateImageFromArray(CGRect screenBounds, CFArrayRef windowArray,
    CGWindowImageOption imageOption);
bool CGPreflightScreenCaptureAccess(void);
bool CGRequestScreenCaptureAccess(void);
