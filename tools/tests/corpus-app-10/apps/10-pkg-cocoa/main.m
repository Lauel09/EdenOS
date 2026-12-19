/* SPDX-License-Identifier: MPL-2.0
 * 10-pkg-cocoa: Unmodified stock-SDK Cocoa + Foundation + CoreServices .app bundle
 * (CorpusPkgApp.app). Packaged via Apple /usr/bin/pkgbuild into CorpusPkgApp.pkg,
 * unpacked in-guest via /usr/bin/pkgutil --payload-extract into
 * /Applications/CorpusPkgApp.app, registered via LSRegisterURL, and launched.
 */
#import <Cocoa/Cocoa.h>
#import <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

@interface CorpusPkgDelegate : NSObject <NSApplicationDelegate>
@end

@implementation CorpusPkgDelegate

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    NSBundle *b = [NSBundle mainBundle];
    NSDictionary *info = [b infoDictionary];
    NSString *bid = [b bundleIdentifier] ?: @"";
    NSString *ver = info[@"CFBundleShortVersionString"] ?: @"";

    /* Read bundled resource token via POSIX path under bundlePath */
    NSString *resPath = [[b bundlePath] stringByAppendingPathComponent:@"Contents/Resources/corpus-token.txt"];
    char tokBuf[128];
    memset(tokBuf, 0, sizeof(tokBuf));
    FILE *fp = fopen(resPath.UTF8String, "r");
    if (fp) {
        if (fgets(tokBuf, (int)sizeof(tokBuf), fp)) {
            size_t n = strlen(tokBuf);
            while (n > 0 && (tokBuf[n - 1] == '\n' || tokBuf[n - 1] == '\r')) {
                tokBuf[--n] = '\0';
            }
        }
        fclose(fp);
    }

    const char *bpath = [b bundlePath].UTF8String;
    CFURLRef burl = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)bpath, (CFIndex)strlen(bpath), true);
    OSStatus lsStatus = burl ? LSRegisterURL(burl, true) : -1;
    if (burl) CFRelease(burl);

    NSWindow *win = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(140, 140, 320, 180)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    win.title = @"CorpusPkgApp";
    int winOK = [win.title isEqualToString:@"CorpusPkgApp"] ? 1 : 0;
    [win close];

    int bundleOK = ([bid isEqualToString:@"org.edenos.CorpusPkgApp"] &&
                    [ver isEqualToString:@"1.0.10"]) ? 1 : 0;
    int resOK = (strcmp(tokBuf, "CORPUS_PKG_UNPACK_VERIFIED_10") == 0) ? 1 : 0;
    int lsOK = (lsStatus == noErr) ? 1 : 0;

    printf("APP_RESULT 10-pkg-cocoa bundle=%d res=%d ls=%d win=%d\n",
           bundleOK, resOK, lsOK, winOK);
    fflush(stdout);
    exit((bundleOK && resOK && lsOK && winOK) ? 0 : 1);
}

@end

int main(int argc, const char *argv[]) {
    (void)argc; (void)argv;
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        CorpusPkgDelegate *del = [[CorpusPkgDelegate alloc] init];
        app.delegate = del;
        [app run];
    }
    return 0;
}
