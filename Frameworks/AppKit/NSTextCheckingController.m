/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextCheckingController implementation. */
#import "NSTextCheckingController.h"
#import <AppKit/NSSpellChecker.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSTextStorage.h>

@interface NSObject (EdenTextCheckingClient)
- (NSString *)string;
- (id)textStorage;
- (NSAttributedString *)attributedString;
- (void)removeAnnotation:(id)annotation range:(NSRange)range;
- (void)setAnnotations:(NSDictionary *)annotations range:(NSRange)range;
- (NSAttributedString *)annotatedSubstringForProposedRange:(NSRange)range actualRange:(NSRangePointer)actualRange;
- (void)addAnnotations:(NSDictionary *)annotations range:(NSRange)range;
- (NSRange)selectedRange;
@end

static BOOL EdenCheckingIsWordCharacter(unichar c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
           (c >= 'a' && c <= 'z') || c == '\'' || c == '_' || c >= 0x80;
}

@implementation NSTextCheckingController {
    id _client;
    NSInteger _spellCheckerDocumentTag;
    NSMutableArray *_pendingRanges;
    NSRange _lastSelectedRange;
    BOOL _hasSelectedRange;
    BOOL _invalidated;
}

- (instancetype)initWithClient:(id)client {
    self = [super init];
    if (self != nil) {
        _client = client;
        _pendingRanges = [[NSMutableArray alloc] init];
        static NSInteger nextTag = 1;
        @synchronized([NSTextCheckingController class]) {
            _spellCheckerDocumentTag = nextTag++;
        }
    }
    return self;
}

- (void)dealloc {
    [_pendingRanges release];
    [super dealloc];
}

- (id)client {
    return _client;
}

- (NSInteger)spellCheckerDocumentTag {
    return _spellCheckerDocumentTag;
}

- (void)setSpellCheckerDocumentTag:(NSInteger)spellCheckerDocumentTag {
    _spellCheckerDocumentTag = spellCheckerDocumentTag;
}

- (NSArray<NSString *> *)validAnnotations {
    return @[
        @"NSAccessibilitySpellingState",
        @"NSCompletionString",
        @"NSDataDetection",
        @"NSDominantLanguageAttributeName",
        @"NSDominantScriptAttributeName",
        @"NSEmojiCheckingAttributeName",
        @"NSGrammarCorrections",
        @"NSGrammarLeftOffset",
        @"NSGrammarRightOffset",
        @"NSGrammarUserDescription",
        @"NSGrammarConfidenceScore",
        @"NSGrammarIssueType",
        @"NSGrammarTargetPair",
        @"NSIgnoringSubstitution",
        @"NSLanguageMapAttributeName",
        @"NSLink",
        @"NSOrthography",
        @"NSPostEditingCorrection",
        @"NSReplacedString",
        @"NSSpellingState",
        @"NSTemporaryTextCorrection",
        @"NSTextAlternatives",
        @"NSTextChecked",
        @"NSTextCompleted",
        @"NSTextCompletion",
        @"NSTextCorrection",
        @"NSTextEdited",
        @"NSTextReplacementAttributeName",
        @"NSTextReverted",
    ];
}

- (NSString *)_edenClientString {
    if (_client == nil)
        return nil;
    if ([_client respondsToSelector:@selector(string)])
        return [_client performSelector:@selector(string)];
    if ([_client respondsToSelector:@selector(textStorage)]) {
        id storage = [_client performSelector:@selector(textStorage)];
        if ([storage respondsToSelector:@selector(string)])
            return [storage performSelector:@selector(string)];
    }
    if ([_client respondsToSelector:@selector(attributedString)]) {
        NSAttributedString *attributed = [_client performSelector:@selector(attributedString)];
        return [attributed string];
    }
    return nil;
}

- (NSRange)_edenClampedRange:(NSRange)range length:(NSUInteger)length {
    if (range.location == NSNotFound)
        return NSMakeRange(0, length);
    NSUInteger location = range.location;
    if (location > length)
        location = length;
    NSUInteger maxLength = length - location;
    NSUInteger rangeLength = range.length;
    if (rangeLength > maxLength)
        rangeLength = maxLength;
    return NSMakeRange(location, rangeLength);
}

- (NSRange)_edenExpandedRangeForRange:(NSRange)range string:(NSString *)string {
    NSUInteger length = string.length;
    if (length == 0)
        return NSMakeRange(0, 0);
    if (range.length > 0)
        return [self _edenClampedRange:range length:length];
    NSUInteger location = range.location;
    if (location == NSNotFound || location > length)
        location = length;
    NSUInteger start = location;
    NSUInteger end = location;
    NSUInteger steps = 0;
    while (start > 0 && steps < 128) {
        unichar c = [string characterAtIndex:start - 1];
        if (!EdenCheckingIsWordCharacter(c))
            break;
        start--;
        steps++;
    }
    steps = 0;
    while (end < length && steps < 128) {
        unichar c = [string characterAtIndex:end];
        if (!EdenCheckingIsWordCharacter(c))
            break;
        end++;
        steps++;
    }
    if (start == end) {
        if (end < length)
            end++;
        else if (start > 0)
            start--;
    }
    return NSMakeRange(start, end - start);
}

- (void)_edenRemoveAnnotationsInRange:(NSRange)range {
    if (_client == nil || range.length == 0)
        return;
    if ([_client respondsToSelector:@selector(removeAnnotation:range:)])
        [_client removeAnnotation:NSSpellingStateAttributeName range:range];
    else if ([_client respondsToSelector:@selector(setAnnotations:range:)])
        [_client setAnnotations:[NSDictionary dictionary] range:range];
}

- (void)_edenCheckRange:(NSRange)range {
    if (_invalidated || _client == nil)
        return;
    NSRange actual = [self _edenClampedRange:range length:NSUIntegerMax];
    NSAttributedString *substring = nil;
    if ([_client respondsToSelector:@selector(annotatedSubstringForProposedRange:actualRange:)]) {
        NSRange adjusted = range;
        substring = [_client annotatedSubstringForProposedRange:range actualRange:&adjusted];
        actual = adjusted;
    }
    if (substring == nil) {
        NSString *full = [self _edenClientString];
        if (full == nil)
            return;
        actual = [self _edenClampedRange:range length:full.length];
        actual = [self _edenExpandedRangeForRange:actual string:full];
        if (actual.length > 0)
            substring = [[[NSAttributedString alloc] initWithString:
                [full substringWithRange:actual]] autorelease];
        else
            substring = [[[NSAttributedString alloc] initWithString:@""] autorelease];
    }
    if (actual.length == 0)
        return;
    [self _edenRemoveAnnotationsInRange:actual];
    NSString *checked = [substring string];
    if (checked.length == 0)
        return;
    NSSpellChecker *checker = [NSSpellChecker sharedSpellChecker];
    NSArray *results = [checker checkString:checked
                                     range:NSMakeRange(0, checked.length)
                                     types:NSTextCheckingTypeSpelling
                                   options:nil
                        inSpellDocumentWithTag:_spellCheckerDocumentTag
                               orthography:NULL
                                 wordCount:NULL];
    for (id result in results) {
        if (![result respondsToSelector:@selector(range)])
            continue;
        NSRange resultRange = [result range];
        if (resultRange.location == NSNotFound || resultRange.length == 0)
            continue;
        if (resultRange.location >= checked.length)
            continue;
        if (NSMaxRange(resultRange) > checked.length)
            resultRange.length = checked.length - resultRange.location;
        NSRange documentRange = NSMakeRange(actual.location + resultRange.location, resultRange.length);
        if ([_client respondsToSelector:@selector(addAnnotations:range:)]) {
            NSDictionary *annotation =
                [NSDictionary dictionaryWithObject:@"1" forKey:NSSpellingStateAttributeName];
            [_client addAnnotations:annotation range:documentRange];
        }
    }
}

- (void)_edenAddPendingRange:(NSRange)range {
    if (range.length == 0 && range.location == 0) {
        NSString *string = [self _edenClientString];
        if (string.length == 0)
            return;
    }
    NSMutableArray *merged = [NSMutableArray array];
    NSUInteger newStart = range.location;
    NSUInteger newEnd = NSMaxRange(range);
    for (NSValue *value in _pendingRanges) {
        NSRange existing = [value rangeValue];
        NSUInteger existingStart = existing.location;
        NSUInteger existingEnd = NSMaxRange(existing);
        if (existingEnd + 1 >= newStart && newStart + 1 >= existingStart) {
            if (existingStart < newStart)
                newStart = existingStart;
            if (existingEnd > newEnd)
                newEnd = existingEnd;
        } else {
            [merged addObject:value];
        }
    }
    [merged addObject:[NSValue valueWithRange:NSMakeRange(newStart, newEnd - newStart)]];
    [_pendingRanges setArray:merged];
}

- (void)_edenRunPendingChecks {
    if (_invalidated || _pendingRanges.count == 0)
        return;
    NSArray *ranges = [[_pendingRanges copy] autorelease];
    [_pendingRanges removeAllObjects];
    for (NSValue *value in ranges) {
        NSRange range = [value rangeValue];
        NSString *string = [self _edenClientString];
        if (string != nil)
            range = [self _edenExpandedRangeForRange:range string:string];
        [self _edenCheckRange:range];
    }
}

- (void)didChangeTextInRange:(NSRange)range {
    if (_invalidated || _client == nil)
        return;
    NSString *string = [self _edenClientString];
    NSRange expanded = range;
    if (string != nil)
        expanded = [self _edenExpandedRangeForRange:range string:string];
    [self _edenRemoveAnnotationsInRange:expanded];
    [self _edenAddPendingRange:expanded];
    [self _edenRunPendingChecks];
}

- (void)didChangeText {
    if (_invalidated || _client == nil)
        return;
    NSString *string = [self _edenClientString];
    NSUInteger length = string != nil ? string.length : 0;
    if (length == 0) {
        [_pendingRanges removeAllObjects];
        return;
    }
    NSRange range = NSMakeRange(0, length);
    [self _edenRemoveAnnotationsInRange:range];
    [self _edenAddPendingRange:range];
    [self _edenRunPendingChecks];
}

- (void)didChangeSelectedRange {
    if (_invalidated || _client == nil)
        return;
    if ([_client respondsToSelector:@selector(selectedRange)]) {
        _lastSelectedRange = [_client selectedRange];
        _hasSelectedRange = YES;
    } else {
        _lastSelectedRange = NSMakeRange(0, 0);
        _hasSelectedRange = NO;
    }
}

- (void)invalidate {
    if (_invalidated)
        return;
    NSString *string = [self _edenClientString];
    if (string != nil && string.length > 0)
        [self _edenRemoveAnnotationsInRange:NSMakeRange(0, string.length)];
    _invalidated = YES;
    [_pendingRanges removeAllObjects];
    _client = nil;
}

@end
