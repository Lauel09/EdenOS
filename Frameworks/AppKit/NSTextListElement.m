/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextListElement implementation. */
#import "NSTextListElement.h"
#import "NSTextList.h"

@implementation NSTextListElement {
    NSTextList *_textList;
    NSAttributedString *_contents;
    NSDictionary *_markerAttributes;
    NSArray *_childElements;
    NSTextListElement *_parentElement;
    NSInteger _nestingLevel;
}

+ (instancetype)textListElementWithContents:(NSAttributedString *)contents
                           markerAttributes:(NSDictionary *)markerAttributes
                                   textList:(NSTextList *)textList
                              childElements:(NSArray *)children {
    return [[[self alloc] initWithParentElement:nil
                                       textList:textList
                                       contents:contents
                               markerAttributes:markerAttributes
                                  childElements:children] autorelease];
}

+ (instancetype)textListElementWithChildElements:(NSArray *)children
                                        textList:(NSTextList *)textList
                                    nestingLevel:(NSInteger)nestingLevel {
    if (children.count == 0)
        return nil;
    if (nestingLevel < 0) {
        [NSException raise:NSInvalidArgumentException
                    format:@"-[NSTextListElement _createElementWithChildElements:textList:nestingLevel:] receiving negative nesting level %ld",
                           (long)nestingLevel];
    }
    NSTextListElement *element =
        [[[self alloc] initWithParentElement:nil
                                    textList:textList
                                    contents:nil
                            markerAttributes:nil
                               childElements:children] autorelease];
    element->_nestingLevel = nestingLevel;
    return element;
}

- (instancetype)initWithParentElement:(NSTextListElement *)parent
                             textList:(NSTextList *)textList
                             contents:(NSAttributedString *)contents
                     markerAttributes:(NSDictionary *)markerAttributes
                        childElements:(NSArray *)children {
    self = [super initWithAttributedString:contents];
    if (self != nil) {
        _parentElement = parent;
        _textList = [textList retain];
        _contents = [contents retain];
        _markerAttributes = [markerAttributes copy];
        _childElements = [children copy];
    }
    return self;
}

- (void)dealloc {
    [_textList release];
    [_contents release];
    [_markerAttributes release];
    [_childElements release];
    [super dealloc];
}

- (NSTextList *)textList {
    return _textList;
}

- (NSAttributedString *)contents {
    return _contents;
}

- (NSDictionary *)markerAttributes {
    return _markerAttributes;
}

- (NSArray *)childElements {
    return _childElements;
}

- (NSTextListElement *)parentElement {
    return _parentElement;
}

- (void)setParentElement:(NSTextListElement *)parentElement {
    _parentElement = parentElement;
}

- (BOOL)isRepresentedElement {
    return _childElements.count == 0;
}

- (NSAttributedString *)attributedString {
    if (_contents == nil)
        return nil;
    NSString *marker = nil;
    if ([_textList respondsToSelector:@selector(markerFormat)]) {
        NSString *format = [_textList markerFormat];
        if ([format isEqualToString:@"{disc}"])
            marker = @"\u2022";
        else if ([format isEqualToString:@"{decimal}"])
            marker = @"0";
        else if ([format isEqualToString:@"{lower-alpha}"])
            marker = @"`";
    }
    if (marker == nil)
        return _contents;
    NSString *formatted =
        [NSString stringWithFormat:@"\t%@\t%@\n", marker, [_contents string]];
    return [[[NSAttributedString alloc] initWithString:formatted] autorelease];
}

@end
