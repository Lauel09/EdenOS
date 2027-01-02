/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CTFontManager.h>
#import <CoreText/CTFont.h>
#import <CoreText/CTFontDescriptor.h>
#import <CoreText/CTInternal.h>
#import <CoreGraphics/CGFont.h>
#import <CoreGraphics/CGDataProvider.h>
#import <Foundation/Foundation.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

const CFStringRef kCTFontManagerBundleIdentifier = (CFStringRef)@"CTFontManagerBundleIdentifier";
const CFStringRef kCTFontManagerErrorDomain = (CFStringRef)@"com.apple.CoreText.CTFontManagerErrorDomain";
const CFStringRef kCTFontManagerErrorFontURLsKey = (CFStringRef)@"CTFontManagerErrorFontURLs";
const CFStringRef kCTFontManagerRegisteredFontsChangedNotification = (CFStringRef)@"CTFontManagerFontChangedNotification";

static NSMutableArray *sRegisteredURLs;      // font file paths, process scope
static NSMutableArray *sRegisteredGraphics;  // NSValue-wrapped CGFontRef
static NSMutableDictionary *sAutoActivation; // bundle id or @"" -> NSNumber
static NSSet *sInstalledFamilyNames;         // exact family names of installed font files

/* CTFontManager takes CFURLRef, but Foundation's NSURL is not toll-free
   bridged with CoreFoundation's CFURL here, and a CFString is not an
   NSString either.  CFURLGetString works for both URL flavors
   (NSURL answers -relativeString); the path is converted to a real
   NSString so Foundation never sees a bridged cast. */
static NSString *_EdenCopyFontURLPath(CFURLRef url) {
    if (url == NULL) return nil;
    /* NSURL first: -path is safe, while CFStringHasPrefix on the mutable
       string NSURL -absoluteString returns would reach the guest's
       CFStringGetCStringPtr ObjC dispatch (_fastCStringContents: is not
       implemented on NSMutableString_unicodePtr and it throws). */
    if ([(id)url respondsToSelector:@selector(path)]) {
        id p = [(id)url path];
        if ([p isKindOfClass:[NSString class]] && [(NSString *)p length] > 0) return p;
    }
    CFStringRef string = CFURLGetString(url);
    if (string == NULL || !CFStringHasPrefix(string, CFSTR("file://"))) return nil;
    CFIndex length = CFStringGetLength(string) - 7;
    if (length <= 0) return nil;
    CFStringRef escaped = CFStringCreateWithSubstring(NULL, string, CFRangeMake(7, length));
    if (escaped == NULL) return nil;
    CFStringRef path = CFURLCreateStringByReplacingPercentEscapes(NULL, escaped, CFSTR(""));
    CFRelease(escaped);
    if (path == NULL) return nil;
    CFIndex maxLength = CFStringGetMaximumSizeForEncoding(CFStringGetLength(path), kCFStringEncodingUTF8) + 1;
    char *buffer = malloc(maxLength);
    NSString *result = nil;
    if (buffer && CFStringGetCString(path, buffer, maxLength, kCFStringEncodingUTF8))
        result = [NSString stringWithUTF8String:buffer];
    free(buffer);
    CFRelease(path);
    return result;
}

static void initState(void) {
    if (sRegisteredURLs == nil) sRegisteredURLs = [[NSMutableArray alloc] init];
    if (sRegisteredGraphics == nil) sRegisteredGraphics = [[NSMutableArray alloc] init];
    if (sAutoActivation == nil) sAutoActivation = [[NSMutableDictionary alloc] init];
}

static unsigned r16(const unsigned char *p) { return (p[0] << 8) | p[1]; }
static unsigned r32(const unsigned char *p) {
    return ((unsigned)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

/* Face offsets of an sfnt or 'ttcf' data block; caller frees. */
static int faceOffsets(CFDataRef data, unsigned **offsetsOut) {
    *offsetsOut = NULL;
    CFIndex len = CFDataGetLength(data);
    const unsigned char *p = CFDataGetBytePtr(data);
    if (len < 12) return 0;
    if (memcmp(p, "ttcf", 4) == 0) {
        if (len < 12) return 0;
        unsigned n = r32(p + 8);
        if (n == 0 || 12 + (CFIndex)n * 4 > len) return 0;
        unsigned *offsets = malloc(sizeof(unsigned) * n);
        if (offsets == NULL) return 0;
        for (unsigned i = 0; i < n; i++) offsets[i] = r32(p + 12 + i * 4);
        *offsetsOut = offsets;
        return (int)n;
    }
    unsigned *offsets = malloc(sizeof(unsigned));
    if (offsets == NULL) return 0;
    offsets[0] = 0;
    *offsetsOut = offsets;
    return 1;
}

/* Table directory entry for a face; returns offset and length or false. */
static bool faceTable(CFDataRef data, unsigned face, const char *tag, unsigned *offset, unsigned *length) {
    CFIndex len = CFDataGetLength(data);
    const unsigned char *p = CFDataGetBytePtr(data);
    if ((CFIndex)(face + 12) > len) return false;
    unsigned num = r16(p + face + 4);
    if ((CFIndex)(face + 12 + num * 16) > len) return false;
    for (unsigned i = 0; i < num; i++) {
        const unsigned char *rec = p + face + 12 + i * 16;
        if (memcmp(rec, tag, 4) != 0) continue;
        unsigned off = r32(rec + 8), ln = r32(rec + 12);
        if ((CFIndex)off + ln > len) return false;
        if (offset) *offset = off;
        if (length) *length = ln;
        return true;
    }
    return false;
}

static CFStringRef copyNameEntry(CFDataRef data, unsigned face, unsigned nameID) {
    unsigned off, len;
    if (!faceTable(data, face, "name", &off, &len)) return NULL;
    const unsigned char *p = CFDataGetBytePtr(data);
    const unsigned char *t = p + off;
    if (len < 6) return NULL;
    unsigned count = r16(t + 2), stringOffset = r16(t + 4);
    CFStringRef result = NULL;
    int bestScore = -1;
    for (unsigned i = 0; i < count; i++) {
        const unsigned char *r = t + 6 + i * 12;
        if ((unsigned char *)(r + 12) > t + len) break;
        unsigned platform = r16(r), language = r16(r + 4), id = r16(r + 6);
        unsigned slen = r16(r + 8), soff = r16(r + 10);
        if (id != nameID) continue;
        if (stringOffset + soff + slen > len) continue;
        int score = 0;
        if (platform == 3 && language == 0x409) score = 3;
        else if (platform == 0) score = 2;
        else if (platform == 1 && language == 0) score = 2;
        else if (platform == 3) score = 1;
        else if (platform == 1) score = 1;
        else continue;
        if (score <= bestScore) continue;
        const unsigned char *bytes = t + stringOffset + soff;
        CFStringRef s = NULL;
        if (platform == 1) {
            char *c = malloc(slen + 1);
            if (c) {
                memcpy(c, bytes, slen);
                c[slen] = 0;
                s = CFStringCreateWithCString(NULL, c, kCFStringEncodingMacRoman);
                free(c);
            }
        } else {
            unichar *u = malloc((slen / 2 + 1) * sizeof(unichar));
            if (u) {
                for (unsigned k = 0; k + 1 < slen; k += 2) u[k / 2] = (unichar)((bytes[k] << 8) | bytes[k + 1]);
                s = CFStringCreateWithCharacters(NULL, u, slen / 2);
                free(u);
            }
        }
        if (s) {
            if (result) CFRelease(result);
            result = s;
            bestScore = score;
        }
    }
    return result;
}

static CFStringRef copyPostScriptName(CFDataRef data, unsigned face) {
    CFStringRef name = copyNameEntry(data, face, _EdenNameIDPostScript);
    if (name) return name;
    name = copyNameEntry(data, face, _EdenNameIDFull);
    if (name) return name;
    return copyNameEntry(data, face, _EdenNameIDFamily);
}

static CFStringRef copyFamilyName(CFDataRef data, unsigned face) {
    CFStringRef name = copyNameEntry(data, face, _EdenNameIDTypographyFamily);
    if (name) return name;
    return copyNameEntry(data, face, _EdenNameIDFamily);
}

static int fontFormat(CFDataRef data, unsigned face) {
    const unsigned char *p = CFDataGetBytePtr(data);
    CFIndex len = CFDataGetLength(data);
    if ((CFIndex)face + 4 > len) return 0;
    unsigned version = r32(p + face);
    if (version == 0x4f54544f) return 1;   /* OTTO: OpenType PostScript */
    if (version == 0x74797031) return 4;   /* typ1: PostScript */
    if (version == 0x74746366) return 2;   /* ttcf (host: 2 for Inter.ttc) */
    if (version == 0x74727565) return 3;   /* true */
    if (version == 0x00010000) {
        unsigned off, l;
        if (faceTable(data, face, "GSUB", &off, &l) || faceTable(data, face, "GPOS", &off, &l)) return 2;
        return 3;
    }
    return 0;
}

static CGFontRef createCGFont(CFDataRef data, unsigned face) {
    if (face != 0) return NULL;
    /* CGFont has no face index: a collection only resolves as a descriptor. */
    if (CFDataGetLength(data) >= 4 && memcmp(CFDataGetBytePtr(data), "ttcf", 4) == 0) return NULL;
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(data);
    if (provider == NULL) return NULL;
    CGFontRef font = CGFontCreateWithDataProvider(provider);
    CGDataProviderRelease(provider);
    return font;
}

static CTFontDescriptorRef createDescriptor(CFDataRef data, unsigned face, CFURLRef url) {
    CFStringRef name = copyPostScriptName(data, face);
    if (name == NULL) return NULL;
    NSMutableDictionary *attrs = [NSMutableDictionary dictionary];
    [attrs setObject:(id)name forKey:(id)kCTFontNameAttribute];
    CFRelease(name);
    _EdenCTFontDescriptor *desc = [[_EdenCTFontDescriptor alloc] initWithAttributes:(CFDictionaryRef)attrs];
    [desc setURL:url];
    [desc setFormat:fontFormat(data, face)];
    CGFontRef cg = createCGFont(data, face);
    if (cg) { [desc setSourceCGFont:cg]; CGFontRelease(cg); }
    return (CTFontDescriptorRef)desc;
}

CTFontDescriptorRef CTFontManagerCreateFontDescriptorFromData(CFDataRef data) {
    if (data == NULL) return NULL;
    return createDescriptor(data, 0, NULL);
}

CFArrayRef CTFontManagerCreateFontDescriptorsFromData(CFDataRef data) {
    if (data == NULL) return NULL;
    unsigned *offsets = NULL;
    int count = faceOffsets(data, &offsets);
    if (count <= 0) return NULL;
    CFMutableArrayRef result = CFArrayCreateMutable(NULL, count, &kCFTypeArrayCallBacks);
    for (int i = 0; i < count; i++) {
        CTFontDescriptorRef desc = createDescriptor(data, offsets[i], NULL);
        if (desc) { CFArrayAppendValue(result, desc); CFRelease(desc); }
    }
    free(offsets);
    return result;
}

CFArrayRef CTFontManagerCreateFontDescriptorsFromURL(CFURLRef url) {
    NSString *path = _EdenCopyFontURLPath(url);
    if (path == nil) return NULL;
    NSData *data = [NSData dataWithContentsOfFile:path];
    if (data == nil) return NULL;
    unsigned *offsets = NULL;
    int count = faceOffsets((CFDataRef)data, &offsets);
    if (count <= 0) return NULL;
    CFMutableArrayRef result = CFArrayCreateMutable(NULL, count, &kCFTypeArrayCallBacks);
    for (int i = 0; i < count; i++) {
        CTFontDescriptorRef desc = createDescriptor((CFDataRef)data, offsets[i], url);
        if (desc) { CFArrayAppendValue(result, desc); CFRelease(desc); }
    }
    free(offsets);
    return result;
}

static NSArray *fontDirectories(void) {
    return [NSArray arrayWithObjects:
        @"/System/Library/Fonts",
        @"/System/Library/Frameworks/CoreText.framework/Resources/Fonts",
        @"/Library/Fonts",
        [@"~/Library/Fonts" stringByExpandingTildeInPath],
        nil];
}


NSArray *_EdenCopyInstalledFontPaths(void);

/* True when an installed or process-registered font file actually carries
   this exact family name. Alias tables must not replace a real app font. */
static bool exactInstalledOrRegisteredFamily(NSString *family) {
    if (family == nil) return false;
    if (sInstalledFamilyNames == nil) {
        NSMutableSet *families = [[NSMutableSet alloc] init];
        for (NSString *path in _EdenCopyInstalledFontPaths()) {
            NSData *data = [[NSData alloc] initWithContentsOfFile:path];
            if (data == nil) continue;
            unsigned *offsets = NULL;
            int count = faceOffsets((CFDataRef)data, &offsets);
            for (int i = 0; i < count; i++) {
                CFStringRef fam = copyFamilyName((CFDataRef)data, offsets[i]);
                if (fam) {
                    [families addObject:(id)fam];
                    CFRelease(fam);
                }
            }
            free(offsets);
            [data release];
        }
        sInstalledFamilyNames = [families copy];
        [families release];
    }
    if ([sInstalledFamilyNames containsObject:family]) return true;
    initState();
    for (NSString *path in sRegisteredURLs) {
        NSData *data = [[NSData alloc] initWithContentsOfFile:path];
        if (data == nil) continue;
        unsigned *offsets = NULL;
        int count = faceOffsets((CFDataRef)data, &offsets);
        bool match = false;
        for (int i = 0; i < count; i++) {
            CFStringRef fam = copyFamilyName((CFDataRef)data, offsets[i]);
            if (fam) {
                if (CFEqual(fam, (CFStringRef)family)) match = true;
                CFRelease(fam);
            }
            if (match) break;
        }
        free(offsets);
        [data release];
        if (match) return true;
    }
    return false;
}

/* macOS system font families map onto the installed substitutes; the
   Onyx2D font lookup applies the same table. An exact installed/registered
   family always wins over a substitute; "inter" matches only exactly. */
static NSString *canonicalFamilyName(NSString *family) {
    if (family == nil) return nil;
    if (exactInstalledOrRegisteredFamily(family)) return family;
    NSString *normalized = [[family lowercaseString] stringByReplacingOccurrencesOfString:@" " withString:@""];
    normalized = [normalized stringByReplacingOccurrencesOfString:@"-" withString:@""];
    static const struct { const char *prefix; const char *substitute; } table[] = {
        { ".applesystemuifontmonospaced", "JetBrains Mono" },
        { ".sfnsmono", "JetBrains Mono" },
        { ".sfuimono", "JetBrains Mono" },
        { "uimonospace", "JetBrains Mono" },
        { "monospace", "JetBrains Mono" },
        { "menlo", "DejaVu Sans Mono" },
        { "monaco", "DejaVu Sans Mono" },
        { "sfmono", "JetBrains Mono" },
        { "andalemono", "JetBrains Mono" },
        { "interdisplay", "Inter Variable" },
        { ".sfnsdisplay", "Inter Variable" },
        { ".sfuidisplay", "Inter Variable" },
        /* EdenOS ships InterVariable.ttf, whose family name is "Inter Variable".
           Without this the descriptor lookup for "Inter" misses and CTFont
           falls back to Helvetica/Liberation Sans for weighted UI fonts. */
        { "inter", "Inter Variable" },
        { ".applesystemuifont", "Inter Variable" },
        { ".sfns", "Inter Variable" },
        { ".sfui", "Inter Variable" },
        { "sfpro", "Inter Variable" },
        { "sanfrancisco", "Inter Variable" },
        { "systemui", "Inter Variable" },
        { "uisansserif", "Inter Variable" },
        { "sansserif", "Inter Variable" },
        { "lucidagrande", "Inter Variable" },
        { "geneva", "Inter Variable" },
        { "helvetica", "Liberation Sans" },
        { "arial", "Liberation Sans" },
        { "nimbussans", "Liberation Sans" },
        { "newyork", "Source Serif 4" },
        { "uiserif", "Source Serif 4" },
        { "sourceserif", "Source Serif 4" },
        { "serif", "Liberation Serif" },
        { "times", "Liberation Serif" },
        { "georgia", "Liberation Serif" },
        { "nimbusroman", "Liberation Serif" },
        { "courier", "Liberation Mono" },
        { "nimbusmono", "Liberation Mono" },
        { "applecoloremoji", "Noto Color Emoji" },
        { "edencoloremoji", "Noto Color Emoji" },
        { "notocoloremoji", "Noto Color Emoji" },
        { "emoji", "Noto Color Emoji" },
        { "dejavusansmono", "DejaVu Sans Mono" },
        { "dejavusans", "DejaVu Sans" },
        { "notosanssymbols", "Noto Sans Symbols 2" },
        { "kohinoordevanagari", "Noto Sans Devanagari" },
        { "devanagarisangammn", "Noto Sans Devanagari" },
        { "devanagarimt", "Noto Sans Devanagari" },
        { "kohinoorbangla", "Noto Sans Bengali" },
        { "banglasangammn", "Noto Sans Bengali" },
        { "banglamn", "Noto Sans Bengali" },
        { "kohinoortelugu", "Noto Sans Telugu" },
        { "telugusangammn", "Noto Sans Telugu" },
        { "telugumn", "Noto Sans Telugu" },
        { "tamilsangammn", "Noto Sans Tamil" },
        { "tamilmn", "Noto Sans Tamil" },
        { "inaimathi", "Noto Sans Tamil" },
        { "kohinoorgujarati", "Noto Sans Gujarati" },
        { "gujaratisangammn", "Noto Sans Gujarati" },
        { "gujaratimt", "Noto Sans Gujarati" },
        { "kannadasangammn", "Noto Sans Kannada" },
        { "kannadamn", "Noto Sans Kannada" },
        { "malayalamsangammn", "Noto Sans Malayalam" },
        { "malayalammn", "Noto Sans Malayalam" },
        { "gurmukhisangammn", "Noto Sans Gurmukhi" },
        { "gurmukhimn", "Noto Sans Gurmukhi" },
        { "gurmukhimt", "Noto Sans Gurmukhi" },
    };
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        const char *prefix = table[i].prefix;
        if (strcmp(prefix, "inter") == 0) {
            if ([normalized isEqualToString:@"inter"])
                return [NSString stringWithUTF8String:table[i].substitute];
            continue;
        }
        if ([normalized hasPrefix:[NSString stringWithUTF8String:prefix]])
            return [NSString stringWithUTF8String:table[i].substitute];
    }
    return family;
}

static bool fontFileExtension(NSString *path) {
    NSString *ext = [[path pathExtension] lowercaseString];
    return [ext isEqualToString:@"ttf"] || [ext isEqualToString:@"otf"] || [ext isEqualToString:@"ttc"] || [ext isEqualToString:@"dfont"];
}

NSArray *_EdenCopyInstalledFontPaths(void) {
    NSMutableArray *paths = [NSMutableArray array];
    for (NSString *dir in fontDirectories()) {
        DIR *dh = opendir([dir UTF8String]);
        if (dh == NULL) continue;
        struct dirent *ent;
        while ((ent = readdir(dh)) != NULL) {
            if (ent->d_name[0] == '.') continue;
            NSString *path = [dir stringByAppendingPathComponent:[NSString stringWithUTF8String:ent->d_name]];
            if (fontFileExtension(path)) [paths addObject:path];
        }
        closedir(dh);
    }
    return paths;
}

/* Names of every face in every font file under the standard directories. */
static void collectInstalled(bool wantFamilies, bool wantURLs, NSMutableArray *names, NSMutableArray *urls) {
    for (NSString *path in _EdenCopyInstalledFontPaths()) {
        NSData *data = [[NSData alloc] initWithContentsOfFile:path];
        if (data == nil) continue;
        if (wantURLs && urls) [urls addObject:[NSURL fileURLWithPath:path]];
        if (!wantFamilies && names == NULL) { [data release]; continue; }
        unsigned *offsets = NULL;
        int count = faceOffsets((CFDataRef)data, &offsets);
        for (int i = 0; i < count; i++) {
            CFStringRef n = wantFamilies ? copyFamilyName((CFDataRef)data, offsets[i]) : copyPostScriptName((CFDataRef)data, offsets[i]);
            if (n) {
                if (names && ![names containsObject:(id)n]) [names addObject:(id)n];
                CFRelease(n);
            }
        }
        free(offsets);
        [data release];
    }
}

CFArrayRef CTFontManagerCopyAvailablePostScriptNames(void) {
    initState();
    NSMutableArray *names = [NSMutableArray array];
    collectInstalled(false, false, names, NULL);
    for (NSString *path in sRegisteredURLs) {
        NSData *data = [NSData dataWithContentsOfFile:path];
        if (data == nil) continue;
        CFStringRef n = copyPostScriptName((CFDataRef)data, 0);
        if (n) { if (![names containsObject:(id)n]) [names addObject:(id)n]; CFRelease(n); }
    }
    for (NSValue *value in sRegisteredGraphics) {
        CGFontRef font = (CGFontRef)[value pointerValue];
        CFStringRef n = CGFontCopyFullName(font);
        if (n) { if (![names containsObject:(id)n]) [names addObject:(id)n]; CFRelease(n); }
    }
    return (CFArrayRef)[names copy];
}

CFArrayRef CTFontManagerCopyAvailableFontFamilyNames(void) {
    initState();
    NSMutableArray *names = [NSMutableArray array];
    collectInstalled(true, false, names, NULL);
    /* Expose standard macOS Indic system family aliases when their OFL
       Noto Sans peer is installed so unmodified macOS apps that look up
       families by macOS name (and resolve them through canonicalFamilyName)
       discover script coverage without shipping proprietary fonts. */
    static const struct { const char *noto; const char *macosAlias; } kIndicAliases[] = {
        { "Noto Sans Devanagari", "Kohinoor Devanagari" },
        { "Noto Sans Bengali",    "Kohinoor Bangla" },
        { "Noto Sans Telugu",     "Kohinoor Telugu" },
        { "Noto Sans Tamil",      "Tamil Sangam MN" },
        { "Noto Sans Gujarati",   "Kohinoor Gujarati" },
        { "Noto Sans Kannada",    "Kannada Sangam MN" },
        { "Noto Sans Malayalam",  "Malayalam Sangam MN" },
        { "Noto Sans Gurmukhi",   "Gurmukhi MN" },
    };
    for (size_t i = 0; i < sizeof(kIndicAliases) / sizeof(kIndicAliases[0]); i++) {
        NSString *noto = [NSString stringWithUTF8String:kIndicAliases[i].noto];
        NSString *alias = [NSString stringWithUTF8String:kIndicAliases[i].macosAlias];
        if ([names containsObject:noto] && ![names containsObject:alias])
            [names addObject:alias];
    }
    for (NSString *path in sRegisteredURLs) {
        NSData *data = [NSData dataWithContentsOfFile:path];
        if (data == nil) continue;
        CFStringRef n = copyFamilyName((CFDataRef)data, 0);
        if (n) { if (![names containsObject:(id)n]) [names addObject:(id)n]; CFRelease(n); }
    }
    for (NSValue *value in sRegisteredGraphics) {
        CGFontRef font = (CGFontRef)[value pointerValue];
        CFStringRef n = CGFontCopyFullName(font);
        if (n) { if (![names containsObject:(id)n]) [names addObject:(id)n]; CFRelease(n); }
    }
    return (CFArrayRef)[names copy];
}

CFArrayRef CTFontManagerCopyAvailableFontURLs(void) {
    initState();
    NSMutableArray *urls = [NSMutableArray array];
    collectInstalled(false, true, NULL, urls);
    for (NSString *path in sRegisteredURLs) {
        NSURL *url = [NSURL fileURLWithPath:path];
        if (![urls containsObject:url]) [urls addObject:url];
    }
    return (CFArrayRef)[urls copy];
}

/* A matched descriptor stores only the PostScript name, as the host does;
   the URL, format and source font are object state, and the remaining
   attributes are derived from the font on demand. */
static CTFontDescriptorRef createMatchedDescriptor(CFDataRef data, unsigned face, CFURLRef url) {
    CFStringRef name = copyPostScriptName(data, face);
    if (name == NULL) return NULL;
    NSMutableDictionary *attrs = [NSMutableDictionary dictionary];
    [attrs setObject:(id)name forKey:(id)kCTFontNameAttribute];
    CFRelease(name);
    _EdenCTFontDescriptor *desc = [[_EdenCTFontDescriptor alloc] initWithAttributes:(CFDictionaryRef)attrs];
    [desc setURL:url];
    [desc setFormat:fontFormat(data, face)];
    CGFontRef cg = createCGFont(data, face);
    if (cg) { [desc setSourceCGFont:cg]; CGFontRelease(cg); }
    return (CTFontDescriptorRef)desc;
}

/* Host probe: plural matching searches the installed fonts by family and
   PostScript name and returns NULL when nothing matches; it never resolves
   the descriptor's own font file (a data-provider descriptor does not match
   itself unless the font is installed). An empty query returns every
   available font, while a query with other keys but no family/name returns
   NULL. */
CFArrayRef _EdenCTFontManagerCreateMatchingDescriptors(CFDictionaryRef query) {
    if (query == NULL) return NULL;
    CFTypeRef family = CFDictionaryGetValue(query, kCTFontFamilyNameAttribute);
    CFTypeRef name = CFDictionaryGetValue(query, kCTFontNameAttribute);
    bool all = CFDictionaryGetCount(query) == 0;
    if (!all && family == NULL && name == NULL) return NULL;
    if (family != NULL && CFGetTypeID(family) == CFStringGetTypeID())
        family = (CFTypeRef)canonicalFamilyName((NSString *)family);
    initState();
    CFMutableArrayRef result = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    NSMutableArray *paths = [NSMutableArray arrayWithArray:_EdenCopyInstalledFontPaths()];
    [paths addObjectsFromArray:sRegisteredURLs];
    for (NSString *path in paths) {
        NSData *data = [[NSData alloc] initWithContentsOfFile:path];
        if (data == nil) continue;
        CFURLRef url = CFURLCreateWithFileSystemPath(NULL, (CFStringRef)path, kCFURLPOSIXPathStyle, false);
        unsigned *offsets = NULL;
        int count = faceOffsets((CFDataRef)data, &offsets);
        for (int i = 0; i < count; i++) {
            bool ok = true;
            CFStringRef fam = NULL, ps = NULL;
            if (!all) {
                fam = copyFamilyName((CFDataRef)data, offsets[i]);
                ps = copyPostScriptName((CFDataRef)data, offsets[i]);
                if (family && (fam == NULL || !CFEqual(fam, family))) ok = false;
                if (name && (ps == NULL || !CFEqual(ps, name))) ok = false;
            }
            if (ok) {
                CTFontDescriptorRef desc = createMatchedDescriptor((CFDataRef)data, offsets[i], url);
                if (desc) {
                    CFArrayAppendValue(result, desc);
                    CFRelease(desc);
                }
            }
            if (fam) CFRelease(fam);
            if (ps) CFRelease(ps);
        }
        free(offsets);
        if (url) CFRelease(url);
        [data release];
    }
    if (!all && CFArrayGetCount(result) == 0) { CFRelease(result); return NULL; }
    return result;
}

CFComparisonResult CTFontManagerCompareFontFamilyNames(CFStringRef family1, CFStringRef family2, void *context) {
    (void)context;
    if (family1 == NULL || family2 == NULL) return kCFCompareEqualTo;
    return CFStringCompare(family1, family2, 0);
}

NSArray *_EdenCopyRegisteredFontPaths(void) {
    initState();
    return [sRegisteredURLs copy];
}

bool CTFontManagerRegisterFontsForURL(CFURLRef fontURL, CTFontManagerScope scope, CFErrorRef *error) {
    (void)error;
    if (fontURL == NULL) return false;
    if (scope != kCTFontManagerScopeProcess) {
        static int warned = 0;
        if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] CTFontManagerRegisterFontsForURL scope=%u\n", (unsigned)scope); }
        return false;
    }
    initState();
    NSString *path = _EdenCopyFontURLPath(fontURL);
    if (path == nil) return false;
    if ([sRegisteredURLs containsObject:path]) return false;
    [sRegisteredURLs addObject:path];
    return true;
}

bool CTFontManagerUnregisterFontsForURL(CFURLRef fontURL, CTFontManagerScope scope, CFErrorRef *error) {
    (void)error;
    if (fontURL == NULL || scope != kCTFontManagerScopeProcess) return false;
    initState();
    NSString *path = _EdenCopyFontURLPath(fontURL);
    if (path == nil) return false;
    bool found = [sRegisteredURLs containsObject:path];
    if (found) [sRegisteredURLs removeObject:path];
    return found;
}

bool CTFontManagerRegisterFontsForURLs(CFArrayRef fontURLs, CTFontManagerScope scope, CFArrayRef *errors) {
    (void)errors;
    if (fontURLs == NULL) return false;
    bool all = true;
    for (CFIndex i = 0; i < CFArrayGetCount(fontURLs); i++)
        if (!CTFontManagerRegisterFontsForURL((CFURLRef)CFArrayGetValueAtIndex(fontURLs, i), scope, NULL)) all = false;
    return all;
}

bool CTFontManagerUnregisterFontsForURLs(CFArrayRef fontURLs, CTFontManagerScope scope, CFArrayRef *errors) {
    (void)errors;
    if (fontURLs == NULL) return false;
    bool all = true;
    for (CFIndex i = 0; i < CFArrayGetCount(fontURLs); i++)
        if (!CTFontManagerUnregisterFontsForURL((CFURLRef)CFArrayGetValueAtIndex(fontURLs, i), scope, NULL)) all = false;
    return all;
}

/* ---- blocks-based registration (macOS 10.15) ---- */

static CFErrorRef _EdenCreateFontManagerError(CFIndex code, CFStringRef domain, CFTypeRef item, CFStringRef itemKey, CFStringRef description, CFStringRef reason) {
    CFMutableDictionaryRef info = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    /* Apple's errors carry a CFArray of the failing URLs/descriptors, not the
       item itself (CTFontManager.h: "Each error will contain a CFArray"). */
    if (item && itemKey) {
        CFArrayRef items = CFArrayCreate(NULL, (const void **)&item, 1, &kCFTypeArrayCallBacks);
        if (items) {
            CFDictionarySetValue(info, itemKey, items);
            CFRelease(items);
        }
    }
    if (description) CFDictionarySetValue(info, CFSTR("NSLocalizedDescription"), description);
    if (reason) CFDictionarySetValue(info, CFSTR("NSLocalizedFailureReason"), reason);
    CFErrorRef error = CFErrorCreate(NULL, domain, code, info);
    CFRelease(info);
    return error;
}

static void _EdenAppendFontManagerError(CFMutableArrayRef errors, CFIndex code, CFStringRef domain, CFTypeRef item, CFStringRef itemKey) {
    CFStringRef description = NULL, reason = NULL;
    if (CFEqual(domain, kCTFontManagerErrorDomain)) {
        switch (code) {
            case kCTFontManagerErrorFileNotFound:
                description = CFSTR("The file does not exist at the specified URL.");
                reason = CFSTR("Font registration was unsuccessful.");
                break;
            case kCTFontManagerErrorUnrecognizedFormat:
                description = CFSTR("The file is not a recognized or supported font file format.");
                reason = CFSTR("Font registration was unsuccessful.");
                break;
            case kCTFontManagerErrorAlreadyRegistered:
                description = CFSTR("The file has already been registered in the specified scope.");
                reason = CFSTR("Font registration was unsuccessful.");
                break;
            case kCTFontManagerErrorNotRegistered:
                description = CFSTR("The file is not registered in the specified scope.");
                reason = CFSTR("Font unregistration was unsuccessful.");
                break;
            default:
                break;
        }
    }
    CFErrorRef error = _EdenCreateFontManagerError(code, domain, item, itemKey, description, reason);
    if (error) {
        CFArrayAppendValue(errors, error);
        CFRelease(error);
    }
}

/* Host probe: errors come one per input item, in input order; a repeated URL
   registers on the first pass and reports already-registered on the second. */
static void _EdenRegisterFontPath(NSString *path, CFTypeRef item, CFStringRef itemKey, CFMutableArrayRef errors) {
    initState();
    if (path != nil && [sRegisteredURLs containsObject:path]) {
        _EdenAppendFontManagerError(errors, kCTFontManagerErrorAlreadyRegistered, kCTFontManagerErrorDomain, item, itemKey);
        return;
    }
    if (path == nil || access([path fileSystemRepresentation], F_OK) != 0) {
        _EdenAppendFontManagerError(errors, kCTFontManagerErrorFileNotFound, kCTFontManagerErrorDomain, item, itemKey);
        return;
    }
    NSData *data = [NSData dataWithContentsOfFile:path];
    unsigned *offsets = NULL;
    int faces = data ? faceOffsets((CFDataRef)data, &offsets) : 0;
    free(offsets);
    if (faces <= 0) {
        _EdenAppendFontManagerError(errors, kCTFontManagerErrorUnrecognizedFormat, kCTFontManagerErrorDomain, item, itemKey);
        return;
    }
    [sRegisteredURLs addObject:path];
}

static void _EdenUnregisterFontPath(NSString *path, CFTypeRef item, CFStringRef itemKey, CFMutableArrayRef errors) {
    initState();
    if (path != nil && [sRegisteredURLs containsObject:path]) {
        [sRegisteredURLs removeObject:path];
        return;
    }
    _EdenAppendFontManagerError(errors, kCTFontManagerErrorNotRegistered, kCTFontManagerErrorDomain, item, itemKey);
}

static void _EdenAppendURLOrDescriptor(CFMutableArrayRef errors, CFTypeRef item, CFStringRef itemKey, bool unregister) {
    CFURLRef url = NULL;
    if (itemKey == kCTFontManagerErrorFontDescriptorsKey) {
        CTFontDescriptorRef descriptor = (CTFontDescriptorRef)item;
        url = descriptor ? (CFURLRef)CTFontDescriptorCopyAttribute(descriptor, kCTFontURLAttribute) : NULL;
        if (url == NULL) {
            _EdenAppendFontManagerError(errors, kCTFontManagerErrorInsufficientInfo, kCTFontManagerErrorDomain, item, itemKey);
            return;
        }
    } else if (itemKey == kCTFontManagerErrorFontURLsKey) {
        url = (CFURLRef)CFRetain(item);
    }
    if (url == NULL) return;
    /* In the guest CFURLGetString(NSURL) has no file:// prefix even for file
       URLs, so fall back to NSURL -isFileURL there (same reason as
       _EdenCopyFontURLPath). */
    CFStringRef string = CFURLGetString(url);
    bool isFile = string != NULL && CFStringHasPrefix(string, CFSTR("file://"));
    if (!isFile && [(id)url respondsToSelector:@selector(isFileURL)]) isFile = [(id)url isFileURL] ? true : false;
    if (!isFile) {
        /* Host probe: one non-file URL yields an invalid-data error and a
           parameter error, each carrying the URL. */
        _EdenAppendFontManagerError(errors, kCTFontManagerErrorInvalidFontData, kCTFontManagerErrorDomain, item, itemKey);
        _EdenAppendFontManagerError(errors, -50, kCFErrorDomainOSStatus, item, itemKey);
        CFRelease(url);
        return;
    }
    NSString *path = _EdenCopyFontURLPath(url);
    if (unregister) _EdenUnregisterFontPath(path, item, itemKey, errors);
    else _EdenRegisterFontPath(path, item, itemKey, errors);
    CFRelease(url);
}

static void _EdenRegisterOrUnregisterItems(CFArrayRef items, CTFontManagerScope scope, bool unregister, CFStringRef itemKey, bool (^handler)(CFArrayRef, bool)) {
    initState();
    if (items == NULL) return;
    CFIndex count = CFArrayGetCount(items);
    if (count == 0 && itemKey == kCTFontManagerErrorFontDescriptorsKey) {
        /* Host probe: an empty descriptor array never calls the handler. */
        return;
    }
    CFMutableArrayRef errors = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    if (count == 0) {
        /* Host probe: an empty URL array reports EINVAL once. */
        _EdenAppendFontManagerError(errors, EINVAL, kCFErrorDomainPOSIX, NULL, NULL);
    } else if (scope == kCTFontManagerScopeProcess || unregister) {
        for (CFIndex i = 0; i < count; i++)
            _EdenAppendURLOrDescriptor(errors, CFArrayGetValueAtIndex(items, i), itemKey, unregister);
    } else if (scope == kCTFontManagerScopeNone) {
        for (CFIndex i = 0; i < count; i++)
            _EdenAppendFontManagerError(errors, -50, kCFErrorDomainOSStatus, CFArrayGetValueAtIndex(items, i), itemKey);
    } else {
        static int warned = 0;
        if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] CTFontManager registration scope=%u\n", (unsigned)scope); }
        for (CFIndex i = 0; i < count; i++)
            _EdenAppendFontManagerError(errors, kCTFontManagerErrorUnsupportedScope, kCTFontManagerErrorDomain, CFArrayGetValueAtIndex(items, i), itemKey);
    }
    if (handler) handler(errors, true);
    CFRelease(errors);
}

void CTFontManagerRegisterFontURLs(CFArrayRef fontURLs, CTFontManagerScope scope, bool enabled, bool (^registrationHandler)(CFArrayRef errors, bool done)) {
    /* Host probe: process-scope matching ignores enabled (a disabled
       registration still resolves and CTFontManagerGetScopeForURL says
       process). */
    (void)enabled;
    _EdenRegisterOrUnregisterItems(fontURLs, scope, false, kCTFontManagerErrorFontURLsKey, registrationHandler);
}

void CTFontManagerUnregisterFontURLs(CFArrayRef fontURLs, CTFontManagerScope scope, bool (^registrationHandler)(CFArrayRef errors, bool done)) {
    _EdenRegisterOrUnregisterItems(fontURLs, scope, true, kCTFontManagerErrorFontURLsKey, registrationHandler);
}

void CTFontManagerRegisterFontDescriptors(CFArrayRef fontDescriptors, CTFontManagerScope scope, bool enabled, bool (^registrationHandler)(CFArrayRef errors, bool done)) {
    (void)enabled;
    _EdenRegisterOrUnregisterItems(fontDescriptors, scope, false, kCTFontManagerErrorFontDescriptorsKey, registrationHandler);
}

void CTFontManagerUnregisterFontDescriptors(CFArrayRef fontDescriptors, CTFontManagerScope scope, bool (^registrationHandler)(CFArrayRef errors, bool done)) {
    _EdenRegisterOrUnregisterItems(fontDescriptors, scope, true, kCTFontManagerErrorFontDescriptorsKey, registrationHandler);
}

bool CTFontManagerRegisterGraphicsFont(CGFontRef font, CFErrorRef *error) {
    (void)error;
    if (font == NULL) return false;
    initState();
    NSValue *value = [NSValue valueWithPointer:font];
    for (NSValue *existing in sRegisteredGraphics) if ([existing pointerValue] == (void *)font) return false;
    CGFontRetain(font);
    [sRegisteredGraphics addObject:value];
    return true;
}

bool CTFontManagerUnregisterGraphicsFont(CGFontRef font, CFErrorRef *error) {
    (void)error;
    if (font == NULL) return false;
    initState();
    for (NSUInteger i = 0; i < [sRegisteredGraphics count]; i++) {
        NSValue *existing = [sRegisteredGraphics objectAtIndex:i];
        if ([existing pointerValue] == (void *)font) {
            CGFontRelease(font);
            [sRegisteredGraphics removeObjectAtIndex:i];
            return true;
        }
    }
    return false;
}

void CTFontManagerEnableFontDescriptors(CFArrayRef descriptors, bool enable) {
    (void)descriptors; (void)enable;
    static int warned = 0;
    if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] CTFontManagerEnableFontDescriptors\n"); }
}

CTFontManagerScope CTFontManagerGetScopeForURL(CFURLRef fontURL) {
    /* Host probe: process scope for a URL registered by any API (even a
       disabled registration), none otherwise. */
    if (fontURL == NULL) return kCTFontManagerScopeNone;
    initState();
    NSString *path = _EdenCopyFontURLPath(fontURL);
    if (path != nil && [sRegisteredURLs containsObject:path]) return kCTFontManagerScopeProcess;
    return kCTFontManagerScopeNone;
}

bool CTFontManagerIsSupportedFont(CFURLRef fontURL) {
    /* Host probe (tools/tests/F64-probe/F64-ctprobe.m): macOS returns false
       for TTF/TTC/OTF files, system fonts, a just-registered font, non-font
       data and missing files. No input returning true is established yet. */
    (void)fontURL;
    static bool reported = false;
    if (!reported) {
        reported = true;
        fprintf(stderr, "[EDEN-UNIMPL] CTFontManagerIsSupportedFont\n");
    }
    return false;
}

void CTFontManagerSetAutoActivationSetting(CFStringRef bundleIdentifier, CTFontManagerAutoActivationSetting setting) {
    initState();
    NSString *key = bundleIdentifier ? (NSString *)bundleIdentifier : @"";
    [sAutoActivation setObject:[NSNumber numberWithUnsignedInt:(unsigned)setting] forKey:key];
}

CTFontManagerAutoActivationSetting CTFontManagerGetAutoActivationSetting(CFStringRef bundleIdentifier) {
    initState();
    if (bundleIdentifier == NULL) return kCTFontManagerAutoActivationDisabled;
    NSNumber *value = [sAutoActivation objectForKey:(NSString *)bundleIdentifier];
    return value ? (CTFontManagerAutoActivationSetting)[value unsignedIntValue] : kCTFontManagerAutoActivationDefault;
}

static NSMutableDictionary *sInstalledPSNameToPath = nil;

static void _EdenEnsureInstalledPSIndex(void) {
    if (sInstalledPSNameToPath != nil) return;
    sInstalledPSNameToPath = [[NSMutableDictionary alloc] init];
    for (NSString *path in _EdenCopyInstalledFontPaths()) {
        NSData *data = [[NSData alloc] initWithContentsOfFile:path];
        if (data == nil) continue;
        unsigned *offsets = NULL;
        int count = faceOffsets((CFDataRef)data, &offsets);
        for (int i = 0; i < count; i++) {
            CFStringRef ps = copyPostScriptName((CFDataRef)data, offsets[i]);
            if (ps != NULL) {
                if ([sInstalledPSNameToPath objectForKey:(id)ps] == nil)
                    [sInstalledPSNameToPath setObject:path forKey:(id)ps];
                CFRelease(ps);
            }
        }
        free(offsets);
        [data release];
    }
}

CFStringRef _EdenCTFontManagerCopyPostScriptNameForData(CFDataRef data, unsigned face) {
    if (data == NULL) return NULL;
    return copyPostScriptName(data, face);
}

CFURLRef _EdenCTFontManagerCopyURLForPostScriptName(CFStringRef psName) {
    if (psName == NULL) return NULL;
    initState();
    for (NSString *path in sRegisteredURLs) {
        NSData *data = [NSData dataWithContentsOfFile:path];
        if (data == nil) continue;
        CFStringRef ps = copyPostScriptName((CFDataRef)data, 0);
        if (ps == NULL) continue;
        bool match = CFEqual(ps, psName);
        CFRelease(ps);
        if (match)
            return CFURLCreateWithFileSystemPath(NULL, (CFStringRef)path, kCFURLPOSIXPathStyle, false);
    }
    _EdenEnsureInstalledPSIndex();
    NSString *path = [sInstalledPSNameToPath objectForKey:(id)psName];
    if (path != nil)
        return CFURLCreateWithFileSystemPath(NULL, (CFStringRef)path, kCFURLPOSIXPathStyle, false);
    return NULL;
}

CGFontRef _EdenCTFontManagerCopyFontForName(CFStringRef name) {
    if (name == NULL) return NULL;
    initState();
    for (NSString *path in sRegisteredURLs) {
        NSData *data = [NSData dataWithContentsOfFile:path];
        if (data == nil) continue;
        CFStringRef ps = copyPostScriptName((CFDataRef)data, 0);
        if (ps == NULL) continue;
        bool match = CFEqual(ps, name);
        CFRelease(ps);
        if (match) return createCGFont((CFDataRef)data, 0);
    }
    for (NSValue *value in sRegisteredGraphics) {
        CGFontRef font = (CGFontRef)[value pointerValue];
        CFStringRef full = CGFontCopyFullName(font);
        bool match = full && CFEqual(full, name);
        if (full) CFRelease(full);
        if (match) return CGFontRetain(font);
    }
    _EdenEnsureInstalledPSIndex();
    NSString *instPath = [sInstalledPSNameToPath objectForKey:(id)name];
    if (instPath != nil) {
        NSData *data = [NSData dataWithContentsOfFile:instPath];
        if (data != nil) {
            unsigned *offsets = NULL;
            int count = faceOffsets((CFDataRef)data, &offsets);
            CGFontRef found = NULL;
            for (int i = 0; i < count && found == NULL; i++) {
                CFStringRef ps = copyPostScriptName((CFDataRef)data, offsets[i]);
                if (ps != NULL) {
                    if (CFEqual(ps, name))
                        found = createCGFont((CFDataRef)data, offsets[i]);
                    CFRelease(ps);
                }
            }
            free(offsets);
            if (found != NULL) return found;
        }
    }
    return NULL;
}

/* Symbolic bold/italic bits and OS/2 weight class of one face, read from the
   sfnt tables so a face of a collection resolves too. */
static void _EdenFaceTraits(CFDataRef data, unsigned face, unsigned *weightOut, unsigned *bitsOut) {
    unsigned weight = 400, bits = 0, off, len;
    const unsigned char *p = CFDataGetBytePtr(data);
    if (faceTable(data, face, "OS/2", &off, &len) && len >= 64) {
        const unsigned char *o = p + off;
        weight = r16(o + 4);
        unsigned fs = r16(o + 62);
        if (fs & (1 << 0)) bits |= kCTFontTraitItalic;
        if (fs & (1 << 5)) bits |= kCTFontTraitBold;
    }
    if (faceTable(data, face, "head", &off, &len) && len >= 46) {
        unsigned style = r16(p + off + 44);
        if (style & 1) bits |= kCTFontTraitBold;
        if (style & 2) bits |= kCTFontTraitItalic;
    }
    if (weight >= 600) bits |= kCTFontTraitBold;
    if (weightOut) *weightOut = weight;
    if (bitsOut) *bitsOut = bits;
}

/* Host-measured: a family request resolves to the face that has every wanted
   bold/italic bit, fewest extra bits, then the weight trait nearest the
   target, then the PostScript name. Families come from the installed and
   process-registered files. */
CGFontRef _EdenCTFontManagerCopyFontForFamilyAndTraits(CFStringRef family, CTFontSymbolicTraits traits, double target) {
    if (family == NULL) return NULL;
    family = (CFStringRef)canonicalFamilyName((NSString *)family);
    initState();
    unsigned want = (unsigned)traits & (kCTFontTraitBold | kCTFontTraitItalic);
    NSMutableArray *paths = [NSMutableArray arrayWithArray:_EdenCopyInstalledFontPaths()];
    [paths addObjectsFromArray:sRegisteredURLs];
    NSData *bestData = nil;
    unsigned bestFace = 0;
    int bestExtra = 0;
    double bestDistance = 0;
    bool bestIsVar = true;
    CFStringRef bestName = NULL;
    /* When caller requests Semibold (0.30) or heavier via kCTFontWeightTrait
       without also setting kCTFontTraitBold, do not penalize the bold bit so
       Inter-SemiBold/Inter-Bold can beat Inter-Medium. */
    unsigned extraMask = (target >= 0.28) ? kCTFontTraitItalic : (kCTFontTraitBold | kCTFontTraitItalic);
    for (NSString *path in paths) {
        NSData *data = [[NSData alloc] initWithContentsOfFile:path];
        if (data == nil) continue;
        unsigned *offsets = NULL;
        int count = faceOffsets((CFDataRef)data, &offsets);
        for (int i = 0; i < count; i++) {
            CFStringRef fam = copyFamilyName((CFDataRef)data, offsets[i]);
            bool match = fam != NULL && CFEqual(fam, family);
            if (fam) CFRelease(fam);
            if (!match) continue;
            unsigned weight = 400, bits = 0;
            _EdenFaceTraits((CFDataRef)data, offsets[i], &weight, &bits);
            bits &= (kCTFontTraitBold | kCTFontTraitItalic);
            if ((bits & want) != want) continue;
            int extra = __builtin_popcount((bits & extraMask) & ~want);
            double distance = fabs(_EdenWeightTrait(weight) - target);
            bool isVar = faceTable((CFDataRef)data, offsets[i], "fvar", NULL, NULL);
            CFStringRef name = copyPostScriptName((CFDataRef)data, offsets[i]);
            bool better = bestName == NULL || extra < bestExtra ||
                (extra == bestExtra && (distance + 1e-6 < bestDistance ||
                 (fabs(distance - bestDistance) <= 1e-6 &&
                  ((!isVar && bestIsVar) ||
                   (isVar == bestIsVar && name != NULL && CFStringCompare(name, bestName, 0) == kCFCompareLessThan)))));
            if (better) {
                if (bestName) CFRelease(bestName);
                bestName = name;
                name = NULL;
                if (bestData) [bestData release];
                bestData = [data retain];
                bestFace = offsets[i];
                bestExtra = extra;
                bestDistance = distance;
                bestIsVar = isVar;
            }
            if (name) CFRelease(name);
        }
        free(offsets);
        [data release];
    }
    CGFontRef result = bestData ? createCGFont((CFDataRef)bestData, bestFace) : NULL;
    if (bestName) CFRelease(bestName);
    if (bestData) [bestData release];
    return result;
}

const CFStringRef kCTFontManagerAvailableFontURLsAddedKey = (CFStringRef)@"CTFontManagerAvailableFontURLsAdded";
const CFStringRef kCTFontManagerAvailableFontURLsRemovedKey = (CFStringRef)@"CTFontManagerAvailableFontURLsRemoved";
const CFStringRef kCTFontManagerErrorFontAssetNameKey = (CFStringRef)@"CTFontManagerErrorFontAssetNameKey";
const CFStringRef kCTFontManagerErrorFontDescriptorsKey = (CFStringRef)@"CTFontManagerErrorFontDescriptors";

/* Host-measured: the getter is false until the first Enable call and true
   afterwards, whichever argument that call passed. */
static bool _EdenSystemVisibleFontsEnabled = false;

void CTFontManagerEnableSystemVisibleFonts(bool enable) {
    (void)enable;
    _EdenSystemVisibleFontsEnabled = true;
}

bool CTFontManagerSystemVisibleFontsEnabled(void) {
    return _EdenSystemVisibleFontsEnabled;
}
