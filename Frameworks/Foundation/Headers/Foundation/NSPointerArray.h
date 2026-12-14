/* SPDX-License-Identifier: MPL-2.0 */
#if !defined(__FOUNDATION_NSPOINTERARRAY__)
#define __FOUNDATION_NSPOINTERARRAY__ 1

#import <Foundation/NSObject.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSPointerFunctions.h>

@interface NSPointerArray : NSObject <NSFastEnumeration, NSCopying, NSSecureCoding>

- (instancetype)initWithOptions:(NSPointerFunctionsOptions)options;
- (instancetype)initWithPointerFunctions:(NSPointerFunctions *)functions;

+ (NSPointerArray *)pointerArrayWithOptions:(NSPointerFunctionsOptions)options;
+ (NSPointerArray *)pointerArrayWithPointerFunctions:(NSPointerFunctions *)functions;

@property (readonly, copy) NSPointerFunctions *pointerFunctions;

- (void *)pointerAtIndex:(NSUInteger)index;

- (void)addPointer:(void *)pointer;
- (void)removePointerAtIndex:(NSUInteger)index;
- (void)insertPointer:(void *)item atIndex:(NSUInteger)index;
- (void)replacePointerAtIndex:(NSUInteger)index withPointer:(void *)item;

- (void)compact;

@property NSUInteger count;

@end

@interface NSPointerArray (NSPointerArrayConveniences)

+ (NSPointerArray *)strongObjectsPointerArray;
+ (NSPointerArray *)weakObjectsPointerArray;

@property (readonly, copy) NSArray *allObjects;

@end

#endif
