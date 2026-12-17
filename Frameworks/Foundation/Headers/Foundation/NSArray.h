/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSObject.h>
#import <Foundation/NSRange.h>
#import <Foundation/NSEnumerator.h>
#import <Foundation/NSOrderedCollectionDifference.h>

@class NSString, NSDictionary, NSPredicate, NSIndexSet, NSURL, HIDEvent, NSData, NSError;

@interface NSArray <HIDEvent> : NSObject <NSCopying, NSMutableCopying, NSSecureCoding, NSFastEnumeration>

- initWithArray:(NSArray *)array;
- initWithArray:(NSArray *)array copyItems:(BOOL)copyItems;
- initWithContentsOfFile:(NSString *)path;
- initWithContentsOfURL:(NSURL *)url;
- (instancetype)initWithContentsOfURL:(NSURL *)url error:(NSError **)error;
- initWithObjects:(id *)objects count:(NSUInteger)count;
- initWithObjects:object, ...;

+ array;
+ arrayWithContentsOfFile:(NSString *)path;
+ arrayWithContentsOfURL:(NSURL *)url;
+ (NSArray *)arrayWithContentsOfURL:(NSURL *)url error:(NSError **)error;
+ arrayWithObject:object;
+ arrayWithObjects:object, ...;

+ arrayWithArray:(NSArray *)array;
+ arrayWithObjects:(id *)objects count:(NSUInteger)count;

- (NSUInteger)count;
- objectAtIndex:(NSUInteger)index;
- objectAtIndexedSubscript:(NSUInteger)index;

- (void)getObjects:(id *)objects;
- (void)getObjects:(id *)objects range:(NSRange)range;

- (NSArray *)objectsAtIndexes:(NSIndexSet *)indexes;

- (NSArray *)subarrayWithRange:(NSRange)range;

- (BOOL)isEqualToArray:(NSArray *)array;

- (NSUInteger)indexOfObject:object;
- (NSUInteger)indexOfObject:object inRange:(NSRange)range;

- (NSUInteger)indexOfObjectIdenticalTo:object;
- (NSUInteger)indexOfObjectIdenticalTo:object inRange:(NSRange)range;

- (NSUInteger)indexOfObject:(id)object inSortedRange:(NSRange)range options:(NSBinarySearchingOptions)opts usingComparator:(NSComparator)comparator;

- (NSEnumerator *)objectEnumerator;
- (NSEnumerator *)reverseObjectEnumerator;

- (NSArray *)arrayByAddingObject:object;
- (NSArray *)arrayByAddingObjectsFromArray:(NSArray *)array;
- (NSString *)componentsJoinedByString:(NSString *)string;

- (BOOL)containsObject:object;

- firstObjectCommonWithArray:(NSArray *)array;

- firstObject;
- lastObject;

- (NSArray *)sortedArrayUsingSelector:(SEL)selector;
- (NSArray *)sortedArrayUsingFunction:(NSInteger (*)(id, id, void *))function
                              context:(void *)context;
- (NSArray *)sortedArrayUsingFunction:(NSInteger (*)(id, id, void *))function
                              context:(void *)context
                                 hint:(NSData *)hint;
- (NSArray *)pathsMatchingExtensions:(NSArray *)filterTypes;

- (BOOL)writeToFile:(NSString *)path atomically:(BOOL)atomically;
- (BOOL)writeToURL:(NSURL *)aURL atomically:(BOOL)atomically;
- (BOOL)writeToURL:(NSURL *)aURL error:(NSError **)error;

- (NSOrderedCollectionDifference *)differenceFromArray:(NSArray *)other;
- (NSOrderedCollectionDifference *)differenceFromArray:(NSArray *)other
                                           withOptions:(NSOrderedCollectionDifferenceCalculationOptions)options;
- (NSOrderedCollectionDifference *)differenceFromArray:(NSArray *)other
                                           withOptions:(NSOrderedCollectionDifferenceCalculationOptions)options
                                  usingEquivalenceTest:(BOOL (^)(id obj1, id obj2))block;
- (NSArray *)arrayByApplyingDifference:(NSOrderedCollectionDifference *)difference;

- (void)makeObjectsPerformSelector:(SEL)selector;
- (void)makeObjectsPerformSelector:(SEL)selector withObject:object;

- (NSString *)descriptionWithLocale:(NSDictionary *)locale;
- (NSString *)descriptionWithLocale:(NSDictionary *)locale indent:(NSUInteger)indent;

- (NSArray *)sortedArrayUsingDescriptors:(NSArray *)descriptors;
- (NSArray *)filteredArrayUsingPredicate:(NSPredicate *)predicate;

- (void)enumerateObjectsUsingBlock:(void (^)(id obj, NSUInteger idx, BOOL *stop))block;
- (void)enumerateObjectsWithOptions:(NSUInteger)opts usingBlock:(void (^)(id obj, NSUInteger idx, BOOL *stop))block;
- (void)enumerateObjectsAtIndexes:(NSIndexSet *)indexes options:(NSUInteger)opts usingBlock:(void (^)(id obj, NSUInteger idx, BOOL *stop))block;
- (NSUInteger)indexOfObjectPassingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate;
- (NSUInteger)indexOfObjectWithOptions:(NSUInteger)opts passingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate;
- (NSUInteger)indexOfObjectAtIndexes:(NSIndexSet *)indexes options:(NSUInteger)opts passingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate;
- (NSIndexSet *)indexesOfObjectsPassingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate;
- (NSIndexSet *)indexesOfObjectsWithOptions:(NSUInteger)opts passingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate;
- (NSIndexSet *)indexesOfObjectsAtIndexes:(NSIndexSet *)indexes options:(NSUInteger)opts passingTest:(BOOL (^)(id obj, NSUInteger idx, BOOL *stop))predicate;
- (NSArray *)sortedArrayUsingComparator:(NSComparisonResult (^)(id obj1, id obj2))cmptr;
- (NSArray *)sortedArrayWithOptions:(NSUInteger)opts usingComparator:(NSComparisonResult (^)(id obj1, id obj2))cmptr;
@end

#import <Foundation/NSMutableArray.h>
