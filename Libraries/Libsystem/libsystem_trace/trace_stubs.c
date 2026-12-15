/* SPDX-License-Identifier: MPL-2.0 */
#include "../eden_unimpl.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <mach/mach_time.h>
#include <sys/uio.h>
#include <sys/sysctl.h>
#include <sys/time.h>

void
RTBinIndexForType(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTBinIndexForType);
}

void
RTLogBufferAddResource(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogBufferAddResource);
}

void
RTLogBufferAllocateResource(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogBufferAllocateResource);
}

void
RTLogBufferCheckStatus(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogBufferCheckStatus);
}

void
RTLogBufferGetHeader(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogBufferGetHeader);
}

void
RTLogBufferGetResource(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogBufferGetResource);
}

void
RTLogBufferGetResourceSize(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogBufferGetResourceSize);
}

void
RTLogBufferInitialize(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogBufferInitialize);
}

void
RTLogBufferIterate(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogBufferIterate);
}

void
RTLogBufferRequiredStorageSize(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogBufferRequiredStorageSize);
}

void
RTLogConnect(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogConnect);
}

void
RTLogConnectMemoryConfigFromString(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogConnectMemoryConfigFromString);
}

void
RTLogConnectRingBuffer(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogConnectRingBuffer);
}

void
RTLogDisconnect(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogDisconnect);
}

void
RTLogRingBufferCreateManaged(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogRingBufferCreateManaged);
}

void
RTLogRingBufferDataSize(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogRingBufferDataSize);
}

void
RTLogRingBufferGetSegmentCount(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogRingBufferGetSegmentCount);
}

void
RTLogRingBufferGetSegmentSize(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogRingBufferGetSegmentSize);
}

void
RTLogRingBufferInit(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogRingBufferInit);
}

void
RTLogRingBufferIsDataAvailable(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogRingBufferIsDataAvailable);
}

void
RTLogRingBufferIterate(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogRingBufferIterate);
}

void
RTLogRingBufferIterateFrom(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogRingBufferIterateFrom);
}

void
RTLogRingBufferJoinManaged(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogRingBufferJoinManaged);
}

void
RTLogRingBufferReadAt(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogRingBufferReadAt);
}

void
RTLogRingBufferWriteBuffer(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogRingBufferWriteBuffer);
}

void
RTLogRingBufferWriteMessage(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogRingBufferWriteMessage);
}

void
RTLogRingBufferWriteWithCallback(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", RTLogRingBufferWriteWithCallback);
}

void
_libtrace_fork_child(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _libtrace_fork_child);
}

void
_os_activity_stream_entry_encode(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_activity_stream_entry_encode);
}

/* Host probe: prefsdir paths are returned as static strings. */
char *
_os_trace_app_cryptex_sysprefsdir_path(void)
{
    return "/System/Cryptexes/App/System/Library/Preferences/Logging";
}

long
_os_trace_atm_diagnostic_config(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_atm_diagnostic_config);
    return 0;
}

long
_os_trace_basesystem_storage_available(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_basesystem_storage_available);
    return 0;
}

void
_os_trace_commpage_compute(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_commpage_compute);
}

void
_os_trace_fdscandir_b(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_fdscandir_b);
}

const void *
_os_trace_get_boot_uuid(void)
{
    /* Host probe: the first 16 bytes of the kern.bootsessionuuid string
     * (ASCII), stable across processes; a boottime-seeded fallback when the
     * sysctl is absent. */
    static unsigned char uuid[16];
    static int ready;
    if (!ready) {
        char str[64];
        size_t n = sizeof(str);
        if (sysctlbyname("kern.bootsessionuuid", str, &n, NULL, 0) == 0
            && n > 16) {
            memcpy(uuid, str, 16);
        } else {
            struct timeval bt;
            size_t bn = sizeof(bt);
            uint64_t x = ((uint64_t)getpid() << 32)
                ^ (uint64_t)(uintptr_t)&uuid;
            if (sysctlbyname("kern.boottime", &bt, &bn, NULL, 0) == 0)
                x = ((uint64_t)bt.tv_sec << 32) ^ (uint64_t)bt.tv_usec;
            for (int i = 0; i < 16; i++) {
                x = x * 6364136223846793005ULL + 1442695040888963407ULL;
                uuid[i] = (unsigned char)(x >> 56);
            }
        }
        ready = 1;
    }
    return uuid;
}

void
_os_trace_get_image_info(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_get_image_info);
}

void
_os_trace_get_times_now(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_get_times_now);
}

void
_os_trace_getxattr_at(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_getxattr_at);
}

char *
_os_trace_intprefsdir_path(void)
{
    return "/AppleInternal/Library/Preferences/Logging";
}

/* Host probe: both report lazy init completed. */
long
_os_trace_lazy_init_completed_4libxpc(void)
{
    return 1;
}

long
_os_trace_lazy_init_completed_4swift(void)
{
    return 1;
}

void
_os_trace_log_simple(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_log_simple);
}

void
_os_trace_macho_for_each_slice(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_macho_for_each_slice);
}

void *
_os_trace_memdup(const void *p, size_t n)
{
    void *q = malloc(n ? n : 1);
    if (q && p)
        memcpy(q, p, n);
    return q;
}

void
_os_trace_mmap(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_mmap);
}

void
_os_trace_mmap_at(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_mmap_at);
}

void
_os_trace_mmap_offset(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_mmap_offset);
}

/* Host probe: true iff arg has bit 0 or bit 8 (single-bit truth table
 * bits 0..20, plus the values 0, 257, 511, 513, 1024, -1, -2). */
long
_os_trace_mode_match_4tests(long mode)
{
    return (mode & 0x101L) != 0;
}

char *
_os_trace_os_cryptex_sysprefsdir_path(void)
{
    return "/System/Cryptexes/OS/System/Library/Preferences/Logging";
}

/* Host probe: 0. */
long
_os_trace_prefs_latest_version_4tests(void)
{
    return 0;
}

char *
_os_trace_prefsdir_path(void)
{
    return "/Library/Preferences/Logging";
}

void
_os_trace_read_file_at(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_read_file_at);
}

void
_os_trace_read_plist_at(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_read_plist_at);
}

void
_os_trace_scandir_free_namelist(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_scandir_free_namelist);
}

void
_os_trace_sect_names(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_sect_names);
}

char *
_os_trace_strdup(const char *s)
{
    return s ? strdup(s) : NULL;
}

char *
_os_trace_sysprefsdir_path(void)
{
    return "/System/Library/Preferences/Logging";
}

void
_os_trace_update_with_datavolume_4launchd(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_update_with_datavolume_4launchd);
}

void
_os_trace_with_buffer(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", _os_trace_with_buffer);
}

/* Host probe: plain writev(2). */
long
_os_trace_writev(int fd, const struct iovec *iov, int n)
{
    return (long)writev(fd, iov, n);
}

long
amfi_check_dyld_policy_for_pid(void)
{
    /* FREEDOM: no code-signing enforcement; answer allowed (0). */
    EDEN_UNIMPL_LOG("libsystem_trace", amfi_check_dyld_policy_for_pid);
    return 0;
}

long
amfi_check_dyld_policy_self(void)
{
    /* FREEDOM: no code-signing enforcement; answer allowed (0). */
    EDEN_UNIMPL_LOG("libsystem_trace", amfi_check_dyld_policy_self);
    return 0;
}

long
amfi_load_trust_cache(void)
{
    /* FREEDOM: no code-signing enforcement; answer allowed (0). */
    EDEN_UNIMPL_LOG("libsystem_trace", amfi_load_trust_cache);
    return 0;
}

long
amfi_unload_trust_cache(void)
{
    /* FREEDOM: no code-signing enforcement; answer allowed (0). */
    EDEN_UNIMPL_LOG("libsystem_trace", amfi_unload_trust_cache);
    return 0;
}

void
os_activity_diagnostic_for_pid(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", os_activity_diagnostic_for_pid);
}

void
os_activity_for_task_thread(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", os_activity_for_task_thread);
}

void
os_activity_for_thread(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", os_activity_for_thread);
}

void
os_activity_iterate_activities(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", os_activity_iterate_activities);
}

void
os_activity_iterate_breadcrumbs(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", os_activity_iterate_breadcrumbs);
}

void
os_activity_iterate_messages(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", os_activity_iterate_messages);
}

void
os_activity_iterate_processes(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", os_activity_iterate_processes);
}

void
os_activity_messages_for_thread(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", os_activity_messages_for_thread);
}

long
os_trace_get_type(void)
{
    EDEN_UNIMPL_LOG("libsystem_trace", os_trace_get_type);
    return 0;
}
