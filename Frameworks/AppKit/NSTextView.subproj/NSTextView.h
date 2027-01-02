/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

/*****************************************************************************************
 * Note to programmers modifying or subclassing NSTextView:                              *
 *                                                                                       *
 * NSTextView uses undo coalescing to join adjacent keystrokes into one undo operation.  *
 * So you need to call breakUndoCoalescing before registering any other undo operations. *
 *****************************************************************************************/

#import <AppKit/NSText.h>
#import <AppKit/NSAppKitModernAdditions.h>
#import <AppKit/NSTextInput.h>
#import <AppKit/NSDragging.h>
#import <AppKit/NSParagraphStyle.h>
#import <Foundation/NSTextCheckingResult.h>

@class NSTextStorage, NSLayoutManager, NSTextContainer, NSUndoManager;
@class NSRulerView, NSRulerMarker;

typedef NS_ENUM(NSUInteger, NSSelectionGranularity) {
    NSSelectByCharacter,
    NSSelectByWord,
    NSSelectByParagraph
};

typedef NS_ENUM(NSUInteger, NSSelectionAffinity) {
    NSSelectionAffinityUpstream,
    NSSelectionAffinityDownstream,
};

typedef NS_ENUM(NSUInteger, NSFindPanelAction) {
    NSFindPanelActionShowFindPanel = 1,
    NSFindPanelActionNext,
    NSFindPanelActionPrevious,
    NSFindPanelActionReplaceAll,
    NSFindPanelActionReplace,
    NSFindPanelActionReplaceAndFind,
    NSFindPanelActionSetFindString,
    NSFindPanelActionReplaceAllInSelection,
    NSFindPanelActionSelectAll,
    NSFindPanelActionSelectAllInSelection
};

APPKIT_EXPORT NSString *const NSTextViewDidChangeSelectionNotification;
APPKIT_EXPORT NSString *const NSOldSelectedCharacterRange;

@class NSUndoTyping;

@interface NSTextView : NSText <NSTextInput> {
    NSTextStorage *_textStorage;
    NSTextContainer *_textContainer;
    NSSize _textContainerInset;
    BOOL _ownsTextStorage;
    NSDictionary *_typingAttributes;

    id _delegate;
    BOOL _isEditable;
    BOOL _isSelectable;
    BOOL _isRichText;
    NSColor *_backgroundColor;
    BOOL _drawsBackground;
    NSFont *_font;
    NSColor *_textColor;
    NSTextAlignment _textAlignment;

    NSColor *_insertionPointColor;
    NSRect _insertionPointRect;
    BOOL _insertionPointOn;
    NSTimer *_insertionPointTimer;

    BOOL _isFieldEditor;
    NSSize _maxSize;
    NSSize _minSize;
    BOOL _isHorizontallyResizable;
    BOOL _isVerticallyResizable;
    BOOL _usesRuler;
    BOOL _rulerVisible;
    BOOL _usesFontPanel;
    BOOL _importsGraphics;
    BOOL _allowsUndo;

    NSMutableArray *_selectedRanges;
    NSArray *_initialRanges; // selected ranges at the start of a selection change
    NSSelectionAffinity _selectionAffinity;
    NSSelectionGranularity _selectionGranularity;
    NSDictionary *_selectedTextAttributes;
    NSParagraphStyle *_defaultParagraphStyle;

    BOOL _didSendTextDidEndNotification;
    unsigned _selectionOrigin; // for keyboard selection sanity.
    id _killBuffer; // NSString for Emacs-style, NSMutableString for additive
    BOOL _killBufferIsAdditive; // .. additive == pine/pico style, but possible memory hog

    NSRange _rangeForUserCompletion; // range of original user completion text.
    NSString *_userCompletionHint; // original "hint" text which started completion
    NSArray *_userCompletions; // current list of completions. shouldn't change while modal
    NSInteger _userCompletionSelectedItem; // index within completion array

    NSUndoManager *_fieldEditorUndoManager;
    BOOL _processingKeyEvent;
    BOOL _firstResponderButNotEditingYet;

    NSInteger _spellCheckerDocumentTag;
    BOOL _isContinuousSpellCheckingEnabled;
    BOOL _isAutomaticSpellingCorrectionEnabled;
    NSTextCheckingTypes _enabledTextCheckingTypes;

    NSUndoTyping *_undoTyping;

    NSWritingToolsBehavior _writingToolsBehavior;
    NSWritingToolsResultOptions _allowedWritingToolsResultOptions;
    NSDictionary *_linkTextAttributes;
    BOOL _smartInsertDeleteEnabled;
    BOOL _automaticQuoteSubstitutionEnabled;
    BOOL _automaticDashSubstitutionEnabled;
    BOOL _automaticLinkDetectionEnabled;
    BOOL _automaticDataDetectionEnabled;
    BOOL _automaticTextReplacementEnabled;
    BOOL _automaticPeriodSubstitutionEnabled;
    BOOL _grammarCheckingEnabled;
    BOOL _usesFindBar;
    BOOL _incrementalSearchingEnabled;
    NSTextLayoutOrientation _layoutOrientation;
    id _textFinder;
    NSWritingDirection _baseWritingDirection;
    NSRange _markedRange;
    NSRange _selectedRangeForMarkedText;
    NSLayoutManager *_tk2BridgeLayoutManager;
    NSTextContainer *_tk2BridgeContainer;
}

- (id)initWithFrame:(NSRect)frame textContainer:(NSTextContainer *)container;

- (id)initWithFrame:(NSRect)frame;

- (NSTextContainer *)textContainer;

- (NSSize)textContainerInset;
- (NSPoint)textContainerOrigin;

- (NSLayoutManager *)layoutManager;
- (NSTextStorage *)textStorage;

- (void)insertText:(id)string;

- (BOOL)usesRuler;
- (BOOL)isRulerVisible;
- (BOOL)allowsUndo;
- (NSColor *)insertionPointColor;
- (NSDictionary *)typingAttributes;
- (NSDictionary *)selectedTextAttributes;
- (NSArray *)selectedRanges;
- (NSParagraphStyle *)defaultParagraphStyle;

@property (getter=isWritingToolsActive, readonly) BOOL writingToolsActive;
@property NSWritingToolsBehavior writingToolsBehavior;
@property NSWritingToolsResultOptions allowedWritingToolsResultOptions;
@property (copy) NSDictionary *linkTextAttributes;
@property BOOL smartInsertDeleteEnabled;
@property (getter=isAutomaticQuoteSubstitutionEnabled) BOOL automaticQuoteSubstitutionEnabled;
@property (getter=isAutomaticDashSubstitutionEnabled) BOOL automaticDashSubstitutionEnabled;
@property (getter=isAutomaticTextReplacementEnabled) BOOL automaticTextReplacementEnabled;
@property (getter=isAutomaticPeriodSubstitutionEnabled) BOOL automaticPeriodSubstitutionEnabled;
@property (getter=isGrammarCheckingEnabled) BOOL grammarCheckingEnabled;
@property BOOL usesFindBar;
@property (copy) NSString *defaultParagraphStyleName;
@property (readonly) NSSelectionAffinity selectionAffinity;
@property (readonly) NSSelectionGranularity selectionGranularity;
@property (readonly) NSTextLayoutOrientation layoutOrientation;
@property (retain) id textFinder;
- (void)setNeedsDisplayInRect:(NSRect)rect avoidAdditionalLayout:(BOOL)flag;
- (void)changeLayoutOrientation:(id)sender;
- (void)setLayoutOrientation:(NSTextLayoutOrientation)orientation;
- (NSUInteger)characterIndexForInsertionAtPoint:(NSPoint)point;
- (NSArray *)rangesForUserTextChange;
- (BOOL)shouldChangeTextInRanges:(NSArray *)ranges replacementStrings:(NSArray *)strings;
- (void)setBaseWritingDirection:(NSWritingDirection)direction range:(NSRange)range;
- (void)insertText:(id)string replacementRange:(NSRange)replacementRange;
- (void)setMarkedText:(id)string selectedRange:(NSRange)selectedRange replacementRange:(NSRange)replacementRange;
- (void)unmarkText;
- (BOOL)hasMarkedText;
- (NSRange)markedRange;
- (NSAttributedString *)attributedSubstringForProposedRange:(NSRange)range actualRange:(NSRangePointer)actualRange;
- (NSArray *)validAttributesForMarkedText;
- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(NSRangePointer)actualRange;
- (CGFloat)fractionOfDistanceThroughGlyphForPoint:(NSPoint)point;
- (CGFloat)baselineDeltaForCharacterAtIndex:(NSUInteger)index;
- (NSInteger)windowLevel;
- (BOOL)drawsVerticallyForCharacterAtIndex:(NSUInteger)index;
- (NSRect)unionRectInVisibleSelectedRange;
- (NSAttributedString *)attributedString;
- (NSString *)smartInsertBeforeStringForString:(NSString *)string replacingRange:(NSRange)range;
- (id)textLayoutManager;
- (id)textContentStorage;
+ (NSScrollView *)scrollableTextView;
+ (NSScrollView *)scrollablePlainDocumentContentTextView;
- (void)updateTextTouchBarItems;

- (void)setTextContainer:(NSTextContainer *)container;
- (void)setTextContainerInset:(NSSize)size;

- (void)setUsesRuler:(BOOL)flag;
- (void)setRulerVisible:(BOOL)flag;
- (void)setAllowsUndo:(BOOL)flag;
- (void)setInsertionPointColor:(NSColor *)color;
- (void)setTypingAttributes:(NSDictionary *)attributes;
- (void)setSelectedTextAttributes:(NSDictionary *)attributes;
- (void)setDefaultParagraphStyle:(NSParagraphStyle *)paragraphStyle;

- (NSRange)selectionRangeForProposedRange:(NSRange)range granularity:(NSSelectionGranularity)granularity;

- (void)setSelectedRange:(NSRange)range affinity:(NSSelectionAffinity)affinity stillSelecting:(BOOL)stillSelecting;
- (void)setSelectedRanges:(NSArray *)ranges affinity:(NSSelectionAffinity)affinity stillSelecting:(BOOL)stillSelecting;

- (void)setSelectedRanges:(NSArray *)value;

- (NSRange)rangeForUserCompletion;
- (NSArray *)completionsForPartialWordRange:(NSRange)range indexOfSelectedItem:(NSInteger *)index;
- (void)insertCompletion:(NSString *)string forPartialWordRange:(NSRange)range movement:(NSInteger)movement isFinal:(BOOL)isFinal;

- (NSArray *)writablePasteboardTypes;
- (BOOL)writeSelectionToPasteboard:(NSPasteboard *)pasteboard type:(NSString *)type;
- (BOOL)writeSelectionToPasteboard:(NSPasteboard *)pasteboard types:(NSArray *)types;

- (NSRange)rangeForUserTextChange;
- (NSRange)rangeForUserCharacterAttributeChange;
- (NSRange)rangeForUserParagraphAttributeChange;

- (BOOL)shouldChangeTextInRange:(NSRange)changeInRange replacementString:(NSString *)replacementString;
- (void)didChangeText;

- (BOOL)shouldDrawInsertionPoint;
- (void)drawInsertionPointInRect:(NSRect)rect color:(NSColor *)color turnedOn:(BOOL)turnedOn;
- (void)updateInsertionPointStateAndRestartTimer:(BOOL)restart;

- (void)updateRuler;

- (void)alignJustified:sender;

- (void)cut:sender;
- (void)copy:sender;
- (void)paste:sender;
- (void)selectAll:sender;

- (void)moveLeft:sender;
- (void)moveRight:sender;
- (void)moveForward:sender;
- (void)moveBackward:sender;
- (void)moveToBeginningOfLine:sender;
- (void)moveToEndOfLine:sender;

- (void)deleteForward:sender;
- (void)deleteBackward:sender;

- (void)pageUp:sender;
- (void)pageDown:sender;

- (NSDragOperation)dragOperationForDraggingInfo:(id<NSDraggingInfo>)info type:(NSString *)type;
- (void)cleanUpAfterDragOperation;

- (void)_setFieldEditorUndoManager:(NSUndoManager *)undoManager;
- (void)breakUndoCoalescing;

- (NSInteger)spellCheckerDocumentTag;

- (BOOL)isContinuousSpellCheckingEnabled;
- (void)setContinuousSpellCheckingEnabled:(BOOL)value;
- (void)toggleContinuousSpellChecking:sender;

- (BOOL)isAutomaticSpellingCorrectionEnabled;
- (void)setAutomaticSpellingCorrectionEnabled:(BOOL)value;
- (void)toggleAutomaticSpellingCorrection:sender;

- (BOOL)isAutomaticLinkDetectionEnabled;
- (void)setAutomaticLinkDetectionEnabled:(BOOL)flag;
- (BOOL)isAutomaticDataDetectionEnabled;
- (void)setAutomaticDataDetectionEnabled:(BOOL)flag;

- (NSTextCheckingTypes)enabledTextCheckingTypes;
- (void)setEnabledTextCheckingTypes:(NSTextCheckingTypes)checkingTypes;

- (void)setSpellingState:(NSInteger)value range:(NSRange)characterRange;

@end

@interface NSObject (NSTextView_undoManager)
- (NSUndoManager *)undoManagerForTextView:(NSTextView *)textView;
@end

@interface NSObject (NSTextView_delegate)

- (BOOL)textView:(NSTextView *)textView doCommandBySelector:(SEL)selector;
- (NSArray *)textView:(NSTextView *)textView completions:(NSArray *)words forPartialWordRange:(NSRange)range indexOfSelectedItem:(NSInteger *)index;

- (void)textViewDidChangeSelection:(NSNotification *)note;

- (NSRange)textView:(NSTextView *)textView willChangeSelectionFromCharacterRange:(NSRange)oldSelectedCharRange toCharacterRange:(NSRange)newSelectedCharRange;
- (NSArray *)textView:(NSTextView *)textView willChangeSelectionFromCharacterRanges:(NSArray *)oldSelectedCharRanges toCharacterRanges:(NSArray *)newSelectedCharRanges;

- (BOOL)textView:(NSTextView *)textView
    shouldChangeTextInRange:(NSRange)affectedCharRange
          replacementString:(NSString *)replacementString;

@end
