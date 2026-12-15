/* SPDX-License-Identifier: MPL-2.0 */
/* NSPointerFunctions: pointer personality and memory-management callbacks. */

#import <Foundation/NSPointerFunctions.h>
#import <Foundation/NSException.h>
#import <objc/runtime.h>
#import <stdlib.h>
#import <string.h>

static NSUInteger F37ObjHash(const void *item, NSUInteger (*size)(const void *)) {
    return [(id)item hash];
}
static BOOL F37ObjEqual(const void *a, const void *b, NSUInteger (*size)(const void *)) {
    return a == b || [(id)a isEqual:(id)b];
}
static NSString *F37ObjDescription(const void *item) {
    return [(id)item description];
}
static NSUInteger F37PtrHash(const void *item, NSUInteger (*size)(const void *)) {
    return ((NSUInteger)item) >> 2;
}
static BOOL F37PtrEqual(const void *a, const void *b, NSUInteger (*size)(const void *)) {
    return a == b;
}
static NSString *F37PtrDescription(const void *item) {
    return [NSString stringWithFormat:@"%p", item];
}
static NSUInteger F37CStrHash(const void *item, NSUInteger (*size)(const void *)) {
    const unsigned char *s = item;
    NSUInteger h = 5381;
    while (s != NULL && *s != 0)
        h = (h * 33) ^ *s++;
    return h;
}
static BOOL F37CStrEqual(const void *a, const void *b, NSUInteger (*size)(const void *)) {
    if (a == b) return YES;
    if (a == NULL || b == NULL) return NO;
    return strcmp(a, b) == 0;
}
static NSUInteger F37CStrSize(const void *item) {
    return item != NULL ? strlen(item) : 0;
}
static NSString *F37CStrDescription(const void *item) {
    return item != NULL ? [NSString stringWithUTF8String:item] : nil;
}
static NSUInteger F37IntHash(const void *item, NSUInteger (*size)(const void *)) {
    return (NSUInteger)item;
}
static BOOL F37IntEqual(const void *a, const void *b, NSUInteger (*size)(const void *)) {
    return a == b;
}
static NSString *F37IntDescription(const void *item) {
    return [NSString stringWithFormat:@"%lu", (unsigned long)(NSUInteger)item];
}
static NSUInteger F37StructHash(const void *item, NSUInteger (*size)(const void *)) {
    const unsigned char *p = item;
    NSUInteger n = size != NULL ? size(item) : 0, h = 5381;
    for (NSUInteger i = 0; i < n; i++)
        h = (h * 33) ^ p[i];
    return h;
}
static BOOL F37StructEqual(const void *a, const void *b, NSUInteger (*size)(const void *)) {
    if (a == b) return YES;
    NSUInteger na = size != NULL ? size(a) : 0;
    NSUInteger nb = size != NULL ? size(b) : 0;
    return na == nb && memcmp(a, b, na) == 0;
}

static void *F37Acquire(const void *src, NSUInteger (*size)(const void *), BOOL shouldCopy) {
    if (src == NULL) return NULL;
    if (shouldCopy) {
        NSUInteger n = size != NULL ? size(src) : 0;
        void *p = malloc(n != 0 ? n : 1);
        memcpy(p, src, n);
        return p;
    }
    return (void *)src;
}
static void F37Relinquish(const void *item, NSUInteger (*size)(const void *)) {
}

static void *F37AcquireObject(const void *src, NSUInteger (*size)(const void *), BOOL shouldCopy) {
    id o = (id)src;
    if (o == nil) return NULL;
    return shouldCopy ? [o copy] : [o retain];
}
static void F37RelinquishObject(const void *item, NSUInteger (*size)(const void *)) {
    [(id)item release];
}
static void *F37AcquireMalloc(const void *src, NSUInteger (*size)(const void *), BOOL shouldCopy) {
    if (src == NULL) return NULL;
    if (!shouldCopy) return (void *)src;
    NSUInteger n = size != NULL ? size(src) : 0;
    void *p = malloc(n != 0 ? n : 1);
    memcpy(p, src, n);
    return p;
}
static void F37RelinquishMalloc(const void *item, NSUInteger (*size)(const void *)) {
    free((void *)item);
}

@implementation NSPointerFunctions {
    NSUInteger _options;
    NSUInteger (*_hashFunction)(const void *, NSUInteger (*)(const void *));
    BOOL (*_isEqualFunction)(const void *, const void *, NSUInteger (*)(const void *));
    NSUInteger (*_sizeFunction)(const void *);
    NSString *(*_descriptionFunction)(const void *);
    void (*_relinquishFunction)(const void *, NSUInteger (*)(const void *));
    void *(*_acquireFunction)(const void *, NSUInteger (*)(const void *), BOOL);
    BOOL _usesStrongWriteBarrier;
    BOOL _usesWeakReadAndWriteBarriers;
}

static NSUInteger F37Personality(NSUInteger options) {
    return (options >> 8) & 0xff;
}
static NSUInteger F37Memory(NSUInteger options) {
    return options & 0xff;
}

- (instancetype)initWithOptions:(NSPointerFunctionsOptions)options {
    self = [super init];
    if (self != nil) {
        _options = options;
        switch (F37Personality(options)) {
            case 1:
                _hashFunction = F37PtrHash; _isEqualFunction = F37PtrEqual;
                _sizeFunction = NULL; _descriptionFunction = F37PtrDescription;
                break;
            case 2:
                _hashFunction = F37PtrHash; _isEqualFunction = F37PtrEqual;
                _sizeFunction = NULL; _descriptionFunction = F37ObjDescription;
                break;
            case 3:
                _hashFunction = F37CStrHash; _isEqualFunction = F37CStrEqual;
                _sizeFunction = F37CStrSize; _descriptionFunction = F37CStrDescription;
                break;
            case 4:
                _hashFunction = F37StructHash; _isEqualFunction = F37StructEqual;
                _sizeFunction = NULL; _descriptionFunction = F37PtrDescription;
                break;
            case 5:
                _hashFunction = F37IntHash; _isEqualFunction = F37IntEqual;
                _sizeFunction = NULL; _descriptionFunction = F37IntDescription;
                break;
            default:
                _hashFunction = F37ObjHash; _isEqualFunction = F37ObjEqual;
                _sizeFunction = NULL; _descriptionFunction = F37ObjDescription;
                break;
        }
        NSUInteger memory = F37Memory(options);
        BOOL objectPersonality = F37Personality(options) == 0 || F37Personality(options) == 2;
        if (memory == 3) {
            _acquireFunction = F37AcquireMalloc;
            _relinquishFunction = F37RelinquishMalloc;
        } else if (memory == 5 || memory == 1) {
            _acquireFunction = F37Acquire;
            _relinquishFunction = F37Relinquish;
            _usesWeakReadAndWriteBarriers = YES;
        } else if (memory == 2) {
            _acquireFunction = NULL;
            _relinquishFunction = NULL;
        } else if (objectPersonality) {
            _acquireFunction = F37AcquireObject;
            _relinquishFunction = F37RelinquishObject;
        } else {
            _acquireFunction = F37Acquire;
            _relinquishFunction = F37Relinquish;
        }
        if ((options & NSPointerFunctionsCopyIn) && !objectPersonality) {
            _acquireFunction = F37AcquireMalloc;
            _relinquishFunction = F37RelinquishMalloc;
        }
    }
    return self;
}

+ (NSPointerFunctions *)pointerFunctionsWithOptions:(NSPointerFunctionsOptions)options {
    return [[[self alloc] initWithOptions:options] autorelease];
}

- (id)copyWithZone:(NSZone *)zone {
    NSPointerFunctions *copy = [[NSPointerFunctions allocWithZone:zone] initWithOptions:_options];
    copy->_hashFunction = _hashFunction;
    copy->_isEqualFunction = _isEqualFunction;
    copy->_sizeFunction = _sizeFunction;
    copy->_descriptionFunction = _descriptionFunction;
    copy->_relinquishFunction = _relinquishFunction;
    copy->_acquireFunction = _acquireFunction;
    copy->_usesStrongWriteBarrier = _usesStrongWriteBarrier;
    copy->_usesWeakReadAndWriteBarriers = _usesWeakReadAndWriteBarriers;
    return copy;
}

- (NSUInteger (*)(const void *, NSUInteger (*)(const void *)))hashFunction {
    return _hashFunction;
}
- (void)setHashFunction:(NSUInteger (*)(const void *, NSUInteger (*)(const void *)))f {
    _hashFunction = f;
}
- (BOOL (*)(const void *, const void *, NSUInteger (*)(const void *)))isEqualFunction {
    return _isEqualFunction;
}
- (void)setIsEqualFunction:(BOOL (*)(const void *, const void *, NSUInteger (*)(const void *)))f {
    _isEqualFunction = f;
}
- (NSUInteger (*)(const void *))sizeFunction {
    return _sizeFunction;
}
- (void)setSizeFunction:(NSUInteger (*)(const void *))f {
    _sizeFunction = f;
}
- (NSString *(*)(const void *))descriptionFunction {
    return _descriptionFunction;
}
- (void)setDescriptionFunction:(NSString *(*)(const void *))f {
    _descriptionFunction = f;
}
- (void (*)(const void *, NSUInteger (*)(const void *)))relinquishFunction {
    return _relinquishFunction;
}
- (void)setRelinquishFunction:(void (*)(const void *, NSUInteger (*)(const void *)))f {
    _relinquishFunction = f;
}
- (void *(*)(const void *, NSUInteger (*)(const void *), BOOL))acquireFunction {
    return _acquireFunction;
}
- (void)setAcquireFunction:(void *(*)(const void *, NSUInteger (*)(const void *), BOOL))f {
    _acquireFunction = f;
}
- (BOOL)usesStrongWriteBarrier {
    return _usesStrongWriteBarrier;
}
- (void)setUsesStrongWriteBarrier:(BOOL)flag {
    _usesStrongWriteBarrier = flag;
}
- (BOOL)usesWeakReadAndWriteBarriers {
    return _usesWeakReadAndWriteBarriers;
}
- (void)setUsesWeakReadAndWriteBarriers:(BOOL)flag {
    _usesWeakReadAndWriteBarriers = flag;
}

- (NSPointerFunctionsOptions)f131_options {
    return _options;
}

@end
