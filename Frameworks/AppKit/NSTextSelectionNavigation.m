/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextSelectionNavigation implementation. */
#import "NSTextSelectionNavigation.h"
#import <math.h>

@implementation NSTextSelectionNavigation {
    id<NSTextSelectionDataSource> _dataSource;
    BOOL _allowsNonContiguousRanges;
    BOOL _rotatesCoordinateSystemForLayoutOrientation;
    NSMutableDictionary *_layoutCache;
}

enum {
    EdenNavigationEnumerateReverse = 1 << 0,
    EdenNavigationEnumerateSubstringNotRequired = 1 << 1,
    EdenNavigationEnumerateByLines = 0 << 8,
    EdenNavigationEnumerateByParagraphs = 1 << 8,
    EdenNavigationEnumerateByWords = 2 << 8,
    EdenNavigationEnumerateBySentences = 3 << 8,
    EdenNavigationEnumerateByCharacters = 4 << 8,
};

- (instancetype)init {
    return [self initWithDataSource:nil];
}

- (instancetype)initWithDataSource:(id<NSTextSelectionDataSource>)dataSource {
    self = [super init];
    if (self != nil) {
        _dataSource = dataSource;
        _allowsNonContiguousRanges = YES;
        _rotatesCoordinateSystemForLayoutOrientation = NO;
        _layoutCache = [[NSMutableDictionary alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_layoutCache release];
    [super dealloc];
}

- (id<NSTextSelectionDataSource>)textSelectionDataSource {
    return _dataSource;
}

- (void)setTextSelectionDataSource:(id<NSTextSelectionDataSource>)dataSource {
    _dataSource = dataSource;
    [_layoutCache removeAllObjects];
}

- (BOOL)allowsNonContiguousRanges {
    return _allowsNonContiguousRanges;
}

- (void)setAllowsNonContiguousRanges:(BOOL)flag {
    _allowsNonContiguousRanges = flag;
}

- (BOOL)rotatesCoordinateSystemForLayoutOrientation {
    return _rotatesCoordinateSystemForLayoutOrientation;
}

- (void)setRotatesCoordinateSystemForLayoutOrientation:(BOOL)flag {
    _rotatesCoordinateSystemForLayoutOrientation = flag;
}

- (void)flushLayoutCache {
    [_layoutCache removeAllObjects];
}

- (NSInteger)_edenDocumentLength {
    if (_dataSource == nil)
        return 0;
    NSTextRange *document = [_dataSource documentRange];
    if (document == nil)
        return 0;
    NSInteger value = [_dataSource offsetFromLocation:[document location]
                                           toLocation:[document endLocation]];
    return value > 0 ? value : 0;
}

- (NSInteger)_edenOffsetForLocation:(id<NSTextLocation>)location {
    if (_dataSource == nil || location == nil)
        return NSNotFound;
    NSTextRange *document = [_dataSource documentRange];
    if (document == nil)
        return NSNotFound;
    NSInteger value = [_dataSource offsetFromLocation:[document location]
                                           toLocation:location];
    NSInteger length = [self _edenDocumentLength];
    if (value < 0)
        value = 0;
    if (value > length)
        value = length;
    return value;
}

- (id<NSTextLocation>)_edenLocationForOffset:(NSInteger)offset {
    if (_dataSource == nil)
        return nil;
    NSTextRange *document = [_dataSource documentRange];
    if (document == nil)
        return nil;
    NSInteger length = [self _edenDocumentLength];
    if (offset < 0)
        offset = 0;
    if (offset > length)
        offset = length;
    return [_dataSource locationFromLocation:[document location] withOffset:offset];
}

- (NSTextRange *)_edenRangeFromOffset:(NSInteger)start toOffset:(NSInteger)end {
    if (start == NSNotFound || end == NSNotFound)
        return nil;
    NSInteger length = [self _edenDocumentLength];
    if (start < 0)
        start = 0;
    if (end < 0)
        end = 0;
    if (start > length)
        start = length;
    if (end > length)
        end = length;
    if (end < start) {
        NSInteger temporary = start;
        start = end;
        end = temporary;
    }
    id<NSTextLocation> startLocation = [self _edenLocationForOffset:start];
    id<NSTextLocation> endLocation = [self _edenLocationForOffset:end];
    if (startLocation == nil || endLocation == nil)
        return nil;
    return [[[NSTextRange alloc] initWithLocation:startLocation
                                      endLocation:endLocation] autorelease];
}

- (NSInteger)_edenNextOffsetFromOffset:(NSInteger)offset
                             direction:(NSTextSelectionNavigationDirection)direction
                              reversed:(BOOL)reverse
                             granularity:(NSUInteger)granularity {
    (void)direction;
    if (_dataSource == nil)
        return offset;
    id<NSTextLocation> location = [self _edenLocationForOffset:offset];
    if (location == nil)
        return offset;
    NSUInteger options = granularity | EdenNavigationEnumerateSubstringNotRequired;
    if (reverse)
        options |= EdenNavigationEnumerateReverse;
    __block NSInteger result = NSNotFound;
    [_dataSource enumerateSubstringsFromLocation:location
                                         options:options
                                      usingBlock:^(NSString *substring,
                                                   NSTextRange *substringRange,
                                                   NSTextRange *enclosingRange,
                                                   BOOL *stop) {
        (void)substring;
        (void)enclosingRange;
        if (substringRange == nil)
            return;
        NSInteger rangeStart = [_dataSource offsetFromLocation:[[_dataSource documentRange] location]
                                                     toLocation:[substringRange location]];
        NSInteger rangeEnd = [_dataSource offsetFromLocation:[[_dataSource documentRange] location]
                                                  toLocation:[substringRange endLocation]];
        if (!reverse) {
            if (rangeEnd > offset) {
                result = rangeEnd;
                *stop = YES;
            }
        } else {
            if (rangeStart < offset) {
                result = rangeStart;
                *stop = YES;
            }
        }
    }];
    if (result == NSNotFound)
        result = offset;
    return result;
}

- (NSInteger)_edenDestinationGranularity:(NSTextSelectionNavigationDestination)destination {
    switch (destination) {
        case NSTextSelectionNavigationDestinationWord:
            return NSTextSelectionGranularityWord;
        case NSTextSelectionNavigationDestinationLine:
            return NSTextSelectionGranularityLine;
        case NSTextSelectionNavigationDestinationSentence:
            return NSTextSelectionGranularitySentence;
        case NSTextSelectionNavigationDestinationParagraph:
            return NSTextSelectionGranularityParagraph;
        default:
            return NSTextSelectionGranularityCharacter;
    }
}

- (NSInteger)_edenHeadOffsetForRange:(NSTextRange *)range
                            backward:(BOOL)backward {
    if (range == nil)
        return NSNotFound;
    id<NSTextLocation> location = backward ? [range location] : [range endLocation];
    return [self _edenOffsetForLocation:location];
}

- (NSTextSelection *)destinationSelectionForTextSelection:(NSTextSelection *)textSelection
                                                direction:(NSTextSelectionNavigationDirection)direction
                                              destination:(NSTextSelectionNavigationDestination)destination
                                                extending:(BOOL)extending
                                                 confined:(BOOL)confined {
    if (textSelection == nil || _dataSource == nil)
        return nil;
    NSArray *ranges = [textSelection textRanges];
    if (ranges.count == 0)
        return textSelection;
    BOOL backward = (direction == NSTextSelectionNavigationDirectionBackward ||
                     direction == NSTextSelectionNavigationDirectionLeft ||
                     direction == NSTextSelectionNavigationDirectionUp);
    NSTextRange *firstRange = [ranges objectAtIndex:0];
    NSTextRange *lastRange = [ranges lastObject];
    NSInteger startOffset = [self _edenOffsetForLocation:[firstRange location]];
    NSInteger endOffset = [self _edenOffsetForLocation:[lastRange endLocation]];
    if (startOffset == NSNotFound || endOffset == NSNotFound)
        return nil;
    NSInteger anchorOffset = startOffset;
    NSInteger headOffset = backward ? startOffset : endOffset;
    if (extending) {
        if ([textSelection selectionAnchorLocation] != nil) {
            NSInteger explicitAnchor = [self _edenOffsetForLocation:[textSelection selectionAnchorLocation]];
            if (explicitAnchor != NSNotFound)
                anchorOffset = explicitAnchor;
        } else {
            anchorOffset = backward ? endOffset : startOffset;
        }
    } else {
        anchorOffset = headOffset;
    }
    NSInteger newHead = headOffset;
    NSInteger granularity = 0;
    BOOL vertical = (direction == NSTextSelectionNavigationDirectionUp ||
                     direction == NSTextSelectionNavigationDirectionDown);
    switch (destination) {
        case NSTextSelectionNavigationDestinationCharacter:
            granularity = EdenNavigationEnumerateByCharacters;
            if (!vertical)
                newHead = [self _edenNextOffsetFromOffset:headOffset
                                                direction:direction
                                                 reversed:backward
                                              granularity:granularity];
            else
                newHead = [self _edenNextOffsetFromOffset:headOffset
                                                direction:direction
                                                 reversed:backward
                                              granularity:EdenNavigationEnumerateByLines];
            break;
        case NSTextSelectionNavigationDestinationWord:
            granularity = EdenNavigationEnumerateByWords;
            newHead = [self _edenNextOffsetFromOffset:headOffset
                                            direction:direction
                                             reversed:backward
                                          granularity:granularity];
            break;
        case NSTextSelectionNavigationDestinationLine:
            granularity = EdenNavigationEnumerateByLines;
            if (vertical || direction == NSTextSelectionNavigationDirectionRight ||
                direction == NSTextSelectionNavigationDirectionLeft) {
                NSTextSelectionGranularity requested = NSTextSelectionGranularityLine;
                id<NSTextLocation> baseLocation = [self _edenLocationForOffset:headOffset];
                NSTextRange *lineRange =
                    [_dataSource textRangeForSelectionGranularity:requested
                                                enclosingLocation:baseLocation];
                if (lineRange != nil) {
                    NSInteger lineStart = [self _edenOffsetForLocation:[lineRange location]];
                    NSInteger lineEnd = [self _edenOffsetForLocation:[lineRange endLocation]];
                    if (!backward) {
                        if (headOffset < lineEnd)
                            newHead = lineEnd;
                        else
                            newHead = [self _edenNextOffsetFromOffset:headOffset
                                                            direction:direction
                                                             reversed:NO
                                                          granularity:granularity];
                    } else {
                        if (headOffset > lineStart)
                            newHead = lineStart;
                        else
                            newHead = [self _edenNextOffsetFromOffset:headOffset
                                                            direction:direction
                                                             reversed:YES
                                                          granularity:granularity];
                    }
                } else {
                    newHead = [self _edenNextOffsetFromOffset:headOffset
                                                    direction:direction
                                                     reversed:backward
                                                  granularity:granularity];
                }
            } else {
                newHead = [self _edenNextOffsetFromOffset:headOffset
                                                direction:direction
                                                 reversed:backward
                                              granularity:granularity];
            }
            break;
        case NSTextSelectionNavigationDestinationSentence:
        case NSTextSelectionNavigationDestinationParagraph:
            granularity = destination == NSTextSelectionNavigationDestinationSentence
                ? EdenNavigationEnumerateBySentences
                : EdenNavigationEnumerateByParagraphs;
            newHead = [self _edenNextOffsetFromOffset:headOffset
                                            direction:direction
                                             reversed:backward
                                          granularity:granularity];
            break;
        case NSTextSelectionNavigationDestinationContainer:
        case NSTextSelectionNavigationDestinationDocument:
            granularity = EdenNavigationEnumerateByCharacters;
            newHead = backward ? 0 : [self _edenDocumentLength];
            break;
    }
    if (confined) {
        NSInteger length = [self _edenDocumentLength];
        if (newHead < 0)
            newHead = 0;
        if (newHead > length)
            newHead = length;
    }
    NSTextRange *resultRange = nil;
    if (extending)
        resultRange = [self _edenRangeFromOffset:anchorOffset toOffset:newHead];
    else
        resultRange = [self _edenRangeFromOffset:newHead toOffset:newHead];
    if (resultRange == nil)
        return nil;
    NSTextSelectionGranularity resultGranularity = [textSelection granularity];
    switch (destination) {
        case NSTextSelectionNavigationDestinationWord:
            resultGranularity = NSTextSelectionGranularityWord;
            break;
        case NSTextSelectionNavigationDestinationLine:
            resultGranularity = NSTextSelectionGranularityLine;
            break;
        case NSTextSelectionNavigationDestinationSentence:
            resultGranularity = NSTextSelectionGranularitySentence;
            break;
        case NSTextSelectionNavigationDestinationParagraph:
            resultGranularity = NSTextSelectionGranularityParagraph;
            break;
        default:
            if (!extending)
                resultGranularity = NSTextSelectionGranularityCharacter;
            break;
    }
    NSTextSelection *result =
        [[[NSTextSelection alloc] initWithRange:resultRange
                                       affinity:[textSelection affinity]
                                    granularity:resultGranularity] autorelease];
    result.logical = [textSelection isLogical];
    result.transient = [textSelection isTransient];
    result.anchorPositionOffset = [textSelection anchorPositionOffset];
    result.typingAttributes = [textSelection typingAttributes];
    if (extending)
        result.selectionAnchorLocation = [self _edenLocationForOffset:anchorOffset];
    return result;
}

- (id<NSTextLocation>)_edenLocationForPoint:(CGPoint)point
                      inContainerAtLocation:(id<NSTextLocation>)containerLocation {
    if (_dataSource == nil)
        return nil;
    NSTextRange *lineRange =
        [_dataSource lineFragmentRangeForPoint:point
                          inContainerAtLocation:containerLocation];
    if (lineRange == nil)
        return nil;
    id<NSTextLocation> lineStart = [lineRange location];
    NSMutableArray *locations = [NSMutableArray array];
    NSMutableArray *offsets = [NSMutableArray array];
    [_dataSource enumerateCaretOffsetsInLineFragmentAtLocation:lineStart
                                                   usingBlock:^(CGFloat caretOffset,
                                                                id<NSTextLocation> location,
                                                                BOOL leadingEdge,
                                                                BOOL *stop) {
        (void)leadingEdge;
        (void)stop;
        if (location == nil)
            return;
        [locations addObject:location];
        [offsets addObject:[NSNumber numberWithDouble:caretOffset]];
    }];
    if (locations.count == 0)
        return lineStart;
    NSUInteger bestIndex = 0;
    CGFloat bestDistance = CGFLOAT_MAX;
    for (NSUInteger index = 0; index < offsets.count; index++) {
        CGFloat x = [[offsets objectAtIndex:index] doubleValue];
        CGFloat distance = fabs(x - point.x);
        if (distance < bestDistance) {
            bestDistance = distance;
            bestIndex = index;
        }
    }
    return [locations objectAtIndex:bestIndex];
}

- (NSArray *)textSelectionsInteractingAtPoint:(CGPoint)point
                       inContainerAtLocation:(id<NSTextLocation>)containerLocation
                                     anchors:(NSArray *)anchors
                                   modifiers:(NSTextSelectionNavigationModifier)modifiers
                                   selecting:(BOOL)selecting
                                      bounds:(CGRect)bounds {
    (void)selecting;
    (void)bounds;
    if (_dataSource == nil)
        return [NSArray array];
    id<NSTextLocation> hitLocation =
        [self _edenLocationForPoint:point inContainerAtLocation:containerLocation];
    if (hitLocation == nil)
        return [NSArray array];
    NSTextSelectionAffinity affinity = NSTextSelectionAffinityDownstream;
    if ((modifiers & NSTextSelectionNavigationModifierExtend) != 0 &&
        anchors.count > 0) {
        NSTextSelection *anchor = [anchors lastObject];
        NSTextRange *anchorRange = [[anchor textRanges] firstObject];
        NSInteger anchorOffset = NSNotFound;
        if ([anchor selectionAnchorLocation] != nil)
            anchorOffset = [self _edenOffsetForLocation:[anchor selectionAnchorLocation]];
        if (anchorOffset == NSNotFound && anchorRange != nil)
            anchorOffset = [self _edenOffsetForLocation:[anchorRange location]];
        NSInteger hitOffset = [self _edenOffsetForLocation:hitLocation];
        NSTextRange *range = [self _edenRangeFromOffset:anchorOffset toOffset:hitOffset];
        if (range == nil)
            return [NSArray array];
        NSTextSelection *selection =
            [[[NSTextSelection alloc] initWithRange:range
                                           affinity:[anchor affinity]
                                        granularity:[anchor granularity]] autorelease];
        selection.logical = [anchor isLogical];
        selection.selectionAnchorLocation = [self _edenLocationForOffset:anchorOffset];
        affinity = [anchor affinity];
        (void)affinity;
        return [NSArray arrayWithObject:selection];
    }
    NSTextSelection *selection =
        [[[NSTextSelection alloc] initWithLocation:hitLocation
                                          affinity:affinity] autorelease];
    return [NSArray arrayWithObject:selection];
}

- (NSTextSelection *)textSelectionForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity
                                   enclosingTextSelection:(NSTextSelection *)textSelection {
    if (textSelection == nil || _dataSource == nil)
        return nil;
    NSArray *ranges = [textSelection textRanges];
    if (ranges.count == 0)
        return textSelection;
    NSInteger startOffset = [self _edenOffsetForLocation:[[ranges firstObject] location]];
    NSInteger endOffset = [self _edenOffsetForLocation:[[ranges lastObject] endLocation]];
    if (endOffset < startOffset) {
        NSInteger temporary = startOffset;
        startOffset = endOffset;
        endOffset = temporary;
    }
    NSTextRange *startRange = nil;
    NSTextRange *endRange = nil;
    id<NSTextLocation> startLocation = [self _edenLocationForOffset:startOffset];
    if (startLocation != nil)
        startRange = [_dataSource textRangeForSelectionGranularity:selectionGranularity
                                                enclosingLocation:startLocation];
    NSInteger endProbe = endOffset > startOffset ? endOffset - 1 : endOffset;
    id<NSTextLocation> endLocation = [self _edenLocationForOffset:endProbe];
    if (endLocation != nil)
        endRange = [_dataSource textRangeForSelectionGranularity:selectionGranularity
                                              enclosingLocation:endLocation];
    NSInteger resultStart = startOffset;
    NSInteger resultEnd = endOffset;
    if (startRange != nil) {
        NSInteger value = [self _edenOffsetForLocation:[startRange location]];
        if (value != NSNotFound && value < resultStart)
            resultStart = value;
    }
    if (endRange != nil) {
        NSInteger value = [self _edenOffsetForLocation:[endRange endLocation]];
        if (value != NSNotFound && value > resultEnd)
            resultEnd = value;
    }
    if (endOffset > startOffset && resultEnd < endOffset)
        resultEnd = endOffset;
    NSTextRange *resultRange = [self _edenRangeFromOffset:resultStart toOffset:resultEnd];
    if (resultRange == nil)
        return nil;
    NSTextSelection *result =
        [[[NSTextSelection alloc] initWithRange:resultRange
                                       affinity:[textSelection affinity]
                                    granularity:selectionGranularity] autorelease];
    result.logical = [textSelection isLogical];
    result.transient = [textSelection isTransient];
    result.selectionAnchorLocation = [textSelection selectionAnchorLocation];
    result.typingAttributes = [textSelection typingAttributes];
    return result;
}

- (NSTextSelection *)textSelectionForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity
                                           enclosingPoint:(CGPoint)point
                                 inContainerAtLocation:(id<NSTextLocation>)location {
    if (_dataSource == nil)
        return nil;
    id<NSTextLocation> pointLocation =
        [self _edenLocationForPoint:point inContainerAtLocation:location];
    if (pointLocation == nil)
        return nil;
    NSTextSelection *collapsed =
        [[[NSTextSelection alloc] initWithLocation:pointLocation
                                          affinity:NSTextSelectionAffinityDownstream] autorelease];
    return [self textSelectionForSelectionGranularity:selectionGranularity
                               enclosingTextSelection:collapsed];
}

- (id<NSTextLocation>)resolvedInsertionLocationForTextSelection:(NSTextSelection *)textSelection
                                               writingDirection:(NSTextSelectionNavigationWritingDirection)writingDirection {
    if (textSelection == nil)
        return nil;
    NSArray *ranges = [textSelection textRanges];
    if (ranges.count == 0)
        return [textSelection selectionAnchorLocation];
    NSTextRange *range = writingDirection == NSTextSelectionNavigationWritingDirectionRightToLeft
        ? [ranges firstObject]
        : [ranges lastObject];
    id<NSTextLocation> location = writingDirection == NSTextSelectionNavigationWritingDirectionRightToLeft
        ? [range location]
        : [range endLocation];
    if (location == nil && _dataSource != nil) {
        NSInteger offset = [self _edenOffsetForLocation:location];
        if (offset != NSNotFound)
            location = [self _edenLocationForOffset:offset];
    }
    return location;
}

- (NSArray<NSTextRange *> *)deletionRangesForTextSelection:(NSTextSelection *)textSelection
                                                 direction:(NSTextSelectionNavigationDirection)direction
                                               destination:(NSTextSelectionNavigationDestination)destination
                                     allowsDecomposition:(BOOL)allowsDecomposition {
    (void)allowsDecomposition;
    if (textSelection == nil || _dataSource == nil)
        return [NSArray array];
    NSArray *ranges = [textSelection textRanges];
    if (ranges.count > 0) {
        NSInteger startOffset = [self _edenOffsetForLocation:[[ranges firstObject] location]];
        NSInteger endOffset = [self _edenOffsetForLocation:[[ranges lastObject] endLocation]];
        if (startOffset != endOffset) {
            NSTextRange *range = [self _edenRangeFromOffset:startOffset toOffset:endOffset];
            return range != nil ? [NSArray arrayWithObject:range] : [NSArray array];
        }
    }
    if (ranges.count == 0)
        return [NSArray array];
    BOOL backward = (direction == NSTextSelectionNavigationDirectionBackward ||
                     direction == NSTextSelectionNavigationDirectionLeft ||
                     direction == NSTextSelectionNavigationDirectionUp);
    NSInteger caret = [self _edenOffsetForLocation:[[ranges firstObject] location]];
    if (caret == NSNotFound)
        return [NSArray array];
    NSInteger length = [self _edenDocumentLength];
    if (caret < 0)
        caret = 0;
    if (caret > length)
        caret = length;
    NSInteger deleteStart = caret;
    NSInteger deleteEnd = caret;
    if (destination == NSTextSelectionNavigationDestinationDocument ||
        destination == NSTextSelectionNavigationDestinationContainer) {
        deleteStart = 0;
        deleteEnd = length;
    } else {
        NSUInteger enumerationGranularity = EdenNavigationEnumerateByCharacters;
        NSTextSelectionGranularity rangeGranularity = NSTextSelectionGranularityCharacter;
        BOOL useRangeLookup = NO;
        switch (destination) {
            case NSTextSelectionNavigationDestinationWord:
                enumerationGranularity = EdenNavigationEnumerateByWords;
                rangeGranularity = NSTextSelectionGranularityWord;
                useRangeLookup = YES;
                break;
            case NSTextSelectionNavigationDestinationLine:
                enumerationGranularity = EdenNavigationEnumerateByLines;
                rangeGranularity = NSTextSelectionGranularityLine;
                useRangeLookup = YES;
                break;
            case NSTextSelectionNavigationDestinationSentence:
                enumerationGranularity = EdenNavigationEnumerateBySentences;
                rangeGranularity = NSTextSelectionGranularitySentence;
                useRangeLookup = YES;
                break;
            case NSTextSelectionNavigationDestinationParagraph:
                enumerationGranularity = EdenNavigationEnumerateByParagraphs;
                rangeGranularity = NSTextSelectionGranularityParagraph;
                useRangeLookup = YES;
                break;
            default:
                enumerationGranularity = EdenNavigationEnumerateByCharacters;
                rangeGranularity = NSTextSelectionGranularityCharacter;
                useRangeLookup = NO;
                break;
        }
        if (useRangeLookup) {
            NSInteger probe = backward ? caret - 1 : caret;
            if (probe < 0)
                probe = 0;
            if (probe > length)
                probe = length;
            id<NSTextLocation> location = [self _edenLocationForOffset:probe];
            NSTextRange *range =
                [_dataSource textRangeForSelectionGranularity:rangeGranularity
                                            enclosingLocation:location];
            if (range != nil) {
                NSInteger rangeStart = [self _edenOffsetForLocation:[range location]];
                NSInteger rangeEnd = [self _edenOffsetForLocation:[range endLocation]];
                if (backward) {
                    deleteStart = rangeStart;
                    deleteEnd = caret;
                } else {
                    deleteStart = caret;
                    deleteEnd = rangeEnd;
                }
            }
        }
        if (deleteStart == deleteEnd) {
            NSInteger probe = backward ? caret - 1 : caret;
            if (probe < 0)
                probe = 0;
            if (probe >= length) {
                deleteStart = caret;
                deleteEnd = caret;
            } else {
                NSInteger moved = [self _edenNextOffsetFromOffset:probe
                                                       direction:direction
                                                        reversed:backward
                                                     granularity:enumerationGranularity];
                if (backward) {
                    deleteStart = moved;
                    deleteEnd = caret;
                } else {
                    deleteStart = caret;
                    deleteEnd = moved;
                }
            }
        }
    }
    if (deleteStart == deleteEnd)
        return [NSArray array];
    NSTextRange *range = [self _edenRangeFromOffset:deleteStart toOffset:deleteEnd];
    return range != nil ? [NSArray arrayWithObject:range] : [NSArray array];
}

@end
