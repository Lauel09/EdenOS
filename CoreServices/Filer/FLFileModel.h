// SPDX-License-Identifier: GPL-3.0-only
// Additional permission: LICENSES/EdenOS-app-exception.txt
// FLFileModel.h -- File-management data model, directory enumeration, sorting & volume discovery.

#import <Foundation/Foundation.h>

typedef NS_ENUM(NSInteger, FLSortKey) {
    FLSortKeyName = 0,
    FLSortKeyDateModified = 1,
    FLSortKeySize = 2,
    FLSortKeyKind = 3,
};

typedef NS_ENUM(NSInteger, FLSidebarSection) {
    FLSidebarSectionFavorites = 0,
    FLSidebarSectionLocations = 1,
};

typedef NS_ENUM(NSInteger, FLIconCategory) {
    FLIconCategoryFolder = 0,
    FLIconCategoryApplication,
    FLIconCategoryDiskImage,
    FLIconCategoryPackage,
    FLIconCategoryArchive,
    FLIconCategoryText,
    FLIconCategoryDocument,
    FLIconCategoryExecutable,
    FLIconCategoryVolume,
    FLIconCategoryTrash,
};

@interface FLFileItem : NSObject

@property (nonatomic, copy) NSString *path;
@property (nonatomic, copy) NSString *name;
@property (nonatomic, copy) NSString *kind;
@property (nonatomic, copy) NSString *symbolName;
@property (nonatomic, assign) FLIconCategory iconCategory;
@property (nonatomic, assign) unsigned long long sizeBytes;
@property (nonatomic, assign) BOOL isDirectory;
@property (nonatomic, assign) BOOL isPackage;
@property (nonatomic, assign) BOOL isApplication;
@property (nonatomic, assign) BOOL isDiskImage;
@property (nonatomic, assign) BOOL isInstallerPackage;
@property (nonatomic, assign) BOOL isHidden;
@property (nonatomic, strong) NSDate *modifiedDate;
@property (nonatomic, strong) NSDate *createdDate;
@property (nonatomic, assign) unsigned long posixPermissions;
@property (nonatomic, copy) NSString *ownerName;
@property (nonatomic, copy) NSString *groupName;

+ (nullable instancetype)itemWithPath:(NSString *)path;
- (NSString *)formattedSize;
- (NSString *)formattedModifiedDate;
- (NSString *)formattedCreatedDate;
- (NSString *)formattedPermissions;

@end

@interface FLSidebarItem : NSObject

@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSString *path;
@property (nonatomic, copy) NSString *symbolName;
@property (nonatomic, assign) FLSidebarSection section;
@property (nonatomic, assign) BOOL isEjectable;
@property (nonatomic, assign) BOOL isTrash;

+ (instancetype)itemWithTitle:(NSString *)title
                         path:(NSString *)path
                   symbolName:(NSString *)symbolName
                      section:(FLSidebarSection)section
                  isEjectable:(BOOL)isEjectable
                      isTrash:(BOOL)isTrash;

@end

@interface FLFileModel : NSObject

+ (NSString *)homeDirectory;
+ (NSString *)trashDirectory;
+ (NSString *)displayTitleForPath:(NSString *)path;

+ (NSArray<FLSidebarItem *> *)favoriteSidebarItems;
+ (NSArray<FLSidebarItem *> *)locationSidebarItems;

+ (NSArray<FLFileItem *> *)contentsOfDirectoryAtPath:(NSString *)dirPath
                                         showHidden:(BOOL)showHidden
                                              error:(NSError * _Nullable * _Nullable)error;

+ (NSArray<FLFileItem *> *)filterItems:(NSArray<FLFileItem *> *)items
                             withQuery:(nullable NSString *)query;

+ (NSArray<FLFileItem *> *)sortItems:(NSArray<FLFileItem *> *)items
                               byKey:(FLSortKey)key
                           ascending:(BOOL)ascending;

+ (NSString *)formatByteCount:(unsigned long long)bytes;
+ (NSString *)formatPermissions:(unsigned long)mode isDirectory:(BOOL)isDir;
+ (NSString *)freeSpaceStringForPath:(NSString *)path;

@end
