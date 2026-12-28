/* SPDX-License-Identifier: MPL-2.0 */
#include "HIServices.h"

#include <CoreFoundation/CFRuntime.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <unistd.h>

/* ============================================================================
 * Compile-Time ABI Parity Checks against MacOSX.sdk (64-bit arm64 / amd64)
 * ============================================================================ */

_Static_assert(sizeof(ProcessSerialNumber) == 8, "ProcessSerialNumber must be 8 bytes");
_Static_assert(sizeof(ProcessInfoRec) == 72, "ProcessInfoRec must be 72 bytes (mac68k packed)");
_Static_assert(offsetof(ProcessInfoRec, processName) == 4, "processName offset must be 4");
_Static_assert(offsetof(ProcessInfoRec, processNumber) == 12, "processNumber offset must be 12");
_Static_assert(offsetof(ProcessInfoRec, processMode) == 28, "processMode offset must be 28");
_Static_assert(offsetof(ProcessInfoRec, processAppRef) == 64, "processAppRef offset must be 64");

/* ============================================================================
 * Process Manager State & Helpers
 * ============================================================================ */

enum {
    kHIProcessModeOnlyBackground = 0x00000400U,
    kHIProcessModeCanBackground = 0x00001000U
};

static _Atomic(uint32_t) g_hi_transform_state = kProcessTransformToForegroundApplication;
static _Atomic(int) g_hi_is_daemon = 0;

typedef struct hi_visibility_entry {
    uint32_t pid;
    uint8_t  visible;
} hi_visibility_entry_t;

static pthread_mutex_t g_hi_visibility_lock = PTHREAD_MUTEX_INITIALIZER;
static hi_visibility_entry_t g_hi_visibility[128];
static size_t g_hi_visibility_count = 0;

int EdenProcessIsVisiblePid(uint32_t pid) {
    pthread_mutex_lock(&g_hi_visibility_lock);
    for (size_t i = 0; i < g_hi_visibility_count; i++) {
        if (g_hi_visibility[i].pid == pid) {
            int v = g_hi_visibility[i].visible ? 1 : 0;
            pthread_mutex_unlock(&g_hi_visibility_lock);
            return v;
        }
    }
    pthread_mutex_unlock(&g_hi_visibility_lock);
    return 1;
}

void EdenProcessSetVisiblePid(uint32_t pid, int visible) {
    pthread_mutex_lock(&g_hi_visibility_lock);
    for (size_t i = 0; i < g_hi_visibility_count; i++) {
        if (g_hi_visibility[i].pid == pid) {
            g_hi_visibility[i].visible = visible ? 1 : 0;
            pthread_mutex_unlock(&g_hi_visibility_lock);
            return;
        }
    }
    if (g_hi_visibility_count < sizeof(g_hi_visibility) / sizeof(g_hi_visibility[0])) {
        g_hi_visibility[g_hi_visibility_count].pid = pid;
        g_hi_visibility[g_hi_visibility_count].visible = visible ? 1 : 0;
        g_hi_visibility_count++;
    }
    pthread_mutex_unlock(&g_hi_visibility_lock);
}

static int hi_query_proc_pid(pid_t pid, struct kinfo_proc *out_kp) {
    if (pid <= 0 || !out_kp) {
        return 0;
    }
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, (int)pid };
    size_t len = sizeof(*out_kp);
    memset(out_kp, 0, sizeof(*out_kp));
    if (sysctl(mib, 4, out_kp, &len, NULL, 0) != 0) {
        return 0;
    }
    if (len < sizeof(*out_kp) || out_kp->kp_proc.p_pid != pid) {
        return 0;
    }
    return 1;
}

static OSErr hi_resolve_psn(const ProcessSerialNumber *psn, pid_t *out_pid,
                            struct kinfo_proc *out_kp) {
    if (!psn || !out_pid) {
        return paramErr;
    }
    if (psn->highLongOfPSN != 0) {
        return procNotFound;
    }
    if (psn->lowLongOfPSN == kNoProcess) {
        return procNotFound;
    }

    pid_t pid = 0;
    if (psn->lowLongOfPSN == kCurrentProcess) {
        pid = getpid();
    } else if (psn->lowLongOfPSN == kSystemProcess) {
        pid = 1;
    } else {
        pid = (pid_t)psn->lowLongOfPSN;
    }

    struct kinfo_proc kp;
    if (!hi_query_proc_pid(pid, &kp)) {
        return procNotFound;
    }

    *out_pid = pid;
    if (out_kp) {
        *out_kp = kp;
    }
    return noErr;
}

static int hi_cmp_pid(const void *a, const void *b) {
    pid_t pa = *(const pid_t *)a;
    pid_t pb = *(const pid_t *)b;
    if (pa < pb) return -1;
    if (pa > pb) return 1;
    return 0;
}

static int hi_list_live_pids(pid_t **out_pids, size_t *out_count) {
    *out_pids = NULL;
    *out_count = 0;

    int mib[3] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL };
    size_t len = 0;
    struct kinfo_proc *procs = NULL;

    for (int attempt = 0; attempt < 4; attempt++) {
        if (sysctl(mib, 3, NULL, &len, NULL, 0) != 0) {
            return -1;
        }
        if (len == 0) {
            return 0;
        }
        size_t alloc_len = len + (len / 4) + (4 * sizeof(struct kinfo_proc));
        procs = (struct kinfo_proc *)malloc(alloc_len);
        if (!procs) {
            return -1;
        }
        len = alloc_len;
        if (sysctl(mib, 3, procs, &len, NULL, 0) == 0) {
            break;
        }
        int err = errno;
        free(procs);
        procs = NULL;
        if (err != ENOMEM) {
            return -1;
        }
    }

    if (!procs) {
        return -1;
    }

    size_t nprocs = len / sizeof(struct kinfo_proc);
    if (nprocs == 0) {
        free(procs);
        return 0;
    }

    pid_t *pids = (pid_t *)malloc(nprocs * sizeof(pid_t));
    if (!pids) {
        free(procs);
        return -1;
    }

    size_t count = 0;
    for (size_t i = 0; i < nprocs; i++) {
        pid_t p = procs[i].kp_proc.p_pid;
        if (p > 0) {
            pids[count++] = p;
        }
    }
    free(procs);

    if (count > 1) {
        qsort(pids, count, sizeof(pid_t), hi_cmp_pid);
        size_t unique = 1;
        for (size_t i = 1; i < count; i++) {
            if (pids[i] != pids[unique - 1]) {
                pids[unique++] = pids[i];
            }
        }
        count = unique;
    }

    *out_pids = pids;
    *out_count = count;
    return 0;
}

/* ============================================================================
 * Process Manager APIs
 * ============================================================================ */

OSErr GetCurrentProcess(ProcessSerialNumber *PSN) {
    if (!PSN) {
        return paramErr;
    }
    PSN->highLongOfPSN = 0;
    PSN->lowLongOfPSN = (UInt32)getpid();
    return noErr;
}

OSErr GetNextProcess(ProcessSerialNumber *PSN) {
    if (!PSN) {
        return paramErr;
    }
    if (PSN->highLongOfPSN != 0) {
        PSN->highLongOfPSN = 0;
        PSN->lowLongOfPSN = kNoProcess;
        return procNotFound;
    }

    pid_t *pids = NULL;
    size_t count = 0;
    if (hi_list_live_pids(&pids, &count) != 0 || count == 0) {
        free(pids);
        PSN->highLongOfPSN = 0;
        PSN->lowLongOfPSN = kNoProcess;
        return procNotFound;
    }

    pid_t cur = 0;
    if (PSN->lowLongOfPSN == kNoProcess) {
        cur = 0;
    } else if (PSN->lowLongOfPSN == kCurrentProcess) {
        cur = getpid();
    } else {
        cur = (pid_t)PSN->lowLongOfPSN;
    }

    for (size_t i = 0; i < count; i++) {
        if (pids[i] > cur) {
            PSN->highLongOfPSN = 0;
            PSN->lowLongOfPSN = (UInt32)pids[i];
            free(pids);
            return noErr;
        }
    }

    free(pids);
    PSN->highLongOfPSN = 0;
    PSN->lowLongOfPSN = kNoProcess;
    return procNotFound;
}

OSErr GetProcessInformation(const ProcessSerialNumber *PSN, ProcessInfoRec *info) {
    if (!PSN || !info) {
        return paramErr;
    }

    pid_t pid = 0;
    struct kinfo_proc kp;
    OSErr err = hi_resolve_psn(PSN, &pid, &kp);
    if (err != noErr) {
        return err;
    }

    info->processInfoLength = (UInt32)sizeof(ProcessInfoRec);
    info->processNumber.highLongOfPSN = 0;
    info->processNumber.lowLongOfPSN = (UInt32)pid;
    info->processType = 0x4150504CU;      /* 'APPL' */
    info->processSignature = 0x3F3F3F3FU; /* '????' */

    uint32_t mode = kHIProcessModeCanBackground;
    if (pid == getpid()) {
        uint32_t st = atomic_load(&g_hi_transform_state);
        if (st == kProcessTransformToBackgroundApplication || atomic_load(&g_hi_is_daemon)) {
            mode |= kHIProcessModeOnlyBackground;
        }
    }
    info->processMode = mode;
    info->processLocation = NULL;
    info->processSize = 0;
    info->processFreeMem = 0;
    info->processLauncher.highLongOfPSN = 0;
    info->processLauncher.lowLongOfPSN = (kp.kp_eproc.e_ppid > 0) ? (UInt32)kp.kp_eproc.e_ppid : 0;
    info->processLaunchDate = (UInt32)kp.kp_proc.p_starttime.tv_sec;
    info->processActiveTime = 0;

    if (info->processName != NULL) {
        size_t nlen = strnlen(kp.kp_proc.p_comm, sizeof(kp.kp_proc.p_comm));
        if (nlen > 255) {
            nlen = 255;
        }
        info->processName[0] = (unsigned char)nlen;
        if (nlen > 0) {
            memcpy(info->processName + 1, kp.kp_proc.p_comm, nlen);
        }
    }

    return noErr;
}

CFDictionaryRef ProcessInformationCopyDictionary(const ProcessSerialNumber *PSN,
                                                 UInt32 infoToReturn) {
    (void)infoToReturn;
    if (!PSN) {
        return NULL;
    }

    pid_t pid = 0;
    struct kinfo_proc kp;
    if (hi_resolve_psn(PSN, &pid, &kp) != noErr) {
        return NULL;
    }

    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 6, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) {
        return NULL;
    }

    int32_t pid32 = (int32_t)pid;
    CFNumberRef pidNum = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pid32);
    if (pidNum) {
        CFDictionarySetValue(dict, CFSTR("pid"), pidNum);
        CFRelease(pidNum);
    }

    int64_t psn64 = (int64_t)(uint64_t)(uint32_t)pid;
    CFNumberRef psnNum = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &psn64);
    if (psnNum) {
        CFDictionarySetValue(dict, CFSTR("PSN"), psnNum);
        CFRelease(psnNum);
    }

    char comm[sizeof(kp.kp_proc.p_comm) + 1];
    size_t clen = strnlen(kp.kp_proc.p_comm, sizeof(kp.kp_proc.p_comm));
    memcpy(comm, kp.kp_proc.p_comm, clen);
    comm[clen] = '\0';

    CFStringRef nameStr = NULL;
    CFStringRef idStr = NULL;

    if (pid == getpid()) {
        CFBundleRef mainBundle = CFBundleGetMainBundle();
        if (mainBundle) {
            CFTypeRef bname = CFBundleGetValueForInfoDictionaryKey(mainBundle, kCFBundleNameKey);
            if (bname && CFGetTypeID(bname) == CFStringGetTypeID()) {
                nameStr = (CFStringRef)CFRetain(bname);
            }
            CFStringRef bid = CFBundleGetIdentifier(mainBundle);
            if (bid) {
                idStr = (CFStringRef)CFRetain(bid);
            }
        }
    }

    if (!nameStr) {
        nameStr = CFStringCreateWithCString(kCFAllocatorDefault, comm, kCFStringEncodingUTF8);
    }
    if (!idStr) {
        idStr = CFStringCreateWithCString(kCFAllocatorDefault, comm, kCFStringEncodingUTF8);
    }

    if (nameStr) {
        CFDictionarySetValue(dict, kCFBundleNameKey, nameStr);
        CFRelease(nameStr);
    }
    if (idStr) {
        CFDictionarySetValue(dict, kCFBundleIdentifierKey, idStr);
        CFRelease(idStr);
    }

    return (CFDictionaryRef)dict;
}

OSStatus TransformProcessType(const ProcessSerialNumber *psn,
                              ProcessApplicationTransformState transformState) {
    if (!psn) {
        return paramErr;
    }
    if (transformState != kProcessTransformToForegroundApplication &&
        transformState != kProcessTransformToBackgroundApplication &&
        transformState != kProcessTransformToUIElementApplication) {
        return paramErr;
    }

    pid_t pid = 0;
    OSErr err = hi_resolve_psn(psn, &pid, NULL);
    if (err != noErr) {
        return (OSStatus)err;
    }

    if (pid == getpid()) {
        atomic_store(&g_hi_transform_state, (uint32_t)transformState);
    }
    return noErr;
}

OSErr SetFrontProcess(const ProcessSerialNumber *PSN) {
    if (!PSN) {
        return paramErr;
    }
    if (PSN->highLongOfPSN != 0) {
        return paramErr;
    }

    pid_t pid = 0;
    OSErr err = hi_resolve_psn(PSN, &pid, NULL);
    if (err != noErr) {
        return err;
    }
    return noErr;
}

OSStatus SetApplicationIsDaemon(Boolean isDaemon) {
    atomic_store(&g_hi_is_daemon, isDaemon ? 1 : 0);
    return noErr;
}

OSErr GetProcessPID(const ProcessSerialNumber *PSN, pid_t *pid) {
    if (!PSN || !pid) {
        return paramErr;
    }
    pid_t resolved = 0;
    OSErr err = hi_resolve_psn(PSN, &resolved, NULL);
    if (err != noErr) {
        return err;
    }
    *pid = resolved;
    return noErr;
}

OSErr GetProcessForPID(pid_t pid, ProcessSerialNumber *PSN) {
    if (!PSN) {
        return paramErr;
    }
    if (pid <= 0) {
        return procNotFound;
    }
    struct kinfo_proc kp;
    if (!hi_query_proc_pid(pid, &kp)) {
        return procNotFound;
    }
    PSN->highLongOfPSN = 0;
    PSN->lowLongOfPSN = (UInt32)pid;
    return noErr;
}

OSErr SameProcess(const ProcessSerialNumber *psn1,
                  const ProcessSerialNumber *psn2, Boolean *result) {
    if (!psn1 || !psn2 || !result) {
        return paramErr;
    }
    *result = false;
    pid_t pid1 = 0, pid2 = 0;
    if (hi_resolve_psn(psn1, &pid1, NULL) != noErr) {
        return noErr;
    }
    if (hi_resolve_psn(psn2, &pid2, NULL) != noErr) {
        return noErr;
    }
    *result = (pid1 == pid2) ? true : false;
    return noErr;
}

typedef int (*hi_conn_pid_fn)(int cid, int *pid);
typedef int (*hi_main_conn_fn)(void);
typedef int (*hi_wm_state_fn)(int cid, uint32_t *focusedWid, uint32_t *count,
                              uint32_t *visible, uint32_t *switcher,
                              char *activeApp, size_t activeAppLen,
                              char *activeMenu, size_t activeMenuLen);
typedef int (*hi_window_owner_fn)(int cid, uint32_t wid, int *owner);

OSErr GetFrontProcess(ProcessSerialNumber *PSN) {
    if (!PSN) {
        return paramErr;
    }
    pid_t front_pid = 0;
    /* Prefer the live WindowServer focus owner when SkyLight is loaded. */
    hi_main_conn_fn main_conn = (hi_main_conn_fn)dlsym(RTLD_DEFAULT, "SLSMainConnectionID");
    hi_wm_state_fn wm_state = (hi_wm_state_fn)dlsym(RTLD_DEFAULT, "SLSQueryWMState");
    hi_window_owner_fn win_owner = (hi_window_owner_fn)dlsym(RTLD_DEFAULT, "SLSGetWindowOwner");
    hi_conn_pid_fn conn_pid = (hi_conn_pid_fn)dlsym(RTLD_DEFAULT, "SLSConnectionGetPID");
    if (main_conn && wm_state && win_owner && conn_pid) {
        int main_cid = main_conn();
        uint32_t focused = 0;
        if (wm_state(main_cid, &focused, NULL, NULL, NULL, NULL, 0, NULL, 0) == 0 &&
            focused != 0) {
            int owner_cid = 0;
            if (win_owner(main_cid, focused, &owner_cid) == 0 && owner_cid != 0) {
                int owner_pid = 0;
                if (conn_pid(owner_cid, &owner_pid) == 0 && owner_pid > 0) {
                    front_pid = (pid_t)owner_pid;
                }
            }
        }
    }
    if (front_pid <= 0) {
        front_pid = getpid();
    }
    PSN->highLongOfPSN = 0;
    PSN->lowLongOfPSN = (UInt32)front_pid;
    return noErr;
}

Boolean IsProcessVisible(const ProcessSerialNumber *PSN) {
    if (!PSN) {
        return false;
    }
    pid_t pid = 0;
    if (hi_resolve_psn(PSN, &pid, NULL) != noErr) {
        return false;
    }
    return EdenProcessIsVisiblePid((uint32_t)pid) ? true : false;
}

OSErr ShowHideProcess(const ProcessSerialNumber *PSN, Boolean visible) {
    if (!PSN) {
        return paramErr;
    }
    if (PSN->highLongOfPSN != 0) {
        return noErr;
    }
    uint32_t pid = 0;
    if (PSN->lowLongOfPSN == kCurrentProcess) {
        pid = (uint32_t)getpid();
    } else if (PSN->lowLongOfPSN == kSystemProcess) {
        pid = 1U;
    } else {
        pid = PSN->lowLongOfPSN;
    }
    if (pid != 0) {
        EdenProcessSetVisiblePid(pid, visible ? 1 : 0);
    }
    return noErr;
}

/* ============================================================================
 * Universal Access Zoom APIs (privacy / opt-in by default)
 * ============================================================================ */

Boolean UAZoomEnabled(void) {
    return false;
}

OSStatus UAZoomChangeFocus(const CGRect *inRect,
                           const CGRect *inHighlightRect,
                           UAZoomChangeFocusType inType) {
    (void)inHighlightRect;
    if (!inRect) {
        return paramErr;
    }
    if (inType != kUAZoomFocusTypeOther && inType != kUAZoomFocusTypeInsertionPoint) {
        return paramErr;
    }
    return noErr;
}

/* ============================================================================
 * AXTextMarkerRef (CFRuntime class)
 * ============================================================================ */

struct __AXTextMarker {
    CFRuntimeBase base;
    CFIndex length;
    UInt8 *bytes;
};

static CFTypeID g_ax_text_marker_type_id = _kCFRuntimeNotATypeID;
static pthread_once_t g_ax_text_marker_once = PTHREAD_ONCE_INIT;

static CFTypeRef ax_text_marker_copy(CFAllocatorRef allocator, CFTypeRef cf) {
    const struct __AXTextMarker *m = (const struct __AXTextMarker *)cf;
    return AXTextMarkerCreate(allocator, m->bytes, m->length);
}

static void ax_text_marker_finalize(CFTypeRef cf) {
    struct __AXTextMarker *m = (struct __AXTextMarker *)(uintptr_t)cf;
    free(m->bytes);
    m->bytes = NULL;
    m->length = 0;
}

static Boolean ax_text_marker_equal(CFTypeRef cf1, CFTypeRef cf2) {
    const struct __AXTextMarker *a = (const struct __AXTextMarker *)cf1;
    const struct __AXTextMarker *b = (const struct __AXTextMarker *)cf2;
    if (a->length != b->length) {
        return false;
    }
    if (a->length == 0) {
        return true;
    }
    return memcmp(a->bytes, b->bytes, (size_t)a->length) == 0;
}

static CFHashCode ax_text_marker_hash(CFTypeRef cf) {
    const struct __AXTextMarker *m = (const struct __AXTextMarker *)cf;
    uint64_t h = 14695981039346656037ULL;
    for (CFIndex i = 0; i < m->length; i++) {
        h ^= (uint64_t)m->bytes[i];
        h *= 1099511628211ULL;
    }
    return (CFHashCode)(h ^ (uint64_t)m->length);
}

static const CFRuntimeClass g_ax_text_marker_class = {
    .version = 0,
    .className = "AXTextMarker",
    .init = NULL,
    .copy = ax_text_marker_copy,
    .finalize = ax_text_marker_finalize,
    .equal = ax_text_marker_equal,
    .hash = ax_text_marker_hash,
    .copyFormattingDesc = NULL,
    .copyDebugDesc = NULL,
};

static void ax_text_marker_init_type(void) {
    g_ax_text_marker_type_id = _CFRuntimeRegisterClass(&g_ax_text_marker_class);
}

CFTypeID AXTextMarkerGetTypeID(void) {
    pthread_once(&g_ax_text_marker_once, ax_text_marker_init_type);
    return g_ax_text_marker_type_id;
}

AXTextMarkerRef AXTextMarkerCreate(CFAllocatorRef allocator, const UInt8 *bytes, CFIndex length) {
    if (length < 0 || (length > 0 && !bytes)) {
        return NULL;
    }
    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    CFTypeID tid = AXTextMarkerGetTypeID();
    struct __AXTextMarker *m = (struct __AXTextMarker *)(uintptr_t)_CFRuntimeCreateInstance(
        alloc, tid, sizeof(struct __AXTextMarker) - sizeof(CFRuntimeBase), NULL);
    if (!m) {
        return NULL;
    }
    m->length = length;
    m->bytes = NULL;
    if (length > 0) {
        m->bytes = (UInt8 *)malloc((size_t)length);
        if (!m->bytes) {
            m->length = 0;
            CFRelease(m);
            return NULL;
        }
        memcpy(m->bytes, bytes, (size_t)length);
    }
    return (AXTextMarkerRef)m;
}

CFIndex AXTextMarkerGetLength(AXTextMarkerRef marker) {
    if (!marker || CFGetTypeID(marker) != AXTextMarkerGetTypeID()) {
        return 0;
    }
    return marker->length;
}

const UInt8 *AXTextMarkerGetBytePtr(AXTextMarkerRef marker) {
    if (!marker || CFGetTypeID(marker) != AXTextMarkerGetTypeID()) {
        return NULL;
    }
    return marker->bytes;
}

/* ============================================================================
 * AXTextMarkerRangeRef (CFRuntime class)
 * ============================================================================ */

struct __AXTextMarkerRange {
    CFRuntimeBase base;
    AXTextMarkerRef startMarker;
    AXTextMarkerRef endMarker;
};

static CFTypeID g_ax_text_marker_range_type_id = _kCFRuntimeNotATypeID;
static pthread_once_t g_ax_text_marker_range_once = PTHREAD_ONCE_INIT;

static CFTypeRef ax_text_marker_range_copy(CFAllocatorRef allocator, CFTypeRef cf) {
    const struct __AXTextMarkerRange *r = (const struct __AXTextMarkerRange *)cf;
    return AXTextMarkerRangeCreate(allocator, r->startMarker, r->endMarker);
}

static void ax_text_marker_range_finalize(CFTypeRef cf) {
    struct __AXTextMarkerRange *r = (struct __AXTextMarkerRange *)(uintptr_t)cf;
    if (r->startMarker) {
        CFRelease(r->startMarker);
        r->startMarker = NULL;
    }
    if (r->endMarker) {
        CFRelease(r->endMarker);
        r->endMarker = NULL;
    }
}

static Boolean ax_text_marker_range_equal(CFTypeRef cf1, CFTypeRef cf2) {
    const struct __AXTextMarkerRange *a = (const struct __AXTextMarkerRange *)cf1;
    const struct __AXTextMarkerRange *b = (const struct __AXTextMarkerRange *)cf2;
    return CFEqual(a->startMarker, b->startMarker) && CFEqual(a->endMarker, b->endMarker);
}

static CFHashCode ax_text_marker_range_hash(CFTypeRef cf) {
    const struct __AXTextMarkerRange *r = (const struct __AXTextMarkerRange *)cf;
    return CFHash(r->startMarker) ^ (CFHash(r->endMarker) * 31U);
}

static const CFRuntimeClass g_ax_text_marker_range_class = {
    .version = 0,
    .className = "AXTextMarkerRange",
    .init = NULL,
    .copy = ax_text_marker_range_copy,
    .finalize = ax_text_marker_range_finalize,
    .equal = ax_text_marker_range_equal,
    .hash = ax_text_marker_range_hash,
    .copyFormattingDesc = NULL,
    .copyDebugDesc = NULL,
};

static void ax_text_marker_range_init_type(void) {
    g_ax_text_marker_range_type_id = _CFRuntimeRegisterClass(&g_ax_text_marker_range_class);
}

CFTypeID AXTextMarkerRangeGetTypeID(void) {
    pthread_once(&g_ax_text_marker_range_once, ax_text_marker_range_init_type);
    return g_ax_text_marker_range_type_id;
}

AXTextMarkerRangeRef AXTextMarkerRangeCreate(CFAllocatorRef allocator,
                                             AXTextMarkerRef startMarker,
                                             AXTextMarkerRef endMarker) {
    if (!startMarker || !endMarker) {
        return NULL;
    }
    CFTypeID markerTid = AXTextMarkerGetTypeID();
    if (CFGetTypeID(startMarker) != markerTid || CFGetTypeID(endMarker) != markerTid) {
        return NULL;
    }
    CFAllocatorRef alloc = allocator ? allocator : kCFAllocatorDefault;
    CFTypeID tid = AXTextMarkerRangeGetTypeID();
    struct __AXTextMarkerRange *r = (struct __AXTextMarkerRange *)(uintptr_t)_CFRuntimeCreateInstance(
        alloc, tid, sizeof(struct __AXTextMarkerRange) - sizeof(CFRuntimeBase), NULL);
    if (!r) {
        return NULL;
    }
    r->startMarker = (AXTextMarkerRef)CFRetain(startMarker);
    r->endMarker = (AXTextMarkerRef)CFRetain(endMarker);
    return (AXTextMarkerRangeRef)r;
}

AXTextMarkerRef AXTextMarkerRangeCopyStartMarker(AXTextMarkerRangeRef textMarkerRange) {
    if (!textMarkerRange || CFGetTypeID(textMarkerRange) != AXTextMarkerRangeGetTypeID() ||
        !textMarkerRange->startMarker) {
        return NULL;
    }
    return (AXTextMarkerRef)CFRetain(textMarkerRange->startMarker);
}

AXTextMarkerRef AXTextMarkerRangeCopyEndMarker(AXTextMarkerRangeRef textMarkerRange) {
    if (!textMarkerRange || CFGetTypeID(textMarkerRange) != AXTextMarkerRangeGetTypeID() ||
        !textMarkerRange->endMarker) {
        return NULL;
    }
    return (AXTextMarkerRef)CFRetain(textMarkerRange->endMarker);
}
