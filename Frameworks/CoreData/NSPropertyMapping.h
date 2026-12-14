/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>

@class NSExpression, NSDictionary;

@interface NSPropertyMapping : NSObject {
    NSString *_name;
    NSExpression *_valueExpression;
    NSDictionary *_userInfo;
}

- (NSString *)name;
- (NSExpression *)valueExpression;
- (NSDictionary *)userInfo;

- (void)setName:(NSString *)value;
- (void)setValueExpression:(NSExpression *)value;
- (void)setUserInfo:(NSDictionary *)value;

@end
