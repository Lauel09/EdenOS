/* SPDX-License-Identifier: MPL-2.0 */
#import "PLMetrics.h"

#include <dlfcn.h>
#include <errno.h>
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <mach/processor_info.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <sys/proc.h>
#include <sys/statvfs.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <unistd.h>

/* Dynamic optional lookup for proc_pidinfo(PROC_PIDTASKINFO) so binary works
   cleanly on both host macOS and EdenOS XNU without hard symbol coupling. */
typedef struct {
    uint64_t pti_virtual_size;
    uint64_t pti_resident_size;
    uint64_t pti_total_user;
    uint64_t pti_total_system;
    uint64_t pti_threads_user;
    uint64_t pti_threads_system;
    int32_t pti_policy;
    int32_t pti_faults;
    int32_t pti_pageins;
    int32_t pti_cow_faults;
    int32_t pti_messages_sent;
    int32_t pti_messages_received;
    int32_t pti_syscalls_mach;
    int32_t pti_syscalls_unix;
    int32_t pti_csw;
    int32_t pti_threadnum;
    int32_t pti_numrunning;
    int32_t pti_priority;
} PLProcTaskInfo;

typedef int (*PLProcPidInfoFn)(int pid, int flavor, uint64_t arg, void *buffer, int buffersize);

static const int kPLProcPidTaskInfoFlavor = 4;

@implementation PLProcessInfo
@end

@implementation PLSystemSnapshot
@end

@interface PLMetricsCollector () {
    BOOL _hasPrevCPU;
    uint64_t _prevUser;
    uint64_t _prevSystem;
    uint64_t _prevIdle;
    uint64_t _prevNice;
    PLProcPidInfoFn _procPidInfoFn;
    BOOL _probedProcPidInfo;
}
@end

@implementation PLMetricsCollector

- (instancetype)init {
    self = [super init];
    if (self) {
        _hasPrevCPU = NO;
        _prevUser = 0;
        _prevSystem = 0;
        _prevIdle = 0;
        _prevNice = 0;
        _procPidInfoFn = NULL;
        _probedProcPidInfo = NO;
    }
    return self;
}

- (PLProcPidInfoFn)_resolveProcPidInfo {
    if (!_probedProcPidInfo) {
        _probedProcPidInfo = YES;
        _procPidInfoFn = (PLProcPidInfoFn)dlsym(RTLD_DEFAULT, "proc_pidinfo");
    }
    return _procPidInfoFn;
}

- (void)_collectCPUInto:(PLSystemSnapshot *)snap {
    int ncpu = 0;
    size_t ncpuLen = sizeof(ncpu);
    if (sysctlbyname("hw.logicalcpu", &ncpu, &ncpuLen, NULL, 0) != 0 || ncpu <= 0) {
        ncpuLen = sizeof(ncpu);
        if (sysctlbyname("hw.ncpu", &ncpu, &ncpuLen, NULL, 0) != 0 || ncpu <= 0) {
            ncpu = 1;
        }
    }
    snap.cpuCoreCount = (uint32_t)ncpu;

#if defined(__aarch64__) || defined(__arm64__)
    snap.cpuArchName = @"arm64";
#elif defined(__x86_64__)
    snap.cpuArchName = @"x86_64";
#else
    snap.cpuArchName = @"unknown";
#endif

    /* Primary: host_statistics64(HOST_CPU_LOAD_INFO) deltas. */
    host_cpu_load_info_data_t cpuInfo;
    mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
    kern_return_t kr =
        host_statistics64(mach_host_self(), HOST_CPU_LOAD_INFO, (host_info64_t)&cpuInfo, &count);
    if (kr == KERN_SUCCESS) {
        uint64_t curUser = cpuInfo.cpu_ticks[CPU_STATE_USER];
        uint64_t curSys = cpuInfo.cpu_ticks[CPU_STATE_SYSTEM];
        uint64_t curIdle = cpuInfo.cpu_ticks[CPU_STATE_IDLE];
        uint64_t curNice = cpuInfo.cpu_ticks[CPU_STATE_NICE];

        if (_hasPrevCPU) {
            uint64_t dUser = (curUser >= _prevUser) ? (curUser - _prevUser) : 0;
            uint64_t dSys = (curSys >= _prevSystem) ? (curSys - _prevSystem) : 0;
            uint64_t dIdle = (curIdle >= _prevIdle) ? (curIdle - _prevIdle) : 0;
            uint64_t dNice = (curNice >= _prevNice) ? (curNice - _prevNice) : 0;
            uint64_t total = dUser + dSys + dIdle + dNice;
            if (total > 0) {
                snap.cpuUserPercent = 100.0 * (double)(dUser + dNice) / (double)total;
                snap.cpuSystemPercent = 100.0 * (double)dSys / (double)total;
                snap.cpuIdlePercent = 100.0 * (double)dIdle / (double)total;
                snap.cpuTotalPercent = snap.cpuUserPercent + snap.cpuSystemPercent;
            } else {
                snap.cpuIdlePercent = 100.0;
            }
        } else {
            uint64_t total = curUser + curSys + curIdle + curNice;
            if (total > 0) {
                snap.cpuUserPercent = 100.0 * (double)(curUser + curNice) / (double)total;
                snap.cpuSystemPercent = 100.0 * (double)curSys / (double)total;
                snap.cpuIdlePercent = 100.0 * (double)curIdle / (double)total;
                snap.cpuTotalPercent = snap.cpuUserPercent + snap.cpuSystemPercent;
            } else {
                snap.cpuIdlePercent = 100.0;
            }
        }

        _prevUser = curUser;
        _prevSystem = curSys;
        _prevIdle = curIdle;
        _prevNice = curNice;
        _hasPrevCPU = YES;
        snap.cpuOK = YES;
        return;
    }

    /* Fallback: host_processor_info(PROCESSOR_CPU_LOAD_INFO). */
    natural_t procCount = 0;
    processor_info_array_t procInfo = NULL;
    mach_msg_type_number_t procInfoCnt = 0;
    kr = host_processor_info(mach_host_self(), PROCESSOR_CPU_LOAD_INFO, &procCount, &procInfo,
                             &procInfoCnt);
    if (kr == KERN_SUCCESS && procInfo != NULL && procCount > 0) {
        uint64_t sumU = 0, sumS = 0, sumI = 0, sumN = 0;
        for (natural_t i = 0; i < procCount; i++) {
            sumU += (uint64_t)procInfo[CPU_STATE_MAX * i + CPU_STATE_USER];
            sumS += (uint64_t)procInfo[CPU_STATE_MAX * i + CPU_STATE_SYSTEM];
            sumI += (uint64_t)procInfo[CPU_STATE_MAX * i + CPU_STATE_IDLE];
            sumN += (uint64_t)procInfo[CPU_STATE_MAX * i + CPU_STATE_NICE];
        }
        vm_deallocate(mach_task_self(), (vm_address_t)procInfo,
                      (vm_size_t)procInfoCnt * sizeof(integer_t));
        uint64_t total = sumU + sumS + sumI + sumN;
        if (total > 0) {
            snap.cpuUserPercent = 100.0 * (double)(sumU + sumN) / (double)total;
            snap.cpuSystemPercent = 100.0 * (double)sumS / (double)total;
            snap.cpuIdlePercent = 100.0 * (double)sumI / (double)total;
            snap.cpuTotalPercent = snap.cpuUserPercent + snap.cpuSystemPercent;
        }
        snap.cpuOK = YES;
    }
}

- (void)_collectMemoryInto:(PLSystemSnapshot *)snap {
    uint64_t memsize = 0;
    size_t memLen = sizeof(memsize);
    if (sysctlbyname("hw.memsize", &memsize, &memLen, NULL, 0) != 0 || memsize == 0) {
        return;
    }

    vm_size_t pageSize = 0;
    if (host_page_size(mach_host_self(), &pageSize) != KERN_SUCCESS || pageSize == 0) {
        pageSize = (vm_size_t)getpagesize();
    }

    vm_statistics64_data_t vmStats;
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    kern_return_t kr =
        host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vmStats, &count);
    if (kr != KERN_SUCCESS) {
        return;
    }

    uint64_t ps = (uint64_t)pageSize;
    snap.memTotalBytes = memsize;
    snap.memActiveBytes = (uint64_t)vmStats.active_count * ps;
    snap.memWiredBytes = (uint64_t)vmStats.wire_count * ps;
    snap.memCompressedBytes = (uint64_t)vmStats.compressor_page_count * ps;
    snap.memFreeBytes = ((uint64_t)vmStats.free_count + (uint64_t)vmStats.inactive_count) * ps;
    uint64_t used = snap.memActiveBytes + snap.memWiredBytes + snap.memCompressedBytes;
    snap.memUsedBytes = (used <= memsize) ? used : memsize;
    snap.memOK = (memsize > 0);
}

static NSString *PLProcessStateString(char pstat) {
    switch (pstat) {
    case SIDL:
        return @"Idle";
    case SRUN:
        return @"Running";
    case SSLEEP:
        return @"Sleeping";
    case SSTOP:
        return @"Stopped";
    case SZOMB:
        return @"Zombie";
    default:
        return @"Active";
    }
}

- (void)_collectProcessesInto:(PLSystemSnapshot *)snap {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t bufSize = 0;
    if (sysctl(mib, 4, NULL, &bufSize, NULL, 0) != 0 || bufSize == 0) {
        snap.processes = @[];
        return;
    }

    /* Add headroom for processes spawned between size probe and fetch. */
    bufSize += bufSize / 4 + sizeof(struct kinfo_proc) * 16;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(bufSize);
    if (!procs) {
        snap.processes = @[];
        return;
    }

    if (sysctl(mib, 4, procs, &bufSize, NULL, 0) != 0) {
        free(procs);
        snap.processes = @[];
        return;
    }

    size_t count = bufSize / sizeof(struct kinfo_proc);
    uint64_t pageBytes = (uint64_t)getpagesize();
    PLProcPidInfoFn pidInfoFn = [self _resolveProcPidInfo];
    NSMutableArray<PLProcessInfo *> *list = [NSMutableArray arrayWithCapacity:count];

    for (size_t i = 0; i < count; i++) {
        const struct kinfo_proc *kp = &procs[i];
        pid_t pid = kp->kp_proc.p_pid;
        if (pid < 0)
            continue;

        PLProcessInfo *info = [[PLProcessInfo alloc] init];
        info.pid = pid;
        info.ppid = kp->kp_eproc.e_ppid;
        info.uid = kp->kp_eproc.e_ucred.cr_uid;

        char nameBuf[MAXCOMLEN + 1];
        memcpy(nameBuf, kp->kp_proc.p_comm, MAXCOMLEN);
        nameBuf[MAXCOMLEN] = '\0';
        NSString *name = [NSString stringWithUTF8String:nameBuf];
        info.name = (name.length > 0) ? name : @"(unknown)";
        info.state = PLProcessStateString(kp->kp_proc.p_stat);

        double pct = 0.0;
        if (FSCALE > 0) {
            pct = 100.0 * (double)kp->kp_proc.p_pctcpu / (double)FSCALE;
        }
        info.cpuPercent = (pct >= 0.0) ? pct : 0.0;

        uint64_t rss = 0;
        if (pidInfoFn && pid > 0) {
            PLProcTaskInfo ti;
            memset(&ti, 0, sizeof(ti));
            int ret = pidInfoFn((int)pid, kPLProcPidTaskInfoFlavor, 0, &ti, (int)sizeof(ti));
            if (ret == (int)sizeof(ti) && ti.pti_resident_size > 0) {
                rss = ti.pti_resident_size;
            }
        }
        if (rss == 0 && kp->kp_eproc.e_xrssize > 0) {
            rss = (uint64_t)kp->kp_eproc.e_xrssize * pageBytes;
        }
        info.rssBytes = rss;
        [list addObject:info];
    }

    free(procs);
    snap.processes = list;
}

- (void)_collectDiskAndUptimeInto:(PLSystemSnapshot *)snap {
    struct statvfs st;
    memset(&st, 0, sizeof(st));
    if (statvfs("/", &st) == 0 && st.f_blocks > 0) {
        uint64_t unit = (st.f_frsize > 0) ? (uint64_t)st.f_frsize : (uint64_t)st.f_bsize;
        uint64_t total = (uint64_t)st.f_blocks * unit;
        uint64_t avail = (uint64_t)st.f_bavail * unit;
        snap.diskTotalBytes = total;
        snap.diskFreeBytes = avail;
        snap.diskUsedBytes = (total > avail) ? (total - avail) : 0;
        snap.diskOK = (total > 0);
    }

    struct timeval boottime;
    memset(&boottime, 0, sizeof(boottime));
    size_t btLen = sizeof(boottime);
    if (sysctlbyname("kern.boottime", &boottime, &btLen, NULL, 0) == 0 && boottime.tv_sec > 0) {
        struct timeval now;
        gettimeofday(&now, NULL);
        if (now.tv_sec >= boottime.tv_sec) {
            snap.uptimeSeconds = (uint64_t)(now.tv_sec - boottime.tv_sec);
            snap.uptimeOK = YES;
        }
    }

    double avgs[3] = {0.0, 0.0, 0.0};
    if (getloadavg(avgs, 3) == 3) {
        snap.loadAvg1 = avgs[0];
        snap.loadAvg5 = avgs[1];
        snap.loadAvg15 = avgs[2];
    }
}

- (PLSystemSnapshot *)collectSnapshot {
    PLSystemSnapshot *snap = [[PLSystemSnapshot alloc] init];
    [self _collectCPUInto:snap];
    [self _collectMemoryInto:snap];
    [self _collectProcessesInto:snap];
    [self _collectDiskAndUptimeInto:snap];
    return snap;
}

+ (BOOL)terminateProcessWithPID:(pid_t)pid error:(NSString **)outError {
    if (pid <= 1 || pid == getpid()) {
        if (outError) {
            *outError = @"Protected system or self process cannot be terminated.";
        }
        return NO;
    }
    if (kill(pid, SIGTERM) != 0) {
        if (outError) {
            *outError = [NSString
                stringWithFormat:@"kill(%d, SIGTERM) failed: %s", (int)pid, strerror(errno)];
        }
        return NO;
    }
    return YES;
}

+ (NSString *)formatBytes:(uint64_t)bytes {
    double b = (double)bytes;
    if (b >= 1024.0 * 1024.0 * 1024.0) {
        return [NSString stringWithFormat:@"%.2f GB", b / (1024.0 * 1024.0 * 1024.0)];
    }
    if (b >= 1024.0 * 1024.0) {
        return [NSString stringWithFormat:@"%.1f MB", b / (1024.0 * 1024.0)];
    }
    if (b >= 1024.0) {
        return [NSString stringWithFormat:@"%.0f KB", b / 1024.0];
    }
    return [NSString stringWithFormat:@"%llu B", (unsigned long long)bytes];
}

+ (NSString *)formatUptime:(uint64_t)seconds {
    uint64_t days = seconds / 86400;
    uint64_t hours = (seconds % 86400) / 3600;
    uint64_t mins = (seconds % 3600) / 60;
    if (days > 0) {
        return [NSString stringWithFormat:@"%llud %lluh %llum", (unsigned long long)days,
                                          (unsigned long long)hours, (unsigned long long)mins];
    }
    if (hours > 0) {
        return [NSString
            stringWithFormat:@"%lluh %llum", (unsigned long long)hours, (unsigned long long)mins];
    }
    return [NSString stringWithFormat:@"%llum %llus", (unsigned long long)mins,
                                      (unsigned long long)(seconds % 60)];
}

@end
