/* SPDX-License-Identifier: MPL-2.0 */
#ifndef JSManagedValue_h
#define JSManagedValue_h

#include <JavaScriptCore/JavaScript.h>
#include <JavaScriptCore/WebKitAvailability.h>

#if defined(__OBJC__) && JSC_OBJC_API_ENABLED
#import <Foundation/Foundation.h>

@class JSValue;

JS_EXPORT
@interface JSManagedValue : NSObject
+ (JSManagedValue *)managedValueWithValue:(JSValue *)value;
+ (JSManagedValue *)managedValueWithValue:(JSValue *)value andOwner:(id)owner;
- (instancetype)initWithValue:(JSValue *)value;
@property (readonly, strong) JSValue *value;
@end

#endif
#endif /* JSManagedValue_h */
