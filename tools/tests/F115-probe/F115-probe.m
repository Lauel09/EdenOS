// SPDX-License-Identifier: MPL-2.0
// F115 probe: CoreFoundation breadth differential (host golden vs Eden CF).
// Stable sections only: Eden CF code paths, no addresses, no random data, no
// system timezone/locale, no ICU-data-dependent results, no daemons.
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>

static void prStr(const char *tag, CFStringRef s) {
    if (!s) { printf("%s NULL\n", tag); return; }
    char b[512] = {0};
    Boolean ok = CFStringGetCString(s, b, sizeof(b), kCFStringEncodingUTF8);
    printf("%s ok=%d [%s]\n", tag, ok, ok ? b : "?");
}
static CFStringRef mk(const char *s) { return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8); }

/* ---------- A. CFString ---------- */
static void stringSection(void) {
    printf("== string\n");
    CFStringRef s = CFSTR("Hello World hello");
    printf("len=%ld\n", (long)CFStringGetLength(s));
    CFRange r = CFStringFind(s, CFSTR("hello"), 0);
    printf("find.exact=%ld,%ld\n", (long)r.location, (long)r.length);
    r = CFStringFind(s, CFSTR("hello"), kCFCompareCaseInsensitive);
    printf("find.ci=%ld,%ld\n", (long)r.location, (long)r.length);
    r = CFStringFind(s, CFSTR("hello"), kCFCompareBackwards | kCFCompareCaseInsensitive);
    printf("find.back=%ld,%ld\n", (long)r.location, (long)r.length);
    r = CFStringFind(s, CFSTR("Hello"), kCFCompareAnchored);
    printf("find.anch=%ld,%ld\n", (long)r.location, (long)r.length);
    printf("find.opt=%ld\n", (long)CFStringFindWithOptions(s, CFSTR("o"), CFRangeMake(5, 10), 0, &r));
    printf("cmp.ci=%ld cs=%ld num=%ld\n", (long)CFStringCompare(CFSTR("a10"), CFSTR("A2"), kCFCompareCaseInsensitive),
        (long)CFStringCompare(CFSTR("a"), CFSTR("A"), 0), (long)CFStringCompare(CFSTR("a10"), CFSTR("a2"), kCFCompareNumerically));
    printf("prefix=%d suffix=%d\n", (int)CFStringHasPrefix(s, CFSTR("Hello")), (int)CFStringHasSuffix(s, CFSTR("hello")));
    printf("charAt=%u first=%u last=%u\n", (unsigned)CFStringGetCharacterAtIndex(s, 4),
        (unsigned)CFStringGetCharacterAtIndex(s, 0), (unsigned)CFStringGetCharacterAtIndex(s, CFStringGetLength(s) - 1));

    prStr("upper", CFStringCreateWithCString(NULL, "Stra\xc3\x9f" "e", kCFStringEncodingUTF8));
    CFMutableStringRef m = CFStringCreateMutableCopy(NULL, 0, CFSTR("Stra\xc3\x9f" "e"));
    CFStringUppercase(m, NULL); prStr("m.upper", m);
    CFStringLowercase(m, NULL); prStr("m.lower", m);
    CFStringCapitalize(m, NULL); prStr("m.capitalize", m);

    CFMutableStringRef e = CFStringCreateMutable(NULL, 0);
    CFStringAppend(e, CFSTR("abc"));
    CFStringInsert(e, 1, CFSTR("XY"));
    CFStringReplace(e, CFRangeMake(0, 2), CFSTR("Q"));
    CFStringDelete(e, CFRangeMake(1, 2));
    prStr("edit", e);
    printf("range.of=%d\n", (int)CFStringFindCharacterFromSet(e, CFCharacterSetGetPredefined(kCFCharacterSetUppercaseLetter), CFRangeMake(0, CFStringGetLength(e)), 0, NULL));

    CFStringRef big = mk("abcdefghij");
    Boolean found = CFStringFindWithOptions(big, CFSTR("def"), CFRangeMake(2, 6), 0, &r);
    printf("find.range=%d %ld,%ld\n", (int)found, (long)r.location, (long)r.length);
    CFRelease(big);

    /* builtin encodings only (no ICU converter set) */
    struct { const char *tag; const UInt8 *b; CFIndex n; CFStringEncoding enc; } cases[] = {
        { "utf8.ascii", (const UInt8 *)"hello", 5, kCFStringEncodingUTF8 },
        { "utf8.2byte", (const UInt8 *)"caf\xc3\xa9", 5, kCFStringEncodingUTF8 },
        { "utf8.4byte", (const UInt8 *)"a\xf0\x9f\x98\x80z", 6, kCFStringEncodingUTF8 },
        { "utf8.bad", (const UInt8 *)"a\xffz", 3, kCFStringEncodingUTF8 },
        { "utf16be.odd", (const UInt8 *)"\x00a\x00", 3, kCFStringEncodingUTF16BE },
        { "macroman", (const UInt8 *)"\x8e\xa5", 2, kCFStringEncodingMacRoman },
        { "latin1", (const UInt8 *)"\xe9\xff", 2, kCFStringEncodingISOLatin1 },
        { "empty", (const UInt8 *)"", 0, kCFStringEncodingUTF8 },
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        CFStringRef cs = CFStringCreateWithBytes(NULL, cases[i].b, cases[i].n, cases[i].enc, false);
        prStr(cases[i].tag, cs);
        if (cs) {
            UInt8 out[64] = {0}; CFIndex used = 0;
            CFIndex got = CFStringGetBytes(cs, CFRangeMake(0, CFStringGetLength(cs)), kCFStringEncodingUTF8, '?', false, out, sizeof(out), &used);
            printf("%s getbytes got=%ld used=%ld [%s]\n", cases[i].tag, (long)got, (long)used, (const char *)out);
            CFRelease(cs);
        }
    }
    CFStringRef fs = mk("/tmp/a b");
    printf("fsrep=%d\n", (int)CFStringGetFileSystemRepresentation(fs, (char[64]){0}, 64));
    prStr("extrep", fs);
}

/* ---------- B. CFURL ---------- */
static void dumpURL(const char *tag, CFURLRef u) {
    if (!u) { printf("%s NULL\n", tag); return; }
    CFStringRef s = CFURLGetString(u);
    char buf[512] = {0};
    if (s) CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("%s [%s]", tag, buf);
    CFStringRef parts[6] = { CFURLCopyScheme(u), CFURLCopyHostName(u), CFURLCopyPath(u),
        CFURLCopyQueryString(u, NULL), CFURLCopyFragment(u, NULL), CFURLCopyResourceSpecifier(u) };
    const char *labels[6] = { "scheme", "host", "path", "query", "frag", "res" };
    for (int i = 0; i < 6; i++) {
        char b2[256] = "(null)";
        if (parts[i]) { CFStringGetCString(parts[i], b2, sizeof(b2), kCFStringEncodingUTF8); CFRelease(parts[i]); }
        printf(" %s=[%s]", labels[i], b2);
    }
    printf(" dir=%d\n", (int)CFURLHasDirectoryPath(u));
}
static void urlSection(void) {
    printf("== url\n");
    const char *strs[] = {
        "https://user:pw@example.com:8080/a/b/../c?q=1&r=hello%20world#frag",
        "http://[2001:db8::1]:81/x", "file:///tmp/a%20b.txt", "/just/a/path", "relative/path",
        "?query-only", "#frag-only", "", "ht tp://bad url", "http://exa mple.com/",
        "http://example.com/%zz", "http://example.com/%41", "mailto:a@b.c",
        "data:text/plain;base64,SGVsbG8=", "http://example.com", "http://example.com/",
        "file:/tmp/x", "file://localhost/tmp/x", "//host/path",
    };
    for (unsigned i = 0; i < sizeof(strs) / sizeof(strs[0]); i++) {
        CFStringRef s = CFStringCreateWithCString(NULL, strs[i], kCFStringEncodingUTF8);
        CFURLRef u = CFURLCreateWithString(NULL, s, NULL);
        char tag[32]; snprintf(tag, sizeof(tag), "u%02u", i);
        dumpURL(tag, u);
        if (u) CFRelease(u);
        CFRelease(s);
    }
    CFURLRef base = CFURLCreateWithString(NULL, CFSTR("http://example.com/a/b/c?q=1#frag"), NULL);
    CFURLRef app = CFURLCreateCopyAppendingPathComponent(NULL, base, CFSTR("d e"), false);
    dumpURL("append", app);
    CFURLRef del = CFURLCreateCopyDeletingLastPathComponent(NULL, base);
    dumpURL("delLast", del);
    CFURLRef ext = CFURLCreateCopyAppendingPathExtension(NULL, base, CFSTR("txt"));
    dumpURL("appendExt", ext);
    CFURLRef fromPath = CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp/x y"), kCFURLPOSIXPathStyle, true);
    dumpURL("frompath", fromPath);
    UInt8 fsbuf[256];
    Boolean fsok = CFURLGetFileSystemRepresentation(fromPath, true, fsbuf, sizeof(fsbuf));
    printf("fsrep=%d [%s]\n", (int)fsok, fsbuf);
    CFURLRef back = CFURLCreateFromFileSystemRepresentation(NULL, fsbuf, strlen((char *)fsbuf), false);
    dumpURL("fromfs", back);
    CFURLRef absURL = CFURLCreateAbsoluteURLWithBytes(NULL, (const UInt8 *)"sub/dir", 7, kCFStringEncodingUTF8, base, false);
    dumpURL("absolute", absURL);
}

/* ---------- C. CFRunLoop ---------- */
static char obsOrder[256];
static int timerFires, srcFires, blockFires;
static void obsCB(CFRunLoopObserverRef o, CFRunLoopActivity act, void *info) {
    char tag[16];
    snprintf(tag, sizeof(tag), "%s%c", (const char *)info, act == kCFRunLoopEntry ? 'E' :
        act == kCFRunLoopBeforeTimers ? 'T' : act == kCFRunLoopBeforeSources ? 'S' :
        act == kCFRunLoopBeforeWaiting ? 'W' : act == kCFRunLoopAfterWaiting ? 'A' :
        act == kCFRunLoopExit ? 'X' : '?');
    strncat(obsOrder, tag, sizeof(obsOrder) - strlen(obsOrder) - 1);
}
static void timerCB(CFRunLoopTimerRef t, void *info) { timerFires++; }
static void srcPerform(void *info) { srcFires++; }
static void runloopSection(void) {
    printf("== runloop\n");
    CFRunLoopRef rl = CFRunLoopGetCurrent();
    printf("same=%d mainEq=%d\n", rl == CFRunLoopGetCurrent(), rl == CFRunLoopGetMain());
    SInt32 rc = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, false);
    printf("emptyRun rc=%d finished=%d\n", (int)rc, rc == kCFRunLoopRunFinished);

    CFRunLoopObserverContext octx = { 0, (void *)"A", NULL, NULL, NULL };
    CFRunLoopObserverRef o1 = CFRunLoopObserverCreate(NULL, kCFRunLoopAllActivities, false, 0, obsCB, &octx);
    CFRunLoopObserverContext octx2 = { 0, (void *)"B", NULL, NULL, NULL };
    CFRunLoopObserverRef o2 = CFRunLoopObserverCreate(NULL, kCFRunLoopAllActivities, false, 0, obsCB, &octx2);
    CFRunLoopAddObserver(rl, o1, kCFRunLoopDefaultMode);
    CFRunLoopAddObserver(rl, o2, kCFRunLoopDefaultMode);
    printf("obs contains=%d %d\n", CFRunLoopContainsObserver(rl, o1, kCFRunLoopDefaultMode), CFRunLoopContainsObserver(rl, o2, kCFRunLoopDefaultMode));
    CFRunLoopTimerContext tctx = { 0, NULL, NULL, NULL, NULL };
    CFRunLoopTimerRef t1 = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + 0.01, 0, 0, 0, timerCB, &tctx);
    CFRunLoopAddTimer(rl, t1, kCFRunLoopDefaultMode);
    printf("timer contains=%d valid=%d interval=%g\n", CFRunLoopContainsTimer(rl, t1, kCFRunLoopDefaultMode),
        CFRunLoopTimerIsValid(t1), (double)CFRunLoopTimerGetInterval(t1));
    rc = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.06, false);
    printf("run1 rc=%d timedout=%d order=[%s] fires=%d\n", (int)rc, rc == kCFRunLoopRunTimedOut, obsOrder, timerFires);
    CFRunLoopRemoveObserver(rl, o1, kCFRunLoopDefaultMode);
    CFRunLoopRemoveObserver(rl, o2, kCFRunLoopDefaultMode);
    CFRunLoopRemoveTimer(rl, t1, kCFRunLoopDefaultMode);
    printf("afterRemove obs=%d timer=%d\n", CFRunLoopContainsObserver(rl, o1, kCFRunLoopDefaultMode), CFRunLoopContainsTimer(rl, t1, kCFRunLoopDefaultMode));

    timerFires = 0;
    CFRunLoopTimerRef t2 = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent(), 0.02, 0, 0, timerCB, &tctx);
    CFRunLoopAddTimer(rl, t2, kCFRunLoopDefaultMode);
    rc = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    printf("repeat rc=%d repeated=%d\n", (int)rc, timerFires >= 2);
    CFRunLoopRemoveTimer(rl, t2, kCFRunLoopDefaultMode);

    CFRunLoopSourceContext ctx = { 0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, srcPerform };
    CFRunLoopSourceRef src = CFRunLoopSourceCreate(NULL, 0, &ctx);
    CFRunLoopAddSource(rl, src, kCFRunLoopDefaultMode);
    printf("src contains=%d valid=%d\n", CFRunLoopContainsSource(rl, src, kCFRunLoopDefaultMode), CFRunLoopSourceIsValid(src));
    CFRunLoopSourceSignal(src);
    rc = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.06, false);
    printf("srcRun rc=%d handled=%d fires=%d\n", (int)rc, rc == kCFRunLoopRunHandledSource, srcFires);
    CFRunLoopSourceSignal(src);
    CFRunLoopSourceSignal(src);
    rc = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.06, false);
    printf("srcRun2 rc=%d fires=%d\n", (int)rc, srcFires);
    CFRunLoopRemoveSource(rl, src, kCFRunLoopDefaultMode);

    blockFires = 0; timerFires = 0; srcFires = 0;
    CFRunLoopTimerRef t3 = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent(), 0, 0, 0, timerCB, &tctx);
    CFRunLoopAddTimer(rl, t3, kCFRunLoopDefaultMode);
    CFRunLoopPerformBlock(rl, kCFRunLoopDefaultMode, ^{ blockFires++; });
    rc = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.06, false);
    printf("perform rc=%d blocks=%d fires=%d\n", (int)rc, blockFires, timerFires);
    CFRunLoopRemoveTimer(rl, t3, kCFRunLoopDefaultMode);

    CFRunLoopTimerRef t4 = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent(), 0, 0, 0, timerCB, &tctx);
    CFRunLoopAddTimer(rl, t4, kCFRunLoopDefaultMode);
    CFRunLoopStop(rl);
    rc = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.06, false);
    printf("prestop rc=%d stopped=%d\n", (int)rc, rc == kCFRunLoopRunStopped);
    CFRunLoopRemoveTimer(rl, t4, kCFRunLoopDefaultMode);
    CFStringRef custom = CFSTR("F115Mode");
    CFRunLoopAddCommonMode(rl, custom);
    printf("common=%d\n", CFRunLoopCopyAllModes(rl) != NULL);
    CFRunLoopWakeUp(rl);
    rc = CFRunLoopRunInMode(custom, 0.02, false);
    printf("custom rc=%d\n", (int)rc);
}

/* ---------- D. CFNotificationCenter (local only) ---------- */
static int localCounts[4];
static char localLast[128];
static long localInfo;
static void localCB(CFNotificationCenterRef c, void *observer, CFNotificationName name,
                    const void *object, CFDictionaryRef userInfo) {
    int i = (int)(intptr_t)observer;
    localCounts[i]++;
    localLast[0] = 0;
    if (name) CFStringGetCString(name, localLast, sizeof(localLast), kCFStringEncodingUTF8);
    localInfo = userInfo ? (long)CFDictionaryGetCount(userInfo) : -1;
}
static void notificationSection(void) {
    printf("== notification\n");
    CFNotificationCenterRef local = CFNotificationCenterGetLocalCenter();
    printf("local nonnull=%d same=%d\n", local != NULL, local == CFNotificationCenterGetLocalCenter());
    CFStringRef n1 = CFSTR("f115.n1"), n2 = CFSTR("f115.n2"), obj = CFSTR("obj");
    CFStringRef key = CFSTR("k"), val = CFSTR("v");
    CFDictionaryRef info = CFDictionaryCreate(NULL, (const void **)&key, (const void **)&val, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNotificationCenterAddObserver(local, (void *)1, localCB, n1, obj, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(local, (void *)2, localCB, n1, NULL, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(local, (void *)3, localCB, NULL, NULL, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterPostNotification(local, n1, obj, info, true);
    printf("post1 c1=%d c2=%d c3=%d last=%s info=%ld\n", localCounts[1], localCounts[2], localCounts[3], localLast, localInfo);
    CFNotificationCenterPostNotification(local, n1, NULL, NULL, true);
    printf("post2 c1=%d c2=%d c3=%d info=%ld\n", localCounts[1], localCounts[2], localCounts[3], localInfo);
    CFNotificationCenterPostNotification(local, n2, obj, NULL, true);
    printf("post3 c1=%d c2=%d c3=%d\n", localCounts[1], localCounts[2], localCounts[3]);
    CFNotificationCenterRemoveObserver(local, (void *)2, n1, NULL);
    CFNotificationCenterPostNotification(local, n1, NULL, NULL, true);
    printf("post4 c1=%d c2=%d c3=%d\n", localCounts[1], localCounts[2], localCounts[3]);
    CFNotificationCenterRemoveEveryObserver(local, (void *)3);
    CFNotificationCenterPostNotification(local, n1, NULL, NULL, true);
    printf("post5 c1=%d c3=%d\n", localCounts[1], localCounts[3]);
    CFNotificationCenterRemoveEveryObserver(local, (void *)1);
    CFRelease(info);
}

/* ---------- F. CFPropertyList ---------- */
static void describeValue(const char *tag, CFTypeRef v) {
    if (!v) { printf("%s NULL\n", tag); return; }
    printf("%s type=%lu\n", tag, (unsigned long)CFGetTypeID(v));
}
static void parseCase(const char *tag, const char *xml, CFIndex n) {
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)xml, n);
    CFStringRef errStr = NULL;
    CFPropertyListRef pl = CFPropertyListCreateFromXMLData(NULL, data, kCFPropertyListImmutable, &errStr);
    printf("%s parsed=%d", tag, pl != NULL);
    if (errStr) {
        char eb[256] = {0};
        CFStringGetCString(errStr, eb, sizeof(eb), kCFStringEncodingUTF8);
        printf(" err=[%s]", eb);
        CFRelease(errStr);
    }
    printf("\n");
    if (pl) { describeValue(tag, pl); CFRelease(pl); }
    CFRelease(data);
}
static void plistSection(void) {
    printf("== plist\n");
    const char *good = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">"
        "<plist version=\"1.0\"><dict><key>s</key><string>h&amp;i</string>"
        "<key>i</key><integer>-42</integer><key>r</key><real>1.5</real>"
        "<key>t</key><true/><key>f</key><false/><key>d</key><data>aGVsbG8=</data>"
        "<key>a</key><array><string>x</string><integer>1</integer></array>"
        "<key>date</key><date>2001-01-01T00:00:00Z</date></dict></plist>";
    parseCase("good", good, strlen(good));
    const char *noDoctype = "<plist><string>hi</string></plist>";
    parseCase("nodtd", noDoctype, strlen(noDoctype));
    const char *bare = "<dict><key>k</key><string>v</string></dict>";
    parseCase("bare", bare, strlen(bare));
    parseCase("emptyplist", "<plist></plist>", strlen("<plist></plist>"));
    parseCase("badxml", "<plist>", 7);
    const char *badValue = "<plist><dict><key>k</key><bogus/></dict></plist>";
    parseCase("badvalue", badValue, strlen(badValue));
    const char *trailing = "<plist><string>hi</string></plist>junk";
    parseCase("trailing", trailing, strlen(trailing));
    const char *cdata = "<plist><string><![CDATA[a<b]]></string></plist>";
    parseCase("cdata", cdata, strlen(cdata));
    const char *comment = "<plist><!-- c --><string>v</string></plist>";
    parseCase("comment", comment, strlen(comment));
    parseCase("inline-empty", "<!DOCTYPE plist []><plist><string>hi</string></plist>", strlen("<!DOCTYPE plist []><plist><string>hi</string></plist>"));
    parseCase("inline-ent", "<!DOCTYPE plist [<!ENTITY x \"val\">]><plist><string>hi</string></plist>", strlen("<!DOCTYPE plist [<!ENTITY x \"val\">]><plist><string>hi</string></plist>"));
    parseCase("public-inline", "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\" [<!ENTITY x \"val\">]><plist><string>hi</string></plist>", strlen("<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\" [<!ENTITY x \"val\">]><plist><string>hi</string></plist>"));
    parseCase("public-only", "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\"><plist><string>hi</string></plist>", strlen("<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\"><plist><string>hi</string></plist>"));
    parseCase("bare-doctype", "<!DOCTYPE plist><plist><string>hi</string></plist>", strlen("<!DOCTYPE plist><plist><string>hi</string></plist>"));
    parseCase("bad-entity", "<plist><string>&nope;</string></plist>", strlen("<plist><string>&nope;</string></plist>"));
    parseCase("amp", "<plist><string>a&amp;b</string></plist>", strlen("<plist><string>a&amp;b</string></plist>"));
    const char *oldstyle = "{ key = value; arr = (a, b, 3); }";
    parseCase("oldstyle", oldstyle, strlen(oldstyle));
    parseCase("garbage", "\x01\x02 not a plist", 15);
    parseCase("emptydata", "", 0);

    /* XML output is byte-pinned on the host; binary output is pinned semantically
       only (object table order is Apple-internal). */
    CFDataRef gd = CFDataCreate(NULL, (const UInt8 *)good, strlen(good));
    CFStringRef err = NULL;
    CFPropertyListRef pl = CFPropertyListCreateFromXMLData(NULL, gd, kCFPropertyListImmutable, &err);
    if (pl) {
        CFDataRef xml = CFPropertyListCreateData(NULL, pl, kCFPropertyListXMLFormat_v1_0, 0, NULL);
        const UInt8 *bp = CFDataGetBytePtr(xml);
        unsigned long h = 5381;
        for (CFIndex i = 0; i < CFDataGetLength(xml); i++) h = ((h << 5) + h) + bp[i];
        printf("xmlout len=%ld hash=%lx\n", (long)CFDataGetLength(xml), h);
        CFPropertyListRef rt = CFPropertyListCreateWithData(NULL, xml, kCFPropertyListImmutable, NULL, NULL);
        printf("xmlroundtrip eq=%d\n", rt ? (int)CFEqual(pl, rt) : 0);
        if (rt) CFRelease(rt);
        CFRelease(xml);
        CFDataRef bin = CFPropertyListCreateData(NULL, pl, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
        const UInt8 *bb = CFDataGetBytePtr(bin);
        unsigned long bh = 5381;
        for (CFIndex i = 0; i < CFDataGetLength(bin); i++) bh = ((bh << 5) + bh) + bb[i];
        printf("binout len=%ld roundtrip=%d\n", (long)CFDataGetLength(bin),
            (int)(CFPropertyListCreateWithData(NULL, bin, kCFPropertyListImmutable, NULL, NULL) != NULL));
        (void)bh;
        CFPropertyListRef reparsed = CFPropertyListCreateWithData(NULL, bin, kCFPropertyListImmutable, NULL, NULL);
        printf("binroundtrip eq=%d\n", reparsed ? (int)CFEqual(pl, reparsed) : 0);
        if (reparsed) CFRelease(reparsed);
        CFRelease(bin);
        CFRelease(pl);
    }
    if (err) CFRelease(err);
    CFRelease(gd);

    /* binary input generated by the host from the same graph: hex embedded */
    static const UInt8 hostbin[] = {
        0x62,0x70,0x6c,0x69,0x73,0x74,0x30,0x30,0xd6,0x01,0x02,0x03,0x04,0x05,0x06,0x07,
        0x08,0x09,0x0a,0x0b,0x0e,0x51,0x72,0x51,0x69,0x51,0x66,0x51,0x73,0x51,0x61,0x51,
        0x74,0x23,0x3f,0xf8,0x00,0x00,0x00,0x00,0x00,0x00,0x13,0xff,0xff,0xff,0xff,0xff,
        0xff,0xff,0xd6,0x08,0x53,0x68,0x26,0x69,0xa2,0x0c,0x0d,0x51,0x78,0x10,0x01,0x09,
        0x08,0x15,0x17,0x19,0x1b,0x1d,0x1f,0x21,0x2a,0x33,0x34,0x38,0x3b,0x3d,0x3f,0x00,
        0x00,0x00,0x00,0x00,0x00,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0f,0x00,
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    };
    CFDataRef hb = CFDataCreate(NULL, hostbin, sizeof(hostbin));
    CFErrorRef berr = NULL;
    CFPropertyListRef bp = CFPropertyListCreateWithData(NULL, hb, kCFPropertyListImmutable, NULL, &berr);
    printf("hostbin parsed=%d type=%lu", bp != NULL, bp ? (unsigned long)CFGetTypeID(bp) : 0);
    if (berr) { printf(" err.code=%ld", (long)CFErrorGetCode(berr)); CFRelease(berr); }
    printf("\n");
    if (bp) {
        CFStringRef sd = CFCopyDescription(CFDictionaryGetValue(bp, CFSTR("s")));
        prStr("hostbin.s", sd);
        if (sd) CFRelease(sd);
        CFRelease(bp);
    }
    CFRelease(hb);
    parseCase("tinybin", "\x62plist", 6);
}

/* ---------- G. CFString formatting ---------- */
static void f(const char *tag, CFStringRef fmt, ...) {
    va_list ap; va_start(ap, fmt);
    CFStringRef s = CFStringCreateWithFormatAndArguments(NULL, NULL, fmt, ap);
    va_end(ap);
    char b[512] = {0}; Boolean ok = s ? CFStringGetCString(s, b, sizeof(b), kCFStringEncodingUTF8) : false;
    printf("%s ok=%d [%s]\n", tag, ok, ok ? b : "?");
    if (s) CFRelease(s);
}
static void formatSection(void) {
    printf("== format\n");
    f("d", CFSTR("%d"), -42);
    f("ld", CFSTR("%ld"), (long)-9876543210L);
    f("u", CFSTR("%u"), 3000000000u);
    f("x", CFSTR("%x"), 0xDEADBEEF);
    f("X", CFSTR("%#X"), 0xBEEF);
    f("o", CFSTR("%o"), 0755);
    f("f", CFSTR("%f"), 3.14159265);
    f("g", CFSTR("%g"), 0.000123456);
    f("e", CFSTR("%e"), 12345.6789);
    f("pct", CFSTR("100%%"));
    f("c", CFSTR("%c"), 'A');
    f("C", CFSTR("%C"), (UniChar)0x00E9);
    f("s", CFSTR("%s"), "cstr");
    f("width", CFSTR("[%10d][%-10d][%010d]"), 42, 42, 42);
    f("prec", CFSTR("[%.2f][%.5s][%.3d]"), 3.14159, "abcdef", 7);
    f("star", CFSTR("[%*d][%.*f]"), 6, 42, 2, 3.14159);
    f("obj", CFSTR("%@"), CFSTR("str"));
    f("objnum", CFSTR("%@"), CFNumberCreate(NULL, kCFNumberIntType, &(int){7}));
    f("longstr", CFSTR("%@ %@ %@"), CFSTR("a"), CFSTR("b"), CFSTR("c"));
    CFMutableStringRef ms = CFStringCreateMutable(NULL, 0);
    CFStringAppendFormat(ms, NULL, CFSTR("x=%d y=%@ z=%.1f"), 5, CFSTR("five"), 5.55);
    char b[256]; CFStringGetCString(ms, b, sizeof(b), kCFStringEncodingUTF8);
    printf("append ok [%s]\n", b);
}

/* ---------- H. Collections ---------- */
static void collectionSection(void) {
    printf("== collections\n");
    const void *vals[] = { CFSTR("a"), CFSTR("b"), CFSTR("a") };
    CFBagRef bag = CFBagCreate(NULL, vals, 3, &kCFTypeBagCallBacks);
    CFMutableBagRef mbag = CFBagCreateMutableCopy(NULL, 0, bag);
    CFBagAddValue(mbag, CFSTR("c"));
    CFBagRemoveValue(mbag, CFSTR("a"));
    printf("bag count=%ld containsA=%d containsC=%d\n", (long)CFBagGetCount(bag),
        (int)CFBagContainsValue(bag, CFSTR("a")), (int)CFBagContainsValue(bag, CFSTR("c")));
    printf("bag.m count=%ld countA=%ld\n", (long)CFBagGetCount(mbag), (long)CFBagGetCountOfValue(mbag, CFSTR("a")));

    CFBinaryHeapRef h = CFBinaryHeapCreate(NULL, 0, &kCFStringBinaryHeapCallBacks, NULL);
    CFBinaryHeapAddValue(h, CFSTR("b"));
    CFBinaryHeapAddValue(h, CFSTR("a"));
    CFBinaryHeapAddValue(h, CFSTR("c"));
    printf("heap count=%ld min=", (long)CFBinaryHeapGetCount(h));
    prStr("", CFBinaryHeapGetMinimum(h));
    CFBinaryHeapRemoveMinimumValue(h);
    printf("heap after=%ld min=", (long)CFBinaryHeapGetCount(h));
    prStr("", CFBinaryHeapGetMinimum(h));
    CFRelease(h);

    CFTreeContext ctx = { 0, CFSTR("root"), CFRetain, CFRelease, NULL };
    CFTreeRef t = CFTreeCreate(NULL, &ctx);
    CFTreeContext c2 = { 0, CFSTR("child1"), CFRetain, CFRelease, NULL };
    CFTreeRef ch1 = CFTreeCreate(NULL, &c2);
    CFTreeAppendChild(t, ch1);
    c2.info = CFSTR("child2");
    CFTreeRef ch2 = CFTreeCreate(NULL, &c2);
    CFTreePrependChild(t, ch2);
    CFTreeContext got1 = { 0 }, got2 = { 0 };
    printf("tree children=%ld first=", (long)CFTreeGetChildCount(t));
    CFTreeGetContext(CFTreeGetFirstChild(t), &got1);
    prStr("", (CFStringRef)got1.info);
    CFTreeGetContext(t, &got2);
    prStr("tree.root", (CFStringRef)got2.info);
    printf("tree.parent=%d\n", CFTreeGetParent(ch1) == t);
    CFRelease(ch1); CFRelease(ch2); CFRelease(t);

    UInt8 bytes[] = { 0xA5, 0x0F };
    CFBitVectorRef bv = CFBitVectorCreate(NULL, bytes, 16);
    printf("bv count=%ld bit0=%u bit1=%u bit8=%u\n", (long)CFBitVectorGetCount(bv),
        CFBitVectorGetBitAtIndex(bv, 0), CFBitVectorGetBitAtIndex(bv, 1), CFBitVectorGetBitAtIndex(bv, 8));
    printf("bv first1=%ld last0=%ld\n", (long)CFBitVectorGetFirstIndexOfBit(bv, CFRangeMake(0, 16), 1),
        (long)CFBitVectorGetLastIndexOfBit(bv, CFRangeMake(0, 16), 0));
    CFMutableBitVectorRef mbv = CFBitVectorCreateMutableCopy(NULL, 0, bv);
    CFBitVectorSetBitAtIndex(mbv, 0, 0);
    CFBitVectorFlipBits(mbv, CFRangeMake(0, 4));
    printf("bv.m bit0=%u bit1=%u\n", CFBitVectorGetBitAtIndex(mbv, 0), CFBitVectorGetBitAtIndex(mbv, 1));
    CFRelease(mbv); CFRelease(bv);

    CFMutableAttributedStringRef as = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(as, CFRangeMake(0, 0), CFSTR("hello attr"));
    CFStringRef key = CFSTR("k"), val = CFSTR("v");
    int iv = 7;
    CFNumberRef nv = CFNumberCreate(NULL, kCFNumberIntType, &iv);
    CFAttributedStringSetAttribute(as, CFRangeMake(1, 3), key, val);
    CFAttributedStringSetAttribute(as, CFRangeMake(0, 1), CFSTR("n"), nv);
    printf("attr len=%ld\n", (long)CFAttributedStringGetLength(as));
    CFTypeRef got = CFAttributedStringGetAttribute(as, 2, key, NULL);
    prStr("attr.got", got);
    CFRange eff = { 0, 0 };
    CFAttributedStringGetAttributeAndLongestEffectiveRange(as, 2, key, CFRangeMake(0, 11), &eff);
    printf("attr.eff=%ld-%ld\n", (long)eff.location, (long)eff.length);
    CFRelease(nv);

    UInt8 db[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    CFMutableDataRef d = CFDataCreateMutable(NULL, 0);
    CFDataAppendBytes(d, db, 4);
    CFDataAppendBytes(d, db + 4, 4);
    CFDataSetLength(d, 6);
    printf("data len=%ld\n", (long)CFDataGetLength(d));
    CFDataDeleteBytes(d, CFRangeMake(1, 2));
    UInt8 out[8] = {0};
    CFDataGetBytes(d, CFRangeMake(0, 4), out);
    printf("data after=%d %d %d %d len=%ld\n", out[0], out[1], out[2], out[3], (long)CFDataGetLength(d));
    CFDataIncreaseLength(d, 2);
    printf("data inc=%ld\n", (long)CFDataGetLength(d));
    CFDataRef needle = CFDataCreate(NULL, (const UInt8 *)"\x04\x05", 2);
    CFRange fnd = CFDataFind(d, needle, CFRangeMake(0, CFDataGetLength(d)), 0);
    printf("data find=%ld\n", (long)fnd.location);
    CFRelease(needle); CFRelease(d);

    CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (int i = 0; i < 10; i++) CFArrayAppendValue(a, CFSTR("x"));
    CFArrayInsertValueAtIndex(a, 0, CFSTR("first"));
    const void *repl[] = { CFSTR("r1"), CFSTR("r2") };
    CFArrayReplaceValues(a, CFRangeMake(2, 3), repl, 2);
    CFArraySortValues(a, CFRangeMake(1, CFArrayGetCount(a) - 1), (CFComparatorFunction)CFStringCompare, NULL);
    printf("arr count=%ld first=", (long)CFArrayGetCount(a)); prStr("", CFArrayGetValueAtIndex(a, 0));
    prStr("arr.last", CFArrayGetValueAtIndex(a, CFArrayGetCount(a) - 1));
    CFMutableDictionaryRef md = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(md, CFSTR("one"), CFSTR("1"));
    CFDictionarySetValue(md, CFSTR("two"), CFSTR("2"));
    CFDictionarySetValue(md, CFSTR("one"), CFSTR("uno"));
    printf("dict count=%ld one=", (long)CFDictionaryGetCount(md));
    prStr("", CFDictionaryGetValue(md, CFSTR("one")));
    const void *k = NULL, *v = NULL;
    CFDictionaryGetKeysAndValues(md, &k, &v);
    printf("dict kv=%d %d\n", k != NULL, v != NULL);
    CFRelease(md); CFRelease(a);

    CFCharacterSetRef cs = CFCharacterSetGetPredefined(kCFCharacterSetAlphaNumeric);
    printf("cs A=%d 5=%d sp=%d\n", (int)CFCharacterSetIsLongCharacterMember(cs, 'A'),
        (int)CFCharacterSetIsLongCharacterMember(cs, '5'), (int)CFCharacterSetIsLongCharacterMember(cs, ' '));
    CFMutableCharacterSetRef mcs = CFCharacterSetCreateMutableCopy(NULL, cs);
    CFCharacterSetAddCharactersInString(mcs, CFSTR("! "));
    printf("cs.mut ! =%d\n", (int)CFCharacterSetIsLongCharacterMember(mcs, '!'));
    CFCharacterSetRef inv = CFCharacterSetCreateInvertedSet(NULL, mcs);
    printf("cs.inv A=%d ! =%d\n", (int)CFCharacterSetIsLongCharacterMember(inv, 'A'), (int)CFCharacterSetIsLongCharacterMember(inv, '!'));
    CFRelease(inv); CFRelease(mcs);

    CFUUIDRef u = CFUUIDCreate(NULL);
    CFStringRef us = CFUUIDCreateString(NULL, u);
    CFUUIDRef u2 = CFUUIDCreateFromString(NULL, us);
    printf("uuid str.len=%ld roundtrip=%d\n", (long)CFStringGetLength(us), u2 && CFEqual(u, u2));
    CFRelease(u2); CFRelease(us); CFRelease(u);
}

/* ---------- I. CFSocket + memory streams ---------- */
static int dataCBs;
static char dataBuf[64];
static CFIndex dataLen;
static void sockCB(CFSocketRef s, CFSocketCallBackType type, CFDataRef addr, const void *data, void *info) {
    dataCBs++;
    if (type == kCFSocketDataCallBack && data) {
        CFIndex n = CFDataGetLength((CFDataRef)data);
        if (n > 0 && n < (CFIndex)sizeof(dataBuf)) {
            memcpy(dataBuf, CFDataGetBytePtr((CFDataRef)data), n);
            dataLen = n;
        } else {
            dataLen = n;
        }
    }
}
static void streamSection(void) {
    printf("== stream\n");
    int sv[2];
    int rc = socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    printf("socketpair=%d\n", rc);
    CFSocketContext ctx = { 0, NULL, NULL, NULL, NULL };
    CFSocketRef cs = CFSocketCreateWithNative(NULL, sv[0], kCFSocketDataCallBack, sockCB, &ctx);
    printf("cfnative=%d sameNative=%d valid=%d\n", cs != NULL, cs ? CFSocketGetNative(cs) == sv[0] : -1, cs ? CFSocketIsValid(cs) : -1);
    CFOptionFlags flags = CFSocketGetSocketFlags(cs);
    printf("flags autoReenable=%d closeOnInvalidate=%d\n",
        (flags & kCFSocketAutomaticallyReenableDataCallBack) != 0, (flags & kCFSocketCloseOnInvalidate) != 0);
    CFSocketSetSocketFlags(cs, flags | kCFSocketAutomaticallyReenableDataCallBack);
    CFRunLoopSourceRef rls = CFSocketCreateRunLoopSource(NULL, cs, 0);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), rls, kCFRunLoopDefaultMode);
    ssize_t wr = write(sv[1], "ping", 4);
    printf("write=%ld\n", (long)wr);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.06, false);
    printf("cb data cbs=%d len=%ld buf=[%.*s]\n", dataCBs, (long)dataLen, (int)(dataLen > 0 ? dataLen : 0), dataBuf);
    CFDataRef pong = CFDataCreate(NULL, (const UInt8 *)"pong", 4);
    CFSocketSendData(cs, NULL, pong, 0.1);
    char rbuf[8] = {0};
    ssize_t rd = read(sv[1], rbuf, 4);
    printf("peer read=%ld [%s]\n", (long)rd, rbuf);
    CFRelease(pong); CFRelease(rls);
    CFSocketInvalidate(cs);
    printf("afterInvalidate valid=%d\n", CFSocketIsValid(cs));
    CFRelease(cs);
    close(sv[1]);

    UInt8 mem[] = "memdata";
    CFReadStreamRef rs = CFReadStreamCreateWithBytesNoCopy(NULL, mem, 7, kCFAllocatorNull);
    CFWriteStreamRef ws = NULL;
    CFStreamCreateBoundPair(NULL, &rs, &ws, 16);
    CFReadStreamOpen(rs);
    CFWriteStreamOpen(ws);
    printf("bound rs=%d ws=%d status=%ld/%ld\n", rs != NULL, ws != NULL,
        (long)CFReadStreamGetStatus(rs), (long)CFWriteStreamGetStatus(ws));
    CFIndex w = CFWriteStreamWrite(ws, (const UInt8 *)"hello", 5);
    char mbuf[8] = {0};
    CFIndex r = CFReadStreamRead(rs, (UInt8 *)mbuf, 5);
    printf("bound write=%ld read=%ld [%s]\n", (long)w, (long)r, mbuf);
    CFReadStreamClose(rs);
    CFWriteStreamClose(ws);
    CFRelease(rs);
    CFRelease(ws);
}

/* ---------- J. Property-list style descriptions ---------- */
static void desc(const char *tag, CFTypeRef v) {
    CFStringRef s = v ? CFCopyDescription(v) : NULL;
    char b[1024] = {0};
    Boolean ok = s ? CFStringGetCString(s, b, sizeof(b), kCFStringEncodingUTF8) : false;
    printf("%s ok=%d [%s]\n", tag, ok, ok ? b : "?");
    if (s) CFRelease(s);
}
static void descriptionSection(void) {
    printf("== description\n");
    desc("array.empty", CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks));
    desc("array.one", CFArrayCreate(NULL, (const void *[]){ CFSTR("a") }, 1, &kCFTypeArrayCallBacks));
    desc("array.two", CFArrayCreate(NULL, (const void *[]){ CFSTR("a"), CFSTR("b c") }, 2, &kCFTypeArrayCallBacks));
    CFArrayRef inner = CFArrayCreate(NULL, (const void *[]){ CFSTR("x") }, 1, &kCFTypeArrayCallBacks);
    desc("array.nested", CFArrayCreate(NULL, (const void *[]){ inner, CFSTR("y") }, 2, &kCFTypeArrayCallBacks));
    int iv = 7;
    CFNumberRef num = CFNumberCreate(NULL, kCFNumberIntType, &iv);
    desc("array.mixed", CFArrayCreate(NULL, (const void *[]){ num, kCFBooleanTrue, CFDataCreate(NULL, (const UInt8 *)"\xde\xad", 2), CFDateCreate(NULL, 0) }, 4, &kCFTypeArrayCallBacks));
    desc("dict.empty", CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    CFStringRef dk = CFSTR("k");
    desc("dict.one", CFDictionaryCreate(NULL, (const void **)&dk, (const void *[]){ CFSTR("v") }, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    CFStringRef sk = CFSTR("b b"), sv = CFSTR("v 2");
    desc("dict.spaces", CFDictionaryCreate(NULL, (const void **)&sk, (const void **)&sv, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    desc("dict.array", CFDictionaryCreate(NULL, (const void **)&dk, (const void *[]){ inner }, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
    CFStringRef tabstr = CFStringCreateWithCString(NULL, "a\tb", kCFStringEncodingUTF8);
    CFStringRef nlstr = CFStringCreateWithCString(NULL, "a\nb", kCFStringEncodingUTF8);
    CFStringRef unistr = CFStringCreateWithCString(NULL, "caf\xc3\xa9", kCFStringEncodingUTF8);
    desc("array.strings", CFArrayCreate(NULL, (const void *[]){ tabstr, nlstr, unistr, CFSTR("") }, 4, &kCFTypeArrayCallBacks));
    UInt8 d25[25];
    for (int i = 0; i < 25; i++) d25[i] = (UInt8)i;
    desc("array.data25", CFArrayCreate(NULL, (const void *[]){ CFDataCreate(NULL, d25, 25) }, 1, &kCFTypeArrayCallBacks));
    desc("date.0", CFDateCreate(NULL, 0));
    desc("date.frac", CFDateCreate(NULL, 1234.5678));
    desc("date.neg", CFDateCreate(NULL, -86400.5));
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("F115-PROBE v1\n");
    stringSection();
    urlSection();
    runloopSection();
    notificationSection();
    plistSection();
    formatSection();
    collectionSection();
    streamSection();
    descriptionSection();
    printf("F115-PROBE END\n");
    return 0;
}
