/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 ravynOS contributors
 *
 * NSItemProvider, clean-room from the public Foundation/NSItemProvider.h
 * interface and host behaviour probes (tools/tests/F47-probe/itemprovider.m).
 */
#import <Foundation/NSItemProvider.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSMutableDictionary.h>
#import <Foundation/NSError.h>
#import <Foundation/NSProgress.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSException.h>
#include <objc/runtime.h>
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdio.h>

extern void *_Block_copy(const void *aBlock);
extern void _Block_release(const void *aBlock);

enum {
    F47RepLegacy = 0,
    F47RepData = 1,
    F47RepFile = 2
};

@interface _F47ItemRep : NSObject {
@public
    NSString *typeIdentifier;
    NSInteger visibility;
    NSInteger fileOptions;
    NSInteger kind;
    id handler;
}
@end

@implementation _F47ItemRep
- (void)dealloc {
    [typeIdentifier release];
    if (handler)
        _Block_release((const void *)handler);
    [super dealloc];
}
@end

static NSError *F47ItemError(NSInteger code, NSString *type) {
    NSMutableDictionary *info = [NSMutableDictionary dictionary];
    if (type)
        [info setObject:[NSString stringWithFormat:@"Cannot load representation of type %@", type] forKey:NSLocalizedDescriptionKey];
    return [NSError errorWithDomain:NSItemProviderErrorDomain code:code userInfo:info];
}

static NSError *F47CoerceError(NSString *type, Class wanted) {
    NSMutableDictionary *info = [NSMutableDictionary dictionary];
    [info setObject:[NSString stringWithFormat:@"Cannot coerce representation of type %@ to %@", type, wanted]
             forKey:NSLocalizedDescriptionKey];
    return [NSError errorWithDomain:NSItemProviderErrorDomain code:NSItemProviderUnavailableCoercionError userInfo:info];
}

static BOOL F47UTTypeConforms(NSString *a, NSString *b) {
    static Boolean (*conforms)(CFStringRef, CFStringRef);
    static BOOL looked = NO;
    if (!looked) {
        looked = YES;
        conforms = (Boolean (*)(CFStringRef, CFStringRef))dlsym(RTLD_DEFAULT, "UTTypeConformsTo");
    }
    if (conforms)
        return conforms((CFStringRef)a, (CFStringRef)b) != 0;
    return [a isEqualToString:b];
}

typedef struct {
    void *isa;
    int flags;
    int reserved;
    void *invoke;
    void *descriptor;
} F47BlockLayout;

static const char *F47SkipQualifiers(const char *p) {
    while (*p && strchr("rnNoORV", *p)) p++;
    return p;
}

static const char *F47SkipType(const char *p) {
    p = F47SkipQualifiers(p);
    if (!*p) return p;
    char c = *p++;
    switch (c) {
    case '@':
        if (*p == '"') {
            p++;
            while (*p && *p != '"') p++;
            if (*p) p++;
        } else if (*p == '?') {
            p++;
        }
        break;
    case '^':
        p = F47SkipType(p);
        break;
    case '{': case '(': case '[': {
        char close = c == '{' ? '}' : (c == '(' ? ')' : ']');
        int depth = 1;
        while (*p && depth) {
            if (*p == c) depth++;
            else if (*p == close) depth--;
            p++;
        }
        break;
    }
    case 'b':
        while (*p >= '0' && *p <= '9') p++;
        break;
    default:
        break;
    }
    return p;
}

static const char *F47SkipOffset(const char *p) {
    while (*p && ((*p >= '0' && *p <= '9') || *p == '-' || *p == '+')) p++;
    return p;
}

/* Expected class of the first object argument of a completion handler block. */
static Class F47BlockObjectClass(id block) {
    F47BlockLayout *b = (F47BlockLayout *)block;
    if (!b || !(b->flags & (1 << 30)) || !b->descriptor)
        return Nil;
    char *d = (char *)b->descriptor + 2 * sizeof(unsigned long);
    if (b->flags & (1 << 25))
        d += 2 * sizeof(void *);
    const char *sig = *(const char **)d;
    if (!sig)
        return Nil;
    const char *p = F47SkipType(sig);
    p = F47SkipOffset(p);
    p = F47SkipType(p);
    p = F47SkipOffset(p);
    p = F47SkipQualifiers(p);
    if (*p != '@')
        return Nil;
    p++;
    if (*p != '"')
        return Nil;
    p++;
    const char *start = p;
    while (*p && *p != '"') p++;
    if (p == start)
        return Nil;
    char name[256];
    size_t n = (size_t)(p - start);
    if (n >= sizeof(name)) n = sizeof(name) - 1;
    memcpy(name, start, n);
    name[n] = 0;
    return objc_getClass(name);
}

static BOOL F47ClassAccepts(Class wanted, id item) {
    if (!wanted || wanted == [NSObject class])
        return YES;
    return [item isKindOfClass:wanted];
}

static NSString *F47UniqueName(void) {
    static unsigned long counter = 0;
    counter++;
    return [NSString stringWithFormat:@"%@/.com.apple.Foundation.NSItemProvider.%d-%lu", NSTemporaryDirectory(), (int)getpid(), counter];
}

@implementation NSItemProvider

- (instancetype)init {
    self = [super init];
    if (self)
        _representations = [[NSMutableArray alloc] init];
    return self;
}

- (instancetype)initWithItem:(id)item typeIdentifier:(NSString *)typeIdentifier {
    self = [super init];
    if (self) {
        _representations = [[NSMutableArray alloc] init];
        if (item && typeIdentifier) {
            [self registerItemForTypeIdentifier:typeIdentifier loadHandler:^(NSItemProviderCompletionHandler ch, Class expected, NSDictionary *options) {
                ch(item, nil);
            }];
        }
    }
    return self;
}

- (instancetype)initWithContentsOfURL:(NSURL *)fileURL {
    self = [self init];
    if (self && fileURL) {
        NSString *type = @"public.data";
        [self registerFileRepresentationForTypeIdentifier:type fileOptions:NSItemProviderFileOptionOpenInPlace
                                              visibility:NSItemProviderRepresentationVisibilityAll
                                             loadHandler:^NSProgress *(void (^ch)(NSURL *, BOOL, NSError *)) {
            ch(fileURL, NO, nil);
            return nil;
        }];
    }
    return self;
}

- (instancetype)initWithObject:(id<NSItemProviderWriting>)object {
    self = [self init];
    if (self)
        [self registerObject:object visibility:NSItemProviderRepresentationVisibilityAll];
    return self;
}

- (void)dealloc {
    [_representations release];
    [_suggestedName release];
    if (_previewImageHandler)
        _Block_release((const void *)_previewImageHandler);
    [super dealloc];
}

- (NSString *)suggestedName {
    @synchronized (self) {
        return [[_suggestedName retain] autorelease];
    }
}

- (void)setSuggestedName:(NSString *)name {
    @synchronized (self) {
        NSString *copy = [name copy];
        [_suggestedName release];
        _suggestedName = copy;
    }
}

- (_F47ItemRep *)_repForTypeIdentifier:(NSString *)type {
    _F47ItemRep *conforming = nil;
    for (_F47ItemRep *rep in _representations) {
        if ([rep->typeIdentifier isEqualToString:type])
            return rep;
        if (!conforming && F47UTTypeConforms(rep->typeIdentifier, type))
            conforming = rep;
    }
    return conforming;
}

- (void)_setRep:(NSString *)type kind:(NSInteger)kind fileOptions:(NSInteger)fileOptions visibility:(NSInteger)visibility handler:(id)handler {
    for (_F47ItemRep *rep in _representations) {
        if ([rep->typeIdentifier isEqualToString:type]) {
            rep->kind = kind;
            rep->fileOptions = fileOptions;
            rep->visibility = visibility;
            id copied = (id)_Block_copy((const void *)handler);
            if (rep->handler)
                _Block_release((const void *)rep->handler);
            rep->handler = copied;
            return;
        }
    }
    _F47ItemRep *rep = [[_F47ItemRep alloc] init];
    rep->typeIdentifier = [type copy];
    rep->kind = kind;
    rep->fileOptions = fileOptions;
    rep->visibility = visibility;
    rep->handler = (id)_Block_copy((const void *)handler);
    [_representations addObject:rep];
    [rep release];
}

- (NSArray *)registeredTypeIdentifiers {
    NSMutableArray *result = [NSMutableArray array];
    for (_F47ItemRep *rep in _representations)
        [result addObject:rep->typeIdentifier];
    return result;
}

- (NSArray *)registeredTypeIdentifiersWithFileOptions:(NSItemProviderFileOptions)fileOptions {
    NSMutableArray *result = [NSMutableArray array];
    for (_F47ItemRep *rep in _representations) {
        if (fileOptions == 0 || (rep->kind == F47RepFile && (rep->fileOptions & fileOptions) == fileOptions))
            [result addObject:rep->typeIdentifier];
    }
    return result;
}

- (BOOL)hasItemConformingToTypeIdentifier:(NSString *)typeIdentifier {
    return [self _repForTypeIdentifier:typeIdentifier] != nil;
}

- (BOOL)hasRepresentationConformingToTypeIdentifier:(NSString *)typeIdentifier fileOptions:(NSItemProviderFileOptions)fileOptions {
    _F47ItemRep *rep = [self _repForTypeIdentifier:typeIdentifier];
    if (!rep)
        return NO;
    if (fileOptions == 0)
        return YES;
    return rep->kind == F47RepFile && (rep->fileOptions & fileOptions) == fileOptions;
}

- (void)registerItemForTypeIdentifier:(NSString *)typeIdentifier loadHandler:(NSItemProviderLoadHandler)loadHandler {
    if (!typeIdentifier || !loadHandler)
        return;
    [self _setRep:typeIdentifier kind:F47RepLegacy fileOptions:0
       visibility:NSItemProviderRepresentationVisibilityAll handler:loadHandler];
}

- (void)registerDataRepresentationForTypeIdentifier:(NSString *)typeIdentifier visibility:(NSItemProviderRepresentationVisibility)visibility loadHandler:(NSProgress *(^)(void (^)(NSData *, NSError *)))loadHandler {
    if (!typeIdentifier || !loadHandler)
        return;
    [self _setRep:typeIdentifier kind:F47RepData fileOptions:0 visibility:visibility handler:loadHandler];
}

- (void)registerFileRepresentationForTypeIdentifier:(NSString *)typeIdentifier fileOptions:(NSItemProviderFileOptions)fileOptions visibility:(NSItemProviderRepresentationVisibility)visibility loadHandler:(NSProgress *(^)(void (^)(NSURL *, BOOL, NSError *)))loadHandler {
    if (!typeIdentifier || !loadHandler)
        return;
    [self _setRep:typeIdentifier kind:F47RepFile fileOptions:fileOptions visibility:visibility handler:loadHandler];
}

- (void)registerObject:(id<NSItemProviderWriting>)object visibility:(NSItemProviderRepresentationVisibility)visibility {
    NSArray *types = nil;
    if ([object respondsToSelector:@selector(writableTypeIdentifiersForItemProvider)])
        types = [object writableTypeIdentifiersForItemProvider];
    if (!types)
        types = [[object class] writableTypeIdentifiersForItemProvider];
    for (NSString *type in types) {
        NSItemProviderRepresentationVisibility vis = visibility;
        if ([object respondsToSelector:@selector(itemProviderVisibilityForRepresentationWithTypeIdentifier:)])
            vis = [object itemProviderVisibilityForRepresentationWithTypeIdentifier:type];
        else if ([[object class] respondsToSelector:@selector(itemProviderVisibilityForRepresentationWithTypeIdentifier:)])
            vis = [[object class] itemProviderVisibilityForRepresentationWithTypeIdentifier:type];
        [self registerDataRepresentationForTypeIdentifier:type visibility:vis loadHandler:^NSProgress *(void (^ch)(NSData *, NSError *)) {
            id progress = [object loadDataWithTypeIdentifier:type forItemProviderCompletionHandler:ch];
            if (progress)
                return progress;
            return [NSProgress progressWithTotalUnitCount:100];
        }];
    }
}

- (void)registerObjectOfClass:(Class<NSItemProviderWriting>)aClass visibility:(NSItemProviderRepresentationVisibility)visibility loadHandler:(NSProgress *(^)(void (^)(id<NSItemProviderWriting>, NSError *)))loadHandler {
    if (!aClass || !loadHandler)
        return;
    NSArray *types = [aClass writableTypeIdentifiersForItemProvider];
    for (NSString *type in types) {
        [self registerDataRepresentationForTypeIdentifier:type visibility:visibility loadHandler:^NSProgress *(void (^ch)(NSData *, NSError *)) {
            return loadHandler(^(id<NSItemProviderWriting> object, NSError *error) {
                if (!object) {
                    ch(nil, error);
                    return;
                }
                [object loadDataWithTypeIdentifier:type forItemProviderCompletionHandler:ch];
            });
        }];
    }
}

- (BOOL)canLoadObjectOfClass:(Class<NSItemProviderReading>)aClass {
    NSArray *types = [aClass readableTypeIdentifiersForItemProvider];
    for (NSString *type in types) {
        if ([self _repForTypeIdentifier:type])
            return YES;
    }
    return NO;
}

- (NSProgress *)loadObjectOfClass:(Class<NSItemProviderReading>)aClass completionHandler:(void (^)(id<NSItemProviderReading>, NSError *))completionHandler {
    NSArray *types = [aClass readableTypeIdentifiersForItemProvider];
    for (NSString *type in types) {
        if (![self _repForTypeIdentifier:type])
            continue;
        return [self loadDataRepresentationForTypeIdentifier:type completionHandler:^(NSData *data, NSError *error) {
            if (!data) {
                completionHandler(nil, error);
                return;
            }
            NSError *decodeError = nil;
            id object = [aClass objectWithItemProviderData:data typeIdentifier:type error:&decodeError];
            completionHandler(object, object ? nil : decodeError);
        }];
    }
    completionHandler(nil, F47ItemError(NSItemProviderItemUnavailableError, nil));
    return [NSProgress progressWithTotalUnitCount:100];
}

- (id)_coerceItem:(id)item toClass:(Class)wanted type:(NSString *)type error:(NSError **)outError {
    if (item == nil)
        return nil;
    if (F47ClassAccepts(wanted, item))
        return item;
    if (wanted == [NSData class] && [item isKindOfClass:[NSURL class]]) {
        NSData *data = [NSData dataWithContentsOfURL:item options:0 error:outError];
        if (data)
            return data;
        return nil;
    }
    if (outError)
        *outError = F47CoerceError(type, wanted);
    return nil;
}

- (NSProgress *)loadDataRepresentationForTypeIdentifier:(NSString *)typeIdentifier completionHandler:(void (^)(NSData *, NSError *))completionHandler {
    _F47ItemRep *rep = [self _repForTypeIdentifier:typeIdentifier];
    if (!rep) {
        completionHandler(nil, F47ItemError(NSItemProviderItemUnavailableError, typeIdentifier));
        return [NSProgress progressWithTotalUnitCount:100];
    }
    NSProgress *progress = nil;
    if (rep->kind == F47RepData) {
        progress = ((NSProgress *(^)(void (^)(NSData *, NSError *)))rep->handler)(completionHandler);
    } else if (rep->kind == F47RepFile) {
        progress = ((NSProgress *(^)(void (^)(NSURL *, BOOL, NSError *)))rep->handler)(^(NSURL *url, BOOL coordinated, NSError *error) {
            if (!url) {
                completionHandler(nil, error);
                return;
            }
            NSError *readError = nil;
            NSData *data = [NSData dataWithContentsOfURL:url options:0 error:&readError];
            completionHandler(data, readError);
        });
    } else {
        ((NSItemProviderLoadHandler)rep->handler)(^(id item, NSError *error) {
            NSError *coerceError = nil;
            id value = [self _coerceItem:item toClass:[NSData class] type:typeIdentifier error:&coerceError];
            completionHandler(value, error ? error : coerceError);
        }, [NSData class], nil);
    }
    return progress ? progress : [NSProgress progressWithTotalUnitCount:100];
}

- (NSProgress *)loadFileRepresentationForTypeIdentifier:(NSString *)typeIdentifier completionHandler:(void (^)(NSURL *, NSError *))completionHandler {
    __block NSProgress *progress = nil;
    NSString *destination = F47UniqueName();
    [[NSFileManager defaultManager] createDirectoryAtPath:destination withIntermediateDirectories:YES attributes:nil error:NULL];
    NSString *file = [destination stringByAppendingPathComponent:@"item"];
    NSURL *fileURL = [NSURL fileURLWithPath:file];
    void (^finish)(NSError *) = ^(NSError *error) {
        if (error) {
            completionHandler(nil, error);
        } else {
            completionHandler([NSURL fileURLWithPath:file], nil);
        }
        [[NSFileManager defaultManager] removeItemAtPath:destination error:NULL];
    };
    _F47ItemRep *rep = [self _repForTypeIdentifier:typeIdentifier];
    if (!rep) {
        finish(F47ItemError(NSItemProviderItemUnavailableError, typeIdentifier));
        return [NSProgress progressWithTotalUnitCount:100];
    }
    if (rep->kind == F47RepFile) {
        progress = ((NSProgress *(^)(void (^)(NSURL *, BOOL, NSError *)))rep->handler)(^(NSURL *url, BOOL coordinated, NSError *error) {
            if (!url) {
                finish(error);
                return;
            }
            NSError *copyError = nil;
            if (![[NSFileManager defaultManager] copyItemAtURL:url toURL:fileURL error:&copyError])
                finish(copyError);
            else
                finish(nil);
        });
    } else {
        [self loadDataRepresentationForTypeIdentifier:typeIdentifier completionHandler:^(NSData *data, NSError *error) {
            if (!data) {
                finish(error);
                return;
            }
            if (![data writeToURL:fileURL options:0 error:&error])
                finish(error);
            else
                finish(nil);
        }];
    }
    return progress ? progress : [NSProgress progressWithTotalUnitCount:100];
}

- (NSProgress *)loadInPlaceFileRepresentationForTypeIdentifier:(NSString *)typeIdentifier completionHandler:(void (^)(NSURL *, BOOL, NSError *))completionHandler {
    _F47ItemRep *rep = [self _repForTypeIdentifier:typeIdentifier];
    if (!rep) {
        completionHandler(nil, NO, F47ItemError(NSItemProviderItemUnavailableError, typeIdentifier));
        return [NSProgress progressWithTotalUnitCount:100];
    }
    if (rep->kind == F47RepFile && (rep->fileOptions & NSItemProviderFileOptionOpenInPlace)) {
        NSProgress *progress = ((NSProgress *(^)(void (^)(NSURL *, BOOL, NSError *)))rep->handler)(^(NSURL *url, BOOL coordinated, NSError *error) {
            completionHandler(url, url ? YES : NO, error);
        });
        return progress ? progress : [NSProgress progressWithTotalUnitCount:100];
    }
    return [self loadFileRepresentationForTypeIdentifier:typeIdentifier completionHandler:^(NSURL *url, NSError *error) {
        completionHandler(url, NO, error);
    }];
}

- (void)loadItemForTypeIdentifier:(NSString *)typeIdentifier options:(NSDictionary *)options completionHandler:(NSItemProviderCompletionHandler)completionHandler {
    Class expected = completionHandler ? F47BlockObjectClass(completionHandler) : Nil;
    _F47ItemRep *rep = [self _repForTypeIdentifier:typeIdentifier];
    if (!rep) {
        completionHandler(nil, F47ItemError(NSItemProviderItemUnavailableError, typeIdentifier));
        return;
    }
    if (rep->kind == F47RepLegacy) {
        ((NSItemProviderLoadHandler)rep->handler)(^(id item, NSError *error) {
            NSError *coerceError = nil;
            id value = [self _coerceItem:item toClass:expected type:typeIdentifier error:&coerceError];
            completionHandler(value, error ? error : coerceError);
        }, expected, options);
        return;
    }
    void (^deliver)(id, NSError *) = ^(id item, NSError *error) {
        NSError *coerceError = nil;
        id value = [self _coerceItem:item toClass:expected type:typeIdentifier error:&coerceError];
        completionHandler(value, error ? error : coerceError);
    };
    if (rep->kind == F47RepData) {
        ((NSProgress *(^)(void (^)(NSData *, NSError *)))rep->handler)(^(NSData *data, NSError *error) {
            deliver(data, error);
        });
    } else {
        ((NSProgress *(^)(void (^)(NSURL *, BOOL, NSError *)))rep->handler)(^(NSURL *url, BOOL coordinated, NSError *error) {
            deliver(url, error);
        });
    }
}

- (NSItemProviderLoadHandler)previewImageHandler {
    return [[_previewImageHandler retain] autorelease];
}

- (void)setPreviewImageHandler:(NSItemProviderLoadHandler)handler {
    NSItemProviderLoadHandler copy = handler ? (NSItemProviderLoadHandler)_Block_copy((const void *)handler) : nil;
    if (_previewImageHandler)
        _Block_release((const void *)_previewImageHandler);
    _previewImageHandler = copy;
}

- (void)loadPreviewImageWithOptions:(NSDictionary *)options completionHandler:(NSItemProviderCompletionHandler)completionHandler {
    if (_previewImageHandler) {
        Class expected = completionHandler ? F47BlockObjectClass(completionHandler) : Nil;
        _previewImageHandler(^(id item, NSError *error) {
            NSError *coerceError = nil;
            id value = [self _coerceItem:item toClass:expected type:@"preview" error:&coerceError];
            completionHandler(value, error ? error : coerceError);
        }, expected, options);
        return;
    }
    completionHandler(nil, F47ItemError(NSItemProviderItemUnavailableError, @"preview"));
}

- (id)copyWithZone:(NSZone *)zone {
    NSItemProvider *copy = [[NSItemProvider allocWithZone:zone] init];
    for (_F47ItemRep *rep in _representations) {
        _F47ItemRep *newRep = [[_F47ItemRep alloc] init];
        newRep->typeIdentifier = [rep->typeIdentifier copy];
        newRep->visibility = rep->visibility;
        newRep->fileOptions = rep->fileOptions;
        newRep->kind = rep->kind;
        newRep->handler = (id)_Block_copy((const void *)rep->handler);
        [copy->_representations addObject:newRep];
        [newRep release];
    }
    copy->_suggestedName = [_suggestedName copy];
    return copy;
}

@end

@interface NSString (NSItemProvider) <NSItemProviderReading, NSItemProviderWriting>
@end

@implementation NSString (NSItemProvider)

+ (NSArray *)readableTypeIdentifiersForItemProvider {
    return [NSArray arrayWithObjects:@"public.utf8-plain-text", @"public.utf16-external-plain-text",
            @"public.utf16-plain-text", @"public.plain-text", @"public.url", nil];
}

+ (instancetype)objectWithItemProviderData:(NSData *)data typeIdentifier:(NSString *)typeIdentifier error:(NSError **)outError {
    NSStringEncoding encoding = NSUTF8StringEncoding;
    if ([typeIdentifier isEqualToString:@"public.utf16-plain-text"] ||
        [typeIdentifier isEqualToString:@"public.utf16-external-plain-text"])
        encoding = NSUnicodeStringEncoding;
    NSString *string = [[[self alloc] initWithData:data encoding:encoding] autorelease];
    if (!string && outError)
        *outError = [NSError errorWithDomain:NSCocoaErrorDomain code:3840 userInfo:nil];
    return string;
}

+ (NSArray *)writableTypeIdentifiersForItemProvider {
    return [NSArray arrayWithObject:@"public.utf8-plain-text"];
}

- (NSProgress *)loadDataWithTypeIdentifier:(NSString *)typeIdentifier forItemProviderCompletionHandler:(void (^)(NSData *, NSError *))completionHandler {
    NSData *data = [self dataUsingEncoding:NSUTF8StringEncoding];
    completionHandler(data, data ? nil : [NSError errorWithDomain:NSCocoaErrorDomain code:3840 userInfo:nil]);
    return [NSProgress progressWithTotalUnitCount:100];
}

@end
