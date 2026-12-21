/* Copyright (c) 2009 Christopher J. W. Lloyd
                 2026 EdenOS Contributors (Modern 10.11+ NSCollectionViewItem)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSViewController.h>
#import <AppKit/NSTableCellView.h>

@class NSCollectionView, NSTextField, NSImageView, NSCollectionViewLayoutAttributes;

typedef NS_ENUM(NSInteger, NSCollectionViewItemHighlightState) {
    NSCollectionViewItemHighlightNone = 0,
    NSCollectionViewItemHighlightForSelection = 1,
    NSCollectionViewItemHighlightForDeselection = 2,
    NSCollectionViewItemHighlightAsDropTarget = 3
};

@protocol NSCollectionViewElement <NSObject, NSUserInterfaceItemIdentification>
@optional
- (void)prepareForReuse;
- (void)applyLayoutAttributes:(NSCollectionViewLayoutAttributes *)layoutAttributes;
@end

@interface NSCollectionViewItem : NSViewController <NSCoding, NSCopying, NSCollectionViewElement> {
    NSCollectionView *_collectionView;
    BOOL _isSelected;
    NSCollectionViewItemHighlightState _highlightState;
    NSTextField *_textField;
    NSImageView *_imageView;
    NSUserInterfaceItemIdentifier _reuseIdentifier;
}

@property (readonly, assign) NSCollectionView *collectionView;
@property (getter=isSelected) BOOL selected;
@property NSCollectionViewItemHighlightState highlightState;
@property (assign) NSTextField *textField;
@property (assign) NSImageView *imageView;
@property (copy) NSUserInterfaceItemIdentifier identifier;
@property (readonly) NSArray *draggingImageComponents;

- (NSCollectionView *)collectionView;
- (void)_setCollectionView:(NSCollectionView *)collectionView;

- (BOOL)isSelected;
- (void)setSelected:(BOOL)value;

- (NSCollectionViewItemHighlightState)highlightState;
- (void)setHighlightState:(NSCollectionViewItemHighlightState)state;

- (NSTextField *)textField;
- (void)setTextField:(NSTextField *)textField;

- (NSImageView *)imageView;
- (void)setImageView:(NSImageView *)imageView;

- (NSUserInterfaceItemIdentifier)identifier;
- (void)setIdentifier:(NSUserInterfaceItemIdentifier)identifier;

- (void)prepareForReuse;
- (void)applyLayoutAttributes:(NSCollectionViewLayoutAttributes *)layoutAttributes;

@end
