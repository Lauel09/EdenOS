/* SPDX-License-Identifier: MPL-2.0
 * WKContentRuleListStore.m -- Content rule list compilation, storage, lookup,
 * and removal backed by NSJSONSerialization + on-disk/in-memory store.
 */
#import <WebKit/WKContentRuleListStore.h>
#import <WebKit/WKError.h>

@interface WKContentRuleList ()
@property (nonatomic, copy) NSString *identifier;
@property (nonatomic, copy) NSArray *rules;
- (instancetype)initWithIdentifier:(NSString *)identifier rules:(NSArray *)rules;
@end

@implementation WKContentRuleList

- (instancetype)initWithIdentifier:(NSString *)identifier rules:(NSArray *)rules
{
    self = [super init];
    if (self != nil) {
        _identifier = [identifier copy];
        _rules = [rules copy];
    }
    return self;
}

@end

@implementation WKContentRuleListStore {
    NSURL *_storeURL;
    NSMutableDictionary *_lists;
    dispatch_queue_t _queue;
}

+ (instancetype)defaultStore
{
    static WKContentRuleListStore *sDefault = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        NSString *dir = [NSTemporaryDirectory() stringByAppendingPathComponent:@"EdenWebKitContentRuleLists"];
        sDefault = [[self alloc] initWithURL:[NSURL fileURLWithPath:dir isDirectory:YES]];
    });
    return sDefault;
}

+ (nullable instancetype)storeWithURL:(NSURL *)url
{
    if (url == nil) {
        return nil;
    }
    return [[self alloc] initWithURL:url];
}

- (instancetype)initWithURL:(NSURL *)url
{
    self = [super init];
    if (self != nil) {
        _storeURL = [url copy];
        _lists = [[NSMutableDictionary alloc] init];
        _queue = dispatch_queue_create("org.edenos.webkit.contentruleliststore", DISPATCH_QUEUE_SERIAL);
        if ([_storeURL isFileURL]) {
            [[NSFileManager defaultManager] createDirectoryAtURL:_storeURL
                                     withIntermediateDirectories:YES
                                                      attributes:nil
                                                           error:nil];
        }
    }
    return self;
}

- (NSURL *)_fileURLForIdentifier:(NSString *)identifier
{
    if (![_storeURL isFileURL] || identifier.length == 0) {
        return nil;
    }
    NSString *safe = [identifier stringByReplacingOccurrencesOfString:@"/" withString:@"_"];
    return [_storeURL URLByAppendingPathComponent:[safe stringByAppendingPathExtension:@"json"]];
}

- (void)compileContentRuleListForIdentifier:(NSString *)identifier
                     encodedContentRuleList:(NSString *)encodedContentRuleList
                          completionHandler:(void (^ _Nullable)(WKContentRuleList * _Nullable, NSError * _Nullable))completionHandler
{
    NSString *identCopy = [identifier copy];
    NSString *jsonCopy = [encodedContentRuleList copy];

    dispatch_async(_queue, ^{
        NSError *err = nil;
        WKContentRuleList *result = nil;

        if (identCopy.length == 0 || jsonCopy.length == 0) {
            err = [NSError errorWithDomain:WKErrorDomain
                                      code:WKErrorContentRuleListStoreCompileFailed
                                  userInfo:@{ NSLocalizedDescriptionKey: @"Invalid content rule list identifier or JSON" }];
        } else {
            NSData *data = [jsonCopy dataUsingEncoding:NSUTF8StringEncoding];
            NSError *parseErr = nil;
            id parsed = [NSJSONSerialization JSONObjectWithData:data options:0 error:&parseErr];
            if (![parsed isKindOfClass:[NSArray class]]) {
                err = [NSError errorWithDomain:WKErrorDomain
                                          code:WKErrorContentRuleListStoreCompileFailed
                                      userInfo:@{ NSLocalizedDescriptionKey: parseErr.localizedDescription ?: @"Content rule list must be a JSON array" }];
            } else {
                result = [[WKContentRuleList alloc] initWithIdentifier:identCopy rules:(NSArray *)parsed];
                self->_lists[identCopy] = result;
                NSURL *fileURL = [self _fileURLForIdentifier:identCopy];
                if (fileURL != nil) {
                    [data writeToURL:fileURL atomically:YES];
                }
            }
        }

        if (completionHandler != nil) {
            completionHandler(result, err);
        }
    });
}

- (void)lookUpContentRuleListForIdentifier:(NSString *)identifier
                         completionHandler:(void (^)(WKContentRuleList * _Nullable, NSError * _Nullable))completionHandler
{
    NSString *identCopy = [identifier copy];
    dispatch_async(_queue, ^{
        WKContentRuleList *found = identCopy ? self->_lists[identCopy] : nil;
        if (found == nil && identCopy.length > 0) {
            NSURL *fileURL = [self _fileURLForIdentifier:identCopy];
            if (fileURL != nil) {
                NSData *data = [NSData dataWithContentsOfURL:fileURL];
                if (data != nil) {
                    id parsed = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
                    if ([parsed isKindOfClass:[NSArray class]]) {
                        found = [[WKContentRuleList alloc] initWithIdentifier:identCopy rules:(NSArray *)parsed];
                        self->_lists[identCopy] = found;
                    }
                }
            }
        }
        NSError *err = nil;
        if (found == nil) {
            err = [NSError errorWithDomain:WKErrorDomain
                                      code:WKErrorContentRuleListStoreLookUpFailed
                                  userInfo:@{ NSLocalizedDescriptionKey: @"Content rule list not found" }];
        }
        if (completionHandler != nil) {
            completionHandler(found, err);
        }
    });
}

- (void)removeContentRuleListForIdentifier:(NSString *)identifier
                         completionHandler:(void (^ _Nullable)(NSError * _Nullable))completionHandler
{
    NSString *identCopy = [identifier copy];
    dispatch_async(_queue, ^{
        NSError *err = nil;
        if (identCopy.length > 0) {
            [self->_lists removeObjectForKey:identCopy];
            NSURL *fileURL = [self _fileURLForIdentifier:identCopy];
            if (fileURL != nil) {
                [[NSFileManager defaultManager] removeItemAtURL:fileURL error:nil];
            }
        }
        if (completionHandler != nil) {
            completionHandler(err);
        }
    });
}

- (void)getAvailableContentRuleListIdentifiers:(void (^)(NSArray * _Nullable))completionHandler
{
    dispatch_async(_queue, ^{
        NSArray *ids = [self->_lists allKeys];
        if (completionHandler != nil) {
            completionHandler(ids);
        }
    });
}

@end
