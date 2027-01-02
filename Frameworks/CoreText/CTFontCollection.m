/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CTFontCollection.h>
#import <CoreText/CTFont.h>
#import <CoreText/CTInternal.h>
#import <CoreGraphics/CGDataProvider.h>
#include <stdio.h>

const CFStringRef kCTFontCollectionRemoveDuplicatesOption = (CFStringRef)@"NSCTFontCollectionRemoveDuplicatesOption";
const CFStringRef kCTFontCollectionIncludeDisabledFontsOption = (CFStringRef)@"NSCTFontCollectionIncludeDisabledFontsOption";
const CFStringRef kCTFontCollectionDisallowAutoActivationOption = (CFStringRef)@"NSCTFontCollectionDisallowAutoActivationOption";

@interface _EdenCTFontCollection : NSObject {
@public
    CFArrayRef _queryDescriptors;
    CFArrayRef _exclusionDescriptors;
    CFDictionaryRef _options;
    bool _allAvailable;
}
- initWithQuery:(CFArrayRef)query exclusion:(CFArrayRef)exclusion options:(CFDictionaryRef)options allAvailable:(bool)all;
- (CFArrayRef)queryDescriptors;
- (void)setQueryDescriptors:(CFArrayRef)descriptors;
- (CFArrayRef)exclusionDescriptors;
- (void)setExclusionDescriptors:(CFArrayRef)descriptors;
- (CFArrayRef)matchingFontDescriptors;
@end

static CFArrayRef _EdenAvailableFontURLs(void) {
    CFMutableArrayRef urls = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    NSMutableArray *paths = [NSMutableArray arrayWithArray:_EdenCopyInstalledFontPaths()];
    for (NSString *path in _EdenCopyRegisteredFontPaths())
        if (![paths containsObject:path]) [paths addObject:path];
    for (NSString *path in paths) {
        CFURLRef url = CFURLCreateWithFileSystemPath(NULL, (CFStringRef)path, kCFURLPOSIXPathStyle, false);
        if (url) { CFArrayAppendValue(urls, url); CFRelease(url); }
    }
    return urls;
}

/* A descriptor for a font file: the PostScript name only, as the host
   stores it; the URL and source font are object state, and the other
   attributes are derived from the font on demand. */
static CTFontDescriptorRef _EdenFontDescriptorForURL(CFURLRef url) {
    CFStringRef path = CFURLCopyFileSystemPath(url, kCFURLPOSIXPathStyle);
    NSData *data = path ? [NSData dataWithContentsOfFile:(NSString *)path] : nil;
    if (path) CFRelease(path);
    if (data == nil) return NULL;
    CFDataRef cfData = CFDataCreate(NULL, [data bytes], (CFIndex)[data length]);
    CGDataProviderRef provider = cfData ? CGDataProviderCreateWithCFData(cfData) : NULL;
    if (provider == NULL) {
        if (cfData) CFRelease(cfData);
        return NULL;
    }
    CGFontRef cg = CGFontCreateWithDataProvider(provider);
    CGDataProviderRelease(provider);
    if (cg == NULL) {
        if (cfData) CFRelease(cfData);
        return NULL;
    }
    CFStringRef ps = cfData ? _EdenCTFontManagerCopyPostScriptNameForData(cfData, 0) : NULL;
    if (cfData) CFRelease(cfData);
    if (ps == NULL) ps = CGFontCopyFullName(cg);
    if (ps == NULL) { CGFontRelease(cg); return NULL; }
    NSMutableDictionary *attrs = [NSMutableDictionary dictionary];
    [attrs setObject:(id)ps forKey:(id)kCTFontNameAttribute];
    CFRelease(ps);
    _EdenCTFontDescriptor *desc = [[_EdenCTFontDescriptor alloc] initWithAttributes:(CFDictionaryRef)attrs];
    [desc setURL:url];
    [desc setSourceCGFont:cg];
    CGFontRelease(cg);
    return (CTFontDescriptorRef)desc;
}

@implementation _EdenCTFontCollection
- initWithQuery:(CFArrayRef)query exclusion:(CFArrayRef)exclusion options:(CFDictionaryRef)options allAvailable:(bool)all {
    self = [super init];
    _queryDescriptors = query ? (CFArrayRef)CFRetain(query) : NULL;
    _exclusionDescriptors = exclusion ? (CFArrayRef)CFRetain(exclusion) : NULL;
    _options = options ? (CFDictionaryRef)CFRetain(options) : NULL;
    _allAvailable = all;
    return self;
}
- (void)dealloc {
    if (_queryDescriptors) CFRelease(_queryDescriptors);
    if (_exclusionDescriptors) CFRelease(_exclusionDescriptors);
    if (_options) CFRelease(_options);
    [super dealloc];
}
- (CFArrayRef)queryDescriptors { return _queryDescriptors; }
- (void)setQueryDescriptors:(CFArrayRef)descriptors {
    if (_queryDescriptors) CFRelease(_queryDescriptors);
    _queryDescriptors = descriptors ? (CFArrayRef)CFRetain(descriptors) : NULL;
}
- (CFArrayRef)exclusionDescriptors { return _exclusionDescriptors; }
- (void)setExclusionDescriptors:(CFArrayRef)descriptors {
    if (_exclusionDescriptors) CFRelease(_exclusionDescriptors);
    _exclusionDescriptors = descriptors ? (CFArrayRef)CFRetain(descriptors) : NULL;
}

- (CFArrayRef)matchingFontDescriptors {
    CFMutableArrayRef results = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    bool hadQuery = false, anyMatches = false;
    if (_allAvailable && _queryDescriptors == NULL) {
        CFArrayRef urls = _EdenAvailableFontURLs();
        for (CFIndex i = 0; i < CFArrayGetCount(urls); i++) {
            CTFontDescriptorRef desc = _EdenFontDescriptorForURL((CFURLRef)CFArrayGetValueAtIndex(urls, i));
            if (desc) { CFArrayAppendValue(results, desc); CFRelease(desc); }
        }
        CFRelease(urls);
    } else if (_queryDescriptors) {
        for (CFIndex i = 0; i < CFArrayGetCount(_queryDescriptors); i++) {
            CTFontDescriptorRef q = (CTFontDescriptorRef)CFArrayGetValueAtIndex(_queryDescriptors, i);
            hadQuery = true;
            CFDictionaryRef qattrs = CTFontDescriptorCopyAttributes(q);
            bool empty = qattrs == NULL || CFDictionaryGetCount(qattrs) == 0;
            if (qattrs) CFRelease(qattrs);
            if (empty) {
                anyMatches = true;
                CFArrayRef urls = _EdenAvailableFontURLs();
                for (CFIndex j = 0; j < CFArrayGetCount(urls); j++) {
                    CTFontDescriptorRef desc = _EdenFontDescriptorForURL((CFURLRef)CFArrayGetValueAtIndex(urls, j));
                    if (desc) { CFArrayAppendValue(results, desc); CFRelease(desc); }
                }
                CFRelease(urls);
                continue;
            }
            CFArrayRef matches = CTFontDescriptorCreateMatchingFontDescriptors(q, NULL);
            if (matches) {
                anyMatches = true;
                for (CFIndex j = 0; j < CFArrayGetCount(matches); j++)
                    CFArrayAppendValue(results, CFArrayGetValueAtIndex(matches, j));
                CFRelease(matches);
            }
        }
    }
    if (hadQuery && !anyMatches) {
        CFRelease(results);
        return NULL;
    }
    /* A collection with no query descriptors matches nothing (host: NULL),
       unlike one built from available fonts. */
    if (_queryDescriptors == NULL && !_allAvailable) {
        CFRelease(results);
        return NULL;
    }
    if (_exclusionDescriptors) {
        for (CFIndex i = CFArrayGetCount(results) - 1; i >= 0; i--) {
            CTFontDescriptorRef d = (CTFontDescriptorRef)CFArrayGetValueAtIndex(results, i);
            bool excluded = false;
            for (CFIndex j = 0; j < CFArrayGetCount(_exclusionDescriptors) && !excluded; j++) {
                CTFontDescriptorRef x = (CTFontDescriptorRef)CFArrayGetValueAtIndex(_exclusionDescriptors, j);
                CFDictionaryRef xa = CTFontDescriptorCopyAttributes(x);
                bool match = xa != NULL && CFDictionaryGetCount(xa) > 0;
                if (match) {
                    CFIndex n = CFDictionaryGetCount(xa);
                    const void **keys = malloc(sizeof(void *) * n);
                    const void **vals = malloc(sizeof(void *) * n);
                    CFDictionaryGetKeysAndValues(xa, keys, vals);
                    for (CFIndex k = 0; k < n && match; k++) {
                        CFTypeRef dv = CTFontDescriptorCopyAttribute(d, (CFStringRef)keys[k]);
                        if (dv == NULL || !CFEqual(dv, vals[k])) match = false;
                        if (dv) CFRelease(dv);
                    }
                    free(vals);
                    free(keys);
                }
                if (xa) CFRelease(xa);
                if (match) excluded = true;
            }
            if (excluded) CFArrayRemoveValueAtIndex(results, i);
        }
    }
    if (_options && CFDictionaryGetValue(_options, kCTFontCollectionRemoveDuplicatesOption) == kCFBooleanTrue) {
        CFMutableArrayRef unique = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        for (CFIndex i = 0; i < CFArrayGetCount(results); i++) {
            CTFontDescriptorRef d = (CTFontDescriptorRef)CFArrayGetValueAtIndex(results, i);
            CFTypeRef name = CTFontDescriptorCopyAttribute(d, kCTFontNameAttribute);
            bool seen = false;
            for (CFIndex j = 0; j < CFArrayGetCount(unique) && !seen; j++) {
                CTFontDescriptorRef u = (CTFontDescriptorRef)CFArrayGetValueAtIndex(unique, j);
                CFTypeRef un = CTFontDescriptorCopyAttribute(u, kCTFontNameAttribute);
                if (name && un && CFEqual(name, un)) seen = true;
                if (un) CFRelease(un);
            }
            if (name) CFRelease(name);
            if (!seen) CFArrayAppendValue(unique, d);
        }
        CFRelease(results);
        results = unique;
    }
    return results;
}
@end

CFTypeID CTFontCollectionGetTypeID(void) { return (CFTypeID)_EdenCTFontCollectionTypeID; }

CTFontCollectionRef CTFontCollectionCreateFromAvailableFonts(CFDictionaryRef options) {
    CFMutableDictionaryRef emptyAttrs = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CTFontDescriptorRef empty = CTFontDescriptorCreateWithAttributes(emptyAttrs);
    CFRelease(emptyAttrs);
    const void *one = empty;
    CFArrayRef query = CFArrayCreate(NULL, &one, 1, &kCFTypeArrayCallBacks);
    CTFontCollectionRef result = (CTFontCollectionRef)[[_EdenCTFontCollection alloc] initWithQuery:query exclusion:NULL options:options allAvailable:true];
    CFRelease(query);
    CFRelease(empty);
    return result;
}

CTFontCollectionRef CTFontCollectionCreateWithFontDescriptors(CFArrayRef queryDescriptors, CFDictionaryRef options) {
    return (CTFontCollectionRef)[[_EdenCTFontCollection alloc] initWithQuery:queryDescriptors exclusion:NULL options:options allAvailable:false];
}

CTFontCollectionRef CTFontCollectionCreateCopyWithFontDescriptors(CTFontCollectionRef original, CFArrayRef queryDescriptors, CFDictionaryRef options) {
    _EdenCTFontCollection *c = (_EdenCTFontCollection *)original;
    if (c == NULL) return NULL;
    CFArrayRef existing = [c queryDescriptors];
    CFMutableArrayRef query = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    if (existing) CFArrayAppendArray(query, existing, CFRangeMake(0, CFArrayGetCount(existing)));
    if (queryDescriptors) CFArrayAppendArray(query, queryDescriptors, CFRangeMake(0, CFArrayGetCount(queryDescriptors)));
    CTFontCollectionRef result = (CTFontCollectionRef)[[_EdenCTFontCollection alloc] initWithQuery:query
        exclusion:[c exclusionDescriptors] options:options ? options : c->_options allAvailable:c->_allAvailable];
    CFRelease(query);
    return result;
}

CTMutableFontCollectionRef CTFontCollectionCreateMutableCopy(CTFontCollectionRef original) {
    _EdenCTFontCollection *c = (_EdenCTFontCollection *)original;
    if (c == NULL) return NULL;
    return (CTMutableFontCollectionRef)[[_EdenCTFontCollection alloc] initWithQuery:[c queryDescriptors]
        exclusion:[c exclusionDescriptors] options:c->_options allAvailable:c->_allAvailable];
}

CFArrayRef CTFontCollectionCopyQueryDescriptors(CTFontCollectionRef collection) {
    _EdenCTFontCollection *c = (_EdenCTFontCollection *)collection;
    if (c == NULL || [c queryDescriptors] == NULL) return NULL;
    return CFArrayCreateCopy(NULL, [c queryDescriptors]);
}

void CTFontCollectionSetQueryDescriptors(CTMutableFontCollectionRef collection, CFArrayRef descriptors) {
    _EdenCTFontCollection *c = (_EdenCTFontCollection *)collection;
    if (c) [c setQueryDescriptors:descriptors];
}

CFArrayRef CTFontCollectionCopyExclusionDescriptors(CTFontCollectionRef collection) {
    _EdenCTFontCollection *c = (_EdenCTFontCollection *)collection;
    if (c == NULL || [c exclusionDescriptors] == NULL) return NULL;
    return CFArrayCreateCopy(NULL, [c exclusionDescriptors]);
}

void CTFontCollectionSetExclusionDescriptors(CTMutableFontCollectionRef collection, CFArrayRef descriptors) {
    _EdenCTFontCollection *c = (_EdenCTFontCollection *)collection;
    if (c) [c setExclusionDescriptors:descriptors];
}

CFArrayRef CTFontCollectionCreateMatchingFontDescriptors(CTFontCollectionRef collection) {
    _EdenCTFontCollection *c = (_EdenCTFontCollection *)collection;
    return c ? [c matchingFontDescriptors] : NULL;
}

CFArrayRef CTFontCollectionCreateMatchingFontDescriptorsWithOptions(CTFontCollectionRef collection, CFDictionaryRef options) {
    (void)options;
    return CTFontCollectionCreateMatchingFontDescriptors(collection);
}

CFArrayRef CTFontCollectionCreateMatchingFontDescriptorsSortedWithCallback(CTFontCollectionRef collection, CTFontCollectionSortDescriptorsCallback sortCallback, void *refCon) {
    CFArrayRef matches = CTFontCollectionCreateMatchingFontDescriptors(collection);
    if (matches == NULL || sortCallback == NULL) return matches;
    CFIndex n = CFArrayGetCount(matches);
    CFMutableArrayRef sorted = CFArrayCreateMutableCopy(NULL, n, matches);
    for (CFIndex i = 1; i < n; i++) {
        CTFontDescriptorRef key = (CTFontDescriptorRef)CFArrayGetValueAtIndex(sorted, i);
        CFIndex j = i - 1;
        while (j >= 0 && sortCallback((CTFontDescriptorRef)CFArrayGetValueAtIndex(sorted, j), key, refCon) == kCFCompareGreaterThan) {
            CFArrayExchangeValuesAtIndices(sorted, j, j + 1);
            j--;
        }
    }
    CFRelease(matches);
    return sorted;
}

CFArrayRef CTFontCollectionCreateMatchingFontDescriptorsForFamily(CTFontCollectionRef collection, CFStringRef familyName, CFDictionaryRef options) {
    _EdenCTFontCollection *c = (_EdenCTFontCollection *)collection;
    if (c == NULL || familyName == NULL) return NULL;
    /* Host: the family replaces the collection's query descriptors; the
       exclusions and options carry over. */
    CFMutableDictionaryRef query = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(query, kCTFontFamilyNameAttribute, familyName);
    CTFontDescriptorRef qd = CTFontDescriptorCreateWithAttributes(query);
    CFRelease(query);
    if (qd == NULL) return NULL;
    CFArrayRef qa = CFArrayCreate(NULL, (const void **)&qd, 1, &kCFTypeArrayCallBacks);
    CFRelease(qd);
    _EdenCTFontCollection *copy = [[_EdenCTFontCollection alloc] initWithQuery:qa
        exclusion:[c exclusionDescriptors] options:options ? options : c->_options allAvailable:false];
    CFRelease(qa);
    if (copy == NULL) return NULL;
    CFArrayRef result = CTFontCollectionCreateMatchingFontDescriptors(copy);
    CFRelease(copy);
    return result;
}

CFArrayRef CTFontCollectionCopyFontAttribute(CTFontCollectionRef collection, CFStringRef attributeName, CTFontCollectionCopyOptions options) {
    CFArrayRef matches = CTFontCollectionCreateMatchingFontDescriptors(collection);
    /* Host: an attribute copy of a collection whose matching returned NULL is
       an empty array, not NULL. */
    if (matches == NULL) return CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
    CFMutableArrayRef values = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; i < CFArrayGetCount(matches); i++) {
        CTFontDescriptorRef d = (CTFontDescriptorRef)CFArrayGetValueAtIndex(matches, i);
        CFTypeRef v = CTFontDescriptorCopyAttribute(d, attributeName);
        if (v == NULL) continue;
        if ((options & kCTFontCollectionCopyUnique) && CFArrayContainsValue(values, CFRangeMake(0, CFArrayGetCount(values)), v)) {
            CFRelease(v);
            continue;
        }
        CFArrayAppendValue(values, v);
        CFRelease(v);
    }
    CFRelease(matches);
    if (options & kCTFontCollectionCopyStandardSort) {
        CFArraySortValues(values, CFRangeMake(0, CFArrayGetCount(values)), (CFComparatorFunction)CFStringCompare, NULL);
    }
    return values;
}

CFArrayRef CTFontCollectionCopyFontAttributes(CTFontCollectionRef collection, CFSetRef attributeNames, CTFontCollectionCopyOptions options) {
    CFArrayRef matches = CTFontCollectionCreateMatchingFontDescriptors(collection);
    if (matches == NULL) return NULL;
    CFMutableArrayRef dicts = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; i < CFArrayGetCount(matches); i++) {
        CTFontDescriptorRef d = (CTFontDescriptorRef)CFArrayGetValueAtIndex(matches, i);
        CFDictionaryRef attrs = CTFontDescriptorCopyAttributes(d);
        CFMutableDictionaryRef subset = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (attributeNames) {
            CFIndex n = CFSetGetCount(attributeNames);
            const void **keys = malloc(sizeof(void *) * (n > 0 ? n : 1));
            CFSetGetValues(attributeNames, keys);
            for (CFIndex j = 0; j < n; j++) {
                CFTypeRef v = attrs ? CFDictionaryGetValue(attrs, keys[j]) : NULL;
                if (v) CFDictionarySetValue(subset, keys[j], v);
            }
            free(keys);
        }
        if (attrs) CFRelease(attrs);
        CFArrayAppendValue(dicts, subset);
        CFRelease(subset);
    }
    CFRelease(matches);
    (void)options;
    return dicts;
}

const CFStringRef kCTFontCollectionIncludeInvisibleFontsOption = (CFStringRef)@"NSCTFontCollectionIncludeInvisibleFontsOption";
const CFStringRef kCTFontCollectionIncludeStubFontsOption = (CFStringRef)@"NSCTFontCollectionIncludeStubFontsOption";
