/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * EdenOS UniformTypeIdentifiers - UTType implementation.
 *
 * Declarations are served from the compiled-in table that mirrors the
 * LaunchServices UTI registry (CoreServices/lsd) so the framework answers
 * without needing the daemon. Dynamic identifiers use Apple's encoding:
 * "dyn.a" + base32(payload), payload "<class>=<tag>" or
 * "?0=<parent>:<class>=<tag>".
 */

#import <Foundation/Foundation.h>

#include <stdlib.h>
#include <string.h>

#import "UTType.h"
#import "UTTagClass.h"
#import "UTTypeInternal.h"
#import "UTCoreTypes.h"

NSString *const UTTagClassFilenameExtension = @"public.filename-extension";
NSString *const UTTagClassMIMEType = @"public.mime-type";

/* =========================================================================
 * ASCII helpers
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

/* =========================================================================
 * Declaration table lookups
 * ========================================================================= */

static const ut_decl_t *UTFindRow(NSString *identifier) {
    if (identifier.length == 0) return NULL;
    for (size_t i = 0; i < ut_decl_table_count; i++) {
        if (UTCStringInList(ut_decl_table[i].identifier, identifier)) {
            const char *id = ut_decl_table[i].identifier;
            if (strlen(id) == identifier.length &&
                UTEqualStrings([NSString stringWithUTF8String:id], identifier)) {
                return &ut_decl_table[i];
            }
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

static BOOL UTArrayHasString(NSArray *array, NSString *value) {
    for (NSString *item in array) {
        if (UTEqualStrings(item, value)) return YES;
    }
    return NO;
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

static NSString *UTNormalizedTag(NSString *tag, NSString *tagClass) {
    if (![tag isKindOfClass:[NSString class]]) return nil;
    if (UTEqualStrings(tagClass, UTTagClassFilenameExtension)) {
        while (tag.length > 0 && [tag hasPrefix:@"."]) {
            tag = [tag substringFromIndex:1];
        }
    }
    return tag.length > 0 ? tag : nil;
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
}
- (instancetype)initWithIdentifier:(NSString *)identifier declared:(BOOL)declared;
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
    if (identifier.length == 0) return nil;
    NSString *key = [identifier lowercaseString];
    @synchronized([UTType class]) {
        NSMutableDictionary *cache = UTTypeCache();
        UTType *existing = cache[key];
        if (existing) {
            if (declared && !existing->_declared) existing->_declared = YES;
            return existing;
        }
        UTType *created = [[UTType alloc] initWithIdentifier:identifier declared:declared];
        cache[key] = created;
        return created;
    }
}

@implementation UTType

- (instancetype)initWithIdentifier:(NSString *)identifier declared:(BOOL)declared {
    self = [super init];
    if (self) {
        _identifier = [identifier copy];
        _declared = declared;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSString *identifier = [coder containsValueForKey:@"identifier"]
        ? [coder decodeObjectForKey:@"identifier"] : nil;
    if (![identifier isKindOfClass:[NSString class]] || identifier.length == 0) return nil;
    return UTTypeObject(identifier, YES);
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeObject:_identifier forKey:@"identifier"];
}

- (id)copyWithZone:(NSZone *)zone {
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
    return [NSString stringWithFormat:@"<UTType %@>", _identifier];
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
    NSArray *exts = UTTagsForRow(row, UTTagClassFilenameExtension);
    NSArray *mimes = UTTagsForRow(row, UTTagClassMIMEType);
    if (exts.count) result[UTTagClassFilenameExtension] = exts;
    if (mimes.count) result[UTTagClassMIMEType] = mimes;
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
    return nil;
}

- (NSNumber *)version {
    return nil;
}

- (NSURL *)referenceURL {
    return nil;
}

/* ---- Creation ---- */

+ (instancetype)typeWithIdentifier:(NSString *)identifier {
    const ut_decl_t *row = UTFindRow(identifier);
    if (!row) return nil;
    return UTTypeObject(@(row->identifier), YES);
}

+ (instancetype)typeWithTag:(NSString *)tag
                  tagClass:(NSString *)tagClass
          conformingToType:(UTType *)supertype {
    NSString *normalized = UTNormalizedTag(tag, tagClass);
    if (!normalized || tagClass.length == 0) return nil;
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
    if (!normalized || tagClass.length == 0) return @[];
    NSMutableArray *preferred = [NSMutableArray array];
    NSMutableArray *rest = [NSMutableArray array];
    for (size_t i = 0; i < ut_decl_table_count; i++) {
        NSArray *tags = UTTagsForRow(&ut_decl_table[i], tagClass);
        if (!UTArrayHasString(tags, normalized)) continue;
        UTType *candidate = [self typeWithIdentifier:@(ut_decl_table[i].identifier)];
        if (!candidate) continue;
        if (supertype && ![candidate conformsToType:supertype]) continue;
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
    return [self typeWithIdentifier:identifier] ?: UTTypeObject(identifier, YES);
}

+ (UTType *)exportedTypeWithIdentifier:(NSString *)identifier
                     conformingToType:(UTType *)parentType {
    return [self typeWithIdentifier:identifier] ?: UTTypeObject(identifier, YES);
}

+ (UTType *)importedTypeWithIdentifier:(NSString *)identifier {
    return [self typeWithIdentifier:identifier] ?: UTTypeObject(identifier, YES);
}

+ (UTType *)importedTypeWithIdentifier:(NSString *)identifier
                     conformingToType:(UTType *)parentType {
    return [self typeWithIdentifier:identifier] ?: UTTypeObject(identifier, YES);
}

/* ---- Conformance ---- */

- (BOOL)conformsToType:(UTType *)type {
    if (![type isKindOfClass:[UTType class]]) return NO;
    if ([self isEqual:type]) return YES;
    if (self.dynamic) {
        NSString *parent = nil;
        UTDynamicParse(_identifier, NULL, NULL, &parent);
        if (!parent) return NO;
        if (UTEqualStrings(parent, type.identifier)) return YES;
        UTType *parentType = [UTType typeWithIdentifier:parent];
        return parentType ? [parentType conformsToType:type] : NO;
    }
    const ut_decl_t *row = UTFindRow(_identifier);
    return row ? UTCStringInList(row->supertypes, type.identifier) : NO;
}

- (BOOL)isSupertypeOfType:(UTType *)type {
    if ([self isEqual:type]) return NO;
    return [type conformsToType:self];
}

- (BOOL)isSubtypeOfType:(UTType *)type {
    if ([self isEqual:type]) return NO;
    return [self conformsToType:type];
}

- (NSSet *)supertypes {
    NSMutableSet *result = [NSMutableSet set];
    if (self.dynamic) {
        NSString *parent = nil;
        UTDynamicParse(_identifier, NULL, NULL, &parent);
        if (parent) {
            UTType *parentType = UTTypeObject(parent, YES);
            if (parentType) {
                [result addObject:parentType];
                [result unionSet:parentType.supertypes];
            }
        }
        return result;
    }
    const ut_decl_t *row = UTFindRow(_identifier);
    for (NSString *identifier in UTSplitList(row ? row->supertypes : NULL)) {
        UTType *supertype = UTTypeObject(identifier, YES);
        if (supertype) [result addObject:supertype];
    }
    return result;
}

@end
