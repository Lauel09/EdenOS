/* SPDX-License-Identifier: MPL-2.0 */
/*
 * PKArchive.m -- Flat .pkg / .mpkg XAR archive reader & flattener over libxar.1.dylib.
 */

#import "PKArchive.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <xar/xar.h>

static NSError *pk_archive_error(NSInteger code, NSString *msg) {
    return [NSError errorWithDomain:@"com.apple.PackageKit.Archive"
                               code:code
                           userInfo:@{ NSLocalizedDescriptionKey: msg ?: @"Archive error" }];
}

static int mkdir_p(const char *path, mode_t mode) {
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

static BOOL is_safe_relpath(const char *rel) {
    if (!rel || rel[0] == '\0' || rel[0] == '/') return NO;
    const char *p = rel;
    while (*p) {
        if (p[0] == '.' && p[1] == '.' && (p[2] == '/' || p[2] == '\0'))
            return NO;
        const char *sl = strchr(p, '/');
        if (!sl) break;
        p = sl + 1;
    }
    return YES;
}

@interface PKArchive ()
@property (nonatomic, copy, readwrite) NSString *archivePath;
@property (nonatomic, strong) NSArray *cachedEntries;
@end

@implementation PKArchive

+ (nullable instancetype)archiveWithPath:(NSString *)path error:(NSError **)error {
    return [[self alloc] initWithPath:path error:error];
}

- (nullable instancetype)initWithPath:(NSString *)path error:(NSError **)error {
    self = [super init];
    if (!self) return nil;
    if (!path || path.length == 0) {
        if (error) *error = pk_archive_error(EINVAL, @"Empty archive path");
        return nil;
    }
    xar_t x = xar_open(path.fileSystemRepresentation, READ);
    if (!x) {
        if (error) *error = pk_archive_error(ENOENT, [NSString stringWithFormat:@"Failed to open XAR archive: %@", path]);
        return nil;
    }
    NSMutableArray *entries = [NSMutableArray array];
    xar_iter_t it = xar_iter_new();
    for (xar_file_t f = xar_file_first(x, it); f; f = xar_file_next(it)) {
        char *p = xar_get_path(f);
        if (p) {
            NSString *s = [NSString stringWithUTF8String:p];
            if (s) [entries addObject:s];
            free(p);
        }
    }
    xar_iter_free(it);
    xar_close(x);

    _archivePath = [path copy];
    _cachedEntries = [entries copy];
    return self;
}

- (BOOL)isDistributionPackage {
    return [self hasEntry:@"Distribution"];
}

- (NSArray *)allEntries {
    return _cachedEntries ?: @[];
}

- (BOOL)hasEntry:(NSString *)entryPath {
    if (!entryPath) return NO;
    return [_cachedEntries containsObject:entryPath];
}

- (nullable NSData *)dataForEntry:(NSString *)entryPath error:(NSError **)error {
    if (!entryPath) {
        if (error) *error = pk_archive_error(EINVAL, @"Nil entry path");
        return nil;
    }
    xar_t x = xar_open(_archivePath.fileSystemRepresentation, READ);
    if (!x) {
        if (error) *error = pk_archive_error(EIO, @"Failed to open XAR archive");
        return nil;
    }
    const char *want = entryPath.UTF8String;
    NSData *result = nil;
    xar_iter_t it = xar_iter_new();
    for (xar_file_t f = xar_file_first(x, it); f; f = xar_file_next(it)) {
        char *p = xar_get_path(f);
        if (!p) continue;
        BOOL match = (strcmp(p, want) == 0);
        free(p);
        if (match) {
            char *buf = NULL;
            size_t sz = 0;
            if (xar_extract_tobuffersz(x, f, &buf, &sz) == 0) {
                result = [NSData dataWithBytesNoCopy:buf length:sz freeWhenDone:YES];
            }
            break;
        }
    }
    xar_iter_free(it);
    xar_close(x);
    if (!result && error) {
        *error = pk_archive_error(ENOENT, [NSString stringWithFormat:@"Entry not found in archive: %@", entryPath]);
    }
    return result;
}

- (BOOL)extractEntry:(NSString *)entryPath toPath:(NSString *)destPath error:(NSError **)error {
    if (!entryPath || !destPath) {
        if (error) *error = pk_archive_error(EINVAL, @"Invalid entry or destination path");
        return NO;
    }
    xar_t x = xar_open(_archivePath.fileSystemRepresentation, READ);
    if (!x) {
        if (error) *error = pk_archive_error(EIO, @"Failed to open XAR archive");
        return NO;
    }
    const char *want = entryPath.UTF8String;
    BOOL ok = NO;
    xar_iter_t it = xar_iter_new();
    for (xar_file_t f = xar_file_first(x, it); f; f = xar_file_next(it)) {
        char *p = xar_get_path(f);
        if (!p) continue;
        BOOL match = (strcmp(p, want) == 0);
        free(p);
        if (match) {
            NSString *parent = [destPath stringByDeletingLastPathComponent];
            if (parent.length > 0) mkdir_p(parent.fileSystemRepresentation, 0755);
            if (xar_extract_tofile(x, f, destPath.fileSystemRepresentation) == 0) {
                ok = YES;
            }
            break;
        }
    }
    xar_iter_free(it);
    xar_close(x);
    if (!ok && error) {
        *error = pk_archive_error(EIO, [NSString stringWithFormat:@"Failed to extract entry %@ to %@", entryPath, destPath]);
    }
    return ok;
}

- (BOOL)extractEntry:(NSString *)entryPath toFileDescriptor:(int)fd error:(NSError **)error {
    if (!entryPath || fd < 0) {
        if (error) *error = pk_archive_error(EINVAL, @"Invalid entry or file descriptor");
        return NO;
    }
    xar_t x = xar_open(_archivePath.fileSystemRepresentation, READ);
    if (!x) {
        if (error) *error = pk_archive_error(EIO, @"Failed to open XAR archive");
        return NO;
    }
    const char *want = entryPath.UTF8String;
    BOOL ok = NO;
    xar_iter_t it = xar_iter_new();
    for (xar_file_t f = xar_file_first(x, it); f; f = xar_file_next(it)) {
        char *p = xar_get_path(f);
        if (!p) continue;
        BOOL match = (strcmp(p, want) == 0);
        free(p);
        if (match) {
            xar_stream xs;
            memset(&xs, 0, sizeof(xs));
            if (xar_extract_tostream_init(x, f, &xs) == XAR_STREAM_OK) {
                char buf[65536];
                BOOL stream_ok = YES;
                for (;;) {
                    xs.next_out = buf;
                    xs.avail_out = sizeof(buf);
                    int32_t r = xar_extract_tostream(&xs);
                    size_t got = sizeof(buf) - xs.avail_out;
                    if (got > 0) {
                        size_t off = 0;
                        while (off < got) {
                            ssize_t w = write(fd, buf + off, got - off);
                            if (w < 0) {
                                if (errno == EINTR) continue;
                                stream_ok = NO;
                                break;
                            }
                            off += (size_t)w;
                        }
                        if (!stream_ok) break;
                    }
                    if (r == XAR_STREAM_END) break;
                    if (r != XAR_STREAM_OK) { stream_ok = NO; break; }
                }
                xar_extract_tostream_end(&xs);
                ok = stream_ok;
            }
            break;
        }
    }
    xar_iter_free(it);
    xar_close(x);
    if (!ok && error) {
        *error = pk_archive_error(EIO, [NSString stringWithFormat:@"Failed to stream entry %@", entryPath]);
    }
    return ok;
}

- (BOOL)extractToDirectory:(NSString *)destDir error:(NSError **)error {
    if (!destDir || destDir.length == 0) {
        if (error) *error = pk_archive_error(EINVAL, @"Empty destination directory");
        return NO;
    }
    const char *root = destDir.fileSystemRepresentation;
    if (mkdir_p(root, 0755) != 0) {
        if (error) *error = pk_archive_error(errno, [NSString stringWithFormat:@"Cannot create directory %@", destDir]);
        return NO;
    }
    xar_t x = xar_open(_archivePath.fileSystemRepresentation, READ);
    if (!x) {
        if (error) *error = pk_archive_error(EIO, @"Failed to open XAR archive");
        return NO;
    }
    BOOL ok = YES;
    xar_iter_t it = xar_iter_new();
    for (xar_file_t f = xar_file_first(x, it); f; f = xar_file_next(it)) {
        char *rel = xar_get_path(f);
        if (!rel) continue;
        if (!is_safe_relpath(rel)) {
            free(rel);
            continue;
        }
        char out[PATH_MAX];
        snprintf(out, sizeof(out), "%s/%s", root, rel);
        const char *type = NULL;
        xar_prop_get(f, "type", &type);
        if (type && strcmp(type, "directory") == 0) {
            if (mkdir_p(out, 0755) != 0) ok = NO;
        } else {
            char parent[PATH_MAX];
            snprintf(parent, sizeof(parent), "%s", out);
            char *sl = strrchr(parent, '/');
            if (sl) {
                *sl = '\0';
                mkdir_p(parent, 0755);
            }
            if (xar_extract_tofile(x, f, out) != 0) ok = NO;
        }
        free(rel);
        if (!ok) break;
    }
    xar_iter_free(it);
    xar_close(x);
    if (!ok && error) {
        *error = pk_archive_error(EIO, [NSString stringWithFormat:@"Failed to extract archive to %@", destDir]);
    }
    return ok;
}

static int xar_add_dir_rec(xar_t x, const char *rel_dir) {
    DIR *d = opendir(rel_dir);
    if (!d) return -1;
    struct dirent *de;
    int rc = 0;
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        char child[PATH_MAX];
        if (strcmp(rel_dir, ".") == 0)
            snprintf(child, sizeof(child), "%s", de->d_name);
        else
            snprintf(child, sizeof(child), "%s/%s", rel_dir, de->d_name);
        struct stat st;
        if (lstat(child, &st) < 0) continue;
        if (!xar_add(x, child)) {
            rc = -1;
            break;
        }
        if (S_ISDIR(st.st_mode)) {
            if (xar_add_dir_rec(x, child) != 0) {
                rc = -1;
                break;
            }
        }
    }
    closedir(d);
    return rc;
}

+ (BOOL)flattenDirectory:(NSString *)sourceDir toPath:(NSString *)destPkg error:(NSError **)error {
    if (!sourceDir || !destPkg) {
        if (error) *error = pk_archive_error(EINVAL, @"Invalid source or destination");
        return NO;
    }
    char saved_cwd[PATH_MAX];
    if (!getcwd(saved_cwd, sizeof(saved_cwd))) strcpy(saved_cwd, "/");

    char abs_out[PATH_MAX];
    const char *dst = destPkg.fileSystemRepresentation;
    if (dst[0] == '/') {
        snprintf(abs_out, sizeof(abs_out), "%s", dst);
    } else {
        snprintf(abs_out, sizeof(abs_out), "%s/%s", saved_cwd, dst);
    }

    if (chdir(sourceDir.fileSystemRepresentation) != 0) {
        if (error) *error = pk_archive_error(errno, [NSString stringWithFormat:@"Cannot chdir to %@", sourceDir]);
        return NO;
    }

    xar_t x = xar_open(abs_out, WRITE);
    if (!x) {
        (void)chdir(saved_cwd);
        if (error) *error = pk_archive_error(EIO, [NSString stringWithFormat:@"Failed to create XAR %@", destPkg]);
        return NO;
    }
    xar_opt_set(x, XAR_OPT_TOCCKSUM, XAR_OPT_VAL_SHA256);
    xar_opt_set(x, XAR_OPT_FILECKSUM, XAR_OPT_VAL_SHA256);
    xar_opt_set(x, XAR_OPT_COMPRESSION, XAR_OPT_VAL_NONE);

    int rc = xar_add_dir_rec(x, ".");
    int close_rc = xar_close(x);
    (void)chdir(saved_cwd);

    if (rc != 0 || close_rc != 0) {
        if (error) *error = pk_archive_error(EIO, [NSString stringWithFormat:@"Failed to flatten %@ to %@", sourceDir, destPkg]);
        return NO;
    }
    return YES;
}

@end
