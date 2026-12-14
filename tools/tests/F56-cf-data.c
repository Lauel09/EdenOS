/* SPDX-License-Identifier: MPL-2.0 */
/* F56 differential probe 2: property lists, strings, numbers, collections,
 * dates/calendar, character sets, bundles, message ports, file descriptors,
 * UUID and errors. Output must be identical on the macOS host and the guest. */
#include <CoreFoundation/CoreFoundation.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

static void printString(const char *name, CFStringRef s) {
    if (!s) { printf("%s = (null)\n", name); return; }
    char buf[2048];
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        printf("%s = (unconvertible)\n", name);
        return;
    }
    printf("%s = %s\n", name, buf);
}

static void printData(const char *name, CFDataRef d) {
    if (!d) { printf("%s = (null)\n", name); return; }
    printf("%s = %ld:", name, (long)CFDataGetLength(d));
    const UInt8 *p = CFDataGetBytePtr(d);
    for (CFIndex i = 0; i < CFDataGetLength(d); i++) printf("%02x", p[i]);
    printf("\n");
}

static void plistSection(void) {
    CFStringRef keys[6] = { CFSTR("str"), CFSTR("int"), CFSTR("real"), CFSTR("bool"), CFSTR("data"), CFSTR("date") };
    CFTypeRef vals[6];
    vals[0] = CFSTR("value");
    SInt64 i64 = -1234567890123LL;
    vals[1] = CFNumberCreate(NULL, kCFNumberSInt64Type, &i64);
    double d = 1.5;
    vals[2] = CFNumberCreate(NULL, kCFNumberDoubleType, &d);
    vals[3] = kCFBooleanTrue;
    UInt8 db[4] = { 0, 1, 0xfe, 0xff };
    vals[4] = CFDataCreate(NULL, db, 4);
    CFGregorianDate gd = { 2001, 2, 3, 4, 5, 6.0 };
    CFTimeZoneRef gmtz = CFTimeZoneCreateWithName(NULL, CFSTR("GMT"), false);
    vals[5] = CFDateCreate(NULL, CFGregorianDateGetAbsoluteTime(gd, gmtz));
    if (gmtz) CFRelease(gmtz);
    CFDictionaryRef dict = CFDictionaryCreate(NULL, (const void **)keys, (const void **)vals, 6,
                                              &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDataRef bin = CFPropertyListCreateData(NULL, dict, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
    printf("plist.binary.nonnull = %d\n", bin != NULL);
    printf("plist.binary.prefix = %.8s\n", bin ? (const char *)CFDataGetBytePtr(bin) : "");
    if (bin) {
        CFPropertyListRef back = CFPropertyListCreateWithData(NULL, bin, 0, NULL, NULL);
        printf("plist.binary.roundtrip.equal = %d\n", back && CFEqual(back, dict));
        if (back) {
            CFDictionaryRef bd = (CFDictionaryRef)back;
            printString("plist.back.str", CFDictionaryGetValue(bd, CFSTR("str")));
            SInt64 oi = 0;
            CFNumberGetValue(CFDictionaryGetValue(bd, CFSTR("int")), kCFNumberSInt64Type, &oi);
            printf("plist.back.int = %lld\n", oi);
            double od = 0;
            CFNumberGetValue(CFDictionaryGetValue(bd, CFSTR("real")), kCFNumberDoubleType, &od);
            printf("plist.back.real = %.3f\n", od);
            printf("plist.back.bool = %d\n", CFBooleanGetValue(CFDictionaryGetValue(bd, CFSTR("bool"))));
            printData("plist.back.data", CFDictionaryGetValue(bd, CFSTR("data")));
            printf("plist.back.date = %.1f\n", CFDateGetAbsoluteTime(CFDictionaryGetValue(bd, CFSTR("date"))));
            CFRelease(back);
        }
        CFRelease(bin);
    }
    CFDataRef xml = CFPropertyListCreateData(NULL, dict, kCFPropertyListXMLFormat_v1_0, 0, NULL);
    printf("plist.xml.nonnull = %d\n", xml != NULL);
    if (xml) {
        CFPropertyListRef back = CFPropertyListCreateWithData(NULL, xml, 0, NULL, NULL);
        printf("plist.xml.roundtrip.equal = %d\n", back && CFEqual(back, dict));
        if (back) CFRelease(back);
        CFRelease(xml);
    }
    CFArrayRef empty = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
    CFDataRef eb = CFPropertyListCreateData(NULL, empty, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
    CFPropertyListRef eback = eb ? CFPropertyListCreateWithData(NULL, eb, 0, NULL, NULL) : NULL;
    printf("plist.empty.roundtrip = %d:%ld\n", eback != NULL, (long)(eback ? CFGetTypeID(eback) == CFArrayGetTypeID() : 0));
    if (eb) CFRelease(eb);
    if (eback) CFRelease(eback);
    CFRelease(empty);
    for (int i = 0; i < 6; i++) if (i == 1 || i == 2 || i == 4 || i == 5) CFRelease(vals[i]);
    CFRelease(dict);
}

static void stringSection(void) {
    CFStringRef s = CFStringCreateWithCString(NULL, "Hello, Wörld", kCFStringEncodingUTF8);
    printf("string.length = %ld\n", (long)CFStringGetLength(s));
    printf("string.char5 = %d\n", (int)CFStringGetCharacterAtIndex(s, 5));
    char buf[128];
    CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("string.utf8 = %s\n", buf);
    CFIndex used = 0;
    CFStringGetBytes(s, CFRangeMake(0, CFStringGetLength(s)), kCFStringEncodingUTF16LE, 0, false, (UInt8 *)buf, sizeof(buf), &used);
    printf("string.utf16le.bytes = %ld\n", (long)used);
    CFStringRef from16 = CFStringCreateWithBytes(NULL, (const UInt8 *)buf, used, kCFStringEncodingUTF16LE, false);
    printf("string.utf16.roundtrip = %d\n", from16 && CFEqual(from16, s));
    if (from16) CFRelease(from16);
    CFStringRef cmp = CFSTR("hello, wörld");
    printf("string.compare.case = %ld\n", (long)CFStringCompare(s, cmp, kCFCompareCaseInsensitive));
    printf("string.compare.exact = %ld\n", (long)CFStringCompare(s, cmp, 0));
    CFRange found = CFStringFind(s, CFSTR("Wörld"), 0);
    printf("string.find = %ld,%ld\n", (long)found.location, (long)found.length);
    printf("string.hasprefix = %d\n", CFStringHasPrefix(s, CFSTR("Hello")));
    printf("string.hassuffix = %d\n", CFStringHasSuffix(s, CFSTR("ld")));
    CFMutableStringRef m = CFStringCreateMutableCopy(NULL, 0, s);
    CFStringAppend(m, CFSTR("!"));
    CFStringReplace(m, CFRangeMake(0, 5), CFSTR("Howdy"));
    printString("string.mutated", m);
    CFStringLowercase(m, NULL);
    printString("string.lower", m);
    CFStringUppercase(m, NULL);
    printString("string.upper", m);
    CFStringTrim(m, CFSTR("!"));
    printString("string.trimmed", m);
    CFStringRef fmt = CFStringCreateWithFormat(NULL, NULL, CFSTR("%d|%@|%.2f|%04x"), 42, CFSTR("x"), 3.14159, 255);
    printString("string.format", fmt);
    if (fmt) CFRelease(fmt);
    CFRelease(m);
    CFRelease(s);
}

static void numberSection(void) {
    SInt32 i32 = -7;
    CFNumberRef n32 = CFNumberCreate(NULL, kCFNumberSInt32Type, &i32);
    SInt64 i64 = -7;
    CFNumberRef n64 = CFNumberCreate(NULL, kCFNumberSInt64Type, &i64);
    printf("number.equal = %d\n", CFEqual(n32, n64));
    printf("number.compare = %ld\n", (long)CFNumberCompare(n32, n64, NULL));
    printf("number.floattype = %d\n", CFNumberIsFloatType(n32) ? 1 : 0);
    SInt16 out16 = 0;
    printf("number.get16 = %d:%d\n", CFNumberGetValue(n32, kCFNumberSInt16Type, &out16), out16);
    double d = 2.5;
    CFNumberRef nd = CFNumberCreate(NULL, kCFNumberDoubleType, &d);
    printf("number.double.floattype = %d\n", CFNumberIsFloatType(nd) ? 1 : 0);
    printf("number.double.to.int = %d\n", (int)CFNumberGetValue(nd, kCFNumberIntType, &i32) ? i32 : -999);
    printf("number.nan.equal.nan = %d\n", CFEqual(kCFNumberNaN, kCFNumberNaN));
    printf("number.infinite.positive = %d\n", CFNumberIsFloatType(kCFNumberPositiveInfinity) ? 1 : 0);
    printf("boolean.true = %d\n", CFBooleanGetValue(kCFBooleanTrue));
    printf("boolean.false = %d\n", CFBooleanGetValue(kCFBooleanFalse));
    CFRelease(n32);
    CFRelease(n64);
    CFRelease(nd);
}

static CFComparisonResult intComparator(const void *a, const void *b, void *ctx) {
    long va = (long)a, vb = (long)b;
    return va < vb ? kCFCompareLessThan : (va > vb ? kCFCompareGreaterThan : kCFCompareEqualTo);
}

static void collectionSection(void) {
    long values[5] = { 5, 1, 4, 2, 3 };
    CFMutableArrayRef arr = CFArrayCreateMutable(NULL, 0, NULL);
    for (int i = 0; i < 5; i++) CFArrayAppendValue(arr, (const void *)values[i]);
    printf("array.count = %ld\n", (long)CFArrayGetCount(arr));
    CFArraySortValues(arr, CFRangeMake(0, 5), (CFComparatorFunction)intComparator, NULL);
    for (int i = 0; i < 5; i++) printf("array.sorted.%d = %ld\n", i, (long)CFArrayGetValueAtIndex(arr, i));
    long key = 3;
    CFIndex idx = CFArrayBSearchValues(arr, CFRangeMake(0, 5), (const void *)key, (CFComparatorFunction)intComparator, NULL);
    printf("array.bsearch = %ld\n", (long)idx);
    CFArrayRemoveValueAtIndex(arr, 0);
    printf("array.after.remove.count = %ld\n", (long)CFArrayGetCount(arr));
    CFRelease(arr);

    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(dict, CFSTR("a"), CFSTR("1"));
    CFDictionarySetValue(dict, CFSTR("b"), CFSTR("2"));
    CFDictionarySetValue(dict, CFSTR("a"), CFSTR("3"));
    printf("dict.count = %ld\n", (long)CFDictionaryGetCount(dict));
    printString("dict.a", CFDictionaryGetValue(dict, CFSTR("a")));
    printf("dict.missing = %d\n", CFDictionaryGetValue(dict, CFSTR("z")) == NULL);
    CFRelease(dict);

    CFMutableSetRef set = CFSetCreateMutable(NULL, 0, &kCFTypeSetCallBacks);
    CFSetAddValue(set, CFSTR("x"));
    CFSetAddValue(set, CFSTR("y"));
    CFSetAddValue(set, CFSTR("x"));
    printf("set.count = %ld\n", (long)CFSetGetCount(set));
    printf("set.contains = %d\n", CFSetContainsValue(set, CFSTR("y")));
    CFRelease(set);

    CFMutableBagRef bag = CFBagCreateMutable(NULL, 0, &kCFTypeBagCallBacks);
    CFBagAddValue(bag, CFSTR("a"));
    CFBagAddValue(bag, CFSTR("a"));
    CFBagAddValue(bag, CFSTR("b"));
    printf("bag.count = %ld\n", (long)CFBagGetCount(bag));
    printf("bag.countof.a = %ld\n", (long)CFBagGetCountOfValue(bag, CFSTR("a")));
    CFRelease(bag);

    UInt8 bits[2] = { 0, 0 };
    CFMutableBitVectorRef bv = CFBitVectorCreateMutable(NULL, 16);
    CFBitVectorSetBits(bv, CFRangeMake(0, 16), 0);
    CFBitVectorSetBitAtIndex(bv, 3, 1);
    CFBitVectorSetBitAtIndex(bv, 9, 1);
    printf("bitvector.count1 = %ld\n", (long)CFBitVectorGetCountOfBit(bv, CFRangeMake(0, 16), 1));
    printf("bitvector.bit3 = %d\n", CFBitVectorGetBitAtIndex(bv, 3));
    printf("bitvector.bit4 = %d\n", CFBitVectorGetBitAtIndex(bv, 4));
    CFBitVectorGetBits(bv, CFRangeMake(0, 16), bits);
    printf("bitvector.bytes = %02x%02x\n", bits[0], bits[1]);
    CFRelease(bv);

    CFBinaryHeapCallBacks hc = { 0, NULL, NULL, NULL, NULL };
    hc.compare = intComparator;
    CFBinaryHeapRef heap = CFBinaryHeapCreate(NULL, 0, &hc, NULL);
    for (int i = 0; i < 5; i++) CFBinaryHeapAddValue(heap, (const void *)values[i]);
    printf("heap.count = %ld\n", (long)CFBinaryHeapGetCount(heap));
    printf("heap.min = %ld\n", (long)CFBinaryHeapGetMinimum(heap));
    CFBinaryHeapRemoveMinimumValue(heap);
    printf("heap.min2 = %ld\n", (long)CFBinaryHeapGetMinimum(heap));
    CFRelease(heap);
}

static void dateSection(void) {
    CFTimeZoneRef gmt = CFTimeZoneCreateWithTimeIntervalFromGMT(NULL, 0.0);
    printString("tz.gmt.name", gmt ? CFTimeZoneGetName(gmt) : NULL);
    printf("tz.gmt.offset = %.1f\n", gmt ? CFTimeZoneGetSecondsFromGMT(gmt, 0) : -1.0);
    CFGregorianDate gd = { 2020, 5, 17, 12, 34, 56.0 };
    CFAbsoluteTime at = CFGregorianDateGetAbsoluteTime(gd, gmt);
    printf("date.absolute = %.1f\n", at);
    CFGregorianDate back = CFAbsoluteTimeGetGregorianDate(at, gmt);
    printf("date.gregorian = %d-%d-%d %d:%d:%.1f\n", back.year, back.month, back.day, back.hour, back.minute, back.second);
    CFCalendarRef cal = CFCalendarCreateWithIdentifier(NULL, CFSTR("gregorian"));
    CFCalendarSetTimeZone(cal, gmt);
    int year = 0, month = 0, day = 0, hour = 0, minute = 0;
    double second = 0;
    Boolean ok = CFCalendarDecomposeAbsoluteTime(cal, at, "yMdHms", &year, &month, &day, &hour, &minute, &second);
    printf("calendar.decompose = %d:%d-%d-%d %d:%d:%.1f\n", ok ? 1 : 0, year, month, day, hour, minute, second);
    CFAbsoluteTime composed = 0;
    ok = CFCalendarComposeAbsoluteTime(cal, &composed, "yMdHms", 2020, 5, 17, 12, 34, 56);
    printf("calendar.compose = %d:%.1f\n", ok ? 1 : 0, composed);
    printf("calendar.range.days = %d\n", (int)CFCalendarGetRangeOfUnit(cal, kCFCalendarUnitDay, kCFCalendarUnitMonth, at).length);
    CFDateRef date = CFDateCreate(NULL, at);
    printf("date.compare = %ld\n", (long)CFDateCompare(date, CFDateCreate(NULL, at + 10), NULL));
    if (gmt) CFRelease(gmt);
    CFRelease(cal);
    CFRelease(date);
}

static void characterSetSection(void) {
    CFMutableCharacterSetRef cs = CFCharacterSetCreateMutable(NULL);
    CFCharacterSetAddCharactersInRange(cs, CFRangeMake('a', 26));
    CFCharacterSetAddCharactersInString(cs, CFSTR("019"));
    printf("charset.a = %d\n", CFCharacterSetIsCharacterMember(cs, 'a'));
    printf("charset.z = %d\n", CFCharacterSetIsCharacterMember(cs, 'z'));
    printf("charset.A = %d\n", CFCharacterSetIsCharacterMember(cs, 'A'));
    printf("charset.9 = %d\n", CFCharacterSetIsCharacterMember(cs, '9'));
    CFCharacterSetInvert(cs);
    printf("charset.inverted.A = %d\n", CFCharacterSetIsCharacterMember(cs, 'A'));
    CFCharacterSetRef ws = CFCharacterSetGetPredefined(kCFCharacterSetWhitespaceAndNewline);
    printf("charset.ws.space = %d\n", CFCharacterSetIsCharacterMember(ws, ' '));
    printf("charset.ws.tab = %d\n", CFCharacterSetIsCharacterMember(ws, '\t'));
    printf("charset.ws.a = %d\n", CFCharacterSetIsCharacterMember(ws, 'a'));
    CFDataRef bm = CFCharacterSetCreateBitmapRepresentation(NULL, cs);
    printf("charset.bitmap.bytes = %ld\n", (long)(bm ? CFDataGetLength(bm) : -1));
    if (bm) CFRelease(bm);
    CFRelease(cs);
}

static void bundleSection(void) {
    char dir[] = "/tmp/f56bundleXXXXXX";
    char *root = mkdtemp(dir);
    printf("bundle.root = %d\n", root != NULL);
    if (!root) return;
    char path[512];
    snprintf(path, sizeof(path), "%s/Test.bundle", root);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents", root);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/MacOS", root);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Resources", root);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Resources/en.lproj", root);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Info.plist", root);
    FILE *f = fopen(path, "w");
    if (f) {
        fputs("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
              "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
              "<plist version=\"1.0\"><dict>"
              "<key>CFBundleIdentifier</key><string>com.eden.f56.test</string>"
              "<key>CFBundleName</key><string>TestBundle</string>"
              "<key>CFBundleShortVersionString</key><string>1.2.3</string>"
              "</dict></plist>\n", f);
        fclose(f);
    }
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Resources/en.lproj/Localizable.strings", root);
    f = fopen(path, "w");
    if (f) {
        fputs("\"greeting\" = \"Hello\";\n", f);
        fclose(f);
    }
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Resources/data.txt", root);
    f = fopen(path, "w");
    if (f) { fputs("payload", f); fclose(f); }
    snprintf(path, sizeof(path), "%s/Test.bundle", root);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, strlen(path), true);
    CFBundleRef b = CFBundleCreate(NULL, url);
    printf("bundle.created = %d\n", b != NULL);
    if (b) {
        printString("bundle.identifier", CFBundleGetIdentifier(b));
        printString("bundle.name", CFBundleGetValueForInfoDictionaryKey(b, CFSTR("CFBundleName")));
        printString("bundle.version", CFBundleGetValueForInfoDictionaryKey(b, CFSTR("CFBundleShortVersionString")));
        CFURLRef dataURL = CFBundleCopyResourceURL(b, CFSTR("data"), CFSTR("txt"), NULL);
        printf("bundle.dataurl.suffix = %d\n", dataURL && CFStringHasSuffix(CFURLGetString(dataURL), CFSTR("Test.bundle/Contents/Resources/data.txt")));
        if (dataURL) CFRelease(dataURL);
        CFStringRef loc = CFBundleCopyLocalizedString(b, CFSTR("greeting"), CFSTR("?"), NULL);
        printString("bundle.localized", loc);
        if (loc) CFRelease(loc);
        CFURLRef exe = CFBundleCopyExecutableURL(b);
        printf("bundle.exeurl.null = %d\n", exe == NULL);
        if (exe) CFRelease(exe);
        CFRelease(b);
    }
    if (url) CFRelease(url);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Resources/en.lproj/Localizable.strings", root);
    unlink(path);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Resources/data.txt", root);
    unlink(path);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Info.plist", root);
    unlink(path);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Resources/en.lproj", root);
    rmdir(path);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/Resources", root);
    rmdir(path);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents/MacOS", root);
    rmdir(path);
    snprintf(path, sizeof(path), "%s/Test.bundle/Contents", root);
    rmdir(path);
    snprintf(path, sizeof(path), "%s/Test.bundle", root);
    rmdir(path);
    rmdir(root);
}

static int messageReceived;
static CFDataRef messageEcho;
static CFDataRef messagePortCallback(CFMessagePortRef local, SInt32 msgid, CFDataRef data, void *info) {
    messageReceived++;
    messageEcho = CFDataCreateCopy(NULL, data);
    return CFDataCreate(NULL, (const UInt8 *)"pong", 4);
}

static void messagePortSection(void) {
    CFStringRef name = CFStringCreateWithFormat(NULL, NULL, CFSTR("com.eden.f56.probe.%d"), (int)getpid());
    CFMessagePortRef local = CFMessagePortCreateLocal(NULL, name, messagePortCallback, NULL, NULL);
    printf("msgport.local = %d\n", local != NULL);
    if (local) {
        CFMessagePortRef remote = CFMessagePortCreateRemote(NULL, name);
        printf("msgport.remote = %d\n", remote != NULL);
        if (remote) {
            CFDataRef payload = CFDataCreate(NULL, (const UInt8 *)"ping", 4);
            CFDataRef reply = NULL;
            SInt32 rc = CFMessagePortSendRequest(remote, 7, payload, 1.0, 1.0, kCFRunLoopDefaultMode, &reply);
            printf("msgport.send.rc = %d\n", (int)rc);
            printf("msgport.received = %d\n", messageReceived);
            printf("msgport.echo = %ld\n", (long)(messageEcho ? CFDataGetLength(messageEcho) : -1));
            printData("msgport.reply", reply);
            if (reply) CFRelease(reply);
            CFRelease(payload);
            CFRelease(remote);
        }
        CFMessagePortInvalidate(local);
        printf("msgport.local.valid.after.invalidate = %d\n", CFMessagePortIsValid(local));
        CFRelease(local);
    }
    if (messageEcho) CFRelease(messageEcho);
    CFRelease(name);
}

static void fileDescriptorSection(void) {
    int fds[2];
    int rc = pipe(fds);
    printf("filedesc.pipe = %d\n", rc);
    if (rc != 0) return;
    CFFileDescriptorRef fdref = CFFileDescriptorCreate(NULL, fds[0], true, NULL, NULL);
    printf("filedesc.created = %d\n", fdref != NULL);
    if (fdref) {
        printf("filedesc.native.matches = %d\n", CFFileDescriptorGetNativeDescriptor(fdref) == fds[0]);
        printf("filedesc.valid = %d\n", CFFileDescriptorIsValid(fdref));
        CFFileDescriptorEnableCallBacks(fdref, kCFFileDescriptorReadCallBack);
        CFRunLoopSourceRef src = CFFileDescriptorCreateRunLoopSource(NULL, fdref, 0);
        printf("filedesc.source = %d\n", src != NULL);
        if (src) CFRelease(src);
        CFFileDescriptorInvalidate(fdref);
        printf("filedesc.valid.after.invalidate = %d\n", CFFileDescriptorIsValid(fdref));
        CFRelease(fdref);
    }
    close(fds[0]);
    close(fds[1]);
}

static void uuidErrorSection(void) {
    UInt8 bytes[16] = { 0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff };
    CFUUIDRef uuid = CFUUIDCreateWithBytes(NULL, bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5], bytes[6], bytes[7],
                                          bytes[8], bytes[9], bytes[10], bytes[11], bytes[12], bytes[13], bytes[14], bytes[15]);
    printString("uuid.string", CFUUIDCreateString(NULL, uuid));
    CFUUIDBytes ub = CFUUIDGetUUIDBytes(uuid);
    printf("uuid.bytes = %02x%02x%02x%02x\n", ub.byte0, ub.byte1, ub.byte2, ub.byte3);
    CFUUIDRef back = CFUUIDCreateFromString(NULL, CFSTR("00112233-4455-6677-8899-aabbccddeeff"));
    printf("uuid.roundtrip = %d\n", back && CFEqual(uuid, back));
    if (back) CFRelease(back);
    CFRelease(uuid);
    CFMutableDictionaryRef ui = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(ui, CFSTR("k"), CFSTR("v"));
    CFErrorRef err = CFErrorCreate(NULL, CFSTR("com.eden.f56"), 42, ui);
    printString("error.domain", CFErrorGetDomain(err));
    printf("error.code = %ld\n", (long)CFErrorGetCode(err));
    printString("error.userinfo.k", CFDictionaryGetValue(CFErrorCopyUserInfo(err), CFSTR("k")));
    printf("error.equal = %d\n", CFEqual(err, err));
    CFRelease(err);
    CFRelease(ui);
}


static void unicodeSection(void) {
    CFMutableStringRef m = CFStringCreateMutableCopy(NULL, 0, CFSTR("Crème Brûlée — Ⅻ ﬁ"));
    Boolean ok = CFStringTransform(m, NULL, kCFStringTransformStripDiacritics, false);
    printString("unicode.strip", m);
    printf("unicode.strip.ok = %d\n", ok ? 1 : 0);
    ok = CFStringTransform(m, NULL, kCFStringTransformFullwidthHalfwidth, false);
    printString("unicode.width", m);
    printf("unicode.width.ok = %d\n", ok ? 1 : 0);
    CFMutableStringRef fold = CFStringCreateMutableCopy(NULL, 0, CFSTR("Straße İSTANBUL"));
    CFStringFold(fold, kCFCompareCaseInsensitive | kCFCompareDiacriticInsensitive, NULL);
    printString("unicode.fold", fold);
    CFStringRef composed = CFSTR("e\u0301");
    CFStringRef decomposed = CFSTR("\u00e9");
    printf("unicode.canonical.equal = %d\n", CFStringCompare(composed, decomposed, kCFCompareNonliteral) == kCFCompareEqualTo);
    printf("unicode.literal.equal = %d\n", CFStringCompare(composed, decomposed, 0) == kCFCompareEqualTo);
    UniChar u16[8];
    CFIndex n = 0;
    CFStringGetCharacters(CFSTR("A\u00e9\U0001F600B"), CFRangeMake(0, 4), u16);
    printf("unicode.length = %ld\n", (long)CFStringGetLength(CFSTR("A\u00e9\U0001F600B")));
    for (CFIndex i = 0; i < 4; i++) printf("unicode.unit.%ld = %04x\n", (long)i, u16[i]);
    printf("unicode.range.of.composed = %ld\n", (long)CFStringFind(CFSTR("a\u0301b"), decomposed, kCFCompareNonliteral).location);
    (void)n;
    CFStringTokenizerRef tok = CFStringTokenizerCreate(NULL, CFSTR("one two three"), CFRangeMake(0, 13), kCFStringTokenizerUnitWord, NULL);
    int words = 0;
    while (CFStringTokenizerAdvanceToNextToken(tok) != kCFStringTokenizerTokenNone) words++;
    printf("unicode.tokenizer.words = %d\n", words);
    CFRelease(tok);
    CFRelease(m);
    CFRelease(fold);
}

static void localeFormatterSection(void) {
    CFLocaleRef loc = CFLocaleCreate(NULL, CFSTR("en_US"));
    printString("locale.identifier", CFLocaleGetIdentifier(loc));
    printString("locale.country", CFLocaleGetValue(loc, kCFLocaleCountryCode));
    printString("locale.language", CFLocaleGetValue(loc, kCFLocaleLanguageCode));
    CFLocaleRef posix = CFLocaleCreate(NULL, CFSTR("en_US_POSIX"));
    CFTimeZoneRef gmt = CFTimeZoneCreateWithName(NULL, CFSTR("GMT"), false);
    CFDateFormatterRef df = CFDateFormatterCreate(NULL, posix, kCFDateFormatterNoStyle, kCFDateFormatterNoStyle);
    CFDateFormatterSetFormat(df, CFSTR("yyyy-MM-dd HH:mm:ss"));
    CFDateFormatterSetProperty(df, kCFDateFormatterTimeZone, gmt);
    CFAbsoluteTime at = 611411696.0;
    printString("format.date", CFDateFormatterCreateStringWithAbsoluteTime(NULL, df, at));
    CFDateRef parsed = CFDateFormatterCreateDateFromString(NULL, df, CFSTR("2020-05-17 12:34:56"), NULL);
    printf("format.date.parse = %.1f\n", parsed ? CFDateGetAbsoluteTime(parsed) : -1.0);
    if (parsed) CFRelease(parsed);
    CFNumberFormatterRef nf = CFNumberFormatterCreate(NULL, posix, kCFNumberFormatterDecimalStyle);
    CFStringRef ns = CFNumberFormatterCreateStringWithValue(NULL, nf, kCFNumberDoubleType, &at);
    printString("format.number", ns);
    if (ns) CFRelease(ns);
    double dv = 0;
    CFNumberRef pn = CFNumberFormatterCreateNumberFromString(NULL, nf, CFSTR("1234567.25"), NULL, 0);
    printf("format.number.parse = %d:%.2f\n", pn && CFNumberGetValue(pn, kCFNumberDoubleType, &dv), dv);
    if (pn) CFRelease(pn);
    printString("format.currency", CFNumberFormatterCreateStringWithNumber(NULL, CFNumberFormatterCreate(NULL, posix, kCFNumberFormatterCurrencyStyle), CFNumberCreate(NULL, kCFNumberDoubleType, &dv)));
    CFRelease(nf);
    CFRelease(df);
    CFRelease(posix);
    if (gmt) CFRelease(gmt);
    CFRelease(loc);
}

static void urlResourceSection(void) {
    char dir[] = "/tmp/f56resXXXXXX";
    char *root = mkdtemp(dir);
    if (!root) { printf("urlres.root = 0\n"); return; }
    char path[512];
    snprintf(path, sizeof(path), "%s/file.dat", root);
    FILE *f = fopen(path, "w");
    if (f) { fputs("12345", f); fclose(f); }
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, strlen(path), false);
    CFTypeRef val = NULL;
    Boolean got = CFURLCopyResourcePropertyForKey(url, kCFURLFileSizeKey, &val, NULL);
    long sz = -1;
    if (got && val) CFNumberGetValue(val, kCFNumberLongType, &sz);
    printf("urlres.filesize = %d:%ld\n", got ? 1 : 0, sz);
    if (val) CFRelease(val);
    val = NULL;
    got = CFURLCopyResourcePropertyForKey(url, kCFURLIsDirectoryKey, &val, NULL);
    printf("urlres.isdir = %d:%d\n", got ? 1 : 0, val ? CFBooleanGetValue(val) : -1);
    if (val) CFRelease(val);
    val = NULL;
    got = CFURLCopyResourcePropertyForKey(url, kCFURLNameKey, &val, NULL);
    printf("urlres.name.ok = %d\n", got ? 1 : 0);
    printString("urlres.name", val);
    if (val) CFRelease(val);
    CFDictionaryRef props = CFURLCopyResourcePropertiesForKeys(url, NULL, NULL);
    printf("urlres.props.nonnull = %d\n", props != NULL);
    if (props) {
        CFIndex cnt = CFDictionaryGetCount(props);
        printf("urlres.props.has.size = %d\n", cnt > 0 && CFDictionaryGetValue(props, kCFURLFileSizeKey) != NULL);
        CFRelease(props);
    }
    CFRelease(url);
    unlink(path);
    rmdir(root);
}


static void encodingSection(void) {
    struct { CFStringEncoding e; const char *name; } encs[] = {
        { kCFStringEncodingMacRoman, "MacRoman" },
        { kCFStringEncodingISOLatin1, "ISOLatin1" },
        { kCFStringEncodingWindowsLatin1, "WindowsLatin1" },
        { kCFStringEncodingUTF32, "UTF32" },
        { kCFStringEncodingUTF32LE, "UTF32LE" },
        { kCFStringEncodingUTF16BE, "UTF16BE" },
        { kCFStringEncodingNonLossyASCII, "NonLossyASCII" },
    };
    CFStringRef s = CFSTR("Hello, W\u00f6rld");
    for (size_t i = 0; i < sizeof(encs) / sizeof(encs[0]); i++) {
        UInt8 buf[256];
        CFIndex used = 0, failed = 0;
        Boolean ok = CFStringGetBytes(s, CFRangeMake(0, CFStringGetLength(s)), encs[i].e, 0, false, buf, sizeof(buf), &used);
        CFStringRef back = ok ? CFStringCreateWithBytes(NULL, buf, used, encs[i].e, false) : NULL;
        printf("encoding.%s = %d:%ld:%d\n", encs[i].name, ok ? 1 : 0, (long)used, back && CFEqual(back, s));
        if (back) CFRelease(back);
        (void)failed;
    }
    char mbuf[64];
    Boolean ok = CFStringGetCString(CFSTR("\u00e9"), mbuf, sizeof(mbuf), kCFStringEncodingMacRoman);
    printf("encoding.macroman.eacute = %d:%02x\n", ok ? 1 : 0, ok ? (unsigned char)mbuf[0] : 0);
}


static void xmlSection(void) {
    CFStringRef escaped = CFXMLCreateStringByEscapingEntities(NULL, CFSTR("a<b&c\"d"), NULL);
    printString("xml.escaped", escaped);
    if (escaped) CFRelease(escaped);
    CFStringRef unescaped = CFXMLCreateStringByUnescapingEntities(NULL, CFSTR("a&lt;b&amp;c&quot;d"), NULL);
    printString("xml.unescaped", unescaped);
    if (unescaped) CFRelease(unescaped);
    char path[] = "/tmp/f56xmlXXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) { printf("xml.tmp = 0\n"); return; }
    const char *doc = "<?xml version=\"1.0\"?><root a=\"1\" b=\"two\"><child>text</child><empty/></root>";
    write(fd, doc, strlen(doc));
    close(fd);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, strlen(path), false);
    CFXMLTreeRef tree = CFXMLTreeCreateWithDataFromURL(NULL, url, kCFXMLParserSkipWhitespace, 0);
    printf("xml.tree.nonnull = %d\n", tree != NULL);
    if (tree) {
        CFXMLNodeRef node = CFXMLTreeGetNode(tree);
        printf("xml.node.type = %ld\n", (long)CFXMLNodeGetTypeCode(node));
        printString("xml.node.name", CFXMLNodeGetString(node));
        CFIndex children = CFTreeGetChildCount(tree);
        printf("xml.child.count = %ld\n", (long)children);
        for (CFIndex i = 0; i < children; i++) {
            CFXMLTreeRef child = CFTreeGetChildAtIndex(tree, i);
            CFXMLNodeRef n = CFXMLTreeGetNode(child);
            printf("xml.child.%ld.type = %ld\n", (long)i, (long)CFXMLNodeGetTypeCode(n));
            printString("xml.child.name", CFXMLNodeGetString(n));
            if (CFXMLNodeGetTypeCode(n) == kCFXMLNodeTypeElement) {
                CFXMLElementInfo *info = (CFXMLElementInfo *)CFXMLNodeGetInfoPtr(n);
                printf("xml.child.attrs = %ld\n", (long)(info->attributes ? CFDictionaryGetCount(info->attributes) : -1));
                if (info->attributes) printString("xml.child.attr.a", CFDictionaryGetValue(info->attributes, CFSTR("a")));
            }
            if (CFXMLNodeGetTypeCode(n) == kCFXMLNodeTypeText) {
                printString("xml.child.text", CFXMLNodeGetString(n));
            }
            CFIndex grand = CFTreeGetChildCount(child);
            for (CFIndex j = 0; j < grand; j++) {
                CFXMLNodeRef gn = CFXMLTreeGetNode(CFTreeGetChildAtIndex(child, j));
                printf("xml.grand.%ld.%ld.type = %ld\n", (long)i, (long)j, (long)CFXMLNodeGetTypeCode(gn));
                if (CFXMLNodeGetTypeCode(gn) == kCFXMLNodeTypeText) printString("xml.grand.text", CFXMLNodeGetString(gn));
            }
        }
        CFDataRef data = CFXMLTreeCreateXMLData(NULL, tree);
        printf("xml.serialize.bytes = %ld\n", (long)(data ? CFDataGetLength(data) : -1));
        if (data) CFRelease(data);
        CFRelease(tree);
    }
    if (url) CFRelease(url);
    unlink(path);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    plistSection();
    stringSection();
    numberSection();
    collectionSection();
    dateSection();
    characterSetSection();
    bundleSection();
    fileDescriptorSection();
    uuidErrorSection();
    unicodeSection();
    localeFormatterSection();
    urlResourceSection();
    encodingSection();
    xmlSection();
    printf("F56-DATA-DONE\n");
    return 0;
}
