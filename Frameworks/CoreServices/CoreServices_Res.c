/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * CarbonCore Resource Manager: Macintosh resource fork reader backed by
 * com.apple.ResourceFork extended attributes, with the classic refNum and
 * current-resource-file semantics.  The parser implements the standard
 * big-endian resource fork header, resource map, type list, reference lists,
 * name list and resource data records.
 */
#include "CoreServices.h"
#include <CoreFoundation/CoreFoundation.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/xattr.h>

enum {
    kResNotFoundErr = -192,
    kResEofErr = -39,
    kResFnfErr = -43,
    kResIoErr = -36,
    kResPermErr = -54,
    kResMemFullErr = -108
};

typedef struct eden_res_entry {
    ResType                  type;
    ResID                    id;
    ResAttributes            attrs;
    char                    *name;
    size_t                   dataOffset;
    size_t                   dataLength;
    Handle                   handle;
    struct eden_res_entry   *next;
} eden_res_entry_t;

typedef struct eden_res_file {
    ResFileRefNum            refNum;
    ResFileRefNum            previous;
    char                    *path;
    uint8_t                 *fork;
    size_t                   forkLen;
    eden_res_entry_t        *entries;
    struct eden_res_file    *next;
} eden_res_file_t;

static pthread_mutex_t s_res_lock = PTHREAD_MUTEX_INITIALIZER;
static eden_res_file_t *s_res_files = NULL;
static _Thread_local ResFileRefNum t_cur_res = kResFileNotOpened;
static _Thread_local OSErr t_res_err = noErr;
static _Thread_local Boolean t_res_load = true;

static uint16_t res_rd16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t res_rd32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void res_swap16(uint8_t *p)
{
    uint8_t t = p[0];
    p[0] = p[1];
    p[1] = t;
}

static void res_swap32(uint8_t *p)
{
    uint8_t t0 = p[0], t1 = p[1];
    p[0] = p[3];
    p[1] = p[2];
    p[2] = t1;
    p[3] = t0;
}

/* Resource data is stored big-endian in the fork.  The Resource Manager
 * byte-swaps structures for resource types whose fields are host integers. */
static void res_swap_resource_data(ResType type, uint8_t *data, size_t len)
{
    if (type == 'FREF') {
        if (len >= 4) res_swap32(data);
        if (len >= 6) res_swap16(data + 4);
        return;
    }
    if (type == 'BNDL') {
        if (len < 8) return;
        res_swap32(data);       /* signature OSType */
        res_swap16(data + 4);   /* signature resource ID */
        res_swap16(data + 6);   /* type count - 1 */
        size_t pos = 8;
        uint16_t typeCountMinus1 = res_rd16(data + 6);
        size_t typeCount = (size_t)typeCountMinus1 + 1U;
        for (size_t t = 0; t < typeCount && pos + 6 <= len; t++) {
            res_swap32(data + pos);
            res_swap16(data + pos + 4);
            uint16_t countMinus1 = res_rd16(data + pos + 4);
            size_t pairs = (size_t)countMinus1 + 1U;
            pos += 6;
            for (size_t i = 0; i < pairs && pos + 4 <= len; i++, pos += 4) {
                res_swap16(data + pos);
                res_swap16(data + pos + 2);
            }
        }
    }
}

static uint8_t *res_read_fork(const char *path, size_t *outLen)
{
    *outLen = 0;
    ssize_t sz = getxattr(path, "com.apple.ResourceFork", NULL, 0, 0, 0);
    if (sz <= 0) {
        return NULL;
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (buf == NULL) {
        return NULL;
    }
    ssize_t got = getxattr(path, "com.apple.ResourceFork", buf, (size_t)sz, 0, 0);
    if (got <= 0) {
        free(buf);
        return NULL;
    }
    *outLen = (size_t)got;
    return buf;
}

static char *res_read_name(const uint8_t *map, size_t mapLen,
                           size_t nameListOff, uint16_t nameOff)
{
    if (nameOff == 0xFFFFU) {
        return NULL;
    }
    size_t pos = nameListOff + (size_t)nameOff;
    if (pos >= mapLen) {
        return NULL;
    }
    uint8_t nlen = map[pos];
    if (pos + 1U + nlen > mapLen) {
        return NULL;
    }
    char *name = (char *)malloc((size_t)nlen + 1U);
    if (name == NULL) {
        return NULL;
    }
    memcpy(name, map + pos + 1U, nlen);
    name[nlen] = '\0';
    return name;
}

static bool res_parse_fork(eden_res_file_t *file)
{
    const uint8_t *fork = file->fork;
    size_t forkLen = file->forkLen;
    if (fork == NULL || forkLen < 16U) {
        return false;
    }
    uint32_t dataOff = res_rd32(fork + 0);
    uint32_t mapOff = res_rd32(fork + 4);
    uint32_t dataLen = res_rd32(fork + 8);
    uint32_t mapLen = res_rd32(fork + 12);
    if (mapLen < 30U || (uint64_t)mapOff + mapLen > forkLen ||
        (uint64_t)dataOff + dataLen > forkLen) {
        return false;
    }
    const uint8_t *map = fork + mapOff;
    size_t typeListOff = res_rd16(map + 24);
    size_t nameListOff = res_rd16(map + 26);
    if (typeListOff + 2U > mapLen ||
        (nameListOff >= mapLen && nameListOff != 0)) {
        return false;
    }
    const uint8_t *typeList = map + typeListOff;
    size_t typeListRoom = mapLen - typeListOff;
    uint16_t numTypesRaw = res_rd16(typeList);
    size_t numTypes = (numTypesRaw == 0xFFFFU) ? 0U : (size_t)numTypesRaw + 1U;
    if (2U + numTypes * 8U > typeListRoom) {
        return false;
    }

    eden_res_entry_t **tail = &file->entries;
    for (size_t ti = 0; ti < numTypes; ti++) {
        const uint8_t *te = typeList + 2U + ti * 8U;
        ResType type = res_rd32(te);
        uint16_t numRefsRaw = res_rd16(te + 4);
        size_t refListOff = res_rd16(te + 6);
        size_t numRefs = (numRefsRaw == 0xFFFFU) ? 0U : (size_t)numRefsRaw + 1U;
        if (refListOff > typeListRoom ||
            numRefs > (typeListRoom - refListOff) / 12U) {
            return false;
        }
        const uint8_t *refList = typeList + refListOff;
        for (size_t ri = 0; ri < numRefs; ri++) {
            const uint8_t *re = refList + ri * 12U;
            ResID id = (ResID)(int16_t)res_rd16(re);
            uint16_t nameOff = res_rd16(re + 2);
            uint8_t attrs = re[4];
            uint32_t dataRel = ((uint32_t)re[5] << 16) |
                               ((uint32_t)re[6] << 8) | (uint32_t)re[7];
            uint64_t pos64 = (uint64_t)dataOff + dataRel;
            if (pos64 + 4U > forkLen || pos64 + 4U > (uint64_t)dataOff + dataLen) {
                return false;
            }
            size_t pos = (size_t)pos64;
            uint32_t rlen = res_rd32(fork + pos);
            if ((uint64_t)pos + 4U + rlen > forkLen ||
                (uint64_t)pos + 4U + rlen > (uint64_t)dataOff + dataLen) {
                return false;
            }
            eden_res_entry_t *entry = (eden_res_entry_t *)calloc(1, sizeof(*entry));
            if (entry == NULL) {
                return false;
            }
            entry->type = type;
            entry->id = id;
            entry->attrs = attrs;
            entry->dataOffset = pos + 4U;
            entry->dataLength = rlen;
            entry->name = res_read_name(map, mapLen, nameListOff, nameOff);
            *tail = entry;
            tail = &entry->next;
        }
    }
    return true;
}

static void res_free_file(eden_res_file_t *file)
{
    if (file == NULL) {
        return;
    }
    eden_res_entry_t *e = file->entries;
    while (e != NULL) {
        eden_res_entry_t *next = e->next;
        if (e->handle != NULL) {
            DisposeHandle(e->handle);
        }
        free(e->name);
        free(e);
        e = next;
    }
    free(file->path);
    free(file->fork);
    free(file);
}

static eden_res_file_t *res_find_ref_locked(ResFileRefNum ref,
                                            eden_res_file_t ***outPrevLink)
{
    eden_res_file_t **pp = &s_res_files;
    while (*pp != NULL) {
        if ((*pp)->refNum == ref) {
            if (outPrevLink != NULL) {
                *outPrevLink = pp;
            }
            return *pp;
        }
        pp = &(*pp)->next;
    }
    return NULL;
}

static eden_res_file_t *res_current_locked(void)
{
    if (t_cur_res == kResFileNotOpened) {
        return NULL;
    }
    return res_find_ref_locked(t_cur_res, NULL);
}

static Handle res_load_entry(eden_res_file_t *file, eden_res_entry_t *entry)
{
    if (entry->handle != NULL) {
        return entry->handle;
    }
    if (file == NULL || entry->dataOffset + entry->dataLength > file->forkLen) {
        return NULL;
    }
    size_t len = entry->dataLength;
    uint8_t *copy = (uint8_t *)malloc(len > 0 ? len : 1U);
    if (copy == NULL) {
        return NULL;
    }
    if (len > 0) {
        memcpy(copy, file->fork + entry->dataOffset, len);
        res_swap_resource_data(entry->type, copy, len);
    }
    Handle h = NULL;
    OSErr err = PtrToHand(copy, &h, (long)len);
    free(copy);
    if (err != noErr) {
        return NULL;
    }
    entry->handle = h;
    return h;
}

ResFileRefNum CurResFile(void)
{
    return t_cur_res;
}

void UseResFile(ResFileRefNum refNum)
{
    if (refNum == kResFileNotOpened) {
        t_cur_res = kResFileNotOpened;
        t_res_err = noErr;
        return;
    }
    pthread_mutex_lock(&s_res_lock);
    eden_res_file_t *file = res_find_ref_locked(refNum, NULL);
    pthread_mutex_unlock(&s_res_lock);
    if (file == NULL) {
        t_res_err = (OSErr)kResNotFoundErr;
        return;
    }
    t_cur_res = refNum;
    t_res_err = noErr;
}

void CloseResFile(ResFileRefNum refNum)
{
    if (refNum == kResFileNotOpened) {
        t_res_err = noErr;
        return;
    }
    pthread_mutex_lock(&s_res_lock);
    eden_res_file_t **pp = NULL;
    eden_res_file_t *file = res_find_ref_locked(refNum, &pp);
    if (file == NULL) {
        pthread_mutex_unlock(&s_res_lock);
        t_res_err = (OSErr)kResNotFoundErr;
        return;
    }
    *pp = file->next;
    ResFileRefNum previous = file->previous;
    pthread_mutex_unlock(&s_res_lock);

    if (t_cur_res == refNum) {
        t_cur_res = previous;
    }
    res_free_file(file);
    t_res_err = noErr;
}

ResFileRefNum FSOpenResFile(const FSRef *ref, SInt8 permission)
{
    if (ref == NULL) {
        t_res_err = (OSErr)paramErr;
        return kResFileNotOpened;
    }
    if (permission < fsCurPerm || permission > fsRdWrShPerm) {
        t_res_err = (OSErr)paramErr;
        return kResFileNotOpened;
    }
    CFURLRef url = CFURLCreateFromFSRef(kCFAllocatorDefault, ref);
    if (url == NULL) {
        t_res_err = (OSErr)kResFnfErr;
        return kResFileNotOpened;
    }
    char path[PATH_MAX];
    Boolean ok = CFURLGetFileSystemRepresentation(url, true,
                                                  (UInt8 *)path, (CFIndex)sizeof(path));
    CFRelease(url);
    if (!ok || path[0] == '\0') {
        t_res_err = (OSErr)kResFnfErr;
        return kResFileNotOpened;
    }
    struct stat st;
    if (stat(path, &st) != 0) {
        t_res_err = (OSErr)(errno == ENOENT ? kResFnfErr : kResIoErr);
        return kResFileNotOpened;
    }
    size_t forkLen = 0;
    uint8_t *fork = res_read_fork(path, &forkLen);
    if (fork == NULL || forkLen == 0) {
        free(fork);
        t_res_err = (OSErr)kResEofErr;
        return kResFileNotOpened;
    }
    if (permission != fsRdPerm && permission != fsCurPerm) {
        /* The file must exist and be writable for write modes. */
        if (access(path, W_OK) != 0) {
            free(fork);
            t_res_err = (OSErr)kResPermErr;
            return kResFileNotOpened;
        }
    }

    eden_res_file_t *file = (eden_res_file_t *)calloc(1, sizeof(*file));
    if (file == NULL) {
        free(fork);
        t_res_err = (OSErr)kResMemFullErr;
        return kResFileNotOpened;
    }
    file->path = strdup(path);
    file->fork = fork;
    file->forkLen = forkLen;
    if (file->path == NULL || !res_parse_fork(file)) {
        res_free_file(file);
        t_res_err = (OSErr)kResEofErr;
        return kResFileNotOpened;
    }

    pthread_mutex_lock(&s_res_lock);
    ResFileRefNum refNum = 8;
    while (res_find_ref_locked(refNum, NULL) != NULL) {
        refNum++;
    }
    file->refNum = refNum;
    file->previous = t_cur_res;
    file->next = s_res_files;
    s_res_files = file;
    pthread_mutex_unlock(&s_res_lock);

    t_cur_res = refNum;
    t_res_err = noErr;
    return refNum;
}

void SetResLoad(Boolean load)
{
    t_res_load = load ? true : false;
}

ResourceCount Count1Resources(ResType theType)
{
    pthread_mutex_lock(&s_res_lock);
    eden_res_file_t *file = res_current_locked();
    ResourceCount count = 0;
    if (file != NULL) {
        for (eden_res_entry_t *e = file->entries; e != NULL; e = e->next) {
            if (e->type == theType) {
                count++;
            }
        }
    }
    pthread_mutex_unlock(&s_res_lock);
    t_res_err = noErr;
    return count;
}

Handle Get1IndResource(ResType theType, ResourceIndex itemIndex)
{
    if (itemIndex < 1) {
        t_res_err = (OSErr)kResNotFoundErr;
        return NULL;
    }
    pthread_mutex_lock(&s_res_lock);
    eden_res_file_t *file = res_current_locked();
    if (file == NULL) {
        pthread_mutex_unlock(&s_res_lock);
        t_res_err = (OSErr)kResNotFoundErr;
        return NULL;
    }
    ResourceIndex seen = 0;
    eden_res_entry_t *found = NULL;
    for (eden_res_entry_t *e = file->entries; e != NULL; e = e->next) {
        if (e->type == theType) {
            seen++;
            if (seen == itemIndex) {
                found = e;
                break;
            }
        }
    }
    if (found == NULL) {
        pthread_mutex_unlock(&s_res_lock);
        t_res_err = (OSErr)kResNotFoundErr;
        return NULL;
    }
    Handle h = res_load_entry(file, found);
    pthread_mutex_unlock(&s_res_lock);
    t_res_err = (h != NULL) ? noErr : (OSErr)kResMemFullErr;
    return h;
}

Handle Get1Resource(ResType theType, ResID theID)
{
    pthread_mutex_lock(&s_res_lock);
    eden_res_file_t *file = res_current_locked();
    if (file == NULL) {
        pthread_mutex_unlock(&s_res_lock);
        t_res_err = (OSErr)kResNotFoundErr;
        return NULL;
    }
    eden_res_entry_t *found = NULL;
    for (eden_res_entry_t *e = file->entries; e != NULL; e = e->next) {
        if (e->type == theType && e->id == theID) {
            found = e;
            break;
        }
    }
    if (found == NULL) {
        pthread_mutex_unlock(&s_res_lock);
        t_res_err = (OSErr)kResNotFoundErr;
        return NULL;
    }
    Handle h = res_load_entry(file, found);
    pthread_mutex_unlock(&s_res_lock);
    t_res_err = (h != NULL) ? noErr : (OSErr)kResMemFullErr;
    return h;
}

OSErr ResError(void)
{
    OSErr err = t_res_err;
    t_res_err = noErr;
    return err;
}
