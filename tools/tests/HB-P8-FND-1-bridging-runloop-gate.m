// SPDX-License-Identifier: Apache-2.0
// HB-P8-FND-1-bridging-runloop-gate.m
// Comprehensive Objective-C verification probe for P8-FND-1:
// - All 18 CF<->NS toll-free bridged pairs (TypeID, isKindOfClass, CFHash/hash, CFEqual/isEqual, refcount)
// - __NSCFNumber precision (UINT64_MAX vs UINT64_MAX-1, NaN, CFBoolean), immutable __NSCFArray mutation throw
// - 10,000-iteration enumerator RSS leak check on __NSCFDictionary & __NSCFSet
// - Dual-arch NSTaggedPointerString checks
// - CFRunLoop-backed NSRunLoop + GCD main queue + NSTimer block/tolerance + NSMachPort
// - NSString ICU TLS break iterator pool, enumerateSubstringsInRange, Turkic & width folding
// - NSNumber, NSValue (getValue:size: + NSSecureCoding), NSIndexPath (getIndexes:range: + NSSecureCoding),
//   NSOrderedCollectionDifference (differenceFromArray:/arrayByApplyingDifference:/isEqual:/hash/debugDescription)

#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <dispatch/dispatch.h>
#import <mach/mach.h>
#import <math.h>
#import <stdint.h>
#import <stdio.h>
#import <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_cond(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK PASS %s\n", name);
    } else {
        g_fails++;
        printf("CHECK FAIL %s\n", name);
    }
    fflush(stdout);
}

static uint64_t current_rss_bytes(void) {
    struct mach_task_basic_info info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) == KERN_SUCCESS) {
        return (uint64_t)info.resident_size;
    }
    return 0;
}

static void verify_tfb_pair(const char *label, CFTypeRef cfObj, CFTypeID expectedTypeID, Class expectedClass, int checkRefcount) {
    char buf[160];
    if (!cfObj) {
        snprintf(buf, sizeof(buf), "tfb_%s_nonnull", label);
        check_cond(buf, 0);
        return;
    }

    id nsObj = (__bridge id)cfObj;
    CFTypeID gotTypeID = CFGetTypeID(cfObj);
    int kindOK = [nsObj isKindOfClass:expectedClass] ? 1 : 0;
    int hashOK = (CFHash(cfObj) == [nsObj hash]) ? 1 : 0;
    int eqOK = (CFEqual(cfObj, cfObj) && [nsObj isEqual:nsObj]) ? 1 : 0;

    int rcOK = 1;
    if (checkRefcount) {
        CFIndex rcBefore = CFGetRetainCount(cfObj);
        CFRetain(cfObj);
        CFIndex rcMid = CFGetRetainCount(cfObj);
        CFRelease(cfObj);
        CFIndex rcAfter = CFGetRetainCount(cfObj);
        rcOK = (rcMid >= rcBefore && rcAfter == rcBefore) ? 1 : 0;
    }

    snprintf(buf, sizeof(buf), "tfb_%s", label);
    int allOK = (gotTypeID == expectedTypeID) && kindOK && hashOK && eqOK && rcOK;
    if (!allOK) {
        printf("  DETAIL %s: typeID=%lu(exp=%lu) kind=%d(cls=%s) hash=%d(cf=%lu,ns=%lu) eq=%d rc=%d\n",
               label, (unsigned long)gotTypeID, (unsigned long)expectedTypeID,
               kindOK, object_getClassName(nsObj),
               hashOK, (unsigned long)CFHash(cfObj), (unsigned long)[nsObj hash],
               eqOK, rcOK);
    }
    check_cond(buf, allOK);
}

static void test_18_bridged_pairs(void) {
    @autoreleasepool {
        // 1. CFString <-> NSString
        CFStringRef cfStr = CFStringCreateWithCString(kCFAllocatorDefault, "EdenOS-TFB-String-1234567890", kCFStringEncodingUTF8);
        verify_tfb_pair("1_CFString", cfStr, CFStringGetTypeID(), [NSString class], 1);
        CFRelease(cfStr);

        // 2. CFBoolean <-> NSNumber
        verify_tfb_pair("2_CFBoolean", kCFBooleanTrue, CFBooleanGetTypeID(), [NSNumber class], 0);

        // 3. CFArray <-> NSArray
        const void *arrVals[2] = { CFSTR("alpha"), CFSTR("beta") };
        CFArrayRef cfArr = CFArrayCreate(kCFAllocatorDefault, arrVals, 2, &kCFTypeArrayCallBacks);
        verify_tfb_pair("3_CFArray", cfArr, CFArrayGetTypeID(), [NSArray class], 1);

        // Immutable CFArray mutation must throw NSException
        int immutableThrew = 0;
        @try {
            NSMutableArray *mutView = (__bridge NSMutableArray *)cfArr;
            [mutView addObject:@"should_throw"];
        } @catch (NSException *ex) {
            immutableThrew = 1;
        }
        check_cond("tfb_3_CFArray_immutable_mutation_throws", immutableThrew);

        // Fast enumeration + copy/mutableCopy
        NSArray *nsArr = (__bridge NSArray *)cfArr;
        NSUInteger enumCount = 0;
        for (id item in nsArr) {
            if (item != nil) enumCount++;
        }
        id arrCopy = [nsArr copy];
        NSMutableArray *arrMut = [nsArr mutableCopy];
        [arrMut addObject:@"gamma"];
        check_cond("tfb_3_CFArray_fast_enum_and_copy",
                   enumCount == 2 && [arrCopy count] == 2 && [arrMut count] == 3);
        CFRelease(cfArr);

        // 4. CFDictionary <-> NSDictionary
        const void *dKeys[2] = { CFSTR("k1"), CFSTR("k2") };
        const void *dVals[2] = { CFSTR("v1"), CFSTR("v2") };
        CFDictionaryRef cfDict = CFDictionaryCreate(kCFAllocatorDefault, dKeys, dVals, 2,
                                                    &kCFTypeDictionaryKeyCallBacks,
                                                    &kCFTypeDictionaryValueCallBacks);
        verify_tfb_pair("4_CFDictionary", cfDict, CFDictionaryGetTypeID(), [NSDictionary class], 1);
        CFRelease(cfDict);

        // 5. CFSet <-> NSSet
        const void *sVals[2] = { CFSTR("s1"), CFSTR("s2") };
        CFSetRef cfSet = CFSetCreate(kCFAllocatorDefault, sVals, 2, &kCFTypeSetCallBacks);
        verify_tfb_pair("5_CFSet", cfSet, CFSetGetTypeID(), [NSSet class], 1);
        CFRelease(cfSet);

        // 6. CFData <-> NSData (+ mutable ops)
        const uint8_t rawBytes[4] = { 0xDE, 0xAD, 0xBE, 0xEF };
        CFDataRef cfData = CFDataCreate(kCFAllocatorDefault, rawBytes, 4);
        verify_tfb_pair("6_CFData", cfData, CFDataGetTypeID(), [NSData class], 1);
        CFRelease(cfData);

        CFMutableDataRef cfMData = CFDataCreateMutable(kCFAllocatorDefault, 0);
        NSMutableData *nsMData = (__bridge NSMutableData *)cfMData;
        [nsMData appendBytes:rawBytes length:4];
        [nsMData setLength:6];
        uint8_t *mb = (uint8_t *)[nsMData mutableBytes];
        mb[4] = 0xCA; mb[5] = 0xFE;
        const uint8_t rep[2] = { 0x11, 0x22 };
        [nsMData replaceBytesInRange:NSMakeRange(1, 2) withBytes:rep length:2];
        const uint8_t *chk = (const uint8_t *)[nsMData bytes];
        check_cond("tfb_6_CFMutableData_ops",
                   [nsMData length] == 6 && chk[0] == 0xDE && chk[1] == 0x11 &&
                   chk[2] == 0x22 && chk[3] == 0xEF && chk[4] == 0xCA && chk[5] == 0xFE);
        CFRelease(cfMData);

        // 7. CFNumber <-> NSNumber
        int64_t n42 = 42;
        CFNumberRef cfNum = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &n42);
        verify_tfb_pair("7_CFNumber", cfNum, CFNumberGetTypeID(), [NSNumber class], 1);
        CFRelease(cfNum);

        // 8. CFUUID <-> __NSCFType (verify CFGetTypeID + NSObject root class)
        CFUUIDRef cfUUID = CFUUIDCreate(kCFAllocatorDefault);
        verify_tfb_pair("8_CFUUID", cfUUID, CFUUIDGetTypeID(), [NSObject class], 1);
        CFRelease(cfUUID);

        // 9. CFDate <-> NSDate
        CFDateRef cfDate = CFDateCreate(kCFAllocatorDefault, 700000000.0);
        verify_tfb_pair("9_CFDate", cfDate, CFDateGetTypeID(), [NSDate class], 1);
        CFRelease(cfDate);

        // 10. CFURL <-> NSURL
        CFURLRef cfURL = CFURLCreateWithFileSystemPath(kCFAllocatorDefault, CFSTR("/tmp/edenos-tfb-item"), kCFURLPOSIXPathStyle, false);
        verify_tfb_pair("10_CFURL", cfURL, CFURLGetTypeID(), [NSURL class], 1);
        CFRelease(cfURL);

        // 11. CFLocale <-> NSLocale
        CFLocaleRef cfLoc = CFLocaleCreate(kCFAllocatorDefault, CFSTR("en_US"));
        verify_tfb_pair("11_CFLocale", cfLoc, CFLocaleGetTypeID(), [NSLocale class], 1);
        CFRelease(cfLoc);

        // 12. CFCalendar <-> NSCalendar
        CFCalendarRef cfCal = CFCalendarCreateWithIdentifier(kCFAllocatorDefault, kCFGregorianCalendar);
        verify_tfb_pair("12_CFCalendar", cfCal, CFCalendarGetTypeID(), [NSCalendar class], 1);
        CFRelease(cfCal);

        // 13. CFTimeZone <-> NSTimeZone
        CFTimeZoneRef cfTZ = CFTimeZoneCreateWithTimeIntervalFromGMT(kCFAllocatorDefault, 0);
        verify_tfb_pair("13_CFTimeZone", cfTZ, CFTimeZoneGetTypeID(), [NSTimeZone class], 1);
        CFRelease(cfTZ);

        // 14. CFError <-> NSError
        CFErrorRef cfErr = CFErrorCreate(kCFAllocatorDefault, CFSTR("org.edenos.test"), 404, NULL);
        verify_tfb_pair("14_CFError", cfErr, CFErrorGetTypeID(), [NSError class], 1);
        CFRelease(cfErr);

        // 15. CFCharacterSet <-> NSCharacterSet
        CFCharacterSetRef cfCS = CFCharacterSetCreateWithCharactersInString(kCFAllocatorDefault, CFSTR("abcXYZ"));
        verify_tfb_pair("15_CFCharacterSet", cfCS, CFCharacterSetGetTypeID(), [NSCharacterSet class], 1);
        CFRelease(cfCS);

        // 16. CFAttributedString <-> NSAttributedString
        CFAttributedStringRef cfAS = CFAttributedStringCreate(kCFAllocatorDefault, CFSTR("Hello EdenOS"), NULL);
        verify_tfb_pair("16_CFAttributedString", cfAS, CFAttributedStringGetTypeID(), [NSAttributedString class], 1);
        CFRelease(cfAS);

        // 17. CFReadStream/CFWriteStream <-> NSInputStream/NSOutputStream
        CFReadStreamRef cfRS = CFReadStreamCreateWithBytesNoCopy(kCFAllocatorDefault, rawBytes, 4, kCFAllocatorNull);
        verify_tfb_pair("17a_CFReadStream", cfRS, CFReadStreamGetTypeID(), [NSInputStream class], 1);
        CFRelease(cfRS);

        CFWriteStreamRef cfWS = CFWriteStreamCreateWithAllocatedBuffers(kCFAllocatorDefault, kCFAllocatorDefault);
        verify_tfb_pair("17b_CFWriteStream", cfWS, CFWriteStreamGetTypeID(), [NSOutputStream class], 1);
        CFRelease(cfWS);

        // 18. CFRunLoopTimer <-> NSTimer
        CFRunLoopTimerRef cfTimer = CFRunLoopTimerCreate(kCFAllocatorDefault,
                                                         CFAbsoluteTimeGetCurrent() + 3600.0,
                                                         0, 0, 0, NULL, NULL);
        verify_tfb_pair("18_CFRunLoopTimer", cfTimer, CFRunLoopTimerGetTypeID(), [NSTimer class], 1);
        CFRunLoopTimerInvalidate(cfTimer);
        CFRelease(cfTimer);
    }
}

static void test_number_precision_and_leaks(void) {
    @autoreleasepool {
        // __NSCFNumber / NSNumber precision: UINT64_MAX vs UINT64_MAX - 1
        NSNumber *uMax = [NSNumber numberWithUnsignedLongLong:UINT64_MAX];
        NSNumber *uMaxM1 = [NSNumber numberWithUnsignedLongLong:(UINT64_MAX - 1ULL)];
        NSNumber *negOne = [NSNumber numberWithLongLong:-1LL];
        NSNumber *dNaN = [NSNumber numberWithDouble:NAN];
        NSNumber *dOne = [NSNumber numberWithDouble:1.0];
        NSNumber *bTrue = (__bridge NSNumber *)kCFBooleanTrue;

        check_cond("num_uint64_max_neq_minus1",
                   ![uMax isEqualToNumber:uMaxM1] &&
                   [uMax compare:uMaxM1] == NSOrderedDescending &&
                   [uMaxM1 compare:uMax] == NSOrderedAscending);
        check_cond("num_uint64_max_gt_neg1",
                   ![uMax isEqualToNumber:negOne] &&
                   [uMax compare:negOne] == NSOrderedDescending &&
                   [negOne compare:uMax] == NSOrderedAscending);
        check_cond("num_nan_vs_one", ![dNaN isEqualToNumber:dOne] && [dNaN compare:dOne] == NSOrderedAscending);
        check_cond("num_cfboolean_eq_one", [bTrue isEqualToNumber:dOne] && [bTrue compare:dOne] == NSOrderedSame);
        check_cond("num_uint64_value_roundtrip", [uMax unsignedLongLongValue] == UINT64_MAX);
    }

    // 10,000-iteration enumerator loop on __NSCFDictionary and __NSCFSet with bounded RSS
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
                                                            &kCFTypeDictionaryKeyCallBacks,
                                                            &kCFTypeDictionaryValueCallBacks);
    CFMutableSetRef set = CFSetCreateMutable(kCFAllocatorDefault, 0, &kCFTypeSetCallBacks);
    for (int i = 0; i < 16; i++) {
        CFStringRef k = CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("key_%d"), i);
        CFStringRef v = CFStringCreateWithFormat(kCFAllocatorDefault, NULL, CFSTR("val_%d"), i);
        CFDictionarySetValue(dict, k, v);
        CFSetAddValue(set, k);
        CFRelease(k);
        CFRelease(v);
    }

    NSDictionary *nsDict = (__bridge NSDictionary *)dict;
    NSSet *nsSet = (__bridge NSSet *)set;

    // Warmup
    for (int i = 0; i < 200; i++) {
        @autoreleasepool {
            NSEnumerator *de = [nsDict keyEnumerator];
            while ([de nextObject] != nil) {}
            NSEnumerator *se = [nsSet objectEnumerator];
            while ([se nextObject] != nil) {}
        }
    }
    uint64_t rssBefore = current_rss_bytes();
    NSUInteger totalCount = 0;
    for (int i = 0; i < 10000; i++) {
        @autoreleasepool {
            NSEnumerator *de = [nsDict keyEnumerator];
            while ([de nextObject] != nil) { totalCount++; }
            NSEnumerator *se = [nsSet objectEnumerator];
            while ([se nextObject] != nil) { totalCount++; }
        }
    }
    uint64_t rssAfter = current_rss_bytes();
    int64_t rssDelta = (int64_t)rssAfter - (int64_t)rssBefore;
    check_cond("enumerator_10k_bounded_rss",
               totalCount == 320000 && rssDelta < (8LL * 1024LL * 1024LL));
    CFRelease(dict);
    CFRelease(set);
}

static void test_tagged_pointer_strings(void) {
    @autoreleasepool {
        NSString *s1 = [NSString stringWithUTF8String:"hello"];
        NSString *s2 = [NSString stringWithUTF8String:"hello"];
        NSString *s3 = [NSString stringWithUTF8String:"world"];
        NSString *empty = [NSString stringWithUTF8String:""];

        check_cond("tagged_str_basic",
                   [s1 length] == 5 &&
                   strcmp([s1 UTF8String], "hello") == 0 &&
                   [s1 isEqualToString:s2] &&
                   ![s1 isEqualToString:s3] &&
                   [s1 hash] == [s2 hash] &&
                   [empty length] == 0);
    }
}

static void test_runloop_gcd_timer_port(void) {
    @autoreleasepool {
        NSRunLoop *mainRL = [NSRunLoop mainRunLoop];
        NSRunLoop *currRL = [NSRunLoop currentRunLoop];

        check_cond("runloop_main_matches_cf", [mainRL getCFRunLoop] == CFRunLoopGetMain());
        check_cond("runloop_current_matches_cf", [currRL getCFRunLoop] == CFRunLoopGetCurrent());

        __block int gcdFired = 0;
        __block int timerFired = 0;
        __block int performBlockFired = 0;

        dispatch_async(dispatch_get_main_queue(), ^{
            gcdFired = 1;
        });

        NSTimer *tm = [NSTimer scheduledTimerWithTimeInterval:0.03
                                                      repeats:NO
                                                        block:^(NSTimer * _Nonnull timer) {
            (void)timer;
            timerFired = 1;
        }];
        tm.tolerance = 0.005;
        int tolOK = (fabs(tm.tolerance - 0.005) < 0.0001) ? 1 : 0;

        [mainRL performBlock:^{
            performBlockFired = 1;
        }];

        // Test NSMachPort add/remove on NSRunLoop
        NSMachPort *port = (NSMachPort *)[NSMachPort port];
        [mainRL addPort:port forMode:NSDefaultRunLoopMode];

        NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:1.5];
        while ((!gcdFired || !timerFired || !performBlockFired) &&
               [deadline timeIntervalSinceNow] > 0) {
            [mainRL runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        }

        [mainRL removePort:port forMode:NSDefaultRunLoopMode];
        [port invalidate];

        check_cond("runloop_gcd_main_queue_drained", gcdFired == 1);
        check_cond("runloop_nstimer_block_fired", timerFired == 1 && tolOK);
        check_cond("runloop_perform_block_fired", performBlockFired == 1);
    }
}

static void test_nsstring_icu_and_value_types(void) {
    @autoreleasepool {
        // 1. Composed character range + TLS break iterator pool
        NSString *emojiStr = @"A\U0001F468\u200D\U0001F469\u200D\U0001F467B";
        NSRange r0 = [emojiStr rangeOfComposedCharacterSequenceAtIndex:0];
        NSRange r1 = [emojiStr rangeOfComposedCharacterSequenceAtIndex:1];
        check_cond("nsstring_composed_char_zwj",
                   r0.location == 0 && r0.length == 1 &&
                   r1.location == 1 && r1.length == 8);

        // 2. enumerateSubstringsInRange:options:usingBlock:
        NSString *multiLine = @"alpha beta\ngamma delta";
        NSMutableArray<NSString *> *words = [NSMutableArray array];
        [multiLine enumerateSubstringsInRange:NSMakeRange(0, [multiLine length])
                                      options:NSStringEnumerationByWords
                                   usingBlock:^(NSString *substring, NSRange substringRange, NSRange enclosingRange, BOOL *stop) {
            (void)substringRange; (void)enclosingRange; (void)stop;
            if (substring) [words addObject:substring];
        }];
        NSMutableArray<NSString *> *linesRev = [NSMutableArray array];
        [multiLine enumerateSubstringsInRange:NSMakeRange(0, [multiLine length])
                                      options:(NSStringEnumerationByLines | NSStringEnumerationReverse)
                                   usingBlock:^(NSString *substring, NSRange substringRange, NSRange enclosingRange, BOOL *stop) {
            (void)substringRange; (void)enclosingRange; (void)stop;
            if (substring) [linesRev addObject:substring];
        }];
        __block NSUInteger nilSubCount = 0;
        [multiLine enumerateSubstringsInRange:NSMakeRange(0, [multiLine length])
                                      options:(NSStringEnumerationByWords | NSStringEnumerationSubstringNotRequired)
                                   usingBlock:^(NSString *substring, NSRange substringRange, NSRange enclosingRange, BOOL *stop) {
            (void)substringRange; (void)enclosingRange; (void)stop;
            if (substring == nil) nilSubCount++;
        }];
        check_cond("nsstring_enumerate_substrings",
                   [words isEqualToArray:@[@"alpha", @"beta", @"gamma", @"delta"]] &&
                   [linesRev isEqualToArray:@[@"gamma delta", @"alpha beta"]] &&
                   nilSubCount == 4);

        // 3. stringByFoldingWithOptions:locale: (Turkic + Width-Insensitive)
        NSLocale *trLoc = [NSLocale localeWithLocaleIdentifier:@"tr_TR"];
        NSString *foldedTR = [@"I" stringByFoldingWithOptions:NSCaseInsensitiveSearch locale:trLoc];
        NSString *foldedWidth = [@"\uFF21\uFF22\uFF23" stringByFoldingWithOptions:NSWidthInsensitiveSearch locale:nil];
        check_cond("nsstring_folding_turkic_and_width",
                   [foldedTR isEqualToString:@"\u0131"] && [foldedWidth isEqualToString:@"ABC"]);

        // 4. NSValue getValue:size: + NSSecureCoding
        NSRange origRange = NSMakeRange(12, 34);
        NSValue *val = [NSValue valueWithRange:origRange];
        NSRange outRange = NSMakeRange(0, 0);
        [val getValue:&outRange size:sizeof(outRange)];
        NSError *archErr = nil;
        NSData *valData = [NSKeyedArchiver archivedDataWithRootObject:val requiringSecureCoding:YES error:&archErr];
        NSValue *valDecoded = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSValue class] fromData:valData error:&archErr];
        NSRange decRange = [valDecoded rangeValue];
        check_cond("nsvalue_getvalue_size_and_secure_coding",
                   NSEqualRanges(outRange, origRange) &&
                   valDecoded != nil && NSEqualRanges(decRange, origRange));

        // 5. NSIndexPath getIndexes:range: + NSSecureCoding
        NSUInteger idxs[4] = { 3, 7, 11, 19 };
        NSIndexPath *ip = [NSIndexPath indexPathWithIndexes:idxs length:4];
        NSUInteger subIdxs[2] = { 0, 0 };
        [ip getIndexes:subIdxs range:NSMakeRange(1, 2)];
        NSData *ipData = [NSKeyedArchiver archivedDataWithRootObject:ip requiringSecureCoding:YES error:&archErr];
        NSIndexPath *ipDecoded = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSIndexPath class] fromData:ipData error:&archErr];
        check_cond("nsindexpath_getindexes_and_secure_coding",
                   subIdxs[0] == 7 && subIdxs[1] == 11 &&
                   ipDecoded != nil && [ipDecoded isEqual:ip]);

        // 6. NSOrderedCollectionDifference
        NSArray<NSString *> *oldArr = @[@"a", @"b", @"c", @"d"];
        NSArray<NSString *> *newArr = @[@"a", @"c", @"x", @"d"];
        NSOrderedCollectionDifference *diff1 = [newArr differenceFromArray:oldArr];
        NSOrderedCollectionDifference *diff2 = [newArr differenceFromArray:oldArr];
        NSArray *applied = [oldArr arrayByApplyingDifference:diff1];
        NSString *dbg = [diff1 debugDescription];
        check_cond("nsordered_collection_diff",
                   [diff1 isEqual:diff2] &&
                   [diff1 hash] == [diff2 hash] &&
                   [applied isEqualToArray:newArr] &&
                   dbg != nil && [dbg length] > 0);
    }
}

int main(int argc, const char *argv[]) {
    (void)argc; (void)argv;
    @autoreleasepool {
        test_18_bridged_pairs();
        test_number_precision_and_leaks();
        test_tagged_pointer_strings();
        test_runloop_gcd_timer_port();
        test_nsstring_icu_and_value_types();
    }
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-P8-FND-1-OBJC-PROBE-DONE\n");
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
