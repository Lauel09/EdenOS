// SPDX-License-Identifier: GPL-3.0-only
// Additional permission: LICENSES/EdenOS-app-exception.txt
// FLFileModel.m -- File-management data model, directory enumeration, sorting & volume discovery.

#import "FLFileModel.h"
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <time.h>

static NSString *FLFormatDateValue(NSDate *date) {
    if (!date || [date isEqualToDate:[NSDate distantPast]]) return @"--";
    time_t t = (time_t)[date timeIntervalSince1970];
    struct tm lt;
    if (!localtime_r(&t, &lt)) return @"--";
    static const char *kMonths[12] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    int mon = (lt.tm_mon >= 0 && lt.tm_mon < 12) ? lt.tm_mon : 0;
    int hr12 = lt.tm_hour % 12;
    if (hr12 == 0) hr12 = 12;
    const char *ampm = (lt.tm_hour >= 12) ? "PM" : "AM";
    return [NSString stringWithFormat:@"%s %d, %d at %d:%02d %s",
            kMonths[mon], lt.tm_mday, lt.tm_year + 1900, hr12, lt.tm_min, ampm];
}

@implementation FLFileItem

+ (nullable instancetype)itemWithPath:(NSString *)path {
    if (!path || path.length == 0) return nil;
    NSFileManager *fm = [NSFileManager defaultManager];
    NSError *err = nil;
    NSDictionary *attrs = [fm attributesOfItemAtPath:path error:&err];
    if (!attrs) return nil;

    FLFileItem *item = [[FLFileItem alloc] init];
    item.path = path;
    NSString *name = [path lastPathComponent];
    if (name.length == 0 || [path isEqualToString:@"/"]) {
        name = @"EdenOS";
    }
    item.name = name;
    item.isHidden = [name hasPrefix:@"."];

    NSString *fileType = attrs[NSFileType];
    BOOL isDir = [fileType isEqualToString:NSFileTypeDirectory];
    if ([fileType isEqualToString:NSFileTypeSymbolicLink]) {
        BOOL targetIsDir = NO;
        if ([fm fileExistsAtPath:path isDirectory:&targetIsDir]) {
            isDir = targetIsDir;
        }
    }
    item.isDirectory = isDir;

    NSString *ext = [[name pathExtension] lowercaseString];
    item.isApplication = (isDir && [ext isEqualToString:@"app"]);
    item.isDiskImage = (!isDir && ([ext isEqualToString:@"dmg"] || [ext isEqualToString:@"iso"] || [ext isEqualToString:@"sparseimage"]));
    item.isInstallerPackage = ([ext isEqualToString:@"pkg"] || [ext isEqualToString:@"mpkg"]);
    item.isPackage = item.isApplication ||
                     (isDir && ([ext isEqualToString:@"bundle"] ||
                                [ext isEqualToString:@"framework"] ||
                                [ext isEqualToString:@"kext"] ||
                                [ext isEqualToString:@"pkg"] ||
                                [ext isEqualToString:@"mpkg"]));

    NSNumber *sizeNum = attrs[NSFileSize];
    item.sizeBytes = sizeNum ? [sizeNum unsignedLongLongValue] : 0ULL;
    item.modifiedDate = attrs[NSFileModificationDate] ?: [NSDate distantPast];
    item.createdDate = attrs[NSFileCreationDate] ?: item.modifiedDate;
    NSNumber *permNum = attrs[NSFilePosixPermissions];
    item.posixPermissions = permNum ? [permNum unsignedLongValue] : (isDir ? 0755UL : 0644UL);
    item.ownerName = attrs[NSFileOwnerAccountName] ?: @"root";
    item.groupName = attrs[NSFileGroupOwnerAccountName] ?: @"wheel";

    [item _classifyKindAndSymbol:ext];
    return item;
}

- (void)_classifyKindAndSymbol:(NSString *)ext {
    if (self.isApplication) {
        self.kind = @"Application";
        self.symbolName = @"app.badge";
        self.iconCategory = FLIconCategoryApplication;
    } else if (self.isDiskImage) {
        self.kind = @"Disk Image";
        self.symbolName = @"opticaldiscdrive";
        self.iconCategory = FLIconCategoryDiskImage;
    } else if (self.isInstallerPackage) {
        self.kind = @"Installer Package";
        self.symbolName = @"shippingbox.fill";
        self.iconCategory = FLIconCategoryPackage;
    } else if (self.isDirectory) {
        if ([ext isEqualToString:@"framework"] || [ext isEqualToString:@"bundle"]) {
            self.kind = [ext isEqualToString:@"framework"] ? @"Framework" : @"Bundle";
            self.symbolName = @"shippingbox";
            self.iconCategory = FLIconCategoryPackage;
        } else {
            self.kind = @"Folder";
            self.symbolName = @"folder.fill";
            self.iconCategory = FLIconCategoryFolder;
        }
    } else if ([ext isEqualToString:@"zip"] || [ext isEqualToString:@"tar"] ||
               [ext isEqualToString:@"gz"]  || [ext isEqualToString:@"bz2"] ||
               [ext isEqualToString:@"xz"]  || [ext isEqualToString:@"tgz"]) {
        self.kind = @"Archive";
        self.symbolName = @"doc.zipper";
        self.iconCategory = FLIconCategoryArchive;
    } else if ([ext isEqualToString:@"txt"] || [ext isEqualToString:@"md"] ||
               [ext isEqualToString:@"log"] || [ext isEqualToString:@"json"] ||
               [ext isEqualToString:@"xml"] || [ext isEqualToString:@"plist"] ||
               [ext isEqualToString:@"c"]   || [ext isEqualToString:@"h"] ||
               [ext isEqualToString:@"m"]   || [ext isEqualToString:@"py"] ||
               [ext isEqualToString:@"sh"]  || [ext isEqualToString:@"swift"] ||
               [ext isEqualToString:@"rs"]  || [ext isEqualToString:@"js"]) {
        self.kind = ([ext isEqualToString:@"md"] || [ext isEqualToString:@"txt"]) ? @"Plain Text" : @"Source File";
        self.symbolName = @"doc.text";
        self.iconCategory = FLIconCategoryText;
    } else if ([ext isEqualToString:@"pdf"]) {
        self.kind = @"PDF Document";
        self.symbolName = @"doc.text";
        self.iconCategory = FLIconCategoryDocument;
    } else if ([ext isEqualToString:@"png"] || [ext isEqualToString:@"jpg"] ||
               [ext isEqualToString:@"jpeg"] || [ext isEqualToString:@"gif"] ||
               [ext isEqualToString:@"bmp"] || [ext isEqualToString:@"icns"]) {
        self.kind = @"Image";
        self.symbolName = @"doc";
        self.iconCategory = FLIconCategoryDocument;
    } else if ((self.posixPermissions & 0111) != 0 && ext.length == 0) {
        self.kind = @"Unix Executable";
        self.symbolName = @"terminal";
        self.iconCategory = FLIconCategoryExecutable;
    } else {
        self.kind = ext.length > 0 ? [[ext uppercaseString] stringByAppendingString:@" Document"] : @"Document";
        self.symbolName = @"doc.text";
        self.iconCategory = FLIconCategoryDocument;
    }
}

- (NSString *)formattedSize {
    if (self.isDirectory && !self.isPackage) {
        return @"--";
    }
    return [FLFileModel formatByteCount:self.sizeBytes];
}

- (NSString *)formattedModifiedDate {
    return FLFormatDateValue(self.modifiedDate);
}

- (NSString *)formattedCreatedDate {
    return FLFormatDateValue(self.createdDate);
}

- (NSString *)formattedPermissions {
    return [FLFileModel formatPermissions:self.posixPermissions isDirectory:self.isDirectory];
}

@end

@implementation FLSidebarItem

+ (instancetype)itemWithTitle:(NSString *)title
                         path:(NSString *)path
                   symbolName:(NSString *)symbolName
                      section:(FLSidebarSection)section
                  isEjectable:(BOOL)isEjectable
                      isTrash:(BOOL)isTrash {
    FLSidebarItem *it = [[FLSidebarItem alloc] init];
    it.title = title;
    it.path = path;
    it.symbolName = symbolName;
    it.section = section;
    it.isEjectable = isEjectable;
    it.isTrash = isTrash;
    return it;
}

@end

@implementation FLFileModel

+ (NSString *)homeDirectory {
    NSString *home = NSHomeDirectory();
    if (!home || home.length == 0) home = @"/var/root";
    return home;
}

+ (NSString *)trashDirectory {
    NSString *trash = [[self homeDirectory] stringByAppendingPathComponent:@".Trash"];
    NSFileManager *fm = [NSFileManager defaultManager];
    if (![fm fileExistsAtPath:trash]) {
        [fm createDirectoryAtPath:trash withIntermediateDirectories:YES attributes:nil error:nil];
    }
    return trash;
}

+ (NSString *)displayTitleForPath:(NSString *)path {
    if (!path || path.length == 0 || [path isEqualToString:@"/"]) {
        return @"EdenOS";
    }
    NSString *clean = [path stringByStandardizingPath];
    if ([clean isEqualToString:[self trashDirectory]]) {
        return @"Trash";
    }
    if ([clean isEqualToString:[self homeDirectory]]) {
        return [[self homeDirectory] lastPathComponent] ?: @"Home";
    }
    return [clean lastPathComponent] ?: clean;
}

+ (NSArray<FLSidebarItem *> *)favoriteSidebarItems {
    NSString *home = [self homeDirectory];
    NSString *homeName = [home lastPathComponent];
    if (homeName.length == 0) homeName = @"Home";

    return @[
        [FLSidebarItem itemWithTitle:@"Desktop"
                                path:[home stringByAppendingPathComponent:@"Desktop"]
                          symbolName:@"desktopcomputer"
                             section:FLSidebarSectionFavorites
                         isEjectable:NO
                             isTrash:NO],
        [FLSidebarItem itemWithTitle:@"Applications"
                                path:@"/Applications"
                          symbolName:@"app.badge"
                             section:FLSidebarSectionFavorites
                         isEjectable:NO
                             isTrash:NO],
        [FLSidebarItem itemWithTitle:@"Documents"
                                path:[home stringByAppendingPathComponent:@"Documents"]
                          symbolName:@"doc.text"
                             section:FLSidebarSectionFavorites
                         isEjectable:NO
                             isTrash:NO],
        [FLSidebarItem itemWithTitle:@"Downloads"
                                path:[home stringByAppendingPathComponent:@"Downloads"]
                          symbolName:@"arrow.down.circle"
                             section:FLSidebarSectionFavorites
                         isEjectable:NO
                             isTrash:NO],
        [FLSidebarItem itemWithTitle:homeName
                                path:home
                          symbolName:@"house"
                             section:FLSidebarSectionFavorites
                         isEjectable:NO
                             isTrash:NO],
    ];
}

+ (NSArray<FLSidebarItem *> *)locationSidebarItems {
    NSMutableArray<FLSidebarItem *> *items = [NSMutableArray array];

    [items addObject:[FLSidebarItem itemWithTitle:@"EdenOS"
                                             path:@"/"
                                       symbolName:@"externaldrive"
                                          section:FLSidebarSectionLocations
                                      isEjectable:NO
                                          isTrash:NO]];

    /* Dynamically enumerate mounted /Volumes entries via NSFileManager + statfs */
    NSFileManager *fm = [NSFileManager defaultManager];
    NSArray<NSString *> *volNames = [fm contentsOfDirectoryAtPath:@"/Volumes" error:nil];
    struct statfs rootFs;
    BOOL hasRootFs = (statfs("/", &rootFs) == 0);

    NSArray<NSString *> *sortedVols = [volNames sortedArrayUsingSelector:@selector(localizedCaseInsensitiveCompare:)];
    for (NSString *vn in sortedVols) {
        if ([vn hasPrefix:@"."]) continue;
        NSString *vp = [@"/Volumes" stringByAppendingPathComponent:vn];
        BOOL isDir = NO;
        if (![fm fileExistsAtPath:vp isDirectory:&isDir] || !isDir) continue;

        /* Skip symlink to root volume */
        NSString *resolved = [vp stringByResolvingSymlinksInPath];
        if ([resolved isEqualToString:@"/"]) continue;

        struct statfs vfs;
        BOOL isMount = NO;
        BOOL isRemovable = YES;
        if (statfs([vp fileSystemRepresentation], &vfs) == 0) {
            if (hasRootFs && memcmp(&vfs.f_fsid, &rootFs.f_fsid, sizeof(vfs.f_fsid)) == 0) {
                continue;
            }
            isMount = YES;
            if ((vfs.f_flags & MNT_ROOTFS) != 0) isRemovable = NO;
        }
        if (!isMount) continue;

        NSString *sym = @"opticaldiscdrive";
        if (strstr(vfs.f_fstypename, "hfs") != NULL || strstr(vfs.f_fstypename, "apfs") != NULL) {
            sym = @"externaldrive";
        }
        [items addObject:[FLSidebarItem itemWithTitle:vn
                                                 path:vp
                                           symbolName:sym
                                              section:FLSidebarSectionLocations
                                          isEjectable:isRemovable
                                              isTrash:NO]];
    }

    [items addObject:[FLSidebarItem itemWithTitle:@"Trash"
                                             path:[self trashDirectory]
                                       symbolName:@"trash"
                                          section:FLSidebarSectionLocations
                                      isEjectable:NO
                                          isTrash:YES]];
    return items;
}

+ (NSArray<FLFileItem *> *)contentsOfDirectoryAtPath:(NSString *)dirPath
                                         showHidden:(BOOL)showHidden
                                              error:(NSError * _Nullable * _Nullable)error {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSArray<NSString *> *names = [fm contentsOfDirectoryAtPath:dirPath error:error];
    if (!names) return @[];

    NSMutableArray<FLFileItem *> *result = [NSMutableArray arrayWithCapacity:names.count];
    for (NSString *name in names) {
        if (!showHidden && [name hasPrefix:@"."]) continue;
        NSString *full = [dirPath stringByAppendingPathComponent:name];
        FLFileItem *item = [FLFileItem itemWithPath:full];
        if (item) {
            [result addObject:item];
        }
    }
    return result;
}

+ (NSArray<FLFileItem *> *)filterItems:(NSArray<FLFileItem *> *)items
                             withQuery:(nullable NSString *)query {
    NSString *q = [query stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (!q || q.length == 0) return items;

    NSMutableArray<FLFileItem *> *out = [NSMutableArray array];
    for (FLFileItem *item in items) {
        if ([item.name rangeOfString:q options:NSCaseInsensitiveSearch].location != NSNotFound ||
            [item.kind rangeOfString:q options:NSCaseInsensitiveSearch].location != NSNotFound) {
            [out addObject:item];
        }
    }
    return out;
}

+ (NSArray<FLFileItem *> *)sortItems:(NSArray<FLFileItem *> *)items
                               byKey:(FLSortKey)key
                           ascending:(BOOL)ascending {
    return [items sortedArrayUsingComparator:^NSComparisonResult(FLFileItem *a, FLFileItem *b) {
        NSComparisonResult r = NSOrderedSame;
        switch (key) {
            case FLSortKeyName:
                r = [a.name localizedStandardCompare:b.name];
                break;
            case FLSortKeyDateModified:
                r = [a.modifiedDate compare:b.modifiedDate];
                break;
            case FLSortKeySize:
                if (a.sizeBytes < b.sizeBytes) r = NSOrderedAscending;
                else if (a.sizeBytes > b.sizeBytes) r = NSOrderedDescending;
                else r = [a.name localizedStandardCompare:b.name];
                break;
            case FLSortKeyKind:
                r = [a.kind localizedCaseInsensitiveCompare:b.kind];
                if (r == NSOrderedSame) r = [a.name localizedStandardCompare:b.name];
                break;
        }
        return ascending ? r : (NSComparisonResult)(-r);
    }];
}

+ (NSString *)formatByteCount:(unsigned long long)bytes {
    if (bytes < 1024ULL) {
        return [NSString stringWithFormat:@"%llu bytes", bytes];
    } else if (bytes < 1024ULL * 1024ULL) {
        return [NSString stringWithFormat:@"%.1f KB", (double)bytes / 1024.0];
    } else if (bytes < 1024ULL * 1024ULL * 1024ULL) {
        return [NSString stringWithFormat:@"%.1f MB", (double)bytes / (1024.0 * 1024.0)];
    } else {
        return [NSString stringWithFormat:@"%.2f GB", (double)bytes / (1024.0 * 1024.0 * 1024.0)];
    }
}

+ (NSString *)formatPermissions:(unsigned long)mode isDirectory:(BOOL)isDir {
    char buf[11];
    buf[0] = isDir ? 'd' : '-';
    buf[1] = (mode & 0400) ? 'r' : '-';
    buf[2] = (mode & 0200) ? 'w' : '-';
    buf[3] = (mode & 0100) ? 'x' : '-';
    buf[4] = (mode & 0040) ? 'r' : '-';
    buf[5] = (mode & 0020) ? 'w' : '-';
    buf[6] = (mode & 0010) ? 'x' : '-';
    buf[7] = (mode & 0004) ? 'r' : '-';
    buf[8] = (mode & 0002) ? 'w' : '-';
    buf[9] = (mode & 0001) ? 'x' : '-';
    buf[10] = '\0';
    return [NSString stringWithFormat:@"%s (%03lo)", buf, (mode & 0777UL)];
}

+ (NSString *)freeSpaceStringForPath:(NSString *)path {
    struct statfs sfs;
    const char *fsPath = (path && path.length > 0) ? [path fileSystemRepresentation] : "/";
    if (statfs(fsPath, &sfs) != 0) {
        if (statfs("/", &sfs) != 0) return @"-- available";
    }
    unsigned long long avail = (unsigned long long)sfs.f_bavail * (unsigned long long)sfs.f_bsize;
    return [NSString stringWithFormat:@"%@ available", [self formatByteCount:avail]];
}

@end
