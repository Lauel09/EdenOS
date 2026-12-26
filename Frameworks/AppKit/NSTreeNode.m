/* SPDX-License-Identifier: MPL-2.0 */
/* NSTreeNode implementation. */
#import "NSTreeNode.h"

@interface NSTreeNode ()
@property (nullable, weak, readwrite) NSTreeNode *parentNode;
- (NSMutableArray *)_backingChildren;
@end

/* A mutable array proxy that keeps child parent links in sync. */
@interface _NSTreeNodeChildArray : NSMutableArray
- (instancetype)initWithOwner:(NSTreeNode *)owner
                      backing:(NSMutableArray *)backing;
@end

@implementation _NSTreeNodeChildArray {
    NSTreeNode *_owner;
    NSMutableArray *_backing;
}

- (instancetype)initWithOwner:(NSTreeNode *)owner
                      backing:(NSMutableArray *)backing {
    self = [super init];
    if (self != nil) {
        _owner = owner;
        _backing = [backing retain];
    }
    return self;
}

- (void)dealloc {
    [_backing release];
    [super dealloc];
}

- (NSUInteger)count {
    return [_backing count];
}

- (id)objectAtIndex:(NSUInteger)index {
    return [_backing objectAtIndex:index];
}

- (void)insertObject:(id)object atIndex:(NSUInteger)index {
    if (object != nil) {
        [_backing insertObject:object atIndex:index];
        [(NSTreeNode *)object setParentNode:_owner];
    }
}

- (void)removeObjectAtIndex:(NSUInteger)index {
    NSTreeNode *node = [[_backing objectAtIndex:index] retain];
    if (node.parentNode == _owner)
        [node setParentNode:nil];
    [_backing removeObjectAtIndex:index];
    [node release];
}

- (void)addObject:(id)object {
    if (object != nil)
        [self insertObject:object atIndex:[_backing count]];
}

- (void)removeLastObject {
    if ([_backing count] > 0)
        [self removeObjectAtIndex:[_backing count] - 1];
}

- (void)replaceObjectAtIndex:(NSUInteger)index withObject:(id)object {
    if (object == nil)
        return;
    NSTreeNode *old = [_backing objectAtIndex:index];
    if (old.parentNode == _owner)
        [old setParentNode:nil];
    [_backing replaceObjectAtIndex:index withObject:object];
    [(NSTreeNode *)object setParentNode:_owner];
}

@end

@implementation NSTreeNode {
    id _representedObject;
    NSMutableArray *_childNodes;
    _NSTreeNodeChildArray *_childNodesProxy;
    NSTreeNode *_parentNode;
}

- (instancetype)initWithRepresentedObject:(id)modelObject {
    self = [super init];
    if (self != nil) {
        _representedObject = [modelObject retain];
        _childNodes = [[NSMutableArray alloc] init];
    }
    return self;
}

+ (instancetype)treeNodeWithRepresentedObject:(id)modelObject {
    return [[[self alloc] initWithRepresentedObject:modelObject] autorelease];
}

- (void)dealloc {
    for (NSTreeNode *child in _childNodes) {
        if (child.parentNode == self)
            child.parentNode = nil;
    }
    [_representedObject release];
    [_childNodesProxy release];
    [_childNodes release];
    [super dealloc];
}

- (id)representedObject {
    return _representedObject;
}

- (NSTreeNode *)parentNode {
    return _parentNode;
}

- (void)setParentNode:(NSTreeNode *)parentNode {
    _parentNode = parentNode;
}

- (NSMutableArray *)_backingChildren {
    return _childNodes;
}

- (NSArray<NSTreeNode *> *)childNodes {
    return [[_childNodes copy] autorelease];
}

- (NSMutableArray *)mutableChildNodes {
    if (_childNodesProxy == nil)
        _childNodesProxy = [[_NSTreeNodeChildArray alloc] initWithOwner:self
                                                               backing:_childNodes];
    return _childNodesProxy;
}

- (BOOL)isLeaf {
    return [_childNodes count] == 0;
}

- (NSIndexPath *)indexPath {
    NSMutableArray *indices = [NSMutableArray array];
    NSTreeNode *node = self;
    NSTreeNode *parent = self.parentNode;
    while (parent != nil) {
        NSUInteger index = [parent->_childNodes indexOfObjectIdenticalTo:node];
        if (index == NSNotFound)
            break;
        [indices insertObject:[NSNumber numberWithUnsignedInteger:index] atIndex:0];
        node = parent;
        parent = parent.parentNode;
    }
    NSIndexPath *path = nil;
    for (NSNumber *number in indices) {
        NSUInteger index = [number unsignedIntegerValue];
        path = path != nil ? [path indexPathByAddingIndex:index]
                           : [NSIndexPath indexPathWithIndex:index];
    }
    return path != nil ? path : [[[NSIndexPath alloc] init] autorelease];
}

- (NSTreeNode *)descendantNodeAtIndexPath:(NSIndexPath *)indexPath {
    if (indexPath == nil || indexPath.length == 0)
        return nil;
    NSTreeNode *node = self;
    for (NSUInteger position = 0; position < indexPath.length; position++) {
        NSUInteger index = [indexPath indexAtPosition:position];
        if (index >= [node->_childNodes count])
            return nil;
        node = [node->_childNodes objectAtIndex:index];
    }
    return node;
}

- (void)sortWithSortDescriptors:(NSArray<NSSortDescriptor *> *)sortDescriptors
                     recursively:(BOOL)recursively {
    if ([sortDescriptors count] > 0) {
        NSArray *sorted = [_childNodes sortedArrayUsingComparator:^NSComparisonResult(id lhs, id rhs) {
            id left = [(NSTreeNode *)lhs representedObject];
            id right = [(NSTreeNode *)rhs representedObject];
            for (NSSortDescriptor *descriptor in sortDescriptors) {
                NSComparisonResult result = [descriptor compareObject:left toObject:right];
                if (result != NSOrderedSame)
                    return result;
            }
            return NSOrderedSame;
        }];
        [_childNodes setArray:sorted];
    }
    if (recursively) {
        for (NSTreeNode *child in _childNodes)
            [child sortWithSortDescriptors:sortDescriptors recursively:YES];
    }
}

@end
