/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>

typedef NS_ENUM(NSInteger, DUDiskSectionKind) {
    DUDiskSectionInternal = 0,
    DUDiskSectionExternal = 1,
    DUDiskSectionDiskImages = 2,
};

typedef NS_ENUM(NSInteger, DUDiskViewMode) {
    DUDiskViewModeOnlyVolumes = 0,
    DUDiskViewModeAllDevices = 1,
};

@interface DUDiskItem : NSObject

@property (nonatomic, copy) NSString *bsdName;
@property (nonatomic, copy) NSString *wholeDiskBSDName;
@property (nonatomic, copy) NSString *volumeName;
@property (nonatomic, copy) NSString *mediaName;
@property (nonatomic, copy) NSString *deviceModel;
@property (nonatomic, copy) NSString *deviceVendor;
@property (nonatomic, copy) NSString *volumeKind;
@property (nonatomic, copy) NSString *volumeType;
@property (nonatomic, copy) NSString *mediaContent;
@property (nonatomic, copy) NSString *parentPartitionScheme;
@property (nonatomic, copy) NSString *mountPath;
@property (nonatomic, copy) NSString *deviceProtocol;
@property (nonatomic, copy) NSString *busName;
@property (nonatomic, copy) NSString *volumeUUID;
@property (nonatomic, copy) NSString *mediaUUID;
@property (nonatomic, copy) NSString *devicePath;
@property (nonatomic, copy) NSString *mediaPath;

@property (nonatomic, assign) BOOL isWhole;
@property (nonatomic, assign) BOOL isLeaf;
@property (nonatomic, assign) BOOL isInternal;
@property (nonatomic, assign) BOOL isRemovable;
@property (nonatomic, assign) BOOL isEjectable;
@property (nonatomic, assign) BOOL isWritable;
@property (nonatomic, assign) BOOL isMountable;
@property (nonatomic, assign) BOOL isMounted;
@property (nonatomic, assign) BOOL isNetwork;
@property (nonatomic, assign) BOOL isDiskImage;
@property (nonatomic, assign) BOOL isBootVolume;
@property (nonatomic, assign) BOOL isOnBootDisk;

@property (nonatomic, assign) uint64_t mediaSizeBytes;
@property (nonatomic, assign) uint64_t blockSizeBytes;
@property (nonatomic, assign) uint64_t capacityBytes;
@property (nonatomic, assign) uint64_t usedBytes;
@property (nonatomic, assign) uint64_t availableBytes;
@property (nonatomic, assign) uint64_t freeBytes;
@property (nonatomic, assign) uint64_t otherVolumesBytes;
@property (nonatomic, assign) NSUInteger volumeCountOnDisk;

@property (nonatomic, copy) NSArray<DUDiskItem *> *children;

@property (nonatomic, readonly) NSString *displayName;
@property (nonatomic, readonly) NSString *subtitleText;
@property (nonatomic, readonly) NSString *subtitleLine1;
@property (nonatomic, readonly) NSString *subtitleLine2;
@property (nonatomic, readonly) NSString *capacityBoxCaption;
@property (nonatomic, readonly) NSString *locationDescription;
@property (nonatomic, readonly) NSString *connectionDescription;
@property (nonatomic, readonly) NSString *partitionMapDescription;
@property (nonatomic, readonly) BOOL hasUsageStats;

+ (NSString *)wholeDiskNameFromBSDName:(NSString *)bsdName;
+ (NSString *)partitionMapNameForMediaContent:(NSString *)mediaContent;
+ (NSString *)resolveBootWholeDiskFromMountFromName:(NSString *)mntFromName
                                              items:(NSArray<DUDiskItem *> *)items;
+ (NSString *)formatByteCount:(uint64_t)bytes;
+ (DUDiskSectionKind)sectionKindForItem:(DUDiskItem *)item;
+ (NSArray *)buildSidebarSectionsFromItems:(NSArray<DUDiskItem *> *)items
                                  viewMode:(DUDiskViewMode)viewMode
                             bootWholeDisk:(NSString *)bootWholeDisk;

- (NSArray<NSDictionary<NSString *, NSString *> *> *)infoPropertyRows;

@end

@interface DUDiskSection : NSObject

@property (nonatomic, assign) DUDiskSectionKind kind;
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSArray<DUDiskItem *> *items;

+ (instancetype)sectionWithKind:(DUDiskSectionKind)kind
                          title:(NSString *)title
                          items:(NSArray<DUDiskItem *> *)items;

@end

@class DUDiskManager;

@protocol DUDiskManagerDelegate <NSObject>
- (void)diskManagerDidUpdateDisks:(DUDiskManager *)manager;
@end

@interface DUDiskManager : NSObject

@property (nonatomic, weak) id<DUDiskManagerDelegate> delegate;
@property (nonatomic, assign) DUDiskViewMode viewMode;
@property (nonatomic, readonly, copy) NSString *bootWholeDiskBSDName;
@property (nonatomic, readonly) BOOL isBootDiskKnown;
@property (nonatomic, readonly, copy) NSArray<DUDiskSection *> *sections;
@property (nonatomic, readonly, copy) NSArray<DUDiskItem *> *allItems;

- (void)startMonitoring;
- (void)stopMonitoring;
- (void)refreshNow;

- (DUDiskItem *)itemWithBSDName:(NSString *)bsdName;

- (BOOL)canMountItem:(DUDiskItem *)item;
- (BOOL)canUnmountItem:(DUDiskItem *)item;
- (BOOL)canEjectItem:(DUDiskItem *)item;

- (void)mountItem:(DUDiskItem *)item completion:(void (^)(NSError *error))completion;
- (void)unmountItem:(DUDiskItem *)item completion:(void (^)(NSError *error))completion;
- (void)ejectItem:(DUDiskItem *)item completion:(void (^)(NSError *error))completion;

@end
