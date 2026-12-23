/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * p2_live28_nsbundle_resources_test.m
 * Host-first macOS differential parity probe for P2-LIVE-28:
 *   1. NSBundle relative CFURL resolution in URLsForResourcesWithExtension:subdirectory:,
 *      pathsForResourcesOfType:inDirectory:, and URLForResource:withExtension:subdirectory:
 *      (Hex Fiend 2.18.1 loadByteThemes regression).
 *   2. NSBundle infoDictionary on bundles with a 0-byte Info.plist returns cleanly
 *      with zero stderr NSCocoaErrorDomain 3840 parse-error spam (Pulse.app launch).
 */
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int gChecks = 0;
static int gFails = 0;

static void checkBool(const char *name, BOOL cond) {
    int ok = cond ? 1 : 0;
    gChecks++;
    printf("CHECK %s: %d\n", name, ok);
    if (!ok) {
        gFails++;
    }
}

static BOOL writeStringFile(NSString *path, NSString *content) {
    NSData *data = [content dataUsingEncoding:NSUTF8StringEncoding];
    return [data writeToFile:path atomically:YES];
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSFileManager *fm = [NSFileManager defaultManager];

    NSString *rootDir = @"/tmp/p2_live28_nsbundle_test";
    [fm removeItemAtPath:rootDir error:NULL];

    /* ------------------------------------------------------------------
     * Part 1: Temp .app bundle with Contents/Resources/ColorByteThemes/
     * ------------------------------------------------------------------ */
    NSString *appPath = [rootDir stringByAppendingPathComponent:@"HexFiendProbe.app"];
    NSString *contentsDir = [appPath stringByAppendingPathComponent:@"Contents"];
    NSString *resDir = [contentsDir stringByAppendingPathComponent:@"Resources"];
    NSString *themesDir = [resDir stringByAppendingPathComponent:@"ColorByteThemes"];

    BOOL mkOk = [fm createDirectoryAtPath:themesDir
              withIntermediateDirectories:YES
                               attributes:nil
                                    error:NULL];
    checkBool("setup_app_dirs", mkOk);

    NSString *validPlist = @"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                           @"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                           @"\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                           @"<plist version=\"1.0\">\n"
                           @"<dict>\n"
                           @"  <key>CFBundleIdentifier</key>\n"
                           @"  <string>com.edenos.test.hexfiend</string>\n"
                           @"  <key>CFBundleName</key>\n"
                           @"  <string>HexFiendProbe</string>\n"
                           @"</dict>\n"
                           @"</plist>\n";
    checkBool(
        "setup_valid_plist",
        writeStringFile([contentsDir stringByAppendingPathComponent:@"Info.plist"], validPlist));

    NSString *defaultPayload = @"{\"name\":\"Default\",\"accent\":\"#1e90ff\"}";
    NSString *darkPayload = @"{\"name\":\"Dark\",\"accent\":\"#ff8800\"}";
    NSString *topPayload = @"{\"name\":\"TopLevel\"}";

    checkBool("setup_default_json5",
              writeStringFile([themesDir stringByAppendingPathComponent:@"Default.json5"],
                              defaultPayload));
    checkBool(
        "setup_dark_json5",
        writeStringFile([themesDir stringByAppendingPathComponent:@"Dark.json5"], darkPayload));
    checkBool(
        "setup_readme_txt",
        writeStringFile([themesDir stringByAppendingPathComponent:@"Readme.txt"], @"ignore me"));
    checkBool(
        "setup_top_json5",
        writeStringFile([resDir stringByAppendingPathComponent:@"TopLevel.json5"], topPayload));

    NSBundle *appBundle = [NSBundle bundleWithPath:appPath];
    checkBool("app_bundle_non_nil", appBundle != nil);
    checkBool("app_bundle_id",
              [[appBundle bundleIdentifier] isEqualToString:@"com.edenos.test.hexfiend"]);

    /* 1a. URLsForResourcesWithExtension:subdirectory: */
    NSArray *urls = [appBundle URLsForResourcesWithExtension:@"json5"
                                                subdirectory:@"ColorByteThemes"];
    checkBool("urls_subdir_count", urls != nil && [urls count] == 2);

    NSArray *sortedUrls = [urls sortedArrayUsingComparator:^NSComparisonResult(id a, id b) {
        return [[[a lastPathComponent] description] compare:[[b lastPathComponent] description]];
    }];

    NSURL *darkURL = ([sortedUrls count] >= 1) ? [sortedUrls objectAtIndex:0] : nil;
    NSURL *defaultURL = ([sortedUrls count] >= 2) ? [sortedUrls objectAtIndex:1] : nil;

    checkBool("url_dark_is_file_url", darkURL != nil && [darkURL isFileURL]);
    checkBool(
        "url_dark_suffix",
        darkURL != nil &&
            [[darkURL path]
                hasSuffix:@"/HexFiendProbe.app/Contents/Resources/ColorByteThemes/Dark.json5"]);
    checkBool("url_dark_abs_scheme",
              darkURL != nil && [[darkURL absoluteString] hasPrefix:@"file:///"]);
    checkBool("url_dark_not_root_bare",
              darkURL != nil && ![[darkURL path] isEqualToString:@"/Dark.json5"]);

    NSError *readErr = nil;
    NSString *darkRead = darkURL ? [NSString stringWithContentsOfURL:darkURL
                                                            encoding:NSUTF8StringEncoding
                                                               error:&readErr]
                                 : nil;
    checkBool("url_dark_readable_no_260", readErr == nil && [darkRead isEqualToString:darkPayload]);

    checkBool("url_default_is_file_url", defaultURL != nil && [defaultURL isFileURL]);
    checkBool(
        "url_default_suffix",
        defaultURL != nil &&
            [[defaultURL path]
                hasSuffix:@"/HexFiendProbe.app/Contents/Resources/ColorByteThemes/Default.json5"]);
    checkBool("url_default_abs_scheme",
              defaultURL != nil && [[defaultURL absoluteString] hasPrefix:@"file:///"]);
    checkBool("url_default_not_root_bare",
              defaultURL != nil && ![[defaultURL path] isEqualToString:@"/Default.json5"]);

    readErr = nil;
    NSString *defaultRead = defaultURL ? [NSString stringWithContentsOfURL:defaultURL
                                                                  encoding:NSUTF8StringEncoding
                                                                     error:&readErr]
                                       : nil;
    checkBool("url_default_readable_no_260",
              readErr == nil && [defaultRead isEqualToString:defaultPayload]);

    /* 1b. pathsForResourcesOfType:inDirectory: */
    NSArray *paths = [appBundle pathsForResourcesOfType:@"json5" inDirectory:@"ColorByteThemes"];
    checkBool("paths_subdir_count", paths != nil && [paths count] == 2);

    NSArray *sortedPaths = [paths sortedArrayUsingSelector:@selector(compare:)];
    NSString *p0 = ([sortedPaths count] >= 1) ? [sortedPaths objectAtIndex:0] : nil;
    NSString *p1 = ([sortedPaths count] >= 2) ? [sortedPaths objectAtIndex:1] : nil;
    checkBool(
        "path_dark_suffix_exists",
        p0 != nil &&
            [p0 hasSuffix:@"/HexFiendProbe.app/Contents/Resources/ColorByteThemes/Dark.json5"] &&
            [fm fileExistsAtPath:p0]);
    checkBool(
        "path_default_suffix_exists",
        p1 != nil &&
            [p1 hasSuffix:@"/HexFiendProbe.app/Contents/Resources/ColorByteThemes/Default.json5"] &&
            [fm fileExistsAtPath:p1]);

    /* 1c. URLForResource:withExtension:subdirectory: */
    NSURL *singleURL = [appBundle URLForResource:@"Default"
                                   withExtension:@"json5"
                                    subdirectory:@"ColorByteThemes"];
    checkBool("single_url_non_nil", singleURL != nil && [singleURL isFileURL]);
    checkBool(
        "single_url_suffix",
        singleURL != nil &&
            [[singleURL path]
                hasSuffix:@"/HexFiendProbe.app/Contents/Resources/ColorByteThemes/Default.json5"]);
    readErr = nil;
    NSString *singleRead = singleURL ? [NSString stringWithContentsOfURL:singleURL
                                                                encoding:NSUTF8StringEncoding
                                                                   error:&readErr]
                                     : nil;
    checkBool("single_url_readable", readErr == nil && [singleRead isEqualToString:defaultPayload]);

    /* 1d. Top-level resource (subdirectory:nil) */
    NSArray *topUrls = [appBundle URLsForResourcesWithExtension:@"json5" subdirectory:nil];
    BOOL foundTop = NO;
    for (NSURL *u in topUrls) {
        if ([[u path] hasSuffix:@"/HexFiendProbe.app/Contents/Resources/TopLevel.json5"]) {
            readErr = nil;
            NSString *s = [NSString stringWithContentsOfURL:u
                                                   encoding:NSUTF8StringEncoding
                                                      error:&readErr];
            if (readErr == nil && [s isEqualToString:topPayload]) {
                foundTop = YES;
            }
        }
    }
    checkBool("url_top_level_found_readable", foundTop);

    /* ------------------------------------------------------------------
     * Part 2: 0-byte Info.plist (Pulse.app stderr 3840 parse-spam check)
     * ------------------------------------------------------------------ */
    NSString *fwPath = [rootDir stringByAppendingPathComponent:@"EmptyInfo.framework"];
    NSString *fwResDir = [fwPath stringByAppendingPathComponent:@"Versions/A/Resources"];
    checkBool("setup_empty_fw_dir", [fm createDirectoryAtPath:fwResDir
                                        withIntermediateDirectories:YES
                                                         attributes:nil
                                                              error:NULL]);
    checkBool("setup_empty_fw_plist",
              [[NSData data] writeToFile:[fwResDir stringByAppendingPathComponent:@"Info.plist"]
                              atomically:YES]);
    [fm createSymbolicLinkAtPath:[fwPath stringByAppendingPathComponent:@"Versions/Current"]
             withDestinationPath:@"A"
                           error:NULL];
    [fm createSymbolicLinkAtPath:[fwPath stringByAppendingPathComponent:@"Resources"]
             withDestinationPath:@"Versions/Current/Resources"
                           error:NULL];

    NSString *emptyAppPath = [rootDir stringByAppendingPathComponent:@"EmptyInfo.app"];
    NSString *emptyAppContents = [emptyAppPath stringByAppendingPathComponent:@"Contents"];
    checkBool("setup_empty_app_dir", [fm createDirectoryAtPath:emptyAppContents
                                         withIntermediateDirectories:YES
                                                          attributes:nil
                                                               error:NULL]);
    checkBool("setup_empty_app_plist",
              [[NSData data]
                  writeToFile:[emptyAppContents stringByAppendingPathComponent:@"Info.plist"]
                   atomically:YES]);

    NSString *stderrCapturePath = [rootDir stringByAppendingPathComponent:@"stderr_capture.txt"];
    int savedStderr = dup(STDERR_FILENO);
    int capFd =
        open([stderrCapturePath fileSystemRepresentation], O_CREAT | O_WRONLY | O_TRUNC, 0600);
    if (savedStderr >= 0 && capFd >= 0) {
        fflush(stderr);
        dup2(capFd, STDERR_FILENO);
        close(capFd);
    }

    NSBundle *emptyFw = [NSBundle bundleWithPath:fwPath];
    NSDictionary *fwInfo = [emptyFw infoDictionary];
    NSString *fwId = [emptyFw bundleIdentifier];

    NSBundle *emptyApp = [NSBundle bundleWithPath:emptyAppPath];
    NSDictionary *appInfo = [emptyApp infoDictionary];
    NSString *appId = [emptyApp bundleIdentifier];

    fflush(stderr);
    if (savedStderr >= 0) {
        dup2(savedStderr, STDERR_FILENO);
        close(savedStderr);
    }

    checkBool("empty_fw_bundle_non_nil", emptyFw != nil);
    checkBool("empty_fw_info_dict_valid",
              fwInfo == nil ||
                  ([fwInfo isKindOfClass:[NSDictionary class]] && [fwInfo count] == 0));
    checkBool("empty_fw_id_nil", fwId == nil);

    checkBool("empty_app_bundle_non_nil", emptyApp != nil);
    checkBool("empty_app_info_dict_valid",
              appInfo == nil ||
                  ([appInfo isKindOfClass:[NSDictionary class]] && [appInfo count] == 0));
    checkBool("empty_app_id_nil", appId == nil);

    NSString *capturedErr = [NSString stringWithContentsOfFile:stderrCapturePath
                                                      encoding:NSUTF8StringEncoding
                                                         error:NULL];
    BOOL has3840Spam =
        (capturedErr != nil) &&
        ([capturedErr rangeOfString:@"3840"].location != NSNotFound ||
         [capturedErr rangeOfString:@"NSCocoaErrorDomain"].location != NSNotFound ||
         [capturedErr rangeOfString:@"error parsing the Info.plist"].location != NSNotFound);
    checkBool("empty_plist_zero_stderr_3840_spam", !has3840Spam);
    if (has3840Spam) {
        fprintf(stderr, "UNEXPECTED_STDERR_SPAM:\n%s\n", [capturedErr UTF8String]);
    }

    [fm removeItemAtPath:rootDir error:NULL];

    printf("CHECKS=%d\n", gChecks);
    printf("FAILS=%d\n", gFails);
    printf("HB-P2-LIVE-28-PROBE-DONE\n");
    [pool drain];
    return gFails == 0 ? 0 : 1;
}
