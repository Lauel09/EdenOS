/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKContentRuleListStore_h
#define WKContentRuleListStore_h

#import <WebKit/WKFoundation.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

WK_EXTERN
@interface WKContentRuleList : NSObject
@property (nonatomic, readonly, copy) NSString *identifier;
@end

WK_EXTERN
@interface WKContentRuleListStore : NSObject

+ (instancetype)defaultStore;
+ (nullable instancetype)storeWithURL:(NSURL *)url;

- (void)compileContentRuleListForIdentifier:(NSString *)identifier
                     encodedContentRuleList:(NSString *)encodedContentRuleList
                          completionHandler:(void (^ _Nullable)(WKContentRuleList * _Nullable ruleList, NSError * _Nullable error))completionHandler;

- (void)lookUpContentRuleListForIdentifier:(NSString *)identifier
                         completionHandler:(void (^)(WKContentRuleList * _Nullable ruleList, NSError * _Nullable error))completionHandler;

- (void)removeContentRuleListForIdentifier:(NSString *)identifier
                         completionHandler:(void (^ _Nullable)(NSError * _Nullable error))completionHandler;

- (void)getAvailableContentRuleListIdentifiers:(void (^)(NSArray * _Nullable identifiers))completionHandler;

@end

NS_ASSUME_NONNULL_END

#endif /* WKContentRuleListStore_h */
