/* SPDX-License-Identifier: MPL-2.0 */
/* SDK: CGColorConversionInfo.h.  Create retains the source/destination
   spaces for a later buffer conversion.  ConvertData returns false for
   the plain (non-tone-mapping) infos this entry point creates: host
   probes (tools/tests/F86, macOS 26) return false for every buffer
   format tried, including identity RGB->RGB, so report failure rather
   than guessing a conversion the host did not perform. */
#import <CoreGraphics/CGColorConversionInfo.h>
#import <Foundation/NSObject.h>
#include <stdio.h>

@interface CGColorConversionInfo : NSObject {
@public
    CGColorSpaceRef _src;
    CGColorSpaceRef _dst;
}
@end

@implementation CGColorConversionInfo
-(void)dealloc {
    if (_src != NULL) CFRelease(_src);
    if (_dst != NULL) CFRelease(_dst);
    [super dealloc];
}
@end

/* Host probe (F143): ColorSync returns NULL for a device space (no profile to
   convert from) and for an identity pair (the same space); any other named
   pair returns an info. */
static bool isDeviceSpace(CGColorSpaceRef space) {
    CFStringRef name = CGColorSpaceCopyName(space);
    if (name == NULL) return false;
    bool device = CFStringHasPrefix(name, CFSTR("kCGColorSpaceDevice"));
    CFRelease(name);
    return device;
}

CGColorConversionInfoRef CGColorConversionInfoCreate(CGColorSpaceRef src, CGColorSpaceRef dst) {
    if (src == NULL || dst == NULL) return NULL;
    if (src == dst || isDeviceSpace(src) || isDeviceSpace(dst)) return NULL;
    CGColorConversionInfo *self = [CGColorConversionInfo alloc];
    self->_src = (CGColorSpaceRef)CFRetain(src);
    self->_dst = (CGColorSpaceRef)CFRetain(dst);
    return (CGColorConversionInfoRef)self;
}

bool CGColorConversionInfoConvertData(CGColorConversionInfoRef info, size_t width, size_t height,
                                      void *dst_data, CGColorBufferFormat dst_format,
                                      const void *src_data, CGColorBufferFormat src_format,
                                      CFDictionaryRef options) {
    (void)width; (void)height; (void)dst_data; (void)dst_format;
    (void)src_data; (void)src_format; (void)options;
    if (info == NULL) return false;
    fprintf(stderr, "[EDEN-UNIMPL] CGColorConversionInfoConvertData (host returns false for plain infos)\n");
    return false;
}
