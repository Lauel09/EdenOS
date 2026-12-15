/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSObject.h>
#import <Foundation/NSRange.h>
#import <CoreFoundation/CFURL.h>
#import <Onyx2D/O2Geometry.h>

@class NSData, NSInputStream, NSURL;

@class O2DataProvider;

typedef O2DataProvider *O2DataProviderRef;

typedef void (*O2DataProviderReleaseDataCallback)(void *info, const void *data, size_t size);

// These types and structures must match the corresponding CG ones
typedef size_t (*O2DataProviderGetBytesCallback)(void *info, void *buffer, size_t count);
typedef off_t (*O2DataProviderSkipForwardCallback)(void *info, off_t count);
typedef void (*O2DataProviderRewindCallback)(void *info);
typedef void (*O2DataProviderReleaseInfoCallback)(void *info);
typedef const void *(*O2DataProviderGetBytePointerCallback)(void *info);
typedef void (*O2DataProviderReleaseBytePointerCallback)(void *info, const void *pointer);
typedef size_t (*O2DataProviderGetBytesAtPositionCallback)(void *info, void *buffer, off_t position, size_t count);

typedef struct {
    unsigned int version;
    O2DataProviderGetBytesCallback getBytes;
    O2DataProviderSkipForwardCallback skipForward;
    O2DataProviderRewindCallback rewind;
    O2DataProviderReleaseInfoCallback releaseInfo;
} O2DataProviderSequentialCallbacks;

typedef struct {
    unsigned int version;
    O2DataProviderGetBytePointerCallback getBytePointer;
    O2DataProviderReleaseBytePointerCallback releaseBytePointer;
    O2DataProviderGetBytesAtPositionCallback getBytesAtPosition;
    O2DataProviderReleaseInfoCallback releaseInfo;
} O2DataProviderDirectCallbacks;

@interface O2DataProvider : NSObject {
    NSInputStream *_inputStream;
    NSData *_data;
    NSString *_path;
    BOOL _isDirectAccess;
    const void *_bytes;
    size_t _length;
    void *_info;
    int _providerKind;
    O2DataProviderSequentialCallbacks _sequentialCallbacks;
    O2DataProviderDirectCallbacks _directCallbacks;
}

- initWithURL:(CFURLRef)url;
- initWithBytes:(const void *)bytes length:(size_t)length;
- initWithData:(NSData *)data;
- initWithDirectInfo:(void *)info size:(off_t)size callbacks:(const O2DataProviderDirectCallbacks *)callbacks;
- initWithSequentialInfo:(void *)info callbacks:(const O2DataProviderSequentialCallbacks *)callbacks;

O2DataProviderRef O2DataProviderCreateWithData(void *info, const void *data, size_t size, O2DataProviderReleaseDataCallback releaseCallback);
O2DataProviderRef O2DataProviderCreateWithCFData(CFDataRef data);
O2DataProviderRef O2DataProviderCreateWithURL(CFURLRef url);
/* File URLs only: the guest CFURL is not an NSURL, so URL handling must
   stay on CF APIs.  Returns NO for a non-file URL or an unrepresentable path. */
BOOL O2URLGetFileSystemPath(CFURLRef url, char *buffer, size_t bufferSize);
O2DataProviderRef O2DataProviderCreateWithFilename(const char *pathCString);
O2DataProviderRef O2DataProviderCreateDirect(void *info, off_t size, const O2DataProviderDirectCallbacks *callbacks);
O2DataProviderRef O2DataProviderCreateSequential(void *info, const O2DataProviderSequentialCallbacks *callbacks);
void *O2DataProviderGetInfo(O2DataProviderRef self);
O2DataProviderRef O2DataProviderRetain(O2DataProviderRef self);
void O2DataProviderRelease(O2DataProviderRef self);
CFDataRef O2DataProviderCopyData(O2DataProviderRef self);

size_t O2DataProviderRewind(O2DataProviderRef self);
size_t O2DataProviderGetBytesAtPosition(O2DataProviderRef self, void *buffer, size_t length, size_t position);
size_t O2DataProviderGetBytes(O2DataProviderRef self, void *buffer, size_t length);

- (NSInputStream *)inputStream;

- (BOOL)isDirectAccess;

- (NSString *)path;

- (NSData *)data;
- (const void *)bytes;
- (size_t)length;

- (void)rewind;
- (NSInteger)getBytes:(void *)bytes range:(NSRange)range;

@end
