/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _EDEN_SCRIPTINGBRIDGE_SBOBJECT_H_
#define _EDEN_SCRIPTINGBRIDGE_SBOBJECT_H_

#import <CoreServices/CoreServices.h>
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@class SBAppContext, SBElementArray;

@interface SBObject : NSObject <NSCoding> {
    AEDesc _specifier;
    SBAppContext *_ctx;
    id _reserved;
}

- (instancetype)init;
- (instancetype)initWithProperties:(NSDictionary *)properties;
- (instancetype)initWithData:(id)data;

- (nullable id)get;
- (nullable NSError *)lastError;
- (nullable NSDictionary *)properties;
- (void)setProperties:(nullable NSDictionary *)properties;

@end

@interface SBObject (SBGlueInterface)

- (instancetype)initWithElementCode:(DescType)code
                         properties:(nullable NSDictionary *)properties
                               data:(nullable id)data;
- (SBObject *)propertyWithCode:(AEKeyword)code;
- (SBObject *)propertyWithClass:(Class)cls code:(AEKeyword)code;
- (SBElementArray *)elementArrayWithCode:(DescType)code;
- (nullable id)sendEvent:(AEEventClass)eventClass
                      id:(AEEventID)eventID
              parameters:(DescType)firstParamCode, ...;
- (void)setTo:(nullable id)value;

@end

NS_ASSUME_NONNULL_END

#endif /* _EDEN_SCRIPTINGBRIDGE_SBOBJECT_H_ */
