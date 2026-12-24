/* SPDX-License-Identifier: MPL-2.0 */
/* APP-FIREFOX-9: Differential host-macOS vs EdenOS parity test for:
 *   1. NSWindow (AutomaticWindowTabbing): +allowsAutomaticWindowTabbing,
 *      +setAllowsAutomaticWindowTabbing:, +userTabbingPreference
 *   2. NSApplication -_isRunningAppModal
 *   3. NSWindow -contentLayoutRect (titled, borderless, fullSizeContentView)
 *   4. CFURLEnumerator: recursive descent, SkipInvisibles, SkipDescendents,
 *      descendent levels 1..3, and missing-directory error-then-end termination
 */

#import <AppKit/AppKit.h>
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#import <objc/message.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern int *_NSGetArgc(void);
extern char ***_NSGetArgv(void);

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

static void touch_file(const char *path) {
    int fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (fd >= 0) {
        close(fd);
    }
}

static void cleanup_tree(const char *root) {
    char buf[512];
    snprintf(buf, sizeof(buf), "%s/sub1/sub2/c.txt", root);
    unlink(buf);
    snprintf(buf, sizeof(buf), "%s/sub1/sub2", root);
    rmdir(buf);
    snprintf(buf, sizeof(buf), "%s/sub1/b.txt", root);
    unlink(buf);
    snprintf(buf, sizeof(buf), "%s/sub1", root);
    rmdir(buf);
    snprintf(buf, sizeof(buf), "%s/skipme/d.txt", root);
    unlink(buf);
    snprintf(buf, sizeof(buf), "%s/skipme", root);
    rmdir(buf);
    snprintf(buf, sizeof(buf), "%s/a.txt", root);
    unlink(buf);
    snprintf(buf, sizeof(buf), "%s/.hidden", root);
    unlink(buf);
    rmdir(root);
}

static void test_appkit_launch_apis(void) {
    @autoreleasepool {
        check("tabbing_responds_getter",
              [NSWindow respondsToSelector:@selector(allowsAutomaticWindowTabbing)]);
        check("tabbing_responds_setter",
              [NSWindow respondsToSelector:@selector(setAllowsAutomaticWindowTabbing:)]);
        check("tabbing_responds_pref",
              [NSWindow respondsToSelector:@selector(userTabbingPreference)]);

        BOOL orig = [NSWindow allowsAutomaticWindowTabbing];
        check("tabbing_default_yes", orig == YES);

        [NSWindow setAllowsAutomaticWindowTabbing:NO];
        check("tabbing_set_no", [NSWindow allowsAutomaticWindowTabbing] == NO);

        [NSWindow setAllowsAutomaticWindowTabbing:YES];
        check("tabbing_set_yes", [NSWindow allowsAutomaticWindowTabbing] == YES);

        NSWindowUserTabbingPreference pref = [NSWindow userTabbingPreference];
        check("tabbing_pref_valid", pref == NSWindowUserTabbingPreferenceManual ||
                                        pref == NSWindowUserTabbingPreferenceAlways ||
                                        pref == NSWindowUserTabbingPreferenceInFullScreen);

        NSApplication *app = [NSApplication sharedApplication];
        SEL modalSel = NSSelectorFromString(@"_isRunningAppModal");
        check("app_responds_isRunningAppModal", [app respondsToSelector:modalSel]);
        if ([app respondsToSelector:modalSel]) {
            BOOL isModal = ((BOOL (*)(id, SEL))objc_msgSend)(app, modalSel);
            check("app_not_modal_initially", isModal == NO);
        } else {
            check("app_not_modal_initially", 0);
        }

        NSWindow *titled = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(0, 0, 400, 300)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                        backing:NSBackingStoreBuffered
                          defer:YES];
        check("window_responds_contentLayoutRect",
              [titled respondsToSelector:@selector(contentLayoutRect)]);
        NSRect rTitled = [titled contentLayoutRect];
        check("contentLayoutRect_titled", rTitled.origin.x == 0.0 && rTitled.origin.y == 0.0 &&
                                              rTitled.size.width == 400.0 &&
                                              rTitled.size.height == 300.0);

        NSWindow *borderless = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 320, 240)
                                                           styleMask:NSWindowStyleMaskBorderless
                                                             backing:NSBackingStoreBuffered
                                                               defer:YES];
        NSRect rBorderless = [borderless contentLayoutRect];
        check("contentLayoutRect_borderless",
              rBorderless.origin.x == 0.0 && rBorderless.origin.y == 0.0 &&
                  rBorderless.size.width == 320.0 && rBorderless.size.height == 240.0);

        NSWindow *fullSize = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(0, 0, 400, 300)
                      styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskFullSizeContentView)
                        backing:NSBackingStoreBuffered
                          defer:YES];
        NSRect rFull = [fullSize contentLayoutRect];
        check("contentLayoutRect_fullsize",
              rFull.origin.x == 0.0 && rFull.origin.y == 0.0 && rFull.size.width == 400.0 &&
                  rFull.size.height > 0.0 && rFull.size.height < 300.0);
    }
}

static void test_cf_url_enumerator(void) {
    char tmpl[] = "/tmp/eden-ff9-enum-XXXXXX";
    char *root = mkdtemp(tmpl);
    check("enum_mkdtemp", root != NULL);
    if (!root) {
        return;
    }

    char buf[512];
    snprintf(buf, sizeof(buf), "%s/a.txt", root);
    touch_file(buf);
    snprintf(buf, sizeof(buf), "%s/.hidden", root);
    touch_file(buf);
    snprintf(buf, sizeof(buf), "%s/sub1", root);
    mkdir(buf, 0755);
    snprintf(buf, sizeof(buf), "%s/sub1/b.txt", root);
    touch_file(buf);
    snprintf(buf, sizeof(buf), "%s/sub1/sub2", root);
    mkdir(buf, 0755);
    snprintf(buf, sizeof(buf), "%s/sub1/sub2/c.txt", root);
    touch_file(buf);
    snprintf(buf, sizeof(buf), "%s/skipme", root);
    mkdir(buf, 0755);
    snprintf(buf, sizeof(buf), "%s/skipme/d.txt", root);
    touch_file(buf);

    CFURLRef rootURL = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)root, (CFIndex)strlen(root), true);

    /* 1. Recursive + SkipInvisibles */
    CFURLEnumeratorRef e1 = CFURLEnumeratorCreateForDirectoryURL(
        kCFAllocatorDefault, rootURL,
        kCFURLEnumeratorDescendRecursively | kCFURLEnumeratorSkipInvisibles, NULL);
    check("enum_rec_created", e1 != NULL);

    int count1 = 0;
    int sawHidden = 0;
    int sawA = 0, sawB = 0, sawC = 0, sawD = 0;
    int maxLevel = 0;
    int guard = 0;
    CFURLEnumeratorResult res = kCFURLEnumeratorEnd;
    while (e1 && guard < 100) {
        CFURLRef u = NULL;
        CFErrorRef err = NULL;
        res = CFURLEnumeratorGetNextURL(e1, &u, &err);
        if (err) {
            CFRelease(err);
        }
        guard++;
        if (res == kCFURLEnumeratorEnd) {
            break;
        }
        if (res != kCFURLEnumeratorSuccess || !u) {
            break;
        }
        count1++;
        CFIndex lvl = CFURLEnumeratorGetDescendentLevel(e1);
        if ((int)lvl > maxLevel) {
            maxLevel = (int)lvl;
        }
        char p[512];
        if (CFURLGetFileSystemRepresentation(u, true, (UInt8 *)p, sizeof(p))) {
            const char *base = strrchr(p, '/');
            base = base ? base + 1 : p;
            if (strcmp(base, ".hidden") == 0)
                sawHidden = 1;
            if (strcmp(base, "a.txt") == 0)
                sawA = 1;
            if (strcmp(base, "b.txt") == 0)
                sawB = 1;
            if (strcmp(base, "c.txt") == 0)
                sawC = 1;
            if (strcmp(base, "d.txt") == 0)
                sawD = 1;
        }
    }
    if (e1) {
        CFRelease(e1);
    }
    check("enum_rec_terminates", res == kCFURLEnumeratorEnd && guard < 100);
    check("enum_rec_count_7", count1 == 7);
    check("enum_rec_skip_invisibles", sawHidden == 0);
    check("enum_rec_saw_all_files", sawA && sawB && sawC && sawD);
    check("enum_rec_max_level_3", maxLevel == 3);

    /* 2. SkipDescendents on skipme */
    CFURLEnumeratorRef e2 = CFURLEnumeratorCreateForDirectoryURL(
        kCFAllocatorDefault, rootURL,
        kCFURLEnumeratorDescendRecursively | kCFURLEnumeratorSkipInvisibles, NULL);
    int count2 = 0;
    int sawD2 = 0;
    guard = 0;
    res = kCFURLEnumeratorEnd;
    while (e2 && guard < 100) {
        CFURLRef u = NULL;
        CFErrorRef err = NULL;
        res = CFURLEnumeratorGetNextURL(e2, &u, &err);
        if (err) {
            CFRelease(err);
        }
        guard++;
        if (res == kCFURLEnumeratorEnd) {
            break;
        }
        if (res != kCFURLEnumeratorSuccess || !u) {
            break;
        }
        count2++;
        char p[512];
        if (CFURLGetFileSystemRepresentation(u, true, (UInt8 *)p, sizeof(p))) {
            const char *base = strrchr(p, '/');
            base = base ? base + 1 : p;
            if (strcmp(base, "skipme") == 0) {
                CFURLEnumeratorSkipDescendents(e2);
            }
            if (strcmp(base, "d.txt") == 0) {
                sawD2 = 1;
            }
        }
    }
    if (e2) {
        CFRelease(e2);
    }
    check("enum_skip_terminates", res == kCFURLEnumeratorEnd && guard < 100);
    check("enum_skip_count_6", count2 == 6);
    check("enum_skip_omits_d", sawD2 == 0);

    CFRelease(rootURL);
    cleanup_tree(root);

    /* 3. Missing directory: first call Error with CFErrorRef, second call End */
    CFURLRef missingURL = CFURLCreateWithFileSystemPath(
        kCFAllocatorDefault, CFSTR("/tmp/eden-ff9-definitely-nonexistent-dir-9999"),
        kCFURLPOSIXPathStyle, true);
    CFURLEnumeratorRef e3 = CFURLEnumeratorCreateForDirectoryURL(
        kCFAllocatorDefault, missingURL, kCFURLEnumeratorDescendRecursively, NULL);
    check("enum_missing_nonnull", e3 != NULL);
    if (e3) {
        CFURLRef u0 = NULL, u1 = NULL, u2 = NULL;
        CFErrorRef err0 = NULL, err1 = NULL, err2 = NULL;
        CFURLEnumeratorResult r0 = CFURLEnumeratorGetNextURL(e3, &u0, &err0);
        CFURLEnumeratorResult r1 = CFURLEnumeratorGetNextURL(e3, &u1, &err1);
        CFURLEnumeratorResult r2 = CFURLEnumeratorGetNextURL(e3, &u2, &err2);
        check("enum_missing_first_error",
              r0 == kCFURLEnumeratorError && u0 == NULL && err0 != NULL);
        check("enum_missing_second_end", r1 == kCFURLEnumeratorEnd && u1 == NULL && err1 == NULL);
        check("enum_missing_third_end", r2 == kCFURLEnumeratorEnd && u2 == NULL && err2 == NULL);
        if (err0)
            CFRelease(err0);
        if (err1)
            CFRelease(err1);
        if (err2)
            CFRelease(err2);
        CFRelease(e3);
    } else {
        check("enum_missing_first_error", 0);
        check("enum_missing_second_end", 0);
        check("enum_missing_third_end", 0);
    }
    CFRelease(missingURL);
}

static void test_process_info_argv_mutation(int argc, char **argv) {
    @autoreleasepool {
        int *pArgc = _NSGetArgc();
        char ***pArgv = _NSGetArgv();
        int hasArgs = (argc >= 3 && argv != NULL && argv[1] != NULL && argv[2] != NULL &&
                       strcmp(argv[1], "--ff9-arg1") == 0 && strcmp(argv[2], "--ff9-arg2") == 0);
        check("argv_launch_args_present", hasArgs);
        check("argv_nsgetargv_valid",
              pArgc != NULL && pArgv != NULL && *pArgv != NULL && *pArgc >= 3);

        /* Mutate argv in place BEFORE first NSProcessInfo query (exact Firefox GPU Helper pattern). */
        if (pArgv != NULL && *pArgv != NULL && pArgc != NULL && *pArgc >= 3) {
            (*pArgv)[1] = NULL;
            if ((*pArgv)[2] != NULL && (*pArgv)[2][0] != '\0') {
                (*pArgv)[2][0] = 'X';
            }
        }

        NSProcessInfo *pi = [NSProcessInfo processInfo];
        NSArray<NSString *> *args = [pi arguments];
        NSString *pname = [pi processName];
        check("argv_mutated_count_preserved", args != nil && [args count] == (NSUInteger)argc);
        check("argv_mutated_null_entry_preserved",
              [args count] >= 2 && [[args objectAtIndex:1] isEqualToString:@"--ff9-arg1"]);
        check("argv_mutated_bytes_preserved",
              [args count] >= 3 && [[args objectAtIndex:2] isEqualToString:@"--ff9-arg2"]);
        check("argv_mutated_processname_nonempty", pname != nil && [pname length] > 0);
    }
}

int main(int argc, char **argv) {
    test_process_info_argv_mutation(argc, argv);
    test_appkit_launch_apis();
    test_cf_url_enumerator();
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-FIREFOX-9-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
