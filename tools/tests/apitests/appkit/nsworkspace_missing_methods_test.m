// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// nsworkspace_missing_methods_test.m
// Host-first parity test for common missing NSWorkspace audit methods.

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#import <objc/message.h>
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

static id content_type_with_identifier(NSString *identifier) {
    Class typeClass = NSClassFromString([NSString stringWithFormat:@"%@%@", @"UT", @"Type"]);
    if (typeClass != Nil) {
        SEL selector = NSSelectorFromString(@"typeWithIdentifier:");
        if ([typeClass respondsToSelector:selector]) {
            id (*messageSend)(id, SEL, id) = (id (*)(id, SEL, id))objc_msgSend;
            return messageSend(typeClass, selector, identifier);
        }
    }
    return identifier;
}

int main(void) {
    setbuf(stdout, NULL);
    @autoreleasepool {
        NSWorkspace *workspace = [NSWorkspace sharedWorkspace];
        check("workspace_non_nil", workspace != nil);

        NSURL *httpsURL = [NSURL URLWithString:@"https://example.com/path"];
        NSURL *httpsApp = [workspace URLForApplicationToOpenURL:httpsURL];
        check("https_application_non_nil", httpsApp != nil);
        check("https_application_file_url", httpsApp != nil && [httpsApp isFileURL]);
        if (httpsApp != nil)
            check("https_application_exists",
                  [[NSFileManager defaultManager] fileExistsAtPath:[httpsApp path]]);
        NSArray *httpsApps = [workspace URLsForApplicationsToOpenURL:httpsURL];
        check("https_applications_array", [httpsApps isKindOfClass:[NSArray class]]);
        check("https_applications_non_empty", [httpsApps count] > 0);
        BOOL httpsValid = YES;
        for (NSURL *candidate in httpsApps) {
            if (![candidate isFileURL] ||
                ![[NSFileManager defaultManager] fileExistsAtPath:[candidate path]])
                httpsValid = NO;
        }
        check("https_applications_exist", httpsValid);

        NSString *temporaryRoot = [NSTemporaryDirectory()
            stringByAppendingPathComponent:[NSString stringWithFormat:@"nsworkspace-test-%d",
                                                                      (int)getpid()]];
        [[NSFileManager defaultManager] createDirectoryAtPath:temporaryRoot
                                  withIntermediateDirectories:YES
                                                   attributes:nil
                                                        error:NULL];
        NSString *textPath = [temporaryRoot stringByAppendingPathComponent:@"sample.txt"];
        [@"sample" writeToFile:textPath atomically:YES encoding:NSUTF8StringEncoding error:NULL];
        NSURL *textURL = [NSURL fileURLWithPath:textPath];

        NSURL *appURL = [workspace URLForApplicationToOpenURL:textURL];
        check("url_application_nil_or_file_url", appURL == nil || [appURL isFileURL]);
        if (appURL != nil)
            check("url_application_exists",
                  [[NSFileManager defaultManager] fileExistsAtPath:[appURL path]]);

        NSArray *appURLs = [workspace URLsForApplicationsToOpenURL:textURL];
        check("urls_applications_array", [appURLs isKindOfClass:[NSArray class]]);
        if (appURL != nil)
            check("urls_applications_consistent", [appURLs count] > 0);
        BOOL allApplicationsValid = YES;
        for (NSURL *candidate in appURLs) {
            if (![candidate isFileURL] || ![[candidate path] hasSuffix:@".app"])
                allApplicationsValid = NO;
        }
        check("urls_applications_entries", allApplicationsValid);

        id textType = content_type_with_identifier(@"public.plain-text");
        id pngType = content_type_with_identifier(@"public.png");
        NSImage *textIcon = [workspace iconForContentType:textType];
        NSImage *pngIcon = [workspace iconForContentType:pngType];
        check("icon_for_text_type",
              textIcon != nil && [textIcon size].width > 0 && [textIcon size].height > 0);
        check("icon_for_png_type",
              pngIcon != nil && [pngIcon size].width > 0 && [pngIcon size].height > 0);

        NSURL *textApplicationURL = [workspace URLForApplicationToOpenContentType:textType];
        check("url_for_content_type_nil_or_file_url",
              textApplicationURL == nil || [textApplicationURL isFileURL]);
        if (textApplicationURL != nil)
            check("url_for_content_type_exists",
                  [[NSFileManager defaultManager] fileExistsAtPath:[textApplicationURL path]]);

        [workspace activateFileViewerSelectingURLs:@[]];
        check("activate_file_viewer_empty", YES);

        [[NSFileManager defaultManager] removeItemAtPath:temporaryRoot error:NULL];

        printf("CHECKS=%d\nFAILS=%d\nNSWORKSPACE-MISSING-METHODS-DONE\n", g_checks, g_fails);
        fflush(stdout);
        _exit(g_fails ? 1 : 0);
    }
    return 0;
}
