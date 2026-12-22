/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreMedia/CMBlockBuffer.h>
#include <CoreFoundation/CFRuntime.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t *base;
    size_t   block_len;
    size_t   offset;
    size_t   data_len;
    bool     owns_memory;
    bool     has_custom;
    CMBlockBufferCustomBlockSource custom;
    CFAllocatorRef block_allocator;
} CMSubBlock;

struct OpaqueCMBlockBuffer {
    CFRuntimeBase _base;
    CMSubBlock *blocks;
    uint32_t    count;
    uint32_t    capacity;
    size_t      total_len;
};

static pthread_once_t g_bb_once = PTHREAD_ONCE_INIT;
static CFTypeID g_bb_type_id = _kCFRuntimeNotATypeID;

static void subblock_free(CMSubBlock *sb) {
    if (!sb->base) return;
    if (sb->has_custom && sb->custom.FreeBlock) {
        sb->custom.FreeBlock(sb->custom.refCon, sb->base, sb->block_len);
    } else if (sb->owns_memory) {
        if (sb->block_allocator && sb->block_allocator != kCFAllocatorNull) {
            CFAllocatorDeallocate(sb->block_allocator, sb->base);
        } else {
            free(sb->base);
        }
    }
    if (sb->block_allocator && sb->block_allocator != kCFAllocatorNull &&
        sb->block_allocator != kCFAllocatorDefault) {
        CFRelease(sb->block_allocator);
    }
    sb->base = NULL;
}

extern void _CMRemoveAllAttachmentsForBearer(CFTypeRef target);

static void bb_finalize(CFTypeRef cf) {
    struct OpaqueCMBlockBuffer *bb = (struct OpaqueCMBlockBuffer *)(uintptr_t)cf;
    _CMRemoveAllAttachmentsForBearer(cf);
    for (uint32_t i = 0; i < bb->count; i++) {
        subblock_free(&bb->blocks[i]);
    }
    free(bb->blocks);
    bb->blocks = NULL;
    bb->count = 0;
    bb->capacity = 0;
    bb->total_len = 0;
}

static const CFRuntimeClass g_bb_class = {
    0, "CMBlockBuffer", NULL, NULL, bb_finalize, NULL, NULL, NULL, NULL
};

static void bb_init_type(void) {
    g_bb_type_id = _CFRuntimeRegisterClass(&g_bb_class);
}

CFTypeID CMBlockBufferGetTypeID(void) {
    pthread_once(&g_bb_once, bb_init_type);
    return g_bb_type_id;
}

static OSStatus bb_ensure_capacity(struct OpaqueCMBlockBuffer *bb, uint32_t needed) {
    if (needed <= bb->capacity) return kCMBlockBufferNoErr;
    uint32_t new_cap = bb->capacity ? bb->capacity * 2 : 4;
    while (new_cap < needed) new_cap *= 2;
    CMSubBlock *nb = (CMSubBlock *)realloc(bb->blocks, sizeof(CMSubBlock) * new_cap);
    if (!nb) return kCMBlockBufferStructureAllocationFailedErr;
    bb->blocks = nb;
    bb->capacity = new_cap;
    return kCMBlockBufferNoErr;
}

OSStatus CMBlockBufferCreateEmpty(
    CFAllocatorRef structureAllocator,
    uint32_t subBlockCapacity,
    CMBlockBufferFlags flags,
    CMBlockBufferRef *blockBufferOut)
{
    (void)flags;
    if (!blockBufferOut) return kCMBlockBufferBadPointerParameterErr;
    *blockBufferOut = NULL;

    CFAllocatorRef alloc = structureAllocator ? structureAllocator : kCFAllocatorDefault;
    struct OpaqueCMBlockBuffer *bb = (struct OpaqueCMBlockBuffer *)(uintptr_t)_CFRuntimeCreateInstance(
        alloc, CMBlockBufferGetTypeID(),
        sizeof(struct OpaqueCMBlockBuffer) - sizeof(CFRuntimeBase), NULL);
    if (!bb) return kCMBlockBufferStructureAllocationFailedErr;

    bb->blocks = NULL;
    bb->count = 0;
    bb->capacity = 0;
    bb->total_len = 0;

    if (subBlockCapacity > 0) {
        OSStatus st = bb_ensure_capacity(bb, subBlockCapacity);
        if (st != kCMBlockBufferNoErr) {
            CFRelease(bb);
            return st;
        }
    }
    *blockBufferOut = bb;
    return kCMBlockBufferNoErr;
}

OSStatus CMBlockBufferAppendMemoryBlock(
    CMBlockBufferRef theBuffer,
    void *memoryBlock,
    size_t blockLength,
    CFAllocatorRef blockAllocator,
    const CMBlockBufferCustomBlockSource *customBlockSource,
    size_t offsetToData,
    size_t dataLength,
    CMBlockBufferFlags flags)
{
    if (!theBuffer) return kCMBlockBufferBadPointerParameterErr;
    if (customBlockSource && customBlockSource->version != kCMBlockBufferCustomBlockSourceVersion) {
        return kCMBlockBufferBadCustomBlockSourceErr;
    }
    if (dataLength == 0) {
        if (blockLength < offsetToData) return kCMBlockBufferBadOffsetParameterErr;
        dataLength = blockLength - offsetToData;
    }
    if (offsetToData + dataLength > blockLength) {
        return kCMBlockBufferBadLengthParameterErr;
    }

    OSStatus st = bb_ensure_capacity(theBuffer, theBuffer->count + 1);
    if (st != kCMBlockBufferNoErr) return st;

    CMSubBlock sb;
    memset(&sb, 0, sizeof(sb));

    bool always_copy = (flags & kCMBlockBufferAlwaysCopyDataFlag) != 0;
    bool assure_now  = (flags & kCMBlockBufferAssureMemoryNowFlag) != 0;

    if (memoryBlock == NULL) {
        if (assure_now || blockLength > 0) {
            void *mem = NULL;
            if (customBlockSource && customBlockSource->AllocateBlock) {
                mem = customBlockSource->AllocateBlock(customBlockSource->refCon, blockLength);
                sb.has_custom = true;
                sb.custom = *customBlockSource;
            } else if (blockAllocator && blockAllocator != kCFAllocatorNull) {
                mem = CFAllocatorAllocate(blockAllocator, (CFIndex)blockLength, 0);
                if (mem) memset(mem, 0, blockLength);
                sb.owns_memory = true;
                sb.block_allocator = blockAllocator;
                if (blockAllocator != kCFAllocatorDefault) CFRetain(blockAllocator);
            } else {
                mem = calloc(1, blockLength ? blockLength : 1);
                sb.owns_memory = true;
            }
            if (!mem) return kCMBlockBufferBlockAllocationFailedErr;
            sb.base = (uint8_t *)mem;
            sb.block_len = blockLength;
            sb.offset = offsetToData;
            sb.data_len = dataLength;
        }
    } else if (always_copy) {
        uint8_t *copy = (uint8_t *)malloc(dataLength ? dataLength : 1);
        if (!copy) return kCMBlockBufferBlockAllocationFailedErr;
        if (dataLength > 0) memcpy(copy, (const uint8_t *)memoryBlock + offsetToData, dataLength);
        sb.base = copy;
        sb.block_len = dataLength;
        sb.offset = 0;
        sb.data_len = dataLength;
        sb.owns_memory = true;
    } else {
        sb.base = (uint8_t *)memoryBlock;
        sb.block_len = blockLength;
        sb.offset = offsetToData;
        sb.data_len = dataLength;
        if (customBlockSource) {
            sb.has_custom = true;
            sb.custom = *customBlockSource;
        } else if (blockAllocator == kCFAllocatorNull) {
            sb.owns_memory = false;
        } else {
            sb.owns_memory = true;
            sb.block_allocator = blockAllocator ? blockAllocator : kCFAllocatorDefault;
            if (sb.block_allocator != kCFAllocatorDefault) CFRetain(sb.block_allocator);
        }
    }

    theBuffer->blocks[theBuffer->count++] = sb;
    theBuffer->total_len += sb.data_len;
    return kCMBlockBufferNoErr;
}

OSStatus CMBlockBufferCreateWithMemoryBlock(
    CFAllocatorRef structureAllocator,
    void *memoryBlock,
    size_t blockLength,
    CFAllocatorRef blockAllocator,
    const CMBlockBufferCustomBlockSource *customBlockSource,
    size_t offsetToData,
    size_t dataLength,
    CMBlockBufferFlags flags,
    CMBlockBufferRef *blockBufferOut)
{
    if (!blockBufferOut) return kCMBlockBufferBadPointerParameterErr;
    *blockBufferOut = NULL;

    CMBlockBufferRef bb = NULL;
    OSStatus st = CMBlockBufferCreateEmpty(structureAllocator, 1, flags, &bb);
    if (st != kCMBlockBufferNoErr) return st;

    st = CMBlockBufferAppendMemoryBlock(
        bb, memoryBlock, blockLength, blockAllocator, customBlockSource,
        offsetToData, dataLength, flags);
    if (st != kCMBlockBufferNoErr) {
        CFRelease(bb);
        return st;
    }
    *blockBufferOut = bb;
    return kCMBlockBufferNoErr;
}

OSStatus CMBlockBufferAssureBlockMemory(CMBlockBufferRef theBuffer) {
    if (!theBuffer) return kCMBlockBufferBadPointerParameterErr;
    for (uint32_t i = 0; i < theBuffer->count; i++) {
        CMSubBlock *sb = &theBuffer->blocks[i];
        if (!sb->base && sb->block_len > 0) {
            sb->base = (uint8_t *)calloc(1, sb->block_len);
            if (!sb->base) return kCMBlockBufferBlockAllocationFailedErr;
            sb->owns_memory = true;
        }
    }
    return kCMBlockBufferNoErr;
}

size_t CMBlockBufferGetDataLength(CMBlockBufferRef theBuffer) {
    return theBuffer ? theBuffer->total_len : 0;
}

Boolean CMBlockBufferIsEmpty(CMBlockBufferRef theBuffer) {
    return !theBuffer || theBuffer->total_len == 0;
}

OSStatus CMBlockBufferCopyDataBytes(
    CMBlockBufferRef theSourceBuffer,
    size_t offsetToData,
    size_t dataLength,
    void *destination)
{
    if (!theSourceBuffer || !destination) return kCMBlockBufferBadPointerParameterErr;
    if (offsetToData > theSourceBuffer->total_len) return kCMBlockBufferBadOffsetParameterErr;
    if (dataLength > theSourceBuffer->total_len - offsetToData) return kCMBlockBufferBadLengthParameterErr;
    if (dataLength == 0) return kCMBlockBufferNoErr;

    size_t cur = 0;
    size_t rem = dataLength;
    size_t off = offsetToData;
    uint8_t *dst = (uint8_t *)destination;

    for (uint32_t i = 0; i < theSourceBuffer->count && rem > 0; i++) {
        CMSubBlock *sb = &theSourceBuffer->blocks[i];
        if (off >= cur + sb->data_len) {
            cur += sb->data_len;
            continue;
        }
        size_t local_off = off - cur;
        size_t avail = sb->data_len - local_off;
        size_t chunk = rem < avail ? rem : avail;
        if (!sb->base) return kCMBlockBufferUnallocatedBlockErr;
        memcpy(dst, sb->base + sb->offset + local_off, chunk);
        dst += chunk;
        off += chunk;
        rem -= chunk;
        cur += sb->data_len;
    }
    return rem == 0 ? kCMBlockBufferNoErr : kCMBlockBufferBadLengthParameterErr;
}

OSStatus CMBlockBufferReplaceDataBytes(
    const void *sourceBytes,
    CMBlockBufferRef destinationBuffer,
    size_t offsetIntoDestination,
    size_t dataLength)
{
    if (!sourceBytes || !destinationBuffer) return kCMBlockBufferBadPointerParameterErr;
    if (offsetIntoDestination > destinationBuffer->total_len) return kCMBlockBufferBadOffsetParameterErr;
    if (dataLength > destinationBuffer->total_len - offsetIntoDestination) return kCMBlockBufferBadLengthParameterErr;
    if (dataLength == 0) return kCMBlockBufferNoErr;

    size_t cur = 0;
    size_t rem = dataLength;
    size_t off = offsetIntoDestination;
    const uint8_t *src = (const uint8_t *)sourceBytes;

    for (uint32_t i = 0; i < destinationBuffer->count && rem > 0; i++) {
        CMSubBlock *sb = &destinationBuffer->blocks[i];
        if (off >= cur + sb->data_len) {
            cur += sb->data_len;
            continue;
        }
        size_t local_off = off - cur;
        size_t avail = sb->data_len - local_off;
        size_t chunk = rem < avail ? rem : avail;
        if (!sb->base) return kCMBlockBufferUnallocatedBlockErr;
        memcpy(sb->base + sb->offset + local_off, src, chunk);
        src += chunk;
        off += chunk;
        rem -= chunk;
        cur += sb->data_len;
    }
    return rem == 0 ? kCMBlockBufferNoErr : kCMBlockBufferBadLengthParameterErr;
}

OSStatus CMBlockBufferGetDataPointer(
    CMBlockBufferRef theBuffer,
    size_t offset,
    size_t *lengthAtOffsetOut,
    size_t *totalLengthOut,
    char **dataPointerOut)
{
    if (!theBuffer) return kCMBlockBufferBadPointerParameterErr;
    if (theBuffer->total_len == 0) return kCMBlockBufferEmptyBBufErr;
    if (offset >= theBuffer->total_len) return kCMBlockBufferBadOffsetParameterErr;

    if (totalLengthOut) *totalLengthOut = theBuffer->total_len;

    size_t cur = 0;
    for (uint32_t i = 0; i < theBuffer->count; i++) {
        CMSubBlock *sb = &theBuffer->blocks[i];
        if (offset < cur + sb->data_len) {
            if (!sb->base) return kCMBlockBufferUnallocatedBlockErr;
            size_t local_off = offset - cur;
            if (lengthAtOffsetOut) *lengthAtOffsetOut = sb->data_len - local_off;
            if (dataPointerOut) *dataPointerOut = (char *)(sb->base + sb->offset + local_off);
            return kCMBlockBufferNoErr;
        }
        cur += sb->data_len;
    }
    return kCMBlockBufferBadOffsetParameterErr;
}

Boolean CMBlockBufferIsRangeContiguous(
    CMBlockBufferRef theBuffer,
    size_t offset,
    size_t length)
{
    if (!theBuffer) return false;
    if (offset > theBuffer->total_len) return false;
    if (length == 0) length = theBuffer->total_len - offset;
    if (length == 0) return true;
    if (length > theBuffer->total_len - offset) return false;

    size_t cur = 0;
    for (uint32_t i = 0; i < theBuffer->count; i++) {
        CMSubBlock *sb = &theBuffer->blocks[i];
        if (offset < cur + sb->data_len) {
            size_t local_off = offset - cur;
            size_t avail = sb->data_len - local_off;
            if (avail >= length) return true;
            /* Check if subsequent subblocks are adjacent in memory */
            uint8_t *expected_next = sb->base + sb->offset + sb->data_len;
            size_t covered = avail;
            for (uint32_t j = i + 1; j < theBuffer->count && covered < length; j++) {
                CMSubBlock *nb = &theBuffer->blocks[j];
                if (nb->base + nb->offset != expected_next) return false;
                covered += nb->data_len;
                expected_next = nb->base + nb->offset + nb->data_len;
            }
            return covered >= length;
        }
        cur += sb->data_len;
    }
    return false;
}

OSStatus CMBlockBufferCreateContiguous(
    CFAllocatorRef structureAllocator,
    CMBlockBufferRef sourceBuffer,
    CFAllocatorRef blockAllocator,
    const CMBlockBufferCustomBlockSource *customBlockSource,
    size_t offsetToData,
    size_t dataLength,
    CMBlockBufferFlags flags,
    CMBlockBufferRef *blockBufferOut)
{
    if (!sourceBuffer || !blockBufferOut) return kCMBlockBufferBadPointerParameterErr;
    *blockBufferOut = NULL;
    if (customBlockSource && customBlockSource->version != kCMBlockBufferCustomBlockSourceVersion) {
        return kCMBlockBufferBadCustomBlockSourceErr;
    }
    if (offsetToData > sourceBuffer->total_len) return kCMBlockBufferBadOffsetParameterErr;
    if (dataLength == 0) {
        dataLength = sourceBuffer->total_len - offsetToData;
    }
    if (dataLength > sourceBuffer->total_len - offsetToData) {
        return kCMBlockBufferBadLengthParameterErr;
    }

    bool always_copy = (flags & kCMBlockBufferAlwaysCopyDataFlag) != 0;
    if (!always_copy && offsetToData == 0 && dataLength == sourceBuffer->total_len &&
        sourceBuffer->count <= 1 &&
        (sourceBuffer->count == 0 || sourceBuffer->blocks[0].base != NULL)) {
        CFRetain(sourceBuffer);
        *blockBufferOut = sourceBuffer;
        return kCMBlockBufferNoErr;
    }

    if (dataLength == 0) {
        return CMBlockBufferCreateEmpty(structureAllocator, 0, flags, blockBufferOut);
    }

    CMBlockBufferRef out_buf = NULL;
    OSStatus st = CMBlockBufferCreateWithMemoryBlock(
        structureAllocator,
        NULL,
        dataLength,
        blockAllocator,
        customBlockSource,
        0,
        dataLength,
        (flags & ~kCMBlockBufferAlwaysCopyDataFlag) | kCMBlockBufferAssureMemoryNowFlag,
        &out_buf);
    if (st != kCMBlockBufferNoErr) return st;

    char *dst_ptr = NULL;
    st = CMBlockBufferGetDataPointer(out_buf, 0, NULL, NULL, &dst_ptr);
    if (st != kCMBlockBufferNoErr || !dst_ptr) {
        CFRelease(out_buf);
        return st != kCMBlockBufferNoErr ? st : kCMBlockBufferBlockAllocationFailedErr;
    }

    st = CMBlockBufferCopyDataBytes(sourceBuffer, offsetToData, dataLength, dst_ptr);
    if (st != kCMBlockBufferNoErr) {
        CFRelease(out_buf);
        return st;
    }

    *blockBufferOut = out_buf;
    return kCMBlockBufferNoErr;
}
