/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextElement and NSTextParagraph implementations. */
#import "NSTextElement.h"
#import "NSTextContentManager.h"

@implementation NSTextElement {
    NSTextContentManager *_textContentManager;
    NSTextRange *_elementRange;
    NSMutableArray *_childElements;
    NSTextElement *_parentElement;
    unsigned char _coalescingType;
}

- (instancetype)initWithTextContentManager:(NSTextContentManager *)textContentManager {
    self = [super init];
    if (self != nil) {
        _textContentManager = textContentManager;
        _childElements = [[NSMutableArray alloc] init];
    }
    return self;
}

- (instancetype)init {
    return [self initWithTextContentManager:nil];
}

- (void)dealloc {
    [_elementRange release];
    [_childElements release];
    [super dealloc];
}

- (NSTextContentManager *)textContentManager {
    return _textContentManager;
}

- (void)setTextContentManager:(NSTextContentManager *)manager {
    _textContentManager = manager;
}

- (NSTextRange *)elementRange {
    return _elementRange;
}

- (void)setElementRange:(NSTextRange *)range {
    NSTextRange *copy = [range retain];
    [_elementRange release];
    _elementRange = copy;
}

- (NSArray *)childElements {
    return [[_childElements copy] autorelease];
}

- (NSTextElement *)parentElement {
    return _parentElement;
}

- (BOOL)isRepresentedElement {
    return YES;
}

- (unsigned char)coalescingType {
    return _coalescingType;
}

- (void)setCoalescingType:(unsigned char)type {
    _coalescingType = type;
}

- (void)_addChildElement:(NSTextElement *)child {
    if (child == nil || [_childElements containsObject:child])
        return;
    [_childElements addObject:child];
    child->_parentElement = self;
}

@end

@implementation NSTextParagraph {
    NSAttributedString *_attributedString;
    NSTextRange *_paragraphContentRange;
    NSTextRange *_paragraphSeparatorRange;
}

- (instancetype)initWithAttributedString:(NSAttributedString *)attributedString {
    self = [super initWithTextContentManager:nil];
    if (self != nil)
        _attributedString = [attributedString retain];
    return self;
}

- (instancetype)init {
    return [self initWithAttributedString:nil];
}

- (void)dealloc {
    [_attributedString release];
    [_paragraphContentRange release];
    [_paragraphSeparatorRange release];
    [super dealloc];
}

- (NSAttributedString *)attributedString {
    return _attributedString;
}

- (NSTextRange *)paragraphContentRange {
    return _paragraphContentRange;
}

- (NSTextRange *)paragraphSeparatorRange {
    return _paragraphSeparatorRange;
}

@end
