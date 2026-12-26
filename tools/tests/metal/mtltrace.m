/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Host-only Metal device trace interposer (APP-SHARED-METAL-3 slice 15).
 * Interposes the default/all device getters with a proxy that logs every
 * selector sent and replies with zero/nil values. */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <dispatch/dispatch.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <stdlib.h>

static FILE *eden_trace_file(void) {
    static FILE *file;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
      const char *path = getenv("MTLTRACE_LOG");
      file = fopen(path != NULL ? path : "/tmp/mtltrace.log", "a");
      if (file != NULL)
          setvbuf(file, NULL, _IOLBF, 0);
    });
    return file;
}

@interface EdenDeviceTraceProxy : NSObject {
  @public
    Protocol *traceProtocol;
    NSString *traceLabel;
}
@end

@implementation EdenDeviceTraceProxy

- (NSMethodSignature *)methodSignatureForSelector:(SEL)sel {
    struct objc_method_description desc =
        protocol_getMethodDescription(traceProtocol, sel, YES, YES);
    if (desc.name == NULL)
        desc = protocol_getMethodDescription(traceProtocol, sel, NO, YES);
    if (desc.name == NULL)
        desc = protocol_getMethodDescription(@protocol(NSObject), sel, YES, YES);
    if (desc.name != NULL)
        return [NSMethodSignature signatureWithObjCTypes:desc.types];
    return [super methodSignatureForSelector:sel];
}

- (BOOL)respondsToSelector:(SEL)sel {
    struct objc_method_description desc =
        protocol_getMethodDescription(traceProtocol, sel, YES, YES);
    if (desc.name == NULL)
        desc = protocol_getMethodDescription(traceProtocol, sel, NO, YES);
    return desc.name != NULL || [super respondsToSelector:sel];
}

- (BOOL)conformsToProtocol:(Protocol *)protocol {
    return protocol_conformsToProtocol(traceProtocol, protocol) ||
           [super conformsToProtocol:protocol];
}

- (void)forwardInvocation:(NSInvocation *)invocation {
    FILE *file = eden_trace_file();
    NSMethodSignature *sig = [invocation methodSignature];
    const char *ret = [sig methodReturnType];
    char zero[64];
    memset(zero, 0, sizeof(zero));
    if (file != NULL)
        fprintf(file, "%s %s  (returns %s)\n", traceLabel.UTF8String,
                sel_getName([invocation selector]), ret);
    if (ret[0] == '@') {
        NSString *value =
            [NSStringFromSelector([invocation selector]) isEqualToString:@"name"]
                ? @"Eden Trace Device"
                : nil;
        [invocation setReturnValue:&value];
    } else if (ret[0] != 'v' && [sig methodReturnLength] <= sizeof(zero)) {
        [invocation setReturnValue:zero];
    }
}

@end

static id eden_trace_device(void) {
    static id device;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
      EdenDeviceTraceProxy *proxy = [EdenDeviceTraceProxy new];
      proxy->traceProtocol = @protocol(MTLDevice);
      proxy->traceLabel = @"MTLDevice";
      device = proxy;
      FILE *file = eden_trace_file();
      if (file != NULL) {
          const char *prog = [[[NSProcessInfo processInfo] processName] UTF8String];
          fprintf(file, "== device created in %s\n", prog != NULL ? prog : "?");
      }
    });
    return device;
}

static id eden_create_default_device(void) { return eden_trace_device(); }

static NSArray *__attribute__((ns_returns_retained)) eden_copy_all_devices(void) {
    return [[NSArray alloc] initWithObjects:eden_trace_device(), nil];
}

typedef struct {
    const void *replacement;
    const void *replacee;
} eden_interpose_pair_t;

__attribute__((used)) static const eden_interpose_pair_t eden_metal_interposers[]
    __attribute__((section("__DATA,__interpose"))) = {
        {(const void *)eden_create_default_device, (const void *)MTLCreateSystemDefaultDevice},
        {(const void *)eden_copy_all_devices, (const void *)MTLCopyAllDevices},
};
