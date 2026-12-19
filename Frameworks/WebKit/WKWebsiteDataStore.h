/* SPDX-License-Identifier: MPL-2.0 */
#ifndef WKWebsiteDataStore_h
#define WKWebsiteDataStore_h

#import <WebKit/WKFoundation.h>

NS_ASSUME_NONNULL_BEGIN

@class WKHTTPCookieStore;

WK_EXTERN NSString * const WKWebsiteDataTypeDiskCache;
WK_EXTERN NSString * const WKWebsiteDataTypeMemoryCache;
WK_EXTERN NSString * const WKWebsiteDataTypeOfflineWebApplicationCache;
WK_EXTERN NSString * const WKWebsiteDataTypeCookies;
WK_EXTERN NSString * const WKWebsiteDataTypeSessionStorage;
WK_EXTERN NSString * const WKWebsiteDataTypeLocalStorage;
WK_EXTERN NSString * const WKWebsiteDataTypeWebSQLDatabases;
WK_EXTERN NSString * const WKWebsiteDataTypeIndexedDBDatabases;

WK_EXTERN
@interface WKWebsiteDataRecord : NSObject
@property (nonatomic, readonly, copy) NSString *displayName;
@property (nonatomic, readonly, copy) NSSet *dataTypes;
@end

WK_EXTERN
@interface WKWebsiteDataStore : NSObject <NSSecureCoding>

+ (WKWebsiteDataStore *)defaultDataStore;
+ (WKWebsiteDataStore *)nonPersistentDataStore;

+ (instancetype)new NS_UNAVAILABLE;
- (instancetype)init NS_UNAVAILABLE;

@property (nonatomic, readonly, getter=isPersistent) BOOL persistent;
@property (nonatomic, readonly) WKHTTPCookieStore *httpCookieStore;
@property (nonatomic, readonly, nullable) NSUUID *identifier;

+ (NSSet *)allWebsiteDataTypes;

- (void)fetchDataRecordsOfTypes:(NSSet *)dataTypes
              completionHandler:(WK_SWIFT_UI_ACTOR void (^)(NSArray *))completionHandler;

- (void)removeDataOfTypes:(NSSet *)dataTypes
           forDataRecords:(NSArray *)dataRecords
        completionHandler:(WK_SWIFT_UI_ACTOR void (^)(void))completionHandler;

- (void)removeDataOfTypes:(NSSet *)dataTypes
            modifiedSince:(NSDate *)date
        completionHandler:(WK_SWIFT_UI_ACTOR void (^)(void))completionHandler;

@end

NS_ASSUME_NONNULL_END

#endif /* WKWebsiteDataStore_h */
