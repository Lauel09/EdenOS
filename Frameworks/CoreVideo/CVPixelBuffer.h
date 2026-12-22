#import <CoreVideo/CVImageBuffer.h>

enum {
    kCVPixelFormatType_32ARGB = 0x00000020,
    kCVPixelFormatType_32BGRA = 'BGRA',
    kCVPixelFormatType_32ABGR = 'ABGR',
    kCVPixelFormatType_32RGBA = 'RGBA',
    kCVPixelFormatType_422YpCbCr8 = '2vuy',
    kCVPixelFormatType_420YpCbCr8Planar = 'y420',
    kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange = '420v',
    kCVPixelFormatType_420YpCbCr8BiPlanarFullRange = '420f',
    kCVPixelFormatType_422YpCbCr8_yuvs = 'yuvs',
    kCVPixelFormatType_OneComponent8 = 'L008',
    kCVPixelFormatType_OneComponent16Half = 'L00h',
    kCVPixelFormatType_OneComponent32Float = 'L00f',
    kCVPixelFormatType_64ARGB = 'b64a',
};

typedef CF_OPTIONS(uint64_t, CVPixelBufferLockFlags) {
    kCVPixelBufferLock_ReadOnly = 0x00000001,
};

COREVIDEO_EXPORT const CFStringRef kCVPixelBufferPixelFormatTypeKey;
COREVIDEO_EXPORT const CFStringRef kCVPixelBufferWidthKey;
COREVIDEO_EXPORT const CFStringRef kCVPixelBufferHeightKey;
COREVIDEO_EXPORT const CFStringRef kCVPixelBufferBytesPerRowAlignmentKey;
COREVIDEO_EXPORT const CFStringRef kCVPixelBufferIOSurfacePropertiesKey;
COREVIDEO_EXPORT const CFStringRef kCVPixelBufferCGImageCompatibilityKey;
COREVIDEO_EXPORT const CFStringRef kCVPixelBufferCGBitmapContextCompatibilityKey;
COREVIDEO_EXPORT const CFStringRef kCVPixelBufferMetalCompatibilityKey;
COREVIDEO_EXPORT const CFStringRef kCVPixelBufferOpenGLCompatibilityKey;
COREVIDEO_EXPORT const CFStringRef kCVPixelBufferIOSurfaceOpenGLTextureCompatibilityKey;

typedef void (*CVPixelBufferReleasePlanarBytesCallback)(void *releaseRefCon, const void *dataPtr,
    size_t dataSize, size_t numberOfPlanes, const void *planeAddresses[]);

COREVIDEO_EXPORT CFTypeID CVPixelBufferGetTypeID(void);
COREVIDEO_EXPORT CVPixelBufferRef CVPixelBufferRetain(CVPixelBufferRef texture);
COREVIDEO_EXPORT void CVPixelBufferRelease(CVPixelBufferRef texture);

COREVIDEO_EXPORT CVReturn CVPixelBufferCreate(CFAllocatorRef allocator, size_t width, size_t height,
    OSType pixelFormatType, CFDictionaryRef pixelBufferAttributes, CVPixelBufferRef *pixelBufferOut);
COREVIDEO_EXPORT CVReturn CVPixelBufferCreateWithBytes(CFAllocatorRef allocator, size_t width, size_t height,
    OSType pixelFormatType, void *baseAddress, size_t bytesPerRow,
    void (*releaseCallback)(void *releaseRefCon, const void *baseAddress), void *releaseRefCon,
    CFDictionaryRef pixelBufferAttributes, CVPixelBufferRef *pixelBufferOut);
COREVIDEO_EXPORT CVReturn CVPixelBufferCreateWithPlanarBytes(CFAllocatorRef allocator, size_t width, size_t height,
    OSType pixelFormatType, void *dataPtr, size_t dataSize, size_t numberOfPlanes,
    void *planeBaseAddress[], size_t planeWidth[], size_t planeHeight[], size_t planeBytesPerRow[],
    CVPixelBufferReleasePlanarBytesCallback releaseCallback, void *releaseRefCon,
    CFDictionaryRef pixelBufferAttributes, CVPixelBufferRef *pixelBufferOut);

COREVIDEO_EXPORT CVReturn CVPixelBufferLockBaseAddress(CVPixelBufferRef pixelBuffer, CVPixelBufferLockFlags lockFlags);
COREVIDEO_EXPORT CVReturn CVPixelBufferUnlockBaseAddress(CVPixelBufferRef pixelBuffer, CVPixelBufferLockFlags unlockFlags);

COREVIDEO_EXPORT size_t CVPixelBufferGetWidth(CVPixelBufferRef pixelBuffer);
COREVIDEO_EXPORT size_t CVPixelBufferGetHeight(CVPixelBufferRef pixelBuffer);
COREVIDEO_EXPORT OSType CVPixelBufferGetPixelFormatType(CVPixelBufferRef pixelBuffer);
COREVIDEO_EXPORT void *CVPixelBufferGetBaseAddress(CVPixelBufferRef pixelBuffer);
COREVIDEO_EXPORT size_t CVPixelBufferGetBytesPerRow(CVPixelBufferRef pixelBuffer);
COREVIDEO_EXPORT size_t CVPixelBufferGetDataSize(CVPixelBufferRef pixelBuffer);
COREVIDEO_EXPORT Boolean CVPixelBufferIsPlanar(CVPixelBufferRef pixelBuffer);
COREVIDEO_EXPORT size_t CVPixelBufferGetPlaneCount(CVPixelBufferRef pixelBuffer);
COREVIDEO_EXPORT size_t CVPixelBufferGetWidthOfPlane(CVPixelBufferRef pixelBuffer, size_t planeIndex);
COREVIDEO_EXPORT size_t CVPixelBufferGetHeightOfPlane(CVPixelBufferRef pixelBuffer, size_t planeIndex);
COREVIDEO_EXPORT void *CVPixelBufferGetBaseAddressOfPlane(CVPixelBufferRef pixelBuffer, size_t planeIndex);
COREVIDEO_EXPORT size_t CVPixelBufferGetBytesPerRowOfPlane(CVPixelBufferRef pixelBuffer, size_t planeIndex);
