/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
#import "PLMetrics.h"
#include "sysmond_proto.h"

#include <arpa/inet.h>
#include <errno.h>
#include <ifaddrs.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/storage/IOBlockStorageDriver.h>
#include <libproc.h>
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <mach/mach_time.h>
#include <mach/processor_info.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/proc_info.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

@implementation PLProcessInfo
@end

@implementation PLNetworkInterfaceInfo
@end

@implementation PLSystemSnapshot
@end

typedef struct {
    uint64_t totalTimeNs;
    int64_t startSec;
    int32_t startUsec;
} PLPrevProcCPU;

typedef struct {
    uint64_t bytesIn;
    uint64_t bytesOut;
} PLPrevNetCounter;

typedef struct {
    uint64_t user;
    uint64_t system;
    uint64_t idle;
    uint64_t nice;
} PLCoreTicks;

static BOOL plReadFull(int fd, void *buf, size_t len) {
    uint8_t *p = (uint8_t *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = read(fd, p + off, len - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            return NO;
        }
        if (n == 0) return NO;
        off += (size_t)n;
    }
    return YES;
}

static BOOL plWriteFull(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, p + off, len - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            return NO;
        }
        if (n == 0) return NO;
        off += (size_t)n;
    }
    return YES;
}

static int plConnectSysmond(void) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct timeval tv = { 1, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strlcpy(addr.sun_path, SYSMOND_SOCK_PATH, sizeof(addr.sun_path));
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static uint64_t plTicksToNs(uint64_t ticks, const mach_timebase_info_data_t *tb) {
    if (tb->denom == 0) return ticks;
    return (ticks / tb->denom) * tb->numer + ((ticks % tb->denom) * tb->numer) / tb->denom;
}

static uint64_t plMonotonicNs(void) {
    static mach_timebase_info_data_t tb = { 0, 0 };
    if (tb.denom == 0) mach_timebase_info(&tb);
    return plTicksToNs(mach_absolute_time(), &tb);
}

static NSString *plProcessKind(uint32_t p_flag) {
#if defined(__arm64__) || defined(__aarch64__)
    return (p_flag & P_LP64) ? @"Apple (ARM64)" : @"ARM";
#elif defined(__x86_64__)
    return (p_flag & P_LP64) ? @"Intel (64-bit)" : @"Intel (32-bit)";
#else
    return (p_flag & P_LP64) ? @"64-bit" : @"32-bit";
#endif
}

static BOOL plReadSystemDiskCounters(uint64_t *outReadBytes,
                                     uint64_t *outWriteBytes,
                                     uint64_t *outReadOps,
                                     uint64_t *outWriteOps) {
    *outReadBytes = 0;
    *outWriteBytes = 0;
    *outReadOps = 0;
    *outWriteOps = 0;

    CFMutableDictionaryRef match = IOServiceMatching("IOBlockStorageDriver");
    if (!match) return NO;

    io_iterator_t iter = MACH_PORT_NULL;
    kern_return_t kr = IOServiceGetMatchingServices(kIOMasterPortDefault, match, &iter);
    if (kr != KERN_SUCCESS || iter == MACH_PORT_NULL) return NO;

    BOOL foundAny = NO;
    io_registry_entry_t drv = MACH_PORT_NULL;
    while ((drv = IOIteratorNext(iter)) != MACH_PORT_NULL) {
        CFTypeRef statsRef = IORegistryEntryCreateCFProperty(
            drv, CFSTR(kIOBlockStorageDriverStatisticsKey), kCFAllocatorDefault, 0);
        if (statsRef && CFGetTypeID(statsRef) == CFDictionaryGetTypeID()) {
            CFDictionaryRef dict = (CFDictionaryRef)statsRef;
            CFNumberRef n = NULL;
            int64_t v = 0;
            if ((n = (CFNumberRef)CFDictionaryGetValue(dict, CFSTR(kIOBlockStorageDriverStatisticsBytesReadKey))) &&
                CFGetTypeID(n) == CFNumberGetTypeID() && CFNumberGetValue(n, kCFNumberSInt64Type, &v) && v >= 0) {
                *outReadBytes += (uint64_t)v;
                foundAny = YES;
            }
            if ((n = (CFNumberRef)CFDictionaryGetValue(dict, CFSTR(kIOBlockStorageDriverStatisticsBytesWrittenKey))) &&
                CFGetTypeID(n) == CFNumberGetTypeID() && CFNumberGetValue(n, kCFNumberSInt64Type, &v) && v >= 0) {
                *outWriteBytes += (uint64_t)v;
                foundAny = YES;
            }
            if ((n = (CFNumberRef)CFDictionaryGetValue(dict, CFSTR(kIOBlockStorageDriverStatisticsReadsKey))) &&
                CFGetTypeID(n) == CFNumberGetTypeID() && CFNumberGetValue(n, kCFNumberSInt64Type, &v) && v >= 0) {
                *outReadOps += (uint64_t)v;
                foundAny = YES;
            }
            if ((n = (CFNumberRef)CFDictionaryGetValue(dict, CFSTR(kIOBlockStorageDriverStatisticsWritesKey))) &&
                CFGetTypeID(n) == CFNumberGetTypeID() && CFNumberGetValue(n, kCFNumberSInt64Type, &v) && v >= 0) {
                *outWriteOps += (uint64_t)v;
                foundAny = YES;
            }
        }
        if (statsRef) CFRelease(statsRef);
        IOObjectRelease(drv);
    }
    IOObjectRelease(iter);
    return foundAny;
}

@implementation PLMetricsCollector {
    BOOL _hasPrevSample;
    uint64_t _prevSampleNs;

    BOOL _hasPrevCPU;
    uint64_t _prevUser;
    uint64_t _prevSystem;
    uint64_t _prevIdle;
    uint64_t _prevNice;

    PLCoreTicks *_prevCoreTicks;
    uint32_t _prevCoreCount;

    NSMutableDictionary<NSNumber *, NSValue *> *_prevProcCPU;
    NSMutableDictionary<NSString *, NSValue *> *_prevNetCounters;
    NSMutableDictionary<NSNumber *, NSString *> *_uidNameCache;

    BOOL _hasPrevDisk;
    uint64_t _prevDiskReadBytes;
    uint64_t _prevDiskWriteBytes;
    uint64_t _prevDiskReadOps;
    uint64_t _prevDiskWriteOps;
    uint64_t _fallbackMaxDiskRead;
    uint64_t _fallbackMaxDiskWrite;

    BOOL _hasPrevWakeups;
    uint64_t _prevTotalWakeups;

    mach_timebase_info_data_t _tb;
}

- (instancetype)init {
    self = [super init];
    if (self) {
        _prevProcCPU = [[NSMutableDictionary alloc] init];
        _prevNetCounters = [[NSMutableDictionary alloc] init];
        _uidNameCache = [[NSMutableDictionary alloc] init];
        mach_timebase_info(&_tb);
    }
    return self;
}

- (void)dealloc {
    free(_prevCoreTicks);
    _prevCoreTicks = NULL;
}

- (NSString *)_usernameForUID:(uid_t)uid {
    NSNumber *key = @(uid);
    NSString *cached = _uidNameCache[key];
    if (cached) return cached;
    struct passwd *pw = getpwuid(uid);
    NSString *name = (pw && pw->pw_name && pw->pw_name[0])
        ? [NSString stringWithUTF8String:pw->pw_name]
        : [NSString stringWithFormat:@"%u", (unsigned)uid];
    _uidNameCache[key] = name;
    return name;
}

- (void)_collectCPUInto:(PLSystemSnapshot *)snap {
    int ncpu = 1;
    size_t sz = sizeof(ncpu);
    if (sysctlbyname("hw.logicalcpu", &ncpu, &sz, NULL, 0) != 0 || ncpu < 1) {
        if (sysctlbyname("hw.ncpu", &ncpu, &sz, NULL, 0) != 0 || ncpu < 1) ncpu = 1;
    }
    snap.cpuCoreCount = (uint32_t)ncpu;
#if defined(__arm64__) || defined(__aarch64__)
    snap.cpuArchName = @"arm64";
#elif defined(__x86_64__)
    snap.cpuArchName = @"amd64";
#else
    snap.cpuArchName = @"unknown";
#endif

    natural_t procCount = 0;
    processor_info_array_t cpuInfo = NULL;
    mach_msg_type_number_t infoCount = 0;
    kern_return_t kr = host_processor_info(mach_host_self(),
                                           PROCESSOR_CPU_LOAD_INFO,
                                           &procCount,
                                           &cpuInfo,
                                           &infoCount);
    if (kr == KERN_SUCCESS && cpuInfo != NULL && procCount > 0) {
        snap.cpuCoreCount = (uint32_t)procCount;
        NSMutableArray<NSNumber *> *coreUsers = [NSMutableArray arrayWithCapacity:procCount];
        NSMutableArray<NSNumber *> *coreSystems = [NSMutableArray arrayWithCapacity:procCount];

        uint64_t sumUser = 0, sumSys = 0, sumIdle = 0, sumNice = 0;
        BOOL sameCount = (_prevCoreTicks != NULL && _prevCoreCount == procCount);

        for (natural_t i = 0; i < procCount; i++) {
            uint64_t u = (uint64_t)(uint32_t)cpuInfo[i * CPU_STATE_MAX + CPU_STATE_USER];
            uint64_t s = (uint64_t)(uint32_t)cpuInfo[i * CPU_STATE_MAX + CPU_STATE_SYSTEM];
            uint64_t idl = (uint64_t)(uint32_t)cpuInfo[i * CPU_STATE_MAX + CPU_STATE_IDLE];
            uint64_t n = (uint64_t)(uint32_t)cpuInfo[i * CPU_STATE_MAX + CPU_STATE_NICE];
            sumUser += u;
            sumSys += s;
            sumIdle += idl;
            sumNice += n;

            double cu = 0.0, cs = 0.0;
            if (sameCount) {
                uint64_t du = (u >= _prevCoreTicks[i].user) ? (u - _prevCoreTicks[i].user) : 0;
                uint64_t ds = (s >= _prevCoreTicks[i].system) ? (s - _prevCoreTicks[i].system) : 0;
                uint64_t di = (idl >= _prevCoreTicks[i].idle) ? (idl - _prevCoreTicks[i].idle) : 0;
                uint64_t dn = (n >= _prevCoreTicks[i].nice) ? (n - _prevCoreTicks[i].nice) : 0;
                uint64_t dt = du + ds + di + dn;
                if (dt > 0) {
                    cu = 100.0 * (double)(du + dn) / (double)dt;
                    cs = 100.0 * (double)ds / (double)dt;
                }
            }
            [coreUsers addObject:@(cu)];
            [coreSystems addObject:@(cs)];
        }

        if (!sameCount) {
            free(_prevCoreTicks);
            _prevCoreTicks = (PLCoreTicks *)calloc(procCount, sizeof(PLCoreTicks));
            _prevCoreCount = procCount;
        }
        if (_prevCoreTicks) {
            for (natural_t i = 0; i < procCount; i++) {
                _prevCoreTicks[i].user = (uint64_t)(uint32_t)cpuInfo[i * CPU_STATE_MAX + CPU_STATE_USER];
                _prevCoreTicks[i].system = (uint64_t)(uint32_t)cpuInfo[i * CPU_STATE_MAX + CPU_STATE_SYSTEM];
                _prevCoreTicks[i].idle = (uint64_t)(uint32_t)cpuInfo[i * CPU_STATE_MAX + CPU_STATE_IDLE];
                _prevCoreTicks[i].nice = (uint64_t)(uint32_t)cpuInfo[i * CPU_STATE_MAX + CPU_STATE_NICE];
            }
        }

        vm_deallocate(mach_task_self(), (vm_address_t)cpuInfo, infoCount * sizeof(integer_t));

        snap.perCoreUser = coreUsers;
        snap.perCoreSystem = coreSystems;
        snap.cpuOK = YES;

        if (_hasPrevCPU) {
            uint64_t du = (sumUser >= _prevUser) ? (sumUser - _prevUser) : 0;
            uint64_t ds = (sumSys >= _prevSystem) ? (sumSys - _prevSystem) : 0;
            uint64_t di = (sumIdle >= _prevIdle) ? (sumIdle - _prevIdle) : 0;
            uint64_t dn = (sumNice >= _prevNice) ? (sumNice - _prevNice) : 0;
            uint64_t dt = du + ds + di + dn;
            if (dt > 0) {
                snap.cpuUserPercent = 100.0 * (double)(du + dn) / (double)dt;
                snap.cpuSystemPercent = 100.0 * (double)ds / (double)dt;
                snap.cpuIdlePercent = 100.0 * (double)di / (double)dt;
                snap.cpuTotalPercent = snap.cpuUserPercent + snap.cpuSystemPercent;
            }
        }
        _prevUser = sumUser;
        _prevSystem = sumSys;
        _prevIdle = sumIdle;
        _prevNice = sumNice;
        _hasPrevCPU = YES;
    } else {
        /* Fallback to host_statistics(HOST_CPU_LOAD_INFO) */
        host_cpu_load_info_data_t load;
        mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
        if (host_statistics(mach_host_self(), HOST_CPU_LOAD_INFO, (host_info_t)&load, &count) == KERN_SUCCESS) {
            uint64_t u = load.cpu_ticks[CPU_STATE_USER];
            uint64_t s = load.cpu_ticks[CPU_STATE_SYSTEM];
            uint64_t i = load.cpu_ticks[CPU_STATE_IDLE];
            uint64_t n = load.cpu_ticks[CPU_STATE_NICE];
            snap.cpuOK = YES;
            if (_hasPrevCPU) {
                uint64_t du = (u >= _prevUser) ? (u - _prevUser) : 0;
                uint64_t ds = (s >= _prevSystem) ? (s - _prevSystem) : 0;
                uint64_t di = (i >= _prevIdle) ? (i - _prevIdle) : 0;
                uint64_t dn = (n >= _prevNice) ? (n - _prevNice) : 0;
                uint64_t dt = du + ds + di + dn;
                if (dt > 0) {
                    snap.cpuUserPercent = 100.0 * (double)(du + dn) / (double)dt;
                    snap.cpuSystemPercent = 100.0 * (double)ds / (double)dt;
                    snap.cpuIdlePercent = 100.0 * (double)di / (double)dt;
                    snap.cpuTotalPercent = snap.cpuUserPercent + snap.cpuSystemPercent;
                }
            }
            _prevUser = u;
            _prevSystem = s;
            _prevIdle = i;
            _prevNice = n;
            _hasPrevCPU = YES;
        }
    }
}

- (void)_collectMemoryInto:(PLSystemSnapshot *)snap {
    uint64_t memsize = 0;
    size_t sz = sizeof(memsize);
    if (sysctlbyname("hw.memsize", &memsize, &sz, NULL, 0) == 0) {
        snap.memTotalBytes = memsize;
    }

    vm_size_t pageSize = 4096;
    host_page_size(mach_host_self(), &pageSize);

    vm_statistics64_data_t vmstat;
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    if (host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&vmstat, &count) == KERN_SUCCESS) {
        uint64_t active = (uint64_t)vmstat.active_count * (uint64_t)pageSize;
        uint64_t wired = (uint64_t)vmstat.wire_count * (uint64_t)pageSize;
        uint64_t compressed = (uint64_t)vmstat.compressor_page_count * (uint64_t)pageSize;
        uint64_t cached = ((uint64_t)vmstat.external_page_count + (uint64_t)vmstat.purgeable_count) * (uint64_t)pageSize;
        uint64_t app = ((uint64_t)vmstat.internal_page_count > (uint64_t)vmstat.purgeable_count)
            ? ((uint64_t)vmstat.internal_page_count - (uint64_t)vmstat.purgeable_count) * (uint64_t)pageSize
            : active;
        uint64_t freeB = (uint64_t)vmstat.free_count * (uint64_t)pageSize;
        uint64_t used = app + wired + compressed;
        if (snap.memTotalBytes > 0 && used > snap.memTotalBytes) used = snap.memTotalBytes;

        snap.memActiveBytes = active;
        snap.memAppBytes = app;
        snap.memWiredBytes = wired;
        snap.memCompressedBytes = compressed;
        snap.memCachedBytes = cached;
        snap.memFreeBytes = freeB;
        snap.memUsedBytes = used;
        snap.memOK = YES;
    }

    struct xsw_usage swapu;
    size_t swsz = sizeof(swapu);
    if (sysctlbyname("vm.swapusage", &swapu, &swsz, NULL, 0) == 0) {
        snap.memSwapUsedBytes = swapu.xsu_used;
    }

    /* Real kernel memory pressure from kern.memorystatus_level & kern.memorystatus_vm_pressure_level */
    int plevel = 1;
    size_t plsz = sizeof(plevel);
    BOOL gotLevel = (sysctlbyname("kern.memorystatus_vm_pressure_level", &plevel, &plsz, NULL, 0) == 0);
    if (!gotLevel) plevel = 1;
    snap.memPressureLevel = plevel;

    int availPct = -1;
    size_t alsz = sizeof(availPct);
    if (sysctlbyname("kern.memorystatus_level", &availPct, &alsz, NULL, 0) == 0 &&
        availPct >= 0 && availPct <= 100) {
        snap.hasMemPressure = YES;
        snap.memPressurePercent = (double)(100 - availPct);
    } else if (gotLevel) {
        snap.hasMemPressure = YES;
        /* Fallback scale when only pressure level is exposed */
        if (plevel >= 4) snap.memPressurePercent = 90.0;
        else if (plevel >= 2) snap.memPressurePercent = 65.0;
        else if (snap.memTotalBytes > 0) {
            double pressure = 100.0 * (double)(snap.memWiredBytes + snap.memCompressedBytes) / (double)snap.memTotalBytes;
            if (pressure < 1.0 && snap.memUsedBytes > 0) pressure = 5.0;
            snap.memPressurePercent = pressure;
        }
    }
}

- (void)_collectUptimeAndLoadInto:(PLSystemSnapshot *)snap {
    struct timeval boottime;
    size_t bsz = sizeof(boottime);
    int mib[2] = { CTL_KERN, KERN_BOOTTIME };
    if (sysctl(mib, 2, &boottime, &bsz, NULL, 0) == 0 && boottime.tv_sec > 0) {
        time_t now = time(NULL);
        if (now >= boottime.tv_sec) {
            snap.uptimeSeconds = (uint64_t)(now - boottime.tv_sec);
            snap.uptimeOK = YES;
        }
    }
    double loads[3] = { 0, 0, 0 };
    if (getloadavg(loads, 3) == 3) {
        snap.loadAvg1 = loads[0];
        snap.loadAvg5 = loads[1];
        snap.loadAvg15 = loads[2];
    }
}

- (void)_collectNetworkInto:(PLSystemSnapshot *)snap dtSec:(double)dtSec {
    struct ifaddrs *ifap = NULL;
    if (getifaddrs(&ifap) != 0 || !ifap) {
        snap.netOK = NO;
        return;
    }

    NSMutableArray<PLNetworkInterfaceInfo *> *ifaces = [NSMutableArray array];
    NSMutableDictionary<NSString *, NSValue *> *nextPrev = [NSMutableDictionary dictionary];
    uint64_t sumPktIn = 0, sumPktOut = 0, sumBytesIn = 0, sumBytesOut = 0;
    double sumInRate = 0.0, sumOutRate = 0.0;

    for (struct ifaddrs *ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
        if (!ifa->ifa_name || !ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_LINK) continue;
        if (!ifa->ifa_data) continue;

        NSString *name = [NSString stringWithUTF8String:ifa->ifa_name];
        const struct if_data *ifd = (const struct if_data *)ifa->ifa_data;

        PLNetworkInterfaceInfo *info = [[PLNetworkInterfaceInfo alloc] init];
        info.name = name;
        info.packetsIn = ifd->ifi_ipackets;
        info.packetsOut = ifd->ifi_opackets;
        info.bytesIn = ifd->ifi_ibytes;
        info.bytesOut = ifd->ifi_obytes;

        NSValue *prevVal = _prevNetCounters[name];
        if (prevVal && dtSec > 0.05) {
            PLPrevNetCounter prev = { 0, 0 };
            [prevVal getValue:&prev];
            uint64_t dIn = (info.bytesIn >= prev.bytesIn) ? (info.bytesIn - prev.bytesIn) : 0;
            uint64_t dOut = (info.bytesOut >= prev.bytesOut) ? (info.bytesOut - prev.bytesOut) : 0;
            info.bytesInPerSec = (double)dIn / dtSec;
            info.bytesOutPerSec = (double)dOut / dtSec;
        }

        PLPrevNetCounter cur = { info.bytesIn, info.bytesOut };
        nextPrev[name] = [NSValue valueWithBytes:&cur objCType:@encode(PLPrevNetCounter)];
        [ifaces addObject:info];

        if (!(ifa->ifa_flags & IFF_LOOPBACK)) {
            sumPktIn += info.packetsIn;
            sumPktOut += info.packetsOut;
            sumBytesIn += info.bytesIn;
            sumBytesOut += info.bytesOut;
            sumInRate += info.bytesInPerSec;
            sumOutRate += info.bytesOutPerSec;
        }
    }
    freeifaddrs(ifap);

    /* If only loopback exists, still count loopback so traffic is visible */
    if (sumBytesIn == 0 && sumBytesOut == 0 && sumPktIn == 0 && sumPktOut == 0) {
        for (PLNetworkInterfaceInfo *info in ifaces) {
            sumPktIn += info.packetsIn;
            sumPktOut += info.packetsOut;
            sumBytesIn += info.bytesIn;
            sumBytesOut += info.bytesOut;
            sumInRate += info.bytesInPerSec;
            sumOutRate += info.bytesOutPerSec;
        }
    }

    _prevNetCounters = nextPrev;
    snap.interfaces = ifaces;
    snap.netPacketsIn = sumPktIn;
    snap.netPacketsOut = sumPktOut;
    snap.netBytesIn = sumBytesIn;
    snap.netBytesOut = sumBytesOut;
    snap.netBytesInPerSec = sumInRate;
    snap.netBytesOutPerSec = sumOutRate;
    snap.netOK = (ifaces.count > 0);
}

- (BOOL)_collectProcessesViaSysmondInto:(NSMutableArray<PLProcessInfo *> *)procs
                                   dtSec:(double)dtSec
                             nextPrevCPU:(NSMutableDictionary<NSNumber *, NSValue *> *)nextPrev {
    int fd = plConnectSysmond();
    if (fd < 0) return NO;

    sysmond_req_t req = { SYSMOND_MAGIC, SYSMOND_VERSION, SYSMOND_OP_SNAPSHOT, 0 };
    if (!plWriteFull(fd, &req, sizeof(req))) {
        close(fd);
        return NO;
    }

    sysmond_resp_hdr_t hdr;
    if (!plReadFull(fd, &hdr, sizeof(hdr)) ||
        hdr.magic != SYSMOND_MAGIC ||
        hdr.version != SYSMOND_VERSION ||
        hdr.status != 0) {
        close(fd);
        return NO;
    }

    uint32_t count = hdr.count;
    if (count > 65536u) {
        close(fd);
        return NO;
    }

    sysmond_proc_t *recs = NULL;
    if (count > 0) {
        recs = (sysmond_proc_t *)malloc((size_t)count * sizeof(sysmond_proc_t));
        if (!recs || !plReadFull(fd, recs, (size_t)count * sizeof(sysmond_proc_t))) {
            free(recs);
            close(fd);
            return NO;
        }
    }
    close(fd);

    for (uint32_t i = 0; i < count; i++) {
        const sysmond_proc_t *r = &recs[i];
        PLProcessInfo *p = [[PLProcessInfo alloc] init];
        p.pid = (pid_t)r->pid;
        p.ppid = (pid_t)r->ppid;
        p.pgid = (pid_t)r->pgid;
        p.uid = (uid_t)r->uid;
        p.startSec = r->start_sec;
        p.startUsec = r->start_usec;
        p.name = (r->name[0] != '\0') ? [NSString stringWithUTF8String:r->name]
                                      : [NSString stringWithFormat:@"pid %d", r->pid];
        p.execPath = (r->exec_path[0] != '\0') ? [NSString stringWithUTF8String:r->exec_path] : nil;
        p.username = [self _usernameForUID:p.uid];
        p.kind = plProcessKind(r->p_flag);

        p.hasTaskInfo = (r->valid_mask & SYSMOND_VALID_TASKINFO) != 0;
        p.hasRusage = (r->valid_mask & SYSMOND_VALID_RUSAGE) != 0;
        p.hasMemoryDetail = (r->valid_mask & SYSMOND_VALID_MEMORY_DETAIL) != 0;
        p.hasDiskIO = (r->valid_mask & SYSMOND_VALID_DISK_IO) != 0;
        p.hasPorts = (r->valid_mask & SYSMOND_VALID_PORTS) != 0;
        p.hasPath = (r->valid_mask & SYSMOND_VALID_PATH) != 0;

        uint64_t totalNs = r->cpu_user_ns + r->cpu_sys_ns;
        p.cpuTimeSeconds = (double)totalNs / 1e9;
        p.threadCount = r->thread_count;
        p.portCount = r->port_count;
        p.idleWakeups = r->idle_wakeups;
        p.interruptWakeups = r->interrupt_wakeups;
        p.rssBytes = r->rss_bytes;
        p.virtualBytes = r->virtual_bytes;
        p.physFootprintBytes = r->phys_footprint_bytes;
        p.privateBytes = r->private_bytes;
        p.sharedBytes = r->shared_bytes;
        p.compressedBytes = r->compressed_bytes;
        p.purgeableBytes = r->purgeable_bytes;
        p.diskReadBytes = r->disk_read_bytes;
        p.diskWriteBytes = r->disk_write_bytes;
        p.csw = r->csw;
        p.faults = r->faults;
        p.pageins = r->pageins;
        p.syscallsMach = r->syscalls_mach;
        p.syscallsUnix = r->syscalls_unix;

        if ((p.hasTaskInfo || p.hasRusage) && dtSec > 0.05) {
            NSValue *prevVal = _prevProcCPU[@(p.pid)];
            if (prevVal) {
                PLPrevProcCPU prev = { 0, 0, 0 };
                [prevVal getValue:&prev];
                if (prev.startSec == p.startSec && prev.startUsec == p.startUsec && totalNs >= prev.totalTimeNs) {
                    double deltaSec = (double)(totalNs - prev.totalTimeNs) / 1e9;
                    p.cpuPercent = 100.0 * deltaSec / dtSec;
                }
            }
        }
        PLPrevProcCPU cur = { totalNs, p.startSec, p.startUsec };
        nextPrev[@(p.pid)] = [NSValue valueWithBytes:&cur objCType:@encode(PLPrevProcCPU)];
        [procs addObject:p];
    }

    free(recs);
    return YES;
}

- (void)_collectProcessesDirectInto:(NSMutableArray<PLProcessInfo *> *)procs
                              dtSec:(double)dtSec
                        nextPrevCPU:(NSMutableDictionary<NSNumber *, NSValue *> *)nextPrev
                    compressorBytes:(uint64_t)compressorBytes {
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 };
    size_t bufSize = 0;
    if (sysctl(mib, 4, NULL, &bufSize, NULL, 0) != 0 || bufSize == 0) return;
    bufSize = bufSize * 5 / 4 + sizeof(struct kinfo_proc) * 8;
    struct kinfo_proc *kprocs = (struct kinfo_proc *)malloc(bufSize);
    if (!kprocs) return;
    if (sysctl(mib, 4, kprocs, &bufSize, NULL, 0) != 0) {
        free(kprocs);
        return;
    }

    size_t count = bufSize / sizeof(struct kinfo_proc);
    for (size_t i = 0; i < count; i++) {
        pid_t pid = kprocs[i].kp_proc.p_pid;
        if (pid < 0) continue;

        PLProcessInfo *p = [[PLProcessInfo alloc] init];
        p.pid = pid;
        p.ppid = kprocs[i].kp_eproc.e_ppid;
        p.pgid = kprocs[i].kp_eproc.e_pgid;
        p.uid = kprocs[i].kp_eproc.e_ucred.cr_uid;
        p.startSec = (int64_t)kprocs[i].kp_proc.p_starttime.tv_sec;
        p.startUsec = (int32_t)kprocs[i].kp_proc.p_starttime.tv_usec;
        p.username = [self _usernameForUID:p.uid];
        p.kind = plProcessKind((uint32_t)kprocs[i].kp_proc.p_flag);

        const char *comm = kprocs[i].kp_proc.p_comm;
        if (comm[0] != '\0') p.name = [NSString stringWithUTF8String:comm];
        else if (pid == 0) p.name = @"kernel_task";
        else p.name = [NSString stringWithFormat:@"pid %d", (int)pid];

        char pathbuf[PROC_PIDPATHINFO_MAXSIZE];
        if (proc_pidpath(pid, pathbuf, sizeof(pathbuf)) > 0) {
            p.execPath = [NSString stringWithUTF8String:pathbuf];
            p.hasPath = YES;
        }

        uint64_t totalNs = 0;
        struct proc_taskallinfo tai;
        memset(&tai, 0, sizeof(tai));
        if (proc_pidinfo(pid, PROC_PIDTASKALLINFO, 0, &tai, (int)sizeof(tai)) == (int)sizeof(tai)) {
            p.hasTaskInfo = YES;
            if (tai.pbsd.pbi_name[0] != '\0') {
                p.name = [NSString stringWithUTF8String:tai.pbsd.pbi_name];
            }
            totalNs = plTicksToNs(tai.ptinfo.pti_total_user, &_tb) +
                      plTicksToNs(tai.ptinfo.pti_total_system, &_tb);
            p.cpuTimeSeconds = (double)totalNs / 1e9;
            p.threadCount = (uint32_t)(tai.ptinfo.pti_threadnum > 0 ? tai.ptinfo.pti_threadnum : 0);
            p.rssBytes = (uint64_t)tai.ptinfo.pti_resident_size;
            p.virtualBytes = (uint64_t)tai.ptinfo.pti_virtual_size;
            p.csw = (uint64_t)(tai.ptinfo.pti_csw > 0 ? tai.ptinfo.pti_csw : 0);
            p.faults = (uint64_t)(tai.ptinfo.pti_faults > 0 ? tai.ptinfo.pti_faults : 0);
            p.pageins = (uint64_t)(tai.ptinfo.pti_pageins > 0 ? tai.ptinfo.pti_pageins : 0);
            p.syscallsMach = (uint64_t)(tai.ptinfo.pti_syscalls_mach > 0 ? tai.ptinfo.pti_syscalls_mach : 0);
            p.syscallsUnix = (uint64_t)(tai.ptinfo.pti_syscalls_unix > 0 ? tai.ptinfo.pti_syscalls_unix : 0);
        }

        struct rusage_info_v4 ru;
        memset(&ru, 0, sizeof(ru));
        if (proc_pid_rusage(pid, RUSAGE_INFO_V4, (rusage_info_t *)&ru) == 0) {
            p.hasRusage = YES;
            p.hasDiskIO = YES;
            p.physFootprintBytes = ru.ri_phys_footprint;
            p.idleWakeups = ru.ri_pkg_idle_wkups;
            p.interruptWakeups = ru.ri_interrupt_wkups;
            p.diskReadBytes = ru.ri_diskio_bytesread;
            p.diskWriteBytes = ru.ri_diskio_byteswritten;
            if (p.rssBytes == 0 && ru.ri_resident_size > 0) p.rssBytes = ru.ri_resident_size;
            if (!p.hasTaskInfo) {
                totalNs = plTicksToNs(ru.ri_user_time, &_tb) + plTicksToNs(ru.ri_system_time, &_tb);
                p.cpuTimeSeconds = (double)totalNs / 1e9;
            }
        }

        if (pid == 0 && p.rssBytes > 0) {
            /* Match XNU's kernel_task accounting: use kernel_pmap resident
             * size minus VM compressor pages held for user tasks, rather than
             * attributing system-wide wired memory (IOSurface/framebuffer/mlock)
             * to kernel_task. */
            uint64_t kernBytes = (p.rssBytes > compressorBytes)
                ? (p.rssBytes - compressorBytes) : p.rssBytes;
            p.rssBytes = kernBytes;
            if (p.physFootprintBytes == 0) p.physFootprintBytes = kernBytes;
            if (p.privateBytes == 0) {
                p.privateBytes = kernBytes;
                p.hasMemoryDetail = YES;
            }
            p.hasTaskInfo = YES;
        }

        if ((p.hasTaskInfo || p.hasRusage) && dtSec > 0.05) {
            NSValue *prevVal = _prevProcCPU[@(p.pid)];
            if (prevVal) {
                PLPrevProcCPU prev = { 0, 0, 0 };
                [prevVal getValue:&prev];
                if (prev.startSec == p.startSec && prev.startUsec == p.startUsec && totalNs >= prev.totalTimeNs) {
                    double deltaSec = (double)(totalNs - prev.totalTimeNs) / 1e9;
                    p.cpuPercent = 100.0 * deltaSec / dtSec;
                }
            }
        }
        PLPrevProcCPU cur = { totalNs, p.startSec, p.startUsec };
        nextPrev[@(p.pid)] = [NSValue valueWithBytes:&cur objCType:@encode(PLPrevProcCPU)];
        [procs addObject:p];
    }
    free(kprocs);
}

- (PLSystemSnapshot *)collectSnapshot {
    return [self collectSnapshotForScope:PLMetricScopeAll];
}

- (PLSystemSnapshot *)collectSnapshotWithProcessDetails:(BOOL)includeProcessDetails {
    return [self collectSnapshotForScope:includeProcessDetails ? PLMetricScopeAll : PLMetricScopeNetwork];
}

- (PLSystemSnapshot *)collectSnapshotForScope:(PLMetricScope)scope {
    uint64_t nowNs = plMonotonicNs();
    double dtSec = _hasPrevSample ? ((double)(nowNs - _prevSampleNs) / 1e9) : 0.0;

    PLSystemSnapshot *snap = [[PLSystemSnapshot alloc] init];
    snap.isBaselineSample = !_hasPrevSample;

    [self _collectCPUInto:snap];
    [self _collectMemoryInto:snap];
    [self _collectUptimeAndLoadInto:snap];
    [self _collectNetworkInto:snap dtSec:dtSec];

    BOOL needDisk = (scope == PLMetricScopeDisk || scope == PLMetricScopeAll);
    BOOL needProcs = (scope != PLMetricScopeNetwork);

    /* Disk filesystem capacity (only when Disk or All scope requested) */
    if (needDisk) {
        struct statfs sfs;
        if (statfs("/", &sfs) == 0) {
            snap.diskTotalBytes = (uint64_t)sfs.f_blocks * (uint64_t)sfs.f_bsize;
            snap.diskFreeBytes = (uint64_t)sfs.f_bavail * (uint64_t)sfs.f_bsize;
            snap.diskUsedBytes = (snap.diskTotalBytes >= snap.diskFreeBytes)
                ? (snap.diskTotalBytes - snap.diskFreeBytes) : 0;
            snap.diskOK = YES;
        }
    }

    /* Processes: skip full per-PID walk when only Network scope is requested */
    NSMutableArray<PLProcessInfo *> *procs = [NSMutableArray array];
    NSUInteger totalThreads = 0;
    uint64_t sumWakeups = 0, sumIntrWakeups = 0;
    uint64_t procDiskRead = 0, procDiskWrite = 0;
    if (needProcs) {
        NSMutableDictionary<NSNumber *, NSValue *> *nextPrevCPU = [NSMutableDictionary dictionary];
        if (![self _collectProcessesViaSysmondInto:procs dtSec:dtSec nextPrevCPU:nextPrevCPU]) {
            [self _collectProcessesDirectInto:procs dtSec:dtSec nextPrevCPU:nextPrevCPU compressorBytes:snap.memCompressedBytes];
        }
        _prevProcCPU = nextPrevCPU;

        for (PLProcessInfo *p in procs) {
            if (p.hasTaskInfo) totalThreads += p.threadCount;
            if (p.hasRusage) {
                sumWakeups += p.idleWakeups;
                sumIntrWakeups += p.interruptWakeups;
            }
            if (p.hasDiskIO) {
                procDiskRead += p.diskReadBytes;
                procDiskWrite += p.diskWriteBytes;
            }
        }
    }

    snap.processes = procs;
    snap.processCount = procs.count;
    snap.totalThreadCount = totalThreads;
    snap.totalIdleWakeups = sumWakeups;
    snap.totalInterruptWakeups = sumIntrWakeups;
    if (needProcs) {
        if (_hasPrevWakeups && dtSec > 0.05 && sumWakeups >= _prevTotalWakeups) {
            snap.idleWakeupsPerSec = (double)(sumWakeups - _prevTotalWakeups) / dtSec;
        }
        _prevTotalWakeups = sumWakeups;
        _hasPrevWakeups = YES;
    }

    /* System-wide disk I/O counters (IOBlockStorageDriver): only walk IORegistry
     * when Disk or All scope is requested. */
    if (needDisk) {
        uint64_t sysReadB = 0, sysWriteB = 0, sysReadOps = 0, sysWriteOps = 0;
        BOOL gotSysDisk = plReadSystemDiskCounters(&sysReadB, &sysWriteB, &sysReadOps, &sysWriteOps);
        if (!gotSysDisk) {
            /* Monotonic fallback if IOKit block storage stats aren't exposed */
            if (procDiskRead > _fallbackMaxDiskRead) _fallbackMaxDiskRead = procDiskRead;
            if (procDiskWrite > _fallbackMaxDiskWrite) _fallbackMaxDiskWrite = procDiskWrite;
            sysReadB = _fallbackMaxDiskRead;
            sysWriteB = _fallbackMaxDiskWrite;
        }
        snap.totalDiskReadBytes = sysReadB;
        snap.totalDiskWriteBytes = sysWriteB;
        snap.totalDiskReadOps = sysReadOps;
        snap.totalDiskWriteOps = sysWriteOps;
        if (_hasPrevDisk && dtSec > 0.05) {
            if (sysReadB >= _prevDiskReadBytes)
                snap.diskReadBytesPerSec = (double)(sysReadB - _prevDiskReadBytes) / dtSec;
            if (sysWriteB >= _prevDiskWriteBytes)
                snap.diskWriteBytesPerSec = (double)(sysWriteB - _prevDiskWriteBytes) / dtSec;
            if (sysReadOps >= _prevDiskReadOps)
                snap.diskReadOpsPerSec = (double)(sysReadOps - _prevDiskReadOps) / dtSec;
            if (sysWriteOps >= _prevDiskWriteOps)
                snap.diskWriteOpsPerSec = (double)(sysWriteOps - _prevDiskWriteOps) / dtSec;
        }
        _prevDiskReadBytes = sysReadB;
        _prevDiskWriteBytes = sysWriteB;
        _prevDiskReadOps = sysReadOps;
        _prevDiskWriteOps = sysWriteOps;
        _hasPrevDisk = YES;
    }

    _prevSampleNs = nowNs;
    _hasPrevSample = YES;
    return snap;
}

+ (NSString *)openFilesForPID:(pid_t)pid {
    if (pid < 0) return @"";

    int fd = plConnectSysmond();
    if (fd >= 0) {
        sysmond_req_t req = { SYSMOND_MAGIC, SYSMOND_VERSION, SYSMOND_OP_OPEN_FILES, (int32_t)pid };
        if (plWriteFull(fd, &req, sizeof(req))) {
            sysmond_resp_hdr_t hdr;
            if (plReadFull(fd, &hdr, sizeof(hdr)) &&
                hdr.magic == SYSMOND_MAGIC &&
                hdr.version == SYSMOND_VERSION) {
                if (hdr.status == EPERM) {
                    close(fd);
                    return @"Not permitted";
                }
                if (hdr.status == 0 && hdr.count <= 1048576u) {
                    if (hdr.count == 0) {
                        close(fd);
                        return @"(No open files or unavailable)";
                    }
                    char *buf = (char *)malloc((size_t)hdr.count + 1);
                    if (buf && plReadFull(fd, buf, hdr.count)) {
                        buf[hdr.count] = '\0';
                        NSString *res = [NSString stringWithUTF8String:buf];
                        free(buf);
                        close(fd);
                        return res ?: @"";
                    }
                    free(buf);
                }
            }
        }
        close(fd);
    }

    /* Direct fallback for own processes if sysmond is not running */
    int bufSz = proc_pidinfo(pid, PROC_PIDLISTFDS, 0, NULL, 0);
    if (bufSz <= 0) return @"(Unavailable)";
    struct proc_fdinfo *fds = (struct proc_fdinfo *)malloc((size_t)bufSz);
    if (!fds) return @"(Unavailable)";
    int got = proc_pidinfo(pid, PROC_PIDLISTFDS, 0, fds, bufSz);
    int n = (got > 0) ? (got / (int)sizeof(struct proc_fdinfo)) : 0;
    NSMutableString *out = [NSMutableString string];
    for (int i = 0; i < n; i++) {
        int32_t f = fds[i].proc_fd;
        if (fds[i].proc_fdtype == PROX_FDTYPE_VNODE) {
            struct vnode_fdinfowithpath vfi;
            memset(&vfi, 0, sizeof(vfi));
            if (proc_pidfdinfo(pid, f, PROC_PIDFDVNODEPATHINFO, &vfi, (int)sizeof(vfi)) > 0 &&
                vfi.pvip.vip_path[0] != '\0') {
                [out appendFormat:@"fd %d: %s\n", f, vfi.pvip.vip_path];
            } else {
                [out appendFormat:@"fd %d: vnode\n", f];
            }
        } else if (fds[i].proc_fdtype == PROX_FDTYPE_SOCKET) {
            [out appendFormat:@"fd %d: socket\n", f];
        } else if (fds[i].proc_fdtype == PROX_FDTYPE_PIPE) {
            [out appendFormat:@"fd %d: pipe\n", f];
        } else if (fds[i].proc_fdtype == PROX_FDTYPE_KQUEUE) {
            [out appendFormat:@"fd %d: kqueue\n", f];
        } else {
            [out appendFormat:@"fd %d: type %u\n", f, fds[i].proc_fdtype];
        }
    }
    free(fds);
    return out.length > 0 ? out : @"(No open files)";
}

static BOOL plSendSignalVerified(pid_t pid,
                                 BOOL verifyStartTime,
                                 int64_t expectedStartSec,
                                 int32_t expectedStartUsec,
                                 int sig,
                                 NSString **outError) {
    if (pid <= 1 || pid == getpid()) {
        if (outError) *outError = @"Refusing to terminate protected or current process.";
        return NO;
    }

    if (verifyStartTime) {
        int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, pid };
        struct kinfo_proc kp;
        size_t sz = sizeof(kp);
        memset(&kp, 0, sizeof(kp));
        if (sysctl(mib, 4, &kp, &sz, NULL, 0) != 0 || sz < sizeof(struct kinfo_proc)) {
            if (outError) *outError = @"Process has already exited.";
            return NO;
        }
        if ((int64_t)kp.kp_proc.p_starttime.tv_sec != expectedStartSec ||
            (int32_t)kp.kp_proc.p_starttime.tv_usec != expectedStartUsec) {
            if (outError) *outError = @"Process PID was reused by a different process; aborted.";
            return NO;
        }
    }

    if (kill(pid, sig) != 0) {
        if (outError) {
            *outError = [NSString stringWithFormat:@"Could not signal PID %d: %s",
                         (int)pid, strerror(errno)];
        }
        return NO;
    }
    return YES;
}

+ (BOOL)terminateProcess:(PLProcessInfo *)proc error:(NSString **)outError {
    if (!proc) {
        if (outError) *outError = @"No process selected.";
        return NO;
    }
    return plSendSignalVerified(proc.pid, YES, proc.startSec, proc.startUsec, SIGTERM, outError);
}

+ (BOOL)forceTerminateProcess:(PLProcessInfo *)proc error:(NSString **)outError {
    if (!proc) {
        if (outError) *outError = @"No process selected.";
        return NO;
    }
    return plSendSignalVerified(proc.pid, YES, proc.startSec, proc.startUsec, SIGKILL, outError);
}

+ (BOOL)terminateProcessWithPID:(pid_t)pid error:(NSString **)outError {
    return plSendSignalVerified(pid, NO, 0, 0, SIGTERM, outError);
}

+ (BOOL)forceTerminateProcessWithPID:(pid_t)pid error:(NSString **)outError {
    return plSendSignalVerified(pid, NO, 0, 0, SIGKILL, outError);
}

+ (NSString *)formatBytes:(uint64_t)bytes {
    if (bytes < 1024ULL) return [NSString stringWithFormat:@"%llu B", (unsigned long long)bytes];
    double kb = (double)bytes / 1024.0;
    if (kb < 1024.0) return [NSString stringWithFormat:@"%.1f KB", kb];
    double mb = kb / 1024.0;
    if (mb < 1024.0) return [NSString stringWithFormat:@"%.1f MB", mb];
    double gb = mb / 1024.0;
    if (gb < 1024.0) return [NSString stringWithFormat:@"%.2f GB", gb];
    return [NSString stringWithFormat:@"%.2f TB", gb / 1024.0];
}

+ (NSString *)formatRateBytesPerSec:(double)bytesPerSec {
    if (bytesPerSec < 0.0) bytesPerSec = 0.0;
    if (bytesPerSec < 1024.0) return [NSString stringWithFormat:@"%.0f B/s", bytesPerSec];
    double kb = bytesPerSec / 1024.0;
    if (kb < 1024.0) return [NSString stringWithFormat:@"%.1f KB/s", kb];
    double mb = kb / 1024.0;
    if (mb < 1024.0) return [NSString stringWithFormat:@"%.1f MB/s", mb];
    return [NSString stringWithFormat:@"%.2f GB/s", mb / 1024.0];
}

+ (NSString *)formatCPUTime:(double)seconds {
    if (seconds < 0.0) seconds = 0.0;
    uint64_t totalCenti = (uint64_t)(seconds * 100.0 + 0.5);
    uint64_t centi = totalCenti % 100ULL;
    uint64_t totalSec = totalCenti / 100ULL;
    uint64_t sec = totalSec % 60ULL;
    uint64_t totalMin = totalSec / 60ULL;
    uint64_t mins = totalMin % 60ULL;
    uint64_t hrs = totalMin / 60ULL;
    if (hrs > 0) {
        return [NSString stringWithFormat:@"%llu:%02llu:%02llu.%02llu",
                (unsigned long long)hrs, (unsigned long long)mins,
                (unsigned long long)sec, (unsigned long long)centi];
    }
    return [NSString stringWithFormat:@"%llu:%02llu.%02llu",
            (unsigned long long)mins, (unsigned long long)sec, (unsigned long long)centi];
}

+ (NSString *)formatUptime:(uint64_t)seconds {
    uint64_t days = seconds / 86400ULL;
    uint64_t hrs = (seconds % 86400ULL) / 3600ULL;
    uint64_t mins = (seconds % 3600ULL) / 60ULL;
    if (days > 0) return [NSString stringWithFormat:@"%llud %lluh %llum", (unsigned long long)days, (unsigned long long)hrs, (unsigned long long)mins];
    if (hrs > 0) return [NSString stringWithFormat:@"%lluh %llum", (unsigned long long)hrs, (unsigned long long)mins];
    return [NSString stringWithFormat:@"%llum", (unsigned long long)mins];
}

+ (NSString *)formatInteger:(uint64_t)value {
    char raw[32];
    int len = snprintf(raw, sizeof(raw), "%llu", (unsigned long long)value);
    if (len <= 3) return [NSString stringWithUTF8String:raw];
    char out[48];
    int oi = 0;
    for (int i = 0; i < len; i++) {
        if (i > 0 && ((len - i) % 3) == 0) out[oi++] = ',';
        out[oi++] = raw[i];
    }
    out[oi] = '\0';
    return [NSString stringWithUTF8String:out];
}

@end
