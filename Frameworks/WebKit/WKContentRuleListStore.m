/* SPDX-License-Identifier: MPL-2.0
 * WKContentRuleListStore.m -- Content rule list compilation, storage, lookup,
 * and removal backed by upstream WPE WebKit WebKitUserContentFilterStore.
 */
#import "WKInternal.h"
#import "WKWPEBridge.h"

@implementation WKContentRuleList {
    NSString *_identifier;
    WKWPEContentFilterBridge *_filterBridge;
}

- (instancetype)_initWithIdentifier:(NSString *)identifier filterBridge:(WKWPEContentFilterBridge *)filterBridge {
    self = [super init];
    if (self != nil) {
        _identifier = [identifier copy];
        _filterBridge = filterBridge;
    }
    return self;
}

- (NSString *)identifier {
    return _identifier;
}

- (nullable WKWPEContentFilterBridge *)_filterBridge {
    return _filterBridge;
}

@end

@implementation WKContentRuleListStore {
    NSURL *_storeURL;
    WKWPEContentRuleListStoreBridge *_bridge;
}

+ (instancetype)defaultStore {
    static WKContentRuleListStore *sDefault = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        NSString *dir = [NSTemporaryDirectory() stringByAppendingPathComponent:@"EdenWebKitContentRuleLists"];
        sDefault = [[self alloc] initWithURL:[NSURL fileURLWithPath:dir isDirectory:YES]];
    });
    return sDefault;
}

+ (nullable instancetype)storeWithURL:(NSURL *)url {
    if (url == nil) {
        return nil;
    }
    return [[self alloc] initWithURL:url];
}

- (instancetype)initWithURL:(NSURL *)url {
    self = [super init];
    if (self != nil) {
        _storeURL = [url copy];
        NSString *path = [_storeURL isFileURL]
                             ? [_storeURL path]
                             : [NSTemporaryDirectory() stringByAppendingPathComponent:@"EdenWebKitContentRuleLists"];
        [[NSFileManager defaultManager] createDirectoryAtPath:path
                                  withIntermediateDirectories:YES
                                                   attributes:nil
                                                        error:nil];
        _bridge = [[WKWPEContentRuleListStoreBridge alloc] initWithStoragePath:path];
    }
    return self;
}

- (void)compileContentRuleListForIdentifier:(NSString *)identifier
                     encodedContentRuleList:(NSString *)encodedContentRuleList
                          completionHandler:(void (^ _Nullable)(WKContentRuleList * _Nullable,
                                                                NSError * _Nullable))completionHandler {
    if (identifier.length == 0 || encodedContentRuleList.length == 0) {
        if (completionHandler) {
            NSError *err = [NSError errorWithDomain:WKErrorDomain
                                               code:WKErrorContentRuleListStoreCompileFailed
                                           userInfo:@{ NSLocalizedDescriptionKey : @"Invalid rule list identifier or JSON" }];
            WKDispatchMain(^{ completionHandler(nil, err); });
        }
        return;
    }

    NSString *identCopy = [identifier copy];
    [_bridge compileRuleListForIdentifier:identCopy
                              encodedJSON:encodedContentRuleList
                        completionHandler:^(WKWPEContentFilterBridge *filter, NSError *error) {
                            WKContentRuleList *list = nil;
                            if (filter && !error) {
                                list = [[WKContentRuleList alloc] _initWithIdentifier:identCopy filterBridge:filter];
                            }
                            if (completionHandler) {
                                completionHandler(list, error);
                            }
                        }];
}

- (void)lookUpContentRuleListForIdentifier:(NSString *)identifier
                         completionHandler:(void (^)(WKContentRuleList * _Nullable,
                                                     NSError * _Nullable))completionHandler {
    if (!completionHandler) {
        return;
    }
    if (identifier.length == 0) {
        NSError *err = [NSError errorWithDomain:WKErrorDomain
                                           code:WKErrorContentRuleListStoreLookUpFailed
                                       userInfo:@{ NSLocalizedDescriptionKey : @"Empty identifier" }];
        WKDispatchMain(^{ completionHandler(nil, err); });
        return;
    }

    NSString *identCopy = [identifier copy];
    [_bridge lookUpRuleListForIdentifier:identCopy
                       completionHandler:^(WKWPEContentFilterBridge *filter, NSError *error) {
                           WKContentRuleList *list = nil;
                           if (filter && !error) {
                               list = [[WKContentRuleList alloc] _initWithIdentifier:identCopy filterBridge:filter];
                           }
                           completionHandler(list, error);
                       }];
}

- (void)removeContentRuleListForIdentifier:(NSString *)identifier
                         completionHandler:(void (^ _Nullable)(NSError * _Nullable))completionHandler {
    if (identifier.length == 0) {
        if (completionHandler) {
            WKDispatchMain(^{ completionHandler(nil); });
        }
        return;
    }
    [_bridge removeRuleListForIdentifier:identifier completionHandler:completionHandler];
}

- (void)getAvailableContentRuleListIdentifiers:(void (^)(NSArray * _Nullable))completionHandler {
    if (!completionHandler) {
        return;
    }
    [_bridge fetchIdentifiersWithCompletionHandler:completionHandler];
}

@end
