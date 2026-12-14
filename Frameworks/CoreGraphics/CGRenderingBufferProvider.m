/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CGRenderingBufferProvider over a CFMutableData or a caller's locked buffer.
 * The block callbacks are owned by the provider and released with it.
 */
#import <CoreGraphics/CGRenderingBufferProvider.h>
#import <CoreFoundation/CFData.h>
#import <Foundation/NSObject.h>

typedef void *(^CGRBLockPointer)(void *info);
typedef void (^CGRBUnlockPointer)(void *info, void *pointer);
typedef void (^CGRBReleaseInfo)(void *info);

@interface CGRenderingBufferProvider : NSObject {
  @public
    void *_info;
    size_t _size;
    CGRBLockPointer _lockPointer;
    CGRBUnlockPointer _unlockPointer;
    CGRBReleaseInfo _releaseInfo;
    CFMutableDataRef _data;
    void *_lockedPointer;
}
@end

@implementation CGRenderingBufferProvider
- (void)dealloc {
    if (_releaseInfo != nil)
        _releaseInfo(_info);
    [_lockPointer release];
    [_unlockPointer release];
    [_releaseInfo release];
    if (_data != NULL)
        CFRelease(_data);
    [super dealloc];
}
@end

CGRenderingBufferProviderRef CGRenderingBufferProviderCreate(void *info, size_t size,
        void *(^lockPointer)(void *info), void (^unlockPointer)(void *info, void *pointer),
        void (^releaseInfo)(void *info)) {
    if (lockPointer == NULL)
        return NULL;
    CGRenderingBufferProvider *provider = [[CGRenderingBufferProvider alloc] init];
    provider->_info = info;
    provider->_size = size;
    provider->_lockPointer = [lockPointer copy];
    provider->_unlockPointer = [unlockPointer copy];
    provider->_releaseInfo = [releaseInfo copy];
    return (CGRenderingBufferProviderRef)provider;
}

CGRenderingBufferProviderRef CGRenderingBufferProviderCreateWithCFData(CFMutableDataRef data) {
    if (data == NULL)
        return NULL;
    CGRenderingBufferProvider *provider = [[CGRenderingBufferProvider alloc] init];
    provider->_data = (CFMutableDataRef)CFRetain(data);
    provider->_size = (size_t)CFDataGetLength(data);
    return (CGRenderingBufferProviderRef)provider;
}

size_t CGRenderingBufferProviderGetSize(CGRenderingBufferProviderRef provider) {
    if (provider == NULL)
        return 0;
    return ((CGRenderingBufferProvider *)provider)->_size;
}

void *CGRenderingBufferLockBytePtr(CGRenderingBufferProviderRef provider) {
    if (provider == NULL)
        return NULL;
    CGRenderingBufferProvider *self = (CGRenderingBufferProvider *)provider;
    if (self->_data != NULL)
        return CFDataGetMutableBytePtr(self->_data);
    if (self->_lockPointer == nil)
        return NULL;
    self->_lockedPointer = self->_lockPointer(self->_info);
    return self->_lockedPointer;
}

void CGRenderingBufferUnlockBytePtr(CGRenderingBufferProviderRef provider) {
    if (provider == NULL)
        return;
    CGRenderingBufferProvider *self = (CGRenderingBufferProvider *)provider;
    if (self->_data != NULL)
        return;
    if (self->_unlockPointer != nil && self->_lockedPointer != NULL)
        self->_unlockPointer(self->_info, self->_lockedPointer);
    self->_lockedPointer = NULL;
}
