/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
#import "PLMetrics.h"

#include <dlfcn.h>
#include <errno.h>
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <mach/mach_time.h>
#include <mach/processor_info.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/route.h>
#include <pwd.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <sys/proc.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/statvfs.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <unistd.h>

/* Exact Darwin ABI structs for dynamic proc_pidinfo / proc_pid_rusage lookup so
   Pulse builds and runs cleanly on both host macOS and EdenOS XNU. */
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

typedef struct {
    uint32_t pbi_flags;
    uint32_t pbi_status;
    uint32_t pbi_xstatus;
    uint32_t pbi_pid;
    uint32_t pbi_ppid;
    uint32_t pbi_uid;
    uint32_t pbi_gid;
    uint32_t pbi_ruid;
    uint32_t pbi_rgid;
    uint32_t pbi_svuid;
    uint32_t pbi_svgid;
    uint32_t rfu_1;
    char pbi_comm[16];
    char pbi_name[32];
    uint32_t pbi_nfiles;
    uint32_t pbi_pgid;
    uint32_t pbi_pjobc;
    uint32_t e_tdev;
    uint32_t e_tpgid;
    int32_t pbi_nice;
    uint64_t pbi_start_tvsec;
    uint64_t pbi_start_tvusec;
} PLProcBSDInfo;

typedef struct {
    PLProcBSDInfo pbsd;
    PLProcTaskInfo ptinfo;
} PLProcTaskAllInfo;

/* Matches struct rusage_info_v2 in <sys/resource.h> (296 bytes). */
typedef struct {
    uint8_t ri_uuid[16];
    uint64_t ri_user_time;
    uint64_t ri_system_time;
    uint64_t ri_pkg_idle_wkups;
    uint64_t ri_interrupt_wkups;
    uint64_t ri_pageins;
    uint64_t ri_wired_size;
    uint64_t ri_resident_size;
    uint64_t ri_phys_footprint;
    uint64_t ri_proc_start_abstime;
    uint64_t ri_proc_exit_abstime;
    uint64_t ri_child_user_time;
    uint64_t ri_child_system_time;
    uint64_t ri_child_pkg_idle_wkups;
    uint64_t ri_child_interrupt_wkups;
    uint64_t ri_child_pageins;
    uint64_t ri_child_elapsed_abstime;
    uint64_t ri_diskio_bytesread;
    uint64_t ri_diskio_byteswritten;
} PLRusageInfoV2;

typedef int (*PLProcPidInfoFn)(int pid, int flavor, uint64_t arg, void *buffer, int buffersize);
typedef int (*PLProcPidRusageFn)(int pid, int flavor, void *buffer);

static const int kPLProcPidTaskAllInfoFlavor = 2;
static const int kPLProcPidTaskInfoFlavor = 4;
static const int kPLRusageInfoV2Flavor = 2;
static const int kPLRusageInfoV0Flavor = 0;

static uint64_t PLMachTicksToNs(uint64_t ticks, mach_timebase_info_data_t tb) {
    if (tb.denom == 0) {
        return ticks;
    }
    return (uint64_t)(((__uint128_t)ticks * (__uint128_t)tb.numer) / (__uint128_t)tb.denom);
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

@implementation PLProcessInfo
@end

@implementation PLNetworkInterfaceInfo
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
    PLProcPidRusageFn _procPidRusageFn;
    BOOL _probedProcInfo;

    mach_timebase_info_data_t _timebase;
    mach_port_t _hostPort;
    uint32_t _cachedCpuCoreCount;
    uint64_t _cachedMemSize;
    uint64_t _cachedPageSize;
    time_t _cachedBootTimeSec;

    /* Reusable scratch buffers to avoid per-tick heap churn. */
    struct kinfo_proc *_kprocBuf;
    size_t _kprocCap;
    uint8_t *_ifBuf;
    size_t _ifCap;

    NSMutableDictionary<NSNumber *, NSNumber *> *_prevProcCpuNs;
    uint64_t _prevProcSampleWallNs;

    BOOL _hasPrevDiskTotals;
    uint64_t _prevDiskReadBytes;
    uint64_t _prevDiskWriteBytes;
    uint64_t _prevDiskWallNs;

    BOOL _hasPrevWakeups;
    uint64_t _prevTotalIdleWakeups;
    uint64_t _prevWakeupsWallNs;

    NSMutableDictionary<NSString *, NSArray<NSNumber *> *> *_prevIfBytes;
    uint64_t _prevNetWallNs;

    NSMutableDictionary<NSNumber *, NSString *> *_uidNameCache;
}
@end

@implementation PLMetricsCollector

- (instancetype)init {
    self = [super init];
    if (self) {
        _timebase.numer = 1;
        _timebase.denom = 1;
        (void)mach_timebase_info(&_timebase);
        if (_timebase.denom == 0) {
            _timebase.numer = 1;
            _timebase.denom = 1;
        }
        _hostPort = mach_host_self();
        _prevProcCpuNs = [NSMutableDictionary dictionary];
        _prevIfBytes = [NSMutableDictionary dictionary];
        _uidNameCache = [NSMutableDictionary dictionary];
    }
    return self;
}

- (void)dealloc {
    free(_kprocBuf);
    _kprocBuf = NULL;
    free(_ifBuf);
    _ifBuf = NULL;
    if (_hostPort != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), _hostPort);
        _hostPort = MACH_PORT_NULL;
    }
}

- (void)_probeProcInfoSymbols {
    if (!_probedProcInfo) {
        _probedProcInfo = YES;
        _procPidInfoFn = (PLProcPidInfoFn)dlsym(RTLD_DEFAULT, "proc_pidinfo");
        _procPidRusageFn = (PLProcPidRusageFn)dlsym(RTLD_DEFAULT, "proc_pid_rusage");
    }
}

- (NSString *)_usernameForUID:(uid_t)uid {
    NSNumber *key = @(uid);
    NSString *cached = _uidNameCache[key];
    if (cached) {
        return cached;
    }
    struct passwd pwd;
    struct passwd *res = NULL;
    char buf[512];
    NSString *name = nil;
    if (getpwuid_r(uid, &pwd, buf, sizeof(buf), &res) == 0 && res != NULL &&
        res->pw_name != NULL && res->pw_name[0] != '\0') {
        name = [NSString stringWithUTF8String:res->pw_name];
    }
    if (!name || name.length == 0) {
        name = [NSString stringWithFormat:@"%u", (unsigned)uid];
    }
    _uidNameCache[key] = name;
    return name;
}

- (void)_collectCPUInto:(PLSystemSnapshot *)snap {
    if (_cachedCpuCoreCount == 0) {
        int ncpu = 0;
        size_t ncpuLen = sizeof(ncpu);
        if (sysctlbyname("hw.logicalcpu", &ncpu, &ncpuLen, NULL, 0) != 0 || ncpu <= 0) {
            ncpuLen = sizeof(ncpu);
            if (sysctlbyname("hw.ncpu", &ncpu, &ncpuLen, NULL, 0) != 0 || ncpu <= 0) {
                ncpu = 1;
            }
        }
        _cachedCpuCoreCount = (uint32_t)ncpu;
    }
    snap.cpuCoreCount = _cachedCpuCoreCount;

#if defined(__aarch64__) || defined(__arm64__)
    snap.cpuArchName = @"arm64";
#elif defined(__x86_64__)
    snap.cpuArchName = @"x86_64";
#else
    snap.cpuArchName = @"unknown";
#endif

    if (_hostPort == MACH_PORT_NULL) {
        return;
    }

    host_cpu_load_info_data_t cpuInfo;
    mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
    kern_return_t kr =
        host_statistics64(_hostPort, HOST_CPU_LOAD_INFO, (host_info64_t)&cpuInfo, &count);
    if (kr == KERN_SUCCESS) {
        uint64_t curUser = cpuInfo.cpu_ticks[CPU_STATE_USER];
        uint64_t curSys = cpuInfo.cpu_ticks[CPU_STATE_SYSTEM];
        uint64_t curIdle = cpuInfo.cpu_ticks[CPU_STATE_IDLE];
        uint64_t curNice = cpuInfo.cpu_ticks[CPU_STATE_NICE];

        uint64_t u = curUser, s = curSys, idl = curIdle, n = curNice;
        if (_hasPrevCPU) {
            u = (curUser >= _prevUser) ? (curUser - _prevUser) : 0;
            s = (curSys >= _prevSystem) ? (curSys - _prevSystem) : 0;
            idl = (curIdle >= _prevIdle) ? (curIdle - _prevIdle) : 0;
            n = (curNice >= _prevNice) ? (curNice - _prevNice) : 0;
        }
        uint64_t total = u + s + idl + n;
        if (total > 0) {
            snap.cpuUserPercent = 100.0 * (double)(u + n) / (double)total;
            snap.cpuSystemPercent = 100.0 * (double)s / (double)total;
            snap.cpuIdlePercent = 100.0 * (double)idl / (double)total;
            snap.cpuTotalPercent = snap.cpuUserPercent + snap.cpuSystemPercent;
        } else {
            snap.cpuIdlePercent = 100.0;
        }

        _prevUser = curUser;
        _prevSystem = curSys;
        _prevIdle = curIdle;
        _prevNice = curNice;
        _hasPrevCPU = YES;
        snap.cpuOK = YES;
        return;
    }

    natural_t procCount = 0;
    processor_info_array_t procInfo = NULL;
    mach_msg_type_number_t procInfoCnt = 0;
    kr = host_processor_info(_hostPort, PROCESSOR_CPU_LOAD_INFO, &procCount, &procInfo,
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
    if (_cachedMemSize == 0) {
        uint64_t memsize = 0;
        size_t memLen = sizeof(memsize);
        if (sysctlbyname("hw.memsize", &memsize, &memLen, NULL, 0) != 0 || memsize == 0) {
            return;
        }
        _cachedMemSize = memsize;
    }
    if (_hostPort == MACH_PORT_NULL) {
        return;
    }
    if (_cachedPageSize == 0) {
        vm_size_t pageSize = 0;
        if (host_page_size(_hostPort, &pageSize) != KERN_SUCCESS || pageSize == 0) {
            pageSize = (vm_size_t)getpagesize();
        }
        _cachedPageSize = (uint64_t)pageSize;
    }

    vm_statistics64_data_t vmStats;
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    kern_return_t kr =
        host_statistics64(_hostPort, HOST_VM_INFO64, (host_info64_t)&vmStats, &count);
    if (kr != KERN_SUCCESS) {
        return;
    }

    uint64_t ps = _cachedPageSize;
    uint64_t memsize = _cachedMemSize;
    snap.memTotalBytes = memsize;
    snap.memActiveBytes = (uint64_t)vmStats.active_count * ps;
    snap.memWiredBytes = (uint64_t)vmStats.wire_count * ps;
    snap.memCompressedBytes = (uint64_t)vmStats.compressor_page_count * ps;
    uint64_t internalPages = (vmStats.internal_page_count >= vmStats.purgeable_count)
                                 ? (vmStats.internal_page_count - vmStats.purgeable_count)
                                 : vmStats.active_count;
    snap.memAppBytes = internalPages * ps;
    snap.memCachedBytes = ((uint64_t)vmStats.external_page_count + vmStats.purgeable_count) * ps;
    snap.memFreeBytes = ((uint64_t)vmStats.free_count + (uint64_t)vmStats.inactive_count) * ps;

    uint64_t used = snap.memAppBytes + snap.memWiredBytes + snap.memCompressedBytes;
    if (used == 0) {
        used = snap.memActiveBytes + snap.memWiredBytes + snap.memCompressedBytes;
    }
    snap.memUsedBytes = (used <= memsize) ? used : memsize;

    struct xsw_usage swapUsage;
    memset(&swapUsage, 0, sizeof(swapUsage));
    size_t swapLen = sizeof(swapUsage);
    if (sysctlbyname("vm.swapusage", &swapUsage, &swapLen, NULL, 0) == 0) {
        snap.memSwapUsedBytes = swapUsage.xsu_used;
    }

    snap.memOK = (memsize > 0);
}

- (void)_collectProcessesInto:(PLSystemSnapshot *)snap needTaskInfo:(BOOL)needTaskInfo needRusage:(BOOL)needRusage {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t bufSize = 0;
    if (sysctl(mib, 4, NULL, &bufSize, NULL, 0) != 0 || bufSize == 0) {
        snap.processes = @[];
        return;
    }

    size_t needed = bufSize + bufSize / 4 + sizeof(struct kinfo_proc) * 16;
    if (needed > _kprocCap) {
        struct kinfo_proc *grown = (struct kinfo_proc *)realloc(_kprocBuf, needed);
        if (!grown) {
            snap.processes = @[];
            return;
        }
        _kprocBuf = grown;
        _kprocCap = needed;
    }

    size_t fetched = _kprocCap;
    if (sysctl(mib, 4, _kprocBuf, &fetched, NULL, 0) != 0) {
        snap.processes = @[];
        return;
    }

    [self _probeProcInfoSymbols];
    size_t count = fetched / sizeof(struct kinfo_proc);
    uint64_t pageBytes = (_cachedPageSize > 0) ? _cachedPageSize : (uint64_t)getpagesize();
    uint64_t nowWallNs = PLMachTicksToNs(mach_absolute_time(), _timebase);
    uint64_t deltaWallNs = (_prevProcSampleWallNs > 0 && nowWallNs > _prevProcSampleWallNs)
                               ? (nowWallNs - _prevProcSampleWallNs)
                               : 0;
    double maxCpuPct = 100.0 * (double)(snap.cpuCoreCount > 0 ? snap.cpuCoreCount : 1u);
    pid_t selfPid = getpid();

    NSMutableArray<PLProcessInfo *> *list = [NSMutableArray arrayWithCapacity:count];
    NSMutableDictionary<NSNumber *, NSNumber *> *nextProcCpuNs =
        needTaskInfo ? [NSMutableDictionary dictionaryWithCapacity:count] : nil;

    NSUInteger totalThreads = 0;
    uint64_t sumDiskRead = 0;
    uint64_t sumDiskWrite = 0;
    uint64_t sumIdleWkups = 0;
    uint64_t sumIntWkups = 0;

    for (size_t i = 0; i < count; i++) {
        @autoreleasepool {
            const struct kinfo_proc *kp = &_kprocBuf[i];
            pid_t pid = kp->kp_proc.p_pid;
            if (pid < 0) {
                continue;
            }

            PLProcessInfo *info = [[PLProcessInfo alloc] init];
            info.pid = pid;
            info.ppid = kp->kp_eproc.e_ppid;
            info.uid = kp->kp_eproc.e_ucred.cr_uid;
            info.username = [self _usernameForUID:info.uid];

            char nameBuf[MAXCOMLEN + 1];
            memcpy(nameBuf, kp->kp_proc.p_comm, MAXCOMLEN);
            nameBuf[MAXCOMLEN] = '\0';
            NSString *name = [NSString stringWithUTF8String:nameBuf];
            info.name = (name.length > 0) ? name : @"(unknown)";
            info.state = PLProcessStateString(kp->kp_proc.p_stat);

            if (kp->kp_proc.p_stat == SZOMB) {
                info.cpuPercent = 0.0;
                info.rssBytes = 0;
                [list addObject:info];
                continue;
            }

            BOOL hasCpuSample = NO;
            uint64_t totalCpuNs = 0;
            uint64_t rss = 0;
            uint32_t threads = 0;

            if (needTaskInfo && _procPidInfoFn && pid > 0) {
                PLProcTaskAllInfo tai;
                memset(&tai, 0, sizeof(tai));
                int allRet = _procPidInfoFn((int)pid, kPLProcPidTaskAllInfoFlavor, 0, &tai,
                                            (int)sizeof(tai));
                if (allRet == (int)sizeof(tai)) {
                    hasCpuSample = YES;
                    totalCpuNs = PLMachTicksToNs(
                        tai.ptinfo.pti_total_user + tai.ptinfo.pti_total_system, _timebase);
                    rss = tai.ptinfo.pti_resident_size;
                    if (tai.ptinfo.pti_threadnum > 0) {
                        threads = (uint32_t)tai.ptinfo.pti_threadnum;
                    }
                    if (tai.pbsd.pbi_name[0] != '\0') {
                        char longName[33];
                        memcpy(longName, tai.pbsd.pbi_name, 32);
                        longName[32] = '\0';
                        NSString *full = [NSString stringWithUTF8String:longName];
                        if (full.length > 0) {
                            info.name = full;
                        }
                    }
                } else {
                    PLProcTaskInfo ti;
                    memset(&ti, 0, sizeof(ti));
                    int ret =
                        _procPidInfoFn((int)pid, kPLProcPidTaskInfoFlavor, 0, &ti, (int)sizeof(ti));
                    if (ret == (int)sizeof(ti)) {
                        hasCpuSample = YES;
                        totalCpuNs =
                            PLMachTicksToNs(ti.pti_total_user + ti.pti_total_system, _timebase);
                        rss = ti.pti_resident_size;
                        if (ti.pti_threadnum > 0) {
                            threads = (uint32_t)ti.pti_threadnum;
                        }
                    }
                }
            }

            if (needRusage && _procPidRusageFn && pid > 0) {
                PLRusageInfoV2 ri;
                memset(&ri, 0, sizeof(ri));
                int ruRet = _procPidRusageFn((int)pid, kPLRusageInfoV2Flavor, &ri);
                if (ruRet != 0) {
                    memset(&ri, 0, sizeof(ri));
                    ruRet = _procPidRusageFn((int)pid, kPLRusageInfoV0Flavor, &ri);
                }
                if (ruRet == 0) {
                    info.hasRusage = YES;
                    info.idleWakeups = ri.ri_pkg_idle_wkups;
                    info.interruptWakeups = ri.ri_interrupt_wkups;
                    info.wiredBytes = ri.ri_wired_size;
                    info.physFootprintBytes =
                        (ri.ri_phys_footprint > 0) ? ri.ri_phys_footprint : ri.ri_resident_size;
                    info.diskReadBytes = ri.ri_diskio_bytesread;
                    info.diskWriteBytes = ri.ri_diskio_byteswritten;
                    if (!hasCpuSample) {
                        hasCpuSample = YES;
                        totalCpuNs =
                            PLMachTicksToNs(ri.ri_user_time + ri.ri_system_time, _timebase);
                    }
                    if (rss == 0) {
                        rss =
                            (ri.ri_resident_size > 0) ? ri.ri_resident_size : ri.ri_phys_footprint;
                    }
                    sumDiskRead += info.diskReadBytes;
                    sumDiskWrite += info.diskWriteBytes;
                    sumIdleWkups += info.idleWakeups;
                    sumIntWkups += info.interruptWakeups;
                }
            }

            if (pid == selfPid && (!hasCpuSample || rss == 0)) {
                struct rusage ru;
                memset(&ru, 0, sizeof(ru));
                if (getrusage(RUSAGE_SELF, &ru) == 0) {
                    if (!hasCpuSample) {
                        hasCpuSample = YES;
                        uint64_t uNs = (uint64_t)ru.ru_utime.tv_sec * 1000000000ULL +
                                       (uint64_t)ru.ru_utime.tv_usec * 1000ULL;
                        uint64_t sNs = (uint64_t)ru.ru_stime.tv_sec * 1000000000ULL +
                                       (uint64_t)ru.ru_stime.tv_usec * 1000ULL;
                        totalCpuNs = uNs + sNs;
                    }
                    if (rss == 0 && ru.ru_maxrss > 0) {
                        rss = (uint64_t)ru.ru_maxrss;
                    }
                }
            }

            if (rss == 0 && kp->kp_eproc.e_xrssize > 0) {
                rss = (uint64_t)kp->kp_eproc.e_xrssize * pageBytes;
            }
            if (info.physFootprintBytes == 0) {
                info.physFootprintBytes = rss;
            }

            double pct = 0.0;
            if (FSCALE > 0) {
                pct = 100.0 * (double)kp->kp_proc.p_pctcpu / (double)FSCALE;
            }
            if (hasCpuSample) {
                info.cpuTimeSeconds = (double)totalCpuNs / 1e9;
                if (nextProcCpuNs) {
                    NSNumber *pidKey = @(pid);
                    nextProcCpuNs[pidKey] = @(totalCpuNs);
                    NSNumber *prevNum = _prevProcCpuNs[pidKey];
                    if (prevNum && deltaWallNs > 0) {
                        uint64_t prevNs = [prevNum unsignedLongLongValue];
                        uint64_t deltaCpuNs = (totalCpuNs >= prevNs) ? (totalCpuNs - prevNs) : 0;
                        pct = 100.0 * (double)deltaCpuNs / (double)deltaWallNs;
                    }
                }
            }
            if (pct < 0.0) {
                pct = 0.0;
            } else if (pct > maxCpuPct) {
                pct = maxCpuPct;
            }

            info.cpuPercent = pct;
            info.rssBytes = rss;
            info.threadCount = threads;
            totalThreads += threads;
            [list addObject:info];
        }
    }

    if (nextProcCpuNs) {
        _prevProcCpuNs = nextProcCpuNs;
        _prevProcSampleWallNs = nowWallNs;
    }

    if (needRusage) {
        snap.totalDiskReadBytes = sumDiskRead;
        snap.totalDiskWriteBytes = sumDiskWrite;
        if (_hasPrevDiskTotals && nowWallNs > _prevDiskWallNs) {
            double dt = (double)(nowWallNs - _prevDiskWallNs) / 1e9;
            if (dt > 0.05) {
                uint64_t dR =
                    (sumDiskRead >= _prevDiskReadBytes) ? (sumDiskRead - _prevDiskReadBytes) : 0;
                uint64_t dW =
                    (sumDiskWrite >= _prevDiskWriteBytes) ? (sumDiskWrite - _prevDiskWriteBytes) : 0;
                snap.diskReadBytesPerSec = (double)dR / dt;
                snap.diskWriteBytesPerSec = (double)dW / dt;
            }
        }
        _prevDiskReadBytes = sumDiskRead;
        _prevDiskWriteBytes = sumDiskWrite;
        _prevDiskWallNs = nowWallNs;
        _hasPrevDiskTotals = YES;

        snap.totalIdleWakeups = sumIdleWkups;
        snap.totalInterruptWakeups = sumIntWkups;
        if (_hasPrevWakeups && nowWallNs > _prevWakeupsWallNs) {
            double dt = (double)(nowWallNs - _prevWakeupsWallNs) / 1e9;
            if (dt > 0.05) {
                uint64_t dW = (sumIdleWkups >= _prevTotalIdleWakeups)
                                  ? (sumIdleWkups - _prevTotalIdleWakeups)
                                  : 0;
                snap.idleWakeupsPerSec = (double)dW / dt;
            }
        }
        _prevTotalIdleWakeups = sumIdleWkups;
        _prevWakeupsWallNs = nowWallNs;
        _hasPrevWakeups = YES;
    }

    snap.processes = list;
    snap.processCount = list.count;
    snap.totalThreadCount = totalThreads;
}

- (void)_collectProcessCountInto:(PLSystemSnapshot *)snap {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t bufSize = 0;
    if (sysctl(mib, 4, NULL, &bufSize, NULL, 0) != 0 || bufSize == 0) {
        snap.processCount = 0;
        snap.processes = @[];
        return;
    }
    snap.processCount = (NSUInteger)(bufSize / sizeof(struct kinfo_proc));
    snap.processes = @[];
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

    if (_cachedBootTimeSec <= 0) {
        struct timeval boottime;
        memset(&boottime, 0, sizeof(boottime));
        size_t btLen = sizeof(boottime);
        if (sysctlbyname("kern.boottime", &boottime, &btLen, NULL, 0) == 0 && boottime.tv_sec > 0) {
            _cachedBootTimeSec = boottime.tv_sec;
        }
    }
    if (_cachedBootTimeSec > 0) {
        struct timeval now;
        gettimeofday(&now, NULL);
        if (now.tv_sec >= _cachedBootTimeSec) {
            snap.uptimeSeconds = (uint64_t)(now.tv_sec - _cachedBootTimeSec);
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

- (void)_collectNetworkInto:(PLSystemSnapshot *)snap {
    int mib[6] = {CTL_NET, PF_ROUTE, 0, 0, NET_RT_IFLIST2, 0};
    size_t len = 0;
    if (sysctl(mib, 6, NULL, &len, NULL, 0) != 0 || len == 0) {
        snap.interfaces = @[];
        return;
    }

    size_t needed = len + 1024;
    if (needed > _ifCap) {
        uint8_t *grown = (uint8_t *)realloc(_ifBuf, needed);
        if (!grown) {
            snap.interfaces = @[];
            return;
        }
        _ifBuf = grown;
        _ifCap = needed;
    }

    size_t fetched = _ifCap;
    if (sysctl(mib, 6, _ifBuf, &fetched, NULL, 0) != 0) {
        snap.interfaces = @[];
        return;
    }

    uint64_t nowWallNs = PLMachTicksToNs(mach_absolute_time(), _timebase);
    double dt = (_prevNetWallNs > 0 && nowWallNs > _prevNetWallNs)
                    ? ((double)(nowWallNs - _prevNetWallNs) / 1e9)
                    : 0.0;

    NSMutableArray<PLNetworkInterfaceInfo *> *ifaces = [NSMutableArray array];
    NSMutableDictionary<NSString *, NSArray<NSNumber *> *> *nextIfBytes =
        [NSMutableDictionary dictionary];

    uint64_t totPktIn = 0, totPktOut = 0, totBytesIn = 0, totBytesOut = 0;
    double totInSec = 0.0, totOutSec = 0.0;

    uint8_t *ptr = _ifBuf;
    uint8_t *end = _ifBuf + fetched;
    while (ptr + sizeof(struct if_msghdr) <= end) {
        struct if_msghdr *ifm = (struct if_msghdr *)ptr;
        if (ifm->ifm_msglen == 0 || ptr + ifm->ifm_msglen > end) {
            break;
        }
        if (ifm->ifm_type == RTM_IFINFO2 && ptr + sizeof(struct if_msghdr2) <= end) {
            struct if_msghdr2 *ifm2 = (struct if_msghdr2 *)ptr;
            struct sockaddr_dl *sdl = (struct sockaddr_dl *)(ifm2 + 1);
            char ifname[IFNAMSIZ + 1];
            memset(ifname, 0, sizeof(ifname));
            if ((uint8_t *)(sdl + 1) <= ptr + ifm->ifm_msglen && sdl->sdl_family == AF_LINK &&
                sdl->sdl_nlen > 0) {
                size_t nlen = sdl->sdl_nlen < IFNAMSIZ ? sdl->sdl_nlen : IFNAMSIZ;
                memcpy(ifname, sdl->sdl_data, nlen);
                ifname[nlen] = '\0';
            }
            if (ifname[0] != '\0') {
                PLNetworkInterfaceInfo *ni = [[PLNetworkInterfaceInfo alloc] init];
                ni.name = [NSString stringWithUTF8String:ifname];
                ni.packetsIn = ifm2->ifm_data.ifi_ipackets;
                ni.packetsOut = ifm2->ifm_data.ifi_opackets;
                ni.bytesIn = ifm2->ifm_data.ifi_ibytes;
                ni.bytesOut = ifm2->ifm_data.ifi_obytes;

                NSArray<NSNumber *> *prev = _prevIfBytes[ni.name];
                if (prev.count == 2 && dt > 0.05) {
                    uint64_t pIn = [prev[0] unsignedLongLongValue];
                    uint64_t pOut = [prev[1] unsignedLongLongValue];
                    uint64_t dIn = (ni.bytesIn >= pIn) ? (ni.bytesIn - pIn) : 0;
                    uint64_t dOut = (ni.bytesOut >= pOut) ? (ni.bytesOut - pOut) : 0;
                    ni.bytesInPerSec = (double)dIn / dt;
                    ni.bytesOutPerSec = (double)dOut / dt;
                }
                nextIfBytes[ni.name] = @[ @(ni.bytesIn), @(ni.bytesOut) ];

                totPktIn += ni.packetsIn;
                totPktOut += ni.packetsOut;
                totBytesIn += ni.bytesIn;
                totBytesOut += ni.bytesOut;
                totInSec += ni.bytesInPerSec;
                totOutSec += ni.bytesOutPerSec;
                [ifaces addObject:ni];
            }
        }
        ptr += ifm->ifm_msglen;
    }

    _prevIfBytes = nextIfBytes;
    _prevNetWallNs = nowWallNs;

    snap.interfaces = ifaces;
    snap.netPacketsIn = totPktIn;
    snap.netPacketsOut = totPktOut;
    snap.netBytesIn = totBytesIn;
    snap.netBytesOut = totBytesOut;
    snap.netBytesInPerSec = totInSec;
    snap.netBytesOutPerSec = totOutSec;
    snap.netOK = (ifaces.count > 0);
}

- (PLSystemSnapshot *)collectSnapshotForScope:(PLMetricScope)scope {
    PLSystemSnapshot *snap = [[PLSystemSnapshot alloc] init];
    switch (scope) {
    case PLMetricScopeCPU:
        [self _collectCPUInto:snap];
        [self _collectProcessesInto:snap needTaskInfo:YES needRusage:YES];
        break;
    case PLMetricScopeMemory:
        [self _collectMemoryInto:snap];
        [self _collectProcessesInto:snap needTaskInfo:YES needRusage:YES];
        break;
    case PLMetricScopeEnergy:
        [self _collectCPUInto:snap];
        [self _collectProcessesInto:snap needTaskInfo:YES needRusage:YES];
        break;
    case PLMetricScopeDisk:
        [self _collectDiskAndUptimeInto:snap];
        [self _collectProcessesInto:snap needTaskInfo:NO needRusage:YES];
        break;
    case PLMetricScopeNetwork:
        [self _collectNetworkInto:snap];
        break;
    case PLMetricScopeAll:
    default:
        [self _collectCPUInto:snap];
        [self _collectMemoryInto:snap];
        [self _collectProcessesInto:snap needTaskInfo:YES needRusage:YES];
        [self _collectDiskAndUptimeInto:snap];
        [self _collectNetworkInto:snap];
        break;
    }
    return snap;
}

- (PLSystemSnapshot *)collectSnapshotWithProcessDetails:(BOOL)includeProcessDetails {
    if (includeProcessDetails) {
        return [self collectSnapshotForScope:PLMetricScopeAll];
    }
    PLSystemSnapshot *snap = [[PLSystemSnapshot alloc] init];
    [self _collectCPUInto:snap];
    [self _collectMemoryInto:snap];
    [self _collectProcessCountInto:snap];
    [self _collectDiskAndUptimeInto:snap];
    return snap;
}

- (PLSystemSnapshot *)collectSnapshot {
    return [self collectSnapshotForScope:PLMetricScopeAll];
}

static BOOL PLSignalProcess(pid_t pid, int sig, const char *sigName, NSString **outError) {
    if (pid <= 1 || pid == getpid()) {
        if (outError) {
            *outError = @"Protected system or self process cannot be terminated.";
        }
        return NO;
    }
    if (kill(pid, sig) != 0) {
        if (outError) {
            *outError = [NSString
                stringWithFormat:@"kill(%d, %s) failed: %s", (int)pid, sigName, strerror(errno)];
        }
        return NO;
    }
    return YES;
}

+ (BOOL)terminateProcessWithPID:(pid_t)pid error:(NSString **)outError {
    return PLSignalProcess(pid, SIGTERM, "SIGTERM", outError);
}

+ (BOOL)forceTerminateProcessWithPID:(pid_t)pid error:(NSString **)outError {
    return PLSignalProcess(pid, SIGKILL, "SIGKILL", outError);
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

+ (NSString *)formatRateBytesPerSec:(double)bytesPerSec {
    if (bytesPerSec < 0.0) {
        bytesPerSec = 0.0;
    }
    if (bytesPerSec >= 1024.0 * 1024.0 * 1024.0) {
        return [NSString stringWithFormat:@"%.2f GB/s", bytesPerSec / (1024.0 * 1024.0 * 1024.0)];
    }
    if (bytesPerSec >= 1024.0 * 1024.0) {
        return [NSString stringWithFormat:@"%.1f MB/s", bytesPerSec / (1024.0 * 1024.0)];
    }
    if (bytesPerSec >= 1024.0) {
        return [NSString stringWithFormat:@"%.1f KB/s", bytesPerSec / 1024.0];
    }
    return [NSString stringWithFormat:@"%.0f B/s", bytesPerSec];
}

+ (NSString *)formatCPUTime:(double)seconds {
    if (seconds < 0.0) {
        seconds = 0.0;
    }
    if (seconds >= 3600.0) {
        uint64_t h = (uint64_t)(seconds / 3600.0);
        uint64_t m = ((uint64_t)seconds % 3600) / 60;
        double s = seconds - (double)(h * 3600 + m * 60);
        return [NSString stringWithFormat:@"%llu:%02llu:%05.2f", (unsigned long long)h,
                                          (unsigned long long)m, s];
    }
    if (seconds >= 60.0) {
        uint64_t m = (uint64_t)(seconds / 60.0);
        double s = seconds - (double)(m * 60);
        return [NSString stringWithFormat:@"%llu:%05.2f", (unsigned long long)m, s];
    }
    return [NSString stringWithFormat:@"%.2f", seconds];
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
    if (mins > 0) {
        return [NSString stringWithFormat:@"%llum", (unsigned long long)mins];
    }
    return @"< 1m";
}

@end
