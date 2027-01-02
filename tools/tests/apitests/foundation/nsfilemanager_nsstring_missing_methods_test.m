// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// nsfilemanager_nsstring_missing_methods_test.m
// Host-first parity test for common missing NSFileManager and NSString methods.

#import <Foundation/Foundation.h>
#import <stdio.h>
#import <stdlib.h>
#import <unistd.h>
#include <sys/stat.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, BOOL ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

static BOOL write_string(NSString *string, NSString *path) {
    return [string writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:NULL];
}

int main(void) {
    setbuf(stdout, NULL);
    @autoreleasepool {
        NSFileManager *fileManager = [NSFileManager defaultManager];
        NSString *root = [NSTemporaryDirectory()
            stringByAppendingPathComponent:[NSString
                                               stringWithFormat:@"nsfm-test-%d", (int)getpid()]];
        [fileManager createDirectoryAtPath:root
               withIntermediateDirectories:YES
                                attributes:nil
                                     error:NULL];

        NSURL *home = [fileManager homeDirectoryForCurrentUser];
        check("home_current_non_nil", home != nil);
        check("home_current_file_url", [home isFileURL]);
        check("home_current_path_matches", [[home path] isEqualToString:NSHomeDirectory()]);

        NSURL *rootHome = [fileManager homeDirectoryForUser:@"root"];
        check("home_root_non_nil", rootHome != nil);
        check("home_root_file_url", [rootHome isFileURL]);
        check("home_root_absolute", [[rootHome path] hasPrefix:@"/"]);
        check("home_missing_user_nil",
              [fileManager homeDirectoryForUser:@"eden-no-such-user-xyz"] == nil);

        NSString *source = [root stringByAppendingPathComponent:@"source.txt"];
        NSString *destination = [root stringByAppendingPathComponent:@"destination.txt"];
        NSString *backup = [root stringByAppendingPathComponent:@"backup.txt"];
        write_string(@"new-content", source);
        write_string(@"old-content", destination);
        NSURL *resultURL = nil;
        NSError *error = nil;
        BOOL replaced = [fileManager replaceItemAtURL:[NSURL fileURLWithPath:destination]
                                        withItemAtURL:[NSURL fileURLWithPath:source]
                                       backupItemName:@"backup.txt"
                                              options:0
                                     resultingItemURL:&resultURL
                                                error:&error];
        check("replace_success", replaced && error == nil);
        check("replace_result_url",
              resultURL != nil && [[resultURL path] isEqualToString:destination]);
        check("replace_destination_content",
              [NSString stringWithContentsOfFile:destination
                                        encoding:NSUTF8StringEncoding
                                           error:NULL] != nil &&
                  [[NSString stringWithContentsOfFile:destination
                                             encoding:NSUTF8StringEncoding
                                                error:NULL] isEqualToString:@"new-content"]);
        check("replace_source_removed", ![fileManager fileExistsAtPath:source]);
        check("replace_backup_removed_default", ![fileManager fileExistsAtPath:backup]);

        write_string(@"newer-content", source);
        write_string(@"older-content", destination);
        resultURL = nil;
        error = nil;
        replaced =
            [fileManager replaceItemAtURL:[NSURL fileURLWithPath:destination]
                            withItemAtURL:[NSURL fileURLWithPath:source]
                           backupItemName:@"backup.txt"
                                  options:NSFileManagerItemReplacementWithoutDeletingBackupItem
                         resultingItemURL:&resultURL
                                    error:&error];
        check("replace_keep_backup_success", replaced && error == nil);
        check("replace_keep_backup_exists", [fileManager fileExistsAtPath:backup]);
        check("replace_keep_backup_content",
              [[NSString stringWithContentsOfFile:backup encoding:NSUTF8StringEncoding
                                            error:NULL] isEqualToString:@"older-content"]);
        check("replace_keep_destination_content",
              [[NSString stringWithContentsOfFile:destination
                                         encoding:NSUTF8StringEncoding
                                            error:NULL] isEqualToString:@"newer-content"]);

        /* Backup name already exists: default leaves it untouched; keep
         * overwrites it with the displaced original (macOS 26 behaviour). */
        NSString *origDir = [root stringByAppendingPathComponent:@"origdir"];
        NSString *newDir = [root stringByAppendingPathComponent:@"newdir"];
        NSString *preBackup = [root stringByAppendingPathComponent:@"predir"];
        NSString *oldDirPath = [origDir stringByAppendingPathComponent:@"old.txt"];
        NSString *newDirPath = [newDir stringByAppendingPathComponent:@"new.txt"];
        [fileManager createDirectoryAtPath:origDir
               withIntermediateDirectories:YES
                                attributes:nil
                                     error:NULL];
        [fileManager createDirectoryAtPath:newDir
               withIntermediateDirectories:YES
                                attributes:nil
                                     error:NULL];
        [fileManager createDirectoryAtPath:preBackup
               withIntermediateDirectories:YES
                                attributes:nil
                                     error:NULL];
        write_string(@"old-dir", oldDirPath);
        write_string(@"new-dir", newDirPath);
        write_string(@"pre-backup", [preBackup stringByAppendingPathComponent:@"pre.txt"]);
        resultURL = nil;
        error = nil;
        BOOL dirReplaced = [fileManager replaceItemAtURL:[NSURL fileURLWithPath:origDir]
                                           withItemAtURL:[NSURL fileURLWithPath:newDir]
                                          backupItemName:@"predir"
                                                 options:0
                                        resultingItemURL:&resultURL
                                                   error:&error];
        check("replace_directory_success", dirReplaced && error == nil);
        check(
            "replace_directory_content",
            [[NSString stringWithContentsOfFile:[origDir stringByAppendingPathComponent:@"new.txt"]
                                       encoding:NSUTF8StringEncoding
                                          error:NULL] isEqualToString:@"new-dir"]);
        check("replace_directory_old_gone", ![fileManager fileExistsAtPath:oldDirPath]);
        check("replace_existing_backup_untouched_default",
              [[NSString
                  stringWithContentsOfFile:[preBackup stringByAppendingPathComponent:@"pre.txt"]
                                  encoding:NSUTF8StringEncoding
                                     error:NULL] isEqualToString:@"pre-backup"] &&
                  ![fileManager
                      fileExistsAtPath:[preBackup stringByAppendingPathComponent:@"old.txt"]]);

        [fileManager removeItemAtPath:origDir error:NULL];
        [fileManager createDirectoryAtPath:origDir
               withIntermediateDirectories:YES
                                attributes:nil
                                     error:NULL];
        [fileManager createDirectoryAtPath:newDir
               withIntermediateDirectories:YES
                                attributes:nil
                                     error:NULL];
        write_string(@"old-again", [origDir stringByAppendingPathComponent:@"old.txt"]);
        write_string(@"new-again", [newDir stringByAppendingPathComponent:@"new.txt"]);
        resultURL = nil;
        error = nil;
        BOOL keepExisting =
            [fileManager replaceItemAtURL:[NSURL fileURLWithPath:origDir]
                            withItemAtURL:[NSURL fileURLWithPath:newDir]
                           backupItemName:@"predir"
                                  options:NSFileManagerItemReplacementWithoutDeletingBackupItem
                         resultingItemURL:&resultURL
                                    error:&error];
        check("replace_existing_backup_keep_success", keepExisting && error == nil);
        check("replace_existing_backup_overwritten_keep",
              [[NSString
                  stringWithContentsOfFile:[preBackup stringByAppendingPathComponent:@"old.txt"]
                                  encoding:NSUTF8StringEncoding
                                     error:NULL] isEqualToString:@"old-again"] &&
                  ![fileManager
                      fileExistsAtPath:[preBackup stringByAppendingPathComponent:@"pre.txt"]]);

        /* A bundle-shaped non-empty directory replaces like a directory. */
        NSString *origBundle = [root stringByAppendingPathComponent:@"Old.app"];
        NSString *newBundle = [root stringByAppendingPathComponent:@"New.app"];
        [fileManager createDirectoryAtPath:[origBundle stringByAppendingPathComponent:@"Contents"]
               withIntermediateDirectories:YES
                                attributes:nil
                                     error:NULL];
        [fileManager createDirectoryAtPath:[newBundle stringByAppendingPathComponent:@"Contents"]
               withIntermediateDirectories:YES
                                attributes:nil
                                     error:NULL];
        write_string(@"old-bundle",
                     [origBundle stringByAppendingPathComponent:@"Contents/Info.plist"]);
        write_string(@"new-bundle",
                     [newBundle stringByAppendingPathComponent:@"Contents/Info.plist"]);
        resultURL = nil;
        error = nil;
        BOOL bundleReplaced = [fileManager replaceItemAtURL:[NSURL fileURLWithPath:origBundle]
                                              withItemAtURL:[NSURL fileURLWithPath:newBundle]
                                             backupItemName:@"bundlebackup"
                                                    options:0
                                           resultingItemURL:&resultURL
                                                      error:&error];
        check("replace_bundle_success", bundleReplaced && error == nil);
        check(
            "replace_bundle_content",
            [[NSString
                stringWithContentsOfFile:[origBundle
                                             stringByAppendingPathComponent:@"Contents/Info.plist"]
                                encoding:NSUTF8StringEncoding
                                   error:NULL] isEqualToString:@"new-bundle"]);
        check(
            "replace_bundle_backup_removed_default",
            ![fileManager fileExistsAtPath:[root stringByAppendingPathComponent:@"bundlebackup"]]);

        /* Failure after moving the original must roll it back. */
        if (geteuid() != 0) {
            NSString *rollbackDest = [root stringByAppendingPathComponent:@"rollback.txt"];
            NSString *lockedDir = [root stringByAppendingPathComponent:@"locked-source"];
            NSString *lockedSource = [lockedDir stringByAppendingPathComponent:@"new.txt"];
            write_string(@"original-survives", rollbackDest);
            [fileManager createDirectoryAtPath:lockedDir
                   withIntermediateDirectories:YES
                                    attributes:nil
                                         error:NULL];
            write_string(@"cannot-move", lockedSource);
            chmod([lockedDir fileSystemRepresentation], 0555);
            resultURL = nil;
            error = nil;
            BOOL rollbackReplace =
                [fileManager replaceItemAtURL:[NSURL fileURLWithPath:rollbackDest]
                                withItemAtURL:[NSURL fileURLWithPath:lockedSource]
                               backupItemName:@"rollbackbackup"
                                      options:0
                             resultingItemURL:&resultURL
                                        error:&error];
            chmod([lockedDir fileSystemRepresentation], 0755);
            check("replace_failure_reports_error", !rollbackReplace && error != nil);
            check("replace_failure_restores_original",
                  [[NSString stringWithContentsOfFile:rollbackDest
                                             encoding:NSUTF8StringEncoding
                                                error:NULL] isEqualToString:@"original-survives"]);
            check("replace_failure_no_backup_left",
                  ![fileManager
                      fileExistsAtPath:[root stringByAppendingPathComponent:@"rollbackbackup"]]);
        }

        NSString *trashPath = [root stringByAppendingPathComponent:@"trash-me.txt"];
        write_string(@"trash", trashPath);
        NSURL *trashedURL = nil;
        error = nil;
        BOOL trashed = [fileManager trashItemAtURL:[NSURL fileURLWithPath:trashPath]
                                  resultingItemURL:&trashedURL
                                             error:&error];
        check("trash_success", trashed && error == nil);
        check("trash_original_removed", ![fileManager fileExistsAtPath:trashPath]);
        check("trash_result_exists", trashedURL != nil && [trashedURL isFileURL] &&
                                         [fileManager fileExistsAtPath:[trashedURL path]]);
        if (trashedURL != nil)
            [fileManager removeItemAtPath:[trashedURL path] error:NULL];

        NSURL *missingResult = nil;
        error = nil;
        BOOL missingTrash = [fileManager
              trashItemAtURL:
                  [NSURL fileURLWithPath:[root stringByAppendingPathComponent:@"no-such-file"]]
            resultingItemURL:&missingResult
                       error:&error];
        check("trash_missing_fails", !missingTrash && error != nil);

        NSString *target = [root stringByAppendingPathComponent:@"target.txt"];
        NSString *link = [root stringByAppendingPathComponent:@"link.txt"];
        write_string(@"target", target);
        [fileManager createSymbolicLinkAtPath:link withDestinationPath:target error:NULL];
        NSString *resolvedLink = [link stringByResolvingSymlinksInPath];
        NSString *resolvedTarget = [target stringByResolvingSymlinksInPath];
        check("resolve_symlink_equals_target", [resolvedLink isEqualToString:resolvedTarget]);
        check("resolve_symlink_suffix", [resolvedLink hasSuffix:@"target.txt"]);
        check("resolve_double_slash",
              [[@"foo//bar/./baz" stringByResolvingSymlinksInPath] isEqualToString:@"foo/bar/baz"]);
        const char *oldHome = getenv("HOME");
        NSString *savedHome = oldHome != NULL ? [NSString stringWithUTF8String:oldHome] : nil;
        setenv("HOME", [root fileSystemRepresentation], 1);
        NSString *tildeResolved = [@"~/eden-missing-probe" stringByResolvingSymlinksInPath];
        NSString *tildeExpected = [[NSHomeDirectory() stringByResolvingSymlinksInPath]
            stringByAppendingPathComponent:@"eden-missing-probe"];
        check("resolve_tilde", [tildeResolved isEqualToString:tildeExpected]);
        if (savedHome != nil)
            setenv("HOME", [savedHome fileSystemRepresentation], 1);
        else
            unsetenv("HOME");
        NSString *normalized =
            [[root stringByAppendingPathComponent:@"no-such-dir/../normalized.txt"]
                stringByResolvingSymlinksInPath];
        check("resolve_normalizes_dotdot",
              [normalized hasSuffix:@"/normalized.txt"] &&
                  [normalized rangeOfString:@".."].location == NSNotFound);

        check("localized_contains_yes",
              [@"Hello World" localizedCaseInsensitiveContainsString:@"WORLD"]);
        check("localized_contains_no",
              ![@"Hello World" localizedCaseInsensitiveContainsString:@"xyz"]);
        check("localized_lowercase",
              [[@"HeLLo" localizedLowercaseString] isEqualToString:@"hello"]);
        check("localized_uppercase",
              [[@"HeLLo" localizedUppercaseString] isEqualToString:@"HELLO"]);
        check("localized_capitalized",
              [[@"hELLo wORld" localizedCapitalizedString] isEqualToString:@"Hello World"]);

        /* #326: fileAttributesAtPath:traverseLink: must let the kernel resolve
         * symlinks so loops return nil (ELOOP) and relative links resolve from
         * the link's own directory rather than the process working directory. */
        NSString *loopA = [root stringByAppendingPathComponent:@"loopA"];
        NSString *loopB = [root stringByAppendingPathComponent:@"loopB"];
        [fileManager createSymbolicLinkAtPath:loopA withDestinationPath:loopB error:NULL];
        [fileManager createSymbolicLinkAtPath:loopB withDestinationPath:loopA error:NULL];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        NSDictionary *loopTraversed = [fileManager fileAttributesAtPath:loopA traverseLink:YES];
        NSDictionary *loopUntraversed = [fileManager fileAttributesAtPath:loopA traverseLink:NO];
        check("attrs_symlink_loop_traverse_no_crash",
              [[loopTraversed objectForKey:NSFileType] isEqualToString:NSFileTypeSymbolicLink]);
        check("attrs_symlink_loop_notraverse_link",
              [[loopUntraversed objectForKey:NSFileType] isEqualToString:NSFileTypeSymbolicLink]);

        NSString *relDir = [root stringByAppendingPathComponent:@"reldir"];
        [fileManager createDirectoryAtPath:relDir
               withIntermediateDirectories:YES
                                attributes:nil
                                     error:NULL];
        NSString *relTarget = [relDir stringByAppendingPathComponent:@"reltarget.txt"];
        NSString *relLink = [relDir stringByAppendingPathComponent:@"rellink"];
        write_string(@"relative-ok", relTarget);
        [fileManager createSymbolicLinkAtPath:relLink
                          withDestinationPath:@"reltarget.txt"
                                        error:NULL];
        char savedCwd[4096];
        BOOL haveCwd = (getcwd(savedCwd, sizeof(savedCwd)) != NULL);
        (void)chdir("/");
        NSDictionary *relTraversed = [fileManager fileAttributesAtPath:relLink traverseLink:YES];
        NSDictionary *relUntraversed = [fileManager fileAttributesAtPath:relLink traverseLink:NO];
        if (haveCwd)
            (void)chdir(savedCwd);
        check("attrs_relative_symlink_traverse_regular",
              [[relTraversed objectForKey:NSFileType] isEqualToString:NSFileTypeRegular] &&
                  [[relTraversed objectForKey:NSFileSize] unsignedLongValue] == 11UL);
        check("attrs_relative_symlink_notraverse_link",
              [[relUntraversed objectForKey:NSFileType] isEqualToString:NSFileTypeSymbolicLink]);

        NSString *brokenLink = [root stringByAppendingPathComponent:@"brokenlink"];
        [fileManager createSymbolicLinkAtPath:brokenLink
                          withDestinationPath:@"does-not-exist"
                                        error:NULL];
        NSDictionary *brokenTraversed = [fileManager fileAttributesAtPath:brokenLink
                                                             traverseLink:YES];
        NSDictionary *brokenUntraversed = [fileManager fileAttributesAtPath:brokenLink
                                                               traverseLink:NO];
        check("attrs_broken_symlink_traverse_nil", brokenTraversed == nil);
        check("attrs_broken_symlink_notraverse_link",
              [[brokenUntraversed objectForKey:NSFileType] isEqualToString:NSFileTypeSymbolicLink]);

        /* #324: legacy copyPath:/movePath:/removeFileAtPath: must return NO on
         * failure even when handler is nil. */
        NSString *legMissing = [root stringByAppendingPathComponent:@"legacy-missing.txt"];
        NSString *legSrc = [root stringByAppendingPathComponent:@"legacy-src.txt"];
        NSString *legDst = [root stringByAppendingPathComponent:@"legacy-dst.txt"];
        write_string(@"src", legSrc);
        write_string(@"dst", legDst);
        check("legacy_remove_missing_returns_no", [fileManager removeFileAtPath:legMissing
                                                                        handler:nil] == NO);
        check("legacy_copy_missing_returns_no", [fileManager copyPath:legMissing
                                                               toPath:legDst
                                                              handler:nil] == NO);
        check("legacy_copy_existing_dst_returns_no", [fileManager copyPath:legSrc
                                                                    toPath:legDst
                                                                   handler:nil] == NO);
        check("legacy_move_missing_returns_no", [fileManager movePath:legMissing
                                                               toPath:legDst
                                                              handler:nil] == NO);
        check("legacy_move_existing_dst_returns_no", [fileManager movePath:legSrc
                                                                    toPath:legDst
                                                                   handler:nil] == NO);
#pragma clang diagnostic pop

        /* #323: isDeletableFileAtPath: and componentsToDisplayForPath:. */
        NSString *delNormal = [root stringByAppendingPathComponent:@"deletable.txt"];
        write_string(@"ok", delNormal);
        NSString *delRoDir = [root stringByAppendingPathComponent:@"ro-del-dir"];
        [fileManager createDirectoryAtPath:delRoDir
               withIntermediateDirectories:YES
                                attributes:nil
                                     error:NULL];
        NSString *delInRoDir = [delRoDir stringByAppendingPathComponent:@"child.txt"];
        write_string(@"locked", delInRoDir);
        chmod([delRoDir fileSystemRepresentation], 0555);
        check("deletable_normal_yes", [fileManager isDeletableFileAtPath:delNormal] == YES);
        check("deletable_in_ro_dir_no", [fileManager isDeletableFileAtPath:delInRoDir] == NO);
        check("deletable_root_no", [fileManager isDeletableFileAtPath:@"/"] == NO);
        chmod([delRoDir fileSystemRepresentation], 0755);

        NSArray *dispNormal = [fileManager componentsToDisplayForPath:delNormal];
        check("display_components_normal_nonempty",
              dispNormal != nil && [dispNormal count] >= 2 &&
                  [[dispNormal lastObject] isEqualToString:@"deletable.txt"]);
        check("display_components_missing_nil",
              [fileManager componentsToDisplayForPath:legMissing] == nil);
        NSArray *dispRoot = [fileManager componentsToDisplayForPath:@"/"];
        check("display_components_root_one", dispRoot != nil && [dispRoot count] == 1);

        /* #327: contentsOfDirectoryAtURL: options (SkipsHiddenFiles with UF_HIDDEN,
         * ProducesRelativePathURLs) and includingPropertiesForKeys:. */
        NSString *listDir = [root stringByAppendingPathComponent:@"list-opts"];
        [fileManager createDirectoryAtPath:listDir
               withIntermediateDirectories:YES
                                attributes:nil
                                     error:NULL];
        write_string(@"vis", [listDir stringByAppendingPathComponent:@"visible.txt"]);
        write_string(@"dot", [listDir stringByAppendingPathComponent:@".dotfile"]);
        NSString *ufHiddenPath = [listDir stringByAppendingPathComponent:@"uf-hidden.txt"];
        write_string(@"hid", ufHiddenPath);
#ifdef UF_HIDDEN
        chflags([ufHiddenPath fileSystemRepresentation], UF_HIDDEN);
#endif
        NSURL *listURL = [NSURL fileURLWithPath:listDir isDirectory:YES];
        NSArray *allURLs = [fileManager contentsOfDirectoryAtURL:listURL
                                      includingPropertiesForKeys:@[ NSURLIsHiddenKey ]
                                                         options:0
                                                           error:NULL];
        check("dir_url_all_count_3", allURLs != nil && [allURLs count] == 3);
        NSArray *visURLs =
            [fileManager contentsOfDirectoryAtURL:listURL
                       includingPropertiesForKeys:@[ NSURLIsHiddenKey ]
                                          options:NSDirectoryEnumerationSkipsHiddenFiles
                                            error:NULL];
        check("dir_url_skips_dot_and_uf_hidden",
              visURLs != nil && [visURLs count] == 1 &&
                  [[[visURLs objectAtIndex:0] lastPathComponent] isEqualToString:@"visible.txt"]);
        NSArray *relURLs =
            [fileManager contentsOfDirectoryAtURL:listURL
                       includingPropertiesForKeys:nil
                                          options:NSDirectoryEnumerationSkipsHiddenFiles |
                                                  NSDirectoryEnumerationProducesRelativePathURLs
                                            error:NULL];
        check("dir_url_produces_relative_url",
              relURLs != nil && [relURLs count] == 1 &&
                  [[relURLs objectAtIndex:0] baseURL] != nil &&
                  [[[relURLs objectAtIndex:0] relativeString] isEqualToString:@"visible.txt"]);

        /* #322: Every NSFileManager error: method must populate NSError on failure. */
        NSError *fmErr = nil;
        check("err_attrs_missing",
              [fileManager attributesOfItemAtPath:legMissing error:&fmErr] == nil && fmErr != nil);
        fmErr = nil;
        check("err_fs_attrs_missing", [fileManager attributesOfFileSystemForPath:legMissing
                                                                           error:&fmErr] == nil &&
                                          fmErr != nil);
        fmErr = nil;
        check("err_contents_missing", [fileManager contentsOfDirectoryAtPath:legMissing
                                                                       error:&fmErr] == nil &&
                                          fmErr != nil);
        fmErr = nil;
        check("err_contents_url_missing",
              [fileManager contentsOfDirectoryAtURL:[NSURL fileURLWithPath:legMissing]
                         includingPropertiesForKeys:nil
                                            options:0
                                              error:&fmErr] == nil &&
                  fmErr != nil);
        fmErr = nil;
        check("err_copy_missing", [fileManager copyItemAtPath:legMissing
                                                       toPath:legDst
                                                        error:&fmErr] == NO &&
                                      fmErr != nil);
        fmErr = nil;
        check("err_move_missing", [fileManager moveItemAtPath:legMissing
                                                       toPath:legDst
                                                        error:&fmErr] == NO &&
                                      fmErr != nil);
        fmErr = nil;
        check("err_link_missing", [fileManager linkItemAtPath:legMissing
                                                       toPath:legDst
                                                        error:&fmErr] == NO &&
                                      fmErr != nil);
        fmErr = nil;
        check("err_remove_missing",
              [fileManager removeItemAtPath:legMissing error:&fmErr] == NO && fmErr != nil);
        fmErr = nil;
        check("err_dest_symlink_missing",
              [fileManager destinationOfSymbolicLinkAtPath:legMissing error:&fmErr] == nil &&
                  fmErr != nil);
        fmErr = nil;
        check("err_subpaths_missing", [fileManager subpathsOfDirectoryAtPath:legMissing
                                                                       error:&fmErr] == nil &&
                                          fmErr != nil);
        fmErr = nil;
        check("err_set_attrs_missing", [fileManager setAttributes:@{
                                           NSFilePosixPermissions : @0644
                                       }
                                                     ofItemAtPath:legMissing
                                                            error:&fmErr] == NO &&
                                           fmErr != nil);

        [fileManager removeItemAtPath:root error:NULL];

        printf("CHECKS=%d\nFAILS=%d\nNSFILEMANAGER-NSSTRING-MISSING-METHODS-DONE\n", g_checks,
               g_fails);
        fflush(stdout);
        _exit(g_fails ? 1 : 0);
    }
    return 0;
}
