/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity probe for APP-COTEDITOR-OSAKIT-1:
 * Verifies OSAKit.framework (OSALanguage, OSAScript, error keys, storage
 * types, URL loading, copying, and compile/execute error contracts) on
 * host macOS and EdenOS arm64 HVF identically. */

#import <Foundation/Foundation.h>
#import <OSAKit/OSAKit.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *key, int cond) {
    int v = cond ? 1 : 0;
    printf("CHECK %s: %d\n", key, v);
    g_checks++;
    if (!v) {
        g_fails++;
    }
}

int main(void) {
    @autoreleasepool {
        /* 1. Exported ObjC classes */
        check_bool("osa_classes", NSClassFromString(@"OSAScript") != Nil &&
                                      NSClassFromString(@"OSALanguage") != Nil);

        /* 2. Error key string constants (modern + legacy aliases) */
        check_bool(
            "osa_error_keys",
            [OSAScriptErrorMessageKey isEqualToString:@"OSAScriptErrorMessageKey"] &&
                [OSAScriptErrorBriefMessageKey isEqualToString:@"OSAScriptErrorBriefMessageKey"] &&
                [OSAScriptErrorNumberKey isEqualToString:@"OSAScriptErrorNumberKey"] &&
                [OSAScriptErrorAppNameKey isEqualToString:@"OSAScriptErrorAppNameKey"] &&
                [OSAScriptErrorRangeKey isEqualToString:@"OSAScriptErrorRangeKey"]);

        check_bool("osa_legacy_error_keys",
                   [OSAScriptErrorMessage isEqualToString:OSAScriptErrorMessageKey] &&
                       [OSAScriptErrorBriefMessage isEqualToString:OSAScriptErrorBriefMessageKey] &&
                       [OSAScriptErrorNumber isEqualToString:OSAScriptErrorNumberKey] &&
                       [OSAScriptErrorAppName isEqualToString:OSAScriptErrorAppNameKey] &&
                       [OSAScriptErrorRange isEqualToString:OSAScriptErrorRangeKey]);

        /* 3. Storage type constants & options */
        check_bool("osa_storage_types",
                   [OSAStorageScriptType isEqualToString:@"script"] &&
                       [OSAStorageScriptBundleType isEqualToString:@"script bundle"] &&
                       [OSAStorageApplicationType isEqualToString:@"application"] &&
                       [OSAStorageApplicationBundleType isEqualToString:@"application bundle"] &&
                       [OSAStorageTextType isEqualToString:@"text"]);

        check_bool("osa_language_feature_flags",
                   OSASupportsCompiling == 0x0002 && OSASupportsGetSource == 0x0004 &&
                       OSASupportsAECoercion == 0x0008 && OSASupportsAESending == 0x0010 &&
                       OSASupportsRecording == 0x0020 && OSASupportsConvenience == 0x0040 &&
                       OSASupportsDialects == 0x0080 && OSASupportsEventHandling == 0x0100);

        /* 4. OSALanguage discovery & properties */
        NSArray<OSALanguage *> *langs = [OSALanguage availableLanguages];
        check_bool("osa_available_languages_nonempty", langs != nil && langs.count >= 2);

        OSALanguage *asLang = [OSALanguage languageForName:@"AppleScript"];
        OSALanguage *jsLang = [OSALanguage languageForName:@"JavaScript"];
        OSALanguage *missingLang = [OSALanguage languageForName:@"NoSuchLanguageXYZ"];
        check_bool("osa_language_lookup", asLang != nil && jsLang != nil && missingLang == nil);

        OSALanguage *defLang = [OSALanguage defaultLanguage];
        check_bool("osa_default_language",
                   defLang != nil && [defLang.name isEqualToString:@"AppleScript"]);

        check_bool("osa_applescript_metadata",
                   [asLang.name isEqualToString:@"AppleScript"] && asLang.info.length > 0 &&
                       asLang.version.length > 0 && asLang.type == (OSType)0x6f736120 &&
                       asLang.subType == (OSType)0x61736372 &&
                       asLang.manufacturer == (OSType)0x6170706c &&
                       (asLang.features & OSASupportsCompiling) != 0 &&
                       (asLang.features & OSASupportsGetSource) != 0 && asLang.isThreadSafe == YES);

        check_bool("osa_javascript_metadata",
                   [jsLang.name isEqualToString:@"JavaScript"] && jsLang.info.length > 0 &&
                       jsLang.version.length > 0 && jsLang.type == (OSType)0x6f736120 &&
                       jsLang.subType == (OSType)0x6a736372 &&
                       jsLang.manufacturer == (OSType)0x6170706c && jsLang.isThreadSafe == YES);

        /* 5. OSAScript initWithSource / language / copy / properties */
        OSAScript *s1 = [[OSAScript alloc] initWithSource:@"return 42"];
        check_bool("osa_script_init_source",
                   s1 != nil && [s1.source isEqualToString:@"return 42"] && s1.url == nil &&
                       [s1.language.name isEqualToString:@"AppleScript"] && s1.isCompiled == NO &&
                       s1.richTextSource == nil);

        OSAScript *s2 = [[OSAScript alloc] initWithSource:@"1 + 1" language:jsLang];
        check_bool("osa_script_init_source_lang",
                   s2 != nil && [s2.source isEqualToString:@"1 + 1"] &&
                       [s2.language.name isEqualToString:@"JavaScript"] && s2.isCompiled == NO);

        OSAScript *s1Copy = [s1 copy];
        check_bool("osa_script_copy", s1Copy != nil && s1Copy != s1 &&
                                          [s1Copy.source isEqualToString:s1.source] &&
                                          [s1Copy.language.name isEqualToString:s1.language.name] &&
                                          s1Copy.isCompiled == s1.isCompiled);

        /* 6. OSAScript initWithContentsOfURL:error: (valid + nonexistent) */
        NSString *tmpPath = @"/tmp/eden_osakit_probe_script.applescript";
        BOOL wrote = [@"return 42\n" writeToFile:tmpPath
                                      atomically:YES
                                        encoding:NSUTF8StringEncoding
                                           error:nil];
        NSURL *tmpURL = [NSURL fileURLWithPath:tmpPath];
        NSDictionary<NSString *, id> *urlErr = nil;
        OSAScript *sFromURL = [[OSAScript alloc] initWithContentsOfURL:tmpURL error:&urlErr];
        check_bool("osa_script_init_url_valid",
                   wrote && sFromURL != nil && [sFromURL.url.path isEqualToString:tmpPath] &&
                       [sFromURL.source isEqualToString:@"return 42\n"] &&
                       sFromURL.isCompiled == NO);
        [[NSFileManager defaultManager] removeItemAtPath:tmpPath error:nil];

        NSDictionary<NSString *, id> *badUrlErr = nil;
        NSURL *badURL = [NSURL fileURLWithPath:@"/tmp/eden_osakit_nonexistent_98765.applescript"];
        OSAScript *sBadURL = [[OSAScript alloc] initWithContentsOfURL:badURL error:&badUrlErr];
        check_bool("osa_script_init_url_missing", sBadURL == nil);

        /* 7. Compile & execute error path on invalid syntax */
        OSAScript *badScript = [[OSAScript alloc] initWithSource:@"@@@ invalid syntax $$$"];
        NSDictionary<NSString *, id> *compileErr = nil;
        BOOL compileOK = [badScript compileAndReturnError:&compileErr];
        check_bool("osa_script_compile_error", compileOK == NO && badScript.isCompiled == NO &&
                                                   compileErr != nil &&
                                                   compileErr[OSAScriptErrorMessageKey] != nil &&
                                                   compileErr[OSAScriptErrorNumberKey] != nil &&
                                                   compileErr[OSAScriptErrorRangeKey] != nil);

        NSDictionary<NSString *, id> *execErr = nil;
        NSAppleEventDescriptor *execResult = [badScript executeAndReturnError:&execErr];
        check_bool("osa_script_execute_error", execResult == nil && execErr != nil);

        /* 8. Selector availability */
        check_bool("osa_script_selectors",
                   [s1 respondsToSelector:@selector(initWithSource:)] &&
                       [s1 respondsToSelector:@selector(initWithSource:language:)] &&
                       [s1 respondsToSelector:@selector(initWithContentsOfURL:error:)] &&
                       [s1 respondsToSelector:@selector(initWithContentsOfURL:language:error:)] &&
                       [s1 respondsToSelector:@selector(compileAndReturnError:)] &&
                       [s1 respondsToSelector:@selector(executeAndReturnError:)] &&
                       [s1 respondsToSelector:@selector(richTextSource)] &&
                       [s1 respondsToSelector:@selector(copyWithZone:)]);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-COTEDITOR-OSAKIT-PROBE-DONE\n");
        fflush(stdout);
    }
    return g_fails == 0 ? 0 : 1;
}
