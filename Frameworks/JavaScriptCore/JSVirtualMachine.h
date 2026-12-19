/* SPDX-License-Identifier: MPL-2.0 */
#ifndef JSVirtualMachine_h
#define JSVirtualMachine_h

#include <JavaScriptCore/JavaScript.h>
#include <JavaScriptCore/WebKitAvailability.h>

#if defined(__OBJC__) && JSC_OBJC_API_ENABLED
#import <Foundation/Foundation.h>

JS_EXPORT
@interface JSVirtualMachine : NSObject
- (instancetype)init;
- (void)addManagedReference:(id)object withOwner:(id)owner;
- (void)removeManagedReference:(id)object withOwner:(id)owner;
@end

#endif
#endif /* JSVirtualMachine_h */
