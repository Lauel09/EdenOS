/*
 * A8CFFileDescriptor.c -- CFFileDescriptor for ravynOS.
 *
 * Clean-room implementation from the public CFFileDescriptor.h interface and
 * host-observed behaviour (tools/tests/diff-cf/probes/33-cffiledescriptor.m).
 * A CFSocket on the descriptor provides the run loop integration; the
 * descriptor's own callout is invoked from the socket's trampoline.
 */

#include "CFInternal.h"
#include <CoreFoundation/CFFileDescriptor.h>
#include <CoreFoundation/CFSocket.h>
#include <unistd.h>
#include <stdio.h>

struct __CFFileDescriptor {
    CFRuntimeBase base;
    CFSocketRef socket;
    CFFileDescriptorNativeDescriptor fd;
    Boolean closeOnInvalidate;
    Boolean valid;
    CFOptionFlags enabled;
    CFFileDescriptorCallBack callout;
    CFFileDescriptorContext context;
};

static CFTypeID __kCFFileDescriptorTypeID = _kCFRuntimeNotATypeID;

static void __CFFileDescriptorDeallocate(CFTypeRef cf) {
    CFFileDescriptorRef f = (CFFileDescriptorRef)cf;
    if (f->valid) CFFileDescriptorInvalidate(f);
    if (f->context.release) f->context.release(f->context.info);
}

static const CFRuntimeClass __CFFileDescriptorClass = {
    0,
    "CFFileDescriptor",
    NULL,
    NULL,
    __CFFileDescriptorDeallocate,
    NULL,
    NULL,
    NULL,
    NULL,
};

CFTypeID CFFileDescriptorGetTypeID(void) {
    static dispatch_once_t initOnce;
    dispatch_once(&initOnce, ^{ __kCFFileDescriptorTypeID = _CFRuntimeRegisterClass(&__CFFileDescriptorClass); });
    return __kCFFileDescriptorTypeID;
}

static CFOptionFlags __CFSocketTypes(CFOptionFlags types) {
    CFOptionFlags out = 0;
    if (types & kCFFileDescriptorReadCallBack) out |= kCFSocketReadCallBack;
    if (types & kCFFileDescriptorWriteCallBack) out |= kCFSocketWriteCallBack;
    return out;
}

static void __CFFileDescriptorSocketCallout(CFSocketRef s, CFSocketCallBackType type, CFDataRef address, const void *data, void *info) {
    CFFileDescriptorRef f = (CFFileDescriptorRef)info;
    if (!f->valid) return;
    CFOptionFlags types = 0;
    if (type == kCFSocketReadCallBack) types = kCFFileDescriptorReadCallBack;
    else if (type == kCFSocketWriteCallBack) types = kCFFileDescriptorWriteCallBack;
    if (!types || !(f->enabled & types)) return;
    f->enabled &= ~types;
    if (f->callout) f->callout(f, types, f->context.info);
}

CFFileDescriptorRef CFFileDescriptorCreate(CFAllocatorRef allocator, CFFileDescriptorNativeDescriptor fd, Boolean closeOnInvalidate, CFFileDescriptorCallBack callout, const CFFileDescriptorContext *context) {
    if (fd < 0) return NULL;
    CFIndex size = sizeof(struct __CFFileDescriptor) - sizeof(CFRuntimeBase);
    CFFileDescriptorRef f = (CFFileDescriptorRef)_CFRuntimeCreateInstance(allocator, CFFileDescriptorGetTypeID(), size, NULL);
    if (!f) return NULL;
    f->fd = fd;
    f->closeOnInvalidate = closeOnInvalidate;
    f->valid = true;
    f->enabled = 0;
    f->callout = callout;
    if (context) {
        f->context = *context;
        if (context->retain) f->context.info = (void *)context->retain(context->info);
    } else {
        f->context.version = 0;
        f->context.info = NULL;
        f->context.retain = NULL;
        f->context.release = NULL;
        f->context.copyDescription = NULL;
    }
    CFSocketContext sockContext = {0, f, NULL, NULL, NULL};
    f->socket = CFSocketCreateWithNative(allocator, closeOnInvalidate ? fd : dup(fd),
        kCFSocketReadCallBack | kCFSocketWriteCallBack, __CFFileDescriptorSocketCallout, &sockContext);
    if (!f->socket) {
        f->valid = false;
        CFRelease(f);
        return NULL;
    }
    CFSocketDisableCallBacks(f->socket, kCFSocketReadCallBack | kCFSocketWriteCallBack);
    CFSocketSetSocketFlags(f->socket, CFSocketGetSocketFlags(f->socket) &
        ~(kCFSocketAutomaticallyReenableReadCallBack | kCFSocketAutomaticallyReenableWriteCallBack));
    return f;
}

CFFileDescriptorNativeDescriptor CFFileDescriptorGetNativeDescriptor(CFFileDescriptorRef f) {
    __CFGenericValidateType(f, CFFileDescriptorGetTypeID());
    return f->fd;
}

void CFFileDescriptorGetContext(CFFileDescriptorRef f, CFFileDescriptorContext *context) {
    __CFGenericValidateType(f, CFFileDescriptorGetTypeID());
    if (context) *context = f->context;
}

void CFFileDescriptorEnableCallBacks(CFFileDescriptorRef f, CFOptionFlags callBackTypes) {
    __CFGenericValidateType(f, CFFileDescriptorGetTypeID());
    if (!f->valid) return;
    f->enabled |= callBackTypes;
    CFSocketEnableCallBacks(f->socket, __CFSocketTypes(callBackTypes));
}

void CFFileDescriptorDisableCallBacks(CFFileDescriptorRef f, CFOptionFlags callBackTypes) {
    __CFGenericValidateType(f, CFFileDescriptorGetTypeID());
    if (!f->valid) return;
    f->enabled &= ~callBackTypes;
    CFSocketDisableCallBacks(f->socket, __CFSocketTypes(callBackTypes));
}

CFRunLoopSourceRef CFFileDescriptorCreateRunLoopSource(CFAllocatorRef allocator, CFFileDescriptorRef f, CFIndex order) {
    __CFGenericValidateType(f, CFFileDescriptorGetTypeID());
    return CFSocketCreateRunLoopSource(allocator, f->socket, order);
}

void CFFileDescriptorInvalidate(CFFileDescriptorRef f) {
    __CFGenericValidateType(f, CFFileDescriptorGetTypeID());
    if (!f->valid) return;
    f->valid = false;
    f->enabled = 0;
    CFSocketInvalidate(f->socket);
}

Boolean CFFileDescriptorIsValid(CFFileDescriptorRef f) {
    __CFGenericValidateType(f, CFFileDescriptorGetTypeID());
    return f->valid;
}
