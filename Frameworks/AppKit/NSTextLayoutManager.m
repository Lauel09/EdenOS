/* SPDX-License-Identifier: MPL-2.0 */
/* NSTextLayoutManager implementation. */
#import "NSTextLayoutManager.h"
#import "NSTextContentManager.h"
#import <AppKit/NSTextContainer.h>

@implementation NSTextLayoutManager {
    id<NSTextLayoutManagerDelegate> _delegate;
    NSTextContentManager *_textContentManager;
    NSTextContainer *_textContainer;
    BOOL _usesFontLeading;
    BOOL _limitsLayoutForSuspiciousContents;
    BOOL _usesHyphenation;
    NSArray *_textSelections;
    NSTextSelectionNavigation *_textSelectionNavigation;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _usesFontLeading = YES;
        _limitsLayoutForSuspiciousContents = NO;
        _usesHyphenation = NO;
    }
    return self;
}

- (void)dealloc {
    [_textContainer release];
    [_textSelections release];
    [_textSelectionNavigation release];
    [super dealloc];
}

- (id<NSTextLayoutManagerDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<NSTextLayoutManagerDelegate>)delegate {
    _delegate = delegate;
}

- (NSTextContentManager *)textContentManager {
    return _textContentManager;
}

- (void)setTextContentManager:(NSTextContentManager *)textContentManager {
    _textContentManager = textContentManager;
}

- (NSTextContainer *)textContainer {
    return _textContainer;
}

- (void)setTextContainer:(NSTextContainer *)textContainer {
    NSTextContainer *retained = [textContainer retain];
    [_textContainer release];
    _textContainer = retained;
}

- (BOOL)usesFontLeading {
    return _usesFontLeading;
}

- (void)setUsesFontLeading:(BOOL)flag {
    _usesFontLeading = flag;
}

- (BOOL)limitsLayoutForSuspiciousContents {
    return _limitsLayoutForSuspiciousContents;
}

- (void)setLimitsLayoutForSuspiciousContents:(BOOL)flag {
    _limitsLayoutForSuspiciousContents = flag;
}

- (BOOL)usesHyphenation {
    return _usesHyphenation;
}

- (void)setUsesHyphenation:(BOOL)flag {
    _usesHyphenation = flag;
}

- (NSArray *)textSelections {
    return _textSelections;
}

- (void)setTextSelections:(NSArray *)selections {
    NSArray *copy = [selections copy];
    [_textSelections release];
    _textSelections = copy;
}

- (NSTextRange *)documentRange {
    return [_textContentManager documentRange];
}

- (CGRect)usageBoundsForTextContainer {
    return CGRectZero;
}

- (NSTextSelectionNavigation *)textSelectionNavigation {
    if (_textSelectionNavigation == nil) {
        Class cls = NSClassFromString(@"NSTextSelectionNavigation");
        if (cls != Nil)
            _textSelectionNavigation = [[cls alloc] init];
    }
    return _textSelectionNavigation;
}

@end
