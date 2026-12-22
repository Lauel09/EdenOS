// SPDX-License-Identifier: MPL-2.0
// CF-only survey: collections, trees, heaps, bitvectors, storage, attributed strings,
// file descriptors, mach ports, XML tree, transforms, data/array/dict mutation.
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void prStr(const char *tag, CFStringRef s) {
    if (!s) { printf("%s NULL\n", tag); return; }
    char b[512] = {0};
    Boolean ok = CFStringGetCString(s, b, sizeof(b), kCFStringEncodingUTF8);
    printf("%s ok=%d [%s]\n", tag, ok, ok ? b : "?");
    fflush(stdout);
}
static CFStringRef mk(const char *s) { return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8); }

static void bagChecks(void) {
    const void *vals[] = { CFSTR("a"), CFSTR("b"), CFSTR("a") };
    CFBagRef bag = CFBagCreate(NULL, vals, 3, &kCFTypeBagCallBacks);
    CFMutableBagRef mbag = CFBagCreateMutableCopy(NULL, 0, bag);
    CFBagAddValue(mbag, CFSTR("c"));
    CFBagRemoveValue(mbag, CFSTR("a"));
    printf("bag count=%ld containsA=%d containsC=%d\n", (long)CFBagGetCount(bag),
        (int)CFBagContainsValue(bag, CFSTR("a")), (int)CFBagContainsValue(bag, CFSTR("c")));
    printf("bag.m count=%ld countA=%ld\n", (long)CFBagGetCount(mbag), (long)CFBagGetCountOfValue(mbag, CFSTR("a")));
    __block int seen = 0;
    CFBagApplyFunction(bag, (CFBagApplierFunction)NULL, NULL);
    const void *got = NULL;
    int n = 0;
    CFBagGetValues(bag, &got, 1);
    printf("bag.getvalues=%d n=%d\n", got != NULL, n);
    seen = 0;
    (void)seen;
}

static void heapChecks(void) {
    CFFileDescriptorContext c = { 0, NULL, NULL, NULL, NULL };
    (void)c;
    CFBinaryHeapCallBacks cb = { 0, NULL, NULL, (CFStringRef (*)(const void *, const void *))CFCopyDescription, (CFComparisonResult (*)(const void *, const void *, void *))CFStringCompare };
    CFBinaryHeapRef h = CFBinaryHeapCreate(NULL, 0, &cb, NULL);
    CFBinaryHeapAddValue(h, CFSTR("b"));
    CFBinaryHeapAddValue(h, CFSTR("a"));
    CFBinaryHeapAddValue(h, CFSTR("c"));
    printf("heap count=%ld min=", (long)CFBinaryHeapGetCount(h));
    prStr("", CFBinaryHeapGetMinimum(h));
    CFBinaryHeapRemoveMinimumValue(h);
    printf("heap after=%ld min=", (long)CFBinaryHeapGetCount(h));
    prStr("", CFBinaryHeapGetMinimum(h));
}

static void treeChecks(void) {
    CFTreeContext ctx = { 0, CFSTR("root"), CFRetain, CFRelease, (CFStringRef (*)(const void *))CFCopyDescription };
    CFTreeRef t = CFTreeCreate(NULL, &ctx);
    CFTreeContext c2 = { 0, CFSTR("child1"), CFRetain, CFRelease, (CFStringRef (*)(const void *))CFCopyDescription };
    CFTreeRef ch1 = CFTreeCreate(NULL, &c2);
    CFTreeAppendChild(t, ch1);
    c2.info = CFSTR("child2");
    CFTreeRef ch2 = CFTreeCreate(NULL, &c2);
    CFTreePrependChild(t, ch2);
    printf("tree children=%ld first=", (long)CFTreeGetChildCount(t));
    prStr("", CFTreeGetFirstChild(t) ? (CFStringRef)CFTreeGetContext(CFTreeGetFirstChild(t))->info : NULL);
    CFTreeContext *got = CFTreeGetContext(t);
    prStr("tree.root", got->info);
    CFTreeGetParent(ch1);
    printf("tree.parent=%d\n", CFTreeGetParent(ch1) == t);
}

static void bitvecChecks(void) {
    UInt8 bytes[] = { 0xA5, 0x0F };
    CFBitVectorRef bv = CFBitVectorCreate(NULL, bytes, 16);
    printf("bv count=%ld bit0=%u bit1=%u bit8=%u\n", (long)CFBitVectorGetCount(bv),
        CFBitVectorGetBitAtIndex(bv, 0), CFBitVectorGetBitAtIndex(bv, 1), CFBitVectorGetBitAtIndex(bv, 8));
    CFRange r = CFBitVectorGetFirstIndexOfBit(bv, CFRangeMake(0, 16), 1);
    printf("bv first1=%ld last0=%ld\n", (long)r.location,
        (long)CFBitVectorGetLastIndexOfBit(bv, CFRangeMake(0, 16), 0).location);
    CFMutableBitVectorRef mbv = CFBitVectorCreateMutableCopy(NULL, 0, bv);
    CFBitVectorSetBitAtIndex(mbv, 0, 0);
    CFBitVectorFlipBits(mbv, CFRangeMake(0, 4));
    printf("bv.m bit0=%u bit1=%u\n", CFBitVectorGetBitAtIndex(mbv, 0), CFBitVectorGetBitAtIndex(mbv, 1));
}

static void storageChecks(void) {
    CFMutableStringRef s = CFStringCreateMutable(NULL, 0);
    for (int i = 0; i < 100; i++) CFStringAppendFormat(s, NULL, CFSTR("%d,"), i);
    printf("storage len=%ld has50=%d\n", (long)CFStringGetLength(s), (int)CFStringHasPrefix(s, CFSTR("0,1,2,")));
}

static void attrChecks(void) {
    CFStringRef str = CFSTR("hello attr");
    CFMutableAttributedStringRef as = CFAttributedStringCreateMutable(NULL, 0);
    CFAttributedStringReplaceString(as, CFRangeMake(0, 0), str);
    CFStringRef key = CFSTR("k");
    CFStringRef val = CFSTR("v");
    int iv = 7;
    CFNumberRef nv = CFNumberCreate(NULL, kCFNumberIntType, &iv);
    CFAttributedStringSetAttribute(as, CFRangeMake(1, 3), key, val);
    CFAttributedStringSetAttribute(as, CFRangeMake(0, 1), CFSTR("n"), nv);
    printf("attr len=%ld\n", (long)CFAttributedStringGetLength(as));
    CFTypeRef got = CFAttributedStringGetAttribute(as, 2, key, NULL);
    prStr("attr.got", got);
    CFRange eff = CFMakeRange(0, 0);
    CFAttributedStringGetAttributeAndLongestEffectiveRange(as, 2, key, CFRangeMake(0, 11), &eff);
    printf("attr.eff=%ld-%ld\n", (long)eff.location, (long)eff.length);
    CFMutableStringRef ms = CFAttributedStringGetMutableString(as);
    if (ms) { CFStringAppend(ms, CFSTR("!")); printf("attr.mut len=%ld\n", (long)CFAttributedStringGetLength(as)); }
}

static void fdChecks(void) {
    int p[2]; pipe(p);
    CFFileDescriptorContext ctx = { 0, NULL, NULL, NULL, NULL };
    CFFileDescriptorRef fd = CFFileDescriptorCreate(NULL, p[0], true, NULL, &ctx);
    printf("fd valid=%d native=%d\n", CFFileDescriptorIsValid(fd), CFFileDescriptorGetNativeDescriptor(fd) == p[0]);
    write(p[1], "x", 1);
    CFRunLoopSourceRef rls = CFFileDescriptorCreateRunLoopSource(NULL, fd, 0);
    printf("fd.rls=%d\n", rls != NULL);
    if (rls) CFRelease(rls);
    CFFileDescriptorInvalidate(fd);
    printf("fd.invalidated=%d\n", CFFileDescriptorIsValid(fd));
    CFRelease(fd);
    close(p[1]);
}

static void machChecks(void) {
    CFMachPortContext ctx = { 0, NULL, NULL, NULL, NULL };
    CFMachPortRef mp = CFMachPortCreate(NULL, NULL, &ctx, NULL);
    printf("machport=%d valid=%d name=%d\n", mp != NULL, mp ? CFMachPortIsValid(mp) : 0,
        mp ? (CFMachPortGetPort(mp) != MACH_PORT_NULL) : 0);
    if (mp) {
        printf("machport.invalidate=%d\n", CFMachPortIsValid(mp));
        CFMachPortInvalidate(mp);
        printf("machport.after=%d\n", CFMachPortIsValid(mp));
        CFRunLoopSourceRef rls = CFMachPortCreateRunLoopSource(NULL, mp, 0);
        printf("machport.rls=%d\n", rls != NULL);
        if (rls) CFRelease(rls);
        CFRelease(mp);
    }
    CFMessagePortRef lp = CFMessagePortCreateLocal(NULL, CFSTR("f115.local.port"), NULL, NULL, NULL);
    printf("msgport.local=%d\n", lp != NULL);
    if (lp) {
        CFMessagePortRef rp = CFMessagePortCreateRemote(NULL, CFSTR("f115.local.port"));
        printf("msgport.remote=%d\n", rp != NULL);
        CFMessagePortInvalidate(lp);
        if (rp) CFMessagePortInvalidate(rp);
    }
}

static void xmlTreeChecks(void) {
    CFXMLNodeRef node = CFXMLNodeCreate(NULL, kCFXMLNodeTypeElement, CFSTR("elem"), NULL, NULL);
    printf("xmlnode type=%d desc=", (int)CFXMLNodeGetTypeCode(node));
    prStr("", CFXMLNodeGetString(node));
    CFXMLTreeRef tree = CFXMLTreeCreateWithNode(NULL, node);
    printf("xmltree=%d\n", tree != NULL);
    if (tree) {
        CFDataRef dt = CFXMLTreeCreateXMLData(NULL, tree);
        printf("xmltree.data len>0=%d\n", dt && CFDataGetLength(dt) > 0);
        if (dt) CFRelease(dt);
        CFRelease(tree);
    }
}

static void transformChecks(void) {
    CFMutableStringRef ms = CFStringCreateMutableCopy(NULL, 0, mk("Hello, World! cafe\xcc\x81"));
    Boolean ok = CFStringTransform(ms, NULL, kCFStringTransformToLatin, false);
    prStr("xf.latin", ms);
    printf("xf.ok=%d\n", ok);
    CFStringTransform(ms, NULL, kCFStringTransformStripDiacritics, false);
    prStr("xf.strip", ms);
    CFStringTransform(ms, NULL, kCFStringTransformToUnicodeName, false);
    prStr("xf.name", ms);
    CFMutableStringRef ms2 = CFStringCreateMutableCopy(NULL, 0, mk("abc123"));
    CFStringNormalize(ms2, kCFStringNormalizationFormD);
    prStr("norm.d", ms2);
    CFStringFold(ms2, kCFCompareCaseInsensitive, NULL);
    prStr("fold.ci", ms2);
}

static void dataChecks(void) {
    UInt8 b[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    CFMutableDataRef d = CFDataCreateMutable(NULL, 0);
    CFDataAppendBytes(d, b, 4);
    CFDataAppendBytes(d, b + 4, 4);
    CFDataSetLength(d, 6);
    printf("data len=%ld cap>=6=%d\n", (long)CFDataGetLength(d), CFDataGetCapacity(d) >= 6);
    CFDataDeleteBytes(d, CFRangeMake(1, 2));
    UInt8 out[8] = {0};
    CFDataGetBytes(d, CFRangeMake(0, 4), out);
    printf("data after=%d %d %d %d len=%ld\n", out[0], out[1], out[2], out[3], (long)CFDataGetLength(d));
    CFDataIncreaseLength(d, 2);
    printf("data inc=%ld\n", (long)CFDataGetLength(d));
    CFRange f = CFDataFind(d, CFDataCreate(NULL, (const UInt8 *)"\x04\x05", 2), CFRangeMake(0, CFDataGetLength(d)), 0);
    printf("data find=%ld\n", (long)f.location);
}

static void arrayDictChecks(void) {
    CFMutableArrayRef a = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (int i = 0; i < 10; i++) CFArrayAppendValue(a, CFSTR("x"));
    CFArrayInsertValueAtIndex(a, 0, CFSTR("first"));
    CFArrayReplaceValues(a, CFRangeMake(2, 3), (const void *[]){ CFSTR("r1"), CFSTR("r2") }, 2);
    CFArraySortValues(a, CFRangeMake(1, CFArrayGetCount(a) - 1), (CFComparatorFunction)CFStringCompare, NULL);
    printf("arr count=%ld first=", (long)CFArrayGetCount(a)); prStr("", CFArrayGetValueAtIndex(a, 0));
    printf("arr last="); prStr("", CFArrayGetValueAtIndex(a, CFArrayGetCount(a) - 1));
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(d, CFSTR("one"), CFSTR("1"));
    CFDictionarySetValue(d, CFSTR("two"), CFSTR("2"));
    CFDictionarySetValue(d, CFSTR("one"), CFSTR("uno"));
    printf("dict count=%ld one=", (long)CFDictionaryGetCount(d));
    prStr("", CFDictionaryGetValue(d, CFSTR("one")));
    const void *k = NULL, *v = NULL;
    CFDictionaryGetKeysAndValues(d, &k, &v);
    printf("dict kv=%d %d\n", k != NULL, v != NULL);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    bagChecks();
    heapChecks();
    treeChecks();
    bitvecChecks();
    storageChecks();
    attrChecks();
    fdChecks();
    machChecks();
    xmlTreeChecks();
    transformChecks();
    dataChecks();
    arrayDictChecks();
    return 0;
}
