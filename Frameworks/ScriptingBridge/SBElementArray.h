/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _EDEN_SCRIPTINGBRIDGE_SBELEMENTARRAY_H_
#define _EDEN_SCRIPTINGBRIDGE_SBELEMENTARRAY_H_

#import <Foundation/Foundation.h>
#import <ScriptingBridge/SBObject.h>

NS_ASSUME_NONNULL_BEGIN

@interface SBElementArray : NSMutableArray {
    SBObject *_parent;
    DescType _elementCode;
    void *_reserved;
}

- (id)objectWithName:(NSString *)name;
- (id)objectWithID:(id)identifier;
- (id)objectAtLocation:(id)location;

- (NSArray *)arrayByApplyingSelector:(SEL)selector;
- (NSArray *)arrayByApplyingSelector:(SEL)aSelector withObject:(id)argument;

- (nullable NSArray *)get;

@end

NS_ASSUME_NONNULL_END

#endif /* _EDEN_SCRIPTINGBRIDGE_SBELEMENTARRAY_H_ */
