/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSDiffableDataSource.h — NSDiffableDataSourceSnapshot + Heckel O(N) diffing
 *                          for NSTableView and NSCollectionView (macOS 10.15+/11+)
 * Copyright (C) 2026 EdenOS Contributors
 */

#import <Foundation/Foundation.h>
#import <AppKit/AppKitExport.h>
#import <AppKit/NSTableView.h>
#import <AppKit/NSCollectionView.h>

@class NSTableColumn, NSTableRowView, NSView;

@interface NSDiffableDataSourceSnapshot : NSObject <NSCopying> {
    NSMutableArray *_sectionIdentifiers;
    NSMutableSet *_sectionSet;
    NSMutableDictionary *_itemsBySection;
    NSMutableDictionary *_itemToSection;
    NSMutableSet *_reloadedItems;
    NSMutableSet *_reloadedSections;
    NSArray *_cachedFlatItems;
    NSInteger _itemCount;
    BOOL _sharedStorage;
}

@property (readonly) NSInteger numberOfItems;
@property (readonly) NSInteger numberOfSections;
@property (readonly) NSArray *sectionIdentifiers;
@property (readonly) NSArray *itemIdentifiers;

- (NSInteger)numberOfItemsInSection:(id)sectionIdentifier;
- (NSArray *)itemIdentifiersInSectionWithIdentifier:(id)sectionIdentifier;
- (id)sectionIdentifierForSectionContainingItemIdentifier:(id)itemIdentifier;

- (NSInteger)indexOfItemIdentifier:(id)itemIdentifier;
- (NSInteger)indexOfSectionIdentifier:(id)sectionIdentifier;

- (void)appendItemsWithIdentifiers:(NSArray *)identifiers;
- (void)appendItemsWithIdentifiers:(NSArray *)identifiers intoSectionWithIdentifier:(id)sectionIdentifier;

- (void)insertItemsWithIdentifiers:(NSArray *)identifiers beforeItemWithIdentifier:(id)itemIdentifier;
- (void)insertItemsWithIdentifiers:(NSArray *)identifiers afterItemWithIdentifier:(id)itemIdentifier;

- (void)deleteItemsWithIdentifiers:(NSArray *)identifiers;
- (void)deleteAllItems;

- (void)moveItemWithIdentifier:(id)fromIdentifier beforeItemWithIdentifier:(id)toIdentifier;
- (void)moveItemWithIdentifier:(id)fromIdentifier afterItemWithIdentifier:(id)toIdentifier;

- (void)reloadItemsWithIdentifiers:(NSArray *)identifiers;

- (void)appendSectionsWithIdentifiers:(NSArray *)sectionIdentifiers;
- (void)insertSectionsWithIdentifiers:(NSArray *)sectionIdentifiers beforeSectionWithIdentifier:(id)toSectionIdentifier;
- (void)insertSectionsWithIdentifiers:(NSArray *)sectionIdentifiers afterSectionWithIdentifier:(id)toSectionIdentifier;
- (void)deleteSectionsWithIdentifiers:(NSArray *)sectionIdentifiers;
- (void)moveSectionWithIdentifier:(id)fromSectionIdentifier beforeSectionWithIdentifier:(id)toSectionIdentifier;
- (void)moveSectionWithIdentifier:(id)fromSectionIdentifier afterSectionWithIdentifier:(id)toSectionIdentifier;
- (void)reloadSectionsWithIdentifiers:(NSArray *)sectionIdentifiers;

/* Internal helpers */
- (NSSet *)_reloadedItems;
- (NSSet *)_reloadedSections;
- (void)_clearReloadedTracking;

@end

typedef NSView *(^NSTableViewDiffableDataSourceCellProvider)(NSTableView *tableView, NSTableColumn *tableColumn, NSInteger row, id itemIdentifier);
typedef NSView *(^NSTableViewDiffableDataSourceSectionHeaderViewProvider)(NSTableView *tableView, NSInteger row, id sectionIdentifier);
typedef NSTableRowView *(^NSTableViewDiffableDataSourceRowViewProvider)(NSTableView *tableView, NSInteger row, id itemIdentifier);

@interface NSTableViewDiffableDataSource : NSObject <NSTableViewDataSource, NSTableViewDelegate> {
    NSTableView *_tableView;
    NSTableViewDiffableDataSourceCellProvider _cellProvider;
    NSTableViewDiffableDataSourceSectionHeaderViewProvider _sectionHeaderViewProvider;
    NSTableViewDiffableDataSourceRowViewProvider _rowViewProvider;
    NSTableViewAnimationOptions _defaultRowAnimation;
    NSDiffableDataSourceSnapshot *_currentSnapshot;
    NSMutableArray *_rowEntries; /* Flat row entries: raw items if !_hasSectionHeaders, else _EdenTableDiffRowEntry */
    BOOL _hasSectionHeaders;
    BOOL _lookupMapsDirty;
    NSMutableDictionary *_itemToRowMap;
    NSMutableDictionary *_sectionToRowMap;
}

- (instancetype)initWithTableView:(NSTableView *)tableView
                     cellProvider:(NSTableViewDiffableDataSourceCellProvider)cellProvider;

@property (copy) NSTableViewDiffableDataSourceSectionHeaderViewProvider sectionHeaderViewProvider;
@property (copy) NSTableViewDiffableDataSourceRowViewProvider rowViewProvider;
@property NSTableViewAnimationOptions defaultRowAnimation;

- (NSDiffableDataSourceSnapshot *)snapshot;
- (void)applySnapshot:(NSDiffableDataSourceSnapshot *)snapshot animatingDifferences:(BOOL)animatingDifferences;
- (void)applySnapshot:(NSDiffableDataSourceSnapshot *)snapshot animatingDifferences:(BOOL)animatingDifferences completion:(void (^)(void))completion;

- (id)itemIdentifierForRow:(NSInteger)row;
- (NSInteger)rowForItemIdentifier:(id)identifier;
- (id)sectionIdentifierForRow:(NSInteger)row;
- (NSInteger)rowForSectionIdentifier:(id)identifier;

@end

typedef NSCollectionViewItem *(^NSCollectionViewDiffableDataSourceItemProvider)(NSCollectionView *collectionView, NSIndexPath *indexPath, id itemIdentifier);
typedef NSView *(^NSCollectionViewDiffableDataSourceSupplementaryViewProvider)(NSCollectionView *collectionView, NSString *elementKind, NSIndexPath *indexPath);

@interface NSCollectionViewDiffableDataSource : NSObject <NSCollectionViewDataSource> {
    NSCollectionView *_collectionView;
    NSCollectionViewDiffableDataSourceItemProvider _itemProvider;
    NSCollectionViewDiffableDataSourceSupplementaryViewProvider _supplementaryViewProvider;
    NSDiffableDataSourceSnapshot *_currentSnapshot;
}

- (instancetype)initWithCollectionView:(NSCollectionView *)collectionView
                          itemProvider:(NSCollectionViewDiffableDataSourceItemProvider)itemProvider;

@property (copy) NSCollectionViewDiffableDataSourceSupplementaryViewProvider supplementaryViewProvider;

- (NSDiffableDataSourceSnapshot *)snapshot;
- (void)applySnapshot:(NSDiffableDataSourceSnapshot *)snapshot animatingDifferences:(BOOL)animatingDifferences;
- (void)applySnapshot:(NSDiffableDataSourceSnapshot *)snapshot animatingDifferences:(BOOL)animatingDifferences completion:(void (^)(void))completion;

- (id)itemIdentifierForIndexPath:(NSIndexPath *)indexPath;
- (NSIndexPath *)indexPathForItemIdentifier:(id)identifier;

@end
