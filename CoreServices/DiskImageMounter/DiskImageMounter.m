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

#include "hfs_extract.h"
#include "macho_arch.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
    BOOL _isDABacked;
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

    /* Case 2: .dmg / raw HFS+ image file */
    if (access(src, R_OK) != 0) {
        if (outError) *outError = [NSString stringWithFormat:@"Cannot read disk image: %@", _sourcePath];
        return NO;
    }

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
        /* Only remove staging directories strictly inside /Volumes/ */
        const char *mp = [_mountPoint UTF8String];
        if (mp && strncmp(mp, "/Volumes/", 9) == 0 && mp[9] != '\0') {
            if (remove_tree(mp) != 0) {
                ok = NO;
                if (outError) *outError = [NSString stringWithFormat:@"Failed to remove %@", _mountPoint];
            }
        }
    }
    if (ok) _isMounted = NO;
    return ok;
}

@end

/* -------------------------------------------------------------------------- */
/* GUI: Applications Drop Target View                                         */
/* -------------------------------------------------------------------------- */

@class DiskImageMounterController;

@interface ApplicationsDropView : NSView {
    DiskImageMounterController *_controller;
    BOOL _highlighted;
}
- (void)setController:(DiskImageMounterController *)ctrl;
@end

/* -------------------------------------------------------------------------- */
/* GUI: Main Window Controller & AppDelegate                                  */
/* -------------------------------------------------------------------------- */

@interface DiskImageMounterController : NSObject <NSApplicationDelegate, NSWindowDelegate> {
    MountedDMGSession *_session;
    NSWindow *_window;
    NSTextField *_titleLabel;
    NSTextField *_subtitleLabel;
    NSTextField *_appNameLabel;
    NSTextField *_appMetaLabel;
    NSTextField *_archBadgeLabel;
    NSProgressIndicator *_progressBar;
    NSTextField *_statusLabel;
    NSButton *_installButton;
    NSButton *_openButton;
    NSButton *_pkgButton;
    NSButton *_ejectButton;
    ApplicationsDropView *_dropTarget;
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
@end

@implementation ApplicationsDropView

- (void)setController:(DiskImageMounterController *)ctrl {
    _controller = ctrl;
}

- (void)drawRect:(NSRect)dirtyRect {
    [super drawRect:dirtyRect];
    NSRect bounds = [self bounds];
    if (_highlighted) {
        [[NSColor colorWithCalibratedRed:0.18 green:0.49 blue:0.96 alpha:0.18] setFill];
    } else {
        [[NSColor colorWithCalibratedRed:0.94 green:0.95 blue:0.97 alpha:1.0] setFill];
    }
    NSRectFill(bounds);

    if (_highlighted) {
        [[NSColor colorWithCalibratedRed:0.18 green:0.49 blue:0.96 alpha:0.9] setStroke];
    } else {
        [[NSColor colorWithCalibratedRed:0.78 green:0.80 blue:0.84 alpha:1.0] setStroke];
    }
    NSFrameRectWithWidth(NSInsetRect(bounds, 1.0, 1.0), _highlighted ? 2.0 : 1.0);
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

static NSString *format_bytes(uint64_t bytes) {
    if (bytes >= 1024ULL * 1024ULL) {
        return [NSString stringWithFormat:@"%.1f MB", (double)bytes / (1024.0 * 1024.0)];
    } else if (bytes >= 1024ULL) {
        return [NSString stringWithFormat:@"%.1f KB", (double)bytes / 1024.0];
    }
    return [NSString stringWithFormat:@"%llu B", (unsigned long long)bytes];
}

static NSTextField *make_label(NSRect frame, NSString *text, CGFloat fontSize, BOOL bold, NSTextAlignment align) {
    NSTextField *tf = [[NSTextField alloc] initWithFrame:frame];
    [tf setStringValue:text ?: @""];
    [tf setBezeled:NO];
    [tf setDrawsBackground:NO];
    [tf setEditable:NO];
    [tf setSelectable:NO];
    [tf setAlignment:align];
    [tf setFont:(bold ? [NSFont boldSystemFontOfSize:fontSize] : [NSFont systemFontOfSize:fontSize])];
    return [tf autorelease];
}

static void gui_progress_cb(uint64_t copied, uint64_t total, void *ctx) {
    DiskImageMounterController *ctrl = (DiskImageMounterController *)ctx;
    double pct = (total > 0) ? ((double)copied * 100.0 / (double)total) : 100.0;
    NSString *msg = [NSString stringWithFormat:@"Copying %@ of %@ (%d%%)",
                     format_bytes(copied), format_bytes(total), (int)pct];
    dispatch_async(dispatch_get_main_queue(), ^{
        [ctrl performSelector:@selector(updateProgressNumber:) withObject:[NSNumber numberWithDouble:pct]];
        [ctrl performSelector:@selector(updateStatusText:) withObject:msg];
    });
}

@implementation DiskImageMounterController

- (void)dealloc {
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

- (void)buildWindow {
    NSRect frame = NSMakeRect(220, 220, 540, 360);
    NSUInteger style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
    _window = [[NSWindow alloc] initWithContentRect:frame
                                          styleMask:style
                                            backing:NSBackingStoreBuffered
                                              defer:NO];
    [_window setTitle:_session ? [NSString stringWithFormat:@"%@ — DiskImageMounter", _session->_volumeName]
                               : @"DiskImageMounter"];
    [_window setDelegate:self];

    NSView *root = [_window contentView];

    /* Header */
    NSString *titleStr = _session && _session->_appName
        ? [NSString stringWithFormat:@"Install %@", _session->_appName]
        : (_session ? _session->_volumeName : @"Disk Image Mounter");
    _titleLabel = make_label(NSMakeRect(24, 308, 492, 28), titleStr, 18.0, YES, NSTextAlignmentLeft);
    [root addSubview:_titleLabel];

    NSString *subStr = _session
        ? [NSString stringWithFormat:@"Volume: %@  (%@)", _session->_volumeName, _session->_mountPoint]
        : @"Open a .dmg disk image to mount and install applications.";
    _subtitleLabel = make_label(NSMakeRect(24, 286, 492, 18), subStr, 12.0, NO, NSTextAlignmentLeft);
    [_subtitleLabel setTextColor:[NSColor secondaryLabelColor]];
    [root addSubview:_subtitleLabel];

    /* Left Card: Source .app or nested .pkg */
    BOOL pkgOnly = (_session && !_session->_appBundlePath && _session->_pkgPath != nil);
    NSView *appCard = [[[NSView alloc] initWithFrame:NSMakeRect(24, 152, 210, 120)] autorelease];
    NSTextField *appIconText = make_label(NSMakeRect(0, 68, 210, 36), pkgOnly ? @"[ PKG ]" : @"[ APP ]", 20.0, YES, NSTextAlignmentCenter);
    [appCard addSubview:appIconText];

    NSString *appDisplay = (_session && _session->_appBundlePath)
        ? [_session->_appBundlePath lastPathComponent]
        : (pkgOnly ? [_session->_pkgPath lastPathComponent] : @"No .app found");
    _appNameLabel = make_label(NSMakeRect(8, 38, 194, 22), appDisplay, 14.0, YES, NSTextAlignmentCenter);
    [appCard addSubview:_appNameLabel];

    NSString *metaDisplay = (_session && _session->_appBundlePath)
        ? [NSString stringWithFormat:@"v%@ • %@", _session->_appVersion ?: @"1.0", format_bytes(_session->_appSizeBytes)]
        : (pkgOnly ? @"Installer Package" : @"");
    _appMetaLabel = make_label(NSMakeRect(8, 16, 194, 18), metaDisplay, 11.0, NO, NSTextAlignmentCenter);
    [_appMetaLabel setTextColor:[NSColor secondaryLabelColor]];
    [appCard addSubview:_appMetaLabel];
    [root addSubview:appCard];

    /* Center Arrow */
    NSTextField *arrow = make_label(NSMakeRect(240, 194, 60, 36), @"▸", 28.0, YES, NSTextAlignmentCenter);
    [root addSubview:arrow];

    /* Right Card: Applications Drop Target */
    _dropTarget = [[[ApplicationsDropView alloc] initWithFrame:NSMakeRect(306, 152, 210, 120)] autorelease];
    [_dropTarget setController:self];
    [_dropTarget registerForDraggedTypes:@[NSPasteboardTypeFileURL]];
    NSTextField *appsIcon = make_label(NSMakeRect(0, 68, 210, 36), pkgOnly ? @"[ Installer.app ]" : @"[ /Applications ]", 16.0, YES, NSTextAlignmentCenter);
    NSTextField *appsTitle = make_label(NSMakeRect(8, 38, 194, 22), pkgOnly ? @"Package Installer" : @"Applications", 14.0, YES, NSTextAlignmentCenter);
    NSTextField *appsHint = make_label(NSMakeRect(8, 16, 194, 18), pkgOnly ? @"Hands off to Installer.app" : @"Drop app here or click Install", 11.0, NO, NSTextAlignmentCenter);
    [appsHint setTextColor:[NSColor secondaryLabelColor]];
    [_dropTarget addSubview:appsIcon];
    [_dropTarget addSubview:appsTitle];
    [_dropTarget addSubview:appsHint];
    [root addSubview:_dropTarget];

    /* Mach-O Architecture Badge */
    NSString *archMsg = @"";
    NSColor *archColor = [NSColor secondaryLabelColor];
    if (_session && _session->_appBundlePath) {
        if (_session->_archResult.matches_host) {
            archMsg = [NSString stringWithFormat:@"Native %s executable verified (%s)",
                       _session->_archResult.expected_arch, _session->_archResult.found_archs];
            archColor = [NSColor colorWithCalibratedRed:0.10 green:0.55 blue:0.24 alpha:1.0];
        } else {
            archMsg = [NSString stringWithFormat:@"Warning: %s",
                       _session->_archResult.warning[0] ? _session->_archResult.warning : "Architecture mismatch"];
            archColor = [NSColor colorWithCalibratedRed:0.80 green:0.42 blue:0.05 alpha:1.0];
        }
    } else if (pkgOnly) {
        archMsg = @"Nested installer package detected — ready to hand off to Installer.app";
        archColor = [NSColor colorWithCalibratedRed:0.10 green:0.45 blue:0.88 alpha:1.0];
    }
    _archBadgeLabel = make_label(NSMakeRect(24, 120, 492, 20), archMsg, 12.0, YES, NSTextAlignmentLeft);
    [_archBadgeLabel setTextColor:archColor];
    [root addSubview:_archBadgeLabel];

    /* Progress Bar + Status */
    _progressBar = [[[NSProgressIndicator alloc] initWithFrame:NSMakeRect(24, 92, 492, 18)] autorelease];
    [_progressBar setIndeterminate:NO];
    [_progressBar setMinValue:0.0];
    [_progressBar setMaxValue:100.0];
    [_progressBar setDoubleValue:0.0];
    [root addSubview:_progressBar];

    _statusLabel = make_label(NSMakeRect(24, 68, 492, 18),
                              pkgOnly ? @"Ready to launch Installer.app." : @"Ready to install into /Applications.",
                              11.5, NO, NSTextAlignmentLeft);
    [_statusLabel setTextColor:[NSColor secondaryLabelColor]];
    [root addSubview:_statusLabel];

    /* Action Buttons */
    _ejectButton = [[[NSButton alloc] initWithFrame:NSMakeRect(24, 20, 96, 32)] autorelease];
    [_ejectButton setTitle:@"Eject"];
    [_ejectButton setBezelStyle:NSBezelStyleRounded];
    [_ejectButton setTarget:self];
    [_ejectButton setAction:@selector(ejectVolume:)];
    [root addSubview:_ejectButton];

    if (_session && _session->_pkgPath) {
        _pkgButton = [[[NSButton alloc] initWithFrame:NSMakeRect(130, 20, 178, 32)] autorelease];
        [_pkgButton setTitle:@"Open Package Installer..."];
        [_pkgButton setBezelStyle:NSBezelStyleRounded];
        [_pkgButton setTarget:self];
        [_pkgButton setAction:@selector(openNestedPackage:)];
        [root addSubview:_pkgButton];
    }

    _openButton = [[[NSButton alloc] initWithFrame:NSMakeRect(318, 20, 92, 32)] autorelease];
    [_openButton setTitle:@"Open"];
    [_openButton setBezelStyle:NSBezelStyleRounded];
    [_openButton setTarget:self];
    [_openButton setAction:@selector(openInstalledApp:)];
    [_openButton setEnabled:NO];
    [root addSubview:_openButton];

    _installButton = [[[NSButton alloc] initWithFrame:NSMakeRect(416, 20, 100, 32)] autorelease];
    [_installButton setTitle:@"Install"];
    [_installButton setBezelStyle:NSBezelStyleRounded];
    [_installButton setKeyEquivalent:@"\r"];
    [_installButton setTarget:self];
    [_installButton setAction:@selector(startInstall:)];
    BOOL canInstallApp = (_session && _session->_appBundlePath != nil && _session->_archResult.matches_host);
    [_installButton setEnabled:canInstallApp];
    [root addSubview:_installButton];

    [_window makeKeyAndOrderFront:nil];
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
    [_statusLabel setStringValue:@"Installing into /Applications..."];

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
                [_statusLabel setStringValue:[NSString stringWithFormat:@"Installed %@ (LaunchServices rc=%d).",
                                              [_session->_installedAppPath lastPathComponent], (int)ls_rc]];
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
        int rc = remove_tree(target);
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

    printf("DMG_MOUNTED volume=%s mount_point=%s\n",
           [sess->_volumeName UTF8String], [sess->_mountPoint UTF8String]);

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
