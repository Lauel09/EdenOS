/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>
#import <stdio.h>
#import <stdlib.h>

#import "../../../../Applications/DiskUtility/DUDiskModel.h"
#import "../../../../Applications/DiskUtility/DULayoutMetrics.h"

@interface DUDiskManager (DUTesting)
@property (nonatomic, strong) NSMutableDictionary<NSString *, DUDiskItem *> *itemsByBSDName;
@property (nonatomic, copy) NSString *bootWholeDiskBSDName;
- (void)rebuildSectionsAndNotify;
@end

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (cond) {                                                                                \
            g_pass++;                                                                              \
        } else {                                                                                   \
            g_fail++;                                                                              \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));                      \
        }                                                                                          \
    } while (0)

static DUDiskItem *makeDisk(NSString *bsd, BOOL isWhole, BOOL isInternal, BOOL isMounted,
                            BOOL isMountable, NSString *volumeName, NSString *mountPath,
                            NSString *mediaContent) {
    DUDiskItem *d = [[DUDiskItem alloc] init];
    d.bsdName = bsd;
    d.wholeDiskBSDName = [DUDiskItem wholeDiskNameFromBSDName:bsd];
    d.isWhole = isWhole;
    d.isLeaf = !isWhole;
    d.isInternal = isInternal;
    d.isMounted = isMounted;
    d.isMountable = isMountable;
    d.isWritable = YES;
    d.volumeName = volumeName;
    d.mediaName = isWhole ? @"VirtIO Block Media" : (volumeName ?: @"Partition");
    d.mountPath = mountPath;
    d.mediaContent = mediaContent;
    d.mediaSizeBytes = 10ULL * 1000ULL * 1000ULL * 1000ULL;
    d.blockSizeBytes = 512;
    return d;
}

static void testWholeDiskParsing(void) {
    CHECK([[DUDiskItem wholeDiskNameFromBSDName:@"disk0"] isEqualToString:@"disk0"],
          "whole disk stays disk0");
    CHECK([[DUDiskItem wholeDiskNameFromBSDName:@"disk0s2"] isEqualToString:@"disk0"],
          "disk0s2 -> disk0");
    CHECK([[DUDiskItem wholeDiskNameFromBSDName:@"/dev/rdisk12s3"] isEqualToString:@"disk12"],
          "/dev/rdisk12s3 -> disk12");
    CHECK([[DUDiskItem wholeDiskNameFromBSDName:@"/dev/disk3s1s1"] isEqualToString:@"disk3"],
          "/dev/disk3s1s1 -> disk3");
    CHECK([[DUDiskItem wholeDiskNameFromBSDName:@""] isEqualToString:@""],
          "empty bsd name returns empty string");
    CHECK([[DUDiskItem wholeDiskNameFromBSDName:nil] isEqualToString:@""],
          "nil bsd name returns empty string");
}

static void testSectionClassification(void) {
    DUDiskItem *internal = makeDisk(@"disk0", YES, YES, NO, NO, nil, nil, @"GUID_partition_scheme");
    CHECK([DUDiskItem sectionKindForItem:internal] == DUDiskSectionInternal,
          "internal whole disk -> Internal");

    DUDiskItem *external = makeDisk(@"disk1", YES, NO, NO, NO, nil, nil, @"FDisk_partition_scheme");
    external.isRemovable = YES;
    external.isEjectable = YES;
    CHECK([DUDiskItem sectionKindForItem:external] == DUDiskSectionExternal,
          "external disk -> External");

    DUDiskItem *dmg = makeDisk(@"disk2", YES, NO, NO, NO, nil, nil, @"GUID_partition_scheme");
    dmg.isDiskImage = YES;
    CHECK([DUDiskItem sectionKindForItem:dmg] == DUDiskSectionDiskImages,
          "disk image -> Disk Images");
}

static void testSidebarOnlyVolumes(void) {
    DUDiskItem *d0 = makeDisk(@"disk0", YES, YES, NO, NO, nil, nil, @"GUID_partition_scheme");
    DUDiskItem *d0s1 = makeDisk(@"disk0s1", NO, YES, NO, YES, @"EFI", nil, @"EFI");
    DUDiskItem *d0s2 = makeDisk(@"disk0s2", NO, YES, YES, YES, @"EdenOS", @"/", @"Apple_HFS");
    DUDiskItem *d1 =
        makeDisk(@"disk1", YES, NO, YES, YES, @"SCRATCH", @"/Volumes/SCRATCH", @"DOS_FAT_16");
    d1.isRemovable = YES;
    d1.isEjectable = YES;
    DUDiskItem *d2 = makeDisk(@"disk2", YES, NO, NO, NO, nil, nil, @"GUID_partition_scheme");
    DUDiskItem *d2s1 = makeDisk(@"disk2s1", NO, NO, NO, YES, @"BACKUP", nil, @"Apple_HFS");

    NSArray *sections = [DUDiskItem buildSidebarSectionsFromItems:@[ d0, d0s1, d0s2, d1, d2, d2s1 ]
                                                         viewMode:DUDiskViewModeOnlyVolumes
                                                    bootWholeDisk:@"disk0"];
    CHECK([sections count] == 2, "OnlyVolumes produces Internal and External sections");

    DUDiskSection *internal = sections[0];
    CHECK(internal.kind == DUDiskSectionInternal, "first section is Internal");
    CHECK([internal.items count] == 1, "unmounted EFI hidden; only EdenOS shown in Internal");
    CHECK([internal.items[0].bsdName isEqualToString:@"disk0s2"], "disk0s2 shown in Internal");
    CHECK(internal.items[0].isBootVolume, "disk0s2 marked isBootVolume");
    CHECK(internal.items[0].isOnBootDisk, "disk0s2 marked isOnBootDisk");
    CHECK(d0.isOnBootDisk && d0s1.isOnBootDisk,
          "whole boot disk & sibling partition marked isOnBootDisk");

    DUDiskSection *external = sections[1];
    CHECK(external.kind == DUDiskSectionExternal, "second section is External");
    CHECK([external.items count] == 2,
          "superfloppy mounted whole disk + unmounted mountable volume shown");
    CHECK(!d1.isOnBootDisk && !d2s1.isOnBootDisk, "non-boot disks not marked isOnBootDisk");
}

static void testSidebarAllDevices(void) {
    DUDiskItem *d0 = makeDisk(@"disk0", YES, YES, NO, NO, nil, nil, @"GUID_partition_scheme");
    DUDiskItem *d0s1 = makeDisk(@"disk0s1", NO, YES, NO, YES, @"EFI", nil, @"EFI");
    DUDiskItem *d0s2 = makeDisk(@"disk0s2", NO, YES, YES, YES, @"EdenOS", @"/", @"Apple_HFS");
    DUDiskItem *d1 =
        makeDisk(@"disk1", YES, NO, YES, YES, @"SCRATCH", @"/Volumes/SCRATCH", @"DOS_FAT_16");

    NSArray *sections = [DUDiskItem buildSidebarSectionsFromItems:@[ d0s2, d0, d0s1, d1 ]
                                                         viewMode:DUDiskViewModeAllDevices
                                                    bootWholeDisk:@"disk0"];
    CHECK([sections count] == 2, "AllDevices produces Internal and External sections");

    DUDiskSection *internal = sections[0];
    CHECK([internal.items count] == 1, "Internal has 1 whole disk root");
    DUDiskItem *root0 = internal.items[0];
    CHECK([root0.bsdName isEqualToString:@"disk0"], "root is disk0");
    CHECK([root0.children count] == 2, "disk0 has 2 partition children");
    CHECK([root0.children[0].bsdName isEqualToString:@"disk0s1"], "child 0 sorted disk0s1");
    CHECK([root0.children[1].bsdName isEqualToString:@"disk0s2"], "child 1 sorted disk0s2");

    /* Fallback when statfs("/") reports synthetic root_device instead of /dev/disk0s2 */
    (void)[DUDiskItem buildSidebarSectionsFromItems:@[ d0s2, d0, d0s1, d1 ]
                                           viewMode:DUDiskViewModeAllDevices
                                      bootWholeDisk:@"root_device"];
    CHECK(d0.isOnBootDisk && d0s1.isOnBootDisk && d0s2.isOnBootDisk,
          "boot whole-disk fallback marks whole disk and all slices");
    CHECK(!d1.isOnBootDisk, "boot whole-disk fallback leaves non-boot disk unmarked");
}

static void testInfoRowsAndFormatting(void) {
    DUDiskItem *d =
        makeDisk(@"disk1s1", NO, NO, YES, YES, @"SCRATCH", @"/Volumes/SCRATCH", @"DOS_FAT_16");
    d.volumeType = @"MS-DOS (FAT16)";
    d.capacityBytes = 64ULL * 1024ULL * 1024ULL;
    d.usedBytes = 4ULL * 1024ULL * 1024ULL;
    d.availableBytes = 60ULL * 1024ULL * 1024ULL;

    CHECK(d.hasUsageStats, "mounted item with capacity has usage stats");
    NSString *fmtZero = [DUDiskItem formatByteCount:0];
    CHECK([fmtZero length] > 0, "formatByteCount(0) non-empty");
    NSString *fmt64M = [DUDiskItem formatByteCount:d.capacityBytes];
    CHECK([fmt64M length] > 0, "formatByteCount(64MiB) non-empty");

    NSArray<NSDictionary<NSString *, NSString *> *> *rows = [d infoPropertyRows];
    CHECK([rows count] >= 12, "infoPropertyRows includes core disk/volume properties");
}

static void testPartitionMapDescription(void) {
    DUDiskItem *gptWhole = makeDisk(@"disk0", YES, YES, NO, NO, nil, nil, @"GUID_partition_scheme");
    DUDiskItem *hfsPart = makeDisk(@"disk0s2", NO, YES, YES, YES, @"EdenOS", @"/", @"Apple_HFS");
    DUDiskItem *mbrWhole = makeDisk(@"disk1", YES, NO, NO, NO, nil, nil, @"FDisk_partition_scheme");
    DUDiskItem *fatPart =
        makeDisk(@"disk1s1", NO, NO, YES, YES, @"DATA", @"/Volumes/DATA", @"DOS_FAT_32");
    DUDiskItem *superfloppy =
        makeDisk(@"disk2", YES, NO, YES, YES, @"SCRATCH", @"/Volumes/SCRATCH", @"Apple_HFS");
    DUDiskItem *orphanPart =
        makeDisk(@"disk3s1", NO, NO, YES, YES, @"ORPHAN", @"/Volumes/ORPHAN", @"Apple_HFS");

    (void)[DUDiskItem buildSidebarSectionsFromItems:@[
        gptWhole, hfsPart, mbrWhole, fatPart, superfloppy, orphanPart
    ]
                                           viewMode:DUDiskViewModeAllDevices
                                      bootWholeDisk:@"disk0"];

    CHECK([gptWhole.partitionMapDescription isEqualToString:@"GUID Partition Map"],
          "GPT whole disk reports GUID Partition Map");
    CHECK([hfsPart.partitionMapDescription isEqualToString:@"GUID Partition Map"],
          "HFS partition inherits parent GPT scheme instead of Apple_HFS");
    CHECK(![hfsPart.partitionMapDescription isEqualToString:@"Apple_HFS"],
          "partition map never shows partition's own Apple_HFS type");
    CHECK([mbrWhole.partitionMapDescription isEqualToString:@"Master Boot Record"],
          "MBR whole disk reports Master Boot Record");
    CHECK([fatPart.partitionMapDescription isEqualToString:@"Master Boot Record"],
          "FAT partition inherits parent MBR scheme instead of DOS_FAT_32");
    CHECK([superfloppy.partitionMapDescription isEqualToString:@"Not Applicable"],
          "unpartitioned superfloppy with Apple_HFS reports Not Applicable");
    CHECK([orphanPart.partitionMapDescription isEqualToString:@"Not Applicable"],
          "orphan partition without whole-disk scheme reports Not Applicable");
}

static void testBootDiskDetectionAndFailClosed(void) {
    DUDiskItem *d0 = makeDisk(@"disk0", YES, YES, NO, NO, nil, nil, @"GUID_partition_scheme");
    DUDiskItem *d0s2 = makeDisk(@"disk0s2", NO, YES, YES, YES, @"EdenOS", @"/", @"Apple_HFS");
    DUDiskItem *d1 =
        makeDisk(@"disk1", YES, NO, YES, YES, @"SCRATCH", @"/Volumes/SCRATCH", @"Apple_HFS");
    d1.isRemovable = YES;
    d1.isEjectable = YES;

    /* root_device resolves to disk0 via the item mounted at / */
    NSString *resolved = [DUDiskItem resolveBootWholeDiskFromMountFromName:@"root_device"
                                                                     items:@[ d0, d0s2, d1 ]];
    CHECK([resolved isEqualToString:@"disk0"], "root_device resolves to disk0 via / item");

    /* Unknown boot disk when root_device has no item mounted at / */
    NSString *unknown = [DUDiskItem resolveBootWholeDiskFromMountFromName:@"root_device"
                                                                    items:@[ d0, d1 ]];
    CHECK([unknown isEqualToString:@""], "root_device without / item yields empty boot disk");

    DUDiskManager *mgr = [[DUDiskManager alloc] init];
    [mgr.itemsByBSDName removeAllObjects];
    mgr.itemsByBSDName[@"disk1"] = d1;
    mgr.bootWholeDiskBSDName = @"root_device";
    [mgr rebuildSectionsAndNotify];

    CHECK(!mgr.isBootDiskKnown, "manager marks boot disk unknown when root cannot be resolved");
    CHECK(![mgr canUnmountItem:d1],
          "Unmount disabled for non-boot disk while boot disk is unknown");
    CHECK(![mgr canEjectItem:d1], "Eject disabled for ejectable disk while boot disk is unknown");

    __block NSError *unmountErr = nil;
    [mgr unmountItem:d1
          completion:^(NSError *error) {
              unmountErr = error;
          }];
    CHECK(unmountErr != nil, "unmountItem fails closed when boot disk is unknown");

    __block NSError *ejectErr = nil;
    [mgr ejectItem:d1
        completion:^(NSError *error) {
            ejectErr = error;
        }];
    CHECK(ejectErr != nil, "ejectItem fails closed when boot disk is unknown");

    /* Once the / item appears, root_device resolves to disk0 and non-boot d1 becomes enabled */
    mgr.itemsByBSDName[@"disk0"] = d0;
    mgr.itemsByBSDName[@"disk0s2"] = d0s2;
    mgr.bootWholeDiskBSDName = @"root_device";
    [mgr rebuildSectionsAndNotify];

    CHECK(mgr.isBootDiskKnown, "boot disk becomes known once / item resolves root_device");
    CHECK([mgr.bootWholeDiskBSDName isEqualToString:@"disk0"],
          "manager resolves bootWholeDiskBSDName to disk0");
    CHECK(![mgr canUnmountItem:d0], "boot whole disk cannot be unmounted");
    CHECK(![mgr canUnmountItem:d0s2], "boot root volume cannot be unmounted");
    CHECK(![mgr canEjectItem:d0], "boot whole disk cannot be ejected");
    CHECK([mgr canUnmountItem:d1], "mounted non-boot disk can be unmounted once boot disk known");
    CHECK([mgr canEjectItem:d1], "ejectable non-boot disk can be ejected once boot disk known");
}

static void testLayoutMetricsInvariants(void) {
    CHECK(kDUMainWindowDefaultWidth >= kDUMainWindowMinWidth, "window default width >= min");
    CHECK(kDUMainWindowDefaultHeight >= kDUMainWindowMinHeight, "window default height >= min");
    CHECK(kDUSidebarMinWidth < kDUSidebarDefaultWidth &&
              kDUSidebarDefaultWidth < kDUSidebarMaxWidth,
          "sidebar min < default < max");
    CHECK(kDUSidebarMinWidth + kDUDetailMinWidth <= kDUMainWindowMinWidth,
          "sidebar min + detail min fits min window width");
    CHECK(kDUInfoPanelWidth >= kDUInfoPanelMinWidth && kDUInfoPanelHeight >= kDUInfoPanelMinHeight,
          "info panel default >= min");
}

int main(void) {
    @autoreleasepool {
        testWholeDiskParsing();
        testSectionClassification();
        testSidebarOnlyVolumes();
        testSidebarAllDevices();
        testInfoRowsAndFormatting();
        testPartitionMapDescription();
        testBootDiskDetectionAndFailClosed();
        testLayoutMetricsInvariants();
    }

    printf("du_model_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
