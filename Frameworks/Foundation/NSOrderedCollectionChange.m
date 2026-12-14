/* SPDX-License-Identifier: MPL-2.0 */
/* ravynOS NSOrderedCollectionChange: clean-room from the public SDK header
   and host behaviour probes (tools/tests/F42-probe/ordered.m). */
#import <Foundation/NSOrderedCollectionChange.h>

@implementation NSOrderedCollectionChange

- (instancetype)initWithObject:(id)anObject
                          type:(NSCollectionChangeType)type
                         index:(NSUInteger)index
               associatedIndex:(NSUInteger)associatedIndex {
    self = [super init];
    if (self) {
        _object = [anObject retain];
        _changeType = type;
        _index = index;
        _associatedIndex = associatedIndex;
    }
    return self;
}

+ (NSOrderedCollectionChange *)changeWithObject:(id)anObject
                                           type:(NSCollectionChangeType)type
                                          index:(NSUInteger)index {
    return [[[self alloc] initWithObject:anObject type:type index:index
                        associatedIndex:NSNotFound] autorelease];
}

+ (NSOrderedCollectionChange *)changeWithObject:(id)anObject
                                           type:(NSCollectionChangeType)type
                                          index:(NSUInteger)index
                                associatedIndex:(NSUInteger)associatedIndex {
    return [[[self alloc] initWithObject:anObject type:type index:index
                        associatedIndex:associatedIndex] autorelease];
}

- (void)dealloc {
    [_object release];
    [super dealloc];
}

- (id)object { return _object; }
- (NSCollectionChangeType)changeType { return _changeType; }
- (NSUInteger)index { return _index; }
- (NSUInteger)associatedIndex { return _associatedIndex; }

@end
