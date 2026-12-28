/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
#ifndef PULSE_METRICS_H
#define PULSE_METRICS_H

#import <Foundation/Foundation.h>
#include <stdint.h>
#include <sys/types.h>

typedef NS_ENUM(NSInteger, PLMetricScope) {
    PLMetricScopeCPU = 0,
    PLMetricScopeMemory = 1,
    PLMetricScopeEnergy = 2,
    PLMetricScopeDisk = 3,
    PLMetricScopeNetwork = 4,
    PLMetricScopeAll = 5,
};

@interface PLProcessInfo : NSObject
@property (nonatomic, assign) pid_t pid;
@property (nonatomic, assign) pid_t ppid;
@property (nonatomic, assign) pid_t pgid;
@property (nonatomic, assign) uid_t uid;
@property (nonatomic, assign) int64_t startSec;
@property (nonatomic, assign) int32_t startUsec;
@property (nonatomic, copy) NSString *name;
@property (nonatomic, copy) NSString *execPath;
@property (nonatomic, copy) NSString *username;
@property (nonatomic, copy) NSString *kind;
@property (nonatomic, copy) NSString *state;

@property (nonatomic, assign) double cpuPercent;
@property (nonatomic, assign) double cpuTimeSeconds;
@property (nonatomic, assign) uint32_t threadCount;
@property (nonatomic, assign) uint32_t portCount;
@property (nonatomic, assign) uint64_t idleWakeups;
@property (nonatomic, assign) uint64_t interruptWakeups;
@property (nonatomic, assign) uint64_t rssBytes;
@property (nonatomic, assign) uint64_t virtualBytes;
@property (nonatomic, assign) uint64_t physFootprintBytes;
@property (nonatomic, assign) uint64_t privateBytes;
@property (nonatomic, assign) uint64_t sharedBytes;
@property (nonatomic, assign) uint64_t compressedBytes;
@property (nonatomic, assign) uint64_t purgeableBytes;
@property (nonatomic, assign) uint64_t diskReadBytes;
@property (nonatomic, assign) uint64_t diskWriteBytes;
@property (nonatomic, assign) uint64_t csw;
@property (nonatomic, assign) uint64_t faults;
@property (nonatomic, assign) uint64_t pageins;
@property (nonatomic, assign) uint64_t syscallsMach;
@property (nonatomic, assign) uint64_t syscallsUnix;

@property (nonatomic, assign) BOOL hasTaskInfo;
@property (nonatomic, assign) BOOL hasRusage;
@property (nonatomic, assign) BOOL hasMemoryDetail;
@property (nonatomic, assign) BOOL hasDiskIO;
@property (nonatomic, assign) BOOL hasPorts;
@property (nonatomic, assign) BOOL hasPath;
@end

@interface PLNetworkInterfaceInfo : NSObject
@property (nonatomic, copy) NSString *name;
@property (nonatomic, assign) uint64_t packetsIn;
@property (nonatomic, assign) uint64_t packetsOut;
@property (nonatomic, assign) uint64_t bytesIn;
@property (nonatomic, assign) uint64_t bytesOut;
@property (nonatomic, assign) double bytesInPerSec;
@property (nonatomic, assign) double bytesOutPerSec;
@end

@interface PLSystemSnapshot : NSObject
@property (nonatomic, assign) BOOL isBaselineSample;

@property (nonatomic, assign) BOOL cpuOK;
@property (nonatomic, assign) double cpuUserPercent;
@property (nonatomic, assign) double cpuSystemPercent;
@property (nonatomic, assign) double cpuIdlePercent;
@property (nonatomic, assign) double cpuTotalPercent;
@property (nonatomic, assign) uint32_t cpuCoreCount;
@property (nonatomic, copy) NSString *cpuArchName;
@property (nonatomic, copy) NSArray<NSNumber *> *perCoreUser;
@property (nonatomic, copy) NSArray<NSNumber *> *perCoreSystem;

@property (nonatomic, assign) BOOL memOK;
@property (nonatomic, assign) uint64_t memTotalBytes;
@property (nonatomic, assign) uint64_t memActiveBytes;
@property (nonatomic, assign) uint64_t memAppBytes;
@property (nonatomic, assign) uint64_t memWiredBytes;
@property (nonatomic, assign) uint64_t memCompressedBytes;
@property (nonatomic, assign) uint64_t memCachedBytes;
@property (nonatomic, assign) uint64_t memSwapUsedBytes;
@property (nonatomic, assign) uint64_t memFreeBytes;
@property (nonatomic, assign) uint64_t memUsedBytes;
@property (nonatomic, assign) BOOL hasMemPressure;
@property (nonatomic, assign) int memPressureLevel;      /* 1=normal, 2=warn, 4=critical */
@property (nonatomic, assign) double memPressurePercent; /* 0..100 from kernel */

@property (nonatomic, assign) BOOL diskOK;
@property (nonatomic, assign) uint64_t diskTotalBytes;
@property (nonatomic, assign) uint64_t diskUsedBytes;
@property (nonatomic, assign) uint64_t diskFreeBytes;
@property (nonatomic, assign) uint64_t totalDiskReadBytes;
@property (nonatomic, assign) uint64_t totalDiskWriteBytes;
@property (nonatomic, assign) uint64_t totalDiskReadOps;
@property (nonatomic, assign) uint64_t totalDiskWriteOps;
@property (nonatomic, assign) double diskReadBytesPerSec;
@property (nonatomic, assign) double diskWriteBytesPerSec;
@property (nonatomic, assign) double diskReadOpsPerSec;
@property (nonatomic, assign) double diskWriteOpsPerSec;

@property (nonatomic, assign) uint64_t totalIdleWakeups;
@property (nonatomic, assign) uint64_t totalInterruptWakeups;
@property (nonatomic, assign) double idleWakeupsPerSec;

@property (nonatomic, assign) BOOL netOK;
@property (nonatomic, copy) NSArray<PLNetworkInterfaceInfo *> *interfaces;
@property (nonatomic, assign) uint64_t netPacketsIn;
@property (nonatomic, assign) uint64_t netPacketsOut;
@property (nonatomic, assign) uint64_t netBytesIn;
@property (nonatomic, assign) uint64_t netBytesOut;
@property (nonatomic, assign) double netBytesInPerSec;
@property (nonatomic, assign) double netBytesOutPerSec;

@property (nonatomic, assign) BOOL uptimeOK;
@property (nonatomic, assign) uint64_t uptimeSeconds;
@property (nonatomic, assign) double loadAvg1;
@property (nonatomic, assign) double loadAvg5;
@property (nonatomic, assign) double loadAvg15;

@property (nonatomic, assign) NSUInteger processCount;
@property (nonatomic, assign) NSUInteger totalThreadCount;
@property (nonatomic, copy) NSArray<PLProcessInfo *> *processes;
@end

@interface PLMetricsCollector : NSObject
- (PLSystemSnapshot *)collectSnapshot;
- (PLSystemSnapshot *)collectSnapshotWithProcessDetails:(BOOL)includeProcessDetails;
- (PLSystemSnapshot *)collectSnapshotForScope:(PLMetricScope)scope;
+ (NSString *)openFilesForPID:(pid_t)pid;
+ (BOOL)terminateProcess:(PLProcessInfo *)proc error:(NSString **)outError;
+ (BOOL)forceTerminateProcess:(PLProcessInfo *)proc error:(NSString **)outError;
+ (BOOL)terminateProcessWithPID:(pid_t)pid error:(NSString **)outError;
+ (BOOL)forceTerminateProcessWithPID:(pid_t)pid error:(NSString **)outError;
+ (NSString *)formatBytes:(uint64_t)bytes;
+ (NSString *)formatRateBytesPerSec:(double)bytesPerSec;
+ (NSString *)formatCPUTime:(double)seconds;
+ (NSString *)formatUptime:(uint64_t)seconds;
+ (NSString *)formatInteger:(uint64_t)value;
@end

#endif /* PULSE_METRICS_H */
