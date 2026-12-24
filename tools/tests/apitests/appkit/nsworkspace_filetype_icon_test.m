// SPDX-License-Identifier: MPL-2.0
// Host-first differential parity test for APP-TRANSMISSION-12:
// Verifies NSWorkspace iconForFileType:, iconForFile:, iconForFiles:,
// isFilePackageAtPath:, typeOfFile:error:, and type:conformsToType:.

#import <AppKit/AppKit.h>
#include <stdio.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL\n", name);
        g_fails++;
    }
}

int main(void) {
    @autoreleasepool {
        NSWorkspace *ws = [NSWorkspace sharedWorkspace];
        check("shared_workspace_nonnil", ws != nil);

        // 1. iconForFileType: returns a valid 32x32 NSImage for extensions,
        // UTIs, empty, and nil.
        NSImage *imgBin = [ws iconForFileType:@"bin"];
        check("iconForFileType_bin_nonnil", imgBin != nil);
        check("iconForFileType_bin_size",
              imgBin != nil && imgBin.size.width == 32.0 && imgBin.size.height == 32.0);

        NSImage *imgDotTxt = [ws iconForFileType:@".txt"];
        check("iconForFileType_dottxt_nonnil",
              imgDotTxt != nil && imgDotTxt.size.width == 32.0 && imgDotTxt.size.height == 32.0);

        NSImage *imgEmpty = [ws iconForFileType:@""];
        check("iconForFileType_empty_nonnil",
              imgEmpty != nil && imgEmpty.size.width == 32.0 && imgEmpty.size.height == 32.0);

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnonnull"
        NSImage *imgNil = [ws iconForFileType:nil];
#pragma clang diagnostic pop
        check("iconForFileType_nil_nonnil",
              imgNil != nil && imgNil.size.width == 32.0 && imgNil.size.height == 32.0);

        NSImage *imgFolder = [ws iconForFileType:@"public.folder"];
        check("iconForFileType_folder_nonnil",
              imgFolder != nil && imgFolder.size.width == 32.0 && imgFolder.size.height == 32.0);

        NSImage *imgApp = [ws iconForFileType:@"com.apple.application-bundle"];
        check("iconForFileType_app_nonnil",
              imgApp != nil && imgApp.size.width == 32.0 && imgApp.size.height == 32.0);

        // Create temp directory, file, and .app package for filesystem checks.
        NSString *tmpRoot = [NSString stringWithFormat:@"/tmp/eden_nsws_test_%d", (int)getpid()];
        NSFileManager *fm = [NSFileManager defaultManager];
        [fm removeItemAtPath:tmpRoot error:nil];
        BOOL mkOk = [fm createDirectoryAtPath:tmpRoot
                  withIntermediateDirectories:YES
                                   attributes:nil
                                        error:nil];
        check("tmp_dir_created", mkOk);

        NSString *txtFile = [tmpRoot stringByAppendingPathComponent:@"sample.txt"];
        NSString *appDir = [tmpRoot stringByAppendingPathComponent:@"Sample.app"];
        [fm createFileAtPath:txtFile
                    contents:[@"hello" dataUsingEncoding:NSUTF8StringEncoding]
                  attributes:nil];
        [fm createDirectoryAtPath:appDir withIntermediateDirectories:YES attributes:nil error:nil];

        // 2. iconForFile:
        NSImage *fDir = [ws iconForFile:tmpRoot];
        check("iconForFile_dir_nonnil",
              fDir != nil && fDir.size.width == 32.0 && fDir.size.height == 32.0);
        NSImage *fTxt = [ws iconForFile:txtFile];
        check("iconForFile_txt_nonnil",
              fTxt != nil && fTxt.size.width == 32.0 && fTxt.size.height == 32.0);
        NSImage *fApp = [ws iconForFile:appDir];
        check("iconForFile_app_nonnil",
              fApp != nil && fApp.size.width == 32.0 && fApp.size.height == 32.0);
        NSImage *fMissing = [ws iconForFile:@"/tmp/eden_nsws_definitely_missing_999999.bin"];
        check("iconForFile_missing_nonnil",
              fMissing != nil && fMissing.size.width == 32.0 && fMissing.size.height == 32.0);
        NSImage *fEmpty = [ws iconForFile:@""];
        check("iconForFile_empty_nonnil", fEmpty != nil);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnonnull"
        NSImage *fNil = [ws iconForFile:nil];
#pragma clang diagnostic pop
        check("iconForFile_nil_nonnil", fNil != nil);

        // 3. iconForFiles:
        NSImage *fsOne = [ws iconForFiles:@[ txtFile ]];
        check("iconForFiles_one_nonnil",
              fsOne != nil && fsOne.size.width == 32.0 && fsOne.size.height == 32.0);
        NSImage *fsMulti = [ws iconForFiles:@[ txtFile, tmpRoot ]];
        check("iconForFiles_multi_nonnil",
              fsMulti != nil && fsMulti.size.width == 32.0 && fsMulti.size.height == 32.0);
        NSImage *fsEmpty = [ws iconForFiles:@[]];
        check("iconForFiles_empty_nil", fsEmpty == nil);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnonnull"
        NSImage *fsNil = [ws iconForFiles:nil];
#pragma clang diagnostic pop
        check("iconForFiles_nil_nil", fsNil == nil);

        // 4. isFilePackageAtPath:
        check("isFilePackage_dir_false", ![ws isFilePackageAtPath:tmpRoot]);
        check("isFilePackage_txt_false", ![ws isFilePackageAtPath:txtFile]);
        check("isFilePackage_app_true", [ws isFilePackageAtPath:appDir]);

        // 5. typeOfFile:error: on missing path returns nil and sets NSError.
        NSError *errMissing = nil;
        NSString *typeMissing = [ws typeOfFile:@"/tmp/eden_nsws_definitely_missing_999999.bin"
                                         error:&errMissing];
        check("typeOfFile_missing_nil_with_error", typeMissing == nil && errMissing != nil);

        // 6. type:conformsToType: reflexive and nil handling.
        check("type_conforms_same", [ws type:@"public.plain-text"
                                        conformsToType:@"public.plain-text"]);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnonnull"
        check("type_conforms_nil_false", ![ws type:nil conformsToType:@"public.data"]);
#pragma clang diagnostic pop

        [fm removeItemAtPath:tmpRoot error:nil];

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APP-TRANSMISSION-12-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
