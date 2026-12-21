/* SPDX-License-Identifier: MPL-2.0 */
/*
 * PKReceipt.m -- /var/db/receipts/ receipt database reader, atomic writer & safe uninstaller.
 */

#import "PKReceipt.h"

#include <bom/bom.h>
#include <bom/bom_paths.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static NSError *pk_receipt_error(NSInteger code, NSString *msg) {
    return [NSError errorWithDomain:@"com.apple.PackageKit.Receipt"
                               code:code
                           userInfo:@{ NSLocalizedDescriptionKey: msg ?: @"Receipt error" }];
}

static int mkdir_p_r(const char *path, mode_t mode) {
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", path);
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') tmp[--len] = '\0';
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, mode) != 0 && errno != EEXIST) return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, mode) != 0 && errno != EEXIST) return -1;
    return 0;
}

static int copy_file_atomic(const char *src, const char *dst) {
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s.tmp.%d", dst, (int)getpid());
    int in_fd = open(src, O_RDONLY);
    if (in_fd < 0) return -1;
    int out_fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out_fd < 0) { close(in_fd); return -1; }
    char buf[65536];
    ssize_t n;
    int rc = 0;
    while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
        size_t off = 0;
        while (off < (size_t)n) {
            ssize_t w = write(out_fd, buf + off, (size_t)n - off);
            if (w < 0) { rc = -1; break; }
            off += (size_t)w;
        }
        if (rc != 0) break;
    }
    if (n < 0) rc = -1;
    close(in_fd);
    close(out_fd);
    if (rc == 0) {
        if (rename(tmp, dst) != 0) {
            unlink(tmp);
            return -1;
        }
    } else {
        unlink(tmp);
    }
    return rc;
}

static NSString *normalize_volume(NSString *vol) {
    if (!vol || vol.length == 0) return @"/";
    NSString *v = vol;
    while (v.length > 1 && [v hasSuffix:@"/"]) {
        v = [v substringToIndex:v.length - 1];
    }
    return v;
}

static NSString *normalize_prefix(NSString *prefix) {
    if (!prefix || prefix.length == 0) return @"";
    NSString *p = prefix;
    while ([p hasPrefix:@"/"]) p = [p substringFromIndex:1];
    while ([p hasSuffix:@"/"]) p = [p substringToIndex:p.length - 1];
    return p;
}

static NSString *normalize_bom_relpath(const char *raw) {
    if (!raw) return nil;
    const char *p = raw;
    if (p[0] == '.' && p[1] == '/') p += 2;
    else if (p[0] == '.' && p[1] == '\0') return @"";
    while (*p == '/') p++;
    size_t len = strlen(p);
    while (len > 0 && p[len - 1] == '/') len--;
    if (len == 0) return @"";
    return [[NSString alloc] initWithBytes:p length:len encoding:NSUTF8StringEncoding];
}

struct bom_collect_ctx {
    __unsafe_unretained NSMutableArray *out;
    BOOL only_files;
    BOOL only_dirs;
};

static int bom_collect_cb(const struct bom_path_entry *e, void *user) {
    struct bom_collect_ctx *c = (struct bom_collect_ctx *)user;
    if (c->only_files && e->type == BOM_PATH_TYPE_DIRECTORY) return 0;
    if (c->only_dirs && e->type != BOM_PATH_TYPE_DIRECTORY) return 0;
    NSString *rel = normalize_bom_relpath(e->path);
    if (rel.length > 0) {
        [c->out addObject:rel];
    }
    return 0;
}

@implementation PKReceipt

- (instancetype)init {
    self = [super init];
    if (self) {
        _packageIdentifier = @"";
        _packageVersion = @"1.0";
        _packageFileName = @"";
        _installPrefixPath = @"";
        _installProcessName = @"installer";
        _volumePath = @"/";
        _installDate = [NSDate date];
    }
    return self;
}

+ (NSString *)receiptsDirectoryForVolume:(NSString *)volumePath {
    NSString *vol = normalize_volume(volumePath);
    if ([vol isEqualToString:@"/"]) return @"/var/db/receipts";
    return [vol stringByAppendingPathComponent:@"var/db/receipts"];
}

+ (nullable PKReceipt *)receiptFromPlistPath:(NSString *)plistPath volume:(NSString *)volumePath {
    NSData *data = [NSData dataWithContentsOfFile:plistPath];
    if (!data) return nil;
    id obj = [NSPropertyListSerialization propertyListWithData:data
                                                       options:NSPropertyListImmutable
                                                        format:NULL
                                                         error:nil];
    if (![obj isKindOfClass:[NSDictionary class]]) return nil;
    NSDictionary *d = (NSDictionary *)obj;

    PKReceipt *r = [[PKReceipt alloc] init];
    r.packageIdentifier = d[@"PackageIdentifier"] ?: [[plistPath lastPathComponent] stringByDeletingPathExtension];
    r.packageVersion = d[@"PackageVersion"] ?: @"1.0";
    r.packageFileName = d[@"PackageFileName"] ?: @"";
    r.installPrefixPath = normalize_prefix(d[@"InstallPrefixPath"] ?: @"");
    r.installProcessName = d[@"InstallProcessName"] ?: @"installer";
    r.volumePath = normalize_volume(volumePath);
    if ([d[@"InstallDate"] isKindOfClass:[NSDate class]]) {
        r.installDate = d[@"InstallDate"];
    } else {
        r.installDate = [NSDate dateWithTimeIntervalSince1970:0];
    }
    if ([d[@"PackageGroups"] isKindOfClass:[NSArray class]]) {
        r.packageGroups = d[@"PackageGroups"];
    }
    return r;
}

+ (NSArray *)allReceiptsOnVolume:(NSString *)volumePath {
    NSString *dir = [self receiptsDirectoryForVolume:volumePath];
    NSMutableArray *list = [NSMutableArray array];
    DIR *dp = opendir(dir.fileSystemRepresentation);
    if (!dp) return list;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        size_t len = strlen(de->d_name);
        if (len <= 6 || strcmp(de->d_name + len - 6, ".plist") != 0) continue;
        NSString *fname = [NSString stringWithUTF8String:de->d_name];
        if (!fname) continue;
        PKReceipt *r = [self receiptFromPlistPath:[dir stringByAppendingPathComponent:fname] volume:volumePath];
        if (r) [list addObject:r];
    }
    closedir(dp);
    [list sortUsingComparator:^NSComparisonResult(PKReceipt *a, PKReceipt *b) {
        return [a.packageIdentifier compare:b.packageIdentifier];
    }];
    return list;
}

+ (nullable PKReceipt *)receiptWithIdentifier:(NSString *)identifier onVolume:(NSString *)volumePath {
    if (!identifier || identifier.length == 0) return nil;
    NSString *dir = [self receiptsDirectoryForVolume:volumePath];
    NSString *plistPath = [dir stringByAppendingPathComponent:[identifier stringByAppendingString:@".plist"]];
    return [self receiptFromPlistPath:plistPath volume:volumePath];
}

- (BOOL)writeAtomicallyWithBomAtPath:(nullable NSString *)bomSourcePath
                   stagedPayloadRoot:(nullable NSString *)stagedRoot
                               error:(NSError **)error {
    if (self.packageIdentifier.length == 0) {
        if (error) *error = pk_receipt_error(EINVAL, @"Missing PackageIdentifier");
        return NO;
    }
    NSString *dir = [PKReceipt receiptsDirectoryForVolume:self.volumePath];
    if (mkdir_p_r(dir.fileSystemRepresentation, 0755) != 0) {
        if (error) *error = pk_receipt_error(errno, [NSString stringWithFormat:@"Cannot create receipts dir %@", dir]);
        return NO;
    }

    NSString *bomDst = [dir stringByAppendingPathComponent:[self.packageIdentifier stringByAppendingString:@".bom"]];
    NSString *plistDst = [dir stringByAppendingPathComponent:[self.packageIdentifier stringByAppendingString:@".plist"]];

    /* 1. Write <id>.bom atomically */
    if (bomSourcePath && access(bomSourcePath.fileSystemRepresentation, R_OK) == 0) {
        if (copy_file_atomic(bomSourcePath.fileSystemRepresentation, bomDst.fileSystemRepresentation) != 0) {
            if (error) *error = pk_receipt_error(EIO, @"Failed to write receipt .bom");
            return NO;
        }
    } else if (stagedRoot && access(stagedRoot.fileSystemRepresentation, R_OK) == 0) {
        NSString *bomTmp = [NSString stringWithFormat:@"%@.tmp.%d", bomDst, (int)getpid()];
        struct bom_create_opts opts;
        memset(&opts, 0, sizeof(opts));
        if (bom_create_from_dir(stagedRoot.fileSystemRepresentation, bomTmp.fileSystemRepresentation, &opts) != 0) {
            unlink(bomTmp.fileSystemRepresentation);
            if (error) *error = pk_receipt_error(EIO, @"Failed to generate receipt .bom via libbom");
            return NO;
        }
        if (rename(bomTmp.fileSystemRepresentation, bomDst.fileSystemRepresentation) != 0) {
            unlink(bomTmp.fileSystemRepresentation);
            if (error) *error = pk_receipt_error(errno, @"Failed to rename generated .bom");
            return NO;
        }
    }

    /* 2. Write <id>.plist atomically with exact Apple keys */
    NSMutableDictionary *dict = [NSMutableDictionary dictionary];
    dict[@"PackageFileName"] = self.packageFileName ?: @"";
    dict[@"PackageIdentifier"] = self.packageIdentifier;
    dict[@"PackageVersion"] = self.packageVersion ?: @"1.0";
    dict[@"InstallDate"] = self.installDate ?: [NSDate date];
    dict[@"InstallPrefixPath"] = normalize_prefix(self.installPrefixPath);
    dict[@"InstallProcessName"] = self.installProcessName ?: @"installer";
    if (self.packageGroups.count > 0) {
        dict[@"PackageGroups"] = self.packageGroups;
    }

    NSError *serErr = nil;
    NSData *xmlData = [NSPropertyListSerialization dataWithPropertyList:dict
                                                                 format:NSPropertyListXMLFormat_v1_0
                                                                options:0
                                                                  error:&serErr];
    if (!xmlData) {
        if (error) *error = serErr ?: pk_receipt_error(EIO, @"Failed to serialize receipt plist");
        return NO;
    }

    NSString *plistTmp = [NSString stringWithFormat:@"%@.tmp.%d", plistDst, (int)getpid()];
    if (![xmlData writeToFile:plistTmp options:0 error:error]) {
        return NO;
    }
    if (rename(plistTmp.fileSystemRepresentation, plistDst.fileSystemRepresentation) != 0) {
        unlink(plistTmp.fileSystemRepresentation);
        if (error) *error = pk_receipt_error(errno, @"Failed to rename receipt plist");
        return NO;
    }
    return YES;
}

- (nullable NSArray *)bomPathsOnlyFiles:(BOOL)onlyFiles
                                           onlyDirs:(BOOL)onlyDirs
                                              error:(NSError **)error {
    NSString *dir = [PKReceipt receiptsDirectoryForVolume:self.volumePath];
    NSString *bomPath = [dir stringByAppendingPathComponent:[self.packageIdentifier stringByAppendingString:@".bom"]];
    struct bom_context_memory mem = bom_context_memory_file(bomPath.fileSystemRepresentation, false, 0);
    if (!mem.data) {
        if (error) *error = pk_receipt_error(ENOENT, [NSString stringWithFormat:@"Missing BOM for %@", self.packageIdentifier]);
        return nil;
    }
    struct bom_context *ctx = bom_alloc_load(mem);
    if (!ctx) {
        if (error) *error = pk_receipt_error(EINVAL, [NSString stringWithFormat:@"Invalid BOM for %@", self.packageIdentifier]);
        return nil;
    }
    NSMutableArray *paths = [NSMutableArray array];
    struct bom_collect_ctx cctx = { .out = paths, .only_files = onlyFiles, .only_dirs = onlyDirs };
    int rc = bom_paths_iterate(ctx, bom_collect_cb, &cctx);
    bom_free(ctx);
    if (rc != 0) {
        if (error) *error = pk_receipt_error(EIO, @"Failed to iterate BOM paths");
        return nil;
    }
    return paths;
}

- (NSDictionary *)pkgutilInfoDictionary {
    NSString *loc = normalize_prefix(self.installPrefixPath);
    if (loc.length == 0) loc = @"/";
    long long installTime = (long long)[self.installDate timeIntervalSince1970];
    return @{
        @"pkgid": self.packageIdentifier ?: @"",
        @"pkg-version": self.packageVersion ?: @"1.0",
        @"volume": normalize_volume(self.volumePath),
        @"install-location": loc,
        @"install-time": @(installTime),
        @"receipt-plist-version": @1.0
    };
}

+ (BOOL)forgetReceiptWithIdentifier:(NSString *)identifier
                           onVolume:(NSString *)volumePath
                              error:(NSError **)error {
    if (!identifier || identifier.length == 0) {
        if (error) *error = pk_receipt_error(EINVAL, @"Empty package identifier");
        return NO;
    }
    NSString *dir = [self receiptsDirectoryForVolume:volumePath];
    NSString *plistPath = [dir stringByAppendingPathComponent:[identifier stringByAppendingString:@".plist"]];
    NSString *bomPath = [dir stringByAppendingPathComponent:[identifier stringByAppendingString:@".bom"]];
    if (access(plistPath.fileSystemRepresentation, F_OK) != 0 &&
        access(bomPath.fileSystemRepresentation, F_OK) != 0) {
        if (error) *error = pk_receipt_error(ENOENT, [NSString stringWithFormat:@"No receipt for '%@' found at '%@'", identifier, normalize_volume(volumePath)]);
        return NO;
    }
    if (access(plistPath.fileSystemRepresentation, F_OK) == 0 && unlink(plistPath.fileSystemRepresentation) != 0) {
        if (error) *error = pk_receipt_error(errno, @"Failed to unlink receipt plist");
        return NO;
    }
    if (access(bomPath.fileSystemRepresentation, F_OK) == 0 && unlink(bomPath.fileSystemRepresentation) != 0) {
        if (error) *error = pk_receipt_error(errno, @"Failed to unlink receipt bom");
        return NO;
    }
    return YES;
}

static NSString *resolve_installed_path(NSString *volume, NSString *prefix, NSString *relPath) {
    NSString *base = normalize_volume(volume);
    NSString *p = normalize_prefix(prefix);
    if (p.length > 0) base = [base stringByAppendingPathComponent:p];
    if (relPath.length > 0) base = [base stringByAppendingPathComponent:relPath];
    return base;
}

+ (BOOL)uninstallReceiptWithIdentifier:(NSString *)identifier
                              onVolume:(NSString *)volumePath
                          removedCount:(NSUInteger *)removedCount
                                 error:(NSError **)error {
    NSString *vol = normalize_volume(volumePath);
    PKReceipt *target = [self receiptWithIdentifier:identifier onVolume:vol];
    if (!target) {
        if (error) *error = pk_receipt_error(ENOENT, [NSString stringWithFormat:@"No receipt for '%@' found at '%@'", identifier, vol]);
        return NO;
    }

    NSArray *targetFiles = [target bomPathsOnlyFiles:YES onlyDirs:NO error:nil] ?: @[];
    NSArray *targetDirs = [target bomPathsOnlyFiles:NO onlyDirs:YES error:nil] ?: @[];

    /* Collect all paths claimed by ALL OTHER receipts on this volume */
    NSMutableSet *sharedPaths = [NSMutableSet set];
    /* Always protect standard system directories */
    NSArray *protectedDirs = @[
        @"/", @"/Applications", @"/Library", @"/System", @"/usr", @"/usr/local",
        @"/usr/local/bin", @"/usr/local/lib", @"/usr/local/share", @"/usr/bin",
        @"/usr/sbin", @"/var", @"/var/db", @"/var/db/receipts", @"/etc", @"/tmp"
    ];
    for (NSString *pd in protectedDirs) {
        [sharedPaths addObject:pd];
    }

    NSArray *all = [self allReceiptsOnVolume:vol];
    for (PKReceipt *other in all) {
        if ([other.packageIdentifier isEqualToString:identifier]) continue;
        NSArray *otherPaths = [other bomPathsOnlyFiles:NO onlyDirs:NO error:nil];
        for (NSString *rel in otherPaths) {
            NSString *full = resolve_installed_path(vol, other.installPrefixPath, rel);
            [sharedPaths addObject:full];
            /* Also protect every ancestor directory of another receipt's file */
            NSString *anc = [full stringByDeletingLastPathComponent];
            while (anc.length > 1 && ![sharedPaths containsObject:anc]) {
                [sharedPaths addObject:anc];
                anc = [anc stringByDeletingLastPathComponent];
            }
        }
    }

    NSUInteger removed = 0;

    /* 1. Unlink uniquely-owned files & symlinks */
    for (NSString *rel in targetFiles) {
        NSString *full = resolve_installed_path(vol, target.installPrefixPath, rel);
        if ([sharedPaths containsObject:full]) continue;
        struct stat st;
        if (lstat(full.fileSystemRepresentation, &st) == 0 && !S_ISDIR(st.st_mode)) {
            if (unlink(full.fileSystemRepresentation) == 0) {
                removed++;
            }
        }
    }

    /* 2. rmdir uniquely-owned directories bottom-up (longest path first) */
    NSMutableArray *fullDirs = [NSMutableArray arrayWithCapacity:targetDirs.count];
    for (NSString *rel in targetDirs) {
        NSString *full = resolve_installed_path(vol, target.installPrefixPath, rel);
        if (![sharedPaths containsObject:full]) {
            [fullDirs addObject:full];
        }
    }
    [fullDirs sortUsingComparator:^NSComparisonResult(NSString *a, NSString *b) {
        if (a.length > b.length) return NSOrderedAscending;
        if (a.length < b.length) return NSOrderedDescending;
        return [b compare:a];
    }];
    for (NSString *dirPath in fullDirs) {
        if (rmdir(dirPath.fileSystemRepresentation) == 0) {
            removed++;
        }
    }

    if (removedCount) *removedCount = removed;
    return [self forgetReceiptWithIdentifier:identifier onVolume:vol error:error];
}

@end
