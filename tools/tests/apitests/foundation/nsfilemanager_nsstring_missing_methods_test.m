// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// nsfilemanager_nsstring_missing_methods_test.m
// Host-first parity test for common missing NSFileManager and NSString methods.

#import <Foundation/Foundation.h>
#import <stdio.h>
#import <unistd.h>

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
        NSString *tildeResolved = [@"~/eden-missing-probe" stringByResolvingSymlinksInPath];
        NSString *tildeExpected = [[NSHomeDirectory() stringByStandardizingPath]
            stringByAppendingPathComponent:@"eden-missing-probe"];
        check("resolve_tilde", [tildeResolved isEqualToString:tildeExpected]);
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

        [fileManager removeItemAtPath:root error:NULL];

        printf("CHECKS=%d\nFAILS=%d\nNSFILEMANAGER-NSSTRING-MISSING-METHODS-DONE\n", g_checks,
               g_fails);
        fflush(stdout);
        _exit(g_fails ? 1 : 0);
    }
    return 0;
}
