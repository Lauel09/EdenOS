/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "DUDiskModel.h"

#include <CoreFoundation/CoreFoundation.h>
#include <DiskArbitration/DiskArbitration.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>

static NSString *const kDUDiskErrorDomain = @"org.edenos.DiskUtility.DiskError";

static NSString *DUStringFromCF(CFTypeRef ref) {
    if (!ref) {
        return nil;
    }
    if (CFGetTypeID(ref) == CFStringGetTypeID()) {
        return [(__bridge NSString *)ref copy];
    }
    if (CFGetTypeID(ref) == CFURLGetTypeID()) {
        CFStringRef path = CFURLCopyFileSystemPath((CFURLRef)ref, kCFURLPOSIXPathStyle);
        if (!path) {
            return nil;
        }
        NSString *res = [(__bridge NSString *)path copy];
        CFRelease(path);
        return res;
    }
    if (CFGetTypeID(ref) == CFUUIDGetTypeID()) {
        CFStringRef uuidStr = CFUUIDCreateString(kCFAllocatorDefault, (CFUUIDRef)ref);
        if (!uuidStr) {
            return nil;
        }
        NSString *res = [(__bridge NSString *)uuidStr copy];
        CFRelease(uuidStr);
        return res;
    }
    return nil;
}

static BOOL DUBoolFromCF(CFTypeRef ref, BOOL defaultVal) {
    if (!ref) {
        return defaultVal;
    }
    if (CFGetTypeID(ref) == CFBooleanGetTypeID()) {
        return CFBooleanGetValue((CFBooleanRef)ref) ? YES : NO;
    }
    if (CFGetTypeID(ref) == CFNumberGetTypeID()) {
        int v = 0;
        if (CFNumberGetValue((CFNumberRef)ref, kCFNumberIntType, &v)) {
            return v != 0;
        }
    }
    return defaultVal;
}

static uint64_t DUUInt64FromCF(CFTypeRef ref) {
    if (!ref || CFGetTypeID(ref) != CFNumberGetTypeID()) {
        return 0;
    }
    int64_t v = 0;
    if (CFNumberGetValue((CFNumberRef)ref, kCFNumberSInt64Type, &v) && v > 0) {
        return (uint64_t)v;
    }
    return 0;
}

static NSComparisonResult DUCompareBSDNames(NSString *a, NSString *b) {
    return [a compare:b options:NSNumericSearch];
}

static BOOL DUIsValidWholeDiskName(NSString *name) {
    if (name.length <= 4 || ![name hasPrefix:@"disk"]) {
        return NO;
    }
    return isdigit((unsigned char)[name characterAtIndex:4]) != 0;
}

static BOOL DUIsHiddenSystemPartition(DUDiskItem *item) {
    if (!item || item.isWhole || item.isMounted) {
        return NO;
    }
    NSString *content = item.mediaContent ?: @"";
    if ([content isEqualToString:@"EFI"] ||
        [content isEqualToString:@"C12A7328-F81F-11D2-BA4B-00A0C93EC93B"]) {
        return YES;
    }
    return NO;
}

@implementation DUDiskItem

+ (NSString *)wholeDiskNameFromBSDName:(NSString *)bsdName {
    if (bsdName.length == 0) {
        return @"";
    }
    NSString *name = bsdName;
    if ([name hasPrefix:@"/dev/"]) {
        name = [name substringFromIndex:5];
    }
    if ([name hasPrefix:@"r"] && name.length > 5 &&
        [[name substringFromIndex:1] hasPrefix:@"disk"]) {
        name = [name substringFromIndex:1];
    }
    if (![name hasPrefix:@"disk"]) {
        return name;
    }
    NSUInteger i = 4;
    NSUInteger len = name.length;
    while (i < len && isdigit((unsigned char)[name characterAtIndex:i])) {
        i++;
    }
    if (i == 4) {
        return name;
    }
    return [name substringToIndex:i];
}

+ (NSString *)partitionMapNameForMediaContent:(NSString *)mediaContent {
    if (mediaContent.length == 0) {
        return nil;
    }
    if ([mediaContent isEqualToString:@"GUID_partition_scheme"]) {
        return @"GUID Partition Map";
    }
    if ([mediaContent isEqualToString:@"FDisk_partition_scheme"]) {
        return @"Master Boot Record";
    }
    if ([mediaContent isEqualToString:@"Apple_partition_scheme"]) {
        return @"Apple Partition Map";
    }
    return nil;
}

+ (NSString *)resolveBootWholeDiskFromMountFromName:(NSString *)mntFromName
                                              items:(NSArray<DUDiskItem *> *)items {
    if (mntFromName.length > 0) {
        NSString *whole = [self wholeDiskNameFromBSDName:mntFromName];
        if (DUIsValidWholeDiskName(whole)) {
            return whole;
        }
    }
    for (DUDiskItem *item in items) {
        if (item.isMounted && [item.mountPath isEqualToString:@"/"]) {
            NSString *w = item.wholeDiskBSDName.length > 0
                              ? item.wholeDiskBSDName
                              : [self wholeDiskNameFromBSDName:item.bsdName];
            if (DUIsValidWholeDiskName(w)) {
                return w;
            }
        }
    }
    return @"";
}

+ (NSString *)formatByteCount:(uint64_t)bytes {
    static const char *const kUnits[] = {"bytes", "KB", "MB", "GB", "TB", "PB"};
    if (bytes < 1000ULL) {
        return [NSString stringWithFormat:@"%llu bytes", (unsigned long long)bytes];
    }
    double value = (double)bytes;
    NSUInteger unit = 0;
    while (value >= 1000.0 && unit < 5) {
        value /= 1000.0;
        unit++;
    }
    if (value >= 100.0) {
        return [NSString stringWithFormat:@"%.0f %s", value, kUnits[unit]];
    }
    if (value >= 10.0) {
        return [NSString stringWithFormat:@"%.1f %s", value, kUnits[unit]];
    }
    return [NSString stringWithFormat:@"%.2f %s", value, kUnits[unit]];
}

+ (DUDiskSectionKind)sectionKindForItem:(DUDiskItem *)item {
    if (!item) {
        return DUDiskSectionInternal;
    }
    if (item.isDiskImage) {
        return DUDiskSectionDiskImages;
    }
    NSString *proto = item.deviceProtocol ?: @"";
    NSString *model = item.deviceModel ?: @"";
    if ([proto rangeOfString:@"Disk Image" options:NSCaseInsensitiveSearch].location !=
            NSNotFound ||
        [model rangeOfString:@"Disk Image" options:NSCaseInsensitiveSearch].location !=
            NSNotFound) {
        return DUDiskSectionDiskImages;
    }
    if (item.isInternal && !item.isRemovable) {
        return DUDiskSectionInternal;
    }
    return DUDiskSectionExternal;
}

+ (NSArray *)buildSidebarSectionsFromItems:(NSArray<DUDiskItem *> *)items
                                  viewMode:(DUDiskViewMode)viewMode
                             bootWholeDisk:(NSString *)bootWholeDisk {
    NSMutableDictionary<NSString *, DUDiskItem *> *byName = [NSMutableDictionary dictionary];
    for (DUDiskItem *item in items) {
        if (item.bsdName.length > 0) {
            byName[item.bsdName] = item;
        }
    }

    NSMutableDictionary<NSString *, NSMutableArray<DUDiskItem *> *> *childrenByWhole =
        [NSMutableDictionary dictionary];
    NSMutableArray<DUDiskItem *> *wholeDisks = [NSMutableArray array];
    NSMutableArray<DUDiskItem *> *orphanPartitions = [NSMutableArray array];

    NSString *effectiveBootWhole = [self resolveBootWholeDiskFromMountFromName:bootWholeDisk
                                                                         items:items];

    for (DUDiskItem *item in items) {
        NSString *whole = item.wholeDiskBSDName.length > 0
                              ? item.wholeDiskBSDName
                              : [self wholeDiskNameFromBSDName:item.bsdName];
        item.wholeDiskBSDName = whole;
        if (item.isWhole) {
            item.parentPartitionScheme = nil;
        } else {
            DUDiskItem *parent = byName[whole];
            item.parentPartitionScheme = parent ? parent.mediaContent : nil;
        }
        item.isBootVolume = (item.isMounted && [item.mountPath isEqualToString:@"/"]);
        item.isOnBootDisk =
            (effectiveBootWhole.length > 0 && [whole isEqualToString:effectiveBootWhole]);
        if (item.isWhole) {
            [wholeDisks addObject:item];
        } else {
            NSMutableArray *list = childrenByWhole[whole];
            if (!list) {
                list = [NSMutableArray array];
                childrenByWhole[whole] = list;
            }
            [list addObject:item];
        }
    }

    [wholeDisks sortUsingComparator:^NSComparisonResult(DUDiskItem *a, DUDiskItem *b) {
        return DUCompareBSDNames(a.bsdName, b.bsdName);
    }];

    for (NSString *whole in childrenByWhole) {
        NSMutableArray<DUDiskItem *> *list = childrenByWhole[whole];
        [list sortUsingComparator:^NSComparisonResult(DUDiskItem *a, DUDiskItem *b) {
            return DUCompareBSDNames(a.bsdName, b.bsdName);
        }];
        if (!byName[whole]) {
            [orphanPartitions addObjectsFromArray:list];
        }
    }

    /* Compute real sibling-volume usage & visible volume count per whole disk. */
    for (NSString *whole in childrenByWhole) {
        NSArray<DUDiskItem *> *siblings = childrenByWhole[whole];
        uint64_t totalMountedUsed = 0;
        NSUInteger visibleVolCount = 0;
        for (DUDiskItem *sib in siblings) {
            if (!DUIsHiddenSystemPartition(sib) &&
                (sib.isMounted || sib.isMountable || sib.volumeKind.length > 0 ||
                 sib.volumeName.length > 0)) {
                visibleVolCount++;
            }
            if (sib.hasUsageStats) {
                totalMountedUsed += sib.usedBytes;
            }
        }
        DUDiskItem *parentWhole = byName[whole];
        if (parentWhole != nil) {
            parentWhole.volumeCountOnDisk = visibleVolCount;
            parentWhole.otherVolumesBytes = 0;
        }
        for (DUDiskItem *sib in siblings) {
            sib.volumeCountOnDisk = (visibleVolCount > 0) ? visibleVolCount : 1;
            if (sib.hasUsageStats && totalMountedUsed >= sib.usedBytes) {
                sib.otherVolumesBytes = totalMountedUsed - sib.usedBytes;
            } else {
                sib.otherVolumesBytes = 0;
            }
        }
    }
    for (DUDiskItem *whole in wholeDisks) {
        if (whole.volumeCountOnDisk == 0 && (whole.isMounted || whole.isMountable)) {
            whole.volumeCountOnDisk = 1;
        }
    }

    NSMutableArray<DUDiskItem *> *internalItems = [NSMutableArray array];
    NSMutableArray<DUDiskItem *> *externalItems = [NSMutableArray array];
    NSMutableArray<DUDiskItem *> *imageItems = [NSMutableArray array];

    void (^appendToSection)(DUDiskItem *, DUDiskSectionKind) =
        ^(DUDiskItem *entry, DUDiskSectionKind kind) {
            switch (kind) {
            case DUDiskSectionInternal:
                [internalItems addObject:entry];
                break;
            case DUDiskSectionExternal:
                [externalItems addObject:entry];
                break;
            case DUDiskSectionDiskImages:
                [imageItems addObject:entry];
                break;
            }
        };

    if (viewMode == DUDiskViewModeAllDevices) {
        for (DUDiskItem *whole in wholeDisks) {
            NSArray<DUDiskItem *> *kids = childrenByWhole[whole.bsdName] ?: @[];
            whole.children = kids;
            DUDiskSectionKind section = [self sectionKindForItem:whole];
            appendToSection(whole, section);
        }
        for (DUDiskItem *orphan in orphanPartitions) {
            orphan.children = @[];
            appendToSection(orphan, [self sectionKindForItem:orphan]);
        }
    } else {
        /* Show Only Volumes */
        for (DUDiskItem *whole in wholeDisks) {
            whole.children = @[];
            DUDiskSectionKind section = [self sectionKindForItem:whole];
            NSArray<DUDiskItem *> *kids = childrenByWhole[whole.bsdName];
            NSUInteger addedForWhole = 0;
            for (DUDiskItem *child in kids) {
                child.children = @[];
                if (DUIsHiddenSystemPartition(child)) {
                    continue;
                }
                if (child.isMounted || child.isMountable || child.volumeKind.length > 0 ||
                    child.volumeName.length > 0) {
                    appendToSection(child, section);
                    addedForWhole++;
                }
            }
            /* Include whole-disk filesystems (superfloppy / raw FAT/HFS on diskN) */
            if (addedForWhole == 0 && (whole.isMounted || whole.isMountable ||
                                       whole.volumeKind.length > 0 || kids.count == 0)) {
                appendToSection(whole, section);
            }
        }
        for (DUDiskItem *orphan in orphanPartitions) {
            orphan.children = @[];
            if (!DUIsHiddenSystemPartition(orphan)) {
                appendToSection(orphan, [self sectionKindForItem:orphan]);
            }
        }
    }

    NSMutableArray<DUDiskSection *> *sections = [NSMutableArray array];
    if (internalItems.count > 0) {
        [sections addObject:[DUDiskSection sectionWithKind:DUDiskSectionInternal
                                                     title:@"Internal"
                                                     items:internalItems]];
    }
    if (externalItems.count > 0) {
        [sections addObject:[DUDiskSection sectionWithKind:DUDiskSectionExternal
                                                     title:@"External"
                                                     items:externalItems]];
    }
    if (imageItems.count > 0) {
        [sections addObject:[DUDiskSection sectionWithKind:DUDiskSectionDiskImages
                                                     title:@"Disk Images"
                                                     items:imageItems]];
    }
    return sections;
}

- (NSString *)displayName {
    if (self.volumeName.length > 0) {
        return self.volumeName;
    }
    if (self.isWhole) {
        if (self.deviceModel.length > 0) {
            return self.deviceModel;
        }
        if (self.mediaName.length > 0) {
            return self.mediaName;
        }
    } else if (self.mediaName.length > 0) {
        return self.mediaName;
    }
    return self.bsdName.length > 0 ? self.bsdName : @"Untitled Disk";
}

- (NSString *)locationDescription {
    if (self.isDiskImage) {
        return @"Disk Image";
    }
    if (self.isInternal && !self.isRemovable) {
        return @"Internal";
    }
    return @"External";
}

- (NSString *)connectionDescription {
    if (self.deviceProtocol.length > 0) {
        return self.deviceProtocol;
    }
    if (self.busName.length > 0) {
        return self.busName;
    }
    return @"Unknown";
}

- (NSString *)partitionMapDescription {
    NSString *direct = [DUDiskItem partitionMapNameForMediaContent:self.mediaContent];
    if (direct.length > 0) {
        return direct;
    }
    if (!self.isWhole) {
        NSString *inherited =
            [DUDiskItem partitionMapNameForMediaContent:self.parentPartitionScheme];
        if (inherited.length > 0) {
            return inherited;
        }
    }
    return @"Not Applicable";
}

- (NSString *)subtitleText {
    NSMutableArray<NSString *> *parts = [NSMutableArray array];
    if (self.isWhole && !self.isMounted && self.volumeType.length == 0) {
        [parts addObject:self.locationDescription];
        if (self.deviceProtocol.length > 0) {
            [parts addObject:self.deviceProtocol];
        }
        [parts addObject:@"Physical Disk"];
    } else {
        if (self.volumeType.length > 0) {
            [parts addObject:self.volumeType];
        } else if (self.volumeKind.length > 0) {
            [parts addObject:self.volumeKind];
        } else if (self.mediaContent.length > 0) {
            [parts addObject:self.mediaContent];
        } else {
            [parts addObject:@"Unformatted Volume"];
        }
        if (self.isMounted) {
            [parts addObject:@"Mounted"];
        } else {
            [parts addObject:@"Not Mounted"];
        }
    }
    return [parts componentsJoinedByString:@" · "];
}

- (NSString *)subtitleLine1 {
    if (self.isWhole && !self.isMounted && self.volumeType.length == 0) {
        if (self.deviceProtocol.length > 0) {
            return [NSString stringWithFormat:@"%@ %@ Physical Disk", self.locationDescription,
                                              self.deviceProtocol];
        }
        return [NSString stringWithFormat:@"%@ Physical Disk", self.locationDescription];
    }
    if (self.volumeType.length > 0) {
        return [NSString stringWithFormat:@"%@ Volume", self.volumeType];
    }
    if (self.volumeKind.length > 0) {
        return [NSString stringWithFormat:@"%@ Volume", self.volumeKind];
    }
    if (self.mediaContent.length > 0) {
        return self.mediaContent;
    }
    return @"Unformatted Volume";
}

- (NSString *)subtitleLine2 {
    NSMutableArray<NSString *> *parts = [NSMutableArray array];
    if (self.isBootVolume) {
        [parts addObject:@"Startup Volume"];
    } else if (self.isWhole) {
        [parts addObject:self.partitionMapDescription ?: @"Physical Disk"];
    } else if (self.isMounted) {
        [parts addObject:@"Mounted"];
    } else {
        [parts addObject:@"Not Mounted"];
    }
    if (self.bsdName.length > 0) {
        [parts addObject:[NSString stringWithFormat:@"/dev/%@", self.bsdName]];
    }
    return [parts componentsJoinedByString:@" · "];
}

- (NSString *)capacityBoxCaption {
    if (self.isWhole) {
        if (self.volumeCountOnDisk == 1) {
            return @"1 VOLUME";
        }
        if (self.volumeCountOnDisk > 1) {
            return
                [NSString stringWithFormat:@"%lu VOLUMES", (unsigned long)self.volumeCountOnDisk];
        }
        return @"PHYSICAL DISK";
    }
    if (self.volumeCountOnDisk > 1) {
        return [NSString
            stringWithFormat:@"SHARED BY %lu VOLUMES", (unsigned long)self.volumeCountOnDisk];
    }
    return @"1 VOLUME";
}

- (BOOL)hasUsageStats {
    return self.isMounted && self.capacityBytes > 0;
}

- (NSArray<NSDictionary<NSString *, NSString *> *> *)infoPropertyRows {
    NSString *yesStr = @"Yes";
    NSString *noStr = @"No";
    uint64_t total = (self.capacityBytes > 0) ? self.capacityBytes : self.mediaSizeBytes;
    NSString *capStr =
        [NSString stringWithFormat:@"%@ (%llu bytes)", [DUDiskItem formatByteCount:total],
                                   (unsigned long long)total];
    NSString *availStr =
        self.hasUsageStats
            ? [NSString stringWithFormat:@"%@ (%llu bytes)",
                                         [DUDiskItem formatByteCount:self.availableBytes],
                                         (unsigned long long)self.availableBytes]
            : @"Not Mounted";
    NSString *usedStr =
        self.hasUsageStats ? [NSString stringWithFormat:@"%@ (%llu bytes)",
                                                        [DUDiskItem formatByteCount:self.usedBytes],
                                                        (unsigned long long)self.usedBytes]
                           : @"Not Mounted";

    NSMutableArray<NSDictionary<NSString *, NSString *> *> *rows = [NSMutableArray array];
    void (^addRow)(NSString *, NSString *) = ^(NSString *k, NSString *v) {
        [rows addObject:@{@"key" : k ?: @"", @"value" : (v.length > 0 ? v : @"—")}];
    };

    addRow(@"Name", self.displayName);
    addRow(@"BSD Device Node",
           self.bsdName.length > 0 ? [NSString stringWithFormat:@"/dev/%@", self.bsdName] : @"—");
    addRow(@"Whole Disk", self.wholeDiskBSDName);
    addRow(@"Type", self.isWhole ? @"Physical Disk" : @"Volume / Partition");
    addRow(@"Location", self.locationDescription);
    addRow(@"Connection", self.connectionDescription);
    addRow(@"Mount Point", self.isMounted ? self.mountPath : @"Not Mounted");
    addRow(@"File System", self.volumeType.length > 0 ? self.volumeType : self.volumeKind);
    addRow(@"Partition Map", self.partitionMapDescription);
    if (!self.isWhole && self.mediaContent.length > 0) {
        addRow(@"Partition Type", self.mediaContent);
    }
    addRow(@"Capacity", capStr);
    addRow(@"Available", availStr);
    addRow(@"Used", usedStr);
    addRow(@"Block Size",
           self.blockSizeBytes > 0
               ? [NSString stringWithFormat:@"%llu bytes", (unsigned long long)self.blockSizeBytes]
               : @"—");
    addRow(@"Writable", self.isWritable ? yesStr : noStr);
    addRow(@"Mountable", self.isMountable ? yesStr : noStr);
    addRow(@"Removable Media", self.isRemovable ? yesStr : noStr);
    addRow(@"Ejectable", self.isEjectable ? yesStr : noStr);
    addRow(@"Boot Disk Member", self.isOnBootDisk ? yesStr : noStr);
    addRow(@"Device Model", self.deviceModel);
    addRow(@"Device Vendor", self.deviceVendor);
    addRow(@"Volume UUID", self.volumeUUID);
    addRow(@"Media UUID", self.mediaUUID);
    addRow(@"Device Path", self.devicePath);

    return rows;
}

@end

@implementation DUDiskSection

+ (instancetype)sectionWithKind:(DUDiskSectionKind)kind
                          title:(NSString *)title
                          items:(NSArray<DUDiskItem *> *)items {
    DUDiskSection *section = [[DUDiskSection alloc] init];
    section.kind = kind;
    section.title = title;
    section.items = items ?: @[];
    return section;
}

@end

typedef void (^DUDiskActionCompletion)(NSError *error);

static NSError *DUErrorFromDissenter(DADissenterRef dissenter, NSString *fallbackAction) {
    if (!dissenter) {
        return nil;
    }
    DAReturn status = DADissenterGetStatus(dissenter);
    CFStringRef statusStr = DADissenterGetStatusString(dissenter);
    NSString *reason = statusStr ? [(__bridge NSString *)statusStr copy] : nil;
    if (reason.length == 0) {
        switch (status) {
        case kDAReturnBusy:
            reason = @"The disk is in use or hosts the startup volume.";
            break;
        case kDAReturnUnsupported:
            reason = @"This operation is not supported for the selected disk.";
            break;
        case kDAReturnNotPermitted:
        case kDAReturnNotPrivileged:
            reason = @"Permission denied.";
            break;
        case kDAReturnNotFound:
            reason = @"The disk could not be found.";
            break;
        case kDAReturnNotMounted:
            reason = @"The volume is not mounted.";
            break;
        default:
            reason = [NSString stringWithFormat:@"Operation failed (code 0x%x).", (unsigned)status];
            break;
        }
    }
    NSString *desc = [NSString stringWithFormat:@"Could not %@: %@", fallbackAction, reason];
    return [NSError errorWithDomain:kDUDiskErrorDomain
                               code:(NSInteger)status
                           userInfo:@{NSLocalizedDescriptionKey : desc}];
}

static void DUMountCallback(DADiskRef disk, DADissenterRef dissenter, void *context) {
    (void)disk;
    DUDiskActionCompletion completion = (__bridge_transfer DUDiskActionCompletion)context;
    if (completion) {
        NSError *err = DUErrorFromDissenter(dissenter, @"mount volume");
        dispatch_async(dispatch_get_main_queue(), ^{
            completion(err);
        });
    }
}

static void DUUnmountCallback(DADiskRef disk, DADissenterRef dissenter, void *context) {
    (void)disk;
    DUDiskActionCompletion completion = (__bridge_transfer DUDiskActionCompletion)context;
    if (completion) {
        NSError *err = DUErrorFromDissenter(dissenter, @"unmount disk");
        dispatch_async(dispatch_get_main_queue(), ^{
            completion(err);
        });
    }
}

static void DUEjectCallback(DADiskRef disk, DADissenterRef dissenter, void *context) {
    (void)disk;
    DUDiskActionCompletion completion = (__bridge_transfer DUDiskActionCompletion)context;
    if (completion) {
        NSError *err = DUErrorFromDissenter(dissenter, @"eject disk");
        dispatch_async(dispatch_get_main_queue(), ^{
            completion(err);
        });
    }
}

@interface DUDiskManager () {
    DASessionRef _session;
    BOOL _monitoring;
}
@property (nonatomic, strong) NSMutableDictionary<NSString *, DUDiskItem *> *itemsByBSDName;
@property (nonatomic, copy, readwrite) NSString *bootWholeDiskBSDName;
@property (nonatomic, copy, readwrite) NSArray<DUDiskSection *> *sections;
- (void)handleDiskAppearedOrChanged:(DADiskRef)disk;
- (void)handleDiskDisappeared:(DADiskRef)disk;
@end

static void DUDiskAppearedThunk(DADiskRef disk, void *context) {
    DUDiskManager *mgr = (__bridge DUDiskManager *)context;
    [mgr handleDiskAppearedOrChanged:disk];
}

static void DUDiskChangedThunk(DADiskRef disk, CFArrayRef keys, void *context) {
    (void)keys;
    DUDiskManager *mgr = (__bridge DUDiskManager *)context;
    [mgr handleDiskAppearedOrChanged:disk];
}

static void DUDiskDisappearedThunk(DADiskRef disk, void *context) {
    DUDiskManager *mgr = (__bridge DUDiskManager *)context;
    [mgr handleDiskDisappeared:disk];
}

@implementation DUDiskManager

- (instancetype)init {
    self = [super init];
    if (self) {
        _itemsByBSDName = [NSMutableDictionary dictionary];
        _sections = @[];
        _viewMode = DUDiskViewModeOnlyVolumes;
        _bootWholeDiskBSDName = [self detectBootWholeDisk];
    }
    return self;
}

- (void)dealloc {
    [self stopMonitoring];
}

- (BOOL)isBootDiskKnown {
    return DUIsValidWholeDiskName(self.bootWholeDiskBSDName);
}

- (NSString *)detectBootWholeDisk {
    struct statfs rootfs;
    memset(&rootfs, 0, sizeof(rootfs));
    if (statfs("/", &rootfs) == 0 && rootfs.f_mntfromname[0] != '\0') {
        NSString *from = [NSString stringWithUTF8String:rootfs.f_mntfromname];
        NSString *resolved =
            [DUDiskItem resolveBootWholeDiskFromMountFromName:from
                                                        items:self.itemsByBSDName.allValues];
        if (DUIsValidWholeDiskName(resolved)) {
            return resolved;
        }
    } else {
        NSString *resolved =
            [DUDiskItem resolveBootWholeDiskFromMountFromName:nil
                                                        items:self.itemsByBSDName.allValues];
        if (DUIsValidWholeDiskName(resolved)) {
            return resolved;
        }
    }

    struct stat rootSt;
    if (stat("/", &rootSt) == 0) {
        DIR *dir = opendir("/dev");
        if (dir) {
            struct dirent *ent = NULL;
            while ((ent = readdir(dir)) != NULL) {
                if (strncmp(ent->d_name, "disk", 4) != 0 ||
                    !isdigit((unsigned char)ent->d_name[4])) {
                    continue;
                }
                char path[128];
                snprintf(path, sizeof(path), "/dev/%s", ent->d_name);
                struct stat st;
                if (stat(path, &st) == 0 && S_ISBLK(st.st_mode) && st.st_rdev == rootSt.st_dev) {
                    NSString *bsd = [NSString stringWithUTF8String:ent->d_name];
                    closedir(dir);
                    return [DUDiskItem wholeDiskNameFromBSDName:bsd];
                }
            }
            closedir(dir);
        }
    }
    return @"";
}

- (void)setViewMode:(DUDiskViewMode)viewMode {
    if (_viewMode == viewMode) {
        return;
    }
    _viewMode = viewMode;
    [self rebuildSectionsAndNotify];
}

- (NSArray<DUDiskItem *> *)allItems {
    return [self.itemsByBSDName allValues];
}

- (DUDiskItem *)itemWithBSDName:(NSString *)bsdName {
    if (bsdName.length == 0) {
        return nil;
    }
    return self.itemsByBSDName[bsdName];
}

- (void)startMonitoring {
    if (_monitoring) {
        return;
    }
    self.bootWholeDiskBSDName = [self detectBootWholeDisk];
    _session = DASessionCreate(kCFAllocatorDefault);
    if (!_session) {
        return;
    }
    _monitoring = YES;
    DASessionScheduleWithRunLoop(_session, CFRunLoopGetMain(), kCFRunLoopCommonModes);
    DARegisterDiskAppearedCallback(_session, NULL, DUDiskAppearedThunk, (__bridge void *)self);
    DARegisterDiskDescriptionChangedCallback(_session, NULL, NULL, DUDiskChangedThunk,
                                             (__bridge void *)self);
    DARegisterDiskDisappearedCallback(_session, NULL, DUDiskDisappearedThunk,
                                      (__bridge void *)self);
}

- (void)stopMonitoring {
    if (!_monitoring) {
        return;
    }
    _monitoring = NO;
    if (_session) {
        DAUnregisterCallback(_session, (void *)DUDiskAppearedThunk, (__bridge void *)self);
        DAUnregisterCallback(_session, (void *)DUDiskChangedThunk, (__bridge void *)self);
        DAUnregisterCallback(_session, (void *)DUDiskDisappearedThunk, (__bridge void *)self);
        DASessionUnscheduleFromRunLoop(_session, CFRunLoopGetMain(), kCFRunLoopCommonModes);
        CFRelease(_session);
        _session = NULL;
    }
}

- (void)refreshNow {
    if (!_session) {
        [self startMonitoring];
        return;
    }
    self.bootWholeDiskBSDName = [self detectBootWholeDisk];
    NSArray<NSString *> *names = [self.itemsByBSDName.allKeys copy];
    for (NSString *bsd in names) {
        DADiskRef disk = DADiskCreateFromBSDName(kCFAllocatorDefault, _session, bsd.UTF8String);
        if (disk) {
            [self updateItemFromDisk:disk];
            CFRelease(disk);
        }
    }
    [self rebuildSectionsAndNotify];
}

- (void)updateItemFromDisk:(DADiskRef)disk {
    if (!disk) {
        return;
    }
    const char *rawBSD = DADiskGetBSDName(disk);
    if (!rawBSD || rawBSD[0] == '\0') {
        return;
    }
    NSString *bsdName = [NSString stringWithUTF8String:rawBSD];
    CFDictionaryRef desc = DADiskCopyDescription(disk);
    if (!desc) {
        return;
    }

    DUDiskItem *item = self.itemsByBSDName[bsdName] ?: [[DUDiskItem alloc] init];
    item.bsdName = bsdName;
    item.wholeDiskBSDName = [DUDiskItem wholeDiskNameFromBSDName:bsdName];
    item.volumeName = DUStringFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionVolumeNameKey));
    item.mediaName = DUStringFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionMediaNameKey));
    item.deviceModel = DUStringFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionDeviceModelKey));
    item.deviceVendor =
        DUStringFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionDeviceVendorKey));
    item.volumeKind = DUStringFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionVolumeKindKey));
    item.volumeType = DUStringFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionVolumeTypeKey));
    item.mediaContent =
        DUStringFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionMediaContentKey));
    item.mountPath = DUStringFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionVolumePathKey));
    item.deviceProtocol =
        DUStringFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionDeviceProtocolKey));
    item.busName = DUStringFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionBusNameKey));
    item.volumeUUID = DUStringFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionVolumeUUIDKey));
    item.mediaUUID = DUStringFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionMediaUUIDKey));
    item.devicePath = DUStringFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionDevicePathKey));
    item.mediaPath = DUStringFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionMediaPathKey));

    item.isWhole = DUBoolFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionMediaWholeKey), NO);
    item.isLeaf = DUBoolFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionMediaLeafKey), NO);
    item.isInternal =
        DUBoolFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionDeviceInternalKey), YES);
    item.isRemovable =
        DUBoolFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionMediaRemovableKey), NO);
    item.isEjectable =
        DUBoolFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionMediaEjectableKey), NO);
    item.isWritable =
        DUBoolFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionMediaWritableKey), YES);
    item.isMountable =
        DUBoolFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionVolumeMountableKey), NO);
    item.isNetwork =
        DUBoolFromCF(CFDictionaryGetValue(desc, kDADiskDescriptionVolumeNetworkKey), NO);
    item.mediaSizeBytes =
        DUUInt64FromCF(CFDictionaryGetValue(desc, kDADiskDescriptionMediaSizeKey));
    item.blockSizeBytes =
        DUUInt64FromCF(CFDictionaryGetValue(desc, kDADiskDescriptionMediaBlockSizeKey));

    NSString *proto = item.deviceProtocol ?: @"";
    NSString *model = item.deviceModel ?: @"";
    item.isDiskImage = (
        [proto rangeOfString:@"Disk Image" options:NSCaseInsensitiveSearch].location !=
            NSNotFound ||
        [model rangeOfString:@"Disk Image" options:NSCaseInsensitiveSearch].location != NSNotFound);

    item.isMounted = (item.mountPath.length > 0);
    item.isBootVolume = (item.isMounted && [item.mountPath isEqualToString:@"/"]);
    item.isOnBootDisk = (self.bootWholeDiskBSDName.length > 0 &&
                         [item.wholeDiskBSDName isEqualToString:self.bootWholeDiskBSDName]);

    item.capacityBytes = item.mediaSizeBytes;
    item.usedBytes = 0;
    item.availableBytes = 0;
    item.freeBytes = 0;

    if (item.isMounted) {
        struct statfs sfs;
        memset(&sfs, 0, sizeof(sfs));
        if (statfs(item.mountPath.fileSystemRepresentation, &sfs) == 0 && sfs.f_bsize > 0) {
            uint64_t bsize = (uint64_t)sfs.f_bsize;
            uint64_t total = (uint64_t)sfs.f_blocks * bsize;
            uint64_t avail = (uint64_t)sfs.f_bavail * bsize;
            uint64_t bfree = (uint64_t)sfs.f_bfree * bsize;
            item.capacityBytes = total;
            item.availableBytes = avail;
            item.freeBytes = bfree;
            item.usedBytes = (total >= bfree) ? (total - bfree) : 0;
        }
    }

    CFRelease(desc);
    self.itemsByBSDName[bsdName] = item;
}

- (void)handleDiskAppearedOrChanged:(DADiskRef)disk {
    [self updateItemFromDisk:disk];
    self.bootWholeDiskBSDName = [self detectBootWholeDisk];
    [self rebuildSectionsAndNotify];
}

- (void)handleDiskDisappeared:(DADiskRef)disk {
    if (!disk) {
        return;
    }
    const char *rawBSD = DADiskGetBSDName(disk);
    if (!rawBSD || rawBSD[0] == '\0') {
        return;
    }
    NSString *bsdName = [NSString stringWithUTF8String:rawBSD];
    [self.itemsByBSDName removeObjectForKey:bsdName];
    self.bootWholeDiskBSDName = [self detectBootWholeDisk];
    [self rebuildSectionsAndNotify];
}

- (void)rebuildSectionsAndNotify {
    self.bootWholeDiskBSDName =
        [DUDiskItem resolveBootWholeDiskFromMountFromName:self.bootWholeDiskBSDName
                                                    items:self.itemsByBSDName.allValues];
    self.sections = [DUDiskItem buildSidebarSectionsFromItems:self.itemsByBSDName.allValues
                                                     viewMode:self.viewMode
                                                bootWholeDisk:self.bootWholeDiskBSDName];
    [self.delegate diskManagerDidUpdateDisks:self];
}

- (BOOL)canMountItem:(DUDiskItem *)item {
    if (!item || item.isMounted) {
        return NO;
    }
    if (item.isMountable || item.volumeKind.length > 0) {
        return YES;
    }
    return NO;
}

- (BOOL)canUnmountItem:(DUDiskItem *)item {
    if (!item || ![self isBootDiskKnown]) {
        return NO;
    }
    if (item.isBootVolume) {
        return NO;
    }
    if (item.isWhole) {
        if (item.isOnBootDisk) {
            return NO;
        }
        if (item.isMounted) {
            return YES;
        }
        for (DUDiskItem *other in self.itemsByBSDName.allValues) {
            if (!other.isWhole && [other.wholeDiskBSDName isEqualToString:item.bsdName] &&
                other.isMounted) {
                return YES;
            }
        }
        return NO;
    }
    return item.isMounted;
}

- (BOOL)canEjectItem:(DUDiskItem *)item {
    if (!item || ![self isBootDiskKnown] || item.isOnBootDisk) {
        return NO;
    }
    if (item.isEjectable) {
        return YES;
    }
    DUDiskItem *whole = self.itemsByBSDName[item.wholeDiskBSDName];
    return (whole != nil && whole.isEjectable && !whole.isOnBootDisk);
}

- (void)mountItem:(DUDiskItem *)item completion:(void (^)(NSError *error))completion {
    if (!item || !_session) {
        if (completion) {
            completion([NSError
                errorWithDomain:kDUDiskErrorDomain
                           code:kDAReturnBadArgument
                       userInfo:@{NSLocalizedDescriptionKey : @"No disk selected."}]);
        }
        return;
    }
    DADiskRef disk =
        DADiskCreateFromBSDName(kCFAllocatorDefault, _session, item.bsdName.UTF8String);
    if (!disk) {
        if (completion) {
            completion([NSError
                errorWithDomain:kDUDiskErrorDomain
                           code:kDAReturnNotFound
                       userInfo:@{
                           NSLocalizedDescriptionKey : @"Selected disk is no longer present."
                       }]);
        }
        return;
    }
    DUDiskActionCompletion copied = completion ? [completion copy] : nil;
    DADiskMount(disk, NULL, kDADiskMountOptionDefault, DUMountCallback,
                copied ? (__bridge_retained void *)copied : NULL);
    CFRelease(disk);
}

- (void)unmountItem:(DUDiskItem *)item completion:(void (^)(NSError *error))completion {
    if (!item) {
        if (completion) {
            completion([NSError
                errorWithDomain:kDUDiskErrorDomain
                           code:kDAReturnBadArgument
                       userInfo:@{NSLocalizedDescriptionKey : @"No disk selected."}]);
        }
        return;
    }
    if (![self isBootDiskKnown]) {
        if (completion) {
            completion([NSError
                errorWithDomain:kDUDiskErrorDomain
                           code:kDAReturnBusy
                       userInfo:@{
                           NSLocalizedDescriptionKey :
                               @"Cannot unmount while the startup disk cannot be identified."
                       }]);
        }
        return;
    }
    if (item.isBootVolume || (item.isWhole && item.isOnBootDisk)) {
        if (completion) {
            completion([NSError
                errorWithDomain:kDUDiskErrorDomain
                           code:kDAReturnBusy
                       userInfo:@{
                           NSLocalizedDescriptionKey :
                               @"The startup disk cannot be unmounted while the system is running."
                       }]);
        }
        return;
    }
    if (!_session) {
        if (completion) {
            completion([NSError
                errorWithDomain:kDUDiskErrorDomain
                           code:kDAReturnBadArgument
                       userInfo:@{NSLocalizedDescriptionKey : @"Disk Arbitration unavailable."}]);
        }
        return;
    }
    DADiskRef disk =
        DADiskCreateFromBSDName(kCFAllocatorDefault, _session, item.bsdName.UTF8String);
    if (!disk) {
        if (completion) {
            completion([NSError
                errorWithDomain:kDUDiskErrorDomain
                           code:kDAReturnNotFound
                       userInfo:@{
                           NSLocalizedDescriptionKey : @"Selected disk is no longer present."
                       }]);
        }
        return;
    }
    DADiskUnmountOptions opts =
        item.isWhole ? kDADiskUnmountOptionWhole : kDADiskUnmountOptionDefault;
    DUDiskActionCompletion copied = completion ? [completion copy] : nil;
    DADiskUnmount(disk, opts, DUUnmountCallback, copied ? (__bridge_retained void *)copied : NULL);
    CFRelease(disk);
}

- (void)ejectItem:(DUDiskItem *)item completion:(void (^)(NSError *error))completion {
    if (!item) {
        if (completion) {
            completion([NSError
                errorWithDomain:kDUDiskErrorDomain
                           code:kDAReturnBadArgument
                       userInfo:@{NSLocalizedDescriptionKey : @"No disk selected."}]);
        }
        return;
    }
    if (![self isBootDiskKnown]) {
        if (completion) {
            completion([NSError
                errorWithDomain:kDUDiskErrorDomain
                           code:kDAReturnBusy
                       userInfo:@{
                           NSLocalizedDescriptionKey :
                               @"Cannot eject while the startup disk cannot be identified."
                       }]);
        }
        return;
    }
    if (item.isOnBootDisk) {
        if (completion) {
            completion([NSError
                errorWithDomain:kDUDiskErrorDomain
                           code:kDAReturnBusy
                       userInfo:@{
                           NSLocalizedDescriptionKey :
                               @"The startup disk cannot be ejected while the system is running."
                       }]);
        }
        return;
    }
    if (!_session) {
        if (completion) {
            completion([NSError
                errorWithDomain:kDUDiskErrorDomain
                           code:kDAReturnBadArgument
                       userInfo:@{NSLocalizedDescriptionKey : @"Disk Arbitration unavailable."}]);
        }
        return;
    }
    NSString *targetBSD = item.wholeDiskBSDName.length > 0 ? item.wholeDiskBSDName : item.bsdName;
    DADiskRef disk = DADiskCreateFromBSDName(kCFAllocatorDefault, _session, targetBSD.UTF8String);
    if (!disk) {
        if (completion) {
            completion([NSError
                errorWithDomain:kDUDiskErrorDomain
                           code:kDAReturnNotFound
                       userInfo:@{
                           NSLocalizedDescriptionKey : @"Selected disk is no longer present."
                       }]);
        }
        return;
    }
    DUDiskActionCompletion copied = completion ? [completion copy] : nil;
    DADiskEject(disk, kDADiskEjectOptionDefault, DUEjectCallback,
                copied ? (__bridge_retained void *)copied : NULL);
    CFRelease(disk);
}

@end
