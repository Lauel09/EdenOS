/* SPDX-License-Identifier: MPL-2.0 */
/* NSTreeNode — node in a tree model with parent/index-path maintenance. */
#ifndef EDEN_NS_TREE_NODE_H
#define EDEN_NS_TREE_NODE_H

#import <Foundation/Foundation.h>

@class NSIndexPath, NSSortDescriptor, NSTreeController;

NS_ASSUME_NONNULL_BEGIN

@interface NSTreeNode : NSObject

+ (instancetype)treeNodeWithRepresentedObject:(nullable id)modelObject;
- (instancetype)initWithRepresentedObject:(nullable id)modelObject;

@property (nullable, readonly, strong) id representedObject;
@property (readonly) NSIndexPath *indexPath;
@property (getter=isLeaf, readonly) BOOL leaf;
@property (nullable, readonly, copy) NSArray<NSTreeNode *> *childNodes;
@property (readonly, strong) NSMutableArray *mutableChildNodes;
@property (nullable, readonly, weak) NSTreeNode *parentNode;

- (nullable NSTreeNode *)descendantNodeAtIndexPath:(NSIndexPath *)indexPath;
- (void)sortWithSortDescriptors:(NSArray<NSSortDescriptor *> *)sortDescriptors
                     recursively:(BOOL)recursively;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TREE_NODE_H */
