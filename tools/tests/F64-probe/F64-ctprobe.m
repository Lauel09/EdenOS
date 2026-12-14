// SPDX-License-Identifier: MPL-2.0
// F64 host/guest differential probe for CoreText: variation axes, symbolic
// traits, CTFontManager basics.
// Usage: F64-ctprobe <text.ttf> <serif.ttf> <mono.ttf> <symbol.ttf> <collection.ttc>
// Prints one stable golden line per check.
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

static void P(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    fflush(stdout);
}

static void PS(const char *key, CFStringRef s) {
    if (s == NULL) { P("%s: (null)", key); return; }
    char buf[1024];
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) strcpy(buf, "?");
    P("%s: %s", key, buf);
}

static NSString *numDesc(id v) {
    if (![v isKindOfClass:[NSNumber class]]) return [v description];
    NSNumber *n = v;
    const char *type = [n objCType];
    if (type && (strcmp(type, "f") == 0 || strcmp(type, "d") == 0))
        return [NSString stringWithFormat:@"%.6g", [n doubleValue]];
    return [NSString stringWithFormat:@"%lld", [n longLongValue]];
}

static void PVal(const char *key, CFTypeRef v) {
    if (v == NULL) { P("%s: (null)", key); return; }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) { PS(key, (CFStringRef)v); return; }
    if (t == CFBooleanGetTypeID()) { P("%s: %d", key, CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0); return; }
    if (t == CFNumberGetTypeID()) {
        P("%s: %s", key, [numDesc((id)v) UTF8String]);
        return;
    }
    PS(key, (CFStringRef)[(id)v description]);
}

static NSArray *sortedKeys(CFDictionaryRef d) {
    NSArray *keys = [(NSDictionary *)d allKeys];
    return [keys sortedArrayUsingSelector:@selector(compare:)];
}

static void PDict(const char *key, CFDictionaryRef d) {
    if (d == NULL) { P("%s: (null)", key); return; }
    NSMutableArray *parts = [NSMutableArray array];
    for (id k in sortedKeys(d)) {
        id v = [(NSDictionary *)d objectForKey:k];
        NSString *vs = [v isKindOfClass:[NSString class]] ? v : numDesc(v);
        [parts addObject:[NSString stringWithFormat:@"%@=%@", [k description], vs]];
    }
    P("%s: {%s}", key, [[parts componentsJoinedByString:@", "] UTF8String]);
}

static void PCount(const char *key, CFArrayRef a) {
    P("%s: %ld", key, a ? (long)CFArrayGetCount(a) : -1L);
}

static void PAxis(const char *key, CFDictionaryRef axis) {
    if (axis == NULL) { P("%s: (null)", key); return; }
    NSMutableArray *parts = [NSMutableArray array];
    for (id k in sortedKeys(axis)) {
        id v = [(NSDictionary *)axis objectForKey:k];
        NSString *vs = [v isKindOfClass:[NSString class]] ? v : numDesc(v);
        [parts addObject:[NSString stringWithFormat:@"%@=%@", [k description], vs]];
    }
    P("%s: {%s}", key, [[parts componentsJoinedByString:@", "] UTF8String]);
}

// ---- SFNT surgery: append an fvar table to a single-face font ----

static unsigned r16(const unsigned char *p) { return (p[0] << 8) | p[1]; }
static unsigned r32(const unsigned char *p) { return ((unsigned)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
static void w16(unsigned char *p, unsigned v) { p[0] = (v >> 8) & 0xff; p[1] = v & 0xff; }
static void w32(unsigned char *p, unsigned v) { p[0] = (v >> 24) & 0xff; p[1] = (v >> 16) & 0xff; p[2] = (v >> 8) & 0xff; p[3] = v & 0xff; }

static unsigned checksum(const unsigned char *p, size_t len) {
    unsigned sum = 0;
    for (size_t i = 0; i < len; i += 4) {
        unsigned word = 0;
        for (size_t j = 0; j < 4; j++) word = (word << 8) | (i + j < len ? p[i + j] : 0);
        sum += word;
    }
    return sum;
}

static NSData *makeFvar(void) {
    unsigned char t[16 + 3 * 20];
    memset(t, 0, sizeof(t));
    w16(t, 1); w16(t + 2, 0);
    w16(t + 4, 16);
    w16(t + 6, 2);
    w16(t + 8, 3);
    w16(t + 10, 20);
    w16(t + 12, 0);
    w16(t + 14, 4);
    // axis 0: wght 100..400..900, nameID 1
    w32(t + 16, 0x77676874); w32(t + 20, 100 << 16); w32(t + 24, 400 << 16); w32(t + 28, 900 << 16);
    w16(t + 32, 0); w16(t + 34, 1);
    // axis 1: GRAD 0..50..100 hidden, nameID 2
    w32(t + 36, 0x47524144); w32(t + 40, 0); w32(t + 44, 50 << 16); w32(t + 48, 100 << 16);
    w16(t + 52, 1); w16(t + 54, 2);
    // axis 2: opsz 8..12..144, nameID 3
    w32(t + 56, 0x6f70737a); w32(t + 60, 8 << 16); w32(t + 64, 12 << 16); w32(t + 68, 144 << 16);
    w16(t + 72, 0); w16(t + 74, 3);
    return [NSData dataWithBytes:t length:sizeof(t)];
}

// Simple full rebuild: header + sorted records + data.
static NSData *addTable(NSData *font, const char *tag, NSData *table) {
    const unsigned char *p = font.bytes;
    NSUInteger flen = font.length;
    if (flen < 12) return nil;
    unsigned num = r16(p + 4);
    if (12 + num * 16 > flen) return nil;
    unsigned newNum = num + 1;
    unsigned headerSize = 12 + newNum * 16;
    NSMutableData *out = [NSMutableData dataWithLength:headerSize];
    memcpy(out.mutableBytes, p, 12);
    unsigned pow2 = 1, log2 = 0;
    while (pow2 * 2 <= newNum) { pow2 *= 2; log2++; }
    w16(out.mutableBytes + 4, newNum);
    w16(out.mutableBytes + 6, pow2 * 16);
    w16(out.mutableBytes + 8, log2);
    w16(out.mutableBytes + 10, newNum * 16 - pow2 * 16);
    unsigned cursor = headerSize;
    unsigned tagCode = r32((const unsigned char *)tag);
    BOOL inserted = NO;
    unsigned written = 0;
    for (unsigned i = 0; i <= num; i++) {
        unsigned char rec[16];
        BOOL isNew = NO;
        if (!inserted && (i == num || tagCode < r32(p + 12 + i * 16))) { isNew = YES; inserted = YES; }
        if (isNew) {
            w32(rec, tagCode);
            w32(rec + 4, checksum(table.bytes, table.length));
            w32(rec + 8, cursor);
            w32(rec + 12, (unsigned)table.length);
        } else {
            unsigned j = isNew ? i : (inserted ? i - 1 : i);
            memcpy(rec, p + 12 + j * 16, 16);
            w32(rec + 8, cursor);
        }
        unsigned len = r32(rec + 12);
        memcpy(out.mutableBytes + 12 + written * 16, rec, 16);
        unsigned padded = (len + 3) & ~3u;
        [out increaseLengthBy:padded];
        unsigned char *dst = out.mutableBytes + cursor;
        if (isNew) memcpy(dst, table.bytes, table.length);
        else {
            unsigned j = inserted ? (i == 0 ? 0 : i - 1) : i;
            if (i == 0) j = 0;
            unsigned srcOff = r32(p + 12 + j * 16 + 8);
            if (srcOff + len > flen) return nil;
            memcpy(dst, p + srcOff, len);
        }
        memset(dst + len, 0, padded - len);
        cursor += padded;
        written++;
    }
    // fix head.checkSumAdjustment
    unsigned total = checksum(out.bytes, out.length);
    unsigned adj = 0xB1B0AFBA - total;
    for (unsigned i = 0; i < newNum; i++) {
        unsigned char *rec = out.mutableBytes + 12 + i * 16;
        if (r32(rec) == 0x68656164) { // 'head'
            unsigned off = r32(rec + 8);
            if (off + 12 <= out.length) w32(out.mutableBytes + off + 8, adj);
        }
    }
    return out;
}

// ---- fonts ----

static CTFontRef fontFromDataAtSize(NSData *data, CGFloat size) {
    if (data == nil) return NULL;
    CTFontDescriptorRef desc = CTFontManagerCreateFontDescriptorFromData((CFDataRef)data);
    if (desc == NULL) return NULL;
    CTFontRef font = CTFontCreateWithFontDescriptor(desc, size, NULL);
    CFRelease(desc);
    return font;
}

static CTFontRef fontFromData(NSData *data) {
    return fontFromDataAtSize(data, 12.0);
}

static CTFontRef fontFromFile(NSString *path) {
    NSData *data = [NSData dataWithContentsOfFile:path];
    return fontFromData(data);
}

static NSString *tagString(uint32_t tag) {
    char b[5] = { (char)(tag >> 24), (char)(tag >> 16), (char)(tag >> 8), (char)tag, 0 };
    for (int i = 0; i < 4; i++) if (b[i] < 32 || b[i] > 126) b[i] = '?';
    return [NSString stringWithUTF8String:b];
}

// Reverses the sfnt table directory order; offsets stay valid.
static NSData *reverseDirectory(NSData *font) {
    const unsigned char *p = font.bytes;
    if (font.length < 12) return nil;
    unsigned num = r16(p + 4);
    if (12 + num * 16 > font.length) return nil;
    NSMutableData *out = [NSMutableData dataWithData:font];
    unsigned char *q = out.mutableBytes;
    for (unsigned i = 0; i < num; i++)
        memcpy(q + 12 + i * 16, p + 12 + (num - 1 - i) * 16, 16);
    return out;
}

int main(int argc, char **argv) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    if (argc < 6) {
        fprintf(stderr, "usage: %s text.ttf serif.ttf mono.ttf symbol.ttf collection.ttc\n", argv[0]);
        return 2;
    }
    NSString *textPath = [NSString stringWithUTF8String:argv[1]];
    NSString *serifPath = [NSString stringWithUTF8String:argv[2]];
    NSString *monoPath = [NSString stringWithUTF8String:argv[3]];
    NSString *symbolPath = [NSString stringWithUTF8String:argv[4]];
    NSString *collPath = [NSString stringWithUTF8String:argv[5]];

    P("F64-PROBE");
    NSData *textData = [NSData dataWithContentsOfFile:textPath];

    const char *section = "symbolic-traits";
    @try {
    // ---- symbolic traits ----
    const char *labels[] = {"text", "serif", "mono", "symbol"};
    NSString *paths[] = {textPath, serifPath, monoPath, symbolPath};
    for (int i = 0; i < 4; i++) {
        CTFontRef f = fontFromFile(paths[i]);
        char key[64];
        snprintf(key, sizeof(key), "symtraits-%s", labels[i]);
        if (f == NULL) { P("%s: (null font)", key); continue; }
        P("%s: 0x%08x", key, (unsigned)CTFontGetSymbolicTraits(f));
        CFRelease(f);
    }

    section = "descriptor-attributes";
    // ---- derived descriptor attributes ----
    {
        CTFontDescriptorRef d = CTFontManagerCreateFontDescriptorFromData((CFDataRef)textData);
        if (d) {
            CFTypeRef v;
            v = CTFontDescriptorCopyAttribute(d, kCTFontFamilyNameAttribute);
            PS("desc-family", (CFStringRef)v); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(d, kCTFontDisplayNameAttribute);
            PS("desc-display", (CFStringRef)v); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(d, kCTFontStyleNameAttribute);
            PS("desc-style", (CFStringRef)v); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(d, kCTFontTraitsAttribute);
            PDict("desc-traits", (CFDictionaryRef)v); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(d, kCTFontFormatAttribute);
            PVal("desc-format", v); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(d, kCTFontRegistrationScopeAttribute);
            PVal("desc-scope", v); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(d, kCTFontEnabledAttribute);
            PVal("desc-enabled", v); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(d, kCTFontPriorityAttribute);
            PVal("desc-priority", v); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(d, kCTFontURLAttribute);
            P("desc-url-data: %s", v ? "present" : "(null)"); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(d, kCTFontVariationAxesAttribute);
            PCount("desc-axes-static", (CFArrayRef)v); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(d, kCTFontCharacterSetAttribute);
            P("desc-charset-has-A: %d", v ? CFCharacterSetIsCharacterMember((CFCharacterSetRef)v, 'A') : -1); if (v) CFRelease(v);
            CTFontRef f = CTFontCreateWithFontDescriptor(d, 12.0, NULL);
            CFDictionaryRef ft = f ? (CFDictionaryRef)CTFontCopyAttribute(f, kCTFontTraitsAttribute) : NULL;
            PDict("font-attr-traits", ft); if (ft) CFRelease(ft);
            if (f) CFRelease(f);
            CFRelease(d);
        }
        CFArrayRef descs = CTFontManagerCreateFontDescriptorsFromURL((CFURLRef)[NSURL fileURLWithPath:textPath]);
        if (descs && CFArrayGetCount(descs)) {
            CTFontDescriptorRef d0 = (CTFontDescriptorRef)CFArrayGetValueAtIndex(descs, 0);
            CFTypeRef v = CTFontDescriptorCopyAttribute(d0, kCTFontURLAttribute);
            PS("url-desc-url-last", v ? (CFStringRef)[[(NSURL *)v path] lastPathComponent] : NULL); if (v) CFRelease(v);
            v = CTFontDescriptorCopyAttribute(d0, kCTFontFormatAttribute);
            PVal("url-desc-format", v); if (v) CFRelease(v);
        }
        if (descs) CFRelease(descs);
    }

    section = "variation-static";
    // ---- variation axes: static font ----
    {
        CTFontRef f = fontFromData(textData);
        PCount("axes-static", f ? CTFontCopyVariationAxes(f) : NULL);
        PDict("variation-static", f ? CTFontCopyVariation(f) : NULL);
        if (f) CFRelease(f);
    }

    section = "variation-injected";
    // ---- variation axes: fvar injected into the same font ----
    NSData *varData = addTable(textData, "fvar", makeFvar());
    {
        CTFontRef f = fontFromData(varData);
        CFArrayRef axes = f ? CTFontCopyVariationAxes(f) : NULL;
        PCount("axes-injected", axes);
        if (axes) {
            for (CFIndex i = 0; i < CFArrayGetCount(axes); i++) {
                char key[64];
                snprintf(key, sizeof(key), "axes-injected-%ld", (long)i);
                PAxis(key, (CFDictionaryRef)CFArrayGetValueAtIndex(axes, i));
            }
            CFRelease(axes);
        }
        PDict("variation-injected-default", f ? CTFontCopyVariation(f) : NULL);
        if (f) CFRelease(f);
        CTFontRef big = fontFromDataAtSize(varData, 50.0);
        PDict("variation-injected-size50", big ? CTFontCopyVariation(big) : NULL);
        if (big) CFRelease(big);
    }

    section = "descriptor-variation";
    // ---- descriptor variation attribute ----
    {
        CTFontDescriptorRef desc = CTFontManagerCreateFontDescriptorFromData((CFDataRef)varData);
        CFNumberRef axisID = CFNumberCreate(NULL, kCFNumberSInt32Type, &(int){0x77676874});
        CTFontDescriptorRef vdesc = desc ? CTFontDescriptorCreateCopyWithVariation(desc, axisID, 700.0) : NULL;
        CFDictionaryRef attrs = vdesc ? (CFDictionaryRef)CTFontDescriptorCopyAttribute(vdesc, kCTFontVariationAttribute) : NULL;
        PDict("descriptor-variation-attr", attrs);
        if (attrs) CFRelease(attrs);
        CTFontRef vf = vdesc ? CTFontCreateWithFontDescriptor(vdesc, 12.0, NULL) : NULL;
        PDict("descriptor-variation-font", vf ? CTFontCopyVariation(vf) : NULL);
        if (vf) CFRelease(vf);
        if (vdesc) CFRelease(vdesc);
        if (axisID) CFRelease(axisID);
        if (desc) CFRelease(desc);
    }

    section = "fontmanager";
    // ---- CTFontManager basics ----
    NSURL *textURL = [NSURL fileURLWithPath:textPath];
    NSURL *badURL = [NSURL fileURLWithPath:@"/etc/hosts"];
    P("fm-is-supported-font: %d", CTFontManagerIsSupportedFont((CFURLRef)textURL) ? 1 : 0);
    P("fm-is-supported-bad: %d", CTFontManagerIsSupportedFont((CFURLRef)badURL) ? 1 : 0);

    CFArrayRef descs = CTFontManagerCreateFontDescriptorsFromURL((CFURLRef)textURL);
    PCount("fm-descs-url", descs);
    if (descs && CFArrayGetCount(descs)) {
        CFDictionaryRef attrs = CTFontDescriptorCopyAttributes((CTFontDescriptorRef)CFArrayGetValueAtIndex(descs, 0));
        PDict("fm-desc-url-attrs", attrs);
        if (attrs) CFRelease(attrs);
    }
    if (descs) CFRelease(descs);

    CFArrayRef collDescs = CTFontManagerCreateFontDescriptorsFromURL((CFURLRef)[NSURL fileURLWithPath:collPath]);
    PCount("fm-descs-url-collection", collDescs);
    if (collDescs) CFRelease(collDescs);

    CTFontDescriptorRef dataDesc = CTFontManagerCreateFontDescriptorFromData((CFDataRef)textData);
    if (dataDesc) {
        CFStringRef n = (CFStringRef)CTFontDescriptorCopyAttribute(dataDesc, kCTFontNameAttribute);
        PS("fm-desc-data-name", n);
        if (n) CFRelease(n);
        CFRelease(dataDesc);
    } else P("fm-desc-data-name: (null)");
    CTFontDescriptorRef badDesc = CTFontManagerCreateFontDescriptorFromData((CFDataRef)[@"garbage" dataUsingEncoding:NSUTF8StringEncoding]);
    P("fm-desc-data-bad: %d", badDesc ? 1 : 0);
    if (badDesc) CFRelease(badDesc);

    P("fm-autoactivation-default: %u", (unsigned)CTFontManagerGetAutoActivationSetting(NULL));
    CTFontManagerSetAutoActivationSetting(NULL, kCTFontManagerAutoActivationDisabled);
    P("fm-autoactivation-disabled: %u", (unsigned)CTFontManagerGetAutoActivationSetting(NULL));
    CTFontManagerSetAutoActivationSetting(NULL, kCTFontManagerAutoActivationDefault);
    P("fm-autoactivation-restored: %u", (unsigned)CTFontManagerGetAutoActivationSetting(NULL));

    P("fm-scope-url: %d", (int)CTFontManagerGetScopeForURL((CFURLRef)textURL));

    // register in process scope: the mono font is installed on neither side
    NSURL *monoURL = [NSURL fileURLWithPath:monoPath];
    CTFontRef monoFont = fontFromFile(monoPath);
    CFStringRef monoName = monoFont ? CTFontCopyPostScriptName(monoFont) : NULL;
    CFStringRef monoFamily = monoFont ? CTFontCopyFamilyName(monoFont) : NULL;
    PS("fm-mono-psname", monoName);
    PS("fm-mono-family", monoFamily);
    if (monoFont) CFRelease(monoFont);
    CFArrayRef avail0 = CTFontManagerCopyAvailablePostScriptNames();
    bool had0 = avail0 && monoName && CFArrayContainsValue(avail0, CFRangeMake(0, CFArrayGetCount(avail0)), monoName);
    if (avail0) CFRelease(avail0);
    P("fm-avail-before-register-has-font: %d", had0 ? 1 : 0);
    bool reg1 = CTFontManagerRegisterFontsForURL((CFURLRef)monoURL, kCTFontManagerScopeProcess, NULL);
    P("fm-register: %d", reg1 ? 1 : 0);
    bool reg2 = CTFontManagerRegisterFontsForURL((CFURLRef)monoURL, kCTFontManagerScopeProcess, NULL);
    P("fm-register-dup: %d", reg2 ? 1 : 0);
    CFArrayRef avail1 = CTFontManagerCopyAvailablePostScriptNames();
    bool had1 = avail1 && monoName && CFArrayContainsValue(avail1, CFRangeMake(0, CFArrayGetCount(avail1)), monoName);
    if (avail1) CFRelease(avail1);
    P("fm-avail-after-register-has-font: %d", had1 ? 1 : 0);
    CFArrayRef fam1 = CTFontManagerCopyAvailableFontFamilyNames();
    bool famHad1 = fam1 && monoFamily && CFArrayContainsValue(fam1, CFRangeMake(0, CFArrayGetCount(fam1)), monoFamily);
    if (fam1) CFRelease(fam1);
    P("fm-avail-after-register-has-family: %d", famHad1 ? 1 : 0);
    bool un1 = CTFontManagerUnregisterFontsForURL((CFURLRef)monoURL, kCTFontManagerScopeProcess, NULL);
    P("fm-unregister: %d", un1 ? 1 : 0);
    bool un2 = CTFontManagerUnregisterFontsForURL((CFURLRef)monoURL, kCTFontManagerScopeProcess, NULL);
    P("fm-unregister-dup: %d", un2 ? 1 : 0);
    CFArrayRef avail2 = CTFontManagerCopyAvailablePostScriptNames();
    bool had2 = avail2 && monoName && CFArrayContainsValue(avail2, CFRangeMake(0, CFArrayGetCount(avail2)), monoName);
    if (avail2) CFRelease(avail2);
    P("fm-avail-after-unregister-has-font: %d", had2 ? 1 : 0);
    if (monoName) CFRelease(monoName);
    if (monoFamily) CFRelease(monoFamily);

    CFArrayRef fam0 = CTFontManagerCopyAvailableFontFamilyNames();
    P("fm-avail-family-count-nonneg: %d", fam0 != NULL);
    if (fam0) CFRelease(fam0);
    CFArrayRef urls0 = CTFontManagerCopyAvailableFontURLs();
    P("fm-avail-urls-count-nonneg: %d", urls0 != NULL);
    if (urls0) CFRelease(urls0);

    P("fm-compare-family: %d", (int)CTFontManagerCompareFontFamilyNames(CFSTR("Arial"), CFSTR("Helvetica"), NULL));
    P("fm-compare-family-eq: %d", (int)CTFontManagerCompareFontFamilyNames(CFSTR("Arial"), CFSTR("Arial"), NULL));

    section = "tables";
    // ---- font tables ----
    {
        CTFontRef f = fontFromFile(textPath);
        if (f == NULL) P("table: (null font)");
        else {
            CFDataRef name = CTFontCopyTable(f, (CTFontTableTag)'name', kCTFontTableOptionNoOptions);
            P("table-name: %d %lu", name != NULL, name ? (unsigned long)CFDataGetLength(name) : 0UL);
            if (name) CFRelease(name);
            P("table-has-name: %d", CTFontHasTable(f, (CTFontTableTag)'name'));
            P("table-has-GSUB: %d", CTFontHasTable(f, (CTFontTableTag)'GSUB'));
            P("table-has-zzzz: %d", CTFontHasTable(f, (CTFontTableTag)0x7A7A7A7A));
            CFDataRef hmtx = CTFontCopyTable(f, (CTFontTableTag)'hmtx', kCTFontTableOptionNoOptions);
            P("table-hmtx: %d", hmtx != NULL);
            if (hmtx) CFRelease(hmtx);
            CFRelease(f);
        }
    }

    section = "tables-available";
    // ---- available table tags (unboxed FourCharCode values) ----
    {
        CTFontRef f = fontFromFile(textPath);
        if (f == NULL) P("avail: (null font)");
        else {
            CFArrayRef avail = CTFontCopyAvailableTables(f, kCTFontTableOptionNoOptions);
            P("avail-count: %ld", avail ? (long)CFArrayGetCount(avail) : -1L);
            NSMutableArray *tags = [NSMutableArray array];
            if (avail) for (CFIndex i = 0; i < CFArrayGetCount(avail); i++)
                [tags addObject:tagString((uint32_t)(uintptr_t)CFArrayGetValueAtIndex(avail, i))];
            P("avail-tags: %s", [[tags componentsJoinedByString:@","] UTF8String]);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
            CFArrayRef exc = CTFontCopyAvailableTables(f, kCTFontTableOptionExcludeSynthetic);
#pragma clang diagnostic pop
            P("avail-excl-synthetic-same: %d", exc && avail && CFEqual(exc, avail));
            if (exc) CFRelease(exc);
            BOOL all = YES, hasName = NO, hasZ = NO;
            if (avail) for (CFIndex i = 0; i < CFArrayGetCount(avail); i++) {
                CTFontTableTag t = (CTFontTableTag)(uintptr_t)CFArrayGetValueAtIndex(avail, i);
                if (!CTFontHasTable(f, t)) all = NO;
                if (t == (CTFontTableTag)'name') hasName = YES;
                if (t == (CTFontTableTag)0x7A7A7A7A) hasZ = YES;
            }
            P("avail-has-all: %d", all);
            P("avail-has-name: %d", hasName);
            P("avail-has-zzzz: %d", hasZ);
            NSData *data = [NSData dataWithContentsOfFile:textPath];
            NSData *rev = reverseDirectory(data);
            CTFontRef rf = rev ? fontFromData(rev) : NULL;
            CFArrayRef ravail = rf ? CTFontCopyAvailableTables(rf, kCTFontTableOptionNoOptions) : NULL;
            if (ravail && avail && CFArrayGetCount(ravail) == CFArrayGetCount(avail) && CFArrayGetCount(avail) > 0) {
                uint32_t first = (uint32_t)(uintptr_t)CFArrayGetValueAtIndex(ravail, 0);
                uint32_t last = (uint32_t)(uintptr_t)CFArrayGetValueAtIndex(avail, CFArrayGetCount(avail) - 1);
                P("avail-order-reversed: %d", first == last);
            } else P("avail-order-reversed: -1");
            if (ravail) CFRelease(ravail);
            if (rf) CFRelease(rf);
            if (avail) CFRelease(avail);
            CFRelease(f);
        }
    }

    section = "attribute-keys";
    // ---- public attribute-name values ----
    {
        PS("attr-frame-progression", kCTFrameProgressionAttributeName);
        PS("attr-frame-fill-rule", kCTFramePathFillRuleAttributeName);
        PS("attr-frame-path-width", kCTFramePathWidthAttributeName);
        PS("attr-frame-clip-path", kCTFramePathClippingPathAttributeName);
        PS("attr-frame-clip-paths", kCTFrameClippingPathsAttributeName);
        PS("fm-error-domain", kCTFontManagerErrorDomain);
        PS("fm-error-urls-key", kCTFontManagerErrorFontURLsKey);
        PS("fm-registered-changed", kCTFontManagerRegisteredFontsChangedNotification);
    }

    section = "coretext-version";
    P("ct-version: 0x%08x", (unsigned)CTGetCoreTextVersion());

    section = "line-bounds";
    // ---- line bounds with options ----
    {
        CTFontRef f = fontFromFile(textPath);
        if (f == NULL) P("linebounds: (null font)");
        else {
            const void *keys[] = {kCTFontAttributeName};
            const void *vals[] = {f};
            CFDictionaryRef attrs = CFDictionaryCreate(NULL, keys, vals, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFAttributedStringRef as = CFAttributedStringCreate(NULL, CFSTR("Hello"), attrs);
            CTLineRef line = CTLineCreateWithAttributedString(as);
            const struct { const char *name; CTLineBoundsOptions opt; } opts[] = {
                {"0", 0},
                {"no-leading", kCTLineBoundsExcludeTypographicLeading},
                {"no-shifts", kCTLineBoundsExcludeTypographicShifts},
                {"hanging", kCTLineBoundsUseHangingPunctuation},
            };
            for (unsigned i = 0; i < sizeof(opts) / sizeof(opts[0]); i++) {
                CGRect r = CTLineGetBoundsWithOptions(line, opts[i].opt);
                P("linebounds-%s: %.6g %.6g %.6g %.6g", opts[i].name, r.origin.x, r.origin.y, r.size.width, r.size.height);
            }
            CFRelease(line);
            CFRelease(as);
            CFRelease(attrs);
            CFRelease(f);
        }
    }

    section = "run-ptrs";
    // ---- run buffer accessors ----
    {
        CTFontRef f = fontFromFile(textPath);
        if (f == NULL) P("runptr: (null font)");
        else {
            const void *keys[] = {kCTFontAttributeName};
            const void *vals[] = {f};
            CFDictionaryRef attrs = CFDictionaryCreate(NULL, keys, vals, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFAttributedStringRef as = CFAttributedStringCreate(NULL, CFSTR("Hello"), attrs);
            CTLineRef line = CTLineCreateWithAttributedString(as);
            CFArrayRef runs = CTLineGetGlyphRuns(line);
            CTRunRef run = (runs && CFArrayGetCount(runs) > 0) ? (CTRunRef)CFArrayGetValueAtIndex(runs, 0) : NULL;
            if (run == NULL) P("runptr: (null run)");
            else {
                CFIndex n = (CFIndex)CTRunGetGlyphCount(run);
                const CGGlyph *gp = CTRunGetGlyphsPtr(run);
                const CGPoint *pp = CTRunGetPositionsPtr(run);
                const CGSize *ap = CTRunGetAdvancesPtr(run);
                const CFIndex *ip = CTRunGetStringIndicesPtr(run);
                P("runptr-glyphs: %d", gp != NULL);
                P("runptr-positions: %d", pp != NULL);
                P("runptr-advances: %d", ap != NULL);
                P("runptr-indices: %d", ip != NULL);
                if (gp) {
                    CGGlyph *buf = malloc(sizeof(CGGlyph) * (size_t)n);
                    CTRunGetGlyphs(run, CFRangeMake(0, 0), buf);
                    P("runptr-glyphs-eq: %d", memcmp(buf, gp, sizeof(CGGlyph) * (size_t)n) == 0);
                    free(buf);
                }
                if (ap) {
                    CGSize *buf = malloc(sizeof(CGSize) * (size_t)n);
                    CTRunGetAdvances(run, CFRangeMake(0, 0), buf);
                    P("runptr-advances-eq: %d", memcmp(buf, ap, sizeof(CGSize) * (size_t)n) == 0);
                    free(buf);
                }
                if (ip) {
                    CFIndex *buf = malloc(sizeof(CFIndex) * (size_t)n);
                    CTRunGetStringIndices(run, CFRangeMake(0, 0), buf);
                    P("runptr-indices-eq: %d", memcmp(buf, ip, sizeof(CFIndex) * (size_t)n) == 0);
                    free(buf);
                }
            }
            CFRelease(line);
            CFRelease(as);
            CFRelease(attrs);
            CFRelease(f);
        }
    }

    section = "pen-offset";
    // ---- line pen offset ----
    {
        CTFontRef f = fontFromFile(textPath);
        if (f == NULL) P("pen: (null font)");
        else {
            const void *keys[] = {kCTFontAttributeName};
            const void *vals[] = {f};
            CFDictionaryRef attrs = CFDictionaryCreate(NULL, keys, vals, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFAttributedStringRef as = CFAttributedStringCreate(NULL, CFSTR("Hello"), attrs);
            CTLineRef line = CTLineCreateWithAttributedString(as);
            P("line-width: %.6g", CTLineGetTypographicBounds(line, NULL, NULL, NULL));
            P("pen-flush-0: %.6g", CTLineGetPenOffsetForFlush(line, 0.0, 100.0));
            P("pen-flush-half: %.6g", CTLineGetPenOffsetForFlush(line, 0.5, 100.0));
            P("pen-flush-1: %.6g", CTLineGetPenOffsetForFlush(line, 1.0, 100.0));
            P("pen-flush-neg: %.6g", CTLineGetPenOffsetForFlush(line, -0.5, 100.0));
            P("pen-flush-2: %.6g", CTLineGetPenOffsetForFlush(line, 2.0, 100.0));
            CFRelease(line);
            CFRelease(as);
            CFRelease(attrs);
            CFRelease(f);
        }
    }

    } @catch (NSException *e) {
        P("EXC section=%s class=%s reason=%s", section, [[e name] UTF8String], [[e reason] UTF8String]);
    }

    [pool drain];
    return 0;
}
