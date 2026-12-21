/* SPDX-License-Identifier: MPL-2.0 */
/* CGAnimateImageDataWithBlock / CGAnimateImageAtURLWithBlock.
   Delivery rides the main run loop (host delivers on the main queue at
   frame-delay intervals); the block can stop playback with *stop.
   LoopCount option = number of plays (0 plays once); default loops
   until stopped. First callback reports the StartIndex verbatim with
   image StartIndex % count, then cycles 0,1,2,... (host-observed). */
#import <ImageIO/CGImageAnimation.h>
#import <ImageIO/CGImageSource.h>
#import <CoreFoundation/CFRunLoop.h>
#import <CoreFoundation/CFNumber.h>
#import <Foundation/NSObject.h>
extern void *_Block_copy(const void *);
extern void _Block_release(const void *);
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const CFStringRef kCGImageAnimationStartIndex = (CFStringRef)@"StartIndex";
const CFStringRef kCGImageAnimationDelayTime = (CFStringRef)@"DelayTime";
const CFStringRef kCGImageAnimationLoopCount = (CFStringRef)@"LoopCount";
extern const CFStringRef kCGImageSourceTypeIdentifierHint;

@interface _F84AnimState : NSObject {
    @public
    CGImageSourceRef _source;
    CGImageSourceAnimationBlock _block;
    size_t _count;
    size_t _startIndex;
    BOOL _hasStart;
    long _framesLeft; /* -1 = infinite */
    unsigned _calls;
    CFRunLoopTimerRef _timer;
}
@end

@implementation _F84AnimState
- (void)dealloc
{
    if (_timer) { CFRunLoopTimerInvalidate(_timer); CFRelease(_timer); }
    if (_source) CFRelease(_source);
    if (_block) _Block_release(_block);
    [super dealloc];
}
@end

static double f84_frame_delay(CGImageSourceRef source, size_t index)
{
    CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(source, index, NULL);
    double delay = 0;
    if (p) {
        CFDictionaryRef sub = (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{GIF}"));
        if (!sub) sub = (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{PNG}"));
        if (!sub) sub = (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{WebP}"));
        if (!sub) sub = (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{AVIF}"));
        if (!sub) sub = (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{HEICS}"));
        if (sub) {
            CFNumberRef n = (CFNumberRef)CFDictionaryGetValue(sub, CFSTR("UnclampedDelayTime"));
            if (!n) n = (CFNumberRef)CFDictionaryGetValue(sub, CFSTR("DelayTime"));
            if (n) CFNumberGetValue(n, kCFNumberDoubleType, &delay);
        }
        CFRelease(p);
    }
    if (delay <= 0) delay = 0.1;
    return delay;
}

static void f84_anim_fire(CFRunLoopTimerRef timer, _F84AnimState *st);

static void f84_anim_schedule(_F84AnimState *st, double delay)
{
    CFRunLoopTimerContext ctx = { 0, st, NULL, NULL, NULL };
    CFRetain(st);
    st->_timer = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + delay, 0, 0, 0, (CFRunLoopTimerCallBack)f84_anim_fire, &ctx);
    CFRunLoopAddTimer(CFRunLoopGetMain(), st->_timer, kCFRunLoopCommonModes);
}

static void f84_anim_fire(CFRunLoopTimerRef timer, _F84AnimState *st)
{
    CFRetain(st);
    if (st->_timer) {
        CFRunLoopTimerInvalidate(timer);
        CFRunLoopRemoveTimer(CFRunLoopGetMain(), timer, kCFRunLoopCommonModes);
        CFRelease(timer);
        st->_timer = NULL;
    }
    CFRelease(st);
    if (!st->_count) { CFRelease(st); return; }
    size_t reported, imgIndex;
    if (st->_hasStart && st->_calls == 0) {
        reported = st->_startIndex;
        imgIndex = st->_startIndex % st->_count;
    } else if (st->_hasStart) {
        reported = (st->_calls - 1) % st->_count;
        imgIndex = reported;
    } else {
        reported = st->_calls % st->_count;
        imgIndex = reported;
    }
    st->_calls++;
    BOOL isLast = NO;
    if (st->_framesLeft > 0 && --st->_framesLeft == 0) isLast = YES;
    CGImageRef img = CGImageSourceCreateImageAtIndex(st->_source, imgIndex, NULL);
    BOOL stop = NO;
    if (img) {
        bool bstop = false;
        st->_block(reported, img, &bstop);
        stop = bstop;
        CGImageRelease(img);
    }
    if (isLast || stop || !img) { CFRelease(st); return; }
    f84_anim_schedule(st, f84_frame_delay(st->_source, imgIndex));
    CFRelease(st);
}

static int32_t f84_animate_with_source(CGImageSourceRef source, CFDictionaryRef options, CGImageSourceAnimationBlock block)
{
    size_t count = CGImageSourceGetCount(source);
    if (!count || count < 2 || CGImageSourceCanAnimate(source) != 0) return -22141;
    _F84AnimState *st = [[_F84AnimState alloc] init];
    st->_source = (CGImageSourceRef)CFRetain(source);
    st->_block = (CGImageSourceAnimationBlock)_Block_copy(block);
    st->_count = count;
    st->_startIndex = 0;
    st->_framesLeft = -1;
    st->_calls = 0;
    if (options) {
        CFNumberRef n = (CFNumberRef)CFDictionaryGetValue(options, kCGImageAnimationStartIndex);
        if (n) { long v = 0; CFNumberGetValue(n, kCFNumberLongType, &v); if (v >= 0) { st->_hasStart = YES; st->_startIndex = (size_t)v; } }
        n = (CFNumberRef)CFDictionaryGetValue(options, kCGImageAnimationLoopCount);
        if (n) {
            long plays = 1;
            CFNumberGetValue(n, kCFNumberLongType, &plays);
            if (plays == 0) plays = 1;
            if (plays > 0) st->_framesLeft = plays * (long)count;
        }
    }
    double firstDelay = f84_frame_delay(source, st->_startIndex % count);
    f84_anim_schedule(st, firstDelay);
    [st release];
    return 0;
}

int32_t CGAnimateImageDataWithBlock(CFDataRef data, CFDictionaryRef options, CGImageSourceAnimationBlock block)
{
    if (!data) return -50;
    if (!block) return -22140;
    CGImageSourceRef source = CGImageSourceCreateWithData(data, NULL);
    if (!source) return -22141;
    int32_t rc = f84_animate_with_source(source, options, block);
    CFRelease(source);
    return rc;
}

static BOOL f84_url_to_path(CFURLRef url, char *buf, size_t bufsize)
{
    if (!url) return NO;
    CFStringRef pstr = CFURLCopyPath(url);
    if (!pstr) pstr = CFURLCopyFileSystemPath(url, kCFURLPOSIXPathStyle);
    if (!pstr) return NO;
    BOOL ok = CFStringGetCString(pstr, buf, bufsize, kCFStringEncodingUTF8);
    CFRelease(pstr);
    if (!ok) return NO;
    char *r = buf, *w = buf;
    while (*r) {
        int h1 = -1, h2 = -1;
        if (r[0] == '%') {
            char c1 = r[1], c2 = r[2];
            h1 = (c1 >= '0' && c1 <= '9') ? c1 - '0' : (c1 >= 'a' && c1 <= 'f') ? c1 - 'a' + 10 : (c1 >= 'A' && c1 <= 'F') ? c1 - 'A' + 10 : -1;
            h2 = (c2 >= '0' && c2 <= '9') ? c2 - '0' : (c2 >= 'a' && c2 <= 'f') ? c2 - 'a' + 10 : (c2 >= 'A' && c2 <= 'F') ? c2 - 'A' + 10 : -1;
        }
        if (h1 >= 0 && h2 >= 0) { *w++ = (char)(h1 * 16 + h2); r += 3; }
        else *w++ = *r++;
    }
    *w = 0;
    return YES;
}

int32_t CGAnimateImageAtURLWithBlock(CFURLRef url, CFDictionaryRef options, CGImageSourceAnimationBlock block)
{
    if (!url || !block) return -22140;
    char pathbuf[4096];
    if (!f84_url_to_path(url, pathbuf, sizeof pathbuf)) return -50;
    FILE *f = fopen(pathbuf, "rb");
    if (!f) return -50;
    CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
    unsigned char buf[8192]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) CFDataAppendBytes(md, buf, n);
    fclose(f);
    int32_t rc = CGAnimateImageDataWithBlock(md, options, block);
    CFRelease(md);
    return rc;
}
