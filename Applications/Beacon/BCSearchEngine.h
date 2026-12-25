/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
#ifndef BEACON_SEARCH_ENGINE_H
#define BEACON_SEARCH_ENGINE_H

#import <Foundation/Foundation.h>

typedef NS_ENUM(NSInteger, BCResultCategory) {
    BCResultCategoryApp = 0,
    BCResultCategoryFile = 1,
    BCResultCategoryCalc = 2,
};

@interface BCSearchResult : NSObject
@property (nonatomic, assign) BCResultCategory category;
@property (nonatomic, copy) NSString *categoryBadge;
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSString *subtitle;
@property (nonatomic, copy) NSString *path;
@property (nonatomic, copy) NSString *calcValueString;
@property (nonatomic, assign) NSInteger rankScore;
@end

@interface BCSearchEngine : NSObject
@property (nonatomic, copy) NSArray<NSString *> *appDirectories;
@property (nonatomic, copy) NSString *homeDirectory;

+ (BOOL)isBackgroundIndexingEnabled;
+ (int)openNetworkSocketCount;
+ (BOOL)evaluateExpression:(NSString *)expr outValue:(double *)outValue;
+ (NSString *)formatCalcNumber:(double)value;

- (instancetype)init;
- (instancetype)initWithAppDirectories:(NSArray<NSString *> *)appDirs
                         homeDirectory:(NSString *)homeDir;
- (NSArray<BCSearchResult *> *)searchForQuery:(NSString *)query;
- (BOOL)activateResult:(BCSearchResult *)result error:(NSString **)outError;
@end

#endif /* BEACON_SEARCH_ENGINE_H */
