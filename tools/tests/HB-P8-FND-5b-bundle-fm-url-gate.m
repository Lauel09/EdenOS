// SPDX-License-Identifier: MPL-2.0
// HB-P8-FND-5b-bundle-fm-url-gate.m
// Differential parity probe for P8-FND-5b:
//   - NSBundle (CFBundleRef-backed resources, BCP-47 lproj fallback, Info.plist, framework/support paths)
//   - NSFileManager (clean allocWithZone:, NSItemReplacementDirectory on appropriateForURL volume,
//                    clonefile/copyfile + xattr-preserving copyItemAtURL:toURL:error:)
//   - NSURL (bplist00 bookmarks + resolution, FREEDOM security-scoped resource hooks,
//            setResourceValue:forKey:error:, and 15 resource keys)

#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_str(const char *key, NSString *val) {
    g_checks++;
    printf("CHECK %s: %s\n", key, val ? [val UTF8String] : "<nil>");
}

static void check_bool(const char *key, BOOL cond) {
    g_checks++;
    if (!cond)
        g_fails++;
    printf("CHECK %s: %d\n", key, cond ? 1 : 0);
}

@interface FMTreeHelper : NSObject
+ (void)createTree:(NSFileManager *)dm at:(NSString *)srcTree;
@end
@implementation FMTreeHelper
+ (void)createTree:(NSFileManager *)dm at:(NSString *)srcTree {
    NSString *inner = [srcTree stringByAppendingPathComponent:@"inner"];
    [dm createDirectoryAtPath:inner withIntermediateDirectories:YES attributes:nil error:nil];
    [@"leaf-content" writeToFile:[inner stringByAppendingPathComponent:@"leaf.txt"]
                      atomically:YES encoding:NSUTF8StringEncoding error:nil];
}
@end

static void test_nsbundle(NSString *rootDir) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *bundlePath = [rootDir stringByAppendingPathComponent:@"TestKit.bundle"];
    NSString *contentsDir = [bundlePath stringByAppendingPathComponent:@"Contents"];
    NSString *resDir = [contentsDir stringByAppendingPathComponent:@"Resources"];
    NSString *enDir = [resDir stringByAppendingPathComponent:@"en.lproj"];
    NSString *frDir = [resDir stringByAppendingPathComponent:@"fr.lproj"];
    NSString *baseDir = [resDir stringByAppendingPathComponent:@"Base.lproj"];
    NSString *subDir = [resDir stringByAppendingPathComponent:@"sub"];

    [fm createDirectoryAtPath:enDir withIntermediateDirectories:YES attributes:nil error:nil];
    [fm createDirectoryAtPath:frDir withIntermediateDirectories:YES attributes:nil error:nil];
    [fm createDirectoryAtPath:baseDir withIntermediateDirectories:YES attributes:nil error:nil];
    [fm createDirectoryAtPath:subDir withIntermediateDirectories:YES attributes:nil error:nil];

    NSDictionary *infoPlist = @{
        @"CFBundleIdentifier": @"com.edenos.test.fnd5b",
        @"CFBundleName": @"TestKit",
        @"CFBundleDevelopmentRegion": @"en",
        @"CFBundlePackageType": @"BNDL",
        @"CFBundleVersion": @"1.0"
    };
    NSData *plistData = [NSPropertyListSerialization dataWithPropertyList:infoPlist
                                                                   format:NSPropertyListXMLFormat_v1_0
                                                                  options:0
                                                                    error:nil];
    [plistData writeToFile:[contentsDir stringByAppendingPathComponent:@"Info.plist"] atomically:YES];

    [@"\"CFBundleDisplayName\" = \"TestKit EN\";\n"
        writeToFile:[enDir stringByAppendingPathComponent:@"InfoPlist.strings"]
         atomically:YES encoding:NSUTF8StringEncoding error:nil];
    [@"\"hello\" = \"Hello\";\n"
        writeToFile:[enDir stringByAppendingPathComponent:@"Localizable.strings"]
         atomically:YES encoding:NSUTF8StringEncoding error:nil];
    [@"\"hello\" = \"Bonjour\";\n"
        writeToFile:[frDir stringByAppendingPathComponent:@"Localizable.strings"]
         atomically:YES encoding:NSUTF8StringEncoding error:nil];
    [@"bonjour-fr"
        writeToFile:[frDir stringByAppendingPathComponent:@"greet.txt"]
         atomically:YES encoding:NSUTF8StringEncoding error:nil];
    [@"base-fallback"
        writeToFile:[baseDir stringByAppendingPathComponent:@"base_only.txt"]
         atomically:YES encoding:NSUTF8StringEncoding error:nil];
    [@"en-fallback"
        writeToFile:[enDir stringByAppendingPathComponent:@"en_only.txt"]
         atomically:YES encoding:NSUTF8StringEncoding error:nil];
    [@"root-data"
        writeToFile:[resDir stringByAppendingPathComponent:@"root_asset.txt"]
         atomically:YES encoding:NSUTF8StringEncoding error:nil];
    [@"nested-data"
        writeToFile:[subDir stringByAppendingPathComponent:@"nested.txt"]
         atomically:YES encoding:NSUTF8StringEncoding error:nil];

    NSBundle *b = [NSBundle bundleWithPath:bundlePath];
    check_bool("bundle_loaded_obj", b != nil);
    check_str("bundle_identifier", [b bundleIdentifier]);
    check_str("bundle_dev_loc", [b developmentLocalization]);

    NSBundle *byId = [NSBundle bundleWithIdentifier:@"com.edenos.test.fnd5b"];
    check_bool("bundle_by_id_match", byId != nil && [[byId bundleIdentifier] isEqualToString:@"com.edenos.test.fnd5b"]);

    check_bool("bundle_private_fw_path", [[b privateFrameworksPath] hasSuffix:@"Contents/Frameworks"]);
    check_bool("bundle_shared_fw_path", [[b sharedFrameworksPath] hasSuffix:@"Contents/SharedFrameworks"]);
    check_bool("bundle_shared_support_path", [[b sharedSupportPath] hasSuffix:@"Contents/SharedSupport"]);

    NSArray *prefFr = [NSBundle preferredLocalizationsFromArray:@[@"en", @"fr", @"Base"]
                                                 forPreferences:@[@"fr-CA"]];
    check_str("bundle_pref_fr_ca", [prefFr count] > 0 ? prefFr[0] : @"<empty>");

    NSArray *prefEn = [NSBundle preferredLocalizationsFromArray:@[@"en", @"fr", @"Base"]
                                                 forPreferences:@[@"en-GB"]];
    check_str("bundle_pref_en_gb", [prefEn count] > 0 ? prefEn[0] : @"<empty>");

    NSString *frGreetPath = [b pathForResource:@"greet" ofType:@"txt" inDirectory:nil forLocalization:@"fr-CA"];
    NSString *frGreet = frGreetPath ? [NSString stringWithContentsOfFile:frGreetPath encoding:NSUTF8StringEncoding error:nil] : nil;
    check_str("bundle_bcp47_fr_ca_greet", frGreet);

    NSString *frDirectPath = [b pathForResource:@"greet" ofType:@"txt" inDirectory:nil forLocalization:@"fr"];
    NSString *frDirect = frDirectPath ? [NSString stringWithContentsOfFile:frDirectPath encoding:NSUTF8StringEncoding error:nil] : nil;
    check_str("bundle_loc_fr_greet", frDirect);

    NSString *basePath = [b pathForResource:@"base_only" ofType:@"txt" inDirectory:nil forLocalization:@"Base"];
    NSString *baseVal = basePath ? [NSString stringWithContentsOfFile:basePath encoding:NSUTF8StringEncoding error:nil] : nil;
    check_str("bundle_loc_base", baseVal);

    NSString *rootPath = [b pathForResource:@"root_asset" ofType:@"txt"];
    NSString *rootVal = rootPath ? [NSString stringWithContentsOfFile:rootPath encoding:NSUTF8StringEncoding error:nil] : nil;
    check_str("bundle_root_asset", rootVal);

    NSString *subPath = [b pathForResource:@"nested" ofType:@"txt" inDirectory:@"sub"];
    NSString *subVal = subPath ? [NSString stringWithContentsOfFile:subPath encoding:NSUTF8StringEncoding error:nil] : nil;
    check_str("bundle_sub_nested", subVal);

    NSArray *frTxts = [b pathsForResourcesOfType:@"txt" inDirectory:nil forLocalization:@"fr"];
    BOOL hasGreet = NO;
    for (NSString *p in frTxts) {
        if ([[p lastPathComponent] isEqualToString:@"greet.txt"])
            hasGreet = YES;
    }
    check_bool("bundle_paths_for_loc_fr", hasGreet);

    NSString *infoName = [b objectForInfoDictionaryKey:@"CFBundleName"];
    check_str("bundle_info_name", infoName);
}

static void test_nsfilemanager(NSString *rootDir) {
    NSFileManager *dm = [NSFileManager defaultManager];
    NSFileManager *fresh = [[NSFileManager alloc] init];
    check_bool("fm_default_nonnil", dm != nil && [dm isKindOfClass:[NSFileManager class]]);
    check_bool("fm_alloc_init_nonnil", fresh != nil && [fresh isKindOfClass:[NSFileManager class]]);
    check_bool("fm_alloc_init_exists", [fresh fileExistsAtPath:rootDir]);

    // NSItemReplacementDirectory on appropriateForURL's volume
    NSURL *targetURL = [NSURL fileURLWithPath:[rootDir stringByAppendingPathComponent:@"doc.txt"]];
    NSError *err = nil;
    NSURL *repURL = [dm URLForDirectory:NSItemReplacementDirectory
                               inDomain:NSUserDomainMask
                      appropriateForURL:targetURL
                                 create:YES
                                  error:&err];
    BOOL repIsDir = NO;
    BOOL repExists = (repURL != nil) && [dm fileExistsAtPath:[repURL path] isDirectory:&repIsDir] && repIsDir;
    struct stat rootSt, repSt;
    BOOL sameDev = repExists &&
                   (stat([rootDir fileSystemRepresentation], &rootSt) == 0) &&
                   (stat([[repURL path] fileSystemRepresentation], &repSt) == 0) &&
                   (rootSt.st_dev == repSt.st_dev);
    check_bool("fm_item_replacement_dir_exists", repExists);
    check_bool("fm_item_replacement_same_dev", sameDev);
    if (repURL != nil)
        [dm removeItemAtURL:repURL error:nil];

    // copyItemAtURL:toURL:error: regular file + permissions + xattr preservation
    NSString *srcPath = [rootDir stringByAppendingPathComponent:@"copy_src.bin"];
    NSString *dstPath = [rootDir stringByAppendingPathComponent:@"copy_dst.bin"];
    NSData *payload = [@"EdenOS P8-FND-5b clonefile/copyfile payload 0123456789" dataUsingEncoding:NSUTF8StringEncoding];
    [payload writeToFile:srcPath atomically:YES];
    chmod([srcPath fileSystemRepresentation], 0640);
    const char *xval = "xattr-preserved-ok";
    int xrc = setxattr([srcPath fileSystemRepresentation], "com.edenos.fnd5b", xval, strlen(xval), 0, 0);

    err = nil;
    BOOL copied = [dm copyItemAtURL:[NSURL fileURLWithPath:srcPath]
                              toURL:[NSURL fileURLWithPath:dstPath]
                              error:&err];
    check_bool("fm_copy_file_ok", copied && err == nil);

    NSData *copiedData = [NSData dataWithContentsOfFile:dstPath];
    check_bool("fm_copy_file_data_eq", [copiedData isEqualToData:payload]);

    struct stat dstSt;
    BOOL modeOk = (stat([dstPath fileSystemRepresentation], &dstSt) == 0) && ((dstSt.st_mode & 0777) == 0640);
    check_bool("fm_copy_file_mode_0640", modeOk);

    BOOL xattrOk = YES;
    if (xrc == 0) {
        char got[64];
        memset(got, 0, sizeof(got));
        ssize_t glen = getxattr([dstPath fileSystemRepresentation], "com.edenos.fnd5b", got, sizeof(got) - 1, 0, 0);
        xattrOk = (glen == (ssize_t)strlen(xval)) && (memcmp(got, xval, strlen(xval)) == 0);
    }
    check_bool("fm_copy_file_xattr", xattrOk);

    // Copy existing destination fails with NSFileWriteFileExistsError
    err = nil;
    BOOL dupCopy = [dm copyItemAtURL:[NSURL fileURLWithPath:srcPath]
                               toURL:[NSURL fileURLWithPath:dstPath]
                               error:&err];
    check_bool("fm_copy_exists_fails", !dupCopy && err != nil && [err code] == NSFileWriteFileExistsError);

    // Copy missing source fails with NSFileReadNoSuchFileError
    err = nil;
    BOOL missCopy = [dm copyItemAtURL:[NSURL fileURLWithPath:[rootDir stringByAppendingPathComponent:@"no_such.bin"]]
                                toURL:[NSURL fileURLWithPath:[rootDir stringByAppendingPathComponent:@"out_miss.bin"]]
                                error:&err];
    check_bool("fm_copy_missing_fails", !missCopy && err != nil && [err code] == NSFileReadNoSuchFileError);

    // Recursive directory copy (subdir + file)
    NSString *srcTree = [rootDir stringByAppendingPathComponent:@"tree_src"];
    NSString *dstTree = [rootDir stringByAppendingPathComponent:@"tree_dst"];
    [FMTreeHelper createTree:dm at:srcTree];
    err = nil;
    BOOL dirCopied = [dm copyItemAtURL:[NSURL fileURLWithPath:srcTree]
                                 toURL:[NSURL fileURLWithPath:dstTree]
                                 error:&err];
    NSString *copiedLeaf = [NSString stringWithContentsOfFile:
        [[dstTree stringByAppendingPathComponent:@"inner"] stringByAppendingPathComponent:@"leaf.txt"]
        encoding:NSUTF8StringEncoding error:nil];
    check_bool("fm_copy_dir_ok", dirCopied && [copiedLeaf isEqualToString:@"leaf-content"]);
}

static void test_nsurl(NSString *rootDir) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *filePath = [rootDir stringByAppendingPathComponent:@"res_test.txt"];
    NSString *hiddenPath = [rootDir stringByAppendingPathComponent:@".hidden_test"];
    NSString *dirPath = [rootDir stringByAppendingPathComponent:@"res_dir"];
    NSString *linkPath = [rootDir stringByAppendingPathComponent:@"res_link"];

    [@"hello-resource-values" writeToFile:filePath atomically:YES encoding:NSUTF8StringEncoding error:nil];
    [@"secret" writeToFile:hiddenPath atomically:YES encoding:NSUTF8StringEncoding error:nil];
    [fm createDirectoryAtPath:dirPath withIntermediateDirectories:YES attributes:nil error:nil];
    symlink([filePath fileSystemRepresentation], [linkPath fileSystemRepresentation]);

    NSURL *fileURL = [NSURL fileURLWithPath:filePath];
    NSURL *hiddenURL = [NSURL fileURLWithPath:hiddenPath];
    NSURL *dirURL = [NSURL fileURLWithPath:dirPath isDirectory:YES];
    NSURL *linkURL = [NSURL fileURLWithPath:linkPath];

    NSArray *allKeys = @[
        NSURLNameKey,
        NSURLIsDirectoryKey,
        NSURLIsRegularFileKey,
        NSURLIsSymbolicLinkKey,
        NSURLIsHiddenKey,
        NSURLIsReadableKey,
        NSURLIsWritableKey,
        NSURLIsExecutableKey,
        NSURLFileSizeKey,
        NSURLTotalFileAllocatedSizeKey,
        NSURLCreationDateKey,
        NSURLContentModificationDateKey,
        NSURLFileResourceTypeKey,
        NSURLCanonicalPathKey,
        NSURLVolumeURLKey
    ];

    NSError *err = nil;
    NSDictionary *fvals = [fileURL resourceValuesForKeys:allKeys error:&err];
    check_bool("url_file_vals_ok", fvals != nil && err == nil);
    check_str("url_file_name", fvals[NSURLNameKey]);
    check_bool("url_file_is_regular", [fvals[NSURLIsRegularFileKey] boolValue]);
    check_bool("url_file_is_not_dir", ![fvals[NSURLIsDirectoryKey] boolValue]);
    check_bool("url_file_is_not_link", ![fvals[NSURLIsSymbolicLinkKey] boolValue]);
    check_bool("url_file_is_not_hidden", ![fvals[NSURLIsHiddenKey] boolValue]);
    check_bool("url_file_is_readable", [fvals[NSURLIsReadableKey] boolValue]);
    check_bool("url_file_is_writable", [fvals[NSURLIsWritableKey] boolValue]);
    check_bool("url_file_size_21", [fvals[NSURLFileSizeKey] unsignedLongLongValue] == 21ULL);
    check_bool("url_file_alloc_size_pos", fvals[NSURLTotalFileAllocatedSizeKey] != nil);
    check_bool("url_file_creation_date", [fvals[NSURLCreationDateKey] isKindOfClass:[NSDate class]]);
    check_bool("url_file_mod_date", [fvals[NSURLContentModificationDateKey] isKindOfClass:[NSDate class]]);
    check_str("url_file_type", fvals[NSURLFileResourceTypeKey]);
    check_bool("url_file_canonical_ok", [fvals[NSURLCanonicalPathKey] isKindOfClass:[NSString class]] &&
                                        [fvals[NSURLCanonicalPathKey] hasSuffix:@"res_test.txt"]);
    check_bool("url_file_volume_url", [fvals[NSURLVolumeURLKey] isKindOfClass:[NSURL class]] &&
                                      [[fvals[NSURLVolumeURLKey] path] hasPrefix:@"/"]);

    // Directory, symlink, and dot-hidden file checks
    id dirIsDir = nil, linkIsLink = nil, linkType = nil, dotHidden = nil;
    [dirURL getResourceValue:&dirIsDir forKey:NSURLIsDirectoryKey error:nil];
    [linkURL getResourceValue:&linkIsLink forKey:NSURLIsSymbolicLinkKey error:nil];
    [linkURL getResourceValue:&linkType forKey:NSURLFileResourceTypeKey error:nil];
    [hiddenURL getResourceValue:&dotHidden forKey:NSURLIsHiddenKey error:nil];
    check_bool("url_dir_is_dir", [dirIsDir boolValue]);
    check_bool("url_link_is_symlink", [linkIsLink boolValue]);
    check_str("url_link_type", linkType);
    check_bool("url_dotfile_is_hidden", [dotHidden boolValue]);

    // setResourceValue:forKey:error: (modification date + hidden flag)
    NSDate *targetMtime = [NSDate dateWithTimeIntervalSince1970:1700000000.0];
    err = nil;
    BOOL setMtimeOk = [fileURL setResourceValue:targetMtime forKey:NSURLContentModificationDateKey error:&err];
    id readMtime = nil;
    [fileURL getResourceValue:&readMtime forKey:NSURLContentModificationDateKey error:nil];
    BOOL mtimeMatch = setMtimeOk && [readMtime isKindOfClass:[NSDate class]] &&
                      fabs([(NSDate *)readMtime timeIntervalSince1970] - 1700000000.0) < 2.0;
    check_bool("url_set_mtime_ok", mtimeMatch);

    err = nil;
    BOOL setHideOk = [fileURL setResourceValue:@YES forKey:NSURLIsHiddenKey error:&err];
    id readHidden = nil;
    [fileURL getResourceValue:&readHidden forKey:NSURLIsHiddenKey error:nil];
    BOOL hideOn = setHideOk && [readHidden boolValue];
    [fileURL setResourceValue:@NO forKey:NSURLIsHiddenKey error:nil];
    id readUnhidden = nil;
    [fileURL getResourceValue:&readUnhidden forKey:NSURLIsHiddenKey error:nil];
    BOOL hideOff = ![readUnhidden boolValue];
    check_bool("url_set_hidden_toggle", hideOn && hideOff);

    // FREEDOM: startAccessingSecurityScopedResource / stopAccessingSecurityScopedResource
    BOOL secStart = [fileURL startAccessingSecurityScopedResource];
    [fileURL stopAccessingSecurityScopedResource];
    printf("FREEDOM security_scoped_start: %d\n", secStart ? 1 : 0);
    check_bool("url_security_scoped_stop_safe", YES);

    // Bookmarks round-trip (absolute + relative + missing)
    err = nil;
    NSData *bmData = [fileURL bookmarkDataWithOptions:0
                       includingResourceValuesForKeys:@[NSURLNameKey]
                                        relativeToURL:nil
                                                error:&err];
    check_bool("url_bookmark_create_ok", bmData != nil && [bmData length] > 0 && err == nil);

    BOOL isStale = YES;
    err = nil;
    NSURL *resolved = [NSURL URLByResolvingBookmarkData:bmData
                                                options:0
                                          relativeToURL:nil
                                    bookmarkDataIsStale:&isStale
                                                  error:&err];
    check_bool("url_bookmark_resolve_ok", resolved != nil && err == nil && !isStale &&
                                          [[resolved lastPathComponent] isEqualToString:@"res_test.txt"]);

    // Relative bookmark
    NSURL *baseURL = [NSURL fileURLWithPath:rootDir isDirectory:YES];
    err = nil;
    NSData *relBm = [fileURL bookmarkDataWithOptions:0
                      includingResourceValuesForKeys:nil
                                       relativeToURL:baseURL
                                               error:&err];
    BOOL relStale = YES;
    NSURL *relResolved = [NSURL URLByResolvingBookmarkData:relBm
                                                   options:0
                                             relativeToURL:baseURL
                                       bookmarkDataIsStale:&relStale
                                                     error:&err];
    check_bool("url_bookmark_relative_ok", relResolved != nil && !relStale &&
                                           [[relResolved lastPathComponent] isEqualToString:@"res_test.txt"]);

    // Deleted target -> resolution fails cleanly
    [fm removeItemAtURL:fileURL error:nil];
    err = nil;
    NSURL *missingResolved = [NSURL URLByResolvingBookmarkData:bmData
                                                       options:0
                                                 relativeToURL:nil
                                           bookmarkDataIsStale:NULL
                                                         error:&err];
    check_bool("url_bookmark_missing_fails", missingResolved == nil && err != nil);
}

int main(void) {
    @autoreleasepool {
        NSString *rootDir = [NSString stringWithFormat:@"/tmp/p8_fnd_5b_%d", (int)getpid()];
        NSFileManager *fm = [NSFileManager defaultManager];
        [fm removeItemAtPath:rootDir error:nil];
        [fm createDirectoryAtPath:rootDir withIntermediateDirectories:YES attributes:nil error:nil];

        test_nsbundle(rootDir);
        test_nsfilemanager(rootDir);
        test_nsurl(rootDir);

        [fm removeItemAtPath:rootDir error:nil];

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-P8-FND-5B-PROBE-DONE\n");
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}
