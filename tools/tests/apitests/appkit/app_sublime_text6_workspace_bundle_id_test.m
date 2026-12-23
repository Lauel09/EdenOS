// SPDX-License-Identifier: MPL-2.0
//
// app_sublime_text6_workspace_bundle_id_test.m
// Differential parity test for APP-SUBLIME-TEXT-6:
//   - -[NSWorkspace URLForApplicationWithBundleIdentifier:]
//   - -[NSWorkspace URLsForApplicationsWithBundleIdentifier:]
//   - -[NSWorkspace absolutePathForAppBundleWithIdentifier:]

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>

static int gFails = 0;

static void check(const char *name, BOOL ok, const char *detail) {
    if (ok) {
        printf("CHECK %s PASS\n", name);
    } else {
        gFails++;
        printf("CHECK %s FAIL (%s)\n", name, detail ? detail : "");
    }
    fflush(stdout);
}

int main(void) {
    @autoreleasepool {
        BOOL hostSandbox = (getenv("APP_SUBLIME_TEXT6_HOST_SANDBOX") != NULL);
        NSWorkspace *ws = [NSWorkspace sharedWorkspace];
        NSString *unknownID = @"org.edenos.nonexistent.bundle.id.4215";

        check("ws_responds_url_for_bundle_id",
              [ws respondsToSelector:@selector(URLForApplicationWithBundleIdentifier:)],
              "NSWorkspace missing URLForApplicationWithBundleIdentifier:");
        check("ws_responds_urls_for_bundle_id",
              [ws respondsToSelector:@selector(URLsForApplicationsWithBundleIdentifier:)],
              "NSWorkspace missing URLsForApplicationsWithBundleIdentifier:");
        check("ws_responds_abs_path_for_bundle_id",
              [ws respondsToSelector:@selector(absolutePathForAppBundleWithIdentifier:)],
              "NSWorkspace missing absolutePathForAppBundleWithIdentifier:");

        // Empty and unknown bundle IDs (diff-oracle parity with host macOS)
        BOOL threw = NO;
        NSURL *uEmpty = nil;
        @try {
            uEmpty = [ws URLForApplicationWithBundleIdentifier:@""];
        } @catch (NSException *ex) {
            (void)ex;
            threw = YES;
        }
        check("ws_url_empty_nil", !threw && uEmpty == nil, "expected nil without exception");

        threw = NO;
        NSURL *uUnknown = nil;
        @try {
            uUnknown = [ws URLForApplicationWithBundleIdentifier:unknownID];
        } @catch (NSException *ex) {
            (void)ex;
            threw = YES;
        }
        check("ws_url_unknown_nil", !threw && uUnknown == nil, "expected nil without exception");

        threw = NO;
        NSArray *aEmpty = nil;
        @try {
            aEmpty = [ws URLsForApplicationsWithBundleIdentifier:@""];
        } @catch (NSException *ex) {
            (void)ex;
            threw = YES;
        }
        check("ws_urls_empty_nonnil_empty",
              !threw && aEmpty != nil && [aEmpty isKindOfClass:[NSArray class]] &&
                  [aEmpty count] == 0,
              "expected non-nil empty NSArray");

        threw = NO;
        NSArray *aUnknown = nil;
        @try {
            aUnknown = [ws URLsForApplicationsWithBundleIdentifier:unknownID];
        } @catch (NSException *ex) {
            (void)ex;
            threw = YES;
        }
        check("ws_urls_unknown_nonnil_empty",
              !threw && aUnknown != nil && [aUnknown isKindOfClass:[NSArray class]] &&
                  [aUnknown count] == 0,
              "expected non-nil empty NSArray");

        threw = NO;
        NSString *pNil = nil;
        @try {
            NSString *nilID = nil;
            pNil = [ws absolutePathForAppBundleWithIdentifier:nilID];
        } @catch (NSException *ex) {
            (void)ex;
            threw = YES;
        }
        check("ws_abs_nil_returns_nil", !threw && pNil == nil, "expected nil without exception");

        threw = NO;
        NSString *pEmpty = nil;
        @try {
            pEmpty = [ws absolutePathForAppBundleWithIdentifier:@""];
        } @catch (NSException *ex) {
            (void)ex;
            threw = YES;
        }
        check("ws_abs_empty_returns_nil", !threw && pEmpty == nil,
              "expected nil without exception");

        threw = NO;
        NSString *pUnknown = nil;
        @try {
            pUnknown = [ws absolutePathForAppBundleWithIdentifier:unknownID];
        } @catch (NSException *ex) {
            (void)ex;
            threw = YES;
        }
        check("ws_abs_unknown_returns_nil", !threw && pUnknown == nil,
              "expected nil without exception");

        if (!hostSandbox) {
            // Nil safety for URL / URLs methods on EdenOS (ticket requirement: no exceptions)
            threw = NO;
            NSURL *uNil = nil;
            @try {
                NSString *nilID = nil;
                uNil = [ws URLForApplicationWithBundleIdentifier:nilID];
            } @catch (NSException *ex) {
                (void)ex;
                threw = YES;
            }
            check("live_url_nil_no_exc", !threw && uNil == nil, "expected nil without exception");

            threw = NO;
            NSArray *aNil = nil;
            @try {
                NSString *nilID = nil;
                aNil = [ws URLsForApplicationsWithBundleIdentifier:nilID];
            } @catch (NSException *ex) {
                (void)ex;
                threw = YES;
            }
            check("live_urls_nil_no_exc",
                  !threw && aNil != nil && [aNil isKindOfClass:[NSArray class]] &&
                      [aNil count] == 0,
                  "expected non-nil empty NSArray without exception");

            // /System/Applications lookup (System Settings -> com.apple.systempreferences)
            NSURL *sysPrefURL =
                [ws URLForApplicationWithBundleIdentifier:@"com.apple.systempreferences"];
            check("live_system_settings_url",
                  sysPrefURL != nil && [sysPrefURL isFileURL] &&
                      [[sysPrefURL path] hasSuffix:@"/System Settings.app"],
                  sysPrefURL ? [[sysPrefURL path] UTF8String] : "nil");

            NSString *sysPrefPath =
                [ws absolutePathForAppBundleWithIdentifier:@"com.apple.systempreferences"];
            check("live_system_settings_abs_matches_url",
                  sysPrefPath != nil && sysPrefURL != nil &&
                      [sysPrefPath isEqualToString:[sysPrefURL path]],
                  sysPrefPath ? [sysPrefPath UTF8String] : "nil");

            NSArray *sysPrefURLs =
                [ws URLsForApplicationsWithBundleIdentifier:@"com.apple.systempreferences"];
            BOOL urlsMatch =
                (sysPrefURLs != nil && [sysPrefURLs count] >= 1 &&
                 [[sysPrefURLs objectAtIndex:0] isKindOfClass:[NSURL class]] &&
                 [(NSURL *)[sysPrefURLs objectAtIndex:0] isFileURL] && sysPrefURL != nil &&
                 [[(NSURL *)[sysPrefURLs objectAtIndex:0] path] isEqualToString:[sysPrefURL path]]);
            check("live_system_settings_urls_contains", urlsMatch,
                  "URLsForApplicationsWithBundleIdentifier mismatch");

            // Case-sensitive exact match
            NSURL *upperURL =
                [ws URLForApplicationWithBundleIdentifier:@"COM.APPLE.SYSTEMPREFERENCES"];
            NSArray *upperURLs =
                [ws URLsForApplicationsWithBundleIdentifier:@"COM.APPLE.SYSTEMPREFERENCES"];
            check("live_case_sensitive_mismatch",
                  upperURL == nil && upperURLs != nil && [upperURLs count] == 0,
                  "bundle ID lookup must be case-sensitive");

            // /Applications lookup (Alacritty -> org.alacritty)
            NSURL *alacURL = [ws URLForApplicationWithBundleIdentifier:@"org.alacritty"];
            check("live_applications_dir_alacritty",
                  alacURL != nil && [alacURL isFileURL] &&
                      [[alacURL path] isEqualToString:@"/Applications/Alacritty.app"],
                  alacURL ? [[alacURL path] UTF8String] : "nil");

            // /System/Library/CoreServices lookup (Atlas/Finder -> com.apple.finder)
            NSURL *finderURL = [ws URLForApplicationWithBundleIdentifier:@"com.apple.finder"];
            check("live_coreservices_atlas",
                  finderURL != nil && [finderURL isFileURL] &&
                      [[finderURL path] hasPrefix:@"/System/Library/CoreServices/"],
                  finderURL ? [[finderURL path] UTF8String] : "nil");

            // ~/Applications temporary bundle lookup + cleanup
            NSFileManager *fm = [NSFileManager defaultManager];
            NSString *userApps = [NSHomeDirectory() stringByAppendingPathComponent:@"Applications"];
            NSString *tmpApp = [userApps stringByAppendingPathComponent:@"SublimeText6Probe.app"];
            NSString *tmpContents = [tmpApp stringByAppendingPathComponent:@"Contents"];
            NSString *tmpPlist = [tmpContents stringByAppendingPathComponent:@"Info.plist"];
            NSString *probeBundleID = @"org.edenos.sublime6.probe";
            [fm removeItemAtPath:tmpApp error:nil];
            BOOL createdDir = [fm createDirectoryAtPath:tmpContents
                            withIntermediateDirectories:YES
                                             attributes:nil
                                                  error:nil];
            NSDictionary *plistDict = [NSDictionary
                dictionaryWithObjectsAndKeys:probeBundleID, @"CFBundleIdentifier",
                                             @"SublimeText6Probe", @"CFBundleName", nil];
            BOOL wrotePlist = createdDir && [plistDict writeToFile:tmpPlist atomically:YES];
            NSURL *tmpFoundURL =
                wrotePlist ? [ws URLForApplicationWithBundleIdentifier:probeBundleID] : nil;
            NSString *tmpFoundPath =
                wrotePlist ? [ws absolutePathForAppBundleWithIdentifier:probeBundleID] : nil;
            NSArray *tmpFoundURLs =
                wrotePlist ? [ws URLsForApplicationsWithBundleIdentifier:probeBundleID] : nil;
            NSURL *tmpWrongCase =
                wrotePlist ? [ws URLForApplicationWithBundleIdentifier:@"ORG.EDENOS.SUBLIME6.PROBE"]
                           : nil;
            [fm removeItemAtPath:tmpApp error:nil];

            check("live_user_applications_temp_bundle",
                  wrotePlist && tmpFoundURL != nil && [tmpFoundURL isFileURL] &&
                      [[tmpFoundURL path] isEqualToString:tmpApp] &&
                      [tmpFoundPath isEqualToString:tmpApp] && [tmpFoundURLs count] == 1 &&
                      tmpWrongCase == nil,
                  tmpFoundURL ? [[tmpFoundURL path] UTF8String] : "nil");

            // Sublime Text bundle ID call does not throw
            threw = NO;
            NSURL *stURL = nil;
            @try {
                stURL = [ws URLForApplicationWithBundleIdentifier:@"com.sublimetext.4"];
            } @catch (NSException *ex) {
                (void)ex;
                threw = YES;
            }
            check("live_sublime_bundle_id_no_exc", !threw && (stURL == nil || [stURL isFileURL]),
                  "URLForApplicationWithBundleIdentifier:@\"com.sublimetext.4\" threw");
        }

        printf("FAILS=%d\n", gFails);
        printf("APP-SUBLIME-TEXT-6-PROBE-DONE\n");
        fflush(stdout);
    }
    return gFails == 0 ? 0 : 1;
}
