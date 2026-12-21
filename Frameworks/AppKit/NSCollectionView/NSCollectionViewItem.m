/* Copyright (c) 2009 Christopher J. W. Lloyd
                 2026 EdenOS Contributors (Modern 10.11+ NSCollectionViewItem)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSCollectionViewItem.h>
#import <AppKit/NSCollectionViewLayout.h>
#import <AppKit/NSView.h>
#import <AppKit/NSTextField.h>
#import <AppKit/NSImageView.h>
#import <AppKit/NSColor.h>
#import <Foundation/NSKeyedArchiver.h>

@implementation NSCollectionViewItem

- (id)initWithNibName:(NSString *)nibNameOrNil bundle:(NSBundle *)nibBundleOrNil {
    self = [super initWithNibName:nibNameOrNil bundle:nibBundleOrNil];
    if (self != nil) {
        _isSelected = NO;
        _highlightState = NSCollectionViewItemHighlightNone;
    }
    return self;
}

- (void)dealloc {
    [_reuseIdentifier release];
    [super dealloc];
}

- (void)loadView {
    if ([self nibName] != nil) {
        [super loadView];
    }
    if (_view == nil) {
        NSView *defaultView = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
        [self setView:defaultView];
        [defaultView release];
    }
}

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil && [coder allowsKeyedCoding]) {
        NSKeyedUnarchiver *keyed = (NSKeyedUnarchiver *)coder;
        _textField = [keyed decodeObjectForKey:@"NSTextField"];
        _imageView = [keyed decodeObjectForKey:@"NSImageView"];
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionViewItem *copy = [[[self class] allocWithZone:zone] initWithNibName:[self nibName] bundle:[self nibBundle]];
    copy->_reuseIdentifier = [_reuseIdentifier copyWithZone:zone];
    return copy;
}

- (NSCollectionView *)collectionView {
    return _collectionView;
}

- (void)_setCollectionView:(NSCollectionView *)collectionView {
    _collectionView = collectionView;
}

- (BOOL)isSelected {
    return _isSelected;
}

- (void)setSelected:(BOOL)value {
    if (_isSelected != value) {
        _isSelected = value;
        [[self view] setNeedsDisplay:YES];
    }
}

- (NSCollectionViewItemHighlightState)highlightState {
    return _highlightState;
}

- (void)setHighlightState:(NSCollectionViewItemHighlightState)state {
    if (_highlightState != state) {
        _highlightState = state;
        [[self view] setNeedsDisplay:YES];
    }
}

- (NSTextField *)textField {
    return _textField;
}

- (void)setTextField:(NSTextField *)textField {
    _textField = textField;
}

- (NSImageView *)imageView {
    return _imageView;
}

- (void)setImageView:(NSImageView *)imageView {
    _imageView = imageView;
}

- (NSUserInterfaceItemIdentifier)identifier {
    return _reuseIdentifier;
}

- (void)setIdentifier:(NSUserInterfaceItemIdentifier)identifier {
    if (_reuseIdentifier != identifier) {
        NSString *copied = [identifier copy];
        [_reuseIdentifier release];
        _reuseIdentifier = copied;
    }
}

- (NSArray *)draggingImageComponents {
    return [NSArray array];
}

- (void)prepareForReuse {
    _isSelected = NO;
    _highlightState = NSCollectionViewItemHighlightNone;
    [self setRepresentedObject:nil];
}

- (void)applyLayoutAttributes:(NSCollectionViewLayoutAttributes *)layoutAttributes {
    if (layoutAttributes == nil)
        return;
    NSView *v = [self view];
    [v setFrame:[layoutAttributes frame]];
    [v setHidden:[layoutAttributes isHidden]];
    [v setAlphaValue:[layoutAttributes alpha]];
}

@end
