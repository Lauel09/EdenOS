/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSTextKit2.m -- Clean-room Apple-compatible TextKit 2 core implementation
 * and UIFoundation attributed-string/document constants.
 */

#import "UIFoundation.h"
#import <objc/message.h>
#import <objc/runtime.h>
#include <dlfcn.h>
#include <math.h>

/* ---- Attributed-string / Document Constants (verified on macOS) ---- */

NSString *const NSCharacterEncodingDocumentAttribute = @"CharacterEncoding";
NSString *const NSDocumentTypeDocumentOption         = @"DocumentType";
NSString *const NSTextMovementUserInfoKey            = @"NSTextMovement";
NSString *const NSVerticalGlyphFormAttributeName     = @"CTVerticalForms";

static const CGFloat kUIFDefaultGlyphAdvance = 8.0;
static const CGFloat kUIFDefaultLineHeight   = 16.0;

/* ========================================================================= */
/* Internal concrete NSTextLocation backed by UTF-16 character offset        */
/* ========================================================================= */

@interface _UIFTextOffsetLocation : NSObject <NSTextLocation, NSCopying>
@property (nonatomic, readonly) NSUInteger offset;
- (instancetype)initWithOffset:(NSUInteger)offset;
@end

@implementation _UIFTextOffsetLocation {
    NSUInteger _offset;
}

@synthesize offset = _offset;

- (instancetype)initWithOffset:(NSUInteger)offset {
    self = [super init];
    if (!self) return nil;
    _offset = offset;
    return self;
}

- (NSComparisonResult)compare:(id<NSTextLocation>)location {
    if (!location) return NSOrderedDescending;
    if ([location isKindOfClass:[_UIFTextOffsetLocation class]]) {
        NSUInteger other = ((_UIFTextOffsetLocation *)location)->_offset;
        if (_offset < other) return NSOrderedAscending;
        if (_offset > other) return NSOrderedDescending;
        return NSOrderedSame;
    }
    return NSOrderedSame;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[_UIFTextOffsetLocation class]]) return NO;
    return _offset == ((_UIFTextOffsetLocation *)object)->_offset;
}

- (NSUInteger)hash {
    return _offset * 2654435761UL;
}

- (id)copyWithZone:(nullable NSZone *)zone {
    (void)zone;
    return self;
}

- (NSString *)description {
    return [NSString stringWithFormat:@"<_UIFTextOffsetLocation:%lu>", (unsigned long)_offset];
}

@end

static NSUInteger uif_location_offset(id<NSTextLocation> _Nullable loc) {
    if ([loc isKindOfClass:[_UIFTextOffsetLocation class]]) {
        return ((_UIFTextOffsetLocation *)loc).offset;
    }
    return 0;
}

/* ========================================================================= */
/* NSTextRange                                                               */
/* ========================================================================= */

@implementation NSTextRange {
    id<NSTextLocation> _location;
    id<NSTextLocation> _endLocation;
}

@synthesize location    = _location;
@synthesize endLocation = _endLocation;

- (nullable instancetype)initWithLocation:(id<NSTextLocation>)location
                              endLocation:(nullable id<NSTextLocation>)endLocation {
    if (!location) return nil;
    id<NSTextLocation> resolvedEnd = endLocation ?: location;
    if ([location compare:resolvedEnd] == NSOrderedDescending) {
        return nil;
    }
    self = [super init];
    if (!self) return nil;
    _location = location;
    _endLocation = resolvedEnd;
    return self;
}

- (instancetype)initWithLocation:(id<NSTextLocation>)location {
    return [self initWithLocation:location endLocation:location];
}

- (BOOL)isEmpty {
    return [_location compare:_endLocation] == NSOrderedSame;
}

- (BOOL)isEqualToTextRange:(NSTextRange *)textRange {
    if (self == textRange) return YES;
    if (!textRange) return NO;
    return [_location compare:textRange.location] == NSOrderedSame &&
           [_endLocation compare:textRange.endLocation] == NSOrderedSame;
}

- (BOOL)isEqual:(id)object {
    if (self == object) return YES;
    if (![object isKindOfClass:[NSTextRange class]]) return NO;
    return [self isEqualToTextRange:(NSTextRange *)object];
}

- (NSUInteger)hash {
    return [_location hash] ^ ([_endLocation hash] << 1);
}

- (BOOL)containsLocation:(id<NSTextLocation>)location {
    if (!location) return NO;
    return [location compare:_location] != NSOrderedAscending &&
           [location compare:_endLocation] == NSOrderedAscending;
}

- (BOOL)containsRange:(NSTextRange *)textRange {
    if (!textRange) return NO;
    if ([textRange.location compare:_location] == NSOrderedAscending) return NO;
    if ([textRange.endLocation compare:_endLocation] == NSOrderedDescending) return NO;
    return YES;
}

- (BOOL)intersectsWithTextRange:(NSTextRange *)textRange {
    if (!textRange) return NO;
    if (self.isEmpty && textRange.isEmpty) {
        return [_location compare:textRange.location] == NSOrderedSame;
    }
    if (self.isEmpty) {
        return [textRange containsLocation:_location];
    }
    if (textRange.isEmpty) {
        return [self containsLocation:textRange.location];
    }
    return [_location compare:textRange.endLocation] == NSOrderedAscending &&
           [textRange.location compare:_endLocation] == NSOrderedAscending;
}

- (nullable instancetype)textRangeByIntersectingWithTextRange:(NSTextRange *)textRange {
    if (!textRange) return nil;
    if (![self intersectsWithTextRange:textRange]) return nil;
    id<NSTextLocation> start = ([_location compare:textRange.location] == NSOrderedDescending)
                                   ? _location
                                   : textRange.location;
    id<NSTextLocation> end = ([_endLocation compare:textRange.endLocation] == NSOrderedAscending)
                                 ? _endLocation
                                 : textRange.endLocation;
    if ([start compare:end] == NSOrderedDescending) return nil;
    return [[NSTextRange alloc] initWithLocation:start endLocation:end];
}

- (instancetype)textRangeByFormingUnionWithTextRange:(NSTextRange *)textRange {
    if (!textRange) return self;
    id<NSTextLocation> start = ([_location compare:textRange.location] == NSOrderedAscending)
                                   ? _location
                                   : textRange.location;
    id<NSTextLocation> end = ([_endLocation compare:textRange.endLocation] == NSOrderedDescending)
                                 ? _endLocation
                                 : textRange.endLocation;
    return [[NSTextRange alloc] initWithLocation:start endLocation:end];
}

@end

/* ========================================================================= */
/* NSTextElement & NSTextParagraph                                           */
/* ========================================================================= */

@implementation NSTextElement {
    __weak NSTextContentManager *_textContentManager;
    NSTextRange *_elementRange;
    __weak NSTextElement *_parentElement;
}

@synthesize textContentManager = _textContentManager;
@synthesize elementRange       = _elementRange;
@synthesize parentElement      = _parentElement;

- (instancetype)init {
    return [self initWithTextContentManager:nil];
}

- (instancetype)initWithTextContentManager:(nullable NSTextContentManager *)textContentManager {
    self = [super init];
    if (!self) return nil;
    _textContentManager = textContentManager;
    return self;
}

- (NSArray *)childElements {
    return @[];
}

- (BOOL)isRepresentedElement {
    return YES;
}

@end

@interface NSTextParagraph ()
@property (nonatomic, strong, readwrite, nullable) NSTextRange *paragraphContentRange;
@property (nonatomic, strong, readwrite, nullable) NSTextRange *paragraphSeparatorRange;
@end

@implementation NSTextParagraph {
    NSAttributedString *_attributedString;
    NSTextRange *_paragraphContentRange;
    NSTextRange *_paragraphSeparatorRange;
}

@synthesize attributedString        = _attributedString;
@synthesize paragraphContentRange   = _paragraphContentRange;
@synthesize paragraphSeparatorRange = _paragraphSeparatorRange;

- (instancetype)init {
    return [self initWithAttributedString:nil];
}

- (instancetype)initWithAttributedString:(nullable NSAttributedString *)attributedString {
    self = [super initWithTextContentManager:nil];
    if (!self) return nil;
    _attributedString = attributedString ? [attributedString copy] : [[NSAttributedString alloc] init];
    return self;
}

@end

/* ========================================================================= */
/* Private setters for wiring NSTextLayoutManager / Fragment / LineFragment  */
/* ========================================================================= */

@interface NSTextLayoutManager ()
- (void)_setTextContentManager:(nullable NSTextContentManager *)manager;
@end

@interface NSTextLineFragment ()
- (instancetype)_initWithAttributedString:(NSAttributedString *)attributedString
                                    range:(NSRange)range
                        typographicBounds:(NSRect)bounds
                              glyphOrigin:(NSPoint)origin;
@end

@interface NSTextLayoutFragment ()
- (void)_setTextLayoutManager:(nullable NSTextLayoutManager *)lm;
- (void)_retainTextElement:(NSTextElement *)elem;
- (void)_applyLayoutWithLineFragments:(NSArray *)lines
                                frame:(NSRect)frame
                                state:(NSTextLayoutFragmentState)state;
@end

/* ========================================================================= */
/* NSTextContentManager                                                      */
/* ========================================================================= */

@implementation NSTextContentManager {
    __weak id _delegate;
    NSMutableArray *_textLayoutManagers;
    NSTextLayoutManager *_primaryTextLayoutManager;
    BOOL _hasEditingTransaction;
    BOOL _automaticallySynchronizesTextLayoutManagers;
    BOOL _automaticallySynchronizesToBackingStore;
}

@synthesize delegate                                    = _delegate;
@synthesize primaryTextLayoutManager                    = _primaryTextLayoutManager;
@synthesize hasEditingTransaction                       = _hasEditingTransaction;
@synthesize automaticallySynchronizesTextLayoutManagers = _automaticallySynchronizesTextLayoutManagers;
@synthesize automaticallySynchronizesToBackingStore     = _automaticallySynchronizesToBackingStore;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)init {
    self = [super init];
    if (!self) return nil;
    _textLayoutManagers = [[NSMutableArray alloc] init];
    _automaticallySynchronizesTextLayoutManagers = YES;
    _automaticallySynchronizesToBackingStore = YES;
    return self;
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [self init];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (NSArray *)textLayoutManagers {
    return [_textLayoutManagers copy];
}

- (void)addTextLayoutManager:(NSTextLayoutManager *)textLayoutManager {
    if (!textLayoutManager) return;
    if (![_textLayoutManagers containsObject:textLayoutManager]) {
        [_textLayoutManagers addObject:textLayoutManager];
    }
    if (!_primaryTextLayoutManager) {
        _primaryTextLayoutManager = textLayoutManager;
    }
    [textLayoutManager _setTextContentManager:self];
}

- (void)removeTextLayoutManager:(NSTextLayoutManager *)textLayoutManager {
    if (!textLayoutManager) return;
    [_textLayoutManagers removeObject:textLayoutManager];
    if (_primaryTextLayoutManager == textLayoutManager) {
        _primaryTextLayoutManager = [_textLayoutManagers firstObject];
    }
    if (textLayoutManager.textContentManager == self) {
        [textLayoutManager _setTextContentManager:nil];
    }
}

- (void)synchronizeTextLayoutManagers:(nullable void (^)(NSError * _Nullable error))completionHandler {
    for (NSTextLayoutManager *lm in [_textLayoutManagers copy]) {
        [lm invalidateLayoutForRange:self.documentRange];
    }
    if (completionHandler) {
        completionHandler(nil);
    }
}

- (NSTextRange *)documentRange {
    _UIFTextOffsetLocation *zero = [[_UIFTextOffsetLocation alloc] initWithOffset:0];
    return [[NSTextRange alloc] initWithLocation:zero endLocation:zero];
}

- (nullable id<NSTextLocation>)enumerateTextElementsFromLocation:(nullable id<NSTextLocation>)textLocation
                                                         options:(NSTextContentManagerEnumerationOptions)options
                                                      usingBlock:(BOOL (^)(NSTextElement *element))block {
    (void)textLocation;
    (void)options;
    (void)block;
    return nil;
}

- (NSArray *)textElementsForRange:(NSTextRange *)range {
    if (!range) return @[];
    NSMutableArray *result = [[NSMutableArray alloc] init];
    [self enumerateTextElementsFromLocation:range.location
                                    options:NSTextContentManagerEnumerationOptionsNone
                                 usingBlock:^BOOL(NSTextElement *element) {
        if (element.elementRange &&
            [element.elementRange.location compare:range.endLocation] != NSOrderedAscending &&
            !range.isEmpty) {
            return NO;
        }
        [result addObject:element];
        if (element.elementRange &&
            [element.elementRange.endLocation compare:range.endLocation] != NSOrderedAscending) {
            return NO;
        }
        return YES;
    }];
    return [result copy];
}

- (void)replaceContentsInRange:(NSTextRange *)range
              withTextElements:(nullable NSArray *)textElements {
    (void)range;
    (void)textElements;
}

- (void)synchronizeToBackingStore:(nullable void (^)(NSError * _Nullable error))completionHandler {
    if (completionHandler) {
        completionHandler(nil);
    }
}

- (void)performEditingTransactionUsingBlock:(void (^)(void))transaction {
    if (!transaction) return;
    BOOL wasIn = _hasEditingTransaction;
    _hasEditingTransaction = YES;
    transaction();
    _hasEditingTransaction = wasIn;
    if (!wasIn && _automaticallySynchronizesTextLayoutManagers) {
        [self synchronizeTextLayoutManagers:nil];
    }
}

- (void)recordEditActionInRange:(NSTextRange *)originalTextRange newTextRange:(NSTextRange *)newTextRange {
    (void)originalTextRange;
    (void)newTextRange;
}

- (nullable id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location withOffset:(NSInteger)offset {
    if (!location) return nil;
    NSInteger base = (NSInteger)uif_location_offset(location);
    NSInteger next = base + offset;
    if (next < 0) return nil;
    return [[_UIFTextOffsetLocation alloc] initWithOffset:(NSUInteger)next];
}

- (NSInteger)offsetFromLocation:(id<NSTextLocation>)from toLocation:(id<NSTextLocation>)to {
    return (NSInteger)uif_location_offset(to) - (NSInteger)uif_location_offset(from);
}

@end

/* ========================================================================= */
/* NSTextContentStorage                                                      */
/* ========================================================================= */

@implementation NSTextContentStorage {
    NSTextStorage *_textStorage;
    NSMutableArray *_cachedParagraphs;
    BOOL _paragraphsValid;
}

- (instancetype)init {
    self = [super init];
    if (!self) return nil;
    _textStorage = [[NSTextStorage alloc] initWithString:@""];
    _cachedParagraphs = [[NSMutableArray alloc] init];
    _paragraphsValid = NO;
    return self;
}

- (nullable NSAttributedString *)attributedString {
    return _textStorage ? [[NSAttributedString alloc] initWithAttributedString:_textStorage] : nil;
}

- (void)setAttributedString:(nullable NSAttributedString *)attributedString {
    if (attributedString) {
        _textStorage = [[NSTextStorage alloc] initWithAttributedString:attributedString];
    } else {
        _textStorage = [[NSTextStorage alloc] initWithString:@""];
    }
    _paragraphsValid = NO;
    if (self.automaticallySynchronizesTextLayoutManagers) {
        [self synchronizeTextLayoutManagers:nil];
    }
}

- (nullable NSTextStorage *)textStorage {
    return _textStorage;
}

- (void)setTextStorage:(nullable NSTextStorage *)textStorage {
    _textStorage = textStorage ?: [[NSTextStorage alloc] initWithString:@""];
    _paragraphsValid = NO;
    if (self.automaticallySynchronizesTextLayoutManagers) {
        [self synchronizeTextLayoutManagers:nil];
    }
}

- (NSTextRange *)documentRange {
    NSUInteger len = _textStorage ? [_textStorage length] : 0;
    _UIFTextOffsetLocation *start = [[_UIFTextOffsetLocation alloc] initWithOffset:0];
    _UIFTextOffsetLocation *end = [[_UIFTextOffsetLocation alloc] initWithOffset:len];
    return [[NSTextRange alloc] initWithLocation:start endLocation:end];
}

- (nullable id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location withOffset:(NSInteger)offset {
    if (!location) return nil;
    NSUInteger len = _textStorage ? [_textStorage length] : 0;
    NSInteger base = (NSInteger)uif_location_offset(location);
    NSInteger next = base + offset;
    if (next < 0 || (NSUInteger)next > len) return nil;
    return [[_UIFTextOffsetLocation alloc] initWithOffset:(NSUInteger)next];
}

- (NSInteger)offsetFromLocation:(id<NSTextLocation>)from toLocation:(id<NSTextLocation>)to {
    return (NSInteger)uif_location_offset(to) - (NSInteger)uif_location_offset(from);
}

- (nullable NSTextRange *)adjustedRangeFromRange:(NSTextRange *)textRange
                         forEditingTextSelection:(BOOL)forEditingTextSelection {
    (void)forEditingTextSelection;
    return textRange;
}

- (void)_rebuildParagraphsIfNeeded {
    if (_paragraphsValid) return;
    [_cachedParagraphs removeAllObjects];
    _paragraphsValid = YES;

    if (!_textStorage) return;
    NSString *str = [_textStorage string];
    NSUInteger len = [str length];
    if (len == 0) return;

    NSUInteger pos = 0;
    while (pos < len) {
        NSUInteger end = pos;
        BOOL hasNewline = NO;
        while (end < len) {
            unichar ch = [str characterAtIndex:end];
            end++;
            if (ch == '\n') {
                hasNewline = YES;
                break;
            }
        }
        NSRange charRange = NSMakeRange(pos, end - pos);
        NSAttributedString *sub = [_textStorage attributedSubstringFromRange:charRange];
        NSTextParagraph *para = [[NSTextParagraph alloc] initWithAttributedString:sub];
        para.textContentManager = self;

        _UIFTextOffsetLocation *locStart = [[_UIFTextOffsetLocation alloc] initWithOffset:pos];
        _UIFTextOffsetLocation *locEnd = [[_UIFTextOffsetLocation alloc] initWithOffset:end];
        para.elementRange = [[NSTextRange alloc] initWithLocation:locStart endLocation:locEnd];

        if (hasNewline && end > pos) {
            _UIFTextOffsetLocation *locContentEnd = [[_UIFTextOffsetLocation alloc] initWithOffset:(end - 1)];
            para.paragraphContentRange = [[NSTextRange alloc] initWithLocation:locStart endLocation:locContentEnd];
            para.paragraphSeparatorRange = [[NSTextRange alloc] initWithLocation:locContentEnd endLocation:locEnd];
        } else {
            para.paragraphContentRange = para.elementRange;
            para.paragraphSeparatorRange = nil;
        }
        [_cachedParagraphs addObject:para];
        pos = end;
    }
}

- (nullable id<NSTextLocation>)enumerateTextElementsFromLocation:(nullable id<NSTextLocation>)textLocation
                                                         options:(NSTextContentManagerEnumerationOptions)options
                                                      usingBlock:(BOOL (^)(NSTextElement *element))block {
    if (!block) return nil;
    [self _rebuildParagraphsIfNeeded];
    NSUInteger count = [_cachedParagraphs count];
    if (count == 0) return nil;

    BOOL reverse = (options & NSTextContentManagerEnumerationOptionsReverse) != 0;
    NSUInteger len = _textStorage ? [_textStorage length] : 0;
    NSUInteger startOff = textLocation ? uif_location_offset(textLocation) : (reverse ? len : 0);

    id<NSTextLocation> lastLocation = nil;
    if (!reverse) {
        for (NSUInteger i = 0; i < count; i++) {
            NSTextParagraph *p = [_cachedParagraphs objectAtIndex:i];
            NSUInteger pEnd = uif_location_offset(p.elementRange.endLocation);
            if (pEnd <= startOff && startOff < len) continue;
            lastLocation = p.elementRange.location;
            if (!block(p)) break;
        }
    } else {
        for (NSInteger i = (NSInteger)count - 1; i >= 0; i--) {
            NSTextParagraph *p = [_cachedParagraphs objectAtIndex:(NSUInteger)i];
            NSUInteger pStart = uif_location_offset(p.elementRange.location);
            if (pStart >= startOff && startOff > 0) continue;
            lastLocation = p.elementRange.location;
            if (!block(p)) break;
        }
    }
    return lastLocation;
}

- (void)replaceContentsInRange:(NSTextRange *)range
              withTextElements:(nullable NSArray *)textElements {
    if (!range || !_textStorage) return;
    NSUInteger len = [_textStorage length];
    NSUInteger s = uif_location_offset(range.location);
    NSUInteger e = uif_location_offset(range.endLocation);
    if (s > len) s = len;
    if (e > len) e = len;
    if (e < s) e = s;

    NSMutableAttributedString *replacement = [[NSMutableAttributedString alloc] init];
    for (NSTextElement *el in textElements) {
        NSAttributedString *as = [self attributedStringForTextElement:el];
        if (as) [replacement appendAttributedString:as];
    }
    [_textStorage replaceCharactersInRange:NSMakeRange(s, e - s) withAttributedString:replacement];
    _paragraphsValid = NO;
    if (self.automaticallySynchronizesTextLayoutManagers) {
        [self synchronizeTextLayoutManagers:nil];
    }
}

- (nullable NSAttributedString *)attributedStringForTextElement:(NSTextElement *)textElement {
    if ([textElement isKindOfClass:[NSTextParagraph class]]) {
        return ((NSTextParagraph *)textElement).attributedString;
    }
    if (textElement.elementRange && _textStorage) {
        NSUInteger len = [_textStorage length];
        NSUInteger s = uif_location_offset(textElement.elementRange.location);
        NSUInteger e = uif_location_offset(textElement.elementRange.endLocation);
        if (s <= len && e <= len && e >= s) {
            return [_textStorage attributedSubstringFromRange:NSMakeRange(s, e - s)];
        }
    }
    return nil;
}

- (nullable NSTextElement *)textElementForAttributedString:(NSAttributedString *)attributedString {
    if (!attributedString) return nil;
    NSTextParagraph *para = [[NSTextParagraph alloc] initWithAttributedString:attributedString];
    para.textContentManager = self;
    return para;
}

@end

/* ========================================================================= */
/* NSTextLineFragment                                                        */
/* ========================================================================= */

@implementation NSTextLineFragment {
    NSAttributedString *_attributedString;
    NSRange _characterRange;
    NSRect _typographicBounds;
    NSPoint _glyphOrigin;
}

@synthesize attributedString  = _attributedString;
@synthesize characterRange    = _characterRange;
@synthesize typographicBounds = _typographicBounds;
@synthesize glyphOrigin       = _glyphOrigin;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)_initWithAttributedString:(NSAttributedString *)attributedString
                                    range:(NSRange)range
                        typographicBounds:(NSRect)bounds
                              glyphOrigin:(NSPoint)origin {
    self = [super init];
    if (!self) return nil;
    _attributedString = attributedString ? [attributedString copy] : [[NSAttributedString alloc] init];
    NSUInteger len = [_attributedString length];
    NSUInteger loc = range.location <= len ? range.location : len;
    NSUInteger maxLen = len - loc;
    _characterRange = NSMakeRange(loc, range.length <= maxLen ? range.length : maxLen);
    _typographicBounds = bounds;
    _glyphOrigin = origin;
    return self;
}

- (instancetype)initWithAttributedString:(NSAttributedString *)attributedString range:(NSRange)range {
    return [self _initWithAttributedString:attributedString
                                     range:range
                         typographicBounds:NSZeroRect
                               glyphOrigin:NSZeroPoint];
}

- (instancetype)initWithString:(NSString *)string
                    attributes:(NSDictionary *)attributes
                         range:(NSRange)range {
    NSAttributedString *as = [[NSAttributedString alloc] initWithString:(string ?: @"")
                                                             attributes:attributes];
    return [self initWithAttributedString:as range:range];
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [self initWithAttributedString:[[NSAttributedString alloc] init] range:NSMakeRange(0, 0)];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (NSPoint)locationForCharacterAtIndex:(NSInteger)index {
    if (_typographicBounds.size.width <= 0.0) {
        return _glyphOrigin;
    }
    NSInteger clamped = index;
    if (clamped < 0) clamped = 0;
    if ((NSUInteger)clamped > _characterRange.length) clamped = (NSInteger)_characterRange.length;
    CGFloat x = _glyphOrigin.x + (CGFloat)clamped * kUIFDefaultGlyphAdvance;
    return NSMakePoint(x, _glyphOrigin.y);
}

- (NSInteger)characterIndexForPoint:(NSPoint)point {
    if (_characterRange.length == 0 || _typographicBounds.size.width <= 0.0) {
        return 0;
    }
    CGFloat dx = point.x - _glyphOrigin.x;
    if (dx <= 0.0) return 0;
    NSInteger idx = (NSInteger)floor((double)dx / (double)kUIFDefaultGlyphAdvance);
    if ((NSUInteger)idx >= _characterRange.length) {
        return (NSInteger)(_characterRange.length - 1);
    }
    return idx;
}

- (CGFloat)fractionOfDistanceThroughGlyphForPoint:(NSPoint)point {
    if (_typographicBounds.size.width <= 0.0) return 0.0;
    CGFloat dx = point.x - _glyphOrigin.x;
    if (dx <= 0.0) return 0.0;
    double rem = fmod((double)dx, (double)kUIFDefaultGlyphAdvance);
    return (CGFloat)(rem / (double)kUIFDefaultGlyphAdvance);
}

- (void)drawAtPoint:(NSPoint)point inContext:(nullable void *)context {
    (void)point;
    (void)context;
}

@end

/* ========================================================================= */
/* NSTextLayoutFragment                                                      */
/* ========================================================================= */

@implementation NSTextLayoutFragment {
    __weak NSTextLayoutManager *_textLayoutManager;
    __weak NSTextElement *_textElement;
    NSTextElement *_retainedElement;
    NSTextRange *_rangeInElement;
    NSArray *_textLineFragments;
    NSRect _layoutFragmentFrame;
    NSRect _renderingSurfaceBounds;
    NSTextLayoutFragmentState _state;
}

@synthesize textLayoutManager      = _textLayoutManager;
@synthesize textElement            = _textElement;
@synthesize rangeInElement         = _rangeInElement;
@synthesize textLineFragments      = _textLineFragments;
@synthesize layoutFragmentFrame    = _layoutFragmentFrame;
@synthesize renderingSurfaceBounds = _renderingSurfaceBounds;
@synthesize state                  = _state;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)initWithTextElement:(NSTextElement *)textElement
                              range:(nullable NSTextRange *)rangeInElement {
    self = [super init];
    if (!self) return nil;
    _textElement = textElement;
    _retainedElement = textElement;
    if (rangeInElement) {
        _rangeInElement = rangeInElement;
    } else if (textElement.elementRange) {
        _rangeInElement = textElement.elementRange;
    } else {
        _UIFTextOffsetLocation *zero = [[_UIFTextOffsetLocation alloc] initWithOffset:0];
        _rangeInElement = [[NSTextRange alloc] initWithLocation:zero endLocation:zero];
    }
    _textLineFragments = @[];
    _layoutFragmentFrame = NSZeroRect;
    _renderingSurfaceBounds = NSZeroRect;
    _state = NSTextLayoutFragmentStateNone;
    return self;
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    NSTextElement *el = [[NSTextElement alloc] init];
    return [self initWithTextElement:el range:nil];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (void)_setTextLayoutManager:(nullable NSTextLayoutManager *)lm {
    _textLayoutManager = lm;
}

- (void)_retainTextElement:(NSTextElement *)elem {
    _retainedElement = elem;
    _textElement = elem;
}

- (void)_applyLayoutWithLineFragments:(NSArray *)lines
                                frame:(NSRect)frame
                                state:(NSTextLayoutFragmentState)state {
    _textLineFragments = [lines copy] ?: @[];
    _layoutFragmentFrame = frame;
    _renderingSurfaceBounds = NSMakeRect(0.0, 0.0, frame.size.width, frame.size.height);
    _state = state;
}

- (CGFloat)leadingPadding { return 0.0; }
- (CGFloat)trailingPadding { return 0.0; }
- (CGFloat)topMargin { return 0.0; }
- (CGFloat)bottomMargin { return 0.0; }

- (void)invalidateLayout {
    _textLineFragments = @[];
    _layoutFragmentFrame = NSZeroRect;
    _renderingSurfaceBounds = NSZeroRect;
    _state = NSTextLayoutFragmentStateNone;
}

- (void)drawAtPoint:(NSPoint)point inContext:(nullable void *)context {
    (void)point;
    (void)context;
}

@end

/* ========================================================================= */
/* NSTextLayoutManager                                                       */
/* ========================================================================= */

static id __attribute__((ns_returns_retained))
uif_tc_initWithSize(__attribute__((ns_consumed)) id self, SEL _cmd, NSSize size) {
    (void)_cmd;
    typedef void *(*InitContainerSizeFn)(void *, SEL, NSSize);
    SEL sel = @selector(initWithContainerSize:);
    if ([self respondsToSelector:sel]) {
        void *consumed = (__bridge_retained void *)self;
        void *res = ((InitContainerSizeFn)objc_msgSend)(consumed, sel, size);
        return res ? (__bridge_transfer id)res : nil;
    }
    return [self init];
}

static NSSize uif_tc_size(id self, SEL _cmd) {
    (void)_cmd;
    typedef NSSize (*ContainerSizeFn)(id, SEL);
    SEL sel = @selector(containerSize);
    if ([self respondsToSelector:sel]) {
        return ((ContainerSizeFn)objc_msgSend)(self, sel);
    }
    return NSMakeSize(10000.0, 10000.0);
}

static void uif_tc_setSize(id self, SEL _cmd, NSSize size) {
    (void)_cmd;
    typedef void (*SetContainerSizeFn)(id, SEL, NSSize);
    SEL sel = @selector(setContainerSize:);
    if ([self respondsToSelector:sel]) {
        ((SetContainerSizeFn)objc_msgSend)(self, sel, size);
    }
}

static void uif_patch_tc_class(Class tcCls) {
    if (!tcCls) return;
    if (!class_getInstanceMethod(tcCls, @selector(initWithSize:))) {
        class_addMethod(tcCls, @selector(initWithSize:), (IMP)uif_tc_initWithSize, "@@:{CGSize=dd}");
    }
    if (!class_getInstanceMethod(tcCls, @selector(size))) {
        class_addMethod(tcCls, @selector(size), (IMP)uif_tc_size, "{CGSize=dd}@:");
    }
    if (!class_getInstanceMethod(tcCls, @selector(setSize:))) {
        class_addMethod(tcCls, @selector(setSize:), (IMP)uif_tc_setSize, "v@:{CGSize=dd}");
    }
}

static void uif_ensure_text_container_tk2_methods(void) {
    uif_patch_tc_class(objc_getClass("NSTextContainer"));
    void *sym = dlsym(RTLD_DEFAULT, "OBJC_CLASS_$_NSTextContainer");
    if (sym) {
        uif_patch_tc_class((__bridge Class)sym);
    }
}

static NSSize uif_read_text_container_size(NSTextContainer * _Nullable tc) {
    if (!tc) return NSMakeSize(10000.0, 10000.0);
    typedef NSSize (*SizeFn)(id, SEL);
    if ([tc respondsToSelector:@selector(size)]) {
        return ((SizeFn)objc_msgSend)(tc, @selector(size));
    }
    if ([tc respondsToSelector:@selector(containerSize)]) {
        return ((SizeFn)objc_msgSend)(tc, @selector(containerSize));
    }
    return NSMakeSize(10000.0, 10000.0);
}

static CGFloat uif_read_text_container_padding(NSTextContainer * _Nullable tc) {
    if (!tc) return 5.0;
    Method m = class_getInstanceMethod(object_getClass(tc), @selector(lineFragmentPadding));
    if (!m) return 5.0;
    char rt[8] = {0};
    method_getReturnType(m, rt, sizeof(rt));
    if (rt[0] == 'f') {
        typedef float (*FloatPadFn)(id, SEL);
        float p = ((FloatPadFn)objc_msgSend)(tc, @selector(lineFragmentPadding));
        return (CGFloat)p;
    }
    typedef double (*DoublePadFn)(id, SEL);
    double p = ((DoublePadFn)objc_msgSend)(tc, @selector(lineFragmentPadding));
    return (CGFloat)p;
}

@implementation NSTextLayoutManager {
    __weak id _delegate;
    __weak NSTextContentManager *_textContentManager;
    NSTextContainer *_textContainer;
    id _textViewportLayoutController;
    NSArray *_textSelections;
    NSRect _usageBoundsForTextContainer;
    BOOL _usesFontLeading;
    BOOL _limitsLayoutForSuspiciousContents;
    BOOL _usesHyphenation;
    NSMutableArray *_fragments;
    BOOL _fragmentsBuilt;
}

+ (void)load {
    uif_ensure_text_container_tk2_methods();
}

@synthesize delegate                          = _delegate;
@synthesize textContentManager                = _textContentManager;
@synthesize textContainer                     = _textContainer;
@synthesize textViewportLayoutController      = _textViewportLayoutController;
@synthesize textSelections                    = _textSelections;
@synthesize usageBoundsForTextContainer       = _usageBoundsForTextContainer;
@synthesize usesFontLeading                   = _usesFontLeading;
@synthesize limitsLayoutForSuspiciousContents = _limitsLayoutForSuspiciousContents;
@synthesize usesHyphenation                   = _usesHyphenation;

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (instancetype)init {
    self = [super init];
    if (!self) return nil;
    uif_ensure_text_container_tk2_methods();
    _textSelections = @[];
    _usageBoundsForTextContainer = NSZeroRect;
    _usesFontLeading = YES;
    _limitsLayoutForSuspiciousContents = YES;
    _usesHyphenation = NO;
    _fragments = [[NSMutableArray alloc] init];
    _fragmentsBuilt = NO;
    return self;
}

- (nullable instancetype)initWithCoder:(NSCoder *)coder {
    (void)coder;
    return [self init];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    (void)coder;
}

- (void)_setTextContentManager:(nullable NSTextContentManager *)manager {
    _textContentManager = manager;
    [_fragments removeAllObjects];
    _fragmentsBuilt = NO;
    _usageBoundsForTextContainer = NSZeroRect;
}

- (void)replaceTextContentManager:(NSTextContentManager *)textContentManager {
    if (_textContentManager == textContentManager) return;
    NSTextContentManager *old = _textContentManager;
    if (old) {
        [old removeTextLayoutManager:self];
    }
    if (textContentManager) {
        [textContentManager addTextLayoutManager:self];
    } else {
        [self _setTextContentManager:nil];
    }
}

- (void)_ensureFragmentList {
    if (_fragmentsBuilt) return;
    [_fragments removeAllObjects];
    _fragmentsBuilt = YES;

    NSTextContentManager *cm = _textContentManager;
    if (!cm) return;

    [cm enumerateTextElementsFromLocation:nil
                                  options:NSTextContentManagerEnumerationOptionsNone
                               usingBlock:^BOOL(NSTextElement *element) {
        NSTextLayoutFragment *frag = [[NSTextLayoutFragment alloc] initWithTextElement:element
                                                                                 range:element.elementRange];
        [frag _setTextLayoutManager:self];
        [frag _retainTextElement:element];
        [self->_fragments addObject:frag];
        return YES;
    }];
}

- (void)_layoutFragment:(NSTextLayoutFragment *)frag atOriginY:(CGFloat)originY {
    if (frag.state == NSTextLayoutFragmentStateLayoutAvailable) return;

    NSAttributedString *as = nil;
    if ([frag.textElement isKindOfClass:[NSTextParagraph class]]) {
        as = ((NSTextParagraph *)frag.textElement).attributedString;
    } else if ([_textContentManager isKindOfClass:[NSTextContentStorage class]] && frag.textElement) {
        as = [(NSTextContentStorage *)_textContentManager attributedStringForTextElement:frag.textElement];
    }
    if (!as) {
        as = [[NSAttributedString alloc] init];
    }

    NSString *str = [as string];
    NSUInteger totalLen = [str length];
    CGFloat pad = uif_read_text_container_padding(_textContainer);
    NSSize tcSize = uif_read_text_container_size(_textContainer);
    CGFloat containerW = (tcSize.width > 0.0) ? tcSize.width : 10000.0;
    CGFloat maxWidth = containerW - 2.0 * pad;
    if (maxWidth < kUIFDefaultGlyphAdvance) maxWidth = kUIFDefaultGlyphAdvance;

    NSUInteger maxCharsPerLine = (NSUInteger)floor((double)maxWidth / (double)kUIFDefaultGlyphAdvance);
    if (maxCharsPerLine < 1) maxCharsPerLine = 1;

    NSMutableArray *lines = [[NSMutableArray alloc] init];
    CGFloat y = 0.0;
    CGFloat maxLineW = 0.0;

    if (totalLen == 0) {
        NSRect bounds = NSMakeRect(0.0, 0.0, kUIFDefaultGlyphAdvance, kUIFDefaultLineHeight);
        NSTextLineFragment *lf = [[NSTextLineFragment alloc] _initWithAttributedString:as
                                                                                 range:NSMakeRange(0, 0)
                                                                     typographicBounds:bounds
                                                                           glyphOrigin:NSMakePoint(0.0, kUIFDefaultLineHeight * 0.8)];
        [lines addObject:lf];
        y = kUIFDefaultLineHeight;
        maxLineW = kUIFDefaultGlyphAdvance;
    } else {
        NSUInteger pos = 0;
        while (pos < totalLen) {
            NSUInteger end = pos + maxCharsPerLine;
            if (end > totalLen) end = totalLen;
            NSRange lineRange = NSMakeRange(pos, end - pos);
            NSUInteger visChars = lineRange.length;
            if (visChars > 0 && [str characterAtIndex:(NSMaxRange(lineRange) - 1)] == '\n') {
                visChars--;
            }
            CGFloat lineW = (CGFloat)(visChars > 0 ? visChars : 1) * kUIFDefaultGlyphAdvance;
            NSRect bounds = NSMakeRect(0.0, y, lineW, kUIFDefaultLineHeight);
            NSPoint origin = NSMakePoint(0.0, y + kUIFDefaultLineHeight * 0.8);
            NSTextLineFragment *lf = [[NSTextLineFragment alloc] _initWithAttributedString:as
                                                                                     range:lineRange
                                                                         typographicBounds:bounds
                                                                               glyphOrigin:origin];
            [lines addObject:lf];
            if (lineW > maxLineW) maxLineW = lineW;
            y += kUIFDefaultLineHeight;
            pos = end;
        }
    }

    NSRect frame = NSMakeRect(pad, originY, maxLineW, y);
    [frag _applyLayoutWithLineFragments:lines
                                  frame:frame
                                  state:NSTextLayoutFragmentStateLayoutAvailable];
}

- (void)_recomputeUsageBounds {
    NSRect usage = NSZeroRect;
    BOOL first = YES;
    for (NSTextLayoutFragment *frag in _fragments) {
        if (frag.state != NSTextLayoutFragmentStateLayoutAvailable) continue;
        if (first) {
            usage = frag.layoutFragmentFrame;
            first = NO;
        } else {
            usage = NSUnionRect(usage, frag.layoutFragmentFrame);
        }
    }
    _usageBoundsForTextContainer = usage;
}

- (nullable NSTextLayoutFragment *)textLayoutFragmentForLocation:(id<NSTextLocation>)location {
    if (!location) return nil;
    [self _ensureFragmentList];
    for (NSTextLayoutFragment *frag in _fragments) {
        if ([frag.rangeInElement containsLocation:location]) {
            return frag;
        }
    }
    NSTextLayoutFragment *last = [_fragments lastObject];
    if (last && [location compare:last.rangeInElement.endLocation] == NSOrderedSame) {
        return last;
    }
    return nil;
}

- (nullable NSTextLayoutFragment *)textLayoutFragmentForPosition:(NSPoint)position {
    [self _ensureFragmentList];
    for (NSTextLayoutFragment *frag in _fragments) {
        if (frag.state == NSTextLayoutFragmentStateLayoutAvailable) {
            NSRect f = frag.layoutFragmentFrame;
            if (position.y >= f.origin.y && position.y <= f.origin.y + f.size.height) {
                return frag;
            }
        }
    }
    return [_fragments firstObject];
}

- (nullable id<NSTextLocation>)enumerateTextLayoutFragmentsFromLocation:(nullable id<NSTextLocation>)location
                                                                options:(NSTextLayoutFragmentEnumerationOptions)options
                                                             usingBlock:(BOOL (^)(NSTextLayoutFragment *layoutFragment))block {
    if (!block) return nil;
    [self _ensureFragmentList];
    NSUInteger count = [_fragments count];
    if (count == 0) return nil;

    BOOL reverse = (options & NSTextLayoutFragmentEnumerationOptionsReverse) != 0;
    BOOL ensuresLayout = (options & NSTextLayoutFragmentEnumerationOptionsEnsuresLayout) != 0;

    if (ensuresLayout) {
        CGFloat y = 0.0;
        for (NSTextLayoutFragment *frag in _fragments) {
            [self _layoutFragment:frag atOriginY:y];
            y += frag.layoutFragmentFrame.size.height;
        }
        [self _recomputeUsageBounds];
    }

    NSUInteger startOff = location ? uif_location_offset(location) : (reverse ? NSUIntegerMax : 0);
    id<NSTextLocation> lastLoc = nil;

    if (!reverse) {
        for (NSUInteger i = 0; i < count; i++) {
            NSTextLayoutFragment *frag = [_fragments objectAtIndex:i];
            NSUInteger fEnd = uif_location_offset(frag.rangeInElement.endLocation);
            if (location && fEnd <= startOff) continue;
            lastLoc = frag.rangeInElement.location;
            if (!block(frag)) break;
        }
    } else {
        for (NSInteger i = (NSInteger)count - 1; i >= 0; i--) {
            NSTextLayoutFragment *frag = [_fragments objectAtIndex:(NSUInteger)i];
            NSUInteger fStart = uif_location_offset(frag.rangeInElement.location);
            if (location && fStart >= startOff) continue;
            lastLoc = frag.rangeInElement.location;
            if (!block(frag)) break;
        }
    }
    return lastLoc;
}

- (void)invalidateLayoutForRange:(NSTextRange *)range {
    if (!range) return;
    for (NSTextLayoutFragment *frag in _fragments) {
        if ([frag.rangeInElement intersectsWithTextRange:range] || [range containsRange:frag.rangeInElement]) {
            [frag invalidateLayout];
        }
    }
    [self _recomputeUsageBounds];
}

- (void)ensureLayoutForRange:(NSTextRange *)range {
    (void)range;
    [self _ensureFragmentList];
    CGFloat y = 0.0;
    for (NSTextLayoutFragment *frag in _fragments) {
        [self _layoutFragment:frag atOriginY:y];
        y += frag.layoutFragmentFrame.size.height;
    }
    [self _recomputeUsageBounds];
}

- (void)ensureLayoutForBounds:(NSRect)bounds {
    (void)bounds;
    if (_textContentManager) {
        [self ensureLayoutForRange:_textContentManager.documentRange];
    }
}

- (void)invalidateRenderingAttributesForTextRange:(NSTextRange *)textRange {
    (void)textRange;
}

- (void)replaceContentsInRange:(NSTextRange *)range
              withTextElements:(NSArray *)textElements {
    [_textContentManager replaceContentsInRange:range withTextElements:textElements];
    [_fragments removeAllObjects];
    _fragmentsBuilt = NO;
    _usageBoundsForTextContainer = NSZeroRect;
}

- (void)replaceContentsInRange:(NSTextRange *)range
          withAttributedString:(NSAttributedString *)attributedString {
    if (!attributedString) return;
    NSTextParagraph *para = [[NSTextParagraph alloc] initWithAttributedString:attributedString];
    [self replaceContentsInRange:range withTextElements:@[para]];
}

@end
