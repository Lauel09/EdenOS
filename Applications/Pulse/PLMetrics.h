/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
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
@property (nonatomic, assign) uid_t uid;
@property (nonatomic, copy) NSString *name;
@property (nonatomic, copy) NSString *username;
@property (nonatomic, copy) NSString *state;
@property (nonatomic, assign) double cpuPercent;
@property (nonatomic, assign) double cpuTimeSeconds;
@property (nonatomic, assign) uint32_t threadCount;
@property (nonatomic, assign) uint64_t idleWakeups;
@property (nonatomic, assign) uint64_t interruptWakeups;
@property (nonatomic, assign) uint64_t rssBytes;
@property (nonatomic, assign) uint64_t physFootprintBytes;
@property (nonatomic, assign) uint64_t wiredBytes;
@property (nonatomic, assign) uint64_t diskReadBytes;
@property (nonatomic, assign) uint64_t diskWriteBytes;
@property (nonatomic, assign) BOOL hasRusage;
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
@property (nonatomic, assign) BOOL cpuOK;
@property (nonatomic, assign) double cpuUserPercent;
@property (nonatomic, assign) double cpuSystemPercent;
@property (nonatomic, assign) double cpuIdlePercent;
@property (nonatomic, assign) double cpuTotalPercent;
@property (nonatomic, assign) uint32_t cpuCoreCount;
@property (nonatomic, copy) NSString *cpuArchName;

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

@property (nonatomic, assign) BOOL diskOK;
@property (nonatomic, assign) uint64_t diskTotalBytes;
@property (nonatomic, assign) uint64_t diskUsedBytes;
@property (nonatomic, assign) uint64_t diskFreeBytes;
@property (nonatomic, assign) uint64_t totalDiskReadBytes;
@property (nonatomic, assign) uint64_t totalDiskWriteBytes;
@property (nonatomic, assign) double diskReadBytesPerSec;
@property (nonatomic, assign) double diskWriteBytesPerSec;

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
+ (BOOL)terminateProcessWithPID:(pid_t)pid error:(NSString **)outError;
+ (BOOL)forceTerminateProcessWithPID:(pid_t)pid error:(NSString **)outError;
+ (NSString *)formatBytes:(uint64_t)bytes;
+ (NSString *)formatRateBytesPerSec:(double)bytesPerSec;
+ (NSString *)formatCPUTime:(double)seconds;
+ (NSString *)formatUptime:(uint64_t)seconds;
@end

#endif /* PULSE_METRICS_H */
