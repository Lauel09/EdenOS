/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #312: security-scoped CFURL bookmarks can be created, saved and resolved. */
#include <CoreFoundation/CoreFoundation.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks = 0, g_fails = 0;
static void check(const char *name, int ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

static CFURLRef file_url(const char *path) {
    CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, path, kCFStringEncodingUTF8);
    CFURLRef u =
        s ? CFURLCreateWithFileSystemPath(kCFAllocatorDefault, s, kCFURLPOSIXPathStyle, false)
          : NULL;
    if (s)
        CFRelease(s);
    return u;
}

static int url_is_path(CFURLRef u, const char *path) {
    char buf[1024] = "";
    if (!u)
        return 0;
    if (!CFURLGetFileSystemRepresentation(u, true, (UInt8 *)buf, (CFIndex)sizeof(buf)))
        return 0;
    return strcmp(buf, path) == 0;
}

int main(void) {
    char dir[256], canon[PATH_MAX], path[PATH_MAX + 32], saved[PATH_MAX + 32];
    snprintf(dir, sizeof(dir), "/tmp/eden-bm-scope-%d", (int)getpid());
    mkdir(dir, 0755);
    if (!realpath(dir, canon))
        strcpy(canon, dir);
    snprintf(path, sizeof(path), "%s/secret.txt", canon);
    snprintf(saved, sizeof(saved), "%s/saved.bookmark", canon);
    int fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, 0600);
    if (fd >= 0) {
        (void)write(fd, "scoped", 6);
        close(fd);
    }

    CFURLRef u = file_url(path);
    CFErrorRef err = NULL;
    CFDataRef bm = CFURLCreateBookmarkData(
        kCFAllocatorDefault, u, kCFURLBookmarkCreationWithSecurityScope, NULL, NULL, &err);
    check("scope_bookmark_created", bm != NULL && (bm ? CFDataGetLength(bm) > 0 : 0));
    if (err) {
        CFRelease(err);
        err = NULL;
    }

    int wrote = 0;
    if (bm) {
        fd = open(saved, O_CREAT | O_WRONLY | O_TRUNC, 0600);
        if (fd >= 0) {
            const UInt8 *p = CFDataGetBytePtr(bm);
            CFIndex n = CFDataGetLength(bm), off = 0;
            wrote = 1;
            while (off < n) {
                ssize_t w = write(fd, p + off, (size_t)(n - off));
                if (w <= 0) {
                    wrote = 0;
                    break;
                }
                off += w;
            }
            close(fd);
        }
    }
    check("scope_bookmark_saved", wrote && access(saved, R_OK) == 0);

    CFDataRef loaded = NULL;
    fd = open(saved, O_RDONLY);
    if (fd >= 0) {
        struct stat st;
        if (fstat(fd, &st) == 0 && st.st_size > 0) {
            UInt8 *buf = malloc((size_t)st.st_size);
            ssize_t r = buf ? read(fd, buf, (size_t)st.st_size) : -1;
            if (r > 0)
                loaded = CFDataCreate(kCFAllocatorDefault, buf, r);
            free(buf);
        }
        close(fd);
    }
    check("scope_bookmark_loaded", loaded != NULL);
    CFURLRef resolved = NULL;
    Boolean stale = true;
    if (loaded) {
        resolved = CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, loaded,
                                                      kCFURLBookmarkResolutionWithSecurityScope,
                                                      NULL, NULL, &stale, &err);
    }
    check("scope_bookmark_resolved", resolved != NULL);
    check("scope_bookmark_path", url_is_path(resolved, path));
    check("scope_bookmark_fresh", stale == false);
    int access_ok = resolved ? CFURLStartAccessingSecurityScopedResource(resolved) : 0;
    check("scope_start_access", access_ok != 0);
    if (resolved)
        CFURLStopAccessingSecurityScopedResource(resolved);
    if (resolved)
        CFRelease(resolved);
    if (loaded)
        CFRelease(loaded);
    if (bm)
        CFRelease(bm);
    if (u)
        CFRelease(u);
    if (err)
        CFRelease(err);
    unlink(path);
    unlink(saved);
    rmdir(dir);
    printf("CHECKS=%d\nFAILS=%d\nCF-BOOKMARK-SECURITY-SCOPE-PROBE-DONE\n", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
