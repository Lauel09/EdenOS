/*
 * SPDX-License-Identifier: MPL-2.0
 * EDEN-MACOS-REF: -framework Foundation -framework CoreFoundation
 *
 * macvim_plist_dict_test.m
 * Host-first macOS parity probe for Foundation plist NSDictionary / NSMutableDictionary
 * key bridging (CFString / literal / dynamic NSString / NSMutableString) + NSKeyedUnarchiver.
 */
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

static int gFails = 0;

static void checkBool(const char *name, BOOL cond) {
    int ok = cond ? 1 : 0;
    printf("CHECK %s: %d\n", name, ok);
    if (!ok) {
        gFails++;
    }
}

static void checkDictLookups(const char *tag, NSDictionary *dict) {
    char buf[128];

    snprintf(buf, sizeof(buf), "%s_non_nil", tag);
    checkBool(buf, dict != nil && [dict count] == 4);
    if (dict == nil)
        return;

    /* 1. String literal lookup */
    snprintf(buf, sizeof(buf), "%s_literal_sel", tag);
    checkBool(buf, [[dict objectForKey:@"macselectedtextbackgroundcolor"]
                       isEqualToString:@"selectedTextBackgroundColor"]);

    snprintf(buf, sizeof(buf), "%s_literal_text", tag);
    checkBool(buf, [[dict objectForKey:@"mactextcolor"] isEqualToString:@"textColor"]);

    snprintf(buf, sizeof(buf), "%s_literal_top", tag);
    checkBool(buf, [[dict objectForKey:@"$top"] isEqualToString:@"topVal"]);

    /* 2. Dynamic NSString via lowercaseString */
    NSString *lowerKey = [@"MacSelectedTextBackgroundColor" lowercaseString];
    snprintf(buf, sizeof(buf), "%s_lowercase", tag);
    checkBool(buf, [[dict objectForKey:lowerKey] isEqualToString:@"selectedTextBackgroundColor"]);

    /* 3. Dynamic NSString via stringWithUTF8String: */
    NSString *utf8Key = [NSString stringWithUTF8String:"mactextbackgroundcolor"];
    snprintf(buf, sizeof(buf), "%s_utf8", tag);
    checkBool(buf, [[dict objectForKey:utf8Key] isEqualToString:@"textBackgroundColor"]);

    /* 4. Dynamic NSString via stringWithFormat: */
    NSString *fmtKey = [NSString stringWithFormat:@"%@%@", @"mac", @"textcolor"];
    snprintf(buf, sizeof(buf), "%s_format", tag);
    checkBool(buf, [[dict objectForKey:fmtKey] isEqualToString:@"textColor"]);

    /* 5. Dynamic NSMutableString via componentsJoinedByString: (MacVim MMBackend path) */
    NSString *joinedKey = [[[@"Mac Selected Text Background Color" lowercaseString]
        componentsSeparatedByString:@" "] componentsJoinedByString:@""];
    snprintf(buf, sizeof(buf), "%s_joined", tag);
    checkBool(buf, [[dict objectForKey:joinedKey] isEqualToString:@"selectedTextBackgroundColor"]);

    /* 6. CFStringRef lookup */
    CFStringRef cfKey =
        CFStringCreateWithCString(kCFAllocatorDefault, "mactextcolor", kCFStringEncodingUTF8);
    snprintf(buf, sizeof(buf), "%s_cfstring", tag);
    checkBool(buf, [[dict objectForKey:(NSString *)cfKey] isEqualToString:@"textColor"]);
    CFRelease(cfKey);

    /* 7. Missing key returns nil */
    snprintf(buf, sizeof(buf), "%s_missing_nil", tag);
    checkBool(buf, [dict objectForKey:@"nonexistent_macvim_key"] == nil);
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    NSDictionary *src = [NSDictionary
        dictionaryWithObjectsAndKeys:@"selectedTextBackgroundColor",
                                     @"macselectedtextbackgroundcolor", @"textColor",
                                     @"mactextcolor", @"textBackgroundColor",
                                     @"mactextbackgroundcolor", @"topVal", @"$top", nil];

    NSError *err = nil;
    NSData *xmlData = [NSPropertyListSerialization dataWithPropertyList:src
                                                                 format:NSPropertyListXMLFormat_v1_0
                                                                options:0
                                                                  error:&err];
    checkBool("xml_serialize_ok", xmlData != nil && err == nil);

    err = nil;
    NSData *binData =
        [NSPropertyListSerialization dataWithPropertyList:src
                                                   format:NSPropertyListBinaryFormat_v1_0
                                                  options:0
                                                    error:&err];
    checkBool("bin_serialize_ok", binData != nil && err == nil);

    /* XML immutable + mutable via NSPropertyListSerialization */
    NSDictionary *xmlImm = [NSPropertyListSerialization propertyListWithData:xmlData
                                                                     options:NSPropertyListImmutable
                                                                      format:NULL
                                                                       error:NULL];
    checkDictLookups("xml_imm", xmlImm);

    NSMutableDictionary *xmlMut =
        [NSPropertyListSerialization propertyListWithData:xmlData
                                                  options:NSPropertyListMutableContainers
                                                   format:NULL
                                                    error:NULL];
    checkDictLookups("xml_mut", xmlMut);

    /* Binary immutable + mutable via NSPropertyListSerialization */
    NSDictionary *binImm = [NSPropertyListSerialization propertyListWithData:binData
                                                                     options:NSPropertyListImmutable
                                                                      format:NULL
                                                                       error:NULL];
    checkDictLookups("bin_imm", binImm);

    NSMutableDictionary *binMut =
        [NSPropertyListSerialization propertyListWithData:binData
                                                  options:NSPropertyListMutableContainers
                                                   format:NULL
                                                    error:NULL];
    checkDictLookups("bin_mut", binMut);

    /* dictionaryWithContentsOfFile: for both XML and binary plists */
    NSString *xmlPath = @"/tmp/macvim_plist_dict_test_xml.plist";
    NSString *binPath = @"/tmp/macvim_plist_dict_test_bin.plist";
    checkBool("xml_write_ok", [xmlData writeToFile:xmlPath atomically:YES]);
    checkBool("bin_write_ok", [binData writeToFile:binPath atomically:YES]);

    NSDictionary *xmlFileDict = [NSDictionary dictionaryWithContentsOfFile:xmlPath];
    checkDictLookups("xml_file", xmlFileDict);

    NSDictionary *binFileDict = [NSDictionary dictionaryWithContentsOfFile:binPath];
    checkDictLookups("bin_file", binFileDict);

    NSMutableDictionary *xmlFileMut = [NSMutableDictionary dictionaryWithContentsOfFile:xmlPath];
    checkDictLookups("xml_file_mut", xmlFileMut);

    NSMutableDictionary *binFileMut = [NSMutableDictionary dictionaryWithContentsOfFile:binPath];
    checkDictLookups("bin_file_mut", binFileMut);

    [[NSFileManager defaultManager] removeItemAtPath:xmlPath error:NULL];
    [[NSFileManager defaultManager] removeItemAtPath:binPath error:NULL];

    /* NSKeyedArchiver / NSKeyedUnarchiver roundtrip ($top / $objects regression check) */
    NSData *archData = [NSKeyedArchiver archivedDataWithRootObject:src];
    checkBool("keyed_archive_ok", archData != nil && [archData length] > 0);
    id unarchived = [NSKeyedUnarchiver unarchiveObjectWithData:archData];
    checkBool("keyed_unarchive_dict", [unarchived isKindOfClass:[NSDictionary class]]);
    if ([unarchived isKindOfClass:[NSDictionary class]]) {
        checkDictLookups("keyed_rt", (NSDictionary *)unarchived);
    }

    printf("FAILS=%d\n", gFails);
    printf("APP-MACVIM-FOUNDATION-PROBE-DONE\n");
    [pool drain];
    return gFails == 0 ? 0 : 1;
}
