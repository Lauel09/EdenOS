/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/*
 * Dock file transfer and Trash operations backed by NSFileManager so Dock and
 * Atlas (FLFileOps) share a single race-safe, metadata-preserving implementation.
 */

#include "DockTrash.h"

#import <Foundation/Foundation.h>

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

bool dock_trash_dir_path(char *out, size_t out_sz) {
    if (!out || out_sz == 0)
        return false;
    const char *home = getenv("HOME");
    if (!home || !home[0])
        home = "/var/root";
    int n = snprintf(out, out_sz, "%s/.Trash", home);
    if (n <= 0 || (size_t)n >= out_sz)
        return false;
    (void)mkdir(out, 0700);
    return true;
}

int dock_trash_count_items(const char *trash_dir) {
    if (!trash_dir || !trash_dir[0])
        return 0;
    DIR *dir = opendir(trash_dir);
    if (!dir)
        return 0;
    int count = 0;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0 ||
            strcmp(de->d_name, ".DS_Store") == 0)
            continue;
        count++;
    }
    closedir(dir);
    return count;
}

static bool dock_clean_src_path(const char *src_path, char *out, size_t out_sz) {
    if (!src_path || !src_path[0] || strcmp(src_path, "/") == 0)
        return false;
    size_t slen = strlen(src_path);
    if (slen >= out_sz)
        return false;
    memcpy(out, src_path, slen + 1);
    while (slen > 1 && out[slen - 1] == '/')
        out[--slen] = '\0';
    return slen > 0;
}

static bool dock_same_parent_dir(const char *clean_src, const char *dst_dir) {
    char parent[PATH_MAX];
    const char *slash = strrchr(clean_src, '/');
    if (!slash)
        return false;
    if (slash == clean_src) {
        snprintf(parent, sizeof(parent), "/");
    } else {
        size_t plen = (size_t)(slash - clean_src);
        if (plen >= sizeof(parent))
            return false;
        memcpy(parent, clean_src, plen);
        parent[plen] = '\0';
    }
    char rparent[PATH_MAX], rdst[PATH_MAX];
    if (!realpath(parent, rparent) || !realpath(dst_dir, rdst))
        return false;
    return strcmp(rparent, rdst) == 0;
}

static bool dock_is_self_or_descendant(const char *clean_src, const char *dst_dir) {
    char rsrc[PATH_MAX], rdst[PATH_MAX];
    if (!realpath(clean_src, rsrc) || !realpath(dst_dir, rdst))
        return false;
    size_t rslen = strlen(rsrc);
    return (strcmp(rsrc, rdst) == 0 ||
            (strncmp(rdst, rsrc, rslen) == 0 && rdst[rslen] == '/'));
}

static bool dock_is_eexist_error(NSError *err) {
    if (!err)
        return false;
    if ([[err domain] isEqualToString:NSPOSIXErrorDomain] && [err code] == EEXIST)
        return true;
    if ([[err domain] isEqualToString:NSCocoaErrorDomain] && [err code] == NSFileWriteFileExistsError)
        return true;
    return false;
}

static bool dock_transfer_item_nsfm(const char *src_path, const char *dst_dir, bool is_copy,
                                    char *out_dest, size_t out_dest_sz) {
    if (out_dest && out_dest_sz > 0)
        out_dest[0] = '\0';
    if (!src_path || !src_path[0] || !dst_dir || !dst_dir[0])
        return false;

    char clean_src[PATH_MAX];
    if (!dock_clean_src_path(src_path, clean_src, sizeof(clean_src)))
        return false;

    struct stat src_st;
    if (lstat(clean_src, &src_st) != 0)
        return false;

    (void)mkdir(dst_dir, 0700);
    struct stat dst_st;
    if (stat(dst_dir, &dst_st) != 0 || !S_ISDIR(dst_st.st_mode))
        return false;

    /* Moving an item into the directory it already resides in is a no-op. */
    if (!is_copy && dock_same_parent_dir(clean_src, dst_dir)) {
        if (out_dest && out_dest_sz > 0) {
            if (strlen(clean_src) < out_dest_sz)
                snprintf(out_dest, out_dest_sz, "%s", clean_src);
        }
        return true;
    }

    if (dock_is_self_or_descendant(clean_src, dst_dir))
        return false;

    const char *slash = strrchr(clean_src, '/');
    const char *base = slash ? (slash + 1) : clean_src;
    if (!base[0] || strcmp(base, ".") == 0 || strcmp(base, "..") == 0)
        return false;

    bool ok = false;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *srcStr = [NSString stringWithUTF8String:clean_src];
    NSString *dstDirStr = [NSString stringWithUTF8String:dst_dir];
    NSString *baseStr = [NSString stringWithUTF8String:base];
    NSString *stem = [baseStr stringByDeletingPathExtension];
    NSString *ext = [baseStr pathExtension];

    for (int attempt = 1; attempt <= 9999; attempt++) {
        NSString *candName = baseStr;
        if (attempt > 1) {
            candName = ([ext length] > 0 && [stem length] > 0)
                           ? [NSString stringWithFormat:@"%@ %d.%@", stem, attempt, ext]
                           : [NSString stringWithFormat:@"%@ %d", baseStr, attempt];
        }
        NSString *targetStr = [dstDirStr stringByAppendingPathComponent:candName];
        NSError *err = nil;
        BOOL transferred = is_copy ? [fm copyItemAtPath:srcStr toPath:targetStr error:&err]
                                   : [fm moveItemAtPath:srcStr toPath:targetStr error:&err];
        if (transferred) {
            if (out_dest && out_dest_sz > 0) {
                const char *utf8 = [targetStr fileSystemRepresentation];
                if (utf8 && strlen(utf8) < out_dest_sz)
                    snprintf(out_dest, out_dest_sz, "%s", utf8);
            }
            ok = true;
            break;
        }
        if (dock_is_eexist_error(err))
            continue;
        fprintf(stderr, "DOCK: %s failed src=%s dst=%s err=%s\n", is_copy ? "copy" : "move",
                clean_src, [targetStr UTF8String] ?: "", [[err description] UTF8String] ?: "unknown");
        break;
    }

    [pool release];
    return ok;
}

bool dock_move_item_to_dir(const char *src_path, const char *dst_dir, char *out_dest,
                           size_t out_dest_sz) {
    return dock_transfer_item_nsfm(src_path, dst_dir, false, out_dest, out_dest_sz);
}

bool dock_copy_item_to_dir(const char *src_path, const char *dst_dir, char *out_dest,
                           size_t out_dest_sz) {
    return dock_transfer_item_nsfm(src_path, dst_dir, true, out_dest, out_dest_sz);
}

bool dock_trash_move_item(const char *src_path, const char *trash_dir, char *out_dest,
                          size_t out_dest_sz) {
    if (out_dest && out_dest_sz > 0)
        out_dest[0] = '\0';
    if (!src_path || !src_path[0] || !trash_dir || !trash_dir[0])
        return false;

    char clean_src[PATH_MAX];
    if (!dock_clean_src_path(src_path, clean_src, sizeof(clean_src)))
        return false;

    /* Item already inside Trash: do nothing (never rename to "item 2" or delete). */
    if (dock_same_parent_dir(clean_src, trash_dir)) {
        if (out_dest && out_dest_sz > 0 && strlen(clean_src) < out_dest_sz)
            snprintf(out_dest, out_dest_sz, "%s", clean_src);
        return true;
    }

    /* When targeting the user's real ~/.Trash, use the shared NSFileManager
     * trashItemAtURL:resultingItemURL:error: implementation (shared with Atlas). */
    char default_trash[PATH_MAX];
    char rtarget[PATH_MAX], rdefault[PATH_MAX];
    if (dock_trash_dir_path(default_trash, sizeof(default_trash)) &&
        realpath(trash_dir, rtarget) && realpath(default_trash, rdefault) &&
        strcmp(rtarget, rdefault) == 0) {
        bool ok = false;
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        NSURL *srcURL = [NSURL fileURLWithPath:[NSString stringWithUTF8String:clean_src]];
        NSURL *resURL = nil;
        NSError *err = nil;
        if ([[NSFileManager defaultManager] trashItemAtURL:srcURL
                                          resultingItemURL:&resURL
                                                     error:&err]) {
            if (out_dest && out_dest_sz > 0 && resURL != nil) {
                const char *utf8 = [[resURL path] fileSystemRepresentation];
                if (utf8 && strlen(utf8) < out_dest_sz)
                    snprintf(out_dest, out_dest_sz, "%s", utf8);
            }
            ok = true;
        } else {
            fprintf(stderr, "DOCK: trashItemAtURL failed src=%s err=%s\n", clean_src,
                    [[err description] UTF8String] ?: "unknown");
        }
        [pool release];
        return ok;
    }

    return dock_transfer_item_nsfm(clean_src, trash_dir, false, out_dest, out_dest_sz);
}

bool dock_trash_transfer_items(const char *const *paths, int count, const char *dst_dir,
                               bool is_copy, bool is_trash) {
    if (!paths || count <= 0 || !dst_dir || !dst_dir[0])
        return false;
    bool all_ok = true;
    for (int i = 0; i < count; i++) {
        bool item_ok = false;
        if (paths[i] && paths[i][0]) {
            if (is_trash)
                item_ok = dock_trash_move_item(paths[i], dst_dir, NULL, 0);
            else if (is_copy)
                item_ok = dock_copy_item_to_dir(paths[i], dst_dir, NULL, 0);
            else
                item_ok = dock_move_item_to_dir(paths[i], dst_dir, NULL, 0);
        }
        if (!item_ok)
            all_ok = false;
    }
    return all_ok;
}

bool dock_trash_empty_dir(const char *trash_dir) {
    if (!trash_dir || !trash_dir[0] || strcmp(trash_dir, "/") == 0)
        return false;
    bool all_ok = true;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *dirStr = [NSString stringWithUTF8String:trash_dir];
    NSError *listErr = nil;
    NSArray *items = [fm contentsOfDirectoryAtPath:dirStr error:&listErr];
    if (!items) {
        all_ok = false;
    } else {
        for (NSString *name in items) {
            NSString *child = [dirStr stringByAppendingPathComponent:name];
            NSError *rmErr = nil;
            if (![fm removeItemAtPath:child error:&rmErr]) {
                fprintf(stderr, "DOCK: empty trash failed item=%s err=%s\n",
                        [child UTF8String] ?: "", [[rmErr description] UTF8String] ?: "unknown");
                all_ok = false;
            }
        }
    }
    [pool release];
    return all_ok;
}

bool dock_trash_path_is_app_bundle(const char *path) {
    if (!path || !path[0])
        return false;
    size_t len = strlen(path);
    while (len > 1 && path[len - 1] == '/')
        len--;
    if (len < 4 || strncasecmp(path + len - 4, ".app", 4) != 0)
        return false;
    struct stat st;
    return (stat(path, &st) == 0 && S_ISDIR(st.st_mode));
}
