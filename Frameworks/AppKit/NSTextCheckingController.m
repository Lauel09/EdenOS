/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextCheckingController implementation. */
#import "NSTextCheckingController.h"

@implementation NSTextCheckingController {
    id _client;
    NSInteger _spellCheckerDocumentTag;
}

- (instancetype)initWithClient:(id)client {
    self = [super init];
    if (self != nil) {
        _client = client;
        static NSInteger nextTag = 1;
        @synchronized([NSTextCheckingController class]) {
            _spellCheckerDocumentTag = nextTag++;
        }
    }
    return self;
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

- (void)didChangeTextInRange:(NSRange)range {
    (void)range;
}

- (void)didChangeText {
}

- (void)didChangeSelectedRange {
}

- (void)invalidate {
}

@end
