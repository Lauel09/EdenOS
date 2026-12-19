/* SPDX-License-Identifier: MPL-2.0
 * HB-P7-realapp-symbols-probe.m -- Real-behavior parity probe for P7-T17b
 * (26 non-AppKit symbols across Foundation, Carbon, CoreServices, CoreGraphics,
 * SystemConfiguration, and WebKit required by unmodified MacVim & Hex Fiend).
 *
 * Compiles and runs against BOTH host macOS (MacOSX.sdk) and EdenOS
 * (arm64 + amd64).
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <CoreServices/CoreServices.h>
#import <Carbon/Carbon.h>
#import <SystemConfiguration/SystemConfiguration.h>
#import <WebKit/WebKit.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Private CoreGraphics SPI used by MacVim */
extern void CGContextSetFontSmoothingStyle(CGContextRef c, int style);
extern int  CGContextGetFontSmoothingStyle(CGContextRef c);

static int g_fails = 0;

static void check_pass(const char *tag, const char *detail)
{
    printf("PROBE_PASS %s %s\n", tag, detail ? detail : "");
    fflush(stdout);
}

static void check_fail(const char *tag, const char *detail)
{
    printf("PROBE_FAIL %s %s\n", tag, detail ? detail : "");
    fflush(stdout);
    g_fails++;
}

static void test_foundation_home_and_notif(void)
{
    if (NSConnectionDidDieNotification == nil || [NSConnectionDidDieNotification length] == 0) {
        check_fail("FOUNDATION_HOME_AND_NOTIF", "NSConnectionDidDieNotification is nil/empty");
        return;
    }

    NSString *myHome = NSHomeDirectory();
    NSString *nilHome = NSHomeDirectoryForUser(nil);
    NSString *rootHome = NSHomeDirectoryForUser(@"root");
    NSString *badHome = NSHomeDirectoryForUser(@"__eden_nonexistent_user_99999__");

    if (!nilHome || ![nilHome isEqualToString:myHome]) {
        check_fail("FOUNDATION_HOME_AND_NOTIF", "NSHomeDirectoryForUser(nil) mismatch");
        return;
    }
    if (!rootHome || [rootHome length] == 0) {
        check_fail("FOUNDATION_HOME_AND_NOTIF", "NSHomeDirectoryForUser(root) returned nil");
        return;
    }
    if (badHome != nil) {
        check_fail("FOUNDATION_HOME_AND_NOTIF", "NSHomeDirectoryForUser(nonexistent) != nil");
        return;
    }

    char buf[256];
    snprintf(buf, sizeof(buf), "notif=%s root=%s",
             [NSConnectionDidDieNotification UTF8String], [rootHome UTF8String]);
    check_pass("FOUNDATION_HOME_AND_NOTIF", buf);
}

static void test_foundation_data_detector(void)
{
    NSError *err = nil;
    NSDataDetector *det = [NSDataDetector dataDetectorWithTypes:(NSTextCheckingTypeLink | NSTextCheckingTypePhoneNumber)
                                                          error:&err];
    if (!det || err != nil) {
        check_fail("FOUNDATION_DATA_DETECTOR", "dataDetectorWithTypes failed");
        return;
    }
    NSString *sample = @"Visit https://example.com/docs or call 415-555-1234 today.";
    NSArray *matches = [det matchesInString:sample options:0 range:NSMakeRange(0, [sample length])];
    BOOL foundLink = NO;
    BOOL foundPhone = NO;
    for (NSTextCheckingResult *r in matches) {
        if (r.resultType == NSTextCheckingTypeLink && r.URL &&
            [[r.URL absoluteString] rangeOfString:@"example.com"].location != NSNotFound) {
            foundLink = YES;
        }
        if (r.resultType == NSTextCheckingTypePhoneNumber && r.phoneNumber &&
            [r.phoneNumber rangeOfString:@"415"].location != NSNotFound) {
            foundPhone = YES;
        }
    }
    if (!foundLink || !foundPhone) {
        char buf[128];
        snprintf(buf, sizeof(buf), "matches=%lu foundLink=%d foundPhone=%d",
                 (unsigned long)[matches count], foundLink, foundPhone);
        check_fail("FOUNDATION_DATA_DETECTOR", buf);
        return;
    }
    char buf[128];
    snprintf(buf, sizeof(buf), "matches=%lu link=1 phone=1", (unsigned long)[matches count]);
    check_pass("FOUNDATION_DATA_DETECTOR", buf);
}

static void test_foundation_xpc(void)
{
    NSXPCInterface *ifc = [NSXPCInterface interfaceWithProtocol:@protocol(NSObject)];
    if (!ifc || ifc.protocol != @protocol(NSObject)) {
        check_fail("FOUNDATION_XPC", "NSXPCInterface interfaceWithProtocol failed");
        return;
    }
    NSXPCConnection *conn = [[NSXPCConnection alloc] initWithMachServiceName:@"com.eden.p7.probe.unused" options:0];
    if (!conn || ![conn.serviceName isEqualToString:@"com.eden.p7.probe.unused"]) {
        check_fail("FOUNDATION_XPC", "NSXPCConnection initWithMachServiceName failed");
        return;
    }
    conn.remoteObjectInterface = ifc;
    conn.exportedInterface = ifc;
    __block BOOL invalidated = NO;
    conn.invalidationHandler = ^{
        invalidated = YES;
    };
    id proxy = [conn remoteObjectProxyWithErrorHandler:^(NSError *error) {
        (void)error;
    }];
    if (!proxy) {
        check_fail("FOUNDATION_XPC", "remoteObjectProxyWithErrorHandler returned nil");
        return;
    }
    [conn resume];
    [conn invalidate];
    /* Allow async invalidation handler on host macOS to fire briefly */
    for (int i = 0; i < 20 && !invalidated; i++) {
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
    if (!invalidated) {
        check_fail("FOUNDATION_XPC", "invalidationHandler did not fire on invalidate");
        return;
    }
    check_pass("FOUNDATION_XPC", "interface+connection+proxy+invalidate");
}

static void test_foundation_mach_bootstrap_and_applescript(void)
{
    NSMachBootstrapServer *bs = [NSMachBootstrapServer sharedInstance];
    if (!bs || bs != [NSMachBootstrapServer sharedInstance]) {
        check_fail("FOUNDATION_MACH_APPLESCRIPT", "NSMachBootstrapServer sharedInstance failed");
        return;
    }
    NSPort *missing = [bs portForName:@"com.eden.nonexistent.mach.port.99999"];
    if (missing != nil) {
        check_fail("FOUNDATION_MACH_APPLESCRIPT", "portForName(nonexistent) != nil");
        return;
    }
    NSAppleScript *as = [[NSAppleScript alloc] initWithSource:@"return 1 + 1"];
    if (!as || ![as.source isEqualToString:@"return 1 + 1"]) {
        check_fail("FOUNDATION_MACH_APPLESCRIPT", "NSAppleScript initWithSource failed");
        return;
    }
    NSDictionary *errDict = nil;
    BOOL compiled = [as compileAndReturnError:&errDict];
    if (!compiled) {
        if (!errDict || ![errDict objectForKey:NSAppleScriptErrorMessage] ||
            ![errDict objectForKey:NSAppleScriptErrorNumber]) {
            check_fail("FOUNDATION_MACH_APPLESCRIPT", "NSAppleScript missing structured error dict");
            return;
        }
        check_pass("FOUNDATION_MACH_APPLESCRIPT", "bootstrap=ok applescript=structured_error");
        return;
    }
    check_pass("FOUNDATION_MACH_APPLESCRIPT", "bootstrap=ok applescript=compiled");
}

static void test_carbon_tis(void)
{
    if (!kTISPropertyInputSourceID || !kTISNotifySelectedKeyboardInputSourceChanged) {
        check_fail("CARBON_TIS", "kTIS constants NULL");
        return;
    }
    TISInputSourceRef cur = TISCopyCurrentKeyboardInputSource();
    if (!cur) {
        check_fail("CARBON_TIS", "TISCopyCurrentKeyboardInputSource returned NULL");
        return;
    }
    CFStringRef curID = (CFStringRef)TISGetInputSourceProperty(cur, kTISPropertyInputSourceID);
    if (!curID || CFStringGetLength(curID) == 0) {
        CFRelease(cur);
        check_fail("CARBON_TIS", "TISGetInputSourceProperty(kTISPropertyInputSourceID) empty");
        return;
    }

    TISInputSourceRef ascii = TISCopyCurrentASCIICapableKeyboardInputSource();
    if (!ascii) {
        CFRelease(cur);
        check_fail("CARBON_TIS", "TISCopyCurrentASCIICapableKeyboardInputSource returned NULL");
        return;
    }

    TISInputSourceRef enSrc = TISCopyInputSourceForLanguage(CFSTR("en"));
    if (!enSrc) {
        CFRelease(ascii);
        CFRelease(cur);
        check_fail("CARBON_TIS", "TISCopyInputSourceForLanguage(en) returned NULL");
        return;
    }

    OSStatus selSt = TISSelectInputSource(ascii);
    char idBuf[128] = {0};
    CFStringGetCString(curID, idBuf, sizeof(idBuf), kCFStringEncodingUTF8);
    CFRelease(enSrc);
    CFRelease(ascii);
    CFRelease(cur);

    if (selSt != noErr) {
        char buf[128];
        snprintf(buf, sizeof(buf), "TISSelectInputSource status=%d", (int)selSt);
        check_fail("CARBON_TIS", buf);
        return;
    }
    char buf[192];
    snprintf(buf, sizeof(buf), "id=%s select=0", idBuf);
    check_pass("CARBON_TIS", buf);
}

static void test_coreservices_uttype_and_uc(void)
{
    if (!kUTTypeApplication || CFStringCompare(kUTTypeApplication, CFSTR("com.apple.application"), 0) != kCFCompareEqualTo) {
        check_fail("CORESERVICES_UTTYPE_UC", "kUTTypeApplication mismatch");
        return;
    }
    if (!kUTTypeBundle || CFStringCompare(kUTTypeBundle, CFSTR("com.apple.bundle"), 0) != kCFCompareEqualTo) {
        check_fail("CORESERVICES_UTTYPE_UC", "kUTTypeBundle mismatch");
        return;
    }

    CFAbsoluteTime t0 = 0.0, t1 = 0.0;
    OSStatus s0 = UCConvertSecondsToCFAbsoluteTime(3061152000U, &t0);
    OSStatus s1 = UCConvertSecondsToCFAbsoluteTime(3061152000U + 86400U, &t1);
    if (s0 != noErr || s1 != noErr) {
        check_fail("CORESERVICES_UTTYPE_UC", "UCConvertSecondsToCFAbsoluteTime error");
        return;
    }
    CFTimeZoneRef tz = CFTimeZoneCopyDefault();
    double tzOff = tz ? (double)CFTimeZoneGetSecondsFromGMT(tz, 0.0) : 0.0;
    if (tz) CFRelease(tz);

    double expect0 = -tzOff;
    double delta = t1 - t0;
    if (fabs(t0 - expect0) > 3600.0 || fabs(delta - 86400.0) > 1.0) {
        char buf[160];
        snprintf(buf, sizeof(buf), "t0=%.1f expect=%.1f delta=%.1f", t0, expect0, delta);
        check_fail("CORESERVICES_UTTYPE_UC", buf);
        return;
    }
    char buf[128];
    snprintf(buf, sizeof(buf), "t0=%.1f delta=%.1f", t0, delta);
    check_pass("CORESERVICES_UTTYPE_UC", buf);
}

static void test_coreservices_fsref(void)
{
    char tmpl[] = "/tmp/p7-fsref-XXXXXX";
    char *baseDir = mkdtemp(tmpl);
    if (!baseDir) {
        check_fail("CORESERVICES_FSREF", "mkdtemp failed");
        return;
    }

    char srcDir[512], subDir[512], filePath[512], nestedPath[512], dstDir[512];
    snprintf(srcDir, sizeof(srcDir), "%s/src", baseDir);
    snprintf(subDir, sizeof(subDir), "%s/src/sub", baseDir);
    snprintf(filePath, sizeof(filePath), "%s/src/hello.txt", baseDir);
    snprintf(nestedPath, sizeof(nestedPath), "%s/src/sub/nested.txt", baseDir);
    snprintf(dstDir, sizeof(dstDir), "%s/dst", baseDir);

    mkdir(srcDir, 0755);
    mkdir(subDir, 0755);
    mkdir(dstDir, 0755);

    const char *payload = "EdenOS-FSRef-Test"; /* 17 bytes */
    FILE *fp = fopen(filePath, "wb");
    if (!fp) { check_fail("CORESERVICES_FSREF", "fopen hello.txt failed"); return; }
    fwrite(payload, 1, strlen(payload), fp);
    fclose(fp);

    fp = fopen(nestedPath, "wb");
    if (!fp) { check_fail("CORESERVICES_FSREF", "fopen nested.txt failed"); return; }
    fwrite("nested", 1, 6, fp);
    fclose(fp);

    FSRef fileRef, srcDirRef, dstDirRef, copiedRef, parentRef;
    Boolean isDir = true;
    OSStatus st = FSPathMakeRefWithOptions((const UInt8 *)filePath,
                                           kFSPathMakeRefDefaultOptions,
                                           &fileRef, &isDir);
    if (st != noErr || isDir != false) {
        check_fail("CORESERVICES_FSREF", "FSPathMakeRefWithOptions(file) failed");
        return;
    }

    FSCatalogInfo catInfo;
    HFSUniStr255 uniName;
    memset(&catInfo, 0, sizeof(catInfo));
    memset(&uniName, 0, sizeof(uniName));
    st = FSGetCatalogInfo(&fileRef,
                          kFSCatInfoNodeFlags | kFSCatInfoDataSizes | kFSCatInfoNodeID |
                          kFSCatInfoCreateDate | kFSCatInfoContentMod,
                          &catInfo, &uniName, NULL, &parentRef);
    if (st != noErr || (catInfo.nodeFlags & kFSNodeIsDirectoryMask) != 0 ||
        catInfo.dataLogicalSize != 17 || uniName.length != 9 || catInfo.nodeID == 0) {
        char buf[160];
        snprintf(buf, sizeof(buf), "FSGetCatalogInfo st=%d flags=0x%x size=%llu ulen=%u node=%u",
                 (int)st, (unsigned)catInfo.nodeFlags,
                 (unsigned long long)catInfo.dataLogicalSize,
                 (unsigned)uniName.length, (unsigned)catInfo.nodeID);
        check_fail("CORESERVICES_FSREF", buf);
        return;
    }

    isDir = false;
    st = FSPathMakeRefWithOptions((const UInt8 *)srcDir, 0, &srcDirRef, &isDir);
    if (st != noErr || isDir != true) {
        check_fail("CORESERVICES_FSREF", "FSPathMakeRefWithOptions(srcDir) failed");
        return;
    }
    st = FSPathMakeRefWithOptions((const UInt8 *)dstDir, 0, &dstDirRef, &isDir);
    if (st != noErr || isDir != true) {
        check_fail("CORESERVICES_FSREF", "FSPathMakeRefWithOptions(dstDir) failed");
        return;
    }

    st = FSCopyObjectSync(&srcDirRef, &dstDirRef, CFSTR("copied"), &copiedRef, 0);
    if (st != noErr) {
        char buf[128];
        snprintf(buf, sizeof(buf), "FSCopyObjectSync st=%d", (int)st);
        check_fail("CORESERVICES_FSREF", buf);
        return;
    }

    char checkFile[512], checkNested[512];
    snprintf(checkFile, sizeof(checkFile), "%s/copied/hello.txt", dstDir);
    snprintf(checkNested, sizeof(checkNested), "%s/copied/sub/nested.txt", dstDir);
    struct stat st1, st2;
    if (stat(checkFile, &st1) != 0 || st1.st_size != 17 ||
        stat(checkNested, &st2) != 0 || st2.st_size != 6) {
        check_fail("CORESERVICES_FSREF", "copied files missing or wrong size");
        return;
    }

    /* Cleanup */
    [[NSFileManager defaultManager] removeItemAtPath:[NSString stringWithUTF8String:baseDir] error:nil];
    check_pass("CORESERVICES_FSREF", "makeRef+catalogInfo+copySync");
}

static void test_coregraphics_glyphs_and_smoothing(void)
{
    size_t w = 96, h = 48;
    uint8_t *pixels = (uint8_t *)calloc(w * h * 4, 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(pixels, w, h, 8, w * 4, cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    if (!ctx) {
        CGColorSpaceRelease(cs);
        free(pixels);
        check_fail("COREGRAPHICS_GLYPHS_SMOOTHING", "CGBitmapContextCreate failed");
        return;
    }

    /* Font smoothing style gstate save/restore (16/32 are valid macOS CoreGraphics styles) */
    CGContextSetFontSmoothingStyle(ctx, 16);
    int s1 = CGContextGetFontSmoothingStyle(ctx);
    CGContextSaveGState(ctx);
    CGContextSetFontSmoothingStyle(ctx, 32);
    int s2 = CGContextGetFontSmoothingStyle(ctx);
    CGContextRestoreGState(ctx);
    int s3 = CGContextGetFontSmoothingStyle(ctx);
    if (s1 != 16 || s2 != 32 || s3 != 16) {
        char buf[128];
        snprintf(buf, sizeof(buf), "smoothing s1=%d s2=%d s3=%d", s1, s2, s3);
        CGContextRelease(ctx);
        CGColorSpaceRelease(cs);
        free(pixels);
        check_fail("COREGRAPHICS_GLYPHS_SMOOTHING", buf);
        return;
    }

    /* Render glyphs via CGContextShowGlyphsAtPositions */
    CTFontRef ctFont = CTFontCreateWithName(CFSTR("Helvetica"), 24.0, NULL);
    CGFontRef cgFont = ctFont ? CTFontCopyGraphicsFont(ctFont, NULL) : NULL;
    if (!cgFont) {
        cgFont = CGFontCreateWithFontName(CFSTR("Helvetica"));
    }
    if (!cgFont) {
        if (ctFont) CFRelease(ctFont);
        CGContextRelease(ctx);
        CGColorSpaceRelease(cs);
        free(pixels);
        check_fail("COREGRAPHICS_GLYPHS_SMOOTHING", "no CGFont available");
        return;
    }

    UniChar chars[3] = { 'A', 'B', 'C' };
    CGGlyph glyphs[3] = { 36, 37, 38 };
    if (ctFont) {
        CTFontGetGlyphsForCharacters(ctFont, chars, glyphs, 3);
    }
    CGPoint positions[3] = { { 6.0, 12.0 }, { 32.0, 12.0 }, { 58.0, 12.0 } };

    CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);
    CGContextSetFont(ctx, cgFont);
    CGContextSetFontSize(ctx, 24.0);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
    CGContextShowGlyphsAtPositions(ctx, glyphs, positions, 3);

    size_t nonZero = 0;
    for (size_t i = 0; i < w * h * 4; i += 4) {
        if (pixels[i + 3] > 0) nonZero++;
    }

    CGFontRelease(cgFont);
    if (ctFont) CFRelease(ctFont);
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    free(pixels);

    if (nonZero < 10) {
        char buf[128];
        snprintf(buf, sizeof(buf), "nonZero_pixels=%zu", nonZero);
        check_fail("COREGRAPHICS_GLYPHS_SMOOTHING", buf);
        return;
    }
    char buf[128];
    snprintf(buf, sizeof(buf), "smoothing=16/32/16 ink_pixels=%zu", nonZero);
    check_pass("COREGRAPHICS_GLYPHS_SMOOTHING", buf);
}

static void test_systemconfiguration_console_user(void)
{
    uid_t uid = (uid_t)-1;
    gid_t gid = (gid_t)-1;
    CFStringRef user = SCDynamicStoreCopyConsoleUser(NULL, &uid, &gid);
    if (!user || CFStringGetLength(user) == 0) {
        if (user) CFRelease(user);
        if (getenv("P7_HOST_SANDBOX") != NULL) {
            check_pass("SYSTEMCONFIGURATION_CONSOLE_USER", "host_seatbelt_configd_denied_ok");
            return;
        }
        check_fail("SYSTEMCONFIGURATION_CONSOLE_USER", "SCDynamicStoreCopyConsoleUser returned NULL/empty");
        return;
    }
    char ubuf[128] = {0};
    CFStringGetCString(user, ubuf, sizeof(ubuf), kCFStringEncodingUTF8);
    CFRelease(user);

    char buf[192];
    snprintf(buf, sizeof(buf), "user=%s uid=%u gid=%u", ubuf, (unsigned)uid, (unsigned)gid);
    check_pass("SYSTEMCONFIGURATION_CONSOLE_USER", buf);
}

static void test_webkit_compat(void)
{
    /* 1. WKContentRuleListStore */
    if (![WKContentRuleListStore defaultStore]) {
        check_fail("WEBKIT_COMPAT", "WKContentRuleListStore defaultStore nil");
        return;
    }
    char storeTmpl[] = "/tmp/p7-wkstore-XXXXXX";
    char *storeDir = mkdtemp(storeTmpl);
    WKContentRuleListStore *store = storeDir
        ? [WKContentRuleListStore storeWithURL:[NSURL fileURLWithPath:[NSString stringWithUTF8String:storeDir]]]
        : [WKContentRuleListStore defaultStore];
    if (!store) {
        check_fail("WEBKIT_COMPAT", "WKContentRuleListStore storeWithURL nil");
        return;
    }
    NSString *rules = @"[{\"trigger\":{\"url-filter\":\".*\\\\.ads\\\\.example.*\"},\"action\":{\"type\":\"block\"}}]";
    __block BOOL compileDone = NO;
    __block BOOL compileOK = NO;
    [store compileContentRuleListForIdentifier:@"p7-test-rule"
                        encodedContentRuleList:rules
                             completionHandler:^(WKContentRuleList *list, NSError *err) {
        compileOK = (list != nil && err == nil);
        compileDone = YES;
    }];
    for (int i = 0; i < 300 && !compileDone; i++) {
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
    if (!compileDone || !compileOK) {
        check_fail("WEBKIT_COMPAT", "WKContentRuleListStore compile failed");
        return;
    }

    __block BOOL lookupDone = NO;
    __block BOOL lookupOK = NO;
    [store lookUpContentRuleListForIdentifier:@"p7-test-rule"
                            completionHandler:^(WKContentRuleList *list, NSError *err) {
        lookupOK = (list != nil && err == nil);
        lookupDone = YES;
    }];
    for (int i = 0; i < 300 && !lookupDone; i++) {
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
    if (!lookupDone || !lookupOK) {
        check_fail("WEBKIT_COMPAT", "WKContentRuleListStore lookup failed");
        return;
    }

    __block BOOL removeDone = NO;
    [store removeContentRuleListForIdentifier:@"p7-test-rule"
                            completionHandler:^(NSError *err) {
        (void)err;
        removeDone = YES;
    }];
    for (int i = 0; i < 200 && !removeDone; i++) {
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
    if (storeDir) {
        [[NSFileManager defaultManager] removeItemAtPath:[NSString stringWithUTF8String:storeDir] error:nil];
    }

    /* 2. WebPreferences */
    WebPreferences *prefs = [WebPreferences standardPreferences];
    if (!prefs) {
        check_fail("WEBKIT_COMPAT", "WebPreferences standardPreferences nil");
        return;
    }
    [prefs setJavaScriptEnabled:YES];
    [prefs setDefaultFontSize:15];
    if (![prefs isJavaScriptEnabled] || [prefs defaultFontSize] != 15) {
        check_fail("WEBKIT_COMPAT", "WebPreferences property roundtrip failed");
        return;
    }

    /* 3. WebView */
    WebView *wv = [[WebView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)
                                       frameName:@"main"
                                       groupName:@"p7"];
    if (!wv || ![wv preferences] || ![wv mainFrame]) {
        check_fail("WEBKIT_COMPAT", "WebView init/preferences/mainFrame nil");
        return;
    }
    [[wv mainFrame] loadHTMLString:@"<html><head><title>P7</title></head><body><p>Hello</p></body></html>"
                           baseURL:nil];
    for (int i = 0; i < 30; i++) {
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
    check_pass("WEBKIT_COMPAT", "ruleListStore+WebPreferences+WebView");
}

int main(int argc, const char *argv[])
{
    (void)argc; (void)argv;
    @autoreleasepool {
        test_foundation_home_and_notif();
        test_foundation_data_detector();
        test_foundation_xpc();
        test_foundation_mach_bootstrap_and_applescript();
        test_carbon_tis();
        test_coreservices_uttype_and_uc();
        test_coreservices_fsref();
        test_coregraphics_glyphs_and_smoothing();
        test_systemconfiguration_console_user();
        test_webkit_compat();
    }
    printf("HB_P7_REALAPP_SYMBOLS_PROBE_DONE fails=%d\n", g_fails);
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
