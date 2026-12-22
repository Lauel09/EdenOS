/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_COREMEDIA_CMBLOCKBUFFER_H
#define EDEN_COREMEDIA_CMBLOCKBUFFER_H

#include <CoreMedia/CMBase.h>
#include <CoreFoundation/CoreFoundation.h>

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 4)

enum {
    kCMBlockBufferNoErr                        = 0,
    kCMBlockBufferStructureAllocationFailedErr = -12700,
    kCMBlockBufferBlockAllocationFailedErr     = -12701,
    kCMBlockBufferBadCustomBlockSourceErr      = -12702,
    kCMBlockBufferBadOffsetParameterErr        = -12703,
    kCMBlockBufferBadLengthParameterErr        = -12704,
    kCMBlockBufferBadPointerParameterErr       = -12705,
    kCMBlockBufferEmptyBBufErr                 = -12706,
    kCMBlockBufferUnallocatedBlockErr          = -12707,
    kCMBlockBufferInsufficientSpaceErr         = -12708
};

typedef uint32_t CMBlockBufferFlags;
enum {
    kCMBlockBufferAssureMemoryNowFlag      = (1U << 0),
    kCMBlockBufferAlwaysCopyDataFlag       = (1U << 1),
    kCMBlockBufferDontOptimizeDepthFlag    = (1U << 2),
    kCMBlockBufferPermitEmptyReferenceFlag = (1U << 3)
};

typedef struct OpaqueCMBlockBuffer *CMBlockBufferRef;

typedef struct {
    uint32_t version;
    void *(*AllocateBlock)(void *refCon, size_t sizeInBytes);
    void (*FreeBlock)(void *refCon, void *doomedMemoryBlock, size_t sizeInBytes);
    void *refCon;
} CMBlockBufferCustomBlockSource;

enum {
    kCMBlockBufferCustomBlockSourceVersion = 0
};

#pragma pack(pop)

CM_EXPORT CFTypeID CMBlockBufferGetTypeID(void);

CM_EXPORT OSStatus CMBlockBufferCreateEmpty(
    CFAllocatorRef structureAllocator,
    uint32_t subBlockCapacity,
    CMBlockBufferFlags flags,
    CMBlockBufferRef *blockBufferOut);

CM_EXPORT OSStatus CMBlockBufferCreateWithMemoryBlock(
    CFAllocatorRef structureAllocator,
    void *memoryBlock,
    size_t blockLength,
    CFAllocatorRef blockAllocator,
    const CMBlockBufferCustomBlockSource *customBlockSource,
    size_t offsetToData,
    size_t dataLength,
    CMBlockBufferFlags flags,
    CMBlockBufferRef *blockBufferOut);

CM_EXPORT OSStatus CMBlockBufferAppendMemoryBlock(
    CMBlockBufferRef theBuffer,
    void *memoryBlock,
    size_t blockLength,
    CFAllocatorRef blockAllocator,
    const CMBlockBufferCustomBlockSource *customBlockSource,
    size_t offsetToData,
    size_t dataLength,
    CMBlockBufferFlags flags);

CM_EXPORT OSStatus CMBlockBufferAssureBlockMemory(CMBlockBufferRef theBuffer);

CM_EXPORT OSStatus CMBlockBufferCopyDataBytes(
    CMBlockBufferRef theSourceBuffer,
    size_t offsetToData,
    size_t dataLength,
    void *destination);

CM_EXPORT OSStatus CMBlockBufferReplaceDataBytes(
    const void *sourceBytes,
    CMBlockBufferRef destinationBuffer,
    size_t offsetIntoDestination,
    size_t dataLength);

CM_EXPORT size_t CMBlockBufferGetDataLength(CMBlockBufferRef theBuffer);

CM_EXPORT OSStatus CMBlockBufferGetDataPointer(
    CMBlockBufferRef theBuffer,
    size_t offset,
    size_t *lengthAtOffsetOut,
    size_t *totalLengthOut,
    char **dataPointerOut);

CM_EXPORT OSStatus CMBlockBufferCreateContiguous(
    CFAllocatorRef structureAllocator,
    CMBlockBufferRef sourceBuffer,
    CFAllocatorRef blockAllocator,
    const CMBlockBufferCustomBlockSource *customBlockSource,
    size_t offsetToData,
    size_t dataLength,
    CMBlockBufferFlags flags,
    CMBlockBufferRef *blockBufferOut);

CM_EXPORT Boolean CMBlockBufferIsRangeContiguous(
    CMBlockBufferRef theBuffer,
    size_t offset,
    size_t length);

CM_EXPORT Boolean CMBlockBufferIsEmpty(CMBlockBufferRef theBuffer);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREMEDIA_CMBLOCKBUFFER_H */
