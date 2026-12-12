#import <Foundation/Foundation.h>
#import <objc/runtime.h>
int main(void) {
    @autoreleasepool {
        NSBundle *main = [NSBundle mainBundle];
        printf("mainNonNil %d class %s execEqProc %d\n", main != nil, object_getClassName(main), [[[main executablePath] lastPathComponent] isEqualToString:[NSProcessInfo processInfo].processName]);
        printf("bundlePathIsExecDir %d\n", [[main bundlePath] isEqualToString:[[main executablePath] stringByDeletingLastPathComponent]]);
        NSBundle *fb = [NSBundle bundleForClass:[NSString class]];
        printf("foundationBundle %d id %s name %s\n", fb != nil,
            fb.bundleIdentifier ? [fb.bundleIdentifier UTF8String] : "(null)",
            [fb.infoDictionary objectForKey:@"CFBundleName"] ? [[[fb.infoDictionary objectForKey:@"CFBundleName"] description] UTF8String] : "(null)");
        printf("foundationPathFramework %d\n", [[fb bundlePath] containsString:@"Foundation.framework"]);
        printf("missingResourceNil %d\n", [fb pathForResource:@"diffcf-nonexistent" ofType:@"dat"] == nil);
        printf("infoHasVersion %d\n", [fb.infoDictionary objectForKey:@"CFBundleShortVersionString"] != nil);
        NSBundle *lib = [NSBundle bundleForClass:[NSBundle class]];
        printf("sameBundle %d %d\n", lib == fb, [[lib bundlePath] isEqualToString:[fb bundlePath]]);
        printf("mainInfoNilOrDict %d\n", main.infoDictionary == nil || [main.infoDictionary isKindOfClass:[NSDictionary class]]);
        printf("bundleForClassCached %d\n", [NSBundle bundleForClass:[NSString class]] == fb);
    }
    return 0;
}
