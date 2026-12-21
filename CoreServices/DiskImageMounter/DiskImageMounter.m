/* SPDX-License-Identifier: MPL-2.0 */
/*
 * DiskImageMounter.app — Seamless GUI & CLI .dmg App Installer for EdenOS.
 *
 * Reuses existing EdenOS OS primitives:
 *   - /usr/bin/dmg (strict-Denim UDIF/GPT partition extractor)
 *   - DiskArbitration.framework (DASessionCreate, DADiskCreateFromBSDName,
 *     DADiskMount, DADiskUnmount, DADiskEject) for block-device backed volumes
 *   - LaunchServices (LSRegisterURL, LSOpenCFURLRef) for immediate app registration
 *   - HFS+ volume reader (hfs_extract.c) + Mach-O arch validator (macho_arch.c)
 *
 * Honors EdenOS FREEDOM policy: zero Gatekeeper, notarization, quarantine,
 * or code-signing block dialogs.
 */

#import <Cocoa/Cocoa.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreServices/CoreServices.h>
#import <DiskArbitration/DiskArbitration.h>

#include "dmg_fuse.h"
#include "hfs_extract.h"
#include "macho_arch.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

/* Explicit LaunchServices prototypes (resolved via LaunchServices.framework) */
extern OSStatus LSRegisterURL(CFURLRef inURL, Boolean inUpdate);
extern OSStatus LSOpenCFURLRef(CFURLRef inURL, CFURLRef *outLaunchedURL);

/* -------------------------------------------------------------------------- */
/* Helpers: process spawn, recursive fs ops, byte-progress atomic bundle copy */
/* -------------------------------------------------------------------------- */

static int run_tool_wait(const char *path, char *const argv[]) {
    pid_t pid = 0;
    int rc = posix_spawn(&pid, path, NULL, NULL, argv, environ);
    if (rc != 0) {
        return -1;
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno == EINTR) continue;
        return -1;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return -1;
}

static int remove_tree(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) {
        return (errno == ENOENT) ? 0 : -1;
    }
    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(path);
        if (d) {
            struct dirent *ent;
            while ((ent = readdir(d)) != NULL) {
                if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
                char child[4096];
                snprintf(child, sizeof(child), "%s/%s", path, ent->d_name);
                remove_tree(child);
            }
            closedir(d);
        }
        return rmdir(path);
    }
    return unlink(path);
}

static void sanitize_volume_name(const char *raw, char *out, size_t out_size) {
    size_t o = 0;
    if (raw) {
        for (size_t i = 0; raw[i] != '\0' && o + 1 < out_size; i++) {
            unsigned char c = (unsigned char)raw[i];
            if (c == '/' || c == '\0' || c < 0x20) {
                out[o++] = '_';
            } else {
                out[o++] = (char)c;
            }
        }
    }
    out[o] = '\0';
    while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == '.')) {
        out[--o] = '\0';
    }
    if (o == 0 || strcmp(out, ".") == 0 || strcmp(out, "..") == 0) {
        snprintf(out, out_size, "DiskImage");
    }
}

static uint64_t compute_tree_bytes(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return 0;
    if (S_ISLNK(st.st_mode)) {
        return (uint64_t)(st.st_size > 0 ? st.st_size : 1);
    }
    if (S_ISREG(st.st_mode)) {
        return (uint64_t)st.st_size;
    }
    if (S_ISDIR(st.st_mode)) {
        uint64_t sum = 0;
        DIR *d = opendir(path);
        if (!d) return 0;
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
            char child[4096];
            snprintf(child, sizeof(child), "%s/%s", path, ent->d_name);
            sum += compute_tree_bytes(child);
        }
        closedir(d);
        return sum;
    }
    return 0;
}

typedef void (*copy_progress_fn)(uint64_t copied, uint64_t total, void *ctx);

typedef struct {
    uint64_t copied;
    uint64_t total;
    int last_pct;
    copy_progress_fn cb;
    void *ctx;
} copy_state_t;

static void report_copy_progress(copy_state_t *cs, bool force) {
    if (!cs || !cs->cb) return;
    int pct = 100;
    if (cs->total > 0) {
        pct = (int)((cs->copied * 100ULL) / cs->total);
        if (pct > 100) pct = 100;
    }
    if (force || pct != cs->last_pct) {
        cs->last_pct = pct;
        cs->cb(cs->copied, cs->total, cs->ctx);
    }
}

static int copy_tree_recursive(const char *src, const char *dst, copy_state_t *cs) {
    struct stat st;
    if (lstat(src, &st) != 0) return -1;

    if (S_ISLNK(st.st_mode)) {
        char linkbuf[4096];
        ssize_t n = readlink(src, linkbuf, sizeof(linkbuf) - 1);
        if (n < 0) return -1;
        linkbuf[n] = '\0';
        unlink(dst);
        if (symlink(linkbuf, dst) != 0) return -1;
        cs->copied += (uint64_t)(n > 0 ? n : 1);
        report_copy_progress(cs, false);
        return 0;
    }

    if (S_ISDIR(st.st_mode)) {
        mode_t dmode = (st.st_mode & 07777);
        if (mkdir(dst, dmode ? dmode : 0755) != 0 && errno != EEXIST) {
            return -1;
        }
        DIR *d = opendir(src);
        if (!d) return -1;
        struct dirent *ent;
        int rc = 0;
        while ((ent = readdir(d)) != NULL) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
            char s_child[4096], d_child[4096];
            snprintf(s_child, sizeof(s_child), "%s/%s", src, ent->d_name);
            snprintf(d_child, sizeof(d_child), "%s/%s", dst, ent->d_name);
            if (copy_tree_recursive(s_child, d_child, cs) != 0) {
                rc = -1;
                break;
            }
        }
        closedir(d);
        if (rc == 0) chmod(dst, dmode ? dmode : 0755);
        return rc;
    }

    if (S_ISREG(st.st_mode)) {
        int in_fd = open(src, O_RDONLY);
        if (in_fd < 0) return -1;
        mode_t fmode = (st.st_mode & 07777);
        int out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, fmode ? fmode : 0644);
        if (out_fd < 0) {
            close(in_fd);
            return -1;
        }
        uint8_t buf[65536];
        int rc = 0;
        for (;;) {
            ssize_t r = read(in_fd, buf, sizeof(buf));
            if (r < 0) {
                if (errno == EINTR) continue;
                rc = -1;
                break;
            }
            if (r == 0) break;
            size_t off = 0;
            while (off < (size_t)r) {
                ssize_t w = write(out_fd, buf + off, (size_t)r - off);
                if (w < 0) {
                    if (errno == EINTR) continue;
                    rc = -1;
                    break;
                }
                off += (size_t)w;
            }
            if (rc != 0) break;
            cs->copied += (uint64_t)r;
            report_copy_progress(cs, false);
        }
        fchmod(out_fd, fmode ? fmode : 0644);
        close(out_fd);
        close(in_fd);
        return rc;
    }

    return 0;
}

static int atomic_install_app_bundle(const char *src_app,
                                     const char *dest_dir,
                                     char *out_dest_app,
                                     size_t out_dest_size,
                                     copy_progress_fn cb,
                                     void *ctx,
                                     char *err_buf,
                                     size_t err_size) {
    const char *base = strrchr(src_app, '/');
    base = base ? base + 1 : src_app;
    if (!base[0]) {
        if (err_buf) snprintf(err_buf, err_size, "Invalid source .app path");
        return -1;
    }

    mkdir(dest_dir, 0755);

    char final_dst[4096];
    char stage_dst[4096];
    char backup_dst[4096];
    snprintf(final_dst, sizeof(final_dst), "%s/%s", dest_dir, base);
    snprintf(stage_dst, sizeof(stage_dst), "%s/.DiskImageMounter.%s.stage.%d", dest_dir, base, (int)getpid());
    snprintf(backup_dst, sizeof(backup_dst), "%s/.DiskImageMounter.%s.prev.%d", dest_dir, base, (int)getpid());

    remove_tree(stage_dst);
    remove_tree(backup_dst);

    copy_state_t cs;
    memset(&cs, 0, sizeof(cs));
    cs.total = compute_tree_bytes(src_app);
    if (cs.total == 0) cs.total = 1;
    cs.last_pct = -1;
    cs.cb = cb;
    cs.ctx = ctx;

    /* Emit initial 0% progress */
    report_copy_progress(&cs, true);

    if (copy_tree_recursive(src_app, stage_dst, &cs) != 0) {
        remove_tree(stage_dst);
        if (err_buf) snprintf(err_buf, err_size, "Failed copying %s to staging directory", base);
        return -1;
    }

    cs.copied = cs.total;
    report_copy_progress(&cs, true);

    /* Atomic swap into final destination */
    bool had_existing = (access(final_dst, F_OK) == 0);
    if (had_existing) {
        if (rename(final_dst, backup_dst) != 0) {
            remove_tree(stage_dst);
            if (err_buf) snprintf(err_buf, err_size, "Failed replacing existing %s: %s", final_dst, strerror(errno));
            return -1;
        }
    }

    if (rename(stage_dst, final_dst) != 0) {
        int saved = errno;
        if (had_existing) {
            rename(backup_dst, final_dst);
        }
        remove_tree(stage_dst);
        if (err_buf) snprintf(err_buf, err_size, "Atomic rename failed for %s: %s", final_dst, strerror(saved));
        return -1;
    }

    if (had_existing) {
        remove_tree(backup_dst);
    }

    if (out_dest_app && out_dest_size > 0) {
        snprintf(out_dest_app, out_dest_size, "%s", final_dst);
    }
    return 0;
}

/* -------------------------------------------------------------------------- */
/* DiskArbitration synchronous mount / unmount helper for /dev/disk* devices  */
/* -------------------------------------------------------------------------- */

typedef struct {
    bool done;
    int status;
    char message[256];
} da_op_ctx_t;

static void da_op_callback(DADiskRef disk, DADissenterRef dissenter, void *context) {
    (void)disk;
    da_op_ctx_t *ctx = (da_op_ctx_t *)context;
    if (!ctx) return;
    if (dissenter) {
        ctx->status = (int)DADissenterGetStatus(dissenter);
        CFStringRef msg = DADissenterGetStatusString(dissenter);
        if (msg) {
            CFStringGetCString(msg, ctx->message, sizeof(ctx->message), kCFStringEncodingUTF8);
        }
    } else {
        ctx->status = 0;
    }
    ctx->done = true;
}

static int da_mount_bsd_device(const char *bsd_path, char *out_mount_path, size_t out_size,
                               char *err_buf, size_t err_size) {
    DASessionRef session = DASessionCreate(kCFAllocatorDefault);
    if (!session) {
        if (err_buf) snprintf(err_buf, err_size, "DASessionCreate failed");
        return -1;
    }
    DASessionScheduleWithRunLoop(session, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);

    const char *bsd_name = bsd_path;
    if (strncmp(bsd_name, "/dev/", 5) == 0) bsd_name += 5;

    DADiskRef disk = DADiskCreateFromBSDName(kCFAllocatorDefault, session, bsd_name);
    if (!disk) {
        DASessionUnscheduleFromRunLoop(session, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        CFRelease(session);
        if (err_buf) snprintf(err_buf, err_size, "DADiskCreateFromBSDName failed for %s", bsd_name);
        return -1;
    }

    da_op_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    DADiskMount(disk, NULL, kDADiskMountOptionDefault, da_op_callback, &ctx);

    for (int i = 0; i < 100 && !ctx.done; i++) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
    }

    int rc = -1;
    if (ctx.done && ctx.status == 0) {
        CFDictionaryRef desc = DADiskCopyDescription(disk);
        if (desc) {
            CFURLRef volURL = (CFURLRef)CFDictionaryGetValue(desc, kDADiskDescriptionVolumePathKey);
            if (volURL && CFURLGetFileSystemRepresentation(volURL, true, (UInt8 *)out_mount_path, (CFIndex)out_size)) {
                rc = 0;
            }
            CFRelease(desc);
        }
    } else if (err_buf) {
        snprintf(err_buf, err_size, "DADiskMount failed (%d): %s", ctx.status, ctx.message);
    }

    CFRelease(disk);
    DASessionUnscheduleFromRunLoop(session, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFRelease(session);
    return rc;
}

static int da_unmount_bsd_device(const char *bsd_path) {
    DASessionRef session = DASessionCreate(kCFAllocatorDefault);
    if (!session) return -1;
    DASessionScheduleWithRunLoop(session, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);

    const char *bsd_name = bsd_path;
    if (strncmp(bsd_name, "/dev/", 5) == 0) bsd_name += 5;

    DADiskRef disk = DADiskCreateFromBSDName(kCFAllocatorDefault, session, bsd_name);
    if (!disk) {
        DASessionUnscheduleFromRunLoop(session, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        CFRelease(session);
        return -1;
    }

    da_op_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    DADiskUnmount(disk, kDADiskUnmountOptionDefault, da_op_callback, &ctx);
    for (int i = 0; i < 100 && !ctx.done; i++) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
    }

    CFRelease(disk);
    DASessionUnscheduleFromRunLoop(session, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    CFRelease(session);
    return (ctx.done && ctx.status == 0) ? 0 : -1;
}

/* -------------------------------------------------------------------------- */
/* Mounted Volume Model                                                       */
/* -------------------------------------------------------------------------- */

@interface MountedDMGSession : NSObject {
@public
    NSString *_sourcePath;
    NSString *_volumeName;
    NSString *_mountPoint;
    NSString *_tempHFSPath;
    NSString *_bsdDevice;
    NSString *_fsType;
    BOOL _isDABacked;
    BOOL _isFUSEBacked;
    BOOL _isMounted;
    NSString *_appBundlePath;
    NSString *_appName;
    NSString *_appVersion;
    NSString *_appExecPath;
    uint64_t _appSizeBytes;
    NSString *_pkgPath;
    macho_arch_result_t _archResult;
    NSString *_installedAppPath;
}
- (BOOL)mountWithError:(NSString **)outError;
- (BOOL)ejectWithError:(NSString **)outError;
- (BOOL)inspectVolume;
@end

@implementation MountedDMGSession

- (instancetype)initWithSourcePath:(NSString *)path {
    self = [super init];
    if (self) {
        _sourcePath = [path copy];
    }
    return self;
}

- (void)dealloc {
    [_sourcePath release];
    [_volumeName release];
    [_mountPoint release];
    [_tempHFSPath release];
    [_bsdDevice release];
    [_fsType release];
    [_appBundlePath release];
    [_appName release];
    [_appVersion release];
    [_appExecPath release];
    [_pkgPath release];
    [_installedAppPath release];
    [super dealloc];
}

- (BOOL)mountWithError:(NSString **)outError {
    if (_isMounted) return YES;

    const char *src = [_sourcePath UTF8String];
    if (!src || !src[0]) {
        if (outError) *outError = @"No disk image path provided";
        return NO;
    }

    /* Case 1: Block device (/dev/disk*) -> mount via DiskArbitration.framework */
    if (strncmp(src, "/dev/disk", 9) == 0) {
        char mnt[4096] = {0};
        char err[256] = {0};
        if (da_mount_bsd_device(src, mnt, sizeof(mnt), err, sizeof(err)) != 0) {
            if (outError) *outError = [NSString stringWithUTF8String:err[0] ? err : "DiskArbitration mount failed"];
            return NO;
        }
        _bsdDevice = [_sourcePath copy];
        _isDABacked = YES;
        _mountPoint = [[NSString stringWithUTF8String:mnt] copy];
        _volumeName = [[_mountPoint lastPathComponent] copy];
        _isMounted = YES;
        [self inspectVolume];
        return YES;
    }

    /* Case 2: .dmg / raw HFS+ / APFS image file */
    if (access(src, R_OK) != 0) {
        if (outError) *outError = [NSString stringWithFormat:@"Cannot read disk image: %@", _sourcePath];
        return NO;
    }

    /* Prefer live read-only FUSE mount via EdenFUSE without extracting to /tmp */
    const char *force_extract = getenv("DMG_MOUNTER_FORCE_EXTRACT");
    bool use_fuse = (!force_extract || strcmp(force_extract, "1") != 0) && (access("/dev/fuse", R_OK | W_OK) == 0);
    if (use_fuse) {
        dmg_probe_info_t pinfo;
        if (dmg_probe_image(src, &pinfo) == 0) {
            char raw_vname[256] = {0};
            if (pinfo.volume_name[0]) {
                snprintf(raw_vname, sizeof(raw_vname), "%s", pinfo.volume_name);
            } else {
                NSString *stem = [[_sourcePath lastPathComponent] stringByDeletingPathExtension];
                snprintf(raw_vname, sizeof(raw_vname), "%s", [stem UTF8String] ?: "DiskImage");
            }
            char clean_vname[256] = {0};
            sanitize_volume_name(raw_vname, clean_vname, sizeof(clean_vname));

            mkdir("/Volumes", 0755);
            char mnt_path[4096];
            snprintf(mnt_path, sizeof(mnt_path), "/Volumes/%s", clean_vname);
            for (int suffix = 1; access(mnt_path, F_OK) == 0 && suffix < 100; suffix++) {
                snprintf(mnt_path, sizeof(mnt_path), "/Volumes/%s %d", clean_vname, suffix);
            }
            if (mkdir(mnt_path, 0755) == 0 || errno == EEXIST) {
                char self_path[4096] = {0};
                uint32_t self_sz = (uint32_t)sizeof(self_path);
                if (_NSGetExecutablePath(self_path, &self_sz) != 0 || access(self_path, X_OK) != 0) {
                    snprintf(self_path, sizeof(self_path),
                             "/System/Library/CoreServices/DiskImageMounter.app/Contents/MacOS/DiskImageMounter");
                }
                char *fargv[] = { self_path, (char *)"--fuse-serve", (char *)src, mnt_path, NULL };
                posix_spawn_file_actions_t fa;
                posix_spawn_file_actions_init(&fa);
                posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
                posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
                pid_t fpid = 0;
                int spawn_rc = posix_spawn(&fpid, self_path, &fa, NULL, fargv, environ);
                posix_spawn_file_actions_destroy(&fa);
                if (spawn_rc == 0) {
                    bool live = false;
                    for (int i = 0; i < 120; i++) {
                        struct statfs st;
                        if (statfs(mnt_path, &st) == 0 &&
                            (strcmp(st.f_fstypename, "fuse") == 0 || strcmp(st.f_mntonname, mnt_path) == 0)) {
                            live = true;
                            break;
                        }
                        int wstatus = 0;
                        pid_t wp = waitpid(fpid, &wstatus, WNOHANG);
                        if (wp == fpid) {
                            if (statfs(mnt_path, &st) == 0 &&
                                (strcmp(st.f_fstypename, "fuse") == 0 || strcmp(st.f_mntonname, mnt_path) == 0)) {
                                live = true;
                            }
                            if (!WIFEXITED(wstatus) || WEXITSTATUS(wstatus) != 0) {
                                break;
                            }
                        }
                        usleep(25000);
                    }
                    if (live) {
                        _volumeName = [[NSString stringWithUTF8String:clean_vname] copy];
                        _mountPoint = [[NSString stringWithUTF8String:mnt_path] copy];
                        _fsType = [[NSString stringWithUTF8String:(pinfo.fs_type == DMG_FS_APFS ? "apfs" : "hfs")] copy];
                        _isDABacked = NO;
                        _isFUSEBacked = YES;
                        _isMounted = YES;
                        [self inspectVolume];
                        return YES;
                    }
                }
                rmdir(mnt_path);
            }
        }
    }

    /* Explicit or non-FUSE fallback: extract HFS+ volume */
    char tmp_hfs[4096];
    snprintf(tmp_hfs, sizeof(tmp_hfs), "/tmp/DiskImageMounter.%d.hfs", (int)getpid());
    unlink(tmp_hfs);

    const char *hfs_to_read = NULL;
    bool created_temp_hfs = false;

    /* Prefer /usr/bin/dmg (strict-Denim UDIF + GPT partition extractor) */
    const char *dmg_tool = "/usr/bin/dmg";
    if (access(dmg_tool, X_OK) == 0) {
        char *argv[] = { (char *)dmg_tool, (char *)"-H", tmp_hfs, (char *)src, NULL };
        int rc = run_tool_wait(dmg_tool, argv);
        if (rc == 0 && access(tmp_hfs, R_OK) == 0) {
            hfs_to_read = tmp_hfs;
            created_temp_hfs = true;
        } else {
            unlink(tmp_hfs);
        }
    }

    /* Fallback: input file itself is already a bare raw HFS+/HFSX volume */
    if (!hfs_to_read) {
        if (hfs_is_raw_volume(src)) {
            hfs_to_read = src;
        } else {
            if (outError) *outError = [NSString stringWithFormat:@"Unsupported or unreadable disk image: %@", _sourcePath];
            return NO;
        }
    }

    /* Determine volume name from HFS+ header or .dmg filename */
    char raw_vname[256] = {0};
    if (hfs_read_volume_name(hfs_to_read, raw_vname, sizeof(raw_vname)) != 0 || !raw_vname[0]) {
        NSString *stem = [[_sourcePath lastPathComponent] stringByDeletingPathExtension];
        snprintf(raw_vname, sizeof(raw_vname), "%s", [stem UTF8String] ?: "DiskImage");
    }

    char clean_vname[256] = {0};
    sanitize_volume_name(raw_vname, clean_vname, sizeof(clean_vname));

    mkdir("/Volumes", 0755);
    char mnt_path[4096];
    snprintf(mnt_path, sizeof(mnt_path), "/Volumes/%s", clean_vname);
    for (int suffix = 1; access(mnt_path, F_OK) == 0 && suffix < 100; suffix++) {
        snprintf(mnt_path, sizeof(mnt_path), "/Volumes/%s %d", clean_vname, suffix);
    }

    char err[512] = {0};
    if (hfs_extract_volume(hfs_to_read, mnt_path, err, sizeof(err)) != 0) {
        remove_tree(mnt_path);
        if (created_temp_hfs) unlink(tmp_hfs);
        if (outError) *outError = [NSString stringWithUTF8String:err[0] ? err : "HFS+ extraction failed"];
        return NO;
    }

    /* Remove temp .hfs immediately after extraction so /tmp stays clean */
    if (created_temp_hfs) {
        unlink(tmp_hfs);
    }

    _volumeName = [[NSString stringWithUTF8String:clean_vname] copy];
    _mountPoint = [[NSString stringWithUTF8String:mnt_path] copy];
    _isDABacked = NO;
    _isMounted = YES;

    [self inspectVolume];
    return YES;
}

- (BOOL)inspectVolume {
    if (!_mountPoint) return NO;
    NSFileManager *fm = [NSFileManager defaultManager];
    NSArray *items = [fm contentsOfDirectoryAtPath:_mountPoint error:nil];
    if (!items) return NO;

    NSArray *sorted = [items sortedArrayUsingSelector:@selector(compare:)];
    for (NSString *entry in sorted) {
        if ([entry hasPrefix:@"."]) continue;
        NSString *full = [_mountPoint stringByAppendingPathComponent:entry];
        BOOL isDir = NO;
        if (![fm fileExistsAtPath:full isDirectory:&isDir]) continue;

        if (!_appBundlePath && isDir && [[entry pathExtension] caseInsensitiveCompare:@"app"] == NSOrderedSame) {
            _appBundlePath = [full copy];
            _appName = [[entry stringByDeletingPathExtension] copy];
            _appSizeBytes = compute_tree_bytes([full UTF8String]);

            /* Parse Contents/Info.plist for CFBundleExecutable and CFBundleShortVersionString */
            NSString *plistPath = [full stringByAppendingPathComponent:@"Contents/Info.plist"];
            NSDictionary *info = [NSDictionary dictionaryWithContentsOfFile:plistPath];
            NSString *execName = [info objectForKey:@"CFBundleExecutable"];
            if (!execName || ![execName isKindOfClass:[NSString class]] || [execName length] == 0) {
                execName = _appName;
            }
            NSString *ver = [info objectForKey:@"CFBundleShortVersionString"];
            if (!ver || ![ver isKindOfClass:[NSString class]]) {
                ver = [info objectForKey:@"CFBundleVersion"];
            }
            _appVersion = [(ver ? [NSString stringWithFormat:@"%@", ver] : @"1.0") copy];

            NSString *execPath = [[full stringByAppendingPathComponent:@"Contents/MacOS"]
                                  stringByAppendingPathComponent:execName];
            _appExecPath = [execPath copy];
            macho_validate_executable([execPath UTF8String], &_archResult);
        } else if (!_pkgPath && ([[entry pathExtension] caseInsensitiveCompare:@"pkg"] == NSOrderedSame ||
                                 [[entry pathExtension] caseInsensitiveCompare:@"mpkg"] == NSOrderedSame)) {
            _pkgPath = [full copy];
        }
    }
    return (_appBundlePath != nil || _pkgPath != nil);
}

- (BOOL)ejectWithError:(NSString **)outError {
    if (!_isMounted) return YES;
    BOOL ok = YES;
    if (_isDABacked && _bsdDevice) {
        if (da_unmount_bsd_device([_bsdDevice UTF8String]) != 0) {
            ok = NO;
            if (outError) *outError = @"DiskArbitration unmount failed";
        }
    } else if (_mountPoint) {
        /* Only unmount/remove paths strictly inside /Volumes/ */
        const char *mp = [_mountPoint UTF8String];
        if (mp && strncmp(mp, "/Volumes/", 9) == 0 && mp[9] != '\0') {
            struct statfs st;
            if (_isFUSEBacked || (statfs(mp, &st) == 0 && strcmp(st.f_mntonname, mp) == 0)) {
                if (unmount(mp, 0) != 0 && unmount(mp, MNT_FORCE) != 0) {
                    ok = NO;
                    if (outError) *outError = [NSString stringWithFormat:@"Failed to unmount %@", _mountPoint];
                } else {
                    rmdir(mp);
                }
            } else {
                if (remove_tree(mp) != 0) {
                    ok = NO;
                    if (outError) *outError = [NSString stringWithFormat:@"Failed to remove %@", _mountPoint];
                }
            }
        }
    }
    if (ok) _isMounted = NO;
    return ok;
}

@end

/* -------------------------------------------------------------------------- */
/* GUI: Shared Appearance, Semantic Tokens & Vector Symbol Helpers            */
/* -------------------------------------------------------------------------- */

static BOOL dmg_is_dark_mode(void) {
    SEL refSel = NSSelectorFromString(@"_refreshSystemAppearance");
    if ([NSAppearance respondsToSelector:refSel]) {
        ((void (*)(id, SEL))[(id)[NSAppearance class] methodForSelector:refSel])([NSAppearance class], refSel);
    }
    NSAppearance *app = nil;
    SEL sysSel = NSSelectorFromString(@"_systemAppearance");
    if ([NSAppearance respondsToSelector:sysSel]) {
        app = [NSAppearance performSelector:sysSel];
    }
    if (!app && NSApp) app = [NSApp effectiveAppearance];
    if (!app) app = [NSAppearance currentAppearance];
    if (!app) return NO;
    NSAppearanceName best = [app bestMatchFromAppearancesWithNames:[NSArray arrayWithObjects:
        NSAppearanceNameAqua, NSAppearanceNameDarkAqua, nil]];
    return [best isEqualToString:NSAppearanceNameDarkAqua];
}

/* EdenOS AppKit NSTextAlignment enum: Left=0, Right=1, Center=2 */
static const NSTextAlignment kEdenCenterAlignment = (NSTextAlignment)2;

static NSAppearance *dmg_apply_appearance_dark(NSWindow *window, BOOL dark) {
    NSAppearance *app = [NSAppearance appearanceNamed:(dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua)];
    if (app) {
        [NSAppearance setCurrentAppearance:app];
        if (NSApp) {
            [NSApp setAppearance:app];
        }
        if (window) {
            [window setAppearance:app];
        }
    }
    return app;
}

static NSAppearance *dmg_apply_appearance(NSWindow *window) {
    return dmg_apply_appearance_dark(window, dmg_is_dark_mode());
}

static BOOL dmg_view_is_dark(NSView *view) {
    NSAppearance *eff = view ? [view effectiveAppearance] : [NSApp effectiveAppearance];
    NSString *name = [eff name];
    if (name && [name rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location != NSNotFound) {
        return YES;
    }
    return dmg_is_dark_mode();
}

static NSImage *dmg_symbol_image(NSString *symbolName, CGFloat pointSize, NSColor *tintColor) {
    if (!symbolName || [symbolName length] == 0) return nil;
    if (![NSImage respondsToSelector:@selector(imageWithSystemSymbolName:accessibilityDescription:)]) {
        return nil;
    }
    NSImage *base = [NSImage imageWithSystemSymbolName:symbolName accessibilityDescription:symbolName];
    if (!base) return nil;
    if ([base respondsToSelector:@selector(imageWithSymbolConfiguration:)]) {
        Class cfgCls = NSClassFromString(@"NSImageSymbolConfiguration");
        if (cfgCls && [cfgCls respondsToSelector:@selector(configurationWithPointSize:weight:)]) {
            id cfg = [(id)cfgCls configurationWithPointSize:pointSize weight:(NSFontWeight)0.23];
            if (tintColor) {
                SEL hierSel = NSSelectorFromString(@"configurationWithHierarchicalColor:");
                if ([cfgCls respondsToSelector:hierSel]) {
                    id cCfg = [cfgCls performSelector:hierSel withObject:tintColor];
                    SEL applySel = NSSelectorFromString(@"configurationByApplyingConfiguration:");
                    if (cCfg && [cfg respondsToSelector:applySel]) {
                        id merged = [cfg performSelector:applySel withObject:cCfg];
                        if (merged) cfg = merged;
                    }
                }
            }
            NSImage *configured = [base imageWithSymbolConfiguration:(NSImageSymbolConfiguration *)cfg];
            if (configured) return configured;
        }
    }
    return base;
}

static NSImage *dmg_load_bundle_icon(NSString *appBundlePath) {
    if (!appBundlePath || [appBundlePath length] == 0) return nil;
    NSString *plistPath = [appBundlePath stringByAppendingPathComponent:@"Contents/Info.plist"];
    NSDictionary *info = [NSDictionary dictionaryWithContentsOfFile:plistPath];
    NSString *iconName = [info objectForKey:@"CFBundleIconFile"];
    if (!iconName || ![iconName isKindOfClass:[NSString class]] || [iconName length] == 0) {
        iconName = [info objectForKey:@"CFBundleIconName"];
    }
    NSString *resDir = [appBundlePath stringByAppendingPathComponent:@"Contents/Resources"];
    NSFileManager *fm = [NSFileManager defaultManager];
    if (iconName && [iconName isKindOfClass:[NSString class]] && [iconName length] > 0) {
        NSArray *candidates = @[
            [resDir stringByAppendingPathComponent:iconName],
            [resDir stringByAppendingPathComponent:[iconName stringByAppendingPathExtension:@"icns"]],
            [resDir stringByAppendingPathComponent:[iconName stringByAppendingPathExtension:@"png"]]
        ];
        for (NSString *p in candidates) {
            if ([fm fileExistsAtPath:p]) {
                NSImage *img = [[[NSImage alloc] initWithContentsOfFile:p] autorelease];
                if (img && [img size].width > 0 && [img size].height > 0) {
                    return img;
                }
            }
        }
    }
    NSBundle *b = [NSBundle bundleWithPath:appBundlePath];
    if (b && iconName && [iconName isKindOfClass:[NSString class]]) {
        NSString *p = [b pathForImageResource:iconName];
        if (p) {
            NSImage *img = [[[NSImage alloc] initWithContentsOfFile:p] autorelease];
            if (img && [img size].width > 0 && [img size].height > 0) {
                return img;
            }
        }
    }
    return nil;
}

static void dmg_set_needs_display_recursive(NSView *v) {
    if (!v) return;
    [v setNeedsDisplay:YES];
    for (NSView *sub in [v subviews]) {
        dmg_set_needs_display_recursive(sub);
    }
}

static NSString *format_bytes(uint64_t bytes) {
    if (bytes >= 1024ULL * 1024ULL) {
        return [NSString stringWithFormat:@"%.1f MB", (double)bytes / (1024.0 * 1024.0)];
    } else if (bytes >= 1024ULL) {
        return [NSString stringWithFormat:@"%.1f KB", (double)bytes / 1024.0];
    }
    return [NSString stringWithFormat:@"%llu B", (unsigned long long)bytes];
}

static NSFont *dmg_font(CGFloat size, CGFloat weight) {
    if ([NSFont respondsToSelector:@selector(systemFontOfSize:weight:)]) {
        return [NSFont systemFontOfSize:size weight:(NSFontWeight)weight];
    }
    return (weight >= 0.25) ? [NSFont boldSystemFontOfSize:size] : [NSFont systemFontOfSize:size];
}

static NSColor *dmg_color_alpha(NSColor *c, CGFloat alpha) {
    if (!c) return [NSColor clearColor];
    @try {
        NSColor *rgb = [c colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
        if (rgb) return [rgb colorWithAlphaComponent:alpha];
        return [c colorWithAlphaComponent:alpha];
    } @catch (NSException *e) {
        (void)e;
        return [NSColor colorWithCalibratedWhite:0.5 alpha:alpha];
    }
}

static NSColor *dmg_separator_color(void) {
    if ([NSColor respondsToSelector:@selector(separatorColor)]) {
        return [NSColor separatorColor];
    }
    return dmg_color_alpha([NSColor labelColor], 0.18);
}

static NSTextField *make_label(NSRect frame, NSString *text, CGFloat fontSize, BOOL bold, NSTextAlignment align) {
    NSTextField *tf = [[NSTextField alloc] initWithFrame:frame];
    [tf setStringValue:text ?: @""];
    [tf setBezeled:NO];
    [tf setBordered:NO];
    [tf setDrawsBackground:NO];
    [tf setEditable:NO];
    [tf setSelectable:NO];
    [tf setAlignment:align];
    [tf setTextColor:[NSColor labelColor]];
    [tf setFont:(bold ? [NSFont boldSystemFontOfSize:fontSize] : [NSFont systemFontOfSize:fontSize])];
    return [tf autorelease];
}

/* -------------------------------------------------------------------------- */
/* GUI: Custom Modern Views (App Icon Card, Arrow, Drop Well, Arch Pill)      */
/* -------------------------------------------------------------------------- */

@class DiskImageMounterController;

@interface DMGDividerView : NSView
@end

@implementation DMGDividerView
- (BOOL)isOpaque { return NO; }
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    [dmg_separator_color() setFill];
    NSRectFillUsingOperation([self bounds], NSCompositingOperationSourceOver);
}
@end

@interface DMGAppCardView : NSView {
    NSImage *_bundleIcon;
    BOOL _isPackage;
}
- (void)setBundleIcon:(NSImage *)icon;
- (void)setIsPackage:(BOOL)isPkg;
@end

@implementation DMGAppCardView
- (void)dealloc {
    [_bundleIcon release];
    [super dealloc];
}
- (BOOL)isOpaque { return NO; }
- (void)setBundleIcon:(NSImage *)icon {
    if (_bundleIcon != icon) {
        [_bundleIcon release];
        _bundleIcon = [icon retain];
        [self setNeedsDisplay:YES];
    }
}
- (void)setIsPackage:(BOOL)isPkg {
    _isPackage = isPkg;
    [self setNeedsDisplay:YES];
}
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    BOOL dark = dmg_view_is_dark(self);

    NSRect cardRect = NSInsetRect(b, 0.5, 0.5);
    NSBezierPath *card = [NSBezierPath bezierPathWithRoundedRect:cardRect xRadius:12.0 yRadius:12.0];
    [dmg_color_alpha([NSColor controlBackgroundColor], dark ? 0.54 : 0.76) setFill];
    [card fill];

    [dmg_color_alpha(dmg_separator_color(), dark ? 0.85 : 0.70) setStroke];
    [card setLineWidth:1.0];
    [card stroke];

    /* Centered 58x58 App/Package icon in upper half */
    CGFloat iconDim = 58.0;
    NSRect iconRect = NSMakeRect(floor((b.size.width - iconDim) * 0.5), b.size.height - iconDim - 18.0, iconDim, iconDim);
    if (_bundleIcon) {
        [_bundleIcon drawInRect:iconRect fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
    } else {
        /* Authentic macOS squircle icon tile with crisp CoreGlyphs vector symbol */
        NSBezierPath *squircle = [NSBezierPath bezierPathWithRoundedRect:iconRect xRadius:14.0 yRadius:14.0];
        NSColor *accent = _isPackage ? [NSColor systemOrangeColor] : [NSColor controlAccentColor];
        [dmg_color_alpha(accent, dark ? 0.24 : 0.14) setFill];
        [squircle fill];
        [dmg_color_alpha(accent, dark ? 0.50 : 0.32) setStroke];
        [squircle setLineWidth:1.0];
        [squircle stroke];

        NSString *symName = _isPackage ? @"shippingbox.fill" : @"app.badge";
        NSImage *sym = dmg_symbol_image(symName, 30.0, accent);
        if (sym) {
            NSRect symRect = NSMakeRect(iconRect.origin.x + 13.0, iconRect.origin.y + 13.0, 32.0, 32.0);
            [sym drawInRect:symRect fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
        }
    }
}
@end

@interface DMGArrowView : NSView
@end

@implementation DMGArrowView
- (BOOL)isOpaque { return NO; }
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    BOOL dark = dmg_view_is_dark(self);

    CGFloat d = 36.0;
    NSRect pill = NSMakeRect(floor((b.size.width - d) * 0.5), floor((b.size.height - d) * 0.5), d, d);
    NSBezierPath *circle = [NSBezierPath bezierPathWithOvalInRect:pill];
    [dmg_color_alpha([NSColor controlBackgroundColor], dark ? 0.55 : 0.72) setFill];
    [circle fill];
    [dmg_color_alpha(dmg_separator_color(), dark ? 0.75 : 0.60) setStroke];
    [circle setLineWidth:1.0];
    [circle stroke];

    NSImage *arrow = dmg_symbol_image(@"arrow.right", 18.0, [NSColor secondaryLabelColor]);
    if (!arrow) arrow = dmg_symbol_image(@"chevron.right", 18.0, [NSColor secondaryLabelColor]);
    if (arrow) {
        NSRect ar = NSMakeRect(pill.origin.x + 9.0, pill.origin.y + 9.0, 18.0, 18.0);
        [arrow drawInRect:ar fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:0.95];
    }
}
@end

@interface ApplicationsDropView : NSView {
    DiskImageMounterController *_controller;
    BOOL _highlighted;
    BOOL _isPackageHandoff;
}
- (void)setController:(DiskImageMounterController *)ctrl;
- (void)setIsPackageHandoff:(BOOL)isPkg;
@end

@interface DMGArchBadgeView : NSView {
    NSString *_badgeText;
    NSString *_symbolName;
    int _tone; /* 0 = neutral, 1 = green, 2 = orange, 3 = accent */
}
- (void)setBadgeText:(NSString *)text symbolName:(NSString *)sym tone:(int)tone;
@end

@implementation DMGArchBadgeView
- (void)dealloc {
    [_badgeText release];
    [_symbolName release];
    [super dealloc];
}
- (BOOL)isOpaque { return NO; }
- (void)setBadgeText:(NSString *)text symbolName:(NSString *)sym tone:(int)tone {
    [_badgeText release];
    _badgeText = [text copy];
    [_symbolName release];
    _symbolName = [sym copy];
    _tone = tone;
    [self setNeedsDisplay:YES];
}
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    if (!_badgeText || [_badgeText length] == 0) return;
    NSRect b = [self bounds];
    BOOL dark = dmg_view_is_dark(self);

    NSColor *tint = [NSColor secondaryLabelColor];
    if (_tone == 1) tint = [NSColor systemGreenColor];
    else if (_tone == 2) tint = [NSColor systemOrangeColor];
    else if (_tone == 3) tint = [NSColor controlAccentColor];

    NSDictionary *attrs = @{
        NSFontAttributeName: dmg_font(11.0, 0.23),
        NSForegroundColorAttributeName: (_tone == 0 ? [NSColor secondaryLabelColor] : tint)
    };
    NSSize textSz = [_badgeText sizeWithAttributes:attrs];
    CGFloat iconW = _symbolName ? 13.0 : 0.0;
    CGFloat gap = _symbolName ? 5.0 : 0.0;
    CGFloat padX = 11.0;
    CGFloat pillW = fmin(b.size.width - 4.0, ceil(textSz.width) + iconW + gap + padX * 2.0);
    CGFloat pillH = 22.0;
    NSRect pillRect = NSMakeRect(floor((b.size.width - pillW) * 0.5),
                                 floor((b.size.height - pillH) * 0.5),
                                 pillW, pillH);

    NSBezierPath *pill = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(pillRect, 0.5, 0.5)
                                                         xRadius:pillH * 0.5
                                                         yRadius:pillH * 0.5];
    [dmg_color_alpha(tint, dark ? 0.26 : 0.18) setFill];
    [pill fill];
    [dmg_color_alpha(tint, dark ? 0.55 : 0.38) setStroke];
    [pill setLineWidth:1.0];
    [pill stroke];

    CGFloat curX = pillRect.origin.x + padX;
    if (_symbolName) {
        NSImage *sym = dmg_symbol_image(_symbolName, 12.0, tint);
        if (sym) {
            NSRect sr = NSMakeRect(curX, pillRect.origin.y + floor((pillH - 13.0) * 0.5), 13.0, 13.0);
            [sym drawInRect:sr fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
        }
        curX += iconW + gap;
    }

    CGFloat textY = pillRect.origin.y + floor((pillH - textSz.height) * 0.5) + 0.5;
    [_badgeText drawAtPoint:NSMakePoint(curX, textY) withAttributes:attrs];
}
@end

/* -------------------------------------------------------------------------- */
/* GUI: Main Window Controller & AppDelegate                                  */
/* -------------------------------------------------------------------------- */

@interface DiskImageMounterController : NSObject <NSApplicationDelegate, NSWindowDelegate> {
    MountedDMGSession *_session;
    NSWindow *_window;
    NSView *_backdropView;
    NSTextField *_titleLabel;
    NSTextField *_subtitleLabel;
    DMGAppCardView *_appCard;
    NSTextField *_appNameLabel;
    NSTextField *_appMetaLabel;
    DMGArrowView *_arrowView;
    ApplicationsDropView *_dropTarget;
    NSTextField *_appsTitleLabel;
    NSTextField *_appsHintLabel;
    DMGArchBadgeView *_archBadgeView;
    NSProgressIndicator *_progressBar;
    NSTextField *_statusLabel;
    DMGDividerView *_footerDivider;
    NSButton *_installButton;
    NSButton *_openButton;
    NSButton *_pkgButton;
    NSButton *_ejectButton;
    NSString *_pendingOpenPath;
    BOOL _installing;
    BOOL _installed;
    double _smokeExitSeconds;
    BOOL _autoInstall;
    int _guiExitCode;
}
- (void)setInitialDMGPath:(NSString *)path;
- (void)setSmokeExitSeconds:(double)secs;
- (void)setAutoInstall:(BOOL)autoInstall;
- (int)guiExitCode;
- (void)startInstall:(id)sender;
- (void)openInstalledApp:(id)sender;
- (void)openNestedPackage:(id)sender;
- (void)ejectVolume:(id)sender;
- (void)handleDroppedAppURL:(NSURL *)url;
- (void)systemThemeDidChange:(NSNotification *)note;
@end

@implementation ApplicationsDropView

- (BOOL)isOpaque { return NO; }

- (void)setController:(DiskImageMounterController *)ctrl {
    _controller = ctrl;
}

- (void)setIsPackageHandoff:(BOOL)isPkg {
    _isPackageHandoff = isPkg;
    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    BOOL dark = dmg_view_is_dark(self);

    NSRect wellRect = NSInsetRect(b, _highlighted ? 1.5 : 0.5, _highlighted ? 1.5 : 0.5);
    NSBezierPath *well = [NSBezierPath bezierPathWithRoundedRect:wellRect xRadius:12.0 yRadius:12.0];
    if (_highlighted) {
        [dmg_color_alpha([NSColor controlAccentColor], dark ? 0.24 : 0.16) setFill];
    } else {
        [dmg_color_alpha([NSColor controlBackgroundColor], dark ? 0.42 : 0.62) setFill];
    }
    [well fill];

    if (_highlighted) {
        [[NSColor controlAccentColor] setStroke];
        [well setLineWidth:2.0];
    } else {
        [dmg_color_alpha(dmg_separator_color(), dark ? 0.85 : 0.72) setStroke];
        [well setLineWidth:1.0];
    }
    [well stroke];

    /* Centered 58x58 Applications folder / Installer icon tile */
    CGFloat iconDim = 58.0;
    NSRect iconRect = NSMakeRect(floor((b.size.width - iconDim) * 0.5), b.size.height - iconDim - 18.0, iconDim, iconDim);
    NSBezierPath *squircle = [NSBezierPath bezierPathWithRoundedRect:iconRect xRadius:14.0 yRadius:14.0];
    NSColor *accent = [NSColor controlAccentColor];
    [dmg_color_alpha(accent, dark ? 0.22 : 0.13) setFill];
    [squircle fill];
    [dmg_color_alpha(accent, dark ? 0.46 : 0.30) setStroke];
    [squircle setLineWidth:1.0];
    [squircle stroke];

    NSString *symName = _isPackageHandoff ? @"shippingbox.fill" : @"folder.fill";
    NSImage *sym = dmg_symbol_image(symName, 30.0, accent);
    if (sym) {
        NSRect symRect = NSMakeRect(iconRect.origin.x + 13.0, iconRect.origin.y + 13.0, 32.0, 32.0);
        [sym drawInRect:symRect fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
    }
}

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    NSPasteboard *pb = [sender draggingPasteboard];
    if ([[pb types] containsObject:NSPasteboardTypeFileURL]) {
        _highlighted = YES;
        [self setNeedsDisplay:YES];
        return NSDragOperationCopy;
    }
    return NSDragOperationNone;
}

- (void)draggingExited:(id<NSDraggingInfo>)sender {
    (void)sender;
    _highlighted = NO;
    [self setNeedsDisplay:YES];
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    _highlighted = NO;
    [self setNeedsDisplay:YES];
    NSPasteboard *pb = [sender draggingPasteboard];
    NSArray *urls = [pb readObjectsForClasses:@[[NSURL class]] options:nil];
    for (NSURL *u in urls) {
        [_controller handleDroppedAppURL:u];
        return YES;
    }
    return NO;
}

@end

static void gui_progress_cb(uint64_t copied, uint64_t total, void *ctx) {
    DiskImageMounterController *ctrl = (DiskImageMounterController *)ctx;
    double pct = (total > 0) ? ((double)copied * 100.0 / (double)total) : 100.0;
    NSString *msg = [NSString stringWithFormat:@"Copying %@ of %@ (%d%%)...",
                     format_bytes(copied), format_bytes(total), (int)pct];
    dispatch_async(dispatch_get_main_queue(), ^{
        [ctrl performSelector:@selector(updateProgressNumber:) withObject:[NSNumber numberWithDouble:pct]];
        [ctrl performSelector:@selector(updateStatusText:) withObject:msg];
    });
}

@implementation DiskImageMounterController

- (void)dealloc {
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
    [_session release];
    [_window release];
    [_pendingOpenPath release];
    [super dealloc];
}

- (void)setInitialDMGPath:(NSString *)path {
    [_pendingOpenPath release];
    _pendingOpenPath = [path copy];
}

- (void)setSmokeExitSeconds:(double)secs {
    _smokeExitSeconds = secs;
}

- (void)setAutoInstall:(BOOL)autoInstall {
    _autoInstall = autoInstall;
}

- (int)guiExitCode {
    return _guiExitCode;
}

- (void)updateProgressNumber:(NSNumber *)num {
    [_progressBar setDoubleValue:[num doubleValue]];
}

- (void)updateStatusText:(NSString *)text {
    [_statusLabel setStringValue:text ?: @""];
}

- (void)applySemanticColors {
    [_titleLabel setTextColor:[NSColor labelColor]];
    [_subtitleLabel setTextColor:[NSColor secondaryLabelColor]];
    [_appNameLabel setTextColor:[NSColor labelColor]];
    [_appMetaLabel setTextColor:[NSColor secondaryLabelColor]];
    [_appsTitleLabel setTextColor:[NSColor labelColor]];
    [_appsHintLabel setTextColor:[NSColor secondaryLabelColor]];
    [_statusLabel setTextColor:[NSColor secondaryLabelColor]];
}

- (void)applyThemeModeDark:(NSNumber *)darkObj {
    BOOL dark = darkObj ? [darkObj boolValue] : dmg_is_dark_mode();
    dmg_apply_appearance_dark(_window, dark);
    [self applySemanticColors];
    if (_window) {
        dmg_set_needs_display_recursive([_window contentView]);
        [[[_window contentView] superview] setNeedsDisplay:YES];
        [_window displayIfNeeded];
    }
}

- (void)systemThemeDidChange:(NSNotification *)note {
    (void)note;
    if ([NSThread isMainThread]) {
        [self applyThemeModeDark:nil];
    } else {
        [self performSelectorOnMainThread:@selector(applyThemeModeDark:) withObject:nil waitUntilDone:NO];
    }
}

- (void)configureArchBadge {
    BOOL pkgOnly = (_session && !_session->_appBundlePath && _session->_pkgPath != nil);
    if (_session && _session->_appBundlePath) {
        const char *found = _session->_archResult.found_archs;
        BOOL hasArm = (found && strstr(found, "arm64") != NULL);
        BOOL hasX86 = (found && strstr(found, "x86_64") != NULL);
        if (_session->_archResult.matches_host) {
            NSString *label = nil;
            if (hasArm && hasX86) {
                label = @"Universal (arm64 + x86_64)";
            } else if (hasArm) {
                label = @"EdenOS ARM64 (arm64)";
            } else if (hasX86) {
                label = @"EdenOS x86_64 (amd64)";
            } else {
                label = [NSString stringWithFormat:@"Native (%s)", found && found[0] ? found : _session->_archResult.expected_arch];
            }
            [_archBadgeView setBadgeText:label symbolName:@"checkmark.circle.fill" tone:1];
        } else {
            NSString *warn = (found && found[0])
                ? [NSString stringWithFormat:@"Architecture Mismatch (%s)", found]
                : @"Architecture Mismatch";
            [_archBadgeView setBadgeText:warn symbolName:@"exclamationmark.triangle.fill" tone:2];
        }
    } else if (pkgOnly) {
        [_archBadgeView setBadgeText:@"Installer Package — Ready for Installer.app"
                          symbolName:@"shippingbox.fill"
                                tone:3];
    } else {
        [_archBadgeView setBadgeText:@"No application bundle found on volume"
                          symbolName:@"info.circle"
                                tone:0];
    }
}

- (void)buildWindow {
    CGFloat winW = 560.0, winH = 380.0;
    NSRect screenRect = [[NSScreen mainScreen] visibleFrame];
    if (screenRect.size.width < winW || screenRect.size.height < winH) {
        screenRect = NSMakeRect(0, 0, 1280, 800);
    }
    CGFloat originX = floor(screenRect.origin.x + (screenRect.size.width - winW) * 0.5);
    CGFloat originY = floor(screenRect.origin.y + (screenRect.size.height - winH) * 0.5);

    NSUInteger style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
    _window = [[NSWindow alloc] initWithContentRect:NSMakeRect(originX, originY, winW, winH)
                                          styleMask:style
                                            backing:NSBackingStoreBuffered
                                              defer:NO];
    [_window setTitle:_session ? [NSString stringWithFormat:@"%@", _session->_volumeName]
                               : @"DiskImageMounter"];
    [_window setDelegate:self];
    dmg_apply_appearance(_window);

    /* Full-window frosted NSVisualEffectView backdrop */
    Class vevCls = NSClassFromString(@"NSVisualEffectView");
    if (!vevCls) vevCls = [NSView class];
    _backdropView = [[[vevCls alloc] initWithFrame:NSMakeRect(0, 0, winW, winH)] autorelease];
    if ([_backdropView respondsToSelector:@selector(setMaterial:)]) {
        [(NSVisualEffectView *)_backdropView setMaterial:NSVisualEffectMaterialWindowBackground];
        [(NSVisualEffectView *)_backdropView setBlendingMode:NSVisualEffectBlendingModeBehindWindow];
        [(NSVisualEffectView *)_backdropView setState:NSVisualEffectStateFollowsWindowActiveState];
    }
    [_window setContentView:_backdropView];

    BOOL pkgOnly = (_session && !_session->_appBundlePath && _session->_pkgPath != nil);

    /* Header */
    NSString *titleStr = (_session && _session->_appName)
        ? [NSString stringWithFormat:@"Install %@", _session->_appName]
        : (_session ? _session->_volumeName : @"Disk Image Mounter");
    _titleLabel = make_label(NSMakeRect(28, 332, winW - 56, 26), titleStr, 19.0, YES, kEdenCenterAlignment);
    [_titleLabel setFont:dmg_font(19.0, 0.30)];
    [_backdropView addSubview:_titleLabel];

    NSString *subStr = (_session && _session->_appBundlePath)
        ? [NSString stringWithFormat:@"Drag %@ into Applications or click Install below", [_session->_appBundlePath lastPathComponent]]
        : (_session ? [NSString stringWithFormat:@"Volume: %@  (%@)", _session->_volumeName, _session->_mountPoint]
                    : @"Open a .dmg disk image to mount and install applications.");
    _subtitleLabel = make_label(NSMakeRect(28, 308, winW - 56, 18), subStr, 12.0, NO, kEdenCenterAlignment);
    [_backdropView addSubview:_subtitleLabel];

    /* Centered Visual Drop Zone: [App Icon Card]  ->  [Applications Folder Target] */
    CGFloat cardW = 196.0, cardH = 140.0, arrowW = 64.0;
    CGFloat zoneW = cardW + arrowW + cardW;
    CGFloat zoneX = floor((winW - zoneW) * 0.5);
    CGFloat zoneY = 154.0;

    _appCard = [[[DMGAppCardView alloc] initWithFrame:NSMakeRect(zoneX, zoneY, cardW, cardH)] autorelease];
    [_appCard setIsPackage:pkgOnly];
    if (_session && _session->_appBundlePath) {
        [_appCard setBundleIcon:dmg_load_bundle_icon(_session->_appBundlePath)];
    }

    NSString *appDisplay = (_session && _session->_appBundlePath)
        ? [_session->_appBundlePath lastPathComponent]
        : (pkgOnly ? [_session->_pkgPath lastPathComponent] : @"No .app found");
    _appNameLabel = make_label(NSMakeRect(10, 36, cardW - 20, 20), appDisplay, 13.5, YES, kEdenCenterAlignment);
    [_appNameLabel setFont:dmg_font(13.5, 0.30)];
    [_appCard addSubview:_appNameLabel];

    NSString *metaDisplay = (_session && _session->_appBundlePath)
        ? [NSString stringWithFormat:@"v%@  ·  %@", _session->_appVersion ?: @"1.0", format_bytes(_session->_appSizeBytes)]
        : (pkgOnly ? @"Installer Package" : @"Empty volume");
    _appMetaLabel = make_label(NSMakeRect(10, 16, cardW - 20, 16), metaDisplay, 11.0, NO, kEdenCenterAlignment);
    [_appCard addSubview:_appMetaLabel];
    [_backdropView addSubview:_appCard];

    /* Center Arrow */
    _arrowView = [[[DMGArrowView alloc] initWithFrame:NSMakeRect(zoneX + cardW, zoneY + floor((cardH - 48.0) * 0.5), arrowW, 48.0)] autorelease];
    [_backdropView addSubview:_arrowView];

    /* Right Card: Applications Drop Target Well */
    _dropTarget = [[[ApplicationsDropView alloc] initWithFrame:NSMakeRect(zoneX + cardW + arrowW, zoneY, cardW, cardH)] autorelease];
    [_dropTarget setController:self];
    [_dropTarget setIsPackageHandoff:pkgOnly];
    [_dropTarget registerForDraggedTypes:@[NSPasteboardTypeFileURL]];

    _appsTitleLabel = make_label(NSMakeRect(10, 36, cardW - 20, 20),
                                 pkgOnly ? @"Installer.app" : @"Applications",
                                 13.5, YES, kEdenCenterAlignment);
    [_appsTitleLabel setFont:dmg_font(13.5, 0.30)];
    _appsHintLabel = make_label(NSMakeRect(10, 16, cardW - 20, 16),
                                pkgOnly ? @"Hands off to Installer" : @"Drop app here",
                                11.0, NO, kEdenCenterAlignment);
    [_dropTarget addSubview:_appsTitleLabel];
    [_dropTarget addSubview:_appsHintLabel];
    [_backdropView addSubview:_dropTarget];

    /* Centered Architecture Badge Pill */
    _archBadgeView = [[[DMGArchBadgeView alloc] initWithFrame:NSMakeRect(28, 118, winW - 56, 26)] autorelease];
    [self configureArchBadge];
    [_backdropView addSubview:_archBadgeView];

    /* Progress Bar + Status Caption */
    _progressBar = [[[NSProgressIndicator alloc] initWithFrame:NSMakeRect(28, 94, winW - 56, 12)] autorelease];
    [_progressBar setStyle:NSProgressIndicatorStyleBar];
    [_progressBar setIndeterminate:NO];
    [_progressBar setMinValue:0.0];
    [_progressBar setMaxValue:100.0];
    [_progressBar setDoubleValue:0.0];
    [_backdropView addSubview:_progressBar];

    _statusLabel = make_label(NSMakeRect(28, 70, winW - 56, 18),
                              pkgOnly ? @"Ready to open package in Installer.app" : @"Ready to install into /Applications",
                              11.5, NO, kEdenCenterAlignment);
    [_backdropView addSubview:_statusLabel];

    /* Bottom Action Bar Divider + Buttons */
    _footerDivider = [[[DMGDividerView alloc] initWithFrame:NSMakeRect(0, 58, winW, 1)] autorelease];
    [_backdropView addSubview:_footerDivider];

    _ejectButton = [[[NSButton alloc] initWithFrame:NSMakeRect(24, 15, 86, 28)] autorelease];
    [_ejectButton setTitle:@"Eject"];
    [_ejectButton setBezelStyle:NSBezelStyleRounded];
    [_ejectButton setTarget:self];
    [_ejectButton setAction:@selector(ejectVolume:)];
    [_backdropView addSubview:_ejectButton];

    if (_session && _session->_pkgPath) {
        _pkgButton = [[[NSButton alloc] initWithFrame:NSMakeRect(120, 15, 174, 28)] autorelease];
        [_pkgButton setTitle:@"Open Package Installer..."];
        [_pkgButton setBezelStyle:NSBezelStyleRounded];
        [_pkgButton setTarget:self];
        [_pkgButton setAction:@selector(openNestedPackage:)];
        [_backdropView addSubview:_pkgButton];
    }

    _openButton = [[[NSButton alloc] initWithFrame:NSMakeRect(winW - 24 - 182 - 10 - 82, 15, 82, 28)] autorelease];
    [_openButton setTitle:@"Open"];
    [_openButton setBezelStyle:NSBezelStyleRounded];
    [_openButton setTarget:self];
    [_openButton setAction:@selector(openInstalledApp:)];
    [_openButton setEnabled:NO];
    [_openButton setHidden:YES];
    [_backdropView addSubview:_openButton];

    _installButton = [[[NSButton alloc] initWithFrame:NSMakeRect(winW - 24 - 182, 15, 182, 28)] autorelease];
    [_installButton setTitle:@"Install to Applications"];
    [_installButton setBezelStyle:NSBezelStyleRounded];
    [_installButton setKeyEquivalent:@"\r"];
    [_installButton setTarget:self];
    [_installButton setAction:@selector(startInstall:)];
    BOOL canInstallApp = (_session && _session->_appBundlePath != nil && _session->_archResult.matches_host);
    [_installButton setEnabled:canInstallApp];
    [_backdropView addSubview:_installButton];

    [self applySemanticColors];
    [_window makeKeyAndOrderFront:nil];
    [_window displayIfNeeded];
}

- (void)openDMGPath:(NSString *)path {
    if (_session) {
        [_session ejectWithError:nil];
        [_session release];
        _session = nil;
    }
    _session = [[MountedDMGSession alloc] initWithSourcePath:path];
    NSString *err = nil;
    if (![_session mountWithError:&err]) {
        fprintf(stderr, "DiskImageMounter: mount failed: %s\n", [err UTF8String] ?: "unknown error");
    }
    if (_window) {
        [_window close];
        [_window release];
        _window = nil;
    }
    [self buildWindow];
}

- (void)smokeExitTimerFired:(NSTimer *)timer {
    (void)timer;
    NSRect f = (_window && [_window contentView]) ? [[_window contentView] bounds] : NSZeroRect;
    printf("DMG_GUI_SMOKE_OK volume=%s window=%dx%d app=%s pkg=%s arch_match=%d\n",
           (_session && _session->_volumeName) ? [_session->_volumeName UTF8String] : "none",
           (int)f.size.width, (int)f.size.height,
           (_session && _session->_appName) ? [_session->_appName UTF8String] : "none",
           (_session && _session->_pkgPath) ? [[_session->_pkgPath lastPathComponent] UTF8String] : "none",
           (_session && _session->_appBundlePath && _session->_archResult.matches_host) ? 1 : 0);
    fflush(stdout);
    if (_session && _session->_isMounted) {
        [_session ejectWithError:nil];
    }
    [NSApp terminate:nil];
}

- (void)autoInstallTimerFired:(NSTimer *)timer {
    (void)timer;
    NSRect f = (_window && [_window contentView]) ? [[_window contentView] bounds] : NSZeroRect;
    printf("DMG_GUI_WINDOW_READY volume=%s window=%dx%d\n",
           (_session && _session->_volumeName) ? [_session->_volumeName UTF8String] : "none",
           (int)f.size.width, (int)f.size.height);
    fflush(stdout);
    if (!_session || !_session->_isMounted) {
        _guiExitCode = 1;
        fflush(stdout); fflush(stderr);
        exit(_guiExitCode);
    }
    if (_session->_appBundlePath) {
        if (!_session->_archResult.matches_host) {
            printf("DMG_ARCH_CHECK expected=%s found=%s match=0 warning=%s\n",
                   _session->_archResult.expected_arch,
                   _session->_archResult.found_archs,
                   _session->_archResult.warning[0] ? _session->_archResult.warning : "mismatch");
            printf("DMG_ARCH_MISMATCH_BLOCKED expected=%s found=%s\n",
                   _session->_archResult.expected_arch,
                   _session->_archResult.found_archs);
            fflush(stdout);
            [_session ejectWithError:nil];
            printf("DMG_UNMOUNTED mount_point=%s ok=1\n", [_session->_mountPoint UTF8String]);
            fflush(stdout); fflush(stderr);
            _guiExitCode = 3;
            exit(_guiExitCode);
        }
        [self startInstall:nil];
    } else if (_session->_pkgPath) {
        [self openNestedPackage:nil];
    } else {
        fprintf(stderr, "DMG_GUI_INSTALL_ERROR: no .app or .pkg found on %s\n",
                [_session->_mountPoint UTF8String]);
        [_session ejectWithError:nil];
        _guiExitCode = 1;
        fflush(stdout); fflush(stderr);
        exit(_guiExitCode);
    }
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    [[NSDistributedNotificationCenter defaultCenter]
        addObserver:self
           selector:@selector(systemThemeDidChange:)
               name:@"AppleInterfaceThemeChangedNotification"
             object:nil];

    if (_pendingOpenPath) {
        [self openDMGPath:_pendingOpenPath];
    } else if (!_window) {
        [self buildWindow];
    }
    if (_autoInstall) {
        [NSTimer scheduledTimerWithTimeInterval:0.25
                                         target:self
                                       selector:@selector(autoInstallTimerFired:)
                                       userInfo:nil
                                        repeats:NO];
    } else if (_smokeExitSeconds > 0.0) {
        [NSTimer scheduledTimerWithTimeInterval:_smokeExitSeconds
                                         target:self
                                       selector:@selector(smokeExitTimerFired:)
                                       userInfo:nil
                                        repeats:NO];
    }
}

- (BOOL)application:(NSApplication *)sender openFile:(NSString *)filename {
    (void)sender;
    [self openDMGPath:filename];
    return YES;
}

- (void)application:(NSApplication *)application openURLs:(NSArray<NSURL *> *)urls {
    (void)application;
    if ([urls count] > 0) {
        [self openDMGPath:[[urls objectAtIndex:0] path]];
    }
}

- (void)handleDroppedAppURL:(NSURL *)url {
    if (_installing || !_session) return;
    NSString *p = [url path];
    if ([[p pathExtension] caseInsensitiveCompare:@"app"] == NSOrderedSame) {
        [_session->_appBundlePath release];
        _session->_appBundlePath = [p copy];
        [self startInstall:nil];
    }
}

- (void)startInstall:(id)sender {
    (void)sender;
    if (_installing || !_session || !_session->_appBundlePath) return;
    if (!_session->_archResult.matches_host) {
        [_statusLabel setStringValue:@"Blocked: architecture mismatch."];
        return;
    }
    _installing = YES;
    [_installButton setEnabled:NO];
    [_statusLabel setStringValue:@"Copying to /Applications..."];

    NSString *srcApp = [_session->_appBundlePath copy];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        char destApp[4096] = {0};
        char err[512] = {0};
        int rc = atomic_install_app_bundle([srcApp UTF8String], "/Applications",
                                           destApp, sizeof(destApp),
                                           gui_progress_cb, self,
                                           err, sizeof(err));
        OSStatus ls_rc = -1;
        if (rc == 0) {
            CFURLRef appURL = CFURLCreateFromFileSystemRepresentation(
                kCFAllocatorDefault, (const UInt8 *)destApp, (CFIndex)strlen(destApp), true);
            if (appURL) {
                ls_rc = LSRegisterURL(appURL, true);
                CFRelease(appURL);
            }
        }
        NSString *destStr = (rc == 0) ? [[NSString stringWithUTF8String:destApp] copy] : nil;
        NSString *errStr = [[NSString stringWithUTF8String:err[0] ? err : "Install failed"] copy];
        dispatch_async(dispatch_get_main_queue(), ^{
            _installing = NO;
            if (rc == 0 && destStr) {
                _installed = YES;
                [_session->_installedAppPath release];
                _session->_installedAppPath = [destStr copy];
                [_progressBar setDoubleValue:100.0];
                [_statusLabel setStringValue:[NSString stringWithFormat:@"Installed %@ to /Applications",
                                              [_session->_installedAppPath lastPathComponent]]];
                [_openButton setHidden:NO];
                [_openButton setEnabled:YES];
                [_installButton setTitle:@"Installed"];
                if (_autoInstall) {
                    printf("DMG_INSTALLED path=%s\n", [destStr UTF8String]);
                    printf("DMG_LS_REGISTER path=%s status=%d\n", [destStr UTF8String], (int)ls_rc);
                    printf("DMG_GUI_INSTALL_OK path=%s ls_rc=%d\n", [destStr UTF8String], (int)ls_rc);
                    BOOL ej = [_session ejectWithError:nil];
                    printf("DMG_UNMOUNTED mount_point=%s ok=%d\n", [_session->_mountPoint UTF8String], ej ? 1 : 0);
                    fflush(stdout);
                    _guiExitCode = (ls_rc == 0 && ej) ? 0 : 1;
                    fflush(stdout); fflush(stderr);
                    exit(_guiExitCode);
                }
            } else {
                [_statusLabel setStringValue:errStr ?: @"Install failed"];
                [_installButton setEnabled:YES];
                if (_autoInstall) {
                    fprintf(stderr, "DMG_GUI_INSTALL_ERROR: %s\n", [errStr UTF8String] ?: "unknown");
                    [_session ejectWithError:nil];
                    _guiExitCode = 1;
                    fflush(stdout); fflush(stderr);
                    exit(_guiExitCode);
                }
            }
            [destStr release];
            [errStr release];
        });
        [srcApp release];
    });
}

- (void)openInstalledApp:(id)sender {
    (void)sender;
    if (!_session || !_session->_installedAppPath) return;
    const char *p = [_session->_installedAppPath UTF8String];
    if (!p) return;
    CFURLRef u = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)p, (CFIndex)strlen(p), true);
    if (u) {
        LSOpenCFURLRef(u, NULL);
        CFRelease(u);
    }
}

- (void)openNestedPackage:(id)sender {
    (void)sender;
    if (_installing || !_session || !_session->_pkgPath) return;
    _installing = YES;
    [_pkgButton setEnabled:NO];
    [_statusLabel setStringValue:@"Handing off package to Installer.app..."];

    NSString *pkgCopy = [_session->_pkgPath copy];
    BOOL isAuto = _autoInstall;
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        const char *pkg = [pkgCopy UTF8String];
        int rc = -1;
        const char *instBin = "/System/Library/CoreServices/Installer.app/Contents/MacOS/Installer";
        if (access(instBin, X_OK) == 0) {
            printf("DMG_PKG_HANDOFF path=%s installer=%s\n", pkg, instBin);
            fflush(stdout);
            if (isAuto) {
                setenv("INSTALLER_GUI_AUTO_INSTALL", "1", 1);
            }
            char *argv[] = { (char *)instBin, (char *)pkg, NULL };
            rc = run_tool_wait(instBin, argv);
        } else if (access("/usr/sbin/installer", X_OK) == 0) {
            char *argv[] = { (char *)"/usr/sbin/installer", (char *)"-pkg", (char *)pkg,
                             (char *)"-target", (char *)"/", NULL };
            rc = run_tool_wait(argv[0], argv);
        } else if (access("/usr/bin/pkgutil", X_OK) == 0) {
            char tmp_dir[256];
            snprintf(tmp_dir, sizeof(tmp_dir), "/tmp/pkg-expand.%d", (int)getpid());
            char *argv[] = { (char *)"/usr/bin/pkgutil", (char *)"--expand", (char *)pkg, tmp_dir, NULL };
            rc = run_tool_wait(argv[0], argv);
        }
        dispatch_async(dispatch_get_main_queue(), ^{
            _installing = NO;
            [_pkgButton setEnabled:YES];
            if (rc == 0) {
                [_progressBar setDoubleValue:100.0];
                [_statusLabel setStringValue:@"Package installation completed."];
            } else {
                [_statusLabel setStringValue:[NSString stringWithFormat:@"Installer exited with code %d.", rc]];
            }
            if (isAuto) {
                printf("DMG_PKG_HANDOFF_DONE path=%s rc=%d\n", [pkgCopy UTF8String], rc);
                BOOL ej = [_session ejectWithError:nil];
                printf("DMG_UNMOUNTED mount_point=%s ok=%d\n", [_session->_mountPoint UTF8String], ej ? 1 : 0);
                fflush(stdout);
                _guiExitCode = (rc == 0 && ej) ? 0 : 1;
                fflush(stdout); fflush(stderr);
                exit(_guiExitCode);
            }
        });
        [pkgCopy release];
    });
}

- (void)ejectVolume:(id)sender {
    (void)sender;
    if (_session) {
        [_session ejectWithError:nil];
    }
    [NSApp terminate:nil];
}

- (void)windowWillClose:(NSNotification *)notification {
    (void)notification;
    if (_session && _session->_isMounted) {
        [_session ejectWithError:nil];
    }
    [NSApp terminate:nil];
}

@end

/* -------------------------------------------------------------------------- */
/* Headless / CLI Mode (for automated verification gates & scripting)         */
/* -------------------------------------------------------------------------- */

static void cli_progress_cb(uint64_t copied, uint64_t total, void *ctx) {
    (void)ctx;
    int pct = (total > 0) ? (int)((copied * 100ULL) / total) : 100;
    if (pct > 100) pct = 100;
    printf("DMG_PROGRESS %llu/%llu (%d%%)\n",
           (unsigned long long)copied, (unsigned long long)total, pct);
    fflush(stdout);
}

static int run_headless_eject(const char *target) {
    if (!target || !target[0]) {
        fprintf(stderr, "DiskImageMounter: --eject requires a volume or device path\n");
        return 2;
    }
    if (strncmp(target, "/dev/disk", 9) == 0) {
        int rc = da_unmount_bsd_device(target);
        printf("DMG_EJECT target=%s rc=%d\n", target, rc);
        return rc == 0 ? 0 : 1;
    }
    if (strncmp(target, "/Volumes/", 9) == 0 && target[9] != '\0') {
        struct statfs st;
        int rc = 0;
        if (statfs(target, &st) == 0 && strcmp(st.f_mntonname, target) == 0) {
            rc = unmount(target, 0);
            if (rc != 0) rc = unmount(target, MNT_FORCE);
            if (rc == 0) rmdir(target);
        } else {
            rc = remove_tree(target);
        }
        printf("DMG_EJECT target=%s rc=%d\n", target, rc);
        return rc == 0 ? 0 : 1;
    }
    fprintf(stderr, "DiskImageMounter: refusing to eject path outside /Volumes or /dev/disk: %s\n", target);
    return 1;
}

static int run_headless_mode(const char *dmg_path,
                             bool do_install,
                             bool mount_only,
                             bool allow_wrong_arch,
                             const char *install_dir) {
    MountedDMGSession *sess = [[MountedDMGSession alloc] initWithSourcePath:[NSString stringWithUTF8String:dmg_path]];
    NSString *err = nil;
    if (![sess mountWithError:&err]) {
        fprintf(stderr, "DMG_MOUNT_ERROR: %s\n", [err UTF8String] ?: "unknown");
        [sess release];
        return 1;
    }

    printf("DMG_MOUNTED volume=%s mount_point=%s fuse=%d fs=%s\n",
           [sess->_volumeName UTF8String], [sess->_mountPoint UTF8String],
           sess->_isFUSEBacked ? 1 : 0,
           sess->_fsType ? [sess->_fsType UTF8String] : "hfs");

    if (sess->_appBundlePath) {
        printf("DMG_APP_FOUND name=%s path=%s version=%s bytes=%llu\n",
               [sess->_appName UTF8String],
               [sess->_appBundlePath UTF8String],
               [sess->_appVersion UTF8String],
               (unsigned long long)sess->_appSizeBytes);
        printf("DMG_ARCH_CHECK expected=%s found=%s match=%d warning=%s\n",
               sess->_archResult.expected_arch,
               sess->_archResult.found_archs,
               sess->_archResult.matches_host ? 1 : 0,
               sess->_archResult.warning[0] ? sess->_archResult.warning : "none");
    }
    if (sess->_pkgPath) {
        printf("DMG_PKG_FOUND path=%s\n", [sess->_pkgPath UTF8String]);
    }
    fflush(stdout);

    if (mount_only) {
        [sess release];
        return 0;
    }

    int rc = 0;
    if (do_install) {
        if (!sess->_appBundlePath && sess->_pkgPath) {
            const char *inst_bin = "/System/Library/CoreServices/Installer.app/Contents/MacOS/Installer";
            const char *pkg_p = [sess->_pkgPath UTF8String];
            if (access(inst_bin, X_OK) != 0) {
                fprintf(stderr, "DMG_INSTALL_ERROR: Installer.app not found at %s\n", inst_bin);
                rc = 1;
            } else {
                printf("DMG_PKG_HANDOFF path=%s installer=%s\n", pkg_p, inst_bin);
                fflush(stdout);
                char *argv[] = { (char *)inst_bin, (char *)"--install", (char *)pkg_p, NULL };
                int prc = run_tool_wait(inst_bin, argv);
                printf("DMG_PKG_HANDOFF_DONE path=%s rc=%d\n", pkg_p, prc);
                fflush(stdout);
                rc = (prc == 0) ? 0 : 1;
            }
        } else if (!sess->_appBundlePath) {
            fprintf(stderr, "DMG_INSTALL_ERROR: no .app or .pkg found on %s\n", [sess->_mountPoint UTF8String]);
            rc = 1;
        } else if (!sess->_archResult.matches_host && !allow_wrong_arch) {
            printf("DMG_ARCH_MISMATCH_BLOCKED expected=%s found=%s\n",
                   sess->_archResult.expected_arch, sess->_archResult.found_archs);
            rc = 3;
        } else {
            char dest_app[4096] = {0};
            char copy_err[512] = {0};
            if (atomic_install_app_bundle([sess->_appBundlePath UTF8String],
                                          install_dir,
                                          dest_app, sizeof(dest_app),
                                          cli_progress_cb, NULL,
                                          copy_err, sizeof(copy_err)) != 0) {
                fprintf(stderr, "DMG_INSTALL_ERROR: %s\n", copy_err);
                rc = 1;
            } else {
                printf("DMG_INSTALLED path=%s\n", dest_app);
                OSStatus ls_rc = -1;
                CFURLRef appURL = CFURLCreateFromFileSystemRepresentation(
                    kCFAllocatorDefault, (const UInt8 *)dest_app, (CFIndex)strlen(dest_app), true);
                if (appURL) {
                    ls_rc = LSRegisterURL(appURL, true);
                    CFRelease(appURL);
                }
                printf("DMG_LS_REGISTER path=%s status=%d\n", dest_app, (int)ls_rc);
                if (ls_rc != 0) {
                    rc = 1;
                }
            }
        }
    }

    NSString *ejectErr = nil;
    BOOL ejected = [sess ejectWithError:&ejectErr];
    printf("DMG_UNMOUNTED mount_point=%s ok=%d\n",
           [sess->_mountPoint UTF8String], ejected ? 1 : 0);
    fflush(stdout);

    [sess release];
    return rc;
}

static void print_usage(void) {
    printf("Usage: DiskImageMounter [--install | --mount-only | --eject <vol>] "
           "[--install-to <dir>] [--allow-wrong-arch] <image.dmg | /dev/diskN>\n");
}

int main(int argc, const char *argv[]) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    if (argc == 4 && strcmp(argv[1], "--fuse-serve") == 0) {
        int frc = dmg_fuse_serve(argv[2], argv[3], false);
        [pool release];
        return frc;
    }

    bool opt_install = false;
    bool opt_mount_only = false;
    bool opt_eject = false;
    bool opt_allow_wrong_arch = false;
    const char *install_dir = "/Applications";
    const char *target = NULL;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            print_usage();
            [pool release];
            return 0;
        } else if (strcmp(a, "--install") == 0) {
            opt_install = true;
        } else if (strcmp(a, "--mount-only") == 0) {
            opt_mount_only = true;
        } else if (strcmp(a, "--eject") == 0) {
            opt_eject = true;
        } else if (strcmp(a, "--allow-wrong-arch") == 0) {
            opt_allow_wrong_arch = true;
        } else if (strcmp(a, "--install-to") == 0 && i + 1 < argc) {
            install_dir = argv[++i];
        } else if (a[0] == '-') {
            /* Ignore macOS LaunchServices -psn_* arguments */
            if (strncmp(a, "-psn_", 5) == 0) continue;
            fprintf(stderr, "DiskImageMounter: unknown option %s\n", a);
            [pool release];
            return 2;
        } else {
            target = a;
        }
    }

    if (opt_eject) {
        int rc = run_headless_eject(target);
        [pool release];
        return rc;
    }

    if (opt_install || opt_mount_only) {
        if (!target) {
            fprintf(stderr, "DiskImageMounter: missing .dmg path\n");
            [pool release];
            return 2;
        }
        int rc = run_headless_mode(target, opt_install, opt_mount_only, opt_allow_wrong_arch, install_dir);
        [pool release];
        return rc;
    }

    /* Interactive AppKit GUI mode */
    NSApplication *app = [NSApplication sharedApplication];
    DiskImageMounterController *ctrl = [[DiskImageMounterController alloc] init];
    if (target) {
        [ctrl setInitialDMGPath:[NSString stringWithUTF8String:target]];
    }
    const char *smoke_env = getenv("DMG_MOUNTER_GUI_SMOKE_SECS");
    if (smoke_env && smoke_env[0]) {
        double secs = atof(smoke_env);
        if (secs > 0.0) [ctrl setSmokeExitSeconds:secs];
    }
    const char *auto_env = getenv("DMG_MOUNTER_GUI_AUTO_INSTALL");
    if (auto_env && strcmp(auto_env, "1") == 0) {
        [ctrl setAutoInstall:YES];
    }
    [app setDelegate:ctrl];
    [app run];

    int exit_rc = [ctrl guiExitCode];
    [ctrl release];
    [pool release];
    return exit_rc;
}
