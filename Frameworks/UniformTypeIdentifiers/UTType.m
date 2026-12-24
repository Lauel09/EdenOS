/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * EdenOS UniformTypeIdentifiers - UTType and UTAdditions implementation.
 *
 * Declarations are served from the compiled-in table (mirroring LaunchServices
 * CoreTypes) plus NSBundle.mainBundle UTExportedTypeDeclarations /
 * UTImportedTypeDeclarations. Dynamic identifiers use Apple's encoding:
 * "dyn.a" + base32(payload), payload "<class>=<tag>" or
 * "?0=<parent>:<class>=<tag>".
 */

#import <Foundation/Foundation.h>

#include <stdlib.h>
#include <string.h>

#import "UTAdditions.h"
#import "UTCoreTypes.h"
#import "UTTagClass.h"
#import "UTType.h"
#import "UTTypeInternal.h"

NSString *const UTTagClassFilenameExtension = @"public.filename-extension";
NSString *const UTTagClassMIMEType = @"public.mime-type";

/* =========================================================================
 * ASCII & string helpers
 * ========================================================================= */

static BOOL UTEqualStrings(NSString *a, NSString *b) {
    if (a == b) return YES;
    if (!a || !b) return NO;
    return [a caseInsensitiveCompare:b] == NSOrderedSame;
}

static BOOL UTCStringInList(const char *list, NSString *value) {
    if (!list || !*list || !value) return NO;
    const char *p = list;
    while (*p) {
        const char *end = strchr(p, ',');
        size_t len = end ? (size_t)(end - p) : strlen(p);
        if (len == value.length) {
            char *tmp = (char *)malloc(len + 1);
            if (!tmp) return NO;
            memcpy(tmp, p, len);
            tmp[len] = '\0';
            BOOL hit = UTEqualStrings([NSString stringWithUTF8String:tmp], value);
            free(tmp);
            if (hit) return YES;
        }
        if (!end) break;
        p = end + 1;
    }
    return NO;
}

static NSArray *UTSplitList(const char *list) {
    NSMutableArray *result = [NSMutableArray array];
    if (!list || !*list) return result;
    const char *p = list;
    while (*p) {
        const char *end = strchr(p, ',');
        size_t len = end ? (size_t)(end - p) : strlen(p);
        NSString *item = [[NSString alloc] initWithBytes:p length:len encoding:NSUTF8StringEncoding];
        if (item) [result addObject:item];
        if (!end) break;
        p = end + 1;
    }
    return result;
}

static BOOL UTArrayHasString(NSArray *array, NSString *value) {
    for (NSString *item in array) {
        if ([item isKindOfClass:[NSString class]] && UTEqualStrings(item, value)) return YES;
    }
    return NO;
}

static NSArray *UTStringOrArray(id obj) {
    if ([obj isKindOfClass:[NSString class]]) {
        NSString *s = (NSString *)obj;
        return s.length > 0 ? @[ s ] : @[];
    }
    if ([obj isKindOfClass:[NSArray class]]) {
        NSMutableArray *out = [NSMutableArray array];
        for (id item in (NSArray *)obj) {
            if ([item isKindOfClass:[NSString class]] && [(NSString *)item length] > 0) {
                [out addObject:item];
            }
        }
        return out;
    }
    return @[];
}

/* =========================================================================
 * Declaration table & NSBundle.mainBundle Info.plist lookups
 * ========================================================================= */

static const ut_decl_t *UTFindRow(NSString *identifier) {
    if (![identifier isKindOfClass:[NSString class]] || identifier.length == 0) return NULL;
    for (size_t i = 0; i < ut_decl_table_count; i++) {
        const char *cid = ut_decl_table[i].identifier;
        if (strlen(cid) == identifier.length &&
            UTEqualStrings([NSString stringWithUTF8String:cid], identifier)) {
            return &ut_decl_table[i];
        }
    }
    return NULL;
}

static NSArray *UTTagsForRow(const ut_decl_t *row, NSString *tagClass) {
    if (!row) return @[];
    if (UTEqualStrings(tagClass, UTTagClassFilenameExtension)) return UTSplitList(row->ext_tags);
    if (UTEqualStrings(tagClass, UTTagClassMIMEType)) return UTSplitList(row->mime_tags);
    return @[];
}

static NSArray *UTBundleDeclarations(BOOL includeExported, BOOL includeImported) {
    NSDictionary *info = [[NSBundle mainBundle] infoDictionary];
    if (![info isKindOfClass:[NSDictionary class]]) return @[];
    NSMutableArray *decls = [NSMutableArray array];
    if (includeExported) {
        id exp = info[@"UTExportedTypeDeclarations"];
        if ([exp isKindOfClass:[NSArray class]]) [decls addObjectsFromArray:(NSArray *)exp];
    }
    if (includeImported) {
        id imp = info[@"UTImportedTypeDeclarations"];
        if ([imp isKindOfClass:[NSArray class]]) [decls addObjectsFromArray:(NSArray *)imp];
    }
    return decls;
}

static NSDictionary *UTBundleDeclForIdentifier(NSString *identifier,
                                               BOOL includeExported,
                                               BOOL includeImported) {
    if (![identifier isKindOfClass:[NSString class]] || identifier.length == 0) return nil;
    for (id entry in UTBundleDeclarations(includeExported, includeImported)) {
        if (![entry isKindOfClass:[NSDictionary class]]) continue;
        id ident = ((NSDictionary *)entry)[@"UTTypeIdentifier"];
        if ([ident isKindOfClass:[NSString class]] && UTEqualStrings((NSString *)ident, identifier)) {
            return (NSDictionary *)entry;
        }
    }
    return nil;
}

static NSArray *UTBundleParentIdentifiers(NSDictionary *decl) {
    if (!decl) return @[];
    return UTStringOrArray(decl[@"UTTypeConformsTo"]);
}

static NSArray *UTBundleTagsForClass(NSDictionary *decl, NSString *tagClass) {
    if (!decl || tagClass.length == 0) return @[];
    id spec = decl[@"UTTypeTagSpecification"];
    if (![spec isKindOfClass:[NSDictionary class]]) return @[];
    NSDictionary *dict = (NSDictionary *)spec;
    for (id key in dict) {
        if ([key isKindOfClass:[NSString class]] && UTEqualStrings((NSString *)key, tagClass)) {
            return UTStringOrArray(dict[key]);
        }
    }
    return @[];
}

/* =========================================================================
 * Localized descriptions for core types (macOS CoreTypes parity)
 * ========================================================================= */

static const struct {
    const char *identifier;
    const char *description;
} kUTCoreDescriptions[] = {
    { "public.item", "item" },
    { "public.content", "content" },
    { "public.composite-content", "composite content" },
    { "public.disk-image", "disk image" },
    { "public.data", "data" },
    { "public.directory", "directory" },
    { "public.folder", "folder" },
    { "public.volume", "volume" },
    { "com.apple.package", "package" },
    { "com.apple.bundle", "bundle" },
    { "com.apple.application-bundle", "application" },
    { "com.apple.application", "application" },
    { "public.text", "text" },
    { "public.plain-text", "plain text" },
    { "public.utf8-plain-text", "UTF-8 plain text" },
    { "public.utf16-plain-text", "UTF-16 plain text" },
    { "public.rtf", "Rich Text Document" },
    { "com.apple.rtfd", "RTFD document" },
    { "public.html", "HTML document" },
    { "public.xml", "XML text" },
    { "public.yaml", "YAML document" },
    { "public.css", "CSS style sheet" },
    { "public.json", "JSON" },
    { "public.source-code", "source code" },
    { "public.c-source", "C source" },
    { "public.c-header", "C header" },
    { "public.c-plus-plus-source", "C++ source" },
    { "public.objective-c-source", "Objective-C source" },
    { "public.swift-source", "Swift source" },
    { "public.script", "script" },
    { "public.shell-script", "shell script" },
    { "public.python-script", "Python script" },
    { "public.ruby-script", "Ruby script" },
    { "com.netscape.javascript-source", "JavaScript script" },
    { "com.adobe.pdf", "PDF document" },
    { "public.image", "image" },
    { "public.jpeg", "JPEG image" },
    { "public.png", "PNG image" },
    { "public.tiff", "TIFF image" },
    { "com.compuserve.gif", "GIF image" },
    { "public.svg-image", "SVG image" },
    { "org.webmproject.webp", "WebP image" },
    { "public.heic", "HEIC image" },
    { "public.heif", "HEIF image" },
    { "public.audiovisual-content", "audiovisual content" },
    { "public.movie", "movie" },
    { "public.video", "video" },
    { "public.audio", "audio" },
    { "public.mp3", "MP3 audio" },
    { "public.mpeg-4", "MPEG-4 movie" },
    { "public.mpeg-4-audio", "MPEG-4 audio" },
    { "com.apple.quicktime-movie", "QuickTime movie" },
    { "com.microsoft.waveform-audio", "waveform audio" },
    { "public.archive", "archive" },
    { "public.zip-archive", "ZIP archive" },
    { "org.gnu.gnu-zip-archive", "GZIP archive" },
    { "public.tar-archive", "TAR archive" },
    { "com.apple.property-list", "property list" },
    { "public.url", "URL" },
    { "public.file-url", "file URL" },
    { "public.symlink", "symbolic link" },
    { "public.executable", "executable" },
    { "public.unix-executable", "Unix executable" },
    { "public.font", "font" },
    { "public.vcard", "vCard" },
    { "public.log", "log" },
};

static NSString *UTCoreLocalizedDescription(NSString *identifier) {
    for (size_t i = 0; i < sizeof(kUTCoreDescriptions) / sizeof(kUTCoreDescriptions[0]); i++) {
        if (UTEqualStrings(@(kUTCoreDescriptions[i].identifier), identifier)) {
            return @(kUTCoreDescriptions[i].description);
        }
    }
    const ut_decl_t *row = UTFindRow(identifier);
    if (!row) return nil;
    NSString *last = [[@(row->identifier) componentsSeparatedByString:@"."] lastObject];
    if (last.length == 0) return nil;
    return [last stringByReplacingOccurrencesOfString:@"-" withString:@" "];
}

/* =========================================================================
 * Dynamic identifier codec (Apple-compatible)
 * ========================================================================= */

static const char kUTDynamicAlphabet[] = "abcdefghkmnpqrstuvwxyz0123456789";

static int UTDynamicAlphabetIndex(char c) {
    for (int i = 0; i < 32; i++) {
        if (kUTDynamicAlphabet[i] == c) return i;
    }
    return -1;
}

static NSString *UTBase32Encode(NSData *data) {
    const uint8_t *bytes = data.bytes;
    NSUInteger len = data.length;
    NSMutableString *out = [NSMutableString string];
    uint32_t buffer = 0;
    int bits = 0;
    for (NSUInteger i = 0; i < len; i++) {
        buffer = (buffer << 8) | bytes[i];
        bits += 8;
        while (bits >= 5) {
            bits -= 5;
            [out appendFormat:@"%c", kUTDynamicAlphabet[(buffer >> bits) & 0x1f]];
        }
    }
    if (bits > 0) {
        [out appendFormat:@"%c", kUTDynamicAlphabet[(buffer << (5 - bits)) & 0x1f]];
    }
    return out;
}

static NSString *UTBase32Decode(NSString *encoded) {
    NSMutableData *out = [NSMutableData data];
    uint32_t buffer = 0;
    int bits = 0;
    const char *p = encoded.UTF8String;
    if (!p) return nil;
    for (; *p; p++) {
        int v = UTDynamicAlphabetIndex(*p);
        if (v < 0) return nil;
        buffer = (buffer << 5) | (uint32_t)v;
        bits += 5;
        if (bits >= 8) {
            bits -= 8;
            uint8_t byte = (uint8_t)((buffer >> bits) & 0xff);
            [out appendBytes:&byte length:1];
        }
    }
    return [[NSString alloc] initWithData:out encoding:NSUTF8StringEncoding];
}

/* Short parent codes observed from the macOS host encoding of dynamic UTIs. */
static const struct {
    const char *identifier;
    const char *code;
} kUTParentCodes[] = {
    { "public.data", "6" },
    { "public.text", "7" },
    { "public.plain-text", "8" },
    { "public.utf16-plain-text", "9" },
    { "public.image", "B" },
    { "public.video", "C" },
    { "public.audio", "D" },
    { "public.directory", "E" },
    { "public.folder", "F" },
    { "com.apple.package", "10" },
    { "public.url", "11" },
    { "public.utf16-external-plain-text", "12" },
    { "public.content", "13" },
};

static NSString *UTParentCodeForIdentifier(NSString *identifier) {
    for (size_t i = 0; i < sizeof(kUTParentCodes) / sizeof(kUTParentCodes[0]); i++) {
        NSString *known = @(kUTParentCodes[i].identifier);
        if (UTEqualStrings(known, identifier)) return @(kUTParentCodes[i].code);
    }
    return identifier;
}

static NSString *UTIdentifierForParentCode(NSString *code) {
    for (size_t i = 0; i < sizeof(kUTParentCodes) / sizeof(kUTParentCodes[0]); i++) {
        if ([@(kUTParentCodes[i].code) isEqualToString:code]) {
            return @(kUTParentCodes[i].identifier);
        }
    }
    return code;
}

static NSString *UTClassKeyForTagClass(NSString *tagClass) {
    if (UTEqualStrings(tagClass, UTTagClassFilenameExtension)) return @"1";
    if (UTEqualStrings(tagClass, UTTagClassMIMEType)) return @"3";
    return tagClass;
}

static NSString *UTTagClassForKey(NSString *key) {
    if ([key isEqualToString:@"1"]) return UTTagClassFilenameExtension;
    if ([key isEqualToString:@"3"]) return UTTagClassMIMEType;
    return key;
}

static BOOL UTIsValidFilenameExtension(NSString *ext) {
    if (![ext isKindOfClass:[NSString class]] || ext.length == 0) return NO;
    NSUInteger len = ext.length;
    for (NSUInteger i = 0; i < len; i++) {
        unichar ch = [ext characterAtIndex:i];
        if (ch <= 0x20 || ch == 0x7f || ch == '.' || ch == '/' || ch == ':') {
            return NO;
        }
    }
    return YES;
}

static NSString *UTNormalizedTag(NSString *tag, NSString *tagClass) {
    if (![tag isKindOfClass:[NSString class]] || tag.length == 0) return nil;
    if (UTEqualStrings(tagClass, UTTagClassFilenameExtension)) {
        return UTIsValidFilenameExtension(tag) ? tag : nil;
    }
    return tag;
}

static NSString *UTDynamicIdentifier(NSString *tag, NSString *tagClass, NSString *parent) {
    NSString *classKey = UTClassKeyForTagClass(tagClass);
    NSString *payload;
    if (parent.length > 0) {
        payload = [NSString stringWithFormat:@"?0=%@:%@=%@",
                   UTParentCodeForIdentifier(parent), classKey, tag];
    } else {
        payload = [NSString stringWithFormat:@"%@=%@", classKey, tag];
    }
    NSData *bytes = [payload dataUsingEncoding:NSUTF8StringEncoding];
    return [@"dyn.a" stringByAppendingString:UTBase32Encode(bytes)];
}

static void UTDynamicParse(NSString *identifier,
                           NSString **outTagClass,
                           NSString **outTag,
                           NSString **outParent) {
    NSString *tagClass = nil;
    NSString *tag = nil;
    NSString *parent = nil;
    if (identifier.length > 5 &&
        [identifier rangeOfString:@"dyn.a" options:NSCaseInsensitiveSearch].location == 0) {
        NSString *payload = UTBase32Decode([identifier substringFromIndex:5]);
        if (payload.length > 0) {
            NSUInteger pos = 0;
            if ([payload hasPrefix:@"?"]) pos = 1;
            NSString *rest = [payload substringFromIndex:pos];
            for (NSString *segment in [rest componentsSeparatedByString:@":"]) {
                NSRange eq = [segment rangeOfString:@"="];
                if (eq.location == NSNotFound) continue;
                NSString *key = [segment substringToIndex:eq.location];
                NSString *value = [segment substringFromIndex:eq.location + 1];
                if ([key isEqualToString:@"0"]) {
                    parent = UTIdentifierForParentCode(value);
                } else {
                    tagClass = UTTagClassForKey(key);
                    tag = value;
                }
            }
        }
    }
    if (outTagClass) *outTagClass = tagClass;
    if (outTag) *outTag = tag;
    if (outParent) *outParent = parent;
}

/* =========================================================================
 * UTType
 * ========================================================================= */

@interface UTType () {
    @package
    NSString *_identifier;
    BOOL _declared;
    UTType *_parentType;
}
- (instancetype)initWithIdentifier:(NSString *)identifier
                          declared:(BOOL)declared
                        parentType:(nullable UTType *)parentType;
@end

static NSMutableDictionary *UTTypeCache(void) {
    static NSMutableDictionary *cache = nil;
    static BOOL created = NO;
    @synchronized([UTType class]) {
        if (!created) {
            cache = [NSMutableDictionary dictionary];
            created = YES;
        }
        return cache;
    }
}

static UTType *UTTypeObject(NSString *identifier, BOOL declared) {
    if (![identifier isKindOfClass:[NSString class]] || identifier.length == 0) return nil;
    NSString *key = [identifier lowercaseString];
    @synchronized([UTType class]) {
        NSMutableDictionary *cache = UTTypeCache();
        UTType *existing = cache[key];
        if (existing) {
            if (declared && !existing->_declared) existing->_declared = YES;
            return existing;
        }
        UTType *created = [[UTType alloc] initWithIdentifier:identifier
                                                    declared:declared
                                                  parentType:nil];
        cache[key] = created;
        return created;
    }
}

static UTType *UTLocalTypeObject(NSString *identifier, UTType *parentType) {
    if (![identifier isKindOfClass:[NSString class]] || identifier.length == 0) return nil;
    UTType *validParent = [parentType isKindOfClass:[UTType class]] ? parentType : nil;
    return [[UTType alloc] initWithIdentifier:identifier declared:YES parentType:validParent];
}

static void UTCollectSupertypes(UTType *type,
                                NSMutableSet *outSet,
                                NSMutableSet *visited) {
    if (!type) return;
    NSString *selfKey = type.identifier.lowercaseString;
    if (!selfKey || [visited containsObject:selfKey]) return;
    [visited addObject:selfKey];

    if (type.dynamic) {
        NSString *parentId = nil;
        UTDynamicParse(type.identifier, NULL, NULL, &parentId);
        if (parentId.length > 0) {
            UTType *parent = [UTType typeWithIdentifier:parentId] ?: UTTypeObject(parentId, YES);
            if (parent && !UTEqualStrings(parent.identifier, type.identifier)) {
                [outSet addObject:parent];
                UTCollectSupertypes(parent, outSet, visited);
            }
        }
        return;
    }

    const ut_decl_t *row = UTFindRow(type.identifier);
    if (row) {
        for (NSString *superId in UTSplitList(row->supertypes)) {
            UTType *supertype = UTTypeObject(superId, YES);
            if (supertype && !UTEqualStrings(supertype.identifier, type.identifier)) {
                [outSet addObject:supertype];
            }
        }
    }

    NSDictionary *bundleDecl = UTBundleDeclForIdentifier(type.identifier, YES, YES);
    if (bundleDecl) {
        for (NSString *parentId in UTBundleParentIdentifiers(bundleDecl)) {
            UTType *parent = [UTType typeWithIdentifier:parentId] ?: UTTypeObject(parentId, YES);
            if (parent && !UTEqualStrings(parent.identifier, type.identifier)) {
                [outSet addObject:parent];
                UTCollectSupertypes(parent, outSet, visited);
            }
        }
    }

    if (type->_parentType && !UTEqualStrings(type->_parentType.identifier, type.identifier)) {
        [outSet addObject:type->_parentType];
        UTCollectSupertypes(type->_parentType, outSet, visited);
    }
}

@implementation UTType

- (instancetype)initWithIdentifier:(NSString *)identifier
                          declared:(BOOL)declared
                        parentType:(UTType *)parentType {
    self = [super init];
    if (self) {
        _identifier = [identifier copy];
        _declared = declared;
        _parentType = parentType;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSString *identifier = [coder decodeObjectOfClass:[NSString class] forKey:@"identifier"];
    if (![identifier isKindOfClass:[NSString class]] || identifier.length == 0) return nil;

    UTType *resolved = [UTType typeWithIdentifier:identifier];
    if (resolved) return resolved;

    BOOL declared = [coder containsValueForKey:@"declared"]
        ? [coder decodeBoolForKey:@"declared"]
        : YES;
    NSString *parentId = [coder decodeObjectOfClass:[NSString class] forKey:@"parentIdentifier"];
    UTType *parentType = parentId.length > 0 ? [UTType typeWithIdentifier:parentId] : nil;
    return [[UTType alloc] initWithIdentifier:identifier declared:declared parentType:parentType];
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_identifier forKey:@"identifier"];
    [coder encodeBool:_declared forKey:@"declared"];
    if (_parentType) {
        [coder encodeObject:_parentType.identifier forKey:@"parentIdentifier"];
    }
}

- (id)copyWithZone:(NSZone *)zone {
    (void)zone;
    return self;
}

- (BOOL)isEqual:(id)other {
    if (other == self) return YES;
    if (![other isKindOfClass:[UTType class]]) return NO;
    return UTEqualStrings(_identifier, ((UTType *)other)->_identifier);
}

- (NSUInteger)hash {
    return _identifier.lowercaseString.hash;
}

- (NSString *)description {
    return _identifier;
}

/* ---- Properties ---- */

- (NSString *)identifier {
    return _identifier;
}

- (BOOL)isDynamic {
    return [_identifier rangeOfString:@"dyn." options:NSCaseInsensitiveSearch].location == 0;
}

- (BOOL)isDeclared {
    return _declared;
}

- (BOOL)isPublicType {
    return [_identifier rangeOfString:@"public." options:NSCaseInsensitiveSearch].location == 0;
}

- (NSDictionary *)tags {
    NSMutableDictionary *result = [NSMutableDictionary dictionary];
    if (self.dynamic) {
        NSString *tagClass = nil;
        NSString *tag = nil;
        UTDynamicParse(_identifier, &tagClass, &tag, NULL);
        if (tagClass && tag) result[tagClass] = @[ tag ];
        return result;
    }

    const ut_decl_t *row = UTFindRow(_identifier);
    if (row) {
        NSArray *exts = UTTagsForRow(row, UTTagClassFilenameExtension);
        NSArray *mimes = UTTagsForRow(row, UTTagClassMIMEType);
        if (exts.count) result[UTTagClassFilenameExtension] = exts;
        if (mimes.count) result[UTTagClassMIMEType] = mimes;
        return result;
    }

    NSDictionary *bundleDecl = UTBundleDeclForIdentifier(_identifier, YES, YES);
    if (bundleDecl) {
        id spec = bundleDecl[@"UTTypeTagSpecification"];
        if ([spec isKindOfClass:[NSDictionary class]]) {
            NSDictionary *dict = (NSDictionary *)spec;
            for (id key in dict) {
                if (![key isKindOfClass:[NSString class]]) continue;
                NSArray *vals = UTStringOrArray(dict[key]);
                if (vals.count) result[key] = vals;
            }
        }
    }
    return result;
}

- (NSString *)preferredFilenameExtension {
    NSArray *exts = self.tags[UTTagClassFilenameExtension];
    return exts.count ? exts[0] : nil;
}

- (NSString *)preferredMIMEType {
    NSArray *mimes = self.tags[UTTagClassMIMEType];
    return mimes.count ? mimes[0] : nil;
}

- (NSString *)localizedDescription {
    if (self.dynamic) return nil;
    NSDictionary *bundleDecl = UTBundleDeclForIdentifier(_identifier, YES, YES);
    if (bundleDecl) {
        id desc = bundleDecl[@"UTTypeDescription"];
        if ([desc isKindOfClass:[NSString class]] && [(NSString *)desc length] > 0) {
            return (NSString *)desc;
        }
    }
    return UTCoreLocalizedDescription(_identifier);
}

- (NSNumber *)version {
    return nil;
}

- (NSURL *)referenceURL {
    if (self.dynamic) return nil;
    NSDictionary *bundleDecl = UTBundleDeclForIdentifier(_identifier, YES, YES);
    if (bundleDecl) {
        id ref = bundleDecl[@"UTTypeReferenceURL"];
        if ([ref isKindOfClass:[NSString class]] && [(NSString *)ref length] > 0) {
            return [NSURL URLWithString:(NSString *)ref];
        }
    }
    return nil;
}

/* ---- Creation ---- */

+ (instancetype)typeWithIdentifier:(NSString *)identifier {
    if (![identifier isKindOfClass:[NSString class]] || identifier.length == 0) return nil;

    const ut_decl_t *row = UTFindRow(identifier);
    if (row) return UTTypeObject(@(row->identifier), YES);

    NSDictionary *bundleDecl = UTBundleDeclForIdentifier(identifier, YES, YES);
    if (bundleDecl) {
        id canon = bundleDecl[@"UTTypeIdentifier"];
        NSString *ident = [canon isKindOfClass:[NSString class]] ? (NSString *)canon : identifier;
        return UTTypeObject(ident, YES);
    }

    if ([identifier rangeOfString:@"dyn." options:NSCaseInsensitiveSearch].location == 0) {
        if (identifier.length <= 4) return nil;
        return UTTypeObject(identifier, NO);
    }

    return nil;
}

+ (instancetype)typeWithTag:(NSString *)tag
                   tagClass:(NSString *)tagClass
           conformingToType:(UTType *)supertype {
    NSString *normalized = UTNormalizedTag(tag, tagClass);
    if (!normalized || ![tagClass isKindOfClass:[NSString class]] || tagClass.length == 0) {
        return nil;
    }
    NSArray *matches = [self typesWithTag:normalized
                                 tagClass:tagClass
                         conformingToType:supertype];
    if (matches.count) return matches.firstObject;
    return UTTypeObject(UTDynamicIdentifier(normalized, tagClass, supertype.identifier), NO);
}

+ (NSArray *)typesWithTag:(NSString *)tag
                 tagClass:(NSString *)tagClass
         conformingToType:(UTType *)supertype {
    NSString *normalized = UTNormalizedTag(tag, tagClass);
    if (!normalized || ![tagClass isKindOfClass:[NSString class]] || tagClass.length == 0) {
        return @[];
    }
    NSMutableArray *preferred = [NSMutableArray array];
    NSMutableArray *rest = [NSMutableArray array];
    NSMutableSet *seen = [NSMutableSet set];

    for (size_t i = 0; i < ut_decl_table_count; i++) {
        NSArray *tags = UTTagsForRow(&ut_decl_table[i], tagClass);
        if (!UTArrayHasString(tags, normalized)) continue;
        UTType *candidate = [self typeWithIdentifier:@(ut_decl_table[i].identifier)];
        if (!candidate) continue;
        if (supertype && ![candidate conformsToType:supertype]) continue;
        NSString *key = candidate.identifier.lowercaseString;
        if ([seen containsObject:key]) continue;
        [seen addObject:key];
        if (UTEqualStrings(tags.firstObject, normalized)) {
            [preferred addObject:candidate];
        } else {
            [rest addObject:candidate];
        }
    }

    for (id entry in UTBundleDeclarations(YES, YES)) {
        if (![entry isKindOfClass:[NSDictionary class]]) continue;
        NSDictionary *decl = (NSDictionary *)entry;
        id identObj = decl[@"UTTypeIdentifier"];
        if (![identObj isKindOfClass:[NSString class]] || [(NSString *)identObj length] == 0) {
            continue;
        }
        NSArray *tags = UTBundleTagsForClass(decl, tagClass);
        if (!UTArrayHasString(tags, normalized)) continue;
        UTType *candidate = [self typeWithIdentifier:(NSString *)identObj];
        if (!candidate) continue;
        if (supertype && ![candidate conformsToType:supertype]) continue;
        NSString *key = candidate.identifier.lowercaseString;
        if ([seen containsObject:key]) continue;
        [seen addObject:key];
        if (UTEqualStrings(tags.firstObject, normalized)) {
            [preferred addObject:candidate];
        } else {
            [rest addObject:candidate];
        }
    }

    return [preferred arrayByAddingObjectsFromArray:rest];
}

+ (instancetype)typeWithFilenameExtension:(NSString *)filenameExtension {
    return [self typeWithTag:filenameExtension
                    tagClass:UTTagClassFilenameExtension
            conformingToType:UTTypeData];
}

+ (instancetype)typeWithFilenameExtension:(NSString *)filenameExtension
                         conformingToType:(UTType *)supertype {
    return [self typeWithTag:filenameExtension
                    tagClass:UTTagClassFilenameExtension
            conformingToType:supertype];
}

+ (instancetype)typeWithMIMEType:(NSString *)mimeType {
    return [self typeWithTag:mimeType
                    tagClass:UTTagClassMIMEType
            conformingToType:UTTypeData];
}

+ (instancetype)typeWithMIMEType:(NSString *)mimeType
                conformingToType:(UTType *)supertype {
    return [self typeWithTag:mimeType
                    tagClass:UTTagClassMIMEType
            conformingToType:supertype];
}

+ (UTType *)exportedTypeWithIdentifier:(NSString *)identifier {
    UTType *existing = [self typeWithIdentifier:identifier];
    if (existing) return existing;
    return UTLocalTypeObject(identifier, nil);
}

+ (UTType *)exportedTypeWithIdentifier:(NSString *)identifier
                      conformingToType:(UTType *)parentType {
    UTType *existing = [self typeWithIdentifier:identifier];
    if (existing) return existing;
    return UTLocalTypeObject(identifier, parentType);
}

+ (UTType *)importedTypeWithIdentifier:(NSString *)identifier {
    UTType *existing = [self typeWithIdentifier:identifier];
    if (existing) return existing;
    return UTLocalTypeObject(identifier, nil);
}

+ (UTType *)importedTypeWithIdentifier:(NSString *)identifier
                      conformingToType:(UTType *)parentType {
    UTType *existing = [self typeWithIdentifier:identifier];
    if (existing) return existing;
    return UTLocalTypeObject(identifier, parentType);
}

/* ---- Conformance ---- */

- (BOOL)conformsToType:(UTType *)type {
    if (![type isKindOfClass:[UTType class]]) return NO;
    if ([self isEqual:type]) return YES;
    if (!self.dynamic && !_parentType) {
        const ut_decl_t *row = UTFindRow(_identifier);
        if (row) return UTCStringInList(row->supertypes, type.identifier);
    }
    return [self.supertypes containsObject:type];
}

- (BOOL)isSupertypeOfType:(UTType *)type {
    if (![type isKindOfClass:[UTType class]] || [self isEqual:type]) return NO;
    return [type conformsToType:self];
}

- (BOOL)isSubtypeOfType:(UTType *)type {
    if (![type isKindOfClass:[UTType class]] || [self isEqual:type]) return NO;
    return [self conformsToType:type];
}

- (NSSet *)supertypes {
    NSMutableSet *result = [NSMutableSet set];
    NSMutableSet *visited = [NSMutableSet set];
    UTCollectSupertypes(self, result, visited);
    return result;
}

@end

/* =========================================================================
 * NSString (UTAdditions) & NSURL (UTAdditions)
 * ========================================================================= */

static BOOL UTExtensionMatchesContentType(NSString *ext, UTType *contentType) {
    if (ext.length == 0 || ![contentType isKindOfClass:[UTType class]]) return NO;
    NSArray *directExts = contentType.tags[UTTagClassFilenameExtension];
    if (UTArrayHasString(directExts, ext)) return YES;
    NSArray *matching = [UTType typesWithTag:ext
                                    tagClass:UTTagClassFilenameExtension
                            conformingToType:contentType];
    return matching.count > 0;
}

@implementation NSString (UTAdditions)

- (NSString *)stringByAppendingPathExtensionForType:(UTType *)contentType {
    if (self.length == 0 || ![contentType isKindOfClass:[UTType class]]) {
        return [self copy];
    }
    NSString *existingExt = self.pathExtension;
    if (existingExt.length > 0 && UTExtensionMatchesContentType(existingExt, contentType)) {
        return [self copy];
    }
    NSString *preferredExt = contentType.preferredFilenameExtension;
    if (preferredExt.length == 0) {
        return [self copy];
    }
    NSString *expanded = [self stringByAppendingPathExtension:preferredExt];
    return expanded ?: [self copy];
}

- (NSString *)stringByAppendingPathComponent:(NSString *)partialName
                            conformingToType:(UTType *)contentType {
    if (![partialName isKindOfClass:[NSString class]] || partialName.length == 0 ||
        ![contentType isKindOfClass:[UTType class]]) {
        return [self copy];
    }
    NSString *expanded = [partialName stringByAppendingPathExtensionForType:contentType];
    return [self stringByAppendingPathComponent:expanded];
}

@end

@implementation NSURL (UTAdditions)

- (NSURL *)URLByAppendingPathComponent:(NSString *)partialName
                      conformingToType:(UTType *)contentType {
    if (![partialName isKindOfClass:[NSString class]] || partialName.length == 0 ||
        ![contentType isKindOfClass:[UTType class]]) {
        return [self copy];
    }
    NSString *expanded = [partialName stringByAppendingPathExtensionForType:contentType];
    BOOL isDir = [contentType conformsToType:UTTypeDirectory];
    return [self URLByAppendingPathComponent:expanded isDirectory:isDir];
}

- (NSURL *)URLByAppendingPathExtensionForType:(UTType *)contentType {
    if (![contentType isKindOfClass:[UTType class]]) {
        return [self copy];
    }
    NSString *lastComp = self.lastPathComponent;
    if (lastComp.length == 0 || [lastComp isEqualToString:@"/"]) {
        return [self copy];
    }
    NSString *expanded = [lastComp stringByAppendingPathExtensionForType:contentType];
    BOOL isDir = [contentType conformsToType:UTTypeDirectory];
    NSURL *parent = [self URLByDeletingLastPathComponent];
    return [parent URLByAppendingPathComponent:expanded isDirectory:isDir];
}

@end
