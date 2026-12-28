/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #313: NSURL and CFURL share one bookmark format and survive rename. */
#import <Foundation/Foundation.h>
#include <CoreFoundation/CoreFoundation.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks = 0, g_fails = 0;
static void check(const char *name, int ok) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

static NSString *cfurl_path(CFURLRef u) {
    if (!u)
        return nil;
    char buf[PATH_MAX] = "";
    if (!CFURLGetFileSystemRepresentation(u, true, (UInt8 *)buf, (CFIndex)sizeof(buf)))
        return nil;
    return [NSString stringWithUTF8String:buf];
}

int main(void) {
    @autoreleasepool {
        char dir[256], canon[PATH_MAX], p1[PATH_MAX + 32], p2[PATH_MAX + 32];
        snprintf(dir, sizeof(dir), "/tmp/eden-bm-cross-%d", (int)getpid());
        mkdir(dir, 0755);
        if (!realpath(dir, canon))
            strcpy(canon, dir);
        snprintf(p1, sizeof(p1), "%s/a.txt", canon);
        snprintf(p2, sizeof(p2), "%s/b.txt", canon);
        FILE *f = fopen(p1, "wb");
        if (f) {
            fputs("bookmark", f);
            fclose(f);
        }
        NSString *path1 = [NSString stringWithUTF8String:p1];
        NSString *path2 = [NSString stringWithUTF8String:p2];
        NSURL *nsurl = [NSURL fileURLWithPath:path1];

        CFErrorRef cerr = NULL;
        CFDataRef cfbm =
            CFURLCreateBookmarkData(kCFAllocatorDefault, (CFURLRef)nsurl, 0, NULL, NULL, &cerr);
        check("cf_bookmark_created", cfbm != NULL);
        if (cerr) {
            CFRelease(cerr);
            cerr = NULL;
        }

        NSError *nerr = nil;
        BOOL stale = NO;
        Boolean cfstale = false;
        NSURL *nsres = cfbm ? [NSURL URLByResolvingBookmarkData:(NSData *)cfbm
                                                        options:0
                                                  relativeToURL:nil
                                            bookmarkDataIsStale:&stale
                                                          error:&nerr]
                            : nil;
        check("ns_resolves_cf", nsres != nil && [[nsres path] isEqualToString:path1]);
        check("ns_resolves_cf_fresh", nsres != nil && stale == NO);

        nerr = nil;
        NSData *nsbm = [nsurl bookmarkDataWithOptions:0
                       includingResourceValuesForKeys:nil
                                        relativeToURL:nil
                                                error:&nerr];
        check("ns_bookmark_created", nsbm != nil && [nsbm length] > 0);
        CFURLRef cfres =
            nsbm ? CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, (CFDataRef)nsbm, 0, NULL,
                                                      NULL, &cfstale, &cerr)
                 : NULL;
        check("cf_resolves_ns", cfres != NULL && [cfurl_path(cfres) isEqualToString:path1]);
        check("cf_resolves_ns_fresh", cfres != NULL && cfstale == false);
        if (cfres) {
            CFRelease(cfres);
            cfres = NULL;
        }

        check("rename_ok", rename(p1, p2) == 0);
        stale = NO;
        nsres = cfbm ? [NSURL URLByResolvingBookmarkData:(NSData *)cfbm
                                                 options:0
                                           relativeToURL:nil
                                     bookmarkDataIsStale:&stale
                                                   error:&nerr]
                     : nil;
        check("ns_resolves_cf_after_rename", nsres != nil && [[nsres path] isEqualToString:path2]);
        check("ns_resolves_cf_after_rename_stale", nsres != nil && stale == YES);

        cfstale = false;
        cfres = nsbm ? CFURLCreateByResolvingBookmarkData(kCFAllocatorDefault, (CFDataRef)nsbm, 0,
                                                          NULL, NULL, &cfstale, &cerr)
                     : NULL;
        check("cf_resolves_ns_after_rename",
              cfres != NULL && [cfurl_path(cfres) isEqualToString:path2]);
        check("cf_resolves_ns_after_rename_stale", cfres != NULL && cfstale == true);
        if (cfres)
            CFRelease(cfres);
        if (cfbm)
            CFRelease(cfbm);

        /* A bookmark made relative to a folder resolves inside a copied folder. */
        char origRoot[PATH_MAX], origSub[PATH_MAX], origFile[PATH_MAX];
        char copyRoot[PATH_MAX], copySub[PATH_MAX], copyFile[PATH_MAX];
        snprintf(origRoot, sizeof(origRoot), "%s/orig-folder", canon);
        snprintf(origSub, sizeof(origSub), "%s/sub", origRoot);
        snprintf(origFile, sizeof(origFile), "%s/data.txt", origSub);
        snprintf(copyRoot, sizeof(copyRoot), "%s/copy-folder", canon);
        snprintf(copySub, sizeof(copySub), "%s/sub", copyRoot);
        snprintf(copyFile, sizeof(copyFile), "%s/data.txt", copySub);
        mkdir(origRoot, 0755);
        mkdir(origSub, 0755);
        FILE *of = fopen(origFile, "wb");
        if (of) {
            fputs("relative", of);
            fclose(of);
        }
        NSURL *origBase = [NSURL fileURLWithPath:[NSString stringWithUTF8String:origRoot]
                                     isDirectory:YES];
        NSURL *origURL = [NSURL fileURLWithPath:[NSString stringWithUTF8String:origFile]];
        NSError *relerr = nil;
        NSData *relbm = [origURL bookmarkDataWithOptions:0
                          includingResourceValuesForKeys:nil
                                           relativeToURL:origBase
                                                   error:&relerr];
        check("relative_bookmark_created", relbm != nil && [relbm length] > 0);

        mkdir(copyRoot, 0755);
        mkdir(copySub, 0755);
        FILE *ifp = fopen(origFile, "rb");
        FILE *ofp = fopen(copyFile, "wb");
        if (ifp && ofp) {
            char buf[64];
            size_t nread;
            while ((nread = fread(buf, 1, sizeof(buf), ifp)) > 0)
                fwrite(buf, 1, nread, ofp);
        }
        if (ifp)
            fclose(ifp);
        if (ofp)
            fclose(ofp);

        NSURL *copyBase = [NSURL fileURLWithPath:[NSString stringWithUTF8String:copyRoot]
                                     isDirectory:YES];
        BOOL relStale = NO;
        NSError *relresolve_err = nil;
        NSURL *relRes = relbm ? [NSURL URLByResolvingBookmarkData:relbm
                                                          options:0
                                                    relativeToURL:copyBase
                                              bookmarkDataIsStale:&relStale
                                                            error:&relresolve_err]
                              : nil;
        check("copied_folder_relative_resolves",
              relRes != nil &&
                  [[relRes path] isEqualToString:[NSString stringWithUTF8String:copyFile]]);
        check("copied_folder_relative_stale", relRes != nil && relStale == YES);

        unlink(origFile);
        rmdir(origSub);
        rmdir(origRoot);
        unlink(copyFile);
        rmdir(copySub);
        rmdir(copyRoot);
        unlink(p2);
        rmdir(dir);
        printf("CHECKS=%d\nFAILS=%d\nCF-BOOKMARK-CROSS-FORMAT-PROBE-DONE\n", g_checks, g_fails);
        return g_fails == 0 ? 0 : 1;
    }
}
