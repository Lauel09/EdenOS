/* -*- mode: C++; c-basic-offset: 4; tab-width: 4 -*-
 *
 * Copyright (c) 2026 ravynOS contributors. All rights reserved.
 *
 * Modern dyld process/snapshot introspection SPIs (dyld_introspection.h).
 * Apple: dyld open source, DyldProcessInfo.cpp / dyld_process_info.cpp;
 * the image list is gathered with the already-Apple-faithful
 * _dyld_process_info_* implementation in this library, which parses the
 * target task's dyld_all_image_infos exactly as Apple's parser does.  Mach-O
 * file details (LC_ID_DYLIB, LC_SEGMENT_64, LC_SYMTAB) are read from the
 * backing file with the public loader.h structures.
 */

#include <mach/mach.h>
/* ravynOS's mach/task.h predates the task_read_t spelling used by Apple's
 * dyld_introspection.h; it is the same mach_port_t right. */
typedef mach_port_t task_read_t;
#include <mach-o/dyld_introspection.h>
#include <mach-o/dyld_process_info.h>
#include <mach-o/loader.h>
#include <mach-o/nlist.h>
#include <dyld_cache_format.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <vector>
#include <string>

extern "C" const char* dyld_shared_cache_file_path();

namespace {

struct SegmentRecord {
    std::string name;
    uint64_t    vmAddr;
    uint64_t    vmSize;
    uint64_t    fileOff;
    uint64_t    fileSize;
    int         perm;
};

struct SectionRecord {
    std::string segname;
    std::string sectname;
    uint64_t    addr;
    uint64_t    size;
    uint32_t    offset;
};

} // namespace

struct dyld_process_s {
    task_t          task;
    bool            isCurrent;
};

struct dyld_image_s {
    uint64_t                    loadAddress;
    uuid_t                      uuid;
    bool                        hasUuid;
    std::string*                path;
    std::string*                installName;   // NULL when the image has no LC_ID_DYLIB
    std::vector<SegmentRecord>* segments;
    std::vector<SectionRecord>* sections;
    std::string*                fileContents;  // not used; content read on demand
};

struct dyld_shared_cache_s {
    uuid_t      uuid;
    uint64_t    baseAddress;
    uint64_t    mappedSize;
    bool        isPrivate;
    std::string* filePath;
    std::vector<dyld_image_t>* images; // borrowed image pointers (snapshot-owned)
    bool        ownsImages;
};

struct dyld_process_snapshot_s {
    dyld_process_t              process;
    std::vector<dyld_image_t>* images;
    dyld_shared_cache_t         cache;
};

/* Read install name, segments (slid to the load address) and sections from the
 * Mach-O file backing an image.  Missing/unreadable files are not fatal: the
 * remote-memory segment information gathered by _dyld_process_info_* is used
 * as a fallback. */
static void
parseImageFile(dyld_image_t image)
{
    if (image->path == NULL || image->path->empty())
        return;
    int fd = open(image->path->c_str(), O_RDONLY);
    if (fd < 0)
        return;
    mach_header_64 mh;
    ssize_t got = read(fd, &mh, sizeof(mh));
    if (got != (ssize_t)sizeof(mh) || mh.magic != MH_MAGIC_64) {
        close(fd);
        return;
    }
    std::vector<char> cmds(mh.sizeofcmds);
    if (read(fd, cmds.data(), mh.sizeofcmds) != (ssize_t)mh.sizeofcmds) {
        close(fd);
        return;
    }
    close(fd);

    std::vector<SegmentRecord> segments;
    std::vector<SectionRecord> sections;
    uint64_t slide = 0;
    bool haveText = false;
    const char* base = cmds.data();
    const load_command* cmd = (const load_command*)base;
    const char* end = base + mh.sizeofcmds;
    for (uint32_t i = 0; i < mh.ncmds; ++i) {
        if ((const char*)cmd + sizeof(load_command) > end || cmd->cmdsize < 8 ||
            (const char*)cmd + cmd->cmdsize > end)
            break;
        if (cmd->cmd == LC_SEGMENT_64) {
            const segment_command_64* seg = (const segment_command_64*)cmd;
            SegmentRecord sr;
            sr.name = seg->segname;
            sr.vmAddr = seg->vmaddr;
            sr.vmSize = seg->vmsize;
            sr.fileOff = seg->fileoff;
            sr.fileSize = seg->filesize;
            sr.perm = seg->initprot;
            if (strcmp(seg->segname, "__TEXT") == 0) {
                slide = image->loadAddress - seg->vmaddr;
                haveText = true;
            }
            const section_64* sect = (const section_64*)((const char*)seg + sizeof(segment_command_64));
            for (uint32_t j = 0; j < seg->nsects; ++j) {
                SectionRecord scr;
                scr.segname = sect[j].segname;
                scr.sectname = sect[j].sectname;
                scr.addr = sect[j].addr;
                scr.size = sect[j].size;
                scr.offset = sect[j].offset;
                sections.push_back(scr);
            }
            segments.push_back(sr);
        } else if (cmd->cmd == LC_ID_DYLIB) {
            const dylib_command* dylib = (const dylib_command*)cmd;
            if (dylib->dylib.name.offset < cmd->cmdsize) {
                const char* name = (const char*)cmd + dylib->dylib.name.offset;
                if (name < end && *name != '\0')
                    image->installName = new std::string(name);
            }
        } else if (cmd->cmd == LC_UUID && !image->hasUuid) {
            const uuid_command* uc = (const uuid_command*)cmd;
            memcpy(image->uuid, uc->uuid, 16);
            image->hasUuid = true;
        }
        cmd = (const load_command*)((const char*)cmd + cmd->cmdsize);
    }
    if (haveText) {
        for (SegmentRecord& sr : segments)
            sr.vmAddr += slide;
        for (SectionRecord& scr : sections)
            scr.addr += slide;
    }
    if (!segments.empty()) {
        delete image->segments;
        image->segments = new std::vector<SegmentRecord>(segments);
    }
    if (!sections.empty())
        image->sections = new std::vector<SectionRecord>(sections);
}

static void
freeImage(dyld_image_t image)
{
    if (image == NULL)
        return;
    delete image->path;
    delete image->installName;
    delete image->segments;
    delete image->sections;
    delete image->fileContents;
    delete image;
}

extern "C" {

/* dyld-owned export gap: Apple's libdyld exports these two version symbols
 * (declared in dyld_priv.h).  ravynOS's uncompiled missing_symbol_stubs.c
 * carried stale placeholder values; host probe shows Apple's exact values.
 * host probe: dlsym(RTLD_DEFAULT, ...) -> 1323.3 and the @(#) string. */
double dyldVersionNumber = 1323.3;
const char* dyldVersionString = "@(#)PROGRAM:dyld  PROJECT:dyld-1323.3";

dyld_process_t
dyld_process_create_for_current_task()
{
    dyld_process_t p = new dyld_process_s;
    p->task = mach_task_self();
    p->isCurrent = true;
    return p;
}

dyld_process_t
dyld_process_create_for_task(task_read_t task, kern_return_t* kr)
{
    if (task == MACH_PORT_NULL) {
        if (kr) *kr = KERN_INVALID_ARGUMENT;
        return NULL;
    }
    dyld_process_t p = new dyld_process_s;
    p->task = task;
    p->isCurrent = (task == mach_task_self());
    if (kr) *kr = KERN_SUCCESS;
    return p;
}

void
dyld_process_dispose(dyld_process_t process)
{
    delete process;
}

dyld_process_snapshot_t
dyld_process_snapshot_create_for_process(dyld_process_t process, kern_return_t* kr)
{
    kern_return_t localKr = KERN_SUCCESS;
    if (kr == NULL) kr = &localKr;
    *kr = KERN_SUCCESS;
    if (process == NULL) {
        *kr = KERN_INVALID_ARGUMENT;
        return NULL;
    }

    dyld_process_info info = _dyld_process_info_create(process->task, 0, kr);
    if (info == NULL) {
        if (*kr == KERN_SUCCESS) *kr = KERN_FAILURE;
        return NULL;
    }

    dyld_process_snapshot_t snap = new dyld_process_snapshot_s;
    snap->process = process;
    snap->images = new std::vector<dyld_image_t>();
    snap->cache = NULL;

    _dyld_process_info_for_each_image(info, ^(uint64_t header, const uuid_t uuid,
                                               const char* path) {
        // Apple's snapshot enumerates the loaded images recorded in
        // dyld_all_image_infos.  The legacy _dyld_process_info parser also
        // appends the /usr/lib/dyld executable itself; Apple's modern
        // introspection does not list it, so drop it to match _dyld_image_count.
        if (path != NULL && strcmp(path, "/usr/lib/dyld") == 0)
            return;
        dyld_image_t image = new dyld_image_s;
        image->loadAddress = header;
        memcpy(image->uuid, uuid, 16);
        image->hasUuid = true;
        image->path = new std::string(path ? path : "");
        image->installName = NULL;
        image->segments = new std::vector<SegmentRecord>();
        image->sections = new std::vector<SectionRecord>();
        image->fileContents = NULL;
        parseImageFile(image);
        if (image->segments->empty()) {
            _dyld_process_info_for_each_segment(info, header, ^(uint64_t addr,
                                                                uint64_t size,
                                                                const char* name) {
                SegmentRecord sr;
                sr.name = name ? name : "";
                sr.vmAddr = addr;
                sr.vmSize = size;
                sr.fileOff = 0;
                sr.fileSize = 0;
                sr.perm = 5; // Apple's typical r-x for a text segment
                image->segments->push_back(sr);
            });
        }
        snap->images->push_back(image);
    });

    dyld_process_cache_info cacheInfo;
    _dyld_process_info_get_cache(info, &cacheInfo);
    if (!cacheInfo.noCache) {
        dyld_shared_cache_t cache = new dyld_shared_cache_s;
        memcpy(cache->uuid, cacheInfo.cacheUUID, 16);
        cache->baseAddress = cacheInfo.cacheBaseAddress;
        cache->mappedSize = 0;
        cache->isPrivate = cacheInfo.privateCache;
        const char* cp = dyld_shared_cache_file_path();
        cache->filePath = new std::string(cp ? cp : "");
        cache->images = snap->images; // borrowed
        cache->ownsImages = false;
        snap->cache = cache;
    }

    _dyld_process_info_release(info);
    return snap;
}

dyld_process_snapshot_t
dyld_process_snapshot_create_from_data(void* buffer, size_t size,
                                       void* reserved1, size_t reserved2)
{
    (void)buffer; (void)size; (void)reserved1; (void)reserved2;
    /* Serialized process-info blobs are not produced by ravynOS yet. */
    return NULL;
}

void
dyld_process_snapshot_dispose(dyld_process_snapshot_t snapshot)
{
    if (snapshot == NULL)
        return;
    if (snapshot->cache) {
        delete snapshot->cache->filePath;
        delete snapshot->cache;
    }
    for (dyld_image_t image : *snapshot->images)
        freeImage(image);
    delete snapshot->images;
    delete snapshot;
}

void
dyld_process_snapshot_for_each_image(dyld_process_snapshot_t snapshot,
                                     void (^block)(dyld_image_t image))
{
    if (snapshot == NULL || block == NULL) return;
    for (dyld_image_t image : *snapshot->images)
        block(image);
}

dyld_shared_cache_t
dyld_process_snapshot_get_shared_cache(dyld_process_snapshot_t snapshot)
{
    return snapshot ? snapshot->cache : NULL;
}

/* --- shared-cache introspection --- */

bool
dyld_shared_cache_pin_mapping(dyld_shared_cache_t cache)
{
    (void)cache;
    /* Snapshot data lives in local memory already; nothing to remap. */
    return true;
}

void
dyld_shared_cache_unpin_mapping(dyld_shared_cache_t cache)
{
    (void)cache;
}

uint64_t
dyld_shared_cache_get_base_address(dyld_shared_cache_t cache)
{
    return cache ? cache->baseAddress : 0;
}

uint64_t
dyld_shared_cache_get_mapped_size(dyld_shared_cache_t cache)
{
    return cache ? cache->mappedSize : 0;
}

bool
dyld_shared_cache_is_mapped_private(dyld_shared_cache_t cache)
{
    return cache ? cache->isPrivate : false;
}

void
dyld_shared_cache_copy_uuid(dyld_shared_cache_t cache, uuid_t* uuid)
{
    if (cache && uuid) memcpy(*uuid, cache->uuid, 16);
}

void
dyld_shared_cache_for_each_file(dyld_shared_cache_t cache,
                                void (^block)(const char* file_path))
{
    if (cache == NULL || block == NULL) return;
    if (cache->filePath && !cache->filePath->empty())
        block(cache->filePath->c_str());
}

void
dyld_shared_cache_for_each_image(dyld_shared_cache_t cache,
                                 void (^block)(dyld_image_t image))
{
    if (cache == NULL || block == NULL || cache->images == NULL) return;
    for (dyld_image_t image : *cache->images)
        block(image);
}

static dyld_shared_cache_t
cacheFromFile(const char* rootPath, const char* relative)
{
    std::string path = rootPath ? rootPath : "";
    path += relative;
    int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) return NULL;
    dyld_cache_header hdr;
    bool ok = read(fd, &hdr, sizeof(hdr)) == (ssize_t)sizeof(hdr) &&
              strncmp(hdr.magic, "dyld_v", 6) == 0;
    close(fd);
    if (!ok) return NULL;
    dyld_shared_cache_t cache = new dyld_shared_cache_s;
    memcpy(cache->uuid, hdr.uuid, 16);
    cache->baseAddress = hdr.sharedRegionStart;
    cache->mappedSize = hdr.sharedRegionSize;
    cache->isPrivate = false;
    cache->filePath = new std::string(path);
    cache->images = new std::vector<dyld_image_t>();
    cache->ownsImages = true;
    return cache;
}

void
dyld_for_each_installed_shared_cache(void (^block)(dyld_shared_cache_t cache))
{
    dyld_for_each_installed_shared_cache_with_system_path("/", block);
}

void
dyld_for_each_installed_shared_cache_with_system_path(const char* rootPath,
                                                       void (^block)(dyld_shared_cache_t cache))
{
    if (block == NULL) return;
    static const char* names[] = {
        "/System/Library/dyld/dyld_shared_cache_x86_64",
        "/System/Library/dyld/dyld_shared_cache_arm64e",
        "/System/Library/Caches/com.apple.dyld/dyld_shared_cache_x86_64",
        NULL
    };
    for (const char** n = names; *n != NULL; ++n) {
        dyld_shared_cache_t c = cacheFromFile(rootPath, *n);
        if (c) {
            block(c);
            delete c->filePath;
            delete c->images;
            delete c;
        }
    }
}

bool
dyld_shared_cache_for_file(const char* filePath,
                           void (^block)(dyld_shared_cache_t cache))
{
    if (filePath == NULL || block == NULL) return false;
    dyld_shared_cache_t c = cacheFromFile("", filePath);
    if (!c) return false;
    block(c);
    delete c->filePath;
    delete c->images;
    delete c;
    return true;
}

/* --- image introspection --- */

bool
dyld_image_copy_uuid(dyld_image_t image, uuid_t* uuid)
{
    if (image == NULL || uuid == NULL || !image->hasUuid) return false;
    memcpy(*uuid, image->uuid, 16);
    return true;
}

const char*
dyld_image_get_installname(dyld_image_t image)
{
    if (image == NULL || image->installName == NULL) return NULL;
    return image->installName->c_str();
}

const char*
dyld_image_get_file_path(dyld_image_t image)
{
    if (image == NULL || image->path == NULL || image->path->empty()) return NULL;
    return image->path->c_str();
}

bool
dyld_image_for_each_segment_info(dyld_image_t image,
                                 void (^block)(const char* segmentName,
                                               uint64_t vmAddr, uint64_t vmSize,
                                               int perm))
{
    if (image == NULL || image->segments == NULL || block == NULL) return false;
    for (const SegmentRecord& sr : *image->segments)
        block(sr.name.c_str(), sr.vmAddr, sr.vmSize, sr.perm);
    return true;
}

bool
dyld_image_for_each_section_info(dyld_image_t image,
                                 void (^block)(const char* segmentName,
                                               const char* sectionName,
                                               uint64_t vmAddr, uint64_t vmSize))
{
    if (image == NULL || image->sections == NULL || block == NULL) return false;
    for (const SectionRecord& scr : *image->sections)
        block(scr.segname.c_str(), scr.sectname.c_str(), scr.addr, scr.size);
    return true;
}

static bool
readFileRange(dyld_image_t image, uint64_t fileOff, uint64_t size,
              std::string& out)
{
    if (image == NULL || image->path == NULL || image->path->empty()) return false;
    int fd = open(image->path->c_str(), O_RDONLY);
    if (fd < 0) return false;
    if (lseek(fd, (off_t)fileOff, SEEK_SET) == (off_t)-1) {
        close(fd); return false;
    }
    out.resize((size_t)size);
    ssize_t nread = (size_t)size == 0 ? 0 : read(fd, &out[0], (size_t)size);
    close(fd);
    if (nread != (ssize_t)size) return false;
    return true;
}

bool
dyld_image_content_for_segment(dyld_image_t image, const char* segmentName,
                               void (^block)(const void* content, uint64_t vmAddr,
                                             uint64_t vmSize))
{
    if (image == NULL || image->segments == NULL || segmentName == NULL || block == NULL)
        return false;
    for (const SegmentRecord& sr : *image->segments) {
        if (strcmp(sr.name.c_str(), segmentName) == 0) {
            std::string data;
            if (!readFileRange(image, sr.fileOff, sr.fileSize, data)) return false;
            block(data.data(), sr.vmAddr, sr.vmSize);
            return true;
        }
    }
    return false;
}

bool
dyld_image_content_for_section(dyld_image_t image, const char* segmentName,
                               const char* sectionName,
                               void (^block)(const void* content, uint64_t vmAddr,
                                             uint64_t vmSize))
{
    if (image == NULL || image->sections == NULL || segmentName == NULL ||
        sectionName == NULL || block == NULL)
        return false;
    for (const SectionRecord& scr : *image->sections) {
        if (strcmp(scr.segname.c_str(), segmentName) == 0 &&
            strcmp(scr.sectname.c_str(), sectionName) == 0) {
            std::string data;
            if (!readFileRange(image, scr.offset, scr.size, data)) return false;
            block(data.data(), scr.addr, scr.size);
            return true;
        }
    }
    return false;
}

bool
dyld_image_local_nlist_content_4Symbolication(dyld_image_t image,
                      void (^block)(const void* nlistStart, uint64_t nlistCount,
                                    const char* stringTable))
{
    if (image == NULL || image->path == NULL || block == NULL) return false;
    int fd = open(image->path->c_str(), O_RDONLY);
    if (fd < 0) return false;
    mach_header_64 mh;
    if (read(fd, &mh, sizeof(mh)) != (ssize_t)sizeof(mh) || mh.magic != MH_MAGIC_64) {
        close(fd); return false;
    }
    std::vector<char> cmds(mh.sizeofcmds);
    if (read(fd, cmds.data(), mh.sizeofcmds) != (ssize_t)mh.sizeofcmds) {
        close(fd); return false;
    }
    const char* base = cmds.data();
    const load_command* cmd = (const load_command*)base;
    const char* end = base + mh.sizeofcmds;
    for (uint32_t i = 0; i < mh.ncmds; ++i) {
        if ((const char*)cmd + sizeof(load_command) > end || cmd->cmdsize < 8 ||
            (const char*)cmd + cmd->cmdsize > end)
            break;
        if (cmd->cmd == LC_SYMTAB) {
            const symtab_command* st = (const symtab_command*)cmd;
            std::string nlists, strings;
            if (!readFileRange(image, st->symoff,
                               (uint64_t)st->nsyms * sizeof(nlist_64), nlists)) {
                close(fd); return false;
            }
            if (!readFileRange(image, st->stroff, st->strsize, strings)) {
                close(fd); return false;
            }
            block(nlists.data(), st->nsyms, strings.data());
            close(fd);
            return true;
        }
        cmd = (const load_command*)((const char*)cmd + cmd->cmdsize);
    }
    close(fd);
    return false;
}

/* Notification registration is backed by the Apple-derived
 * _dyld_process_info_notify machinery in dyld_process_info_notify.cpp. */
extern "C" dyld_process_info_notify _dyld_process_info_notify(
    task_t, dispatch_queue_t,
    void (^)(bool unload, uint64_t timestamp, uint64_t machHeader,
             const uuid_t uuid, const char* path),
    void (^)(void), kern_return_t*);
extern "C" void _dyld_process_info_notify_main(dyld_process_info_notify, void (^)());
extern "C" void _dyld_process_info_notify_release(dyld_process_info_notify);

namespace {

struct NotifyEntry {
    uint32_t                handle;
    dyld_process_info_notify notify;
};

std::vector<NotifyEntry>& notifyTable()
{
    static std::vector<NotifyEntry> table;
    return table;
}

uint32_t nextNotifyHandle()
{
    static uint32_t next = 1;
    return next++;
}

uint32_t addNotify(dyld_process_info_notify n)
{
    NotifyEntry e;
    e.handle = nextNotifyHandle();
    e.notify = n;
    notifyTable().push_back(e);
    return e.handle;
}

} // namespace

uint32_t
dyld_process_register_for_image_notifications(dyld_process_t process,
                                              kern_return_t* kr,
                                              dispatch_queue_t queue,
                                              void (^block)(dyld_image_t image, bool load))
{
    if (process == NULL || block == NULL) {
        if (kr) *kr = KERN_INVALID_ARGUMENT;
        return 0;
    }
    __block void (^userBlock)(dyld_image_t, bool) = block;
    kern_return_t localKr = KERN_FAILURE;
    dyld_process_info_notify n = _dyld_process_info_notify(process->task, queue,
        ^(bool unload, uint64_t timestamp, uint64_t header, const uuid_t uuid,
          const char* path) {
            (void)timestamp;
            dyld_image_t image = new dyld_image_s;
            image->loadAddress = header;
            memcpy(image->uuid, uuid, 16);
            image->hasUuid = true;
            image->path = new std::string(path ? path : "");
            image->installName = NULL;
            image->segments = new std::vector<SegmentRecord>();
            image->sections = new std::vector<SectionRecord>();
            image->fileContents = NULL;
            parseImageFile(image);
            userBlock(image, !unload);
            freeImage(image);
        }, ^{}, &localKr);
    if (kr) *kr = localKr;
    if (n == NULL)
        return 0;
    return addNotify(n);
}

uint32_t
dyld_process_register_for_event_notification(dyld_process_t process,
                                             kern_return_t* kr, uint32_t event,
                                             dispatch_queue_t queue,
                                             void (^block)())
{
    if (process == NULL || block == NULL ||
        event != DYLD_REMOTE_EVENT_MAIN) {
        if (kr) *kr = KERN_INVALID_ARGUMENT;
        return 0;
    }
    kern_return_t localKr = KERN_FAILURE;
    dyld_process_info_notify n = _dyld_process_info_notify(process->task, queue,
        ^(bool unload, uint64_t timestamp, uint64_t header, const uuid_t uuid,
          const char* path) {
            (void)unload; (void)timestamp; (void)header; (void)uuid; (void)path;
        }, ^{}, &localKr);
    if (kr) *kr = localKr;
    if (n == NULL)
        return 0;
    _dyld_process_info_notify_main(n, (void (^)())block);
    return addNotify(n);
}

void
dyld_process_unregister_for_notification(dyld_process_t process, uint32_t handle)
{
    (void)process;
    std::vector<NotifyEntry>& table = notifyTable();
    for (size_t i = 0; i < table.size(); ++i) {
        if (table[i].handle == handle) {
            _dyld_process_info_notify_release(table[i].notify);
            table.erase(table.begin() + i);
            return;
        }
    }
}

} // extern "C"
