// SPDX-License-Identifier: MPL-2.0
// CF-only survey: CFPropertyList XML/binary/old-style parse and serialize edges.
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>

static void describeValue(const char *tag, CFTypeRef v) {
    if (!v) { printf("%s NULL\n", tag); return; }
    CFStringRef d = CFCopyDescription(v);
    char buf[512] = {0};
    if (d) { CFStringGetCString(d, buf, sizeof(buf), kCFStringEncodingUTF8); CFRelease(d); }
    for (char *p = buf; *p; p++) if (*p == '\n' || *p == '\r' || *p == '\t') *p = ' ';
    printf("%s type=%lu [%s]\n", tag, (unsigned long)CFGetTypeID(v), buf);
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

static void checkValid(const char *tag, CFTypeRef v) {
    printf("%s validXML=%d validBin=%d\n", tag,
        (int)CFPropertyListIsValid(v, kCFPropertyListXMLFormat_v1_0),
        (int)CFPropertyListIsValid(v, kCFPropertyListBinaryFormat_v1_0));
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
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
    const char *emptyPlist = "<plist></plist>";
    parseCase("emptyplist", emptyPlist, strlen(emptyPlist));
    const char *badXml = "<plist><string>hi</plist>";
    parseCase("badxml", badXml, strlen(badXml));
    const char *badValue = "<plist><dict><key>k</key><bogus/></dict></plist>";
    parseCase("badvalue", badValue, strlen(badValue));
    const char *trailing = "<plist><string>hi</string></plist>junk";
    parseCase("trailing", trailing, strlen(trailing));
    const char *cdata = "<plist><string><![CDATA[a<b]]></string></plist>";
    parseCase("cdata", cdata, strlen(cdata));
    const char *comment = "<plist><!-- c --><string>v</string></plist>";
    parseCase("comment", comment, strlen(comment));
    const char *ent = "<!DOCTYPE plist [<!ENTITY x \"val\">]><plist><string>&x;</string></plist>";
    parseCase("entity", ent, strlen(ent));
    const char *oldstyle = "{ key = value; arr = (a, b, 3); }";
    parseCase("oldstyle", oldstyle, strlen(oldstyle));
    const char *garbage = "\x01\x02 not a plist";
    parseCase("garbage", garbage, strlen(garbage));
    parseCase("emptydata", "", 0);

    CFDataRef xd = CFDataCreate(NULL, (const UInt8 *)good, strlen(good));
    CFPropertyListRef g = CFPropertyListCreateFromXMLData(NULL, xd, kCFPropertyListImmutable, NULL);
    checkValid("graph", g);
    if (g) {
        CFDataRef x2 = CFPropertyListCreateData(NULL, g, kCFPropertyListXMLFormat_v1_0, 0, NULL);
        CFDataRef b2 = CFPropertyListCreateData(NULL, g, kCFPropertyListBinaryFormat_v1_0, 0, NULL);
        printf("xmlout len=%ld binout len=%ld\n", x2 ? (long)CFDataGetLength(x2) : -1, b2 ? (long)CFDataGetLength(b2) : -1);
        if (x2) {
            const UInt8 *bp = CFDataGetBytePtr(x2);
            unsigned long h = 5381; for (CFIndex i = 0; i < CFDataGetLength(x2); i++) h = ((h << 5) + h) ^ bp[i];
            printf("xmlout hash=%lx\n", h);
            CFPropertyListRef g2 = CFPropertyListCreateFromXMLData(NULL, x2, kCFPropertyListImmutable, NULL);
            printf("xmlroundtrip eq=%d\n", g2 ? (int)CFEqual(g, g2) : -1);
            if (g2) CFRelease(g2);
        }
        if (b2) {
            const UInt8 *bp = CFDataGetBytePtr(b2);
            unsigned long h = 5381; for (CFIndex i = 0; i < CFDataGetLength(b2); i++) h = ((h << 5) + h) ^ bp[i];
            printf("binout hash=%lx\n", h);
            CFPropertyListRef g3 = CFPropertyListCreateWithData(NULL, b2, kCFPropertyListImmutable, NULL, NULL);
            printf("binroundtrip eq=%d\n", g3 ? (int)CFEqual(g, g3) : -1);
            if (g3) CFRelease(g3);
        }
        CFPropertyListRef dc = CFPropertyListCreateDeepCopy(NULL, g, kCFPropertyListMutableContainersAndLeaves);
        CFArrayRef arr = (CFArrayRef)CFDictionaryGetValue((CFDictionaryRef)dc, CFSTR("a"));
        printf("deepcopy arrCount=%ld firstType=%lu\n", arr ? (long)CFArrayGetCount(arr) : -1L,
               arr && CFArrayGetCount(arr) > 0 ? (unsigned long)CFGetTypeID(CFArrayGetValueAtIndex(arr, 0)) : 0UL);
        if (dc) CFRelease(dc);
        if (x2) CFRelease(x2);
        if (b2) CFRelease(b2);
        CFRelease(g);
    }
    CFRelease(xd);

    const UInt8 bin[] = { 'b','p','l','i','s','t','0','0', 0x51, 'h', 'i',
        0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x09 };
    CFDataRef bd = CFDataCreate(NULL, bin, sizeof(bin));
    CFPropertyListRef bp = CFPropertyListCreateWithData(NULL, bd, kCFPropertyListImmutable, NULL, NULL);
    describeValue("tinybin", bp);
    if (bp) CFRelease(bp);
    CFDataRef bt = CFDataCreate(NULL, bin, 10);
    CFErrorRef be = NULL;
    CFPropertyListRef bp2 = CFPropertyListCreateWithData(NULL, bt, kCFPropertyListImmutable, NULL, &be);
    printf("truncbin parsed=%d err=%ld\n", bp2 != NULL, be ? (long)CFErrorGetCode(be) : -1);
    if (bp2) CFRelease(bp2);
    if (be) CFRelease(be);
    const UInt8 badmagic[] = { 'x','p','l','i','s','t','0','0', 0x51, 'h', 'i' };
    CFDataRef bm = CFDataCreate(NULL, badmagic, sizeof(badmagic));
    CFErrorRef be2 = NULL;
    CFPropertyListRef bp3 = CFPropertyListCreateWithData(NULL, bm, kCFPropertyListImmutable, NULL, &be2);
    printf("badmagic parsed=%d err=%ld\n", bp3 != NULL, be2 ? (long)CFErrorGetCode(be2) : -1);
    if (bp3) CFRelease(bp3);
    if (be2) CFRelease(be2);
    CFRelease(bm);
    CFRelease(bt);
    CFRelease(bd);
    return 0;
}
