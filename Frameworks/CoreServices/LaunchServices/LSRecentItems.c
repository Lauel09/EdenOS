/* SPDX-License-Identifier: MPL-2.0 */
/*
 * LSRecentItems.c -- Shared "Recent Items" list for the Eden menu.
 *
 * Apps and SystemUIServer both record through this small C API so the menu
 * lists only applications and documents that were really opened.  The list is
 * stored as two ordered sets of tab-separated path lines in the user's
 * Library/Preferences folder and guarded by flock(2) for cross-process writes.
 */

#include <CoreFoundation/CoreFoundation.h>

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#define LS_RECENT_MAX_PER_KIND 10
#define LS_RECENT_FILE_NAME "org.edenos.RecentItems.list"
#define LS_RECENT_BUF_SIZE (256 * 1024)

typedef struct ls_recent_entry {
    char kind; /* 'A' application, 'D' document */
    char path[PATH_MAX];
} ls_recent_entry_t;

static const char *ls_recent_home(void) {
    const char *home = getenv("HOME");
    if (home && home[0] == '/')
        return home;
    struct passwd *pw = getpwuid(getuid());
    if (pw && pw->pw_dir && pw->pw_dir[0] == '/')
        return pw->pw_dir;
    return NULL;
}

static int ls_recent_file_path(char *out, size_t out_sz, int create_dirs) {
    const char *home = ls_recent_home();
    if (!home || !out || out_sz == 0)
        return -1;
    if (create_dirs) {
        char lib[PATH_MAX];
        snprintf(lib, sizeof(lib), "%s/Library", home);
        (void)mkdir(lib, 0700);
        snprintf(lib, sizeof(lib), "%s/Library/Preferences", home);
        (void)mkdir(lib, 0700);
    }
    int n = snprintf(out, out_sz, "%s/Library/Preferences/%s", home, LS_RECENT_FILE_NAME);
    if (n < 0 || (size_t)n >= out_sz)
        return -1;
    return 0;
}

static int ls_recent_derive_app_path(const char *raw, char *out, size_t out_sz) {
    if (!raw || !raw[0] || !out || out_sz == 0)
        return -1;
    const char *marker = strstr(raw, "/Contents/MacOS/");
    size_t len = marker ? (size_t)(marker - raw) : strlen(raw);
    while (len > 1 && raw[len - 1] == '/')
        len--;
    if (len == 0 || len >= out_sz)
        return -1;
    memcpy(out, raw, len);
    out[len] = '\0';
    return 0;
}

static int ls_recent_canonicalize(const char *raw, char *out, size_t out_sz) {
    if (!raw || !raw[0] || !out || out_sz == 0)
        return -1;
    if (strpbrk(raw, "\t\r\n") != NULL)
        return -1;
    char canon[PATH_MAX];
    const char *src = realpath(raw, canon) ? canon : raw;
    size_t len = strlen(src);
    while (len > 1 && src[len - 1] == '/')
        len--;
    if (len == 0 || len >= out_sz)
        return -1;
    memcpy(out, src, len);
    out[len] = '\0';
    return 0;
}

static int ls_recent_parse_buffer(const char *buf, ls_recent_entry_t *entries, int max_entries) {
    int count = 0;
    const char *p = buf;
    while (p && *p && count < max_entries) {
        const char *nl = strchr(p, '\n');
        size_t line_len = nl ? (size_t)(nl - p) : strlen(p);
        if (line_len >= 3 && (p[0] == 'A' || p[0] == 'D') && p[1] == '\t') {
            size_t path_len = line_len - 2;
            if (path_len < PATH_MAX) {
                entries[count].kind = p[0];
                memcpy(entries[count].path, p + 2, path_len);
                entries[count].path[path_len] = '\0';
                count++;
            }
        }
        if (!nl)
            break;
        p = nl + 1;
    }
    return count;
}

static char *ls_recent_read_fd(int fd, size_t *out_len) {
    if (out_len)
        *out_len = 0;
    if (lseek(fd, 0, SEEK_SET) < 0)
        return NULL;
    char *buf = (char *)malloc(LS_RECENT_BUF_SIZE + 1);
    if (!buf)
        return NULL;
    size_t total = 0;
    while (total < LS_RECENT_BUF_SIZE) {
        ssize_t n = read(fd, buf + total, LS_RECENT_BUF_SIZE - total);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        total += (size_t)n;
    }
    buf[total] = '\0';
    if (out_len)
        *out_len = total;
    return buf;
}

static void ls_recent_cap_entries(ls_recent_entry_t *entries, int *count) {
    int seen_a = 0, seen_d = 0, out = 0;
    for (int i = 0; i < *count; i++) {
        if (entries[i].kind == 'A') {
            if (seen_a >= LS_RECENT_MAX_PER_KIND)
                continue;
            seen_a++;
        } else {
            if (seen_d >= LS_RECENT_MAX_PER_KIND)
                continue;
            seen_d++;
        }
        if (out != i)
            entries[out] = entries[i];
        out++;
    }
    *count = out;
}

static int ls_recent_modify(char kind, const char *raw_path) {
    char path[PATH_MAX];
    if (kind == 'A') {
        char bundle[PATH_MAX];
        if (ls_recent_derive_app_path(raw_path, bundle, sizeof(bundle)) != 0)
            return -1;
        if (ls_recent_canonicalize(bundle, path, sizeof(path)) != 0)
            return -1;
    } else {
        if (ls_recent_canonicalize(raw_path, path, sizeof(path)) != 0)
            return -1;
    }
    if (access(path, F_OK) != 0)
        return -1;

    char list_path[PATH_MAX];
    if (ls_recent_file_path(list_path, sizeof(list_path), 1) != 0)
        return -1;

    int fd = open(list_path, O_RDWR | O_CREAT, 0600);
    if (fd < 0)
        return -1;
    if (flock(fd, LOCK_EX) != 0) {
        close(fd);
        return -1;
    }

    ls_recent_entry_t entries[64];
    int count = 0;
    char *buf = ls_recent_read_fd(fd, NULL);
    if (buf) {
        count = ls_recent_parse_buffer(buf, entries, 64);
        free(buf);
    }

    int out = 0;
    for (int i = 0; i < count; i++) {
        if (entries[i].kind == kind && strcmp(entries[i].path, path) == 0)
            continue;
        entries[out++] = entries[i];
    }
    count = out;

    if (count >= 64)
        count = 63;
    memmove(entries + 1, entries, (size_t)count * sizeof(entries[0]));
    entries[0].kind = kind;
    snprintf(entries[0].path, sizeof(entries[0].path), "%s", path);
    count++;
    ls_recent_cap_entries(entries, &count);

    char *outbuf = (char *)malloc(LS_RECENT_BUF_SIZE);
    if (!outbuf) {
        flock(fd, LOCK_UN);
        close(fd);
        return -1;
    }
    size_t len = 0;
    for (int i = 0; i < count; i++) {
        int n = snprintf(outbuf + len, LS_RECENT_BUF_SIZE - len, "%c\t%s\n", entries[i].kind,
                         entries[i].path);
        if (n < 0 || (size_t)n >= LS_RECENT_BUF_SIZE - len)
            break;
        len += (size_t)n;
    }
    int ok = 0;
    if (lseek(fd, 0, SEEK_SET) == 0 && (len == 0 || write(fd, outbuf, len) == (ssize_t)len) &&
        ftruncate(fd, (off_t)len) == 0)
        ok = 1;
    free(outbuf);
    (void)flock(fd, LOCK_UN);
    close(fd);
    return ok ? 0 : -1;
}

static CFArrayRef ls_recent_copy(char kind) {
    CFMutableArrayRef result =
        CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (!result)
        return NULL;
    char list_path[PATH_MAX];
    if (ls_recent_file_path(list_path, sizeof(list_path), 0) != 0)
        return result;
    int fd = open(list_path, O_RDONLY);
    if (fd < 0)
        return result;
    if (flock(fd, LOCK_SH) != 0) {
        close(fd);
        return result;
    }
    char *buf = ls_recent_read_fd(fd, NULL);
    (void)flock(fd, LOCK_UN);
    close(fd);
    if (!buf)
        return result;

    ls_recent_entry_t entries[64];
    int count = ls_recent_parse_buffer(buf, entries, 64);
    free(buf);
    int emitted = 0;
    for (int i = 0; i < count && emitted < LS_RECENT_MAX_PER_KIND; i++) {
        if (entries[i].kind != kind)
            continue;
        if (access(entries[i].path, F_OK) != 0)
            continue;
        CFStringRef s = CFStringCreateWithCString(kCFAllocatorDefault, entries[i].path,
                                                  kCFStringEncodingUTF8);
        if (s) {
            CFArrayAppendValue(result, s);
            CFRelease(s);
            emitted++;
        }
    }
    return result;
}

void LSRecentItemsAddApplication(CFStringRef path) {
    if (!path || CFGetTypeID(path) != CFStringGetTypeID())
        return;
    char cpath[PATH_MAX];
    if (!CFStringGetFileSystemRepresentation(path, cpath, (CFIndex)sizeof(cpath)))
        return;
    (void)ls_recent_modify('A', cpath);
}

void LSRecentItemsAddDocument(CFStringRef path) {
    if (!path || CFGetTypeID(path) != CFStringGetTypeID())
        return;
    char cpath[PATH_MAX];
    if (!CFStringGetFileSystemRepresentation(path, cpath, (CFIndex)sizeof(cpath)))
        return;
    (void)ls_recent_modify('D', cpath);
}

CFArrayRef LSRecentItemsCopyApplications(void) {
    return ls_recent_copy('A');
}

CFArrayRef LSRecentItemsCopyDocuments(void) {
    return ls_recent_copy('D');
}

void LSRecentItemsClear(void) {
    char list_path[PATH_MAX];
    if (ls_recent_file_path(list_path, sizeof(list_path), 1) != 0)
        return;
    int fd = open(list_path, O_RDWR | O_CREAT, 0600);
    if (fd < 0)
        return;
    if (flock(fd, LOCK_EX) == 0) {
        (void)ftruncate(fd, 0);
        (void)flock(fd, LOCK_UN);
    }
    close(fd);
}
