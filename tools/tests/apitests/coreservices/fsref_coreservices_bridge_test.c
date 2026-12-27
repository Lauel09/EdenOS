// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// fsref_coreservices_bridge_test.c
// Differential test for FSRef interoperability between CoreServices
// (FSPathMakeRef / FSFindFolder / FSRefMakePath / FSCompareFSRefs) and
// CoreFoundation (CFURLGetFSRef / CFURLCreateFromFSRef). Firefox resolves
// its Application Support directory through FSFindFolder and converts the
// returned FSRef with CFURLCreateFromFSRef; both directions must agree with
// macOS.

#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int ok) {
    g_checks++;
    if (ok) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static int ensure_dir(const char *path) {
    char tmp[PATH_MAX];
    if (strlen(path) >= sizeof(tmp))
        return -1;
    strcpy(tmp, path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && access(tmp, F_OK) != 0)
                return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && access(tmp, F_OK) != 0)
        return -1;
    return 0;
}

static int same_file(const char *a, const char *b) {
    struct stat sa, sb;
    if (!a || !b || a[0] == '\0' || b[0] == '\0')
        return 0;
    if (stat(a, &sa) != 0 || stat(b, &sb) != 0)
        return 0;
    return sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
}

static void cfurl_path(CFURLRef url, char *buf, size_t cap) {
    if (buf == NULL || cap == 0)
        return;
    buf[0] = '\0';
    if (url == NULL)
        return;
    if (!CFURLGetFileSystemRepresentation(url, true, (UInt8 *)buf, (CFIndex)cap))
        buf[0] = '\0';
}

static int ends_with_path_suffix(const char *path, const char *suffix) {
    if (path == NULL || suffix == NULL)
        return 0;
    size_t plen = strlen(path);
    while (plen > 1 && path[plen - 1] == '/')
        plen--;
    size_t slen = strlen(suffix);
    if (plen < slen)
        return 0;
    return memcmp(path + plen - slen, suffix, slen) == 0;
}

int main(void) {
    char root[PATH_MAX];
    char appSupportDir[PATH_MAX];
    char longDir[PATH_MAX];
    char canon[PATH_MAX];

    snprintf(root, sizeof(root), "/tmp/eden-fsref-bridge-%d", (int)getpid());
    snprintf(appSupportDir, sizeof(appSupportDir), "%s/Application Support", root);
    snprintf(longDir, sizeof(longDir),
             "%s/Long Folder Name With Spaces To Exceed Inline FSRef Storage Capacity 0123456789",
             appSupportDir);

    check("tmpdir_created", ensure_dir(longDir) == 0);
    check("realpath_ok", realpath(longDir, canon) != NULL);

    /* CoreServices -> CoreFoundation */
    FSRef dirRef;
    Boolean isDir = false;
    memset(&dirRef, 0, sizeof(dirRef));
    OSStatus st = FSPathMakeRef((const UInt8 *)longDir, &dirRef, &isDir);
    check("fs_makeref_dir_ok", st == 0);
    check("fs_makeref_dir_isdir", isDir != 0);

    CFURLRef urlFromRef = CFURLCreateFromFSRef(kCFAllocatorDefault, &dirRef);
    check("cfurl_from_fsref_nonnull", urlFromRef != NULL);

    char pathFromRef[PATH_MAX];
    cfurl_path(urlFromRef, pathFromRef, sizeof(pathFromRef));
    check("cfurl_from_fsref_same_dir", same_file(pathFromRef, longDir));
    check("cfurl_from_fsref_canonical", strcmp(pathFromRef, canon) == 0);

    /* CoreFoundation -> CoreServices */
    CFURLRef dirURL = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)longDir, (CFIndex)strlen(longDir), true);
    check("cfurl_from_path_nonnull", dirURL != NULL);

    FSRef urlRef;
    memset(&urlRef, 0, sizeof(urlRef));
    Boolean gotRef = CFURLGetFSRef(dirURL, &urlRef);
    check("fsref_from_cfurl_ok", gotRef != 0);

    UInt8 refPath[PATH_MAX];
    memset(refPath, 0, sizeof(refPath));
    st = FSRefMakePath(&urlRef, refPath, (UInt32)sizeof(refPath));
    check("fsrefmakepath_cfurl_ref_ok", st == 0);
    check("fsrefmakepath_cfurl_ref_same_dir", same_file((const char *)refPath, longDir));

    check("fscompare_fsref_cfurl_equal", FSCompareFSRefs(&dirRef, &urlRef) == 0);

    CFURLRef roundTrip = CFURLCreateFromFSRef(kCFAllocatorDefault, &urlRef);
    check("cfurl_roundtrip_from_cfref_nonnull", roundTrip != NULL);
    char roundTripPath[PATH_MAX];
    cfurl_path(roundTrip, roundTripPath, sizeof(roundTripPath));
    check("cfurl_roundtrip_same_dir", same_file(roundTripPath, longDir));

    /* FSFindFolder is the Firefox profile-root lookup path. */
    const char *oldHome = getenv("HOME");
    char savedHome[PATH_MAX];
    savedHome[0] = '\0';
    if (oldHome != NULL && strlen(oldHome) < sizeof(savedHome))
        strcpy(savedHome, oldHome);
    setenv("HOME", root, 1);

    FSRef appSupportRef;
    memset(&appSupportRef, 0, sizeof(appSupportRef));
    st = FSFindFolder(kUserDomain, kApplicationSupportFolderType, true, &appSupportRef);
    check("fsfindfolder_appsupport_ok", st == 0);

    CFURLRef appSupportURL = CFURLCreateFromFSRef(kCFAllocatorDefault, &appSupportRef);
    check("cfurl_from_fsfindfolder_ref_nonnull", appSupportURL != NULL);
    char appSupportPath[PATH_MAX];
    cfurl_path(appSupportURL, appSupportPath, sizeof(appSupportPath));
    check("cfurl_from_fsfindfolder_suffix",
          ends_with_path_suffix(appSupportPath, "/Library/Application Support"));
    struct stat appSupportSt;
    check("cfurl_from_fsfindfolder_isdir", appSupportPath[0] != '\0' &&
                                               stat(appSupportPath, &appSupportSt) == 0 &&
                                               S_ISDIR(appSupportSt.st_mode));

    UInt8 appSupportRefPath[PATH_MAX];
    memset(appSupportRefPath, 0, sizeof(appSupportRefPath));
    st = FSRefMakePath(&appSupportRef, appSupportRefPath, (UInt32)sizeof(appSupportRefPath));
    check("fsrefmakepath_fsfindfolder_ok", st == 0);
    check("fsrefmakepath_fsfindfolder_suffix",
          ends_with_path_suffix((const char *)appSupportRefPath, "/Library/Application Support"));

    if (savedHome[0] != '\0')
        setenv("HOME", savedHome, 1);
    else
        unsetenv("HOME");

    if (urlFromRef)
        CFRelease(urlFromRef);
    if (dirURL)
        CFRelease(dirURL);
    if (roundTrip)
        CFRelease(roundTrip);
    if (appSupportURL)
        CFRelease(appSupportURL);

    rmdir(longDir);
    rmdir(appSupportDir);
    rmdir(root);
    char createdAppSupport[PATH_MAX];
    snprintf(createdAppSupport, sizeof(createdAppSupport), "%s/Library/Application Support", root);
    rmdir(createdAppSupport);
    snprintf(createdAppSupport, sizeof(createdAppSupport), "%s/Library", root);
    rmdir(createdAppSupport);
    rmdir(root);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("CORESERVICES-FSREF-CFBRIDGE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
