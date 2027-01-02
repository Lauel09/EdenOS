/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextLayoutManager implementation. */
#import "NSTextLayoutManager.h"
#import "NSTextContentManager.h"
#import "NSTextElement.h"
#import "NSTextLayoutFragment.h"
#import "NSTextViewportLayoutController.h"
#import "NSTextContentStorage.h"
#import "NSTextLineFragment.h"
#import <AppKit/NSTextContainer.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSParagraphStyle.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSStringDrawing.h>

static NSInteger EdenTextLayoutLocationOffset(id location) {
    if (location == nil)
        return NSNotFound;
    if ([location isKindOfClass:[NSTextContentStorageLocation class]])
        return [(NSTextContentStorageLocation *)location offset];
    if ([location respondsToSelector:@selector(offset)]) {
        id value = [(id)location valueForKey:@"offset"];
        if ([value respondsToSelector:@selector(integerValue)])
            return [value integerValue];
    }
    if ([location respondsToSelector:@selector(value)]) {
        id value = [(id)location valueForKey:@"value"];
        if ([value respondsToSelector:@selector(integerValue)])
            return [value integerValue];
    }
    return NSNotFound;
}

static BOOL EdenTextLayoutIsWordCharacter(unichar c) {
    if (c == '\'' || c == '_')
        return YES;
    if (c >= 0x80)
        return YES;
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static NSArray *EdenTextLayoutSegmentRanges(NSString *string, NSUInteger granularity) {
    NSMutableArray *ranges = [NSMutableArray array];
    NSUInteger length = string.length;
    if (length == 0)
        return ranges;
    if (granularity == 4) {
        NSUInteger index = 0;
        while (index < length) {
            NSRange sequence = [string rangeOfComposedCharacterSequenceAtIndex:index];
            NSUInteger next = NSMaxRange(sequence);
            if (next <= index)
                next = index + 1;
            if (next > length)
                next = length;
            [ranges addObject:[NSValue valueWithRange:NSMakeRange(index, next - index)]];
            index = next;
        }
        return ranges;
    }
    if (granularity == 2) {
        NSUInteger index = 0;
        while (index < length) {
            while (index < length &&
                   !EdenTextLayoutIsWordCharacter([string characterAtIndex:index]))
                index++;
            if (index >= length)
                break;
            NSUInteger wordStart = index;
            while (index < length &&
                   EdenTextLayoutIsWordCharacter([string characterAtIndex:index]))
                index++;
            [ranges addObject:[NSValue valueWithRange:NSMakeRange(wordStart, index - wordStart)]];
        }
        return ranges;
    }
    if (granularity == 3) {
        NSUInteger index = 0;
        while (index < length) {
            NSUInteger start = index;
            while (index < length) {
                unichar c = [string characterAtIndex:index];
                index++;
                if (c == '.' || c == '!' || c == '?') {
                    while (index < length) {
                        unichar next = [string characterAtIndex:index];
                        if (next == ' ' || next == '\t' || next == '\n' || next == '\r')
                            index++;
                        else
                            break;
                    }
                    break;
                }
            }
            [ranges addObject:[NSValue valueWithRange:NSMakeRange(start, index - start)]];
        }
        return ranges;
    }
    NSUInteger index = 0;
    while (index < length) {
        NSUInteger start = index;
        while (index < length) {
            unichar c = [string characterAtIndex:index];
            index++;
            if (c == '\n' || c == 0x2028 || c == 0x2029)
                break;
            if (c == '\r') {
                if (index < length && [string characterAtIndex:index] == '\n')
                    index++;
                break;
            }
        }
        [ranges addObject:[NSValue valueWithRange:NSMakeRange(start, index - start)]];
    }
    return ranges;
}

@interface NSTextLayoutManagerLocation : NSObject <NSTextLocation>
@end

@implementation NSTextLayoutManagerLocation
- (NSComparisonResult)compare:(id<NSTextLocation>)location {
    (void)location;
    return NSOrderedSame;
}
- (BOOL)isEqual:(id)object {
    return [object isKindOfClass:[NSTextLayoutManagerLocation class]];
}
- (NSUInteger)hash {
    return 1;
}
@end

@implementation NSTextLayoutManager {
    id<NSTextLayoutManagerDelegate> _delegate;
    NSTextContentManager *_textContentManager;
    NSTextContainer *_textContainer;
    BOOL _usesFontLeading;
    BOOL _limitsLayoutForSuspiciousContents;
    BOOL _usesHyphenation;
    NSArray *_textSelections;
    NSTextSelectionNavigation *_textSelectionNavigation;
    NSTextViewportLayoutController *_textViewportLayoutController;
    NSTextContainer *_viewportTextContainer;
    NSOperationQueue *_layoutQueue;
    NSTextRange *_fallbackDocumentRange;
    NSArray *_layoutFragments;
    NSInteger _cachedDocumentLength;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _usesFontLeading = YES;
        _limitsLayoutForSuspiciousContents = NO;
        _usesHyphenation = NO;
        _cachedDocumentLength = -1;
    }
    return self;
}

- (void)dealloc {
    [_textContainer release];
    [_textSelections release];
    [_textSelectionNavigation release];
    [_textViewportLayoutController release];
    [_viewportTextContainer release];
    [_layoutQueue release];
    [_fallbackDocumentRange release];
    [_layoutFragments release];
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
    if (_textContentManager != textContentManager) {
        [_layoutFragments release];
        _layoutFragments = nil;
        _cachedDocumentLength = -1;
    }
    _textContentManager = textContentManager;
}

- (void)replaceTextContentManager:(NSTextContentManager *)textContentManager {
    if (textContentManager == _textContentManager)
        return;
    NSTextContentManager *old = _textContentManager;
    if (old != nil)
        [old removeTextLayoutManager:self];
    if (textContentManager != nil)
        [textContentManager addTextLayoutManager:self];
}

- (NSTextContainer *)textContainer {
    return _textContainer;
}

- (void)setTextContainer:(NSTextContainer *)textContainer {
    if (_textContainer == textContainer)
        return;
    NSTextContainer *oldContainer = _textContainer;
    if (oldContainer != nil &&
        [oldContainer respondsToSelector:@selector(textLayoutManager)] &&
        [(id)oldContainer textLayoutManager] == self &&
        [oldContainer respondsToSelector:@selector(setTextLayoutManager:)]) {
        [(id)oldContainer setTextLayoutManager:nil];
    }
    NSTextContainer *retained = [textContainer retain];
    [_textContainer release];
    _textContainer = retained;
    if (_textContainer != nil &&
        [_textContainer respondsToSelector:@selector(setTextLayoutManager:)]) {
        [(id)_textContainer setTextLayoutManager:self];
    }
    [_layoutFragments release];
    _layoutFragments = nil;
    _cachedDocumentLength = -1;
}

- (NSAttributedString *)_edenAttributedString {
    if (_textContentManager != nil &&
        [_textContentManager respondsToSelector:@selector(attributedString)])
        return [(id)_textContentManager attributedString];
    return nil;
}

- (id<NSTextLocation>)_edenLocationForDocumentOffset:(NSInteger)offset {
    if (_textContentManager == nil || offset < 0)
        return nil;
    if (![_textContentManager respondsToSelector:@selector(locationFromLocation:withOffset:)])
        return nil;
    NSTextRange *range = [self documentRange];
    if (range == nil)
        return nil;
    NSInteger base = EdenTextLayoutLocationOffset([range location]);
    if (base == NSNotFound)
        base = 0;
    return [(id)_textContentManager locationFromLocation:[range location]
                                               withOffset:offset - base];
}

- (NSRange)_edenDocumentRangeForElementRange:(NSTextRange *)elementRange {
    if (elementRange == nil)
        return NSMakeRange(NSNotFound, 0);
    NSInteger start = EdenTextLayoutLocationOffset([elementRange location]);
    NSInteger end = EdenTextLayoutLocationOffset([elementRange endLocation]);
    if (start == NSNotFound || end == NSNotFound)
        return NSMakeRange(NSNotFound, 0);
    if (end < start)
        end = start;
    return NSMakeRange((NSUInteger)start, (NSUInteger)(end - start));
}

- (NSArray *)_edenEnsureLayoutFragments {
    NSInteger documentLength = 0;
    NSTextRange *docRange = [self documentRange];
    if (docRange != nil) {
        NSInteger start = EdenTextLayoutLocationOffset([docRange location]);
        NSInteger end = EdenTextLayoutLocationOffset([docRange endLocation]);
        if (start != NSNotFound && end != NSNotFound && end >= start)
            documentLength = end - start;
    }
    if (_layoutFragments != nil && documentLength == _cachedDocumentLength)
        return _layoutFragments;
    NSMutableArray *result = [[NSMutableArray alloc] init];
    if (_textContentManager != nil) {
        NSArray *elements =
            [_textContentManager textElementsForRange:[_textContentManager documentRange]];
        CGFloat runningY = 0.0;
        CGFloat containerWidth = _textContainer != nil ? [_textContainer containerSize].width : 0.0;
        for (NSTextElement *element in elements) {
            NSTextLayoutFragment *fragment = nil;
            id<NSTextLocation> location =
                element.elementRange != nil ? [element.elementRange location] : nil;
            if (location != nil &&
                [_delegate respondsToSelector:
                    @selector(textLayoutManager:textLayoutFragmentForLocation:inTextElement:)])
                fragment = [_delegate textLayoutManager:self
                          textLayoutFragmentForLocation:location
                                         inTextElement:element];
            if (fragment == nil)
                fragment = [[[NSTextLayoutFragment alloc] initWithTextElement:element
                                                                         range:element.elementRange] autorelease];
            [fragment setTextLayoutManager:self];
            [fragment textLineFragments];
            CGRect frame = [fragment layoutFragmentFrame];
            CGRect surface = [fragment renderingSurfaceBounds];
            CGFloat height = frame.size.height;
            if (height <= 0.0)
                height = surface.size.height + [fragment bottomMargin];
            if (height <= 0.0)
                height = 14.0;
            CGFloat width = frame.size.width;
            if (width <= 0.0 && containerWidth > 0.0)
                width = containerWidth;
            if (width <= 0.0)
                width = surface.size.width;
            frame = CGRectMake(0.0, runningY, width, height);
            [fragment setLayoutFragmentFrame:frame];
            [result addObject:fragment];
            runningY += height;
        }
    }
    [_layoutFragments release];
    _layoutFragments = [result copy];
    [result release];
    _cachedDocumentLength = documentLength;
    return _layoutFragments;
}

- (CGRect)usageBoundsForTextContainer {
    NSArray *fragments = [self _edenEnsureLayoutFragments];
    if (fragments.count == 0)
        return CGRectZero;
    CGRect result = CGRectNull;
    for (NSTextLayoutFragment *fragment in fragments)
        result = CGRectUnion(result, [fragment layoutFragmentFrame]);
    return CGRectIsNull(result) ? CGRectZero : result;
}

- (NSOperationQueue *)layoutQueue {
    return _layoutQueue;
}

- (void)setLayoutQueue:(NSOperationQueue *)layoutQueue {
    NSOperationQueue *retained = [layoutQueue retain];
    [_layoutQueue release];
    _layoutQueue = retained;
}

- (BOOL)usesFontLeading {
    return _usesFontLeading;
}

- (void)setUsesFontLeading:(BOOL)flag {
    _usesFontLeading = flag;
    [_layoutFragments release];
    _layoutFragments = nil;
    _cachedDocumentLength = -1;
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
    [_layoutFragments release];
    _layoutFragments = nil;
    _cachedDocumentLength = -1;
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
    if (_textContentManager != nil)
        return [_textContentManager documentRange];
    if (_fallbackDocumentRange == nil) {
        NSTextLayoutManagerLocation *location =
            [[NSTextLayoutManagerLocation alloc] init];
        _fallbackDocumentRange =
            [[NSTextRange alloc] initWithLocation:location];
        [location release];
    }
    return _fallbackDocumentRange;
}

- (NSTextSelectionNavigation *)textSelectionNavigation {
    if (_textSelectionNavigation == nil)
        _textSelectionNavigation =
            [[NSTextSelectionNavigation alloc] initWithDataSource:self];
    return _textSelectionNavigation;
}

- (void)setTextSelectionNavigation:(NSTextSelectionNavigation *)navigation {
    NSTextSelectionNavigation *retained = [navigation retain];
    [_textSelectionNavigation release];
    _textSelectionNavigation = retained;
}

- (NSTextViewportLayoutController *)textViewportLayoutController {
    if (_viewportTextContainer != _textContainer) {
        [_textViewportLayoutController release];
        _textViewportLayoutController = nil;
        [_viewportTextContainer release];
        _viewportTextContainer = [_textContainer retain];
        if (_textContainer != nil)
            _textViewportLayoutController =
                [[NSTextViewportLayoutController alloc] initWithTextLayoutManager:self];
    }
    return _textViewportLayoutController;
}

/* NSTextSelectionDataSource */

- (void)enumerateSubstringsFromLocation:(id<NSTextLocation>)location
                               options:(NSUInteger)options
                            usingBlock:(void (^)(NSString * _Nullable substring,
                                                 NSTextRange *substringRange,
                                                 NSTextRange * _Nullable enclosingRange,
                                                 BOOL *stop))block {
    if (block == nil)
        return;
    NSAttributedString *attributed = [self _edenAttributedString];
    if (attributed == nil)
        return;
    NSString *string = [attributed string];
    NSUInteger length = string.length;
    NSInteger startOffset = EdenTextLayoutLocationOffset(location);
    if (startOffset == NSNotFound)
        startOffset = 0;
    if (startOffset < 0)
        startOffset = 0;
    if (startOffset > (NSInteger)length)
        startOffset = (NSInteger)length;
    NSUInteger granularity = (options >> 8) & 0xF;
    BOOL reverse = (options & 1) != 0;
    BOOL skipSubstring = (options & 2) != 0;
    NSArray *segments = EdenTextLayoutSegmentRanges(string, granularity);
    NSMutableArray *selected = [NSMutableArray array];
    for (NSValue *value in segments) {
        NSRange range = [value rangeValue];
        NSUInteger rangeEnd = NSMaxRange(range);
        if (!reverse) {
            if ((NSInteger)rangeEnd > startOffset)
                [selected addObject:value];
        } else {
            if ((NSInteger)range.location < startOffset)
                [selected addObject:value];
        }
    }
    if (reverse)
        selected = [[[[selected reverseObjectEnumerator] allObjects] mutableCopy] autorelease];
    BOOL stopped = NO;
    for (NSValue *value in selected) {
        if (stopped)
            break;
        NSRange range = [value rangeValue];
        id<NSTextLocation> startLocation = [self _edenLocationForDocumentOffset:(NSInteger)range.location];
        id<NSTextLocation> endLocation = [self _edenLocationForDocumentOffset:(NSInteger)NSMaxRange(range)];
        if (startLocation == nil || endLocation == nil)
            continue;
        NSTextRange *textRange =
            [[[NSTextRange alloc] initWithLocation:startLocation endLocation:endLocation] autorelease];
        NSString *substring = skipSubstring ? nil : [string substringWithRange:range];
        BOOL localStop = NO;
        block(substring, textRange, textRange, &localStop);
        if (localStop)
            stopped = YES;
    }
}

- (NSTextRange *)textRangeForSelectionGranularity:(NSTextSelectionGranularity)granularity
                                enclosingLocation:(id<NSTextLocation>)location {
    NSAttributedString *attributed = [self _edenAttributedString];
    if (attributed == nil)
        return nil;
    NSString *string = [attributed string];
    NSUInteger length = string.length;
    NSInteger offset = EdenTextLayoutLocationOffset(location);
    if (offset == NSNotFound)
        return nil;
    if (offset < 0)
        offset = 0;
    if (offset > (NSInteger)length)
        offset = (NSInteger)length;
    NSUInteger start = (NSUInteger)offset;
    NSUInteger end = start;
    if (granularity == NSTextSelectionGranularityCharacter) {
        if (start < length) {
            NSRange sequence = [string rangeOfComposedCharacterSequenceAtIndex:start];
            end = NSMaxRange(sequence);
        } else {
            start = length;
            end = length;
        }
    } else if (granularity == NSTextSelectionGranularityWord) {
        NSUInteger probe = start;
        if (length == 0) {
            start = 0;
            end = 0;
        } else {
        if (probe >= length)
            probe = length - 1;
        if (EdenTextLayoutIsWordCharacter([string characterAtIndex:probe])) {
            while (probe > 0 && EdenTextLayoutIsWordCharacter([string characterAtIndex:probe - 1]))
                probe--;
            start = probe;
            while (end < length && EdenTextLayoutIsWordCharacter([string characterAtIndex:end]))
                end++;
        } else {
            start = probe;
            end = start;
            if (end < length)
                end++;
        }
        }
    } else if (granularity == NSTextSelectionGranularityParagraph) {
        NSUInteger probe = start;
        if (probe >= length && length > 0)
            probe = length - 1;
        start = probe;
        while (start > 0) {
            unichar c = [string characterAtIndex:start - 1];
            if (c == '\n' || c == '\r' || c == 0x2028 || c == 0x2029)
                break;
            start--;
        }
        end = probe;
        while (end < length) {
            unichar c = [string characterAtIndex:end];
            end++;
            if (c == '\n' || c == 0x2028 || c == 0x2029)
                break;
            if (c == '\r') {
                if (end < length && [string characterAtIndex:end] == '\n')
                    end++;
                break;
            }
        }
    } else {
        NSUInteger segmentGranularity = 0;
        if (granularity == NSTextSelectionGranularityLine)
            segmentGranularity = 1;
        else if (granularity == NSTextSelectionGranularitySentence)
            segmentGranularity = 3;
        NSArray *segments = EdenTextLayoutSegmentRanges(string, segmentGranularity);
        BOOL found = NO;
        for (NSValue *value in segments) {
            NSRange range = [value rangeValue];
            if (offset >= (NSInteger)range.location &&
                offset <= (NSInteger)NSMaxRange(range)) {
                start = range.location;
                end = NSMaxRange(range);
                found = YES;
                break;
            }
        }
        if (!found && segments.count > 0) {
            NSRange range = [[segments lastObject] rangeValue];
            start = range.location;
            end = NSMaxRange(range);
        }
    }
    if (start > length)
        start = length;
    if (end > length)
        end = length;
    if (end < start)
        end = start;
    id<NSTextLocation> startLocation = [self _edenLocationForDocumentOffset:(NSInteger)start];
    id<NSTextLocation> endLocation = [self _edenLocationForDocumentOffset:(NSInteger)end];
    if (startLocation == nil || endLocation == nil)
        return nil;
    return [[[NSTextRange alloc] initWithLocation:startLocation endLocation:endLocation] autorelease];
}

- (id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location
                                withOffset:(NSInteger)offset {
    if (_textContentManager != nil &&
        [_textContentManager respondsToSelector:@selector(locationFromLocation:withOffset:)])
        return [(id<NSTextSelectionDataSource>)_textContentManager
            locationFromLocation:location withOffset:offset];
    return nil;
}

- (NSInteger)offsetFromLocation:(id<NSTextLocation>)from
                     toLocation:(id<NSTextLocation>)to {
    if (_textContentManager != nil &&
        [_textContentManager respondsToSelector:@selector(offsetFromLocation:toLocation:)])
        return [(id<NSTextSelectionDataSource>)_textContentManager
            offsetFromLocation:from toLocation:to];
    return 0;
}

- (NSTextSelectionNavigationWritingDirection)baseWritingDirectionAtLocation:(id<NSTextLocation>)location {
    NSAttributedString *attributed = [self _edenAttributedString];
    NSInteger offset = EdenTextLayoutLocationOffset(location);
    if (attributed != nil && attributed.length > 0 &&
        offset != NSNotFound && offset >= 0 && offset < (NSInteger)attributed.length) {
        NSParagraphStyle *style = [attributed attribute:NSParagraphStyleAttributeName
                                                atIndex:(NSUInteger)offset
                                         effectiveRange:NULL];
        if (style != nil && [style baseWritingDirection] == NSWritingDirectionRightToLeft)
            return NSTextSelectionNavigationWritingDirectionRightToLeft;
    }
    return NSTextSelectionNavigationWritingDirectionLeftToRight;
}

- (void)enumerateCaretOffsetsInLineFragmentAtLocation:(id<NSTextLocation>)location
                                          usingBlock:(void (^)(CGFloat caretOffset,
                                                               id<NSTextLocation> location,
                                                               BOOL leadingEdge,
                                                               BOOL *stop))block {
    if (block == nil || location == nil)
        return;
    NSArray *fragments = [self _edenEnsureLayoutFragments];
    NSInteger offset = EdenTextLayoutLocationOffset(location);
    NSTextLineFragment *targetLine = nil;
    NSTextLayoutFragment *targetFragment = nil;
    for (NSTextLayoutFragment *fragment in fragments) {
        NSRange fragmentRange = [self _edenDocumentRangeForElementRange:[fragment rangeInElement]];
        if (fragmentRange.location == NSNotFound)
            continue;
        if (offset == NSNotFound ||
            (offset >= (NSInteger)fragmentRange.location &&
             offset <= (NSInteger)NSMaxRange(fragmentRange))) {
            targetFragment = fragment;
            targetLine = [fragment textLineFragmentForTextLocation:location
                                                isUpstreamAffinity:NO];
            if (targetLine != nil || offset != NSNotFound)
                break;
        }
    }
    if (targetLine == nil && fragments.count > 0) {
        targetFragment = [fragments lastObject];
        targetLine = [[targetFragment textLineFragments] lastObject];
    }
    if (targetLine == nil)
        return;
    NSRange elementRange = [self _edenDocumentRangeForElementRange:[targetFragment rangeInElement]];
    NSInteger base = elementRange.location == NSNotFound ? 0 : (NSInteger)elementRange.location;
    NSRange lineRange = [targetLine characterRange];
    NSUInteger lineStart = lineRange.location;
    NSUInteger lineEnd = NSMaxRange(lineRange);
    BOOL stopped = NO;
    for (NSUInteger index = lineStart; index <= lineEnd; index++) {
        if (stopped)
            break;
        CGPoint point = [targetLine locationForCharacterAtIndex:(NSInteger)index];
        id<NSTextLocation> caretLocation =
            [self _edenLocationForDocumentOffset:base + (NSInteger)index];
        if (caretLocation == nil)
            continue;
        BOOL leadingEdge = index < lineEnd;
        BOOL localStop = NO;
        block(point.x, caretLocation, leadingEdge, &localStop);
        if (localStop)
            stopped = YES;
    }
}

- (NSTextRange *)lineFragmentRangeForPoint:(CGPoint)point
                     inContainerAtLocation:(id<NSTextLocation>)location {
    (void)location;
    NSArray *fragments = [self _edenEnsureLayoutFragments];
    if (fragments.count == 0)
        return nil;
    NSTextLayoutFragment *targetFragment = nil;
    for (NSTextLayoutFragment *fragment in fragments) {
        CGRect frame = [fragment layoutFragmentFrame];
        if (point.y >= CGRectGetMinY(frame) && point.y < CGRectGetMaxY(frame)) {
            targetFragment = fragment;
            break;
        }
    }
    if (targetFragment == nil) {
        CGRect lastFrame = [[fragments lastObject] layoutFragmentFrame];
        targetFragment = point.y < CGRectGetMinY(lastFrame)
            ? [fragments objectAtIndex:0]
            : [fragments lastObject];
    }
    CGRect fragmentFrame = [targetFragment layoutFragmentFrame];
    CGFloat relativeY = point.y - CGRectGetMinY(fragmentFrame);
    NSTextLineFragment *line =
        [targetFragment textLineFragmentForVerticalOffset:relativeY requiresExactMatch:NO];
    if (line == nil)
        line = [[targetFragment textLineFragments] lastObject];
    if (line == nil)
        return nil;
    NSRange elementRange = [self _edenDocumentRangeForElementRange:[targetFragment rangeInElement]];
    NSInteger base = elementRange.location == NSNotFound ? 0 : (NSInteger)elementRange.location;
    NSRange lineRange = [line characterRange];
    id<NSTextLocation> startLocation =
        [self _edenLocationForDocumentOffset:base + (NSInteger)lineRange.location];
    id<NSTextLocation> endLocation =
        [self _edenLocationForDocumentOffset:base + (NSInteger)NSMaxRange(lineRange)];
    if (startLocation == nil || endLocation == nil)
        return nil;
    return [[[NSTextRange alloc] initWithLocation:startLocation endLocation:endLocation] autorelease];
}

- (NSArray *)_layoutFragmentsForViewportController:(NSTextViewportLayoutController *)controller {
    (void)controller;
    NSArray *fragments = [self _edenEnsureLayoutFragments];
    return [[fragments retain] autorelease];
}

@end
