/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
#import "PLMetrics.h"

#include <dlfcn.h>
#include <errno.h>
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <mach/mach_time.h>
#include <mach/processor_info.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <sys/proc.h>
#include <sys/resource.h>
#include <sys/statvfs.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <unistd.h>

/* Dynamic optional lookup for proc_pidinfo / proc_pid_rusage so binary works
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
} PLRusageInfoV0;

typedef int (*PLProcPidInfoFn)(int pid, int flavor, uint64_t arg, void *buffer, int buffersize);
typedef int (*PLProcPidRusageFn)(int pid, int flavor, void *buffer);

static const int kPLProcPidTaskAllInfoFlavor = 2;
static const int kPLProcPidTaskInfoFlavor = 4;
static const int kPLRusageInfoV0Flavor = 0;

static uint64_t PLMachTicksToNs(uint64_t ticks, mach_timebase_info_data_t tb) {
    if (tb.denom == 0) {
        return ticks;
    }
    return (uint64_t)(((__uint128_t)ticks * (__uint128_t)tb.numer) / (__uint128_t)tb.denom);
}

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
    PLProcPidRusageFn _procPidRusageFn;
    BOOL _probedProcPidInfo;
    mach_timebase_info_data_t _timebase;
    NSMutableDictionary<NSNumber *, NSNumber *> *_prevProcCpuNs;
    uint64_t _prevProcSampleWallNs;
    mach_port_t _hostPort;
    uint32_t _cachedCpuCoreCount;
    uint64_t _cachedMemSize;
    uint64_t _cachedPageSize;
    time_t _cachedBootTimeSec;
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
        _procPidRusageFn = NULL;
        _probedProcPidInfo = NO;
        _timebase.numer = 1;
        _timebase.denom = 1;
        (void)mach_timebase_info(&_timebase);
        if (_timebase.denom == 0) {
            _timebase.numer = 1;
            _timebase.denom = 1;
        }
        _prevProcCpuNs = [NSMutableDictionary dictionary];
        _prevProcSampleWallNs = 0;
        _hostPort = mach_host_self();
        _cachedCpuCoreCount = 0;
        _cachedMemSize = 0;
        _cachedPageSize = 0;
        _cachedBootTimeSec = 0;
    }
    return self;
}

- (void)dealloc {
    if (_hostPort != MACH_PORT_NULL) {
        mach_port_deallocate(mach_task_self(), _hostPort);
        _hostPort = MACH_PORT_NULL;
    }
}

- (void)_probeProcInfoSymbols {
    if (!_probedProcPidInfo) {
        _probedProcPidInfo = YES;
        _procPidInfoFn = (PLProcPidInfoFn)dlsym(RTLD_DEFAULT, "proc_pidinfo");
        _procPidRusageFn = (PLProcPidRusageFn)dlsym(RTLD_DEFAULT, "proc_pid_rusage");
    }
}

- (PLProcPidInfoFn)_resolveProcPidInfo {
    [self _probeProcInfoSymbols];
    return _procPidInfoFn;
}

- (PLProcPidRusageFn)_resolveProcPidRusage {
    [self _probeProcInfoSymbols];
    return _procPidRusageFn;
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

    /* Primary: host_statistics64(HOST_CPU_LOAD_INFO) deltas. */
    host_cpu_load_info_data_t cpuInfo;
    mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
    kern_return_t kr =
        host_statistics64(_hostPort, HOST_CPU_LOAD_INFO, (host_info64_t)&cpuInfo, &count);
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
    uint64_t memsize = _cachedMemSize;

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
    PLProcPidRusageFn pidRusageFn = [self _resolveProcPidRusage];
    uint64_t nowWallNs = PLMachTicksToNs(mach_absolute_time(), _timebase);
    uint64_t deltaWallNs = (_prevProcSampleWallNs > 0 && nowWallNs > _prevProcSampleWallNs)
                               ? (nowWallNs - _prevProcSampleWallNs)
                               : 0;
    double maxCpuPct = 100.0 * (double)(snap.cpuCoreCount > 0 ? snap.cpuCoreCount : 1u);
    pid_t selfPid = getpid();
    NSMutableArray<PLProcessInfo *> *list = [NSMutableArray arrayWithCapacity:count];
    NSMutableDictionary<NSNumber *, NSNumber *> *nextProcCpuNs =
        [NSMutableDictionary dictionaryWithCapacity:count];

    for (size_t i = 0; i < count; i++) {
        @autoreleasepool {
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

            if (kp->kp_proc.p_stat == SZOMB) {
                info.cpuPercent = 0.0;
                info.rssBytes = 0;
                [list addObject:info];
                continue;
            }

            BOOL hasCpuSample = NO;
            uint64_t totalCpuNs = 0;
            uint64_t rss = 0;

            if (pidInfoFn && pid > 0) {
                PLProcTaskInfo ti;
                memset(&ti, 0, sizeof(ti));
                int ret = pidInfoFn((int)pid, kPLProcPidTaskInfoFlavor, 0, &ti, (int)sizeof(ti));
                if (ret == (int)sizeof(ti)) {
                    hasCpuSample = YES;
                    totalCpuNs =
                        PLMachTicksToNs(ti.pti_total_user + ti.pti_total_system, _timebase);
                    if (ti.pti_resident_size > 0) {
                        rss = ti.pti_resident_size;
                    }
                }
                if (!hasCpuSample || rss == 0) {
                    PLProcTaskAllInfo tai;
                    memset(&tai, 0, sizeof(tai));
                    int allRet =
                        pidInfoFn((int)pid, kPLProcPidTaskAllInfoFlavor, 0, &tai, (int)sizeof(tai));
                    if (allRet == (int)sizeof(tai)) {
                        if (!hasCpuSample) {
                            hasCpuSample = YES;
                            totalCpuNs = PLMachTicksToNs(
                                tai.ptinfo.pti_total_user + tai.ptinfo.pti_total_system, _timebase);
                        }
                        if (rss == 0 && tai.ptinfo.pti_resident_size > 0) {
                            rss = tai.ptinfo.pti_resident_size;
                        }
                    }
                }
            }

            if ((!hasCpuSample || rss == 0) && pidRusageFn && pid > 0) {
                PLRusageInfoV0 ri;
                memset(&ri, 0, sizeof(ri));
                if (pidRusageFn((int)pid, kPLRusageInfoV0Flavor, &ri) == 0) {
                    if (!hasCpuSample) {
                        hasCpuSample = YES;
                        totalCpuNs =
                            PLMachTicksToNs(ri.ri_user_time + ri.ri_system_time, _timebase);
                    }
                    if (rss == 0) {
                        rss =
                            (ri.ri_resident_size > 0) ? ri.ri_resident_size : ri.ri_phys_footprint;
                    }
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

            double pct = 0.0;
            if (FSCALE > 0) {
                pct = 100.0 * (double)kp->kp_proc.p_pctcpu / (double)FSCALE;
            }
            if (hasCpuSample) {
                NSNumber *pidKey = @(pid);
                nextProcCpuNs[pidKey] = @(totalCpuNs);
                NSNumber *prevNum = _prevProcCpuNs[pidKey];
                if (prevNum && deltaWallNs > 0) {
                    uint64_t prevNs = [prevNum unsignedLongLongValue];
                    uint64_t deltaCpuNs = (totalCpuNs >= prevNs) ? (totalCpuNs - prevNs) : 0;
                    pct = 100.0 * (double)deltaCpuNs / (double)deltaWallNs;
                }
            }
            if (pct < 0.0) {
                pct = 0.0;
            } else if (pct > maxCpuPct) {
                pct = maxCpuPct;
            }

            info.cpuPercent = pct;
            info.rssBytes = rss;
            [list addObject:info];
        }
    }

    _prevProcCpuNs = nextProcCpuNs;
    _prevProcSampleWallNs = nowWallNs;

    free(procs);
    snap.processes = list;
    snap.processCount = list.count;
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

- (PLSystemSnapshot *)collectSnapshotWithProcessDetails:(BOOL)includeProcessDetails {
    PLSystemSnapshot *snap = [[PLSystemSnapshot alloc] init];
    [self _collectCPUInto:snap];
    [self _collectMemoryInto:snap];
    if (includeProcessDetails) {
        [self _collectProcessesInto:snap];
    } else {
        [self _collectProcessCountInto:snap];
    }
    [self _collectDiskAndUptimeInto:snap];
    return snap;
}

- (PLSystemSnapshot *)collectSnapshot {
    return [self collectSnapshotWithProcessDetails:YES];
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
    if (mins > 0) {
        return [NSString stringWithFormat:@"%llum", (unsigned long long)mins];
    }
    return @"< 1m";
}

@end
