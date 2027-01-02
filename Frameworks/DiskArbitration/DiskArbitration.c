/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * DiskArbitration.framework - DiskArbitration.c
 * Apple-faithful implementation of DASession, DADisk, DADissenter,
 * live diskarbitrationd IPC, callback scheduling (GCD + CFRunLoop),
 * and direct fallback probing for EdenOS.
 */

#include "DiskArbitration.h"
#include "DADisk.h"
#include "DADissenter.h"
#include "DASession.h"
#include "DAProtocol.h"
#include "DADiskProbe.h"

#include <CoreFoundation/CFRuntime.h>
#include <IOKit/IOKitLib.h>
#include <Block.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

/* =========================================================================
 * Exported String Constants (exact host macOS DiskArbitration.framework values)
 * ========================================================================= */

const CFStringRef kDADiskDescriptionVolumeKindKey            = CFSTR("DAVolumeKind");
const CFStringRef kDADiskDescriptionVolumeMountableKey       = CFSTR("DAVolumeMountable");
const CFStringRef kDADiskDescriptionVolumeNameKey            = CFSTR("DAVolumeName");
const CFStringRef kDADiskDescriptionVolumeNetworkKey         = CFSTR("DAVolumeNetwork");
const CFStringRef kDADiskDescriptionVolumePathKey            = CFSTR("DAVolumePath");
const CFStringRef kDADiskDescriptionVolumeTypeKey            = CFSTR("DAVolumeType");
const CFStringRef kDADiskDescriptionVolumeUUIDKey            = CFSTR("DAVolumeUUID");
const CFStringRef kDADiskDescriptionVolumeLifsURLKey         = CFSTR("DAVolumeLifsURL");

const CFStringRef kDADiskDescriptionMediaBlockSizeKey        = CFSTR("DAMediaBlockSize");
const CFStringRef kDADiskDescriptionMediaBSDMajorKey         = CFSTR("DAMediaBSDMajor");
const CFStringRef kDADiskDescriptionMediaBSDMinorKey         = CFSTR("DAMediaBSDMinor");
const CFStringRef kDADiskDescriptionMediaBSDNameKey          = CFSTR("DAMediaBSDName");
const CFStringRef kDADiskDescriptionMediaBSDUnitKey          = CFSTR("DAMediaBSDUnit");
const CFStringRef kDADiskDescriptionMediaContentKey          = CFSTR("DAMediaContent");
const CFStringRef kDADiskDescriptionMediaEjectableKey        = CFSTR("DAMediaEjectable");
const CFStringRef kDADiskDescriptionMediaIconKey             = CFSTR("DAMediaIcon");
const CFStringRef kDADiskDescriptionMediaKindKey             = CFSTR("DAMediaKind");
const CFStringRef kDADiskDescriptionMediaLeafKey             = CFSTR("DAMediaLeaf");
const CFStringRef kDADiskDescriptionMediaMatchKey            = CFSTR("DAMediaMatch");
const CFStringRef kDADiskDescriptionMediaNameKey             = CFSTR("DAMediaName");
const CFStringRef kDADiskDescriptionMediaPathKey             = CFSTR("DAMediaPath");
const CFStringRef kDADiskDescriptionMediaRemovableKey        = CFSTR("DAMediaRemovable");
const CFStringRef kDADiskDescriptionMediaSizeKey             = CFSTR("DAMediaSize");
const CFStringRef kDADiskDescriptionMediaTypeKey             = CFSTR("DAMediaType");
const CFStringRef kDADiskDescriptionMediaUUIDKey             = CFSTR("DAMediaUUID");
const CFStringRef kDADiskDescriptionMediaWholeKey            = CFSTR("DAMediaWhole");
const CFStringRef kDADiskDescriptionMediaWritableKey         = CFSTR("DAMediaWritable");
const CFStringRef kDADiskDescriptionMediaEncryptedKey        = CFSTR("DAMediaEncrypted");
const CFStringRef kDADiskDescriptionMediaEncryptionDetailKey = CFSTR("DAMediaEncryptionDetail");

const CFStringRef kDADiskDescriptionDeviceGUIDKey            = CFSTR("DADeviceGUID");
const CFStringRef kDADiskDescriptionDeviceInternalKey        = CFSTR("DADeviceInternal");
const CFStringRef kDADiskDescriptionDeviceModelKey           = CFSTR("DADeviceModel");
const CFStringRef kDADiskDescriptionDevicePathKey            = CFSTR("DADevicePath");
const CFStringRef kDADiskDescriptionDeviceProtocolKey        = CFSTR("DADeviceProtocol");
const CFStringRef kDADiskDescriptionDeviceRevisionKey        = CFSTR("DADeviceRevision");
const CFStringRef kDADiskDescriptionDeviceUnitKey            = CFSTR("DADeviceUnit");
const CFStringRef kDADiskDescriptionDeviceVendorKey          = CFSTR("DADeviceVendor");
const CFStringRef kDADiskDescriptionDeviceTDMLockedKey       = CFSTR("DADeviceTDMLocked");

const CFStringRef kDADiskDescriptionBusNameKey               = CFSTR("DABusName");
const CFStringRef kDADiskDescriptionBusPathKey               = CFSTR("DABusPath");

const CFStringRef kDADiskDescriptionFSKitPrefix              = CFSTR("FS");
const CFStringRef kDADiskDescriptionAppearanceTimeKey        = CFSTR("DAAppearanceTime");
const CFStringRef kDADiskDescriptionRepairRunningKey         = CFSTR("DARepairRunning");
const CFStringRef kDAApprovalRunLoopMode                     = CFSTR("kDAApprovalRunLoopMode");

CFDictionaryRef kDADiskDescriptionMatchMediaUnformatted      = NULL;
CFDictionaryRef kDADiskDescriptionMatchMediaWhole            = NULL;
CFDictionaryRef kDADiskDescriptionMatchVolumeMountable       = NULL;
CFDictionaryRef kDADiskDescriptionMatchVolumeUnrecognized    = NULL;
CFArrayRef      kDADiskDescriptionWatchVolumeName            = NULL;
CFArrayRef      kDADiskDescriptionWatchVolumePath            = NULL;

/* =========================================================================
 * Internal Types & Callback Registration
 * ========================================================================= */

typedef enum {
    DA_CB_APPEARED = 1,
    DA_CB_DISAPPEARED = 2,
    DA_CB_DESC_CHANGED = 3,
    DA_CB_MOUNT_APPROVAL = 4,
    DA_CB_UNMOUNT_APPROVAL = 5,
    DA_CB_EJECT_APPROVAL = 6,
    DA_CB_PEEK = 7,
    DA_CB_LIST_COMPLETE = 8,
    DA_CB_IDLE = 9
} da_cb_kind_t;

typedef struct da_callback_entry {
    da_cb_kind_t kind;
    void *fn;
    void *context;
    void *block; /* copied block if block-based */
    CFDictionaryRef match;
    CFArrayRef watch;
    CFIndex order;
    bool initial_sent;
    struct da_callback_entry *next;
} da_callback_entry_t;

typedef struct da_rl_event {
    void (^work)(void);
    struct da_rl_event *next;
} da_rl_event_t;

typedef struct da_session_core {
    pthread_mutex_t lock;
    int refcount;
    dispatch_queue_t queue;
    CFRunLoopRef run_loop;
    CFStringRef run_loop_mode;
    CFRunLoopSourceRef rl_source;
    da_rl_event_t *rl_head;
    da_rl_event_t *rl_tail;
    da_callback_entry_t *callbacks;
    int evt_fd;
    int approval_fd;
    bool invalidated;
} da_session_core_t;

struct __DASession {
    CFRuntimeBase cfBase;
    da_session_core_t *core;
    pthread_t evt_thread;
    bool evt_thread_started;
    pthread_t approval_thread;
    bool approval_thread_started;
};

struct __DADisk {
    CFRuntimeBase cfBase;
    DASessionRef session;
    da_session_core_t *core;
    char bsd_name[64];
    CFDictionaryRef cached_desc;
    DADiskOptions options;
};

struct __DADissenter {
    CFRuntimeBase cfBase;
    DAReturn status;
    CFStringRef status_string;
    pid_t pid;
};

static CFTypeID __kDASessionTypeID   = _kCFRuntimeNotATypeID;
static CFTypeID __kDADiskTypeID      = _kCFRuntimeNotATypeID;
static CFTypeID __kDADissenterTypeID = _kCFRuntimeNotATypeID;
static pthread_once_t __da_init_once = PTHREAD_ONCE_INIT;

/* =========================================================================
 * IPC Socket Helpers
 * ========================================================================= */

static int da_connect_daemon(void) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    int one = 1;
    (void)setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", DA_SOCK_PATH);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

/* Synchronous request-response RPC to diskarbitrationd.
 * Returns reply CFDictionaryRef (caller must CFRelease) or NULL if daemon unavailable. */
static CFDictionaryRef da_rpc_call(uint32_t msg_type, CFDictionaryRef req_dict) {
    int fd = da_connect_daemon();
    if (fd < 0) return NULL;

    CFDataRef payload = NULL;
    const void *bytes = NULL;
    uint32_t len = 0;
    if (req_dict) {
        payload = da_serialize_plist(req_dict);
        if (payload) {
            bytes = CFDataGetBytePtr(payload);
            len = (uint32_t)CFDataGetLength(payload);
        }
    }

    static uint32_t next_req_id = 1;
    uint32_t req_id = __sync_fetch_and_add(&next_req_id, 1);

    int rc = da_send_frame(fd, msg_type, req_id, bytes, len);
    if (payload) CFRelease(payload);
    if (rc != 0) {
        close(fd);
        return NULL;
    }

    da_msg_hdr_t hdr;
    if (da_read_full(fd, &hdr, sizeof(hdr)) != 0 ||
        hdr.magic != DA_PROTO_MAGIC ||
        hdr.payload_len > DA_MAX_PAYLOAD) {
        close(fd);
        return NULL;
    }

    CFDictionaryRef reply = NULL;
    if (hdr.payload_len > 0) {
        void *rbuf = malloc(hdr.payload_len);
        if (rbuf) {
            if (da_read_full(fd, rbuf, hdr.payload_len) == 0) {
                CFPropertyListRef pl = da_deserialize_plist(rbuf, hdr.payload_len);
                if (pl && CFGetTypeID(pl) == CFDictionaryGetTypeID()) {
                    reply = (CFDictionaryRef)pl;
                } else if (pl) {
                    CFRelease(pl);
                }
            }
            free(rbuf);
        }
    }
    close(fd);
    return reply;
}

static CFDictionaryRef da_fetch_all_disks_live(void) {
    CFDictionaryRef reply = da_rpc_call(DA_MSG_LIST_DISKS, NULL);
    if (reply) {
        CFDictionaryRef wire_map = (CFDictionaryRef)CFDictionaryGetValue(reply, CFSTR("disks"));
        if (wire_map && CFGetTypeID(wire_map) == CFDictionaryGetTypeID()) {
            CFMutableDictionaryRef out = CFDictionaryCreateMutable(
                kCFAllocatorDefault, CFDictionaryGetCount(wire_map),
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFIndex n = CFDictionaryGetCount(wire_map);
            const void **keys = (const void **)malloc((size_t)n * sizeof(void *));
            const void **vals = (const void **)malloc((size_t)n * sizeof(void *));
            if (out && keys && vals) {
                CFDictionaryGetKeysAndValues(wire_map, keys, vals);
                for (CFIndex i = 0; i < n; i++) {
                    if (CFGetTypeID(vals[i]) == CFDictionaryGetTypeID()) {
                        CFDictionaryRef live = da_desc_from_wire((CFDictionaryRef)vals[i]);
                        if (live) {
                            CFDictionarySetValue(out, keys[i], live);
                            CFRelease(live);
                        }
                    }
                }
            }
            free(keys);
            free(vals);
            CFRelease(reply);
            return out;
        }
        CFRelease(reply);
    }
    /* Direct local probe fallback */
    return da_probe_all_disks();
}

static CFDictionaryRef da_fetch_disk_desc_live(const char *bsd_name) {
    CFMutableDictionaryRef req = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFStringRef name_s = CFStringCreateWithCString(kCFAllocatorDefault, bsd_name, kCFStringEncodingUTF8);
    if (req && name_s) {
        CFDictionarySetValue(req, CFSTR("bsd"), name_s);
        CFDictionaryRef reply = da_rpc_call(DA_MSG_GET_DISK_DESC, req);
        CFRelease(name_s);
        CFRelease(req);
        if (reply) {
            CFDictionaryRef wire = (CFDictionaryRef)CFDictionaryGetValue(reply, CFSTR("desc"));
            CFDictionaryRef out = NULL;
            if (wire && CFGetTypeID(wire) == CFDictionaryGetTypeID()) {
                out = da_desc_from_wire(wire);
            }
            CFRelease(reply);
            if (out) return out;
        }
    } else {
        if (name_s) CFRelease(name_s);
        if (req) CFRelease(req);
    }
    return da_probe_disk_description(bsd_name);
}

/* =========================================================================
 * Match Dictionary & Watch Key Filtering
 * ========================================================================= */

static bool da_desc_matches(CFDictionaryRef desc, CFDictionaryRef match) {
    if (!match || CFDictionaryGetCount(match) == 0) return true;
    if (!desc) return false;

    CFIndex n = CFDictionaryGetCount(match);
    const void **keys = (const void **)malloc((size_t)n * sizeof(void *));
    const void **vals = (const void **)malloc((size_t)n * sizeof(void *));
    bool ok = true;
    if (keys && vals) {
        CFDictionaryGetKeysAndValues(match, keys, vals);
        for (CFIndex i = 0; i < n; i++) {
            CFTypeRef dv = CFDictionaryGetValue(desc, keys[i]);
            if (vals[i] == kCFNull) {
                if (dv != NULL) { ok = false; break; }
            } else {
                if (!dv || !CFEqual(dv, vals[i])) { ok = false; break; }
            }
        }
    }
    free(keys);
    free(vals);
    return ok;
}

static bool da_keys_intersect_watch(CFArrayRef changed, CFArrayRef watch) {
    if (!watch || CFArrayGetCount(watch) == 0) return true;
    if (!changed || CFArrayGetCount(changed) == 0) return false;

    CFIndex nw = CFArrayGetCount(watch);
    CFIndex nc = CFArrayGetCount(changed);
    for (CFIndex i = 0; i < nc; i++) {
        CFTypeRef ck = CFArrayGetValueAtIndex(changed, i);
        for (CFIndex j = 0; j < nw; j++) {
            if (CFEqual(ck, CFArrayGetValueAtIndex(watch, j))) return true;
        }
    }
    return false;
}

/* =========================================================================
 * CFRuntime Classes & Initialization
 * ========================================================================= */

static da_session_core_t *da_core_create(void) {
    da_session_core_t *core = (da_session_core_t *)calloc(1, sizeof(*core));
    if (!core) return NULL;
    pthread_mutex_init(&core->lock, NULL);
    core->refcount = 1;
    core->evt_fd = -1;
    core->approval_fd = -1;
    return core;
}

static da_session_core_t *da_core_retain(da_session_core_t *core) {
    if (core) {
        __atomic_add_fetch(&core->refcount, 1, __ATOMIC_RELAXED);
    }
    return core;
}

static void da_core_release(da_session_core_t *core) {
    if (!core) return;
    if (__atomic_sub_fetch(&core->refcount, 1, __ATOMIC_ACQ_REL) == 0) {
        pthread_mutex_destroy(&core->lock);
        free(core);
    }
}

static const void *da_core_cf_retain(const void *info) {
    return da_core_retain((da_session_core_t *)info);
}

static void da_core_cf_release(const void *info) {
    da_core_release((da_session_core_t *)info);
}

static bool da_core_schedule_work(da_session_core_t *core, void (^work)(void));
static void da_session_schedule_work(DASessionRef session, void (^work)(void));

static void da_rl_source_perform(void *info) {
    da_session_core_t *core = (da_session_core_t *)info;
    if (!core) return;
    for (;;) {
        pthread_mutex_lock(&core->lock);
        da_rl_event_t *ev = core->rl_head;
        if (ev) {
            core->rl_head = ev->next;
            if (!core->rl_head) core->rl_tail = NULL;
        }
        pthread_mutex_unlock(&core->lock);
        if (!ev) break;
        if (ev->work) {
            ev->work();
            Block_release(ev->work);
        }
        free(ev);
    }
}

static void da_session_finalize(CFTypeRef cf) {
    DASessionRef s = (DASessionRef)cf;
    da_session_core_t *core = s->core;
    if (!core) return;

    pthread_mutex_lock(&core->lock);
    core->invalidated = true;
    int fd = core->evt_fd;
    core->evt_fd = -1;
    bool join_thread = s->evt_thread_started;
    s->evt_thread_started = false;
    int afd = core->approval_fd;
    core->approval_fd = -1;
    bool join_approval = s->approval_thread_started;
    s->approval_thread_started = false;
    pthread_mutex_unlock(&core->lock);

    if (fd >= 0) {
        shutdown(fd, SHUT_RDWR);
        close(fd);
    }
    if (join_thread) {
        pthread_join(s->evt_thread, NULL);
    }
    if (afd >= 0) {
        shutdown(afd, SHUT_RDWR);
        close(afd);
    }
    if (join_approval) {
        pthread_join(s->approval_thread, NULL);
    }

    pthread_mutex_lock(&core->lock);
    if (core->queue) {
        dispatch_release(core->queue);
        core->queue = NULL;
    }
    if (core->rl_source) {
        CFRunLoopSourceInvalidate(core->rl_source);
        CFRelease(core->rl_source);
        core->rl_source = NULL;
    }
    if (core->run_loop) {
        CFRelease(core->run_loop);
        core->run_loop = NULL;
    }
    if (core->run_loop_mode) {
        CFRelease(core->run_loop_mode);
        core->run_loop_mode = NULL;
    }
    da_rl_event_t *ev = core->rl_head;
    while (ev) {
        da_rl_event_t *nx = ev->next;
        if (ev->work) Block_release(ev->work);
        free(ev);
        ev = nx;
    }
    core->rl_head = core->rl_tail = NULL;

    da_callback_entry_t *cb = core->callbacks;
    while (cb) {
        da_callback_entry_t *nx = cb->next;
        if (cb->match) CFRelease(cb->match);
        if (cb->watch) CFRelease(cb->watch);
        if (cb->block) Block_release(cb->block);
        free(cb);
        cb = nx;
    }
    core->callbacks = NULL;
    pthread_mutex_unlock(&core->lock);

    s->core = NULL;
    da_core_release(core);
}

static void da_disk_finalize(CFTypeRef cf) {
    DADiskRef d = (DADiskRef)cf;
    if (d->cached_desc) {
        CFRelease(d->cached_desc);
        d->cached_desc = NULL;
    }
    if (d->session) {
        CFRelease(d->session);
        d->session = NULL;
    }
    if (d->core) {
        da_core_release(d->core);
        d->core = NULL;
    }
}

static Boolean da_disk_equal(CFTypeRef cf1, CFTypeRef cf2) {
    DADiskRef d1 = (DADiskRef)cf1;
    DADiskRef d2 = (DADiskRef)cf2;
    return strcmp(d1->bsd_name, d2->bsd_name) == 0;
}

static CFHashCode da_disk_hash(CFTypeRef cf) {
    DADiskRef d = (DADiskRef)cf;
    CFHashCode h = 5381;
    for (const char *p = d->bsd_name; *p; p++) {
        h = ((h << 5) + h) ^ (unsigned char)*p;
    }
    return h;
}

static CFStringRef da_disk_copy_desc(CFTypeRef cf) {
    DADiskRef d = (DADiskRef)cf;
    return CFStringCreateWithFormat(kCFAllocatorDefault, NULL,
                                    CFSTR("<DADisk %p [id = /dev/%s]>"),
                                    (const void *)d, d->bsd_name);
}

static void da_dissenter_finalize(CFTypeRef cf) {
    struct __DADissenter *ds = (struct __DADissenter *)cf;
    if (ds->status_string) {
        CFRelease(ds->status_string);
        ds->status_string = NULL;
    }
}

static const CFRuntimeClass __DASessionClass = {
    0,
    "DASession",
    NULL, NULL,
    da_session_finalize,
    NULL, NULL, NULL, NULL
};

static const CFRuntimeClass __DADiskClass = {
    0,
    "DADisk",
    NULL, NULL,
    da_disk_finalize,
    da_disk_equal,
    da_disk_hash,
    NULL,
    da_disk_copy_desc
};

static const CFRuntimeClass __DADissenterClass = {
    0,
    "DADissenter",
    NULL, NULL,
    da_dissenter_finalize,
    NULL, NULL, NULL, NULL
};

static void __da_initialize_impl(void) {
    __kDASessionTypeID   = _CFRuntimeRegisterClass(&__DASessionClass);
    __kDADiskTypeID      = _CFRuntimeRegisterClass(&__DADiskClass);
    __kDADissenterTypeID = _CFRuntimeRegisterClass(&__DADissenterClass);

    /* Initialize match dictionaries and watch arrays */
    {
        const void *k[] = { kDADiskDescriptionMediaWholeKey, kDADiskDescriptionMediaLeafKey };
        const void *v[] = { kCFBooleanTrue, kCFBooleanTrue };
        kDADiskDescriptionMatchMediaUnformatted = CFDictionaryCreate(
            kCFAllocatorDefault, k, v, 2,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    }
    {
        const void *k[] = { kDADiskDescriptionMediaWholeKey };
        const void *v[] = { kCFBooleanTrue };
        kDADiskDescriptionMatchMediaWhole = CFDictionaryCreate(
            kCFAllocatorDefault, k, v, 1,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    }
    {
        const void *k[] = { kDADiskDescriptionVolumeMountableKey };
        const void *v[] = { kCFBooleanTrue };
        kDADiskDescriptionMatchVolumeMountable = CFDictionaryCreate(
            kCFAllocatorDefault, k, v, 1,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    }
    {
        const void *k[] = { kDADiskDescriptionMediaLeafKey, kDADiskDescriptionVolumeMountableKey };
        const void *v[] = { kCFBooleanTrue, kCFBooleanFalse };
        kDADiskDescriptionMatchVolumeUnrecognized = CFDictionaryCreate(
            kCFAllocatorDefault, k, v, 2,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    }
    {
        const void *v[] = { kDADiskDescriptionVolumeNameKey };
        kDADiskDescriptionWatchVolumeName = CFArrayCreate(
            kCFAllocatorDefault, v, 1, &kCFTypeArrayCallBacks);
    }
    {
        const void *v[] = { kDADiskDescriptionVolumePathKey };
        kDADiskDescriptionWatchVolumePath = CFArrayCreate(
            kCFAllocatorDefault, v, 1, &kCFTypeArrayCallBacks);
    }
}

__attribute__((constructor))
static void __da_ctor(void) {
    pthread_once(&__da_init_once, __da_initialize_impl);
}

static void da_ensure_init(void) {
    pthread_once(&__da_init_once, __da_initialize_impl);
}

/* =========================================================================
 * Session Work Scheduling & Background Event Thread
 * ========================================================================= */

static bool da_core_schedule_work(da_session_core_t *core, void (^work)(void)) {
    if (!core || !work) return false;
    pthread_mutex_lock(&core->lock);
    if (core->invalidated) {
        pthread_mutex_unlock(&core->lock);
        return false;
    }
    if (core->queue) {
        dispatch_queue_t q = core->queue;
        dispatch_retain(q);
        pthread_mutex_unlock(&core->lock);
        dispatch_async(q, work);
        dispatch_release(q);
        return true;
    }
    if (core->run_loop && core->rl_source) {
        da_rl_event_t *ev = (da_rl_event_t *)calloc(1, sizeof(*ev));
        if (!ev) {
            pthread_mutex_unlock(&core->lock);
            return false;
        }
        ev->work = Block_copy(work);
        if (core->rl_tail) core->rl_tail->next = ev;
        else core->rl_head = ev;
        core->rl_tail = ev;
        CFRunLoopSourceSignal(core->rl_source);
        CFRunLoopWakeUp(core->run_loop);
        pthread_mutex_unlock(&core->lock);
        return true;
    }
    pthread_mutex_unlock(&core->lock);
    /* Fallback if unscheduled: invoke asynchronously on global queue so callers don't deadlock */
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), work);
    return true;
}

static void da_session_schedule_work(DASessionRef session, void (^work)(void)) {
    if (!session || !session->core) return;
    (void)da_core_schedule_work(session->core, work);
}

static DADiskRef da_disk_create_with_core(CFAllocatorRef allocator,
                                          DASessionRef session,
                                          da_session_core_t *core,
                                          const char *bsd_name,
                                          CFDictionaryRef snapshot_desc) {
    da_ensure_init();
    char norm[64];
    if (!da_normalize_bsd_name(bsd_name, norm, sizeof(norm))) return NULL;

    CFIndex extra = (CFIndex)(sizeof(struct __DADisk) - sizeof(CFRuntimeBase));
    DADiskRef disk = (DADiskRef)_CFRuntimeCreateInstance(allocator, __kDADiskTypeID, extra, NULL);
    if (!disk) return NULL;
    memset((uint8_t *)disk + sizeof(CFRuntimeBase), 0, (size_t)extra);

    if (session) {
        disk->session = (DASessionRef)CFRetain(session);
        if (!core) core = session->core;
    }
    if (core) {
        disk->core = da_core_retain(core);
    }
    snprintf(disk->bsd_name, sizeof(disk->bsd_name), "%s", norm);
    if (snapshot_desc) {
        disk->cached_desc = CFDictionaryCreateCopy(kCFAllocatorDefault, snapshot_desc);
    }
    disk->options = kDADiskOptionDefault;
    return disk;
}

static DADiskRef da_disk_create_internal(CFAllocatorRef allocator,
                                         DASessionRef session,
                                         const char *bsd_name,
                                         CFDictionaryRef snapshot_desc) {
    return da_disk_create_with_core(allocator, session, session ? session->core : NULL,
                                    bsd_name, snapshot_desc);
}

static void da_session_deliver_event(da_session_core_t *core,
                                     uint32_t evt_type,
                                     const char *bsd_name,
                                     CFDictionaryRef desc,
                                     CFArrayRef changed_keys) {
    if (!core || !bsd_name || !desc) return;

    pthread_mutex_lock(&core->lock);
    bool stopped = core->invalidated;
    pthread_mutex_unlock(&core->lock);
    if (stopped) return;

    da_core_retain(core);
    CFRetain(desc);
    if (changed_keys) CFRetain(changed_keys);
    char *bsd_copy = strdup(bsd_name);

    bool scheduled = da_core_schedule_work(core, ^{
        pthread_mutex_lock(&core->lock);
        bool inv = core->invalidated;
        pthread_mutex_unlock(&core->lock);
        if (!inv) {
            DADiskRef disk = bsd_copy ? da_disk_create_with_core(kCFAllocatorDefault, NULL, core, bsd_copy, desc) : NULL;
            if (disk) {
                /* Snapshot matching callbacks under lock */
                pthread_mutex_lock(&core->lock);
                size_t cap = 16, count = 0;
                da_callback_entry_t *snap = NULL;
                if (!core->invalidated) {
                    snap = (da_callback_entry_t *)malloc(cap * sizeof(*snap));
                    if (snap) {
                        for (da_callback_entry_t *cb = core->callbacks; cb; cb = cb->next) {
                            bool want = false;
                            if (evt_type == DA_EVT_DISK_APPEARED && cb->kind == DA_CB_APPEARED) want = true;
                            else if (evt_type == DA_EVT_DISK_DISAPPEARED && cb->kind == DA_CB_DISAPPEARED) want = true;
                            else if (evt_type == DA_EVT_DISK_DESC_CHANGED && cb->kind == DA_CB_DESC_CHANGED) want = true;
                            if (!want) continue;
                            if (!da_desc_matches(desc, cb->match)) continue;
                            if (evt_type == DA_EVT_DISK_DESC_CHANGED &&
                                !da_keys_intersect_watch(changed_keys, cb->watch)) continue;
                            if (count == cap) {
                                size_t next_cap = cap * 2;
                                da_callback_entry_t *next_snap =
                                    (da_callback_entry_t *)realloc(snap, next_cap * sizeof(*snap));
                                if (!next_snap) break;
                                snap = next_snap;
                                cap = next_cap;
                            }
                            snap[count] = *cb;
                            if (snap[count].block) snap[count].block = Block_copy(cb->block);
                            count++;
                        }
                    }
                }
                pthread_mutex_unlock(&core->lock);

                for (size_t i = 0; i < count; i++) {
                    if (evt_type == DA_EVT_DISK_APPEARED) {
                        if (snap[i].block) {
                            ((void (^)(DADiskRef))snap[i].block)(disk);
                        } else if (snap[i].fn) {
                            ((DADiskAppearedCallback)snap[i].fn)(disk, snap[i].context);
                        }
                    } else if (evt_type == DA_EVT_DISK_DISAPPEARED) {
                        if (snap[i].block) {
                            ((void (^)(DADiskRef))snap[i].block)(disk);
                        } else if (snap[i].fn) {
                            ((DADiskDisappearedCallback)snap[i].fn)(disk, snap[i].context);
                        }
                    } else if (evt_type == DA_EVT_DISK_DESC_CHANGED) {
                        CFArrayRef keys_arg = changed_keys;
                        if (!keys_arg) {
                            keys_arg = CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
                        } else {
                            CFRetain(keys_arg);
                        }
                        if (snap[i].block) {
                            ((void (^)(DADiskRef, CFArrayRef))snap[i].block)(disk, keys_arg);
                        } else if (snap[i].fn) {
                            ((DADiskDescriptionChangedCallback)snap[i].fn)(disk, keys_arg, snap[i].context);
                        }
                        CFRelease(keys_arg);
                    }
                    if (snap[i].block) Block_release(snap[i].block);
                }
                free(snap);
                CFRelease(disk);
            }
        }
        free(bsd_copy);
        if (changed_keys) CFRelease(changed_keys);
        CFRelease(desc);
        da_core_release(core);
    });

    if (!scheduled) {
        free(bsd_copy);
        if (changed_keys) CFRelease(changed_keys);
        CFRelease(desc);
        da_core_release(core);
    }
}

static void *da_session_event_thread(void *arg) {
    da_session_core_t *core = (da_session_core_t *)arg;
    for (;;) {
        pthread_mutex_lock(&core->lock);
        bool stop = core->invalidated;
        int fd = core->evt_fd;
        pthread_mutex_unlock(&core->lock);
        if (stop || fd < 0) break;

        da_msg_hdr_t hdr;
        if (da_read_full(fd, &hdr, sizeof(hdr)) != 0 ||
            hdr.magic != DA_PROTO_MAGIC ||
            hdr.payload_len > DA_MAX_PAYLOAD) {
            break;
        }
        if (hdr.payload_len == 0) continue;

        void *buf = malloc(hdr.payload_len);
        if (!buf) break;
        if (da_read_full(fd, buf, hdr.payload_len) != 0) {
            free(buf);
            break;
        }

        CFPropertyListRef pl = da_deserialize_plist(buf, hdr.payload_len);
        free(buf);
        if (!pl || CFGetTypeID(pl) != CFDictionaryGetTypeID()) {
            if (pl) CFRelease(pl);
            continue;
        }

        CFDictionaryRef evt = (CFDictionaryRef)pl;
        CFStringRef bsd_s = (CFStringRef)CFDictionaryGetValue(evt, CFSTR("bsd"));
        CFDictionaryRef wire = (CFDictionaryRef)CFDictionaryGetValue(evt, CFSTR("desc"));
        CFArrayRef keys = (CFArrayRef)CFDictionaryGetValue(evt, CFSTR("keys"));
        if (bsd_s && CFGetTypeID(bsd_s) == CFStringGetTypeID() &&
            wire && CFGetTypeID(wire) == CFDictionaryGetTypeID()) {
            char bsd[64];
            if (CFStringGetCString(bsd_s, bsd, sizeof(bsd), kCFStringEncodingUTF8)) {
                CFDictionaryRef live = da_desc_from_wire(wire);
                if (live) {
                    da_session_deliver_event(core, hdr.type, bsd, live,
                        (keys && CFGetTypeID(keys) == CFArrayGetTypeID()) ? keys : NULL);
                    CFRelease(live);
                }
            }
        }
        CFRelease(evt);
    }
    da_core_release(core);
    return NULL;
}

static DADissenterRef da_check_local_approvals_core(da_session_core_t *core,
                                                    da_cb_kind_t kind,
                                                    DADiskRef disk);
static DADissenterRef da_check_local_approvals(DASessionRef session,
                                               da_cb_kind_t kind,
                                               DADiskRef disk);

static uint32_t da_session_approval_mask_locked(da_session_core_t *core) {
    uint32_t mask = 0;
    for (da_callback_entry_t *cb = core->callbacks; cb; cb = cb->next) {
        if (cb->kind == DA_CB_MOUNT_APPROVAL) mask |= DA_APPROVAL_MOUNT;
        else if (cb->kind == DA_CB_UNMOUNT_APPROVAL) mask |= DA_APPROVAL_UNMOUNT;
        else if (cb->kind == DA_CB_EJECT_APPROVAL) mask |= DA_APPROVAL_EJECT;
    }
    return mask;
}

static void *da_session_approval_thread(void *arg) {
    da_session_core_t *core = (da_session_core_t *)arg;
    for (;;) {
        pthread_mutex_lock(&core->lock);
        bool stop = core->invalidated;
        int fd = core->approval_fd;
        pthread_mutex_unlock(&core->lock);
        if (stop || fd < 0) break;

        da_msg_hdr_t hdr;
        if (da_read_full(fd, &hdr, sizeof(hdr)) != 0 ||
            hdr.magic != DA_PROTO_MAGIC ||
            hdr.payload_len > DA_MAX_PAYLOAD) {
            break;
        }
        CFDictionaryRef evt = NULL;
        if (hdr.payload_len > 0) {
            void *buf = malloc(hdr.payload_len);
            if (!buf) break;
            if (da_read_full(fd, buf, hdr.payload_len) != 0) {
                free(buf);
                break;
            }
            CFPropertyListRef pl = da_deserialize_plist(buf, hdr.payload_len);
            free(buf);
            if (pl && CFGetTypeID(pl) == CFDictionaryGetTypeID()) {
                evt = (CFDictionaryRef)pl;
            } else if (pl) {
                CFRelease(pl);
            }
        }

        da_cb_kind_t kind = (da_cb_kind_t)0;
        if (hdr.type == DA_EVT_APPROVAL_MOUNT) kind = DA_CB_MOUNT_APPROVAL;
        else if (hdr.type == DA_EVT_APPROVAL_UNMOUNT) kind = DA_CB_UNMOUNT_APPROVAL;
        else if (hdr.type == DA_EVT_APPROVAL_EJECT) kind = DA_CB_EJECT_APPROVAL;

        int32_t status = kDAReturnSuccess;
        CFStringRef msg = NULL;
        if (kind != 0 && evt) {
            CFStringRef bsd_s = (CFStringRef)CFDictionaryGetValue(evt, CFSTR("bsd"));
            CFDictionaryRef wire = (CFDictionaryRef)CFDictionaryGetValue(evt, CFSTR("desc"));
            if (bsd_s && CFGetTypeID(bsd_s) == CFStringGetTypeID()) {
                char bsd[64];
                if (CFStringGetCString(bsd_s, bsd, sizeof(bsd), kCFStringEncodingUTF8)) {
                    CFDictionaryRef live = (wire && CFGetTypeID(wire) == CFDictionaryGetTypeID())
                        ? da_desc_from_wire(wire) : NULL;
                    CFDictionaryRef empty_desc = NULL;
                    if (!live) {
                        empty_desc = CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0,
                            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                    }
                    DADiskRef disk = da_disk_create_with_core(kCFAllocatorDefault, NULL, core, bsd,
                                                              live ? live : empty_desc);
                    if (live) CFRelease(live);
                    if (empty_desc) CFRelease(empty_desc);
                    if (disk) {
                        DADissenterRef ds = da_check_local_approvals_core(core, kind, disk);
                        if (ds) {
                            status = (int32_t)DADissenterGetStatus(ds);
                            if (status == kDAReturnSuccess) status = kDAReturnBusy;
                            CFStringRef dmsg = DADissenterGetStatusString(ds);
                            if (dmsg) msg = (CFStringRef)CFRetain(dmsg);
                            CFRelease(ds);
                        }
                        CFRelease(disk);
                    }
                }
            }
        }
        if (evt) CFRelease(evt);

        CFMutableDictionaryRef rep = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 2,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFNumberRef stn = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &status);
        CFDictionarySetValue(rep, CFSTR("status"), stn);
        CFRelease(stn);
        if (msg) {
            CFDictionarySetValue(rep, CFSTR("message"), msg);
            CFRelease(msg);
        }
        CFDataRef pdata = da_serialize_plist(rep);
        CFRelease(rep);
        if (pdata) {
            (void)da_send_frame(fd, DA_MSG_APPROVAL_REPLY, hdr.req_id,
                                CFDataGetBytePtr(pdata), (uint32_t)CFDataGetLength(pdata));
            CFRelease(pdata);
        }
    }
    da_core_release(core);
    return NULL;
}

static void da_session_sync_approvals(DASessionRef session) {
    if (!session || !session->core) return;
    da_session_core_t *core = session->core;
    pthread_mutex_lock(&core->lock);
    if (core->invalidated) {
        pthread_mutex_unlock(&core->lock);
        return;
    }
    uint32_t mask = da_session_approval_mask_locked(core);
    if (mask == 0 && !session->approval_thread_started) {
        pthread_mutex_unlock(&core->lock);
        return;
    }

    int32_t m32 = (int32_t)mask;
    CFMutableDictionaryRef req = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef mn = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &m32);
    CFDictionarySetValue(req, CFSTR("mask"), mn);
    CFRelease(mn);
    CFDataRef pdata = da_serialize_plist(req);
    CFRelease(req);
    if (!pdata) {
        pthread_mutex_unlock(&core->lock);
        return;
    }

    if (!session->approval_thread_started) {
        int fd = da_connect_daemon();
        if (fd >= 0) {
            if (da_send_frame(fd, DA_MSG_REGISTER_APPROVAL, 1,
                              CFDataGetBytePtr(pdata), (uint32_t)CFDataGetLength(pdata)) == 0) {
                /* Wait for synchronous registration ack before spawning approval thread */
                da_msg_hdr_t ahdr;
                bool ack_ok = false;
                if (da_read_full(fd, &ahdr, sizeof(ahdr)) == 0 &&
                    ahdr.magic == DA_PROTO_MAGIC &&
                    ahdr.payload_len <= DA_MAX_PAYLOAD) {
                    if (ahdr.payload_len > 0) {
                        void *abuf = malloc(ahdr.payload_len);
                        if (abuf) {
                            ack_ok = (da_read_full(fd, abuf, ahdr.payload_len) == 0);
                            free(abuf);
                        }
                    } else {
                        ack_ok = true;
                    }
                }
                if (ack_ok) {
                    core->approval_fd = fd;
                    da_core_retain(core);
                    if (pthread_create(&session->approval_thread, NULL,
                                       da_session_approval_thread, core) == 0) {
                        session->approval_thread_started = true;
                    } else {
                        da_core_release(core);
                        close(fd);
                        core->approval_fd = -1;
                    }
                } else {
                    close(fd);
                }
            } else {
                close(fd);
            }
        }
    } else if (core->approval_fd >= 0) {
        (void)da_send_frame(core->approval_fd, DA_MSG_REGISTER_APPROVAL, 0,
                            CFDataGetBytePtr(pdata), (uint32_t)CFDataGetLength(pdata));
    }
    CFRelease(pdata);
    pthread_mutex_unlock(&core->lock);
}

static void da_session_ensure_subscribed(DASessionRef session) {
    if (!session || !session->core) return;
    da_session_core_t *core = session->core;
    pthread_mutex_lock(&core->lock);
    if (core->invalidated || session->evt_thread_started) {
        pthread_mutex_unlock(&core->lock);
        return;
    }
    int fd = da_connect_daemon();
    if (fd >= 0) {
        if (da_send_frame(fd, DA_MSG_SUBSCRIBE, 0, NULL, 0) == 0) {
            core->evt_fd = fd;
            da_core_retain(core);
            if (pthread_create(&session->evt_thread, NULL, da_session_event_thread, core) == 0) {
                session->evt_thread_started = true;
            } else {
                da_core_release(core);
                close(fd);
                core->evt_fd = -1;
            }
        } else {
            close(fd);
        }
    }
    pthread_mutex_unlock(&core->lock);
}

static void da_session_flush_initial_appeared(DASessionRef session) {
    if (!session || !session->core) return;
    da_session_core_t *core = session->core;
    pthread_mutex_lock(&core->lock);
    bool is_scheduled = (core->queue != NULL || core->run_loop != NULL);
    bool has_pending = false;
    for (da_callback_entry_t *cb = core->callbacks; cb; cb = cb->next) {
        if (cb->kind == DA_CB_APPEARED && !cb->initial_sent) {
            has_pending = true;
            break;
        }
    }
    if (!is_scheduled || !has_pending) {
        pthread_mutex_unlock(&core->lock);
        return;
    }

    /* Collect pending appeared callbacks and mark them sent */
    size_t cap = 8, count = 0;
    da_callback_entry_t *pending = (da_callback_entry_t *)malloc(cap * sizeof(*pending));
    for (da_callback_entry_t *cb = core->callbacks; cb; cb = cb->next) {
        if (cb->kind == DA_CB_APPEARED && !cb->initial_sent) {
            cb->initial_sent = true;
            if (count == cap) {
                cap *= 2;
                pending = (da_callback_entry_t *)realloc(pending, cap * sizeof(*pending));
            }
            pending[count] = *cb;
            if (pending[count].match) CFRetain(pending[count].match);
            if (pending[count].block) pending[count].block = Block_copy(cb->block);
            count++;
        }
    }
    pthread_mutex_unlock(&core->lock);

    if (count == 0) {
        free(pending);
        return;
    }

    CFDictionaryRef all_disks = da_fetch_all_disks_live();
    if (!all_disks) {
        for (size_t i = 0; i < count; i++) {
            if (pending[i].match) CFRelease(pending[i].match);
            if (pending[i].block) Block_release(pending[i].block);
        }
        free(pending);
        return;
    }

    CFRetain(session);
    bool scheduled = da_core_schedule_work(core, ^{
        CFIndex n = CFDictionaryGetCount(all_disks);
        if (n > 0) {
            const void **keys = (const void **)malloc((size_t)n * sizeof(void *));
            const void **vals = (const void **)malloc((size_t)n * sizeof(void *));
            if (keys && vals) {
                CFDictionaryGetKeysAndValues(all_disks, keys, vals);
                for (CFIndex d = 0; d < n; d++) {
                    char bsd[64];
                    if (!CFStringGetCString((CFStringRef)keys[d], bsd, sizeof(bsd), kCFStringEncodingUTF8))
                        continue;
                    CFDictionaryRef desc = (CFDictionaryRef)vals[d];
                    DADiskRef disk = da_disk_create_internal(kCFAllocatorDefault, session, bsd, desc);
                    if (!disk) continue;
                    for (size_t i = 0; i < count; i++) {
                        if (!da_desc_matches(desc, pending[i].match)) continue;
                        if (pending[i].block) {
                            ((void (^)(DADiskRef))pending[i].block)(disk);
                        } else if (pending[i].fn) {
                            ((DADiskAppearedCallback)pending[i].fn)(disk, pending[i].context);
                        }
                    }
                    CFRelease(disk);
                }
            }
            free(keys);
            free(vals);
        }
        for (size_t i = 0; i < count; i++) {
            if (pending[i].match) CFRelease(pending[i].match);
            if (pending[i].block) Block_release(pending[i].block);
        }
        free(pending);
        CFRelease(all_disks);
        CFRelease(session);
    });
    if (!scheduled) {
        for (size_t i = 0; i < count; i++) {
            if (pending[i].match) CFRelease(pending[i].match);
            if (pending[i].block) Block_release(pending[i].block);
        }
        free(pending);
        CFRelease(all_disks);
        CFRelease(session);
    }
}

/* =========================================================================
 * DASession & DAApprovalSession Public API
 * ========================================================================= */

CFTypeID DASessionGetTypeID(void) {
    da_ensure_init();
    return __kDASessionTypeID;
}

DASessionRef DASessionCreate(CFAllocatorRef allocator) {
    da_ensure_init();
    CFIndex extra = (CFIndex)(sizeof(struct __DASession) - sizeof(CFRuntimeBase));
    DASessionRef s = (DASessionRef)_CFRuntimeCreateInstance(allocator, __kDASessionTypeID, extra, NULL);
    if (!s) return NULL;
    memset((uint8_t *)s + sizeof(CFRuntimeBase), 0, (size_t)extra);
    s->core = da_core_create();
    if (!s->core) {
        CFRelease(s);
        return NULL;
    }
    return s;
}

void DASessionScheduleWithRunLoop(DASessionRef session,
                                  CFRunLoopRef runLoop,
                                  CFStringRef runLoopMode) {
    if (!session || !session->core || !runLoop || !runLoopMode) return;
    da_session_core_t *core = session->core;
    pthread_mutex_lock(&core->lock);
    if (!core->rl_source) {
        CFRunLoopSourceContext ctx;
        memset(&ctx, 0, sizeof(ctx));
        ctx.version = 0;
        ctx.info = core;
        ctx.retain = da_core_cf_retain;
        ctx.release = da_core_cf_release;
        ctx.perform = da_rl_source_perform;
        core->rl_source = CFRunLoopSourceCreate(kCFAllocatorDefault, 0, &ctx);
    }
    if (core->run_loop) CFRelease(core->run_loop);
    if (core->run_loop_mode) CFRelease(core->run_loop_mode);
    core->run_loop = (CFRunLoopRef)CFRetain(runLoop);
    core->run_loop_mode = (CFStringRef)CFRetain(runLoopMode);
    if (core->rl_source) {
        CFRunLoopAddSource(runLoop, core->rl_source, runLoopMode);
    }
    pthread_mutex_unlock(&core->lock);

    da_session_ensure_subscribed(session);
    da_session_flush_initial_appeared(session);
}

void DASessionUnscheduleFromRunLoop(DASessionRef session,
                                    CFRunLoopRef runLoop,
                                    CFStringRef runLoopMode) {
    if (!session || !session->core || !runLoop || !runLoopMode) return;
    da_session_core_t *core = session->core;
    pthread_mutex_lock(&core->lock);
    if (core->rl_source) {
        CFRunLoopRemoveSource(runLoop, core->rl_source, runLoopMode);
    }
    if (core->run_loop == runLoop) {
        CFRelease(core->run_loop);
        core->run_loop = NULL;
    }
    if (core->run_loop_mode) {
        CFRelease(core->run_loop_mode);
        core->run_loop_mode = NULL;
    }
    pthread_mutex_unlock(&core->lock);
}

void DASessionSetDispatchQueue(DASessionRef session, dispatch_queue_t queue) {
    if (!session || !session->core) return;
    da_session_core_t *core = session->core;
    pthread_mutex_lock(&core->lock);
    if (core->queue) {
        dispatch_release(core->queue);
        core->queue = NULL;
    }
    if (queue) {
        dispatch_retain(queue);
        core->queue = queue;
    }
    pthread_mutex_unlock(&core->lock);

    if (queue) {
        da_session_ensure_subscribed(session);
        da_session_flush_initial_appeared(session);
    }
}

void DASessionKeepAlive(DASessionRef session, dispatch_queue_t queue) {
    DASessionSetDispatchQueue(session, queue);
}

CFTypeID DAApprovalSessionGetTypeID(void) {
    return DASessionGetTypeID();
}

DAApprovalSessionRef DAApprovalSessionCreate(CFAllocatorRef allocator) {
    return DASessionCreate(allocator);
}

void DAApprovalSessionScheduleWithRunLoop(DAApprovalSessionRef session,
                                          CFRunLoopRef runLoop,
                                          CFStringRef runLoopMode) {
    DASessionScheduleWithRunLoop(session, runLoop, runLoopMode);
}

void DAApprovalSessionUnscheduleFromRunLoop(DAApprovalSessionRef session,
                                            CFRunLoopRef runLoop,
                                            CFStringRef runLoopMode) {
    DASessionUnscheduleFromRunLoop(session, runLoop, runLoopMode);
}

/* =========================================================================
 * DADissenter Public API
 * ========================================================================= */

CFTypeID DADissenterGetTypeID(void) {
    da_ensure_init();
    return __kDADissenterTypeID;
}

DADissenterRef DADissenterCreate(CFAllocatorRef allocator,
                                 DAReturn status,
                                 CFStringRef string) {
    da_ensure_init();
    CFIndex extra = (CFIndex)(sizeof(struct __DADissenter) - sizeof(CFRuntimeBase));
    struct __DADissenter *ds = (struct __DADissenter *)_CFRuntimeCreateInstance(
        allocator, __kDADissenterTypeID, extra, NULL);
    if (!ds) {
        abort();
    }
    memset((uint8_t *)ds + sizeof(CFRuntimeBase), 0, (size_t)extra);
    ds->status = status;
    ds->status_string = string ? CFStringCreateCopy(allocator, string) : NULL;
    ds->pid = getpid();
    return (DADissenterRef)ds;
}

DAReturn DADissenterGetStatus(DADissenterRef dissenter) {
    if (!dissenter) return kDAReturnSuccess;
    return dissenter->status;
}

CFStringRef DADissenterGetStatusString(DADissenterRef dissenter) {
    if (!dissenter) return NULL;
    return dissenter->status_string;
}

pid_t DADissenterGetProcessID(DADissenterRef dissenter) {
    if (!dissenter) return 0;
    return dissenter->pid;
}

/* =========================================================================
 * DADisk Public API
 * ========================================================================= */

CFTypeID DADiskGetTypeID(void) {
    da_ensure_init();
    return __kDADiskTypeID;
}

DADiskRef DADiskCreateFromBSDName(CFAllocatorRef allocator,
                                  DASessionRef session,
                                  const char *name) {
    if (!session || !name) return NULL;
    return da_disk_create_internal(allocator, session, name, NULL);
}

DADiskRef DADiskCreateFromIOMedia(CFAllocatorRef allocator,
                                  DASessionRef session,
                                  io_service_t media) {
    if (!session || media == IO_OBJECT_NULL) return NULL;
    CFTypeRef prop = IORegistryEntryCreateCFProperty(media, CFSTR("BSD Name"), kCFAllocatorDefault, 0);
    if (!prop) return NULL;
    DADiskRef disk = NULL;
    if (CFGetTypeID(prop) == CFStringGetTypeID()) {
        char bsd[64];
        if (CFStringGetCString((CFStringRef)prop, bsd, sizeof(bsd), kCFStringEncodingUTF8)) {
            disk = da_disk_create_internal(allocator, session, bsd, NULL);
        }
    }
    CFRelease(prop);
    return disk;
}

DADiskRef DADiskCreateFromVolumePath(CFAllocatorRef allocator,
                                     DASessionRef session,
                                     CFURLRef path) {
    if (!session || !path) return NULL;
    char posix_path[PATH_MAX];
    if (!CFURLGetFileSystemRepresentation(path, true, (UInt8 *)posix_path, sizeof(posix_path))) {
        return NULL;
    }
    struct statfs st;
    if (statfs(posix_path, &st) != 0) {
        return NULL;
    }
    char bsd[64];
    if (!da_resolve_mount_bsd_name(st.f_mntfromname, st.f_mntonname, bsd, sizeof(bsd))) {
        return NULL;
    }
    return da_disk_create_internal(allocator, session, bsd, NULL);
}

const char *DADiskGetBSDName(DADiskRef disk) {
    if (!disk) return NULL;
    return disk->bsd_name;
}

io_service_t DADiskCopyIOMedia(DADiskRef disk) {
    if (!disk || !disk->bsd_name[0]) return IO_OBJECT_NULL;
    CFMutableDictionaryRef matching = IOBSDNameMatching(kIOMasterPortDefault, 0, disk->bsd_name);
    if (!matching) return IO_OBJECT_NULL;
    return IOServiceGetMatchingService(kIOMasterPortDefault, matching);
}

CFDictionaryRef DADiskCopyDescription(DADiskRef disk) {
    if (!disk) return NULL;
    if (disk->cached_desc) {
        return CFDictionaryCreateCopy(kCFAllocatorDefault, disk->cached_desc);
    }
    return da_fetch_disk_desc_live(disk->bsd_name);
}

DADiskRef DADiskCopyWholeDisk(DADiskRef disk) {
    if (!disk) return NULL;
    char whole[64];
    if (!da_whole_disk_name(disk->bsd_name, whole, sizeof(whole))) return NULL;
    return da_disk_create_internal(CFGetAllocator(disk), disk->session, whole, NULL);
}

DADiskOptions DADiskGetOptions(DADiskRef disk) {
    return disk ? disk->options : kDADiskOptionDefault;
}

DAReturn DADiskSetOptions(DADiskRef disk, DADiskOptions options, Boolean value) {
    if (!disk) return kDAReturnBadArgument;
    if (value) disk->options |= options;
    else disk->options &= ~options;
    return kDAReturnSuccess;
}

/* =========================================================================
 * Callback Registration & Unregistration
 * ========================================================================= */

static void da_register_cb_internal(DASessionRef session,
                                    da_cb_kind_t kind,
                                    CFDictionaryRef match,
                                    CFArrayRef watch,
                                    CFIndex order,
                                    void *fn,
                                    void *context,
                                    void *block) {
    if (!session || !session->core || (!fn && !block)) return;
    da_session_core_t *core = session->core;
    da_callback_entry_t *e = (da_callback_entry_t *)calloc(1, sizeof(*e));
    if (!e) return;
    e->kind = kind;
    e->fn = fn;
    e->context = context;
    e->block = block ? Block_copy(block) : NULL;
    e->match = match ? CFDictionaryCreateCopy(kCFAllocatorDefault, match) : NULL;
    e->watch = watch ? CFArrayCreateCopy(kCFAllocatorDefault, watch) : NULL;
    e->order = order;

    pthread_mutex_lock(&core->lock);
    e->next = core->callbacks;
    core->callbacks = e;
    pthread_mutex_unlock(&core->lock);

    if (kind == DA_CB_APPEARED) {
        da_session_flush_initial_appeared(session);
    } else if (kind == DA_CB_MOUNT_APPROVAL ||
               kind == DA_CB_UNMOUNT_APPROVAL ||
               kind == DA_CB_EJECT_APPROVAL) {
        da_session_sync_approvals(session);
    }
}

void DARegisterDiskAppearedCallback(DASessionRef session,
                                    CFDictionaryRef match,
                                    DADiskAppearedCallback callback,
                                    void *context) {
    da_register_cb_internal(session, DA_CB_APPEARED, match, NULL, 0,
                            (void *)callback, context, NULL);
}

void DARegisterDiskAppearedCallbackBlock(DASessionRef session,
                                         CFDictionaryRef match,
                                         void (^block)(DADiskRef disk)) {
    da_register_cb_internal(session, DA_CB_APPEARED, match, NULL, 0,
                            NULL, NULL, (void *)block);
}

void DARegisterDiskDescriptionChangedCallback(DASessionRef session,
                                              CFDictionaryRef match,
                                              CFArrayRef watch,
                                              DADiskDescriptionChangedCallback callback,
                                              void *context) {
    da_register_cb_internal(session, DA_CB_DESC_CHANGED, match, watch, 0,
                            (void *)callback, context, NULL);
}

void DARegisterDiskDescriptionChangedCallbackBlock(DASessionRef session,
                                                   CFDictionaryRef match,
                                                   CFArrayRef watch,
                                                   void (^block)(DADiskRef disk, CFArrayRef keys)) {
    da_register_cb_internal(session, DA_CB_DESC_CHANGED, match, watch, 0,
                            NULL, NULL, (void *)block);
}

void DARegisterDiskDisappearedCallback(DASessionRef session,
                                       CFDictionaryRef match,
                                       DADiskDisappearedCallback callback,
                                       void *context) {
    da_register_cb_internal(session, DA_CB_DISAPPEARED, match, NULL, 0,
                            (void *)callback, context, NULL);
}

void DARegisterDiskDisappearedCallbackBlock(DASessionRef session,
                                            CFDictionaryRef match,
                                            void (^block)(DADiskRef disk)) {
    da_register_cb_internal(session, DA_CB_DISAPPEARED, match, NULL, 0,
                            NULL, NULL, (void *)block);
}

void DARegisterDiskMountApprovalCallback(DASessionRef session,
                                         CFDictionaryRef match,
                                         DADiskMountApprovalCallback callback,
                                         void *context) {
    da_register_cb_internal(session, DA_CB_MOUNT_APPROVAL, match, NULL, 0,
                            (void *)callback, context, NULL);
}

void DARegisterDiskMountApprovalCallbackBlock(DASessionRef session,
                                              CFDictionaryRef match,
                                              DADissenterRef (^block)(DADiskRef disk)) {
    da_register_cb_internal(session, DA_CB_MOUNT_APPROVAL, match, NULL, 0,
                            NULL, NULL, (void *)block);
}

void DARegisterDiskUnmountApprovalCallback(DASessionRef session,
                                           CFDictionaryRef match,
                                           DADiskUnmountApprovalCallback callback,
                                           void *context) {
    da_register_cb_internal(session, DA_CB_UNMOUNT_APPROVAL, match, NULL, 0,
                            (void *)callback, context, NULL);
}

void DARegisterDiskUnmountApprovalCallbackBlock(DASessionRef session,
                                                CFDictionaryRef match,
                                                DADissenterRef (^block)(DADiskRef disk)) {
    da_register_cb_internal(session, DA_CB_UNMOUNT_APPROVAL, match, NULL, 0,
                            NULL, NULL, (void *)block);
}

void DARegisterDiskEjectApprovalCallback(DASessionRef session,
                                         CFDictionaryRef match,
                                         DADiskEjectApprovalCallback callback,
                                         void *context) {
    da_register_cb_internal(session, DA_CB_EJECT_APPROVAL, match, NULL, 0,
                            (void *)callback, context, NULL);
}

void DARegisterDiskEjectApprovalCallbackBlock(DASessionRef session,
                                              CFDictionaryRef match,
                                              DADissenterRef (^block)(DADiskRef disk)) {
    da_register_cb_internal(session, DA_CB_EJECT_APPROVAL, match, NULL, 0,
                            NULL, NULL, (void *)block);
}

void DARegisterDiskPeekCallback(DASessionRef session,
                                CFDictionaryRef match,
                                CFIndex order,
                                DADiskPeekCallback callback,
                                void *context) {
    da_register_cb_internal(session, DA_CB_PEEK, match, NULL, order,
                            (void *)callback, context, NULL);
}

void DARegisterDiskPeekCallbackBlock(DASessionRef session,
                                     CFDictionaryRef match,
                                     CFIndex order,
                                     void (^block)(DADiskRef disk)) {
    da_register_cb_internal(session, DA_CB_PEEK, match, NULL, order,
                            NULL, NULL, (void *)block);
}

void DARegisterDiskListCompleteCallback(DASessionRef session,
                                        void (*callback)(void *context),
                                        void *context) {
    da_register_cb_internal(session, DA_CB_LIST_COMPLETE, NULL, NULL, 0,
                            (void *)callback, context, NULL);
    if (session && callback) {
        CFRetain(session);
        da_session_schedule_work(session, ^{
            callback(context);
            CFRelease(session);
        });
    }
}

void DARegisterIdleCallback(DASessionRef session,
                            void (*callback)(void *context),
                            void *context) {
    da_register_cb_internal(session, DA_CB_IDLE, NULL, NULL, 0,
                            (void *)callback, context, NULL);
    if (session && callback) {
        CFRetain(session);
        da_session_schedule_work(session, ^{
            callback(context);
            CFRelease(session);
        });
    }
}

void DARegisterIdleCallbackWithBlock(DASessionRef session, void (^block)(void)) {
    da_register_cb_internal(session, DA_CB_IDLE, NULL, NULL, 0,
                            NULL, NULL, (void *)block);
    if (session && block) {
        void (^cp)(void) = Block_copy(block);
        CFRetain(session);
        da_session_schedule_work(session, ^{
            cp();
            Block_release(cp);
            CFRelease(session);
        });
    }
}

void DAUnregisterCallback(DASessionRef session, void *callback, void *context) {
    if (!session || !session->core || !callback) return;
    da_session_core_t *core = session->core;
    bool was_approval = false;
    pthread_mutex_lock(&core->lock);
    da_callback_entry_t **pp = &core->callbacks;
    while (*pp) {
        da_callback_entry_t *cur = *pp;
        if ((cur->fn == callback && cur->context == context) ||
            (cur->block == callback)) {
            if (cur->kind == DA_CB_MOUNT_APPROVAL ||
                cur->kind == DA_CB_UNMOUNT_APPROVAL ||
                cur->kind == DA_CB_EJECT_APPROVAL) {
                was_approval = true;
            }
            *pp = cur->next;
            if (cur->match) CFRelease(cur->match);
            if (cur->watch) CFRelease(cur->watch);
            if (cur->block) Block_release(cur->block);
            free(cur);
            break;
        }
        pp = &cur->next;
    }
    pthread_mutex_unlock(&core->lock);
    if (was_approval) {
        da_session_sync_approvals(session);
    }
}

void DAUnregisterApprovalCallback(DASessionRef session, void *callback, void *context) {
    DAUnregisterCallback(session, callback, context);
}

/* =========================================================================
 * Local Approval Check Helper
 * ========================================================================= */

typedef struct {
    void *fn;
    void *ctx;
    void *blk;
} da_approval_snap_t;

static DADissenterRef da_check_local_approvals_core(da_session_core_t *core,
                                                    da_cb_kind_t kind,
                                                    DADiskRef disk) {
    if (!core || !disk) return NULL;
    CFDictionaryRef desc = NULL;
    bool need_desc = false;

    pthread_mutex_lock(&core->lock);
    if (core->invalidated) {
        pthread_mutex_unlock(&core->lock);
        return NULL;
    }
    for (da_callback_entry_t *cb = core->callbacks; cb; cb = cb->next) {
        if (cb->kind == kind && cb->match && CFDictionaryGetCount(cb->match) > 0) {
            need_desc = true;
            break;
        }
    }
    pthread_mutex_unlock(&core->lock);

    if (need_desc) {
        desc = DADiskCopyDescription(disk);
    }

    da_approval_snap_t *snap = NULL;
    size_t count = 0;
    size_t cap = 0;

    pthread_mutex_lock(&core->lock);
    if (!core->invalidated) {
        for (da_callback_entry_t *cb = core->callbacks; cb; cb = cb->next) {
            if (cb->kind != kind) continue;
            if (cb->match && CFDictionaryGetCount(cb->match) > 0) {
                if (!desc || !da_desc_matches(desc, cb->match)) continue;
            }
            if (count == cap) {
                size_t new_cap = cap ? cap * 2 : 8;
                da_approval_snap_t *next_snap =
                    (da_approval_snap_t *)realloc(snap, new_cap * sizeof(*snap));
                if (!next_snap) break;
                snap = next_snap;
                cap = new_cap;
            }
            snap[count].fn = cb->fn;
            snap[count].ctx = cb->context;
            snap[count].blk = cb->block ? Block_copy(cb->block) : NULL;
            count++;
        }
    }
    pthread_mutex_unlock(&core->lock);

    DADissenterRef dissenter = NULL;
    for (size_t i = 0; i < count; i++) {
        if (!dissenter) {
            if (snap[i].blk) {
                dissenter = ((DADissenterRef (^)(DADiskRef))snap[i].blk)(disk);
            } else if (snap[i].fn) {
                dissenter = ((DADiskMountApprovalCallback)snap[i].fn)(disk, snap[i].ctx);
            }
        }
        if (snap[i].blk) {
            Block_release(snap[i].blk);
        }
    }
    free(snap);
    if (desc) CFRelease(desc);
    return dissenter;
}

static DADissenterRef da_check_local_approvals(DASessionRef session,
                                               da_cb_kind_t kind,
                                               DADiskRef disk) {
    return da_check_local_approvals_core(session ? session->core : NULL, kind, disk);
}

/* =========================================================================
 * Mount / Unmount / Eject / Claim / Rename Operations
 * ========================================================================= */

static DADissenterRef da_dissenter_from_reply(CFDictionaryRef reply, DAReturn fallback_status, const char *fallback_msg) {
    if (reply) {
        int32_t st = kDAReturnError;
        CFNumberRef num = (CFNumberRef)CFDictionaryGetValue(reply, CFSTR("status"));
        if (num && CFGetTypeID(num) == CFNumberGetTypeID()) {
            CFNumberGetValue(num, kCFNumberSInt32Type, &st);
        }
        if (st == kDAReturnSuccess) return NULL;
        CFStringRef msg = (CFStringRef)CFDictionaryGetValue(reply, CFSTR("message"));
        return DADissenterCreate(kCFAllocatorDefault, (DAReturn)st,
                                 (msg && CFGetTypeID(msg) == CFStringGetTypeID()) ? msg : NULL);
    }
    if (fallback_status == kDAReturnSuccess) return NULL;
    CFStringRef ms = (fallback_msg && fallback_msg[0])
        ? CFStringCreateWithCString(kCFAllocatorDefault, fallback_msg, kCFStringEncodingUTF8)
        : NULL;
    DADissenterRef ds = DADissenterCreate(kCFAllocatorDefault, fallback_status, ms);
    if (ms) CFRelease(ms);
    return ds;
}

void DADiskMountWithArguments(DADiskRef disk,
                              CFURLRef path,
                              DADiskMountOptions options,
                              DADiskMountCallback callback,
                              void *context,
                              CFStringRef arguments[]) {
    if (!disk) return;
    DASessionRef session = disk->session;

    /* Copy mount path & arguments synchronously before dispatching */
    char mnt_path_buf[PATH_MAX] = "";
    if (path) {
        CFURLGetFileSystemRepresentation(path, true, (UInt8 *)mnt_path_buf, sizeof(mnt_path_buf));
    }
    char *mnt_path = mnt_path_buf[0] ? strdup(mnt_path_buf) : NULL;

    CFMutableArrayRef arg_arr = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (arguments) {
        for (size_t i = 0; arguments[i] != NULL; i++) {
            CFArrayAppendValue(arg_arr, arguments[i]);
        }
    }

    CFRetain(disk);
    if (session) CFRetain(session);

    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        DADissenterRef dissenter = NULL;
        CFMutableDictionaryRef req = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 4,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFStringRef bsd_s = CFStringCreateWithCString(kCFAllocatorDefault, disk->bsd_name, kCFStringEncodingUTF8);
        int32_t opt32 = (int32_t)options;
        CFNumberRef opt_n = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &opt32);
        CFDictionarySetValue(req, CFSTR("bsd"), bsd_s);
        CFDictionarySetValue(req, CFSTR("options"), opt_n);
        if (mnt_path && mnt_path[0]) {
            CFStringRef mp = CFStringCreateWithCString(kCFAllocatorDefault, mnt_path, kCFStringEncodingUTF8);
            CFDictionarySetValue(req, CFSTR("path"), mp);
            CFRelease(mp);
        }
        if (arg_arr && CFArrayGetCount(arg_arr) > 0) {
            CFDictionarySetValue(req, CFSTR("arguments"), arg_arr);
        }
        CFRelease(bsd_s);
        CFRelease(opt_n);

        CFDictionaryRef reply = da_rpc_call(DA_MSG_MOUNT, req);
        CFRelease(req);

        if (reply) {
            dissenter = da_dissenter_from_reply(reply, kDAReturnError, NULL);
            CFRelease(reply);
        } else {
            /* Direct fallback when daemon is not reachable */
            dissenter = da_check_local_approvals(session, DA_CB_MOUNT_APPROVAL, disk);
            if (!dissenter) {
                char msg[256] = "";
                CFIndex nargs = arg_arr ? CFArrayGetCount(arg_arr) : 0;
                const char *cargs[32];
                char cbufs[32][128];
                size_t nc = 0;
                for (CFIndex i = 0; i < nargs && nc < 32; i++) {
                    CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(arg_arr, i);
                    if (CFStringGetCString(s, cbufs[nc], sizeof(cbufs[nc]), kCFStringEncodingUTF8)) {
                        cargs[nc] = cbufs[nc];
                        nc++;
                    }
                }
                int32_t rc = da_perform_mount(disk->bsd_name,
                                              (mnt_path && mnt_path[0]) ? mnt_path : NULL,
                                              options, cargs, nc, msg, sizeof(msg));
                dissenter = da_dissenter_from_reply(NULL, (DAReturn)rc, msg);
            }
        }
        free(mnt_path);

        if (callback) {
            if (session) {
                da_session_schedule_work(session, ^{
                    callback(disk, dissenter, context);
                    if (dissenter) CFRelease(dissenter);
                    CFRelease(disk);
                    CFRelease(session);
                });
            } else {
                callback(disk, dissenter, context);
                if (dissenter) CFRelease(dissenter);
                CFRelease(disk);
            }
        } else {
            if (dissenter) CFRelease(dissenter);
            CFRelease(disk);
            if (session) CFRelease(session);
        }
        if (arg_arr) CFRelease(arg_arr);
    });
}

void DADiskMount(DADiskRef disk,
                 CFURLRef path,
                 DADiskMountOptions options,
                 DADiskMountCallback callback,
                 void *context) {
    DADiskMountWithArguments(disk, path, options, callback, context, NULL);
}

static void da_block_mount_trampoline(DADiskRef disk, DADissenterRef dissenter, void *context) {
    void (^blk)(DADiskRef, DADissenterRef) = (void (^)(DADiskRef, DADissenterRef))context;
    if (blk) {
        blk(disk, dissenter);
        Block_release(blk);
    }
}

void DADiskMountWithArgumentsAndBlock(DADiskRef disk,
                                      CFURLRef path,
                                      DADiskMountOptions options,
                                      CFStringRef arguments[],
                                      void (^block)(DADiskRef disk, DADissenterRef dissenter)) {
    void *cp = block ? Block_copy(block) : NULL;
    DADiskMountWithArguments(disk, path, options, cp ? da_block_mount_trampoline : NULL, cp, arguments);
}

void DADiskMountWithArgumentsAndBlockAndAuditToken(DADiskRef disk,
                                                   CFURLRef path,
                                                   DADiskMountOptions options,
                                                   CFStringRef arguments[],
                                                   audit_token_t token,
                                                   void (^block)(DADiskRef disk, DADissenterRef dissenter)) {
    (void)token;
    DADiskMountWithArgumentsAndBlock(disk, path, options, arguments, block);
}

void DADiskMountWithBlock(DADiskRef disk,
                          CFURLRef path,
                          DADiskMountOptions options,
                          void (^block)(DADiskRef disk, DADissenterRef dissenter)) {
    DADiskMountWithArgumentsAndBlock(disk, path, options, NULL, block);
}

void DADiskMountWithBlockAndAuditToken(DADiskRef disk,
                                       CFURLRef path,
                                       DADiskMountOptions options,
                                       audit_token_t token,
                                       void (^block)(DADiskRef disk, DADissenterRef dissenter)) {
    (void)token;
    DADiskMountWithArgumentsAndBlock(disk, path, options, NULL, block);
}

void DADiskUnmount(DADiskRef disk,
                   DADiskUnmountOptions options,
                   DADiskUnmountCallback callback,
                   void *context) {
    if (!disk) return;
    DASessionRef session = disk->session;

    CFRetain(disk);
    if (session) CFRetain(session);

    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        DADissenterRef dissenter = NULL;
        CFMutableDictionaryRef req = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 2,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFStringRef bsd_s = CFStringCreateWithCString(kCFAllocatorDefault, disk->bsd_name, kCFStringEncodingUTF8);
        int32_t opt32 = (int32_t)options;
        CFNumberRef opt_n = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &opt32);
        CFDictionarySetValue(req, CFSTR("bsd"), bsd_s);
        CFDictionarySetValue(req, CFSTR("options"), opt_n);
        CFRelease(bsd_s);
        CFRelease(opt_n);

        CFDictionaryRef reply = da_rpc_call(DA_MSG_UNMOUNT, req);
        CFRelease(req);

        if (reply) {
            dissenter = da_dissenter_from_reply(reply, kDAReturnError, NULL);
            CFRelease(reply);
        } else {
            if ((options & kDADiskUnmountOptionForce) == 0) {
                dissenter = da_check_local_approvals(session, DA_CB_UNMOUNT_APPROVAL, disk);
            }
            if (!dissenter) {
                char msg[256] = "";
                int32_t rc = da_perform_unmount(disk->bsd_name, options, msg, sizeof(msg));
                dissenter = da_dissenter_from_reply(NULL, (DAReturn)rc, msg);
            }
        }

        if (callback) {
            if (session) {
                da_session_schedule_work(session, ^{
                    callback(disk, dissenter, context);
                    if (dissenter) CFRelease(dissenter);
                    CFRelease(disk);
                    CFRelease(session);
                });
            } else {
                callback(disk, dissenter, context);
                if (dissenter) CFRelease(dissenter);
                CFRelease(disk);
            }
        } else {
            if (dissenter) CFRelease(dissenter);
            CFRelease(disk);
            if (session) CFRelease(session);
        }
    });
}

void DADiskUnmountWithBlock(DADiskRef disk,
                            DADiskUnmountOptions options,
                            void (^block)(DADiskRef disk, DADissenterRef dissenter)) {
    void *cp = block ? Block_copy(block) : NULL;
    DADiskUnmount(disk, options, cp ? da_block_mount_trampoline : NULL, cp);
}

void DADiskUnmountWithBlockAndAuditToken(DADiskRef disk,
                                         DADiskUnmountOptions options,
                                         audit_token_t token,
                                         void (^block)(DADiskRef disk, DADissenterRef dissenter)) {
    (void)token;
    DADiskUnmountWithBlock(disk, options, block);
}

void DADiskEject(DADiskRef disk,
                 DADiskEjectOptions options,
                 DADiskEjectCallback callback,
                 void *context) {
    if (!disk) return;
    DASessionRef session = disk->session;

    CFRetain(disk);
    if (session) CFRetain(session);

    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        DADissenterRef dissenter = NULL;
        CFMutableDictionaryRef req = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 2,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFStringRef bsd_s = CFStringCreateWithCString(kCFAllocatorDefault, disk->bsd_name, kCFStringEncodingUTF8);
        int32_t opt32 = (int32_t)options;
        CFNumberRef opt_n = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &opt32);
        CFDictionarySetValue(req, CFSTR("bsd"), bsd_s);
        CFDictionarySetValue(req, CFSTR("options"), opt_n);
        CFRelease(bsd_s);
        CFRelease(opt_n);

        CFDictionaryRef reply = da_rpc_call(DA_MSG_EJECT, req);
        CFRelease(req);

        if (reply) {
            dissenter = da_dissenter_from_reply(reply, kDAReturnError, NULL);
            CFRelease(reply);
        } else {
            dissenter = da_check_local_approvals(session, DA_CB_EJECT_APPROVAL, disk);
            if (!dissenter) {
                char msg[256] = "";
                int32_t rc = da_perform_eject(disk->bsd_name, options, msg, sizeof(msg));
                dissenter = da_dissenter_from_reply(NULL, (DAReturn)rc, msg);
            }
        }

        if (callback) {
            if (session) {
                da_session_schedule_work(session, ^{
                    callback(disk, dissenter, context);
                    if (dissenter) CFRelease(dissenter);
                    CFRelease(disk);
                    CFRelease(session);
                });
            } else {
                callback(disk, dissenter, context);
                if (dissenter) CFRelease(dissenter);
                CFRelease(disk);
            }
        } else {
            if (dissenter) CFRelease(dissenter);
            CFRelease(disk);
            if (session) CFRelease(session);
        }
    });
}

void DADiskEjectWithBlock(DADiskRef disk,
                          DADiskEjectOptions options,
                          void (^block)(DADiskRef disk, DADissenterRef dissenter)) {
    void *cp = block ? Block_copy(block) : NULL;
    DADiskEject(disk, options, cp ? da_block_mount_trampoline : NULL, cp);
}

void DADiskEjectWithBlockAndAuditToken(DADiskRef disk,
                                       DADiskEjectOptions options,
                                       audit_token_t token,
                                       void (^block)(DADiskRef disk, DADissenterRef dissenter)) {
    (void)token;
    DADiskEjectWithBlock(disk, options, block);
}

/* =========================================================================
 * Claim / Unclaim / Rename / Probe / Private Compatibility Symbols
 * ========================================================================= */

static pthread_mutex_t g_local_claims_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_local_claims[64][64];
static size_t g_local_claims_count = 0;

void DADiskClaim(DADiskRef disk,
                 DADiskClaimOptions options,
                 DADiskClaimReleaseCallback release,
                 void *releaseContext,
                 DADiskClaimCallback callback,
                 void *callbackContext) {
    (void)options; (void)release; (void)releaseContext;
    if (!disk) return;
    DASessionRef session = disk->session;

    CFRetain(disk);
    if (session) CFRetain(session);

    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        CFMutableDictionaryRef req = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 1,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFStringRef bsd_s = CFStringCreateWithCString(kCFAllocatorDefault, disk->bsd_name, kCFStringEncodingUTF8);
        CFDictionarySetValue(req, CFSTR("bsd"), bsd_s);
        CFRelease(bsd_s);

        CFDictionaryRef reply = da_rpc_call(DA_MSG_CLAIM, req);
        CFRelease(req);

        DADissenterRef dissenter = NULL;
        if (reply) {
            dissenter = da_dissenter_from_reply(reply, kDAReturnError, NULL);
            CFRelease(reply);
        } else {
            pthread_mutex_lock(&g_local_claims_lock);
            bool already = false;
            for (size_t i = 0; i < g_local_claims_count; i++) {
                if (strcmp(g_local_claims[i], disk->bsd_name) == 0) { already = true; break; }
            }
            if (already) {
                dissenter = DADissenterCreate(kCFAllocatorDefault, kDAReturnExclusiveAccess,
                                              CFSTR("Disk already claimed"));
            } else if (g_local_claims_count < 64) {
                snprintf(g_local_claims[g_local_claims_count++], 64, "%s", disk->bsd_name);
            }
            pthread_mutex_unlock(&g_local_claims_lock);
        }

        if (callback) {
            if (session) {
                da_session_schedule_work(session, ^{
                    callback(disk, dissenter, callbackContext);
                    if (dissenter) CFRelease(dissenter);
                    CFRelease(disk);
                    CFRelease(session);
                });
            } else {
                callback(disk, dissenter, callbackContext);
                if (dissenter) CFRelease(dissenter);
                CFRelease(disk);
            }
        } else {
            if (dissenter) CFRelease(dissenter);
            CFRelease(disk);
            if (session) CFRelease(session);
        }
    });
}

void DADiskClaimWithBlock(DADiskRef disk,
                          DADiskClaimOptions options,
                          DADissenterRef (^release)(DADiskRef disk),
                          void (^callback)(DADiskRef disk, DADissenterRef dissenter)) {
    (void)release;
    void *cp = callback ? Block_copy(callback) : NULL;
    DADiskClaim(disk, options, NULL, NULL, cp ? da_block_mount_trampoline : NULL, cp);
}

Boolean DADiskIsClaimed(DADiskRef disk) {
    if (!disk) return false;
    CFMutableDictionaryRef req = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFStringRef bsd_s = CFStringCreateWithCString(kCFAllocatorDefault, disk->bsd_name, kCFStringEncodingUTF8);
    CFDictionarySetValue(req, CFSTR("bsd"), bsd_s);
    CFRelease(bsd_s);

    CFDictionaryRef reply = da_rpc_call(DA_MSG_IS_CLAIMED, req);
    CFRelease(req);
    if (reply) {
        Boolean claimed = (CFDictionaryGetValue(reply, CFSTR("claimed")) == kCFBooleanTrue);
        CFRelease(reply);
        return claimed;
    }

    pthread_mutex_lock(&g_local_claims_lock);
    Boolean found = false;
    for (size_t i = 0; i < g_local_claims_count; i++) {
        if (strcmp(g_local_claims[i], disk->bsd_name) == 0) { found = true; break; }
    }
    pthread_mutex_unlock(&g_local_claims_lock);
    return found;
}

void DADiskUnclaim(DADiskRef disk) {
    if (!disk) return;
    CFMutableDictionaryRef req = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFStringRef bsd_s = CFStringCreateWithCString(kCFAllocatorDefault, disk->bsd_name, kCFStringEncodingUTF8);
    CFDictionarySetValue(req, CFSTR("bsd"), bsd_s);
    CFRelease(bsd_s);
    CFDictionaryRef reply = da_rpc_call(DA_MSG_UNCLAIM, req);
    CFRelease(req);
    if (reply) CFRelease(reply);

    pthread_mutex_lock(&g_local_claims_lock);
    for (size_t i = 0; i < g_local_claims_count; i++) {
        if (strcmp(g_local_claims[i], disk->bsd_name) == 0) {
            g_local_claims[i][0] = '\0';
            if (i + 1 < g_local_claims_count) {
                memmove(g_local_claims[i], g_local_claims[i + 1],
                        (g_local_claims_count - i - 1) * 64);
            }
            g_local_claims_count--;
            break;
        }
    }
    pthread_mutex_unlock(&g_local_claims_lock);
}

void DADiskRename(DADiskRef disk,
                  CFStringRef name,
                  DADiskRenameOptions options,
                  DADiskRenameCallback callback,
                  void *context) {
    (void)name; (void)options;
    if (!disk || !callback) return;
    DASessionRef session = disk->session;
    CFRetain(disk);
    if (session) CFRetain(session);
    DADissenterRef ds = DADissenterCreate(kCFAllocatorDefault, kDAReturnUnsupported,
                                          CFSTR("Volume rename not supported"));
    if (session) {
        da_session_schedule_work(session, ^{
            callback(disk, ds, context);
            CFRelease(ds);
            CFRelease(disk);
            CFRelease(session);
        });
    } else {
        callback(disk, ds, context);
        CFRelease(ds);
        CFRelease(disk);
    }
}

void DADiskRenameWithBlock(DADiskRef disk,
                           CFStringRef name,
                           DADiskRenameOptions options,
                           void (^block)(DADiskRef disk, DADissenterRef dissenter)) {
    void *cp = block ? Block_copy(block) : NULL;
    DADiskRename(disk, name, options, cp ? da_block_mount_trampoline : NULL, cp);
}

void DADiskRenameWithBlockAndAuditToken(DADiskRef disk,
                                        CFStringRef name,
                                        DADiskRenameOptions options,
                                        audit_token_t token,
                                        void (^block)(DADiskRef disk, DADissenterRef dissenter)) {
    (void)token;
    DADiskRenameWithBlock(disk, name, options, block);
}

void DADiskProbeWithBlock(DADiskRef disk,
                          void (^block)(DADiskRef disk, DADissenterRef dissenter)) {
    if (!disk || !block) return;
    void (^cp)(DADiskRef, DADissenterRef) = Block_copy(block);
    DASessionRef session = disk->session;
    CFRetain(disk);
    if (session) CFRetain(session);
    da_session_schedule_work(session, ^{
        cp(disk, NULL);
        Block_release(cp);
        CFRelease(disk);
        if (session) CFRelease(session);
    });
}

void DADiskSetFSKitAdditions(DADiskRef disk, CFDictionaryRef additions) {
    (void)disk; (void)additions;
}

/* Private Apple SPI symbols exported in DiskArbitration.tbd */
DADiskRef _DADiskCreateFromSerialization(CFAllocatorRef allocator,
                                         DASessionRef session,
                                         CFDataRef serialization) {
    if (!session || !serialization) return NULL;
    CFPropertyListRef pl = da_deserialize_plist(CFDataGetBytePtr(serialization),
                                                (size_t)CFDataGetLength(serialization));
    if (!pl || CFGetTypeID(pl) != CFDictionaryGetTypeID()) {
        if (pl) CFRelease(pl);
        return NULL;
    }
    CFDictionaryRef desc = da_desc_from_wire((CFDictionaryRef)pl);
    CFRelease(pl);
    if (!desc) return NULL;
    CFStringRef bsd_s = (CFStringRef)CFDictionaryGetValue(desc, kDADiskDescriptionMediaBSDNameKey);
    DADiskRef disk = NULL;
    if (bsd_s && CFGetTypeID(bsd_s) == CFStringGetTypeID()) {
        char bsd[64];
        if (CFStringGetCString(bsd_s, bsd, sizeof(bsd), kCFStringEncodingUTF8)) {
            disk = da_disk_create_internal(allocator, session, bsd, desc);
        }
    }
    CFRelease(desc);
    return disk;
}

DASessionRef _DADiskGetSession(DADiskRef disk) {
    return disk ? disk->session : NULL;
}

DAReturn _DADiskSetAdoption(DADiskRef disk, Boolean adoption) {
    (void)disk; (void)adoption;
    return kDAReturnSuccess;
}

DAReturn _DADiskSetEncoding(DADiskRef disk, CFStringEncoding encoding) {
    (void)disk; (void)encoding;
    return kDAReturnSuccess;
}

int _DAmkdir(const char *path, mode_t mode) {
    return mkdir(path, mode);
}

int _DArmdir(const char *path) {
    return rmdir(path);
}
