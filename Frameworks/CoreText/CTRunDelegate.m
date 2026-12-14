/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CTRunDelegate.h>
#import <CoreText/CTInternal.h>
#include <string.h>

@interface _EdenCTRunDelegate : NSObject {
@public
    CTRunDelegateCallbacks _callbacks;
    void *_refCon;
}
- initWithCallbacks:(const CTRunDelegateCallbacks *)callbacks refCon:(void *)refCon;
- (const CTRunDelegateCallbacks *)callbacks;
@end

@implementation _EdenCTRunDelegate
- initWithCallbacks:(const CTRunDelegateCallbacks *)callbacks refCon:(void *)refCon {
    self = [super init];
    if (callbacks) memcpy(&_callbacks, callbacks, sizeof(_callbacks));
    _refCon = refCon;
    return self;
}
- (void)dealloc {
    if (_callbacks.dealloc) _callbacks.dealloc(_refCon);
    [super dealloc];
}
- (const CTRunDelegateCallbacks *)callbacks { return &_callbacks; }
@end

CFTypeID CTRunDelegateGetTypeID(void) { return (CFTypeID)_EdenCTRunDelegateTypeID; }

const CTRunDelegateCallbacks *_EdenCTRunDelegateCallbacks(CTRunDelegateRef delegate) {
    _EdenCTRunDelegate *d = (_EdenCTRunDelegate *)delegate;
    return d ? [d callbacks] : NULL;
}

BOOL _EdenCTRunDelegateIsDelegate(CFTypeRef obj) {
    return obj != NULL && [(id)obj isKindOfClass:[_EdenCTRunDelegate class]];
}

CTRunDelegateRef CTRunDelegateCreate(const CTRunDelegateCallbacks *callbacks, void *refCon) {
    if (callbacks == NULL) return NULL;
    return (CTRunDelegateRef)[[_EdenCTRunDelegate alloc] initWithCallbacks:callbacks refCon:refCon];
}

void *CTRunDelegateGetRefCon(CTRunDelegateRef runDelegate) {
    _EdenCTRunDelegate *d = (_EdenCTRunDelegate *)runDelegate;
    return d ? d->_refCon : NULL;
}
