# AppKit — API manifest (Objective-C headers)



Counts: category: 270, class: 316, protocol: 146; total members: 7606


## category CIColor (NSAppKitAdditions)

```objc
@interface CIColor (NSAppKitAdditions)
```
- Declared in: `NSColor.h`

- `- (nullable instancetype)initWithColor:(NSColor *)color;`

## category CIImage (NSAppKitAdditions)

```objc
@interface CIImage (NSAppKitAdditions)
```
- Declared in: `NSCIImageRep.h`

- `- (nullable instancetype)initWithBitmapImageRep:(NSBitmapImageRep *)bitmapImageRep;`
- `- (void)drawInRect:(NSRect)rect fromRect:(NSRect)fromRect operation:(NSCompositingOperation)op fraction:(CGFloat)delta;`
- `- (void)drawAtPoint:(NSPoint)point fromRect:(NSRect)fromRect operation:(NSCompositingOperation)op fraction:(CGFloat)delta;`

## category NSATSTypesetter (NSGlyphStorageInterface)

```objc
@interface NSATSTypesetter (NSGlyphStorageInterface)
```
- Declared in: `NSATSTypesetter.h`

- `- (NSUInteger)getGlyphsInRange:(NSRange)glyphsRange glyphs:(null_unspecified NSGlyph *)glyphBuffer characterIndexes:(null_unspecified NSUInteger *)charIndexBuffer glyphInscriptions:(null_unspecified NSGlyphInscription *)inscribeBuffer elasticBits:(null_unspecified BOOL *)elasticBuffer API_DEPRECATED("", macos(10.3,10.13));`

## category NSATSTypesetter (NSLayoutPhaseInterface)

```objc
@interface NSATSTypesetter (NSLayoutPhaseInterface)
```
- Declared in: `NSATSTypesetter.h`

- `- (void)willSetLineFragmentRect:(NSRect *)lineRect forGlyphRange:(NSRange)glyphRange usedRect:(NSRect *)usedRect baselineOffset:(CGFloat *)baselineOffset;`
- `- (BOOL)shouldBreakLineByWordBeforeCharacterAtIndex:(NSUInteger)charIndex;`
- `- (BOOL)shouldBreakLineByHyphenatingBeforeCharacterAtIndex:(NSUInteger)charIndex;`
- `- (float)hyphenationFactorForGlyphAtIndex:(NSUInteger)glyphIndex;`
- `- (UTF32Char)hyphenCharacterForGlyphAtIndex:(NSUInteger)glyphIndex;`
- `- (NSRect)boundingBoxForControlGlyphAtIndex:(NSUInteger)glyphIndex forTextContainer:(NSTextContainer *)textContainer proposedLineFragment:(NSRect)proposedRect glyphPosition:(NSPoint)glyphPosition characterIndex:(NSUInteger)charIndex;`

## category NSATSTypesetter (NSPantherCompatibility)

```objc
@interface NSATSTypesetter (NSPantherCompatibility)
```
- Declared in: `NSATSTypesetter.h`

- `- (NSRect)lineFragmentRectForProposedRect:(NSRect)proposedRect remainingRect:(null_unspecified NSRectPointer)remainingRect API_DEPRECATED("", macos(10.3,10.4));`

## category NSATSTypesetter (NSPrimitiveInterface)

```objc
@interface NSATSTypesetter (NSPrimitiveInterface)
```
- Declared in: `NSATSTypesetter.h`

- `- (NSFont *)substituteFontForFont:(NSFont *)originalFont;`
- `- (nullable NSTextTab *)textTabForGlyphLocation:(CGFloat)glyphLocation writingDirection:(NSWritingDirection)direction maxLocation:(CGFloat)maxLocation;`
- `- (void)setParagraphGlyphRange:(NSRange)paragraphRange separatorGlyphRange:(NSRange)paragraphSeparatorRange;`
- `- (NSUInteger)layoutParagraphAtPoint:(NSPoint *)lineFragmentOrigin;`
- `- (CGFloat)lineSpacingAfterGlyphAtIndex:(NSUInteger)glyphIndex withProposedLineFragmentRect:(NSRect)rect;`
- `- (CGFloat)paragraphSpacingBeforeGlyphAtIndex:(NSUInteger)glyphIndex withProposedLineFragmentRect:(NSRect)rect;`
- `- (CGFloat)paragraphSpacingAfterGlyphAtIndex:(NSUInteger)glyphIndex withProposedLineFragmentRect:(NSRect)rect;`
- `- (void)setHardInvalidation:(BOOL)flag forGlyphRange:(NSRange)glyphRange;`
- `- (void)getLineFragmentRect:(NSRect *)lineFragmentRect usedRect:(NSRect *)lineFragmentUsedRect forParagraphSeparatorGlyphRange:(NSRange)paragraphSeparatorGlyphRange atProposedOrigin:(NSPoint)lineOrigin;`
- `@property BOOL usesFontLeading;`
- `@property NSTypesetterBehavior typesetterBehavior;`
- `@property float hyphenationFactor;`
- `@property CGFloat lineFragmentPadding;`
- `@property BOOL bidiProcessingEnabled;`
- `@property (nullable, assign) NSAttributedString *attributedString;`
- `@property (readonly) NSRange paragraphGlyphRange;`
- `@property (readonly) NSRange paragraphSeparatorGlyphRange;`
- `@property (nullable, readonly, assign) NSLayoutManager *layoutManager;`
- `@property (nullable, readonly, assign) NSTextContainer *currentTextContainer;`

## category NSAffineTransform (NSAppKitAdditions)

```objc
@interface NSAffineTransform (NSAppKitAdditions)
```
- Declared in: `NSAffineTransform.h`

- `- (NSBezierPath *)transformBezierPath:(NSBezierPath *)path;`
- `- (void)set;`
- `- (void)concat;`

## category NSAlert (NSAlertDeprecated)

```objc
@interface NSAlert (NSAlertDeprecated)
```
- Declared in: `NSAlert.h`

- `+ (NSAlert *)alertWithMessageText:(nullable NSString *)message defaultButton:(nullable NSString *)defaultButton alternateButton:(nullable NSString *)alternateButton otherButton:(nullable NSString *)otherButton informativeTextWithFormat:(NSString *)format, ... NS_FORMAT_FUNCTION(5,6) API_DEPRECATED("Use -init instead", macos(10.3,10.10));`
- `- (void)beginSheetModalForWindow:(NSWindow *)window modalDelegate:(nullable id)delegate didEndSelector:(nullable SEL)didEndSelector contextInfo:(nullable void *)contextInfo API_DEPRECATED("Use -beginSheetModalForWindow:completionHandler: instead", macos(10.3,10.10));`

## category NSAppleScript (NSExtensions)

```objc
@interface NSAppleScript(NSExtensions)
```
- Declared in: `NSAppleScriptExtensions.h`

- `@property (nullable, readonly, strong) NSAttributedString *richTextSource;`

## category NSApplication (NSAppearanceCustomization)

```objc
@interface NSApplication (NSAppearanceCustomization) <NSAppearanceCustomization>
```
- Declared in: `NSApplication.h`

- `@property (nullable, strong) NSAppearance *appearance API_AVAILABLE(macos(10.14));`
- `@property (readonly, strong) NSAppearance *effectiveAppearance API_AVAILABLE(macos(10.14));`

## category NSApplication (NSApplicationHelpExtension)

```objc
@interface NSApplication(NSApplicationHelpExtension)
```
- Declared in: `NSHelpManager.h`

- `- (void)activateContextHelpMode:(nullable id)sender;`
- `- (void)showHelp:(nullable id)sender;`

## category NSApplication (NSApplicationLayoutDirection)

```objc
@interface NSApplication (NSApplicationLayoutDirection)
```
- Declared in: `NSApplication.h`

- `@property (readonly) NSUserInterfaceLayoutDirection userInterfaceLayoutDirection API_AVAILABLE(macos(10.6));`

## category NSApplication (NSColorPanel)

```objc
@interface NSApplication(NSColorPanel)
```
- Declared in: `NSColorPanel.h`

- `- (void)orderFrontColorPanel:(nullable id)sender;`

## category NSApplication (NSDeprecated)

```objc
@interface NSApplication (NSDeprecated)
```
- Declared in: `NSApplication.h`

- `- (NSInteger)runModalForWindow:(null_unspecified NSWindow *)window relativeToWindow:(null_unspecified NSWindow *)docWindow API_DEPRECATED("Use -[NSWindow beginSheet:completionHandler:] instead", macos(10.0,10.0));`
- `- (NSModalSession)beginModalSessionForWindow:(null_unspecified NSWindow *)window relativeToWindow:(null_unspecified NSWindow *)docWindow NS_RETURNS_INNER_POINTER API_DEPRECATED("Use -[NSWindow beginSheet:completionHandler:] instead", macos(10.0,10.0));`
- `- (void)application:(null_unspecified NSApplication *)sender printFiles:(null_unspecified NSArray<NSString *> *)filenames API_DEPRECATED("", macos(10.3,10.4));`
- `- (void)beginSheet:(NSWindow *)sheet modalForWindow:(NSWindow *)docWindow modalDelegate:(nullable id)modalDelegate didEndSelector:(nullable SEL)didEndSelector contextInfo:(null_unspecified void *)contextInfo API_DEPRECATED("Use -[NSWindow beginSheet:completionHandler:] instead", macos(10.0,10.10));`
- `- (void)endSheet:(NSWindow *)sheet API_DEPRECATED("Use -[NSWindow endSheet:] instead", macos(10.0,10.10));`
- `- (void)endSheet:(NSWindow *)sheet returnCode:(NSInteger)returnCode API_DEPRECATED("Use -[NSWindow endSheet:returnCode:] instead", macos(10.0,10.10));`
- `- (nullable NSWindow *)makeWindowsPerform:(SEL)selector inOrder:(BOOL)inOrder API_DEPRECATED("Use -enumerateWindowsWithOptions:usingBlock: instead", macos(10.0,10.14));`
- `@property (nullable, readonly, strong) NSGraphicsContext *context API_DEPRECATED("This method always returns nil. If you need access to the current drawing context, use [NSGraphicsContext currentContext] inside of a draw operation.", macos(10.0,10.12));`

## category NSApplication (NSEvent)

```objc
@interface NSApplication(NSEvent)
```
- Declared in: `NSApplication.h`

- `- (void)sendEvent:(NSEvent *)event;`
- `- (void)postEvent:(NSEvent *)event atStart:(BOOL)atStart;`
- `- (nullable NSEvent *)nextEventMatchingMask:(NSEventMask)mask untilDate:(nullable NSDate *)expiration inMode:(NSRunLoopMode)mode dequeue:(BOOL)deqFlag;`
- `- (void)discardEventsMatchingMask:(NSEventMask)mask beforeEvent:(nullable NSEvent *)lastEvent;`
- `@property (nullable, readonly, strong) NSEvent *currentEvent;`

## category NSApplication (NSFullKeyboardAccess)

```objc
@interface NSApplication(NSFullKeyboardAccess)
```
- Declared in: `NSApplication.h`

- `@property (getter=isFullKeyboardAccessEnabled, readonly) BOOL fullKeyboardAccessEnabled API_AVAILABLE(macos(10.6));`

## category NSApplication (NSPageLayoutPanel)

```objc
@interface NSApplication(NSPageLayoutPanel)
```
- Declared in: `NSPageLayout.h`

- `- (void)runPageLayout:(nullable id)sender;`

## category NSApplication (NSRemoteNotifications)

```objc
@interface NSApplication (NSRemoteNotifications)
```
- Declared in: `NSApplication.h`

- `- (void)registerForRemoteNotifications API_AVAILABLE(macos(10.14));`
- `- (void)unregisterForRemoteNotifications API_AVAILABLE(macos(10.7));`
- `- (void)registerForRemoteNotificationTypes:(NSRemoteNotificationType)types API_AVAILABLE(macos(10.7));`
- `@property(readonly, getter=isRegisteredForRemoteNotifications) BOOL registeredForRemoteNotifications API_AVAILABLE(macos(10.14));`
- `@property (readonly) NSRemoteNotificationType enabledRemoteNotificationTypes API_AVAILABLE(macos(10.7));`

## category NSApplication (NSResponder)

```objc
@interface NSApplication(NSResponder)
```
- Declared in: `NSApplication.h`

- `- (BOOL)sendAction:(SEL)action to:(nullable id)target from:(nullable id)sender;`
- `- (nullable id)targetForAction:(SEL)action;`
- `- (nullable id)targetForAction:(SEL)action to:(nullable id)target from:(nullable id)sender;`
- `- (BOOL)tryToPerform:(SEL)action with:(nullable id)object;`
- `- (nullable id)validRequestorForSendType:(nullable NSPasteboardType)sendType returnType:(nullable NSPasteboardType)returnType;`

## category NSApplication (NSRestorableStateExtension)

```objc
@interface NSApplication (NSRestorableStateExtension)
```
- Declared in: `NSWindowRestoration.h`

- `- (void)extendStateRestoration API_AVAILABLE(macos(10.7));`
- `- (void)completeStateRestoration API_AVAILABLE(macos(10.7));`

## category NSApplication (NSRestorableUserInterface)

```objc
@interface NSApplication (NSRestorableUserInterface)
```
- Declared in: `NSApplication.h`

- `- (void)disableRelaunchOnLogin API_AVAILABLE(macos(10.7));`
- `- (void)enableRelaunchOnLogin API_AVAILABLE(macos(10.7));`

## category NSApplication (NSScripting)

```objc
@interface NSApplication(NSScripting)
```
- Declared in: `NSApplicationScripting.h`

- `@property (readonly, copy) NSArray<NSDocument *> *orderedDocuments;`
- `@property (readonly, copy) NSArray<NSWindow *> *orderedWindows;`

## category NSApplication (NSServicesHandling)

```objc
@interface NSApplication(NSServicesHandling)
```
- Declared in: `NSApplication.h`

- `@property (nullable, strong) id servicesProvider;`

## category NSApplication (NSServicesMenu)

```objc
@interface NSApplication(NSServicesMenu)
```
- Declared in: `NSApplication.h`

- `- (void)registerServicesMenuSendTypes:(NSArray<NSPasteboardType> *)sendTypes returnTypes:(NSArray<NSPasteboardType> *)returnTypes;`
- `@property (nullable, strong) NSMenu *servicesMenu;`

## category NSApplication (NSStandardAboutPanel)

```objc
@interface NSApplication(NSStandardAboutPanel)
```
- Declared in: `NSApplication.h`

- `- (void)orderFrontStandardAboutPanel:(nullable id)sender;`
- `- (void)orderFrontStandardAboutPanelWithOptions:(NSDictionary<NSAboutPanelOptionKey, id> *)optionsDictionary;`

## category NSApplication (NSTouchBarCustomization)

```objc
@interface NSApplication (NSTouchBarCustomization)
```
- Declared in: `NSTouchBar.h`

- `- (IBAction)toggleTouchBarCustomizationPalette:(nullable id)sender API_AVAILABLE(macos(10.12.2));`
- `@property (getter=isAutomaticCustomizeTouchBarMenuItemEnabled) BOOL automaticCustomizeTouchBarMenuItemEnabled API_AVAILABLE(macos(10.12.2));`

## category NSApplication (NSUserInterfaceItemSearching)

```objc
@interface NSApplication (NSUserInterfaceItemSearching)
```
- Declared in: `NSUserInterfaceItemSearching.h`

- `- (void)registerUserInterfaceItemSearchHandler:(id<NSUserInterfaceItemSearching>)handler API_AVAILABLE(macos(10.6));`
- `- (void)unregisterUserInterfaceItemSearchHandler:(id<NSUserInterfaceItemSearching>)handler API_AVAILABLE(macos(10.6));`
- `- (BOOL)searchString:(NSString *)searchString inUserInterfaceItemString:(NSString *)stringToSearch searchRange:(NSRange)searchRange foundRange:(nullable NSRange *)foundRange API_AVAILABLE(macos(10.6));`

## category NSApplication (NSWindowRestoration)

```objc
@interface NSApplication (NSWindowRestoration)
```
- Declared in: `NSWindowRestoration.h`

- `- (BOOL)restoreWindowWithIdentifier:(NSUserInterfaceItemIdentifier)identifier state:(NSCoder *)state completionHandler:(void (^)(NSWindow * _Nullable, NSError * _Nullable))completionHandler API_AVAILABLE(macos(10.7));`

## category NSApplication (NSWindowsMenu)

```objc
@interface NSApplication(NSWindowsMenu)
```
- Declared in: `NSApplication.h`

- `- (void)arrangeInFront:(nullable id)sender;`
- `- (void)removeWindowsItem:(NSWindow *)win;`
- `- (void)addWindowsItem:(NSWindow *)win title:(NSString *)string filename:(BOOL)isFilename;`
- `- (void)changeWindowsItem:(NSWindow *)win title:(NSString *)string filename:(BOOL)isFilename;`
- `- (void)updateWindowsItem:(NSWindow *)win;`
- `- (void)miniaturizeAll:(nullable id)sender;`
- `@property (nullable, strong) NSMenu *windowsMenu;`

## category NSAttributedString (NSAttributedStringAdaptiveImageGlyphConveniences)

```objc
@interface NSAttributedString (NSAttributedStringAdaptiveImageGlyphConveniences)
```
- Declared in: `NSAdaptiveImageGlyph.h`

- `+ (instancetype)attributedStringWithAdaptiveImageGlyph:(NSAdaptiveImageGlyph *)adaptiveImageGlyph attributes:(NSDictionary<NSAttributedStringKey, id> *)attributes API_AVAILABLE(macos(15.0), ios(18.0), tvos(18.0), watchos(11.0), visionos(2.0));`

## category NSAttributedString (NSAttributedStringAppKitAdditions)

```objc
@interface NSAttributedString (NSAttributedStringAppKitAdditions)
```
- Declared in: `NSAttributedString.h`

- `- (NSDictionary<NSAttributedStringKey, id> *)fontAttributesInRange:(NSRange)range;`
- `- (NSDictionary<NSAttributedStringKey, id> *)rulerAttributesInRange:(NSRange)range;`
- `- (NSUInteger)lineBreakBeforeIndex:(NSUInteger)location withinRange:(NSRange)aRange;`
- `- (NSUInteger)lineBreakByHyphenatingBeforeIndex:(NSUInteger)location withinRange:(NSRange)aRange;`
- `- (NSRange)doubleClickAtIndex:(NSUInteger)location;`
- `- (NSUInteger)nextWordFromIndex:(NSUInteger)location forward:(BOOL)isForward;`
- `- (NSRange)rangeOfTextBlock:(NSTextBlock *)block atIndex:(NSUInteger)location;`
- `- (NSRange)rangeOfTextTable:(NSTextTable *)table atIndex:(NSUInteger)location;`
- `- (NSRange)rangeOfTextList:(NSTextList *)list atIndex:(NSUInteger)location;`
- `- (NSInteger)itemNumberInTextList:(NSTextList *)list atIndex:(NSUInteger)location;`

## category NSAttributedString (NSAttributedStringAppKitDocumentFormats)

```objc
@interface NSAttributedString (NSAttributedStringAppKitDocumentFormats)
```
- Declared in: `NSAttributedString.h`

- `- (nullable instancetype)initWithRTF:(NSData *)data documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> * _Nullable * _Nullable)dict;`
- `- (nullable instancetype)initWithRTFD:(NSData *)data documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> * _Nullable * _Nullable)dict;`
- `- (nullable instancetype)initWithHTML:(NSData *)data documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> * _Nullable * _Nullable)dict;`
- `- (nullable instancetype)initWithHTML:(NSData *)data baseURL:(NSURL *)base documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> * _Nullable * _Nullable)dict;`
- `- (nullable instancetype)initWithDocFormat:(NSData *)data documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> * _Nullable * _Nullable)dict;`
- `- (nullable instancetype)initWithHTML:(NSData *)data options:(NSDictionary<NSAttributedStringDocumentReadingOptionKey, id> *)options documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> * _Nullable * _Nullable)dict;`
- `- (nullable instancetype)initWithRTFDFileWrapper:(NSFileWrapper *)wrapper documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> * _Nullable * _Nullable)dict;`
- `- (nullable NSData *)RTFFromRange:(NSRange)range documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> *)dict;`
- `- (nullable NSData *)RTFDFromRange:(NSRange)range documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> *)dict;`
- `- (nullable NSFileWrapper *)RTFDFileWrapperFromRange:(NSRange)range documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> *)dict;`
- `- (nullable NSData *)docFormatFromRange:(NSRange)range documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> *)dict;`

## category NSAttributedString (NSAttributedStringAttachmentConveniences)

```objc
@interface NSAttributedString (NSAttributedStringAttachmentConveniences)
```
- Declared in: `NSTextAttachment.h`

- `+ (NSAttributedString *)attributedStringWithAttachment:(NSTextAttachment *)attachment API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `+ (instancetype)attributedStringWithAttachment:(NSTextAttachment *)attachment attributes:(NSDictionary<NSAttributedStringKey, id> *)attributes API_AVAILABLE(macos(15.0), ios(18.0), tvos(18.0), watchos(11.0), visionos(2.0));`

## category NSAttributedString (NSAttributedStringDocumentFormats)

```objc
@interface NSAttributedString (NSAttributedStringDocumentFormats)
```
- Declared in: `NSAttributedString.h`

- `- (nullable instancetype)initWithURL:(NSURL *)url options:(NSDictionary<NSAttributedStringDocumentReadingOptionKey, id> *)options documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> * __nullable * __nullable)dict error:(NSError **)error API_AVAILABLE(macos(10.4), ios(9.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `- (nullable instancetype)initWithData:(NSData *)data options:(NSDictionary<NSAttributedStringDocumentReadingOptionKey, id> *)options documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> * __nullable * __nullable)dict error:(NSError **)error API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `- (nullable NSData *)dataFromRange:(NSRange)range documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> *)dict error:(NSError **)error API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `- (nullable NSFileWrapper *)fileWrapperFromRange:(NSRange)range documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> *)dict error:(NSError **)error API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`

## category NSAttributedString (NSAttributedStringKitAdditions)

```objc
@interface NSAttributedString (NSAttributedStringKitAdditions)
```
- Declared in: `NSAttributedString.h`

- `- (BOOL)containsAttachmentsInRange:(NSRange)range API_AVAILABLE(macos(10.11), ios(9.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `- (BOOL)prefersRTFDInRange:(NSRange)range API_AVAILABLE(macos(15.0), ios(18.0), tvos(18.0), watchos(11.0), visionos(2.0));`

## category NSAttributedString (NSAttributedStringPasteboardAdditions)

```objc
@interface NSAttributedString (NSAttributedStringPasteboardAdditions) <NSPasteboardReading, NSPasteboardWriting>
```
- Declared in: `NSAttributedString.h`

- `@property(class, readonly, copy) NSArray<NSString *> *textTypes API_AVAILABLE(macos(10.5));`
- `@property(class, readonly, copy) NSArray<NSString *> *textUnfilteredTypes API_AVAILABLE(macos(10.5));`

## category NSAttributedString (NSDeprecatedKitAdditions)

```objc
@interface NSAttributedString(NSDeprecatedKitAdditions)
```
- Declared in: `NSAttributedString.h`

- `+ (NSArray *)textFileTypes API_DEPRECATED("", macos(10.1,10.5));`
- `+ (NSArray *)textPasteboardTypes API_DEPRECATED("", macos(10.1,10.5));`
- `+ (NSArray *)textUnfilteredFileTypes API_DEPRECATED("", macos(10.1,10.5));`
- `+ (NSArray *)textUnfilteredPasteboardTypes API_DEPRECATED("", macos(10.1,10.5));`
- `- (nullable instancetype)initWithURL:(NSURL *)url documentAttributes:(NSDictionary* _Nullable * _Nullable)dict API_DEPRECATED("Use -initWithURL:options:documentAttributes:error: instead", macos(10.0,10.11));`
- `- (nullable instancetype)initWithPath:(NSString *)path documentAttributes:(NSDictionary* _Nullable * _Nullable)dict API_DEPRECATED("Use -initWithURL:options:documentAttributes:error: instead", macos(10.0,10.11));`
- `- (nullable NSURL *)URLAtIndex:(NSUInteger)location effectiveRange:(NSRangePointer)effectiveRange API_DEPRECATED("Use NSDataDetector instead", macos(10.5,10.11));`
- `@property (readonly) BOOL containsAttachments;`

## category NSAttributedString (NSExtendedStringDrawing)

```objc
@interface NSAttributedString (NSExtendedStringDrawing)
```
- Declared in: `NSStringDrawing.h`

- `- (void)drawWithRect:(CGRect)rect options:(NSStringDrawingOptions)options context:(nullable NSStringDrawingContext *)context API_AVAILABLE(macos(10.11), ios(6.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `- (CGRect)boundingRectWithSize:(CGSize)size options:(NSStringDrawingOptions)options context:(nullable NSStringDrawingContext *)context API_AVAILABLE(macos(10.11), ios(6.0), tvos(9.0), watchos(2.0), visionos(1.0));`

## category NSAttributedString (NSStringDrawing)

```objc
@interface NSAttributedString(NSStringDrawing)
```
- Declared in: `NSStringDrawing.h`

- `- (CGSize)size API_AVAILABLE(macos(10.0), ios(6.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `- (void)drawAtPoint:(CGPoint)point API_AVAILABLE(macos(10.0), ios(6.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `- (void)drawInRect:(CGRect)rect API_AVAILABLE(macos(10.0), ios(6.0), tvos(9.0), watchos(2.0), visionos(1.0));`

## category NSAttributedString (NSStringDrawingDeprecated)

```objc
@interface NSAttributedString (NSStringDrawingDeprecated)
```
- Declared in: `NSStringDrawing.h`

- `- (void)drawWithRect:(NSRect)rect options:(NSStringDrawingOptions)options;`
- `- (NSRect)boundingRectWithSize:(NSSize)size options:(NSStringDrawingOptions)options;`

## category NSBezierPath (NSBezierPathDeprecated)

```objc
@interface NSBezierPath (NSBezierPathDeprecated)
```
- Declared in: `NSBezierPath.h`

- `- (BOOL)cachesBezierPath API_DEPRECATED("", macos(10.0,10.0));`
- `- (void)setCachesBezierPath:(BOOL)flag API_DEPRECATED("", macos(10.0,10.0));`
- `- (void)appendBezierPathWithGlyph:(NSGlyph)glyph inFont:(NSFont *)font API_DEPRECATED("Use -appendBezierPathWithCGGlyph:inFont: instead", macos(10.0,10.14));`
- `- (void)appendBezierPathWithGlyphs:(NSGlyph *)glyphs count:(NSInteger)count inFont:(NSFont *)font API_DEPRECATED("Use -appendBezierPathWithCGGlyphs:count:inFont: instead", macos(10.0,10.14));`
- `- (void)appendBezierPathWithPackedGlyphs:(const char *)packedGlyphs API_DEPRECATED("Use -appendBezierPathWithCGGlyphs:count:inFont: instead", macos(10.0,10.14));`

## category NSBitmapImageRep (NSBitmapImageFileTypeExtensions)

```objc
@interface NSBitmapImageRep (NSBitmapImageFileTypeExtensions)
```
- Declared in: `NSBitmapImageRep.h`

- `+ (nullable NSData *)representationOfImageRepsInArray:(NSArray<NSImageRep *> *)imageReps usingType:(NSBitmapImageFileType)storageType properties:(NSDictionary<NSBitmapImageRepPropertyKey, id> *)properties;`
- `- (nullable NSData *)representationUsingType:(NSBitmapImageFileType)storageType properties:(NSDictionary<NSBitmapImageRepPropertyKey, id> *)properties;`
- `- (void)setProperty:(NSBitmapImageRepPropertyKey)property withValue:(nullable id)value;`
- `- (nullable id)valueForProperty:(NSBitmapImageRepPropertyKey)property;`

## category NSBox (NSDeprecated)

```objc
@interface NSBox (NSDeprecated)
```
- Declared in: `NSBox.h`

- `- (void)setTitleWithMnemonic:(null_unspecified NSString *)stringWithAmpersand API_DEPRECATED("", macos(10.0,10.8));`
- `@property NSBorderType borderType API_DEPRECATED("borderType is only applicable to NSBoxOldStyle, which is deprecated. To replace a borderType of NSNoBorder, use the `transparent` property.", macos(10.0, 10.15));`

## category NSBrowser (NSDeprecated)

```objc
@interface NSBrowser(NSDeprecated)
```
- Declared in: `NSBrowser.h`

- `- (void)setAcceptsArrowKeys:(BOOL)flag API_DEPRECATED("", macos(10.0,10.6));`
- `- (BOOL)acceptsArrowKeys API_DEPRECATED("", macos(10.0,10.6));`
- `- (void)displayColumn:(NSInteger)column API_DEPRECATED("", macos(10.0,10.3));`
- `- (void)displayAllColumns API_DEPRECATED("", macos(10.0,10.3));`
- `- (void)scrollViaScroller:(null_unspecified NSScroller *)sender API_DEPRECATED("", macos(10.0,10.3));`
- `- (void)updateScroller API_DEPRECATED("", macos(10.0,10.3));`
- `- (void)setMatrixClass:(Class)factoryId API_DEPRECATED("Use the item based NSBrowser instead", macos(10.0,10.10));`
- `- (Class)matrixClass API_DEPRECATED("Use the item based NSBrowser instead", macos(10.0,10.10));`
- `- (NSInteger)columnOfMatrix:(NSMatrix *)matrix API_DEPRECATED("Use the item based NSBrowser instead", macos(10.0,10.10));`
- `- (nullable NSMatrix *)matrixInColumn:(NSInteger)column API_DEPRECATED("Use the item based NSBrowser instead", macos(10.0,10.10));`

## category NSBundle (NSBundleHelpExtension)

```objc
@interface NSBundle(NSBundleHelpExtension)
```
- Declared in: `NSHelpManager.h`

- `- (nullable NSAttributedString *)contextHelpForKey:(NSHelpManagerContextHelpKey)key;`

## category NSBundle (NSBundleImageExtension)

```objc
@interface NSBundle(NSBundleImageExtension)
```
- Declared in: `NSImage.h`

- `- (nullable NSImage *)imageForResource:(NSImageName)name API_AVAILABLE(macos(10.7));`
- `- (nullable NSString *)pathForImageResource:(NSImageName)name;`
- `- (nullable NSURL *)URLForImageResource:(NSImageName)name API_AVAILABLE(macos(10.6));`

## category NSBundle (NSBundleSoundExtensions)

```objc
@interface NSBundle (NSBundleSoundExtensions)
```
- Declared in: `NSSound.h`

- `- (nullable NSString *)pathForSoundResource:(NSSoundName)name;`

## category NSBundle (NSNibLoading)

```objc
@interface NSBundle(NSNibLoading)
```
- Declared in: `NSNibLoading.h`

- `- (BOOL)loadNibNamed:(NSNibName)nibName owner:(nullable id)owner topLevelObjects:(NSArray * _Nullable * _Nullable)topLevelObjects API_AVAILABLE(macos(10.8));`

## category NSBundle (NSNibLoadingDeprecated)

```objc
@interface NSBundle (NSNibLoadingDeprecated)
```
- Declared in: `NSNibLoading.h`

- `+ (BOOL)loadNibFile:(null_unspecified NSString *)fileName externalNameTable:(null_unspecified NSDictionary *)context withZone:(null_unspecified NSZone *)zone API_DEPRECATED("", macos(10.0,10.8));`
- `+ (BOOL)loadNibNamed:(null_unspecified NSString *)nibName owner:(null_unspecified id)owner API_DEPRECATED("", macos(10.0,10.8));`
- `- (BOOL)loadNibFile:(null_unspecified NSString *)fileName externalNameTable:(null_unspecified NSDictionary *)context withZone:(null_unspecified NSZone *)zone API_DEPRECATED("", macos(10.0,10.8));`

## category NSButton (NSButtonDeprecated)

```objc
@interface NSButton (NSButtonDeprecated)
```
- Declared in: `NSButton.h`

- `- (void)setTitleWithMnemonic:(null_unspecified NSString *)stringWithAmpersand API_DEPRECATED("Mnemonics are not used on macOS. Set the title property directly instead.", macos(10.0,10.8));`

## category NSButtonCell (NSDeprecated)

```objc
@interface NSButtonCell(NSDeprecated)
```
- Declared in: `NSButtonCell.h`

- `- (void)setTitleWithMnemonic:(null_unspecified NSString *)stringWithAmpersand API_DEPRECATED("Mnemonics are not used on macOS. Set the title property directly instead.", macos(10.0,10.8));`
- `- (void)setAlternateTitleWithMnemonic:(null_unspecified NSString *)stringWithAmpersand API_DEPRECATED("Mnemonics are not used on macOS. Set the alternateTitle property directly instead.", macos(10.0,10.8));`
- `- (void)setAlternateMnemonicLocation:(NSUInteger)location API_DEPRECATED("Mnemonics are not used on macOS. Calling this method has no effect.", macos(10.0,10.8));`
- `- (NSUInteger)alternateMnemonicLocation API_DEPRECATED("Mnemonics are not used on macOS. This property always returns NSNotFound.", macos(10.0,10.8));`
- `- (null_unspecified NSString *)alternateMnemonic API_DEPRECATED("Mnemonics are not used on macOS. This property always returns an empty string.", macos(10.0,10.8));`
- `- (void)setKeyEquivalentFont:(NSString *)fontName size:(CGFloat)fontSize API_DEPRECATED("The keyEquivalentFont property is no longer used. Setting it has no effect.", macos(10.0,10.15));`
- `@property NSGradientType gradientType API_DEPRECATED("The gradientType property is unused, and setting it has no effect.", macos(10.0,10.12));`
- `@property (nullable, strong) NSFont *keyEquivalentFont API_DEPRECATED("The keyEquivalentFont property is no longer used. It always returns the NSButtonCell's font, and setting it has no effect.", macos(10.0,10.15));`

## category NSCell (NSCellAttributedStringMethods)

```objc
@interface NSCell(NSCellAttributedStringMethods)
```
- Declared in: `NSCell.h`

- `@property (copy) NSAttributedString *attributedStringValue;`
- `@property BOOL allowsEditingTextAttributes;`
- `@property BOOL importsGraphics;`

## category NSCell (NSCellBackgroundStyle)

```objc
@interface NSCell (NSCellBackgroundStyle)
```
- Declared in: `NSCell.h`

- `@property NSBackgroundStyle backgroundStyle API_AVAILABLE(macos(10.5));`
- `@property (readonly) NSBackgroundStyle interiorBackgroundStyle API_AVAILABLE(macos(10.5));`

## category NSCell (NSCellExpansion)

```objc
@interface NSCell(NSCellExpansion)
```
- Declared in: `NSCell.h`

- `- (NSRect)expansionFrameWithFrame:(NSRect)cellFrame inView:(NSView *)view API_AVAILABLE(macos(10.5));`
- `- (void)drawWithExpansionFrame:(NSRect)cellFrame inView:(NSView *)view API_AVAILABLE(macos(10.5));`

## category NSCell (NSCellHitTest)

```objc
@interface NSCell(NSCellHitTest)
```
- Declared in: `NSCell.h`

- `- (NSCellHitResult)hitTestForEvent:(NSEvent *)event inRect:(NSRect)cellFrame ofView:(NSView *)controlView API_AVAILABLE(macos(10.5));`

## category NSCell (NSCellMixedState)

```objc
@interface NSCell(NSCellMixedState)
```
- Declared in: `NSCell.h`

- `- (void)setNextState;`
- `@property BOOL allowsMixedState;`
- `@property (readonly) NSInteger nextState;`

## category NSCell (NSDeprecated)

```objc
@interface NSCell (NSDeprecated)
```
- Declared in: `NSCell.h`

- `- (NSInteger)entryType API_DEPRECATED("", macos(10.0,10.0));`
- `- (void)setEntryType:(NSInteger)type API_DEPRECATED("", macos(10.0,10.0));`
- `- (BOOL)isEntryAcceptable:(NSString *)string API_DEPRECATED("", macos(10.0,10.0));`
- `- (void)setFloatingPointFormat:(BOOL)autoRange left:(NSUInteger)leftDigits right:(NSUInteger)rightDigits API_DEPRECATED("", macos(10.0,10.0));`
- `- (void)setMnemonicLocation:(NSUInteger)location API_DEPRECATED("", macos(10.0,10.8));`
- `- (NSUInteger)mnemonicLocation API_DEPRECATED("", macos(10.0,10.8));`
- `- (NSString *)mnemonic API_DEPRECATED("", macos(10.0,10.8));`
- `- (void)setTitleWithMnemonic:(NSString *)stringWithAmpersand API_DEPRECATED("", macos(10.0,10.8));`
- `@property NSControlTint controlTint API_DEPRECATED("The controlTint property is not respected on 10.14 and later. For custom cells, use +[NSColor controlAccentColor] to respect the user's preferred accent color when drawing.", macos(10.0, 11.0));`

## category NSCell (NSKeyboardUI)

```objc
@interface NSCell(NSKeyboardUI)
```
- Declared in: `NSCell.h`

- `- (void)performClick:(nullable id)sender;`
- `- (void)drawFocusRingMaskWithFrame:(NSRect)cellFrame inView:(NSView *)controlView API_AVAILABLE(macos(10.7));`
- `- (NSRect)focusRingMaskBoundsForFrame:(NSRect)cellFrame inView:(NSView *)controlView API_AVAILABLE(macos(10.7));`
- `@property BOOL refusesFirstResponder;`
- `@property (readonly) BOOL acceptsFirstResponder;`
- `@property BOOL showsFirstResponder;`
- `@property NSFocusRingType focusRingType;`
- `@property (class, readonly) NSFocusRingType defaultFocusRingType;`
- `@property (readonly) BOOL wantsNotificationForMarkedText;`

## category NSCoder (NSAppKitColorExtensions)

```objc
@interface NSCoder(NSAppKitColorExtensions)
```
- Declared in: `NSColor.h`

- `- (null_unspecified NSColor *)decodeNXColor API_DEPRECATED("", macos(10.0,10.9));`

## category NSCollectionView (NSDeprecated)

```objc
@interface NSCollectionView (NSDeprecated)
```
- Declared in: `NSCollectionView.h`

- `- (NSCollectionViewItem *)newItemForRepresentedObject:(id)object API_DEPRECATED("Use -[NSCollectionViewDataSource collectionView:itemForRepresentedObjectAtIndexPath:] instead", macos(10.5,10.14));`
- `@property (nullable, strong) NSCollectionViewItem *itemPrototype API_DEPRECATED("Use -registerNib:forItemWithIdentifier: or -registerClass:forItemWithIdentifier: instead.", macos(10.5,10.14));`
- `@property NSUInteger maxNumberOfRows API_DEPRECATED("Use NSCollectionViewGridLayout as the receiver's collectionViewLayout, setting its maximumNumberOfRows instead", macos(10.5,10.14));`
- `@property NSUInteger maxNumberOfColumns API_DEPRECATED("Use NSCollectionViewGridLayout as the receiver's collectionViewLayout, setting its maximumNumberOfColumns instead", macos(10.5,10.14));`
- `@property NSSize minItemSize API_DEPRECATED("Use NSCollectionViewGridLayout as the receiver's collectionViewLayout, setting its minimumItemSize instead", macos(10.5,10.14));`
- `@property NSSize maxItemSize API_DEPRECATED("Use NSCollectionViewGridLayout as the receiver's collectionViewLayout, setting its maximumItemSize instead", macos(10.5,10.14));`

## category NSCollectionViewLayout (NSSubclassingHooks)

```objc
@interface NSCollectionViewLayout (NSSubclassingHooks)
```
- Declared in: `NSCollectionViewLayout.h`

- `- (void)prepareLayout;`
- `- (NSArray<__kindof NSCollectionViewLayoutAttributes *> *)layoutAttributesForElementsInRect:(NSRect)rect;`
- `- (nullable NSCollectionViewLayoutAttributes *)layoutAttributesForItemAtIndexPath:(NSIndexPath *)indexPath;`
- `- (nullable NSCollectionViewLayoutAttributes *)layoutAttributesForSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)elementKind atIndexPath:(NSIndexPath *)indexPath;`
- `- (nullable NSCollectionViewLayoutAttributes *)layoutAttributesForDecorationViewOfKind:(NSCollectionViewDecorationElementKind)elementKind atIndexPath:(NSIndexPath *)indexPath;`
- `- (nullable NSCollectionViewLayoutAttributes *)layoutAttributesForDropTargetAtPoint:(NSPoint)pointInCollectionView;`
- `- (nullable NSCollectionViewLayoutAttributes *)layoutAttributesForInterItemGapBeforeIndexPath:(NSIndexPath *)indexPath;`
- `- (BOOL)shouldInvalidateLayoutForBoundsChange:(NSRect)newBounds;`
- `- (NSCollectionViewLayoutInvalidationContext *)invalidationContextForBoundsChange:(NSRect)newBounds;`
- `- (BOOL)shouldInvalidateLayoutForPreferredLayoutAttributes:(NSCollectionViewLayoutAttributes *)preferredAttributes withOriginalAttributes:(NSCollectionViewLayoutAttributes *)originalAttributes;`
- `- (NSCollectionViewLayoutInvalidationContext *)invalidationContextForPreferredLayoutAttributes:(NSCollectionViewLayoutAttributes *)preferredAttributes withOriginalAttributes:(NSCollectionViewLayoutAttributes *)originalAttributes;`
- `- (NSPoint)targetContentOffsetForProposedContentOffset:(NSPoint)proposedContentOffset withScrollingVelocity:(NSPoint)velocity;`
- `- (NSPoint)targetContentOffsetForProposedContentOffset:(NSPoint)proposedContentOffset;`
- `@property (class, readonly) Class layoutAttributesClass;`
- `@property (class, readonly) Class invalidationContextClass;`
- `@property(readonly) NSSize collectionViewContentSize;`

## category NSCollectionViewLayout (NSUpdateSupportHooks)

```objc
@interface NSCollectionViewLayout (NSUpdateSupportHooks)
```
- Declared in: `NSCollectionViewLayout.h`

- `- (void)prepareForCollectionViewUpdates:(NSArray<NSCollectionViewUpdateItem *> *)updateItems;`
- `- (void)finalizeCollectionViewUpdates;`
- `- (void)prepareForAnimatedBoundsChange:(NSRect)oldBounds;`
- `- (void)finalizeAnimatedBoundsChange;`
- `- (void)prepareForTransitionToLayout:(NSCollectionViewLayout *)newLayout;`
- `- (void)prepareForTransitionFromLayout:(NSCollectionViewLayout *)oldLayout;`
- `- (void)finalizeLayoutTransition;`
- `- (nullable NSCollectionViewLayoutAttributes *)initialLayoutAttributesForAppearingItemAtIndexPath:(NSIndexPath *)itemIndexPath;`
- `- (nullable NSCollectionViewLayoutAttributes *)finalLayoutAttributesForDisappearingItemAtIndexPath:(NSIndexPath *)itemIndexPath;`
- `- (nullable NSCollectionViewLayoutAttributes *)initialLayoutAttributesForAppearingSupplementaryElementOfKind:(NSCollectionViewSupplementaryElementKind)elementKind atIndexPath:(NSIndexPath *)elementIndexPath;`
- `- (nullable NSCollectionViewLayoutAttributes *)finalLayoutAttributesForDisappearingSupplementaryElementOfKind:(NSCollectionViewSupplementaryElementKind)elementKind atIndexPath:(NSIndexPath *)elementIndexPath;`
- `- (nullable NSCollectionViewLayoutAttributes *)initialLayoutAttributesForAppearingDecorationElementOfKind:(NSCollectionViewDecorationElementKind)elementKind atIndexPath:(NSIndexPath *)decorationIndexPath;`
- `- (nullable NSCollectionViewLayoutAttributes *)finalLayoutAttributesForDisappearingDecorationElementOfKind:(NSCollectionViewDecorationElementKind)elementKind atIndexPath:(NSIndexPath *)decorationIndexPath;`
- `- (NSSet<NSIndexPath *> *)indexPathsToDeleteForSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)elementKind;`
- `- (NSSet<NSIndexPath *> *)indexPathsToDeleteForDecorationViewOfKind:(NSCollectionViewDecorationElementKind)elementKind;`
- `- (NSSet<NSIndexPath *> *)indexPathsToInsertForSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)elementKind;`
- `- (NSSet<NSIndexPath *> *)indexPathsToInsertForDecorationViewOfKind:(NSCollectionViewDecorationElementKind)elementKind;`

## category NSColor (NSAccessibilityColorConformance)

```objc
@interface NSColor (NSAccessibilityColorConformance) <NSAccessibilityColor>
```
- Declared in: `NSAccessibilityColor.h`

## category NSColor (NSDeprecated)

```objc
@interface NSColor (NSDeprecated)
```
- Declared in: `NSColor.h`

- `- (nullable NSColor *)colorUsingColorSpaceName:(nullable NSColorSpaceName)name device:(nullable NSDictionary<NSDeviceDescriptionKey, id> *)deviceDescription API_DEPRECATED("Use -colorUsingType: or -colorUsingColorSpace: instead", macos(10.0,10.14));`
- `- (nullable NSColor *)colorUsingColorSpaceName:(NSColorSpaceName)name API_DEPRECATED("Use -colorUsingType: or -colorUsingColorSpace: instead", macos(10.0,10.14));`
- `@property (class, strong, readonly) NSColor *controlHighlightColor API_DEPRECATED("Use a color that matches the semantics being used, such as `separatorColor`", macos(10.0, 11.0));`
- `@property (class, strong, readonly) NSColor *controlLightHighlightColor API_DEPRECATED("Use a color that matches the semantics being used, such as `separatorColor`", macos(10.0, 11.0));`
- `@property (class, strong, readonly) NSColor *controlShadowColor API_DEPRECATED("Use a color that matches the semantics being used, such as `separatorColor`", macos(10.0, 11.0));`
- `@property (class, strong, readonly) NSColor *controlDarkShadowColor API_DEPRECATED("Use a color that matches the semantics being used, such as `separatorColor`", macos(10.0, 11.0));`
- `@property (class, strong, readonly) NSColor *scrollBarColor API_DEPRECATED("Use NSScroller instead", macos(10.0, 11.0));`
- `@property (class, strong, readonly) NSColor *knobColor API_DEPRECATED("Use NSScroller instead", macos(10.0, 11.0));`
- `@property (class, strong, readonly) NSColor *selectedKnobColor API_DEPRECATED("Use NSScroller instead", macos(10.0, 11.0));`
- `@property (class, strong, readonly) NSColor *windowFrameColor API_DEPRECATED("Use NSVisualEffectMaterialTitlebar", macos(10.0, 11.0));`
- `@property (class, strong, readonly) NSColor *selectedMenuItemColor API_DEPRECATED("Use NSVisualEffectMaterialSelection", macos(10.0, 11.0));`
- `@property (class, strong, readonly) NSColor *headerColor API_DEPRECATED("Use NSVisualEffectMaterialHeaderView", macos(10.0, 11.0));`
- `@property (class, strong, readonly) NSColor *secondarySelectedControlColor API_DEPRECATED_WITH_REPLACEMENT("unemphasizedSelectedContentBackgroundColor", macos(10.1, 11.0));`
- `@property (class, strong, readonly) NSColor *alternateSelectedControlColor API_DEPRECATED_WITH_REPLACEMENT("selectedContentBackgroundColor", macos(10.2, 11.0));`
- `@property (class, strong, readonly) NSArray<NSColor *> *controlAlternatingRowBackgroundColors API_DEPRECATED_WITH_REPLACEMENT("alternatingContentBackgroundColors", macos(10.3, 11.0));`
- `@property (readonly, copy) NSColorSpaceName colorSpaceName API_DEPRECATED("Use -type and NSColorType instead", macos(10.0,10.14));`

## category NSColor (NSQuartzCoreAdditions)

```objc
@interface NSColor (NSQuartzCoreAdditions)
```
- Declared in: `NSColor.h`

- `+ (NSColor *)colorWithCIColor:(CIColor *)color;`

## category NSControl (NSConstraintBasedLayoutLayering)

```objc
@interface NSControl (NSConstraintBasedLayoutLayering)
```
- Declared in: `NSLayoutConstraint.h`

- `- (void)invalidateIntrinsicContentSizeForCell:(NSCell *)cell API_AVAILABLE(macos(10.7));`

## category NSControl (NSControlEditableTextMethods)

```objc
@interface NSControl(NSControlEditableTextMethods)
```
- Declared in: `NSControl.h`

- `- (nullable NSText *)currentEditor;`
- `- (BOOL)abortEditing;`
- `- (void)validateEditing;`
- `- (void)editWithFrame:(NSRect)rect editor:(NSText *)textObj delegate:(nullable id)delegate event:(NSEvent *)event API_AVAILABLE(macos(10.10));`
- `- (void)selectWithFrame:(NSRect)rect editor:(NSText *)textObj delegate:(nullable id)delegate start:(NSInteger)selStart length:(NSInteger)selLength API_AVAILABLE(macos(10.10));`
- `- (void)endEditing:(NSText *)textObj API_AVAILABLE(macos(10.10));`

## category NSControl (NSDeprecated)

```objc
@interface NSControl (NSDeprecated)
```
- Declared in: `NSControl.h`

- `- (void)setFloatingPointFormat:(BOOL)autoRange left:(NSUInteger)leftDigits right:(NSUInteger)rightDigits API_DEPRECATED("", macos(10.0,10.0));`
- `- (nullable __kindof NSCell *)selectedCell;`
- `- (NSInteger)selectedTag;`
- `- (void)setNeedsDisplay API_DEPRECATED("Set the needsDisplay property to YES instead", macos(10.0,10.14));`
- `- (void)calcSize API_DEPRECATED("Override -layout instead. This method should never be called", macos(10.0,10.14));`
- `- (void)updateCell:(NSCell *)cell;`
- `- (void)updateCellInside:(NSCell *)cell;`
- `- (void)drawCellInside:(NSCell *)cell;`
- `- (void)drawCell:(NSCell *)cell;`
- `- (void)selectCell:(NSCell *)cell;`
- `@property (class, nullable) Class cellClass;`
- `@property (nullable, strong) __kindof NSCell *cell;`

## category NSCursor (Deprecated)

```objc
@interface NSCursor (Deprecated)
```
- Declared in: `NSCursor.h`

- `@property (class, readonly, nullable, strong) NSCursor *currentSystemCursor API_DEPRECATED("No longer recommended. Use ScreenCaptureKit to capture the screen. Use the `showsCursor` property on `SCStreamConfiguration` to control whether or not to include the cursor in the capture. Or, use `NSCursor.currentCursor` if needing to just get the current cursor for this application.", macos(10.6, API_TO_BE_DEPRECATED));`
- `@property (class, readonly, strong) NSCursor *resizeLeftCursor API_DEPRECATED("Use either `+[NSCursor columnResizeCursorInDirections:]` or `+[NSCursor frameResizeCursorFromPosition:inDirections:]` instead, depending on whether a divider is being re-positioned or a rectangular frame is being resized.", macos(10.0, API_TO_BE_DEPRECATED));`
- `@property (class, readonly, strong) NSCursor *resizeRightCursor API_DEPRECATED("Use either `+[NSCursor columnResizeCursorInDirections:]` or `+[NSCursor frameResizeCursorFromPosition:inDirections:]` instead, depending on whether a divider is being re-positioned or a rectangular frame is being resized.", macos(10.0, API_TO_BE_DEPRECATED));`
- `@property (class, readonly, strong) NSCursor *resizeLeftRightCursor API_DEPRECATED("Use either `+[NSCursor columnResizeCursorInDirections:]` or `+[NSCursor frameResizeCursorFromPosition:inDirections:]` instead, depending on whether a divider is being re-positioned or a rectangular frame is being resized.", macos(10.0, API_TO_BE_DEPRECATED));`
- `@property (class, readonly, strong) NSCursor *resizeUpCursor API_DEPRECATED("Use either `+[NSCursor rowResizeCursorInDirections:]` or `+[NSCursor frameResizeCursorFromPosition:inDirections:]` instead, depending on whether a divider is being re-positioned or a rectangular frame is being resized.", macos(10.0, API_TO_BE_DEPRECATED));`
- `@property (class, readonly, strong) NSCursor *resizeDownCursor API_DEPRECATED("Use either `+[NSCursor rowResizeCursorInDirections:]` or `+[NSCursor frameResizeCursorFromPosition:inDirections:]` instead, depending on whether a divider is being re-positioned or a rectangular frame is being resized.", macos(10.0, API_TO_BE_DEPRECATED));`
- `@property (class, readonly, strong) NSCursor *resizeUpDownCursor API_DEPRECATED("Use either `+[NSCursor rowResizeCursorInDirections:]` or `+[NSCursor frameResizeCursorFromPosition:inDirections:]` instead, depending on whether a divider is being re-positioned or a rectangular frame is being resized.", macos(10.0, API_TO_BE_DEPRECATED));`

## category NSCursor (NSDeprecated)

```objc
@interface NSCursor (NSDeprecated)
```
- Declared in: `NSCursor.h`

- `- (instancetype)initWithImage:(NSImage *)newImage foregroundColorHint:(nullable NSColor *)fg backgroundColorHint:(nullable NSColor *)bg hotSpot:(NSPoint)hotSpot API_DEPRECATED("Color hints are ignored. Use -initWithImage:hotSpot: instead", macos(10.0,10.12));`
- `- (void)setOnMouseExited:(BOOL)flag API_DEPRECATED("setOnMouseExited is unused and should not be called", macos(10.0,10.13));`
- `- (void)setOnMouseEntered:(BOOL)flag API_DEPRECATED("setOnMouseEntered is unused and should not be called", macos(10.0,10.13));`
- `- (void)mouseEntered:(NSEvent *)event API_DEPRECATED("mouseEntered: is unused and should not be called", macos(10.0,10.13));`
- `- (void)mouseExited:(NSEvent *)event API_DEPRECATED("mouseExited: is unused and should not be called", macos(10.0,10.13));`
- `@property (getter=isSetOnMouseExited, readonly) BOOL setOnMouseExited API_DEPRECATED("isSetOnMouseExited is unused", macos(10.0,10.13));`
- `@property (getter=isSetOnMouseEntered, readonly) BOOL setOnMouseEntered API_DEPRECATED("isSetOnMouseEntered is unused", macos(10.0,10.13));`

## category NSDocument (NSDeprecated)

```objc
@interface NSDocument(NSDeprecated)
```
- Declared in: `NSDocument.h`

- `- (BOOL)saveToURL:(NSURL *)url ofType:(NSString *)typeName forSaveOperation:(NSSaveOperationType)saveOperation error:(NSError **)outError API_DEPRECATED("Use -saveToURL:ofType:forSaveOperation:completionHandler: instead", macos(10.4,10.6));`
- `- (nullable NSData *)dataRepresentationOfType:(NSString *)type API_DEPRECATED("", macos(10.0,10.4));`
- `- (nullable NSDictionary *)fileAttributesToWriteToFile:(NSString *)fullDocumentPath ofType:(NSString *)documentTypeName saveOperation:(NSSaveOperationType)saveOperationType API_DEPRECATED("", macos(10.1,10.4));`
- `- (nullable NSString *)fileName API_DEPRECATED("", macos(10.0,10.4));`
- `- (nullable NSFileWrapper *)fileWrapperRepresentationOfType:(NSString *)type API_DEPRECATED("", macos(10.0,10.4));`
- `- (nullable id)initWithContentsOfFile:(NSString *)absolutePath ofType:(NSString *)typeName API_DEPRECATED("", macos(10.0,10.4));`
- `- (nullable id)initWithContentsOfURL:(NSURL *)url ofType:(NSString *)typeName API_DEPRECATED("", macos(10.0,10.4));`
- `- (BOOL)loadDataRepresentation:(NSData *)data ofType:(NSString *)type API_DEPRECATED("", macos(10.0,10.4));`
- `- (BOOL)loadFileWrapperRepresentation:(NSFileWrapper *)wrapper ofType:(NSString *)type API_DEPRECATED("", macos(10.0,10.4));`
- `- (void)printShowingPrintPanel:(BOOL)flag API_DEPRECATED("", macos(10.0,10.4));`
- `- (BOOL)readFromFile:(NSString *)fileName ofType:(NSString *)type API_DEPRECATED("", macos(10.0,10.4));`
- `- (BOOL)readFromURL:(NSURL *)url ofType:(NSString *)type API_DEPRECATED("", macos(10.0,10.4));`
- `- (BOOL)revertToSavedFromFile:(NSString *)fileName ofType:(NSString *)type API_DEPRECATED("", macos(10.0,10.4));`
- `- (BOOL)revertToSavedFromURL:(NSURL *)url ofType:(NSString *)type API_DEPRECATED("", macos(10.0,10.4));`
- `- (NSInteger)runModalPageLayoutWithPrintInfo:(NSPrintInfo *)printInfo API_DEPRECATED("", macos(10.0,10.4));`
- `- (void)saveToFile:(NSString *)fileName saveOperation:(NSSaveOperationType)saveOperation delegate:(nullable id)delegate didSaveSelector:(nullable SEL)didSaveSelector contextInfo:(nullable void *)contextInfo API_DEPRECATED("", macos(10.0,10.4));`
- `- (void)setFileName:(nullable NSString *)fileName API_DEPRECATED("", macos(10.0,10.4));`
- `- (BOOL)writeToFile:(NSString *)fileName ofType:(NSString *)type API_DEPRECATED("", macos(10.0,10.4));`
- `- (BOOL)writeToFile:(NSString *)fullDocumentPath ofType:(NSString *)documentTypeName originalFile:(nullable NSString *)fullOriginalDocumentPath saveOperation:(NSSaveOperationType)saveOperationType API_DEPRECATED("", macos(10.0,10.4));`
- `- (BOOL)writeToURL:(NSURL *)url ofType:(NSString *)type API_DEPRECATED("", macos(10.0,10.4));`
- `- (BOOL)writeWithBackupToFile:(NSString *)fullDocumentPath ofType:(NSString *)documentTypeName saveOperation:(NSSaveOperationType)saveOperationType API_DEPRECATED("", macos(10.0,10.4));`
- `@property (readonly) BOOL shouldRunSavePanelWithAccessoryView API_DEPRECATED_WITH_REPLACEMENT("savePanelShowsFileFormatsControl", macos(10.0, API_TO_BE_DEPRECATED));`

## category NSDocument (NSRestorableState)

```objc
@interface NSDocument (NSRestorableState)
```
- Declared in: `NSWindowRestoration.h`

- `- (void)restoreDocumentWindowWithIdentifier:(NSUserInterfaceItemIdentifier)identifier state:(NSCoder *)state completionHandler:(void (^)(NSWindow * _Nullable, NSError * _Nullable))completionHandler API_AVAILABLE(macos(10.7));`
- `- (void)encodeRestorableStateWithCoder:(NSCoder *)coder API_AVAILABLE(macos(10.7));`
- `- (void)encodeRestorableStateWithCoder:(NSCoder *)coder backgroundQueue:(NSOperationQueue *)queue API_AVAILABLE(macos(10.13));`
- `- (void)restoreStateWithCoder:(NSCoder *)coder API_AVAILABLE(macos(10.7));`
- `- (void)invalidateRestorableState API_AVAILABLE(macos(10.7));`
- `+ (NSArray<Class> *)allowedClassesForRestorableStateKeyPath:(NSString *)keyPath API_AVAILABLE(macos(12.0));`
- `@property (class, readonly, copy) NSArray<NSString *> *restorableStateKeyPaths API_AVAILABLE(macos(10.7));`

## category NSDocument (NSScripting)

```objc
@interface NSDocument (NSScripting)
```
- Declared in: `NSDocumentScripting.h`

- `- (nullable id)handleSaveScriptCommand:(NSScriptCommand *)command;`
- `- (nullable id)handleCloseScriptCommand:(NSCloseCommand *)command;`
- `- (nullable id)handlePrintScriptCommand:(NSScriptCommand *)command;`
- `@property (copy) NSString *lastComponentOfFileName;`
- `@property (readonly, strong) NSScriptObjectSpecifier *objectSpecifier;`

## category NSDocument (NSUserActivity)

```objc
@interface NSDocument (NSUserActivity) <NSUserActivityRestoring>
```
- Declared in: `NSUserActivity.h`

- `- (void)updateUserActivityState:(NSUserActivity *)activity API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) NSUserActivity *userActivity API_AVAILABLE(macos(10.10));`

## category NSDocumentController (NSDeprecated)

```objc
@interface NSDocumentController(NSDeprecated)
```
- Declared in: `NSDocumentController.h`

- `- (nullable id)openDocumentWithContentsOfURL:(NSURL *)url display:(BOOL)displayDocument error:(NSError **)outError API_DEPRECATED("Use -openDocumentWithContentsOfURL:display:completionHandler: instead", macos(10.4,10.7));`
- `- (BOOL)reopenDocumentForURL:(nullable NSURL *)url withContentsOfURL:(NSURL *)contentsURL error:(NSError **)outError API_DEPRECATED("Use -reopenDocumentForURL:withContentsOfURL:display:completionHandler: instead", macos(10.4,10.7));`
- `- (nullable NSArray *)fileExtensionsFromType:(NSString *)typeName API_DEPRECATED("", macos(10.0,10.5));`
- `- (nullable NSString *)typeFromFileExtension:(NSString *)fileNameExtensionOrHFSFileType API_DEPRECATED("", macos(10.0,10.5));`
- `- (nullable id)documentForFileName:(NSString *)fileName API_DEPRECATED("", macos(10.0,10.4));`
- `- (nullable NSArray *)fileNamesFromRunningOpenPanel API_DEPRECATED("", macos(10.0,10.4));`
- `- (nullable id)makeDocumentWithContentsOfFile:(NSString *)fileName ofType:(NSString *)type API_DEPRECATED("", macos(10.0,10.4));`
- `- (nullable id)makeDocumentWithContentsOfURL:(NSURL *)url ofType:(null_unspecified NSString *)type API_DEPRECATED("", macos(10.0,10.4));`
- `- (nullable id)makeUntitledDocumentOfType:(NSString *)type API_DEPRECATED("", macos(10.0,10.4));`
- `- (nullable id)openDocumentWithContentsOfFile:(NSString *)fileName display:(BOOL)display API_DEPRECATED("", macos(10.0,10.4));`
- `- (nullable id)openDocumentWithContentsOfURL:(NSURL *)url display:(BOOL)display API_DEPRECATED("", macos(10.0,10.4));`
- `- (nullable id)openUntitledDocumentOfType:(NSString*)type display:(BOOL)display API_DEPRECATED("", macos(10.0,10.4));`
- `- (void)setShouldCreateUI:(BOOL)flag API_DEPRECATED("", macos(10.0,10.4));`
- `- (BOOL)shouldCreateUI API_DEPRECATED("", macos(10.0,10.4));`

## category NSDocumentController (NSWindowRestoration)

```objc
@interface NSDocumentController (NSWindowRestoration) <NSWindowRestoration>
```
- Declared in: `NSWindowRestoration.h`

## category NSFileManager (NSWorkspaceAuthorization)

```objc
@interface NSFileManager (NSWorkspaceAuthorization)
```
- Declared in: `NSWorkspace.h`

- `+ (instancetype)fileManagerWithAuthorization:(NSWorkspaceAuthorization *)authorization API_AVAILABLE(macos(10.14));`

## category NSFileWrapper (NSExtensions)

```objc
@interface NSFileWrapper(NSExtensions)
```
- Declared in: `NSFileWrapperExtensions.h`

- `@property (nullable, strong) NSImage *icon;`

## category NSFont (NSFont_Deprecated)

```objc
@interface NSFont (NSFont_Deprecated)
```
- Declared in: `NSFont.h`

- `- (NSGlyph)glyphWithName:(NSString *)name;`
- `- (NSRect)boundingRectForGlyph:(NSGlyph)glyph;`
- `- (NSSize)advancementForGlyph:(NSGlyph)glyph;`
- `- (void)getBoundingRects:(NSRectArray)bounds forGlyphs:(const NSGlyph *)glyphs count:(NSUInteger)glyphCount;`
- `- (void)getAdvancements:(NSSizeArray)advancements forGlyphs:(const NSGlyph *)glyphs count:(NSUInteger)glyphCount;`
- `- (void)getAdvancements:(NSSizeArray)advancements forPackedGlyphs:(const void *)packedGlyphs length:(NSUInteger)length;`
- `- (NSFont *)screenFontWithRenderingMode:(NSFontRenderingMode)renderingMode;`
- `@property (readonly, copy) NSFont *printerFont;`
- `@property (readonly, copy) NSFont *screenFont;`
- `@property (readonly) NSFontRenderingMode renderingMode;`

## category NSFont (NSFont_TextStyles)

```objc
@interface NSFont (NSFont_TextStyles)
```
- Declared in: `NSFont.h`

- `+ (NSFont *)preferredFontForTextStyle:(NSFontTextStyle)style options:(NSDictionary<NSFontTextStyleOptionKey, id> *)options API_AVAILABLE(macos(11.0));`

## category NSFontDescriptor (NSFontDescriptor_TextStyles)

```objc
@interface NSFontDescriptor (NSFontDescriptor_TextStyles)
```
- Declared in: `NSFontDescriptor.h`

- `+ (NSFontDescriptor *)preferredFontDescriptorForTextStyle:(NSFontTextStyle)style options:(NSDictionary<NSFontTextStyleOptionKey, id> *)options API_AVAILABLE(macos(11.0));`

## category NSFontManager (NSFontManagerMenuActionMethods)

```objc
@interface NSFontManager(NSFontManagerMenuActionMethods)
```
- Declared in: `NSFontManager.h`

- `- (BOOL)fontNamed:(NSString *)fName hasTraits:(NSFontTraitMask)someTraits;`
- `- (nullable NSArray<NSString *> *)availableFontNamesWithTraits:(NSFontTraitMask)someTraits;`
- `- (void)addFontTrait:(nullable id)sender;`
- `- (void)removeFontTrait:(nullable id)sender;`
- `- (void)modifyFontViaPanel:(nullable id)sender;`
- `- (void)modifyFont:(nullable id)sender;`
- `- (void)orderFrontFontPanel:(nullable id)sender;`
- `- (void)orderFrontStylesPanel:(nullable id)sender;`

## category NSFormCell (NSFormCellAttributedStringMethods)

```objc
@interface NSFormCell(NSFormCellAttributedStringMethods)
```
- Declared in: `NSFormCell.h`

- `@property (copy) NSAttributedString *attributedTitle;`

## category NSFormCell (NSKeyboardUI)

```objc
@interface NSFormCell(NSKeyboardUI)
```
- Declared in: `NSFormCell.h`

- `- (void)setTitleWithMnemonic:(null_unspecified NSString *)stringWithAmpersand API_DEPRECATED("", macos(10.0,10.8));`

## category NSGestureRecognizer (NSSubclassUse)

```objc
@interface NSGestureRecognizer (NSSubclassUse)
```
- Declared in: `NSGestureRecognizer.h`

- `- (void)reset;`
- `- (BOOL)canPreventGestureRecognizer:(NSGestureRecognizer *)preventedGestureRecognizer;`
- `- (BOOL)canBePreventedByGestureRecognizer:(NSGestureRecognizer *)preventingGestureRecognizer;`
- `- (BOOL)shouldRequireFailureOfGestureRecognizer:(NSGestureRecognizer *)otherGestureRecognizer;`
- `- (BOOL)shouldBeRequiredToFailByGestureRecognizer:(NSGestureRecognizer *)otherGestureRecognizer;`
- `- (void)mouseDown:(NSEvent *)event;`
- `- (void)rightMouseDown:(NSEvent *)event;`
- `- (void)otherMouseDown:(NSEvent *)event;`
- `- (void)mouseUp:(NSEvent *)event;`
- `- (void)rightMouseUp:(NSEvent *)event;`
- `- (void)otherMouseUp:(NSEvent *)event;`
- `- (void)mouseDragged:(NSEvent *)event;`
- `- (void)rightMouseDragged:(NSEvent *)event;`
- `- (void)otherMouseDragged:(NSEvent *)event;`
- `- (void)mouseCancelled:(NSEvent *)event API_AVAILABLE(macos(26.0)) NS_SWIFT_NAME(mouseCancelled(with:));`
- `- (void)keyDown:(NSEvent *)event;`
- `- (void)keyUp:(NSEvent *)event;`
- `- (void)flagsChanged:(NSEvent *)event;`
- `- (void)tabletPoint:(NSEvent *)event;`
- `- (void)magnifyWithEvent:(NSEvent *)event;`
- `- (void)rotateWithEvent:(NSEvent *)event;`
- `- (void)pressureChangeWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.10.3));`
- `- (void)touchesBeganWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.12.2));`
- `- (void)touchesMovedWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.12.2));`
- `- (void)touchesEndedWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.12.2));`
- `- (void)touchesCancelledWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.12.2));`
- `@property NSGestureRecognizerState state;`

## category NSGestureRecognizer (NSTouchBar)

```objc
@interface NSGestureRecognizer (NSTouchBar)
```
- Declared in: `NSGestureRecognizer.h`

- `@property NSTouchTypeMask allowedTouchTypes API_AVAILABLE(macos(10.12.2));`

## category NSGlyphInfo (NSGlyphInfo_Deprecated)

```objc
@interface NSGlyphInfo (NSGlyphInfo_Deprecated)
```
- Declared in: `NSGlyphInfo.h`

- `+ (nullable NSGlyphInfo *)glyphInfoWithGlyphName:(NSString *)glyphName forFont:(NSFont *)font baseString:(NSString *)string;`
- `+ (nullable NSGlyphInfo *)glyphInfoWithGlyph:(NSGlyph)glyph forFont:(NSFont *)font baseString:(NSString *)string;`
- `+ (nullable NSGlyphInfo *)glyphInfoWithCharacterIdentifier:(NSUInteger)cid collection:(NSCharacterCollection)characterCollection baseString:(NSString *)string ;`
- `@property (nullable, readonly, copy) NSString *glyphName;`
- `@property (readonly) NSUInteger characterIdentifier;`
- `@property (readonly) NSCharacterCollection characterCollection;`

## category NSGraphicsContext (NSGraphicsContextDeprecated)

```objc
@interface NSGraphicsContext (NSGraphicsContextDeprecated)
```
- Declared in: `NSGraphicsContext.h`

- `+ (void)setGraphicsState:(NSInteger)gState API_DEPRECATED("This method has no effect", macos(10.0,10.10));`
- `- (null_unspecified id)focusStack API_DEPRECATED("", macos(10.0,10.6));`
- `- (void)setFocusStack:(null_unspecified id)stack API_DEPRECATED("", macos(10.0,10.6));`
- `+ (NSGraphicsContext *)graphicsContextWithGraphicsPort:(void *)graphicsPort flipped:(BOOL)initialFlippedState API_DEPRECATED_WITH_REPLACEMENT("graphicsContextWithCGContext:flipped:", macos(10.0,10.14));`
- `+ (NSGraphicsContext *)graphicsContextWithWindow:(NSWindow *)window API_DEPRECATED("Add instances of NSView to display content in a window", macos(10.0,10.14));`
- `@property (readonly) void *graphicsPort NS_RETURNS_INNER_POINTER API_DEPRECATED_WITH_REPLACEMENT("CGContext", macos(10.0,10.14));`

## category NSGraphicsContext (NSGraphicsContext_RenderingOptions)

```objc
@interface NSGraphicsContext(NSGraphicsContext_RenderingOptions)
```
- Declared in: `NSGraphicsContext.h`

- `@property BOOL shouldAntialias;`
- `@property NSImageInterpolation imageInterpolation;`
- `@property NSPoint patternPhase;`
- `@property NSCompositingOperation compositingOperation;`
- `@property NSColorRenderingIntent colorRenderingIntent API_AVAILABLE(macos(10.5));`

## category NSGraphicsContext (NSQuartzCoreAdditions)

```objc
@interface NSGraphicsContext (NSQuartzCoreAdditions)
```
- Declared in: `NSGraphicsContext.h`

- `@property (nullable, readonly, strong) CIContext *CIContext;`

## category NSImage (Deprecated)

```objc
@interface NSImage (Deprecated)
```
- Declared in: `NSImage.h`

- `+ (NSArray<NSString *> *)imageUnfilteredFileTypes API_DEPRECATED("Use +imageUnfilteredTypes instead", macos(10.0, 10.10));`
- `+ (NSArray<NSPasteboardType> *)imageUnfilteredPasteboardTypes API_DEPRECATED("Use +imageUnfilteredTypes instead", macos(10.0, 10.10));`
- `+ (NSArray<NSString *> *)imageFileTypes API_DEPRECATED("Use +imageTypes instead", macos(10.0, 10.10));`
- `+ (NSArray<NSPasteboardType> *)imagePasteboardTypes API_DEPRECATED("Use +imageTypes instead", macos(10.0, 10.10));`
- `- (instancetype)initWithIconRef:(IconRef)iconRef API_DEPRECATED("Use -[NSWorkspace iconForFile:], -[NSWorkspace iconForFiles:], -[NSWorkspace iconForFileType:], or +[NSImage imageNamed:] instead.", macos(10.5, 11.0));`
- `- (null_unspecified NSImageRep *)bestRepresentationForDevice:(null_unspecified NSDictionary *)deviceDescription API_DEPRECATED("Use -[NSImage bestRepresentationForRect:context:hints:] instead. Any deviceDescription dictionary is also a valid hints dictionary.", macos(10.0, 10.6));`
- `- (void)lockFocus API_DEPRECATED("This method is incompatible with resolution-independent drawing and should not be used. Instead, use +[NSImage imageWithSize:flipped:drawingHandler:] to create a block-based image describing the desired image drawing, or use +[NSGraphicsContext graphicsContextWithBitmapImageRep:] to manipulate specific bitmap image representations.", macos(10.0, API_TO_BE_DEPRECATED));`
- `- (void)lockFocusFlipped:(BOOL)flipped API_DEPRECATED("This method is incompatible with resolution-independent drawing and should not be used. Instead, use +[NSImage imageWithSize:flipped:drawingHandler:] to create a block-based image describing the desired image drawing, or use +[NSGraphicsContext graphicsContextWithBitmapImageRep:] to manipulate specific bitmap image representations.", macos(10.6, API_TO_BE_DEPRECATED));`
- `- (void)unlockFocus API_DEPRECATED("This method is incompatible with resolution-independent drawing and should not be used. Instead, use +[NSImage imageWithSize:flipped:drawingHandler:] to create a block-based image describing the desired image drawing, or use +[NSGraphicsContext graphicsContextWithBitmapImageRep:] to manipulate specific bitmap image representations.", macos(10.0, API_TO_BE_DEPRECATED));`
- `- (void)setFlipped:(BOOL)flag API_DEPRECATED("The concept of flippedness for NSImage is deprecated. Please see the AppKit 10.6 release notes for a discussion of why and for how to replace existing usage.", macos(10.0, 10.6));`
- `- (BOOL)isFlipped API_DEPRECATED("The concept of flippedness for NSImage is deprecated. Please see the AppKit 10.6 release notes for a discussion of why and for how to replace existing usage.", macos(10.0, 10.6));`
- `- (void)setScalesWhenResized:(BOOL)flag API_DEPRECATED("You should be able to remove use of this method without any replacement. See 10.6 AppKit release notes for details.", macos(10.0, 10.6));`
- `- (BOOL)scalesWhenResized API_DEPRECATED("You should be able to remove use of this method without any replacement. See 10.6 AppKit release notes for details.", macos(10.0, 10.6));`
- `- (void)setDataRetained:(BOOL)flag API_DEPRECATED("You should be able to remove use of this method without any replacement. See 10.6 AppKit release notes for details.", macos(10.0, 10.6));`
- `- (BOOL)isDataRetained API_DEPRECATED("You should be able to remove use of this method without any replacement. See 10.6 AppKit release notes for details.", macos(10.0, 10.6));`
- `- (void)setCachedSeparately:(BOOL)flag API_DEPRECATED("You should be able to remove use of this method without any replacement. See 10.6 AppKit release notes for details.", macos(10.0, 10.6));`
- `- (BOOL)isCachedSeparately API_DEPRECATED("You should be able to remove use of this method without any replacement. See 10.6 AppKit release notes for details.", macos(10.0, 10.6));`
- `- (void)setCacheDepthMatchesImageDepth:(BOOL)flag API_DEPRECATED("You should be able to remove use of this method without any replacement. See 10.6 AppKit release notes for details.", macos(10.0, 10.6));`
- `- (BOOL)cacheDepthMatchesImageDepth API_DEPRECATED("You should be able to remove use of this method without any replacement. See 10.6 AppKit release notes for details.", macos(10.0, 10.6));`
- `- (void)dissolveToPoint:(NSPoint)point fraction:(CGFloat)fraction API_DEPRECATED("Use -drawAtPoint:... or -drawInRect:... methods instead", macos(10.0, 10.6));`
- `- (void)dissolveToPoint:(NSPoint)point fromRect:(NSRect)rect fraction:(CGFloat)fraction API_DEPRECATED("Use -drawAtPoint:... or -drawInRect:... methods instead", macos(10.0, 10.6));`
- `- (void)compositeToPoint:(NSPoint)point operation:(NSCompositingOperation)operation API_DEPRECATED("Use -drawAtPoint:... or -drawInRect:... methods instead", macos(10.0, 10.6));`
- `- (void)compositeToPoint:(NSPoint)point fromRect:(NSRect)rect operation:(NSCompositingOperation)operation API_DEPRECATED("Use -drawAtPoint:... or -drawInRect:... methods instead", macos(10.0, 10.6));`
- `- (void)compositeToPoint:(NSPoint)point operation:(NSCompositingOperation)operation fraction:(CGFloat)fraction API_DEPRECATED("Use -drawAtPoint:... or -drawInRect:... methods instead", macos(10.0, 10.6));`
- `- (void)compositeToPoint:(NSPoint)point fromRect:(NSRect)rect operation:(NSCompositingOperation)operation fraction:(CGFloat)fraction API_DEPRECATED("Use -drawAtPoint:... or -drawInRect:... methods instead", macos(10.0, 10.6));`
- `- (void)lockFocusOnRepresentation:(null_unspecified NSImageRep *)imageRepresentation API_DEPRECATED("Create an image using +[NSImage imageWithSize:flipped:drawingHandler:], and begin your custom drawing with -[NSImageRep drawInRect:] instead.", macos(10.0, 10.6));`
- `- (void)cancelIncrementalLoad API_DEPRECATED("This method does not perform any operation on 10.4 or later.", macos(10.0, 10.4));`

## category NSImageView (NSSymbolEffect)

```objc
@interface NSImageView (NSSymbolEffect)
```
- Declared in: `NSImageView.h`

- `- (void)addSymbolEffect:(NSSymbolEffect *)symbolEffect API_AVAILABLE(macos(14.0)) NS_REFINED_FOR_SWIFT;`
- `- (void)addSymbolEffect:(NSSymbolEffect *)symbolEffect options:(NSSymbolEffectOptions *)options API_AVAILABLE(macos(14.0)) NS_REFINED_FOR_SWIFT;`
- `- (void)addSymbolEffect:(NSSymbolEffect *)symbolEffect options:(NSSymbolEffectOptions *)options animated:(BOOL)animated API_AVAILABLE(macos(14.0)) NS_REFINED_FOR_SWIFT;`
- `- (void)removeSymbolEffectOfType:(NSSymbolEffect *)symbolEffect API_AVAILABLE(macos(14.0)) NS_REFINED_FOR_SWIFT;`
- `- (void)removeSymbolEffectOfType:(NSSymbolEffect *)symbolEffect options:(NSSymbolEffectOptions *)options API_AVAILABLE(macos(14.0)) NS_REFINED_FOR_SWIFT;`
- `- (void)removeSymbolEffectOfType:(NSSymbolEffect *)symbolEffect options:(NSSymbolEffectOptions *)options animated:(BOOL)animated API_AVAILABLE(macos(14.0)) NS_REFINED_FOR_SWIFT;`
- `- (void)removeAllSymbolEffects API_AVAILABLE(macos(14.0)) NS_REFINED_FOR_SWIFT;`
- `- (void)removeAllSymbolEffectsWithOptions:(NSSymbolEffectOptions *)options API_AVAILABLE(macos(14.0)) NS_REFINED_FOR_SWIFT;`
- `- (void)removeAllSymbolEffectsWithOptions:(NSSymbolEffectOptions *)options animated:(BOOL)animated API_AVAILABLE(macos(14.0)) NS_REFINED_FOR_SWIFT;`
- `- (void)setSymbolImage:(NSImage *)symbolImage withContentTransition:(NSSymbolContentTransition *)transition API_AVAILABLE(macos(14.0)) NS_REFINED_FOR_SWIFT;`
- `- (void)setSymbolImage:(NSImage *)symbolImage withContentTransition:(NSSymbolContentTransition *)transition options:(NSSymbolEffectOptions *)options API_AVAILABLE(macos(14.0)) NS_REFINED_FOR_SWIFT;`

## category NSIndexPath (NSCollectionViewAdditions)

```objc
@interface NSIndexPath (NSCollectionViewAdditions)
```
- Declared in: `NSCollectionView.h`

- `+ (NSIndexPath *)indexPathForItem:(NSInteger)item inSection:(NSInteger)section API_AVAILABLE(macos(10.11));`
- `@property (readonly) NSInteger item API_AVAILABLE(macos(10.11));`
- `@property (readonly) NSInteger section API_AVAILABLE(macos(10.11));`

## category NSItemProvider (NSCloudKitSharing)

```objc
@interface NSItemProvider (NSCloudKitSharing)
```
- Declared in: `NSSharingService.h`

- `- (void)registerCloudKitShareWithPreparationHandler:(void (^_Nonnull)(void (^ _Nonnull preparationCompletionHandler)(CKShare * _Nullable, CKContainer * _Nullable, NSError * _Nullable)))preparationHandler API_AVAILABLE(macos(10.12));`
- `- (void)registerCloudKitShare:(CKShare *)share container:(CKContainer *)container API_AVAILABLE(macos(10.12));`

## category NSItemProvider (NSItemSourceInfo)

```objc
@interface NSItemProvider (NSItemSourceInfo)
```
- Declared in: `NSItemProvider.h`

- `@property(readonly) NSRect sourceFrame API_AVAILABLE(macos(10.10));`
- `@property(readonly) NSRect containerFrame API_AVAILABLE(macos(10.10));`
- `@property(readonly) NSSize preferredPresentationSize API_AVAILABLE(macos(10.10));`

## category NSLayoutConstraint (NSIdentifier)

```objc
@interface NSLayoutConstraint (NSIdentifier)
```
- Declared in: `NSLayoutConstraint.h`

- `@property (nullable, copy) NSString *identifier API_AVAILABLE(macos(10.7), ios(7.0));`

## category NSLayoutManager (NSGlyphGeneration)

```objc
@interface NSLayoutManager (NSGlyphGeneration) <NSGlyphStorage>
```
- Declared in: `NSLayoutManager.h`

- `@property (strong) NSGlyphGenerator *glyphGenerator;`

## category NSLayoutManager (NSLayoutManagerDeprecated)

```objc
@interface NSLayoutManager (NSLayoutManagerDeprecated)
```
- Declared in: `NSLayoutManager.h`

- `- (NSGlyph)glyphAtIndex:(NSUInteger)glyphIndex isValidIndex:(nullable BOOL *)isValidIndex;`
- `- (NSGlyph)glyphAtIndex:(NSUInteger)glyphIndex;`
- `- (nullable NSRectArray)rectArrayForCharacterRange:(NSRange)charRange withinSelectedCharacterRange:(NSRange)selCharRange inTextContainer:(NSTextContainer *)container rectCount:(NSUInteger *)rectCount NS_RETURNS_INNER_POINTER;`
- `- (nullable NSRectArray)rectArrayForGlyphRange:(NSRange)glyphRange withinSelectedGlyphRange:(NSRange)selGlyphRange inTextContainer:(NSTextContainer *)container rectCount:(NSUInteger *)rectCount NS_RETURNS_INNER_POINTER;`
- `- (NSFont *)substituteFontForFont:(NSFont *)originalFont API_DEPRECATED("", macos(10.0,10.11));`
- `- (void)insertGlyphs:(const NSGlyph *)glyphs length:(NSUInteger)length forStartingGlyphAtIndex:(NSUInteger)glyphIndex characterIndex:(NSUInteger)charIndex API_DEPRECATED("Use -setGlyphs:properties:characterIndexes:font:forGlyphRange instead", macos(10.0,10.11));`
- `- (void)insertGlyph:(NSGlyph)glyph atGlyphIndex:(NSUInteger)glyphIndex characterIndex:(NSUInteger)charIndex API_DEPRECATED("Use -setGlyphs:properties:characterIndexes:font:forGlyphRange instead", macos(10.0,10.11));`
- `- (void)replaceGlyphAtIndex:(NSUInteger)glyphIndex withGlyph:(NSGlyph)newGlyph API_DEPRECATED("Use -setGlyphs:properties:characterIndexes:font:forGlyphRange instead", macos(10.0,10.11));`
- `- (void)deleteGlyphsInRange:(NSRange)glyphRange API_DEPRECATED("Use -setGlyphs:properties:characterIndexes:font:forGlyphRange instead", macos(10.0,10.11));`
- `- (void)setCharacterIndex:(NSUInteger)charIndex forGlyphAtIndex:(NSUInteger)glyphIndex API_DEPRECATED("Use -setGlyphs:properties:characterIndexes:font:forGlyphRange instead", macos(10.0,10.11));`
- `- (void)setIntAttribute:(NSInteger)attributeTag value:(NSInteger)val forGlyphAtIndex:(NSUInteger)glyphIndex API_DEPRECATED("Use -setGlyphs:properties:characterIndexes:font:forGlyphRange instead", macos(10.0,10.11));`
- `- (void)invalidateGlyphsOnLayoutInvalidationForGlyphRange:(NSRange)glyphRange API_DEPRECATED("Use -setGlyphs:properties:characterIndexes:font:forGlyphRange instead", macos(10.5,10.11));`
- `- (NSInteger)intAttribute:(NSInteger)attributeTag forGlyphAtIndex:(NSUInteger)glyphIndex API_DEPRECATED("Use -getGlyphsInRange:glyphs:properties:characterIndexes:bidiLevels: instead", macos(10.0,10.11));`
- `- (NSUInteger)getGlyphsInRange:(NSRange)glyphRange glyphs:(nullable NSGlyph *)glyphBuffer characterIndexes:(nullable NSUInteger *)charIndexBuffer glyphInscriptions:(nullable NSGlyphInscription *)inscribeBuffer elasticBits:(nullable BOOL *)elasticBuffer API_DEPRECATED("Use -getGlyphsInRange:glyphs:properties:characterIndexes:bidiLevels: instead", macos(10.0,10.11));`
- `- (NSUInteger)getGlyphsInRange:(NSRange)glyphRange glyphs:(nullable NSGlyph *)glyphBuffer characterIndexes:(nullable NSUInteger *)charIndexBuffer glyphInscriptions:(nullable NSGlyphInscription *)inscribeBuffer elasticBits:(nullable BOOL *)elasticBuffer bidiLevels:(nullable unsigned char *)bidiLevelBuffer API_DEPRECATED("Use -getGlyphsInRange:glyphs:properties:characterIndexes:bidiLevels: instead", macos(10.0,10.11));`
- `- (NSUInteger)getGlyphs:(nullable NSGlyph *)glyphArray range:(NSRange)glyphRange API_DEPRECATED("Use -getGlyphsInRange:glyphs:properties:characterIndexes:bidiLevels: instead", macos(10.0,10.11));`
- `- (void)invalidateLayoutForCharacterRange:(NSRange)charRange isSoft:(BOOL)flag actualCharacterRange:(nullable NSRangePointer)actualCharRange API_DEPRECATED("Use -invalidateLayoutForCharacterRange:actualCharacterRange: instead", macos(10.0,10.11));`
- `- (void)textStorage:(NSTextStorage *)str edited:(NSTextStorageEditedOptions)editedMask range:(NSRange)newCharRange changeInLength:(NSInteger)delta invalidatedRange:(NSRange)invalidatedCharRange API_DEPRECATED("Use -processEditingForTextStorage:edited:range:changeInLength:invalidatedRange: instead", macos(10.0,10.11));`
- `- (void)setLocations:(NSPointArray)locations startingGlyphIndexes:(NSUInteger *)glyphIndexes count:(NSUInteger)count forGlyphRange:(NSRange)glyphRange API_DEPRECATED("Use -setLocation:forStartOfGlyphRange: instead", macos(10.5,10.11));`
- `- (void)showPackedGlyphs:(char *)glyphs length:(NSUInteger)glyphLen glyphRange:(NSRange)glyphRange atPoint:(NSPoint)point font:(NSFont *)font color:(NSColor *)color printingAdjustment:(NSSize)printingAdjustment API_DEPRECATED("Use -showCGGlyphs:positions:count:font:matrix:attributes:inContext: instead", macos(10.0,10.7));`
- `- (void)showCGGlyphs:(const CGGlyph *)glyphs positions:(const NSPoint *)positions count:(NSUInteger)glyphCount font:(NSFont *)font matrix:(NSAffineTransform *)textMatrix attributes:(NSDictionary<NSAttributedStringKey, id> *)attributes inContext:(NSGraphicsContext *)graphicsContext API_DEPRECATED_WITH_REPLACEMENT("showCGGlyphs:positions:count:font:textMatrix:attributes:inContext:", macos(10.7,10.15), ios(7.0,13.0), tvos(9.0,13.0)) API_UNAVAILABLE(macCatalyst);`
- `@property BOOL usesScreenFonts API_DEPRECATED("", macos(10.0,10.11));`
- `@property float hyphenationFactor API_DEPRECATED("Please use usesDefaultHyphenation or -[NSParagraphStyle hyphenationFactor] instead.", macos(10.0,10.15), ios(7.0,13.0), tvos(9.0,13.0)) API_UNAVAILABLE(macCatalyst);`

## category NSLayoutManager (NSTextViewSupport)

```objc
@interface NSLayoutManager (NSTextViewSupport)
```
- Declared in: `NSLayoutManager.h`

- `- (NSArray<NSRulerMarker *> *)rulerMarkersForTextView:(NSTextView *)view paragraphStyle:(NSParagraphStyle *)style ruler:(NSRulerView *)ruler;`
- `- (nullable __kindof NSView *)rulerAccessoryViewForTextView:(NSTextView *)view paragraphStyle:(NSParagraphStyle *)style ruler:(NSRulerView *)ruler enabled:(BOOL)isEnabled;`
- `- (BOOL)layoutManagerOwnsFirstResponderInWindow:(NSWindow *)window;`
- `@property (nullable, readonly, assign) NSTextView *firstTextView;`
- `@property (nullable, readonly, assign) NSTextView *textViewForBeginningOfSelection;`

## category NSManagedObjectContext (NSEditorAndEditorRegistrationConformance)

```objc
@interface NSManagedObjectContext (NSEditorAndEditorRegistrationConformance) <NSEditor, NSEditorRegistration>
```
- Declared in: `NSKeyValueBinding.h`

## category NSMatrix (NSKeyboardUI)

```objc
@interface NSMatrix(NSKeyboardUI)
```
- Declared in: `NSMatrix.h`

- `@property BOOL tabKeyTraversesCells;`
- `@property (nullable, strong) __kindof NSCell *keyCell;`

## category NSMenu (NSDeprecated)

```objc
@interface NSMenu (NSDeprecated)
```
- Declared in: `NSMenu.h`

- `- (void)setMenuRepresentation:(null_unspecified id)menuRep API_DEPRECATED("", macos(10.0,10.2));`
- `- (null_unspecified id)menuRepresentation API_DEPRECATED("", macos(10.0,10.2));`
- `- (void)setContextMenuRepresentation:(null_unspecified id)menuRep API_DEPRECATED("", macos(10.0,10.2));`
- `- (null_unspecified id)contextMenuRepresentation API_DEPRECATED("", macos(10.0,10.2));`
- `- (void)setTearOffMenuRepresentation:(null_unspecified id)menuRep API_DEPRECATED("", macos(10.0,10.2));`
- `- (null_unspecified id)tearOffMenuRepresentation API_DEPRECATED("", macos(10.0,10.2));`
- `+ (null_unspecified NSZone *)menuZone API_DEPRECATED("", macos(10.0,10.11));`
- `+ (void)setMenuZone:(null_unspecified NSZone *)zone API_DEPRECATED("", macos(10.0,10.2));`
- `- (null_unspecified NSMenu *)attachedMenu API_DEPRECATED("", macos(10.0,10.2));`
- `- (BOOL)isAttached API_DEPRECATED("", macos(10.0,10.2));`
- `- (void)sizeToFit API_DEPRECATED("", macos(10.0,10.2));`
- `- (NSPoint)locationForSubmenu:(null_unspecified NSMenu *)submenu API_DEPRECATED("", macos(10.0,10.2));`
- `- (void)helpRequested:(NSEvent *)eventPtr API_DEPRECATED("", macos(10.0,10.11));`
- `@property BOOL menuChangedMessagesEnabled API_DEPRECATED("", macos(10.0,10.11));`
- `@property (getter=isTornOff, readonly) BOOL tornOff API_DEPRECATED("", macos(10.0,10.11));`

## category NSMenu (NSMenuPropertiesToUpdate)

```objc
@interface NSMenu (NSMenuPropertiesToUpdate)
```
- Declared in: `NSMenu.h`

- `@property (readonly) NSMenuProperties propertiesToUpdate API_AVAILABLE(macos(10.6));`

## category NSMenu (NSPaletteMenus)

```objc
@interface NSMenu (NSPaletteMenus)
```
- Declared in: `NSMenu.h`

- `+ (instancetype)paletteMenuWithColors:(NSArray<NSColor *> *)colors titles:(NSArray<NSString *> *)itemTitles selectionHandler:(nullable void (^)(NSMenu *))onSelectionChange API_AVAILABLE(macos(14.0)) NS_REFINED_FOR_SWIFT;`
- `+ (instancetype)paletteMenuWithColors:(NSArray<NSColor *> *)colors titles:(NSArray<NSString *> *)itemTitles templateImage:(NSImage *)image selectionHandler:(nullable void (^)(NSMenu *))onSelectionChange API_AVAILABLE(macos(14.0)) NS_REFINED_FOR_SWIFT;`
- `@property NSMenuPresentationStyle presentationStyle API_AVAILABLE(macos(14.0));`
- `@property NSMenuSelectionMode selectionMode API_AVAILABLE(macos(14.0));`
- `@property (copy) NSArray<NSMenuItem *> *selectedItems API_AVAILABLE(macos(14.0));`

## category NSMenu (NSSubmenuAction)

```objc
@interface NSMenu (NSSubmenuAction)
```
- Declared in: `NSMenu.h`

- `- (void)submenuAction:(nullable id)sender;`

## category NSMenuItem (NSDeprecated)

```objc
@interface NSMenuItem (NSDeprecated)
```
- Declared in: `NSMenuItem.h`

- `- (void)setMnemonicLocation:(NSUInteger)location API_DEPRECATED("", macos(10.0,10.6));`
- `- (NSUInteger)mnemonicLocation API_DEPRECATED("", macos(10.0,10.6));`
- `- (null_unspecified NSString *)mnemonic API_DEPRECATED("", macos(10.0,10.6));`
- `- (void)setTitleWithMnemonic:(NSString *)stringWithAmpersand API_DEPRECATED_WITH_REPLACEMENT("setTitle:", macos(10.0,10.13));`

## category NSMutableAttributedString (NSAttributedStringAppKitAttributeFixing)

```objc
@interface NSMutableAttributedString (NSAttributedStringAppKitAttributeFixing)
```
- Declared in: `NSAttributedString.h`

- `- (void)fixFontAttributeInRange:(NSRange)range;`
- `- (void)fixParagraphStyleAttributeInRange:(NSRange)range;`
- `- (void)fixAttachmentAttributeInRange:(NSRange)range;`

## category NSMutableAttributedString (NSAttributedStringAttributeFixing)

```objc
@interface NSMutableAttributedString (NSAttributedStringAttributeFixing)
```
- Declared in: `NSAttributedString.h`

- `- (void)fixAttributesInRange:(NSRange)range API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`

## category NSMutableAttributedString (NSDeprecatedKitAdditions)

```objc
@interface NSMutableAttributedString (NSDeprecatedKitAdditions)
```
- Declared in: `NSAttributedString.h`

- `- (BOOL)readFromURL:(NSURL *)url options:(NSDictionary *)options documentAttributes:(NSDictionary* _Nullable * _Nullable)dict API_DEPRECATED("Use -readFromURL:options:documentAttributes:error: instead", macos(10.0,10.11));`
- `- (BOOL)readFromData:(NSData *)data options:(NSDictionary *)options documentAttributes:(NSDictionary* _Nullable * _Nullable)dict API_DEPRECATED("Use -readFromData:options:documentAttributes:error: instead", macos(10.0,10.11));`

## category NSMutableAttributedString (NSMutableAttributedStringAppKitAdditions)

```objc
@interface NSMutableAttributedString (NSMutableAttributedStringAppKitAdditions)
```
- Declared in: `NSAttributedString.h`

- `- (void)superscriptRange:(NSRange)range;`
- `- (void)subscriptRange:(NSRange)range;`
- `- (void)unscriptRange:(NSRange)range;`
- `- (void)applyFontTraits:(NSFontTraitMask)traitMask range:(NSRange)range;`
- `- (void)setAlignment:(NSTextAlignment)alignment range:(NSRange)range;`
- `- (void)setBaseWritingDirection:(NSWritingDirection)writingDirection range:(NSRange)range;`

## category NSMutableAttributedString (NSMutableAttributedStringAttachmentConveniences)

```objc
@interface NSMutableAttributedString (NSMutableAttributedStringAttachmentConveniences)
```
- Declared in: `NSTextAttachment.h`

- `- (void)updateAttachmentsFromPath:(NSString *)path;`

## category NSMutableAttributedString (NSMutableAttributedStringDocumentFormats)

```objc
@interface NSMutableAttributedString (NSMutableAttributedStringDocumentFormats)
```
- Declared in: `NSAttributedString.h`

- `- (BOOL)readFromURL:(NSURL *)url options:(NSDictionary<NSAttributedStringDocumentReadingOptionKey, id> *)opts documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> * __nullable * __nullable)dict error:(NSError **)error API_AVAILABLE(macosx(10.5), ios(9.0), watchos(2.0), tvos(9.0));`
- `- (BOOL)readFromData:(NSData *)data options:(NSDictionary<NSAttributedStringDocumentReadingOptionKey, id> *)opts documentAttributes:(NSDictionary<NSAttributedStringDocumentAttributeKey, id> * __nullable * __nullable)dict error:(NSError **)error API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`

## category NSNib (NSDeprecated)

```objc
@interface NSNib (NSDeprecated)
```
- Declared in: `NSNib.h`

- `- (null_unspecified id)initWithContentsOfURL:(null_unspecified NSURL *)nibFileURL API_DEPRECATED("", macos(10.0,10.8));`
- `- (BOOL)instantiateNibWithExternalNameTable:(null_unspecified NSDictionary *)externalNameTable API_DEPRECATED("", macos(10.0,10.8));`
- `- (BOOL)instantiateNibWithOwner:(null_unspecified id)owner topLevelObjects:(NSArray * _Null_unspecified* _Null_unspecified)topLevelObjects API_DEPRECATED("", macos(10.3,10.8));`

## category NSObject (NSAccessibility)

```objc
@interface NSObject (NSAccessibility)
```
- Declared in: `NSAccessibility.h`

- `- (NSArray<NSAccessibilityAttributeName> *)accessibilityAttributeNames API_DEPRECATED("Use the NSAccessibility protocol methods instead (see NSAccessibilityProtocols.h)", macos(10.1,10.10));`
- `- (nullable id)accessibilityAttributeValue:(NSAccessibilityAttributeName)attribute API_DEPRECATED("Use the NSAccessibility protocol methods instead (see NSAccessibilityProtocols.h)", macos(10.1,10.10));`
- `- (BOOL)accessibilityIsAttributeSettable:(NSAccessibilityAttributeName)attribute API_DEPRECATED("Use the NSAccessibility protocol methods instead (see NSAccessibilityProtocols.h)", macos(10.1,10.10));`
- `- (void)accessibilitySetValue:(nullable id)value forAttribute:(NSAccessibilityAttributeName)attribute API_DEPRECATED("Use the NSAccessibility protocol methods instead (see NSAccessibilityProtocols.h)", macos(10.1,10.10));`
- `- (NSArray<NSAccessibilityParameterizedAttributeName> *)accessibilityParameterizedAttributeNames API_DEPRECATED("Use the NSAccessibility protocol methods instead (see NSAccessibilityProtocols.h)", macos(10.1,10.10));`
- `- (nullable id)accessibilityAttributeValue:(NSAccessibilityParameterizedAttributeName)attribute forParameter:(nullable id)parameter API_DEPRECATED("Use the NSAccessibility protocol methods instead (see NSAccessibilityProtocols.h)", macos(10.1,10.10));`
- `- (NSArray<NSAccessibilityActionName> *)accessibilityActionNames API_DEPRECATED("Use the NSAccessibility protocol methods instead (see NSAccessibilityProtocols.h)", macos(10.1,10.10));`
- `- (nullable NSString *)accessibilityActionDescription:(NSAccessibilityActionName)action API_DEPRECATED("Use the NSAccessibility protocol methods instead (see NSAccessibilityProtocols.h)", macos(10.1,10.10));`
- `- (void)accessibilityPerformAction:(NSAccessibilityActionName)action API_DEPRECATED("Use the NSAccessibility protocol methods instead (see NSAccessibilityProtocols.h)", macos(10.1,10.10));`
- `- (BOOL)accessibilityIsIgnored API_DEPRECATED("Use isAccessibilityElement instead", macos(10.1,10.10));`
- `- (nullable id)accessibilityHitTest:(NSPoint)point;`
- `- (NSUInteger)accessibilityIndexOfChild:(id)child;`
- `- (NSUInteger)accessibilityArrayAttributeCount:(NSAccessibilityAttributeName)attribute;`
- `- (NSArray *)accessibilityArrayAttributeValues:(NSAccessibilityAttributeName)attribute index:(NSUInteger)index maxCount:(NSUInteger)maxCount;`
- `@property (nullable, readonly, strong) id accessibilityFocusedUIElement;`
- `@property (readonly) BOOL accessibilityNotifiesWhenDestroyed API_AVAILABLE(macos(10.9));`

## category NSObject (NSAccessibilityAdditions)

```objc
@interface NSObject (NSAccessibilityAdditions)
```
- Declared in: `NSAccessibility.h`

- `- (BOOL)accessibilitySetOverrideValue:(nullable id)value forAttribute:(NSAccessibilityAttributeName)attribute API_DEPRECATED("Use the NSAccessibility protocol methods instead (see NSAccessibilityProtocols.h)", macos(10.1,10.10));`

## category NSObject (NSApplicationScriptingDelegation)

```objc
@interface NSObject(NSApplicationScriptingDelegation)
```
- Declared in: `NSApplicationScripting.h`

- `- (BOOL)application:(NSApplication *)sender delegateHandlesKey:(NSString *)key API_DEPRECATED("This is now an optional method of the NSApplicationDelegate protocol.", macos(10.0, 11.0));`

## category NSObject (NSColorPanelResponderMethod)

```objc
@interface NSObject(NSColorPanelResponderMethod)
```
- Declared in: `NSColorPanel.h`

- `- (void)changeColor:(nullable id)sender API_DEPRECATED("This is now a method of the NSColorChanging protocol.", macos(10.0, 11.0));`

## category NSObject (NSControlSubclassNotifications)

```objc
@interface NSObject(NSControlSubclassNotifications)
```
- Declared in: `NSControl.h`

- `- (void)controlTextDidBeginEditing:(NSNotification *)obj API_DEPRECATED("This is now an optional method of the NSControlTextEditingDelegate protocol.", macos(10.0, 11.0));`
- `- (void)controlTextDidEndEditing:(NSNotification *)obj API_DEPRECATED("This is now an optional method of the NSControlTextEditingDelegate protocol.", macos(10.0, 11.0));`
- `- (void)controlTextDidChange:(NSNotification *)obj API_DEPRECATED("This is now an optional method of the NSControlTextEditingDelegate protocol.", macos(10.0, 11.0));`

## category NSObject (NSDeprecatedTextStorageDelegateInterface)

```objc
@interface NSObject (NSDeprecatedTextStorageDelegateInterface)
```
- Declared in: `NSTextStorage.h`

- `- (void)textStorageWillProcessEditing:(NSNotification *)notification API_DEPRECATED("Use -textStorage:willProcessEditing:range:changeInLength: instead.", macos(10.0,10.11));`
- `- (void)textStorageDidProcessEditing:(NSNotification *)notification API_DEPRECATED("Use -textStorage:didProcessEditing:range:changeInLength: instead.", macos(10.0,10.11));`

## category NSObject (NSDraggingSourceDeprecated)

```objc
@interface NSObject(NSDraggingSourceDeprecated)
```
- Declared in: `NSDragging.h`

- `- (nullable NSArray<NSString *> *)namesOfPromisedFilesDroppedAtDestination:(NSURL *)dropDestination API_DEPRECATED("Use NSFilePromiseProvider objects instead", macos(10.0,10.13));`
- `- (NSDragOperation)draggingSourceOperationMaskForLocal:(BOOL)flag API_DEPRECATED("Use -draggingSession:sourceOperationMaskForDraggingContext: instead", macos(10.0,10.7));`
- `- (void)draggedImage:(null_unspecified NSImage *)image beganAt:(NSPoint)screenPoint API_DEPRECATED("Use -draggingSession:willBeginAtPoint: instead", macos(10.0,10.7));`
- `- (void)draggedImage:(null_unspecified NSImage *)image endedAt:(NSPoint)screenPoint operation:(NSDragOperation)operation API_DEPRECATED("Use -draggingSession:endedAtPoint:operation: instead", macos(10.0,10.7));`
- `- (void)draggedImage:(null_unspecified NSImage *)image movedTo:(NSPoint)screenPoint API_DEPRECATED("Use -draggingSession:movedToPoint: instead", macos(10.0,10.7));`
- `- (BOOL)ignoreModifierKeysWhileDragging API_DEPRECATED("Use -ignoreModifierKeysForDraggingSession: instead", macos(10.0,10.7));`
- `- (void)draggedImage:(null_unspecified NSImage *)image endedAt:(NSPoint)screenPoint deposited:(BOOL)flag DEPRECATED_IN_MAC_OS_X_VERSION_10_1_AND_LATER;`

## category NSObject (NSEditor)

```objc
@interface NSObject (NSEditor)
```
- Declared in: `NSKeyValueBinding.h`

- `- (void)discardEditing API_DEPRECATED("This is now a method of the NSEditor protocol.", macos(10.0, 11.0));`
- `- (BOOL)commitEditing API_DEPRECATED("This is now a method of the NSEditor protocol.", macos(10.0, 11.0));`
- `- (void)commitEditingWithDelegate:(nullable id)delegate didCommitSelector:(nullable SEL)didCommitSelector contextInfo:(nullable void *)contextInfo API_DEPRECATED("This is now a method of the NSEditor protocol.", macos(10.0, 11.0));`
- `- (BOOL)commitEditingAndReturnError:(NSError **)error API_DEPRECATED("This is now a method of the NSEditor protocol.", macos(10.7, 11.0));`

## category NSObject (NSEditorRegistration)

```objc
@interface NSObject (NSEditorRegistration)
```
- Declared in: `NSKeyValueBinding.h`

- `- (void)objectDidBeginEditing:(id<NSEditor>)editor API_DEPRECATED("This is now a method of the NSEditorRegistration protocol.", macos(10.0, 11.0));`
- `- (void)objectDidEndEditing:(id<NSEditor>)editor API_DEPRECATED("This is now a method of the NSEditorRegistration protocol.", macos(10.0, 11.0));`

## category NSObject (NSFontManagerDelegate)

```objc
@interface NSObject(NSFontManagerDelegate)
```
- Declared in: `NSFontManager.h`

- `- (BOOL)fontManager:(id)sender willIncludeFont:(NSString *)fontName API_DEPRECATED("Use NSFontCollection for providing filtered font lists", macos(10.0,10.11));`

## category NSObject (NSFontManagerResponderMethod)

```objc
@interface NSObject(NSFontManagerResponderMethod)
```
- Declared in: `NSFontManager.h`

- `- (void)changeFont:(nullable id)sender API_DEPRECATED("This is now an optional method of the NSFontChanging protocol.", macos(10.0, 11.0));`

## category NSObject (NSFontPanelValidationAdditions)

```objc
@interface NSObject (NSFontPanelValidationAdditions)
```
- Declared in: `NSFontPanel.h`

- `- (NSFontPanelModeMask)validModesForFontPanel:(NSFontPanel *)fontPanel API_DEPRECATED("This is now an optional method of the NSFontChanging protocol.", macos(10.0, 11.0));`

## category NSObject (NSKeyValueBindingCreation)

```objc
@interface NSObject (NSKeyValueBindingCreation)
```
- Declared in: `NSKeyValueBinding.h`

- `+ (void)exposeBinding:(NSBindingName)binding;`
- `- (nullable Class)valueClassForBinding:(NSBindingName)binding;`
- `- (void)bind:(NSBindingName)binding toObject:(id)observable withKeyPath:(NSString *)keyPath options:(nullable NSDictionary<NSBindingOption, id> *)options;`
- `- (void)unbind:(NSBindingName)binding;`
- `- (nullable NSDictionary<NSBindingInfoKey, id> *)infoForBinding:(NSBindingName)binding;`
- `- (NSArray<NSAttributeDescription *> *)optionDescriptionsForBinding:(NSBindingName)binding API_AVAILABLE(macos(10.5));`
- `@property (readonly, copy) NSArray<NSBindingName> *exposedBindings;`

## category NSObject (NSLayerDelegateContentsScaleUpdating)

```objc
@interface NSObject (NSLayerDelegateContentsScaleUpdating)
```
- Declared in: `NSView.h`

- `- (BOOL)layer:(CALayer *)layer shouldInheritContentsScale:(CGFloat)newScale fromWindow:(NSWindow *)window API_DEPRECATED("This is now a method of the NSViewLayerContentScaleDelegate protocol.", macos(10.7, 11.0));`

## category NSObject (NSMenuValidation)

```objc
@interface NSObject (NSMenuValidation)
```
- Declared in: `NSMenu.h`

- `- (BOOL)validateMenuItem:(NSMenuItem *)menuItem API_DEPRECATED("This is now a method of the NSMenuItemValidation protocol.", macos(10.0, 11.0));`

## category NSObject (NSNibAwaking)

```objc
@interface NSObject (NSNibAwaking)
```
- Declared in: `NSNibLoading.h`

- `- (void)awakeFromNib;`
- `- (void)prepareForInterfaceBuilder API_AVAILABLE(macos(10.10));`

## category NSObject (NSPasteboardOwner)

```objc
@interface NSObject(NSPasteboardOwner)
```
- Declared in: `NSPasteboard.h`

- `- (void)pasteboard:(NSPasteboard *)sender provideDataForType:(NSPasteboardType)type API_DEPRECATED("This is now a method of the NSPasteboardTypeOwner protocol.", macos(10.0, 11.0));`
- `- (void)pasteboardChangedOwner:(NSPasteboard *)sender API_DEPRECATED("This is now an optional method of the NSPasteboardTypeOwner protocol.", macos(10.0, 11.0));`

## category NSObject (NSPlaceholders)

```objc
@interface NSObject (NSPlaceholders)
```
- Declared in: `NSKeyValueBinding.h`

- `+ (void)setDefaultPlaceholder:(nullable id)placeholder forMarker:(nullable id)marker withBinding:(NSBindingName)binding API_DEPRECATED_WITH_REPLACEMENT("+[NSBindingSelectionMarker setDefaultPlaceholder:forMarker:onClass:withBinding:]", macos(10.0, 11.0));`
- `+ (nullable id)defaultPlaceholderForMarker:(nullable id)marker withBinding:(NSBindingName)binding API_DEPRECATED_WITH_REPLACEMENT("+[NSBindingSelectionMarker defaultPlaceholderForMarker:onClass:withBinding:]", macos(10.0, 11.0));`

## category NSObject (NSSavePanelDelegateDeprecated)

```objc
@interface NSObject(NSSavePanelDelegateDeprecated)
```
- Declared in: `NSSavePanel.h`

- `- (BOOL)panel:(id)sender isValidFilename:(NSString *)filename API_DEPRECATED("Use -panel:validateURL:error: instead", macos(10.0,10.6));`
- `- (void)panel:(id)sender directoryDidChange:(NSString *)path API_DEPRECATED("Use -panel:didChangeToDirectoryURL: instead", macos(10.3,10.6));`
- `- (NSComparisonResult)panel:(id)sender compareFilename:(NSString *)name1 with:(NSString *)name2 caseSensitive:(BOOL)caseSensitive API_DEPRECATED("Filenames in the save panel should not have a custom sort. This method is never called on 10.14, and rarely called after 10.6", macos(10.0,10.6));`
- `- (BOOL)panel:(id)sender shouldShowFilename:(NSString *)filename API_DEPRECATED("Use -panel:shouldEnableURL: instead", macos(10.0,10.6));`

## category NSObject (NSTableViewDataSourceDeprecated)

```objc
@interface NSObject(NSTableViewDataSourceDeprecated)
```
- Declared in: `NSTableView.h`

- `- (BOOL)tableView:(NSTableView *)tableView writeRows:(NSArray *)rows toPasteboard:(NSPasteboard *)pboard API_DEPRECATED("", macos(10.0,10.4));`

## category NSObject (NSToolTipOwner)

```objc
@interface NSObject(NSToolTipOwner)
```
- Declared in: `NSView.h`

- `- (NSString *)view:(NSView *)view stringForToolTip:(NSToolTipTag)tag point:(NSPoint)point userData:(nullable void *)data API_DEPRECATED("This is now a method of the NSViewToolTipOwner protocol.", macos(10.0, 11.0));`

## category NSObject (NSToolbarItemValidation)

```objc
@interface NSObject (NSToolbarItemValidation)
```
- Declared in: `NSToolbarItem.h`

- `- (BOOL)validateToolbarItem:(NSToolbarItem *)item API_DEPRECATED("This is now a method of the NSToolbarItemValidation protocol.", macos(10.0, 11.0));`

## category NSObjectController (NSManagedController)

```objc
@interface NSObjectController (NSManagedController)
```
- Declared in: `NSObjectController.h`

- `- (BOOL)fetchWithRequest:(nullable NSFetchRequest *)fetchRequest merge:(BOOL)merge error:(NSError **)error;`
- `- (IBAction)fetch:(nullable id)sender;`
- `- (NSFetchRequest *)defaultFetchRequest API_AVAILABLE(macos(10.5));`
- `@property (nullable, strong) NSManagedObjectContext *managedObjectContext;`
- `@property (nullable, copy) NSString *entityName;`
- `@property (nullable, strong) NSPredicate *fetchPredicate;`
- `@property BOOL usesLazyFetching API_AVAILABLE(macos(10.5));`

## category NSOpenGLContext (NSOpenGLPixelBuffer)

```objc
@interface NSOpenGLContext (NSOpenGLPixelBuffer)
```
- Declared in: `NSOpenGL.h`

- `- (void)setPixelBuffer:(NSOpenGLPixelBuffer *)pixelBuffer cubeMapFace:(GLenum)face mipMapLevel:(GLint)level currentVirtualScreen:(GLint)screen API_DEPRECATED("", macos(10.3,10.7));`
- `- (nullable NSOpenGLPixelBuffer *)pixelBuffer API_DEPRECATED("", macos(10.3,10.7));`
- `- (GLenum)pixelBufferCubeMapFace API_DEPRECATED("", macos(10.3,10.7));`
- `- (GLint)pixelBufferMipMapLevel API_DEPRECATED("", macos(10.3,10.7));`
- `- (void)setTextureImageToPixelBuffer:(NSOpenGLPixelBuffer *)pixelBuffer colorBuffer:(GLenum)source API_DEPRECATED("", macos(10.3,10.7));`

## category NSOpenPanel (InheritedAndUnavailable)

```objc
@interface NSOpenPanel (InheritedAndUnavailable)
```
- Declared in: `NSOpenPanel.h`

- `@property BOOL showsContentTypes NS_UNAVAILABLE;`

## category NSOpenPanel (NSDeprecated)

```objc
@interface NSOpenPanel (NSDeprecated)
```
- Declared in: `NSOpenPanel.h`

- `- (NSArray *)filenames API_DEPRECATED("", macos(10.0,10.6));`
- `- (void)beginSheetForDirectory:(nullable NSString *)path file:(nullable NSString *)name types:(nullable NSArray *)fileTypes modalForWindow:(nullable NSWindow *)docWindow modalDelegate:(nullable id)delegate didEndSelector:(nullable SEL)didEndSelector contextInfo:(nullable void *)contextInfo API_DEPRECATED("", macos(10.0,10.6));`
- `- (void)beginForDirectory:(nullable NSString *)path file:(nullable NSString *)name types:(nullable NSArray *)fileTypes modelessDelegate:(nullable id)delegate didEndSelector:(nullable SEL)didEndSelector contextInfo:(nullable void *)contextInfo API_DEPRECATED("", macos(10.0,10.6));`
- `- (NSInteger)runModalForDirectory:(nullable NSString *)path file:(nullable NSString *)name types:(nullable NSArray *)fileTypes API_DEPRECATED("", macos(10.0,10.6));`
- `- (NSInteger)runModalForTypes:(nullable NSArray *)fileTypes API_DEPRECATED("", macos(10.0,10.6));`

## category NSPageLayout (NSDeprecated)

```objc
@interface NSPageLayout(NSDeprecated)
```
- Declared in: `NSPageLayout.h`

- `- (void)setAccessoryView:(null_unspecified NSView *)accessoryView API_DEPRECATED("", macos(10.0,10.5));`
- `- (null_unspecified NSView *)accessoryView API_DEPRECATED("", macos(10.0,10.5));`
- `- (void)readPrintInfo API_DEPRECATED("", macos(10.0,10.5));`
- `- (void)writePrintInfo API_DEPRECATED("", macos(10.0,10.5));`

## category NSPasteboard (FilterServices)

```objc
@interface NSPasteboard(FilterServices)
```
- Declared in: `NSPasteboard.h`

- `+ (NSArray<NSPasteboardType> *)typesFilterableTo:(NSPasteboardType)type;`
- `+ (NSPasteboard *)pasteboardByFilteringFile:(NSString *)filename;`
- `+ (NSPasteboard *)pasteboardByFilteringData:(NSData *)data ofType:(NSPasteboardType)type;`
- `+ (NSPasteboard *)pasteboardByFilteringTypesInPasteboard:(NSPasteboard *)pboard;`

## category NSPasteboard (NSFileContents)

```objc
@interface NSPasteboard(NSFileContents)
```
- Declared in: `NSPasteboard.h`

- `- (BOOL)writeFileContents:(NSString *)filename;`
- `- (nullable NSString *)readFileContentsType:(nullable NSPasteboardType)type toFile:(NSString *)filename;`
- `- (BOOL)writeFileWrapper:(NSFileWrapper *)wrapper;`
- `- (nullable NSFileWrapper *)readFileWrapper;`

## category NSPathControl (NSDeprecated)

```objc
@interface NSPathControl (NSDeprecated)
```
- Declared in: `NSPathControl.h`

- `- (nullable NSPathComponentCell *)clickedPathComponentCell API_DEPRECATED("Use the clickedPathItem property instead", macos(10.0,10.14));`
- `- (NSArray<NSPathComponentCell *> *)pathComponentCells API_DEPRECATED("Use the pathItems property instead", macos(10.0,10.14));`
- `- (void)setPathComponentCells:(NSArray<NSPathComponentCell *> *)cells API_DEPRECATED("Use the pathItems property instead", macos(10.0,10.14));`

## category NSPersistentDocument (NSDeprecated)

```objc
@interface NSPersistentDocument (NSDeprecated)
```
- Declared in: `NSPersistentDocument.h`

- `- (BOOL)configurePersistentStoreCoordinatorForURL:(null_unspecified NSURL *)url ofType:(null_unspecified NSString *)fileType error:(NSError **)error API_DEPRECATED("", macos(10.4,10.5));`

## category NSPrintInfo (NSDeprecated)

```objc
@interface NSPrintInfo(NSDeprecated)
```
- Declared in: `NSPrintInfo.h`

- `+ (void)setDefaultPrinter:(nullable NSPrinter *)printer API_DEPRECATED("NSPrintInfo's implementation has no effect", macos(10.0,10.2));`
- `+ (NSSize)sizeForPaperName:(nullable NSPrinterPaperName)name API_DEPRECATED("Use -[NSPrinter pageSizeForPaper:] instead", macos(10.0,10.2));`

## category NSPrintOperation (NSDeprecated)

```objc
@interface NSPrintOperation(NSDeprecated)
```
- Declared in: `NSPrintOperation.h`

- `- (void)setAccessoryView:(nullable NSView *)view API_DEPRECATED("Use -[NSPrintPanel addAccessoryController:] and -[NSPrintPanel removeAccessoryController:] instead", macos(10.0,10.5));`
- `- (nullable NSView *)accessoryView API_DEPRECATED("Use -[NSPrintPanel accessoryControllers] instead", macos(10.0,10.5));`
- `- (void)setJobStyleHint:(nullable NSString *)hint API_DEPRECATED("", macos(10.2,10.5));`
- `- (nullable NSString *)jobStyleHint API_DEPRECATED("", macos(10.2,10.5));`
- `- (void)setShowPanels:(BOOL)flag API_DEPRECATED("Use -setShowsPrintPanel: and -setShowsProgressPanel: instead", macos(10.0,10.4));`
- `- (BOOL)showPanels API_DEPRECATED("Use -showsPrintPanel and -showsProgressPanel instead", macos(10.0,10.4));`

## category NSPrintPanel (NSDeprecated)

```objc
@interface NSPrintPanel(NSDeprecated)
```
- Declared in: `NSPrintPanel.h`

- `- (void)setAccessoryView:(nullable NSView *)accessoryView API_DEPRECATED("Use -addAccessoryController instead", macos(10.0,10.5));`
- `- (nullable NSView *)accessoryView API_DEPRECATED("Use -accessoryControllers instead. For compatibility this returns the view of the first accessory controller, or nil", macos(10.0,10.5));`
- `- (void)updateFromPrintInfo API_DEPRECATED("", macos(10.0,10.5));`
- `- (void)finalWritePrintInfo API_DEPRECATED("", macos(10.0,10.5));`

## category NSPrinter (NSDeprecated)

```objc
@interface NSPrinter(NSDeprecated)
```
- Declared in: `NSPrinter.h`

- `- (NSPrinterTableStatus)statusForTable:(NSString *)tableName API_DEPRECATED("", macos(10.0,10.9));`
- `- (BOOL)isKey:(nullable NSString *)key inTable:(NSString *)table API_DEPRECATED("", macos(10.0,10.9));`
- `- (BOOL)booleanForKey:(nullable NSString *)key inTable:(NSString *)table API_DEPRECATED("", macos(10.0,10.9));`
- `- (float)floatForKey:(nullable NSString *)key inTable:(NSString *)table API_DEPRECATED("", macos(10.0,10.9));`
- `- (int)intForKey:(nullable NSString *)key inTable:(NSString *)table API_DEPRECATED("", macos(10.0,10.9));`
- `- (NSRect)rectForKey:(nullable NSString *)key inTable:(NSString *)table API_DEPRECATED("", macos(10.0,10.9));`
- `- (NSSize)sizeForKey:(nullable NSString *)key inTable:(NSString *)table API_DEPRECATED("", macos(10.0,10.9));`
- `- (nullable NSString *)stringForKey:(nullable NSString *)key inTable:(NSString *)table API_DEPRECATED("", macos(10.0,10.9));`
- `- (nullable NSArray *)stringListForKey:(nullable NSString *)key inTable:(NSString *)table API_DEPRECATED("", macos(10.0,10.9));`
- `- (NSRect)imageRectForPaper:(nullable NSString *)paperName API_DEPRECATED("", macos(10.0,10.2));`
- `- (BOOL)acceptsBinary API_DEPRECATED("", macos(10.0,10.2));`
- `- (BOOL)isColor API_DEPRECATED("", macos(10.0,10.2));`
- `- (BOOL)isFontAvailable:(nullable NSString *)faceName API_DEPRECATED("", macos(10.0,10.2));`
- `- (BOOL)isOutputStackInReverseOrder API_DEPRECATED("", macos(10.0,10.2));`
- `+ (nullable NSPrinter *)printerWithName:(NSString *)name domain:(nullable NSString *)domain includeUnavailable:(BOOL)flag API_DEPRECATED("", macos(10.0,10.2));`
- `- (NSString *)domain API_DEPRECATED("", macos(10.0,10.2));`
- `- (NSString *)host API_DEPRECATED("", macos(10.0,10.2));`
- `- (NSString *)note API_DEPRECATED("", macos(10.0,10.2));`

## category NSProgressIndicator (NSProgressIndicatorDeprecated)

```objc
@interface NSProgressIndicator (NSProgressIndicatorDeprecated)
```
- Declared in: `NSProgressIndicator.h`

- `- (NSTimeInterval)animationDelay API_DEPRECATED("The animationDelay property does nothing.", macos(10.0,10.6));`
- `- (void)setAnimationDelay:(NSTimeInterval)delay API_DEPRECATED("The animationDelay property does nothing.", macos(10.0,10.6));`
- `- (void)animate:(nullable id)sender API_DEPRECATED("Use -startAnimation and -stopAnimation instead.", macos(10.0,10.6));`
- `@property (getter=isBezeled) BOOL bezeled API_DEPRECATED("The bezeled property is not respected on 10.15 and later", macos(10.0, 14.0));`
- `@property NSControlTint controlTint API_DEPRECATED("The controlTint property is not respected on 10.15 and later", macos(10.0, 14.0));`

## category NSResponder (NSControlEditingSupport)

```objc
@interface NSResponder (NSControlEditingSupport)
```
- Declared in: `NSResponder.h`

- `- (BOOL)validateProposedFirstResponder:(NSResponder *)responder forEvent:(nullable NSEvent *)event API_AVAILABLE(macos(10.7));`

## category NSResponder (NSDeprecated)

```objc
@interface NSResponder(NSDeprecated)
```
- Declared in: `NSResponder.h`

- `- (BOOL)performMnemonic:(NSString *)string API_DEPRECATED("This has always returned NO and had no effect on macOS", macos(10.0,10.8));`

## category NSResponder (NSErrorPresentation)

```objc
@interface NSResponder(NSErrorPresentation)
```
- Declared in: `NSResponder.h`

- `- (void)presentError:(NSError *)error modalForWindow:(NSWindow *)window delegate:(nullable id)delegate didPresentSelector:(nullable SEL)didPresentSelector contextInfo:(nullable void *)contextInfo;`
- `- (BOOL)presentError:(NSError *)error;`
- `- (NSError *)willPresentError:(NSError *)error;`

## category NSResponder (NSInterfaceStyle)

```objc
@interface NSResponder (NSInterfaceStyle)
```
- Declared in: `NSInterfaceStyle.h`

- `- (NSInterfaceStyle)interfaceStyle API_DEPRECATED("", macos(10.0,10.8));`
- `- (void)setInterfaceStyle:(NSInterfaceStyle)interfaceStyle API_DEPRECATED("", macos(10.0,10.8));`

## category NSResponder (NSRestorableState)

```objc
@interface NSResponder (NSRestorableState)
```
- Declared in: `NSWindowRestoration.h`

- `- (void)encodeRestorableStateWithCoder:(NSCoder *)coder API_AVAILABLE(macos(10.7));`
- `- (void)encodeRestorableStateWithCoder:(NSCoder *)coder backgroundQueue:(NSOperationQueue *)queue API_AVAILABLE(macos(10.13));`
- `- (void)restoreStateWithCoder:(NSCoder *)coder API_AVAILABLE(macos(10.7));`
- `- (void)invalidateRestorableState API_AVAILABLE(macos(10.7));`
- `+ (NSArray<Class> *)allowedClassesForRestorableStateKeyPath:(NSString *)keyPath API_AVAILABLE(macos(12.0));`
- `@property (class, readonly, copy) NSArray<NSString *> *restorableStateKeyPaths API_AVAILABLE(macos(10.7));`

## category NSResponder (NSStandardKeyBindingMethods)

```objc
@interface NSResponder (NSStandardKeyBindingMethods) <NSStandardKeyBindingResponding>
```
- Declared in: `NSResponder.h`

## category NSResponder (NSTextFinderSupport)

```objc
@interface NSResponder(NSTextFinderSupport)
```
- Declared in: `NSResponder.h`

- `- (void)performTextFinderAction:(nullable id)sender API_AVAILABLE(macos(10.7));`

## category NSResponder (NSTouchBarProvider)

```objc
@interface NSResponder (NSTouchBarProvider) <NSTouchBarProvider>
```
- Declared in: `NSTouchBar.h`

- `- (nullable NSTouchBar *)makeTouchBar API_AVAILABLE(macos(10.12.2));`
- `@property (strong, readwrite, nullable) NSTouchBar *touchBar API_AVAILABLE(macos(10.12.2));`

## category NSResponder (NSUndoSupport)

```objc
@interface NSResponder(NSUndoSupport)
```
- Declared in: `NSResponder.h`

- `@property (nullable, readonly, strong) NSUndoManager *undoManager;`

## category NSResponder (NSUserActivity)

```objc
@interface NSResponder (NSUserActivity) <NSUserActivityRestoring>
```
- Declared in: `NSUserActivity.h`

- `- (void)updateUserActivityState:(NSUserActivity *)userActivity API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) NSUserActivity *userActivity API_AVAILABLE(macos(10.10));`

## category NSResponder (NSWindowTabbing)

```objc
@interface NSResponder(NSWindowTabbing)
```
- Declared in: `NSResponder.h`

- `- (IBAction)newWindowForTab:(nullable id)sender API_AVAILABLE(macos(10.12));`

## category NSResponder (NSWritingToolsSupport)

```objc
@interface NSResponder(NSWritingToolsSupport)
```
- Declared in: `NSResponder.h`

- `- (IBAction)showWritingTools:(nullable id)sender API_AVAILABLE(macos(15.2));`

## category NSSavePanel (NSDeprecated)

```objc
@interface NSSavePanel(NSDeprecated)
```
- Declared in: `NSSavePanel.h`

- `- (NSString *)filename API_DEPRECATED("Use -URL instead", macos(10.0,10.6));`
- `- (NSString *)directory API_DEPRECATED("Use -directoryURL instead", macos(10.0,10.6));`
- `- (void)setDirectory:(nullable NSString *)path API_DEPRECATED("Use -setDirectoryURL: instead", macos(10.0,10.6));`
- `- (nullable NSString *)requiredFileType API_DEPRECATED("Use -allowedContentTypes instead", macos(10.0,10.6));`
- `- (void)setRequiredFileType:(nullable NSString *)type API_DEPRECATED("Use -allowedContentTypes: instead", macos(10.0,10.6));`
- `- (void)beginSheetForDirectory:(nullable NSString *)path file:(nullable NSString *)name modalForWindow:(nullable NSWindow *)docWindow modalDelegate:(nullable id)delegate didEndSelector:(nullable SEL)didEndSelector contextInfo:(nullable void *)contextInfo API_DEPRECATED("Use beginSheetModalForWindow:completionHandler: instead. The following parameters are replaced by properties: 'path' is replaced by 'directoryURL' and 'name' by 'nameFieldStringValue'.", macos(10.0,10.6));`
- `- (NSInteger)runModalForDirectory:(nullable NSString *)path file:(nullable NSString *)name API_DEPRECATED("Use -runModal instead. The following parameters are replaced by properties: 'path' is replaced by 'directoryURL' and 'name' by 'nameFieldStringValue'.", macos(10.0,10.6));`
- `- (IBAction)selectText:(nullable id)sender API_DEPRECATED("Default implementation does nothing.", macos(10.0,10.3));`
- `@property (nullable, copy) NSArray<NSString *> *allowedFileTypes API_DEPRECATED("Use -allowedContentTypes instead", macos(10.3,12.0));`

## category NSScreen (NSDeprecated)

```objc
@interface NSScreen (NSDeprecated)
```
- Declared in: `NSScreen.h`

- `- (CGFloat)userSpaceScaleFactor API_DEPRECATED("Use -convertRectToBacking: or -backingScaleFactor instead", macos(10.4,10.7));`

## category NSScreen (NSDisplayLink)

```objc
@interface NSScreen (NSDisplayLink)
```
- Declared in: `NSScreen.h`

- `- (CADisplayLink *)displayLinkWithTarget:(id)target selector:(SEL)selector NS_SWIFT_NAME(displayLink(target:selector:));`

## category NSScrollView (NSFindBarSupport)

```objc
@interface NSScrollView (NSFindBarSupport)
```
- Declared in: `NSScrollView.h`

- `@property NSScrollViewFindBarPosition findBarPosition API_AVAILABLE(macos(10.7));`

## category NSScrollView (NSRulerSupport)

```objc
@interface NSScrollView (NSRulerSupport)
```
- Declared in: `NSScrollView.h`

- `@property (class, null_resettable) Class rulerViewClass;`
- `@property BOOL rulersVisible;`
- `@property BOOL hasHorizontalRuler;`
- `@property BOOL hasVerticalRuler;`
- `@property (nullable, strong) NSRulerView *horizontalRulerView;`
- `@property (nullable, strong) NSRulerView *verticalRulerView;`

## category NSScroller (NSDeprecated)

```objc
@interface NSScroller(NSDeprecated)
```
- Declared in: `NSScroller.h`

- `+ (CGFloat)scrollerWidthForControlSize:(NSControlSize)controlSize API_DEPRECATED("Use +scrollerWidthForControlSize:scrollerStyle: instead", macos(10.0,10.7));`
- `+ (CGFloat)scrollerWidth API_DEPRECATED("Use +scrollerWidthForControlSize:scrollerStyle: instead", macos(10.0,10.7));`
- `- (void)setFloatValue:(float)value knobProportion:(CGFloat)proportion API_DEPRECATED("", macos(10.0,10.5));`
- `- (void)highlight:(BOOL)flag API_DEPRECATED("Has had no effect since 10.7", macos(10.0,10.14));`
- `- (void)trackScrollButtons:(NSEvent *)event API_DEPRECATED("Not invoked since 10.7", macos(10.0,10.14));`
- `- (void)drawParts API_DEPRECATED("Not invoked on any macOS version", macos(10.0,10.7));`
- `- (void)drawArrow:(NSScrollerArrow)whichArrow highlight:(BOOL)flag API_DEPRECATED("Scrollers don't have arrows as of 10.7", macos(10.0,10.14));`
- `@property NSScrollArrowPosition arrowsPosition API_DEPRECATED("Has had no effect since 10.7", macos(10.0,10.14));`
- `@property NSControlTint controlTint API_DEPRECATED("Has had no effect since 10.7", macos(10.0,10.14));`

## category NSSearchField (NSSearchField_Deprecated)

```objc
@interface NSSearchField (NSSearchField_Deprecated)
```
- Declared in: `NSSearchField.h`

- `- (NSRect)rectForSearchTextWhenCentered:(BOOL)isCentered API_DEPRECATED_WITH_REPLACEMENT("searchTextBounds", macos(10.11, 12.0));`
- `- (NSRect)rectForSearchButtonWhenCentered:(BOOL)isCentered API_DEPRECATED_WITH_REPLACEMENT("searchButtonBounds", macos(10.11, 12.0));`
- `- (NSRect)rectForCancelButtonWhenCentered:(BOOL)isCentered API_DEPRECATED_WITH_REPLACEMENT("cancelButtonBounds", macos(10.11, 12.0));`
- `@property BOOL centersPlaceholder API_DEPRECATED("The placeholder centering UI design is no longer available. Setting this property is no-op.", macos(10.11, 12.0));`

## category NSSegmentedCell (NSSegmentBackgroundStyle)

```objc
@interface NSSegmentedCell (NSSegmentBackgroundStyle)
```
- Declared in: `NSSegmentedCell.h`

- `- (NSBackgroundStyle)interiorBackgroundStyleForSegment:(NSInteger)segment API_AVAILABLE(macos(10.5));`

## category NSSegmentedControl (NSSegmentedControlConvenience)

```objc
@interface NSSegmentedControl (NSSegmentedControlConvenience)
```
- Declared in: `NSSegmentedControl.h`

- `+ (instancetype)segmentedControlWithLabels:(NSArray<NSString *> *)labels trackingMode:(NSSegmentSwitchTracking)trackingMode target:(nullable id)target action:(nullable SEL)action API_AVAILABLE(macos(10.12));`
- `+ (instancetype)segmentedControlWithImages:(NSArray<NSImage *> *)images trackingMode:(NSSegmentSwitchTracking)trackingMode target:(nullable id)target action:(nullable SEL)action API_AVAILABLE(macos(10.12));`

## category NSSet (NSCollectionViewAdditions)

```objc
@interface NSSet (NSCollectionViewAdditions)
```
- Declared in: `NSCollectionView.h`

- `+ (instancetype)setWithCollectionViewIndexPath:(NSIndexPath *)indexPath API_AVAILABLE(macos(10.11));`
- `+ (instancetype)setWithCollectionViewIndexPaths:(NSArray<NSIndexPath *> *)indexPaths API_AVAILABLE(macos(10.11));`
- `- (void)enumerateIndexPathsWithOptions:(NSEnumerationOptions)opts usingBlock:(void (NS_NOESCAPE ^)(NSIndexPath *indexPath, BOOL *stop))block API_AVAILABLE(macos(10.11));`

## category NSSlider (NSSliderConvenience)

```objc
@interface NSSlider(NSSliderConvenience)
```
- Declared in: `NSSlider.h`

- `+ (instancetype)sliderWithTarget:(nullable id)target action:(nullable SEL)action API_AVAILABLE(macos(10.12));`
- `+ (instancetype)sliderWithValue:(double)value minValue:(double)minValue maxValue:(double)maxValue target:(nullable id)target action:(nullable SEL)action API_AVAILABLE(macos(10.12));`

## category NSSlider (NSSliderDeprecated)

```objc
@interface NSSlider (NSSliderDeprecated)
```
- Declared in: `NSSlider.h`

- `- (void)setTitleCell:(null_unspecified NSCell *)cell API_DEPRECATED("-setTitleCell: had no effect since 10.0", macos(10.0,10.9));`
- `- (null_unspecified id)titleCell API_DEPRECATED("-titleCell has returned nil since 10.0", macos(10.0,10.9));`
- `- (void)setTitleColor:(null_unspecified NSColor *)newColor API_DEPRECATED("-setTitleColor: had no effect since 10.0", macos(10.0,10.9));`
- `- (null_unspecified NSColor *)titleColor API_DEPRECATED("-titleColor has returned nil since 10.0", macos(10.0,10.9));`
- `- (void)setTitleFont:(null_unspecified NSFont *)fontObj API_DEPRECATED("-setTitleFont: had no effect since 10.0", macos(10.0,10.9));`
- `- (null_unspecified NSFont *)titleFont API_DEPRECATED("-titleFont has returned nil since 10.0", macos(10.0,10.9));`
- `- (null_unspecified NSString *)title API_DEPRECATED("-title has returned nil since 10.0", macos(10.0,10.9));`
- `- (void)setTitle:(null_unspecified NSString *)string API_DEPRECATED("-setTitle: had no effect since 10.0", macos(10.0,10.9));`
- `- (void)setKnobThickness:(CGFloat)thickness API_DEPRECATED("-knobThickness has returned 0 since 10.0", macos(10.0,10.9));`
- `- (void)setImage:(null_unspecified NSImage *)backgroundImage API_DEPRECATED("-setImage: had no effect since 10.0", macos(10.0,10.9));`
- `- (null_unspecified NSImage *)image API_DEPRECATED("-image has returned nil since 10.0", macos(10.0,10.9));`

## category NSSlider (NSSliderVerticalGetter)

```objc
@interface NSSlider (NSSliderVerticalGetter)
```
- Declared in: `NSSlider.h`

- `@property (readonly, getter=isVertical) BOOL vertical API_AVAILABLE(macos(10.0));`

## category NSSlider (NSTickMarkSupport)

```objc
@interface NSSlider(NSTickMarkSupport)
```
- Declared in: `NSSlider.h`

- `- (double)tickMarkValueAtIndex:(NSInteger)index;`
- `- (NSRect)rectOfTickMarkAtIndex:(NSInteger)index;`
- `- (NSInteger)indexOfTickMarkAtPoint:(NSPoint)point;`
- `- (double)closestTickMarkValueToValue:(double)value;`
- `@property NSInteger numberOfTickMarks;`
- `@property NSTickMarkPosition tickMarkPosition;`
- `@property BOOL allowsTickMarkValuesOnly;`

## category NSSliderCell (NSDeprecated)

```objc
@interface NSSliderCell (NSDeprecated)
```
- Declared in: `NSSliderCell.h`

- `- (void)setTitleCell:(null_unspecified NSCell *)cell API_DEPRECATED("-setTitleCell: had no effect since 10.0", macos(10.0,10.9));`
- `- (null_unspecified id)titleCell API_DEPRECATED("-titleCell has returned nil since 10.0", macos(10.0,10.9));`
- `- (void)setTitleColor:(null_unspecified NSColor *)newColor API_DEPRECATED("-setTitleColor: had no effect since 10.0", macos(10.0,10.9));`
- `- (null_unspecified NSColor *)titleColor API_DEPRECATED("-titleColor has returned nil since 10.0", macos(10.0,10.9));`
- `- (void)setTitleFont:(null_unspecified NSFont *)fontObj API_DEPRECATED("-setTitleFont: had no effect since 10.0", macos(10.0,10.9));`
- `- (null_unspecified NSFont *)titleFont API_DEPRECATED("-titleFont has returned nil since 10.0", macos(10.0,10.9));`
- `- (null_unspecified NSString *)title API_DEPRECATED("-title has returned nil since 10.0", macos(10.0,10.9));`
- `- (void)setTitle:(null_unspecified NSString *)string API_DEPRECATED("-setTitle: had no effect since 10.0", macos(10.0,10.9));`
- `- (void)setKnobThickness:(CGFloat)thickness API_DEPRECATED("-knobThickness has returned 0 since 10.0", macos(10.0,10.9));`
- `- (void)setImage:(null_unspecified NSImage *)backgroundImage API_DEPRECATED("-setImage: had no effect since 10.0", macos(10.0,10.9));`
- `- (null_unspecified NSImage *)image API_DEPRECATED("-image has returned nil since 10.0", macos(10.0,10.9));`

## category NSSliderCell (NSSliderCellVerticalGetter)

```objc
@interface NSSliderCell (NSSliderCellVerticalGetter)
```
- Declared in: `NSSliderCell.h`

- `@property (readonly, getter=isVertical) BOOL vertical API_AVAILABLE(macos(10.0));`

## category NSSliderCell (NSTickMarkSupport)

```objc
@interface NSSliderCell(NSTickMarkSupport)
```
- Declared in: `NSSliderCell.h`

- `- (double)tickMarkValueAtIndex:(NSInteger)index;`
- `- (NSRect)rectOfTickMarkAtIndex:(NSInteger)index;`
- `- (NSInteger)indexOfTickMarkAtPoint:(NSPoint)point;`
- `- (double)closestTickMarkValueToValue:(double)value;`
- `- (void)drawTickMarks API_AVAILABLE(macos(10.9));`
- `@property NSInteger numberOfTickMarks;`
- `@property NSTickMarkPosition tickMarkPosition;`
- `@property BOOL allowsTickMarkValuesOnly;`

## category NSSound (NSDeprecated)

```objc
@interface NSSound (NSDeprecated)
```
- Declared in: `NSSound.h`

- `+ (null_unspecified NSArray *)soundUnfilteredFileTypes API_DEPRECATED("", macos(10.0,10.5));`
- `+ (null_unspecified NSArray *)soundUnfilteredPasteboardTypes API_DEPRECATED("", macos(10.0,10.5));`

## category NSSpellChecker (NSDeprecated)

```objc
@interface NSSpellChecker(NSDeprecated)
```
- Declared in: `NSSpellChecker.h`

- `- (null_unspecified NSArray *)guessesForWord:(null_unspecified NSString *)word API_DEPRECATED("Use -guessesForWordRange:inString:language:inSpellDocumentWithTag instead", macos(10.0,10.6));`
- `- (void)forgetWord:(null_unspecified NSString *)word API_DEPRECATED_WITH_REPLACEMENT("unlearnWord:", macos(10.0,10.5));`

## category NSSplitView (NSDeprecated)

```objc
@interface NSSplitView (NSDeprecated)
```
- Declared in: `NSSplitView.h`

- `- (void)setIsPaneSplitter:(BOOL)flag API_DEPRECATED("", macos(10.0,10.6));`
- `- (BOOL)isPaneSplitter API_DEPRECATED("", macos(10.0,10.6));`

## category NSSplitView (NSSplitViewArrangedSubviews)

```objc
@interface NSSplitView (NSSplitViewArrangedSubviews)
```
- Declared in: `NSSplitView.h`

- `- (void)addArrangedSubview:(NSView *)view API_AVAILABLE(macos(10.11));`
- `- (void)insertArrangedSubview:(NSView *)view atIndex:(NSInteger)index API_AVAILABLE(macos(10.11));`
- `- (void)removeArrangedSubview:(NSView *)view API_AVAILABLE(macos(10.11));`
- `@property BOOL arrangesAllSubviews API_AVAILABLE(macos(10.11));`
- `@property (readonly, copy) NSArray<__kindof NSView *> *arrangedSubviews API_AVAILABLE(macos(10.11));`

## category NSSplitViewController (NSSplitViewControllerToggleSidebarAction)

```objc
@interface NSSplitViewController (NSSplitViewControllerToggleSidebarAction)
```
- Declared in: `NSSplitViewController.h`

- `- (IBAction)toggleSidebar:(nullable id)sender API_AVAILABLE(macos(10.11));`
- `- (IBAction)toggleInspector:(nullable id)sender API_AVAILABLE(macos(14.0));`

## category NSStackView (NSStackViewDeprecated)

```objc
@interface NSStackView (NSStackViewDeprecated)
```
- Declared in: `NSStackView.h`

- `@property BOOL hasEqualSpacing API_DEPRECATED("Set -distribution to NSStackViewDistributionEqualSpacing instead.", macos(10.9,10.11));`

## category NSStackView (NSStackViewGravityAreas)

```objc
@interface NSStackView (NSStackViewGravityAreas)
```
- Declared in: `NSStackView.h`

- `- (void)addView:(NSView *)view inGravity:(NSStackViewGravity)gravity;`
- `- (void)insertView:(NSView *)view atIndex:(NSUInteger)index inGravity:(NSStackViewGravity)gravity;`
- `- (void)removeView:(NSView *)view;`
- `- (NSArray<__kindof NSView *> *)viewsInGravity:(NSStackViewGravity)gravity;`
- `- (void)setViews:(NSArray<NSView *> *)views inGravity:(NSStackViewGravity)gravity;`
- `@property (readonly, copy) NSArray<__kindof NSView *> *views;`

## category NSStatusItem (NSStatusItemDeprecated)

```objc
@interface NSStatusItem (NSStatusItemDeprecated)
```
- Declared in: `NSStatusItem.h`

- `- (NSInteger)sendActionOn:(NSEventMask)mask API_DEPRECATED("Use the receiver's button's -sendActionOn: instead", macos(10.0,10.14));`
- `- (void)drawStatusBarBackgroundInRect:(NSRect)rect withHighlight:(BOOL)highlight API_DEPRECATED("Use the standard button instead which handles highlight drawing, making this method obsolete", macos(10.0,10.14));`
- `- (void)popUpStatusItemMenu:(NSMenu *)menu API_DEPRECATED("Use the menu property instead", macos(10.0,10.14));`
- `@property (nullable) SEL action API_DEPRECATED("Use the receiver's button.action instead", macos(10.0,10.14));`
- `@property (nullable) SEL doubleAction API_DEPRECATED("Use the receiver's button.doubleAction instead", macos(10.0,10.14));`
- `@property (nullable, weak) id target API_DEPRECATED("Use the receiver's button.target instead", macos(10.0,10.14));`
- `@property (nullable, copy) NSString *title API_DEPRECATED("Use the receiver's button.title instead", macos(10.0,10.14));`
- `@property (nullable, copy) NSAttributedString *attributedTitle API_DEPRECATED("Use the receiver's button.attributedTitle instead", macos(10.0,10.14));`
- `@property (nullable, strong) NSImage *image API_DEPRECATED("Use the receiver's button.image instead", macos(10.0,10.14));`
- `@property (nullable, strong) NSImage *alternateImage API_DEPRECATED("Use the receiver's button.alternateImage instead", macos(10.0,10.14));`
- `@property (getter=isEnabled) BOOL enabled API_DEPRECATED("Use the receiver's button.enabled instead", macos(10.0,10.14));`
- `@property BOOL highlightMode API_DEPRECATED("Use the receiver's button.cell.highlightsBy instead", macos(10.0,10.14));`
- `@property (nullable, copy) NSString *toolTip API_DEPRECATED("Use the receiver's button.toolTip instead", macos(10.0,10.14));`
- `@property (nullable, strong) NSView *view API_DEPRECATED("Use the standard button property instead", macos(10.0,10.14));`

## category NSString (NSExtendedStringDrawing)

```objc
@interface NSString (NSExtendedStringDrawing)
```
- Declared in: `NSStringDrawing.h`

- `- (void)drawWithRect:(CGRect)rect options:(NSStringDrawingOptions)options attributes:(nullable NSDictionary<NSAttributedStringKey, id> *)attributes context:(nullable NSStringDrawingContext *)context API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `- (CGRect)boundingRectWithSize:(CGSize)size options:(NSStringDrawingOptions)options attributes:(nullable NSDictionary<NSAttributedStringKey, id> *)attributes context:(nullable NSStringDrawingContext *)context API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`

## category NSString (NSPasteboardSupport)

```objc
@interface NSString(NSPasteboardSupport) <NSPasteboardWriting, NSPasteboardReading>
```
- Declared in: `NSPasteboard.h`

## category NSString (NSStringDrawing)

```objc
@interface NSString(NSStringDrawing)
```
- Declared in: `NSStringDrawing.h`

- `- (CGSize)sizeWithAttributes:(nullable NSDictionary<NSAttributedStringKey, id> *)attrs API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `- (void)drawAtPoint:(CGPoint)point withAttributes:(nullable NSDictionary<NSAttributedStringKey, id> *)attrs API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `- (void)drawInRect:(CGRect)rect withAttributes:(nullable NSDictionary<NSAttributedStringKey, id> *)attrs API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`

## category NSString (NSStringDrawingDeprecated)

```objc
@interface NSString (NSStringDrawingDeprecated)
```
- Declared in: `NSStringDrawing.h`

- `- (void)drawWithRect:(NSRect)rect options:(NSStringDrawingOptions)options attributes:(nullable NSDictionary<NSAttributedStringKey, id> *)attributes;`
- `- (NSRect)boundingRectWithSize:(NSSize)size options:(NSStringDrawingOptions)options attributes:(nullable NSDictionary<NSAttributedStringKey, id> *)attributes;`

## category NSTableColumn (NSDeprecated)

```objc
@interface NSTableColumn(NSDeprecated)
```
- Declared in: `NSTableColumn.h`

- `- (void)setResizable:(BOOL)flag API_DEPRECATED("", macos(10.0,10.4));`
- `- (BOOL)isResizable API_DEPRECATED("", macos(10.0,10.4));`
- `- (id)dataCellForRow:(NSInteger)row;`
- `@property (strong) id dataCell;`

## category NSTableView (NSDeprecated)

```objc
@interface NSTableView(NSDeprecated)
```
- Declared in: `NSTableView.h`

- `- (void)setDrawsGrid:(BOOL)flag API_DEPRECATED("", macos(10.0,10.3));`
- `- (BOOL)drawsGrid API_DEPRECATED("", macos(10.0,10.3));`
- `- (void)selectColumn:(NSInteger)column byExtendingSelection:(BOOL)extend API_DEPRECATED("", macos(10.0,10.3));`
- `- (void)selectRow:(NSInteger)row byExtendingSelection:(BOOL)extend API_DEPRECATED("", macos(10.0,10.3));`
- `- (NSEnumerator *)selectedColumnEnumerator API_DEPRECATED("", macos(10.0,10.3));`
- `- (NSEnumerator *)selectedRowEnumerator API_DEPRECATED("", macos(10.0,10.3));`
- `- (nullable NSImage *)dragImageForRows:(NSArray *)dragRows event:(NSEvent *)dragEvent dragImageOffset:(NSPointPointer)dragImageOffset API_DEPRECATED("", macos(10.0,10.4));`
- `- (void)setAutoresizesAllColumnsToFit:(BOOL)flag API_DEPRECATED("", macos(10.0,10.4));`
- `- (BOOL)autoresizesAllColumnsToFit API_DEPRECATED("", macos(10.0,10.4));`
- `- (NSRange)columnsInRect:(NSRect)rect API_DEPRECATED("", macos(10.0,10.5));`
- `- (nullable NSCell *)preparedCellAtColumn:(NSInteger)column row:(NSInteger)row API_DEPRECATED("Use View Based TableView and -viewAtColumn:row:", macos(10.5,10.10));`
- `- (BOOL)textShouldBeginEditing:(NSText *)textObject API_DEPRECATED("Use a View Based TableView with an NSTextField", macos(10.0,10.10));`
- `- (BOOL)textShouldEndEditing:(NSText *)textObject API_DEPRECATED("Use a View Based TableView with an NSTextField", macos(10.0,10.10));`
- `- (void)textDidBeginEditing:(NSNotification *)notification API_DEPRECATED("Use a View Based TableView with an NSTextField", macos(10.0,10.10));`
- `- (void)textDidEndEditing:(NSNotification *)notification API_DEPRECATED("Use a View Based TableView with an NSTextField", macos(10.0,10.10));`
- `- (void)textDidChange:(NSNotification *)notification API_DEPRECATED("Use a View Based TableView with an NSTextField", macos(10.0,10.10));`
- `- (BOOL)shouldFocusCell:(NSCell *)cell atColumn:(NSInteger)column row:(NSInteger)row API_DEPRECATED("Use a View Based TableView;`
- `- (NSInteger)focusedColumn API_DEPRECATED("Use a View Based TableView and observe the window.firstResponder", macos(10.5,10.10));`
- `- (void)setFocusedColumn:(NSInteger)focusedColumn API_DEPRECATED("Use a View Based TableView;`
- `- (void)performClickOnCellAtColumn:(NSInteger)column row:(NSInteger)row API_DEPRECATED("Use a View Based TableView;`

## category NSTextAttachment (NSTextAttachment_Deprecation)

```objc
@interface NSTextAttachment(NSTextAttachment_Deprecation) <NSTextAttachmentContainer>
```
- Declared in: `NSTextAttachment.h`

## category NSTextContainer (NSTextContainerDeprecated)

```objc
@interface NSTextContainer (NSTextContainerDeprecated)
```
- Declared in: `NSTextContainer.h`

- `- (instancetype)initWithContainerSize:(NSSize)aContainerSize;`
- `- (NSRect)lineFragmentRectForProposedRect:(NSRect)proposedRect sweepDirection:(NSLineSweepDirection)sweepDirection movementDirection:(NSLineMovementDirection)movementDirection remainingRect:(nullable NSRectPointer)remainingRect;`
- `- (BOOL)containsPoint:(NSPoint)point API_DEPRECATED("", macos(10.0,10.11));`
- `@property NSSize containerSize;`

## category NSTextField (NSDeprecated)

```objc
@interface NSTextField(NSDeprecated)
```
- Declared in: `NSTextField.h`

- `- (void)setTitleWithMnemonic:(null_unspecified NSString *)stringWithAmpersand API_DEPRECATED("Use `-setTitle:` instead", macos(10.0, 10.8));`

## category NSTextField (NSTextFieldAttributedStringMethods)

```objc
@interface NSTextField(NSTextFieldAttributedStringMethods)
```
- Declared in: `NSTextField.h`

- `@property BOOL allowsEditingTextAttributes;`
- `@property BOOL importsGraphics;`

## category NSTextField (NSTextFieldConvenience)

```objc
@interface NSTextField(NSTextFieldConvenience)
```
- Declared in: `NSTextField.h`

- `+ (instancetype)labelWithString:(NSString *)stringValue API_AVAILABLE(macos(10.12));`
- `+ (instancetype)wrappingLabelWithString:(NSString *)stringValue API_AVAILABLE(macos(10.12));`
- `+ (instancetype)labelWithAttributedString:(NSAttributedString *)attributedStringValue API_AVAILABLE(macos(10.12));`
- `+ (instancetype)textFieldWithString:(NSString *)stringValue API_AVAILABLE(macos(10.12));`

## category NSTextField (NSTouchBar)

```objc
@interface NSTextField (NSTouchBar)
```
- Declared in: `NSTextField.h`

- `@property (getter=isAutomaticTextCompletionEnabled) BOOL automaticTextCompletionEnabled API_AVAILABLE(macos(10.12.2));`
- `@property BOOL allowsCharacterPickerTouchBarItem API_AVAILABLE(macos(10.12.2));`

## category NSTextStorage (Scripting)

```objc
@interface NSTextStorage (Scripting)
```
- Declared in: `NSTextStorageScripting.h`

- `@property (copy) NSArray<NSTextStorage *> *attributeRuns;`
- `@property (copy) NSArray<NSTextStorage *> *paragraphs;`
- `@property (copy) NSArray<NSTextStorage *> *words;`
- `@property (copy) NSArray<NSTextStorage *> *characters;`
- `@property (nullable, strong) NSFont *font;`
- `@property (nullable, strong) NSColor *foregroundColor;`

## category NSTextTab (NSTextTabDeprecated)

```objc
@interface NSTextTab (NSTextTabDeprecated)
```
- Declared in: `NSParagraphStyle.h`

- `- (instancetype)initWithType:(NSTextTabType)type location:(CGFloat)loc;`
- `@property (readonly) NSTextTabType tabStopType;`

## category NSTextView (NSCompletion)

```objc
@interface NSTextView (NSCompletion)
```
- Declared in: `NSTextView.h`

- `- (void)complete:(nullable id)sender;`
- `- (nullable NSArray<NSString *> *)completionsForPartialWordRange:(NSRange)charRange indexOfSelectedItem:(NSInteger *)index;`
- `- (void)insertCompletion:(NSString *)word forPartialWordRange:(NSRange)charRange movement:(NSInteger)movement isFinal:(BOOL)flag;`
- `@property (readonly) NSRange rangeForUserCompletion;`

## category NSTextView (NSDeprecated)

```objc
@interface NSTextView (NSDeprecated)
```
- Declared in: `NSTextView.h`

- `- (void)toggleBaseWritingDirection:(nullable id)sender API_DEPRECATED("Use NSResponder's makeBaseWritingDirectionNatural:, makeBaseWritingDirectionLeftToRight:, and makeBaseWritingDirectionRightToLeft: instead", macos(10.3,10.6));`

## category NSTextView (NSDragging)

```objc
@interface NSTextView (NSDragging)
```
- Declared in: `NSTextView.h`

- `- (BOOL)dragSelectionWithEvent:(NSEvent *)event offset:(NSSize)mouseOffset slideBack:(BOOL)slideBack;`
- `- (nullable NSImage *)dragImageForSelectionWithEvent:(NSEvent *)event origin:(nullable NSPointPointer)origin;`
- `- (NSDragOperation)dragOperationForDraggingInfo:(id <NSDraggingInfo>)dragInfo type:(NSPasteboardType)type;`
- `- (void)cleanUpAfterDragOperation;`
- `@property (readonly, copy) NSArray<NSPasteboardType> *acceptableDragTypes;`

## category NSTextView (NSPasteboard)

```objc
@interface NSTextView (NSPasteboard)
```
- Declared in: `NSTextView.h`

- `- (BOOL)writeSelectionToPasteboard:(NSPasteboard *)pboard type:(NSPasteboardType)type;`
- `- (BOOL)writeSelectionToPasteboard:(NSPasteboard *)pboard types:(NSArray<NSPasteboardType> *)types;`
- `- (nullable NSPasteboardType)preferredPasteboardTypeFromArray:(NSArray<NSPasteboardType> *)availableTypes restrictedToTypesFromArray:(nullable NSArray<NSPasteboardType> *)allowedTypes;`
- `- (BOOL)readSelectionFromPasteboard:(NSPasteboard *)pboard type:(NSPasteboardType)type;`
- `- (BOOL)readSelectionFromPasteboard:(NSPasteboard *)pboard;`
- `+ (void)registerForServices;`
- `- (nullable id)validRequestorForSendType:(nullable NSPasteboardType)sendType returnType:(nullable NSPasteboardType)returnType;`
- `- (void)pasteAsPlainText:(nullable id)sender;`
- `- (void)pasteAsRichText:(nullable id)sender;`
- `@property (readonly, copy) NSArray<NSPasteboardType> *writablePasteboardTypes;`
- `@property (readonly, copy) NSArray<NSPasteboardType> *readablePasteboardTypes;`

## category NSTextView (NSQuickLookPreview)

```objc
@interface NSTextView (NSQuickLookPreview)
```
- Declared in: `NSTextView.h`

- `- (IBAction)toggleQuickLookPreviewPanel:(nullable id)sender API_AVAILABLE(macos(10.7));`
- `- (NSArray<id<QLPreviewItem>> *)quickLookPreviewableItemsInRanges:(NSArray<NSValue *> *)ranges API_AVAILABLE(macos(10.7));`
- `- (void)updateQuickLookPreviewPanel API_AVAILABLE(macos(10.7));`

## category NSTextView (NSSharing)

```objc
@interface NSTextView (NSSharing)
```
- Declared in: `NSTextView.h`

- `- (void)setSelectedRanges:(NSArray<NSValue *> *)ranges affinity:(NSSelectionAffinity)affinity stillSelecting:(BOOL)stillSelectingFlag;`
- `- (void)setSelectedRange:(NSRange)charRange affinity:(NSSelectionAffinity)affinity stillSelecting:(BOOL)stillSelectingFlag;`
- `- (void)updateInsertionPointStateAndRestartTimer:(BOOL)restartFlag;`
- `- (void)toggleContinuousSpellChecking:(nullable id)sender;`
- `- (void)toggleGrammarChecking:(nullable id)sender API_AVAILABLE(macos(10.5));`
- `- (void)setSpellingState:(NSInteger)value range:(NSRange)charRange API_AVAILABLE(macos(10.5));`
- `- (BOOL)shouldChangeTextInRanges:(NSArray<NSValue *> *)affectedRanges replacementStrings:(nullable NSArray<NSString *> *)replacementStrings;`
- `- (BOOL)shouldChangeTextInRange:(NSRange)affectedCharRange replacementString:(nullable NSString *)replacementString;`
- `- (void)didChangeText;`
- `- (void)breakUndoCoalescing;`
- `- (void)showFindIndicatorForRange:(NSRange)charRange API_AVAILABLE(macos(10.5));`
- `- (void)setSelectedRange:(NSRange)charRange;`
- `@property (copy) NSArray<NSValue *> *selectedRanges;`
- `@property (readonly) NSSelectionAffinity selectionAffinity;`
- `@property NSSelectionGranularity selectionGranularity;`
- `@property (copy) NSDictionary<NSAttributedStringKey, id> *selectedTextAttributes;`
- `@property (copy, null_resettable) NSColor *insertionPointColor;`
- `@property (nullable, copy) NSDictionary<NSAttributedStringKey, id> *markedTextAttributes;`
- `@property (nullable, copy) NSDictionary<NSAttributedStringKey, id> *linkTextAttributes;`
- `@property BOOL displaysLinkToolTips API_AVAILABLE(macos(10.5));`
- `@property BOOL acceptsGlyphInfo;`
- `@property BOOL usesRuler;`
- `@property BOOL usesInspectorBar API_AVAILABLE(macos(10.7));`
- `@property (getter=isContinuousSpellCheckingEnabled) BOOL continuousSpellCheckingEnabled;`
- `@property (readonly) NSInteger spellCheckerDocumentTag;`
- `@property (getter=isGrammarCheckingEnabled) BOOL grammarCheckingEnabled API_AVAILABLE(macos(10.5));`
- `@property (copy) NSDictionary<NSAttributedStringKey, id> *typingAttributes;`
- `@property (nullable, readonly, copy) NSArray<NSValue *> *rangesForUserTextChange;`
- `@property (nullable, readonly, copy) NSArray<NSValue *> *rangesForUserCharacterAttributeChange;`
- `@property (nullable, readonly, copy) NSArray<NSValue *> *rangesForUserParagraphAttributeChange;`
- `@property (readonly) NSRange rangeForUserTextChange;`
- `@property (readonly) NSRange rangeForUserCharacterAttributeChange;`
- `@property (readonly) NSRange rangeForUserParagraphAttributeChange;`
- `@property BOOL allowsDocumentBackgroundColorChange;`
- `@property (nullable, copy) NSParagraphStyle *defaultParagraphStyle;`
- `@property BOOL allowsUndo;`
- `@property (getter=isCoalescingUndo, readonly) BOOL coalescingUndo API_AVAILABLE(macos(10.6));`
- `@property BOOL allowsImageEditing API_AVAILABLE(macos(10.5));`
- `@property BOOL usesRolloverButtonForSelection API_AVAILABLE(macos(10.10));`
- `@property (nullable, weak) id<NSTextViewDelegate> delegate;`
- `@property (getter=isEditable) BOOL editable;`
- `@property (getter=isSelectable) BOOL selectable;`
- `@property (getter=isRichText) BOOL richText;`
- `@property BOOL importsGraphics;`
- `@property BOOL drawsBackground;`
- `@property (copy) NSColor *backgroundColor;`
- `@property (getter=isFieldEditor) BOOL fieldEditor;`
- `@property BOOL usesFontPanel;`
- `@property (getter=isRulerVisible) BOOL rulerVisible;`
- `@property (nullable, copy) NSArray<NSString *> *allowedInputSourceLocales API_AVAILABLE(macos(10.5));`
- `@property(nonatomic,readonly,getter=isWritingToolsActive) BOOL writingToolsActive API_AVAILABLE(macos(15.0));`
- `@property NSWritingToolsBehavior writingToolsBehavior API_AVAILABLE(macos(15.0));`
- `@property NSWritingToolsResultOptions allowedWritingToolsResultOptions API_AVAILABLE(macos(15.0));`

## category NSTextView (NSTextChecking)

```objc
@interface NSTextView (NSTextChecking)
```
- Declared in: `NSTextView.h`

- `- (NSRange)smartDeleteRangeForProposedRange:(NSRange)proposedCharRange;`
- `- (void)toggleSmartInsertDelete:(nullable id)sender;`
- `- (void)smartInsertForString:(NSString *)pasteString replacingRange:(NSRange)charRangeToReplace beforeString:(NSString * _Nullable * _Nullable)beforeString afterString:(NSString * _Nullable * _Nullable)afterString;`
- `- (nullable NSString *)smartInsertBeforeStringForString:(NSString *)pasteString replacingRange:(NSRange)charRangeToReplace;`
- `- (nullable NSString *)smartInsertAfterStringForString:(NSString *)pasteString replacingRange:(NSRange)charRangeToReplace;`
- `- (void)toggleAutomaticQuoteSubstitution:(nullable id)sender API_AVAILABLE(macos(10.5));`
- `- (void)toggleAutomaticLinkDetection:(nullable id)sender API_AVAILABLE(macos(10.5));`
- `- (void)toggleAutomaticDataDetection:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)toggleAutomaticDashSubstitution:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)toggleAutomaticTextReplacement:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)toggleAutomaticSpellingCorrection:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)checkTextInRange:(NSRange)range types:(NSTextCheckingTypes)checkingTypes options:(NSDictionary<NSTextCheckingOptionKey, id> *)options API_AVAILABLE(macos(10.6));`
- `- (void)handleTextCheckingResults:(NSArray<NSTextCheckingResult *> *)results forRange:(NSRange)range types:(NSTextCheckingTypes)checkingTypes options:(NSDictionary<NSTextCheckingOptionKey, id> *)options orthography:(NSOrthography *)orthography wordCount:(NSInteger)wordCount API_AVAILABLE(macos(10.6));`
- `- (void)orderFrontSubstitutionsPanel:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)checkTextInSelection:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)checkTextInDocument:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `@property BOOL smartInsertDeleteEnabled;`
- `@property (getter=isAutomaticQuoteSubstitutionEnabled) BOOL automaticQuoteSubstitutionEnabled API_AVAILABLE(macos(10.5));`
- `@property (getter=isAutomaticLinkDetectionEnabled) BOOL automaticLinkDetectionEnabled API_AVAILABLE(macos(10.5));`
- `@property (getter=isAutomaticDataDetectionEnabled) BOOL automaticDataDetectionEnabled API_AVAILABLE(macos(10.6));`
- `@property (getter=isAutomaticDashSubstitutionEnabled) BOOL automaticDashSubstitutionEnabled API_AVAILABLE(macos(10.6));`
- `@property (getter=isAutomaticTextReplacementEnabled) BOOL automaticTextReplacementEnabled API_AVAILABLE(macos(10.6));`
- `@property (getter=isAutomaticSpellingCorrectionEnabled) BOOL automaticSpellingCorrectionEnabled API_AVAILABLE(macos(10.6));`
- `@property NSTextCheckingTypes enabledTextCheckingTypes API_AVAILABLE(macos(10.6));`
- `@property BOOL usesFindPanel;`
- `@property BOOL usesFindBar API_AVAILABLE(macos(10.7));`
- `@property (getter=isIncrementalSearchingEnabled) BOOL incrementalSearchingEnabled API_AVAILABLE(macos(10.7));`
- `@property NSTextInputTraitType inlinePredictionType API_AVAILABLE(macos(14.0));`
- `@property NSTextInputTraitType mathExpressionCompletionType API_AVAILABLE(macos(15.0));`

## category NSTextView (NSTextView_Factory)

```objc
@interface NSTextView (NSTextView_Factory)
```
- Declared in: `NSTextView.h`

- `+ (NSScrollView *)scrollableTextView API_AVAILABLE(macos(10.14));`
- `+ (instancetype)fieldEditor API_AVAILABLE(macos(10.14));`
- `+ (NSScrollView *)scrollableDocumentContentTextView API_AVAILABLE(macos(10.14));`
- `+ (NSScrollView *)scrollablePlainDocumentContentTextView API_AVAILABLE(macos(10.14));`

## category NSTextView (NSTextView_SharingService)

```objc
@interface NSTextView (NSTextView_SharingService)
```
- Declared in: `NSTextView.h`

- `- (IBAction)orderFrontSharingServicePicker:(nullable id)sender API_AVAILABLE(macos(10.8));`

## category NSTextView (NSTextView_TextHighlight)

```objc
@interface NSTextView (NSTextView_TextHighlight)
```
- Declared in: `NSTextView.h`

- `- (void)drawTextHighlightBackgroundForTextRange:(NSTextRange *)textRange origin:(NSPoint)origin API_AVAILABLE(macos(15.0));`
- `- (IBAction)highlight:(nullable id)sender API_AVAILABLE(macos(15.0));`
- `@property (copy) NSDictionary<NSAttributedStringKey, id> *textHighlightAttributes API_AVAILABLE(macos(15.0));`

## category NSTextView (NSTextView_TouchBar)

```objc
@interface NSTextView (NSTextView_TouchBar) <NSCandidateListTouchBarItemDelegate, NSTouchBarDelegate>
```
- Declared in: `NSTextView.h`

- `- (IBAction)toggleAutomaticTextCompletion:(nullable id)sender API_AVAILABLE(macos(10.12.2));`
- `- (void)updateTouchBarItemIdentifiers API_AVAILABLE(macos(10.12.2));`
- `- (void)updateTextTouchBarItems API_AVAILABLE(macos(10.12.2));`
- `- (void)updateCandidates API_AVAILABLE(macos(10.12.2));`
- `@property (getter=isAutomaticTextCompletionEnabled) BOOL automaticTextCompletionEnabled API_AVAILABLE(macos(10.12.2));`
- `@property BOOL allowsCharacterPickerTouchBarItem API_AVAILABLE(macos(10.12.2));`
- `@property (nullable, readonly, strong) NSCandidateListTouchBarItem *candidateListTouchBarItem API_AVAILABLE(macos(10.12.2));`

## category NSToolbar (NSDeprecated)

```objc
@interface NSToolbar(NSDeprecated)
```
- Declared in: `NSToolbar.h`

- `- (void)setConfigurationFromDictionary:(NSDictionary<NSString *, id> *)configDict API_DEPRECATED("Use -setItemIdentifiers: and -setDisplayMode: instead.", macos(10.0, 15.0));`
- `@property NSToolbarSizeMode sizeMode API_UNAVAILABLE(ios) API_DEPRECATED("NSToolbarSizeMode is no longer recommended and will be ignored in the future", macos(10.0, API_TO_BE_DEPRECATED));`
- `@property (nullable, copy) NSToolbarItemIdentifier centeredItemIdentifier API_DEPRECATED("Use the centeredItemIdentifiers property instead", macos(10.14, API_TO_BE_DEPRECATED), ios(13.0, API_TO_BE_DEPRECATED));`
- `@property (nullable, strong) NSView *fullScreenAccessoryView API_DEPRECATED("Use NSTitlebarAccessoryViewController with NSWindow instead", macos(10.7,10.13));`
- `@property CGFloat fullScreenAccessoryViewMinHeight API_DEPRECATED("Use NSTitlebarAccessoryViewController and its fullScreenMinHeight property with NSWindow instead.", macos(10.7,10.13));`
- `@property CGFloat fullScreenAccessoryViewMaxHeight API_DEPRECATED("Use NSTitlebarAccessoryViewController with NSWindow instead. The max height of a titlebar accessory is implied by its view's height.", macos(10.7,10.13));`
- `@property BOOL showsBaselineSeparator API_DEPRECATED("No longer supported", macos(10.0, 15.0));`
- `@property (readonly, copy) NSDictionary<NSString *, id> *configurationDictionary API_DEPRECATED("Use -itemIdentifiers and -displayMode instead.", macos(10.0, 15.0));`

## category NSTouch (NSTouchBar)

```objc
@interface NSTouch (NSTouchBar)
```
- Declared in: `NSTouch.h`

- `- (NSPoint)locationInView:(nullable NSView *)view API_AVAILABLE(macos(10.12.2));`
- `- (NSPoint)previousLocationInView:(nullable NSView *)view API_AVAILABLE(macos(10.12.2));`
- `@property(readonly) NSTouchType type API_AVAILABLE(macos(10.12.2));`

## category NSTypesetter (NSGlyphStorageInterface)

```objc
@interface NSTypesetter (NSGlyphStorageInterface)
```
- Declared in: `NSTypesetter.h`

- `- (NSRange)characterRangeForGlyphRange:(NSRange)glyphRange actualGlyphRange:(nullable NSRangePointer)actualGlyphRange;`
- `- (NSRange)glyphRangeForCharacterRange:(NSRange)charRange actualCharacterRange:(nullable NSRangePointer)actualCharRange;`
- `- (void)getLineFragmentRect:(null_unspecified NSRectPointer)lineFragmentRect usedRect:(null_unspecified NSRectPointer)lineFragmentUsedRect remainingRect:(null_unspecified NSRectPointer)remainingRect forStartingGlyphAtIndex:(NSUInteger)startingGlyphIndex proposedRect:(NSRect)proposedRect lineSpacing:(CGFloat)lineSpacing paragraphSpacingBefore:(CGFloat)paragraphSpacingBefore paragraphSpacingAfter:(CGFloat)paragraphSpacingAfter;`
- `- (void)setLineFragmentRect:(NSRect)fragmentRect forGlyphRange:(NSRange)glyphRange usedRect:(NSRect)usedRect baselineOffset:(CGFloat)baselineOffset;`
- `- (void)setNotShownAttribute:(BOOL)flag forGlyphRange:(NSRange)glyphRange;`
- `- (void)setDrawsOutsideLineFragment:(BOOL)flag forGlyphRange:(NSRange)glyphRange;`
- `- (void)setLocation:(NSPoint)location withAdvancements:(null_unspecified const CGFloat *)advancements forStartOfGlyphRange:(NSRange)glyphRange;`
- `- (void)setAttachmentSize:(NSSize)attachmentSize forGlyphRange:(NSRange)glyphRange;`
- `- (void)setBidiLevels:(null_unspecified const uint8_t *)levels forGlyphRange:(NSRange)glyphRange;`

## category NSTypesetter (NSLayoutPhaseInterface)

```objc
@interface NSTypesetter (NSLayoutPhaseInterface)
```
- Declared in: `NSTypesetter.h`

- `- (void)willSetLineFragmentRect:(NSRectPointer)lineRect forGlyphRange:(NSRange)glyphRange usedRect:(NSRectPointer)usedRect baselineOffset:(CGFloat *)baselineOffset;`
- `- (BOOL)shouldBreakLineByWordBeforeCharacterAtIndex:(NSUInteger)charIndex;`
- `- (BOOL)shouldBreakLineByHyphenatingBeforeCharacterAtIndex:(NSUInteger)charIndex;`
- `- (float)hyphenationFactorForGlyphAtIndex:(NSUInteger)glyphIndex;`
- `- (UTF32Char)hyphenCharacterForGlyphAtIndex:(NSUInteger)glyphIndex;`
- `- (NSRect)boundingBoxForControlGlyphAtIndex:(NSUInteger)glyphIndex forTextContainer:(NSTextContainer *)textContainer proposedLineFragment:(NSRect)proposedRect glyphPosition:(NSPoint)glyphPosition characterIndex:(NSUInteger)charIndex;`

## category NSTypesetter (NSTypesetter_Deprecated)

```objc
@interface NSTypesetter (NSTypesetter_Deprecated)
```
- Declared in: `NSTypesetter.h`

- `- (NSTypesetterControlCharacterAction)actionForControlCharacterAtIndex:(NSUInteger)charIndex;`
- `- (NSUInteger)getGlyphsInRange:(NSRange)glyphsRange glyphs:(null_unspecified NSGlyph *)glyphBuffer characterIndexes:(null_unspecified NSUInteger *)charIndexBuffer glyphInscriptions:(null_unspecified NSGlyphInscription *)inscribeBuffer elasticBits:(null_unspecified BOOL *)elasticBuffer bidiLevels:(null_unspecified unsigned char *)bidiLevelBuffer API_DEPRECATED("", macos(10.3,10.13));`
- `- (void)substituteGlyphsInRange:(NSRange)glyphRange withGlyphs:(null_unspecified NSGlyph *)glyphs API_DEPRECATED("", macos(10.3,10.13));`
- `- (void)insertGlyph:(NSGlyph)glyph atGlyphIndex:(NSUInteger)glyphIndex characterIndex:(NSUInteger)characterIndex API_DEPRECATED("", macos(10.3,10.13));`
- `- (void)deleteGlyphsInRange:(NSRange)glyphRange API_DEPRECATED("", macos(10.3,10.13));`

## category NSURL (NSPasteboardSupport)

```objc
@interface NSURL(NSPasteboardSupport) <NSPasteboardWriting, NSPasteboardReading>
```
- Declared in: `NSPasteboard.h`

- `+ (nullable NSURL *)URLFromPasteboard:(NSPasteboard *)pasteBoard;`
- `- (void)writeToPasteboard:(NSPasteboard *)pasteBoard;`

## category NSView (LayoutRegions)

```objc
@interface NSView (LayoutRegions)
```
- Declared in: `NSViewLayoutRegion.h`

- `- (NSLayoutGuide *)layoutGuideForLayoutRegion:(NSViewLayoutRegion *)layoutRegion NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(26.0));`
- `- (NSEdgeInsets)edgeInsetsForLayoutRegion:(NSViewLayoutRegion *)layoutRegion NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(26.0));`
- `- (NSRect)rectForLayoutRegion:(NSViewLayoutRegion *)layoutRegion NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(26.0));`

## category NSView (NSCandidateListTouchBarItem)

```objc
@interface NSView (NSCandidateListTouchBarItem)
```
- Declared in: `NSCandidateListTouchBarItem.h`

- `@property (nullable, readonly, strong) NSCandidateListTouchBarItem *candidateListTouchBarItem API_AVAILABLE(macos(10.12.2));`

## category NSView (NSClipViewSuperview)

```objc
@interface NSView (NSClipViewSuperview)
```
- Declared in: `NSClipView.h`

- `- (void)reflectScrolledClipView:(NSClipView *)clipView;`
- `- (void)scrollClipView:(NSClipView *)clipView toPoint:(NSPoint)point;`

## category NSView (NSCompactControlSizeMetrics)

```objc
@interface NSView (NSCompactControlSizeMetrics)
```
- Declared in: `NSView.h`

- `@property BOOL prefersCompactControlSizeMetrics API_AVAILABLE(macos(26.0));`

## category NSView (NSConstraintBasedCompatibility)

```objc
@interface NSView (NSConstraintBasedCompatibility)
```
- Declared in: `NSLayoutConstraint.h`

- `@property BOOL translatesAutoresizingMaskIntoConstraints API_AVAILABLE(macos(10.7));`
- `@property (class, readonly) BOOL requiresConstraintBasedLayout API_AVAILABLE(macos(10.7));`

## category NSView (NSConstraintBasedLayoutCoreMethods)

```objc
@interface NSView (NSConstraintBasedLayoutCoreMethods)
```
- Declared in: `NSLayoutConstraint.h`

- `- (void)updateConstraintsForSubtreeIfNeeded API_AVAILABLE(macos(10.7));`
- `- (void)updateConstraints API_AVAILABLE(macos(10.7)) NS_REQUIRES_SUPER;`
- `@property BOOL needsUpdateConstraints API_AVAILABLE(macos(10.7));`

## category NSView (NSConstraintBasedLayoutDebugging)

```objc
@interface NSView (NSConstraintBasedLayoutDebugging)
```
- Declared in: `NSLayoutConstraint.h`

- `- (NSArray<NSLayoutConstraint *> *)constraintsAffectingLayoutForOrientation:(NSLayoutConstraintOrientation)orientation API_AVAILABLE(macos(10.7));`
- `- (void)exerciseAmbiguityInLayout API_AVAILABLE(macos(10.7));`
- `@property (readonly) BOOL hasAmbiguousLayout API_AVAILABLE(macos(10.7));`

## category NSView (NSConstraintBasedLayoutFittingSize)

```objc
@interface NSView (NSConstraintBasedLayoutFittingSize)
```
- Declared in: `NSLayoutConstraint.h`

- `@property (readonly) NSSize fittingSize API_AVAILABLE(macos(10.7));`

## category NSView (NSConstraintBasedLayoutInstallingConstraints)

```objc
@interface NSView (NSConstraintBasedLayoutInstallingConstraints)
```
- Declared in: `NSLayoutConstraint.h`

- `- (void)addConstraint:(NSLayoutConstraint *)constraint API_AVAILABLE(macos(10.7));`
- `- (void)addConstraints:(NSArray<NSLayoutConstraint *> *)constraints API_AVAILABLE(macos(10.7));`
- `- (void)removeConstraint:(NSLayoutConstraint *)constraint API_AVAILABLE(macos(10.7));`
- `- (void)removeConstraints:(NSArray<NSLayoutConstraint *> *)constraints API_AVAILABLE(macos(10.7));`
- `@property (readonly, strong) NSLayoutXAxisAnchor *leadingAnchor API_AVAILABLE(macos(10.11));`
- `@property (readonly, strong) NSLayoutXAxisAnchor *trailingAnchor API_AVAILABLE(macos(10.11));`
- `@property (readonly, strong) NSLayoutXAxisAnchor *leftAnchor API_AVAILABLE(macos(10.11));`
- `@property (readonly, strong) NSLayoutXAxisAnchor *rightAnchor API_AVAILABLE(macos(10.11));`
- `@property (readonly, strong) NSLayoutYAxisAnchor *topAnchor API_AVAILABLE(macos(10.11));`
- `@property (readonly, strong) NSLayoutYAxisAnchor *bottomAnchor API_AVAILABLE(macos(10.11));`
- `@property (readonly, strong) NSLayoutDimension *widthAnchor API_AVAILABLE(macos(10.11));`
- `@property (readonly, strong) NSLayoutDimension *heightAnchor API_AVAILABLE(macos(10.11));`
- `@property (readonly, strong) NSLayoutXAxisAnchor *centerXAnchor API_AVAILABLE(macos(10.11));`
- `@property (readonly, strong) NSLayoutYAxisAnchor *centerYAnchor API_AVAILABLE(macos(10.11));`
- `@property (readonly, strong) NSLayoutYAxisAnchor *firstBaselineAnchor API_AVAILABLE(macos(10.11));`
- `@property (readonly, strong) NSLayoutYAxisAnchor *lastBaselineAnchor API_AVAILABLE(macos(10.11));`
- `@property (readonly, copy) NSArray<NSLayoutConstraint *> *constraints API_AVAILABLE(macos(10.7));`

## category NSView (NSConstraintBasedLayoutLayering)

```objc
@interface NSView (NSConstraintBasedLayoutLayering)
```
- Declared in: `NSLayoutConstraint.h`

- `- (NSRect)alignmentRectForFrame:(NSRect)frame API_AVAILABLE(macos(10.7));`
- `- (NSRect)frameForAlignmentRect:(NSRect)alignmentRect API_AVAILABLE(macos(10.7));`
- `- (void)invalidateIntrinsicContentSize API_AVAILABLE(macos(10.7));`
- `- (NSLayoutPriority)contentHuggingPriorityForOrientation:(NSLayoutConstraintOrientation)orientation API_AVAILABLE(macos(10.7));`
- `- (void)setContentHuggingPriority:(NSLayoutPriority)priority forOrientation:(NSLayoutConstraintOrientation)orientation API_AVAILABLE(macos(10.7));`
- `- (NSLayoutPriority)contentCompressionResistancePriorityForOrientation:(NSLayoutConstraintOrientation)orientation API_AVAILABLE(macos(10.7));`
- `- (void)setContentCompressionResistancePriority:(NSLayoutPriority)priority forOrientation:(NSLayoutConstraintOrientation)orientation API_AVAILABLE(macos(10.7));`
- `@property (readonly) NSEdgeInsets alignmentRectInsets API_AVAILABLE(macos(10.7));`
- `@property (readonly) CGFloat firstBaselineOffsetFromTop API_AVAILABLE(macos(10.11));`
- `@property (readonly) CGFloat lastBaselineOffsetFromBottom API_AVAILABLE(macos(10.11));`
- `@property (readonly) CGFloat baselineOffsetFromBottom API_AVAILABLE(macos(10.7));`
- `@property (readonly) NSSize intrinsicContentSize API_AVAILABLE(macos(10.7));`
- `@property (getter=isHorizontalContentSizeConstraintActive) BOOL horizontalContentSizeConstraintActive API_AVAILABLE(macos(10.15));`
- `@property (getter=isVerticalContentSizeConstraintActive) BOOL verticalContentSizeConstraintActive API_AVAILABLE(macos(10.15));`

## category NSView (NSDefinition)

```objc
@interface NSView(NSDefinition)
```
- Declared in: `NSView.h`

- `- (void)showDefinitionForAttributedString:(nullable NSAttributedString *)attrString atPoint:(NSPoint)textBaselineOrigin API_AVAILABLE(macos(10.6));`
- `- (void)showDefinitionForAttributedString:(nullable NSAttributedString *)attrString range:(NSRange)targetRange options:(nullable NSDictionary<NSDefinitionOptionKey, id> *)options baselineOriginProvider:(NSPoint (^ _Nullable)(NSRange adjustedRange))originProvider API_AVAILABLE(macos(10.6));`

## category NSView (NSDeprecated)

```objc
@interface NSView(NSDeprecated)
```
- Declared in: `NSView.h`

- `- (void)dragImage:(NSImage *)image at:(NSPoint)viewLocation offset:(NSSize)initialOffset event:(NSEvent *)event pasteboard:(NSPasteboard *)pboard source:(id)sourceObj slideBack:(BOOL)slideFlag API_DEPRECATED("Use -beginDraggingSessionWithItems:event:source: instead", macos(10.0,10.7));`
- `- (BOOL)dragFile:(NSString *)filename fromRect:(NSRect)rect slideBack:(BOOL)flag event:(NSEvent *)event API_DEPRECATED("Use -beginDraggingSessionWithItems:event:source: instead", macos(10.0,10.13));`
- `- (BOOL)dragPromisedFilesOfTypes:(NSArray<NSString *> *)typeArray fromRect:(NSRect)rect source:(id)sourceObject slideBack:(BOOL)flag event:(NSEvent *)event API_DEPRECATED("Use -beginDraggingSessionWithItems:event:source: with an NSFilePromiseProvider instead", macos(10.0,10.13));`
- `- (NSPoint)convertPointToBase:(NSPoint)point API_DEPRECATED("", macos(10.5,10.7));`
- `- (NSPoint)convertPointFromBase:(NSPoint)point API_DEPRECATED("", macos(10.5,10.7));`
- `- (NSSize)convertSizeToBase:(NSSize)size API_DEPRECATED("", macos(10.5,10.7));`
- `- (NSSize)convertSizeFromBase:(NSSize)size API_DEPRECATED("", macos(10.5,10.7));`
- `- (NSRect)convertRectToBase:(NSRect)rect API_DEPRECATED("", macos(10.5,10.7));`
- `- (NSRect)convertRectFromBase:(NSRect)rect API_DEPRECATED("", macos(10.5,10.7));`
- `- (BOOL)performMnemonic:(NSString *)string API_DEPRECATED("This has always returned NO and had no effect on macOS", macos(10.0,10.8));`
- `- (BOOL)shouldDrawColor API_DEPRECATED("This method no longer does anything", macos(10.0,10.10));`
- `- (NSInteger)gState API_DEPRECATED("", macos(10.0,10.10));`
- `- (void)allocateGState API_DEPRECATED("", macos(10.0,10.10));`
- `- (oneway void)releaseGState API_DEPRECATED("", macos(10.0,10.10));`
- `- (void)setUpGState API_DEPRECATED("", macos(10.0,10.10));`
- `- (void)renewGState API_DEPRECATED("", macos(10.0,10.10));`

## category NSView (NSDisplayLink)

```objc
@interface NSView (NSDisplayLink)
```
- Declared in: `NSView.h`

- `- (CADisplayLink *)displayLinkWithTarget:(id)target selector:(SEL)selector NS_SWIFT_NAME(displayLink(target:selector:));`

## category NSView (NSDrag)

```objc
@interface NSView(NSDrag)
```
- Declared in: `NSView.h`

- `- (NSDraggingSession *)beginDraggingSessionWithItems:(NSArray<NSDraggingItem *> *)items event:(NSEvent *)event source:(id<NSDraggingSource>)source API_AVAILABLE(macos(10.7));`
- `- (void)registerForDraggedTypes:(NSArray<NSPasteboardType> *)newTypes;`
- `- (void)unregisterDraggedTypes;`
- `@property (readonly, copy) NSArray<NSPasteboardType> *registeredDraggedTypes;`

## category NSView (NSExtendedDynamicRange)

```objc
@interface NSView (NSExtendedDynamicRange)
```
- Declared in: `NSOpenGLView.h`

- `@property BOOL wantsExtendedDynamicRangeOpenGLSurface API_DEPRECATED("Use NSOpenGLView instead.", macos(10.11,10.14));`

## category NSView (NSFindIndicator)

```objc
@interface NSView(NSFindIndicator)
```
- Declared in: `NSView.h`

- `@property (getter=isDrawingFindIndicator, readonly) BOOL drawingFindIndicator API_AVAILABLE(macos(10.7));`

## category NSView (NSFullScreenMode)

```objc
@interface NSView (NSFullScreenMode)
```
- Declared in: `NSView.h`

- `- (BOOL)enterFullScreenMode:(NSScreen *)screen withOptions:(nullable NSDictionary<NSViewFullScreenModeOptionKey, id> *)options API_AVAILABLE(macos(10.5));`
- `- (void)exitFullScreenModeWithOptions:(nullable NSDictionary<NSViewFullScreenModeOptionKey, id> *)options API_AVAILABLE(macos(10.5));`
- `@property (getter=isInFullScreenMode, readonly) BOOL inFullScreenMode API_AVAILABLE(macos(10.5));`

## category NSView (NSGestureRecognizer)

```objc
@interface NSView (NSGestureRecognizer)
```
- Declared in: `NSView.h`

- `- (void)addGestureRecognizer:(NSGestureRecognizer *)gestureRecognizer API_AVAILABLE(macos(10.10));`
- `- (void)removeGestureRecognizer:(NSGestureRecognizer *)gestureRecognizer API_AVAILABLE(macos(10.10));`
- `@property (copy) NSArray<__kindof NSGestureRecognizer *> *gestureRecognizers API_AVAILABLE(macos(10.10));`

## category NSView (NSKeyboardUI)

```objc
@interface NSView(NSKeyboardUI)
```
- Declared in: `NSView.h`

- `- (void)setKeyboardFocusRingNeedsDisplayInRect:(NSRect)rect;`
- `- (void)drawFocusRingMask API_AVAILABLE(macos(10.7));`
- `- (void)noteFocusRingMaskChanged API_AVAILABLE(macos(10.7));`
- `@property (nullable, assign) NSView *nextKeyView;`
- `@property (nullable, readonly, assign) NSView *previousKeyView;`
- `@property (nullable, readonly, assign) NSView *nextValidKeyView;`
- `@property (nullable, readonly, assign) NSView *previousValidKeyView;`
- `@property (readonly) BOOL canBecomeKeyView;`
- `@property NSFocusRingType focusRingType;`
- `@property (class, readonly) NSFocusRingType defaultFocusRingType;`
- `@property (readonly) NSRect focusRingMaskBounds API_AVAILABLE(macos(10.7));`

## category NSView (NSLayoutGuideSupport)

```objc
@interface NSView (NSLayoutGuideSupport)
```
- Declared in: `NSLayoutGuide.h`

- `- (void)addLayoutGuide:(NSLayoutGuide *)guide API_AVAILABLE(macos(10.11));`
- `- (void)removeLayoutGuide:(NSLayoutGuide *)guide API_AVAILABLE(macos(10.11));`
- `@property (readonly, copy) NSArray<NSLayoutGuide *> *layoutGuides API_AVAILABLE(macos(10.11));`

## category NSView (NSOpenGLSurfaceResolution)

```objc
@interface NSView (NSOpenGLSurfaceResolution)
```
- Declared in: `NSOpenGLView.h`

- `@property BOOL wantsBestResolutionOpenGLSurface API_DEPRECATED("Use NSOpenGLView instead.", macos(10.7,10.14));`

## category NSView (NSPressureConfiguration)

```objc
@interface NSView (NSPressureConfiguration)
```
- Declared in: `NSPressureConfiguration.h`

- `@property(nullable, strong) NSPressureConfiguration *pressureConfiguration API_AVAILABLE(macos(10.11));`

## category NSView (NSPrinting)

```objc
@interface NSView(NSPrinting)
```
- Declared in: `NSView.h`

- `- (void)writeEPSInsideRect:(NSRect)rect toPasteboard:(NSPasteboard *)pasteboard;`
- `- (NSData *)dataWithEPSInsideRect:(NSRect)rect;`
- `- (void)writePDFInsideRect:(NSRect)rect toPasteboard:(NSPasteboard *)pasteboard;`
- `- (NSData *)dataWithPDFInsideRect:(NSRect)rect;`
- `- (void)print:(nullable id)sender;`
- `- (BOOL)knowsPageRange:(NSRangePointer)range;`
- `- (void)adjustPageWidthNew:(CGFloat *)newRight left:(CGFloat)oldLeft right:(CGFloat)oldRight limit:(CGFloat)rightLimit;`
- `- (void)adjustPageHeightNew:(CGFloat *)newBottom top:(CGFloat)oldTop bottom:(CGFloat)oldBottom limit:(CGFloat)bottomLimit;`
- `- (NSRect)rectForPage:(NSInteger)page;`
- `- (NSPoint)locationOfPrintRect:(NSRect)rect;`
- `- (void)drawPageBorderWithSize:(NSSize)borderSize;`
- `- (void)drawSheetBorderWithSize:(NSSize)borderSize API_DEPRECATED("This is never invoked and the NSView implementation does nothing", macos(10.0,10.14));`
- `- (void)beginDocument;`
- `- (void)endDocument;`
- `- (void)beginPageInRect:(NSRect)rect atPlacement:(NSPoint)location;`
- `- (void)endPage;`
- `@property (readonly) CGFloat heightAdjustLimit;`
- `@property (readonly) CGFloat widthAdjustLimit;`
- `@property (readonly, copy) NSAttributedString *pageHeader;`
- `@property (readonly, copy) NSAttributedString *pageFooter;`
- `@property (readonly, copy) NSString *printJobTitle;`

## category NSView (NSRulerMarkerClientViewDelegation)

```objc
@interface NSView (NSRulerMarkerClientViewDelegation)
```
- Declared in: `NSRulerView.h`

- `- (BOOL)rulerView:(NSRulerView *)ruler shouldMoveMarker:(NSRulerMarker *)marker;`
- `- (CGFloat)rulerView:(NSRulerView *)ruler willMoveMarker:(NSRulerMarker *)marker toLocation:(CGFloat)location;`
- `- (void)rulerView:(NSRulerView *)ruler didMoveMarker:(NSRulerMarker *)marker;`
- `- (BOOL)rulerView:(NSRulerView *)ruler shouldRemoveMarker:(NSRulerMarker *)marker;`
- `- (void)rulerView:(NSRulerView *)ruler didRemoveMarker:(NSRulerMarker *)marker;`
- `- (BOOL)rulerView:(NSRulerView *)ruler shouldAddMarker:(NSRulerMarker *)marker;`
- `- (CGFloat)rulerView:(NSRulerView *)ruler willAddMarker:(NSRulerMarker *)marker atLocation:(CGFloat)location;`
- `- (void)rulerView:(NSRulerView *)ruler didAddMarker:(NSRulerMarker *)marker;`
- `- (void)rulerView:(NSRulerView *)ruler handleMouseDown:(NSEvent *)event;`
- `- (void)rulerView:(NSRulerView *)ruler willSetClientView:(NSView *)newClient;`
- `- (CGFloat)rulerView:(NSRulerView *)ruler locationForPoint:(NSPoint)point API_AVAILABLE(macos(10.7));`
- `- (NSPoint)rulerView:(NSRulerView *)ruler pointForLocation:(CGFloat)point API_AVAILABLE(macos(10.7));`

## category NSView (NSSafeAreas)

```objc
@interface NSView (NSSafeAreas)
```
- Declared in: `NSView.h`

- `@property (readonly) NSEdgeInsets safeAreaInsets API_AVAILABLE(macos(11.0));`
- `@property NSEdgeInsets additionalSafeAreaInsets API_AVAILABLE(macos(11.0));`
- `@property(readonly, strong) NSLayoutGuide *safeAreaLayoutGuide API_AVAILABLE(macos(11.0));`
- `@property (readonly) NSRect safeAreaRect API_AVAILABLE(macos(11.0));`
- `@property (readonly, strong) NSLayoutGuide *layoutMarginsGuide API_AVAILABLE(macos(11.0));`

## category NSView (NSTouchBar)

```objc
@interface NSView (NSTouchBar)
```
- Declared in: `NSView.h`

- `@property NSTouchTypeMask allowedTouchTypes API_AVAILABLE(macos(10.12.2));`

## category NSView (NSTrackingArea)

```objc
@interface NSView(NSTrackingArea)
```
- Declared in: `NSView.h`

- `- (void)addTrackingArea:(NSTrackingArea *)trackingArea API_AVAILABLE(macos(10.5));`
- `- (void)removeTrackingArea:(NSTrackingArea *)trackingArea API_AVAILABLE(macos(10.5));`
- `- (void)updateTrackingAreas API_AVAILABLE(macos(10.5));`
- `- (void)addCursorRect:(NSRect)rect cursor:(NSCursor *)object;`
- `- (void)removeCursorRect:(NSRect)rect cursor:(NSCursor *)object;`
- `- (void)discardCursorRects;`
- `- (void)resetCursorRects;`
- `- (NSTrackingRectTag)addTrackingRect:(NSRect)rect owner:(id)owner userData:(nullable void *)data assumeInside:(BOOL)flag;`
- `- (void)removeTrackingRect:(NSTrackingRectTag)tag;`
- `@property (readonly, copy) NSArray<NSTrackingArea *> *trackingAreas API_AVAILABLE(macos(10.5));`

## category NSView (NSViewEnclosingMenuItem)

```objc
@interface NSView (NSViewEnclosingMenuItem)
```
- Declared in: `NSMenuItem.h`

- `@property (nullable, readonly, strong) NSMenuItem *enclosingMenuItem API_AVAILABLE(macos(10.5));`

## category NSView (NSWritingToolsCoordinator)

```objc
@interface NSView (NSWritingToolsCoordinator)
```
- Declared in: `NSView.h`

- `@property (nullable) NSWritingToolsCoordinator *writingToolsCoordinator;`

## category NSViewController (NSExtensionAdditions)

```objc
@interface NSViewController(NSExtensionAdditions) <NSExtensionRequestHandling>
```
- Declared in: `NSViewController.h`

- `@property (nullable, readonly,retain) NSExtensionContext *extensionContext API_AVAILABLE(macos(10.10));`
- `@property(nullable, strong) IBOutlet NSView *sourceItemView API_AVAILABLE(macos(10.10));`
- `@property NSPoint preferredScreenOrigin API_AVAILABLE(macos(10.10));`
- `@property(readonly) NSSize preferredMinimumSize API_AVAILABLE(macos(10.10));`
- `@property(readonly) NSSize preferredMaximumSize API_AVAILABLE(macos(10.10));`

## category NSViewController (NSViewControllerContainer)

```objc
@interface NSViewController(NSViewControllerContainer)
```
- Declared in: `NSViewController.h`

- `- (void)addChildViewController:(NSViewController *)childViewController API_AVAILABLE(macos(10.10));`
- `- (void)removeFromParentViewController API_AVAILABLE(macos(10.10));`
- `- (void)insertChildViewController:(NSViewController *)childViewController atIndex:(NSInteger)index API_AVAILABLE(macos(10.10));`
- `- (void)removeChildViewControllerAtIndex:(NSInteger)index API_AVAILABLE(macos(10.10));`
- `- (void)preferredContentSizeDidChangeForViewController:(NSViewController *)viewController API_AVAILABLE(macos(10.10));`
- `- (void)viewWillTransitionToSize:(NSSize)newSize API_AVAILABLE(macos(10.10));`
- `@property (nullable, readonly) NSViewController *parentViewController API_AVAILABLE(macos(10.10));`
- `@property (copy) NSArray<__kindof NSViewController *> *childViewControllers API_AVAILABLE(macos(10.10));`

## category NSViewController (NSViewControllerPresentation)

```objc
@interface NSViewController (NSViewControllerPresentation)
```
- Declared in: `NSViewController.h`

- `- (void)presentViewController:(NSViewController *)viewController animator:(id <NSViewControllerPresentationAnimator>)animator API_AVAILABLE(macos(10.10));`
- `- (void)dismissViewController:(NSViewController *)viewController API_AVAILABLE(macos(10.10));`
- `- (IBAction)dismissController:(nullable id)sender API_AVAILABLE(macos(10.10));`
- `@property (nullable, readonly) NSArray<__kindof NSViewController *> *presentedViewControllers API_AVAILABLE(macos(10.10));`
- `@property (nullable, readonly, assign) NSViewController *presentingViewController API_AVAILABLE(macos(10.10));`

## category NSViewController (NSViewControllerPresentationAndTransitionStyles)

```objc
@interface NSViewController(NSViewControllerPresentationAndTransitionStyles)
```
- Declared in: `NSViewController.h`

- `- (void)presentViewControllerAsSheet:(NSViewController *)viewController API_AVAILABLE(macos(10.10));`
- `- (void)presentViewControllerAsModalWindow:(NSViewController *)viewController API_AVAILABLE(macos(10.10));`
- `- (void)presentViewController:(NSViewController *)viewController asPopoverRelativeToRect:(NSRect)positioningRect ofView:(NSView *)positioningView preferredEdge:(NSRectEdge)preferredEdge behavior:(NSPopoverBehavior)behavior API_AVAILABLE(macos(10.10));`
- `- (void)presentViewController:(NSViewController *)viewController asPopoverRelativeToRect:(NSRect)positioningRect ofView:(NSView *)positioningView preferredEdge:(NSRectEdge)preferredEdge behavior:(NSPopoverBehavior)behavior hasFullSizeContent:(BOOL)hasFullSizeContent API_AVAILABLE(macos(14.0));`
- `- (void)transitionFromViewController:(NSViewController *)fromViewController toViewController:(NSViewController *)toViewController options:(NSViewControllerTransitionOptions)options completionHandler:(void (^ _Nullable)(void))completion API_AVAILABLE(macos(10.10));`

## category NSViewController (NSViewControllerStoryboardingMethods)

```objc
@interface NSViewController (NSViewControllerStoryboardingMethods)
```
- Declared in: `NSViewController.h`

- `@property(nullable, readonly, strong) NSStoryboard *storyboard API_AVAILABLE(macos(10.10));`

## category NSWindow (NSConstraintBasedLayoutAnchoring)

```objc
@interface NSWindow (NSConstraintBasedLayoutAnchoring)
```
- Declared in: `NSLayoutConstraint.h`

- `- (NSLayoutAttribute)anchorAttributeForOrientation:(NSLayoutConstraintOrientation)orientation;`
- `- (void)setAnchorAttribute:(NSLayoutAttribute)attr forOrientation:(NSLayoutConstraintOrientation)orientation;`

## category NSWindow (NSConstraintBasedLayoutCoreMethods)

```objc
@interface NSWindow (NSConstraintBasedLayoutCoreMethods)
```
- Declared in: `NSLayoutConstraint.h`

- `- (void)updateConstraintsIfNeeded API_AVAILABLE(macos(10.7));`
- `- (void)layoutIfNeeded API_AVAILABLE(macos(10.7));`

## category NSWindow (NSConstraintBasedLayoutDebugging)

```objc
@interface NSWindow (NSConstraintBasedLayoutDebugging)
```
- Declared in: `NSLayoutConstraint.h`

- `- (void)visualizeConstraints:(nullable NSArray<NSLayoutConstraint *> *)constraints API_AVAILABLE(macos(10.7));`

## category NSWindow (NSCursorRect)

```objc
@interface NSWindow(NSCursorRect)
```
- Declared in: `NSWindow.h`

- `- (void)disableCursorRects;`
- `- (void)enableCursorRects;`
- `- (void)discardCursorRects;`
- `- (void)invalidateCursorRectsForView:(NSView *)view;`
- `- (void)resetCursorRects;`
- `@property (readonly) BOOL areCursorRectsEnabled;`

## category NSWindow (NSDeprecated)

```objc
@interface NSWindow(NSDeprecated)
```
- Declared in: `NSWindow.h`

- `- (void)cacheImageInRect:(NSRect)rect API_DEPRECATED("This method shouldn’t be used as it doesn’t work in all drawing situations;`
- `- (void)restoreCachedImage API_DEPRECATED("This method shouldn’t be used as it doesn’t work in all drawing situations;`
- `- (void)discardCachedImage API_DEPRECATED("This method shouldn’t be used as it doesn’t work in all drawing situations;`
- `+ (void)menuChanged:(NSMenu *)menu API_DEPRECATED("This method does not do anything and should not be called.", macos(10.0,10.11));`
- `- (NSInteger)gState API_DEPRECATED("This method is unused and should not be called.", macos(10.0,10.10));`
- `- (NSPoint)convertBaseToScreen:(NSPoint)point API_DEPRECATED("Use -convertRectToScreen: or -convertPointToScreen: instead", macos(10.0,10.7));`
- `- (NSPoint)convertScreenToBase:(NSPoint)point API_DEPRECATED("Use -convertRectFromScreen or -convertPointFromScreen: instead", macos(10.0,10.7));`
- `- (CGFloat)userSpaceScaleFactor API_DEPRECATED("Use -convertRectToBacking: and -backingScaleFactor instead", macos(10.4,10.7));`
- `- (void)useOptimizedDrawing:(BOOL)flag API_DEPRECATED("This method does not do anything and should not be called.", macos(10.0,10.10));`
- `- (BOOL)canStoreColor API_DEPRECATED("This method does not do anything and should not be called.", macos(10.0,10.10));`
- `- (void)disableFlushWindow API_DEPRECATED("Use +[NSAnimationContext runAnimationGroup:completionHandler:] to perform atomic updates across runloop invocations.", macos(10.0,10.14));`
- `- (void)enableFlushWindow API_DEPRECATED("Use +[NSAnimationContext runAnimationGroup:completionHandler:] to perform atomic updates across runloop invocations.", macos(10.0,10.14));`
- `- (void)flushWindow API_DEPRECATED("Allow AppKit's automatic deferred display mechanism to take care of flushing any graphics contexts as needed.", macos(10.0,10.14));`
- `- (void)flushWindowIfNeeded API_DEPRECATED("Allow AppKit's automatic deferred display mechanism to take care of flushing any graphics contexts as needed.", macos(10.0,10.14));`
- `- (nullable NSWindow *)initWithWindowRef:(void * )windowRef API_DEPRECATED("This method should not be used.", macos(10.0,15.0));`
- `- (void)disableScreenUpdatesUntilFlush API_DEPRECATED("This method does not do anything and should not be called.", macos(10.0,15.0));`
- `@property (getter=isFlushWindowDisabled, readonly) BOOL flushWindowDisabled API_DEPRECATED("Use +[NSAnimationContext runAnimationGroup:completionHandler:] to perform atomic updates across runloop invocations.", macos(10.0,10.14));`
- `@property (getter=isAutodisplay) BOOL autodisplay API_DEPRECATED("Use +[NSAnimationContext runAnimationGroup:completionHandler:] to temporarily prevent AppKit's automatic deferred display mechanism from drawing.", macos(10.0,10.14));`
- `@property (nullable, readonly, strong) NSGraphicsContext *graphicsContext API_DEPRECATED("Add instances of NSView to display content in a window.", macos(10.0,10.14));`
- `@property (getter=isOneShot) BOOL oneShot API_DEPRECATED("This property does not do anything and should not be used", macos(10.0,10.14));`
- `@property NSWindowBackingLocation preferredBackingLocation API_DEPRECATED("This property does not do anything and should not be used", macos(10.5,10.14));`
- `@property (readonly) NSWindowBackingLocation backingLocation API_DEPRECATED("This property does not do anything and should not be used", macos(10.5,10.14));`
- `@property BOOL showsResizeIndicator API_DEPRECATED("This property does not do anything and should not be used.", macos(10.0,15.0));`
- `@property (readonly) void * windowRef NS_RETURNS_INNER_POINTER API_DEPRECATED("This method should not be used.", macos(10.0,15.0));`

## category NSWindow (NSDisplayLink)

```objc
@interface NSWindow (NSDisplayLink)
```
- Declared in: `NSWindow.h`

- `- (CADisplayLink *)displayLinkWithTarget:(id)target selector:(SEL)selector NS_SWIFT_NAME(displayLink(target:selector:));`

## category NSWindow (NSDrag)

```objc
@interface NSWindow(NSDrag)
```
- Declared in: `NSWindow.h`

- `- (NSDraggingSession *)beginDraggingSessionWithItems:(NSArray<NSDraggingItem *> *)items event:(NSEvent *)event source:(id<NSDraggingSource>)source NS_SWIFT_NAME(beginDraggingSession(items:event:source:)) API_AVAILABLE(macos(15.0));`
- `- (void)dragImage:(NSImage *)image at:(NSPoint)baseLocation offset:(NSSize)initialOffset event:(NSEvent *)event pasteboard:(NSPasteboard *)pboard source:(id)sourceObj slideBack:(BOOL)slideFlag API_DEPRECATED("Use -[NSWindow beginDraggingSessionWithItems:event:source:] instead.", macos(10.0, API_TO_BE_DEPRECATED));`
- `- (void)registerForDraggedTypes:(NSArray<NSPasteboardType> *)newTypes;`
- `- (void)unregisterDraggedTypes;`

## category NSWindow (NSDrawers)

```objc
@interface NSWindow(NSDrawers)
```
- Declared in: `NSDrawer.h`

- `@property (nullable, readonly, copy) NSArray<NSDrawer *> *drawers API_DEPRECATED("Drawers are deprecated;`

## category NSWindow (NSEvent)

```objc
@interface NSWindow(NSEvent)
```
- Declared in: `NSWindow.h`

- `- (void)trackEventsMatchingMask:(NSEventMask)mask timeout:(NSTimeInterval)timeout mode:(NSRunLoopMode)mode handler:(void (NS_NOESCAPE ^)(NSEvent *_Nullable event, BOOL *stop))trackingHandler API_AVAILABLE(macos(10.10));`
- `- (nullable NSEvent *)nextEventMatchingMask:(NSEventMask)mask;`
- `- (nullable NSEvent *)nextEventMatchingMask:(NSEventMask)mask untilDate:(nullable NSDate *)expiration inMode:(NSRunLoopMode)mode dequeue:(BOOL)deqFlag;`
- `- (void)discardEventsMatchingMask:(NSEventMask)mask beforeEvent:(nullable NSEvent *)lastEvent;`
- `- (void)postEvent:(NSEvent *)event atStart:(BOOL)flag;`
- `- (void)sendEvent:(NSEvent *)event;`
- `@property (nullable, readonly, strong) NSEvent *currentEvent;`
- `@property BOOL acceptsMouseMovedEvents;`
- `@property BOOL ignoresMouseEvents;`
- `@property (readonly) NSPoint mouseLocationOutsideOfEventStream;`

## category NSWindow (NSScripting)

```objc
@interface NSWindow(NSScripting)
```
- Declared in: `NSWindowScripting.h`

- `- (void)setIsMiniaturized:(BOOL)flag;`
- `- (void)setIsVisible:(BOOL)flag;`
- `- (void)setIsZoomed:(BOOL)flag;`
- `- (nullable id)handleCloseScriptCommand:(NSCloseCommand *)command;`
- `- (nullable id)handlePrintScriptCommand:(NSScriptCommand *)command;`
- `- (nullable id)handleSaveScriptCommand:(NSScriptCommand *)command;`
- `@property (readonly) BOOL hasCloseBox;`
- `@property (readonly) BOOL hasTitleBar;`
- `@property (getter=isFloatingPanel, readonly) BOOL floatingPanel;`
- `@property (getter=isMiniaturizable, readonly) BOOL miniaturizable;`
- `@property (getter=isModalPanel, readonly) BOOL modalPanel;`
- `@property (getter=isResizable, readonly) BOOL resizable;`
- `@property (getter=isZoomable, readonly) BOOL zoomable;`
- `@property NSInteger orderedIndex;`

## category NSWindow (NSUserInterfaceRestoration)

```objc
@interface NSWindow (NSUserInterfaceRestoration)
```
- Declared in: `NSWindowRestoration.h`

- `- (void)disableSnapshotRestoration;`
- `- (void)enableSnapshotRestoration;`
- `@property (getter=isRestorable) BOOL restorable API_AVAILABLE(macos(10.7));`
- `@property (nullable, assign) Class<NSWindowRestoration> restorationClass API_AVAILABLE(macos(10.7));`

## category NSWindowController (NSWindowControllerDismissing)

```objc
@interface NSWindowController (NSWindowControllerDismissing)
```
- Declared in: `NSWindowController.h`

- `- (IBAction)dismissController:(nullable id)sender API_AVAILABLE(macos(10.10));`

## category NSWindowController (NSWindowControllerStoryboardingMethods)

```objc
@interface NSWindowController (NSWindowControllerStoryboardingMethods)
```
- Declared in: `NSWindowController.h`

- `@property(nullable, readonly, strong) NSStoryboard *storyboard API_AVAILABLE(macos(10.10));`

## category NSWorkspace (NSDeprecated)

```objc
@interface NSWorkspace (NSDeprecated)
```
- Declared in: `NSWorkspace.h`

- `- (BOOL)openFile:(NSString *)fullPath API_DEPRECATED("Use -[NSWorkspace openURL:] instead.", macos(10.0, 11.0));`
- `- (BOOL)openFile:(NSString *)fullPath withApplication:(nullable NSString *)appName API_DEPRECATED("Use -[NSWorkspace openURLs:withApplicationAtURL:configuration:completionHandler:] instead.", macos(10.0, 11.0));`
- `- (BOOL)openFile:(NSString *)fullPath withApplication:(nullable NSString *)appName andDeactivate:(BOOL)flag API_DEPRECATED("Use -[NSWorkspace openURLs:withApplicationAtURL:configuration:completionHandler:] instead.", macos(10.0, 11.0));`
- `- (BOOL)launchApplication:(NSString *)appName API_DEPRECATED("Use -[NSWorkspace openApplicationAtURL:configuration:completionHandler:] instead.", macos(10.0, 11.0));`
- `- (nullable NSRunningApplication *)launchApplicationAtURL:(NSURL *)url options:(NSWorkspaceLaunchOptions)options configuration:(NSDictionary<NSWorkspaceLaunchConfigurationKey, id> *)configuration error:(NSError **)error API_DEPRECATED("Use -[NSWorkspace openApplicationAtURL:configuration:completionHandler:] instead.", macos(10.6, 11.0));`
- `- (nullable NSRunningApplication *)openURL:(NSURL *)url options:(NSWorkspaceLaunchOptions)options configuration:(NSDictionary<NSWorkspaceLaunchConfigurationKey, id> *)configuration error:(NSError **)error API_DEPRECATED("Use -[NSWorkspace openURL:configuration:completionHandler:] instead.", macos(10.10, 11.0));`
- `- (nullable NSRunningApplication *)openURLs:(NSArray<NSURL *> *)urls withApplicationAtURL:(NSURL *)applicationURL options:(NSWorkspaceLaunchOptions)options configuration:(NSDictionary<NSWorkspaceLaunchConfigurationKey, id> *)configuration error:(NSError **)error API_DEPRECATED("Use -[NSWorkspace openURLs:withApplicationAtURL:configuration:completionHandler:] instead.", macos(10.10, 11.0));`
- `- (BOOL)launchApplication:(NSString *)appName showIcon:(BOOL)showIcon autolaunch:(BOOL)autolaunch API_DEPRECATED("Use -[NSWorkspace openApplicationAtURL:configuration:completionHandler:] instead.", macos(10.0, 11.0));`
- `- (nullable NSString *)fullPathForApplication:(NSString *)appName API_DEPRECATED("Use -[NSWorkspace URLForApplicationWithBundleIdentifier:] instead.", macos(10.0, 11.0));`
- `- (nullable NSString *)absolutePathForAppBundleWithIdentifier:(NSString *)bundleIdentifier API_DEPRECATED("Use -[NSWorkspace URLForApplicationWithBundleIdentifier:] instead.", macos(10.0, 11.0));`
- `- (BOOL)launchAppWithBundleIdentifier:(NSString *)bundleIdentifier options:(NSWorkspaceLaunchOptions)options additionalEventParamDescriptor:(nullable NSAppleEventDescriptor *)descriptor launchIdentifier:(NSNumber * _Nullable * _Nullable)identifier API_DEPRECATED("Use -[NSWorkspace openApplicationAtURL:configuration:completionHandler:] instead.", macos(10.0, 11.0));`
- `- (BOOL)openURLs:(NSArray<NSURL *> *)urls withAppBundleIdentifier:(nullable NSString *)bundleIdentifier options:(NSWorkspaceLaunchOptions)options additionalEventParamDescriptor:(nullable NSAppleEventDescriptor *)descriptor launchIdentifiers:(NSArray<NSNumber *> * _Nullable * _Nullable)identifiers API_DEPRECATED("Use -[NSWorkspace openURLs:withApplicationAtURL:configuration:completionHandler:] instead.", macos(10.10, 11.0));`
- `- (BOOL)openTempFile:(NSString *)fullPath API_DEPRECATED("", macos(10.0,10.6));`
- `- (void)findApplications API_DEPRECATED("", macos(10.0,10.6));`
- `- (void)noteUserDefaultsChanged API_DEPRECATED("", macos(10.0,10.6));`
- `- (void)slideImage:(NSImage *)image from:(NSPoint)fromPoint to:(NSPoint)toPoint API_DEPRECATED("", macos(10.0,10.6));`
- `- (void)checkForRemovableMedia API_DEPRECATED("", macos(10.0,10.6));`
- `- (void)noteFileSystemChanged API_DEPRECATED("", macos(10.0,10.6));`
- `- (BOOL)fileSystemChanged API_DEPRECATED("", macos(10.0,10.6));`
- `- (BOOL)userDefaultsChanged API_DEPRECATED("", macos(10.0,10.6));`
- `- (nullable NSArray *)mountNewRemovableMedia API_DEPRECATED("", macos(10.0,10.6));`
- `- (nullable NSDictionary *)activeApplication API_DEPRECATED("Use -[NSWorkspace frontmostApplication] instead.", macos(10.0,10.11));`
- `- (nullable NSArray *)mountedLocalVolumePaths API_DEPRECATED("Use -[NSFileManager mountedVolumeURLsIncludingResourceValuesForKeys:options:] instead.", macos(10.0,10.11));`
- `- (nullable NSArray *)mountedRemovableMedia API_DEPRECATED("Use -[NSFileManager mountedVolumeURLsIncludingResourceValuesForKeys:options:] instead.", macos(10.0,10.11));`
- `- (nullable NSArray *)launchedApplications API_DEPRECATED("Use -[NSWorkspace runningApplications] instead.", macos(10.0,10.7));`
- `- (BOOL)openFile:(NSString *)fullPath fromImage:(nullable NSImage *)image at:(NSPoint)point inView:(nullable NSView *)view API_DEPRECATED("Use -[NSWorkspace openURL:] instead.", macos(10.0,10.11));`
- `- (BOOL)performFileOperation:(NSWorkspaceFileOperationName)operation source:(NSString *)source destination:(NSString *)destination files:(NSArray *)files tag:(nullable NSInteger *)tag API_DEPRECATED("", macos(10.0,10.11));`
- `- (BOOL)getInfoForFile:(NSString *)fullPath application:(NSString * _Nullable* _Nullable)appName type:(NSString * _Nullable* _Nullable)type API_DEPRECATED("Use -[NSWorkspace URLForApplicationToOpenURL:] to get the URL of an application that will open a given item, or -[NSURL getResourceValue:forKey:error:] with NSURLContentTypeKey to get the type of the given item.", macos(10.0, 12.0));`
- `- (NSImage *)iconForFileType:(NSString *)fileType API_DEPRECATED("Use -[NSWorkspace iconForContentType:] instead.", macos(10.0, 12.0));`
- `- (nullable NSString *)typeOfFile:(NSString *)absoluteFilePath error:(NSError **)outError API_DEPRECATED("Use -[NSURL getResourceValue:forKey:error:] with NSURLContentTypeKey instead.", macos(10.5, 12.0));`
- `- (nullable NSString *)localizedDescriptionForType:(NSString *)typeName API_DEPRECATED("Use UTType.localizedDescription instead.", macos(10.5, 12.0));`
- `- (nullable NSString *)preferredFilenameExtensionForType:(NSString *)typeName API_DEPRECATED("Use UTType.preferredFilenameExtension instead.", macos(10.5, 12.0));`
- `- (BOOL)filenameExtension:(NSString *)filenameExtension isValidForType:(NSString *)typeName API_DEPRECATED("Use +[UTType typesWithTag:tagClass:conformingToType:] to get a list of candidate types, then check if the input type conforms to any of them.", macos(10.5, 12.0));`
- `- (BOOL)type:(NSString *)firstTypeName conformsToType:(NSString *)secondTypeName API_DEPRECATED("Use -[UTType conformsToType:] instead.", macos(10.5, 12.0));`

## category NSWorkspace (NSDesktopImages)

```objc
@interface NSWorkspace (NSDesktopImages)
```
- Declared in: `NSWorkspace.h`

- `- (BOOL)setDesktopImageURL:(NSURL *)url forScreen:(NSScreen *)screen options:(NSDictionary<NSWorkspaceDesktopImageOptionKey, id> *)options error:(NSError **)error API_AVAILABLE(macos(10.6));`
- `- (nullable NSURL *)desktopImageURLForScreen:(NSScreen *)screen API_AVAILABLE(macos(10.6));`
- `- (nullable NSDictionary<NSWorkspaceDesktopImageOptionKey, id> *)desktopImageOptionsForScreen:(NSScreen *)screen API_AVAILABLE(macos(10.6));`

## category NSWorkspace (NSWorkspaceAccessibility)

```objc
@interface NSWorkspace (NSWorkspaceAccessibility)
```
- Declared in: `NSAccessibility.h`

- `@property (readonly, getter=isVoiceOverEnabled) BOOL voiceOverEnabled API_AVAILABLE(macos(10.13));`
- `@property (readonly, getter=isSwitchControlEnabled) BOOL switchControlEnabled API_AVAILABLE(macos(10.13));`

## category NSWorkspace (NSWorkspaceAccessibilityDisplay)

```objc
@interface NSWorkspace (NSWorkspaceAccessibilityDisplay)
```
- Declared in: `NSAccessibility.h`

- `@property (readonly) BOOL accessibilityDisplayShouldIncreaseContrast API_AVAILABLE(macos(10.10));`
- `@property (readonly) BOOL accessibilityDisplayShouldDifferentiateWithoutColor API_AVAILABLE(macos(10.10));`
- `@property (readonly) BOOL accessibilityDisplayShouldReduceTransparency API_AVAILABLE(macos(10.10));`
- `@property (readonly) BOOL accessibilityDisplayShouldReduceMotion API_AVAILABLE(macos(10.12));`
- `@property (readonly) BOOL accessibilityDisplayShouldInvertColors API_AVAILABLE(macos(10.12));`

## category NSWorkspace (NSWorkspaceAuthorization)

```objc
@interface NSWorkspace (NSWorkspaceAuthorization)
```
- Declared in: `NSWorkspace.h`

- `- (void)requestAuthorizationOfType:(NSWorkspaceAuthorizationType)type completionHandler:(void (^)(NSWorkspaceAuthorization * _Nullable authorization, NSError * _Nullable error))completionHandler API_AVAILABLE(macos(10.14));`

## category NSWorkspace (NSWorkspaceRunningApplications)

```objc
@interface NSWorkspace (NSWorkspaceRunningApplications)
```
- Declared in: `NSRunningApplication.h`

- `@property (readonly, copy) NSArray<NSRunningApplication *> *runningApplications API_AVAILABLE(macos(10.6));`

## class NSATSTypesetter

```objc
@interface NSATSTypesetter : NSTypesetter
```
- Inherits from: `NSTypesetter`
- Declared in: `NSATSTypesetter.h`

- `@property (class, readonly, strong) NSATSTypesetter *sharedTypesetter;`

## class NSAccessibilityCustomAction

```objc
@interface NSAccessibilityCustomAction : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSAccessibilityCustomAction.h`

- `- (instancetype)initWithName:(NSString *)name handler:(BOOL(^ _Nullable)(void))handler;`
- `- (instancetype)initWithName:(NSString *)name target:(id<NSObject>)target selector:(SEL)selector;`
- `@property (copy) NSString *name;`
- `@property (nullable, copy) BOOL (^handler)(void);`
- `@property (nullable, weak) id<NSObject> target;`
- `@property (nullable) SEL selector;`

## class NSAccessibilityCustomRotor

```objc
@interface NSAccessibilityCustomRotor : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSAccessibilityCustomRotor.h`

- `- (instancetype)initWithLabel:(NSString *)label itemSearchDelegate:(id<NSAccessibilityCustomRotorItemSearchDelegate>)itemSearchDelegate;`
- `- (instancetype)initWithRotorType:(NSAccessibilityCustomRotorType)rotorType itemSearchDelegate:(id<NSAccessibilityCustomRotorItemSearchDelegate>)itemSearchDelegate;`
- `@property NSAccessibilityCustomRotorType type;`
- `@property (copy) NSString *label;`
- `@property (weak) id<NSAccessibilityCustomRotorItemSearchDelegate> itemSearchDelegate;`
- `@property (nullable, weak) id<NSAccessibilityElementLoading> itemLoadingDelegate;`

## class NSAccessibilityCustomRotorItemResult

```objc
@interface NSAccessibilityCustomRotorItemResult : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSAccessibilityCustomRotor.h`

- `+ (instancetype)new NS_UNAVAILABLE;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `- (instancetype)initWithTargetElement:(id<NSAccessibilityElement>)targetElement NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithItemLoadingToken:(NSAccessibilityLoadingToken)itemLoadingToken customLabel:(NSString *)customLabel NS_DESIGNATED_INITIALIZER;`
- `@property (nullable, weak, readonly) id<NSAccessibilityElement> targetElement;`
- `@property (nullable, strong, readonly) NSAccessibilityLoadingToken itemLoadingToken;`
- `@property NSRange targetRange;`
- `@property (nullable, copy) NSString *customLabel;`

## class NSAccessibilityCustomRotorSearchParameters

```objc
@interface NSAccessibilityCustomRotorSearchParameters : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSAccessibilityCustomRotor.h`

- `@property (nullable, strong) NSAccessibilityCustomRotorItemResult *currentItem;`
- `@property NSAccessibilityCustomRotorSearchDirection searchDirection;`
- `@property (copy) NSString *filterString;`

## class NSAccessibilityElement

```objc
@interface NSAccessibilityElement : NSObject <NSAccessibility>
```
- Inherits from: `NSObject`
- Adopts: `NSAccessibility`
- Declared in: `NSAccessibilityElement.h`

- `+ (id)accessibilityElementWithRole:(NSAccessibilityRole)role frame:(NSRect)frame label:(nullable NSString *)label parent:(nullable id)parent;`
- `- (void)accessibilityAddChildElement:(NSAccessibilityElement *)childElement;`
- `@property NSRect accessibilityFrameInParentSpace;`

## class NSActionCell

```objc
@interface NSActionCell : NSCell
```
- Inherits from: `NSCell`
- Declared in: `NSActionCell.h`

- `@property (nullable, weak) id target;`
- `@property (nullable) SEL action;`
- `@property NSInteger tag;`

## class NSAdaptiveImageGlyph

```objc
@interface NSAdaptiveImageGlyph : NSObject <NSCopying, NSSecureCoding, CTAdaptiveImageProviding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSSecureCoding, CTAdaptiveImageProviding`
- Declared in: `NSAdaptiveImageGlyph.h`

- `- (instancetype)initWithImageContent:(NSData *)imageContent NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `@property (readonly) NSData *imageContent;`
- `@property (readonly) NSString *contentIdentifier;`
- `@property (readonly, copy) NSString *contentDescription;`
- `@property (class, readonly) UTType *contentType;`

## class NSAlert

```objc
@interface NSAlert : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSAlert.h`

- `+ (NSAlert *)alertWithError:(NSError *)error;`
- `- (NSButton *)addButtonWithTitle:(NSString *)title;`
- `- (void)layout API_AVAILABLE(macos(10.5));`
- `- (NSModalResponse)runModal;`
- `- (void)beginSheetModalForWindow:(NSWindow *)sheetWindow completionHandler:(void (^ _Nullable)(NSModalResponse returnCode))handler API_AVAILABLE(macos(10.9));`
- `@property (copy) NSString *messageText;`
- `@property (copy) NSString *informativeText;`
- `@property (null_resettable, strong) NSImage *icon;`
- `@property (readonly, copy) NSArray<NSButton *> *buttons;`
- `@property NSAlertStyle alertStyle;`
- `@property BOOL showsHelp;`
- `@property (nullable, copy) NSHelpAnchorName helpAnchor;`
- `@property (nullable, weak) id<NSAlertDelegate> delegate;`
- `@property (nullable, strong) NSView *accessoryView API_AVAILABLE(macos(10.5));`
- `@property BOOL showsSuppressionButton API_AVAILABLE(macos(10.5));`
- `@property (nullable, readonly, strong) NSButton *suppressionButton API_AVAILABLE(macos(10.5));`
- `@property (readonly, strong) NSWindow *window;`

## class NSAlignmentFeedbackFilter

```objc
@interface NSAlignmentFeedbackFilter : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSAlignmentFeedbackFilter.h`

- `- (void)updateWithEvent:(NSEvent *)event;`
- `- (void)updateWithPanRecognizer:(NSPanGestureRecognizer *)panRecognizer;`
- `- (nullable id<NSAlignmentFeedbackToken>)alignmentFeedbackTokenForMovementInView:(nullable NSView *)view previousPoint:(NSPoint)previousPoint alignedPoint:(NSPoint)alignedPoint defaultPoint:(NSPoint)defaultPoint;`
- `- (nullable id<NSAlignmentFeedbackToken>)alignmentFeedbackTokenForHorizontalMovementInView:(nullable NSView *)view previousX:(CGFloat)previousX alignedX:(CGFloat)alignedX defaultX:(CGFloat)defaultX;`
- `- (nullable id<NSAlignmentFeedbackToken>)alignmentFeedbackTokenForVerticalMovementInView:(nullable NSView *)view previousY:(CGFloat)previousY alignedY:(CGFloat)alignedY defaultY:(CGFloat)defaultY;`
- `- (void)performFeedback:(NSArray<id<NSAlignmentFeedbackToken>> *)alignmentFeedbackTokens performanceTime:(NSHapticFeedbackPerformanceTime)performanceTime;`
- `@property (class, readonly) NSEventMask inputEventMask;`

## class NSAnimation

```objc
@interface NSAnimation : NSObject <NSCopying, NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSCoding`
- Declared in: `NSAnimation.h`

- `- (instancetype)initWithDuration:(NSTimeInterval)duration animationCurve:(NSAnimationCurve)animationCurve NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)startAnimation;`
- `- (void)stopAnimation;`
- `- (void)addProgressMark:(NSAnimationProgress)progressMark;`
- `- (void)removeProgressMark:(NSAnimationProgress)progressMark;`
- `- (void)startWhenAnimation:(NSAnimation *)animation reachesProgress:(NSAnimationProgress)startProgress;`
- `- (void)stopWhenAnimation:(NSAnimation *)animation reachesProgress:(NSAnimationProgress)stopProgress;`
- `- (void)clearStartAnimation;`
- `- (void)clearStopAnimation;`
- `@property (getter=isAnimating, readonly) BOOL animating;`
- `@property NSAnimationProgress currentProgress;`
- `@property NSTimeInterval duration;`
- `@property NSAnimationBlockingMode animationBlockingMode;`
- `@property float frameRate;`
- `@property NSAnimationCurve animationCurve;`
- `@property (readonly) float currentValue;`
- `@property (nullable, weak) id<NSAnimationDelegate> delegate;`
- `@property (copy) NSArray<NSNumber *> *progressMarks;`
- `@property (nullable, readonly, copy) NSArray<NSRunLoopMode> *runLoopModesForAnimating;`

## class NSAnimationContext

```objc
@interface NSAnimationContext : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSAnimationContext.h`

- `+ (void)runAnimationGroup:(void (NS_NOESCAPE ^)(NSAnimationContext * context))changes completionHandler:(nullable void (^)(void))completionHandler API_AVAILABLE(macos(10.7));`
- `+ (void)runAnimationGroup:(void (NS_NOESCAPE ^)(NSAnimationContext * context))changes API_AVAILABLE(macos(10.12));`
- `+ (void)beginGrouping;`
- `+ (void)endGrouping;`
- `@property (class, readonly, strong) NSAnimationContext *currentContext;`
- `@property NSTimeInterval duration;`
- `@property (nullable, strong) CAMediaTimingFunction *timingFunction API_AVAILABLE(macos(10.7));`
- `@property (nullable, copy) void (^completionHandler)(void) API_AVAILABLE(macos(10.7));`
- `@property BOOL allowsImplicitAnimation API_AVAILABLE(macos(10.8));`

## class NSAppearance

```objc
@interface NSAppearance : NSObject <NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSSecureCoding`
- Declared in: `NSAppearance.h`

- `- (void)performAsCurrentDrawingAppearance:(void (NS_NOESCAPE ^)(void))block API_AVAILABLE(macos(11.0));`
- `+ (nullable NSAppearance *)appearanceNamed:(NSAppearanceName)name;`
- `- (nullable instancetype)initWithAppearanceNamed:(NSAppearanceName)name bundle:(nullable NSBundle *)bundle NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (nullable NSAppearanceName)bestMatchFromAppearancesWithNames:(NSArray<NSAppearanceName> *)appearances API_AVAILABLE(macos(10.14));`
- `@property (readonly, copy) NSAppearanceName name API_AVAILABLE(macos(10.9));`
- `@property (class, null_resettable, strong) NSAppearance *currentAppearance API_DEPRECATED("Use -performAsCurrentDrawingAppearance: to temporarily set the drawing appearance, or +currentDrawingAppearance to access the currently drawing appearance.", macos(10.9, 12.0));`
- `@property (class, readonly, strong) NSAppearance *currentDrawingAppearance API_AVAILABLE(macos(11.0));`
- `@property (readonly) BOOL allowsVibrancy API_AVAILABLE(macos(10.10));`

## class NSApplication

```objc
@interface NSApplication : NSResponder <NSUserInterfaceValidations, NSMenuItemValidation, NSAccessibilityElement, NSAccessibility>
```
- Inherits from: `NSResponder`
- Adopts: `NSUserInterfaceValidations, NSMenuItemValidation, NSAccessibilityElement, NSAccessibility`
- Declared in: `NSApplication.h`

- `- (void)hide:(nullable id)sender;`
- `- (void)unhide:(nullable id)sender;`
- `- (void)unhideWithoutActivation;`
- `- (nullable NSWindow *)windowWithWindowNumber:(NSInteger)windowNum;`
- `- (void)deactivate;`
- `- (void)activateIgnoringOtherApps:(BOOL)ignoreOtherApps API_DEPRECATED("This method will be deprecated in a future release. Use NSApp.activate instead.", macos(10.0, API_TO_BE_DEPRECATED));`
- `- (void)activate API_AVAILABLE(macos(14.0));`
- `- (void)yieldActivationToApplication:(NSRunningApplication *)application API_AVAILABLE(macos(14.0)) NS_SWIFT_NAME(yieldActivation(to:));`
- `- (void)yieldActivationToApplicationWithBundleIdentifier:(NSString *)bundleIdentifier API_AVAILABLE(macos(14.0)) NS_SWIFT_NAME(yieldActivation(toApplicationWithBundleIdentifier:));`
- `- (void)hideOtherApplications:(nullable id)sender;`
- `- (void)unhideAllApplications:(nullable id)sender;`
- `- (void)finishLaunching;`
- `- (void)run;`
- `- (NSModalResponse)runModalForWindow:(NSWindow *)window;`
- `- (void)stop:(nullable id)sender;`
- `- (void)stopModal;`
- `- (void)stopModalWithCode:(NSModalResponse)returnCode;`
- `- (void)abortModal;`
- `- (NSModalSession)beginModalSessionForWindow:(NSWindow *)window NS_RETURNS_INNER_POINTER;`
- `- (NSModalResponse)runModalSession:(NSModalSession)session;`
- `- (void)endModalSession:(NSModalSession)session;`
- `- (void)terminate:(nullable id)sender;`
- `- (NSInteger)requestUserAttention:(NSRequestUserAttentionType)requestType;`
- `- (void)cancelUserAttentionRequest:(NSInteger)request;`
- `- (void)enumerateWindowsWithOptions:(NSWindowListOptions)options usingBlock:(void (NS_NOESCAPE ^)(NSWindow *window, BOOL *stop))block API_AVAILABLE(macos(10.12));`
- `- (void)preventWindowOrdering;`
- `- (void)setWindowsNeedUpdate:(BOOL)needUpdate;`
- `- (void)updateWindows;`
- `- (NSApplicationActivationPolicy)activationPolicy API_AVAILABLE(macos(10.6));`
- `- (BOOL)setActivationPolicy:(NSApplicationActivationPolicy)activationPolicy API_AVAILABLE(macos(10.6));`
- `- (void)reportException:(NSException *)exception;`
- `+ (void)detachDrawingThread:(SEL)selector toTarget:(id)target withObject:(nullable id)argument;`
- `- (void)replyToApplicationShouldTerminate:(BOOL)shouldTerminate;`
- `- (void)replyToOpenOrPrint:(NSApplicationDelegateReply)reply;`
- `- (void)orderFrontCharacterPalette:(nullable id)sender;`
- `@property (class, readonly, strong) __kindof NSApplication *sharedApplication;`
- `@property (nullable, weak) id<NSApplicationDelegate> delegate;`
- `@property (nullable, readonly, weak) NSWindow *mainWindow;`
- `@property (nullable, readonly, weak) NSWindow *keyWindow;`
- `@property (getter=isActive, readonly) BOOL active;`
- `@property (getter=isHidden, readonly) BOOL hidden;`
- `@property (getter=isRunning, readonly) BOOL running;`
- `@property (readonly) BOOL applicationShouldSuppressHighDynamicRangeContent API_AVAILABLE(macos(26.0));`
- `@property (nullable, readonly, strong) NSWindow *modalWindow;`
- `@property (readonly, copy) NSArray<NSWindow *> *windows;`
- `@property (nullable, strong) NSMenu *mainMenu;`
- `@property (nullable, strong) NSMenu *helpMenu API_AVAILABLE(macos(10.6));`
- `@property (null_resettable, strong) NSImage *applicationIconImage;`
- `@property (readonly, strong) NSDockTile *dockTile API_AVAILABLE(macos(10.5));`
- `@property NSApplicationPresentationOptions presentationOptions API_AVAILABLE(macos(10.6));`
- `@property (readonly) NSApplicationPresentationOptions currentSystemPresentationOptions API_AVAILABLE(macos(10.6));`
- `@property (readonly) NSApplicationOcclusionState occlusionState API_AVAILABLE(macos(10.9));`
- `@property (readonly, getter=isProtectedDataAvailable) BOOL protectedDataAvailable API_AVAILABLE(macos(12.0));`

## class NSArrayController

```objc
@interface NSArrayController : NSObjectController
```
- Inherits from: `NSObjectController`
- Declared in: `NSArrayController.h`

- `- (void)rearrangeObjects;`
- `- (void)didChangeArrangementCriteria API_AVAILABLE(macos(10.5));`
- `- (NSArray *)arrangeObjects:(NSArray *)objects;`
- `- (BOOL)setSelectionIndexes:(NSIndexSet *)indexes;`
- `- (BOOL)setSelectionIndex:(NSUInteger)index;`
- `- (BOOL)addSelectionIndexes:(NSIndexSet *)indexes;`
- `- (BOOL)removeSelectionIndexes:(NSIndexSet *)indexes;`
- `- (BOOL)setSelectedObjects:(NSArray *)objects;`
- `- (BOOL)addSelectedObjects:(NSArray *)objects;`
- `- (BOOL)removeSelectedObjects:(NSArray *)objects;`
- `- (IBAction)add:(nullable id)sender;`
- `- (IBAction)remove:(nullable id)sender;`
- `- (IBAction)insert:(nullable id)sender;`
- `- (IBAction)selectNext:(nullable id)sender;`
- `- (IBAction)selectPrevious:(nullable id)sender;`
- `- (void)addObject:(id)object;`
- `- (void)addObjects:(NSArray *)objects;`
- `- (void)insertObject:(id)object atArrangedObjectIndex:(NSUInteger)index;`
- `- (void)insertObjects:(NSArray *)objects atArrangedObjectIndexes:(NSIndexSet *)indexes;`
- `- (void)removeObjectAtArrangedObjectIndex:(NSUInteger)index;`
- `- (void)removeObjectsAtArrangedObjectIndexes:(NSIndexSet *)indexes;`
- `- (void)removeObject:(id)object;`
- `- (void)removeObjects:(NSArray *)objects;`
- `@property BOOL automaticallyRearrangesObjects API_AVAILABLE(macos(10.5));`
- `@property (nullable, readonly, copy) NSArray<NSString *> *automaticRearrangementKeyPaths API_AVAILABLE(macos(10.5));`
- `@property (copy) NSArray<NSSortDescriptor *> *sortDescriptors;`
- `@property (nullable, strong) NSPredicate *filterPredicate;`
- `@property BOOL clearsFilterPredicateOnInsertion;`
- `@property (readonly, strong) id arrangedObjects;`
- `@property BOOL avoidsEmptySelection;`
- `@property BOOL preservesSelection;`
- `@property BOOL selectsInsertedObjects;`
- `@property BOOL alwaysUsesMultipleValuesMarker;`
- `@property (readonly, copy) NSIndexSet *selectionIndexes;`
- `@property (readonly) NSUInteger selectionIndex;`
- `@property (null_unspecified, readonly, copy) NSArray *selectedObjects;`
- `@property (readonly) BOOL canInsert;`
- `@property (readonly) BOOL canSelectNext;`
- `@property (readonly) BOOL canSelectPrevious;`

## class NSBackgroundExtensionView

```objc
@interface NSBackgroundExtensionView : NSView
```
- Inherits from: `NSView`
- Declared in: `NSBackgroundExtensionView.h`

- `@property (nullable, strong) NSView *contentView;`
- `@property (nonatomic, assign) BOOL automaticallyPlacesContentView;`

## class NSBezierPath

```objc
@interface NSBezierPath : NSObject <NSCopying, NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSSecureCoding`
- Declared in: `NSBezierPath.h`

- `+ (NSBezierPath *)bezierPath;`
- `+ (NSBezierPath *)bezierPathWithRect:(NSRect)rect;`
- `+ (NSBezierPath *)bezierPathWithOvalInRect:(NSRect)rect;`
- `+ (NSBezierPath *)bezierPathWithRoundedRect:(NSRect)rect xRadius:(CGFloat)xRadius yRadius:(CGFloat)yRadius API_AVAILABLE(macos(10.5));`
- `+ (NSBezierPath *)bezierPathWithCGPath:(CGPathRef)cgPath API_AVAILABLE(macos(14.0));`
- `+ (void)fillRect:(NSRect)rect;`
- `+ (void)strokeRect:(NSRect)rect;`
- `+ (void)clipRect:(NSRect)rect;`
- `+ (void)strokeLineFromPoint:(NSPoint)point1 toPoint:(NSPoint)point2;`
- `+ (void)drawPackedGlyphs:(const char *)packedGlyphs atPoint:(NSPoint)point;`
- `- (void)moveToPoint:(NSPoint)point;`
- `- (void)lineToPoint:(NSPoint)point;`
- `- (void)curveToPoint:(NSPoint)endPoint controlPoint1:(NSPoint)controlPoint1 controlPoint2:(NSPoint)controlPoint2;`
- `- (void)curveToPoint:(NSPoint)endPoint controlPoint:(NSPoint)controlPoint API_AVAILABLE(macos(14.0));`
- `- (void)closePath;`
- `- (void)removeAllPoints;`
- `- (void)relativeMoveToPoint:(NSPoint)point;`
- `- (void)relativeLineToPoint:(NSPoint)point;`
- `- (void)relativeCurveToPoint:(NSPoint)endPoint controlPoint1:(NSPoint)controlPoint1 controlPoint2:(NSPoint)controlPoint2;`
- `- (void)relativeCurveToPoint:(NSPoint)endPoint controlPoint:(NSPoint)controlPoint API_AVAILABLE(macos(14.0));`
- `- (void)getLineDash:(nullable CGFloat *)pattern count:(nullable NSInteger *)count phase:(nullable CGFloat *)phase;`
- `- (void)setLineDash:(nullable const CGFloat *)pattern count:(NSInteger)count phase:(CGFloat)phase;`
- `- (void)stroke;`
- `- (void)fill;`
- `- (void)addClip;`
- `- (void)setClip;`
- `- (void)transformUsingAffineTransform:(NSAffineTransform *)transform;`
- `- (NSBezierPathElement)elementAtIndex:(NSInteger)index associatedPoints:(nullable NSPointArray)points;`
- `- (NSBezierPathElement)elementAtIndex:(NSInteger)index;`
- `- (void)setAssociatedPoints:(nullable NSPointArray)points atIndex:(NSInteger)index;`
- `- (void)appendBezierPath:(NSBezierPath *)path;`
- `- (void)appendBezierPathWithRect:(NSRect)rect;`
- `- (void)appendBezierPathWithPoints:(NSPointArray)points count:(NSInteger)count;`
- `- (void)appendBezierPathWithOvalInRect:(NSRect)rect;`
- `- (void)appendBezierPathWithArcWithCenter:(NSPoint)center radius:(CGFloat)radius startAngle:(CGFloat)startAngle endAngle:(CGFloat)endAngle clockwise:(BOOL)clockwise;`
- `- (void)appendBezierPathWithArcWithCenter:(NSPoint)center radius:(CGFloat)radius startAngle:(CGFloat)startAngle endAngle:(CGFloat)endAngle;`
- `- (void)appendBezierPathWithArcFromPoint:(NSPoint)point1 toPoint:(NSPoint)point2 radius:(CGFloat)radius;`
- `- (void)appendBezierPathWithCGGlyph:(CGGlyph)glyph inFont:(NSFont *)font API_AVAILABLE(macos(10.13));`
- `- (void)appendBezierPathWithCGGlyphs:(const CGGlyph *)glyphs count:(NSInteger)count inFont:(NSFont *)font API_AVAILABLE(macos(10.13));`
- `- (void)appendBezierPathWithRoundedRect:(NSRect)rect xRadius:(CGFloat)xRadius yRadius:(CGFloat)yRadius API_AVAILABLE(macos(10.5));`
- `- (BOOL)containsPoint:(NSPoint)point;`
- `@property (nonnull) CGPathRef CGPath API_AVAILABLE(macos(14.0)) CF_RETURNS_NOT_RETAINED;`
- `@property (class) CGFloat defaultMiterLimit;`
- `@property (class) CGFloat defaultFlatness;`
- `@property (class) NSWindingRule defaultWindingRule;`
- `@property (class) NSLineCapStyle defaultLineCapStyle;`
- `@property (class) NSLineJoinStyle defaultLineJoinStyle;`
- `@property (class) CGFloat defaultLineWidth;`
- `@property CGFloat lineWidth;`
- `@property NSLineCapStyle lineCapStyle;`
- `@property NSLineJoinStyle lineJoinStyle;`
- `@property NSWindingRule windingRule;`
- `@property CGFloat miterLimit;`
- `@property CGFloat flatness;`
- `@property (readonly, copy) NSBezierPath *bezierPathByFlatteningPath;`
- `@property (readonly, copy) NSBezierPath *bezierPathByReversingPath;`
- `@property (getter=isEmpty, readonly) BOOL empty;`
- `@property (readonly) NSPoint currentPoint;`
- `@property (readonly) NSRect controlPointBounds;`
- `@property (readonly) NSRect bounds;`
- `@property (readonly) NSInteger elementCount;`

## class NSBindingSelectionMarker

```objc
@interface NSBindingSelectionMarker : NSObject <NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSKeyValueBinding.h`

- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (void)setDefaultPlaceholder:(nullable id)placeholder forMarker:(nullable NSBindingSelectionMarker *)marker onClass:(Class)objectClass withBinding:(NSBindingName)binding API_AVAILABLE(macos(10.15));`
- `+ (nullable id)defaultPlaceholderForMarker:(nullable NSBindingSelectionMarker *)marker onClass:(Class)objectClass withBinding:(NSBindingName)binding API_AVAILABLE(macos(10.15));`
- `@property (class, readonly, strong) NSBindingSelectionMarker *multipleValuesSelectionMarker API_AVAILABLE(macos(10.14));`
- `@property (class, readonly, strong) NSBindingSelectionMarker *noSelectionMarker API_AVAILABLE(macos(10.14));`
- `@property (class, readonly, strong) NSBindingSelectionMarker *notApplicableSelectionMarker API_AVAILABLE(macos(10.14));`

## class NSBitmapImageRep

```objc
@interface NSBitmapImageRep : NSImageRep <NSSecureCoding>
```
- Inherits from: `NSImageRep`
- Adopts: `NSSecureCoding`
- Declared in: `NSBitmapImageRep.h`

- `- (nullable instancetype)initWithFocusedViewRect:(NSRect)rect API_DEPRECATED("Use -[NSView cacheDisplayInRect:toBitmapImageRep:] to snapshot a view.", macos(10.0, 10.14));`
- `- (nullable instancetype)initWithBitmapDataPlanes:(unsigned char *_Nullable *_Nullable)planes pixelsWide:(NSInteger)width pixelsHigh:(NSInteger)height bitsPerSample:(NSInteger)bps samplesPerPixel:(NSInteger)spp hasAlpha:(BOOL)alpha isPlanar:(BOOL)isPlanar colorSpaceName:(NSColorSpaceName)colorSpaceName bytesPerRow:(NSInteger)rBytes bitsPerPixel:(NSInteger)pBits;`
- `- (nullable instancetype)initWithBitmapDataPlanes:(unsigned char *_Nullable *_Nullable)planes pixelsWide:(NSInteger)width pixelsHigh:(NSInteger)height bitsPerSample:(NSInteger)bps samplesPerPixel:(NSInteger)spp hasAlpha:(BOOL)alpha isPlanar:(BOOL)isPlanar colorSpaceName:(NSColorSpaceName)colorSpaceName bitmapFormat:(NSBitmapFormat)bitmapFormat bytesPerRow:(NSInteger)rBytes bitsPerPixel:(NSInteger)pBits;`
- `- (instancetype)initWithCGImage:(CGImageRef)cgImage API_AVAILABLE(macos(10.5));`
- `- (instancetype)initWithCIImage:(CIImage *)ciImage API_AVAILABLE(macos(10.5));`
- `+ (NSArray<NSImageRep *> *)imageRepsWithData:(NSData *)data;`
- `+ (nullable instancetype)imageRepWithData:(NSData *)data;`
- `- (nullable instancetype)initWithData:(NSData *)data;`
- `- (void)getBitmapDataPlanes:(unsigned char *_Nullable *_Nonnull)data;`
- `- (void)getCompression:(nullable NSTIFFCompression *)compression factor:(nullable float *)factor;`
- `- (void)setCompression:(NSTIFFCompression)compression factor:(float)factor;`
- `- (nullable NSData *)TIFFRepresentationUsingCompression:(NSTIFFCompression)comp factor:(float)factor;`
- `+ (nullable NSData *)TIFFRepresentationOfImageRepsInArray:(NSArray<NSImageRep *> *)array;`
- `+ (nullable NSData *)TIFFRepresentationOfImageRepsInArray:(NSArray<NSImageRep *> *)array usingCompression:(NSTIFFCompression)comp factor:(float)factor;`
- `+ (void)getTIFFCompressionTypes:(const NSTIFFCompression * _Nullable * _Nonnull)list count:(NSInteger *)numTypes;`
- `+ (nullable NSString *)localizedNameForTIFFCompressionType:(NSTIFFCompression)compression;`
- `- (BOOL)canBeCompressedUsing:(NSTIFFCompression)compression;`
- `- (void)colorizeByMappingGray:(CGFloat)midPoint toColor:(nullable NSColor *)midPointColor blackMapping:(nullable NSColor *)shadowColor whiteMapping:(nullable NSColor *)lightColor;`
- `- (instancetype)initForIncrementalLoad;`
- `- (NSInteger)incrementalLoadFromData:(NSData *)data complete:(BOOL)complete;`
- `- (void)setColor:(NSColor *)color atX:(NSInteger)x y:(NSInteger)y;`
- `- (nullable NSColor *)colorAtX:(NSInteger)x y:(NSInteger)y;`
- `- (void)getPixel:(NSUInteger[_Nonnull])p atX:(NSInteger)x y:(NSInteger)y;`
- `- (void)setPixel:(NSUInteger[_Nonnull])p atX:(NSInteger)x y:(NSInteger)y;`
- `- (nullable NSBitmapImageRep *)bitmapImageRepByConvertingToColorSpace:(NSColorSpace *)targetSpace renderingIntent:(NSColorRenderingIntent)renderingIntent API_AVAILABLE(macos(10.6));`
- `- (nullable NSBitmapImageRep *)bitmapImageRepByRetaggingWithColorSpace:(NSColorSpace *)newSpace API_AVAILABLE(macos(10.6));`
- `@property (nullable, readonly) unsigned char *bitmapData NS_RETURNS_INNER_POINTER;`
- `@property (getter=isPlanar, readonly) BOOL planar;`
- `@property (readonly) NSInteger samplesPerPixel;`
- `@property (readonly) NSInteger bitsPerPixel;`
- `@property (readonly) NSInteger bytesPerRow;`
- `@property (readonly) NSInteger bytesPerPlane;`
- `@property (readonly) NSInteger numberOfPlanes;`
- `@property (readonly) NSBitmapFormat bitmapFormat;`
- `@property (nullable, readonly, copy) NSData *TIFFRepresentation;`
- `@property (nullable, readonly) CGImageRef CGImage API_AVAILABLE(macos(10.5));`
- `@property (readonly, strong) NSColorSpace *colorSpace API_AVAILABLE(macos(10.6));`

## class NSBox

```objc
@interface NSBox : NSView
```
- Inherits from: `NSView`
- Declared in: `NSBox.h`

- `- (void)sizeToFit;`
- `- (void)setFrameFromContentFrame:(NSRect)contentFrame;`
- `@property NSBoxType boxType;`
- `@property NSTitlePosition titlePosition;`
- `@property (copy) NSString *title;`
- `@property (strong) NSFont *titleFont;`
- `@property (readonly) NSRect borderRect;`
- `@property (readonly) NSRect titleRect;`
- `@property (readonly, strong) id titleCell;`
- `@property NSSize contentViewMargins;`
- `@property (nullable, strong) __kindof NSView *contentView;`
- `@property (getter=isTransparent) BOOL transparent API_AVAILABLE(macos(10.5));`
- `@property CGFloat borderWidth API_AVAILABLE(macos(10.5));`
- `@property CGFloat cornerRadius API_AVAILABLE(macos(10.5));`
- `@property (copy) NSColor *borderColor API_AVAILABLE(macos(10.5));`
- `@property (copy) NSColor *fillColor API_AVAILABLE(macos(10.5));`

## class NSBrowser

```objc
@interface NSBrowser : NSControl
```
- Inherits from: `NSControl`
- Declared in: `NSBrowser.h`

- `- (void)loadColumnZero;`
- `- (void)setCellClass:(Class)factoryId;`
- `- (nullable id)itemAtIndexPath:(NSIndexPath *)indexPath API_AVAILABLE(macos(10.6));`
- `- (nullable id)itemAtRow:(NSInteger)row inColumn:(NSInteger)column API_AVAILABLE(macos(10.6));`
- `- (NSIndexPath *)indexPathForColumn:(NSInteger)column API_AVAILABLE(macos(10.6));`
- `- (BOOL)isLeafItem:(nullable id)item API_AVAILABLE(macos(10.6));`
- `- (void)reloadDataForRowIndexes:(NSIndexSet *)rowIndexes inColumn:(NSInteger)column API_AVAILABLE(macos(10.6));`
- `- (nullable id)parentForItemsInColumn:(NSInteger)column API_AVAILABLE(macos(10.6));`
- `- (void)scrollRowToVisible:(NSInteger)row inColumn:(NSInteger)column API_AVAILABLE(macos(10.6));`
- `- (void)setTitle:(NSString *)string ofColumn:(NSInteger)column;`
- `- (nullable NSString *)titleOfColumn:(NSInteger)column;`
- `- (BOOL)setPath:(NSString *)path;`
- `- (NSString *)path;`
- `- (NSString *)pathToColumn:(NSInteger)column;`
- `- (nullable id)selectedCellInColumn:(NSInteger)column;`
- `- (void)selectRow:(NSInteger)row inColumn:(NSInteger)column;`
- `- (NSInteger)selectedRowInColumn:(NSInteger)column;`
- `- (void)selectRowIndexes:(NSIndexSet *)indexes inColumn:(NSInteger)column API_AVAILABLE(macos(10.5));`
- `- (nullable NSIndexSet *)selectedRowIndexesInColumn:(NSInteger)column API_AVAILABLE(macos(10.5));`
- `- (void)reloadColumn:(NSInteger)column;`
- `- (void)validateVisibleColumns;`
- `- (void)scrollColumnsRightBy:(NSInteger)shiftAmount;`
- `- (void)scrollColumnsLeftBy:(NSInteger)shiftAmount;`
- `- (void)scrollColumnToVisible:(NSInteger)column;`
- `- (void)addColumn;`
- `- (nullable id)loadedCellAtRow:(NSInteger)row column:(NSInteger)col;`
- `- (void)selectAll:(nullable id)sender;`
- `- (void)tile;`
- `- (void)doClick:(nullable id)sender;`
- `- (void)doDoubleClick:(nullable id)sender;`
- `- (BOOL)sendAction;`
- `- (NSRect)titleFrameOfColumn:(NSInteger)column;`
- `- (void)drawTitleOfColumn:(NSInteger)column inRect:(NSRect)rect;`
- `- (NSRect)frameOfColumn:(NSInteger)column;`
- `- (NSRect)frameOfInsideOfColumn:(NSInteger)column;`
- `- (NSRect)frameOfRow:(NSInteger)row inColumn:(NSInteger)column API_AVAILABLE(macos(10.6));`
- `- (BOOL)getRow:(nullable NSInteger *)row column:(nullable NSInteger *)column forPoint:(NSPoint)point API_AVAILABLE(macos(10.6));`
- `- (CGFloat)columnWidthForColumnContentWidth:(CGFloat)columnContentWidth;`
- `- (CGFloat)columnContentWidthForColumnWidth:(CGFloat)columnWidth;`
- `- (void)setWidth:(CGFloat)columnWidth ofColumn:(NSInteger)columnIndex;`
- `- (CGFloat)widthOfColumn:(NSInteger)column;`
- `- (void)noteHeightOfRowsWithIndexesChanged:(NSIndexSet *)indexSet inColumn:(NSInteger)columnIndex API_AVAILABLE(macos(10.6));`
- `- (void)setDefaultColumnWidth:(CGFloat)columnWidth API_AVAILABLE(macos(10.6));`
- `- (CGFloat)defaultColumnWidth API_AVAILABLE(macos(10.6));`
- `+ (void)removeSavedColumnsWithAutosaveName:(NSBrowserColumnsAutosaveName)name;`
- `- (BOOL)canDragRowsWithIndexes:(NSIndexSet *)rowIndexes inColumn:(NSInteger)column withEvent:(NSEvent *)event API_AVAILABLE(macos(10.5));`
- `- (nullable NSImage *)draggingImageForRowsWithIndexes:(NSIndexSet *)rowIndexes inColumn:(NSInteger)column withEvent:(NSEvent *)event offset:(nullable NSPointPointer)dragImageOffset API_AVAILABLE(macos(10.5));`
- `- (void)setDraggingSourceOperationMask:(NSDragOperation)mask forLocal:(BOOL)isLocal API_AVAILABLE(macos(10.5));`
- `- (void)editItemAtIndexPath:(NSIndexPath *)indexPath withEvent:(nullable NSEvent *)event select:(BOOL)select API_AVAILABLE(macos(10.6));`
- `@property (class, readonly) Class cellClass;`
- `@property (getter=isLoaded, readonly) BOOL loaded;`
- `@property (nullable) SEL doubleAction;`
- `@property (null_resettable, strong) id cellPrototype;`
- `@property (nullable, weak) id<NSBrowserDelegate> delegate;`
- `@property BOOL reusesColumns;`
- `@property BOOL hasHorizontalScroller;`
- `@property BOOL autohidesScroller API_AVAILABLE(macos(10.6));`
- `@property BOOL separatesColumns;`
- `@property (getter=isTitled) BOOL titled;`
- `@property CGFloat minColumnWidth;`
- `@property NSInteger maxVisibleColumns;`
- `@property BOOL allowsMultipleSelection;`
- `@property BOOL allowsBranchSelection;`
- `@property BOOL allowsEmptySelection;`
- `@property BOOL takesTitleFromPreviousColumn;`
- `@property BOOL sendsActionOnArrowKeys;`
- `@property (copy) NSString *pathSeparator;`
- `@property (readonly) NSInteger clickedColumn API_AVAILABLE(macos(10.6));`
- `@property (readonly) NSInteger clickedRow API_AVAILABLE(macos(10.6));`
- `@property (readonly) NSInteger selectedColumn;`
- `@property (nullable, readonly, strong) id selectedCell;`
- `@property (nullable, readonly, copy) NSArray<NSCell *> *selectedCells;`
- `@property (nullable, copy) NSIndexPath *selectionIndexPath API_AVAILABLE(macos(10.6));`
- `@property (copy) NSArray<NSIndexPath *> *selectionIndexPaths API_AVAILABLE(macos(10.6));`
- `@property NSInteger lastColumn;`
- `@property (readonly) NSInteger numberOfVisibleColumns;`
- `@property (readonly) NSInteger firstVisibleColumn;`
- `@property (readonly) NSInteger lastVisibleColumn;`
- `@property (readonly) CGFloat titleHeight;`
- `@property NSBrowserColumnResizingType columnResizingType;`
- `@property BOOL prefersAllColumnUserResizing;`
- `@property CGFloat rowHeight API_AVAILABLE(macos(10.6));`
- `@property (copy) NSBrowserColumnsAutosaveName columnsAutosaveName;`
- `@property BOOL allowsTypeSelect API_AVAILABLE(macos(10.5));`
- `@property (strong) NSColor *backgroundColor API_AVAILABLE(macos(10.5));`

## class NSBrowserCell

```objc
@interface NSBrowserCell : NSCell
```
- Inherits from: `NSCell`
- Declared in: `NSBrowserCell.h`

- `- (instancetype)initTextCell:(NSString *)string NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initImageCell:(nullable NSImage *)image NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (nullable NSColor *)highlightColorInView:(NSView *)controlView;`
- `- (void)reset;`
- `- (void)set;`
- `@property (class, readonly, nullable, strong) NSImage *branchImage;`
- `@property (class, readonly, nullable, strong) NSImage *highlightedBranchImage;`
- `@property (getter=isLeaf) BOOL leaf;`
- `@property (getter=isLoaded) BOOL loaded;`
- `@property (nullable, strong) NSImage *image;`
- `@property (nullable, strong) NSImage *alternateImage;`

## class NSButton

```objc
@interface NSButton : NSControl <NSUserInterfaceValidations, NSAccessibilityButton, NSUserInterfaceCompression>
```
- Inherits from: `NSControl`
- Adopts: `NSUserInterfaceValidations, NSAccessibilityButton, NSUserInterfaceCompression`
- Declared in: `NSButton.h`

- `+ (instancetype)buttonWithTitle:(NSString *)title image:(NSImage *)image target:(nullable id)target action:(nullable SEL)action API_AVAILABLE(macos(10.12));`
- `+ (instancetype)buttonWithTitle:(NSString *)title target:(nullable id)target action:(nullable SEL)action API_AVAILABLE(macos(10.12));`
- `+ (instancetype)buttonWithImage:(NSImage *)image target:(nullable id)target action:(nullable SEL)action API_AVAILABLE(macos(10.12));`
- `+ (instancetype)checkboxWithTitle:(NSString *)title target:(nullable id)target action:(nullable SEL)action API_AVAILABLE(macos(10.12));`
- `+ (instancetype)radioButtonWithTitle:(NSString *)title target:(nullable id)target action:(nullable SEL)action API_AVAILABLE(macos(10.12));`
- `- (void)setButtonType:(NSButtonType)type;`
- `- (void)setPeriodicDelay:(float)delay interval:(float)interval;`
- `- (void)getPeriodicDelay:(float *)delay interval:(float *)interval;`
- `- (void)setNextState;`
- `- (void)highlight:(BOOL)flag;`
- `- (BOOL)performKeyEquivalent:(NSEvent *)key;`
- `- (void)compressWithPrioritizedCompressionOptions:(NSArray<NSUserInterfaceCompressionOptions *> *)prioritizedOptions API_AVAILABLE(macos(10.13));`
- `- (NSSize)minimumSizeWithPrioritizedCompressionOptions:(NSArray<NSUserInterfaceCompressionOptions *> *)prioritizedOptions API_AVAILABLE(macos(10.13));`
- `@property (copy) NSString *title;`
- `@property (copy) NSAttributedString *attributedTitle;`
- `@property (copy) NSString *alternateTitle;`
- `@property (copy) NSAttributedString *attributedAlternateTitle;`
- `@property BOOL hasDestructiveAction API_AVAILABLE(macos(11.0));`
- `@property (nullable, strong) NSSound *sound;`
- `@property (getter=isSpringLoaded) BOOL springLoaded API_AVAILABLE(macos(10.10.3));`
- `@property NSInteger maxAcceleratorLevel API_AVAILABLE(macos(10.10.3));`
- `@property NSBezelStyle bezelStyle;`
- `@property (getter=isBordered) BOOL bordered;`
- `@property (getter=isTransparent) BOOL transparent;`
- `@property BOOL showsBorderOnlyWhileMouseInside;`
- `@property (nullable, copy) NSColor *bezelColor API_AVAILABLE(macos(10.12.2));`
- `@property (nullable, copy) NSColor *contentTintColor API_AVAILABLE(macos(10.14));`
- `@property NSTintProminence tintProminence API_AVAILABLE(macos(26.0));`
- `@property (nullable, strong) NSImage *image;`
- `@property (nullable, strong) NSImage *alternateImage;`
- `@property NSCellImagePosition imagePosition;`
- `@property NSImageScaling imageScaling API_AVAILABLE(macos(10.5));`
- `@property BOOL imageHugsTitle API_AVAILABLE(macos(10.12));`
- `@property (nullable, copy) NSImageSymbolConfiguration *symbolConfiguration API_AVAILABLE(macos(11.0));`
- `@property NSControlStateValue state;`
- `@property BOOL allowsMixedState;`
- `@property (copy) NSString *keyEquivalent;`
- `@property NSEventModifierFlags keyEquivalentModifierMask;`
- `@property (readonly, copy) NSUserInterfaceCompressionOptions *activeCompressionOptions API_AVAILABLE(macos(10.13));`
- `@property NSControlBorderShape borderShape API_AVAILABLE(macos(26.0));`

## class NSButtonCell

```objc
@interface NSButtonCell : NSActionCell
```
- Inherits from: `NSActionCell`
- Declared in: `NSButtonCell.h`

- `- (instancetype)initTextCell:(NSString *)string NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initImageCell:(nullable NSImage *)image NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)setButtonType:(NSButtonType)type;`
- `- (void)setPeriodicDelay:(float)delay interval:(float)interval;`
- `- (void)getPeriodicDelay:(float *)delay interval:(float *)interval;`
- `- (void)performClick:(nullable id)sender;`
- `- (void)mouseEntered:(NSEvent *)event;`
- `- (void)mouseExited:(NSEvent *)event;`
- `- (void)drawBezelWithFrame:(NSRect)frame inView:(NSView *)controlView;`
- `- (void)drawImage:(NSImage *)image withFrame:(NSRect)frame inView:(NSView *)controlView;`
- `- (NSRect)drawTitle:(NSAttributedString *)title withFrame:(NSRect)frame inView:(NSView *)controlView;`
- `@property NSBezelStyle bezelStyle;`
- `@property NSCellStyleMask highlightsBy;`
- `@property NSCellStyleMask showsStateBy;`
- `@property (null_resettable, copy) NSString *title;`
- `@property (copy) NSAttributedString *attributedTitle;`
- `@property (copy) NSString *alternateTitle;`
- `@property (copy) NSAttributedString *attributedAlternateTitle;`
- `@property (nullable, strong) NSImage *alternateImage;`
- `@property NSCellImagePosition imagePosition;`
- `@property NSImageScaling imageScaling API_AVAILABLE(macos(10.5));`
- `@property (copy) NSString *keyEquivalent;`
- `@property NSEventModifierFlags keyEquivalentModifierMask;`
- `@property (getter=isTransparent) BOOL transparent;`
- `@property (getter=isOpaque, readonly) BOOL opaque;`
- `@property BOOL imageDimsWhenDisabled;`
- `@property BOOL showsBorderOnlyWhileMouseInside;`
- `@property (nullable, strong) NSSound *sound;`
- `@property (nullable, copy) NSColor *backgroundColor;`

## class NSButtonTouchBarItem

```objc
@interface NSButtonTouchBarItem : NSTouchBarItem
```
- Inherits from: `NSTouchBarItem`
- Declared in: `NSButtonTouchBarItem.h`

- `+ (instancetype)buttonTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier title:(NSString *)title target:(nullable id)target action:(nullable SEL)action;`
- `+ (instancetype)buttonTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier image:(NSImage *)image target:(nullable id)target action:(nullable SEL)action;`
- `+ (instancetype)buttonTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier title:(NSString *)title image:(NSImage *)image target:(nullable id)target action:(nullable SEL)action;`
- `+ (instancetype)buttonTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier image:(UIImage *)image target:(nullable id)target action:(nullable SEL)action;`
- `+ (instancetype)buttonTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier title:(NSString *)title image:(UIImage *)image target:(nullable id)target action:(nullable SEL)action;`
- `@property (copy) NSString *title;`
- `@property (nullable, strong) NSImage *image;`
- `@property (nullable, copy) NSColor *bezelColor;`
- `@property (nullable, strong) UIImage *image;`
- `@property (nullable, copy) UIColor *bezelColor;`
- `@property (nullable, weak) id target;`
- `@property (nullable ) SEL action;`
- `@property (getter=isEnabled) BOOL enabled;`
- `@property (readwrite, copy, null_resettable) NSString *customizationLabel;`

## class NSCIImageRep

```objc
@interface NSCIImageRep : NSImageRep
```
- Inherits from: `NSImageRep`
- Declared in: `NSCIImageRep.h`

- `+ (instancetype)imageRepWithCIImage:(CIImage *)image;`
- `- (instancetype)initWithCIImage:(CIImage *)image;`
- `@property (readonly, strong) CIImage *CIImage;`

## class NSCachedImageRep

```objc
@interface NSCachedImageRep : NSImageRep
```
- Inherits from: `NSImageRep`
- Declared in: `NSCachedImageRep.h`

- `- (id)initWithWindow:(NSWindow *)win rect:(NSRect)rect API_DEPRECATED("", macos(10.0,10.6));`
- `- (id)initWithSize:(NSSize)size depth:(NSWindowDepth)depth separate:(BOOL)flag alpha:(BOOL)alpha API_DEPRECATED("", macos(10.0,10.6));`
- `- (NSWindow *)window API_DEPRECATED("", macos(10.0,10.6));`
- `- (NSRect)rect API_DEPRECATED("", macos(10.0,10.6));`

## class NSCandidateListTouchBarItem

```objc
@interface NSCandidateListTouchBarItem<CandidateType>
```
- Adopts: `CandidateType`
- Declared in: `NSCandidateListTouchBarItem.h`

- `- (void)updateWithInsertionPointVisibility:(BOOL)isVisible API_UNAVAILABLE(macCatalyst);`
- `- (void)setCandidates:(NSArray<CandidateType> *)candidates forSelectedRange:(NSRange)selectedRange inString:(nullable NSString *)originalString API_UNAVAILABLE(macCatalyst);`
- `@property (nullable, weak) NSView <NSTextInputClient> *client;`
- `@property (nullable, weak) id <NSCandidateListTouchBarItemDelegate> delegate API_UNAVAILABLE(macCatalyst);`
- `@property (getter=isCollapsed) BOOL collapsed API_UNAVAILABLE(macCatalyst);`
- `@property BOOL allowsCollapsing API_UNAVAILABLE(macCatalyst);`
- `@property (readonly, getter=isCandidateListVisible) BOOL candidateListVisible API_UNAVAILABLE(macCatalyst);`
- `@property BOOL allowsTextInputContextCandidates;`
- `@property (nullable, copy) NSAttributedString * (^attributedStringForCandidate)(CandidateType candidate, NSInteger index) API_UNAVAILABLE(macCatalyst);`
- `@property (readonly, copy) NSArray<CandidateType> *candidates API_UNAVAILABLE(macCatalyst);`
- `@property (readwrite, copy, null_resettable) NSString *customizationLabel API_UNAVAILABLE(macCatalyst);`

## class NSCell

```objc
@interface NSCell : NSObject <NSCopying, NSCoding, NSUserInterfaceItemIdentification, NSAccessibilityElement, NSAccessibility>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSCoding, NSUserInterfaceItemIdentification, NSAccessibilityElement, NSAccessibility`
- Declared in: `NSCell.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initTextCell:(NSString *)string NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initImageCell:(nullable NSImage *)image NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (NSInteger)sendActionOn:(NSEventMask)mask;`
- `- (NSComparisonResult)compare:(id)otherCell;`
- `- (void)takeIntValueFrom:(nullable id)sender;`
- `- (void)takeFloatValueFrom:(nullable id)sender;`
- `- (void)takeDoubleValueFrom:(nullable id)sender;`
- `- (void)takeStringValueFrom:(nullable id)sender;`
- `- (void)takeObjectValueFrom:(nullable id)sender;`
- `- (void)takeIntegerValueFrom:(nullable id)sender API_AVAILABLE(macos(10.5));`
- `- (NSInteger)cellAttribute:(NSCellAttribute)parameter;`
- `- (void)setCellAttribute:(NSCellAttribute)parameter to:(NSInteger)value;`
- `- (NSRect)imageRectForBounds:(NSRect)rect;`
- `- (NSRect)titleRectForBounds:(NSRect)rect;`
- `- (NSRect)drawingRectForBounds:(NSRect)rect;`
- `+ (NSString *)_bulletStringForString:(NSString *)string bulletCharacter:(unichar)bulletChar;`
- `- (NSSize)cellSizeForBounds:(NSRect)rect;`
- `- (nullable NSColor *)highlightColorWithFrame:(NSRect)cellFrame inView:(NSView *)controlView;`
- `- (void)calcDrawInfo:(NSRect)rect;`
- `- (NSText *)setUpFieldEditorAttributes:(NSText *)textObj;`
- `- (void)drawInteriorWithFrame:(NSRect)cellFrame inView:(NSView *)controlView;`
- `- (void)drawWithFrame:(NSRect)cellFrame inView:(NSView *)controlView;`
- `- (void)highlight:(BOOL)flag withFrame:(NSRect)cellFrame inView:(NSView *)controlView;`
- `- (void)getPeriodicDelay:(float *)delay interval:(float *)interval;`
- `- (BOOL)startTrackingAt:(NSPoint)startPoint inView:(NSView *)controlView;`
- `- (BOOL)continueTracking:(NSPoint)lastPoint at:(NSPoint)currentPoint inView:(NSView *)controlView;`
- `- (void)stopTracking:(NSPoint)lastPoint at:(NSPoint)stopPoint inView:(NSView *)controlView mouseIsUp:(BOOL)flag;`
- `- (BOOL)trackMouse:(NSEvent *)event inRect:(NSRect)cellFrame ofView:(NSView *)controlView untilMouseUp:(BOOL)flag;`
- `- (void)editWithFrame:(NSRect)rect inView:(NSView *)controlView editor:(NSText *)textObj delegate:(nullable id)delegate event:(nullable NSEvent *)event;`
- `- (void)selectWithFrame:(NSRect)rect inView:(NSView *)controlView editor:(NSText *)textObj delegate:(nullable id)delegate start:(NSInteger)selStart length:(NSInteger)selLength;`
- `- (void)endEditing:(NSText *)textObj;`
- `- (void)resetCursorRect:(NSRect)cellFrame inView:(NSView *)controlView;`
- `- (nullable NSMenu *)menuForEvent:(NSEvent *)event inRect:(NSRect)cellFrame ofView:(NSView *)view;`
- `- (nullable NSTextView *)fieldEditorForView:(NSView *)controlView API_AVAILABLE(macos(10.6));`
- `- (NSArray<NSDraggingImageComponent *> *)draggingImageComponentsWithFrame:(NSRect)frame inView:(NSView *)view API_AVAILABLE(macos(10.7));`
- `@property (class, readonly) BOOL prefersTrackingUntilMouseUp;`
- `@property (nullable, assign) NSView *controlView;`
- `@property NSCellType type;`
- `@property NSControlStateValue state;`
- `@property (nullable, weak) id target;`
- `@property (nullable) SEL action;`
- `@property NSInteger tag;`
- `@property (copy) NSString *title;`
- `@property (getter=isOpaque, readonly) BOOL opaque;`
- `@property (getter=isEnabled) BOOL enabled;`
- `@property (getter=isContinuous) BOOL continuous;`
- `@property (getter=isEditable) BOOL editable;`
- `@property (getter=isSelectable) BOOL selectable;`
- `@property (getter=isBordered) BOOL bordered;`
- `@property (getter=isBezeled) BOOL bezeled;`
- `@property (getter=isScrollable) BOOL scrollable;`
- `@property (getter=isHighlighted) BOOL highlighted;`
- `@property NSTextAlignment alignment;`
- `@property BOOL wraps;`
- `@property (nullable, strong) NSFont *font;`
- `@property (readonly, copy) NSString *keyEquivalent;`
- `@property (nullable, strong) __kindof NSFormatter *formatter;`
- `@property (nullable, copy) id objectValue;`
- `@property (readonly) BOOL hasValidObjectValue;`
- `@property (copy) NSString *stringValue;`
- `@property int intValue;`
- `@property float floatValue;`
- `@property double doubleValue;`
- `@property NSInteger integerValue API_AVAILABLE(macos(10.5));`
- `@property (nullable, strong) NSImage *image;`
- `@property NSControlSize controlSize;`
- `@property (nullable, strong) id representedObject;`
- `@property (readonly) NSSize cellSize;`
- `@property (readonly) NSInteger mouseDownFlags;`
- `@property (nullable, strong) NSMenu *menu;`
- `@property (class, readonly, nullable, strong) NSMenu *defaultMenu;`
- `@property BOOL sendsActionOnEndEditing;`
- `@property NSWritingDirection baseWritingDirection;`
- `@property NSLineBreakMode lineBreakMode;`
- `@property BOOL allowsUndo;`
- `@property BOOL truncatesLastVisibleLine API_AVAILABLE(macos(10.5));`
- `@property NSUserInterfaceLayoutDirection userInterfaceLayoutDirection API_AVAILABLE(macos(10.6));`
- `@property BOOL usesSingleLineMode API_AVAILABLE(macos(10.6));`

## class NSClickGestureRecognizer

```objc
@interface NSClickGestureRecognizer : NSGestureRecognizer <NSCoding>
```
- Inherits from: `NSGestureRecognizer`
- Adopts: `NSCoding`
- Declared in: `NSClickGestureRecognizer.h`

- `@property NSUInteger buttonMask;`
- `@property NSInteger numberOfClicksRequired;`
- `@property NSInteger numberOfTouchesRequired API_AVAILABLE(macos(10.12.2));`

## class NSClipView

```objc
@interface NSClipView : NSView
```
- Inherits from: `NSView`
- Declared in: `NSClipView.h`

- `- (void)viewFrameChanged:(NSNotification *)notification;`
- `- (void)viewBoundsChanged:(NSNotification *)notification;`
- `- (BOOL)autoscroll:(NSEvent *)event;`
- `- (void)scrollToPoint:(NSPoint)newOrigin;`
- `- (NSRect)constrainBoundsRect:(NSRect)proposedBounds API_AVAILABLE(macos(10.9));`
- `@property (copy) NSColor *backgroundColor;`
- `@property BOOL drawsBackground;`
- `@property (nullable, strong) __kindof NSView *documentView;`
- `@property (readonly) NSRect documentRect;`
- `@property (nullable, strong) NSCursor *documentCursor;`
- `@property (readonly) NSRect documentVisibleRect;`
- `@property NSEdgeInsets contentInsets API_AVAILABLE(macos(10.10));`
- `@property BOOL automaticallyAdjustsContentInsets API_AVAILABLE(macos(10.10));`

## class NSCollectionLayoutAnchor

```objc
@interface NSCollectionLayoutAnchor : NSObject<NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `+ (instancetype)layoutAnchorWithEdges:(NSDirectionalRectEdge)edges;`
- `+ (instancetype)layoutAnchorWithEdges:(NSDirectionalRectEdge)edges absoluteOffset:(NSPoint)absoluteOffset;`
- `+ (instancetype)layoutAnchorWithEdges:(NSDirectionalRectEdge)edges fractionalOffset:(NSPoint)fractionalOffset;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `@property(readonly) NSDirectionalRectEdge edges;`
- `@property(readonly) NSPoint offset;`
- `@property(readonly) BOOL isAbsoluteOffset;`
- `@property(readonly) BOOL isFractionalOffset;`

## class NSCollectionLayoutBoundarySupplementaryItem

```objc
@interface NSCollectionLayoutBoundarySupplementaryItem : NSCollectionLayoutSupplementaryItem<NSCopying>
```
- Inherits from: `NSCollectionLayoutSupplementaryItem`
- Adopts: `NSCopying`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `+ (instancetype)boundarySupplementaryItemWithLayoutSize:(NSCollectionLayoutSize*)layoutSize elementKind:(NSString*)elementKind alignment:(NSRectAlignment)alignment;`
- `+ (instancetype)boundarySupplementaryItemWithLayoutSize:(NSCollectionLayoutSize*)layoutSize elementKind:(NSString*)elementKind alignment:(NSRectAlignment)alignment absoluteOffset:(NSPoint)absoluteOffset;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `@property BOOL extendsBoundary;`
- `@property BOOL pinToVisibleBounds;`
- `@property(readonly) NSRectAlignment alignment;`
- `@property(readonly) NSPoint offset;`

## class NSCollectionLayoutDecorationItem

```objc
@interface NSCollectionLayoutDecorationItem : NSCollectionLayoutItem<NSCopying>
```
- Inherits from: `NSCollectionLayoutItem`
- Adopts: `NSCopying`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `+ (instancetype)backgroundDecorationItemWithElementKind:(NSString*)elementKind;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `@property NSInteger zIndex;`
- `@property(readonly) NSString *elementKind;`

## class NSCollectionLayoutDimension

```objc
@interface NSCollectionLayoutDimension : NSObject<NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `+ (instancetype)fractionalWidthDimension:(CGFloat)fractionalWidth;`
- `+ (instancetype)fractionalHeightDimension:(CGFloat)fractionalHeight;`
- `+ (instancetype)absoluteDimension:(CGFloat)absoluteDimension;`
- `+ (instancetype)estimatedDimension:(CGFloat)estimatedDimension;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `@property(readonly) BOOL isFractionalWidth;`
- `@property(readonly) BOOL isFractionalHeight;`
- `@property(readonly) BOOL isAbsolute;`
- `@property(readonly) BOOL isEstimated;`
- `@property(readonly) CGFloat dimension;`

## class NSCollectionLayoutEdgeSpacing

```objc
@interface NSCollectionLayoutEdgeSpacing : NSObject<NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `+ (instancetype)spacingForLeading:(nullable NSCollectionLayoutSpacing *)leading top:(nullable NSCollectionLayoutSpacing *)top trailing:(nullable NSCollectionLayoutSpacing *)trailing bottom:(nullable NSCollectionLayoutSpacing *)bottom;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `@property(readonly,nullable) NSCollectionLayoutSpacing *leading;`
- `@property(readonly,nullable) NSCollectionLayoutSpacing *top;`
- `@property(readonly,nullable) NSCollectionLayoutSpacing *trailing;`
- `@property(readonly,nullable) NSCollectionLayoutSpacing *bottom;`

## class NSCollectionLayoutGroup

```objc
@interface NSCollectionLayoutGroup : NSCollectionLayoutItem<NSCopying>
```
- Inherits from: `NSCollectionLayoutItem`
- Adopts: `NSCopying`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `+ (instancetype)horizontalGroupWithLayoutSize:(NSCollectionLayoutSize*)layoutSize subitem:(NSCollectionLayoutItem*)subitem count:(NSInteger)count;`
- `+ (instancetype)horizontalGroupWithLayoutSize:(NSCollectionLayoutSize*)layoutSize subitems:(NSArray<NSCollectionLayoutItem*>*)subitems;`
- `+ (instancetype)verticalGroupWithLayoutSize:(NSCollectionLayoutSize*)layoutSize subitem:(NSCollectionLayoutItem*)subitem count:(NSInteger)count;`
- `+ (instancetype)verticalGroupWithLayoutSize:(NSCollectionLayoutSize*)layoutSize subitems:(NSArray<NSCollectionLayoutItem*>*)subitems;`
- `+ (instancetype)customGroupWithLayoutSize:(NSCollectionLayoutSize*)layoutSize itemProvider:(NSCollectionLayoutGroupCustomItemProvider)itemProvider;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `- (NSString*)visualDescription;`
- `@property(copy) NSArray<NSCollectionLayoutSupplementaryItem*> *supplementaryItems;`
- `@property(copy,nullable) NSCollectionLayoutSpacing *interItemSpacing;`
- `@property(readonly) NSArray<NSCollectionLayoutItem*> *subitems;`

## class NSCollectionLayoutGroupCustomItem

```objc
@interface NSCollectionLayoutGroupCustomItem : NSObject<NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `+ (instancetype)customItemWithFrame:(NSRect)frame;`
- `+ (instancetype)customItemWithFrame:(NSRect)frame zIndex:(NSInteger)zIndex;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `@property(readonly) NSRect frame;`
- `@property(readonly) NSInteger zIndex;`

## class NSCollectionLayoutItem

```objc
@interface NSCollectionLayoutItem : NSObject<NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `+ (instancetype)itemWithLayoutSize:(NSCollectionLayoutSize*)layoutSize;`
- `+ (instancetype)itemWithLayoutSize:(NSCollectionLayoutSize*)layoutSize supplementaryItems:(NSArray<NSCollectionLayoutSupplementaryItem*>*)supplementaryItems;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `@property NSDirectionalEdgeInsets contentInsets;`
- `@property(copy,nullable) NSCollectionLayoutEdgeSpacing *edgeSpacing;`
- `@property(readonly) NSCollectionLayoutSize *layoutSize;`
- `@property(readonly) NSArray<NSCollectionLayoutSupplementaryItem*> *supplementaryItems;`

## class NSCollectionLayoutSection

```objc
@interface NSCollectionLayoutSection : NSObject<NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `+ (instancetype)sectionWithGroup:(NSCollectionLayoutGroup*)group;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `@property NSDirectionalEdgeInsets contentInsets;`
- `@property CGFloat interGroupSpacing;`
- `@property NSCollectionLayoutSectionOrthogonalScrollingBehavior orthogonalScrollingBehavior;`
- `@property(copy) NSArray<NSCollectionLayoutBoundarySupplementaryItem*> *boundarySupplementaryItems;`
- `@property BOOL supplementariesFollowContentInsets;`
- `@property(copy,nullable) NSCollectionLayoutSectionVisibleItemsInvalidationHandler visibleItemsInvalidationHandler;`
- `@property(copy) NSArray<NSCollectionLayoutDecorationItem*> *decorationItems;`

## class NSCollectionLayoutSize

```objc
@interface NSCollectionLayoutSize : NSObject<NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `+ (instancetype)sizeWithWidthDimension:(NSCollectionLayoutDimension*)width heightDimension:(NSCollectionLayoutDimension*)height;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `@property(readonly) NSCollectionLayoutDimension *widthDimension;`
- `@property(readonly) NSCollectionLayoutDimension *heightDimension;`

## class NSCollectionLayoutSpacing

```objc
@interface NSCollectionLayoutSpacing : NSObject<NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `+ (instancetype)flexibleSpacing:(CGFloat)flexibleSpacing;`
- `+ (instancetype)fixedSpacing:(CGFloat)fixedSpacing;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `@property(readonly) CGFloat spacing;`
- `@property(readonly) BOOL isFlexibleSpacing;`
- `@property(readonly) BOOL isFixedSpacing;`

## class NSCollectionLayoutSupplementaryItem

```objc
@interface NSCollectionLayoutSupplementaryItem : NSCollectionLayoutItem<NSCopying>
```
- Inherits from: `NSCollectionLayoutItem`
- Adopts: `NSCopying`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `+ (instancetype)supplementaryItemWithLayoutSize:(NSCollectionLayoutSize*)layoutSize elementKind:(NSString*)elementKind containerAnchor:(NSCollectionLayoutAnchor*)containerAnchor;`
- `+ (instancetype)supplementaryItemWithLayoutSize:(NSCollectionLayoutSize*)layoutSize elementKind:(NSString*)elementKind containerAnchor:(NSCollectionLayoutAnchor*)containerAnchor itemAnchor:(NSCollectionLayoutAnchor*)itemAnchor;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `@property NSInteger zIndex;`
- `@property(readonly) NSString *elementKind;`
- `@property(readonly) NSCollectionLayoutAnchor *containerAnchor;`
- `@property(readonly,nullable) NSCollectionLayoutAnchor *itemAnchor;`

## class NSCollectionView

```objc
@interface NSCollectionView : NSView <NSDraggingSource, NSDraggingDestination>
```
- Inherits from: `NSView`
- Adopts: `NSDraggingSource, NSDraggingDestination`
- Declared in: `NSCollectionView.h`

- `- (void)reloadData API_AVAILABLE(macos(10.11));`
- `- (nullable NSCollectionViewLayoutAttributes *)layoutAttributesForItemAtIndexPath:(NSIndexPath *)indexPath API_AVAILABLE(macos(10.11));`
- `- (nullable NSCollectionViewLayoutAttributes *)layoutAttributesForSupplementaryElementOfKind:(NSCollectionViewSupplementaryElementKind)kind atIndexPath:(NSIndexPath *)indexPath API_AVAILABLE(macos(10.11));`
- `- (NSRect)frameForItemAtIndex:(NSUInteger)index API_AVAILABLE(macos(10.6));`
- `- (NSRect)frameForItemAtIndex:(NSUInteger)index withNumberOfItems:(NSUInteger)numberOfItems API_AVAILABLE(macos(10.7));`
- `- (NSInteger)numberOfItemsInSection:(NSInteger)section API_AVAILABLE(macos(10.11));`
- `- (void)selectItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths scrollPosition:(NSCollectionViewScrollPosition)scrollPosition API_AVAILABLE(macos(10.11));`
- `- (void)deselectItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths API_AVAILABLE(macos(10.11));`
- `- (IBAction)selectAll:(nullable id)sender;`
- `- (IBAction)deselectAll:(nullable id)sender;`
- `- (void)registerClass:(nullable Class)itemClass forItemWithIdentifier:(NSUserInterfaceItemIdentifier)identifier API_AVAILABLE(macos(10.11));`
- `- (void)registerNib:(nullable NSNib *)nib forItemWithIdentifier:(NSUserInterfaceItemIdentifier)identifier API_AVAILABLE(macos(10.11));`
- `- (void)registerClass:(nullable Class)viewClass forSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)kind withIdentifier:(NSUserInterfaceItemIdentifier)identifier API_AVAILABLE(macos(10.11));`
- `- (void)registerNib:(nullable NSNib *)nib forSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)kind withIdentifier:(NSUserInterfaceItemIdentifier)identifier API_AVAILABLE(macos(10.11));`
- `- (__kindof NSCollectionViewItem *)makeItemWithIdentifier:(NSUserInterfaceItemIdentifier)identifier forIndexPath:(NSIndexPath *)indexPath API_AVAILABLE(macos(10.11));`
- `- (__kindof NSView *)makeSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)elementKind withIdentifier:(NSUserInterfaceItemIdentifier)identifier forIndexPath:(NSIndexPath *)indexPath API_AVAILABLE(macos(10.11));`
- `- (nullable NSCollectionViewItem *)itemAtIndex:(NSUInteger)index API_AVAILABLE(macos(10.6));`
- `- (nullable NSCollectionViewItem *)itemAtIndexPath:(NSIndexPath *)indexPath API_AVAILABLE(macos(10.11));`
- `- (NSArray<NSCollectionViewItem *> *)visibleItems API_AVAILABLE(macos(10.11));`
- `- (NSSet<NSIndexPath *> *)indexPathsForVisibleItems API_AVAILABLE(macos(10.11));`
- `- (nullable NSIndexPath *)indexPathForItem:(NSCollectionViewItem *)item API_AVAILABLE(macos(10.11));`
- `- (nullable NSIndexPath *)indexPathForItemAtPoint:(NSPoint)point API_AVAILABLE(macos(10.11));`
- `- (nullable NSView<NSCollectionViewElement> *)supplementaryViewForElementKind:(NSCollectionViewSupplementaryElementKind)elementKind atIndexPath:(NSIndexPath *)indexPath API_AVAILABLE(macos(10.11));`
- `- (NSArray<NSView<NSCollectionViewElement> *> *)visibleSupplementaryViewsOfKind:(NSCollectionViewSupplementaryElementKind)elementKind API_AVAILABLE(macos(10.11));`
- `- (NSSet<NSIndexPath *> *)indexPathsForVisibleSupplementaryElementsOfKind:(NSCollectionViewSupplementaryElementKind)elementKind API_AVAILABLE(macos(10.11));`
- `- (void)insertSections:(NSIndexSet *)sections API_AVAILABLE(macos(10.11));`
- `- (void)deleteSections:(NSIndexSet *)sections API_AVAILABLE(macos(10.11));`
- `- (void)reloadSections:(NSIndexSet *)sections API_AVAILABLE(macos(10.11));`
- `- (void)moveSection:(NSInteger)section toSection:(NSInteger)newSection API_AVAILABLE(macos(10.11));`
- `- (void)insertItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths API_AVAILABLE(macos(10.11));`
- `- (void)deleteItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths API_AVAILABLE(macos(10.11));`
- `- (void)reloadItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths API_AVAILABLE(macos(10.11));`
- `- (void)moveItemAtIndexPath:(NSIndexPath *)indexPath toIndexPath:(NSIndexPath *)newIndexPath API_AVAILABLE(macos(10.11));`
- `- (void)performBatchUpdates:(void (NS_NOESCAPE ^_Nullable)(void))updates completionHandler:(void (^_Nullable)(BOOL finished))completionHandler API_AVAILABLE(macos(10.11));`
- `- (IBAction)toggleSectionCollapse:(id)sender API_AVAILABLE(macos(10.12));`
- `- (void)scrollToItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths scrollPosition:(NSCollectionViewScrollPosition)scrollPosition API_AVAILABLE(macos(10.11));`
- `- (void)setDraggingSourceOperationMask:(NSDragOperation)dragOperationMask forLocal:(BOOL)localDestination API_AVAILABLE(macos(10.6));`
- `- (NSImage *)draggingImageForItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths withEvent:(NSEvent *)event offset:(NSPointPointer)dragImageOffset API_AVAILABLE(macos(10.11));`
- `- (NSImage *)draggingImageForItemsAtIndexes:(NSIndexSet *)indexes withEvent:(NSEvent *)event offset:(NSPointPointer)dragImageOffset API_AVAILABLE(macos(10.6));`
- `@property (nullable, weak) id<NSCollectionViewDataSource> dataSource API_AVAILABLE(macos(10.11));`
- `@property (nullable, weak) id<NSCollectionViewPrefetching> prefetchDataSource API_AVAILABLE(macos(10.13));`
- `@property (copy) NSArray<id> *content;`
- `@property (nullable, weak) id<NSCollectionViewDelegate> delegate;`
- `@property (nullable, strong) NSView *backgroundView API_AVAILABLE(macos(10.11));`
- `@property BOOL backgroundViewScrollsWithContent API_AVAILABLE(macos(10.12));`
- `@property (nullable, strong) __kindof NSCollectionViewLayout *collectionViewLayout API_AVAILABLE(macos(10.11));`
- `@property (null_resettable, copy) NSArray<NSColor *> *backgroundColors;`
- `@property(readonly) NSInteger numberOfSections API_AVAILABLE(macos(10.11));`
- `@property (getter=isFirstResponder, readonly) BOOL firstResponder;`
- `@property (getter=isSelectable) BOOL selectable;`
- `@property BOOL allowsEmptySelection API_AVAILABLE(macos(10.11));`
- `@property BOOL allowsMultipleSelection;`
- `@property (copy) NSIndexSet *selectionIndexes;`
- `@property (copy) NSSet<NSIndexPath *> *selectionIndexPaths API_AVAILABLE(macos(10.11));`

## class NSCollectionViewCompositionalLayout

```objc
@interface NSCollectionViewCompositionalLayout : NSCollectionViewLayout
```
- Inherits from: `NSCollectionViewLayout`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `- (instancetype)initWithSection:(NSCollectionLayoutSection*)section;`
- `- (instancetype)initWithSection:(NSCollectionLayoutSection*)section configuration:(NSCollectionViewCompositionalLayoutConfiguration*)configuration;`
- `- (instancetype)initWithSectionProvider:(NSCollectionViewCompositionalLayoutSectionProvider)sectionProvider;`
- `- (instancetype)initWithSectionProvider:(NSCollectionViewCompositionalLayoutSectionProvider)sectionProvider configuration:(NSCollectionViewCompositionalLayoutConfiguration*)configuration;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `@property(copy) NSCollectionViewCompositionalLayoutConfiguration *configuration;`

## class NSCollectionViewCompositionalLayoutConfiguration

```objc
@interface NSCollectionViewCompositionalLayoutConfiguration : NSObject<NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `@property NSCollectionViewScrollDirection scrollDirection;`
- `@property CGFloat interSectionSpacing;`
- `@property(copy) NSArray<NSCollectionLayoutBoundarySupplementaryItem*> *boundarySupplementaryItems;`

## class NSCollectionViewDiffableDataSource

```objc
@interface NSCollectionViewDiffableDataSource<SectionIdentifierType,ItemIdentifierType>
```
- Adopts: `SectionIdentifierType,ItemIdentifierType`
- Declared in: `NSDiffableDataSource.h`

- `- (instancetype)initWithCollectionView:(NSCollectionView*)collectionView itemProvider:(NSCollectionViewDiffableDataSourceItemProvider)itemProvider;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `- (NSDiffableDataSourceSnapshot<SectionIdentifierType,ItemIdentifierType>*)snapshot;`
- `- (void)applySnapshot:(NSDiffableDataSourceSnapshot<SectionIdentifierType,ItemIdentifierType> *)snapshot animatingDifferences:(BOOL)animatingDifferences;`
- `- (nullable ItemIdentifierType)itemIdentifierForIndexPath:(NSIndexPath *)indexPath;`
- `- (nullable NSIndexPath *)indexPathForItemIdentifier:(ItemIdentifierType)identifier;`
- `@property(copy,nullable) NSCollectionViewDiffableDataSourceSupplementaryViewProvider supplementaryViewProvider;`

## class NSCollectionViewFlowLayout

```objc
@interface NSCollectionViewFlowLayout : NSCollectionViewLayout
```
- Inherits from: `NSCollectionViewLayout`
- Declared in: `NSCollectionViewFlowLayout.h`

- `- (BOOL)sectionAtIndexIsCollapsed:(NSUInteger)sectionIndex API_AVAILABLE(macos(10.12));`
- `- (void)collapseSectionAtIndex:(NSUInteger)sectionIndex API_AVAILABLE(macos(10.12));`
- `- (void)expandSectionAtIndex:(NSUInteger)sectionIndex API_AVAILABLE(macos(10.12));`
- `@property CGFloat minimumLineSpacing;`
- `@property CGFloat minimumInteritemSpacing;`
- `@property NSSize itemSize;`
- `@property NSSize estimatedItemSize;`
- `@property NSCollectionViewScrollDirection scrollDirection;`
- `@property NSSize headerReferenceSize;`
- `@property NSSize footerReferenceSize;`
- `@property NSEdgeInsets sectionInset;`
- `@property BOOL sectionHeadersPinToVisibleBounds API_AVAILABLE(macos(10.12));`
- `@property BOOL sectionFootersPinToVisibleBounds API_AVAILABLE(macos(10.12));`

## class NSCollectionViewFlowLayoutInvalidationContext

```objc
@interface NSCollectionViewFlowLayoutInvalidationContext : NSCollectionViewLayoutInvalidationContext
```
- Inherits from: `NSCollectionViewLayoutInvalidationContext`
- Declared in: `NSCollectionViewFlowLayout.h`

- `@property BOOL invalidateFlowLayoutDelegateMetrics;`
- `@property BOOL invalidateFlowLayoutAttributes;`

## class NSCollectionViewGridLayout

```objc
@interface NSCollectionViewGridLayout : NSCollectionViewLayout
```
- Inherits from: `NSCollectionViewLayout`
- Declared in: `NSCollectionViewGridLayout.h`

- `@property NSEdgeInsets margins;`
- `@property CGFloat minimumInteritemSpacing;`
- `@property CGFloat minimumLineSpacing;`
- `@property NSUInteger maximumNumberOfRows;`
- `@property NSUInteger maximumNumberOfColumns;`
- `@property NSSize minimumItemSize;`
- `@property NSSize maximumItemSize;`
- `@property (null_resettable, copy) NSArray<NSColor *> *backgroundColors;`

## class NSCollectionViewItem

```objc
@interface NSCollectionViewItem : NSViewController <NSCopying, NSCollectionViewElement>
```
- Inherits from: `NSViewController`
- Adopts: `NSCopying, NSCollectionViewElement`
- Declared in: `NSCollectionView.h`

- `@property (readonly, nullable, weak) NSCollectionView *collectionView;`
- `@property (getter=isSelected) BOOL selected;`
- `@property NSCollectionViewItemHighlightState highlightState API_AVAILABLE(macos(10.11));`
- `@property (nullable, weak) IBOutlet NSImageView *imageView API_AVAILABLE(macos(10.7));`
- `@property (nullable, weak) IBOutlet NSTextField *textField API_AVAILABLE(macos(10.7));`
- `@property (readonly) NSArray<NSDraggingImageComponent *> *draggingImageComponents API_AVAILABLE(macos(10.7));`

## class NSCollectionViewLayout

```objc
@interface NSCollectionViewLayout : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSCollectionViewLayout.h`

- `- (void)invalidateLayout;`
- `- (void)invalidateLayoutWithContext:(NSCollectionViewLayoutInvalidationContext *)context;`
- `- (void)registerClass:(nullable Class)viewClass forDecorationViewOfKind:(NSCollectionViewDecorationElementKind)elementKind;`
- `- (void)registerNib:(nullable NSNib *)nib forDecorationViewOfKind:(NSCollectionViewDecorationElementKind)elementKind;`
- `@property (nullable, readonly, weak) NSCollectionView *collectionView;`

## class NSCollectionViewLayoutAttributes

```objc
@interface NSCollectionViewLayoutAttributes : NSObject <NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSCollectionViewLayout.h`

- `+ (instancetype)layoutAttributesForItemWithIndexPath:(NSIndexPath *)indexPath;`
- `+ (instancetype)layoutAttributesForInterItemGapBeforeIndexPath:(NSIndexPath *)indexPath;`
- `+ (instancetype)layoutAttributesForSupplementaryViewOfKind:(NSCollectionViewSupplementaryElementKind)elementKind withIndexPath:(NSIndexPath *)indexPath;`
- `+ (instancetype)layoutAttributesForDecorationViewOfKind:(NSCollectionViewDecorationElementKind)decorationViewKind withIndexPath:(NSIndexPath*)indexPath;`
- `@property NSRect frame;`
- `@property NSSize size;`
- `@property CGFloat alpha;`
- `@property NSInteger zIndex;`
- `@property (getter=isHidden) BOOL hidden;`
- `@property (nullable, strong) NSIndexPath *indexPath;`
- `@property (readonly) NSCollectionElementCategory representedElementCategory;`
- `@property (nullable, readonly) NSString *representedElementKind;`

## class NSCollectionViewLayoutInvalidationContext

```objc
@interface NSCollectionViewLayoutInvalidationContext : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSCollectionViewLayout.h`

- `- (void)invalidateItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths;`
- `- (void)invalidateSupplementaryElementsOfKind:(NSCollectionViewSupplementaryElementKind)elementKind atIndexPaths:(NSSet<NSIndexPath *> *)indexPaths;`
- `- (void)invalidateDecorationElementsOfKind:(NSCollectionViewDecorationElementKind)elementKind atIndexPaths:(NSSet<NSIndexPath *> *)indexPaths;`
- `@property (readonly) BOOL invalidateEverything;`
- `@property (readonly) BOOL invalidateDataSourceCounts;`
- `@property (nullable, readonly) NSSet<NSIndexPath *> *invalidatedItemIndexPaths;`
- `@property (nullable, readonly) NSDictionary<NSCollectionViewSupplementaryElementKind, NSSet<NSIndexPath *> *> *invalidatedSupplementaryIndexPaths;`
- `@property (nullable, readonly) NSDictionary<NSCollectionViewDecorationElementKind, NSSet<NSIndexPath *> *> *invalidatedDecorationIndexPaths;`
- `@property NSPoint contentOffsetAdjustment;`
- `@property NSSize contentSizeAdjustment;`

## class NSCollectionViewTransitionLayout

```objc
@interface NSCollectionViewTransitionLayout : NSCollectionViewLayout
```
- Inherits from: `NSCollectionViewLayout`
- Declared in: `NSCollectionViewTransitionLayout.h`

- `- (instancetype)initWithCurrentLayout:(NSCollectionViewLayout *)currentLayout nextLayout:(NSCollectionViewLayout *)newLayout;`
- `- (void)updateValue:(CGFloat)value forAnimatedKey:(NSCollectionViewTransitionLayoutAnimatedKey)key;`
- `- (CGFloat)valueForAnimatedKey:(NSCollectionViewTransitionLayoutAnimatedKey)key;`
- `@property (assign) CGFloat transitionProgress;`
- `@property (readonly) NSCollectionViewLayout *currentLayout;`
- `@property (readonly) NSCollectionViewLayout *nextLayout;`

## class NSCollectionViewUpdateItem

```objc
@interface NSCollectionViewUpdateItem : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSCollectionViewLayout.h`

- `@property (nullable, readonly) NSIndexPath *indexPathBeforeUpdate;`
- `@property (nullable, readonly) NSIndexPath *indexPathAfterUpdate;`
- `@property (readonly) NSCollectionUpdateAction updateAction;`

## class NSColor

```objc
@interface NSColor : NSObject <NSCopying, NSSecureCoding, NSPasteboardReading, NSPasteboardWriting>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSSecureCoding, NSPasteboardReading, NSPasteboardWriting`
- Declared in: `NSColor.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `+ (NSColor *)colorWithColorSpace:(NSColorSpace *)space components:(const CGFloat *)components count:(NSInteger)numberOfComponents;`
- `+ (NSColor *)colorWithSRGBRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha API_AVAILABLE(macos(10.7));`
- `+ (NSColor *)colorWithGenericGamma22White:(CGFloat)white alpha:(CGFloat)alpha API_AVAILABLE(macos(10.7));`
- `+ (NSColor *)colorWithDisplayP3Red:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha API_AVAILABLE(macos(10.12));`
- `+ (NSColor *)colorWithWhite:(CGFloat)white alpha:(CGFloat)alpha API_AVAILABLE(macos(10.9));`
- `+ (NSColor *)colorWithRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha API_AVAILABLE(macos(10.9));`
- `+ (NSColor *)colorWithHue:(CGFloat)hue saturation:(CGFloat)saturation brightness:(CGFloat)brightness alpha:(CGFloat)alpha API_AVAILABLE(macos(10.9));`
- `+ (NSColor *)colorWithColorSpace:(NSColorSpace *)space hue:(CGFloat)hue saturation:(CGFloat)saturation brightness:(CGFloat)brightness alpha:(CGFloat)alpha API_AVAILABLE(macos(10.12));`
- `+ (nullable NSColor *)colorWithCatalogName:(NSColorListName)listName colorName:(NSColorName)colorName;`
- `+ (nullable NSColor *)colorNamed:(NSColorName)name bundle:(nullable NSBundle *)bundle API_AVAILABLE(macos(10.13));`
- `+ (nullable NSColor *)colorNamed:(NSColorName)name API_AVAILABLE(macos(10.13));`
- `+ (NSColor *)colorWithName:(nullable NSColorName)colorName dynamicProvider:(NSColor * (^)(NSAppearance *))dynamicProvider API_AVAILABLE(macos(10.15));`
- `+ (NSColor *)colorWithDeviceWhite:(CGFloat)white alpha:(CGFloat)alpha;`
- `+ (NSColor *)colorWithDeviceRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha;`
- `+ (NSColor *)colorWithDeviceHue:(CGFloat)hue saturation:(CGFloat)saturation brightness:(CGFloat)brightness alpha:(CGFloat)alpha;`
- `+ (NSColor *)colorWithDeviceCyan:(CGFloat)cyan magenta:(CGFloat)magenta yellow:(CGFloat)yellow black:(CGFloat)black alpha:(CGFloat)alpha;`
- `+ (NSColor *)colorWithCalibratedWhite:(CGFloat)white alpha:(CGFloat)alpha;`
- `+ (NSColor *)colorWithCalibratedRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha;`
- `+ (NSColor *)colorWithCalibratedHue:(CGFloat)hue saturation:(CGFloat)saturation brightness:(CGFloat)brightness alpha:(CGFloat)alpha;`
- `+ (NSColor *)colorWithPatternImage:(NSImage *)image;`
- `- (nullable NSColor *)colorUsingType:(NSColorType)type API_AVAILABLE(macos(10.13));`
- `- (nullable NSColor *)colorUsingColorSpace:(NSColorSpace *)space;`
- `+ (NSColor *)colorWithRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha exposure:(CGFloat)exposure API_AVAILABLE(macos(26.0));`
- `+ (NSColor *)colorWithRed:(CGFloat)red green:(CGFloat)green blue:(CGFloat)blue alpha:(CGFloat)alpha linearExposure:(CGFloat)linearExposure API_AVAILABLE(macos(26.0));`
- `- (NSColor *)colorByApplyingContentHeadroom:(CGFloat)contentHeadroom API_AVAILABLE(macos(26.0));`
- `+ (NSColor *)colorForControlTint:(NSControlTint)controlTint API_DEPRECATED("NSControlTint does not describe the full range of available control accent colors. Use +[NSColor controlAccentColor] instead.", macos(10.0, 11.0));`
- `- (nullable NSColor *)highlightWithLevel:(CGFloat)val;`
- `- (nullable NSColor *)shadowWithLevel:(CGFloat)val;`
- `- (NSColor *)colorWithSystemEffect:(NSColorSystemEffect)systemEffect API_AVAILABLE(macos(10.14));`
- `- (void)set;`
- `- (void)setFill;`
- `- (void)setStroke;`
- `- (nullable NSColor *)blendedColorWithFraction:(CGFloat)fraction ofColor:(NSColor *)color;`
- `- (NSColor *)colorWithAlphaComponent:(CGFloat)alpha;`
- `- (void)getRed:(nullable CGFloat *)red green:(nullable CGFloat *)green blue:(nullable CGFloat *)blue alpha:(nullable CGFloat *)alpha;`
- `- (void)getHue:(nullable CGFloat *)hue saturation:(nullable CGFloat *)saturation brightness:(nullable CGFloat *)brightness alpha:(nullable CGFloat *)alpha;`
- `- (void)getWhite:(nullable CGFloat *)white alpha:(nullable CGFloat *)alpha;`
- `- (void)getCyan:(nullable CGFloat *)cyan magenta:(nullable CGFloat *)magenta yellow:(nullable CGFloat *)yellow black:(nullable CGFloat *)black alpha:(nullable CGFloat *)alpha;`
- `- (void)getComponents:(CGFloat *)components;`
- `+ (nullable NSColor *)colorFromPasteboard:(NSPasteboard *)pasteBoard;`
- `- (void)writeToPasteboard:(NSPasteboard *)pasteBoard;`
- `- (void)drawSwatchInRect:(NSRect)rect;`
- `+ (nullable NSColor *)colorWithCGColor:(CGColorRef)cgColor API_AVAILABLE(macos(10.8));`
- `@property (readonly) NSColorType type API_AVAILABLE(macos(10.13));`
- `@property (readonly, copy) NSColor *standardDynamicRangeColor API_AVAILABLE(macos(26.0));`
- `@property (class, strong, readonly) NSColor *blackColor;`
- `@property (class, strong, readonly) NSColor *darkGrayColor;`
- `@property (class, strong, readonly) NSColor *lightGrayColor;`
- `@property (class, strong, readonly) NSColor *whiteColor;`
- `@property (class, strong, readonly) NSColor *grayColor;`
- `@property (class, strong, readonly) NSColor *redColor;`
- `@property (class, strong, readonly) NSColor *greenColor;`
- `@property (class, strong, readonly) NSColor *blueColor;`
- `@property (class, strong, readonly) NSColor *cyanColor;`
- `@property (class, strong, readonly) NSColor *yellowColor;`
- `@property (class, strong, readonly) NSColor *magentaColor;`
- `@property (class, strong, readonly) NSColor *orangeColor;`
- `@property (class, strong, readonly) NSColor *purpleColor;`
- `@property (class, strong, readonly) NSColor *brownColor;`
- `@property (class, strong, readonly) NSColor *clearColor;`
- `@property (class, strong, readonly) NSColor *labelColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *secondaryLabelColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *tertiaryLabelColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *quaternaryLabelColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *quinaryLabelColor API_AVAILABLE(macos(11.0));`
- `@property (class, strong, readonly) NSColor *linkColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *placeholderTextColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *windowFrameTextColor;`
- `@property (class, strong, readonly) NSColor *selectedMenuItemTextColor;`
- `@property (class, strong, readonly) NSColor *alternateSelectedControlTextColor;`
- `@property (class, strong, readonly) NSColor *headerTextColor;`
- `@property (class, strong, readonly) NSColor *separatorColor API_AVAILABLE(macos(10.14));`
- `@property (class, strong, readonly) NSColor *gridColor;`
- `@property (class, strong, readonly) NSColor *windowBackgroundColor;`
- `@property (class, strong, readonly) NSColor *underPageBackgroundColor API_AVAILABLE(macos(10.8));`
- `@property (class, strong, readonly) NSColor *controlBackgroundColor;`
- `@property (class, strong, readonly) NSColor *selectedContentBackgroundColor API_AVAILABLE(macos(10.14));`
- `@property (class, strong, readonly) NSColor *unemphasizedSelectedContentBackgroundColor API_AVAILABLE(macos(10.14));`
- `@property (class, strong, readonly) NSArray<NSColor *> *alternatingContentBackgroundColors API_AVAILABLE(macos(10.14));`
- `@property (class, strong, readonly) NSColor *findHighlightColor API_AVAILABLE(macos(10.13));`
- `@property (class, strong, readonly) NSColor *textColor;`
- `@property (class, strong, readonly) NSColor *textBackgroundColor;`
- `@property (class, strong, readonly) NSColor *textInsertionPointColor API_AVAILABLE(macos(14.0));`
- `@property (class, strong, readonly) NSColor *selectedTextColor;`
- `@property (class, strong, readonly) NSColor *selectedTextBackgroundColor;`
- `@property (class, strong, readonly) NSColor *unemphasizedSelectedTextBackgroundColor API_AVAILABLE(macos(10.14));`
- `@property (class, strong, readonly) NSColor *unemphasizedSelectedTextColor API_AVAILABLE(macos(10.14));`
- `@property (class, strong, readonly) NSColor *controlColor;`
- `@property (class, strong, readonly) NSColor *controlTextColor;`
- `@property (class, strong, readonly) NSColor *selectedControlColor;`
- `@property (class, strong, readonly) NSColor *selectedControlTextColor;`
- `@property (class, strong, readonly) NSColor *disabledControlTextColor;`
- `@property (class, strong, readonly) NSColor *keyboardFocusIndicatorColor;`
- `@property (class, strong, readonly) NSColor *scrubberTexturedBackgroundColor API_AVAILABLE(macos(10.12.2));`
- `@property (class, strong, readonly) NSColor *systemRedColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *systemGreenColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *systemBlueColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *systemOrangeColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *systemYellowColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *systemBrownColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *systemPinkColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *systemPurpleColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *systemGrayColor API_AVAILABLE(macos(10.10));`
- `@property (class, strong, readonly) NSColor *systemTealColor API_AVAILABLE(macos(10.12));`
- `@property (class, strong, readonly) NSColor *systemIndigoColor API_AVAILABLE(macos(10.15));`
- `@property (class, strong, readonly) NSColor *systemMintColor API_AVAILABLE(macos(10.12));`
- `@property (class, strong, readonly) NSColor *systemCyanColor API_AVAILABLE(macos(12.0));`
- `@property (class, strong, readonly) NSColor *systemFillColor API_AVAILABLE(macos(14.0));`
- `@property (class, strong, readonly) NSColor *secondarySystemFillColor API_AVAILABLE(macos(14.0));`
- `@property (class, strong, readonly) NSColor *tertiarySystemFillColor API_AVAILABLE(macos(14.0));`
- `@property (class, strong, readonly) NSColor *quaternarySystemFillColor API_AVAILABLE(macos(14.0));`
- `@property (class, strong, readonly) NSColor *quinarySystemFillColor API_AVAILABLE(macos(14.0));`
- `@property (class, strong, readonly) NSColor *controlAccentColor API_AVAILABLE(macos(10.14));`
- `@property (class, readonly) NSControlTint currentControlTint;`
- `@property (class, strong, readonly) NSColor *highlightColor;`
- `@property (class, strong, readonly) NSColor *shadowColor;`
- `@property (readonly, copy) NSColorListName catalogNameComponent;`
- `@property (readonly, copy) NSColorName colorNameComponent;`
- `@property (readonly, copy) NSString *localizedCatalogNameComponent;`
- `@property (readonly, copy) NSString *localizedColorNameComponent;`
- `@property (readonly) CGFloat redComponent;`
- `@property (readonly) CGFloat greenComponent;`
- `@property (readonly) CGFloat blueComponent;`
- `@property (readonly) CGFloat hueComponent;`
- `@property (readonly) CGFloat saturationComponent;`
- `@property (readonly) CGFloat brightnessComponent;`
- `@property (readonly) CGFloat whiteComponent;`
- `@property (readonly) CGFloat cyanComponent;`
- `@property (readonly) CGFloat magentaComponent;`
- `@property (readonly) CGFloat yellowComponent;`
- `@property (readonly) CGFloat blackComponent;`
- `@property (readonly, strong) NSColorSpace *colorSpace;`
- `@property (readonly) NSInteger numberOfComponents;`
- `@property (readonly, copy) NSImage *patternImage;`
- `@property (readonly) CGFloat alphaComponent;`
- `@property (readonly) CGFloat linearExposure API_AVAILABLE(macos(26.0));`
- `@property (readonly) CGColorRef CGColor NS_RETURNS_INNER_POINTER API_AVAILABLE(macos(10.8));`
- `@property (class) BOOL ignoresAlpha NS_SWIFT_UI_ACTOR API_DEPRECATED("Use `showsAlpha` in `NSColorPanel` and `supportsAlpha` in `NSColorWell` to control alpha behavior for individual controls.", macos(10.0, 14.0));`

## class NSColorList

```objc
@interface NSColorList : NSObject <NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSSecureCoding`
- Declared in: `NSColorList.h`

- `+ (nullable NSColorList *)colorListNamed:(NSColorListName)name;`
- `- (instancetype)initWithName:(NSColorListName)name;`
- `- (nullable instancetype)initWithName:(NSColorListName)name fromFile:(nullable NSString *)path;`
- `- (void)setColor:(NSColor *)color forKey:(NSColorName)key;`
- `- (void)insertColor:(NSColor *)color key:(NSColorName)key atIndex:(NSUInteger)loc;`
- `- (void)removeColorWithKey:(NSColorName)key;`
- `- (nullable NSColor *)colorWithKey:(NSColorName)key;`
- `- (BOOL)writeToURL:(nullable NSURL *)url error:(NSError **)errPtr API_AVAILABLE(macos(10.11));`
- `- (BOOL)writeToFile:(nullable NSString *)path API_DEPRECATED("Use -writeToURL:error: instead", macos(10.0,10.14));`
- `- (void)removeFile;`
- `@property (class, readonly, copy) NSArray<NSColorList *> *availableColorLists;`
- `@property (nullable, readonly, copy) NSColorListName name;`
- `@property (readonly, copy) NSArray<NSColorName> *allKeys;`
- `@property (getter=isEditable, readonly) BOOL editable;`

## class NSColorPanel

```objc
@interface NSColorPanel : NSPanel
```
- Inherits from: `NSPanel`
- Declared in: `NSColorPanel.h`

- `+ (BOOL)dragColor:(NSColor *)color withEvent:(NSEvent *)event fromView:(NSView *)sourceView;`
- `+ (void)setPickerMask:(NSColorPanelOptions)mask;`
- `+ (void)setPickerMode:(NSColorPanelMode)mode;`
- `- (void)setAction:(nullable SEL)selector;`
- `- (void)setTarget:(nullable id)target;`
- `- (void)attachColorList:(NSColorList *)colorList;`
- `- (void)detachColorList:(NSColorList *)colorList;`
- `@property (class, readonly, strong) NSColorPanel *sharedColorPanel;`
- `@property (class, readonly) BOOL sharedColorPanelExists;`
- `@property (nullable, strong) NSView *accessoryView;`
- `@property (getter=isContinuous) BOOL continuous;`
- `@property BOOL showsAlpha;`
- `@property NSColorPanelMode mode;`
- `@property (copy) NSColor *color;`
- `@property (readonly) CGFloat alpha;`
- `@property CGFloat maximumLinearExposure API_AVAILABLE(macos(26.0));`

## class NSColorPicker

```objc
@interface NSColorPicker : NSObject <NSColorPickingDefault>
```
- Inherits from: `NSObject`
- Adopts: `NSColorPickingDefault`
- Declared in: `NSColorPicker.h`

- `- (nullable instancetype)initWithPickerMask:(NSUInteger)mask colorPanel:(NSColorPanel *)owningColorPanel;`
- `- (void)insertNewButtonImage:(NSImage *)newButtonImage in:(NSButtonCell *)buttonCell;`
- `- (void)viewSizeChanged:(nullable id)sender;`
- `- (void)attachColorList:(NSColorList *)colorList;`
- `- (void)detachColorList:(NSColorList *)colorList;`
- `- (void)setMode:(NSColorPanelMode)mode;`
- `@property (readonly, strong) NSColorPanel *colorPanel;`
- `@property (readonly, strong) NSImage *provideNewButtonImage;`
- `@property (readonly, copy) NSString *buttonToolTip;`
- `@property (readonly) NSSize minContentSize;`

## class NSColorPickerTouchBarItem

```objc
@interface NSColorPickerTouchBarItem : NSTouchBarItem
```
- Inherits from: `NSTouchBarItem`
- Declared in: `NSColorPickerTouchBarItem.h`

- `+ (instancetype)colorPickerWithIdentifier:(NSTouchBarItemIdentifier)identifier;`
- `+ (instancetype)textColorPickerWithIdentifier:(NSTouchBarItemIdentifier)identifier;`
- `+ (instancetype)strokeColorPickerWithIdentifier:(NSTouchBarItemIdentifier)identifier;`
- `+ (instancetype)colorPickerWithIdentifier:(NSTouchBarItemIdentifier)identifier buttonImage:(NSImage *)image;`
- `+ (instancetype)colorPickerWithIdentifier:(NSTouchBarItemIdentifier)identifier buttonImage:(UIImage *)image API_AVAILABLE(ios(13.0));`
- `@property (copy) NSColor *color;`
- `@property (copy) UIColor *color API_AVAILABLE(ios(13.0));`
- `@property BOOL showsAlpha;`
- `@property (copy, nullable) NSArray<NSColorSpace *> *allowedColorSpaces API_AVAILABLE(macos(10.13)) API_UNAVAILABLE(ios);`
- `@property (strong, null_resettable) NSColorList *colorList API_UNAVAILABLE(ios);`
- `@property (readwrite, copy, null_resettable) NSString *customizationLabel;`
- `@property (weak, nullable) id target;`
- `@property (nullable) SEL action;`
- `@property (getter=isEnabled) BOOL enabled;`

## class NSColorSampler

```objc
@interface NSColorSampler : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSColorSampler.h`

- `- (void)showSamplerWithSelectionHandler:(void (^)(NSColor * _Nullable selectedColor))selectionHandler NS_SWIFT_ASYNC_NAME(sample());`

## class NSColorSpace

```objc
@interface NSColorSpace : NSObject <NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSSecureCoding`
- Declared in: `NSColorSpace.h`

- `- (nullable instancetype)initWithICCProfileData:(NSData *)iccData;`
- `- (nullable instancetype)initWithColorSyncProfile:(void * )prof;`
- `- (nullable instancetype)initWithCGColorSpace:(CGColorSpaceRef)cgColorSpace API_AVAILABLE(macos(10.5));`
- `+ (NSArray<NSColorSpace *> *)availableColorSpacesWithModel:(NSColorSpaceModel)model API_AVAILABLE(macos(10.6));`
- `@property (nullable, readonly, strong) NSData *ICCProfileData;`
- `@property (nullable, readonly) void * colorSyncProfile NS_RETURNS_INNER_POINTER;`
- `@property (nullable, readonly) CGColorSpaceRef CGColorSpace API_AVAILABLE(macos(10.5));`
- `@property (readonly) NSInteger numberOfColorComponents;`
- `@property (readonly) NSColorSpaceModel colorSpaceModel;`
- `@property (nullable, readonly, copy) NSString *localizedName;`
- `@property (class, strong, readonly) NSColorSpace *sRGBColorSpace API_AVAILABLE(macos(10.5));`
- `@property (class, strong, readonly) NSColorSpace *genericGamma22GrayColorSpace API_AVAILABLE(macos(10.6));`
- `@property (class, strong, readonly) NSColorSpace *extendedSRGBColorSpace API_AVAILABLE(macos(10.12));`
- `@property (class, strong, readonly) NSColorSpace *extendedGenericGamma22GrayColorSpace API_AVAILABLE(macos(10.12));`
- `@property (class, strong, readonly) NSColorSpace *displayP3ColorSpace API_AVAILABLE(macos(10.12));`
- `@property (class, strong, readonly) NSColorSpace *adobeRGB1998ColorSpace API_AVAILABLE(macos(10.5));`
- `@property (class, strong, readonly) NSColorSpace *genericRGBColorSpace;`
- `@property (class, strong, readonly) NSColorSpace *genericGrayColorSpace;`
- `@property (class, strong, readonly) NSColorSpace *genericCMYKColorSpace;`
- `@property (class, strong, readonly) NSColorSpace *deviceRGBColorSpace;`
- `@property (class, strong, readonly) NSColorSpace *deviceGrayColorSpace;`
- `@property (class, strong, readonly) NSColorSpace *deviceCMYKColorSpace;`

## class NSColorWell

```objc
@interface NSColorWell : NSControl
```
- Inherits from: `NSControl`
- Declared in: `NSColorWell.h`

- `+ (instancetype) colorWellWithStyle:(NSColorWellStyle)style API_AVAILABLE(macos(13.0));`
- `- (void)deactivate;`
- `- (void)activate:(BOOL)exclusive;`
- `- (void)drawWellInside:(NSRect)insideRect;`
- `- (void)takeColorFrom:(nullable id)sender;`
- `@property (getter=isActive, readonly) BOOL active;`
- `@property (getter=isBordered) BOOL bordered API_DEPRECATED("This property will be deprecated in a future release.", macos(10.0, API_TO_BE_DEPRECATED));`
- `@property (copy) NSColor *color;`
- `@property (assign) NSColorWellStyle colorWellStyle API_AVAILABLE(macos(13.0));`
- `@property (nullable, strong) NSImage *image API_AVAILABLE(macos(13.0));`
- `@property (nullable, weak) id pulldownTarget API_AVAILABLE(macos(13.0));`
- `@property (nullable) SEL pulldownAction API_AVAILABLE(macos(13.0));`
- `@property BOOL supportsAlpha API_AVAILABLE(macos(14.0));`
- `@property CGFloat maximumLinearExposure API_AVAILABLE(macos(26.0));`

## class NSComboBox

```objc
@interface NSComboBox : NSTextField
```
- Inherits from: `NSTextField`
- Declared in: `NSComboBox.h`

- `- (void)reloadData;`
- `- (void)noteNumberOfItemsChanged;`
- `- (void)scrollItemAtIndexToTop:(NSInteger)index;`
- `- (void)scrollItemAtIndexToVisible:(NSInteger)index;`
- `- (void)selectItemAtIndex:(NSInteger)index;`
- `- (void)deselectItemAtIndex:(NSInteger)index;`
- `- (void)addItemWithObjectValue:(id)object;`
- `- (void)addItemsWithObjectValues:(NSArray *)objects;`
- `- (void)insertItemWithObjectValue:(id)object atIndex:(NSInteger)index;`
- `- (void)removeItemWithObjectValue:(id)object;`
- `- (void)removeItemAtIndex:(NSInteger)index;`
- `- (void)removeAllItems;`
- `- (void)selectItemWithObjectValue:(nullable id)object;`
- `- (id)itemObjectValueAtIndex:(NSInteger)index;`
- `- (NSInteger)indexOfItemWithObjectValue:(id)object;`
- `@property BOOL hasVerticalScroller;`
- `@property NSSize intercellSpacing;`
- `@property CGFloat itemHeight;`
- `@property NSInteger numberOfVisibleItems;`
- `@property (getter=isButtonBordered) BOOL buttonBordered;`
- `@property BOOL usesDataSource;`
- `@property (readonly) NSInteger indexOfSelectedItem;`
- `@property (readonly) NSInteger numberOfItems;`
- `@property BOOL completes;`
- `@property (nullable, weak) id<NSComboBoxDelegate> delegate;`
- `@property (nullable, assign) id<NSComboBoxDataSource> dataSource;`
- `@property (nullable, readonly, strong) id objectValueOfSelectedItem;`
- `@property (readonly, copy) NSArray *objectValues;`

## class NSComboBoxCell

```objc
@interface NSComboBoxCell : NSTextFieldCell
```
- Inherits from: `NSTextFieldCell`
- Declared in: `NSComboBoxCell.h`

- `- (void)reloadData;`
- `- (void)noteNumberOfItemsChanged;`
- `- (void)scrollItemAtIndexToTop:(NSInteger)index;`
- `- (void)scrollItemAtIndexToVisible:(NSInteger)index;`
- `- (void)selectItemAtIndex:(NSInteger)index;`
- `- (void)deselectItemAtIndex:(NSInteger)index;`
- `- (nullable NSString *)completedString:(NSString *)string;`
- `- (void)addItemWithObjectValue:(id)object;`
- `- (void)addItemsWithObjectValues:(NSArray *)objects;`
- `- (void)insertItemWithObjectValue:(id)object atIndex:(NSInteger)index;`
- `- (void)removeItemWithObjectValue:(id)object;`
- `- (void)removeItemAtIndex:(NSInteger)index;`
- `- (void)removeAllItems;`
- `- (void)selectItemWithObjectValue:(nullable id)object;`
- `- (id)itemObjectValueAtIndex:(NSInteger)index;`
- `- (NSInteger)indexOfItemWithObjectValue:(id)object;`
- `@property BOOL hasVerticalScroller;`
- `@property NSSize intercellSpacing;`
- `@property CGFloat itemHeight;`
- `@property NSInteger numberOfVisibleItems;`
- `@property (getter=isButtonBordered) BOOL buttonBordered;`
- `@property BOOL usesDataSource;`
- `@property (readonly) NSInteger indexOfSelectedItem;`
- `@property (readonly) NSInteger numberOfItems;`
- `@property BOOL completes;`
- `@property (nullable, assign) id<NSComboBoxCellDataSource> dataSource;`
- `@property (nullable, readonly, strong) id objectValueOfSelectedItem;`
- `@property (readonly, copy) NSArray *objectValues;`

## class NSComboButton

```objc
@interface NSComboButton : NSControl
```
- Inherits from: `NSControl`
- Declared in: `NSComboButton.h`

- `+ (instancetype)comboButtonWithTitle:(NSString *)title menu:(nullable NSMenu *)menu target:(nullable id)target action:(nullable SEL)action;`
- `+ (instancetype)comboButtonWithImage:(NSImage *)image menu:(nullable NSMenu *)menu target:(nullable id)target action:(nullable SEL)action;`
- `+ (instancetype)comboButtonWithTitle:(NSString *)title image:(NSImage *)image menu:(nullable NSMenu *)menu target:(nullable id)target action:(nullable SEL)action;`
- `@property (copy) NSString *title;`
- `@property (nullable, strong) NSImage *image;`
- `@property NSImageScaling imageScaling;`
- `@property (strong) NSMenu *menu;`
- `@property NSComboButtonStyle style;`

## class NSControl

```objc
@interface NSControl : NSView
```
- Inherits from: `NSView`
- Declared in: `NSControl.h`

- `- (instancetype)initWithFrame:(NSRect)frameRect NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (NSSize)sizeThatFits:(NSSize)size API_AVAILABLE(macos(10.10));`
- `- (void)sizeToFit;`
- `- (NSInteger)sendActionOn:(NSEventMask)mask;`
- `- (BOOL)sendAction:(nullable SEL)action to:(nullable id)target;`
- `- (void)takeIntValueFrom:(nullable id)sender;`
- `- (void)takeFloatValueFrom:(nullable id)sender;`
- `- (void)takeDoubleValueFrom:(nullable id)sender;`
- `- (void)takeStringValueFrom:(nullable id)sender;`
- `- (void)takeObjectValueFrom:(nullable id)sender;`
- `- (void)takeIntegerValueFrom:(nullable id)sender API_AVAILABLE(macos(10.5));`
- `- (void)performClick:(nullable id)sender;`
- `- (NSRect)expansionFrameWithFrame:(NSRect)contentFrame API_AVAILABLE(macos(10.10));`
- `- (void)drawWithExpansionFrame:(NSRect)contentFrame inView:(NSView *)view API_AVAILABLE(macos(10.10));`
- `@property (nullable, weak) id target;`
- `@property (nullable) SEL action;`
- `@property NSInteger tag;`
- `@property BOOL ignoresMultiClick;`
- `@property (getter=isContinuous) BOOL continuous;`
- `@property (getter=isEnabled) BOOL enabled;`
- `@property BOOL refusesFirstResponder;`
- `@property (getter=isHighlighted) BOOL highlighted API_AVAILABLE(macos(10.10));`
- `@property NSControlSize controlSize API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) __kindof NSFormatter *formatter;`
- `@property (nullable, copy) id objectValue;`
- `@property (copy) NSString *stringValue;`
- `@property (copy) NSAttributedString *attributedStringValue;`
- `@property int intValue;`
- `@property NSInteger integerValue;`
- `@property float floatValue;`
- `@property double doubleValue;`
- `@property (nullable, copy) NSFont *font;`
- `@property BOOL usesSingleLineMode API_AVAILABLE(macos(10.10));`
- `@property NSLineBreakMode lineBreakMode API_AVAILABLE(macos(10.10));`
- `@property NSTextAlignment alignment;`
- `@property NSWritingDirection baseWritingDirection;`
- `@property BOOL allowsExpansionToolTips API_AVAILABLE(macos(10.8));`

## class NSController

```objc
@interface NSController : NSObject <NSCoding, NSEditor, NSEditorRegistration>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding, NSEditor, NSEditorRegistration`
- Declared in: `NSController.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)objectDidBeginEditing:(id<NSEditor>)editor;`
- `- (void)objectDidEndEditing:(id<NSEditor>)editor;`
- `- (void)discardEditing;`
- `- (BOOL)commitEditing;`
- `- (void)commitEditingWithDelegate:(nullable id)delegate didCommitSelector:(nullable SEL)didCommitSelector contextInfo:(nullable void *)contextInfo;`
- `@property (getter=isEditing, readonly) BOOL editing;`

## class NSCursor

```objc
@interface NSCursor : NSObject <NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSSecureCoding`
- Declared in: `NSCursor.h`

- `- (instancetype)initWithImage:(NSImage *)newImage hotSpot:(NSPoint)point NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithImage:(UIImage *)newImage hotSpot:(NSPoint)point NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `+ (void)hide;`
- `+ (void)unhide;`
- `+ (void)setHiddenUntilMouseMoves:(BOOL)flag;`
- `+ (void)pop;`
- `- (void)pop;`
- `- (void)push;`
- `- (void)set;`
- `+ (NSCursor *)columnResizeCursorInDirections:(NSHorizontalDirections)directions NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(15.0));`
- `+ (NSCursor *)rowResizeCursorInDirections:(NSVerticalDirections)directions NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(15.0));`
- `+ (NSCursor *)frameResizeCursorFromPosition:(NSCursorFrameResizePosition)position inDirections:(NSCursorFrameResizeDirections)directions NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(15.0));`
- `@property (readonly, strong) NSImage *image;`
- `@property (readonly, strong) UIImage *image;`
- `@property (readonly) NSPoint hotSpot;`
- `@property (class, readonly, strong) NSCursor *currentCursor;`
- `@property (class, readonly, strong) NSCursor *arrowCursor;`
- `@property (class, readonly, strong) NSCursor *crosshairCursor;`
- `@property (class, readonly, strong) NSCursor *disappearingItemCursor;`
- `@property (class, readonly, strong) NSCursor *operationNotAllowedCursor API_AVAILABLE(macos(10.5));`
- `@property (class, readonly, strong) NSCursor *dragLinkCursor API_AVAILABLE(macos(10.6));`
- `@property (class, readonly, strong) NSCursor *dragCopyCursor API_AVAILABLE(macos(10.6));`
- `@property (class, readonly, strong) NSCursor *contextualMenuCursor API_AVAILABLE(macos(10.6));`
- `@property (class, readonly, strong) NSCursor *pointingHandCursor;`
- `@property (class, readonly, strong) NSCursor *closedHandCursor;`
- `@property (class, readonly, strong) NSCursor *openHandCursor;`
- `@property (class, readonly, strong) NSCursor *IBeamCursor;`
- `@property (class, readonly, strong) NSCursor *IBeamCursorForVerticalLayout API_AVAILABLE(macos(10.7));`
- `@property (class, readonly, strong) NSCursor *zoomInCursor API_AVAILABLE(macos(15.0));`
- `@property (class, readonly, strong) NSCursor *zoomOutCursor API_AVAILABLE(macos(15.0));`
- `@property (class, readonly, strong) NSCursor *columnResizeCursor NS_SWIFT_NAME(columnResize) API_AVAILABLE(macos(15.0));`
- `@property (class, readonly, strong) NSCursor *rowResizeCursor NS_SWIFT_NAME(rowResize) API_AVAILABLE(macos(15.0));`

## class NSCustomImageRep

```objc
@interface NSCustomImageRep : NSImageRep
```
- Inherits from: `NSImageRep`
- Declared in: `NSCustomImageRep.h`

- `- (instancetype)initWithSize:(NSSize)size flipped:(BOOL)drawingHandlerShouldBeCalledWithFlippedContext drawingHandler:(BOOL (^)(NSRect dstRect))drawingHandler API_AVAILABLE(macos(10.8));`
- `- (instancetype)initWithDrawSelector:(SEL)selector delegate:(id)delegate;`
- `@property (nullable, readonly, copy) BOOL (^drawingHandler)(NSRect) API_AVAILABLE(macos(10.8));`
- `@property (nullable, readonly) SEL drawSelector;`
- `@property (nullable, readonly, weak) id delegate;`

## class NSCustomTouchBarItem

```objc
@interface NSCustomTouchBarItem : NSTouchBarItem
```
- Inherits from: `NSTouchBarItem`
- Declared in: `NSCustomTouchBarItem.h`

- `@property (readwrite, strong) __kindof NSView *view;`
- `@property (readwrite, strong, nullable) __kindof NSViewController *viewController;`
- `@property (readwrite, copy, null_resettable) NSString *customizationLabel;`

## class NSDataAsset

```objc
@interface NSDataAsset : NSObject<NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSDataAsset.h`

- `- (instancetype)init NS_UNAVAILABLE;`
- `- (nullable instancetype)initWithName:(NSDataAssetName)name;`
- `- (nullable instancetype)initWithName:(NSDataAssetName)name bundle:(NSBundle *)bundle NS_DESIGNATED_INITIALIZER;`
- `@property (readonly, copy) NSDataAssetName name;`
- `@property (readonly, copy) NSData *data;`
- `@property (readonly, copy) NSString *typeIdentifier;`

## class NSDatePicker

```objc
@interface NSDatePicker : NSControl
```
- Inherits from: `NSControl`
- Declared in: `NSDatePicker.h`

- `@property NSDatePickerStyle datePickerStyle;`
- `@property (getter=isBezeled) BOOL bezeled;`
- `@property (getter=isBordered) BOOL bordered;`
- `@property BOOL drawsBackground;`
- `@property (copy) NSColor *backgroundColor;`
- `@property (copy) NSColor *textColor;`
- `@property NSDatePickerMode datePickerMode;`
- `@property NSDatePickerElementFlags datePickerElements;`
- `@property (nullable, copy) NSCalendar *calendar;`
- `@property (nullable, copy) NSLocale *locale;`
- `@property (nullable, copy) NSTimeZone *timeZone;`
- `@property (copy) NSDate *dateValue;`
- `@property NSTimeInterval timeInterval;`
- `@property (nullable, copy) NSDate *minDate;`
- `@property (nullable, copy) NSDate *maxDate;`
- `@property BOOL presentsCalendarOverlay API_AVAILABLE(macos(10.15.4));`
- `@property (nullable, weak) id<NSDatePickerCellDelegate> delegate;`

## class NSDatePickerCell

```objc
@interface NSDatePickerCell : NSActionCell
```
- Inherits from: `NSActionCell`
- Declared in: `NSDatePickerCell.h`

- `- (instancetype)initTextCell:(NSString *)string NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initImageCell:(nullable NSImage *)image NS_UNAVAILABLE;`
- `@property NSDatePickerStyle datePickerStyle;`
- `@property BOOL drawsBackground;`
- `@property (copy) NSColor *backgroundColor;`
- `@property (copy) NSColor *textColor;`
- `@property NSDatePickerMode datePickerMode;`
- `@property NSDatePickerElementFlags datePickerElements;`
- `@property (nullable, copy) NSCalendar *calendar;`
- `@property (nullable, copy) NSLocale *locale;`
- `@property (nullable, copy) NSTimeZone *timeZone;`
- `@property (copy) NSDate *dateValue;`
- `@property NSTimeInterval timeInterval;`
- `@property (nullable, copy) NSDate *minDate;`
- `@property (nullable, copy) NSDate *maxDate;`
- `@property (nullable, weak) id<NSDatePickerCellDelegate> delegate;`

## class NSDictionaryController

```objc
@interface NSDictionaryController : NSArrayController
```
- Inherits from: `NSArrayController`
- Declared in: `NSDictionaryController.h`

- `- (NSDictionaryControllerKeyValuePair *)newObject;`
- `@property (copy) NSString *initialKey;`
- `@property (strong) id initialValue;`
- `@property (copy) NSArray<NSString *> *includedKeys;`
- `@property (copy) NSArray<NSString *> *excludedKeys;`
- `@property (copy) NSDictionary<NSString *, NSString *> *localizedKeyDictionary;`
- `@property (nullable, copy) NSString *localizedKeyTable;`

## class NSDictionaryControllerKeyValuePair

```objc
@interface NSDictionaryControllerKeyValuePair : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSDictionaryController.h`

- `- (instancetype)init NS_UNAVAILABLE;`
- `@property (nullable, copy) NSString *key;`
- `@property (nullable, strong) id value;`
- `@property (nullable, copy) NSString *localizedKey;`
- `@property (readonly, getter=isExplicitlyIncluded) BOOL explicitlyIncluded;`

## class NSDiffableDataSourceSnapshot

```objc
@interface NSDiffableDataSourceSnapshot<SectionIdentifierType,ItemIdentifierType>
```
- Adopts: `SectionIdentifierType,ItemIdentifierType`
- Declared in: `NSDiffableDataSource.h`

- `- (NSInteger)numberOfItemsInSection:(SectionIdentifierType)sectionIdentifier;`
- `- (NSArray<ItemIdentifierType> *)itemIdentifiersInSectionWithIdentifier:(SectionIdentifierType)sectionIdentifier;`
- `- (nullable SectionIdentifierType)sectionIdentifierForSectionContainingItemIdentifier:(ItemIdentifierType)itemIdentifier;`
- `- (NSInteger)indexOfItemIdentifier:(ItemIdentifierType)itemIdentifier;`
- `- (NSInteger)indexOfSectionIdentifier:(SectionIdentifierType)sectionIdentifier;`
- `- (void)appendItemsWithIdentifiers:(NSArray<ItemIdentifierType> *)identifiers;`
- `- (void)appendItemsWithIdentifiers:(NSArray<ItemIdentifierType> *)identifiers intoSectionWithIdentifier:(SectionIdentifierType)sectionIdentifier;`
- `- (void)insertItemsWithIdentifiers:(NSArray<ItemIdentifierType> *)identifiers beforeItemWithIdentifier:(ItemIdentifierType)itemIdentifier;`
- `- (void)insertItemsWithIdentifiers:(NSArray<ItemIdentifierType> *)identifiers afterItemWithIdentifier:(ItemIdentifierType)itemIdentifier;`
- `- (void)deleteItemsWithIdentifiers:(NSArray<ItemIdentifierType> *)identifiers;`
- `- (void)deleteAllItems;`
- `- (void)moveItemWithIdentifier:(ItemIdentifierType)fromIdentifier beforeItemWithIdentifier:(ItemIdentifierType)toIdentifier;`
- `- (void)moveItemWithIdentifier:(ItemIdentifierType)fromIdentifier afterItemWithIdentifier:(ItemIdentifierType)toIdentifier;`
- `- (void)reloadItemsWithIdentifiers:(NSArray<ItemIdentifierType>*)identifiers;`
- `- (void)appendSectionsWithIdentifiers:(NSArray<SectionIdentifierType> *)sectionIdentifiers;`
- `- (void)insertSectionsWithIdentifiers:(NSArray<SectionIdentifierType> *)sectionIdentifiers beforeSectionWithIdentifier:(SectionIdentifierType)toSectionIdentifier;`
- `- (void)insertSectionsWithIdentifiers:(NSArray<SectionIdentifierType> *)sectionIdentifiers afterSectionWithIdentifier:(SectionIdentifierType)toSectionIdentifier;`
- `- (void)deleteSectionsWithIdentifiers:(NSArray<SectionIdentifierType> *)sectionIdentifiers;`
- `- (void)moveSectionWithIdentifier:(SectionIdentifierType)fromSectionIdentifier beforeSectionWithIdentifier:(SectionIdentifierType)toSectionIdentifier;`
- `- (void)moveSectionWithIdentifier:(SectionIdentifierType)fromSectionIdentifier afterSectionWithIdentifier:(SectionIdentifierType)toSectionIdentifier;`
- `- (void)reloadSectionsWithIdentifiers:(NSArray<SectionIdentifierType>*)sectionIdentifiers;`
- `@property(nonatomic,readonly) NSInteger numberOfItems;`
- `@property(nonatomic,readonly) NSInteger numberOfSections;`
- `@property(nonatomic,readonly) NSArray<SectionIdentifierType> *sectionIdentifiers;`
- `@property(nonatomic,readonly) NSArray<ItemIdentifierType> *itemIdentifiers;`

## class NSDockTile

```objc
@interface NSDockTile : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSDockTile.h`

- `- (void)display;`
- `@property (readonly) NSSize size;`
- `@property (nullable, strong) NSView *contentView;`
- `@property BOOL showsApplicationBadge;`
- `@property (nullable, copy) NSString *badgeLabel;`
- `@property (readonly, weak) id owner;`

## class NSDocument

```objc
@interface NSDocument : NSObject<NSEditorRegistration, NSFilePresenter, NSMenuItemValidation, NSUserInterfaceValidations>
```
- Inherits from: `NSObject`
- Adopts: `NSEditorRegistration, NSFilePresenter, NSMenuItemValidation, NSUserInterfaceValidations`
- Declared in: `NSDocument.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithType:(NSString *)typeName error:(NSError **)outError;`
- `+ (BOOL)canConcurrentlyReadDocumentsOfType:(NSString *)typeName API_AVAILABLE(macos(10.6));`
- `- (nullable instancetype)initWithContentsOfURL:(NSURL *)url ofType:(NSString *)typeName error:(NSError **)outError;`
- `- (nullable instancetype)initForURL:(nullable NSURL *)urlOrNil withContentsOfURL:(NSURL *)contentsURL ofType:(NSString *)typeName error:(NSError **)outError;`
- `- (void)performActivityWithSynchronousWaiting:(BOOL)waitSynchronously usingBlock:(void (^)(void (^activityCompletionHandler)(void)))block API_AVAILABLE(macos(10.7));`
- `- (void)continueActivityUsingBlock:(void (NS_NOESCAPE ^)(void))block API_AVAILABLE(macos(10.7));`
- `- (void)continueAsynchronousWorkOnMainThreadUsingBlock:(void (^)(void))block NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `- (void)performSynchronousFileAccessUsingBlock:(void (NS_NOESCAPE ^)(void))block NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `- (void)performAsynchronousFileAccessUsingBlock:(void (^)(void (^fileAccessCompletionHandler)(void)))block NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `- (IBAction)revertDocumentToSaved:(nullable id)sender;`
- `- (BOOL)revertToContentsOfURL:(NSURL *)url ofType:(NSString *)typeName error:(NSError **)outError;`
- `- (BOOL)readFromURL:(NSURL *)url ofType:(NSString *)typeName error:(NSError **)outError NS_SWIFT_NONISOLATED;`
- `- (BOOL)readFromFileWrapper:(NSFileWrapper *)fileWrapper ofType:(NSString *)typeName error:(NSError **)outError NS_SWIFT_NONISOLATED;`
- `- (BOOL)readFromData:(NSData *)data ofType:(NSString *)typeName error:(NSError **)outError NS_SWIFT_NONISOLATED;`
- `- (BOOL)writeToURL:(NSURL *)url ofType:(NSString *)typeName error:(NSError **)outError NS_SWIFT_NONISOLATED;`
- `- (nullable NSFileWrapper *)fileWrapperOfType:(NSString *)typeName error:(NSError **)outError;`
- `- (nullable NSData *)dataOfType:(NSString *)typeName error:(NSError **)outError;`
- `- (void)unblockUserInteraction NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `- (BOOL)writeSafelyToURL:(NSURL *)url ofType:(NSString *)typeName forSaveOperation:(NSSaveOperationType)saveOperation error:(NSError **)outError NS_SWIFT_NONISOLATED;`
- `- (BOOL)writeToURL:(NSURL *)url ofType:(NSString *)typeName forSaveOperation:(NSSaveOperationType)saveOperation originalContentsURL:(nullable NSURL *)absoluteOriginalContentsURL error:(NSError **)outError NS_SWIFT_NONISOLATED;`
- `- (nullable NSDictionary<NSString *, id> *)fileAttributesToWriteToURL:(NSURL *)url ofType:(NSString *)typeName forSaveOperation:(NSSaveOperationType)saveOperation originalContentsURL:(nullable NSURL *)absoluteOriginalContentsURL error:(NSError **)outError NS_SWIFT_NONISOLATED;`
- `- (IBAction)saveDocument:(nullable id)sender;`
- `- (IBAction)saveDocumentAs:(nullable id)sender;`
- `- (IBAction)saveDocumentTo:(nullable id)sender;`
- `- (void)saveDocumentWithDelegate:(nullable id)delegate didSaveSelector:(nullable SEL)didSaveSelector contextInfo:(nullable void *)contextInfo;`
- `- (void)runModalSavePanelForSaveOperation:(NSSaveOperationType)saveOperation delegate:(nullable id)delegate didSaveSelector:(nullable SEL)didSaveSelector contextInfo:(nullable void *)contextInfo;`
- `- (BOOL)prepareSavePanel:(NSSavePanel *)savePanel;`
- `- (void)saveToURL:(NSURL *)url ofType:(NSString *)typeName forSaveOperation:(NSSaveOperationType)saveOperation delegate:(nullable id)delegate didSaveSelector:(nullable SEL)didSaveSelector contextInfo:(nullable void *)contextInfo;`
- `- (void)saveToURL:(NSURL *)url ofType:(NSString *)typeName forSaveOperation:(NSSaveOperationType)saveOperation completionHandler:(void (^)(NSError * _Nullable errorOrNil))completionHandler API_AVAILABLE(macos(10.7));`
- `- (BOOL)canAsynchronouslyWriteToURL:(NSURL *)url ofType:(NSString *)typeName forSaveOperation:(NSSaveOperationType)saveOperation API_AVAILABLE(macos(10.7));`
- `- (BOOL)checkAutosavingSafetyAndReturnError:(NSError **)outError API_AVAILABLE(macos(10.7));`
- `- (void)scheduleAutosaving API_AVAILABLE(macos(10.7));`
- `- (void)autosaveDocumentWithDelegate:(nullable id)delegate didAutosaveSelector:(nullable SEL)didAutosaveSelector contextInfo:(nullable void *)contextInfo;`
- `- (void)autosaveWithImplicitCancellability:(BOOL)autosavingIsImplicitlyCancellable completionHandler:(void (^)(NSError * _Nullable errorOrNil))completionHandler API_AVAILABLE(macos(10.7));`
- `- (IBAction)browseDocumentVersions:(nullable id)sender API_AVAILABLE(macos(10.8));`
- `- (void)stopBrowsingVersionsWithCompletionHandler:(void (^ _Nullable)(void))completionHandler API_AVAILABLE(macos(10.12));`
- `- (void)canCloseDocumentWithDelegate:(id)delegate shouldCloseSelector:(nullable SEL)shouldCloseSelector contextInfo:(nullable void *)contextInfo;`
- `- (void)close;`
- `- (IBAction)duplicateDocument:(nullable id)sender API_AVAILABLE(macos(10.7));`
- `- (void)duplicateDocumentWithDelegate:(nullable id)delegate didDuplicateSelector:(nullable SEL)didDuplicateSelector contextInfo:(nullable void *)contextInfo API_AVAILABLE(macos(10.7));`
- `- (nullable __kindof NSDocument *)duplicateAndReturnError:(NSError **)outError API_AVAILABLE(macos(10.7));`
- `- (IBAction)renameDocument:(nullable id)sender API_AVAILABLE(macos(10.8));`
- `- (IBAction)moveDocumentToUbiquityContainer:(nullable id)sender API_AVAILABLE(macos(10.8));`
- `- (IBAction)moveDocument:(nullable id)sender API_AVAILABLE(macos(10.8));`
- `- (void)moveDocumentWithCompletionHandler:(void (^ _Nullable)(BOOL didMove))completionHandler API_AVAILABLE(macos(10.8));`
- `- (void)moveToURL:(NSURL *)url completionHandler:(void (^ _Nullable)(NSError * _Nullable))completionHandler API_AVAILABLE(macos(10.8));`
- `- (IBAction)lockDocument:(nullable id)sender API_AVAILABLE(macos(10.8));`
- `- (IBAction)unlockDocument:(nullable id)sender API_AVAILABLE(macos(10.8));`
- `- (void)lockDocumentWithCompletionHandler:(void (^ _Nullable)(BOOL didLock))completionHandler API_AVAILABLE(macos(10.8));`
- `- (void)lockWithCompletionHandler:(void (^ _Nullable)(NSError * _Nullable))completionHandler API_AVAILABLE(macos(10.8));`
- `- (void)unlockDocumentWithCompletionHandler:(void (^ _Nullable)(BOOL didUnlock))completionHandler API_AVAILABLE(macos(10.8));`
- `- (void)unlockWithCompletionHandler:(void (^ _Nullable)(NSError * _Nullable))completionHandler API_AVAILABLE(macos(10.8));`
- `- (IBAction)runPageLayout:(nullable id)sender;`
- `- (void)runModalPageLayoutWithPrintInfo:(NSPrintInfo *)printInfo delegate:(nullable id)delegate didRunSelector:(nullable SEL)didRunSelector contextInfo:(nullable void *)contextInfo;`
- `- (BOOL)preparePageLayout:(NSPageLayout *)pageLayout;`
- `- (BOOL)shouldChangePrintInfo:(NSPrintInfo *)newPrintInfo;`
- `- (IBAction)printDocument:(nullable id)sender;`
- `- (void)printDocumentWithSettings:(NSDictionary<NSPrintInfoAttributeKey, id> *)printSettings showPrintPanel:(BOOL)showPrintPanel delegate:(nullable id)delegate didPrintSelector:(nullable SEL)didPrintSelector contextInfo:(nullable void *)contextInfo;`
- `- (nullable NSPrintOperation *)printOperationWithSettings:(NSDictionary<NSPrintInfoAttributeKey, id> *)printSettings error:(NSError **)outError;`
- `- (void)runModalPrintOperation:(NSPrintOperation *)printOperation delegate:(nullable id)delegate didRunSelector:(nullable SEL)didRunSelector contextInfo:(nullable void *)contextInfo;`
- `- (IBAction)saveDocumentToPDF:(nullable id)sender API_AVAILABLE(macos(10.9));`
- `- (void)shareDocumentWithSharingService:(NSSharingService *)sharingService completionHandler:(void (^ _Nullable)(BOOL success))completionHandler API_AVAILABLE(macos(10.13));`
- `- (void)prepareSharingServicePicker:(NSSharingServicePicker *)sharingServicePicker API_AVAILABLE(macos(10.13));`
- `- (void)updateChangeCount:(NSDocumentChangeType)change;`
- `- (id)changeCountTokenForSaveOperation:(NSSaveOperationType)saveOperation API_AVAILABLE(macos(10.7));`
- `- (void)updateChangeCountWithToken:(id)changeCountToken forSaveOperation:(NSSaveOperationType)saveOperation API_AVAILABLE(macos(10.7));`
- `- (void)presentError:(NSError *)error modalForWindow:(NSWindow *)window delegate:(nullable id)delegate didPresentSelector:(nullable SEL)didPresentSelector contextInfo:(nullable void *)contextInfo;`
- `- (BOOL)presentError:(NSError *)error;`
- `- (NSError *)willPresentError:(NSError *)error;`
- `- (void)willNotPresentError:(NSError *)error API_AVAILABLE(macos(10.7));`
- `- (void)makeWindowControllers;`
- `- (void)windowControllerWillLoadNib:(NSWindowController *)windowController;`
- `- (void)windowControllerDidLoadNib:(NSWindowController *)windowController;`
- `- (void)setWindow:(nullable NSWindow *)window;`
- `- (void)addWindowController:(NSWindowController *)windowController;`
- `- (void)removeWindowController:(NSWindowController *)windowController;`
- `- (void)showWindows;`
- `- (void)shouldCloseWindowController:(NSWindowController *)windowController delegate:(nullable id)delegate shouldCloseSelector:(nullable SEL)shouldCloseSelector contextInfo:(nullable void *)contextInfo;`
- `- (void)setDisplayName:(nullable NSString *)displayNameOrNil API_AVAILABLE(macos(10.7));`
- `- (NSString *)defaultDraftName API_AVAILABLE(macos(10.8));`
- `+ (BOOL)isNativeType:(NSString *)type;`
- `- (NSArray<NSString *> *)writableTypesForSaveOperation:(NSSaveOperationType)saveOperation NS_SWIFT_NONISOLATED;`
- `- (nullable NSString *)fileNameExtensionForType:(NSString *)typeName saveOperation:(NSSaveOperationType)saveOperation NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.5));`
- `- (BOOL)validateUserInterfaceItem:(id <NSValidatedUserInterfaceItem>)item;`
- `- (void)relinquishPresentedItemToReader:(void (NS_SWIFT_SENDABLE ^)(void (NS_SWIFT_SENDABLE ^ _Nullable reacquirer)(void)))reader NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `- (void)relinquishPresentedItemToWriter:(void (NS_SWIFT_SENDABLE ^)(void (NS_SWIFT_SENDABLE ^ _Nullable reacquirer)(void)))writer NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `- (void)savePresentedItemChangesWithCompletionHandler:(void (NS_SWIFT_SENDABLE ^)(NSError * _Nullable errorOrNil))completionHandler NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `- (void)accommodatePresentedItemDeletionWithCompletionHandler:(void (NS_SWIFT_SENDABLE ^)(NSError * _Nullable errorOrNil))completionHandler NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `- (void)presentedItemDidMoveToURL:(NSURL *)newURL NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `- (void)presentedItemDidChange NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `- (void)presentedItemDidChangeUbiquityAttributes:(NSSet<NSURLResourceKey> *)attributes NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.13));`
- `- (void)presentedItemDidGainVersion:(NSFileVersion *)version NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `- (void)presentedItemDidLoseVersion:(NSFileVersion *)version NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `- (void)presentedItemDidResolveConflictVersion:(NSFileVersion *)version NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `@property (nullable, copy) NSString *fileType NS_SWIFT_NONISOLATED;`
- `@property (nullable, copy) NSURL *fileURL NS_SWIFT_NONISOLATED;`
- `@property (nullable, copy) NSDate *fileModificationDate NS_SWIFT_NONISOLATED;`
- `@property (getter=isDraft) BOOL draft NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.8));`
- `@property (getter=isEntireFileLoaded, readonly) BOOL entireFileLoaded NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `@property (readonly) BOOL autosavingIsImplicitlyCancellable API_AVAILABLE(macos(10.7));`
- `@property (readonly) BOOL keepBackupFile NS_SWIFT_NONISOLATED;`
- `@property (nullable, readonly, copy) NSURL *backupFileURL NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.8));`
- `@property (readonly) BOOL savePanelShowsFileFormatsControl API_AVAILABLE(macos(15.0));`
- `@property (readonly) BOOL fileNameExtensionWasHiddenInLastRunSavePanel NS_SWIFT_NONISOLATED;`
- `@property (nullable, readonly, copy) NSString *fileTypeFromLastRunSavePanel NS_SWIFT_NONISOLATED;`
- `@property (readonly) BOOL hasUnautosavedChanges;`
- `@property(class, readonly) BOOL autosavesInPlace NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `@property(class, readonly) BOOL preservesVersions API_AVAILABLE(macos(10.7));`
- `@property (getter=isBrowsingVersions, readonly) BOOL browsingVersions API_AVAILABLE(macos(10.12));`
- `@property(class, readonly) BOOL autosavesDrafts API_AVAILABLE(macos(10.8));`
- `@property (nullable, readonly, copy) NSString *autosavingFileType NS_SWIFT_NONISOLATED;`
- `@property (nullable, copy) NSURL *autosavedContentsFileURL NS_SWIFT_NONISOLATED;`
- `@property (getter=isLocked, readonly) BOOL locked API_AVAILABLE(macos(10.8));`
- `@property (copy) NSPrintInfo *printInfo;`
- `@property (readonly, strong) NSPrintOperation *PDFPrintOperation API_AVAILABLE(macos(10.9));`
- `@property (readonly) BOOL allowsDocumentSharing API_AVAILABLE(macos(10.13));`
- `@property (nullable, copy) NSArray<id<NSPreviewRepresentableActivityItem>> *previewRepresentableActivityItems API_AVAILABLE(macos(13.2)) API_UNAVAILABLE(ios);`
- `@property (getter=isDocumentEdited, readonly) BOOL documentEdited;`
- `@property (getter=isInViewingMode, readonly) BOOL inViewingMode API_AVAILABLE(macos(10.7));`
- `@property (nullable, strong) NSUndoManager *undoManager;`
- `@property BOOL hasUndoManager;`
- `@property (nullable, readonly, copy) NSNibName windowNibName;`
- `@property (readonly, copy) NSArray<__kindof NSWindowController *> *windowControllers;`
- `@property (copy, null_resettable) NSString *displayName;`
- `@property (nullable, readonly, strong) NSWindow *windowForSheet;`
- `@property (class, readonly, copy) NSArray<NSString *> *readableTypes;`
- `@property (class, readonly, copy) NSArray<NSString *> *writableTypes;`
- `@property (class, readonly) BOOL usesUbiquitousStorage API_AVAILABLE(macos(10.8));`
- `@property (nullable, readonly, copy) NSURL *presentedItemURL NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`
- `@property (readonly, strong) NSSet<NSURLResourceKey> *observedPresentedItemUbiquityAttributes NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.13));`

## class NSDocumentController

```objc
@interface NSDocumentController : NSObject<NSCoding, NSMenuItemValidation, NSUserInterfaceValidations>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding, NSMenuItemValidation, NSUserInterfaceValidations`
- Declared in: `NSDocumentController.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (nullable __kindof NSDocument *)documentForURL:(NSURL *)url;`
- `- (nullable __kindof NSDocument *)documentForWindow:(NSWindow *)window;`
- `- (void)addDocument:(NSDocument *)document;`
- `- (void)removeDocument:(NSDocument *)document;`
- `- (IBAction)newDocument:(nullable id)sender;`
- `- (nullable __kindof NSDocument *)openUntitledDocumentAndDisplay:(BOOL)displayDocument error:(NSError **)outError;`
- `- (nullable __kindof NSDocument *)makeUntitledDocumentOfType:(NSString *)typeName error:(NSError **)outError;`
- `- (IBAction)openDocument:(nullable id)sender;`
- `- (nullable NSArray<NSURL *> *)URLsFromRunningOpenPanel;`
- `- (NSInteger)runModalOpenPanel:(NSOpenPanel *)openPanel forTypes:(nullable NSArray<NSString *> *)types;`
- `- (void)beginOpenPanelWithCompletionHandler:(void (^)(NSArray<NSURL *> * _Nullable))completionHandler API_AVAILABLE(macos(10.8));`
- `- (void)beginOpenPanel:(NSOpenPanel *)openPanel forTypes:(nullable NSArray<NSString *> *)inTypes completionHandler:(void (^)(NSInteger result))completionHandler API_AVAILABLE(macos(10.8));`
- `- (void)openDocumentWithContentsOfURL:(NSURL *)url display:(BOOL)displayDocument completionHandler:(void (^)(NSDocument * _Nullable document, BOOL documentWasAlreadyOpen, NSError * _Nullable error))completionHandler API_AVAILABLE(macos(10.7));`
- `- (nullable __kindof NSDocument *)makeDocumentWithContentsOfURL:(NSURL *)url ofType:(NSString *)typeName error:(NSError **)outError;`
- `- (void)reopenDocumentForURL:(nullable NSURL *)urlOrNil withContentsOfURL:(NSURL *)contentsURL display:(BOOL)displayDocument completionHandler:(void (^)(NSDocument * _Nullable document, BOOL documentWasAlreadyOpen, NSError * _Nullable error))completionHandler API_AVAILABLE(macos(10.7));`
- `- (nullable __kindof NSDocument *)makeDocumentForURL:(nullable NSURL *)urlOrNil withContentsOfURL:(NSURL *)contentsURL ofType:(NSString *)typeName error:(NSError **)outError;`
- `- (IBAction)saveAllDocuments:(nullable id)sender;`
- `- (void)reviewUnsavedDocumentsWithAlertTitle:(nullable NSString *)title cancellable:(BOOL)cancellable delegate:(nullable id)delegate didReviewAllSelector:(nullable SEL)didReviewAllSelector contextInfo:(nullable void *)contextInfo;`
- `- (void)closeAllDocumentsWithDelegate:(nullable id)delegate didCloseAllSelector:(nullable SEL)didCloseAllSelector contextInfo:(nullable void *)contextInfo;`
- `- (nullable __kindof NSDocument *)duplicateDocumentWithContentsOfURL:(NSURL *)url copying:(BOOL)duplicateByCopying displayName:(nullable NSString *)displayNameOrNil error:(NSError **)outError API_AVAILABLE(macos(10.7));`
- `- (NSMenuItem *)standardShareMenuItem API_AVAILABLE(macos(10.13));`
- `- (void)presentError:(NSError *)error modalForWindow:(NSWindow *)window delegate:(nullable id)delegate didPresentSelector:(nullable SEL)didPresentSelector contextInfo:(nullable void *)contextInfo;`
- `- (BOOL)presentError:(NSError *)error;`
- `- (NSError *)willPresentError:(NSError *)error;`
- `- (IBAction)clearRecentDocuments:(nullable id)sender;`
- `- (void)noteNewRecentDocument:(NSDocument *)document;`
- `- (void)noteNewRecentDocumentURL:(NSURL *)url;`
- `- (nullable NSString *)typeForContentsOfURL:(NSURL *)url error:(NSError **)outError;`
- `- (nullable Class)documentClassForType:(NSString *)typeName;`
- `- (nullable NSString *)displayNameForType:(NSString *)typeName;`
- `- (BOOL)validateUserInterfaceItem:(id <NSValidatedUserInterfaceItem>)item;`
- `@property (class, readonly, strong) __kindof NSDocumentController *sharedDocumentController;`
- `@property (readonly, copy) NSArray<__kindof NSDocument *> *documents;`
- `@property (nullable, readonly, strong) __kindof NSDocument *currentDocument;`
- `@property (nullable, readonly, copy) NSString *currentDirectory;`
- `@property NSTimeInterval autosavingDelay;`
- `@property (readonly) BOOL hasEditedDocuments;`
- `@property (readonly) BOOL allowsAutomaticShareMenu API_AVAILABLE(macos(10.13));`
- `@property (readonly) NSUInteger maximumRecentDocumentCount;`
- `@property (readonly, copy) NSArray<NSURL *> *recentDocumentURLs;`
- `@property (nullable, readonly) NSString *defaultType;`
- `@property (readonly, copy) NSArray<NSString *> *documentClassNames;`

## class NSDraggingImageComponent

```objc
@interface NSDraggingImageComponent : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSDraggingItem.h`

- `+ (NSDraggingImageComponent *)draggingImageComponentWithKey:(NSDraggingImageComponentKey)key;`
- `- (instancetype)initWithKey:(NSDraggingImageComponentKey)key NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `@property (copy) NSDraggingImageComponentKey key;`
- `@property (nullable, strong) id contents;`
- `@property NSRect frame;`

## class NSDraggingItem

```objc
@interface NSDraggingItem : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSDraggingItem.h`

- `- (instancetype)initWithPasteboardWriter:(id <NSPasteboardWriting>)pasteboardWriter NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `- (void)setDraggingFrame:(NSRect)frame contents:(nullable id)contents;`
- `@property (readonly, strong) id item;`
- `@property NSRect draggingFrame;`
- `@property (nullable, copy) NSArray<NSDraggingImageComponent *> * _Nonnull (^imageComponentsProvider)(void);`
- `@property (nullable, readonly, copy) NSArray<NSDraggingImageComponent *> *imageComponents;`

## class NSDraggingSession

```objc
@interface NSDraggingSession : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSDraggingSession.h`

- `- (void)enumerateDraggingItemsWithOptions:(NSDraggingItemEnumerationOptions)enumOpts forView:(nullable NSView *)view classes:(NSArray<Class> *)classArray searchOptions:(NSDictionary<NSPasteboardReadingOptionKey, id> *)searchOptions usingBlock:(void (NS_NOESCAPE ^)(NSDraggingItem *draggingItem, NSInteger idx, BOOL *stop))block;`
- `@property NSDraggingFormation draggingFormation;`
- `@property BOOL animatesToStartingPositionsOnCancelOrFail;`
- `@property NSInteger draggingLeaderIndex;`
- `@property(readonly) NSPasteboard *draggingPasteboard;`
- `@property(readonly) NSInteger draggingSequenceNumber;`
- `@property(readonly) NSPoint draggingLocation;`

## class NSDrawer

```objc
@interface NSDrawer : NSResponder <NSAccessibilityElement, NSAccessibility>
```
- Inherits from: `NSResponder`
- Adopts: `NSAccessibilityElement, NSAccessibility`
- Declared in: `NSDrawer.h`

- `- (instancetype)initWithContentSize:(NSSize)contentSize preferredEdge:(NSRectEdge)edge;`
- `- (void)open;`
- `- (void)openOnEdge:(NSRectEdge)edge;`
- `- (void)close;`
- `- (void)open:(nullable id)sender;`
- `- (void)close:(nullable id)sender;`
- `- (void)toggle:(nullable id)sender;`
- `@property (nullable, assign) NSWindow *parentWindow;`
- `@property (nullable, strong) NSView *contentView;`
- `@property NSRectEdge preferredEdge;`
- `@property (nullable, assign) id<NSDrawerDelegate> delegate;`
- `@property (readonly) NSInteger state;`
- `@property (readonly) NSRectEdge edge;`
- `@property NSSize contentSize;`
- `@property NSSize minContentSize;`
- `@property NSSize maxContentSize;`
- `@property CGFloat leadingOffset;`
- `@property CGFloat trailingOffset;`

## class NSEPSImageRep

```objc
@interface NSEPSImageRep : NSImageRep
```
- Inherits from: `NSImageRep`
- Declared in: `NSEPSImageRep.h`

- `+ (nullable instancetype)imageRepWithData:(NSData *)epsData;`
- `- (nullable instancetype)initWithData:(NSData *)epsData;`
- `- (void)prepareGState API_DEPRECATED("", macos(10.0, 10.10));`
- `@property (readonly) NSRect boundingBox;`
- `@property (readonly, copy) NSData *EPSRepresentation;`

## class NSEvent

```objc
@interface NSEvent : NSObject <NSCopying, NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSCoding`
- Declared in: `NSEvent.h`

- `- (nullable NSString *)charactersByApplyingModifiers:(NSEventModifierFlags)modifiers API_AVAILABLE(macos(10.15));`
- `+ (nullable NSEvent *)eventWithEventRef:(const void * )eventRef API_AVAILABLE(macos(10.5));`
- `+ (nullable NSEvent *)eventWithCGEvent:(CGEventRef)cgEvent API_AVAILABLE(macos(10.5));`
- `- (NSSet<NSTouch *> *)touchesMatchingPhase:(NSTouchPhase)phase inView:(nullable NSView *)view API_AVAILABLE(macos(10.6));`
- `- (NSSet <NSTouch *> *)allTouches API_AVAILABLE(macos(10.12));`
- `- (NSSet <NSTouch *> *)touchesForView:(NSView *)view API_AVAILABLE(macos(10.12));`
- `- (NSArray <NSTouch *> *)coalescedTouchesForTouch:(NSTouch *)touch API_AVAILABLE(macos(10.12.2));`
- `- (void)trackSwipeEventWithOptions:(NSEventSwipeTrackingOptions)options dampenAmountThresholdMin:(CGFloat)minDampenThreshold max:(CGFloat)maxDampenThreshold usingHandler:(void (^)(CGFloat gestureAmount, NSEventPhase phase, BOOL isComplete, BOOL *stop))trackingHandler API_AVAILABLE(macos(10.7));`
- `+ (void)startPeriodicEventsAfterDelay:(NSTimeInterval)delay withPeriod:(NSTimeInterval)period;`
- `+ (void)stopPeriodicEvents;`
- `+ (nullable NSEvent *)mouseEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSEventModifierFlags)flags timestamp:(NSTimeInterval)time windowNumber:(NSInteger)wNum context:(nullable NSGraphicsContext* __unused)unusedPassNil eventNumber:(NSInteger)eNum clickCount:(NSInteger)cNum pressure:(float)pressure;`
- `+ (nullable NSEvent *)keyEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSEventModifierFlags)flags timestamp:(NSTimeInterval)time windowNumber:(NSInteger)wNum context:(nullable NSGraphicsContext* __unused)unusedPassNil characters:(NSString *)keys charactersIgnoringModifiers:(NSString *)ukeys isARepeat:(BOOL)flag keyCode:(unsigned short)code;`
- `+ (nullable NSEvent *)enterExitEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSEventModifierFlags)flags timestamp:(NSTimeInterval)time windowNumber:(NSInteger)wNum context:(nullable NSGraphicsContext* __unused)unusedPassNil eventNumber:(NSInteger)eNum trackingNumber:(NSInteger)tNum userData:(nullable void *)data;`
- `+ (nullable NSEvent *)otherEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSEventModifierFlags)flags timestamp:(NSTimeInterval)time windowNumber:(NSInteger)wNum context:(nullable NSGraphicsContext* __unused)unusedPassNil subtype:(short)subtype data1:(NSInteger)d1 data2:(NSInteger)d2;`
- `+ (nullable id)addGlobalMonitorForEventsMatchingMask:(NSEventMask)mask handler:(void (^)(NSEvent *event))block API_AVAILABLE(macos(10.6));`
- `+ (nullable id)addLocalMonitorForEventsMatchingMask:(NSEventMask)mask handler:(NSEvent* _Nullable (^)(NSEvent *event))block API_AVAILABLE(macos(10.6));`
- `+ (void)removeMonitor:(id)eventMonitor API_AVAILABLE(macos(10.6));`
- `@property (readonly) NSEventType type;`
- `@property (readonly) NSEventModifierFlags modifierFlags;`
- `@property (readonly) NSTimeInterval timestamp;`
- `@property (readonly, nullable, weak) NSWindow *window;`
- `@property (readonly) NSInteger windowNumber;`
- `@property (nullable, readonly, strong) NSGraphicsContext *context API_DEPRECATED("This method always returns nil. If you need access to the current drawing context, use [NSGraphicsContext currentContext] inside of a draw operation.", macos(10.0,10.12));`
- `@property (readonly) NSInteger clickCount;`
- `@property (readonly) NSInteger buttonNumber;`
- `@property (readonly) NSInteger eventNumber;`
- `@property (readonly) float pressure;`
- `@property (readonly) NSPoint locationInWindow;`
- `@property (readonly) CGFloat deltaX;`
- `@property (readonly) CGFloat deltaY;`
- `@property (readonly) CGFloat deltaZ;`
- `@property (readonly) BOOL hasPreciseScrollingDeltas API_AVAILABLE(macos(10.7));`
- `@property (readonly) CGFloat scrollingDeltaX API_AVAILABLE(macos(10.7));`
- `@property (readonly) CGFloat scrollingDeltaY API_AVAILABLE(macos(10.7));`
- `@property (readonly) NSEventPhase momentumPhase API_AVAILABLE(macos(10.7));`
- `@property (getter=isDirectionInvertedFromDevice, readonly) BOOL directionInvertedFromDevice API_AVAILABLE(macos(10.7));`
- `@property (nullable, readonly, copy) NSString *characters;`
- `@property (nullable, readonly, copy) NSString *charactersIgnoringModifiers;`
- `@property (getter=isARepeat, readonly) BOOL ARepeat;`
- `@property (readonly) unsigned short keyCode;`
- `@property (readonly) NSInteger trackingNumber;`
- `@property (nullable, readonly) void *userData NS_RETURNS_INNER_POINTER;`
- `@property (nullable, readonly, strong) NSTrackingArea *trackingArea API_AVAILABLE(macos(10.5));`
- `@property (readonly) NSEventSubtype subtype;`
- `@property (readonly) NSInteger data1;`
- `@property (readonly) NSInteger data2;`
- `@property (nullable, readonly) const void * eventRef NS_RETURNS_INNER_POINTER API_AVAILABLE(macos(10.5));`
- `@property (nullable, readonly) CGEventRef CGEvent API_AVAILABLE(macos(10.5));`
- `@property (class, getter=isMouseCoalescingEnabled) BOOL mouseCoalescingEnabled API_AVAILABLE(macos(10.5));`
- `@property (readonly) CGFloat magnification API_AVAILABLE(macos(10.5));`
- `@property (readonly) NSUInteger deviceID;`
- `@property (readonly) float rotation;`
- `@property (readonly) NSInteger absoluteX;`
- `@property (readonly) NSInteger absoluteY;`
- `@property (readonly) NSInteger absoluteZ;`
- `@property (readonly) NSEventButtonMask buttonMask;`
- `@property (readonly) NSPoint tilt;`
- `@property (readonly) float tangentialPressure;`
- `@property (readonly, strong) id vendorDefined;`
- `@property (readonly) NSUInteger vendorID;`
- `@property (readonly) NSUInteger tabletID;`
- `@property (readonly) NSUInteger pointingDeviceID;`
- `@property (readonly) NSUInteger systemTabletID;`
- `@property (readonly) NSUInteger vendorPointingDeviceType;`
- `@property (readonly) NSUInteger pointingDeviceSerialNumber;`
- `@property (readonly) unsigned long long uniqueID;`
- `@property (readonly) NSUInteger capabilityMask;`
- `@property (readonly) NSPointingDeviceType pointingDeviceType;`
- `@property (getter=isEnteringProximity, readonly) BOOL enteringProximity;`
- `@property (readonly) NSEventPhase phase API_AVAILABLE(macos(10.7));`
- `@property (readonly) NSInteger stage API_AVAILABLE(macos(10.10.3));`
- `@property (readonly) CGFloat stageTransition API_AVAILABLE(macos(10.10.3));`
- `@property (readonly) NSEventMask associatedEventsMask API_AVAILABLE(macos(10.10.3));`
- `@property (readonly) NSPressureBehavior pressureBehavior API_AVAILABLE(macos(10.11));`
- `@property (class, readonly, getter=isSwipeTrackingFromScrollEventsEnabled) BOOL swipeTrackingFromScrollEventsEnabled API_AVAILABLE(macos(10.7));`
- `@property (class, readonly) NSPoint mouseLocation;`
- `@property (class, readonly) NSEventModifierFlags modifierFlags API_AVAILABLE(macos(10.6));`
- `@property (class, readonly) NSUInteger pressedMouseButtons API_AVAILABLE(macos(10.6));`
- `@property (class, readonly) NSTimeInterval doubleClickInterval API_AVAILABLE(macos(10.6));`
- `@property (class, readonly) NSTimeInterval keyRepeatDelay API_AVAILABLE(macos(10.6));`
- `@property (class, readonly) NSTimeInterval keyRepeatInterval API_AVAILABLE(macos(10.6));`

## class NSFilePromiseProvider

```objc
@interface NSFilePromiseProvider : NSObject <NSPasteboardWriting>
```
- Inherits from: `NSObject`
- Adopts: `NSPasteboardWriting`
- Declared in: `NSFilePromiseProvider.h`

- `- (instancetype)initWithFileType:(NSString *)fileType delegate:(id <NSFilePromiseProviderDelegate>)delegate;`
- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `@property(copy) NSString *fileType;`
- `@property(weak, nullable) id <NSFilePromiseProviderDelegate> delegate;`
- `@property(strong, nullable) id userInfo;`

## class NSFilePromiseReceiver

```objc
@interface NSFilePromiseReceiver : NSObject <NSPasteboardReading>
```
- Inherits from: `NSObject`
- Adopts: `NSPasteboardReading`
- Declared in: `NSFilePromiseReceiver.h`

- `- (void)receivePromisedFilesAtDestination:(NSURL *)destinationDir options:(NSDictionary *)options operationQueue:(NSOperationQueue *)operationQueue reader:(void(^)(NSURL *fileURL, NSError * _Nullable errorOrNil))reader;`
- `@property (class, readonly, copy) NSArray<NSString *> *readableDraggedTypes;`
- `@property(copy, readonly) NSArray<NSString*> *fileTypes;`
- `@property(copy, readonly) NSArray<NSString*> *fileNames;`

## class NSFont

```objc
@interface NSFont : NSObject <NSCopying, NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSSecureCoding`
- Declared in: `NSFont.h`

- `+ (nullable NSFont *)fontWithName:(NSString *)fontName size:(CGFloat)fontSize;`
- `+ (nullable NSFont *)fontWithName:(NSString *)fontName matrix:(const CGFloat *)fontMatrix;`
- `+ (nullable NSFont *)fontWithDescriptor:(NSFontDescriptor *)fontDescriptor size:(CGFloat)fontSize;`
- `+ (nullable NSFont *)fontWithDescriptor:(NSFontDescriptor *)fontDescriptor textTransform:(nullable NSAffineTransform *)textTransform;`
- `+ (nullable NSFont *)userFontOfSize:(CGFloat)fontSize;`
- `+ (nullable NSFont *)userFixedPitchFontOfSize:(CGFloat)fontSize;`
- `+ (void)setUserFont:(nullable NSFont *)font;`
- `+ (void)setUserFixedPitchFont:(nullable NSFont *)font;`
- `+ (NSFont *)systemFontOfSize:(CGFloat)fontSize;`
- `+ (NSFont *)boldSystemFontOfSize:(CGFloat)fontSize;`
- `+ (NSFont *)labelFontOfSize:(CGFloat)fontSize;`
- `+ (NSFont *)titleBarFontOfSize:(CGFloat)fontSize;`
- `+ (NSFont *)menuFontOfSize:(CGFloat)fontSize;`
- `+ (NSFont *)menuBarFontOfSize:(CGFloat)fontSize;`
- `+ (NSFont *)messageFontOfSize:(CGFloat)fontSize;`
- `+ (NSFont *)paletteFontOfSize:(CGFloat)fontSize;`
- `+ (NSFont *)toolTipsFontOfSize:(CGFloat)fontSize;`
- `+ (NSFont *)controlContentFontOfSize:(CGFloat)fontSize;`
- `+ (NSFont *)systemFontOfSize:(CGFloat)fontSize weight:(NSFontWeight)weight API_AVAILABLE(macos(10.11));`
- `+ (NSFont *)monospacedDigitSystemFontOfSize:(CGFloat)fontSize weight:(NSFontWeight)weight API_AVAILABLE(macos(10.11));`
- `+ (NSFont *)systemFontOfSize:(CGFloat)fontSize weight:(NSFontWeight)weight width:(NSFontWidth)width API_AVAILABLE(macos(13.0));`
- `+ (NSFont *)monospacedSystemFontOfSize:(CGFloat)fontSize weight:(NSFontWeight)weight API_AVAILABLE(macos(10.15));`
- `- (NSFont *)fontWithSize:(CGFloat)fontSize API_AVAILABLE(macos(10.15));`
- `+ (CGFloat)systemFontSizeForControlSize:(NSControlSize)controlSize;`
- `- (NSRect)boundingRectForCGGlyph:(CGGlyph)glyph API_AVAILABLE(macos(10.13));`
- `- (NSSize)advancementForCGGlyph:(CGGlyph)glyph API_AVAILABLE(macos(10.13));`
- `- (void)getBoundingRects:(NSRectArray)bounds forCGGlyphs:(const CGGlyph *)glyphs count:(NSUInteger)glyphCount API_AVAILABLE(macos(10.13));`
- `- (void)getAdvancements:(NSSizeArray)advancements forCGGlyphs:(const CGGlyph *)glyphs count:(NSUInteger)glyphCount API_AVAILABLE(macos(10.13));`
- `- (void)set;`
- `- (void)setInContext:(NSGraphicsContext *)graphicsContext;`
- `@property (class, readonly) CGFloat systemFontSize;`
- `@property (class, readonly) CGFloat smallSystemFontSize;`
- `@property (class, readonly) CGFloat labelFontSize;`
- `@property (readonly, copy) NSString *fontName;`
- `@property (readonly) CGFloat pointSize;`
- `@property (readonly) const CGFloat *matrix NS_RETURNS_INNER_POINTER;`
- `@property (nullable, readonly, copy) NSString *familyName;`
- `@property (nullable, readonly, copy) NSString *displayName;`
- `@property (readonly, strong) NSFontDescriptor *fontDescriptor;`
- `@property (readonly, copy) NSAffineTransform *textTransform;`
- `@property (readonly) NSUInteger numberOfGlyphs;`
- `@property (readonly) NSStringEncoding mostCompatibleStringEncoding;`
- `@property (readonly, strong) NSCharacterSet *coveredCharacterSet;`
- `@property (readonly) NSRect boundingRectForFont;`
- `@property (readonly) NSSize maximumAdvancement;`
- `@property (readonly) CGFloat ascender;`
- `@property (readonly) CGFloat descender;`
- `@property (readonly) CGFloat leading;`
- `@property (readonly) CGFloat underlinePosition;`
- `@property (readonly) CGFloat underlineThickness;`
- `@property (readonly) CGFloat italicAngle;`
- `@property (readonly) CGFloat capHeight;`
- `@property (readonly) CGFloat xHeight;`
- `@property (getter=isFixedPitch, readonly) BOOL fixedPitch;`
- `@property (readonly, copy) NSFont *verticalFont API_AVAILABLE(macos(10.7));`
- `@property (getter=isVertical, readonly) BOOL vertical API_AVAILABLE(macos(10.7));`

## class NSFontAssetRequest

```objc
@interface NSFontAssetRequest : NSObject <NSProgressReporting>
```
- Inherits from: `NSObject`
- Adopts: `NSProgressReporting`
- Declared in: `NSFontAssetRequest.h`

- `- (instancetype)init NS_UNAVAILABLE;`
- `- (instancetype)initWithFontDescriptors:(NSArray<NSFontDescriptor *> *)fontDescriptors options:(NSFontAssetRequestOptions)options NS_DESIGNATED_INITIALIZER;`
- `- (void)downloadFontAssetsWithCompletionHandler:(BOOL (^)(NSError * _Nullable error))completionHandler;`
- `@property (readonly, copy) NSArray<NSFontDescriptor *> *downloadedFontDescriptors;`
- `@property (readonly, strong) NSProgress *progress;`

## class NSFontCollection

```objc
@interface NSFontCollection : NSObject <NSCopying, NSMutableCopying, NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSMutableCopying, NSCoding`
- Declared in: `NSFontCollection.h`

- `+ (NSFontCollection *)fontCollectionWithDescriptors:(NSArray<NSFontDescriptor *> *)queryDescriptors;`
- `+ (nullable NSFontCollection *)fontCollectionWithLocale:(NSLocale *)locale;`
- `+ (BOOL)showFontCollection:(NSFontCollection *)collection withName:(NSFontCollectionName)name visibility:(NSFontCollectionVisibility)visibility error:(NSError **)error;`
- `+ (BOOL)hideFontCollectionWithName:(NSFontCollectionName)name visibility:(NSFontCollectionVisibility)visibility error:(NSError **)error;`
- `+ (BOOL)renameFontCollectionWithName:(NSFontCollectionName)oldName visibility:(NSFontCollectionVisibility)visibility toName:(NSFontCollectionName)newName error:(NSError **)outError;`
- `+ (nullable NSFontCollection *)fontCollectionWithName:(NSFontCollectionName)name;`
- `+ (nullable NSFontCollection *)fontCollectionWithName:(NSFontCollectionName)name visibility:(NSFontCollectionVisibility)visibility;`
- `- (nullable NSArray<NSFontDescriptor *> *)matchingDescriptorsWithOptions:(nullable NSDictionary<NSFontCollectionMatchingOptionKey, NSNumber *> *)options;`
- `- (nullable NSArray<NSFontDescriptor *> *)matchingDescriptorsForFamily:(NSString *)family;`
- `- (nullable NSArray<NSFontDescriptor *> *)matchingDescriptorsForFamily:(NSString *)family options:(nullable NSDictionary<NSFontCollectionMatchingOptionKey, NSNumber *> *)options;`
- `@property (class, readonly, copy) NSFontCollection *fontCollectionWithAllAvailableDescriptors;`
- `@property (class, readonly, copy) NSArray<NSFontCollectionName> *allFontCollectionNames;`
- `@property (nullable, readonly, copy) NSArray<NSFontDescriptor *> *queryDescriptors;`
- `@property (nullable, readonly, copy) NSArray<NSFontDescriptor *> *exclusionDescriptors;`
- `@property (nullable, readonly, copy) NSArray<NSFontDescriptor *> *matchingDescriptors;`

## class NSFontDescriptor

```objc
@interface NSFontDescriptor: NSObject <NSCopying, NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSSecureCoding`
- Declared in: `NSFontDescriptor.h`

- `- (nullable id)objectForKey:(NSFontDescriptorAttributeName)attribute;`
- `+ (NSFontDescriptor *)fontDescriptorWithFontAttributes:(nullable NSDictionary<NSFontDescriptorAttributeName, id> *)attributes;`
- `+ (NSFontDescriptor *)fontDescriptorWithName:(NSString *)fontName size:(CGFloat)size;`
- `+ (NSFontDescriptor *)fontDescriptorWithName:(NSString *)fontName matrix:(NSAffineTransform *)matrix;`
- `- (instancetype)initWithFontAttributes:(nullable NSDictionary<NSFontDescriptorAttributeName, id> *)attributes;`
- `- (NSArray<NSFontDescriptor *> *)matchingFontDescriptorsWithMandatoryKeys:(nullable NSSet<NSFontDescriptorAttributeName> *)mandatoryKeys;`
- `- (nullable NSFontDescriptor *)matchingFontDescriptorWithMandatoryKeys:(nullable NSSet<NSFontDescriptorAttributeName> *)mandatoryKeys API_AVAILABLE(macos(10.5));`
- `- (NSFontDescriptor *)fontDescriptorByAddingAttributes:(NSDictionary<NSFontDescriptorAttributeName, id> *)attributes;`
- `- (NSFontDescriptor *)fontDescriptorWithSymbolicTraits:(NSFontDescriptorSymbolicTraits)symbolicTraits;`
- `- (NSFontDescriptor *)fontDescriptorWithSize:(CGFloat)newPointSize;`
- `- (NSFontDescriptor *)fontDescriptorWithMatrix:(NSAffineTransform *)matrix;`
- `- (NSFontDescriptor *)fontDescriptorWithFace:(NSString *)newFace;`
- `- (NSFontDescriptor *)fontDescriptorWithFamily:(NSString *)newFamily;`
- `- (nullable instancetype)fontDescriptorWithDesign:(NSFontDescriptorSystemDesign)design API_AVAILABLE(macos(10.15));`
- `@property (nullable, readonly, copy) NSString *postscriptName;`
- `@property (readonly) CGFloat pointSize;`
- `@property (nullable, readonly, copy) NSAffineTransform *matrix;`
- `@property (readonly) NSFontDescriptorSymbolicTraits symbolicTraits;`
- `@property (readonly) BOOL requiresFontAssetRequest API_AVAILABLE(macos(10.13));`
- `@property (readonly, copy) NSDictionary<NSFontDescriptorAttributeName, id> *fontAttributes;`

## class NSFontManager

```objc
@interface NSFontManager : NSObject <NSMenuItemValidation>
```
- Inherits from: `NSObject`
- Adopts: `NSMenuItemValidation`
- Declared in: `NSFontManager.h`

- `+ (void)setFontPanelFactory:(nullable Class)factoryId;`
- `+ (void)setFontManagerFactory:(nullable Class)factoryId;`
- `- (void)setSelectedFont:(NSFont *)fontObj isMultiple:(BOOL)flag;`
- `- (void)setFontMenu:(NSMenu *)newMenu;`
- `- (nullable NSMenu *)fontMenu:(BOOL)create;`
- `- (nullable NSFontPanel *)fontPanel:(BOOL)create;`
- `- (nullable NSFont *)fontWithFamily:(NSString *)family traits:(NSFontTraitMask)traits weight:(NSInteger)weight size:(CGFloat)size;`
- `- (NSFontTraitMask)traitsOfFont:(NSFont *)fontObj;`
- `- (NSInteger)weightOfFont:(NSFont *)fontObj;`
- `- (nullable NSArray<NSArray *> *)availableMembersOfFontFamily:(NSString *)fam;`
- `- (NSFont *)convertFont:(NSFont *)fontObj;`
- `- (NSFont *)convertFont:(NSFont *)fontObj toSize:(CGFloat)size;`
- `- (nullable NSFont *)convertFont:(NSFont *)fontObj toFace:(NSString *)typeface;`
- `- (NSFont *)convertFont:(NSFont *)fontObj toFamily:(NSString *)family;`
- `- (NSFont *)convertFont:(NSFont *)fontObj toHaveTrait:(NSFontTraitMask)trait;`
- `- (NSFont *)convertFont:(NSFont *)fontObj toNotHaveTrait:(NSFontTraitMask)trait;`
- `- (NSFont *)convertWeight:(BOOL)upFlag ofFont:(NSFont *)fontObj;`
- `- (BOOL)sendAction;`
- `- (NSString *) localizedNameForFamily:(NSString *)family face:(nullable NSString *)faceKey;`
- `- (void)setSelectedAttributes:(NSDictionary<NSString *, id> *)attributes isMultiple:(BOOL)flag;`
- `- (NSDictionary<NSString *, id> *)convertAttributes:(NSDictionary<NSString *, id> *)attributes;`
- `- (nullable NSArray *)availableFontNamesMatchingFontDescriptor:(NSFontDescriptor *)descriptor API_DEPRECATED("Use -[NSFontDescriptor matchingFontDescriptorsWithMandatoryKeys:] instead", macos(10.0,10.11));`
- `- (nullable NSArray *)fontDescriptorsInCollection:(NSString *)collectionNames API_DEPRECATED("Use -[NSFontCollection matchingDescriptors] instead", macos(10.0,10.11));`
- `- (BOOL)addCollection:(NSString *)collectionName options:(NSFontCollectionOptions)collectionOptions API_DEPRECATED("Use +[NSFontCollection showFontCollection:withName:visibility:name:] instead", macos(10.0,10.11));`
- `- (BOOL)removeCollection:(NSString *)collectionName API_DEPRECATED("Use +[NSFontCollection hideFontCollectionWithName:visibility:error:] instead", macos(10.0,10.11));`
- `- (void)addFontDescriptors:(NSArray *)descriptors toCollection:(NSString *)collectionName API_DEPRECATED("Use -[NSMutableFontCollection addQueryForDescriptors:] instead", macos(10.0,10.11));`
- `- (void)removeFontDescriptor:(NSFontDescriptor *)descriptor fromCollection:(NSString *)collection API_DEPRECATED("Use -[NSMutableFontCollection removeQueryForDescriptors:] instead", macos(10.0,10.11));`
- `- (NSFontTraitMask)convertFontTraits:(NSFontTraitMask)traits API_AVAILABLE(macos(10.5));`
- `@property (class, readonly, strong) NSFontManager *sharedFontManager;`
- `@property (getter=isMultiple, readonly) BOOL multiple;`
- `@property (nullable, readonly, strong) NSFont *selectedFont;`
- `@property (readonly, copy) NSArray<NSString *> *availableFonts;`
- `@property (readonly, copy) NSArray<NSString *> *availableFontFamilies;`
- `@property (getter=isEnabled) BOOL enabled;`
- `@property SEL action;`
- `@property (nullable, assign) id delegate API_DEPRECATED("NSFontManager doesn't have any delegate method. This property should not be used.", macos(10.0,10.11));`
- `@property (readonly, copy) NSArray *collectionNames API_DEPRECATED("Use +[NSFontCollection allFontCollectionNames] instead", macos(10.0,10.11));`
- `@property (readonly) NSFontAction currentFontAction API_AVAILABLE(macos(10.5));`
- `@property (nullable, weak) id target API_AVAILABLE(macos(10.5));`

## class NSFontPanel

```objc
@interface NSFontPanel : NSPanel
```
- Inherits from: `NSPanel`
- Declared in: `NSFontPanel.h`

- `- (void)setPanelFont:(NSFont *)fontObj isMultiple:(BOOL)flag;`
- `- (NSFont *)panelConvertFont:(NSFont *)fontObj;`
- `- (void) reloadDefaultFontFamilies;`
- `@property (class, readonly, strong) NSFontPanel *sharedFontPanel;`
- `@property (class, readonly) BOOL sharedFontPanelExists;`
- `@property (nullable, strong) NSView *accessoryView;`
- `@property BOOL worksWhenModal;`
- `@property (getter=isEnabled) BOOL enabled;`

## class NSForm

```objc
@interface NSForm : NSMatrix
```
- Inherits from: `NSMatrix`
- Declared in: `NSForm.h`

- `- (NSInteger)indexOfSelectedItem;`
- `- (void)setEntryWidth:(CGFloat)width;`
- `- (void)setInterlineSpacing:(CGFloat)spacing;`
- `- (void)setBordered:(BOOL)flag;`
- `- (void)setBezeled:(BOOL)flag;`
- `- (void)setTitleAlignment:(NSTextAlignment)mode;`
- `- (void)setTextAlignment:(NSTextAlignment)mode;`
- `- (void)setTitleFont:(NSFont *)fontObj;`
- `- (void)setTextFont:(NSFont *)fontObj;`
- `- (null_unspecified id)cellAtIndex:(NSInteger)index;`
- `- (void)drawCellAtIndex:(NSInteger)index;`
- `- (NSFormCell *)addEntry:(NSString *)title;`
- `- (null_unspecified NSFormCell *)insertEntry:(NSString *)title atIndex:(NSInteger)index;`
- `- (void)removeEntryAtIndex:(NSInteger)index;`
- `- (NSInteger)indexOfCellWithTag:(NSInteger)tag;`
- `- (void)selectTextAtIndex:(NSInteger)index;`
- `- (void)setFrameSize:(NSSize)newSize;`
- `- (void)setTitleBaseWritingDirection:(NSWritingDirection)writingDirection;`
- `- (void)setTextBaseWritingDirection:(NSWritingDirection)writingDirection;`
- `- (void)setPreferredTextFieldWidth:(CGFloat)preferredWidth API_AVAILABLE(macos(10.8));`
- `- (CGFloat)preferredTextFieldWidth API_AVAILABLE(macos(10.8));`

## class NSFormCell

```objc
@interface NSFormCell : NSActionCell
```
- Inherits from: `NSActionCell`
- Declared in: `NSFormCell.h`

- `- (instancetype)initTextCell:(nullable NSString *)string NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initImageCell:(nullable NSImage *)image NS_UNAVAILABLE;`
- `- (CGFloat)titleWidth:(NSSize)size;`
- `@property CGFloat titleWidth;`
- `@property (copy) NSString *title;`
- `@property (strong) NSFont *titleFont;`
- `@property (getter=isOpaque, readonly) BOOL opaque;`
- `@property (nullable, copy) NSString *placeholderString;`
- `@property (nullable, copy) NSAttributedString *placeholderAttributedString;`
- `@property NSTextAlignment titleAlignment;`
- `@property NSWritingDirection titleBaseWritingDirection;`
- `@property CGFloat preferredTextFieldWidth API_AVAILABLE(macos(10.8));`

## class NSGestureRecognizer

```objc
@interface NSGestureRecognizer : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSGestureRecognizer.h`

- `- (instancetype)initWithTarget:(nullable id)target action:(nullable SEL)action NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (NSPoint)locationInView:(nullable NSView*)view;`
- `@property (nullable, weak) id target;`
- `@property (nullable) SEL action;`
- `@property (readonly) NSGestureRecognizerState state;`
- `@property (nullable, weak) id <NSGestureRecognizerDelegate> delegate;`
- `@property (getter=isEnabled) BOOL enabled;`
- `@property (nullable, readonly) NSView *view;`
- `@property (strong) NSPressureConfiguration *pressureConfiguration API_AVAILABLE(macos(10.11));`
- `@property BOOL delaysPrimaryMouseButtonEvents;`
- `@property BOOL delaysSecondaryMouseButtonEvents;`
- `@property BOOL delaysOtherMouseButtonEvents;`
- `@property BOOL delaysKeyEvents;`
- `@property BOOL delaysMagnificationEvents;`
- `@property BOOL delaysRotationEvents;`
- `@property (nullable, copy) NSString *name API_AVAILABLE(macos(26.0));`
- `@property (readonly) NSEventModifierFlags modifierFlags API_AVAILABLE(macos(26.0));`

## class NSGlassEffectContainerView

```objc
@interface NSGlassEffectContainerView: NSView
```
- Inherits from: `NSView`
- Declared in: `NSGlassEffectView.h`

- `@property (nullable, strong) __kindof NSView *contentView;`
- `@property CGFloat spacing;`

## class NSGlassEffectView

```objc
@interface NSGlassEffectView: NSView
```
- Inherits from: `NSView`
- Declared in: `NSGlassEffectView.h`

- `@property (nullable, strong) __kindof NSView *contentView;`
- `@property CGFloat cornerRadius;`
- `@property (nullable, copy) NSColor *tintColor;`
- `@property NSGlassEffectViewStyle style;`

## class NSGlyphGenerator

```objc
@interface NSGlyphGenerator : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSGlyphGenerator.h`

- `- (void)generateGlyphsForGlyphStorage:(id <NSGlyphStorage>)glyphStorage desiredNumberOfCharacters:(NSUInteger)nChars glyphIndex:(nullable NSUInteger *)glyphIndex characterIndex:(nullable NSUInteger *)charIndex;`
- `@property (class, readonly, strong) NSGlyphGenerator *sharedGlyphGenerator;`

## class NSGlyphInfo

```objc
@interface NSGlyphInfo : NSObject <NSCopying, NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSSecureCoding`
- Declared in: `NSGlyphInfo.h`

- `+ (nullable NSGlyphInfo *)glyphInfoWithCGGlyph:(CGGlyph)glyph forFont:(NSFont *)font baseString:(NSString *)string API_AVAILABLE(macos(10.13), ios(11.0), watchos(4.0), tvos(11.0));`
- `@property (readonly) CGGlyph glyphID API_AVAILABLE(macos(10.13), ios(11.0), watchos(4.0), tvos(11.0));`
- `@property (readonly, copy) NSString *baseString API_AVAILABLE(macos(10.13), ios(11.0), watchos(4.0), tvos(11.0));`

## class NSGradient

```objc
@interface NSGradient : NSObject <NSCopying, NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSSecureCoding`
- Declared in: `NSGradient.h`

- `- (nullable instancetype)initWithStartingColor:(NSColor *)startingColor endingColor:(NSColor *)endingColor;`
- `- (nullable instancetype)initWithColors:(NSArray<NSColor *> *)colorArray;`
- `- (nullable instancetype)initWithColorsAndLocations:(NSColor *)firstColor, ... NS_REQUIRES_NIL_TERMINATION;`
- `- (nullable instancetype)initWithColors:(NSArray<NSColor *> *)colorArray atLocations:(nullable const CGFloat *)locations colorSpace:(NSColorSpace *)colorSpace NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)drawFromPoint:(NSPoint)startingPoint toPoint:(NSPoint)endingPoint options:(NSGradientDrawingOptions)options;`
- `- (void)drawInRect:(NSRect)rect angle:(CGFloat)angle;`
- `- (void)drawInBezierPath:(NSBezierPath *)path angle:(CGFloat)angle;`
- `- (void)drawFromCenter:(NSPoint)startCenter radius:(CGFloat)startRadius toCenter:(NSPoint)endCenter radius:(CGFloat)endRadius options:(NSGradientDrawingOptions)options;`
- `- (void)drawInRect:(NSRect)rect relativeCenterPosition:(NSPoint)relativeCenterPosition;`
- `- (void)drawInBezierPath:(NSBezierPath *)path relativeCenterPosition:(NSPoint)relativeCenterPosition;`
- `- (void)getColor:(NSColor * _Nonnull * _Nullable)color location:(nullable CGFloat *)location atIndex:(NSInteger)index;`
- `- (NSColor *)interpolatedColorAtLocation:(CGFloat)location;`
- `@property (readonly, strong) NSColorSpace *colorSpace;`
- `@property (readonly) NSInteger numberOfColorStops;`

## class NSGraphicsContext

```objc
@interface NSGraphicsContext : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSGraphicsContext.h`

- `+ (nullable NSGraphicsContext *)graphicsContextWithAttributes:(NSDictionary<NSGraphicsContextAttributeKey, id> *)attributes;`
- `+ (nullable NSGraphicsContext *)graphicsContextWithBitmapImageRep:(NSBitmapImageRep *)bitmapRep;`
- `+ (NSGraphicsContext *)graphicsContextWithCGContext:(CGContextRef)graphicsPort flipped:(BOOL)initialFlippedState API_AVAILABLE(macos(10.10));`
- `+ (BOOL)currentContextDrawingToScreen;`
- `+ (void)saveGraphicsState;`
- `+ (void)restoreGraphicsState;`
- `- (void)saveGraphicsState;`
- `- (void)restoreGraphicsState;`
- `- (void)flushGraphics;`
- `@property (class, nullable, strong) NSGraphicsContext *currentContext;`
- `@property (nullable, readonly, copy) NSDictionary<NSGraphicsContextAttributeKey, id> *attributes;`
- `@property (getter=isDrawingToScreen, readonly) BOOL drawingToScreen;`
- `@property (readonly) CGContextRef CGContext NS_RETURNS_INNER_POINTER API_AVAILABLE(macos(10.10));`
- `@property (getter=isFlipped, readonly) BOOL flipped;`

## class NSGridCell

```objc
@interface NSGridCell : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSGridView.h`

- `@property (strong,nullable) __kindof NSView *contentView;`
- `@property (class, readonly, strong) NSView *emptyContentView;`
- `@property (readonly,weak) NSGridRow *row;`
- `@property (readonly,weak) NSGridColumn *column;`
- `@property NSGridCellPlacement xPlacement;`
- `@property NSGridCellPlacement yPlacement;`
- `@property NSGridRowAlignment rowAlignment;`
- `@property (copy) NSArray<NSLayoutConstraint *> *customPlacementConstraints;`

## class NSGridColumn

```objc
@interface NSGridColumn : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSGridView.h`

- `- (NSGridCell *)cellAtIndex:(NSInteger)index;`
- `- (void)mergeCellsInRange:(NSRange)range;`
- `@property (readonly,weak) NSGridView *gridView;`
- `@property (readonly) NSInteger numberOfCells;`
- `@property NSGridCellPlacement xPlacement;`
- `@property CGFloat width;`
- `@property CGFloat leadingPadding;`
- `@property CGFloat trailingPadding;`
- `@property (getter=isHidden) BOOL hidden;`

## class NSGridRow

```objc
@interface NSGridRow : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSGridView.h`

- `- (NSGridCell *)cellAtIndex:(NSInteger)index;`
- `- (void)mergeCellsInRange:(NSRange)range;`
- `@property (readonly,weak) NSGridView *gridView;`
- `@property (readonly) NSInteger numberOfCells;`
- `@property NSGridCellPlacement yPlacement;`
- `@property NSGridRowAlignment rowAlignment;`
- `@property CGFloat height;`
- `@property CGFloat topPadding;`
- `@property CGFloat bottomPadding;`
- `@property (getter=isHidden) BOOL hidden;`

## class NSGridView

```objc
@interface NSGridView : NSView
```
- Inherits from: `NSView`
- Declared in: `NSGridView.h`

- `- (instancetype)initWithFrame:(NSRect)frameRect NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `+ (instancetype)gridViewWithNumberOfColumns:(NSInteger)columnCount rows:(NSInteger)rowCount;`
- `+ (instancetype)gridViewWithViews:(NSArray<NSArray<NSView *> *> *)rows;`
- `- (NSGridRow *)rowAtIndex:(NSInteger)index;`
- `- (NSInteger)indexOfRow:(NSGridRow *)row;`
- `- (NSGridColumn *)columnAtIndex:(NSInteger)index;`
- `- (NSInteger)indexOfColumn:(NSGridColumn *)column;`
- `- (NSGridCell*)cellAtColumnIndex:(NSInteger)columnIndex rowIndex:(NSInteger)rowIndex;`
- `- (nullable NSGridCell *)cellForView:(NSView*)view;`
- `- (NSGridRow *)addRowWithViews:(NSArray<NSView *> *)views;`
- `- (NSGridRow *)insertRowAtIndex:(NSInteger)index withViews:(NSArray<NSView *> *)views;`
- `- (void)moveRowAtIndex:(NSInteger)fromIndex toIndex:(NSInteger)toIndex;`
- `- (void)removeRowAtIndex:(NSInteger)index;`
- `- (NSGridColumn *)addColumnWithViews:(NSArray<NSView *> *)views;`
- `- (NSGridColumn *)insertColumnAtIndex:(NSInteger)index withViews:(NSArray<NSView *> *)views;`
- `- (void)moveColumnAtIndex:(NSInteger)fromIndex toIndex:(NSInteger)toIndex;`
- `- (void)removeColumnAtIndex:(NSInteger)index;`
- `- (void)mergeCellsInHorizontalRange:(NSRange)hRange verticalRange:(NSRange)vRange;`
- `@property (readonly) NSInteger numberOfRows;`
- `@property (readonly) NSInteger numberOfColumns;`
- `@property NSGridCellPlacement xPlacement;`
- `@property NSGridCellPlacement yPlacement;`
- `@property NSGridRowAlignment rowAlignment;`
- `@property CGFloat rowSpacing;`
- `@property CGFloat columnSpacing;`

## class NSGroupTouchBarItem

```objc
@interface NSGroupTouchBarItem : NSTouchBarItem
```
- Inherits from: `NSTouchBarItem`
- Declared in: `NSGroupTouchBarItem.h`

- `+ (instancetype)groupItemWithIdentifier:(NSTouchBarItemIdentifier)identifier items:(NSArray<NSTouchBarItem *> *)items;`
- `+ (instancetype)groupItemWithIdentifier:(NSTouchBarItemIdentifier)identifier items:(NSArray<NSTouchBarItem *> *)items allowedCompressionOptions:(NSUserInterfaceCompressionOptions *)allowedCompressionOptions API_AVAILABLE(macos(10.13)) API_UNAVAILABLE(ios);`
- `+ (instancetype)alertStyleGroupItemWithIdentifier:(NSTouchBarItemIdentifier)identifier API_AVAILABLE(macos(10.13));`
- `@property (strong) NSTouchBar *groupTouchBar;`
- `@property (readwrite, copy, null_resettable) NSString *customizationLabel;`
- `@property NSUserInterfaceLayoutDirection groupUserInterfaceLayoutDirection API_AVAILABLE(macos(10.13)) API_UNAVAILABLE(ios);`
- `@property BOOL prefersEqualWidths API_AVAILABLE(macos(10.13));`
- `@property CGFloat preferredItemWidth API_AVAILABLE(macos(10.13));`
- `@property (readonly) NSUserInterfaceCompressionOptions *effectiveCompressionOptions API_AVAILABLE(macos(10.13)) API_UNAVAILABLE(ios);`
- `@property (copy) NSArray<NSUserInterfaceCompressionOptions *> *prioritizedCompressionOptions API_AVAILABLE(macos(10.13)) API_UNAVAILABLE(ios);`

## class NSHapticFeedbackManager

```objc
@interface NSHapticFeedbackManager : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSHapticFeedback.h`

- `@property (class, readonly, strong) id<NSHapticFeedbackPerformer> defaultPerformer;`

## class NSHelpManager

```objc
@interface NSHelpManager : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSHelpManager.h`

- `- (void)setContextHelp:(NSAttributedString *)attrString forObject:(id)object;`
- `- (void)removeContextHelpForObject:(id)object;`
- `- (nullable NSAttributedString *)contextHelpForObject:(id)object;`
- `- (BOOL)showContextHelpForObject:(id)object locationHint:(NSPoint)pt;`
- `- (void)openHelpAnchor:(NSHelpAnchorName)anchor inBook:(nullable NSHelpBookName)book;`
- `- (void)findString:(NSString *)query inBook:(nullable NSHelpBookName)book;`
- `- (BOOL)registerBooksInBundle:(NSBundle *)bundle API_AVAILABLE(macos(10.6));`
- `@property (class, readonly, strong) NSHelpManager *sharedHelpManager;`
- `@property (class, getter=isContextHelpModeActive) BOOL contextHelpModeActive;`

## class NSImage

```objc
@interface NSImage : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSImage.h`

- `- (instancetype)init API_UNAVAILABLE(ios);`
- `+ (instancetype)new API_UNAVAILABLE(ios);`
- `+ (instancetype)allocWithZone:(nullable NSZone *)zone API_UNAVAILABLE(ios);`
- `+ (instancetype)alloc API_UNAVAILABLE(ios);`
- `+ (nullable NSImage *)imageNamed:(NSImageName)name;`
- `+ (nullable instancetype)imageWithSystemSymbolName:(NSString *)name accessibilityDescription:(nullable NSString *)description API_AVAILABLE(macos(11.0));`
- `+ (nullable instancetype)imageWithSystemSymbolName:(NSString *)name variableValue:(double)value accessibilityDescription:(nullable NSString *)description API_AVAILABLE(macos(13.0));`
- `+ (nullable instancetype)imageWithSymbolName:(NSString *)name variableValue:(double)value API_AVAILABLE(macos(13.0));`
- `+ (nullable instancetype)imageWithSymbolName:(NSString *)name bundle:(nullable NSBundle *)bundle variableValue:(double)value API_AVAILABLE(macos(13.0));`
- `- (instancetype)initWithSize:(NSSize)size NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithData:(NSData *)data;`
- `- (nullable instancetype)initWithContentsOfFile:(NSString *)fileName;`
- `- (nullable instancetype)initWithContentsOfURL:(NSURL *)url;`
- `- (nullable instancetype)initByReferencingFile:(NSString *)fileName;`
- `- (instancetype)initByReferencingURL:(NSURL *)url;`
- `- (nullable instancetype)initWithPasteboard:(NSPasteboard *)pasteboard;`
- `- (nullable instancetype)initWithDataIgnoringOrientation:(NSData *)data API_AVAILABLE(macos(10.6));`
- `+ (instancetype)imageWithSize:(NSSize)size flipped:(BOOL)drawingHandlerShouldBeCalledWithFlippedContext drawingHandler:(BOOL (^)(NSRect dstRect))drawingHandler API_AVAILABLE(macos(10.8));`
- `- (BOOL)setName:(nullable NSImageName)string;`
- `- (nullable NSImageName)name;`
- `- (void)drawAtPoint:(NSPoint)point fromRect:(NSRect)fromRect operation:(NSCompositingOperation)op fraction:(CGFloat)delta;`
- `- (void)drawInRect:(NSRect)rect fromRect:(NSRect)fromRect operation:(NSCompositingOperation)op fraction:(CGFloat)delta;`
- `- (void)drawInRect:(NSRect)dstSpacePortionRect fromRect:(NSRect)srcSpacePortionRect operation:(NSCompositingOperation)op fraction:(CGFloat)requestedAlpha respectFlipped:(BOOL)respectContextIsFlipped hints:(nullable NSDictionary<NSImageHintKey, id> *)hints API_AVAILABLE(macos(10.6));`
- `- (BOOL)drawRepresentation:(NSImageRep *)imageRep inRect:(NSRect)rect;`
- `- (void)drawInRect:(NSRect)rect API_AVAILABLE(macos(10.9));`
- `- (void)recache;`
- `- (nullable NSData *)TIFFRepresentationUsingCompression:(NSTIFFCompression)comp factor:(float)factor;`
- `- (void)addRepresentations:(NSArray<NSImageRep *> *)imageReps;`
- `- (void)addRepresentation:(NSImageRep *)imageRep;`
- `- (void)removeRepresentation:(NSImageRep *)imageRep;`
- `+ (BOOL)canInitWithPasteboard:(NSPasteboard *)pasteboard;`
- `- (BOOL)isTemplate API_AVAILABLE(macos(10.5));`
- `- (void)setTemplate:(BOOL)isTemplate API_AVAILABLE(macos(10.5));`
- `- (instancetype)initWithCGImage:(CGImageRef)cgImage size:(NSSize)size API_AVAILABLE(macos(10.6));`
- `- (nullable CGImageRef)CGImageForProposedRect:(nullable NSRect *)proposedDestRect context:(nullable NSGraphicsContext *)referenceContext hints:(nullable NSDictionary<NSImageHintKey, id> *)hints API_AVAILABLE(macos(10.6)) CF_RETURNS_NOT_RETAINED;`
- `- (nullable NSImageRep *)bestRepresentationForRect:(NSRect)rect context:(nullable NSGraphicsContext *)referenceContext hints:(nullable NSDictionary<NSImageHintKey, id> *)hints API_AVAILABLE(macos(10.6));`
- `- (BOOL)hitTestRect:(NSRect)testRectDestSpace withImageDestinationRect:(NSRect)imageRectDestSpace context:(nullable NSGraphicsContext *)context hints:(nullable NSDictionary<NSImageHintKey, id> *)hints flipped:(BOOL)flipped API_AVAILABLE(macos(10.6));`
- `- (CGFloat)recommendedLayerContentsScale:(CGFloat)preferredContentsScale API_AVAILABLE(macos(10.7));`
- `- (id)layerContentsForContentsScale:(CGFloat)layerContentsScale API_AVAILABLE(macos(10.7));`
- `- (nullable NSImage *)imageWithSymbolConfiguration:(NSImageSymbolConfiguration *)configuration API_AVAILABLE(macos(11.0));`
- `- (NSImage *)imageWithLocale:(nullable NSLocale *)locale NS_SWIFT_NAME(withLocale(_:)) API_AVAILABLE(macos(14.0));`
- `@property NSSize size;`
- `@property (copy) NSColor *backgroundColor;`
- `@property BOOL usesEPSOnResolutionMismatch;`
- `@property BOOL prefersColorMatch;`
- `@property BOOL matchesOnMultipleResolution;`
- `@property BOOL matchesOnlyOnBestFittingAxis API_AVAILABLE(macos(10.7));`
- `@property (nullable, readonly, strong) NSData *TIFFRepresentation;`
- `@property (readonly, copy) NSArray<NSImageRep *> *representations;`
- `@property (getter=isValid, readonly) BOOL valid;`
- `@property (nullable, weak) id<NSImageDelegate> delegate;`
- `@property (class, readonly, copy) NSArray<NSString *> *imageTypes API_AVAILABLE(macos(10.5));`
- `@property (class, readonly, copy) NSArray<NSString *> *imageUnfilteredTypes API_AVAILABLE(macos(10.5));`
- `@property NSImageCacheMode cacheMode;`
- `@property NSRect alignmentRect API_AVAILABLE(macos(10.5));`
- `@property (getter=isTemplate, setter=setTemplate:) BOOL _template NS_SWIFT_NAME(isTemplate) API_AVAILABLE(macos(10.5));`
- `@property (getter=isTemplate) BOOL template API_AVAILABLE(macos(10.5));`
- `@property (nullable, copy) NSString *accessibilityDescription API_AVAILABLE(macos(10.6));`
- `@property NSEdgeInsets capInsets API_AVAILABLE(macos(10.10));`
- `@property NSImageResizingMode resizingMode API_AVAILABLE(macos(10.10));`
- `@property (readonly, copy) NSImageSymbolConfiguration *symbolConfiguration API_AVAILABLE(macos(12.0));`
- `@property (readonly, nullable, copy) NSLocale *locale API_AVAILABLE(macos(14.0));`

## class NSImageCell

```objc
@interface NSImageCell : NSCell <NSCopying, NSCoding>
```
- Inherits from: `NSCell`
- Adopts: `NSCopying, NSCoding`
- Declared in: `NSImageCell.h`

- `@property NSImageAlignment imageAlignment;`
- `@property NSImageScaling imageScaling;`
- `@property NSImageFrameStyle imageFrameStyle;`

## class NSImageRep

```objc
@interface NSImageRep : NSObject <NSCopying, NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSCoding`
- Declared in: `NSImageRep.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (BOOL)draw;`
- `- (BOOL)drawAtPoint:(NSPoint)point;`
- `- (BOOL)drawInRect:(NSRect)rect;`
- `- (BOOL)drawInRect:(NSRect)dstSpacePortionRect fromRect:(NSRect)srcSpacePortionRect operation:(NSCompositingOperation)op fraction:(CGFloat)requestedAlpha respectFlipped:(BOOL)respectContextIsFlipped hints:(nullable NSDictionary<NSImageHintKey, id> *)hints API_AVAILABLE(macos(10.6));`
- `+ (void)registerImageRepClass:(Class)imageRepClass;`
- `+ (void)unregisterImageRepClass:(Class)imageRepClass;`
- `+ (nullable Class)imageRepClassForFileType:(NSString *)type API_DEPRECATED("Use +imageRepClassForType: instead", macos(10.0, 10.10));`
- `+ (nullable Class)imageRepClassForPasteboardType:(NSPasteboardType)type API_DEPRECATED("Use +imageRepClassForType: instead", macos(10.0, 10.10));`
- `+ (nullable Class)imageRepClassForType:(NSString *)type API_AVAILABLE(macos(10.5));`
- `+ (nullable Class)imageRepClassForData:(NSData *)data;`
- `+ (BOOL)canInitWithData:(NSData *)data;`
- `+ (NSArray<NSString *> *)imageUnfilteredFileTypes API_DEPRECATED("Use +imageUnfilteredTypes instead", macos(10.0, 10.10));`
- `+ (NSArray<NSPasteboardType> *)imageUnfilteredPasteboardTypes API_DEPRECATED("Use +imageUnfilteredTypes instead", macos(10.0, 10.10));`
- `+ (NSArray<NSString *> *)imageFileTypes API_DEPRECATED("Use +imageTypes instead", macos(10.0, 10.10));`
- `+ (NSArray<NSPasteboardType> *)imagePasteboardTypes API_DEPRECATED("Use +imageTypes instead", macos(10.0, 10.10));`
- `+ (BOOL)canInitWithPasteboard:(NSPasteboard *)pasteboard;`
- `+ (nullable NSArray<NSImageRep *> *)imageRepsWithContentsOfFile:(NSString *)filename;`
- `+ (nullable NSImageRep *)imageRepWithContentsOfFile:(NSString *)filename;`
- `+ (nullable NSArray<NSImageRep *> *)imageRepsWithContentsOfURL:(NSURL *)url;`
- `+ (nullable NSImageRep *)imageRepWithContentsOfURL:(NSURL *)url;`
- `+ (nullable NSArray<NSImageRep *> *)imageRepsWithPasteboard:(NSPasteboard *)pasteboard;`
- `+ (nullable NSImageRep *)imageRepWithPasteboard:(NSPasteboard *)pasteboard;`
- `- (nullable CGImageRef)CGImageForProposedRect:(nullable NSRect *)proposedDestRect context:(nullable NSGraphicsContext *)context hints:(nullable NSDictionary<NSImageHintKey, id> *)hints API_AVAILABLE(macos(10.6)) CF_RETURNS_NOT_RETAINED;`
- `@property NSSize size;`
- `@property (getter=hasAlpha) BOOL alpha;`
- `@property (getter=isOpaque) BOOL opaque;`
- `@property (copy) NSColorSpaceName colorSpaceName;`
- `@property NSInteger bitsPerSample;`
- `@property NSInteger pixelsWide;`
- `@property NSInteger pixelsHigh;`
- `@property NSImageLayoutDirection layoutDirection API_AVAILABLE(macos(10.12));`
- `@property (class, readonly, copy) NSArray<Class> *registeredImageRepClasses;`
- `@property (class, readonly, copy) NSArray<NSString *> *imageUnfilteredTypes API_AVAILABLE(macos(10.5));`
- `@property (class, readonly, copy) NSArray<NSString *> *imageTypes API_AVAILABLE(macos(10.5));`

## class NSImageSymbolConfiguration

```objc
@interface NSImageSymbolConfiguration : NSObject <NSCopying, NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSSecureCoding`
- Declared in: `NSImage.h`

- `+ (instancetype)configurationWithPointSize:(CGFloat)pointSize weight:(NSFontWeight)weight scale:(NSImageSymbolScale)scale;`
- `+ (instancetype)configurationWithPointSize:(CGFloat)pointSize weight:(NSFontWeight)weight;`
- `+ (instancetype)configurationWithTextStyle:(NSFontTextStyle)style scale:(NSImageSymbolScale)scale;`
- `+ (instancetype)configurationWithTextStyle:(NSFontTextStyle)style;`
- `+ (instancetype)configurationWithScale:(NSImageSymbolScale)scale;`
- `+ (instancetype)configurationPreferringMonochrome NS_SWIFT_NAME(preferringMonochrome()) API_AVAILABLE(macos(13.0));`
- `+ (instancetype)configurationPreferringHierarchical NS_SWIFT_NAME(preferringHierarchical()) API_AVAILABLE(macos(13.0));`
- `+ (instancetype)configurationWithHierarchicalColor:(NSColor *)hierarchicalColor API_AVAILABLE(macos(12.0));`
- `+ (instancetype)configurationWithPaletteColors:(NSArray<NSColor *> *)paletteColors API_AVAILABLE(macos(12.0));`
- `+ (instancetype)configurationPreferringMulticolor NS_SWIFT_NAME(preferringMulticolor()) API_AVAILABLE(macos(12.0));`
- `+ (instancetype)configurationWithVariableValueMode:(NSImageSymbolVariableValueMode)variableValueMode API_AVAILABLE(macos(26.0));`
- `+ (instancetype)configurationWithColorRenderingMode:(NSImageSymbolColorRenderingMode)mode API_AVAILABLE(macos(26.0));`
- `- (instancetype)configurationByApplyingConfiguration:(NSImageSymbolConfiguration *)configuration API_AVAILABLE(macos(12.0));`

## class NSImageView

```objc
@interface NSImageView : NSControl <NSAccessibilityImage, NSMenuItemValidation>
```
- Inherits from: `NSControl`
- Adopts: `NSAccessibilityImage, NSMenuItemValidation`
- Declared in: `NSImageView.h`

- `+ (instancetype)imageViewWithImage:(NSImage *)image API_AVAILABLE(macos(10.12));`
- `@property (nullable, strong) NSImage *image;`
- `@property (getter=isEditable) BOOL editable;`
- `@property NSImageAlignment imageAlignment;`
- `@property NSImageScaling imageScaling;`
- `@property NSImageFrameStyle imageFrameStyle;`
- `@property (nullable, copy) NSImageSymbolConfiguration *symbolConfiguration API_AVAILABLE(macos(11.0));`
- `@property (nullable, copy) NSColor *contentTintColor API_AVAILABLE(macos(10.14));`
- `@property BOOL animates;`
- `@property BOOL allowsCutCopyPaste;`
- `@property (class) NSImageDynamicRange defaultPreferredImageDynamicRange API_AVAILABLE(macos(14.0));`
- `@property NSImageDynamicRange preferredImageDynamicRange API_AVAILABLE(macos(14.0));`
- `@property (readonly) NSImageDynamicRange imageDynamicRange API_AVAILABLE(macos(14.0));`

## class NSInputManager

```objc
@interface NSInputManager : NSObject <NSTextInput>
```
- Inherits from: `NSObject`
- Adopts: `NSTextInput`
- Declared in: `NSInputManager.h`

- `+ (null_unspecified NSInputManager *) currentInputManager API_DEPRECATED("", macos(10.0,10.6));`
- `+ (void)cycleToNextInputLanguage:(nullable id)sender API_DEPRECATED("", macos(10.0,10.6));`
- `+ (void)cycleToNextInputServerInLanguage:(nullable id)sender API_DEPRECATED("", macos(10.0,10.6));`
- `- (null_unspecified NSInputManager *)initWithName:(null_unspecified NSString *)inputServerName host:(null_unspecified NSString *)hostName API_DEPRECATED("", macos(10.0,10.6));`
- `- (null_unspecified NSString *)localizedInputManagerName API_DEPRECATED("", macos(10.0,10.6));`
- `- (void)markedTextAbandoned:(null_unspecified id)cli API_DEPRECATED("", macos(10.0,10.6));`
- `- (void)markedTextSelectionChanged:(NSRange)newSel client:(null_unspecified id)cli API_DEPRECATED("", macos(10.0,10.6));`
- `- (BOOL)wantsToInterpretAllKeystrokes API_DEPRECATED("", macos(10.0,10.6));`
- `- (null_unspecified NSString*)language API_DEPRECATED("", macos(10.0,10.6));`
- `- (null_unspecified NSImage *)image API_DEPRECATED("", macos(10.0,10.6));`
- `- (null_unspecified NSInputServer *) server API_DEPRECATED("", macos(10.0,10.6));`
- `- (BOOL)wantsToHandleMouseEvents API_DEPRECATED("", macos(10.0,10.6));`
- `- (BOOL)handleMouseEvent:(null_unspecified NSEvent*)mouseEvent API_DEPRECATED("", macos(10.0,10.6));`
- `- (BOOL)wantsToDelayTextChangeNotifications API_DEPRECATED("", macos(10.0,10.6));`

## class NSInputServer

```objc
@interface NSInputServer : NSObject <NSInputServiceProvider, NSInputServerMouseTracker>
```
- Inherits from: `NSObject`
- Adopts: `NSInputServiceProvider, NSInputServerMouseTracker`
- Declared in: `NSInputServer.h`

- `- (instancetype) initWithDelegate:(null_unspecified id)delegate name:(null_unspecified NSString *)name API_DEPRECATED("", macos(10.0,10.6));`

## class NSItemBadge

```objc
@interface NSItemBadge : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSItemBadge.h`

- `+ (NSItemBadge *)badgeWithCount:(NSInteger)count;`
- `+ (NSItemBadge *)badgeWithText:(NSString *)text;`
- `+ (NSItemBadge *)indicatorBadge;`
- `@property (readonly, copy) NSString *text;`

## class NSLayoutAnchor

```objc
@interface NSLayoutAnchor<AnchorType>
```
- Adopts: `AnchorType`
- Declared in: `NSLayoutAnchor.h`

- `- (NSLayoutConstraint *)constraintEqualToAnchor:(NSLayoutAnchor<AnchorType> *)anchor __attribute__((warn_unused_result));`
- `- (NSLayoutConstraint *)constraintGreaterThanOrEqualToAnchor:(NSLayoutAnchor<AnchorType> *)anchor __attribute__((warn_unused_result));`
- `- (NSLayoutConstraint *)constraintLessThanOrEqualToAnchor:(NSLayoutAnchor<AnchorType> *)anchor __attribute__((warn_unused_result));`
- `- (NSLayoutConstraint *)constraintEqualToAnchor:(NSLayoutAnchor<AnchorType> *)anchor constant:(CGFloat)c __attribute__((warn_unused_result));`
- `- (NSLayoutConstraint *)constraintGreaterThanOrEqualToAnchor:(NSLayoutAnchor<AnchorType> *)anchor constant:(CGFloat)c __attribute__((warn_unused_result));`
- `- (NSLayoutConstraint *)constraintLessThanOrEqualToAnchor:(NSLayoutAnchor<AnchorType> *)anchor constant:(CGFloat)c __attribute__((warn_unused_result));`
- `@property (readonly, copy) NSString *name API_AVAILABLE(macos(10.12)) API_UNAVAILABLE(ios, watchos, tvos);`
- `@property (readonly, nullable, weak) id item API_AVAILABLE(macos(10.12)) API_UNAVAILABLE(ios, watchos, tvos);`
- `@property (readonly) BOOL hasAmbiguousLayout API_AVAILABLE(macos(10.12)) API_UNAVAILABLE(ios, watchos, tvos);`
- `@property (readonly) NSArray<NSLayoutConstraint *> *constraintsAffectingLayout API_AVAILABLE(macos(10.12)) API_UNAVAILABLE(ios, watchos, tvos);`

## class NSLayoutConstraint

```objc
@interface NSLayoutConstraint : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSLayoutConstraint.h`

- `+ (NSArray<NSLayoutConstraint *> *)constraintsWithVisualFormat:(NSString *)format options:(NSLayoutFormatOptions)opts metrics:(nullable NSDictionary<NSString *, id> *)metrics views:(NSDictionary<NSString *, id> *)views API_AVAILABLE(macos(10.7), ios(6.0), tvos(9.0));`
- `+ (instancetype)constraintWithItem:(id)view1 attribute:(NSLayoutAttribute)attr1 relatedBy:(NSLayoutRelation)relation toItem:(nullable id)view2 attribute:(NSLayoutAttribute)attr2 multiplier:(CGFloat)multiplier constant:(CGFloat)c API_AVAILABLE(macos(10.7), ios(6.0), tvos(9.0));`
- `+ (void)activateConstraints:(NSArray<NSLayoutConstraint *> *)constraints API_AVAILABLE(macos(10.10), ios(8.0));`
- `+ (void)deactivateConstraints:(NSArray<NSLayoutConstraint *> *)constraints API_AVAILABLE(macos(10.10), ios(8.0));`
- `@property UILayoutPriority priority;`
- `@property NSLayoutPriority priority;`
- `@property BOOL shouldBeArchived;`
- `@property (nullable, readonly, assign) id firstItem;`
- `@property (nullable, readonly, assign) id secondItem;`
- `@property (readonly) NSLayoutAttribute firstAttribute;`
- `@property (readonly) NSLayoutAttribute secondAttribute;`
- `@property (readonly, copy) NSLayoutAnchor *firstAnchor API_AVAILABLE(macos(10.12), ios(10.0));`
- `@property (readonly, copy, nullable) NSLayoutAnchor *secondAnchor API_AVAILABLE(macos(10.12), ios(10.0));`
- `@property (readonly) NSLayoutRelation relation;`
- `@property (readonly) CGFloat multiplier;`
- `@property CGFloat constant;`
- `@property (getter=isActive) BOOL active API_AVAILABLE(macos(10.10), ios(8.0));`

## class NSLayoutDimension

```objc
@interface NSLayoutDimension : NSLayoutAnchor<NSLayoutDimension *>
```
- Inherits from: `NSLayoutAnchor`
- Adopts: `NSLayoutDimension *`
- Declared in: `NSLayoutAnchor.h`

- `- (NSLayoutConstraint *)constraintEqualToConstant:(CGFloat)c __attribute__((warn_unused_result));`
- `- (NSLayoutConstraint *)constraintGreaterThanOrEqualToConstant:(CGFloat)c __attribute__((warn_unused_result));`
- `- (NSLayoutConstraint *)constraintLessThanOrEqualToConstant:(CGFloat)c __attribute__((warn_unused_result));`
- `- (NSLayoutConstraint *)constraintEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m __attribute__((warn_unused_result));`
- `- (NSLayoutConstraint *)constraintGreaterThanOrEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m __attribute__((warn_unused_result));`
- `- (NSLayoutConstraint *)constraintLessThanOrEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m __attribute__((warn_unused_result));`
- `- (NSLayoutConstraint *)constraintEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m constant:(CGFloat)c __attribute__((warn_unused_result));`
- `- (NSLayoutConstraint *)constraintGreaterThanOrEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m constant:(CGFloat)c __attribute__((warn_unused_result));`
- `- (NSLayoutConstraint *)constraintLessThanOrEqualToAnchor:(NSLayoutDimension *)anchor multiplier:(CGFloat)m constant:(CGFloat)c __attribute__((warn_unused_result));`

## class NSLayoutGuide

```objc
@interface NSLayoutGuide : NSObject <NSCoding, NSUserInterfaceItemIdentification>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding, NSUserInterfaceItemIdentification`
- Declared in: `NSLayoutGuide.h`

- `- (NSArray<NSLayoutConstraint *> *)constraintsAffectingLayoutForOrientation:(NSLayoutConstraintOrientation)orientation API_AVAILABLE(macos(10.12));`
- `@property (readonly) NSRect frame;`
- `@property (weak, nullable) NSView *owningView;`
- `@property (copy) NSUserInterfaceItemIdentifier identifier;`
- `@property (readonly, strong) NSLayoutXAxisAnchor *leadingAnchor;`
- `@property (readonly, strong) NSLayoutXAxisAnchor *trailingAnchor;`
- `@property (readonly, strong) NSLayoutXAxisAnchor *leftAnchor;`
- `@property (readonly, strong) NSLayoutXAxisAnchor *rightAnchor;`
- `@property (readonly, strong) NSLayoutYAxisAnchor *topAnchor;`
- `@property (readonly, strong) NSLayoutYAxisAnchor *bottomAnchor;`
- `@property (readonly, strong) NSLayoutDimension *widthAnchor;`
- `@property (readonly, strong) NSLayoutDimension *heightAnchor;`
- `@property (readonly, strong) NSLayoutXAxisAnchor *centerXAnchor;`
- `@property (readonly, strong) NSLayoutYAxisAnchor *centerYAnchor;`
- `@property (readonly) BOOL hasAmbiguousLayout API_AVAILABLE(macos(10.12));`

## class NSLayoutManager

```objc
@interface NSLayoutManager : NSObject <NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSSecureCoding`
- Declared in: `NSLayoutManager.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)replaceTextStorage:(NSTextStorage *)newTextStorage;`
- `- (void)addTextContainer:(NSTextContainer *)container;`
- `- (void)insertTextContainer:(NSTextContainer *)container atIndex:(NSUInteger)index;`
- `- (void)removeTextContainerAtIndex:(NSUInteger)index;`
- `- (void)textContainerChangedGeometry:(NSTextContainer *)container;`
- `- (void)textContainerChangedTextView:(NSTextContainer *)container;`
- `- (void)invalidateGlyphsForCharacterRange:(NSRange)charRange changeInLength:(NSInteger)delta actualCharacterRange:(nullable NSRangePointer)actualCharRange;`
- `- (void)invalidateLayoutForCharacterRange:(NSRange)charRange actualCharacterRange:(nullable NSRangePointer)actualCharRange API_AVAILABLE(macos(10.5), ios(7.0), tvos(9.0));`
- `- (void)invalidateDisplayForCharacterRange:(NSRange)charRange;`
- `- (void)invalidateDisplayForGlyphRange:(NSRange)glyphRange;`
- `- (void)processEditingForTextStorage:(NSTextStorage *)textStorage edited:(NSTextStorageEditActions)editMask range:(NSRange)newCharRange changeInLength:(NSInteger)delta invalidatedRange:(NSRange)invalidatedCharRange API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (void)ensureGlyphsForCharacterRange:(NSRange)charRange;`
- `- (void)ensureGlyphsForGlyphRange:(NSRange)glyphRange;`
- `- (void)ensureLayoutForCharacterRange:(NSRange)charRange;`
- `- (void)ensureLayoutForGlyphRange:(NSRange)glyphRange;`
- `- (void)ensureLayoutForTextContainer:(NSTextContainer *)container;`
- `- (void)ensureLayoutForBoundingRect:(NSRect)bounds inTextContainer:(NSTextContainer *)container;`
- `- (void)setGlyphs:(const CGGlyph *)glyphs properties:(const NSGlyphProperty *)props characterIndexes:(const NSUInteger *)charIndexes font:(NSFont *)aFont forGlyphRange:(NSRange)glyphRange API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (CGGlyph)CGGlyphAtIndex:(NSUInteger)glyphIndex isValidIndex:(nullable BOOL *)isValidIndex API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (CGGlyph)CGGlyphAtIndex:(NSUInteger)glyphIndex API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (BOOL)isValidGlyphIndex:(NSUInteger)glyphIndex API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0));`
- `- (NSGlyphProperty)propertyForGlyphAtIndex:(NSUInteger)glyphIndex API_AVAILABLE(macos(10.5), ios(7.0), tvos(9.0));`
- `- (NSUInteger)characterIndexForGlyphAtIndex:(NSUInteger)glyphIndex;`
- `- (NSUInteger)glyphIndexForCharacterAtIndex:(NSUInteger)charIndex;`
- `- (NSUInteger)getGlyphsInRange:(NSRange)glyphRange glyphs:(nullable CGGlyph *)glyphBuffer properties:(nullable NSGlyphProperty *)props characterIndexes:(nullable NSUInteger *)charIndexBuffer bidiLevels:(nullable unsigned char *)bidiLevelBuffer API_AVAILABLE(macos(10.5), ios(7.0), tvos(9.0));`
- `- (void)setTextContainer:(NSTextContainer *)container forGlyphRange:(NSRange)glyphRange;`
- `- (void)setLineFragmentRect:(NSRect)fragmentRect forGlyphRange:(NSRange)glyphRange usedRect:(NSRect)usedRect;`
- `- (void)setExtraLineFragmentRect:(NSRect)fragmentRect usedRect:(NSRect)usedRect textContainer:(NSTextContainer *)container;`
- `- (void)setLocation:(NSPoint)location forStartOfGlyphRange:(NSRange)glyphRange;`
- `- (void)setNotShownAttribute:(BOOL)flag forGlyphAtIndex:(NSUInteger)glyphIndex;`
- `- (void)setDrawsOutsideLineFragment:(BOOL)flag forGlyphAtIndex:(NSUInteger)glyphIndex;`
- `- (void)setAttachmentSize:(NSSize)attachmentSize forGlyphRange:(NSRange)glyphRange;`
- `- (void)getFirstUnlaidCharacterIndex:(nullable NSUInteger *)charIndex glyphIndex:(nullable NSUInteger *)glyphIndex;`
- `- (NSUInteger)firstUnlaidCharacterIndex;`
- `- (NSUInteger)firstUnlaidGlyphIndex;`
- `- (nullable NSTextContainer *)textContainerForGlyphAtIndex:(NSUInteger)glyphIndex effectiveRange:(nullable NSRangePointer)effectiveGlyphRange;`
- `- (nullable NSTextContainer *)textContainerForGlyphAtIndex:(NSUInteger)glyphIndex effectiveRange:(nullable NSRangePointer)effectiveGlyphRange withoutAdditionalLayout:(BOOL)flag API_AVAILABLE(macos(10.0), ios(9.0), tvos(9.0));`
- `- (NSRect)usedRectForTextContainer:(NSTextContainer *)container;`
- `- (NSRect)lineFragmentRectForGlyphAtIndex:(NSUInteger)glyphIndex effectiveRange:(nullable NSRangePointer)effectiveGlyphRange;`
- `- (NSRect)lineFragmentRectForGlyphAtIndex:(NSUInteger)glyphIndex effectiveRange:(nullable NSRangePointer)effectiveGlyphRange withoutAdditionalLayout:(BOOL)flag API_AVAILABLE(macos(10.0), ios(9.0), tvos(9.0));`
- `- (NSRect)lineFragmentUsedRectForGlyphAtIndex:(NSUInteger)glyphIndex effectiveRange:(nullable NSRangePointer)effectiveGlyphRange;`
- `- (NSRect)lineFragmentUsedRectForGlyphAtIndex:(NSUInteger)glyphIndex effectiveRange:(nullable NSRangePointer)effectiveGlyphRange withoutAdditionalLayout:(BOOL)flag API_AVAILABLE(macos(10.0), ios(9.0), tvos(9.0));`
- `- (NSPoint)locationForGlyphAtIndex:(NSUInteger)glyphIndex;`
- `- (BOOL)notShownAttributeForGlyphAtIndex:(NSUInteger)glyphIndex;`
- `- (BOOL)drawsOutsideLineFragmentForGlyphAtIndex:(NSUInteger)glyphIndex;`
- `- (NSSize)attachmentSizeForGlyphAtIndex:(NSUInteger)glyphIndex;`
- `- (NSRange)truncatedGlyphRangeInLineFragmentForGlyphAtIndex:(NSUInteger)glyphIndex API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (NSRange)glyphRangeForCharacterRange:(NSRange)charRange actualCharacterRange:(nullable NSRangePointer)actualCharRange;`
- `- (NSRange)characterRangeForGlyphRange:(NSRange)glyphRange actualGlyphRange:(nullable NSRangePointer)actualGlyphRange;`
- `- (NSRange)glyphRangeForTextContainer:(NSTextContainer *)container;`
- `- (NSRange)rangeOfNominallySpacedGlyphsContainingIndex:(NSUInteger)glyphIndex;`
- `- (NSRect)boundingRectForGlyphRange:(NSRange)glyphRange inTextContainer:(NSTextContainer *)container;`
- `- (NSRange)glyphRangeForBoundingRect:(NSRect)bounds inTextContainer:(NSTextContainer *)container;`
- `- (NSRange)glyphRangeForBoundingRectWithoutAdditionalLayout:(NSRect)bounds inTextContainer:(NSTextContainer *)container;`
- `- (NSUInteger)glyphIndexForPoint:(NSPoint)point inTextContainer:(NSTextContainer *)container fractionOfDistanceThroughGlyph:(nullable CGFloat *)partialFraction;`
- `- (NSUInteger)glyphIndexForPoint:(NSPoint)point inTextContainer:(NSTextContainer *)container;`
- `- (CGFloat)fractionOfDistanceThroughGlyphForPoint:(NSPoint)point inTextContainer:(NSTextContainer *)container;`
- `- (NSUInteger)characterIndexForPoint:(NSPoint)point inTextContainer:(NSTextContainer *)container fractionOfDistanceBetweenInsertionPoints:(nullable CGFloat *)partialFraction;`
- `- (NSUInteger)getLineFragmentInsertionPointsForCharacterAtIndex:(NSUInteger)charIndex alternatePositions:(BOOL)aFlag inDisplayOrder:(BOOL)dFlag positions:(nullable CGFloat *)positions characterIndexes:(nullable NSUInteger *)charIndexes;`
- `- (void)enumerateLineFragmentsForGlyphRange:(NSRange)glyphRange usingBlock:(void (^)(NSRect rect, NSRect usedRect, NSTextContainer *textContainer, NSRange glyphRange, BOOL *stop))block API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (void)enumerateEnclosingRectsForGlyphRange:(NSRange)glyphRange withinSelectedGlyphRange:(NSRange)selectedRange inTextContainer:(NSTextContainer *)textContainer usingBlock:(void (^)(NSRect rect, BOOL *stop))block API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (void)drawBackgroundForGlyphRange:(NSRange)glyphsToShow atPoint:(NSPoint)origin;`
- `- (void)drawGlyphsForGlyphRange:(NSRange)glyphsToShow atPoint:(NSPoint)origin;`
- `- (void)showCGGlyphs:(const CGGlyph *)glyphs positions:(const CGPoint *)positions count:(NSInteger)glyphCount font:(NSFont *)font textMatrix:(CGAffineTransform)textMatrix attributes:(NSDictionary<NSAttributedStringKey, id> *)attributes inContext:(CGContextRef)CGContext API_AVAILABLE(macos(10.15), ios(13.0), tvos(13.0));`
- `- (void)fillBackgroundRectArray:(const NSRect *)rectArray count:(NSUInteger)rectCount forCharacterRange:(NSRange)charRange color:(NSColor *)color API_AVAILABLE(macos(10.6));`
- `- (void)drawUnderlineForGlyphRange:(NSRange)glyphRange underlineType:(NSUnderlineStyle)underlineVal baselineOffset:(CGFloat)baselineOffset lineFragmentRect:(NSRect)lineRect lineFragmentGlyphRange:(NSRange)lineGlyphRange containerOrigin:(NSPoint)containerOrigin;`
- `- (void)underlineGlyphRange:(NSRange)glyphRange underlineType:(NSUnderlineStyle)underlineVal lineFragmentRect:(NSRect)lineRect lineFragmentGlyphRange:(NSRange)lineGlyphRange containerOrigin:(NSPoint)containerOrigin;`
- `- (void)drawStrikethroughForGlyphRange:(NSRange)glyphRange strikethroughType:(NSUnderlineStyle)strikethroughVal baselineOffset:(CGFloat)baselineOffset lineFragmentRect:(NSRect)lineRect lineFragmentGlyphRange:(NSRange)lineGlyphRange containerOrigin:(NSPoint)containerOrigin;`
- `- (void)strikethroughGlyphRange:(NSRange)glyphRange strikethroughType:(NSUnderlineStyle)strikethroughVal lineFragmentRect:(NSRect)lineRect lineFragmentGlyphRange:(NSRange)lineGlyphRange containerOrigin:(NSPoint)containerOrigin;`
- `- (void)showAttachmentCell:(NSCell *)cell inRect:(NSRect)rect characterIndex:(NSUInteger)attachmentIndex;`
- `- (void)setLayoutRect:(NSRect)rect forTextBlock:(NSTextBlock *)block glyphRange:(NSRange)glyphRange;`
- `- (void)setBoundsRect:(NSRect)rect forTextBlock:(NSTextBlock *)block glyphRange:(NSRange)glyphRange;`
- `- (NSRect)layoutRectForTextBlock:(NSTextBlock *)block glyphRange:(NSRange)glyphRange;`
- `- (NSRect)boundsRectForTextBlock:(NSTextBlock *)block glyphRange:(NSRange)glyphRange;`
- `- (NSRect)layoutRectForTextBlock:(NSTextBlock *)block atIndex:(NSUInteger)glyphIndex effectiveRange:(nullable NSRangePointer)effectiveGlyphRange;`
- `- (NSRect)boundsRectForTextBlock:(NSTextBlock *)block atIndex:(NSUInteger)glyphIndex effectiveRange:(nullable NSRangePointer)effectiveGlyphRange;`
- `- (NSDictionary<NSAttributedStringKey, id> *)temporaryAttributesAtCharacterIndex:(NSUInteger)charIndex effectiveRange:(nullable NSRangePointer)effectiveCharRange;`
- `- (void)setTemporaryAttributes:(NSDictionary<NSAttributedStringKey, id> *)attrs forCharacterRange:(NSRange)charRange;`
- `- (void)addTemporaryAttributes:(NSDictionary<NSAttributedStringKey, id> *)attrs forCharacterRange:(NSRange)charRange;`
- `- (void)removeTemporaryAttribute:(NSAttributedStringKey)attrName forCharacterRange:(NSRange)charRange;`
- `- (nullable id)temporaryAttribute:(NSAttributedStringKey)attrName atCharacterIndex:(NSUInteger)location effectiveRange:(nullable NSRangePointer)range API_AVAILABLE(macos(10.5));`
- `- (nullable id)temporaryAttribute:(NSAttributedStringKey)attrName atCharacterIndex:(NSUInteger)location longestEffectiveRange:(nullable NSRangePointer)range inRange:(NSRange)rangeLimit API_AVAILABLE(macos(10.5));`
- `- (NSDictionary<NSAttributedStringKey, id> *)temporaryAttributesAtCharacterIndex:(NSUInteger)location longestEffectiveRange:(nullable NSRangePointer)range inRange:(NSRange)rangeLimit API_AVAILABLE(macos(10.5));`
- `- (void)addTemporaryAttribute:(NSAttributedStringKey)attrName value:(id)value forCharacterRange:(NSRange)charRange API_AVAILABLE(macos(10.5));`
- `- (CGFloat)defaultLineHeightForFont:(NSFont *)theFont;`
- `- (CGFloat)defaultBaselineOffsetForFont:(NSFont *)theFont;`
- `@property (nullable, assign) NSTextStorage *textStorage;`
- `@property (readonly) NSArray<NSTextContainer *> *textContainers;`
- `@property (nullable, weak) id <NSLayoutManagerDelegate> delegate;`
- `@property BOOL showsInvisibleCharacters;`
- `@property BOOL showsControlCharacters;`
- `@property BOOL usesDefaultHyphenation API_AVAILABLE(macos(10.15), ios(13.0), tvos(13.0));`
- `@property BOOL usesFontLeading;`
- `@property BOOL allowsNonContiguousLayout API_AVAILABLE(macos(10.5), ios(7.0), tvos(9.0));`
- `@property (readonly) BOOL hasNonContiguousLayout API_AVAILABLE(macos(10.5), ios(7.0), tvos(9.0));`
- `@property BOOL limitsLayoutForSuspiciousContents API_AVAILABLE(macos(10.14), ios(12.0), tvos(12.0));`
- `@property BOOL backgroundLayoutEnabled;`
- `@property NSImageScaling defaultAttachmentScaling;`
- `@property (strong) __kindof NSTypesetter *typesetter;`
- `@property NSTypesetterBehavior typesetterBehavior;`
- `@property (readonly) NSUInteger numberOfGlyphs;`
- `@property (readonly) NSRect extraLineFragmentRect;`
- `@property (readonly) NSRect extraLineFragmentUsedRect;`
- `@property (nullable, readonly) NSTextContainer *extraLineFragmentTextContainer;`

## class NSLayoutXAxisAnchor

```objc
@interface NSLayoutXAxisAnchor : NSLayoutAnchor<NSLayoutXAxisAnchor *>
```
- Inherits from: `NSLayoutAnchor`
- Adopts: `NSLayoutXAxisAnchor *`
- Declared in: `NSLayoutAnchor.h`

- `- (NSLayoutDimension *)anchorWithOffsetToAnchor:(NSLayoutXAxisAnchor *)otherAnchor API_AVAILABLE(macos(10.12), ios(10.0), tvos(10.0));`
- `- (NSLayoutConstraint *)constraintEqualToSystemSpacingAfterAnchor:(NSLayoutXAxisAnchor *)anchor multiplier:(CGFloat)multiplier __attribute__((warn_unused_result)) API_AVAILABLE(macos(11.0), ios(11.0), tvos(11.0));`
- `- (NSLayoutConstraint *)constraintGreaterThanOrEqualToSystemSpacingAfterAnchor:(NSLayoutXAxisAnchor *)anchor multiplier:(CGFloat)multiplier __attribute__((warn_unused_result)) API_AVAILABLE(macos(11.0), ios(11.0), tvos(11.0));`
- `- (NSLayoutConstraint *)constraintLessThanOrEqualToSystemSpacingAfterAnchor:(NSLayoutXAxisAnchor *)anchor multiplier:(CGFloat)multiplier __attribute__((warn_unused_result)) API_AVAILABLE(macos(11.0), ios(11.0), tvos(11.0));`

## class NSLayoutYAxisAnchor

```objc
@interface NSLayoutYAxisAnchor : NSLayoutAnchor<NSLayoutYAxisAnchor *>
```
- Inherits from: `NSLayoutAnchor`
- Adopts: `NSLayoutYAxisAnchor *`
- Declared in: `NSLayoutAnchor.h`

- `- (NSLayoutDimension *)anchorWithOffsetToAnchor:(NSLayoutYAxisAnchor *)otherAnchor API_AVAILABLE(macos(10.12), ios(10.0), tvos(10.0));`
- `- (NSLayoutConstraint *)constraintEqualToSystemSpacingBelowAnchor:(NSLayoutYAxisAnchor *)anchor multiplier:(CGFloat)multiplier __attribute__((warn_unused_result)) API_AVAILABLE(macos(11.0), ios(11.0), tvos(11.0));`
- `- (NSLayoutConstraint *)constraintGreaterThanOrEqualToSystemSpacingBelowAnchor:(NSLayoutYAxisAnchor *)anchor multiplier:(CGFloat)multiplier __attribute__((warn_unused_result)) API_AVAILABLE(macos(11.0), ios(11.0), tvos(11.0));`
- `- (NSLayoutConstraint *)constraintLessThanOrEqualToSystemSpacingBelowAnchor:(NSLayoutYAxisAnchor *)anchor multiplier:(CGFloat)multiplier __attribute__((warn_unused_result)) API_AVAILABLE(macos(11.0), ios(11.0), tvos(11.0));`

## class NSLevelIndicator

```objc
@interface NSLevelIndicator : NSControl
```
- Inherits from: `NSControl`
- Declared in: `NSLevelIndicator.h`

- `- (double)tickMarkValueAtIndex:(NSInteger)index;`
- `- (NSRect)rectOfTickMarkAtIndex:(NSInteger)index;`
- `@property NSLevelIndicatorStyle levelIndicatorStyle API_AVAILABLE(macos(10.10));`
- `@property (getter=isEditable) BOOL editable API_AVAILABLE(macos(10.13));`
- `@property double minValue;`
- `@property double maxValue;`
- `@property double warningValue;`
- `@property double criticalValue;`
- `@property NSTickMarkPosition tickMarkPosition;`
- `@property NSInteger numberOfTickMarks;`
- `@property NSInteger numberOfMajorTickMarks;`
- `@property (copy, null_resettable) NSColor *fillColor API_AVAILABLE(macos(10.13));`
- `@property (copy, null_resettable) NSColor *warningFillColor API_AVAILABLE(macos(10.13));`
- `@property (copy, null_resettable) NSColor *criticalFillColor API_AVAILABLE(macos(10.13));`
- `@property BOOL drawsTieredCapacityLevels API_AVAILABLE(macos(10.13));`
- `@property NSLevelIndicatorPlaceholderVisibility placeholderVisibility API_AVAILABLE(macos(10.13));`
- `@property (strong, nullable) NSImage *ratingImage API_AVAILABLE(macos(10.13));`
- `@property (strong, nullable) NSImage *ratingPlaceholderImage API_AVAILABLE(macos(10.13));`

## class NSLevelIndicatorCell

```objc
@interface NSLevelIndicatorCell : NSActionCell
```
- Inherits from: `NSActionCell`
- Declared in: `NSLevelIndicatorCell.h`

- `- (instancetype)initWithLevelIndicatorStyle:(NSLevelIndicatorStyle)levelIndicatorStyle;`
- `- (NSRect)rectOfTickMarkAtIndex:(NSInteger)index;`
- `- (double)tickMarkValueAtIndex:(NSInteger)index;`
- `@property NSLevelIndicatorStyle levelIndicatorStyle;`
- `@property double minValue;`
- `@property double maxValue;`
- `@property double warningValue;`
- `@property double criticalValue;`
- `@property NSTickMarkPosition tickMarkPosition;`
- `@property NSInteger numberOfTickMarks;`
- `@property NSInteger numberOfMajorTickMarks;`

## class NSMagnificationGestureRecognizer

```objc
@interface NSMagnificationGestureRecognizer : NSGestureRecognizer
```
- Inherits from: `NSGestureRecognizer`
- Declared in: `NSMagnificationGestureRecognizer.h`

- `@property CGFloat magnification;`

## class NSMatrix

```objc
@interface NSMatrix : NSControl <NSUserInterfaceValidations, NSViewToolTipOwner>
```
- Inherits from: `NSControl`
- Adopts: `NSUserInterfaceValidations, NSViewToolTipOwner`
- Declared in: `NSMatrix.h`

- `- (instancetype)initWithFrame:(NSRect)frameRect;`
- `- (instancetype)initWithFrame:(NSRect)frameRect mode:(NSMatrixMode)mode prototype:(NSCell *)cell numberOfRows:(NSInteger)rowsHigh numberOfColumns:(NSInteger)colsWide;`
- `- (instancetype)initWithFrame:(NSRect)frameRect mode:(NSMatrixMode)mode cellClass:(nullable Class)factoryId numberOfRows:(NSInteger)rowsHigh numberOfColumns:(NSInteger)colsWide;`
- `- (NSCell *)makeCellAtRow:(NSInteger)row column:(NSInteger)col;`
- `- (void)sendAction:(SEL)selector to:(id)object forAllCells:(BOOL)flag;`
- `- (void)sortUsingSelector:(SEL)comparator;`
- `- (void)sortUsingFunction:(NSInteger (NS_NOESCAPE *)(id, id, void * _Nullable))compare context:(nullable void *)context;`
- `- (void)setSelectionFrom:(NSInteger)startPos to:(NSInteger)endPos anchor:(NSInteger)anchorPos highlight:(BOOL)lit;`
- `- (void)deselectSelectedCell;`
- `- (void)deselectAllCells;`
- `- (void)selectCellAtRow:(NSInteger)row column:(NSInteger)col;`
- `- (void)selectAll:(nullable id)sender;`
- `- (BOOL)selectCellWithTag:(NSInteger)tag;`
- `- (void)setScrollable:(BOOL)flag;`
- `- (void)setState:(NSInteger)value atRow:(NSInteger)row column:(NSInteger)col;`
- `- (void)getNumberOfRows:(nullable NSInteger *)rowCount columns:(nullable NSInteger *)colCount;`
- `- (nullable __kindof NSCell *)cellAtRow:(NSInteger)row column:(NSInteger)col;`
- `- (NSRect)cellFrameAtRow:(NSInteger)row column:(NSInteger)col;`
- `- (BOOL)getRow:(NSInteger *)row column:(NSInteger *)col ofCell:(NSCell *)cell;`
- `- (BOOL)getRow:(NSInteger *)row column:(NSInteger *)col forPoint:(NSPoint)point;`
- `- (void)renewRows:(NSInteger)newRows columns:(NSInteger)newCols;`
- `- (void)putCell:(NSCell *)newCell atRow:(NSInteger)row column:(NSInteger)col;`
- `- (void)addRow;`
- `- (void)addRowWithCells:(NSArray<NSCell *> *)newCells;`
- `- (void)insertRow:(NSInteger)row;`
- `- (void)insertRow:(NSInteger)row withCells:(nullable NSArray<NSCell *> *)newCells;`
- `- (void)removeRow:(NSInteger)row;`
- `- (void)addColumn;`
- `- (void)addColumnWithCells:(NSArray<NSCell *> *)newCells;`
- `- (void)insertColumn:(NSInteger)column;`
- `- (void)insertColumn:(NSInteger)column withCells:(nullable NSArray<NSCell *> *)newCells;`
- `- (void)removeColumn:(NSInteger)col;`
- `- (nullable __kindof NSCell *)cellWithTag:(NSInteger)tag;`
- `- (void)sizeToCells;`
- `- (void)setValidateSize:(BOOL)flag;`
- `- (void)drawCellAtRow:(NSInteger)row column:(NSInteger)col;`
- `- (void)highlightCell:(BOOL)flag atRow:(NSInteger)row column:(NSInteger)col;`
- `- (void)scrollCellToVisibleAtRow:(NSInteger)row column:(NSInteger)col;`
- `- (void)mouseDown:(NSEvent *)event;`
- `- (BOOL)performKeyEquivalent:(NSEvent *)event;`
- `- (BOOL)sendAction;`
- `- (void)sendDoubleAction;`
- `- (BOOL)textShouldBeginEditing:(NSText *)textObject;`
- `- (BOOL)textShouldEndEditing:(NSText *)textObject;`
- `- (void)textDidBeginEditing:(NSNotification *)notification;`
- `- (void)textDidEndEditing:(NSNotification *)notification;`
- `- (void)textDidChange:(NSNotification *)notification;`
- `- (void)selectText:(nullable id)sender;`
- `- (nullable __kindof NSCell *)selectTextAtRow:(NSInteger)row column:(NSInteger)col;`
- `- (BOOL)acceptsFirstMouse:(nullable NSEvent *)event;`
- `- (void)resetCursorRects;`
- `- (void)setToolTip:(nullable NSString *)toolTipString forCell:(NSCell *)cell;`
- `- (nullable NSString *)toolTipForCell:(NSCell *)cell;`
- `@property (assign) Class cellClass;`
- `@property (nullable, copy) __kindof NSCell *prototype;`
- `@property NSMatrixMode mode;`
- `@property BOOL allowsEmptySelection;`
- `@property (readonly, copy) NSArray<NSCell *> *cells;`
- `@property (nullable, readonly, strong) __kindof NSCell *selectedCell;`
- `@property (readonly, copy) NSArray<__kindof NSCell *> *selectedCells;`
- `@property (readonly) NSInteger selectedRow;`
- `@property (readonly) NSInteger selectedColumn;`
- `@property (getter=isSelectionByRect) BOOL selectionByRect;`
- `@property NSSize cellSize;`
- `@property NSSize intercellSpacing;`
- `@property (copy) NSColor *backgroundColor;`
- `@property (nullable, copy) NSColor *cellBackgroundColor;`
- `@property BOOL drawsCellBackground;`
- `@property BOOL drawsBackground;`
- `@property (readonly) NSInteger numberOfRows;`
- `@property (readonly) NSInteger numberOfColumns;`
- `@property (nullable) SEL doubleAction;`
- `@property BOOL autosizesCells;`
- `@property (getter=isAutoscroll) BOOL autoscroll;`
- `@property (readonly) NSInteger mouseDownFlags;`
- `@property (nullable, weak) id<NSMatrixDelegate> delegate;`
- `@property BOOL autorecalculatesCellSize API_AVAILABLE(macos(10.8));`

## class NSMediaLibraryBrowserController

```objc
@interface NSMediaLibraryBrowserController : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSMediaLibraryBrowserController.h`

- `- (IBAction)togglePanel:(nullable id)sender;`
- `@property (class, readonly, strong) NSMediaLibraryBrowserController *sharedMediaLibraryBrowserController;`
- `@property (getter=isVisible) BOOL visible;`
- `@property NSRect frame;`
- `@property NSMediaLibrary mediaLibraries;`

## class NSMenu

```objc
@interface NSMenu : NSObject <NSCopying, NSCoding, NSUserInterfaceItemIdentification, NSAppearanceCustomization, NSAccessibilityElement, NSAccessibility>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSCoding, NSUserInterfaceItemIdentification, NSAppearanceCustomization, NSAccessibilityElement, NSAccessibility`
- Declared in: `NSMenu.h`

- `- (instancetype)initWithTitle:(NSString *)title NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `+ (void)popUpContextMenu:(NSMenu*)menu withEvent:(NSEvent*)event forView:(NSView*)view;`
- `+ (void)popUpContextMenu:(NSMenu*)menu withEvent:(NSEvent*)event forView:(NSView*)view withFont:(nullable NSFont*)font;`
- `- (BOOL)popUpMenuPositioningItem:(nullable NSMenuItem *)item atLocation:(NSPoint)location inView:(nullable NSView *)view API_AVAILABLE(macos(10.6));`
- `+ (void)setMenuBarVisible:(BOOL)visible;`
- `+ (BOOL)menuBarVisible;`
- `- (void)insertItem:(NSMenuItem *)newItem atIndex:(NSInteger)index;`
- `- (void)addItem:(NSMenuItem *)newItem;`
- `- (NSMenuItem *)insertItemWithTitle:(NSString *)string action:(nullable SEL)selector keyEquivalent:(NSString *)charCode atIndex:(NSInteger)index;`
- `- (NSMenuItem *)addItemWithTitle:(NSString *)string action:(nullable SEL)selector keyEquivalent:(NSString *)charCode;`
- `- (void)removeItemAtIndex:(NSInteger)index;`
- `- (void)removeItem:(NSMenuItem *)item;`
- `- (void)setSubmenu:(nullable NSMenu *)menu forItem:(NSMenuItem *)item;`
- `- (void)removeAllItems API_AVAILABLE(macos(10.6));`
- `- (nullable NSMenuItem *)itemAtIndex:(NSInteger)index;`
- `- (NSInteger)indexOfItem:(NSMenuItem *)item;`
- `- (NSInteger)indexOfItemWithTitle:(NSString *)title;`
- `- (NSInteger)indexOfItemWithTag:(NSInteger)tag;`
- `- (NSInteger)indexOfItemWithRepresentedObject:(nullable id)object;`
- `- (NSInteger)indexOfItemWithSubmenu:(nullable NSMenu *)submenu;`
- `- (NSInteger)indexOfItemWithTarget:(nullable id)target andAction:(nullable SEL)actionSelector;`
- `- (nullable NSMenuItem *)itemWithTitle:(NSString *)title;`
- `- (nullable NSMenuItem *)itemWithTag:(NSInteger)tag;`
- `- (void)update;`
- `- (BOOL)performKeyEquivalent:(NSEvent *)event;`
- `- (void)itemChanged:(NSMenuItem *)item;`
- `- (void)performActionForItemAtIndex:(NSInteger)index;`
- `- (void)cancelTracking API_AVAILABLE(macos(10.5));`
- `- (void)cancelTrackingWithoutAnimation API_AVAILABLE(macos(10.6));`
- `@property (copy) NSString *title;`
- `@property (nullable, assign) NSMenu *supermenu;`
- `@property (copy) NSArray<NSMenuItem *> *itemArray;`
- `@property (readonly) NSInteger numberOfItems;`
- `@property BOOL autoenablesItems;`
- `@property (nullable, weak) id<NSMenuDelegate> delegate;`
- `@property (readonly) CGFloat menuBarHeight;`
- `@property (nullable, readonly, strong) NSMenuItem *highlightedItem API_AVAILABLE(macos(10.5));`
- `@property CGFloat minimumWidth API_AVAILABLE(macos(10.6));`
- `@property (readonly) NSSize size API_AVAILABLE(macos(10.6));`
- `@property (null_resettable, strong) NSFont *font API_AVAILABLE(macos(10.6));`
- `@property BOOL allowsContextMenuPlugIns API_AVAILABLE(macos(10.6));`
- `@property BOOL automaticallyInsertsWritingToolsItems API_AVAILABLE(macos(15.2));`
- `@property BOOL showsStateColumn API_AVAILABLE(macos(10.5));`
- `@property NSUserInterfaceLayoutDirection userInterfaceLayoutDirection API_AVAILABLE(macos(10.11));`

## class NSMenuItem

```objc
@interface NSMenuItem : NSObject <NSCopying, NSCoding, NSValidatedUserInterfaceItem, NSUserInterfaceItemIdentification, NSAccessibilityElement, NSAccessibility>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSCoding, NSValidatedUserInterfaceItem, NSUserInterfaceItemIdentification, NSAccessibilityElement, NSAccessibility`
- Declared in: `NSMenuItem.h`

- `+ (NSMenuItem *)separatorItem;`
- `+ (instancetype)sectionHeaderWithTitle:(NSString *)title API_AVAILABLE(macos(14.0)) NS_REFINED_FOR_SWIFT;`
- `- (instancetype)initWithTitle:(NSString *)string action:(nullable SEL)selector keyEquivalent:(NSString *)charCode NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `@property (class) BOOL usesUserKeyEquivalents;`
- `@property (class, readonly, copy) NSArray<NSMenuItem *> *writingToolsItems API_AVAILABLE(macos(15.2));`
- `@property (nullable, assign) NSMenu *menu;`
- `@property (readonly) BOOL hasSubmenu;`
- `@property (nullable, strong) NSMenu *submenu;`
- `@property (nullable, readonly, assign) NSMenuItem *parentItem API_AVAILABLE(macos(10.6));`
- `@property (copy) NSString *title;`
- `@property (nullable, copy) NSAttributedString *attributedTitle;`
- `@property (copy, nullable) NSString *subtitle API_AVAILABLE(macos(14.4));`
- `@property (getter=isSeparatorItem, readonly) BOOL separatorItem;`
- `@property (getter=isSectionHeader, readonly) BOOL sectionHeader API_AVAILABLE(macos(14.0));`
- `@property (copy) NSString *keyEquivalent;`
- `@property NSEventModifierFlags keyEquivalentModifierMask;`
- `@property (readonly, copy) NSString *userKeyEquivalent;`
- `@property BOOL allowsKeyEquivalentWhenHidden API_AVAILABLE(macos(10.13));`
- `@property BOOL allowsAutomaticKeyEquivalentLocalization API_AVAILABLE(macos(12.0));`
- `@property BOOL allowsAutomaticKeyEquivalentMirroring API_AVAILABLE(macos(12.0));`
- `@property (nullable, strong) NSImage *image;`
- `@property NSControlStateValue state;`
- `@property (null_resettable, strong) NSImage *onStateImage;`
- `@property (nullable, strong) NSImage *offStateImage;`
- `@property (null_resettable, strong) NSImage *mixedStateImage;`
- `@property (getter=isEnabled) BOOL enabled;`
- `@property (getter=isAlternate) BOOL alternate;`
- `@property NSInteger indentationLevel;`
- `@property (nullable, weak) id target;`
- `@property (nullable) SEL action;`
- `@property NSInteger tag;`
- `@property (nullable, strong) id representedObject;`
- `@property (nullable, strong) NSView *view API_AVAILABLE(macos(10.5));`
- `@property (getter=isHighlighted, readonly) BOOL highlighted API_AVAILABLE(macos(10.5));`
- `@property (getter=isHidden) BOOL hidden API_AVAILABLE(macos(10.5));`
- `@property (getter=isHiddenOrHasHiddenAncestor, readonly) BOOL hiddenOrHasHiddenAncestor API_AVAILABLE(macos(10.5));`
- `@property (nullable, copy) NSString *toolTip;`
- `@property (nullable, copy) NSMenuItemBadge *badge API_AVAILABLE(macos(14.0));`

## class NSMenuItemBadge

```objc
@interface NSMenuItemBadge : NSObject <NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSMenuItemBadge.h`

- `+ (instancetype)updatesWithCount:(NSInteger)itemCount NS_SWIFT_NAME(updates(count:));`
- `+ (instancetype)newItemsWithCount:(NSInteger)itemCount NS_SWIFT_NAME(newItems(count:));`
- `+ (instancetype)alertsWithCount:(NSInteger)itemCount NS_SWIFT_NAME(alerts(count:));`
- `- (instancetype)initWithCount:(NSInteger)itemCount type:(NSMenuItemBadgeType)type NS_SWIFT_UNAVAILABLE("Use updates(count:), newItems(count:), or alerts(count:) instead.");`
- `- (instancetype)initWithCount:(NSInteger)itemCount NS_SWIFT_NAME(init(count:));`
- `- (instancetype)initWithString:(NSString *)string NS_SWIFT_NAME(init(string:));`
- `- (instancetype)init NS_UNAVAILABLE;`
- `@property (readonly) NSInteger itemCount;`
- `@property (readonly) NSMenuItemBadgeType type;`
- `@property (readonly, nullable) NSString *stringValue;`

## class NSMenuItemCell

```objc
@interface NSMenuItemCell : NSButtonCell
```
- Inherits from: `NSButtonCell`
- Declared in: `NSMenuItemCell.h`

- `- (instancetype)initTextCell:(NSString *)string NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)calcSize;`
- `- (NSRect)stateImageRectForBounds:(NSRect)cellFrame;`
- `- (NSRect)titleRectForBounds:(NSRect)cellFrame;`
- `- (NSRect)keyEquivalentRectForBounds:(NSRect)cellFrame;`
- `- (void)drawSeparatorItemWithFrame:(NSRect)cellFrame inView:(NSView *)controlView;`
- `- (void)drawStateImageWithFrame:(NSRect)cellFrame inView:(NSView *)controlView;`
- `- (void)drawImageWithFrame:(NSRect)cellFrame inView:(NSView *)controlView;`
- `- (void)drawTitleWithFrame:(NSRect)cellFrame inView:(NSView *)controlView;`
- `- (void)drawKeyEquivalentWithFrame:(NSRect)cellFrame inView:(NSView *)controlView;`
- `- (void)drawBorderAndBackgroundWithFrame:(NSRect)cellFrame inView:(NSView *)controlView;`
- `@property (nullable, strong) NSMenuItem *menuItem;`
- `@property BOOL needsSizing;`
- `@property BOOL needsDisplay;`
- `@property (readonly) CGFloat stateImageWidth;`
- `@property (readonly) CGFloat imageWidth;`
- `@property (readonly) CGFloat titleWidth;`
- `@property (readonly) CGFloat keyEquivalentWidth;`
- `@property NSInteger tag;`

## class NSMenuToolbarItem

```objc
@interface NSMenuToolbarItem : NSToolbarItem
```
- Inherits from: `NSToolbarItem`
- Declared in: `NSMenuToolbarItem.h`

- `@property (strong) NSMenu *menu API_UNAVAILABLE(ios);`
- `@property BOOL showsIndicator;`

## class NSMovie

```objc
@interface NSMovie : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSMovie.h`

- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)init NS_DESIGNATED_INITIALIZER API_DEPRECATED("As of macOS 10.15 this method always returns nil.", macos(10.0,10.5));`
- `- (nullable instancetype)initWithMovie:(QTMovie *)movie NS_DESIGNATED_INITIALIZER API_DEPRECATED("As of macOS 10.15 this method always returns nil.", macos(10.0,10.5));`
- `- (nullable QTMovie *)QTMovie API_DEPRECATED("As of macOS 10.15 this method always returns nil.", macos(10.0,10.5));`

## class NSMutableFontCollection

```objc
@interface NSMutableFontCollection : NSFontCollection
```
- Inherits from: `NSFontCollection`
- Declared in: `NSFontCollection.h`

- `+ (NSMutableFontCollection *)fontCollectionWithDescriptors:(NSArray<NSFontDescriptor *> *)queryDescriptors;`
- `+ (NSMutableFontCollection *)fontCollectionWithLocale:(NSLocale *)locale;`
- `+ (nullable NSMutableFontCollection *)fontCollectionWithName:(NSFontCollectionName)name;`
- `+ (nullable NSMutableFontCollection *)fontCollectionWithName:(NSFontCollectionName)name visibility:(NSFontCollectionVisibility)visibility;`
- `- (void)addQueryForDescriptors:(NSArray<NSFontDescriptor *> *)descriptors;`
- `- (void)removeQueryForDescriptors:(NSArray<NSFontDescriptor *> *)descriptors;`
- `@property (class, readonly, copy) NSMutableFontCollection *fontCollectionWithAllAvailableDescriptors;`
- `@property (nullable, copy) NSArray<NSFontDescriptor *> *queryDescriptors;`
- `@property (nullable, copy) NSArray<NSFontDescriptor *> *exclusionDescriptors;`

## class NSMutableParagraphStyle

```objc
@interface NSMutableParagraphStyle : NSParagraphStyle
```
- Inherits from: `NSParagraphStyle`
- Declared in: `NSParagraphStyle.h`

- `- (void)addTabStop:(NSTextTab *)anObject API_AVAILABLE(macos(10.0), ios(9.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `- (void)removeTabStop:(NSTextTab *)anObject API_AVAILABLE(macos(10.0), ios(9.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `- (void)setParagraphStyle:(NSParagraphStyle *)obj API_AVAILABLE(macos(10.0), ios(9.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `@property CGFloat lineSpacing;`
- `@property CGFloat paragraphSpacing;`
- `@property CGFloat firstLineHeadIndent;`
- `@property CGFloat headIndent;`
- `@property CGFloat tailIndent;`
- `@property NSLineBreakMode lineBreakMode;`
- `@property CGFloat minimumLineHeight;`
- `@property CGFloat maximumLineHeight;`
- `@property NSWritingDirection baseWritingDirection;`
- `@property CGFloat lineHeightMultiple;`
- `@property CGFloat paragraphSpacingBefore;`
- `@property float hyphenationFactor;`
- `@property (readwrite) BOOL usesDefaultHyphenation API_AVAILABLE(macos(12.0), ios(15.0), tvos(15.0), watchos(8.0), visionos(1.0));`
- `@property (null_resettable, copy) NSArray<NSTextTab *> *tabStops API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `@property CGFloat defaultTabInterval API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `@property BOOL allowsDefaultTighteningForTruncation API_AVAILABLE(macos(10.11), ios(9.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `@property NSLineBreakStrategy lineBreakStrategy API_AVAILABLE(macos(10.11), ios(9.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `@property (NS_NONATOMIC_IOSONLY, copy) NSArray<NSTextList *> *textLists API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`

## class NSNib

```objc
@interface NSNib : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSNib.h`

- `- (nullable instancetype)initWithNibNamed:(NSNibName)nibName bundle:(nullable NSBundle *)bundle;`
- `- (instancetype)initWithNibData:(NSData *)nibData bundle:(nullable NSBundle *)bundle API_AVAILABLE(macos(10.8));`
- `- (BOOL)instantiateWithOwner:(nullable id)owner topLevelObjects:(NSArray * _Nullable * _Nullable)topLevelObjects API_AVAILABLE(macos(10.8));`

## class NSNibConnector

```objc
@interface NSNibConnector : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSNibConnector.h`

- `- (void)replaceObject:(id)oldObject withObject:(id)newObject;`
- `- (void)establishConnection;`
- `@property (nullable, weak) id source;`
- `@property (nullable, weak) id destination;`
- `@property (copy) NSString *label;`

## class NSNibControlConnector

```objc
@interface NSNibControlConnector : NSNibConnector
```
- Inherits from: `NSNibConnector`
- Declared in: `NSNibControlConnector.h`

- `- (void)establishConnection;`

## class NSNibOutletConnector

```objc
@interface NSNibOutletConnector : NSNibConnector
```
- Inherits from: `NSNibConnector`
- Declared in: `NSNibOutletConnector.h`

- `- (void)establishConnection;`

## class NSObjectController

```objc
@interface NSObjectController : NSController
```
- Inherits from: `NSController`
- Declared in: `NSObjectController.h`

- `- (instancetype)initWithContent:(nullable id)content NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)prepareContent;`
- `- (id)newObject;`
- `- (void)addObject:(id)object;`
- `- (void)removeObject:(id)object;`
- `- (IBAction)add:(nullable id)sender;`
- `- (IBAction)remove:(nullable id)sender;`
- `- (BOOL)validateUserInterfaceItem:(id <NSValidatedUserInterfaceItem>)item;`
- `@property (nullable, strong) id content;`
- `@property (readonly, strong) id selection;`
- `@property (readonly, copy) NSArray *selectedObjects;`
- `@property BOOL automaticallyPreparesContent;`
- `@property (null_resettable, assign) Class objectClass;`
- `@property (getter=isEditable) BOOL editable;`
- `@property (readonly) BOOL canAdd;`
- `@property (readonly) BOOL canRemove;`

## class NSOpenGLContext

```objc
@interface NSOpenGLContext : NSObject <NSLocking>
```
- Inherits from: `NSObject`
- Adopts: `NSLocking`
- Declared in: `NSOpenGL.h`

- `- (nullable instancetype)initWithFormat:(NSOpenGLPixelFormat *)format shareContext:(nullable NSOpenGLContext *)share;`
- `- (nullable NSOpenGLContext *)initWithCGLContextObj:(CGLContextObj)context API_AVAILABLE(macos(10.6));`
- `- (void)setView:(nullable NSView *)view NS_SWIFT_UI_ACTOR API_DEPRECATED("Use NSOpenGLView to provide OpenGL content in a Cocoa app.", macos(10.0,10.14));`
- `- (void)setFullScreen API_DEPRECATED("Use a fullscreen NSOpenGLView instead", macos(10.0,10.7));`
- `- (void)setOffScreen:(void *)baseaddr width:(GLsizei)width height:(GLsizei)height rowbytes:(GLint)rowbytes API_DEPRECATED("", macos(10.0,10.7));`
- `- (void)clearDrawable;`
- `- (void)update NS_SWIFT_UI_ACTOR;`
- `- (void)flushBuffer;`
- `- (void)makeCurrentContext;`
- `+ (void)clearCurrentContext;`
- `- (void)copyAttributesFromContext:(NSOpenGLContext *)context withMask:(GLbitfield)mask API_DEPRECATED("", macos(10.0,10.8));`
- `- (void)setValues:(const GLint *)vals forParameter:(NSOpenGLContextParameter)param;`
- `- (void)getValues:(GLint *)vals forParameter:(NSOpenGLContextParameter)param;`
- `- (void)createTexture:(GLenum)target fromView:(NSView *)view internalFormat:(GLenum)format API_DEPRECATED("", macos(10.2,10.8));`
- `@property (readonly, strong) NSOpenGLPixelFormat *pixelFormat API_AVAILABLE(macos(10.10));`
- `@property (nullable, weak) NSView *view NS_SWIFT_UI_ACTOR API_DEPRECATED("", macos(10.0,10.14));`
- `@property (class, readonly, nullable, strong) NSOpenGLContext *currentContext;`
- `@property GLint currentVirtualScreen;`
- `@property (nullable, readonly) CGLContextObj CGLContextObj NS_RETURNS_INNER_POINTER;`

## class NSOpenGLLayer

```objc
@interface NSOpenGLLayer : CAOpenGLLayer
```
- Inherits from: `CAOpenGLLayer`
- Declared in: `NSOpenGLLayer.h`

- `- (NSOpenGLPixelFormat *)openGLPixelFormatForDisplayMask:(uint32_t)mask;`
- `- (NSOpenGLContext *)openGLContextForPixelFormat:(NSOpenGLPixelFormat *)pixelFormat;`
- `- (BOOL)canDrawInOpenGLContext:(NSOpenGLContext *)context pixelFormat:(NSOpenGLPixelFormat *)pixelFormat forLayerTime:(CFTimeInterval)t displayTime:(const CVTimeStamp *)ts;`
- `- (void)drawInOpenGLContext:(NSOpenGLContext *)context pixelFormat:(NSOpenGLPixelFormat *)pixelFormat forLayerTime:(CFTimeInterval)t displayTime:(const CVTimeStamp *)ts;`
- `@property (nullable, weak) NSView *view;`
- `@property (nullable, strong) NSOpenGLPixelFormat *openGLPixelFormat;`
- `@property (nullable, strong) NSOpenGLContext *openGLContext;`

## class NSOpenGLPixelBuffer

```objc
@interface NSOpenGLPixelBuffer : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSOpenGL.h`

- `- (nullable instancetype)initWithTextureTarget:(GLenum)target textureInternalFormat:(GLenum)format textureMaxMipMapLevel:(GLint)maxLevel pixelsWide:(GLsizei)pixelsWide pixelsHigh:(GLsizei)pixelsHigh API_DEPRECATED("", macos(10.2,10.7));`
- `- (nullable NSOpenGLPixelBuffer *)initWithCGLPBufferObj:(CGLPBufferObj)pbuffer API_DEPRECATED("", macos(10.6,10.7));`
- `@property (nullable, readonly) CGLPBufferObj CGLPBufferObj NS_RETURNS_INNER_POINTER API_AVAILABLE(macos(10.6)) API_DEPRECATED("", macos(10.6,10.7));`
- `@property (readonly) GLsizei pixelsWide API_DEPRECATED("", macos(10.2,10.7));`
- `@property (readonly) GLsizei pixelsHigh API_DEPRECATED("", macos(10.2,10.7));`
- `@property (readonly) GLenum textureTarget API_DEPRECATED("", macos(10.2,10.7));`
- `@property (readonly) GLenum textureInternalFormat API_DEPRECATED("", macos(10.2,10.7));`
- `@property (readonly) GLint textureMaxMipMapLevel API_DEPRECATED("", macos(10.2,10.7));`

## class NSOpenGLPixelFormat

```objc
@interface NSOpenGLPixelFormat : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSOpenGL.h`

- `- (nullable NSOpenGLPixelFormat *)initWithCGLPixelFormatObj:(CGLPixelFormatObj)format API_AVAILABLE(macos(10.6)) NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithAttributes:(const NSOpenGLPixelFormatAttribute *)attribs;`
- `- (nullable id)initWithData:(null_unspecified NSData*)attribs API_DEPRECATED("Use -initWithAttributes: instead", macos(10.0,10.6));`
- `- (null_unspecified NSData*)attributes API_DEPRECATED("", macos(10.0,10.6));`
- `- (void)setAttributes:(null_unspecified NSData*)attribs API_DEPRECATED("", macos(10.0,10.6));`
- `- (void)getValues:(GLint *)vals forAttribute:(NSOpenGLPixelFormatAttribute)attrib forVirtualScreen:(GLint)screen;`
- `@property (readonly) GLint numberOfVirtualScreens;`
- `@property (nullable, readonly) CGLPixelFormatObj CGLPixelFormatObj NS_RETURNS_INNER_POINTER;`

## class NSOpenGLView

```objc
@interface NSOpenGLView : NSView
```
- Inherits from: `NSView`
- Declared in: `NSOpenGLView.h`

- `+ (NSOpenGLPixelFormat*)defaultPixelFormat;`
- `- (nullable instancetype)initWithFrame:(NSRect)frameRect pixelFormat:(nullable NSOpenGLPixelFormat*)format;`
- `- (void)clearGLContext;`
- `- (void)update NS_REQUIRES_SUPER;`
- `- (void)reshape NS_REQUIRES_SUPER;`
- `- (void)prepareOpenGL NS_REQUIRES_SUPER;`
- `@property (nullable, strong) NSOpenGLContext *openGLContext;`
- `@property (nullable, strong) NSOpenGLPixelFormat *pixelFormat;`
- `@property BOOL wantsBestResolutionOpenGLSurface NS_OPENGL_DEPRECATED(10.7, 10.14);`
- `@property BOOL wantsExtendedDynamicRangeOpenGLSurface NS_OPENGL_DEPRECATED(10.11, 10.14);`

## class NSOpenPanel

```objc
@interface NSOpenPanel : NSSavePanel
```
- Inherits from: `NSSavePanel`
- Declared in: `NSOpenPanel.h`

- `+ (NSOpenPanel *)openPanel;`
- `@property (readonly, copy) NSArray<NSURL *> *URLs;`
- `@property BOOL resolvesAliases;`
- `@property BOOL canChooseDirectories;`
- `@property BOOL allowsMultipleSelection;`
- `@property BOOL canChooseFiles;`
- `@property BOOL canResolveUbiquitousConflicts API_AVAILABLE(macos(10.10));`
- `@property BOOL canDownloadUbiquitousContents API_AVAILABLE(macos(10.10));`
- `@property (getter=isAccessoryViewDisclosed) BOOL accessoryViewDisclosed API_AVAILABLE(macos(10.11));`

## class NSOutlineView

```objc
@interface NSOutlineView : NSTableView <NSAccessibilityOutline>
```
- Inherits from: `NSTableView`
- Adopts: `NSAccessibilityOutline`
- Declared in: `NSOutlineView.h`

- `- (BOOL)isExpandable:(nullable id)item;`
- `- (NSInteger)numberOfChildrenOfItem:(nullable id)item API_AVAILABLE(macos(10.10));`
- `- (nullable id)child:(NSInteger)index ofItem:(nullable id)item API_AVAILABLE(macos(10.10));`
- `- (void)expandItem:(nullable id)item expandChildren:(BOOL)expandChildren;`
- `- (void)expandItem:(nullable id)item;`
- `- (void)collapseItem:(nullable id)item collapseChildren:(BOOL)collapseChildren;`
- `- (void)collapseItem:(nullable id)item;`
- `- (void)reloadItem:(nullable id)item reloadChildren:(BOOL)reloadChildren;`
- `- (void)reloadItem:(nullable id)item;`
- `- (nullable id)parentForItem:(nullable id)item;`
- `- (NSInteger)childIndexForItem:(id)item API_AVAILABLE(macos(10.11));`
- `- (nullable id)itemAtRow:(NSInteger)row;`
- `- (NSInteger)rowForItem:(nullable id)item;`
- `- (NSInteger)levelForItem:(nullable id)item;`
- `- (NSInteger)levelForRow:(NSInteger)row;`
- `- (BOOL)isItemExpanded:(nullable id)item;`
- `- (NSRect)frameOfOutlineCellAtRow:(NSInteger)row API_AVAILABLE(macos(10.5));`
- `- (void)setDropItem:(nullable id)item dropChildIndex:(NSInteger)index;`
- `- (BOOL)shouldCollapseAutoExpandedItemsForDeposited:(BOOL)deposited;`
- `- (void)insertItemsAtIndexes:(NSIndexSet *)indexes inParent:(nullable id)parent withAnimation:(NSTableViewAnimationOptions)animationOptions API_AVAILABLE(macos(10.7));`
- `- (void)removeItemsAtIndexes:(NSIndexSet *)indexes inParent:(nullable id)parent withAnimation:(NSTableViewAnimationOptions)animationOptions API_AVAILABLE(macos(10.7));`
- `- (void)moveItemAtIndex:(NSInteger)fromIndex inParent:(nullable id)oldParent toIndex:(NSInteger)toIndex inParent:(nullable id)newParent API_AVAILABLE(macos(10.7));`
- `- (void)insertRowsAtIndexes:(NSIndexSet *)indexes withAnimation:(NSTableViewAnimationOptions)animationOptions UNAVAILABLE_ATTRIBUTE;`
- `- (void)removeRowsAtIndexes:(NSIndexSet *)indexes withAnimation:(NSTableViewAnimationOptions)animationOptions UNAVAILABLE_ATTRIBUTE;`
- `- (void)moveRowAtIndex:(NSInteger)oldIndex toIndex:(NSInteger)newIndex UNAVAILABLE_ATTRIBUTE;`
- `@property (nullable, weak) id <NSOutlineViewDelegate> delegate;`
- `@property (nullable, weak) id <NSOutlineViewDataSource> dataSource;`
- `@property (nullable, assign) NSTableColumn *outlineTableColumn;`
- `@property CGFloat indentationPerLevel;`
- `@property BOOL indentationMarkerFollowsCell;`
- `@property BOOL autoresizesOutlineColumn;`
- `@property BOOL autosaveExpandedItems;`
- `@property NSUserInterfaceLayoutDirection userInterfaceLayoutDirection API_AVAILABLE(macos(10.7));`
- `@property BOOL stronglyReferencesItems API_AVAILABLE(macos(10.12));`

## class NSPDFImageRep

```objc
@interface NSPDFImageRep : NSImageRep
```
- Inherits from: `NSImageRep`
- Declared in: `NSPDFImageRep.h`

- `+ (nullable instancetype)imageRepWithData:(NSData *)pdfData;`
- `- (nullable instancetype)initWithData:(NSData *)pdfData;`
- `@property (readonly, strong) NSData *PDFRepresentation;`
- `@property (readonly) NSRect bounds;`
- `@property NSInteger currentPage;`
- `@property (readonly) NSInteger pageCount;`

## class NSPDFInfo

```objc
@interface NSPDFInfo : NSObject <NSCopying, NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSCoding`
- Declared in: `NSPDFInfo.h`

- `@property (copy, nullable) NSURL *URL;`
- `@property (getter=isFileExtensionHidden) BOOL fileExtensionHidden;`
- `@property (copy) NSArray<NSString *> *tagNames;`
- `@property NSPaperOrientation orientation;`
- `@property NSSize paperSize;`
- `@property (readonly) NSMutableDictionary<NSPrintInfoAttributeKey, id> *attributes;`

## class NSPDFPanel

```objc
@interface NSPDFPanel : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSPDFPanel.h`

- `+ (NSPDFPanel *)panel;`
- `- (void)beginSheetWithPDFInfo:(NSPDFInfo *)pdfInfo modalForWindow:(nullable NSWindow *)docWindow completionHandler:(void (^)(NSInteger))completionHandler;`
- `@property (nullable, strong) NSViewController *accessoryController;`
- `@property NSPDFPanelOptions options;`
- `@property (copy) NSString *defaultFileName;`

## class NSPICTImageRep

```objc
@interface NSPICTImageRep : NSImageRep
```
- Inherits from: `NSImageRep`
- Declared in: `NSPICTImageRep.h`

- `+ (nullable instancetype)imageRepWithData:(NSData *)pictData;`
- `- (nullable instancetype)initWithData:(NSData *)pictData;`
- `@property (readonly, copy) NSData *PICTRepresentation;`
- `@property (readonly) NSRect boundingBox;`

## class NSPageController

```objc
@interface NSPageController : NSViewController <NSAnimatablePropertyContainer, NSCoding>
```
- Inherits from: `NSViewController`
- Adopts: `NSAnimatablePropertyContainer, NSCoding`
- Declared in: `NSPageController.h`

- `- (void)navigateForwardToObject:(id)object;`
- `- (void)completeTransition;`
- `- (IBAction)navigateBack:(nullable id)sender;`
- `- (IBAction)navigateForward:(nullable id)sender;`
- `- (IBAction)takeSelectedIndexFrom:(nullable id)sender;`
- `@property (nullable, weak) IBOutlet id<NSPageControllerDelegate> delegate;`
- `@property (nullable, readonly, strong) NSViewController *selectedViewController;`
- `@property NSPageControllerTransitionStyle transitionStyle;`
- `@property (copy) NSArray *arrangedObjects;`
- `@property NSInteger selectedIndex;`

## class NSPageLayout

```objc
@interface NSPageLayout : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSPageLayout.h`

- `+ (NSPageLayout *)pageLayout;`
- `- (void)addAccessoryController:(NSViewController *)accessoryController API_AVAILABLE(macos(10.5));`
- `- (void)removeAccessoryController:(NSViewController *)accessoryController API_AVAILABLE(macos(10.5));`
- `- (void)beginSheetUsingPrintInfo:(NSPrintInfo *)printInfo onWindow:(NSWindow *)parentWindow completionHandler:(void (^_Nullable)(NSPageLayoutResult result))handler API_AVAILABLE(macos(14.0));`
- `- (void)beginSheetWithPrintInfo:(NSPrintInfo *)printInfo modalForWindow:(NSWindow *)docWindow delegate:(nullable id)delegate didEndSelector:(nullable SEL)didEndSelector contextInfo:(nullable void *)contextInfo API_DEPRECATED_WITH_REPLACEMENT("This method will be deprecated in a future release. Use -[NSPageLayout beginSheetUsingPrintInfo:onWindow:completionHandler:] instead.", macos(10.0, API_TO_BE_DEPRECATED));`
- `- (NSInteger)runModalWithPrintInfo:(NSPrintInfo *)printInfo;`
- `- (NSInteger)runModal;`
- `@property (readonly, copy) NSArray<__kindof NSViewController *> *accessoryControllers API_AVAILABLE(macos(10.5));`
- `@property (nullable, readonly, strong) NSPrintInfo *printInfo;`

## class NSPanGestureRecognizer

```objc
@interface NSPanGestureRecognizer : NSGestureRecognizer <NSCoding>
```
- Inherits from: `NSGestureRecognizer`
- Adopts: `NSCoding`
- Declared in: `NSPanGestureRecognizer.h`

- `- (NSPoint)translationInView:(nullable NSView *)view;`
- `- (void)setTranslation:(NSPoint)translation inView:(nullable NSView *)view;`
- `- (NSPoint)velocityInView:(nullable NSView*)view;`
- `@property NSUInteger buttonMask;`
- `@property NSInteger numberOfTouchesRequired API_AVAILABLE(macos(10.12.2));`

## class NSPanel

```objc
@interface NSPanel : NSWindow
```
- Inherits from: `NSWindow`
- Declared in: `NSPanel.h`

- `@property (getter=isFloatingPanel) BOOL floatingPanel;`
- `@property BOOL becomesKeyOnlyIfNeeded;`
- `@property BOOL worksWhenModal;`

## class NSParagraphStyle

```objc
@interface NSParagraphStyle : NSObject <NSCopying, NSMutableCopying, NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSMutableCopying, NSSecureCoding`
- Declared in: `NSParagraphStyle.h`

- `+ (NSWritingDirection)defaultWritingDirectionForLanguage:(nullable NSString *)languageName;`
- `@property (class, readonly, copy) NSParagraphStyle *defaultParagraphStyle;`
- `@property (readonly) CGFloat lineSpacing;`
- `@property (readonly) CGFloat paragraphSpacing;`
- `@property (readonly) CGFloat headIndent;`
- `@property (readonly) CGFloat tailIndent;`
- `@property (readonly) CGFloat firstLineHeadIndent;`
- `@property (readonly) CGFloat minimumLineHeight;`
- `@property (readonly) CGFloat maximumLineHeight;`
- `@property (readonly) NSLineBreakMode lineBreakMode;`
- `@property (readonly) NSWritingDirection baseWritingDirection;`
- `@property (readonly) CGFloat lineHeightMultiple;`
- `@property (readonly) CGFloat paragraphSpacingBefore;`
- `@property (readonly) float hyphenationFactor;`
- `@property (readonly) BOOL usesDefaultHyphenation API_AVAILABLE(macos(12.0), ios(15.0), tvos(15.0), watchos(8.0), visionos(1.0));`
- `@property (readonly,copy) NSArray<NSTextTab *> *tabStops API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `@property (readonly) CGFloat defaultTabInterval API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `@property (readonly, copy) NSArray<NSTextList *> *textLists API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `@property (readonly) BOOL allowsDefaultTighteningForTruncation API_AVAILABLE(macos(10.11), ios(9.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `@property (readonly) NSLineBreakStrategy lineBreakStrategy API_AVAILABLE(macos(10.11), ios(9.0), tvos(9.0), watchos(2.0), visionos(1.0));`

## class NSPasteboard

```objc
@interface NSPasteboard : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSPasteboard.h`

- `+ (NSPasteboard *)pasteboardWithName:(NSPasteboardName)name;`
- `+ (NSPasteboard *)pasteboardWithUniqueName;`
- `- (oneway void)releaseGlobally;`
- `- (NSInteger)prepareForNewContentsWithOptions:(NSPasteboardContentsOptions)options API_AVAILABLE(macos(10.12));`
- `- (NSInteger)clearContents API_AVAILABLE(macos(10.6));`
- `- (BOOL)writeObjects:(NSArray<id<NSPasteboardWriting>> *)objects API_AVAILABLE(macos(10.6));`
- `- (nullable NSArray *)readObjectsForClasses:(NSArray<Class> *)classArray options:(nullable NSDictionary<NSPasteboardReadingOptionKey, id> *)options API_AVAILABLE(macos(10.6));`
- `- (NSUInteger)indexOfPasteboardItem:(NSPasteboardItem *)pasteboardItem API_AVAILABLE(macos(10.6));`
- `- (BOOL)canReadItemWithDataConformingToTypes:(NSArray<NSString *> *)types API_AVAILABLE(macos(10.6));`
- `- (BOOL)canReadObjectForClasses:(NSArray<Class> *)classArray options:(nullable NSDictionary<NSPasteboardReadingOptionKey, id> *)options API_AVAILABLE(macos(10.6));`
- `- (NSInteger)declareTypes:(NSArray<NSPasteboardType> *)newTypes owner:(nullable id)newOwner;`
- `- (NSInteger)addTypes:(NSArray<NSPasteboardType> *)newTypes owner:(nullable id)newOwner;`
- `- (nullable NSPasteboardType)availableTypeFromArray:(NSArray<NSPasteboardType> *)types;`
- `- (BOOL)setData:(nullable NSData *)data forType:(NSPasteboardType)dataType;`
- `- (BOOL)setPropertyList:(id)plist forType:(NSPasteboardType)dataType;`
- `- (BOOL)setString:(NSString *)string forType:(NSPasteboardType)dataType;`
- `- (nullable NSData *)dataForType:(NSPasteboardType)dataType;`
- `- (nullable id)propertyListForType:(NSPasteboardType)dataType;`
- `- (nullable NSString *)stringForType:(NSPasteboardType)dataType;`
- `- (void)detectPatternsForPatterns:(NSSet<NSPasteboardDetectionPattern> *)patterns completionHandler:(void(^)(NSSet<NSPasteboardDetectionPattern> * _Nullable detectedPatterns, NSError * _Nullable error))completionHandler NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(15.4));`
- `- (void)detectValuesForPatterns:(NSSet<NSPasteboardDetectionPattern> *)patterns completionHandler:(void(^)(NSDictionary<NSPasteboardDetectionPattern, id> * _Nullable detectedValues, NSError * _Nullable error))completionHandler NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(15.4));`
- `- (void)detectMetadataForTypes:(NSSet<NSPasteboardMetadataType> *)types completionHandler:(void(^)(NSDictionary<NSPasteboardMetadataType, id> * _Nullable detectedMetadata, NSError * _Nullable error))completionHandler NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(15.4));`
- `@property (class, readonly, strong) NSPasteboard *generalPasteboard;`
- `@property (readonly, copy) NSPasteboardName name;`
- `@property (readonly) NSInteger changeCount;`
- `@property (readonly, assign) NSPasteboardAccessBehavior accessBehavior API_AVAILABLE(macos(15.4));`
- `@property (nullable, readonly, copy) NSArray<NSPasteboardItem *> *pasteboardItems API_AVAILABLE(macos(10.6));`
- `@property (nullable, readonly, copy) NSArray<NSPasteboardType> *types;`

## class NSPasteboardItem

```objc
@interface NSPasteboardItem : NSObject <NSPasteboardWriting, NSPasteboardReading>
```
- Inherits from: `NSObject`
- Adopts: `NSPasteboardWriting, NSPasteboardReading`
- Declared in: `NSPasteboardItem.h`

- `- (nullable NSPasteboardType)availableTypeFromArray:(NSArray<NSPasteboardType> *)types;`
- `- (BOOL)setDataProvider:(id<NSPasteboardItemDataProvider>)dataProvider forTypes:(NSArray<NSPasteboardType> *)types;`
- `- (BOOL)setData:(NSData *)data forType:(NSPasteboardType)type;`
- `- (BOOL)setString:(NSString *)string forType:(NSPasteboardType)type;`
- `- (BOOL)setPropertyList:(id)propertyList forType:(NSPasteboardType)type;`
- `- (nullable NSData *)dataForType:(NSPasteboardType)type;`
- `- (nullable NSString *)stringForType:(NSPasteboardType)type;`
- `- (nullable id)propertyListForType:(NSPasteboardType)type;`
- `- (void)detectPatternsForPatterns:(NSSet<NSPasteboardDetectionPattern> *)patterns completionHandler:(void(^)(NSSet<NSPasteboardDetectionPattern> * _Nullable detectedPatterns, NSError * _Nullable error))completionHandler NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(15.4));`
- `- (void)detectValuesForPatterns:(NSSet<NSPasteboardDetectionPattern> *)patterns completionHandler:(void(^)(NSDictionary<NSPasteboardDetectionPattern, id> * _Nullable detectedValues, NSError * _Nullable error))completionHandler NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(15.4));`
- `- (void)detectMetadataForTypes:(NSSet<NSPasteboardMetadataType> *)types completionHandler:(void(^)(NSDictionary<NSPasteboardMetadataType, id> * _Nullable detectedMetadata, NSError * _Nullable error))completionHandler NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(15.4));`
- `@property (readonly, copy) NSArray<NSPasteboardType> *types;`

## class NSPathCell

```objc
@interface NSPathCell : NSActionCell <NSMenuItemValidation, NSOpenSavePanelDelegate>
```
- Inherits from: `NSActionCell`
- Adopts: `NSMenuItemValidation, NSOpenSavePanelDelegate`
- Declared in: `NSPathCell.h`

- `- (void)setObjectValue:(nullable id <NSCopying>)obj;`
- `- (NSRect)rectOfPathComponentCell:(NSPathComponentCell *)cell withFrame:(NSRect)frame inView:(NSView *)view;`
- `- (nullable NSPathComponentCell *)pathComponentCellAtPoint:(NSPoint)point withFrame:(NSRect)frame inView:(NSView *)view;`
- `- (void)mouseEntered:(NSEvent *)event withFrame:(NSRect)frame inView:(NSView *)view;`
- `- (void)mouseExited:(NSEvent *)event withFrame:(NSRect)frame inView:(NSView *)view;`
- `@property NSPathStyle pathStyle;`
- `@property (nullable, copy) NSURL *URL;`
- `@property (nullable, copy) NSArray<NSString *> *allowedTypes;`
- `@property (nullable, weak) id<NSPathCellDelegate> delegate;`
- `@property (class, readonly) Class pathComponentCellClass;`
- `@property (copy) NSArray<__kindof NSPathComponentCell *> *pathComponentCells;`
- `@property (nullable, readonly, strong) NSPathComponentCell *clickedPathComponentCell;`
- `@property (nullable) SEL doubleAction;`
- `@property (nullable, copy) NSColor *backgroundColor;`
- `@property (nullable, copy) NSString *placeholderString;`
- `@property (nullable, copy) NSAttributedString *placeholderAttributedString;`

## class NSPathComponentCell

```objc
@interface NSPathComponentCell : NSTextFieldCell
```
- Inherits from: `NSTextFieldCell`
- Declared in: `NSPathComponentCell.h`

- `@property (nullable, strong) NSImage *image;`
- `@property (nullable, copy) NSURL *URL;`

## class NSPathControl

```objc
@interface NSPathControl : NSControl
```
- Inherits from: `NSControl`
- Declared in: `NSPathControl.h`

- `- (void)setDraggingSourceOperationMask:(NSDragOperation)mask forLocal:(BOOL)isLocal;`
- `@property(getter=isEditable) BOOL editable API_AVAILABLE(macos(10.10));`
- `@property(nullable, copy) NSArray<NSString *> *allowedTypes API_AVAILABLE(macos(10.10));`
- `@property(nullable, copy) NSString *placeholderString API_AVAILABLE(macos(10.10));`
- `@property(nullable, copy) NSAttributedString *placeholderAttributedString API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSURL *URL;`
- `@property (nullable) SEL doubleAction;`
- `@property NSPathStyle pathStyle;`
- `@property (nullable, readonly) NSPathControlItem *clickedPathItem API_AVAILABLE(macos(10.10));`
- `@property (copy) NSArray<NSPathControlItem *> *pathItems API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSColor *backgroundColor;`
- `@property (nullable, weak) id <NSPathControlDelegate> delegate;`
- `@property (nullable, strong) NSMenu *menu;`

## class NSPathControlItem

```objc
@interface NSPathControlItem : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSPathControlItem.h`

- `@property(copy) NSString *title;`
- `@property(copy) NSAttributedString *attributedTitle;`
- `@property (nullable, strong) NSImage *image;`
- `@property (nullable, readonly) NSURL *URL;`

## class NSPersistentDocument

```objc
@interface NSPersistentDocument : NSDocument
```
- Inherits from: `NSDocument`
- Declared in: `NSPersistentDocument.h`

- `- (BOOL)configurePersistentStoreCoordinatorForURL:(NSURL *)url ofType:(NSString *)fileType modelConfiguration:(nullable NSString *)configuration storeOptions:(nullable NSDictionary<NSString *, id> *)storeOptions error:(NSError **)error API_AVAILABLE(macos(10.5));`
- `- (NSString *)persistentStoreTypeForFileType:(NSString *)fileType;`
- `- (BOOL)writeToURL:(NSURL *)absoluteURL ofType:(NSString *)typeName forSaveOperation:(NSSaveOperationType)saveOperation originalContentsURL:(nullable NSURL *)absoluteOriginalContentsURL error:(NSError **)error;`
- `- (BOOL)readFromURL:(NSURL *)absoluteURL ofType:(NSString *)typeName error:(NSError **)error;`
- `- (BOOL)revertToContentsOfURL:(NSURL *)inAbsoluteURL ofType:(NSString *)inTypeName error:(NSError **)outError;`
- `@property (nullable, strong) NSManagedObjectContext *managedObjectContext;`
- `@property (nullable, readonly, strong) NSManagedObjectModel *managedObjectModel;`

## class NSPickerTouchBarItem

```objc
@interface NSPickerTouchBarItem : NSTouchBarItem
```
- Inherits from: `NSTouchBarItem`
- Declared in: `NSPickerTouchBarItem.h`

- `+ (instancetype)pickerTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier labels:(NSArray<NSString *> *)labels selectionMode:(NSPickerTouchBarItemSelectionMode)selectionMode target:(nullable id)target action:(nullable SEL)action;`
- `+ (instancetype)pickerTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier images:(NSArray<NSImage *> *)images selectionMode:(NSPickerTouchBarItemSelectionMode)selectionMode target:(nullable id)target action:(nullable SEL)action;`
- `+ (instancetype)pickerTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier images:(NSArray<UIImage *> *)images selectionMode:(NSPickerTouchBarItemSelectionMode)selectionMode target:(nullable id)target action:(nullable SEL)action;`
- `- (void)setImage:(nullable NSImage *)image atIndex:(NSInteger)index;`
- `- (nullable NSImage *)imageAtIndex:(NSInteger)index;`
- `- (void)setImage:(nullable UIImage *)image atIndex:(NSInteger)index API_AVAILABLE(ios(13.0));`
- `- (nullable UIImage *)imageAtIndex:(NSInteger)index API_AVAILABLE(ios(13.0));`
- `- (void)setLabel:(NSString *)label atIndex:(NSInteger)index;`
- `- (nullable NSString *)labelAtIndex:(NSInteger)index;`
- `- (void)setEnabled:(BOOL)enabled atIndex:(NSInteger)index;`
- `- (BOOL)isEnabledAtIndex:(NSInteger)index;`
- `@property NSPickerTouchBarItemControlRepresentation controlRepresentation;`
- `@property (copy) NSString *collapsedRepresentationLabel;`
- `@property (nullable, strong) NSImage *collapsedRepresentationImage;`
- `@property (nullable, strong) UIImage *collapsedRepresentationImage;`
- `@property NSInteger selectedIndex;`
- `@property (nullable, copy) NSColor *selectionColor;`
- `@property (nullable, copy) UIColor *selectionColor;`
- `@property NSPickerTouchBarItemSelectionMode selectionMode;`
- `@property NSInteger numberOfOptions;`
- `@property (nullable, weak) id target;`
- `@property (nullable ) SEL action;`
- `@property (getter=isEnabled) BOOL enabled;`
- `@property (readwrite, copy, null_resettable) NSString *customizationLabel;`

## class NSPopUpButton

```objc
@interface NSPopUpButton : NSButton
```
- Inherits from: `NSButton`
- Declared in: `NSPopUpButton.h`

- `+ (instancetype)popUpButtonWithMenu:(NSMenu *)menu target:(nullable id)target action:(nullable SEL)action NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(15.0));`
- `+ (instancetype)pullDownButtonWithTitle:(NSString *)title menu:(NSMenu *)menu NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(15.0));`
- `+ (instancetype)pullDownButtonWithImage:(NSImage *)image menu:(NSMenu *)menu NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(15.0));`
- `+ (instancetype)pullDownButtonWithTitle:(NSString *)title image:(NSImage *)image menu:(NSMenu *)menu NS_REFINED_FOR_SWIFT API_AVAILABLE(macos(15.0));`
- `- (instancetype)initWithFrame:(NSRect)buttonFrame pullsDown:(BOOL)flag;`
- `- (void)addItemWithTitle:(NSString *)title;`
- `- (void)addItemsWithTitles:(NSArray<NSString *> *)itemTitles;`
- `- (void)insertItemWithTitle:(NSString *)title atIndex:(NSInteger)index;`
- `- (void)removeItemWithTitle:(NSString *)title;`
- `- (void)removeItemAtIndex:(NSInteger)index;`
- `- (void)removeAllItems;`
- `- (NSInteger)indexOfItem:(NSMenuItem *)item;`
- `- (NSInteger)indexOfItemWithTitle:(NSString *)title;`
- `- (NSInteger)indexOfItemWithTag:(NSInteger)tag;`
- `- (NSInteger)indexOfItemWithRepresentedObject:(nullable id)obj;`
- `- (NSInteger)indexOfItemWithTarget:(nullable id)target andAction:(nullable SEL)actionSelector;`
- `- (nullable NSMenuItem *)itemAtIndex:(NSInteger)index;`
- `- (nullable NSMenuItem *)itemWithTitle:(NSString *)title;`
- `- (void)selectItem:(nullable NSMenuItem *)item;`
- `- (void)selectItemAtIndex:(NSInteger)index;`
- `- (void)selectItemWithTitle:(NSString *)title;`
- `- (BOOL)selectItemWithTag:(NSInteger)tag;`
- `- (void)setTitle:(NSString *)string;`
- `- (void)synchronizeTitleAndSelectedItem;`
- `- (NSString *)itemTitleAtIndex:(NSInteger)index;`
- `@property (nullable, strong) NSMenu *menu;`
- `@property BOOL pullsDown;`
- `@property BOOL autoenablesItems;`
- `@property NSRectEdge preferredEdge;`
- `@property BOOL usesItemFromMenu API_AVAILABLE(macos(15.0));`
- `@property BOOL altersStateOfSelectedItem API_AVAILABLE(macos(15.0));`
- `@property (readonly, copy) NSArray<NSMenuItem *> *itemArray;`
- `@property (readonly) NSInteger numberOfItems;`
- `@property (nullable, readonly, strong) NSMenuItem *lastItem;`
- `@property (nullable, readonly, strong) NSMenuItem *selectedItem;`
- `@property (readonly) NSInteger indexOfSelectedItem;`
- `@property (readonly) NSInteger selectedTag;`
- `@property (readonly, copy) NSArray<NSString *> *itemTitles;`
- `@property (nullable, readonly, copy) NSString *titleOfSelectedItem;`

## class NSPopUpButtonCell

```objc
@interface NSPopUpButtonCell : NSMenuItemCell <NSMenuItemValidation>
```
- Inherits from: `NSMenuItemCell`
- Adopts: `NSMenuItemValidation`
- Declared in: `NSPopUpButtonCell.h`

- `- (instancetype)initTextCell:(NSString *)stringValue pullsDown:(BOOL)pullDown NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)addItemWithTitle:(NSString *)title;`
- `- (void)addItemsWithTitles:(NSArray<NSString *> *)itemTitles;`
- `- (void)insertItemWithTitle:(NSString *)title atIndex:(NSInteger)index;`
- `- (void)removeItemWithTitle:(NSString *)title;`
- `- (void)removeItemAtIndex:(NSInteger)index;`
- `- (void)removeAllItems;`
- `- (NSInteger)indexOfItem:(NSMenuItem *)item;`
- `- (NSInteger)indexOfItemWithTitle:(NSString *)title;`
- `- (NSInteger)indexOfItemWithTag:(NSInteger)tag;`
- `- (NSInteger)indexOfItemWithRepresentedObject:(nullable id)obj;`
- `- (NSInteger)indexOfItemWithTarget:(nullable id)target andAction:(nullable SEL)actionSelector;`
- `- (nullable NSMenuItem *)itemAtIndex:(NSInteger)index;`
- `- (nullable NSMenuItem *)itemWithTitle:(NSString *)title;`
- `- (void)selectItem:(nullable NSMenuItem *)item;`
- `- (void)selectItemAtIndex:(NSInteger)index;`
- `- (void)selectItemWithTitle:(NSString *)title;`
- `- (BOOL)selectItemWithTag:(NSInteger)tag;`
- `- (void)setTitle:(nullable NSString *)string;`
- `- (void)synchronizeTitleAndSelectedItem;`
- `- (NSString *)itemTitleAtIndex:(NSInteger)index;`
- `- (void)attachPopUpWithFrame:(NSRect)cellFrame inView:(NSView *)controlView;`
- `- (void)dismissPopUp;`
- `- (void)performClickWithFrame:(NSRect)frame inView:(NSView *)controlView;`
- `@property (nullable, strong) NSMenu *menu;`
- `@property BOOL pullsDown;`
- `@property BOOL autoenablesItems;`
- `@property NSRectEdge preferredEdge;`
- `@property BOOL usesItemFromMenu;`
- `@property BOOL altersStateOfSelectedItem;`
- `@property (readonly, copy) NSArray<NSMenuItem *> *itemArray;`
- `@property (readonly) NSInteger numberOfItems;`
- `@property (nullable, readonly, strong) NSMenuItem *lastItem;`
- `@property (nullable, readonly, strong) NSMenuItem *selectedItem;`
- `@property (readonly) NSInteger indexOfSelectedItem;`
- `@property (readonly, copy) NSArray<NSString *> *itemTitles;`
- `@property (nullable, readonly, copy) NSString *titleOfSelectedItem;`
- `@property NSPopUpArrowPosition arrowPosition;`

## class NSPopover

```objc
@interface NSPopover : NSResponder <NSAppearanceCustomization, NSAccessibilityElement, NSAccessibility>
```
- Inherits from: `NSResponder`
- Adopts: `NSAppearanceCustomization, NSAccessibilityElement, NSAccessibility`
- Declared in: `NSPopover.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)showRelativeToRect:(NSRect)positioningRect ofView:(NSView *)positioningView preferredEdge:(NSRectEdge)preferredEdge;`
- `- (void)showRelativeToToolbarItem:(NSToolbarItem *)toolbarItem NS_SWIFT_NAME(show(relativeTo:)) API_AVAILABLE(macos(14.0));`
- `- (IBAction)performClose:(nullable id)sender;`
- `- (void)close;`
- `@property(nullable, weak) IBOutlet id <NSPopoverDelegate> delegate;`
- `@property (nullable, strong) NSAppearance *appearance API_AVAILABLE(macos(10.10));`
- `@property (readonly, strong) NSAppearance *effectiveAppearance API_AVAILABLE(macos(10.10));`
- `@property NSPopoverAppearance appearance API_DEPRECATED("", macos(10.7,10.10));`
- `@property NSPopoverBehavior behavior;`
- `@property BOOL animates;`
- `@property(nullable, retain) IBOutlet NSViewController *contentViewController;`
- `@property NSSize contentSize;`
- `@property(readonly, getter=isShown) BOOL shown;`
- `@property (readonly, getter=isDetached) BOOL detached API_AVAILABLE(macos(10.10));`
- `@property NSRect positioningRect;`
- `@property BOOL hasFullSizeContent API_AVAILABLE(macos(14.0));`

## class NSPopoverTouchBarItem

```objc
@interface NSPopoverTouchBarItem : NSTouchBarItem
```
- Inherits from: `NSTouchBarItem`
- Declared in: `NSPopoverTouchBarItem.h`

- `- (void)showPopover:(nullable id)sender;`
- `- (void)dismissPopover:(nullable id)sender;`
- `- (NSGestureRecognizer *)makeStandardActivatePopoverGestureRecognizer API_UNAVAILABLE(ios);`
- `@property (strong) NSTouchBar *popoverTouchBar;`
- `@property (readwrite, copy, null_resettable) NSString *customizationLabel;`
- `@property (strong) __kindof NSView *collapsedRepresentation API_UNAVAILABLE(ios);`
- `@property (strong, nullable) NSImage *collapsedRepresentationImage;`
- `@property (strong, nullable) UIImage *collapsedRepresentationImage API_AVAILABLE(ios(13.0));`
- `@property (strong) NSString *collapsedRepresentationLabel;`
- `@property (strong, nullable) NSTouchBar *pressAndHoldTouchBar;`
- `@property BOOL showsCloseButton;`

## class NSPredicateEditor

```objc
@interface NSPredicateEditor : NSRuleEditor
```
- Inherits from: `NSRuleEditor`
- Declared in: `NSPredicateEditor.h`

- `@property (copy) NSArray<NSPredicateEditorRowTemplate *> *rowTemplates;`

## class NSPredicateEditorRowTemplate

```objc
@interface NSPredicateEditorRowTemplate : NSObject <NSCoding, NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding, NSCopying`
- Declared in: `NSPredicateEditorRowTemplate.h`

- `- (double)matchForPredicate:(NSPredicate *)predicate;`
- `- (void)setPredicate:(NSPredicate *)predicate;`
- `- (NSPredicate *)predicateWithSubpredicates:(nullable NSArray<NSPredicate *> *)subpredicates;`
- `- (nullable NSArray<NSPredicate *> *)displayableSubpredicatesOfPredicate:(NSPredicate *)predicate;`
- `- (instancetype)initWithLeftExpressions:(NSArray<NSExpression *> *)leftExpressions rightExpressions:(NSArray<NSExpression *> *)rightExpressions modifier:(NSComparisonPredicateModifier)modifier operators:(NSArray<NSNumber *> *)operators options:(NSUInteger)options;`
- `- (instancetype)initWithLeftExpressions:(NSArray<NSExpression *> *)leftExpressions rightExpressionAttributeType:(NSAttributeType)attributeType modifier:(NSComparisonPredicateModifier)modifier operators:(NSArray<NSNumber *> *)operators options:(NSUInteger)options;`
- `- (instancetype)initWithCompoundTypes:(NSArray<NSNumber *> *)compoundTypes;`
- `+ (NSArray<NSPredicateEditorRowTemplate *> *)templatesWithAttributeKeyPaths:(NSArray<NSString *> *)keyPaths inEntityDescription:(NSEntityDescription *)entityDescription;`
- `@property (readonly, copy) NSArray<NSView *> *templateViews;`
- `@property (nullable, readonly, copy) NSArray<NSExpression *> *leftExpressions;`
- `@property (nullable, readonly, copy) NSArray<NSExpression *> *rightExpressions;`
- `@property (readonly) NSAttributeType rightExpressionAttributeType;`
- `@property (readonly) NSComparisonPredicateModifier modifier;`
- `@property (nullable, readonly, copy) NSArray<NSNumber *> *operators;`
- `@property (readonly) NSUInteger options;`
- `@property (nullable, readonly, copy) NSArray<NSNumber *> *compoundTypes;`

## class NSPressGestureRecognizer

```objc
@interface NSPressGestureRecognizer : NSGestureRecognizer <NSCoding>
```
- Inherits from: `NSGestureRecognizer`
- Adopts: `NSCoding`
- Declared in: `NSPressGestureRecognizer.h`

- `@property NSUInteger buttonMask;`
- `@property NSTimeInterval minimumPressDuration;`
- `@property CGFloat allowableMovement;`
- `@property NSInteger numberOfTouchesRequired API_AVAILABLE(macos(10.12.2));`

## class NSPressureConfiguration

```objc
@interface NSPressureConfiguration : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSPressureConfiguration.h`

- `- (instancetype)initWithPressureBehavior:(NSPressureBehavior)pressureBehavior NS_DESIGNATED_INITIALIZER;`
- `- (void)set;`
- `@property(readonly) NSPressureBehavior pressureBehavior;`

## class NSPreviewRepresentingActivityItem

```objc
@interface NSPreviewRepresentingActivityItem : NSObject <NSPreviewRepresentableActivityItem>
```
- Inherits from: `NSObject`
- Adopts: `NSPreviewRepresentableActivityItem`
- Declared in: `NSPreviewRepresentingActivityItem.h`

- `- (instancetype)initWithItem:(id)item title:(nullable NSString *)title image:(nullable NSImage *)image icon:(nullable NSImage *)icon;`
- `- (instancetype)initWithItem:(id)item title:(nullable NSString *)title imageProvider:(nullable NSItemProvider *)imageProvider iconProvider:(nullable NSItemProvider *)iconProvider NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`

## class NSPrintInfo

```objc
@interface NSPrintInfo : NSObject<NSCopying, NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSCoding`
- Declared in: `NSPrintInfo.h`

- `- (instancetype)initWithDictionary:(NSDictionary<NSPrintInfoAttributeKey, id> *)attributes NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)init;`
- `- (NSMutableDictionary<NSPrintInfoAttributeKey, id> *)dictionary;`
- `- (void)setUpPrintOperationDefaultValues;`
- `- (void *)PMPrintSession NS_RETURNS_INNER_POINTER API_AVAILABLE(macos(10.5));`
- `- (void *)PMPageFormat NS_RETURNS_INNER_POINTER API_AVAILABLE(macos(10.5));`
- `- (void *)PMPrintSettings NS_RETURNS_INNER_POINTER API_AVAILABLE(macos(10.5));`
- `- (void)updateFromPMPageFormat API_AVAILABLE(macos(10.5));`
- `- (void)updateFromPMPrintSettings API_AVAILABLE(macos(10.5));`
- `- (void)takeSettingsFromPDFInfo:(NSPDFInfo *)inPDFInfo API_AVAILABLE(macos(10.9));`
- `@property (class, strong) NSPrintInfo *sharedPrintInfo;`
- `@property (nullable, copy) NSPrinterPaperName paperName;`
- `@property NSSize paperSize;`
- `@property NSPaperOrientation orientation;`
- `@property CGFloat scalingFactor API_AVAILABLE(macos(10.6));`
- `@property CGFloat leftMargin;`
- `@property CGFloat rightMargin;`
- `@property CGFloat topMargin;`
- `@property CGFloat bottomMargin;`
- `@property (getter=isHorizontallyCentered) BOOL horizontallyCentered;`
- `@property (getter=isVerticallyCentered) BOOL verticallyCentered;`
- `@property NSPrintingPaginationMode horizontalPagination;`
- `@property NSPrintingPaginationMode verticalPagination;`
- `@property (copy) NSPrintJobDispositionValue jobDisposition;`
- `@property (copy) NSPrinter *printer;`
- `@property (readonly) NSRect imageablePageBounds;`
- `@property (nullable, readonly, copy) NSString *localizedPaperName;`
- `@property (class, readonly, nullable, strong) NSPrinter *defaultPrinter;`
- `@property (readonly, strong) NSMutableDictionary<NSPrintInfoSettingKey, id> *printSettings API_AVAILABLE(macos(10.5));`
- `@property (getter=isSelectionOnly) BOOL selectionOnly API_AVAILABLE(macos(10.6));`

## class NSPrintOperation

```objc
@interface NSPrintOperation : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSPrintOperation.h`

- `+ (NSPrintOperation *)printOperationWithView:(NSView *)view printInfo:(NSPrintInfo *)printInfo;`
- `+ (NSPrintOperation *)PDFOperationWithView:(NSView *)view insideRect:(NSRect)rect toData:(NSMutableData *)data printInfo:(NSPrintInfo *)printInfo;`
- `+ (NSPrintOperation *)PDFOperationWithView:(NSView *)view insideRect:(NSRect)rect toPath:(NSString *)path printInfo:(NSPrintInfo *)printInfo;`
- `+ (NSPrintOperation *)EPSOperationWithView:(NSView *)view insideRect:(NSRect)rect toData:(NSMutableData *)data printInfo:(NSPrintInfo *)printInfo;`
- `+ (NSPrintOperation *)EPSOperationWithView:(NSView *)view insideRect:(NSRect)rect toPath:(NSString *)path printInfo:(NSPrintInfo *)printInfo;`
- `+ (NSPrintOperation *)printOperationWithView:(NSView *)view;`
- `+ (NSPrintOperation *)PDFOperationWithView:(NSView *)view insideRect:(NSRect)rect toData:(NSMutableData *)data;`
- `+ (NSPrintOperation *)EPSOperationWithView:(NSView *)view insideRect:(NSRect)rect toData:(nullable NSMutableData *)data;`
- `- (void)runOperationModalForWindow:(NSWindow *)docWindow delegate:(nullable id)delegate didRunSelector:(nullable SEL)didRunSelector contextInfo:(nullable void *)contextInfo;`
- `- (BOOL)runOperation;`
- `- (nullable NSGraphicsContext *)createContext;`
- `- (void)destroyContext;`
- `- (BOOL)deliverResult;`
- `- (void)cleanUpOperation;`
- `@property (class, nullable, strong) NSPrintOperation *currentOperation;`
- `@property (getter=isCopyingOperation, readonly) BOOL copyingOperation;`
- `@property (readonly) NSPrintRenderingQuality preferredRenderingQuality API_AVAILABLE(macos(10.7));`
- `@property (nullable, copy) NSString *jobTitle API_AVAILABLE(macos(10.5));`
- `@property BOOL showsPrintPanel;`
- `@property BOOL showsProgressPanel;`
- `@property (strong) NSPrintPanel *printPanel;`
- `@property (strong) NSPDFPanel *PDFPanel API_AVAILABLE(macos(10.9));`
- `@property BOOL canSpawnSeparateThread;`
- `@property NSPrintingPageOrder pageOrder;`
- `@property (nullable, readonly, strong) NSView *view;`
- `@property (copy) NSPrintInfo *printInfo;`
- `@property (nullable, readonly, strong) NSGraphicsContext *context;`
- `@property (readonly) NSRange pageRange API_AVAILABLE(macos(10.5));`
- `@property (readonly) NSInteger currentPage;`

## class NSPrintPanel

```objc
@interface NSPrintPanel : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSPrintPanel.h`

- `+ (NSPrintPanel *)printPanel;`
- `- (void)addAccessoryController:(NSViewController<NSPrintPanelAccessorizing> *)accessoryController API_AVAILABLE(macos(10.5));`
- `- (void)removeAccessoryController:(NSViewController<NSPrintPanelAccessorizing> *)accessoryController API_AVAILABLE(macos(10.5));`
- `- (void)setDefaultButtonTitle:(nullable NSString *)defaultButtonTitle API_AVAILABLE(macos(10.5));`
- `- (nullable NSString *)defaultButtonTitle API_AVAILABLE(macos(10.5));`
- `- (void)beginSheetUsingPrintInfo:(NSPrintInfo *)printInfo onWindow:(NSWindow *)parentWindow completionHandler:(void (^_Nullable)(NSPrintPanelResult result))handler API_AVAILABLE(macos(14.0));`
- `- (void)beginSheetWithPrintInfo:(NSPrintInfo *)printInfo modalForWindow:(NSWindow *)docWindow delegate:(nullable id)delegate didEndSelector:(nullable SEL)didEndSelector contextInfo:(nullable void *)contextInfo API_DEPRECATED_WITH_REPLACEMENT("This method will be deprecated in a future release. Use -[NSPrintPanel beginSheetUsingPrintInfo:onWindow:completionHandler:] instead.", macos(10.0, API_TO_BE_DEPRECATED));`
- `- (NSInteger)runModalWithPrintInfo:(NSPrintInfo *)printInfo API_AVAILABLE(macos(10.5));`
- `- (NSInteger)runModal;`
- `@property (readonly, copy) NSArray<__kindof NSViewController *> *accessoryControllers API_AVAILABLE(macos(10.5));`
- `@property NSPrintPanelOptions options API_AVAILABLE(macos(10.5));`
- `@property (nullable, copy) NSHelpAnchorName helpAnchor API_AVAILABLE(macos(10.5));`
- `@property (nullable, copy) NSPrintPanelJobStyleHint jobStyleHint;`
- `@property (readonly, strong) NSPrintInfo *printInfo API_AVAILABLE(macos(10.5));`

## class NSPrinter

```objc
@interface NSPrinter: NSObject<NSCopying, NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSCoding`
- Declared in: `NSPrinter.h`

- `+ (nullable NSPrinter *)printerWithName:(NSString *)name;`
- `+ (nullable NSPrinter *)printerWithType:(NSPrinterTypeName)type;`
- `- (NSSize)pageSizeForPaper:(NSPrinterPaperName)paperName;`
- `@property (class, readonly, copy) NSArray<NSString *> *printerNames;`
- `@property (class, readonly, copy) NSArray<NSPrinterTypeName> *printerTypes;`
- `@property (readonly, copy) NSString *name;`
- `@property (readonly, copy) NSPrinterTypeName type;`
- `@property (readonly) NSInteger languageLevel;`
- `@property (readonly, copy) NSDictionary<NSDeviceDescriptionKey, id> *deviceDescription;`

## class NSProgressIndicator

```objc
@interface NSProgressIndicator : NSView <NSAccessibilityProgressIndicator>
```
- Inherits from: `NSView`
- Adopts: `NSAccessibilityProgressIndicator`
- Declared in: `NSProgressIndicator.h`

- `- (void)incrementBy:(double)delta;`
- `- (void)startAnimation:(nullable id)sender;`
- `- (void)stopAnimation:(nullable id)sender;`
- `- (void)sizeToFit;`
- `@property (getter=isIndeterminate) BOOL indeterminate;`
- `@property NSControlSize controlSize;`
- `@property double doubleValue;`
- `@property double minValue;`
- `@property double maxValue;`
- `@property (nullable, strong) NSProgress *observedProgress API_AVAILABLE(macos(14.0));`
- `@property BOOL usesThreadedAnimation;`
- `@property NSProgressIndicatorStyle style;`
- `@property (getter=isDisplayedWhenStopped) BOOL displayedWhenStopped;`

## class NSResponder

```objc
@interface NSResponder : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSResponder.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (BOOL)tryToPerform:(SEL)action with:(nullable id)object;`
- `- (BOOL)performKeyEquivalent:(NSEvent *)event;`
- `- (nullable id)validRequestorForSendType:(nullable NSPasteboardType)sendType returnType:(nullable NSPasteboardType)returnType;`
- `- (void)mouseDown:(NSEvent *)event;`
- `- (void)rightMouseDown:(NSEvent *)event;`
- `- (void)otherMouseDown:(NSEvent *)event;`
- `- (void)mouseUp:(NSEvent *)event;`
- `- (void)rightMouseUp:(NSEvent *)event;`
- `- (void)otherMouseUp:(NSEvent *)event;`
- `- (void)mouseMoved:(NSEvent *)event;`
- `- (void)mouseDragged:(NSEvent *)event;`
- `- (void)mouseCancelled:(NSEvent *)event API_AVAILABLE(macos(26.0)) NS_SWIFT_NAME(mouseCancelled(with:));`
- `- (void)scrollWheel:(NSEvent *)event;`
- `- (void)rightMouseDragged:(NSEvent *)event;`
- `- (void)otherMouseDragged:(NSEvent *)event;`
- `- (void)mouseEntered:(NSEvent *)event;`
- `- (void)mouseExited:(NSEvent *)event;`
- `- (void)keyDown:(NSEvent *)event;`
- `- (void)keyUp:(NSEvent *)event;`
- `- (void)flagsChanged:(NSEvent *)event;`
- `- (void)tabletPoint:(NSEvent *)event;`
- `- (void)tabletProximity:(NSEvent *)event;`
- `- (void)cursorUpdate:(NSEvent *)event API_AVAILABLE(macos(10.5));`
- `- (void)magnifyWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.5));`
- `- (void)rotateWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.5));`
- `- (void)swipeWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.5));`
- `- (void)beginGestureWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.5));`
- `- (void)endGestureWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.5));`
- `- (void)smartMagnifyWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.8));`
- `- (void)changeModeWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.15));`
- `- (void)touchesBeganWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.6));`
- `- (void)touchesMovedWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.6));`
- `- (void)touchesEndedWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.6));`
- `- (void)touchesCancelledWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.6));`
- `- (void)quickLookWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.8));`
- `- (void)pressureChangeWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.10.3));`
- `- (void)contextMenuKeyDown:(NSEvent *)event API_AVAILABLE(macos(15.0));`
- `- (void)noResponderFor:(SEL)eventSelector;`
- `- (BOOL)becomeFirstResponder;`
- `- (BOOL)resignFirstResponder;`
- `- (void)interpretKeyEvents:(NSArray<NSEvent *> *)eventArray;`
- `- (void)flushBufferedKeyEvents;`
- `- (void)showContextHelp:(nullable id)sender;`
- `- (void)helpRequested:(NSEvent *)eventPtr;`
- `- (BOOL)shouldBeTreatedAsInkEvent:(NSEvent *)event;`
- `- (BOOL)wantsScrollEventsForSwipeTrackingOnAxis:(NSEventGestureAxis)axis API_AVAILABLE(macos(10.7));`
- `- (BOOL)wantsForwardedScrollEventsForAxis:(NSEventGestureAxis)axis API_AVAILABLE(macos(10.7));`
- `- (nullable id)supplementalTargetForAction:(SEL)action sender:(nullable id)sender API_AVAILABLE(macos(10.7));`
- `@property (nullable, unsafe_unretained) NSResponder *nextResponder;`
- `@property (readonly) BOOL acceptsFirstResponder;`
- `@property (nullable, strong) NSMenu *menu;`

## class NSRotationGestureRecognizer

```objc
@interface NSRotationGestureRecognizer : NSGestureRecognizer
```
- Inherits from: `NSGestureRecognizer`
- Declared in: `NSRotationGestureRecognizer.h`

- `@property CGFloat rotation;`
- `@property CGFloat rotationInDegrees;`

## class NSRuleEditor

```objc
@interface NSRuleEditor : NSControl
```
- Inherits from: `NSControl`
- Declared in: `NSRuleEditor.h`

- `- (void)reloadCriteria;`
- `- (void)reloadPredicate;`
- `- (nullable NSPredicate *)predicateForRow:(NSInteger)row;`
- `- (NSIndexSet *)subrowIndexesForRow:(NSInteger)rowIndex;`
- `- (NSArray *)criteriaForRow:(NSInteger)row;`
- `- (NSArray *)displayValuesForRow:(NSInteger)row;`
- `- (NSInteger)rowForDisplayValue:(id)displayValue;`
- `- (NSRuleEditorRowType)rowTypeForRow:(NSInteger)rowIndex;`
- `- (NSInteger)parentRowForRow:(NSInteger)rowIndex;`
- `- (void)addRow:(nullable id)sender;`
- `- (void)insertRowAtIndex:(NSInteger)rowIndex withType:(NSRuleEditorRowType)rowType asSubrowOfRow:(NSInteger)parentRow animate:(BOOL)shouldAnimate;`
- `- (void)setCriteria:(NSArray *)criteria andDisplayValues:(NSArray *)values forRowAtIndex:(NSInteger)rowIndex;`
- `- (void)removeRowAtIndex:(NSInteger)rowIndex;`
- `- (void)removeRowsAtIndexes:(NSIndexSet *)rowIndexes includeSubrows:(BOOL)includeSubrows;`
- `- (void)selectRowIndexes:(NSIndexSet *)indexes byExtendingSelection:(BOOL)extend;`
- `@property (nullable, weak) id<NSRuleEditorDelegate> delegate;`
- `@property (nullable, copy) NSString *formattingStringsFilename;`
- `@property (nullable, copy) NSDictionary<NSString *, NSString *> *formattingDictionary;`
- `@property NSRuleEditorNestingMode nestingMode;`
- `@property CGFloat rowHeight;`
- `@property (getter=isEditable) BOOL editable;`
- `@property BOOL canRemoveAllRows;`
- `@property (nullable, readonly, strong) NSPredicate *predicate;`
- `@property (readonly) NSInteger numberOfRows;`
- `@property (readonly, copy) NSIndexSet *selectedRowIndexes;`
- `@property (assign) Class rowClass;`
- `@property (copy) NSString *rowTypeKeyPath;`
- `@property (copy) NSString *subrowsKeyPath;`
- `@property (copy) NSString *criteriaKeyPath;`
- `@property (copy) NSString *displayValuesKeyPath;`

## class NSRulerMarker

```objc
@interface NSRulerMarker : NSObject <NSCopying, NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSCoding`
- Declared in: `NSRulerMarker.h`

- `- (instancetype)initWithRulerView:(NSRulerView *)ruler markerLocation:(CGFloat)location image:(NSImage *)image imageOrigin:(NSPoint)imageOrigin NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `- (void)drawRect:(NSRect)rect;`
- `- (BOOL)trackMouse:(NSEvent *)mouseDownEvent adding:(BOOL)isAdding;`
- `@property (readonly, weak) NSRulerView *ruler;`
- `@property CGFloat markerLocation;`
- `@property (strong) NSImage *image;`
- `@property NSPoint imageOrigin;`
- `@property (getter=isMovable) BOOL movable;`
- `@property (getter=isRemovable) BOOL removable;`
- `@property (getter=isDragging, readonly) BOOL dragging;`
- `@property (nullable, strong) id<NSCopying> representedObject;`
- `@property (readonly) NSRect imageRectInRuler;`
- `@property (readonly) CGFloat thicknessRequiredInRuler;`

## class NSRulerView

```objc
@interface NSRulerView : NSView
```
- Inherits from: `NSView`
- Declared in: `NSRulerView.h`

- `+ (void)registerUnitWithName:(NSRulerViewUnitName)unitName abbreviation:(NSString *)abbreviation unitToPointsConversionFactor:(CGFloat)conversionFactor stepUpCycle:(NSArray<NSNumber *> *)stepUpCycle stepDownCycle:(NSArray<NSNumber *> *)stepDownCycle;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithScrollView:(nullable NSScrollView *)scrollView orientation:(NSRulerOrientation)orientation NS_DESIGNATED_INITIALIZER;`
- `- (void)addMarker:(NSRulerMarker *)marker;`
- `- (void)removeMarker:(NSRulerMarker *)marker;`
- `- (BOOL)trackMarker:(NSRulerMarker *)marker withMouseEvent:(NSEvent *)event;`
- `- (void)moveRulerlineFromLocation:(CGFloat)oldLocation toLocation:(CGFloat)newLocation;`
- `- (void)invalidateHashMarks;`
- `- (void)drawHashMarksAndLabelsInRect:(NSRect)rect;`
- `- (void)drawMarkersInRect:(NSRect)rect;`
- `@property (nullable, weak) NSScrollView *scrollView;`
- `@property NSRulerOrientation orientation;`
- `@property (readonly) CGFloat baselineLocation;`
- `@property (readonly) CGFloat requiredThickness;`
- `@property CGFloat ruleThickness;`
- `@property CGFloat reservedThicknessForMarkers;`
- `@property CGFloat reservedThicknessForAccessoryView;`
- `@property (copy) NSRulerViewUnitName measurementUnits;`
- `@property CGFloat originOffset;`
- `@property (nullable, weak) NSView *clientView;`
- `@property (nullable, copy) NSArray<NSRulerMarker *> *markers;`
- `@property (nullable, strong) NSView *accessoryView;`
- `@property (getter=isFlipped, readonly) BOOL flipped;`

## class NSRunningApplication

```objc
@interface NSRunningApplication : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSRunningApplication.h`

- `- (BOOL)hide;`
- `- (BOOL)unhide;`
- `- (BOOL)activateFromApplication:(NSRunningApplication *)application options:(NSApplicationActivationOptions)options API_AVAILABLE(macos(14.0)) NS_SWIFT_NAME(activate(from:options:));`
- `- (BOOL)activateWithOptions:(NSApplicationActivationOptions)options;`
- `- (BOOL)terminate;`
- `- (BOOL)forceTerminate;`
- `+ (NSArray<NSRunningApplication *> *)runningApplicationsWithBundleIdentifier:(NSString *)bundleIdentifier;`
- `+ (nullable instancetype)runningApplicationWithProcessIdentifier:(pid_t)pid;`
- `+ (void) terminateAutomaticallyTerminableApplications;`
- `@property (readonly, getter=isTerminated) BOOL terminated;`
- `@property (readonly, getter=isFinishedLaunching) BOOL finishedLaunching;`
- `@property (readonly, getter=isHidden) BOOL hidden;`
- `@property (readonly, getter=isActive) BOOL active;`
- `@property (readonly) BOOL ownsMenuBar API_AVAILABLE(macos(10.7));`
- `@property (readonly) NSApplicationActivationPolicy activationPolicy;`
- `@property (nullable, readonly, copy) NSString *localizedName;`
- `@property (nullable, readonly, copy) NSString *bundleIdentifier;`
- `@property (nullable, readonly, copy) NSURL *bundleURL;`
- `@property (nullable, readonly, copy) NSURL *executableURL;`
- `@property (readonly) pid_t processIdentifier;`
- `@property (nullable, readonly, copy) NSDate *launchDate;`
- `@property (nullable, readonly, strong) NSImage *icon;`
- `@property (readonly) NSInteger executableArchitecture;`
- `@property (class, readonly, strong) __kindof NSRunningApplication *currentApplication;`

## class NSSavePanel

```objc
@interface NSSavePanel : NSPanel
```
- Inherits from: `NSPanel`
- Declared in: `NSSavePanel.h`

- `+ (NSSavePanel *)savePanel;`
- `- (void)validateVisibleColumns;`
- `- (IBAction)ok:(nullable id)sender;`
- `- (IBAction)cancel:(nullable id)sender;`
- `- (void)beginSheetModalForWindow:(NSWindow *)window completionHandler:(void (^)(NSModalResponse result))handler API_AVAILABLE(macos(10.6));`
- `- (void)beginWithCompletionHandler:(void (^)(NSModalResponse result))handler API_AVAILABLE(macos(10.6));`
- `- (NSModalResponse)runModal;`
- `@property (nullable, readonly, copy) NSURL *URL;`
- `@property (nullable, copy) NSUserInterfaceItemIdentifier identifier;`
- `@property (nullable, copy) NSURL *directoryURL API_AVAILABLE(macos(10.6));`
- `@property (copy) NSArray<UTType *> *allowedContentTypes API_AVAILABLE(macos(11.0));`
- `@property BOOL allowsOtherFileTypes;`
- `@property (nullable, copy) UTType *currentContentType API_AVAILABLE(macos(15.0));`
- `@property (nullable, strong) NSView *accessoryView;`
- `@property (nullable, weak) id<NSOpenSavePanelDelegate> delegate;`
- `@property (getter=isExpanded, readonly) BOOL expanded;`
- `@property BOOL canCreateDirectories;`
- `@property BOOL canSelectHiddenExtension;`
- `@property (getter=isExtensionHidden) BOOL extensionHidden;`
- `@property BOOL treatsFilePackagesAsDirectories;`
- `@property (null_resettable, copy) NSString *prompt;`
- `@property (null_resettable, copy) NSString *title;`
- `@property (null_resettable, copy) NSString *nameFieldLabel;`
- `@property (copy) NSString *nameFieldStringValue API_AVAILABLE(macos(10.6));`
- `@property (null_resettable, copy) NSString *message;`
- `@property BOOL showsHiddenFiles;`
- `@property BOOL showsTagField API_AVAILABLE(macos(10.9));`
- `@property (nullable, copy) NSArray<NSString *> *tagNames API_AVAILABLE(macos(10.9));`
- `@property BOOL showsContentTypes API_AVAILABLE(macos(15.0));`

## class NSScreen

```objc
@interface NSScreen : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSScreen.h`

- `- (BOOL)canRepresentDisplayGamut:(NSDisplayGamut)displayGamut API_AVAILABLE(macos(10.12));`
- `- (NSRect)convertRectToBacking:(NSRect)rect API_AVAILABLE(macos(10.7));`
- `- (NSRect)convertRectFromBacking:(NSRect)rect API_AVAILABLE(macos(10.7));`
- `- (NSRect)backingAlignedRect:(NSRect)rect options:(NSAlignmentOptions)options API_AVAILABLE(macos(10.7));`
- `@property (class, readonly, copy) NSArray<NSScreen *> *screens;`
- `@property (class, readonly, nullable, strong) NSScreen *mainScreen;`
- `@property (class, readonly, nullable, strong) NSScreen *deepestScreen;`
- `@property (class, readonly) BOOL screensHaveSeparateSpaces API_AVAILABLE(macos(10.9));`
- `@property (readonly) NSWindowDepth depth;`
- `@property (readonly) NSRect frame;`
- `@property (readonly) NSRect visibleFrame;`
- `@property (readonly, copy) NSDictionary<NSDeviceDescriptionKey, id> *deviceDescription;`
- `@property (nullable, readonly, strong) NSColorSpace *colorSpace API_AVAILABLE(macos(10.6));`
- `@property (readonly) const NSWindowDepth *supportedWindowDepths NS_RETURNS_INNER_POINTER;`
- `@property (readonly) CGFloat backingScaleFactor API_AVAILABLE(macos(10.7));`
- `@property (readonly, copy) NSString *localizedName API_AVAILABLE(macos(10.15));`
- `@property (readonly) NSEdgeInsets safeAreaInsets API_AVAILABLE(macos(12.0));`
- `@property (readonly) NSRect auxiliaryTopLeftArea API_AVAILABLE(macos(12.0));`
- `@property (readonly) NSRect auxiliaryTopRightArea API_AVAILABLE(macos(12.0));`
- `@property (readonly) CGDirectDisplayID CGDirectDisplayID API_AVAILABLE(macos(26.0)) NS_REFINED_FOR_SWIFT;`

## class NSScrollEdgeEffectStyle

```objc
@interface NSScrollEdgeEffectStyle : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSScrollEdgeEffect.h`

- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `@property (class, strong, readonly) NSScrollEdgeEffectStyle *automaticStyle;`
- `@property (class, strong, readonly) NSScrollEdgeEffectStyle *softStyle;`
- `@property (class, strong, readonly) NSScrollEdgeEffectStyle *hardStyle;`

## class NSScrollView

```objc
@interface NSScrollView : NSView <NSTextFinderBarContainer>
```
- Inherits from: `NSView`
- Adopts: `NSTextFinderBarContainer`
- Declared in: `NSScrollView.h`

- `- (instancetype)initWithFrame:(NSRect)frameRect NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `+ (NSSize)frameSizeForContentSize:(NSSize)cSize horizontalScrollerClass:(nullable Class)horizontalScrollerClass verticalScrollerClass:(nullable Class)verticalScrollerClass borderType:(NSBorderType)type controlSize:(NSControlSize)controlSize scrollerStyle:(NSScrollerStyle)scrollerStyle API_AVAILABLE(macos(10.7));`
- `+ (NSSize)contentSizeForFrameSize:(NSSize)fSize horizontalScrollerClass:(nullable Class)horizontalScrollerClass verticalScrollerClass:(nullable Class)verticalScrollerClass borderType:(NSBorderType)type controlSize:(NSControlSize)controlSize scrollerStyle:(NSScrollerStyle)scrollerStyle API_AVAILABLE(macos(10.7));`
- `+ (NSSize)frameSizeForContentSize:(NSSize)cSize hasHorizontalScroller:(BOOL)hFlag hasVerticalScroller:(BOOL)vFlag borderType:(NSBorderType)type API_DEPRECATED("Use +frameSizeForContentSize:horizontalScrollerClass:verticalScrollerClass:borderType:controlSize:scrollerStyle: instead", macos(10.0,10.7));`
- `+ (NSSize)contentSizeForFrameSize:(NSSize)fSize hasHorizontalScroller:(BOOL)hFlag hasVerticalScroller:(BOOL)vFlag borderType:(NSBorderType)type API_DEPRECATED("+contentSizeForFrameSize:horizontalScrollerClass:verticalScrollerClass:borderType:controlSize:scrollerStyle: instead", macos(10.0,10.7));`
- `- (void)tile;`
- `- (void)reflectScrolledClipView:(NSClipView *)cView;`
- `- (void)scrollWheel:(NSEvent *)event;`
- `- (void)flashScrollers API_AVAILABLE(macos(10.7));`
- `- (void)magnifyToFitRect:(NSRect)rect API_AVAILABLE(macos(10.8));`
- `- (void)setMagnification:(CGFloat)magnification centeredAtPoint:(NSPoint)point API_AVAILABLE(macos(10.8));`
- `- (void)addFloatingSubview:(NSView *)view forAxis:(NSEventGestureAxis)axis API_AVAILABLE(macos(10.9));`
- `@property (readonly) NSRect documentVisibleRect;`
- `@property (readonly) NSSize contentSize;`
- `@property (nullable, strong) __kindof NSView *documentView;`
- `@property (strong) NSClipView *contentView;`
- `@property (nullable, strong) NSCursor *documentCursor;`
- `@property NSBorderType borderType;`
- `@property (copy) NSColor *backgroundColor;`
- `@property BOOL drawsBackground;`
- `@property BOOL hasVerticalScroller;`
- `@property BOOL hasHorizontalScroller;`
- `@property (nullable, strong) NSScroller *verticalScroller;`
- `@property (nullable, strong) NSScroller *horizontalScroller;`
- `@property BOOL autohidesScrollers;`
- `@property CGFloat horizontalLineScroll;`
- `@property CGFloat verticalLineScroll;`
- `@property CGFloat lineScroll;`
- `@property CGFloat horizontalPageScroll;`
- `@property CGFloat verticalPageScroll;`
- `@property CGFloat pageScroll;`
- `@property BOOL scrollsDynamically;`
- `@property NSScrollerStyle scrollerStyle API_AVAILABLE(macos(10.7));`
- `@property NSScrollerKnobStyle scrollerKnobStyle API_AVAILABLE(macos(10.7));`
- `@property NSScrollElasticity horizontalScrollElasticity API_AVAILABLE(macos(10.7));`
- `@property NSScrollElasticity verticalScrollElasticity API_AVAILABLE(macos(10.7));`
- `@property BOOL usesPredominantAxisScrolling API_AVAILABLE(macos(10.7));`
- `@property BOOL allowsMagnification API_AVAILABLE(macos(10.8));`
- `@property CGFloat magnification API_AVAILABLE(macos(10.8));`
- `@property CGFloat maxMagnification API_AVAILABLE(macos(10.8));`
- `@property CGFloat minMagnification API_AVAILABLE(macos(10.8));`
- `@property BOOL automaticallyAdjustsContentInsets API_AVAILABLE(macos(10.10));`
- `@property NSEdgeInsets contentInsets API_AVAILABLE(macos(10.10));`
- `@property NSEdgeInsets scrollerInsets API_AVAILABLE(macos(10.10));`

## class NSScroller

```objc
@interface NSScroller : NSControl
```
- Inherits from: `NSControl`
- Declared in: `NSScroller.h`

- `+ (CGFloat)scrollerWidthForControlSize:(NSControlSize)controlSize scrollerStyle:(NSScrollerStyle)scrollerStyle API_AVAILABLE(macos(10.7));`
- `- (NSRect)rectForPart:(NSScrollerPart)partCode;`
- `- (void)checkSpaceForParts;`
- `- (void)drawKnob;`
- `- (void)drawKnobSlotInRect:(NSRect)slotRect highlight:(BOOL)flag;`
- `- (NSScrollerPart)testPart:(NSPoint)point;`
- `- (void)trackKnob:(NSEvent *)event;`
- `- (void)setKnobProportion:(CGFloat)proportion API_AVAILABLE(macos(10.5));`
- `@property (class, readonly, getter=isCompatibleWithOverlayScrollers) BOOL compatibleWithOverlayScrollers API_AVAILABLE(macos(10.7));`
- `@property (class, readonly) NSScrollerStyle preferredScrollerStyle API_AVAILABLE(macos(10.7));`
- `@property NSScrollerStyle scrollerStyle API_AVAILABLE(macos(10.7));`
- `@property NSScrollerKnobStyle knobStyle API_AVAILABLE(macos(10.7));`
- `@property (readonly) NSUsableScrollerParts usableParts;`
- `@property NSControlSize controlSize;`
- `@property (readonly) NSScrollerPart hitPart;`
- `@property CGFloat knobProportion;`

## class NSScrubber

```objc
@interface NSScrubber : NSView
```
- Inherits from: `NSView`
- Declared in: `NSScrubber.h`

- `- (instancetype)initWithFrame:(NSRect)frameRect NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)reloadData;`
- `- (void)performSequentialBatchUpdates:(void(NS_NOESCAPE ^)(void))updateBlock;`
- `- (void)insertItemsAtIndexes:(NSIndexSet *)indexes;`
- `- (void)removeItemsAtIndexes:(NSIndexSet *)indexes;`
- `- (void)reloadItemsAtIndexes:(NSIndexSet *)indexes;`
- `- (void)moveItemAtIndex:(NSInteger)oldIndex toIndex:(NSInteger)newIndex;`
- `- (void)scrollItemAtIndex:(NSInteger)index toAlignment:(NSScrubberAlignment)alignment;`
- `- (nullable __kindof NSScrubberItemView *)itemViewForItemAtIndex:(NSInteger)index;`
- `- (void)registerClass:(nullable Class)itemViewClass forItemIdentifier:(NSUserInterfaceItemIdentifier)itemIdentifier;`
- `- (void)registerNib:(nullable NSNib *)nib forItemIdentifier:(NSUserInterfaceItemIdentifier)itemIdentifier;`
- `- (nullable __kindof NSScrubberItemView *)makeItemWithIdentifier:(NSUserInterfaceItemIdentifier)itemIdentifier owner:(nullable id)owner;`
- `@property (weak, nullable) id<NSScrubberDataSource> dataSource;`
- `@property (weak, nullable) id<NSScrubberDelegate> delegate;`
- `@property (strong) __kindof NSScrubberLayout *scrubberLayout;`
- `@property (readonly) NSInteger numberOfItems;`
- `@property (readonly) NSInteger highlightedIndex;`
- `@property NSInteger selectedIndex;`
- `@property NSScrubberMode mode;`
- `@property NSScrubberAlignment itemAlignment;`
- `@property (getter=isContinuous) BOOL continuous;`
- `@property BOOL floatsSelectionViews;`
- `@property (strong, nullable) NSScrubberSelectionStyle *selectionBackgroundStyle;`
- `@property (strong, nullable) NSScrubberSelectionStyle *selectionOverlayStyle;`
- `@property BOOL showsArrowButtons;`
- `@property BOOL showsAdditionalContentIndicators;`
- `@property (copy, nullable) NSColor *backgroundColor;`
- `@property (strong, nullable) NSView *backgroundView;`

## class NSScrubberArrangedView

```objc
@interface NSScrubberArrangedView : NSView
```
- Inherits from: `NSView`
- Declared in: `NSScrubberItemView.h`

- `- (void)applyLayoutAttributes:(__kindof NSScrubberLayoutAttributes *)layoutAttributes NS_REQUIRES_SUPER;`
- `@property (getter=isSelected) BOOL selected;`
- `@property (getter=isHighlighted) BOOL highlighted;`

## class NSScrubberFlowLayout

```objc
@interface NSScrubberFlowLayout : NSScrubberLayout
```
- Inherits from: `NSScrubberLayout`
- Declared in: `NSScrubberLayout.h`

- `- (void)invalidateLayoutForItemsAtIndexes:(NSIndexSet *)invalidItemIndexes;`
- `@property CGFloat itemSpacing;`
- `@property NSSize itemSize;`

## class NSScrubberImageItemView

```objc
@interface NSScrubberImageItemView : NSScrubberItemView
```
- Inherits from: `NSScrubberItemView`
- Declared in: `NSScrubberItemView.h`

- `@property (strong, readonly) NSImageView *imageView;`
- `@property (copy) NSImage *image;`
- `@property NSImageAlignment imageAlignment;`

## class NSScrubberItemView

```objc
@interface NSScrubberItemView : NSScrubberArrangedView
```
- Inherits from: `NSScrubberArrangedView`
- Declared in: `NSScrubberItemView.h`

## class NSScrubberLayout

```objc
@interface NSScrubberLayout : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSScrubberLayout.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)invalidateLayout NS_REQUIRES_SUPER;`
- `- (void)prepareLayout;`
- `- (nullable __kindof NSScrubberLayoutAttributes *)layoutAttributesForItemAtIndex:(NSInteger)index;`
- `- (NSSet<__kindof NSScrubberLayoutAttributes *> *)layoutAttributesForItemsInRect:(NSRect)rect;`
- `- (BOOL)shouldInvalidateLayoutForChangeFromVisibleRect:(NSRect)fromVisibleRect toVisibleRect:(NSRect)toVisibleRect;`
- `@property (class, readonly) Class layoutAttributesClass;`
- `@property (weak, nullable, readonly) NSScrubber *scrubber;`
- `@property (readonly) NSRect visibleRect;`
- `@property (readonly) NSSize scrubberContentSize;`
- `@property (readonly) BOOL shouldInvalidateLayoutForSelectionChange;`
- `@property (readonly) BOOL shouldInvalidateLayoutForHighlightChange;`
- `@property (readonly) BOOL automaticallyMirrorsInRightToLeftLayout;`

## class NSScrubberLayoutAttributes

```objc
@interface NSScrubberLayoutAttributes : NSObject <NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSScrubberLayout.h`

- `+ (instancetype)layoutAttributesForItemAtIndex:(NSInteger)index;`
- `@property NSInteger itemIndex;`
- `@property NSRect frame;`
- `@property CGFloat alpha;`

## class NSScrubberProportionalLayout

```objc
@interface NSScrubberProportionalLayout : NSScrubberLayout
```
- Inherits from: `NSScrubberLayout`
- Declared in: `NSScrubberLayout.h`

- `- (instancetype)initWithNumberOfVisibleItems:(NSInteger)numberOfVisibleItems NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `@property NSInteger numberOfVisibleItems;`

## class NSScrubberSelectionStyle

```objc
@interface NSScrubberSelectionStyle : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSScrubber.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (nullable __kindof NSScrubberSelectionView *)makeSelectionView;`
- `@property (class, strong, readonly) NSScrubberSelectionStyle *outlineOverlayStyle;`
- `@property (class, strong, readonly) NSScrubberSelectionStyle *roundedBackgroundStyle;`

## class NSScrubberSelectionView

```objc
@interface NSScrubberSelectionView : NSScrubberArrangedView
```
- Inherits from: `NSScrubberArrangedView`
- Declared in: `NSScrubberItemView.h`

## class NSScrubberTextItemView

```objc
@interface NSScrubberTextItemView : NSScrubberItemView
```
- Inherits from: `NSScrubberItemView`
- Declared in: `NSScrubberItemView.h`

- `@property (strong, readonly) NSTextField *textField;`
- `@property (copy) NSString *title;`

## class NSSearchField

```objc
@interface NSSearchField : NSTextField
```
- Inherits from: `NSTextField`
- Declared in: `NSSearchField.h`

- `@property (readonly) NSRect searchTextBounds API_AVAILABLE(macos(11.0));`
- `@property (readonly) NSRect searchButtonBounds API_AVAILABLE(macos(11.0));`
- `@property (readonly) NSRect cancelButtonBounds API_AVAILABLE(macos(11.0));`
- `@property (copy) NSArray<NSString *> *recentSearches;`
- `@property (nullable, copy) NSSearchFieldRecentsAutosaveName recentsAutosaveName;`
- `@property (nullable, strong) NSMenu *searchMenuTemplate API_AVAILABLE(macos(10.10));`
- `@property BOOL sendsWholeSearchString API_AVAILABLE(macos(10.10));`
- `@property NSInteger maximumRecents API_AVAILABLE(macos(10.10));`
- `@property BOOL sendsSearchStringImmediately API_AVAILABLE(macos(10.10));`
- `@property (nullable, weak) id<NSSearchFieldDelegate> delegate API_AVAILABLE(macos(10.11));`

## class NSSearchFieldCell

```objc
@interface NSSearchFieldCell : NSTextFieldCell
```
- Inherits from: `NSTextFieldCell`
- Declared in: `NSSearchFieldCell.h`

- `- (instancetype)initTextCell:(NSString *)string NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initImageCell:(nullable NSImage *)image NS_UNAVAILABLE;`
- `- (void) resetSearchButtonCell;`
- `- (void) resetCancelButtonCell;`
- `- (NSRect) searchTextRectForBounds:(NSRect)rect;`
- `- (NSRect) searchButtonRectForBounds:(NSRect)rect;`
- `- (NSRect) cancelButtonRectForBounds:(NSRect)rect;`
- `@property (nullable, strong) NSButtonCell *searchButtonCell;`
- `@property (nullable, strong) NSButtonCell *cancelButtonCell;`
- `@property (nullable, strong) NSMenu *searchMenuTemplate;`
- `@property BOOL sendsWholeSearchString;`
- `@property NSInteger maximumRecents;`
- `@property (null_resettable, copy) NSArray<NSString *> *recentSearches;`
- `@property (nullable, copy) NSSearchFieldRecentsAutosaveName recentsAutosaveName;`
- `@property BOOL sendsSearchStringImmediately;`

## class NSSearchToolbarItem

```objc
@interface NSSearchToolbarItem : NSToolbarItem
```
- Inherits from: `NSToolbarItem`
- Declared in: `NSSearchToolbarItem.h`

- `- (void)beginSearchInteraction;`
- `- (void)endSearchInteraction;`
- `@property (strong) NSSearchField *searchField API_UNAVAILABLE(macCatalyst);`
- `@property (nullable, strong) NSView *view NS_UNAVAILABLE;`
- `@property BOOL resignsFirstResponderWithCancel;`
- `@property CGFloat preferredWidthForSearchField;`

## class NSSecureTextField

```objc
@interface NSSecureTextField : NSTextField
```
- Inherits from: `NSTextField`
- Declared in: `NSSecureTextField.h`

## class NSSecureTextFieldCell

```objc
@interface NSSecureTextFieldCell : NSTextFieldCell
```
- Inherits from: `NSTextFieldCell`
- Declared in: `NSSecureTextField.h`

- `@property BOOL echosBullets;`

## class NSSegmentedCell

```objc
@interface NSSegmentedCell : NSActionCell
```
- Inherits from: `NSActionCell`
- Declared in: `NSSegmentedCell.h`

- `- (BOOL)selectSegmentWithTag:(NSInteger)tag;`
- `- (void)makeNextSegmentKey;`
- `- (void)makePreviousSegmentKey;`
- `- (void)setWidth:(CGFloat)width forSegment:(NSInteger)segment;`
- `- (CGFloat)widthForSegment:(NSInteger)segment;`
- `- (void)setImage:(nullable NSImage *)image forSegment:(NSInteger)segment;`
- `- (nullable NSImage *)imageForSegment:(NSInteger)segment;`
- `- (void)setImageScaling:(NSImageScaling)scaling forSegment:(NSInteger)segment API_AVAILABLE(macos(10.5));`
- `- (NSImageScaling)imageScalingForSegment:(NSInteger)segment API_AVAILABLE(macos(10.5));`
- `- (void)setLabel:(NSString *)label forSegment:(NSInteger)segment;`
- `- (nullable NSString *)labelForSegment:(NSInteger)segment;`
- `- (void)setSelected:(BOOL)selected forSegment:(NSInteger)segment;`
- `- (BOOL)isSelectedForSegment:(NSInteger)segment;`
- `- (void)setEnabled:(BOOL)enabled forSegment:(NSInteger)segment;`
- `- (BOOL)isEnabledForSegment:(NSInteger)segment;`
- `- (void)setMenu:(nullable NSMenu *)menu forSegment:(NSInteger)segment;`
- `- (nullable NSMenu *)menuForSegment:(NSInteger)segment;`
- `- (void)setToolTip:(nullable NSString *)toolTip forSegment:(NSInteger)segment;`
- `- (nullable NSString *)toolTipForSegment:(NSInteger)segment;`
- `- (void)setTag:(NSInteger)tag forSegment:(NSInteger)segment;`
- `- (NSInteger)tagForSegment:(NSInteger)segment;`
- `- (void)drawSegment:(NSInteger)segment inFrame:(NSRect)frame withView:(NSView *)controlView;`
- `@property NSInteger segmentCount;`
- `@property NSInteger selectedSegment;`
- `@property NSSegmentSwitchTracking trackingMode;`
- `@property NSSegmentStyle segmentStyle API_AVAILABLE(macos(10.5));`

## class NSSegmentedControl

```objc
@interface NSSegmentedControl : NSControl <NSUserInterfaceCompression>
```
- Inherits from: `NSControl`
- Adopts: `NSUserInterfaceCompression`
- Declared in: `NSSegmentedControl.h`

- `- (BOOL)selectSegmentWithTag:(NSInteger)tag;`
- `- (void)setWidth:(CGFloat)width forSegment:(NSInteger)segment;`
- `- (CGFloat)widthForSegment:(NSInteger)segment;`
- `- (void)setImage:(nullable NSImage *)image forSegment:(NSInteger)segment;`
- `- (nullable NSImage *)imageForSegment:(NSInteger)segment;`
- `- (void)setImageScaling:(NSImageScaling)scaling forSegment:(NSInteger)segment API_AVAILABLE(macos(10.5));`
- `- (NSImageScaling)imageScalingForSegment:(NSInteger)segment API_AVAILABLE(macos(10.5));`
- `- (void)setLabel:(NSString *)label forSegment:(NSInteger)segment;`
- `- (nullable NSString *)labelForSegment:(NSInteger)segment;`
- `- (void)setMenu:(nullable NSMenu *)menu forSegment:(NSInteger)segment;`
- `- (nullable NSMenu *)menuForSegment:(NSInteger)segment;`
- `- (void)setSelected:(BOOL)selected forSegment:(NSInteger)segment;`
- `- (BOOL)isSelectedForSegment:(NSInteger)segment;`
- `- (void)setEnabled:(BOOL)enabled forSegment:(NSInteger)segment;`
- `- (BOOL)isEnabledForSegment:(NSInteger)segment;`
- `- (void)setToolTip:(nullable NSString *)toolTip forSegment:(NSInteger)segment API_AVAILABLE(macos(10.13));`
- `- (nullable NSString *)toolTipForSegment:(NSInteger)segment API_AVAILABLE(macos(10.13));`
- `- (void)setTag:(NSInteger)tag forSegment:(NSInteger)segment API_AVAILABLE(macos(10.13));`
- `- (NSInteger)tagForSegment:(NSInteger)segment API_AVAILABLE(macos(10.13));`
- `- (void)setShowsMenuIndicator:(BOOL)showsMenuIndicator forSegment:(NSInteger)segment API_AVAILABLE(macos(10.13));`
- `- (BOOL)showsMenuIndicatorForSegment:(NSInteger)segment API_AVAILABLE(macos(10.13));`
- `- (void)setAlignment:(NSTextAlignment)alignment forSegment:(NSInteger)segment API_AVAILABLE(macos(10.13));`
- `- (NSTextAlignment)alignmentForSegment:(NSInteger)segment API_AVAILABLE(macos(10.13));`
- `- (void)compressWithPrioritizedCompressionOptions:(NSArray<NSUserInterfaceCompressionOptions *> *)prioritizedOptions API_AVAILABLE(macos(10.13));`
- `- (NSSize)minimumSizeWithPrioritizedCompressionOptions:(NSArray<NSUserInterfaceCompressionOptions *> *)prioritizedOptions API_AVAILABLE(macos(10.13));`
- `@property NSInteger segmentCount;`
- `@property NSInteger selectedSegment;`
- `@property NSSegmentStyle segmentStyle API_AVAILABLE(macos(10.5));`
- `@property (getter=isSpringLoaded) BOOL springLoaded API_AVAILABLE(macos(10.10.3));`
- `@property NSSegmentSwitchTracking trackingMode API_AVAILABLE(macos(10.10.3));`
- `@property (readonly) double doubleValueForSelectedSegment API_AVAILABLE(macos(10.10.3));`
- `@property (nullable, copy) NSColor *selectedSegmentBezelColor API_AVAILABLE(macos(10.12.2));`
- `@property (readonly) NSInteger indexOfSelectedItem API_AVAILABLE(macos(10.4));`
- `@property NSSegmentDistribution segmentDistribution API_AVAILABLE(macos(10.13));`
- `@property (readonly, copy) NSUserInterfaceCompressionOptions *activeCompressionOptions API_AVAILABLE(macos(10.13));`
- `@property NSControlBorderShape borderShape API_AVAILABLE(macos(26.0));`

## class NSShadow

```objc
@interface NSShadow : NSObject <NSCopying, NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSSecureCoding`
- Declared in: `NSShadow.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (void)set;`
- `@property NSSize shadowOffset;`
- `@property CGFloat shadowBlurRadius;`
- `@property(nullable, copy) NSColor *shadowColor;`

## class NSSharingCollaborationModeRestriction

```objc
@interface NSSharingCollaborationModeRestriction : NSObject<NSSecureCoding, NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSSecureCoding, NSCopying`
- Declared in: `NSSharingCollaborationModeRestriction.h`

- `- (instancetype)initWithDisabledMode:(NSSharingCollaborationMode)disabledMode;`
- `- (instancetype)initWithDisabledMode:(NSSharingCollaborationMode)disabledMode alertTitle:(NSString *)alertTitle alertMessage:(NSString *)alertMessage;`
- `- (instancetype)initWithDisabledMode:(NSSharingCollaborationMode)disabledMode alertTitle:(NSString *)alertTitle alertMessage:(NSString *)alertMessage alertDismissButtonTitle:(NSString *)alertDismissButtonTitle;`
- `- (instancetype)initWithDisabledMode:(NSSharingCollaborationMode)disabledMode alertTitle:(NSString *)alertTitle alertMessage:(NSString *)alertMessage alertDismissButtonTitle:(NSString *)alertDismissButtonTitle alertRecoverySuggestionButtonTitle:(NSString *)alertRecoverySuggestionButtonTitle alertRecoverySuggestionButtonLaunchURL:(NSURL *)alertRecoverySuggestionButtonLaunchURL;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `@property (readonly) NSSharingCollaborationMode disabledMode;`
- `@property (readonly, copy, nullable) NSString *alertTitle;`
- `@property (readonly, copy, nullable) NSString *alertMessage;`
- `@property (readonly, copy, nullable) NSString *alertDismissButtonTitle;`
- `@property (readonly, copy, nullable) NSString *alertRecoverySuggestionButtonTitle;`
- `@property (readonly, copy, nullable) NSURL *alertRecoverySuggestionButtonLaunchURL;`

## class NSSharingService

```objc
@interface NSSharingService : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSSharingService.h`

- `+ (NSArray<NSSharingService *> *)sharingServicesForItems:(NSArray *)items API_DEPRECATED("Use -[NSSharingServicePicker standardShareMenuItem] instead.", macos(10.8, 13.0));`
- `+ (nullable NSSharingService *)sharingServiceNamed:(NSSharingServiceName)serviceName;`
- `- (instancetype)initWithTitle:(NSString *)title image:(NSImage *)image alternateImage:(nullable NSImage *)alternateImage handler:(void (^)(void))block NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `- (BOOL)canPerformWithItems:(nullable NSArray *)items;`
- `- (void)performWithItems:(NSArray *)items;`
- `@property (nullable, weak) id <NSSharingServiceDelegate> delegate;`
- `@property (readonly, copy) NSString *title;`
- `@property (readonly, strong) NSImage *image;`
- `@property (nullable, readonly, strong) NSImage *alternateImage;`
- `@property (copy) NSString *menuItemTitle API_AVAILABLE(macos(10.9));`
- `@property (nullable, copy) NSArray<NSString *> *recipients API_AVAILABLE(macos(10.9));`
- `@property (nullable, copy) NSString *subject API_AVAILABLE(macos(10.9));`
- `@property (nullable, readonly, copy) NSString *messageBody API_AVAILABLE(macos(10.9));`
- `@property (nullable, readonly, copy) NSURL *permanentLink API_AVAILABLE(macos(10.9));`
- `@property (nullable, readonly, copy) NSString *accountName API_AVAILABLE(macos(10.9));`
- `@property (nullable, readonly, copy) NSArray<NSURL *> *attachmentFileURLs API_AVAILABLE(macos(10.9));`

## class NSSharingServicePicker

```objc
@interface NSSharingServicePicker : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSSharingService.h`

- `- (instancetype)initWithItems:(NSArray *)items NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `- (void)showRelativeToRect:(NSRect)rect ofView:(NSView *)view preferredEdge:(NSRectEdge)preferredEdge;`
- `- (void)close API_AVAILABLE(macos(13.0));`
- `@property (nullable, weak) id <NSSharingServicePickerDelegate> delegate;`
- `@property (readonly) NSMenuItem *standardShareMenuItem API_AVAILABLE(macos(13.0));`

## class NSSharingServicePickerToolbarItem

```objc
@interface NSSharingServicePickerToolbarItem : NSToolbarItem
```
- Inherits from: `NSToolbarItem`
- Declared in: `NSSharingServicePickerToolbarItem.h`

- `@property (weak) id<NSSharingServicePickerToolbarItemDelegate> delegate;`

## class NSSharingServicePickerTouchBarItem

```objc
@interface NSSharingServicePickerTouchBarItem : NSTouchBarItem
```
- Inherits from: `NSTouchBarItem`
- Declared in: `NSSharingServicePickerTouchBarItem.h`

- `@property (weak) id<NSSharingServicePickerTouchBarItemDelegate> delegate;`
- `@property (getter=isEnabled) BOOL enabled;`
- `@property (copy) NSString *buttonTitle;`
- `@property (nullable, strong) NSImage *buttonImage;`
- `@property (nullable, strong) UIImage *buttonImage;`

## class NSSlider

```objc
@interface NSSlider : NSControl <NSAccessibilitySlider>
```
- Inherits from: `NSControl`
- Adopts: `NSAccessibilitySlider`
- Declared in: `NSSlider.h`

- `- (BOOL)acceptsFirstMouse:(nullable NSEvent *)event;`
- `@property NSSliderType sliderType API_AVAILABLE(macos(10.10));`
- `@property double minValue;`
- `@property double maxValue;`
- `@property double neutralValue API_AVAILABLE(macos(26.0));`
- `@property double altIncrementValue;`
- `@property (readonly) CGFloat knobThickness;`
- `@property (readwrite, getter=isVertical) BOOL vertical API_AVAILABLE(macos(10.12));`
- `@property (nullable, copy) NSColor *trackFillColor API_AVAILABLE(macos(10.12.2));`
- `@property NSTintProminence tintProminence API_AVAILABLE(macos(26.0));`

## class NSSliderAccessory

```objc
@interface NSSliderAccessory : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSSliderAccessory.h`

- `+ (NSSliderAccessory *)accessoryWithImage:(NSImage *)image;`
- `+ (NSSliderAccessory *)accessoryWithImage:(UIImage *)image API_AVAILABLE(ios(13.0));`
- `@property (copy) NSSliderAccessoryBehavior *behavior;`
- `@property (getter=isEnabled) BOOL enabled;`

## class NSSliderAccessoryBehavior

```objc
@interface NSSliderAccessoryBehavior : NSObject <NSCoding, NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding, NSCopying`
- Declared in: `NSSliderAccessory.h`

- `+ (NSSliderAccessoryBehavior *)behaviorWithTarget:(nullable id)target action:(SEL)action;`
- `+ (NSSliderAccessoryBehavior *)behaviorWithHandler:(void(^)(NSSliderAccessory *))handler;`
- `- (void)handleAction:(NSSliderAccessory *)sender;`
- `@property (class, readonly, copy) NSSliderAccessoryBehavior *automaticBehavior;`
- `@property (class, readonly, copy) NSSliderAccessoryBehavior *valueStepBehavior;`
- `@property (class, readonly, copy) NSSliderAccessoryBehavior *valueResetBehavior;`

## class NSSliderCell

```objc
@interface NSSliderCell : NSActionCell
```
- Inherits from: `NSActionCell`
- Declared in: `NSSliderCell.h`

- `- (NSRect)knobRectFlipped:(BOOL)flipped;`
- `- (NSRect)barRectFlipped:(BOOL)flipped API_AVAILABLE(macos(10.9));`
- `- (void)drawKnob:(NSRect)knobRect;`
- `- (void)drawKnob;`
- `- (void)drawBarInside:(NSRect)rect flipped:(BOOL)flipped;`
- `@property (class, readonly) BOOL prefersTrackingUntilMouseUp;`
- `@property double minValue;`
- `@property double maxValue;`
- `@property double altIncrementValue;`
- `@property NSSliderType sliderType;`
- `@property (readwrite, getter=isVertical) BOOL vertical API_AVAILABLE(macos(10.11));`
- `@property (readonly) NSRect trackRect;`
- `@property (readonly) CGFloat knobThickness;`

## class NSSliderTouchBarItem

```objc
@interface NSSliderTouchBarItem : NSTouchBarItem
```
- Inherits from: `NSTouchBarItem`
- Declared in: `NSSliderTouchBarItem.h`

- `@property (readonly, nonnull) NSView<NSUserInterfaceCompression> *view API_UNAVAILABLE(ios);`
- `@property (strong) NSSlider *slider API_UNAVAILABLE(ios);`
- `@property double doubleValue API_AVAILABLE(macos(10.15), ios(13.0));`
- `@property CGFloat minimumSliderWidth API_AVAILABLE(macos(10.15), ios(13.0));`
- `@property CGFloat maximumSliderWidth API_AVAILABLE(macos(10.15), ios(13.0));`
- `@property (nullable, copy) NSString *label;`
- `@property (strong, nullable) NSSliderAccessory *minimumValueAccessory;`
- `@property (strong, nullable) NSSliderAccessory *maximumValueAccessory;`
- `@property NSSliderAccessoryWidth valueAccessoryWidth;`
- `@property (weak, nullable) id target;`
- `@property (nullable) SEL action;`
- `@property (readwrite, copy, null_resettable) NSString *customizationLabel;`

## class NSSound

```objc
@interface NSSound : NSObject <NSCopying, NSSecureCoding, NSPasteboardReading, NSPasteboardWriting>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSSecureCoding, NSPasteboardReading, NSPasteboardWriting`
- Declared in: `NSSound.h`

- `+ (nullable NSSound *)soundNamed:(NSSoundName)name;`
- `- (nullable instancetype)initWithContentsOfURL:(NSURL *)url byReference:(BOOL)byRef;`
- `- (nullable instancetype)initWithContentsOfFile:(NSString *)path byReference:(BOOL)byRef;`
- `- (nullable instancetype)initWithData:(NSData *)data;`
- `- (BOOL)setName:(nullable NSSoundName)string;`
- `+ (BOOL)canInitWithPasteboard:(NSPasteboard *)pasteboard;`
- `- (nullable instancetype)initWithPasteboard:(NSPasteboard *)pasteboard;`
- `- (void)writeToPasteboard:(NSPasteboard *)pasteboard;`
- `- (BOOL)play;`
- `- (BOOL)pause;`
- `- (BOOL)resume;`
- `- (BOOL)stop;`
- `- (void)setChannelMapping:(null_unspecified NSArray *)channelMapping API_DEPRECATED("", macos(10.5,10.9));`
- `- (null_unspecified NSArray *)channelMapping API_DEPRECATED("", macos(10.5,10.9));`
- `@property (nullable, readonly, copy) NSSoundName name;`
- `@property (class, readonly, copy) NSArray<NSString *> *soundUnfilteredTypes API_AVAILABLE(macos(10.5));`
- `@property (getter=isPlaying, readonly) BOOL playing;`
- `@property (nullable, weak) id<NSSoundDelegate> delegate;`
- `@property (readonly) NSTimeInterval duration API_AVAILABLE(macos(10.5));`
- `@property float volume API_AVAILABLE(macos(10.5));`
- `@property NSTimeInterval currentTime API_AVAILABLE(macos(10.5));`
- `@property BOOL loops API_AVAILABLE(macos(10.5));`
- `@property (nullable, copy) NSSoundPlaybackDeviceIdentifier playbackDeviceIdentifier API_AVAILABLE(macos(10.5));`

## class NSSpeechRecognizer

```objc
@interface NSSpeechRecognizer : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSSpeechRecognizer.h`

- `- (nullable instancetype)init;`
- `- (void)startListening;`
- `- (void)stopListening;`
- `@property (nullable, weak) id<NSSpeechRecognizerDelegate> delegate;`
- `@property (nullable, copy) NSArray<NSString *> *commands;`
- `@property (nullable, copy) NSString *displayedCommandsTitle;`
- `@property BOOL listensInForegroundOnly;`
- `@property BOOL blocksOtherRecognizers;`

## class NSSpeechSynthesizer

```objc
@interface NSSpeechSynthesizer : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSSpeechSynthesizer.h`

- `- (nullable instancetype)initWithVoice:(nullable NSSpeechSynthesizerVoiceName)voice;`
- `- (BOOL)startSpeakingString:(NSString *)string;`
- `- (BOOL)startSpeakingString:(NSString *)string toURL:(NSURL *)url;`
- `- (void)stopSpeaking;`
- `- (void)stopSpeakingAtBoundary:(NSSpeechBoundary)boundary API_AVAILABLE(macos(10.5));`
- `- (void)pauseSpeakingAtBoundary:(NSSpeechBoundary)boundary API_AVAILABLE(macos(10.5));`
- `- (void)continueSpeaking API_AVAILABLE(macos(10.5));`
- `- (nullable NSSpeechSynthesizerVoiceName)voice;`
- `- (BOOL)setVoice:(nullable NSSpeechSynthesizerVoiceName)voice;`
- `- (void)addSpeechDictionary:(NSDictionary<NSSpeechDictionaryKey, id> *)speechDictionary API_AVAILABLE(macos(10.5));`
- `- (NSString *)phonemesFromText:(NSString *)text API_AVAILABLE(macos(10.5));`
- `- (nullable id)objectForProperty:(NSSpeechPropertyKey)property error:(NSError **)outError API_AVAILABLE(macos(10.5));`
- `- (BOOL)setObject:(nullable id)object forProperty:(NSSpeechPropertyKey)property error:(NSError **)outError API_AVAILABLE(macos(10.5));`
- `+ (NSDictionary<NSVoiceAttributeKey, id> *)attributesForVoice:(NSSpeechSynthesizerVoiceName)voice;`
- `@property (getter=isSpeaking, readonly) BOOL speaking;`
- `@property (nullable, weak) id<NSSpeechSynthesizerDelegate> delegate;`
- `@property float rate API_AVAILABLE(macos(10.5));`
- `@property float volume API_AVAILABLE(macos(10.5));`
- `@property BOOL usesFeedbackWindow;`
- `@property (class, readonly, getter=isAnyApplicationSpeaking) BOOL anyApplicationSpeaking;`
- `@property (class, readonly, copy) NSSpeechSynthesizerVoiceName defaultVoice;`
- `@property (class, readonly, copy) NSArray<NSSpeechSynthesizerVoiceName> *availableVoices;`

## class NSSpellChecker

```objc
@interface NSSpellChecker : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSSpellChecker.h`

- `+ (NSInteger)uniqueSpellDocumentTag;`
- `- (NSRange)checkSpellingOfString:(NSString *)stringToCheck startingAt:(NSInteger)startingOffset language:(nullable NSString *)language wrap:(BOOL)wrapFlag inSpellDocumentWithTag:(NSInteger)tag wordCount:(nullable NSInteger *)wordCount;`
- `- (NSRange)checkSpellingOfString:(NSString *)stringToCheck startingAt:(NSInteger)startingOffset;`
- `- (NSInteger)countWordsInString:(NSString *)stringToCount language:(nullable NSString *)language;`
- `- (NSRange)checkGrammarOfString:(NSString *)stringToCheck startingAt:(NSInteger)startingOffset language:(nullable NSString *)language wrap:(BOOL)wrapFlag inSpellDocumentWithTag:(NSInteger)tag details:(NSArray<NSDictionary<NSString *, id> *> * _Nullable * _Nullable)details API_AVAILABLE(macos(10.5));`
- `- (NSArray<NSTextCheckingResult *> *)checkString:(NSString *)stringToCheck range:(NSRange)range types:(NSTextCheckingTypes)checkingTypes options:(nullable NSDictionary<NSTextCheckingOptionKey, id> *)options inSpellDocumentWithTag:(NSInteger)tag orthography:(NSOrthography * _Nullable * _Nullable)orthography wordCount:(nullable NSInteger *)wordCount API_AVAILABLE(macos(10.6));`
- `- (NSInteger)requestCheckingOfString:(NSString *)stringToCheck range:(NSRange)range types:(NSTextCheckingTypes)checkingTypes options:(nullable NSDictionary<NSTextCheckingOptionKey, id> *)options inSpellDocumentWithTag:(NSInteger)tag completionHandler:(void (^ _Nullable)(NSInteger sequenceNumber, NSArray<NSTextCheckingResult *> *results, NSOrthography *orthography, NSInteger wordCount))completionHandler API_AVAILABLE(macos(10.6));`
- `- (NSInteger)requestCandidatesForSelectedRange:(NSRange)selectedRange inString:(NSString *)stringToCheck types:(NSTextCheckingTypes)checkingTypes options:(nullable NSDictionary<NSTextCheckingOptionKey, id> *)options inSpellDocumentWithTag:(NSInteger)tag completionHandler:(void (^ _Nullable)(NSInteger sequenceNumber, NSArray<NSTextCheckingResult *> *candidates))completionHandler API_AVAILABLE(macos(10.12.2));`
- `- (nullable NSMenu *)menuForResult:(NSTextCheckingResult *)result string:(NSString *)checkedString options:(nullable NSDictionary<NSTextCheckingOptionKey, id> *)options atLocation:(NSPoint)location inView:(NSView *)view API_AVAILABLE(macos(10.6));`
- `- (NSArray<NSString *> *)userQuotesArrayForLanguage:(NSString *)language API_AVAILABLE(macos(10.6));`
- `- (void)updateSpellingPanelWithMisspelledWord:(NSString *)word;`
- `- (void)updateSpellingPanelWithGrammarString:(NSString *)string detail:(NSDictionary<NSString *, id> *)detail API_AVAILABLE(macos(10.5));`
- `- (void)updatePanels API_AVAILABLE(macos(10.6));`
- `- (void)ignoreWord:(NSString *)wordToIgnore inSpellDocumentWithTag:(NSInteger)tag;`
- `- (nullable NSArray<NSString *> *)ignoredWordsInSpellDocumentWithTag:(NSInteger)tag;`
- `- (void)setIgnoredWords:(NSArray<NSString *> *)words inSpellDocumentWithTag:(NSInteger)tag;`
- `- (nullable NSArray<NSString *> *)guessesForWordRange:(NSRange)range inString:(NSString *)string language:(nullable NSString *)language inSpellDocumentWithTag:(NSInteger)tag API_AVAILABLE(macos(10.6));`
- `- (nullable NSString *)correctionForWordRange:(NSRange)range inString:(NSString *)string language:(NSString *)language inSpellDocumentWithTag:(NSInteger)tag API_AVAILABLE(macos(10.7));`
- `- (nullable NSArray<NSString *> *)completionsForPartialWordRange:(NSRange)range inString:(NSString *)string language:(nullable NSString *)language inSpellDocumentWithTag:(NSInteger)tag;`
- `- (nullable NSString *)languageForWordRange:(NSRange)range inString:(NSString *)string orthography:(nullable NSOrthography *)orthography API_AVAILABLE(macos(10.7));`
- `- (void)closeSpellDocumentWithTag:(NSInteger)tag;`
- `- (void)recordResponse:(NSCorrectionResponse)response toCorrection:(NSString *)correction forWord:(NSString *)word language:(nullable NSString *)language inSpellDocumentWithTag:(NSInteger)tag API_AVAILABLE(macos(10.7));`
- `- (void)showCorrectionIndicatorOfType:(NSCorrectionIndicatorType)type primaryString:(NSString *)primaryString alternativeStrings:(NSArray<NSString *> *)alternativeStrings forStringInRect:(NSRect)rectOfTypedString view:(NSView *)view completionHandler:(void (^ _Nullable)(NSString * _Null_unspecified acceptedString))completionBlock API_AVAILABLE(macos(10.7));`
- `- (void)dismissCorrectionIndicatorForView:(NSView *)view API_AVAILABLE(macos(10.7));`
- `- (void)showInlinePredictionForCandidates:(NSArray<NSTextCheckingResult *> *)candidates client:(id <NSTextInputClient>)client API_AVAILABLE(macos(14.0));`
- `- (BOOL)preventsAutocorrectionBeforeString:(NSString *)string language:(nullable NSString *)language API_AVAILABLE(macos(10.12));`
- `- (BOOL)deletesAutospaceBetweenString:(NSString *)precedingString andString:(NSString *)followingString language:(nullable NSString *)language API_AVAILABLE(macos(10.12.2));`
- `- (void)setWordFieldStringValue:(NSString *)string;`
- `- (void)learnWord:(NSString *)word;`
- `- (BOOL)hasLearnedWord:(NSString *)word API_AVAILABLE(macos(10.5));`
- `- (void)unlearnWord:(NSString *)word API_AVAILABLE(macos(10.5));`
- `- (NSString *)language;`
- `- (BOOL)setLanguage:(NSString *)language;`
- `@property (class, readonly, strong) NSSpellChecker *sharedSpellChecker;`
- `@property (class, readonly) BOOL sharedSpellCheckerExists;`
- `@property (readonly, copy) NSDictionary<NSString *, NSString *> *userReplacementsDictionary API_AVAILABLE(macos(10.6));`
- `@property (readonly, strong) NSPanel *spellingPanel;`
- `@property (nullable, strong) NSView *accessoryView;`
- `@property (readonly, strong) NSPanel *substitutionsPanel API_AVAILABLE(macos(10.6));`
- `@property (nullable, strong) NSViewController *substitutionsPanelAccessoryViewController API_AVAILABLE(macos(10.6));`
- `@property (readonly, copy) NSArray<NSString *> *availableLanguages API_AVAILABLE(macos(10.5));`
- `@property (readonly, copy) NSArray<NSString *> *userPreferredLanguages API_AVAILABLE(macos(10.6));`
- `@property BOOL automaticallyIdentifiesLanguages API_AVAILABLE(macos(10.6));`
- `@property (class, readonly, getter=isAutomaticTextReplacementEnabled) BOOL automaticTextReplacementEnabled API_AVAILABLE(macos(10.7));`
- `@property (class, readonly, getter=isAutomaticSpellingCorrectionEnabled) BOOL automaticSpellingCorrectionEnabled API_AVAILABLE(macos(10.7));`
- `@property (class, readonly, getter=isAutomaticQuoteSubstitutionEnabled) BOOL automaticQuoteSubstitutionEnabled API_AVAILABLE(macos(10.9));`
- `@property (class, readonly, getter=isAutomaticDashSubstitutionEnabled) BOOL automaticDashSubstitutionEnabled API_AVAILABLE(macos(10.9));`
- `@property (class, readonly, getter=isAutomaticCapitalizationEnabled) BOOL automaticCapitalizationEnabled API_AVAILABLE(macos(10.12));`
- `@property (class, readonly, getter=isAutomaticPeriodSubstitutionEnabled) BOOL automaticPeriodSubstitutionEnabled API_AVAILABLE(macos(10.12));`
- `@property (class, readonly, getter=isAutomaticTextCompletionEnabled) BOOL automaticTextCompletionEnabled API_AVAILABLE(macos(10.12.2));`
- `@property (class, readonly, getter=isAutomaticInlinePredictionEnabled) BOOL automaticInlinePredictionEnabled API_AVAILABLE(macos(14.0));`

## class NSSplitView

```objc
@interface NSSplitView : NSView
```
- Inherits from: `NSView`
- Declared in: `NSSplitView.h`

- `- (void)drawDividerInRect:(NSRect)rect;`
- `- (void)adjustSubviews;`
- `- (BOOL)isSubviewCollapsed:(NSView *)subview;`
- `- (CGFloat)minPossiblePositionOfDividerAtIndex:(NSInteger)dividerIndex API_AVAILABLE(macos(10.5));`
- `- (CGFloat)maxPossiblePositionOfDividerAtIndex:(NSInteger)dividerIndex API_AVAILABLE(macos(10.5));`
- `- (void)setPosition:(CGFloat)position ofDividerAtIndex:(NSInteger)dividerIndex API_AVAILABLE(macos(10.5));`
- `- (NSLayoutPriority)holdingPriorityForSubviewAtIndex:(NSInteger)subviewIndex API_AVAILABLE(macos(10.8));`
- `- (void)setHoldingPriority:(NSLayoutPriority)priority forSubviewAtIndex:(NSInteger)subviewIndex API_AVAILABLE(macos(10.8));`
- `@property (getter=isVertical) BOOL vertical;`
- `@property NSSplitViewDividerStyle dividerStyle API_AVAILABLE(macos(10.5));`
- `@property (nullable, copy) NSSplitViewAutosaveName autosaveName API_AVAILABLE(macos(10.5));`
- `@property (nullable, weak) id<NSSplitViewDelegate> delegate;`
- `@property (readonly, copy) NSColor *dividerColor API_AVAILABLE(macos(10.5));`
- `@property (readonly) CGFloat dividerThickness;`

## class NSSplitViewController

```objc
@interface NSSplitViewController : NSViewController <NSSplitViewDelegate, NSUserInterfaceValidations>
```
- Inherits from: `NSViewController`
- Adopts: `NSSplitViewDelegate, NSUserInterfaceValidations`
- Declared in: `NSSplitViewController.h`

- `- (void)addSplitViewItem:(NSSplitViewItem *)splitViewItem;`
- `- (void)insertSplitViewItem:(NSSplitViewItem *)splitViewItem atIndex:(NSInteger)index;`
- `- (void)removeSplitViewItem:(NSSplitViewItem *)splitViewItem;`
- `- (nullable NSSplitViewItem *)splitViewItemForViewController:(NSViewController *)viewController;`
- `- (BOOL)validateUserInterfaceItem:(id<NSValidatedUserInterfaceItem>)item API_AVAILABLE(macos(10.11));`
- `- (void)viewDidLoad NS_REQUIRES_SUPER;`
- `- (BOOL)splitView:(NSSplitView *)splitView canCollapseSubview:(NSView *)subview NS_REQUIRES_SUPER;`
- `- (BOOL)splitView:(NSSplitView *)splitView shouldCollapseSubview:(NSView *)subview forDoubleClickOnDividerAtIndex:(NSInteger)dividerIndex NS_REQUIRES_SUPER API_DEPRECATED("NSSplitView no longer supports collapsing sections via double-click. This delegate method is never called, and NSSplitViewController's implementation always returns NO.", macos(10.5,10.15));`
- `- (BOOL)splitView:(NSSplitView *)splitView shouldHideDividerAtIndex:(NSInteger)dividerIndex NS_REQUIRES_SUPER;`
- `- (NSRect)splitView:(NSSplitView *)splitView effectiveRect:(NSRect)proposedEffectiveRect forDrawnRect:(NSRect)drawnRect ofDividerAtIndex:(NSInteger)dividerIndex NS_REQUIRES_SUPER;`
- `- (NSRect)splitView:(NSSplitView *)splitView additionalEffectiveRectOfDividerAtIndex:(NSInteger)dividerIndex NS_REQUIRES_SUPER;`
- `@property (strong) NSSplitView *splitView;`
- `@property (copy) NSArray<__kindof NSSplitViewItem *> *splitViewItems;`
- `@property CGFloat minimumThicknessForInlineSidebars API_AVAILABLE(macos(10.11));`

## class NSSplitViewItem

```objc
@interface NSSplitViewItem : NSObject <NSAnimatablePropertyContainer, NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSAnimatablePropertyContainer, NSCoding`
- Declared in: `NSSplitViewItem.h`

- `+ (instancetype)splitViewItemWithViewController:(NSViewController *)viewController;`
- `+ (instancetype)sidebarWithViewController:(NSViewController *)viewController API_AVAILABLE(macos(10.11));`
- `+ (instancetype)contentListWithViewController:(NSViewController *)viewController API_AVAILABLE(macos(10.11));`
- `+ (instancetype)inspectorWithViewController:(NSViewController *)viewController API_AVAILABLE(macos(11.0));`
- `- (void)addTopAlignedAccessoryViewController:(NSSplitViewItemAccessoryViewController *)childViewController API_AVAILABLE(macos(26.0));`
- `- (void)insertTopAlignedAccessoryViewController:(NSSplitViewItemAccessoryViewController *)childViewController atIndex:(NSInteger)index API_AVAILABLE(macos(26.0));`
- `- (void)removeTopAlignedAccessoryViewControllerAtIndex:(NSInteger)index API_AVAILABLE(macos(26.0));`
- `- (void)addBottomAlignedAccessoryViewController:(NSSplitViewItemAccessoryViewController *)childViewController API_AVAILABLE(macos(26.0));`
- `- (void)insertBottomAlignedAccessoryViewController:(NSSplitViewItemAccessoryViewController *)childViewController atIndex:(NSInteger)index API_AVAILABLE(macos(26.0));`
- `- (void)removeBottomAlignedAccessoryViewControllerAtIndex:(NSInteger)index API_AVAILABLE(macos(26.0));`
- `@property (readonly) NSSplitViewItemBehavior behavior API_AVAILABLE(macos(10.11));`
- `@property (strong) NSViewController *viewController;`
- `@property (getter=isCollapsed) BOOL collapsed;`
- `@property BOOL canCollapse;`
- `@property NSSplitViewItemCollapseBehavior collapseBehavior API_AVAILABLE(macos(10.11));`
- `@property CGFloat minimumThickness API_AVAILABLE(macos(10.11));`
- `@property CGFloat maximumThickness API_AVAILABLE(macos(10.11));`
- `@property CGFloat preferredThicknessFraction API_AVAILABLE(macos(10.11));`
- `@property NSLayoutPriority holdingPriority;`
- `@property CGFloat automaticMaximumThickness API_AVAILABLE(macos(10.11));`
- `@property (getter=isSpringLoaded) BOOL springLoaded API_AVAILABLE(macos(10.11));`
- `@property BOOL canCollapseFromWindowResize API_AVAILABLE(macos(10.14));`
- `@property BOOL allowsFullHeightLayout API_AVAILABLE(macos(11.0));`
- `@property NSTitlebarSeparatorStyle titlebarSeparatorStyle API_AVAILABLE(macos(11.0));`
- `@property BOOL automaticallyAdjustsSafeAreaInsets API_AVAILABLE(macos(26.0));`
- `@property (copy) NSArray<NSSplitViewItemAccessoryViewController *> *topAlignedAccessoryViewControllers API_AVAILABLE(macos(26.0));`
- `@property (copy) NSArray<NSSplitViewItemAccessoryViewController *> *bottomAlignedAccessoryViewControllers API_AVAILABLE(macos(26.0));`

## class NSSplitViewItemAccessoryViewController

```objc
@interface NSSplitViewItemAccessoryViewController : NSViewController <NSAnimatablePropertyContainer>
```
- Inherits from: `NSViewController`
- Adopts: `NSAnimatablePropertyContainer`
- Declared in: `NSSplitViewItemAccessoryViewController.h`

- `- (void)viewWillAppear NS_REQUIRES_SUPER;`
- `- (void)viewDidAppear NS_REQUIRES_SUPER;`
- `- (void)viewWillDisappear NS_REQUIRES_SUPER;`
- `- (void)viewDidDisappear NS_REQUIRES_SUPER;`
- `@property (getter=isHidden) BOOL hidden;`
- `@property BOOL automaticallyAppliesContentInsets;`
- `@property (strong) NSScrollEdgeEffectStyle *preferredScrollEdgeEffectStyle API_AVAILABLE(macos(26.1));`

## class NSStackView

```objc
@interface NSStackView : NSView
```
- Inherits from: `NSView`
- Declared in: `NSStackView.h`

- `+ (instancetype)stackViewWithViews:(NSArray<NSView *> *)views;`
- `- (void)setCustomSpacing:(CGFloat)spacing afterView:(NSView *)view;`
- `- (CGFloat)customSpacingAfterView:(NSView *)view;`
- `- (void)addArrangedSubview:(NSView *)view API_AVAILABLE(macos(10.11));`
- `- (void)insertArrangedSubview:(NSView *)view atIndex:(NSInteger)index API_AVAILABLE(macos(10.11));`
- `- (void)removeArrangedSubview:(NSView *)view API_AVAILABLE(macos(10.11));`
- `- (void)setVisibilityPriority:(NSStackViewVisibilityPriority)priority forView:(NSView *)view;`
- `- (NSStackViewVisibilityPriority)visibilityPriorityForView:(NSView *)view;`
- `- (NSLayoutPriority)clippingResistancePriorityForOrientation:(NSLayoutConstraintOrientation)orientation;`
- `- (void)setClippingResistancePriority:(NSLayoutPriority)clippingResistancePriority forOrientation:(NSLayoutConstraintOrientation)orientation;`
- `- (NSLayoutPriority)huggingPriorityForOrientation:(NSLayoutConstraintOrientation)orientation;`
- `- (void)setHuggingPriority:(NSLayoutPriority)huggingPriority forOrientation:(NSLayoutConstraintOrientation)orientation;`
- `@property (nullable, weak) id<NSStackViewDelegate> delegate;`
- `@property NSUserInterfaceLayoutOrientation orientation;`
- `@property NSLayoutAttribute alignment;`
- `@property NSEdgeInsets edgeInsets;`
- `@property NSStackViewDistribution distribution API_AVAILABLE(macos(10.11));`
- `@property CGFloat spacing;`
- `@property BOOL detachesHiddenViews API_AVAILABLE(macos(10.11));`
- `@property (readonly, copy) NSArray<__kindof NSView *> *arrangedSubviews API_AVAILABLE(macos(10.11));`
- `@property (readonly, copy) NSArray<__kindof NSView *> *detachedViews;`

## class NSStatusBar

```objc
@interface NSStatusBar : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSStatusBar.h`

- `- (NSStatusItem *)statusItemWithLength:(CGFloat)length;`
- `- (void)removeStatusItem:(NSStatusItem *)item;`
- `@property (class, strong, readonly) NSStatusBar *systemStatusBar;`
- `@property (getter=isVertical, readonly) BOOL vertical;`
- `@property (readonly) CGFloat thickness;`

## class NSStatusBarButton

```objc
@interface NSStatusBarButton : NSButton
```
- Inherits from: `NSButton`
- Declared in: `NSStatusBarButton.h`

- `@property BOOL appearsDisabled;`

## class NSStatusItem

```objc
@interface NSStatusItem : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSStatusItem.h`

- `@property (readonly, weak) NSStatusBar *statusBar;`
- `@property CGFloat length;`
- `@property (nullable, strong) NSMenu *menu;`
- `@property (nullable, readonly, strong) NSStatusBarButton *button API_AVAILABLE(macos(10.10));`
- `@property (assign) NSStatusItemBehavior behavior API_AVAILABLE(macos(10.12));`
- `@property (assign, getter=isVisible) BOOL visible API_AVAILABLE(macos(10.12));`
- `@property (null_resettable, copy) NSStatusItemAutosaveName autosaveName API_AVAILABLE(macos(10.12));`

## class NSStepper

```objc
@interface NSStepper : NSControl <NSAccessibilityStepper>
```
- Inherits from: `NSControl`
- Adopts: `NSAccessibilityStepper`
- Declared in: `NSStepper.h`

- `@property double minValue;`
- `@property double maxValue;`
- `@property double increment;`
- `@property BOOL valueWraps;`
- `@property BOOL autorepeat;`

## class NSStepperCell

```objc
@interface NSStepperCell : NSActionCell
```
- Inherits from: `NSActionCell`
- Declared in: `NSStepperCell.h`

- `@property double minValue;`
- `@property double maxValue;`
- `@property double increment;`
- `@property BOOL valueWraps;`
- `@property BOOL autorepeat;`

## class NSStepperTouchBarItem

```objc
@interface NSStepperTouchBarItem : NSTouchBarItem
```
- Inherits from: `NSTouchBarItem`
- Declared in: `NSStepperTouchBarItem.h`

- `+ (instancetype)stepperTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier formatter:(NSFormatter *)formatter;`
- `+ (instancetype)stepperTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier drawingHandler:(void (^)(NSRect rect, double value))drawingHandler;`
- `@property double maxValue;`
- `@property double minValue;`
- `@property double increment;`
- `@property double value;`
- `@property (weak, nullable) id target;`
- `@property (nullable) SEL action;`
- `@property (copy, null_resettable) NSString *customizationLabel;`

## class NSStoryboard

```objc
@interface NSStoryboard : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSStoryboard.h`

- `+ (instancetype)storyboardWithName:(NSStoryboardName)name bundle:(nullable NSBundle *)storyboardBundleOrNil;`
- `- (nullable id)instantiateInitialController;`
- `- (nullable id)instantiateInitialControllerWithCreator:(nullable NS_NOESCAPE NSStoryboardControllerCreator)block API_AVAILABLE(macos(10.15));`
- `- (id)instantiateControllerWithIdentifier:(NSStoryboardSceneIdentifier)identifier;`
- `- (id)instantiateControllerWithIdentifier:(NSStoryboardSceneIdentifier)identifier creator:(nullable NS_NOESCAPE NSStoryboardControllerCreator)block API_AVAILABLE(macos(10.15));`
- `@property (class, readonly, strong, nullable) NSStoryboard *mainStoryboard API_AVAILABLE(macos(10.13));`

## class NSStoryboardSegue

```objc
@interface NSStoryboardSegue : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSStoryboardSegue.h`

- `+ (instancetype)segueWithIdentifier:(NSStoryboardSegueIdentifier)identifier source:(id)sourceController destination:(id)destinationController performHandler:(void (^)(void))performHandler;`
- `- (instancetype)initWithIdentifier:(NSStoryboardSegueIdentifier)identifier source:(id)sourceController destination:(id)destinationController NS_DESIGNATED_INITIALIZER;`
- `- (void)perform;`
- `@property (nullable, readonly, copy) NSStoryboardSegueIdentifier identifier;`
- `@property (readonly, strong) id sourceController;`
- `@property (readonly, strong) id destinationController;`

## class NSStringDrawingContext

```objc
@interface NSStringDrawingContext : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSStringDrawing.h`

- `@property CGFloat minimumScaleFactor;`
- `@property (readonly) CGFloat actualScaleFactor;`
- `@property (readonly) CGRect totalBounds;`

## class NSSwitch

```objc
@interface NSSwitch : NSControl <NSAccessibilitySwitch>
```
- Inherits from: `NSControl`
- Adopts: `NSAccessibilitySwitch`
- Declared in: `NSSwitch.h`

- `@property NSControlStateValue state;`

## class NSTabView

```objc
@interface NSTabView : NSView
```
- Inherits from: `NSView`
- Declared in: `NSTabView.h`

- `- (void)selectTabViewItem:(nullable NSTabViewItem *)tabViewItem;`
- `- (void)selectTabViewItemAtIndex:(NSInteger)index;`
- `- (void)selectTabViewItemWithIdentifier:(id)identifier;`
- `- (void)takeSelectedTabViewItemFromSender:(nullable id)sender;`
- `- (void)selectFirstTabViewItem:(nullable id)sender;`
- `- (void)selectLastTabViewItem:(nullable id)sender;`
- `- (void)selectNextTabViewItem:(nullable id)sender;`
- `- (void)selectPreviousTabViewItem:(nullable id)sender;`
- `- (void)addTabViewItem:(NSTabViewItem *)tabViewItem;`
- `- (void)insertTabViewItem:(NSTabViewItem *)tabViewItem atIndex:(NSInteger)index;`
- `- (void)removeTabViewItem:(NSTabViewItem *)tabViewItem;`
- `- (nullable NSTabViewItem *)tabViewItemAtPoint:(NSPoint)point;`
- `- (NSInteger)indexOfTabViewItem:(NSTabViewItem *)tabViewItem;`
- `- (NSTabViewItem *)tabViewItemAtIndex:(NSInteger)index;`
- `- (NSInteger)indexOfTabViewItemWithIdentifier:(id)identifier;`
- `@property (nullable, readonly, strong) NSTabViewItem *selectedTabViewItem;`
- `@property (strong) NSFont *font;`
- `@property NSTabViewType tabViewType;`
- `@property NSTabPosition tabPosition API_AVAILABLE(macos(10.12));`
- `@property NSTabViewBorderType tabViewBorderType API_AVAILABLE(macos(10.12));`
- `@property (copy) NSArray<__kindof NSTabViewItem *> *tabViewItems;`
- `@property BOOL allowsTruncatedLabels;`
- `@property (readonly) NSSize minimumSize;`
- `@property BOOL drawsBackground;`
- `@property NSControlSize controlSize;`
- `@property (nullable, weak) id<NSTabViewDelegate> delegate;`
- `@property (readonly) NSRect contentRect;`
- `@property (readonly) NSInteger numberOfTabViewItems;`
- `@property NSControlTint controlTint API_DEPRECATED("The controlTint property is not respected on 10.14 and later.", macos(10.0, 10.14));`

## class NSTabViewController

```objc
@interface NSTabViewController : NSViewController <NSTabViewDelegate, NSToolbarDelegate>
```
- Inherits from: `NSViewController`
- Adopts: `NSTabViewDelegate, NSToolbarDelegate`
- Declared in: `NSTabViewController.h`

- `- (void)addTabViewItem:(NSTabViewItem *)tabViewItem;`
- `- (void)insertTabViewItem:(NSTabViewItem *)tabViewItem atIndex:(NSInteger)index;`
- `- (void)removeTabViewItem:(NSTabViewItem *)tabViewItem;`
- `- (nullable NSTabViewItem *)tabViewItemForViewController:(NSViewController *)viewController;`
- `- (void)viewDidLoad NS_REQUIRES_SUPER;`
- `- (void)tabView:(NSTabView *)tabView willSelectTabViewItem:(nullable NSTabViewItem *)tabViewItem NS_REQUIRES_SUPER;`
- `- (void)tabView:(NSTabView *)tabView didSelectTabViewItem:(nullable NSTabViewItem *)tabViewItem NS_REQUIRES_SUPER;`
- `- (BOOL)tabView:(NSTabView *)tabView shouldSelectTabViewItem:(nullable NSTabViewItem *)tabViewItem NS_REQUIRES_SUPER;`
- `- (nullable NSToolbarItem *)toolbar:(NSToolbar *)toolbar itemForItemIdentifier:(NSToolbarItemIdentifier)itemIdentifier willBeInsertedIntoToolbar:(BOOL)flag NS_REQUIRES_SUPER;`
- `- (NSArray<NSToolbarItemIdentifier> *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar NS_REQUIRES_SUPER;`
- `- (NSArray<NSToolbarItemIdentifier> *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar NS_REQUIRES_SUPER;`
- `- (NSArray<NSToolbarItemIdentifier> *)toolbarSelectableItemIdentifiers:(NSToolbar *)toolbar NS_REQUIRES_SUPER;`
- `@property NSTabViewControllerTabStyle tabStyle;`
- `@property (strong) NSTabView *tabView;`
- `@property NSViewControllerTransitionOptions transitionOptions;`
- `@property BOOL canPropagateSelectedChildViewControllerTitle;`
- `@property (copy) NSArray<__kindof NSTabViewItem *> *tabViewItems;`
- `@property NSInteger selectedTabViewItemIndex;`

## class NSTabViewItem

```objc
@interface NSTabViewItem : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSTabViewItem.h`

- `+ (instancetype)tabViewItemWithViewController:(NSViewController *)viewController API_AVAILABLE(macos(10.10));`
- `- (instancetype)initWithIdentifier:(nullable id)identifier;`
- `- (void)drawLabel:(BOOL)shouldTruncateLabel inRect:(NSRect)labelRect;`
- `- (NSSize)sizeOfLabel:(BOOL)computeMin;`
- `@property (strong, nullable) id identifier;`
- `@property (copy) NSColor *color;`
- `@property (copy) NSString *label;`
- `@property (nullable, strong) NSImage *image API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) NSView *view;`
- `@property (nullable, strong) NSViewController *viewController API_AVAILABLE(macos(10.10));`
- `@property (readonly) NSTabState tabState;`
- `@property (nullable, readonly) NSTabView *tabView;`
- `@property (nullable, weak) NSView *initialFirstResponder;`
- `@property (nullable, copy) NSString *toolTip API_AVAILABLE(macos(10.6));`

## class NSTableCellView

```objc
@interface NSTableCellView : NSView
```
- Inherits from: `NSView`
- Declared in: `NSTableCellView.h`

- `@property (nullable, strong) id objectValue;`
- `@property (nullable, assign) IBOutlet NSTextField *textField;`
- `@property (nullable, assign) IBOutlet NSImageView *imageView;`
- `@property NSBackgroundStyle backgroundStyle;`
- `@property NSTableViewRowSizeStyle rowSizeStyle;`
- `@property (readonly, strong) NSArray<NSDraggingImageComponent *> *draggingImageComponents;`

## class NSTableColumn

```objc
@interface NSTableColumn : NSObject <NSCoding, NSUserInterfaceItemIdentification>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding, NSUserInterfaceItemIdentification`
- Declared in: `NSTableColumn.h`

- `- (instancetype)initWithIdentifier:(NSUserInterfaceItemIdentifier)identifier NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)sizeToFit;`
- `@property (copy) NSUserInterfaceItemIdentifier identifier;`
- `@property (nullable, weak) NSTableView *tableView;`
- `@property CGFloat width;`
- `@property CGFloat minWidth;`
- `@property CGFloat maxWidth;`
- `@property (copy) NSString *title;`
- `@property (strong) __kindof NSTableHeaderCell *headerCell;`
- `@property (getter=isEditable) BOOL editable;`
- `@property (nullable, copy) NSSortDescriptor *sortDescriptorPrototype;`
- `@property NSTableColumnResizingOptions resizingMask;`
- `@property (nullable, copy) NSString *headerToolTip API_AVAILABLE(macos(10.5));`
- `@property (getter=isHidden) BOOL hidden API_AVAILABLE(macos(10.5));`

## class NSTableHeaderCell

```objc
@interface NSTableHeaderCell : NSTextFieldCell
```
- Inherits from: `NSTextFieldCell`
- Declared in: `NSTableHeaderCell.h`

- `- (void)drawSortIndicatorWithFrame:(NSRect)cellFrame inView:(NSView *)controlView ascending:(BOOL)ascending priority:(NSInteger)priority;`
- `- (NSRect)sortIndicatorRectForBounds:(NSRect)rect;`

## class NSTableHeaderView

```objc
@interface NSTableHeaderView : NSView <NSViewToolTipOwner>
```
- Inherits from: `NSView`
- Adopts: `NSViewToolTipOwner`
- Declared in: `NSTableHeaderView.h`

- `- (NSRect)headerRectOfColumn:(NSInteger)column;`
- `- (NSInteger)columnAtPoint:(NSPoint)point;`
- `@property (nullable, weak) NSTableView *tableView;`
- `@property (readonly) NSInteger draggedColumn;`
- `@property (readonly) CGFloat draggedDistance;`
- `@property (readonly) NSInteger resizedColumn;`

## class NSTableRowView

```objc
@interface NSTableRowView : NSView <NSAccessibilityRow>
```
- Inherits from: `NSView`
- Adopts: `NSAccessibilityRow`
- Declared in: `NSTableRowView.h`

- `- (void)drawBackgroundInRect:(NSRect)dirtyRect;`
- `- (void)drawSelectionInRect:(NSRect)dirtyRect;`
- `- (void)drawSeparatorInRect:(NSRect)dirtyRect;`
- `- (void)drawDraggingDestinationFeedbackInRect:(NSRect)dirtyRect;`
- `- (nullable id)viewAtColumn:(NSInteger)column;`
- `@property NSTableViewSelectionHighlightStyle selectionHighlightStyle;`
- `@property(getter=isEmphasized) BOOL emphasized;`
- `@property(getter=isGroupRowStyle) BOOL groupRowStyle;`
- `@property(getter=isSelected) BOOL selected;`
- `@property(getter=isPreviousRowSelected) BOOL previousRowSelected API_AVAILABLE(macos(10.10));`
- `@property(getter=isNextRowSelected) BOOL nextRowSelected API_AVAILABLE(macos(10.10));`
- `@property(getter=isFloating) BOOL floating;`
- `@property(getter=isTargetForDropOperation) BOOL targetForDropOperation;`
- `@property NSTableViewDraggingDestinationFeedbackStyle draggingDestinationFeedbackStyle;`
- `@property CGFloat indentationForDropOperation;`
- `@property(readonly) NSBackgroundStyle interiorBackgroundStyle;`
- `@property(copy) NSColor *backgroundColor;`
- `@property(readonly) NSInteger numberOfColumns;`

## class NSTableView

```objc
@interface NSTableView : NSControl <NSUserInterfaceValidations, NSTextViewDelegate, NSDraggingSource, NSAccessibilityTable>
```
- Inherits from: `NSControl`
- Adopts: `NSUserInterfaceValidations, NSTextViewDelegate, NSDraggingSource, NSAccessibilityTable`
- Declared in: `NSTableView.h`

- `- (instancetype)initWithFrame:(NSRect)frameRect NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)noteHeightOfRowsWithIndexesChanged:(NSIndexSet *)indexSet;`
- `- (void)addTableColumn:(NSTableColumn *)tableColumn;`
- `- (void)removeTableColumn:(NSTableColumn *)tableColumn;`
- `- (void)moveColumn:(NSInteger)oldIndex toColumn:(NSInteger)newIndex;`
- `- (NSInteger)columnWithIdentifier:(NSUserInterfaceItemIdentifier)identifier;`
- `- (nullable NSTableColumn *)tableColumnWithIdentifier:(NSUserInterfaceItemIdentifier)identifier;`
- `- (void)tile;`
- `- (void)sizeToFit;`
- `- (void)sizeLastColumnToFit;`
- `- (void)scrollRowToVisible:(NSInteger)row;`
- `- (void)scrollColumnToVisible:(NSInteger)column;`
- `- (void)reloadData;`
- `- (void)noteNumberOfRowsChanged;`
- `- (void)reloadDataForRowIndexes:(NSIndexSet *)rowIndexes columnIndexes:(NSIndexSet *)columnIndexes API_AVAILABLE(macos(10.6));`
- `- (void)setIndicatorImage:(nullable NSImage *)image inTableColumn:(NSTableColumn *)tableColumn;`
- `- (nullable NSImage *)indicatorImageInTableColumn:(NSTableColumn *)tableColumn;`
- `- (BOOL)canDragRowsWithIndexes:(NSIndexSet *)rowIndexes atPoint:(NSPoint)mouseDownPoint;`
- `- (NSImage *)dragImageForRowsWithIndexes:(NSIndexSet *)dragRows tableColumns:(NSArray<NSTableColumn *> *)tableColumns event:(NSEvent *)dragEvent offset:(NSPointPointer)dragImageOffset;`
- `- (void)setDraggingSourceOperationMask:(NSDragOperation)mask forLocal:(BOOL)isLocal;`
- `- (void)setDropRow:(NSInteger)row dropOperation:(NSTableViewDropOperation)dropOperation;`
- `- (void)selectAll:(nullable id)sender;`
- `- (void)deselectAll:(nullable id)sender;`
- `- (void)selectColumnIndexes:(NSIndexSet *)indexes byExtendingSelection:(BOOL)extend;`
- `- (void)selectRowIndexes:(NSIndexSet *)indexes byExtendingSelection:(BOOL)extend;`
- `- (void)deselectColumn:(NSInteger)column;`
- `- (void)deselectRow:(NSInteger)row;`
- `- (BOOL)isColumnSelected:(NSInteger)column;`
- `- (BOOL)isRowSelected:(NSInteger)row;`
- `- (NSRect)rectOfColumn:(NSInteger)column;`
- `- (NSRect)rectOfRow:(NSInteger)row;`
- `- (NSIndexSet *)columnIndexesInRect:(NSRect)rect API_AVAILABLE(macos(10.5));`
- `- (NSRange)rowsInRect:(NSRect)rect;`
- `- (NSInteger)columnAtPoint:(NSPoint)point;`
- `- (NSInteger)rowAtPoint:(NSPoint)point;`
- `- (NSRect)frameOfCellAtColumn:(NSInteger)column row:(NSInteger)row;`
- `- (void)editColumn:(NSInteger)column row:(NSInteger)row withEvent:(nullable NSEvent *)event select:(BOOL)select;`
- `- (void)drawRow:(NSInteger)row clipRect:(NSRect)clipRect;`
- `- (void)highlightSelectionInClipRect:(NSRect)clipRect;`
- `- (void)drawGridInClipRect:(NSRect)clipRect;`
- `- (void)drawBackgroundInClipRect:(NSRect)clipRect;`
- `- (nullable __kindof NSView *)viewAtColumn:(NSInteger)column row:(NSInteger)row makeIfNecessary:(BOOL)makeIfNecessary API_AVAILABLE(macos(10.7));`
- `- (nullable __kindof NSTableRowView *)rowViewAtRow:(NSInteger)row makeIfNecessary:(BOOL)makeIfNecessary API_AVAILABLE(macos(10.7));`
- `- (NSInteger)rowForView:(NSView *)view API_AVAILABLE(macos(10.7));`
- `- (NSInteger)columnForView:(NSView *)view API_AVAILABLE(macos(10.7));`
- `- (nullable __kindof NSView *)makeViewWithIdentifier:(NSUserInterfaceItemIdentifier)identifier owner:(nullable id)owner API_AVAILABLE(macos(10.7));`
- `- (void)enumerateAvailableRowViewsUsingBlock:(void (NS_NOESCAPE ^)(__kindof NSTableRowView *rowView, NSInteger row))handler API_AVAILABLE(macos(10.7));`
- `- (void)beginUpdates API_AVAILABLE(macos(10.7));`
- `- (void)endUpdates API_AVAILABLE(macos(10.7));`
- `- (void)insertRowsAtIndexes:(NSIndexSet *)indexes withAnimation:(NSTableViewAnimationOptions)animationOptions API_AVAILABLE(macos(10.7));`
- `- (void)removeRowsAtIndexes:(NSIndexSet *)indexes withAnimation:(NSTableViewAnimationOptions)animationOptions API_AVAILABLE(macos(10.7));`
- `- (void)moveRowAtIndex:(NSInteger)oldIndex toIndex:(NSInteger)newIndex API_AVAILABLE(macos(10.7));`
- `- (void)hideRowsAtIndexes:(NSIndexSet *)indexes withAnimation:(NSTableViewAnimationOptions)rowAnimation API_AVAILABLE(macos(10.11));`
- `- (void)unhideRowsAtIndexes:(NSIndexSet *)indexes withAnimation:(NSTableViewAnimationOptions)rowAnimation API_AVAILABLE(macos(10.11));`
- `- (void)registerNib:(nullable NSNib *)nib forIdentifier:(NSUserInterfaceItemIdentifier)identifier API_AVAILABLE(macos(10.8));`
- `- (void)didAddRowView:(NSTableRowView *)rowView forRow:(NSInteger)row API_AVAILABLE(macos(10.7));`
- `- (void)didRemoveRowView:(NSTableRowView *)rowView forRow:(NSInteger)row API_AVAILABLE(macos(10.7));`
- `@property (nullable, weak) id <NSTableViewDataSource> dataSource;`
- `@property (nullable, weak) id <NSTableViewDelegate> delegate;`
- `@property (nullable, strong) NSTableHeaderView *headerView;`
- `@property (nullable, strong) NSView *cornerView;`
- `@property BOOL allowsColumnReordering;`
- `@property BOOL allowsColumnResizing;`
- `@property NSTableViewColumnAutoresizingStyle columnAutoresizingStyle;`
- `@property NSTableViewGridLineStyle gridStyleMask;`
- `@property NSSize intercellSpacing;`
- `@property BOOL usesAlternatingRowBackgroundColors;`
- `@property (copy) NSColor *backgroundColor;`
- `@property (copy) NSColor *gridColor;`
- `@property NSTableViewRowSizeStyle rowSizeStyle API_AVAILABLE(macos(10.7));`
- `@property (readonly) NSTableViewRowSizeStyle effectiveRowSizeStyle API_AVAILABLE(macos(10.7));`
- `@property CGFloat rowHeight;`
- `@property (readonly, copy) NSArray<NSTableColumn *> *tableColumns;`
- `@property (readonly) NSInteger numberOfColumns;`
- `@property (readonly) NSInteger numberOfRows;`
- `@property (readonly) NSInteger editedColumn;`
- `@property (readonly) NSInteger editedRow;`
- `@property (readonly) NSInteger clickedColumn;`
- `@property (readonly) NSInteger clickedRow;`
- `@property (nullable) SEL doubleAction;`
- `@property (copy) NSArray<NSSortDescriptor *> *sortDescriptors;`
- `@property (nullable, weak) NSTableColumn *highlightedTableColumn;`
- `@property BOOL verticalMotionCanBeginDrag;`
- `@property BOOL allowsMultipleSelection;`
- `@property BOOL allowsEmptySelection;`
- `@property BOOL allowsColumnSelection;`
- `@property (readonly, copy) NSIndexSet *selectedColumnIndexes;`
- `@property (readonly, copy) NSIndexSet *selectedRowIndexes;`
- `@property (readonly) NSInteger selectedColumn;`
- `@property (readonly) NSInteger selectedRow;`
- `@property (readonly) NSInteger numberOfSelectedColumns;`
- `@property (readonly) NSInteger numberOfSelectedRows;`
- `@property BOOL allowsTypeSelect API_AVAILABLE(macos(10.5));`
- `@property NSTableViewStyle style API_AVAILABLE(macos(11.0));`
- `@property (readonly) NSTableViewStyle effectiveStyle API_AVAILABLE(macos(11.0));`
- `@property NSTableViewSelectionHighlightStyle selectionHighlightStyle API_AVAILABLE(macos(10.5));`
- `@property NSTableViewDraggingDestinationFeedbackStyle draggingDestinationFeedbackStyle API_AVAILABLE(macos(10.6));`
- `@property (nullable, copy) NSTableViewAutosaveName autosaveName;`
- `@property BOOL autosaveTableColumns;`
- `@property BOOL floatsGroupRows API_AVAILABLE(macos(10.7));`
- `@property BOOL rowActionsVisible API_AVAILABLE(macos(10.11));`
- `@property (readonly, copy) NSIndexSet *hiddenRowIndexes API_AVAILABLE(macos(10.11));`
- `@property (nullable, readonly, copy) NSDictionary<NSUserInterfaceItemIdentifier, NSNib *> *registeredNibsByIdentifier API_AVAILABLE(macos(10.8));`
- `@property BOOL usesStaticContents API_AVAILABLE(macos(10.10));`
- `@property NSUserInterfaceLayoutDirection userInterfaceLayoutDirection API_AVAILABLE(macos(10.8));`
- `@property BOOL usesAutomaticRowHeights API_AVAILABLE(macos(10.13));`

## class NSTableViewDiffableDataSource

```objc
@interface NSTableViewDiffableDataSource<SectionIdentifierType,ItemIdentifierType>
```
- Adopts: `SectionIdentifierType,ItemIdentifierType`
- Declared in: `NSTableViewDiffableDataSource.h`

- `- (instancetype)initWithTableView:(NSTableView*)tableView cellProvider:(NSTableViewDiffableDataSourceCellProvider)cellProvider;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `- (NSDiffableDataSourceSnapshot<SectionIdentifierType,ItemIdentifierType>*)snapshot;`
- `- (void)applySnapshot:(NSDiffableDataSourceSnapshot<SectionIdentifierType,ItemIdentifierType> *)snapshot animatingDifferences:(BOOL)animatingDifferences;`
- `- (void)applySnapshot:(NSDiffableDataSourceSnapshot<SectionIdentifierType,ItemIdentifierType>*)snapshot animatingDifferences:(BOOL)animatingDifferences completion:(void(^ _Nullable)(void))completion;`
- `- (nullable ItemIdentifierType)itemIdentifierForRow:(NSInteger)row;`
- `- (NSInteger)rowForItemIdentifier:(ItemIdentifierType)identifier;`
- `- (nullable SectionIdentifierType)sectionIdentifierForRow:(NSInteger)row;`
- `- (NSInteger)rowForSectionIdentifier:(SectionIdentifierType)identifier;`
- `@property (copy,nullable) NSTableViewDiffableDataSourceRowProvider rowViewProvider;`
- `@property (copy,nullable) NSTableViewDiffableDataSourceSectionHeaderViewProvider sectionHeaderViewProvider;`
- `@property NSTableViewAnimationOptions defaultRowAnimation;`

## class NSTableViewRowAction

```objc
@interface NSTableViewRowAction : NSObject <NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSTableViewRowAction.h`

- `+ (instancetype)rowActionWithStyle:(NSTableViewRowActionStyle)style title:(NSString *)title handler:(void (^)(NSTableViewRowAction *action, NSInteger row))handler;`
- `@property (readonly) NSTableViewRowActionStyle style;`
- `@property (copy) NSString *title;`
- `@property (null_resettable, copy) NSColor *backgroundColor;`
- `@property (nullable, strong) NSImage *image API_AVAILABLE(macos(10.12));`

## class NSText

```objc
@interface NSText : NSView <NSChangeSpelling, NSIgnoreMisspelledWords>
```
- Inherits from: `NSView`
- Adopts: `NSChangeSpelling, NSIgnoreMisspelledWords`
- Declared in: `NSText.h`

- `- (instancetype)initWithFrame:(NSRect)frameRect NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)replaceCharactersInRange:(NSRange)range withString:(NSString *)string;`
- `- (void)replaceCharactersInRange:(NSRange)range withRTF:(NSData *)rtfData;`
- `- (void)replaceCharactersInRange:(NSRange)range withRTFD:(NSData *)rtfdData;`
- `- (nullable NSData *)RTFFromRange:(NSRange)range;`
- `- (nullable NSData *)RTFDFromRange:(NSRange)range;`
- `- (BOOL)writeRTFDToFile:(NSString *)path atomically:(BOOL)flag;`
- `- (BOOL)readRTFDFromFile:(NSString *)path;`
- `- (void)scrollRangeToVisible:(NSRange)range;`
- `- (void)setTextColor:(nullable NSColor *)color range:(NSRange)range;`
- `- (void)setFont:(NSFont *)font range:(NSRange)range;`
- `- (void)sizeToFit;`
- `- (void)copy:(nullable id)sender;`
- `- (void)copyFont:(nullable id)sender;`
- `- (void)copyRuler:(nullable id)sender;`
- `- (void)cut:(nullable id)sender;`
- `- (void)delete:(nullable id)sender;`
- `- (void)paste:(nullable id)sender;`
- `- (void)pasteFont:(nullable id)sender;`
- `- (void)pasteRuler:(nullable id)sender;`
- `- (void)selectAll:(nullable id)sender;`
- `- (void)changeFont:(nullable id)sender;`
- `- (void)alignLeft:(nullable id)sender;`
- `- (void)alignRight:(nullable id)sender;`
- `- (void)alignCenter:(nullable id)sender;`
- `- (void)subscript:(nullable id)sender;`
- `- (void)superscript:(nullable id)sender;`
- `- (void)underline:(nullable id)sender;`
- `- (void)unscript:(nullable id)sender;`
- `- (void)showGuessPanel:(nullable id)sender;`
- `- (void)checkSpelling:(nullable id)sender;`
- `- (void)toggleRuler:(nullable id)sender;`
- `@property (copy) NSString *string;`
- `@property (nullable, assign) id<NSTextDelegate> delegate;`
- `@property (getter=isEditable) BOOL editable;`
- `@property (getter=isSelectable) BOOL selectable;`
- `@property (getter=isRichText) BOOL richText;`
- `@property BOOL importsGraphics;`
- `@property (getter=isFieldEditor) BOOL fieldEditor;`
- `@property BOOL usesFontPanel;`
- `@property BOOL drawsBackground;`
- `@property (nullable, copy) NSColor *backgroundColor;`
- `@property (getter=isRulerVisible, readonly) BOOL rulerVisible;`
- `@property NSRange selectedRange;`
- `@property (nullable, strong) NSFont *font;`
- `@property (nullable, copy) NSColor *textColor;`
- `@property NSTextAlignment alignment;`
- `@property NSWritingDirection baseWritingDirection;`
- `@property NSSize maxSize;`
- `@property NSSize minSize;`
- `@property (getter=isHorizontallyResizable) BOOL horizontallyResizable;`
- `@property (getter=isVerticallyResizable) BOOL verticallyResizable;`

## class NSTextAlternatives

```objc
@interface NSTextAlternatives : NSObject <NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSSecureCoding`
- Declared in: `NSTextAlternatives.h`

- `- (instancetype)initWithPrimaryString:(NSString *)primaryString alternativeStrings:(NSArray<NSString *> *)alternativeStrings;`
- `- (void)noteSelectedAlternativeString:(NSString *)alternativeString;`
- `@property (readonly, copy) NSString *primaryString;`
- `@property (readonly, copy) NSArray<NSString *> *alternativeStrings;`

## class NSTextAttachment

```objc
@interface NSTextAttachment : NSObject <NSTextAttachmentLayout, NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSTextAttachmentLayout, NSSecureCoding`
- Declared in: `NSTextAttachment.h`

- `- (instancetype)initWithData:(nullable NSData *)contentData ofType:(nullable NSString *)uti NS_DESIGNATED_INITIALIZER API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `- (instancetype)initWithFileWrapper:(nullable NSFileWrapper *)fileWrapper;`
- `+ (nullable Class)textAttachmentViewProviderClassForFileType:(NSString *)fileType API_AVAILABLE(macos(12.0), ios(15.0), tvos(15.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `+ (void)registerTextAttachmentViewProviderClass:(Class)textAttachmentViewProviderClass forFileType:(NSString *)fileType API_AVAILABLE(macos(12.0), ios(15.0), tvos(15.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `@property (nullable, copy) NSData *contents API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `@property (nullable, copy) NSString *fileType API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `@property (nullable, strong) NSImage *image API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `@property CGRect bounds API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `@property (nullable, strong) NSFileWrapper *fileWrapper;`
- `@property (nullable, strong) id <NSTextAttachmentCell> attachmentCell API_AVAILABLE(macos(10.0)) API_UNAVAILABLE(ios, watchos, tvos, visionos);`
- `@property CGFloat lineLayoutPadding API_AVAILABLE(macos(12.0), ios(15.0), tvos(15.0), watchos(8.0), visionos(1.0));`
- `@property BOOL allowsTextAttachmentView API_AVAILABLE(macos(12.0), ios(15.0), tvos(15.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `@property (readonly) BOOL usesTextAttachmentView API_AVAILABLE(macos(12.0), ios(15.0), tvos(15.0), visionos(1.0)) API_UNAVAILABLE(watchos);`

## class NSTextAttachmentCell

```objc
@interface NSTextAttachmentCell : NSCell <NSTextAttachmentCell>
```
- Inherits from: `NSCell`
- Adopts: `NSTextAttachmentCell`
- Declared in: `NSTextAttachmentCell.h`

## class NSTextAttachmentViewProvider

```objc
@interface NSTextAttachmentViewProvider : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSTextAttachment.h`

- `- (instancetype)initWithTextAttachment:(NSTextAttachment *)textAttachment parentView:(nullable NSView *)parentView textLayoutManager:(nullable NSTextLayoutManager *)textLayoutManager location:(id <NSTextLocation>)location NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `- (void)loadView;`
- `- (CGRect)attachmentBoundsForAttributes:(NSDictionary<NSAttributedStringKey, id> *)attributes location:(id <NSTextLocation>)location textContainer:(nullable NSTextContainer *)textContainer proposedLineFragment:(CGRect)proposedLineFragment position:(CGPoint)position;`
- `@property (readonly, weak) NSTextAttachment *textAttachment;`
- `@property (readonly, weak, nullable) NSTextLayoutManager *textLayoutManager;`
- `@property (readonly, strong) id <NSTextLocation> location;`
- `@property(nullable, strong) NSView *view;`
- `@property BOOL tracksTextAttachmentViewBounds;`

## class NSTextBlock

```objc
@interface NSTextBlock : NSObject <NSSecureCoding, NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSSecureCoding, NSCopying`
- Declared in: `NSTextTable.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (void)setValue:(CGFloat)val type:(NSTextBlockValueType)type forDimension:(NSTextBlockDimension)dimension;`
- `- (CGFloat)valueForDimension:(NSTextBlockDimension)dimension;`
- `- (NSTextBlockValueType)valueTypeForDimension:(NSTextBlockDimension)dimension;`
- `- (void)setContentWidth:(CGFloat)val type:(NSTextBlockValueType)type;`
- `- (void)setWidth:(CGFloat)val type:(NSTextBlockValueType)type forLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge;`
- `- (void)setWidth:(CGFloat)val type:(NSTextBlockValueType)type forLayer:(NSTextBlockLayer)layer;`
- `- (CGFloat)widthForLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge;`
- `- (NSTextBlockValueType)widthValueTypeForLayer:(NSTextBlockLayer)layer edge:(NSRectEdge)edge;`
- `- (void)setBorderColor:(nullable NSColor *)color forEdge:(NSRectEdge)edge;`
- `- (void)setBorderColor:(nullable NSColor *)color;`
- `- (nullable NSColor *)borderColorForEdge:(NSRectEdge)edge;`
- `- (NSRect)rectForLayoutAtPoint:(NSPoint)startingPoint inRect:(NSRect)rect textContainer:(NSTextContainer *)textContainer characterRange:(NSRange)charRange;`
- `- (NSRect)boundsRectForContentRect:(NSRect)contentRect inRect:(NSRect)rect textContainer:(NSTextContainer *)textContainer characterRange:(NSRange)charRange;`
- `- (void)drawBackgroundWithFrame:(NSRect)frameRect inView:(NSView *)controlView characterRange:(NSRange)charRange layoutManager:(NSLayoutManager *)layoutManager;`
- `@property (readonly) CGFloat contentWidth;`
- `@property (readonly) NSTextBlockValueType contentWidthValueType;`
- `@property NSTextBlockVerticalAlignment verticalAlignment;`
- `@property (nullable, copy) NSColor *backgroundColor;`

## class NSTextCheckingController

```objc
@interface NSTextCheckingController : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSTextCheckingController.h`

- `- (instancetype)initWithClient:(id <NSTextCheckingClient>)client NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `- (void)invalidate;`
- `- (void)didChangeTextInRange:(NSRange)range;`
- `- (void)insertedTextInRange:(NSRange)range;`
- `- (void)didChangeSelectedRange;`
- `- (void)considerTextCheckingForRange:(NSRange)range;`
- `- (void)checkTextInRange:(NSRange)range types:(NSTextCheckingTypes)checkingTypes options:(NSDictionary<NSTextCheckingOptionKey, id> *)options;`
- `- (void)checkTextInSelection:(nullable id)sender;`
- `- (void)checkTextInDocument:(nullable id)sender;`
- `- (void)orderFrontSubstitutionsPanel:(nullable id)sender;`
- `- (void)checkSpelling:(nullable id)sender;`
- `- (void)showGuessPanel:(nullable id)sender;`
- `- (void)changeSpelling:(nullable id)sender;`
- `- (void)ignoreSpelling:(nullable id)sender;`
- `- (void)updateCandidates;`
- `- (NSArray<NSAttributedStringKey> *)validAnnotations;`
- `- (nullable NSMenu *)menuAtIndex:(NSUInteger)location clickedOnSelection:(BOOL)clickedOnSelection effectiveRange:(NSRangePointer)effectiveRange;`
- `@property (readonly) id <NSTextCheckingClient> client;`
- `@property NSInteger spellCheckerDocumentTag;`

## class NSTextContainer

```objc
@interface NSTextContainer : NSObject <NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSSecureCoding`
- Declared in: `NSTextContainer.h`

- `- (instancetype)initWithSize:(CGSize)size NS_DESIGNATED_INITIALIZER API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (CGRect)lineFragmentRectForProposedRect:(CGRect)proposedRect atIndex:(NSUInteger)characterIndex writingDirection:(NSWritingDirection)baseWritingDirection remainingRect:(nullable CGRect *)remainingRect API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `@property (weak, nullable, readonly) NSTextLayoutManager *textLayoutManager API_AVAILABLE(macos(12.0), ios(15.0), tvos(15.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `@property CGSize size API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `@property NSLineBreakMode lineBreakMode API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `@property CGFloat lineFragmentPadding;`
- `@property NSUInteger maximumNumberOfLines API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `@property (getter=isSimpleRectangularTextContainer, readonly) BOOL simpleRectangularTextContainer API_AVAILABLE(macos(10.0), ios(9.0), tvos(9.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `@property BOOL widthTracksTextView;`
- `@property BOOL heightTracksTextView;`

## class NSTextContentManager

```objc
@interface NSTextContentManager : NSObject <NSTextElementProvider, NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSTextElementProvider, NSSecureCoding`
- Declared in: `NSTextContentManager.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)addTextLayoutManager:(NSTextLayoutManager *)textLayoutManager;`
- `- (void)removeTextLayoutManager:(NSTextLayoutManager *)textLayoutManager;`
- `- (void)synchronizeTextLayoutManagers:(nullable void (^)(NSError * _Nullable error))completionHandler;`
- `- (NSArray<NSTextElement *> *)textElementsForRange:(NSTextRange *)range;`
- `- (void)performEditingTransactionUsingBlock:(void (NS_NOESCAPE ^) (void))transaction NS_SWIFT_DISABLE_ASYNC;`
- `- (void)recordEditActionInRange:(NSTextRange *)originalTextRange newTextRange:(NSTextRange *)newTextRange;`
- `@property (weak, nullable) id <NSTextContentManagerDelegate> delegate;`
- `@property (copy, readonly) NSArray<NSTextLayoutManager *> *textLayoutManagers;`
- `@property (nullable, strong) NSTextLayoutManager *primaryTextLayoutManager;`
- `@property (readonly) BOOL hasEditingTransaction;`
- `@property BOOL automaticallySynchronizesTextLayoutManagers;`
- `@property BOOL automaticallySynchronizesToBackingStore;`

## class NSTextContentStorage

```objc
@interface NSTextContentStorage : NSTextContentManager <NSTextStorageObserving>
```
- Inherits from: `NSTextContentManager`
- Adopts: `NSTextStorageObserving`
- Declared in: `NSTextContentManager.h`

- `- (nullable NSAttributedString *)attributedStringForTextElement:(NSTextElement *)textElement;`
- `- (nullable NSTextElement *)textElementForAttributedString:(NSAttributedString *)attributedString;`
- `- (nullable id <NSTextLocation>)locationFromLocation:(id <NSTextLocation>)location withOffset:(NSInteger)offset;`
- `- (NSInteger)offsetFromLocation:(id <NSTextLocation>)from toLocation:(id <NSTextLocation>)to;`
- `- (nullable NSTextRange *)adjustedRangeFromRange:(NSTextRange *)textRange forEditingTextSelection:(BOOL)forEditingTextSelection;`
- `@property (weak, nullable) id <NSTextContentStorageDelegate> delegate;`
- `@property BOOL includesTextListMarkers API_AVAILABLE(macos(26.0), ios(26.0), tvos(26.0), visionos(26.0)) API_UNAVAILABLE(watchos);`
- `@property (nullable, copy) NSAttributedString *attributedString;`

## class NSTextElement

```objc
@interface NSTextElement : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSTextElement.h`

- `- (instancetype)initWithTextContentManager:(nullable NSTextContentManager *)textContentManager NS_DESIGNATED_INITIALIZER;`
- `@property (nullable, weak) NSTextContentManager *textContentManager;`
- `@property (nullable, strong) NSTextRange *elementRange;`
- `@property (readonly, copy) NSArray<__kindof NSTextElement *> *childElements API_AVAILABLE(macos(13.0), ios(16.0), tvos(16.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `@property (nullable, readonly, weak) __kindof NSTextElement *parentElement API_AVAILABLE(macos(13.0), ios(16.0), tvos(16.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `@property (readonly) BOOL isRepresentedElement API_AVAILABLE(macos(13.0), ios(16.0), tvos(16.0), visionos(1.0)) API_UNAVAILABLE(watchos);`

## class NSTextField

```objc
@interface NSTextField : NSControl <NSUserInterfaceValidations, NSAccessibilityNavigableStaticText, NSTextContent>
```
- Inherits from: `NSControl`
- Adopts: `NSUserInterfaceValidations, NSAccessibilityNavigableStaticText, NSTextContent`
- Declared in: `NSTextField.h`

- `- (void)selectText:(nullable id)sender;`
- `- (BOOL)textShouldBeginEditing:(NSText *)textObject;`
- `- (BOOL)textShouldEndEditing:(NSText *)textObject;`
- `- (void)textDidBeginEditing:(NSNotification *)notification;`
- `- (void)textDidEndEditing:(NSNotification *)notification;`
- `- (void)textDidChange:(NSNotification *)notification;`
- `@property (nullable, copy) NSString *placeholderString API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSAttributedString *placeholderAttributedString API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSColor *backgroundColor;`
- `@property BOOL drawsBackground;`
- `@property (nullable, copy) NSColor *textColor;`
- `@property (getter=isBordered) BOOL bordered;`
- `@property (getter=isBezeled) BOOL bezeled;`
- `@property (getter=isEditable) BOOL editable;`
- `@property (getter=isSelectable) BOOL selectable;`
- `@property (nullable, weak) id<NSTextFieldDelegate> delegate;`
- `@property (readonly) BOOL acceptsFirstResponder;`
- `@property NSTextFieldBezelStyle bezelStyle;`
- `@property CGFloat preferredMaxLayoutWidth API_AVAILABLE(macos(10.8));`
- `@property NSInteger maximumNumberOfLines API_AVAILABLE(macos(10.11));`
- `@property BOOL allowsDefaultTighteningForTruncation API_AVAILABLE(macos(10.11));`
- `@property NSLineBreakStrategy lineBreakStrategy API_AVAILABLE(macos(10.15));`
- `@property BOOL allowsWritingTools API_AVAILABLE(macos(15.2));`
- `@property BOOL allowsWritingToolsAffordance API_AVAILABLE(macos(15.4));`
- `@property (copy) NSArray<NSString *> *placeholderStrings API_AVAILABLE(macos(26.0));`
- `@property (copy) NSArray<NSAttributedString *> *placeholderAttributedStrings API_AVAILABLE(macos(26.0));`
- `@property BOOL resolvesNaturalAlignmentWithBaseWritingDirection API_AVAILABLE(macos(26.0));`

## class NSTextFieldCell

```objc
@interface NSTextFieldCell : NSActionCell
```
- Inherits from: `NSActionCell`
- Declared in: `NSTextFieldCell.h`

- `- (instancetype)initTextCell:(NSString *)string NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initImageCell:(nullable NSImage *)image NS_UNAVAILABLE;`
- `- (NSText *)setUpFieldEditorAttributes:(NSText *)textObj;`
- `- (void)setWantsNotificationForMarkedText:(BOOL)flag API_AVAILABLE(macos(10.5));`
- `@property (nullable, copy) NSColor *backgroundColor;`
- `@property BOOL drawsBackground;`
- `@property (nullable, copy) NSColor *textColor;`
- `@property NSTextFieldBezelStyle bezelStyle;`
- `@property (nullable, copy) NSString *placeholderString;`
- `@property (nullable, copy) NSAttributedString *placeholderAttributedString;`
- `@property (nullable, copy) NSArray<NSString *> *allowedInputSourceLocales API_AVAILABLE(macos(10.5));`

## class NSTextFinder

```objc
@interface NSTextFinder : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSTextFinder.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)performAction:(NSTextFinderAction)op;`
- `- (BOOL)validateAction:(NSTextFinderAction)op;`
- `- (void)cancelFindIndicator;`
- `+ (void)drawIncrementalMatchHighlightInRect:(NSRect)rect;`
- `- (void)noteClientStringWillChange;`
- `@property (nullable, assign) IBOutlet id <NSTextFinderClient> client;`
- `@property (nullable, assign) IBOutlet id <NSTextFinderBarContainer> findBarContainer;`
- `@property BOOL findIndicatorNeedsUpdate;`
- `@property (getter=isIncrementalSearchingEnabled) BOOL incrementalSearchingEnabled;`
- `@property BOOL incrementalSearchingShouldDimContentView;`
- `@property (readonly, copy) NSArray<NSValue *> *incrementalMatchRanges;`

## class NSTextInputContext

```objc
@interface NSTextInputContext : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSTextInputContext.h`

- `- (instancetype)initWithClient:(id <NSTextInputClient>)client NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `- (void)activate;`
- `- (void)deactivate;`
- `- (BOOL)handleEvent:(NSEvent *)event;`
- `- (void)discardMarkedText;`
- `- (void)invalidateCharacterCoordinates;`
- `- (void)textInputClientWillStartScrollingOrZooming API_AVAILABLE(macos(14.0));`
- `- (void)textInputClientDidEndScrollingOrZooming API_AVAILABLE(macos(14.0));`
- `- (void)textInputClientDidUpdateSelection API_AVAILABLE(macos(15.4));`
- `- (void)textInputClientDidScroll API_AVAILABLE(macos(15.4));`
- `+ (nullable NSString *)localizedNameForInputSource:(NSTextInputSourceIdentifier)inputSourceIdentifier;`
- `@property (class, readonly, nullable, strong) NSTextInputContext *currentInputContext;`
- `@property(readonly) id <NSTextInputClient> client;`
- `@property BOOL acceptsGlyphInfo;`
- `@property(nullable, copy) NSArray<NSString *> *allowedInputSourceLocales;`
- `@property(nullable, readonly) NSArray<NSTextInputSourceIdentifier> *keyboardInputSources;`
- `@property(nullable, copy) NSTextInputSourceIdentifier selectedKeyboardInputSource;`

## class NSTextInsertionIndicator

```objc
@interface NSTextInsertionIndicator : NSView
```
- Inherits from: `NSView`
- Declared in: `NSTextInsertionIndicator.h`

- `@property NSTextInsertionIndicatorDisplayMode displayMode;`
- `@property(copy, null_resettable) NSColor *color;`
- `@property NSTextInsertionIndicatorAutomaticModeOptions automaticModeOptions;`
- `@property (copy, nullable) void (^effectsViewInserter)(NSView *view);`

## class NSTextLayoutFragment

```objc
@interface NSTextLayoutFragment : NSObject <NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSSecureCoding`
- Declared in: `NSTextLayoutFragment.h`

- `- (instancetype)initWithTextElement:(NSTextElement *)textElement range:(nullable NSTextRange *)rangeInElement NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `- (nullable NSTextLineFragment *)textLineFragmentForVerticalOffset:(CGFloat)verticalOffset requiresExactMatch:(BOOL)requiresExactMatch API_AVAILABLE(macos(14.0), ios(17.0), tvos(17.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `- (nullable NSTextLineFragment *)textLineFragmentForTextLocation:(id <NSTextLocation>)textLocation isUpstreamAffinity:(BOOL)isUpstreamAffinity API_AVAILABLE(macos(14.0), ios(17.0), tvos(17.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `- (void)invalidateLayout;`
- `- (void)drawAtPoint:(CGPoint)point inContext:(CGContextRef)context;`
- `- (CGRect)frameForTextAttachmentAtLocation:(id <NSTextLocation>)location;`
- `@property (nullable, weak, readonly) NSTextLayoutManager *textLayoutManager;`
- `@property (weak, readonly) NSTextElement *textElement;`
- `@property (strong, readonly) NSTextRange *rangeInElement;`
- `@property (copy, readonly) NSArray<NSTextLineFragment *> *textLineFragments;`
- `@property (nullable, strong) NSOperationQueue *layoutQueue;`
- `@property (readonly) NSTextLayoutFragmentState state;`
- `@property (readonly) CGRect layoutFragmentFrame;`
- `@property (readonly) CGRect renderingSurfaceBounds;`
- `@property (readonly) CGFloat leadingPadding;`
- `@property (readonly) CGFloat trailingPadding;`
- `@property (readonly) CGFloat topMargin;`
- `@property (readonly) CGFloat bottomMargin;`
- `@property (copy, readonly) NSArray<NSTextAttachmentViewProvider *> *textAttachmentViewProviders;`

## class NSTextLayoutManager

```objc
@interface NSTextLayoutManager : NSObject <NSSecureCoding, NSTextSelectionDataSource>
```
- Inherits from: `NSObject`
- Adopts: `NSSecureCoding, NSTextSelectionDataSource`
- Declared in: `NSTextLayoutManager.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)replaceTextContentManager:(NSTextContentManager *)textContentManager;`
- `- (void)ensureLayoutForRange:(NSTextRange *)range;`
- `- (void)ensureLayoutForBounds:(CGRect)bounds;`
- `- (void)invalidateLayoutForRange:(NSTextRange *)range;`
- `- (nullable NSTextLayoutFragment *)textLayoutFragmentForPosition:(CGPoint)position;`
- `- (nullable NSTextLayoutFragment *)textLayoutFragmentForLocation:(id <NSTextLocation>)location;`
- `- (nullable id <NSTextLocation>)enumerateTextLayoutFragmentsFromLocation:(nullable id <NSTextLocation>)location options:(NSTextLayoutFragmentEnumerationOptions)options usingBlock:(BOOL (NS_NOESCAPE ^)(NSTextLayoutFragment *layoutFragment))block;`
- `- (void)enumerateRenderingAttributesFromLocation:(id <NSTextLocation> )location reverse:(BOOL)reverse usingBlock:(BOOL (NS_NOESCAPE ^)(NSTextLayoutManager *textLayoutManager, NSDictionary<NSAttributedStringKey, id> *attributes, NSTextRange *textRange))block;`
- `- (void)setRenderingAttributes:(NSDictionary<NSAttributedStringKey, id> *)renderingAttributes forTextRange:(NSTextRange *)textRange;`
- `- (void)addRenderingAttribute:(NSAttributedStringKey)renderingAttribute value:(nullable id)value forTextRange:(NSTextRange *)textRange;`
- `- (void)removeRenderingAttribute:(NSAttributedStringKey)renderingAttribute forTextRange:(NSTextRange *)textRange;`
- `- (void)invalidateRenderingAttributesForTextRange:(NSTextRange *)textRange;`
- `- (NSDictionary<NSAttributedStringKey, id> *)renderingAttributesForLink:(id)link atLocation:(id <NSTextLocation>)location;`
- `- (void)enumerateTextSegmentsInRange:(NSTextRange *)textRange type:(NSTextLayoutManagerSegmentType)type options:(NSTextLayoutManagerSegmentOptions)options usingBlock:(BOOL (NS_NOESCAPE ^)(NSTextRange * _Nullable textSegmentRange, CGRect textSegmentFrame, CGFloat baselinePosition, NSTextContainer *textContainer))block;`
- `- (void)replaceContentsInRange:(NSTextRange *)range withTextElements:(NSArray<NSTextElement *> *)textElements;`
- `- (void)replaceContentsInRange:(NSTextRange *)range withAttributedString:(NSAttributedString *)attributedString;`
- `@property (nullable, weak) id <NSTextLayoutManagerDelegate> delegate;`
- `@property BOOL usesFontLeading;`
- `@property BOOL limitsLayoutForSuspiciousContents;`
- `@property BOOL usesHyphenation;`
- `@property BOOL resolvesNaturalAlignmentWithBaseWritingDirection API_AVAILABLE(macos(26.0), ios(26.0), tvos(26.0), visionos(26.0)) API_UNAVAILABLE(watchos);`
- `@property (nullable, weak, readonly) NSTextContentManager *textContentManager;`
- `@property (nullable, strong, readwrite) NSTextContainer *textContainer;`
- `@property (readonly) CGRect usageBoundsForTextContainer;`
- `@property (readonly, strong) NSTextViewportLayoutController *textViewportLayoutController;`
- `@property (nullable, strong) NSOperationQueue *layoutQueue;`
- `@property (strong) NSArray<NSTextSelection *> *textSelections;`
- `@property (strong) NSTextSelectionNavigation *textSelectionNavigation;`
- `@property (nullable, copy) void (^renderingAttributesValidator)(NSTextLayoutManager *textLayoutManager, NSTextLayoutFragment *textLayoutFragment);`
- `@property (class, readonly) NSDictionary<NSAttributedStringKey, id> *linkRenderingAttributes;`

## class NSTextLineFragment

```objc
@interface NSTextLineFragment : NSObject <NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSSecureCoding`
- Declared in: `NSTextLineFragment.h`

- `- (instancetype)initWithAttributedString:(NSAttributedString *)attributedString range:(NSRange)range NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)aDecoder NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithString:(NSString *)string attributes:(NSDictionary<NSAttributedStringKey, id> *)attributes range:(NSRange)range;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `- (void)drawAtPoint:(CGPoint)point inContext:(CGContextRef)context;`
- `- (CGPoint)locationForCharacterAtIndex:(NSInteger)index;`
- `- (NSInteger)characterIndexForPoint:(CGPoint)point;`
- `- (CGFloat)fractionOfDistanceThroughGlyphForPoint:(CGPoint)point;`
- `@property (strong, readonly) NSAttributedString *attributedString;`
- `@property (readonly) NSRange characterRange;`
- `@property (readonly) CGRect typographicBounds;`
- `@property (readonly) CGPoint glyphOrigin;`

## class NSTextList

```objc
@interface NSTextList : NSObject <NSSecureCoding, NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSSecureCoding, NSCopying`
- Declared in: `NSTextList.h`

- `- (instancetype)initWithMarkerFormat:(NSTextListMarkerFormat)markerFormat options:(NSTextListOptions)options startingItemNumber:(NSInteger)startingItemNumber NS_DESIGNATED_INITIALIZER API_AVAILABLE(macos(13.0), ios(16.0), tvos(16.0), watchos(9.0), visionos(1.0));`
- `- (instancetype)initWithMarkerFormat:(NSTextListMarkerFormat)markerFormat options:(NSUInteger)options;`
- `- (nullable instancetype) initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (NSString *)markerForItemNumber:(NSInteger)itemNumber;`
- `@property (readonly, strong) NSTextListMarkerFormat markerFormat;`
- `@property (readonly) NSTextListOptions listOptions;`
- `@property NSInteger startingItemNumber;`
- `@property (readonly, getter=isOrdered) BOOL ordered API_AVAILABLE(macos(13.0), ios(16.0), tvos(16.0), watchos(9.0), visionos(1.0));`
- `@property (readonly, class) BOOL includesTextListMarkers API_AVAILABLE(macos(26.0), ios(26.0), tvos(26.0), watchos(26.0), visionos(26.0));`

## class NSTextListElement

```objc
@interface NSTextListElement : NSTextParagraph
```
- Inherits from: `NSTextParagraph`
- Declared in: `NSTextListElement.h`

- `- (instancetype)initWithParentElement:(nullable NSTextListElement *)parent textList:(NSTextList *)textList contents:(nullable NSAttributedString *)contents markerAttributes:(nullable NSDictionary<NSAttributedStringKey, id> *)markerAttributes childElements:(nullable NSArray<NSTextListElement *> *)children NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithAttributedString:(nullable NSAttributedString *)attributedString NS_UNAVAILABLE;`
- `+ (instancetype)textListElementWithContents:(NSAttributedString *)contents markerAttributes:(nullable NSDictionary<NSAttributedStringKey, id> *)markerAttributes textList:(NSTextList *)textList childElements:(nullable NSArray<NSTextListElement *> *)children;`
- `+ (nullable instancetype)textListElementWithChildElements:(NSArray<NSTextListElement *> *)children textList:(NSTextList *)textList nestingLevel:(NSInteger)nestingLevel;`
- `@property (readonly, strong) NSTextList *textList;`
- `@property (nullable, readonly, strong) NSAttributedString *contents;`
- `@property (nullable, readonly, strong) NSDictionary<NSAttributedStringKey, id> *markerAttributes;`
- `@property (strong, readonly) NSAttributedString *attributedString;`
- `@property (readonly, copy) NSArray<NSTextListElement *> *childElements;`
- `@property (nullable, readonly, weak) NSTextListElement *parentElement;`

## class NSTextParagraph

```objc
@interface NSTextParagraph : NSTextElement
```
- Inherits from: `NSTextElement`
- Declared in: `NSTextElement.h`

- `- (instancetype)initWithAttributedString:(nullable NSAttributedString *)attributedString NS_DESIGNATED_INITIALIZER;`
- `@property (strong, readonly) NSAttributedString *attributedString;`
- `@property (nullable, strong, readonly) NSTextRange *paragraphContentRange;`
- `@property (nullable, strong, readonly) NSTextRange *paragraphSeparatorRange;`

## class NSTextPreview

```objc
@interface NSTextPreview : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSWritingToolsCoordinator.h`

- `- (instancetype)initWithSnapshotImage:(CGImageRef)snapshotImage presentationFrame:(NSRect)presentationFrame candidateRects:(NSArray <NSValue *> *)candidateRects NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithSnapshotImage:(CGImageRef)snapshotImage presentationFrame:(NSRect)presentationFrame;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `@property (readonly) CGImageRef previewImage;`
- `@property (readonly) NSRect presentationFrame;`
- `@property (readonly) NSArray <NSValue *> *candidateRects;`

## class NSTextRange

```objc
@interface NSTextRange : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSTextRange.h`

- `- (nullable instancetype)initWithLocation:(id <NSTextLocation>)location endLocation:(nullable id <NSTextLocation>)endLocation NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithLocation:(id <NSTextLocation>)location;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `- (BOOL)isEqualToTextRange:(NSTextRange *)textRange;`
- `- (BOOL)containsLocation:(id <NSTextLocation>)location;`
- `- (BOOL)containsRange:(NSTextRange *)textRange;`
- `- (BOOL)intersectsWithTextRange:(NSTextRange *)textRange;`
- `- (nullable instancetype)textRangeByIntersectingWithTextRange:(NSTextRange *)textRange;`
- `- (instancetype)textRangeByFormingUnionWithTextRange:(NSTextRange *)textRange;`
- `@property (readonly, getter=isEmpty) BOOL empty;`
- `@property (strong, readonly) id <NSTextLocation> location;`
- `@property (strong, readonly) id <NSTextLocation> endLocation;`

## class NSTextSelection

```objc
@interface NSTextSelection : NSObject <NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSSecureCoding`
- Declared in: `NSTextSelection.h`

- `- (instancetype)initWithRanges:(NSArray<NSTextRange *> *)textRanges affinity:(NSTextSelectionAffinity)affinity granularity:(NSTextSelectionGranularity)granularity NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithRange:(NSTextRange *)range affinity:(NSTextSelectionAffinity)affinity granularity:(NSTextSelectionGranularity)granularity;`
- `- (instancetype)initWithLocation:(id <NSTextLocation>)location affinity:(NSTextSelectionAffinity)affinity;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `- (NSTextSelection *)textSelectionWithTextRanges:(NSArray<NSTextRange *> *)textRanges;`
- `@property (copy, readonly) NSArray<NSTextRange *> *textRanges;`
- `@property (readonly) NSTextSelectionGranularity granularity;`
- `@property (readonly) NSTextSelectionAffinity affinity;`
- `@property (readonly, getter=isTransient) BOOL transient;`
- `@property CGFloat anchorPositionOffset;`
- `@property (getter=isLogical) BOOL logical;`
- `@property (strong, nullable) id <NSTextLocation> secondarySelectionLocation;`
- `@property (copy) NSDictionary<NSAttributedStringKey, id> *typingAttributes;`

## class NSTextSelectionNavigation

```objc
@interface NSTextSelectionNavigation : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSTextSelectionNavigation.h`

- `- (instancetype)initWithDataSource:(id <NSTextSelectionDataSource>)dataSource NS_DESIGNATED_INITIALIZER;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `- (void)flushLayoutCache;`
- `- (nullable NSTextSelection *)destinationSelectionForTextSelection:(NSTextSelection *)textSelection direction:(NSTextSelectionNavigationDirection)direction destination:(NSTextSelectionNavigationDestination)destination extending:(BOOL)extending confined:(BOOL)confined;`
- `- (NSArray<NSTextSelection *> *)textSelectionsInteractingAtPoint:(CGPoint)point inContainerAtLocation:(id <NSTextLocation>)containerLocation anchors:(NSArray <NSTextSelection *> *)anchors modifiers:(NSTextSelectionNavigationModifier)modifiers selecting:(BOOL)selecting bounds:(CGRect)bounds;`
- `- (NSTextSelection *)textSelectionForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity enclosingTextSelection:(NSTextSelection *)textSelection;`
- `- (nullable NSTextSelection *)textSelectionForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity enclosingPoint:(CGPoint)point inContainerAtLocation:(id <NSTextLocation>)location;`
- `- (nullable id <NSTextLocation>)resolvedInsertionLocationForTextSelection:(NSTextSelection *)textSelection writingDirection:(NSTextSelectionNavigationWritingDirection)writingDirection;`
- `- (NSArray<NSTextRange *> *)deletionRangesForTextSelection:(NSTextSelection *)textSelection direction:(NSTextSelectionNavigationDirection)direction destination:(NSTextSelectionNavigationDestination)destination allowsDecomposition:(BOOL)allowsDecomposition;`
- `@property (readonly, weak) id <NSTextSelectionDataSource> textSelectionDataSource;`
- `@property BOOL allowsNonContiguousRanges;`
- `@property BOOL rotatesCoordinateSystemForLayoutOrientation;`

## class NSTextStorage

```objc
@interface NSTextStorage : NSMutableAttributedString <NSSecureCoding>
```
- Inherits from: `NSMutableAttributedString`
- Adopts: `NSSecureCoding`
- Declared in: `NSTextStorage.h`

- `- (void)addLayoutManager:(NSLayoutManager *)aLayoutManager;`
- `- (void)removeLayoutManager:(NSLayoutManager *)aLayoutManager;`
- `- (void)edited:(NSTextStorageEditActions)editedMask range:(NSRange)editedRange changeInLength:(NSInteger)delta;`
- `- (void)processEditing;`
- `- (void)invalidateAttributesInRange:(NSRange)range;`
- `- (void)ensureAttributesAreFixedInRange:(NSRange)range;`
- `@property (readonly, copy) NSArray<NSLayoutManager *> *layoutManagers;`
- `@property (readonly) NSTextStorageEditActions editedMask;`
- `@property (readonly) NSRange editedRange;`
- `@property (readonly) NSInteger changeInLength;`
- `@property (nullable, weak) id <NSTextStorageDelegate> delegate;`
- `@property (readonly) BOOL fixesAttributesLazily;`
- `@property (nullable, weak) id <NSTextStorageObserving> textStorageObserver API_AVAILABLE(macos(12.0), ios(15.0), tvos(15.0)) API_UNAVAILABLE(watchos);`

## class NSTextTab

```objc
@interface NSTextTab : NSObject <NSCopying, NSCoding, NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSCoding, NSSecureCoding`
- Declared in: `NSParagraphStyle.h`

- `+ (NSCharacterSet *)columnTerminatorsForLocale:(nullable NSLocale *)aLocale API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), watchos(2.0), visionos(1.0));`
- `@property (readonly) CGFloat location;`
- `@property (readonly) NSDictionary<NSTextTabOptionKey, id> *options;`

## class NSTextTable

```objc
@interface NSTextTable : NSTextBlock
```
- Inherits from: `NSTextBlock`
- Declared in: `NSTextTable.h`

- `- (NSRect)rectForBlock:(NSTextTableBlock *)block layoutAtPoint:(NSPoint)startingPoint inRect:(NSRect)rect textContainer:(NSTextContainer *)textContainer characterRange:(NSRange)charRange;`
- `- (NSRect)boundsRectForBlock:(NSTextTableBlock *)block contentRect:(NSRect)contentRect inRect:(NSRect)rect textContainer:(NSTextContainer *)textContainer characterRange:(NSRange)charRange;`
- `- (void)drawBackgroundForBlock:(NSTextTableBlock *)block withFrame:(NSRect)frameRect inView:(NSView *)controlView characterRange:(NSRange)charRange layoutManager:(NSLayoutManager *)layoutManager;`
- `@property NSUInteger numberOfColumns;`
- `@property NSTextTableLayoutAlgorithm layoutAlgorithm;`
- `@property BOOL collapsesBorders;`
- `@property BOOL hidesEmptyCells;`

## class NSTextTableBlock

```objc
@interface NSTextTableBlock : NSTextBlock
```
- Inherits from: `NSTextBlock`
- Declared in: `NSTextTable.h`

- `- (instancetype)initWithTable:(NSTextTable *)table startingRow:(NSInteger)row rowSpan:(NSInteger)rowSpan startingColumn:(NSInteger)col columnSpan:(NSInteger)colSpan NS_DESIGNATED_INITIALIZER;`
- `@property (readonly, strong) NSTextTable *table;`
- `@property (readonly) NSInteger startingRow;`
- `@property (readonly) NSInteger rowSpan;`
- `@property (readonly) NSInteger startingColumn;`
- `@property (readonly) NSInteger columnSpan;`

## class NSTextView

```objc
@interface NSTextView : NSText <NSColorChanging, NSMenuItemValidation, NSUserInterfaceValidations, NSTextInputClient, NSTextLayoutOrientationProvider, NSDraggingSource, NSStandardKeyBindingResponding, NSTextInput, NSAccessibilityNavigableStaticText, NSTextContent>
```
- Inherits from: `NSText`
- Adopts: `NSColorChanging, NSMenuItemValidation, NSUserInterfaceValidations, NSTextInputClient, NSTextLayoutOrientationProvider, NSDraggingSource, NSStandardKeyBindingResponding, NSTextInput, NSAccessibilityNavigableStaticText, NSTextContent`
- Declared in: `NSTextView.h`

- `- (instancetype)initWithFrame:(NSRect)frameRect textContainer:(nullable NSTextContainer *)container NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithFrame:(NSRect)frameRect;`
- `- (instancetype)initUsingTextLayoutManager:(BOOL)usingTextLayoutManager;`
- `+ (instancetype)textViewUsingTextLayoutManager:(BOOL)usingTextLayoutManager;`
- `- (void)replaceTextContainer:(NSTextContainer *)newContainer;`
- `- (void)invalidateTextContainerOrigin;`
- `- (void)insertText:(id)insertString API_DEPRECATED("Use -insertText:replacementRange: from NSTextInputClient instead. Since the method is designed to be used solely by the input system, the message should never be sent to a text view from applications. Any content modifications should be via either NSTextStorage or NSText methods.", macos(10.0,10.11));`
- `- (void)setConstrainedFrameSize:(NSSize)desiredSize;`
- `- (void)setAlignment:(NSTextAlignment)alignment range:(NSRange)range;`
- `- (void)setBaseWritingDirection:(NSWritingDirection)writingDirection range:(NSRange)range;`
- `- (void)turnOffKerning:(nullable id)sender;`
- `- (void)tightenKerning:(nullable id)sender;`
- `- (void)loosenKerning:(nullable id)sender;`
- `- (void)useStandardKerning:(nullable id)sender;`
- `- (void)turnOffLigatures:(nullable id)sender;`
- `- (void)useStandardLigatures:(nullable id)sender;`
- `- (void)useAllLigatures:(nullable id)sender;`
- `- (void)raiseBaseline:(nullable id)sender;`
- `- (void)lowerBaseline:(nullable id)sender;`
- `- (void)toggleTraditionalCharacterShape:(nullable id)sender API_DEPRECATED("Use the traditional shaped characters encoded in the Unicode standard. Access the characters via the character palette.", macos(10.0,10.11));`
- `- (void)outline:(nullable id)sender;`
- `- (void)performFindPanelAction:(nullable id)sender;`
- `- (void)alignJustified:(nullable id)sender;`
- `- (void)changeColor:(nullable id)sender;`
- `- (void)changeAttributes:(nullable id)sender;`
- `- (void)changeDocumentBackgroundColor:(nullable id)sender;`
- `- (void)orderFrontSpacingPanel:(nullable id)sender;`
- `- (void)orderFrontLinkPanel:(nullable id)sender;`
- `- (void)orderFrontListPanel:(nullable id)sender;`
- `- (void)orderFrontTablePanel:(nullable id)sender;`
- `- (void)rulerView:(NSRulerView *)ruler didMoveMarker:(NSRulerMarker *)marker;`
- `- (void)rulerView:(NSRulerView *)ruler didRemoveMarker:(NSRulerMarker *)marker;`
- `- (void)rulerView:(NSRulerView *)ruler didAddMarker:(NSRulerMarker *)marker;`
- `- (BOOL)rulerView:(NSRulerView *)ruler shouldMoveMarker:(NSRulerMarker *)marker;`
- `- (BOOL)rulerView:(NSRulerView *)ruler shouldAddMarker:(NSRulerMarker *)marker;`
- `- (CGFloat)rulerView:(NSRulerView *)ruler willMoveMarker:(NSRulerMarker *)marker toLocation:(CGFloat)location;`
- `- (BOOL)rulerView:(NSRulerView *)ruler shouldRemoveMarker:(NSRulerMarker *)marker;`
- `- (CGFloat)rulerView:(NSRulerView *)ruler willAddMarker:(NSRulerMarker *)marker atLocation:(CGFloat)location;`
- `- (void)rulerView:(NSRulerView *)ruler handleMouseDown:(NSEvent *)event;`
- `- (void)setNeedsDisplayInRect:(NSRect)rect avoidAdditionalLayout:(BOOL)flag;`
- `- (void)drawInsertionPointInRect:(NSRect)rect color:(NSColor *)color turnedOn:(BOOL)flag;`
- `- (void)drawViewBackgroundInRect:(NSRect)rect;`
- `- (void)updateRuler;`
- `- (void)updateFontPanel;`
- `- (void)updateDragTypeRegistration;`
- `- (NSRange)selectionRangeForProposedRange:(NSRange)proposedCharRange granularity:(NSSelectionGranularity)granularity;`
- `- (void)clickedOnLink:(id)link atIndex:(NSUInteger)charIndex;`
- `- (void)startSpeaking:(nullable id)sender;`
- `- (void)stopSpeaking:(nullable id)sender;`
- `- (void)setLayoutOrientation:(NSTextLayoutOrientation)orientation API_AVAILABLE(macos(10.7));`
- `- (void)changeLayoutOrientation:(nullable id)sender API_AVAILABLE(macos(10.7));`
- `- (NSUInteger)characterIndexForInsertionAtPoint:(NSPoint)point API_AVAILABLE(macos(10.5));`
- `- (BOOL)performValidatedReplacementInRange:(NSRange)range withAttributedString:(NSAttributedString *)attributedString API_AVAILABLE(macos(10.14));`
- `@property (nullable, assign) NSTextContainer *textContainer;`
- `@property NSSize textContainerInset;`
- `@property (readonly) NSPoint textContainerOrigin;`
- `@property (nullable, readonly, assign) NSLayoutManager *layoutManager;`
- `@property (nullable, readonly, assign) NSTextStorage *textStorage;`
- `@property (nullable, readonly, weak) NSTextLayoutManager *textLayoutManager API_AVAILABLE(macos(12.0));`
- `@property (nullable, readonly, weak) NSTextContentStorage *textContentStorage API_AVAILABLE(macos(12.0));`
- `@property (readonly) BOOL shouldDrawInsertionPoint;`
- `@property (readonly, class) BOOL stronglyReferencesTextStorage API_AVAILABLE(macos(10.12));`
- `@property BOOL usesAdaptiveColorMappingForDarkAppearance API_AVAILABLE(macos(10.14));`

## class NSTextViewportLayoutController

```objc
@interface NSTextViewportLayoutController : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSTextViewportLayoutController.h`

- `- (instancetype)initWithTextLayoutManager:(NSTextLayoutManager *)textLayoutManager NS_DESIGNATED_INITIALIZER;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `- (void)layoutViewport;`
- `- (CGFloat)relocateViewportToTextLocation:(id <NSTextLocation>)textLocation;`
- `- (void)adjustViewportByVerticalOffset:(CGFloat)verticalOffset;`
- `@property (nullable, weak) id <NSTextViewportLayoutControllerDelegate> delegate;`
- `@property (weak, readonly) NSTextLayoutManager *textLayoutManager;`
- `@property (readonly) CGRect viewportBounds;`
- `@property (nullable, readonly) NSTextRange *viewportRange;`

## class NSTintConfiguration

```objc
@interface NSTintConfiguration : NSObject <NSCopying, NSSecureCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSSecureCoding`
- Declared in: `NSTintConfiguration.h`

- `+ (instancetype)tintConfigurationWithPreferredColor:(NSColor *)color;`
- `+ (instancetype)tintConfigurationWithFixedColor:(NSColor *)color;`
- `@property (class, readonly, strong) NSTintConfiguration *defaultTintConfiguration;`
- `@property (class, readonly, strong) NSTintConfiguration *monochromeTintConfiguration;`
- `@property (readonly, nullable, strong) NSColor *baseTintColor;`
- `@property (readonly, nullable, strong) NSColor *equivalentContentTintColor;`
- `@property (readonly) BOOL adaptsToUserAccentColor;`

## class NSTitlebarAccessoryViewController

```objc
@interface NSTitlebarAccessoryViewController : NSViewController <NSAnimationDelegate, NSAnimatablePropertyContainer>
```
- Inherits from: `NSViewController`
- Adopts: `NSAnimationDelegate, NSAnimatablePropertyContainer`
- Declared in: `NSTitlebarAccessoryViewController.h`

- `- (void)viewWillAppear NS_REQUIRES_SUPER;`
- `- (void)viewDidAppear NS_REQUIRES_SUPER;`
- `- (void)viewDidDisappear NS_REQUIRES_SUPER;`
- `@property NSLayoutAttribute layoutAttribute;`
- `@property CGFloat fullScreenMinHeight;`
- `@property (getter=isHidden) BOOL hidden API_AVAILABLE(macos(10.12));`
- `@property BOOL automaticallyAdjustsSize API_AVAILABLE(macos(11.0));`
- `@property (strong) NSScrollEdgeEffectStyle *preferredScrollEdgeEffectStyle API_AVAILABLE(macos(26.1));`

## class NSTokenField

```objc
@interface NSTokenField : NSTextField
```
- Inherits from: `NSTextField`
- Declared in: `NSTokenField.h`

- `@property (nullable, weak) id<NSTokenFieldDelegate> delegate;`
- `@property NSTokenStyle tokenStyle;`
- `@property NSTimeInterval completionDelay;`
- `@property (class, readonly) NSTimeInterval defaultCompletionDelay;`
- `@property (null_resettable, copy) NSCharacterSet *tokenizingCharacterSet;`
- `@property (class, readonly, copy) NSCharacterSet *defaultTokenizingCharacterSet;`

## class NSTokenFieldCell

```objc
@interface NSTokenFieldCell : NSTextFieldCell
```
- Inherits from: `NSTextFieldCell`
- Declared in: `NSTokenFieldCell.h`

- `@property NSTokenStyle tokenStyle;`
- `@property NSTimeInterval completionDelay;`
- `@property (class, readonly) NSTimeInterval defaultCompletionDelay;`
- `@property (null_resettable, copy) NSCharacterSet *tokenizingCharacterSet;`
- `@property (class, readonly, copy) NSCharacterSet *defaultTokenizingCharacterSet;`
- `@property (nullable, weak) id<NSTokenFieldCellDelegate> delegate;`

## class NSToolbar

```objc
@interface NSToolbar : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSToolbar.h`

- `- (instancetype)initWithIdentifier:(NSToolbarIdentifier)identifier NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)init API_AVAILABLE(macos(10.13));`
- `- (void)insertItemWithItemIdentifier:(NSToolbarItemIdentifier)itemIdentifier atIndex:(NSInteger)index;`
- `- (void)removeItemAtIndex:(NSInteger)index;`
- `- (void)removeItemWithItemIdentifier:(NSToolbarItemIdentifier)itemIdentifier API_AVAILABLE(macos(15.0), ios(18.0)) NS_SWIFT_NAME(removeItem(identifier:));`
- `- (void)runCustomizationPalette:(nullable id)sender;`
- `- (void)validateVisibleItems API_UNAVAILABLE(ios);`
- `@property (nullable, weak) id<NSToolbarDelegate> delegate;`
- `@property (getter=isVisible) BOOL visible;`
- `@property (readonly) BOOL customizationPaletteIsRunning;`
- `@property NSToolbarDisplayMode displayMode;`
- `@property (nullable, copy) NSToolbarItemIdentifier selectedItemIdentifier;`
- `@property BOOL allowsUserCustomization;`
- `@property BOOL allowsDisplayModeCustomization API_AVAILABLE(macos(15.0), ios(18.0));`
- `@property (readonly, copy) NSToolbarIdentifier identifier;`
- `@property (readonly, copy) NSArray<__kindof NSToolbarItem *> *items;`
- `@property (nullable, readonly, copy) NSArray<__kindof NSToolbarItem *> *visibleItems;`
- `@property (copy) NSArray<NSToolbarItemIdentifier> *itemIdentifiers API_AVAILABLE(macos(15.0), ios(18.0));`
- `@property (copy) NSSet<NSToolbarItemIdentifier> *centeredItemIdentifiers API_AVAILABLE(macos(13.0), ios(16.0));`
- `@property BOOL autosavesConfiguration;`
- `@property BOOL allowsExtensionItems API_AVAILABLE(macos(10.10)) API_UNAVAILABLE(ios);`

## class NSToolbarItem

```objc
@interface NSToolbarItem : NSObject <NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSToolbarItem.h`

- `- (instancetype)initWithItemIdentifier:(NSToolbarItemIdentifier)itemIdentifier NS_DESIGNATED_INITIALIZER;`
- `- (void)validate API_AVAILABLE(ios(13.0));`
- `@property (readonly, copy) NSToolbarItemIdentifier itemIdentifier;`
- `@property (readonly, nullable, weak) NSToolbar *toolbar;`
- `@property (copy) NSString *label;`
- `@property (copy) NSString *paletteLabel;`
- `@property (copy) NSSet<NSString *> *possibleLabels API_AVAILABLE(macos(13.0));`
- `@property (nullable, copy) NSString *toolTip;`
- `@property (nullable, strong) NSMenuItem *menuFormRepresentation API_UNAVAILABLE(ios);`
- `@property NSInteger tag;`
- `@property (nullable, weak) id target;`
- `@property (nullable) SEL action;`
- `@property (getter=isEnabled) BOOL enabled;`
- `@property (nullable, strong) NSImage *image;`
- `@property (nullable, strong) UIImage *image API_AVAILABLE(ios(13.0));`
- `@property (copy) NSString *title API_AVAILABLE(macos(10.15), ios(13.0));`
- `@property (getter=isBordered) BOOL bordered API_AVAILABLE(macos(10.15), ios(13.0));`
- `@property (nullable, copy) NSColor* backgroundTintColor API_AVAILABLE(macos(26.0));`
- `@property (nullable, copy) UIColor* backgroundTintColor API_AVAILABLE(ios(26.0));`
- `@property NSToolbarItemStyle style API_AVAILABLE(macos(26.0), ios(26.0));`
- `@property (getter=isNavigational) BOOL navigational API_AVAILABLE(macos(11.0), ios(14.0));`
- `@property (nullable, strong) NSView *view API_UNAVAILABLE(ios);`
- `@property (readonly, getter=isVisible) BOOL visible API_AVAILABLE(macos(12.0), ios(16.0));`
- `@property (getter=isHidden) BOOL hidden API_AVAILABLE(macos(15.0), ios(18.0));`
- `@property NSSize minSize API_DEPRECATED("This property is no longer recommended. Instead, let the system automatically measure the size of the view using constraints.", macos(10.0, 12.0)) API_UNAVAILABLE(ios);`
- `@property NSSize maxSize API_DEPRECATED("This property is no longer recommended. Instead, let the system automatically measure the size of the view using constraints.", macos(10.0, 12.0)) API_UNAVAILABLE(ios);`
- `@property NSToolbarItemVisibilityPriority visibilityPriority;`
- `@property (nullable, copy) NSItemBadge* badge API_AVAILABLE(macos(26.0)) NS_REFINED_FOR_SWIFT;`
- `@property BOOL autovalidates API_AVAILABLE(ios(13.0));`
- `@property (readonly) BOOL allowsDuplicatesInToolbar API_UNAVAILABLE(ios) API_DEPRECATED("Duplicates are no longer supported.", macos(10.0, 15.0));`

## class NSToolbarItemGroup

```objc
@interface NSToolbarItemGroup : NSToolbarItem
```
- Inherits from: `NSToolbarItem`
- Declared in: `NSToolbarItemGroup.h`

- `+ (instancetype)groupWithItemIdentifier:(NSToolbarItemIdentifier)itemIdentifier titles:(NSArray<NSString *> *)titles selectionMode:(NSToolbarItemGroupSelectionMode)selectionMode labels:(nullable NSArray<NSString *> *)labels target:(nullable id)target action:(nullable SEL)action API_AVAILABLE(macos(10.15));`
- `+ (instancetype)groupWithItemIdentifier:(NSToolbarItemIdentifier)itemIdentifier images:(NSArray<NSImage *> *)images selectionMode:(NSToolbarItemGroupSelectionMode)selectionMode labels:(nullable NSArray<NSString *> *)labels target:(nullable id)target action:(nullable SEL)action API_AVAILABLE(macos(10.15));`
- `+ (instancetype)groupWithItemIdentifier:(NSToolbarItemIdentifier)itemIdentifier images:(NSArray<UIImage *> *)images selectionMode:(NSToolbarItemGroupSelectionMode)selectionMode labels:(nullable NSArray<NSString *> *)labels target:(nullable id)target action:(nullable SEL)action;`
- `- (void)setSelected:(BOOL)selected atIndex:(NSInteger)index API_AVAILABLE(macos(10.15));`
- `- (BOOL)isSelectedAtIndex:(NSInteger)index API_AVAILABLE(macos(10.15));`
- `@property (copy) NSArray<__kindof NSToolbarItem *> *subitems;`
- `@property NSToolbarItemGroupControlRepresentation controlRepresentation API_AVAILABLE(macos(10.15));`
- `@property NSToolbarItemGroupSelectionMode selectionMode API_AVAILABLE(macos(10.15));`
- `@property NSInteger selectedIndex API_AVAILABLE(macos(10.15));`

## class NSTouch

```objc
@interface NSTouch : NSObject <NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSTouch.h`

- `@property (readonly, strong) id<NSObject, NSCopying> identity;`
- `@property (readonly) NSTouchPhase phase;`
- `@property (readonly) NSPoint normalizedPosition;`
- `@property (readonly, getter=isResting) BOOL resting;`
- `@property (nullable, readonly, strong) id device;`
- `@property (readonly) NSSize deviceSize;`

## class NSTouchBar

```objc
@interface NSTouchBar : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSTouchBar.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (nullable __kindof NSTouchBarItem *)itemForIdentifier:(NSTouchBarItemIdentifier)identifier;`
- `@property (copy, nullable) NSTouchBarCustomizationIdentifier customizationIdentifier;`
- `@property (copy) NSArray<NSTouchBarItemIdentifier> *customizationAllowedItemIdentifiers;`
- `@property (copy) NSArray<NSTouchBarItemIdentifier> *customizationRequiredItemIdentifiers;`
- `@property (copy) NSArray<NSTouchBarItemIdentifier> *defaultItemIdentifiers;`
- `@property (copy, readonly) NSArray<NSTouchBarItemIdentifier> *itemIdentifiers;`
- `@property (copy, nullable) NSTouchBarItemIdentifier principalItemIdentifier;`
- `@property (copy, nullable) NSTouchBarItemIdentifier escapeKeyReplacementItemIdentifier;`
- `@property (copy) NSSet<NSTouchBarItem *> *templateItems;`
- `@property (nullable, weak) id <NSTouchBarDelegate> delegate;`
- `@property (readonly, getter=isVisible) BOOL visible;`
- `@property (class, getter=isAutomaticCustomizeTouchBarMenuItemEnabled) BOOL automaticCustomizeTouchBarMenuItemEnabled API_AVAILABLE(macos(10.15), ios(13.0));`

## class NSTouchBarItem

```objc
@interface NSTouchBarItem : NSObject <NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCoding`
- Declared in: `NSTouchBarItem.h`

- `- (instancetype)initWithIdentifier:(NSTouchBarItemIdentifier)identifier NS_DESIGNATED_INITIALIZER API_AVAILABLE(ios(13.0));`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER API_AVAILABLE(ios(13.0));`
- `- (instancetype)init NS_UNAVAILABLE;`
- `@property (readonly, copy) NSTouchBarItemIdentifier identifier API_AVAILABLE(ios(13.0));`
- `@property NSTouchBarItemPriority visibilityPriority API_AVAILABLE(ios(13.0));`
- `@property (readonly, nullable) NSView *view;`
- `@property (readonly, nullable) NSViewController *viewController;`
- `@property (readonly, copy) NSString *customizationLabel API_AVAILABLE(ios(13.0));`
- `@property (readonly, getter=isVisible) BOOL visible API_AVAILABLE(ios(13.0));`

## class NSTrackingArea

```objc
@interface NSTrackingArea : NSObject <NSCopying, NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSCoding`
- Declared in: `NSTrackingArea.h`

- `- (instancetype)initWithRect:(NSRect)rect options:(NSTrackingAreaOptions)options owner:(nullable id)owner userInfo:(nullable NSDictionary<id, id> *)userInfo;`
- `@property (readonly) NSRect rect;`
- `@property (readonly) NSTrackingAreaOptions options;`
- `@property (nullable, readonly, weak) id owner;`
- `@property (nullable, readonly, copy) NSDictionary<id, id> *userInfo;`

## class NSTrackingSeparatorToolbarItem

```objc
@interface NSTrackingSeparatorToolbarItem : NSToolbarItem
```
- Inherits from: `NSToolbarItem`
- Declared in: `NSTrackingSeparatorToolbarItem.h`

- `+ (instancetype)trackingSeparatorToolbarItemWithIdentifier:(NSToolbarItemIdentifier)identifier splitView:(NSSplitView *)splitView dividerIndex:(NSInteger)dividerIndex API_UNAVAILABLE(ios);`
- `@property (strong) NSSplitView *splitView API_UNAVAILABLE(ios);`
- `@property NSInteger dividerIndex API_UNAVAILABLE(ios);`

## class NSTreeController

```objc
@interface NSTreeController : NSObjectController
```
- Inherits from: `NSObjectController`
- Declared in: `NSTreeController.h`

- `- (void)rearrangeObjects;`
- `- (IBAction)add:(nullable id)sender;`
- `- (IBAction)remove:(nullable id)sender;`
- `- (IBAction)addChild:(nullable id)sender;`
- `- (IBAction)insert:(nullable id)sender;`
- `- (IBAction)insertChild:(nullable id)sender;`
- `- (void)insertObject:(nullable id)object atArrangedObjectIndexPath:(NSIndexPath *)indexPath;`
- `- (void)insertObjects:(NSArray *)objects atArrangedObjectIndexPaths:(NSArray<NSIndexPath *> *)indexPaths;`
- `- (void)removeObjectAtArrangedObjectIndexPath:(NSIndexPath *)indexPath;`
- `- (void)removeObjectsAtArrangedObjectIndexPaths:(NSArray<NSIndexPath *> *)indexPaths;`
- `- (BOOL)setSelectionIndexPaths:(NSArray<NSIndexPath *> *)indexPaths;`
- `- (BOOL)setSelectionIndexPath:(nullable NSIndexPath *)indexPath;`
- `- (BOOL)addSelectionIndexPaths:(NSArray<NSIndexPath *> *)indexPaths;`
- `- (BOOL)removeSelectionIndexPaths:(NSArray<NSIndexPath *> *)indexPaths;`
- `- (void)moveNode:(NSTreeNode *)node toIndexPath:(NSIndexPath *)indexPath API_AVAILABLE(macos(10.5));`
- `- (void)moveNodes:(NSArray<NSTreeNode *> *)nodes toIndexPath:(NSIndexPath *)startingIndexPath API_AVAILABLE(macos(10.5));`
- `- (nullable NSString *)childrenKeyPathForNode:(NSTreeNode *)node API_AVAILABLE(macos(10.5));`
- `- (nullable NSString *)countKeyPathForNode:(NSTreeNode *)node API_AVAILABLE(macos(10.5));`
- `- (nullable NSString *)leafKeyPathForNode:(NSTreeNode *)node API_AVAILABLE(macos(10.5));`
- `@property (readonly, strong) NSTreeNode *arrangedObjects;`
- `@property (nullable, copy) NSString *childrenKeyPath;`
- `@property (nullable, copy) NSString *countKeyPath;`
- `@property (nullable, copy) NSString *leafKeyPath;`
- `@property (copy) NSArray<NSSortDescriptor *> *sortDescriptors;`
- `@property (nullable, strong) id content;`
- `@property (readonly) BOOL canInsert;`
- `@property (readonly) BOOL canInsertChild;`
- `@property (readonly) BOOL canAddChild;`
- `@property BOOL avoidsEmptySelection;`
- `@property BOOL preservesSelection;`
- `@property BOOL selectsInsertedObjects;`
- `@property BOOL alwaysUsesMultipleValuesMarker;`
- `@property (readonly, copy) NSArray *selectedObjects;`
- `@property (readonly, copy) NSArray<NSIndexPath *> *selectionIndexPaths;`
- `@property (nullable, readonly, copy) NSIndexPath *selectionIndexPath;`
- `@property (readonly, copy) NSArray<NSTreeNode *> *selectedNodes API_AVAILABLE(macos(10.5));`

## class NSTreeNode

```objc
@interface NSTreeNode : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSTreeNode.h`

- `+ (instancetype)treeNodeWithRepresentedObject:(nullable id)modelObject;`
- `- (instancetype)initWithRepresentedObject:(nullable id)modelObject;`
- `- (nullable NSTreeNode *)descendantNodeAtIndexPath:(NSIndexPath *)indexPath;`
- `- (void)sortWithSortDescriptors:(NSArray<NSSortDescriptor *> *)sortDescriptors recursively:(BOOL)recursively;`
- `@property (nullable, readonly, strong) id representedObject;`
- `@property (readonly, strong) NSIndexPath *indexPath;`
- `@property (getter=isLeaf, readonly) BOOL leaf;`
- `@property (nullable, readonly, copy) NSArray<NSTreeNode *> *childNodes;`
- `@property (readonly, strong) NSMutableArray<NSTreeNode *> *mutableChildNodes;`
- `@property (nullable, readonly, weak) NSTreeNode *parentNode;`

## class NSTypesetter

```objc
@interface NSTypesetter : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSTypesetter.h`

- `- (NSFont *)substituteFontForFont:(NSFont *)originalFont;`
- `- (nullable NSTextTab *)textTabForGlyphLocation:(CGFloat)glyphLocation writingDirection:(NSWritingDirection)direction maxLocation:(CGFloat)maxLocation;`
- `- (void)setParagraphGlyphRange:(NSRange)paragraphRange separatorGlyphRange:(NSRange)paragraphSeparatorRange;`
- `- (NSUInteger)layoutParagraphAtPoint:(NSPointPointer)lineFragmentOrigin;`
- `- (void)beginParagraph;`
- `- (void)endParagraph;`
- `- (void)beginLineWithGlyphAtIndex:(NSUInteger)glyphIndex;`
- `- (void)endLineWithGlyphRange:(NSRange)lineGlyphRange;`
- `- (CGFloat)lineSpacingAfterGlyphAtIndex:(NSUInteger)glyphIndex withProposedLineFragmentRect:(NSRect)rect;`
- `- (CGFloat)paragraphSpacingBeforeGlyphAtIndex:(NSUInteger)glyphIndex withProposedLineFragmentRect:(NSRect)rect;`
- `- (CGFloat)paragraphSpacingAfterGlyphAtIndex:(NSUInteger)glyphIndex withProposedLineFragmentRect:(NSRect)rect;`
- `- (void)getLineFragmentRect:(NSRectPointer)lineFragmentRect usedRect:(NSRectPointer)lineFragmentUsedRect forParagraphSeparatorGlyphRange:(NSRange)paragraphSeparatorGlyphRange atProposedOrigin:(NSPoint)lineOrigin;`
- `- (void)setHardInvalidation:(BOOL)flag forGlyphRange:(NSRange)glyphRange;`
- `- (void)layoutGlyphsInLayoutManager:(NSLayoutManager *)layoutManager startingAtGlyphIndex:(NSUInteger)startGlyphIndex maxNumberOfLineFragments:(NSUInteger)maxNumLines nextGlyphIndex:(NSUInteger *)nextGlyph;`
- `- (NSRange)layoutCharactersInRange:(NSRange)characterRange forLayoutManager:(NSLayoutManager *)layoutManager maximumNumberOfLineFragments:(NSUInteger)maxNumLines API_AVAILABLE(macos(10.5));`
- `+ (NSSize)printingAdjustmentInLayoutManager:(NSLayoutManager *)layoutMgr forNominallySpacedGlyphRange:(NSRange)nominallySpacedGlyphsRange packedGlyphs:(const unsigned char *)packedGlyphs count:(NSUInteger)packedGlyphsCount;`
- `- (CGFloat)baselineOffsetInLayoutManager:(NSLayoutManager *)layoutMgr glyphIndex:(NSUInteger)glyphIndex;`
- `+ (id)sharedSystemTypesetterForBehavior:(NSTypesetterBehavior)behavior;`
- `@property BOOL usesFontLeading;`
- `@property NSTypesetterBehavior typesetterBehavior;`
- `@property float hyphenationFactor;`
- `@property CGFloat lineFragmentPadding;`
- `@property BOOL bidiProcessingEnabled;`
- `@property (nullable, assign) NSAttributedString *attributedString;`
- `@property (readonly) NSRange paragraphGlyphRange;`
- `@property (readonly) NSRange paragraphSeparatorGlyphRange;`
- `@property (readonly) NSRange paragraphCharacterRange;`
- `@property (readonly) NSRange paragraphSeparatorCharacterRange;`
- `@property (readonly, copy) NSDictionary<NSAttributedStringKey, id> *attributesForExtraLineFragment;`
- `@property (nullable, readonly, assign) NSLayoutManager *layoutManager;`
- `@property (nullable, readonly, assign) NSArray<NSTextContainer *> *textContainers;`
- `@property (nullable, readonly, assign) NSTextContainer *currentTextContainer;`
- `@property (nullable, readonly, copy) NSParagraphStyle *currentParagraphStyle;`
- `@property (class, readonly, strong) __kindof NSTypesetter *sharedSystemTypesetter;`
- `@property (class, readonly) NSTypesetterBehavior defaultTypesetterBehavior;`

## class NSUserDefaultsController

```objc
@interface NSUserDefaultsController : NSController
```
- Inherits from: `NSController`
- Declared in: `NSUserDefaultsController.h`

- `- (instancetype)initWithDefaults:(nullable NSUserDefaults *)defaults initialValues:(nullable NSDictionary<NSString *, id> *)initialValues NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (IBAction)revert:(nullable id)sender;`
- `- (IBAction)save:(nullable id)sender;`
- `- (IBAction)revertToInitialValues:(nullable id)sender;`
- `@property (class, readonly, strong) NSUserDefaultsController *sharedUserDefaultsController;`
- `@property (readonly, strong) NSUserDefaults *defaults;`
- `@property (nullable, copy) NSDictionary<NSString *, id> *initialValues;`
- `@property BOOL appliesImmediately;`
- `@property (readonly) BOOL hasUnappliedChanges;`
- `@property (readonly, strong) id values;`

## class NSUserInterfaceCompressionOptions

```objc
@interface NSUserInterfaceCompressionOptions : NSObject <NSCopying, NSCoding>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying, NSCoding`
- Declared in: `NSUserInterfaceCompression.h`

- `- (instancetype)init NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithIdentifier:(NSString *)identifier NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithCompressionOptions:(NSSet<NSUserInterfaceCompressionOptions *> *)options NS_DESIGNATED_INITIALIZER;`
- `- (BOOL)containsOptions:(NSUserInterfaceCompressionOptions *)options;`
- `- (BOOL)intersectsOptions:(NSUserInterfaceCompressionOptions *)options;`
- `- (NSUserInterfaceCompressionOptions *)optionsByAddingOptions:(NSUserInterfaceCompressionOptions *)options;`
- `- (NSUserInterfaceCompressionOptions *)optionsByRemovingOptions:(NSUserInterfaceCompressionOptions *)options;`
- `@property (readonly, getter=isEmpty) BOOL empty;`
- `@property (class, readonly, copy) NSUserInterfaceCompressionOptions *hideImagesOption;`
- `@property (class, readonly, copy) NSUserInterfaceCompressionOptions *hideTextOption;`
- `@property (class, readonly, copy) NSUserInterfaceCompressionOptions *reduceMetricsOption;`
- `@property (class, readonly, copy) NSUserInterfaceCompressionOptions *breakEqualWidthsOption;`
- `@property (class, readonly, copy) NSUserInterfaceCompressionOptions *standardOptions;`

## class NSView

```objc
@interface NSView : NSResponder <NSAnimatablePropertyContainer, NSUserInterfaceItemIdentification, NSDraggingDestination, NSAppearanceCustomization, NSAccessibilityElement, NSAccessibility>
```
- Inherits from: `NSResponder`
- Adopts: `NSAnimatablePropertyContainer, NSUserInterfaceItemIdentification, NSDraggingDestination, NSAppearanceCustomization, NSAccessibilityElement, NSAccessibility`
- Declared in: `NSView.h`

- `- (instancetype)initWithFrame:(NSRect)frameRect NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (BOOL)isDescendantOf:(NSView *)view;`
- `- (nullable NSView *)ancestorSharedWithView:(NSView *)view;`
- `- (void)getRectsBeingDrawn:(const NSRect * _Nullable * _Nullable)rects count:(nullable NSInteger *)count;`
- `- (BOOL)needsToDrawRect:(NSRect)rect;`
- `- (void)viewDidHide API_AVAILABLE(macos(10.5));`
- `- (void)viewDidUnhide API_AVAILABLE(macos(10.5));`
- `- (void)addSubview:(NSView *)view;`
- `- (void)addSubview:(NSView *)view positioned:(NSWindowOrderingMode)place relativeTo:(nullable NSView *)otherView;`
- `- (void)sortSubviewsUsingFunction:(NSComparisonResult (NS_NOESCAPE *)(__kindof NSView *, __kindof NSView *, void * _Nullable))compare context:(nullable void *)context;`
- `- (void)viewWillMoveToWindow:(nullable NSWindow *)newWindow;`
- `- (void)viewDidMoveToWindow;`
- `- (void)viewWillMoveToSuperview:(nullable NSView *)newSuperview;`
- `- (void)viewDidMoveToSuperview;`
- `- (void)didAddSubview:(NSView *)subview;`
- `- (void)willRemoveSubview:(NSView *)subview;`
- `- (void)removeFromSuperview;`
- `- (void)replaceSubview:(NSView *)oldView with:(NSView *)newView;`
- `- (void)removeFromSuperviewWithoutNeedingDisplay;`
- `- (void)viewDidChangeBackingProperties API_AVAILABLE(macos(10.7));`
- `- (void)resizeSubviewsWithOldSize:(NSSize)oldSize;`
- `- (void)resizeWithOldSuperviewSize:(NSSize)oldSize;`
- `- (void)setFrameOrigin:(NSPoint)newOrigin;`
- `- (void)setFrameSize:(NSSize)newSize;`
- `- (void)setBoundsOrigin:(NSPoint)newOrigin;`
- `- (void)setBoundsSize:(NSSize)newSize;`
- `- (void)translateOriginToPoint:(NSPoint)translation;`
- `- (void)scaleUnitSquareToSize:(NSSize)newUnitSize;`
- `- (void)rotateByAngle:(CGFloat)angle;`
- `- (NSPoint)convertPoint:(NSPoint)point fromView:(nullable NSView *)view;`
- `- (NSPoint)convertPoint:(NSPoint)point toView:(nullable NSView *)view;`
- `- (NSSize)convertSize:(NSSize)size fromView:(nullable NSView *)view;`
- `- (NSSize)convertSize:(NSSize)size toView:(nullable NSView *)view;`
- `- (NSRect)convertRect:(NSRect)rect fromView:(nullable NSView *)view;`
- `- (NSRect)convertRect:(NSRect)rect toView:(nullable NSView *)view;`
- `- (NSRect)backingAlignedRect:(NSRect)rect options:(NSAlignmentOptions)options API_AVAILABLE(macos(10.7));`
- `- (NSRect)centerScanRect:(NSRect)rect;`
- `- (NSPoint)convertPointToBacking:(NSPoint)point API_AVAILABLE(macos(10.7));`
- `- (NSPoint)convertPointFromBacking:(NSPoint)point API_AVAILABLE(macos(10.7));`
- `- (NSSize)convertSizeToBacking:(NSSize)size API_AVAILABLE(macos(10.7));`
- `- (NSSize)convertSizeFromBacking:(NSSize)size API_AVAILABLE(macos(10.7));`
- `- (NSRect)convertRectToBacking:(NSRect)rect API_AVAILABLE(macos(10.7));`
- `- (NSRect)convertRectFromBacking:(NSRect)rect API_AVAILABLE(macos(10.7));`
- `- (NSPoint)convertPointToLayer:(NSPoint)point API_AVAILABLE(macos(10.7));`
- `- (NSPoint)convertPointFromLayer:(NSPoint)point API_AVAILABLE(macos(10.7));`
- `- (NSSize)convertSizeToLayer:(NSSize)size API_AVAILABLE(macos(10.7));`
- `- (NSSize)convertSizeFromLayer:(NSSize)size API_AVAILABLE(macos(10.7));`
- `- (NSRect)convertRectToLayer:(NSRect)rect API_AVAILABLE(macos(10.7));`
- `- (NSRect)convertRectFromLayer:(NSRect)rect API_AVAILABLE(macos(10.7));`
- `- (void)setNeedsDisplayInRect:(NSRect)invalidRect;`
- `- (void)lockFocus API_DEPRECATED("To draw, subclass NSView and implement -drawRect:;`
- `- (void)unlockFocus API_DEPRECATED("To draw, subclass NSView and implement -drawRect:;`
- `- (BOOL)lockFocusIfCanDraw API_DEPRECATED("To draw, subclass NSView and implement -drawRect:;`
- `- (BOOL)lockFocusIfCanDrawInContext:(NSGraphicsContext *)context API_DEPRECATED("Use -[NSView displayRectIgnoringOpacity:inContext:] to draw a view subtree into a graphics context.", macos(10.4,10.13));`
- `- (void)display;`
- `- (void)displayIfNeeded;`
- `- (void)displayIfNeededIgnoringOpacity;`
- `- (void)displayRect:(NSRect)rect;`
- `- (void)displayIfNeededInRect:(NSRect)rect;`
- `- (void)displayRectIgnoringOpacity:(NSRect)rect;`
- `- (void)displayIfNeededInRectIgnoringOpacity:(NSRect)rect;`
- `- (void)drawRect:(NSRect)dirtyRect;`
- `- (void)displayRectIgnoringOpacity:(NSRect)rect inContext:(NSGraphicsContext *)context;`
- `- (nullable NSBitmapImageRep *)bitmapImageRepForCachingDisplayInRect:(NSRect)rect;`
- `- (void)cacheDisplayInRect:(NSRect)rect toBitmapImageRep:(NSBitmapImageRep *)bitmapImageRep;`
- `- (void)viewWillDraw API_AVAILABLE(macos(10.5));`
- `- (void)scrollPoint:(NSPoint)point;`
- `- (BOOL)scrollRectToVisible:(NSRect)rect;`
- `- (BOOL)autoscroll:(NSEvent *)event;`
- `- (NSRect)adjustScroll:(NSRect)newVisible;`
- `- (void)scrollRect:(NSRect)rect by:(NSSize)delta API_DEPRECATED("Use NSScrollView to achieve scrolling views.", macos(10.0,10.14));`
- `- (void)translateRectsNeedingDisplayInRect:(NSRect)clipRect by:(NSSize)delta API_AVAILABLE(macos(10.5));`
- `- (nullable NSView *)hitTest:(NSPoint)point;`
- `- (BOOL)mouse:(NSPoint)point inRect:(NSRect)rect;`
- `- (nullable __kindof NSView *)viewWithTag:(NSInteger)tag;`
- `- (BOOL)performKeyEquivalent:(NSEvent *)event;`
- `- (BOOL)acceptsFirstMouse:(nullable NSEvent *)event;`
- `- (BOOL)shouldDelayWindowOrderingForEvent:(NSEvent *)event;`
- `- (CALayer *)makeBackingLayer API_AVAILABLE(macos(10.6));`
- `- (void)updateLayer API_AVAILABLE(macos(10.8));`
- `- (void)layoutSubtreeIfNeeded API_AVAILABLE(macos(10.7));`
- `- (void)layout API_AVAILABLE(macos(10.7));`
- `- (nullable NSMenu *)menuForEvent:(NSEvent *)event;`
- `- (void)willOpenMenu:(NSMenu *)menu withEvent:(NSEvent *)event API_AVAILABLE(macos(10.11));`
- `- (void)didCloseMenu:(NSMenu *)menu withEvent:(nullable NSEvent *)event API_AVAILABLE(macos(10.11));`
- `- (NSToolTipTag)addToolTipRect:(NSRect)rect owner:(id)owner userData:(nullable void *)data;`
- `- (void)removeToolTip:(NSToolTipTag)tag;`
- `- (void)removeAllToolTips;`
- `- (void)viewWillStartLiveResize;`
- `- (void)viewDidEndLiveResize;`
- `- (void)getRectsExposedDuringLiveResize:(NSRect[_Nonnull 4])exposedRects count:(NSInteger *)count;`
- `- (NSRect)rectForSmartMagnificationAtPoint:(NSPoint)location inRect:(NSRect)visibleRect API_AVAILABLE(macos(10.8));`
- `- (void)prepareForReuse API_AVAILABLE(macos(10.7));`
- `- (void)prepareContentInRect:(NSRect)rect API_AVAILABLE(macos(10.9));`
- `- (void)viewDidChangeEffectiveAppearance API_AVAILABLE(macos(10.14));`
- `@property (nullable, readonly, unsafe_unretained) NSWindow *window;`
- `@property (nullable, readonly, unsafe_unretained) NSView *superview;`
- `@property (copy) NSArray<__kindof NSView *> *subviews;`
- `@property (nullable, readonly, assign) NSView *opaqueAncestor;`
- `@property (getter=isHidden) BOOL hidden;`
- `@property (getter=isHiddenOrHasHiddenAncestor, readonly) BOOL hiddenOrHasHiddenAncestor;`
- `@property (readonly) BOOL wantsDefaultClipping;`
- `@property BOOL postsFrameChangedNotifications;`
- `@property BOOL autoresizesSubviews;`
- `@property NSAutoresizingMaskOptions autoresizingMask;`
- `@property NSRect frame;`
- `@property CGFloat frameRotation;`
- `@property CGFloat frameCenterRotation API_AVAILABLE(macos(10.5));`
- `@property CGFloat boundsRotation;`
- `@property NSRect bounds;`
- `@property (getter=isFlipped, readonly) BOOL flipped;`
- `@property (getter=isRotatedFromBase, readonly) BOOL rotatedFromBase;`
- `@property (getter=isRotatedOrScaledFromBase, readonly) BOOL rotatedOrScaledFromBase;`
- `@property (getter=isOpaque, readonly) BOOL opaque;`
- `@property BOOL canDrawConcurrently API_AVAILABLE(macos(10.6));`
- `@property (readonly) BOOL canDraw API_DEPRECATED("If a view needs display, -drawRect: or -updateLayer will be called automatically when the view is able to draw. To check whether a view is in a window, call -window. To check whether a view is hidden, call -isHiddenOrHasHiddenAncestor.", macos(10.0,10.14));`
- `@property BOOL needsDisplay;`
- `@property (class, readonly, nullable, strong) NSView *focusView;`
- `@property (readonly) NSRect visibleRect;`
- `@property (readonly) NSInteger tag;`
- `@property (readonly) BOOL needsPanelToBecomeKey;`
- `@property (readonly) BOOL mouseDownCanMoveWindow;`
- `@property BOOL acceptsTouchEvents API_DEPRECATED("Use allowedTouchTypes instead", macos(10.6,10.12.2));`
- `@property BOOL wantsRestingTouches API_AVAILABLE(macos(10.6));`
- `@property NSViewLayerContentsRedrawPolicy layerContentsRedrawPolicy API_AVAILABLE(macos(10.6));`
- `@property NSViewLayerContentsPlacement layerContentsPlacement API_AVAILABLE(macos(10.6));`
- `@property BOOL wantsLayer API_AVAILABLE(macos(10.5));`
- `@property (nullable, strong) CALayer *layer API_AVAILABLE(macos(10.5));`
- `@property (readonly) BOOL wantsUpdateLayer API_AVAILABLE(macos(10.8));`
- `@property BOOL canDrawSubviewsIntoLayer API_AVAILABLE(macos(10.9));`
- `@property BOOL needsLayout API_AVAILABLE(macos(10.7));`
- `@property CGFloat alphaValue API_AVAILABLE(macos(10.5));`
- `@property BOOL layerUsesCoreImageFilters API_AVAILABLE(macos(10.9));`
- `@property (copy) NSArray<__kindof CIFilter *> *backgroundFilters API_AVAILABLE(macos(10.5));`
- `@property (nullable, strong) CIFilter *compositingFilter API_AVAILABLE(macos(10.5));`
- `@property (copy) NSArray<__kindof CIFilter *> *contentFilters API_AVAILABLE(macos(10.5));`
- `@property (nullable, copy) NSShadow *shadow API_AVAILABLE(macos(10.5));`
- `@property BOOL clipsToBounds API_AVAILABLE(macos(10.9));`
- `@property BOOL postsBoundsChangedNotifications;`
- `@property (nullable, readonly, strong) NSScrollView *enclosingScrollView;`
- `@property (class, readonly, nullable, strong) NSMenu *defaultMenu;`
- `@property (nullable, copy) NSString *toolTip;`
- `@property (readonly) BOOL inLiveResize;`
- `@property (readonly) BOOL preservesContentDuringLiveResize;`
- `@property (readonly) NSRect rectPreservedDuringLiveResize;`
- `@property (nullable, readonly, strong) NSTextInputContext *inputContext API_AVAILABLE(macos(10.6));`
- `@property NSUserInterfaceLayoutDirection userInterfaceLayoutDirection API_AVAILABLE(macos(10.8));`
- `@property (class, readonly, getter=isCompatibleWithResponsiveScrolling) BOOL compatibleWithResponsiveScrolling API_AVAILABLE(macos(10.9));`
- `@property NSRect preparedContentRect API_AVAILABLE(macos(10.9));`
- `@property (readonly) BOOL allowsVibrancy API_AVAILABLE(macos(10.10));`

## class NSViewAnimation

```objc
@interface NSViewAnimation : NSAnimation
```
- Inherits from: `NSAnimation`
- Declared in: `NSAnimation.h`

- `- (instancetype)initWithViewAnimations:(NSArray<NSDictionary<NSViewAnimationKey, id> *> *)viewAnimations;`
- `@property (copy) NSArray<NSDictionary<NSViewAnimationKey, id> *> *viewAnimations;`

## class NSViewController

```objc
@interface NSViewController : NSResponder <NSEditor, NSSeguePerforming, NSUserInterfaceItemIdentification>
```
- Inherits from: `NSResponder`
- Adopts: `NSEditor, NSSeguePerforming, NSUserInterfaceItemIdentification`
- Declared in: `NSViewController.h`

- `- (instancetype)initWithNibName:(nullable NSNibName)nibNameOrNil bundle:(nullable NSBundle *)nibBundleOrNil NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (void)loadView;`
- `- (void)loadViewIfNeeded API_AVAILABLE(macos(14.0));`
- `- (void)commitEditingWithDelegate:(nullable id)delegate didCommitSelector:(nullable SEL)didCommitSelector contextInfo:(nullable void *)contextInfo;`
- `- (BOOL)commitEditing;`
- `- (void)discardEditing;`
- `- (void)viewDidLoad API_AVAILABLE(macos(10.10));`
- `- (void)viewWillAppear API_AVAILABLE(macos(10.10));`
- `- (void)viewDidAppear API_AVAILABLE(macos(10.10));`
- `- (void)viewWillDisappear API_AVAILABLE(macos(10.10));`
- `- (void)viewDidDisappear API_AVAILABLE(macos(10.10));`
- `- (void)updateViewConstraints API_AVAILABLE(macos(10.10));`
- `- (void)viewWillLayout API_AVAILABLE(macos(10.10));`
- `- (void)viewDidLayout API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy, readonly) NSNibName nibName;`
- `@property (nullable, strong, readonly) NSBundle *nibBundle;`
- `@property (nullable, strong) id representedObject;`
- `@property (nullable, copy) NSString *title;`
- `@property (strong) IBOutlet NSView *view;`
- `@property(nullable, readonly, strong) NSView *viewIfLoaded API_AVAILABLE(macos(14.0));`
- `@property (readonly, getter=isViewLoaded) BOOL viewLoaded API_AVAILABLE(macos(10.10));`
- `@property NSSize preferredContentSize API_AVAILABLE(macos(10.10));`

## class NSViewLayoutRegion

```objc
@interface NSViewLayoutRegion : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSViewLayoutRegion.h`

- `+ (NSViewLayoutRegion *)safeAreaLayoutRegionWithCornerAdaptation:(NSViewLayoutRegionAdaptivityAxis)adaptivityAxis;`
- `+ (NSViewLayoutRegion *)marginsLayoutRegionWithCornerAdaptation:(NSViewLayoutRegionAdaptivityAxis)adaptivityAxis;`
- `+ (instancetype)new NS_UNAVAILABLE;`
- `- (instancetype)init NS_UNAVAILABLE;`

## class NSVisualEffectView

```objc
@interface NSVisualEffectView : NSView
```
- Inherits from: `NSView`
- Declared in: `NSVisualEffectView.h`

- `- (void)viewDidMoveToWindow NS_REQUIRES_SUPER;`
- `- (void)viewWillMoveToWindow:(nullable NSWindow *)newWindow NS_REQUIRES_SUPER;`
- `@property NSVisualEffectMaterial material;`
- `@property (readonly) NSBackgroundStyle interiorBackgroundStyle;`
- `@property NSVisualEffectBlendingMode blendingMode;`
- `@property NSVisualEffectState state;`
- `@property (nullable, retain) NSImage *maskImage;`
- `@property (getter=isEmphasized) BOOL emphasized API_AVAILABLE(macos(10.12));`

## class NSWindow

```objc
@interface NSWindow : NSResponder <NSAnimatablePropertyContainer, NSMenuItemValidation, NSUserInterfaceValidations, NSUserInterfaceItemIdentification, NSAppearanceCustomization, NSAccessibilityElement, NSAccessibility>
```
- Inherits from: `NSResponder`
- Adopts: `NSAnimatablePropertyContainer, NSMenuItemValidation, NSUserInterfaceValidations, NSUserInterfaceItemIdentification, NSAppearanceCustomization, NSAccessibilityElement, NSAccessibility`
- Declared in: `NSWindow.h`

- `+ (NSRect)frameRectForContentRect:(NSRect)cRect styleMask:(NSWindowStyleMask)style;`
- `+ (NSRect)contentRectForFrameRect:(NSRect)fRect styleMask:(NSWindowStyleMask)style;`
- `+ (CGFloat)minFrameWidthWithTitle:(NSString *)title styleMask:(NSWindowStyleMask)style;`
- `- (NSRect)frameRectForContentRect:(NSRect)contentRect;`
- `- (NSRect)contentRectForFrameRect:(NSRect)frameRect;`
- `- (instancetype)initWithContentRect:(NSRect)contentRect styleMask:(NSWindowStyleMask)style backing:(NSBackingStoreType)backingStoreType defer:(BOOL)flag NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithContentRect:(NSRect)contentRect styleMask:(NSWindowStyleMask)style backing:(NSBackingStoreType)backingStoreType defer:(BOOL)flag screen:(nullable NSScreen *)screen;`
- `- (instancetype)initWithCoder:(NSCoder *)coder NS_UNAVAILABLE;`
- `- (void)addTitlebarAccessoryViewController:(NSTitlebarAccessoryViewController *)childViewController API_AVAILABLE(macos(10.10));`
- `- (void)insertTitlebarAccessoryViewController:(NSTitlebarAccessoryViewController *)childViewController atIndex:(NSInteger)index API_AVAILABLE(macos(10.10));`
- `- (void)removeTitlebarAccessoryViewControllerAtIndex:(NSInteger)index API_AVAILABLE(macos(10.10));`
- `- (void)setTitleWithRepresentedFilename:(NSString *)filename;`
- `- (nullable NSText *)fieldEditor:(BOOL)createFlag forObject:(nullable id)object;`
- `- (void)endEditingFor:(nullable id)object;`
- `- (NSRect)constrainFrameRect:(NSRect)frameRect toScreen:(nullable NSScreen *)screen;`
- `- (void)setFrame:(NSRect)frameRect display:(BOOL)flag;`
- `- (void)setContentSize:(NSSize)size;`
- `- (void)setFrameOrigin:(NSPoint)point;`
- `- (void)setFrameTopLeftPoint:(NSPoint)point;`
- `- (NSPoint)cascadeTopLeftFromPoint:(NSPoint)topLeftPoint;`
- `- (NSTimeInterval)animationResizeTime:(NSRect)newFrame;`
- `- (void)setFrame:(NSRect)frameRect display:(BOOL)displayFlag animate:(BOOL)animateFlag;`
- `- (void)displayIfNeeded;`
- `- (void)display;`
- `- (void)update;`
- `- (BOOL)makeFirstResponder:(nullable NSResponder *)responder;`
- `- (void)close;`
- `- (void)miniaturize:(nullable id)sender;`
- `- (void)deminiaturize:(nullable id)sender;`
- `- (void)zoom:(nullable id)sender;`
- `- (BOOL)tryToPerform:(SEL)action with:(nullable id)object;`
- `- (nullable id)validRequestorForSendType:(nullable NSPasteboardType)sendType returnType:(nullable NSPasteboardType)returnType;`
- `- (void)setContentBorderThickness:(CGFloat)thickness forEdge:(NSRectEdge)edge API_AVAILABLE(macos(10.5));`
- `- (CGFloat)contentBorderThicknessForEdge:(NSRectEdge)edge API_AVAILABLE(macos(10.5));`
- `- (void)setAutorecalculatesContentBorderThickness:(BOOL)flag forEdge:(NSRectEdge)edge API_AVAILABLE(macos(10.5));`
- `- (BOOL)autorecalculatesContentBorderThicknessForEdge:(NSRectEdge)edge API_AVAILABLE(macos(10.5));`
- `- (void)center;`
- `- (void)makeKeyAndOrderFront:(nullable id)sender;`
- `- (void)orderFront:(nullable id)sender;`
- `- (void)orderBack:(nullable id)sender;`
- `- (void)orderOut:(nullable id)sender;`
- `- (void)orderWindow:(NSWindowOrderingMode)place relativeTo:(NSInteger)otherWin;`
- `- (void)orderFrontRegardless;`
- `- (void)makeKeyWindow;`
- `- (void)makeMainWindow;`
- `- (void)becomeKeyWindow;`
- `- (void)resignKeyWindow;`
- `- (void)becomeMainWindow;`
- `- (void)resignMainWindow;`
- `- (NSRect)convertRectToScreen:(NSRect)rect API_AVAILABLE(macos(10.7));`
- `- (NSRect)convertRectFromScreen:(NSRect)rect API_AVAILABLE(macos(10.7));`
- `- (NSPoint)convertPointToScreen:(NSPoint)point API_AVAILABLE(macos(10.12));`
- `- (NSPoint)convertPointFromScreen:(NSPoint)point API_AVAILABLE(macos(10.12));`
- `- (NSRect)convertRectToBacking:(NSRect)rect API_AVAILABLE(macos(10.7));`
- `- (NSRect)convertRectFromBacking:(NSRect)rect API_AVAILABLE(macos(10.7));`
- `- (NSPoint)convertPointToBacking:(NSPoint)point API_AVAILABLE(macos(10.14));`
- `- (NSPoint)convertPointFromBacking:(NSPoint)point API_AVAILABLE(macos(10.14));`
- `- (NSRect)backingAlignedRect:(NSRect)rect options:(NSAlignmentOptions)options API_AVAILABLE(macos(10.7));`
- `- (void)performClose:(nullable id)sender;`
- `- (void)performMiniaturize:(nullable id)sender;`
- `- (void)performZoom:(nullable id)sender;`
- `- (NSData *)dataWithEPSInsideRect:(NSRect)rect;`
- `- (NSData *)dataWithPDFInsideRect:(NSRect)rect;`
- `- (void)print:(nullable id)sender;`
- `- (void)setDynamicDepthLimit:(BOOL)flag;`
- `- (void)invalidateShadow;`
- `- (void)toggleFullScreen:(nullable id)sender API_AVAILABLE(macos(10.7));`
- `- (void)setFrameFromString:(NSWindowPersistableFrameDescriptor)string;`
- `- (void)saveFrameUsingName:(NSWindowFrameAutosaveName)name;`
- `- (BOOL)setFrameUsingName:(NSWindowFrameAutosaveName)name force:(BOOL)force;`
- `- (BOOL)setFrameUsingName:(NSWindowFrameAutosaveName)name;`
- `- (BOOL)setFrameAutosaveName:(NSWindowFrameAutosaveName)name;`
- `+ (void)removeFrameUsingName:(NSWindowFrameAutosaveName)name;`
- `- (void)beginSheet:(NSWindow *)sheetWindow completionHandler:(void (^ _Nullable)(NSModalResponse returnCode))handler API_AVAILABLE(macos(10.9));`
- `- (void)beginCriticalSheet:(NSWindow *)sheetWindow completionHandler:(void (^ _Nullable)(NSModalResponse returnCode))handler API_AVAILABLE(macos(10.9));`
- `- (void)endSheet:(NSWindow *)sheetWindow API_AVAILABLE(macos(10.9));`
- `- (void)endSheet:(NSWindow *)sheetWindow returnCode:(NSModalResponse)returnCode API_AVAILABLE(macos(10.9));`
- `+ (nullable NSButton *)standardWindowButton:(NSWindowButton)b forStyleMask:(NSWindowStyleMask)styleMask;`
- `- (nullable NSButton *)standardWindowButton:(NSWindowButton)b;`
- `- (void)addChildWindow:(NSWindow *)childWin ordered:(NSWindowOrderingMode)place;`
- `- (void)removeChildWindow:(NSWindow *)childWin;`
- `- (BOOL)canRepresentDisplayGamut:(NSDisplayGamut)displayGamut API_AVAILABLE(macos(10.12));`
- `+ (nullable NSArray<NSNumber *> *)windowNumbersWithOptions:(NSWindowNumberListOptions)options API_AVAILABLE(macos(10.6));`
- `+ (NSInteger)windowNumberAtPoint:(NSPoint)point belowWindowWithWindowNumber:(NSInteger)windowNumber API_AVAILABLE(macos(10.6));`
- `+ (instancetype)windowWithContentViewController:(NSViewController *)contentViewController API_AVAILABLE(macos(10.10));`
- `- (void)performWindowDragWithEvent:(NSEvent *)event API_AVAILABLE(macos(10.11));`
- `- (void)selectNextKeyView:(nullable id)sender;`
- `- (void)selectPreviousKeyView:(nullable id)sender;`
- `- (void)selectKeyViewFollowingView:(NSView *)view;`
- `- (void)selectKeyViewPrecedingView:(NSView *)view;`
- `- (void)disableKeyEquivalentForDefaultButtonCell;`
- `- (void)enableKeyEquivalentForDefaultButtonCell;`
- `- (void)recalculateKeyViewLoop;`
- `- (void)toggleToolbarShown:(nullable id)sender;`
- `- (void)runToolbarCustomizationPalette:(nullable id)sender;`
- `- (IBAction)selectNextTab:(nullable id)sender API_AVAILABLE(macos(10.12));`
- `- (IBAction)selectPreviousTab:(nullable id)sender API_AVAILABLE(macos(10.12));`
- `- (IBAction)moveTabToNewWindow:(nullable id)sender API_AVAILABLE(macos(10.12));`
- `- (IBAction)mergeAllWindows:(nullable id)sender API_AVAILABLE(macos(10.12));`
- `- (IBAction)toggleTabBar:(nullable id)sender API_AVAILABLE(macos(10.12));`
- `- (IBAction)toggleTabOverview:(nullable id)sender API_AVAILABLE(macos(10.13));`
- `- (void)addTabbedWindow:(NSWindow *)window ordered:(NSWindowOrderingMode)ordered API_AVAILABLE(macos(10.12));`
- `- (void)transferWindowSharingToWindow:(NSWindow *)window completionHandler:(void(^)(NSError * _Nullable error))completionHandler API_AVAILABLE(macos(13.3));`
- `- (void)requestSharingOfWindow:(NSWindow *)window completionHandler:(void (^)(NSError * _Nullable error))completionHandler NS_SWIFT_NAME(requestSharingOfWindow(_:completionHandler:)) API_AVAILABLE(macos(15.0));`
- `- (void)requestSharingOfWindowUsingPreview:(NSImage *)image title:(NSString *)title completionHandler:(void (^)(NSError * _Nullable error))completionHandler NS_SWIFT_NAME(requestSharingOfWindow(usingPreview:title:completionHandler:)) API_AVAILABLE(macos(15.0));`
- `@property (class, readonly) NSWindowDepth defaultDepthLimit;`
- `@property (copy) NSString *title;`
- `@property (copy) NSString *subtitle API_AVAILABLE(macos(11.0));`
- `@property NSWindowTitleVisibility titleVisibility API_AVAILABLE(macos(10.10));`
- `@property BOOL titlebarAppearsTransparent API_AVAILABLE(macos(10.10));`
- `@property NSWindowToolbarStyle toolbarStyle API_AVAILABLE(macos(11.0));`
- `@property (readonly) NSRect contentLayoutRect API_AVAILABLE(macos(10.10));`
- `@property (nullable, readonly) id contentLayoutGuide API_AVAILABLE(macos(10.10));`
- `@property (copy) NSArray<__kindof NSTitlebarAccessoryViewController *> *titlebarAccessoryViewControllers API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSURL *representedURL API_AVAILABLE(macos(10.5));`
- `@property (copy) NSString *representedFilename;`
- `@property (getter=isExcludedFromWindowsMenu) BOOL excludedFromWindowsMenu;`
- `@property (nullable, strong) __kindof NSView *contentView;`
- `@property (nullable, weak) id<NSWindowDelegate> delegate;`
- `@property (readonly) NSInteger windowNumber;`
- `@property NSWindowStyleMask styleMask;`
- `@property (readonly) NSRect cascadingReferenceFrame API_AVAILABLE(macos(15.0));`
- `@property (readonly) NSRect frame;`
- `@property (readonly) BOOL inLiveResize API_AVAILABLE(macos(10.6));`
- `@property NSSize resizeIncrements;`
- `@property NSSize aspectRatio;`
- `@property NSSize contentResizeIncrements;`
- `@property NSSize contentAspectRatio;`
- `@property BOOL viewsNeedDisplay;`
- `@property BOOL preservesContentDuringLiveResize;`
- `@property (readonly, weak) NSResponder *firstResponder;`
- `@property (readonly) NSEventModifierFlags resizeFlags;`
- `@property (getter=isReleasedWhenClosed) BOOL releasedWhenClosed;`
- `@property (getter=isZoomed, readonly) BOOL zoomed;`
- `@property (getter=isMiniaturized, readonly) BOOL miniaturized;`
- `@property (null_resettable, copy) NSColor *backgroundColor;`
- `@property (getter=isMovable) BOOL movable API_AVAILABLE(macos(10.6));`
- `@property (getter=isMovableByWindowBackground) BOOL movableByWindowBackground;`
- `@property BOOL hidesOnDeactivate;`
- `@property BOOL canHide;`
- `@property (nullable, strong) NSImage *miniwindowImage;`
- `@property (null_resettable, copy) NSString *miniwindowTitle;`
- `@property (readonly, strong) NSDockTile *dockTile API_AVAILABLE(macos(10.5));`
- `@property (getter=isDocumentEdited) BOOL documentEdited;`
- `@property (getter=isVisible, readonly) BOOL visible;`
- `@property (getter=isKeyWindow, readonly) BOOL keyWindow;`
- `@property (getter=isMainWindow, readonly) BOOL mainWindow;`
- `@property (readonly) BOOL canBecomeKeyWindow;`
- `@property (readonly) BOOL canBecomeMainWindow;`
- `@property (readonly) BOOL worksWhenModal;`
- `@property BOOL preventsApplicationTerminationWhenModal API_AVAILABLE(macos(10.6));`
- `@property (readonly) CGFloat backingScaleFactor API_AVAILABLE(macos(10.7));`
- `@property BOOL allowsToolTipsWhenApplicationIsInactive;`
- `@property NSBackingStoreType backingType;`
- `@property NSWindowLevel level;`
- `@property NSWindowDepth depthLimit;`
- `@property (readonly) BOOL hasDynamicDepthLimit;`
- `@property (nullable, readonly, strong) NSScreen *screen;`
- `@property (nullable, readonly, strong) NSScreen *deepestScreen;`
- `@property BOOL hasShadow;`
- `@property CGFloat alphaValue;`
- `@property (getter=isOpaque) BOOL opaque;`
- `@property NSWindowSharingType sharingType API_AVAILABLE(macos(10.5));`
- `@property BOOL allowsConcurrentViewDrawing API_AVAILABLE(macos(10.6));`
- `@property BOOL displaysWhenScreenProfileChanges;`
- `@property BOOL canBecomeVisibleWithoutLogin API_AVAILABLE(macos(10.5));`
- `@property NSWindowCollectionBehavior collectionBehavior API_AVAILABLE(macos(10.5));`
- `@property NSWindowAnimationBehavior animationBehavior API_AVAILABLE(macos(10.7));`
- `@property (getter=isOnActiveSpace, readonly) BOOL onActiveSpace API_AVAILABLE(macos(10.6));`
- `@property (readonly, copy) NSWindowPersistableFrameDescriptor stringWithSavedFrame;`
- `@property (readonly, copy) NSWindowFrameAutosaveName frameAutosaveName;`
- `@property NSSize minSize;`
- `@property NSSize maxSize;`
- `@property NSSize contentMinSize;`
- `@property NSSize contentMaxSize;`
- `@property NSSize minFullScreenContentSize API_AVAILABLE(macos(10.11));`
- `@property NSSize maxFullScreenContentSize API_AVAILABLE(macos(10.11));`
- `@property (readonly, copy) NSDictionary<NSDeviceDescriptionKey, id> *deviceDescription;`
- `@property (nullable, weak) __kindof NSWindowController *windowController;`
- `@property (readonly, copy) NSArray<__kindof NSWindow *> *sheets API_AVAILABLE(macos(10.9));`
- `@property (nullable, readonly, strong) NSWindow *attachedSheet;`
- `@property (getter=isSheet, readonly) BOOL sheet;`
- `@property (nullable, readonly, strong) NSWindow *sheetParent API_AVAILABLE(macos(10.9));`
- `@property (nullable, readonly, copy) NSArray<__kindof NSWindow *> *childWindows;`
- `@property (nullable, weak) NSWindow *parentWindow;`
- `@property (weak, null_resettable) NSObject<NSAppearanceCustomization> *appearanceSource API_AVAILABLE(macos(10.14));`
- `@property (nullable, strong) NSColorSpace *colorSpace API_AVAILABLE(macos(10.6));`
- `@property (readonly) NSWindowOcclusionState occlusionState API_AVAILABLE(macos(10.9));`
- `@property NSTitlebarSeparatorStyle titlebarSeparatorStyle API_AVAILABLE(macos(11.0));`
- `@property (nullable, strong) NSViewController *contentViewController API_AVAILABLE(macos(10.10));`
- `@property (nullable, weak) NSView *initialFirstResponder;`
- `@property (readonly) NSSelectionDirection keyViewSelectionDirection;`
- `@property (nullable, retain) NSButtonCell *defaultButtonCell;`
- `@property BOOL autorecalculatesKeyViewLoop;`
- `@property (nullable, strong) NSToolbar *toolbar;`
- `@property BOOL showsToolbarButton API_DEPRECATED("This property has no effect", macos(10.0, API_TO_BE_DEPRECATED));`
- `@property (class) BOOL allowsAutomaticWindowTabbing API_AVAILABLE(macos(10.12));`
- `@property (class, readonly) NSWindowUserTabbingPreference userTabbingPreference API_AVAILABLE(macos(10.12));`
- `@property NSWindowTabbingMode tabbingMode API_AVAILABLE(macos(10.12));`
- `@property (copy) NSWindowTabbingIdentifier tabbingIdentifier API_AVAILABLE(macos(10.12));`
- `@property (readonly, copy, nullable) NSArray<NSWindow *> *tabbedWindows API_AVAILABLE(macos(10.12));`
- `@property (strong, readonly) NSWindowTab *tab API_AVAILABLE(macos(10.13));`
- `@property (readonly, weak) NSWindowTabGroup *tabGroup API_AVAILABLE(macos(10.13));`
- `@property (readonly) BOOL hasActiveWindowSharingSession API_AVAILABLE(macos(13.3));`
- `@property (readonly) NSUserInterfaceLayoutDirection windowTitlebarLayoutDirection API_AVAILABLE(macos(10.12));`

## class NSWindowController

```objc
@interface NSWindowController : NSResponder <NSSeguePerforming>
```
- Inherits from: `NSResponder`
- Adopts: `NSSeguePerforming`
- Declared in: `NSWindowController.h`

- `- (instancetype)initWithWindow:(nullable NSWindow *)window NS_DESIGNATED_INITIALIZER;`
- `- (nullable instancetype)initWithCoder:(NSCoder *)coder NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)initWithWindowNibName:(NSNibName)windowNibName;`
- `- (instancetype)initWithWindowNibName:(NSNibName)windowNibName owner:(id)owner;`
- `- (instancetype)initWithWindowNibPath:(NSString *)windowNibPath owner:(id)owner;`
- `- (void)setDocumentEdited:(BOOL)dirtyFlag;`
- `- (void)synchronizeWindowTitleWithDocumentName;`
- `- (NSString *)windowTitleForDocumentDisplayName:(NSString *)displayName;`
- `- (void)windowWillLoad;`
- `- (void)windowDidLoad;`
- `- (void)loadWindow;`
- `- (void)close;`
- `- (IBAction)showWindow:(nullable id)sender;`
- `@property(nullable, copy, readonly) NSNibName windowNibName;`
- `@property(nullable, copy, readonly) NSString *windowNibPath;`
- `@property(weak, readonly) id owner;`
- `@property(copy) NSWindowFrameAutosaveName windowFrameAutosaveName;`
- `@property BOOL shouldCascadeWindows;`
- `@property (nullable, copy) NSArray<id<NSPreviewRepresentableActivityItem>> *previewRepresentableActivityItems API_AVAILABLE(macos(13.2)) API_UNAVAILABLE(ios);`
- `@property (nullable, assign) id document;`
- `@property BOOL shouldCloseDocument;`
- `@property (nullable, strong) NSViewController *contentViewController API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) NSWindow *window;`
- `@property (getter=isWindowLoaded, readonly) BOOL windowLoaded;`

## class NSWindowTab

```objc
@interface NSWindowTab : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSWindowTab.h`

- `@property (copy, null_resettable) NSString *title;`
- `@property (copy, nullable) NSAttributedString *attributedTitle;`
- `@property (copy, null_resettable) NSString *toolTip;`
- `@property (strong, nullable) NSView *accessoryView;`

## class NSWindowTabGroup

```objc
@interface NSWindowTabGroup : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSWindowTabGroup.h`

- `- (void)addWindow:(NSWindow *)window;`
- `- (void)insertWindow:(NSWindow *)window atIndex:(NSInteger)index;`
- `- (void)removeWindow:(NSWindow *)window;`
- `@property (readonly, copy) NSWindowTabbingIdentifier identifier;`
- `@property (readonly, copy) NSArray<NSWindow *> *windows;`
- `@property (getter=isOverviewVisible) BOOL overviewVisible;`
- `@property (readonly, getter=isTabBarVisible) BOOL tabBarVisible;`
- `@property (weak) NSWindow *selectedWindow;`

## class NSWorkspace

```objc
@interface NSWorkspace : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSWorkspace.h`

- `- (BOOL)openURL:(NSURL *)url;`
- `- (void)openURL:(NSURL *)url configuration:(NSWorkspaceOpenConfiguration *)configuration completionHandler:(void (^ _Nullable)(NSRunningApplication *_Nullable app, NSError *_Nullable error))completionHandler API_AVAILABLE(macos(10.15));`
- `- (void)openURLs:(NSArray<NSURL *> *)urls withApplicationAtURL:(NSURL *)applicationURL configuration:(NSWorkspaceOpenConfiguration *)configuration completionHandler:(void (^ _Nullable)(NSRunningApplication *_Nullable app, NSError *_Nullable error))completionHandler API_AVAILABLE(macos(10.15));`
- `- (void)openApplicationAtURL:(NSURL *)applicationURL configuration:(NSWorkspaceOpenConfiguration *)configuration completionHandler:(void (^ _Nullable)(NSRunningApplication *_Nullable app, NSError *_Nullable error))completionHandler API_AVAILABLE(macos(10.15));`
- `- (BOOL)selectFile:(nullable NSString *)fullPath inFileViewerRootedAtPath:(NSString *)rootFullPath;`
- `- (void)activateFileViewerSelectingURLs:(NSArray<NSURL *> *)fileURLs API_AVAILABLE(macos(10.6));`
- `- (BOOL)showSearchResultsForQueryString:(NSString *)queryString API_AVAILABLE(macos(10.6));`
- `- (void)noteFileSystemChanged:(NSString *)path;`
- `- (BOOL)isFilePackageAtPath:(NSString *)fullPath;`
- `- (NSImage *)iconForFile:(NSString *)fullPath;`
- `- (nullable NSImage *)iconForFiles:(NSArray<NSString *> *)fullPaths;`
- `- (NSImage *)iconForContentType:(UTType *)contentType API_AVAILABLE(macos(11.0));`
- `- (BOOL)setIcon:(nullable NSImage *)image forFile:(NSString *)fullPath options:(NSWorkspaceIconCreationOptions)options;`
- `- (void)recycleURLs:(NSArray<NSURL *> *)URLs completionHandler:(void (^ _Nullable)(NSDictionary<NSURL *, NSURL *> * newURLs, NSError * _Nullable error))handler API_AVAILABLE(macos(10.6));`
- `- (void)duplicateURLs:(NSArray<NSURL *> *)URLs completionHandler:(void (^ _Nullable)(NSDictionary<NSURL *, NSURL *> * newURLs, NSError * _Nullable error))handler API_AVAILABLE(macos(10.6));`
- `- (BOOL)getFileSystemInfoForPath:(NSString *)fullPath isRemovable:(nullable BOOL *)removableFlag isWritable:(nullable BOOL *)writableFlag isUnmountable:(nullable BOOL *)unmountableFlag description:(NSString * _Nullable * _Nullable)description type:(NSString * _Nullable * _Nullable)fileSystemType;`
- `- (BOOL)unmountAndEjectDeviceAtPath:(NSString *)path;`
- `- (BOOL)unmountAndEjectDeviceAtURL:(NSURL *)url error:(NSError **)error API_AVAILABLE(macos(10.6));`
- `- (NSInteger)extendPowerOffBy:(NSInteger)requested;`
- `- (void)hideOtherApplications;`
- `- (nullable NSURL *)URLForApplicationWithBundleIdentifier:(NSString *)bundleIdentifier API_AVAILABLE(macos(10.6));`
- `- (NSArray<NSURL *> *)URLsForApplicationsWithBundleIdentifier:(NSString *)bundleIdentifier API_AVAILABLE(macos(12.0));`
- `- (nullable NSURL *)URLForApplicationToOpenURL:(NSURL *)url API_AVAILABLE(macos(10.6));`
- `- (NSArray<NSURL *> *)URLsForApplicationsToOpenURL:(NSURL *)url API_AVAILABLE(macos(12.0));`
- `- (void)setDefaultApplicationAtURL:(NSURL *)applicationURL toOpenContentTypeOfFileAtURL:(NSURL *)url completionHandler:(void (^_Nullable)(NSError *_Nullable error))completionHandler API_AVAILABLE(macos(12.0));`
- `- (void)setDefaultApplicationAtURL:(NSURL *)applicationURL toOpenURLsWithScheme:(NSString *)urlScheme completionHandler:(void (^_Nullable)(NSError *_Nullable error))completionHandler API_AVAILABLE(macos(12.0));`
- `- (void)setDefaultApplicationAtURL:(NSURL *)applicationURL toOpenFileAtURL:(NSURL *)url completionHandler:(void (^_Nullable)(NSError *_Nullable error))completionHandler API_AVAILABLE(macos(12.0));`
- `- (nullable NSURL *)URLForApplicationToOpenContentType:(UTType *)contentType API_AVAILABLE(macos(12.0));`
- `- (NSArray<NSURL *> *)URLsForApplicationsToOpenContentType:(UTType *)contentType API_AVAILABLE(macos(12.0));`
- `- (void)setDefaultApplicationAtURL:(NSURL *)applicationURL toOpenContentType:(UTType *)contentType completionHandler:(void (^_Nullable)(NSError *_Nullable error))completionHandler API_AVAILABLE(macos(12.0));`
- `@property (class, readonly, strong) NSWorkspace *sharedWorkspace;`
- `@property (readonly, strong) NSNotificationCenter *notificationCenter;`
- `@property (readonly, copy) NSArray<NSString *> *fileLabels API_AVAILABLE(macos(10.6));`
- `@property (readonly, copy) NSArray<NSColor *> *fileLabelColors API_AVAILABLE(macos(10.6));`
- `@property (nullable, readonly, strong) NSRunningApplication *frontmostApplication API_AVAILABLE(macos(10.7));`
- `@property (nullable, readonly, strong) NSRunningApplication *menuBarOwningApplication API_AVAILABLE(macos(10.7));`

## class NSWorkspaceAuthorization

```objc
@interface NSWorkspaceAuthorization : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSWorkspace.h`

## class NSWorkspaceOpenConfiguration

```objc
@interface NSWorkspaceOpenConfiguration : NSObject <NSCopying>
```
- Inherits from: `NSObject`
- Adopts: `NSCopying`
- Declared in: `NSWorkspace.h`

- `+ (instancetype)configuration;`
- `@property BOOL promptsUserIfNeeded;`
- `@property BOOL addsToRecentItems;`
- `@property BOOL activates;`
- `@property BOOL hides;`
- `@property BOOL hidesOthers;`
- `@property (getter=isForPrinting) BOOL forPrinting;`
- `@property BOOL createsNewApplicationInstance;`
- `@property BOOL allowsRunningApplicationSubstitution;`
- `@property (copy) NSArray<NSString *> *arguments;`
- `@property (copy) NSDictionary<NSString *, NSString *> *environment;`
- `@property (strong, nullable) NSAppleEventDescriptor *appleEvent;`
- `@property cpu_type_t architecture;`
- `@property BOOL requiresUniversalLinks;`

## class NSWritingToolsCoordinator

```objc
@interface NSWritingToolsCoordinator : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSWritingToolsCoordinator.h`

- `- (instancetype)initWithDelegate:(nullable id <NSWritingToolsCoordinatorDelegate>)delegate;`
- `- (void)stopWritingTools;`
- `- (void)updateRange:(NSRange)range withText:(NSAttributedString *)replacementText reason:(NSWritingToolsCoordinatorTextUpdateReason)reason forContextWithIdentifier:(NSUUID *)contextID NS_SWIFT_NAME(updateRange(_:with:reason:forContextWithIdentifier:));`
- `- (void)updateForReflowedTextInContextWithIdentifier:(NSUUID *)contextID NS_SWIFT_NAME(updateForReflowedTextInContextWithIdentifier(_:));`
- `@property (class, readonly) BOOL isWritingToolsAvailable;`
- `@property (weak, nullable, readonly) id <NSWritingToolsCoordinatorDelegate> delegate;`
- `@property (nullable, weak, readonly) __kindof NSView *view;`
- `@property (weak, nullable) NSView *effectContainerView;`
- `@property (weak, nullable) NSView *decorationContainerView;`
- `@property (readonly) NSWritingToolsCoordinatorState state;`
- `@property NSWritingToolsBehavior preferredBehavior;`
- `@property (readonly) NSWritingToolsBehavior behavior;`
- `@property NSWritingToolsResultOptions preferredResultOptions;`
- `@property (readonly) NSWritingToolsResultOptions resultOptions;`
- `@property BOOL includesTextListMarkers API_AVAILABLE(macos(26.0));`

## class NSWritingToolsCoordinatorAnimationParameters

```objc
@interface NSWritingToolsCoordinatorAnimationParameters : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSWritingToolsCoordinatorAnimationParameters.h`

- `- (instancetype)init NS_UNAVAILABLE;`
- `@property (readonly) CGFloat duration;`
- `@property (readonly) CGFloat delay;`
- `@property (nullable, copy) void(^progressHandler)(float progress);`
- `@property (nullable, copy) void(^completionHandler)(void);`

## class NSWritingToolsCoordinatorContext

```objc
@interface NSWritingToolsCoordinatorContext : NSObject
```
- Inherits from: `NSObject`
- Declared in: `NSWritingToolsCoordinatorContext.h`

- `- (instancetype)initWithAttributedString:(NSAttributedString *)attributedString range:(NSRange)range NS_DESIGNATED_INITIALIZER;`
- `- (instancetype)init NS_UNAVAILABLE;`
- `@property (copy, readonly) NSAttributedString *attributedString;`
- `@property (readonly) NSRange range;`
- `@property (strong, readonly) NSUUID *identifier;`
- `@property (readonly) NSRange resolvedRange;`

## protocol NSAccessibility

```objc
@protocol NSAccessibility <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSAccessibilityProtocols.h`

- `- (NSPoint)accessibilityLayoutPointForScreenPoint:(NSPoint)point API_AVAILABLE(macos(10.10));`
- `- (NSSize)accessibilityLayoutSizeForScreenSize:(NSSize)size API_AVAILABLE(macos(10.10));`
- `- (NSPoint)accessibilityScreenPointForLayoutPoint:(NSPoint)point API_AVAILABLE(macos(10.10));`
- `- (NSSize)accessibilityScreenSizeForLayoutSize:(NSSize)size API_AVAILABLE(macos(10.10));`
- `- (nullable id)accessibilityCellForColumn:(NSInteger)column row:(NSInteger)row API_AVAILABLE(macos(10.10));`
- `- (nullable NSAttributedString *)accessibilityAttributedStringForRange:(NSRange)range API_AVAILABLE(macos(10.10));`
- `- (NSRange)accessibilityRangeForLine:(NSInteger)line API_AVAILABLE(macos(10.10));`
- `- (nullable NSString *)accessibilityStringForRange:(NSRange)range API_AVAILABLE(macos(10.10));`
- `- (NSRange)accessibilityRangeForPosition:(NSPoint)point API_AVAILABLE(macos(10.10));`
- `- (NSRange)accessibilityRangeForIndex:(NSInteger)index API_AVAILABLE(macos(10.10));`
- `- (NSRect)accessibilityFrameForRange:(NSRange)range API_AVAILABLE(macos(10.10));`
- `- (nullable NSData *)accessibilityRTFForRange:(NSRange)range API_AVAILABLE(macos(10.10));`
- `- (NSRange)accessibilityStyleRangeForIndex:(NSInteger)index API_AVAILABLE(macos(10.10));`
- `- (NSInteger)accessibilityLineForIndex:(NSInteger)index API_AVAILABLE(macos(10.10));`
- `- (BOOL)accessibilityPerformCancel API_AVAILABLE(macos(10.10));`
- `- (BOOL)accessibilityPerformConfirm API_AVAILABLE(macos(10.10));`
- `- (BOOL)accessibilityPerformDecrement API_AVAILABLE(macos(10.10));`
- `- (BOOL)accessibilityPerformDelete API_AVAILABLE(macos(10.10));`
- `- (BOOL)accessibilityPerformIncrement API_AVAILABLE(macos(10.10));`
- `- (BOOL)accessibilityPerformPick API_AVAILABLE(macos(10.10));`
- `- (BOOL)accessibilityPerformPress API_AVAILABLE(macos(10.10));`
- `- (BOOL)accessibilityPerformRaise API_AVAILABLE(macos(10.10));`
- `- (BOOL)accessibilityPerformShowAlternateUI API_AVAILABLE(macos(10.10));`
- `- (BOOL)accessibilityPerformShowDefaultUI API_AVAILABLE(macos(10.10));`
- `- (BOOL)accessibilityPerformShowMenu API_AVAILABLE(macos(10.10));`
- `- (BOOL)isAccessibilitySelectorAllowed:(SEL)selector API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilityElement) BOOL accessibilityElement API_AVAILABLE(macos(10.10));`
- `@property NSRect accessibilityFrame API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilityFocused) BOOL accessibilityFocused API_AVAILABLE(macos(10.10));`
- `@property NSPoint accessibilityActivationPoint API_AVAILABLE(macos(10.10));`
- `@property (nullable, weak) id accessibilityTopLevelUIElement API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSURL *accessibilityURL API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityValue API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSString *accessibilityValueDescription API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityVisibleChildren API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSAccessibilitySubrole accessibilitySubrole API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSString *accessibilityTitle API_AVAILABLE(macos(10.10));`
- `@property (nullable, weak) id accessibilityTitleUIElement API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityNextContents API_AVAILABLE(macos(10.10));`
- `@property NSAccessibilityOrientation accessibilityOrientation API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityOverflowButton API_AVAILABLE(macos(10.10));`
- `@property (nullable, weak) id accessibilityParent API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSString *accessibilityPlaceholderValue API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityPreviousContents API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSAccessibilityRole accessibilityRole API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSString *accessibilityRoleDescription API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilitySearchButton API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilitySearchMenu API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilitySelected) BOOL accessibilitySelected API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilitySelectedChildren API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityServesAsTitleForUIElements API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityShownMenu API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityMinValue API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityMaxValue API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityLinkedUIElements API_AVAILABLE(macos(10.10));`
- `@property (nullable, weak) id accessibilityWindow API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSString *accessibilityIdentifier API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSString *accessibilityHelp API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSString *accessibilityFilename API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilityExpanded) BOOL accessibilityExpanded API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilityEdited) BOOL accessibilityEdited API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilityEnabled) BOOL accessibilityEnabled API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityChildren API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray <id<NSAccessibilityElement>> *accessibilityChildrenInNavigationOrder API_AVAILABLE(macos(10.13));`
- `@property (nullable, strong) id accessibilityClearButton API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityCancelButton API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilityProtectedContent) BOOL accessibilityProtectedContent API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityContents API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSString *accessibilityLabel API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilityAlternateUIVisible) BOOL accessibilityAlternateUIVisible API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilitySharedFocusElements API_AVAILABLE(macos(10.10));`
- `@property (getter=isAccessibilityRequired) BOOL accessibilityRequired API_AVAILABLE(macos(10.12));`
- `@property (copy) NSArray<NSAccessibilityCustomRotor *> *accessibilityCustomRotors API_AVAILABLE(macos(10.13));`
- `@property (nullable, copy) NSArray<NSString *> *accessibilityUserInputLabels API_AVAILABLE(macos(14.0));`
- `@property (nullable, copy) NSArray<NSAttributedString *> *accessibilityAttributedUserInputLabels API_AVAILABLE(macos(14.0));`
- `@property (nullable, strong) id accessibilityApplicationFocusedUIElement API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityMainWindow API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilityHidden) BOOL accessibilityHidden API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilityFrontmost) BOOL accessibilityFrontmost API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityFocusedWindow API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityWindows API_AVAILABLE(macos(10.10));`
- `@property (nullable, weak) id accessibilityExtrasMenuBar API_AVAILABLE(macos(10.10));`
- `@property (nullable, weak) id accessibilityMenuBar API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityColumnTitles API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilityOrderedByRow) BOOL accessibilityOrderedByRow API_AVAILABLE(macos(10.10));`
- `@property NSAccessibilityUnits accessibilityHorizontalUnits API_AVAILABLE(macos(10.10));`
- `@property NSAccessibilityUnits accessibilityVerticalUnits API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSString *accessibilityHorizontalUnitDescription API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSString *accessibilityVerticalUnitDescription API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityHandles API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityWarningValue API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityCriticalValue API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilityDisclosed) BOOL accessibilityDisclosed API_AVAILABLE(macos(10.10));`
- `@property (nullable, weak) id accessibilityDisclosedByRow API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityDisclosedRows API_AVAILABLE(macos(10.10));`
- `@property NSInteger accessibilityDisclosureLevel API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityMarkerUIElements API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityMarkerValues API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityMarkerGroupUIElement API_AVAILABLE(macos(10.10));`
- `@property NSAccessibilityUnits accessibilityUnits API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSString *accessibilityUnitDescription API_AVAILABLE(macos(10.10));`
- `@property NSAccessibilityRulerMarkerType accessibilityRulerMarkerType API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSString *accessibilityMarkerTypeDescription API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityHorizontalScrollBar API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityVerticalScrollBar API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray<NSNumber *> *accessibilityAllowedValues API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityLabelUIElements API_AVAILABLE(macos(10.10));`
- `@property float accessibilityLabelValue API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilitySplitters API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityDecrementButton API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityIncrementButton API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityTabs API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityHeader API_AVAILABLE(macos(10.10));`
- `@property NSInteger accessibilityColumnCount API_AVAILABLE(macos(10.10));`
- `@property NSInteger accessibilityRowCount API_AVAILABLE(macos(10.10));`
- `@property NSInteger accessibilityIndex API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityColumns API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityRows API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityVisibleRows API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilitySelectedRows API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityVisibleColumns API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilitySelectedColumns API_AVAILABLE(macos(10.10));`
- `@property NSAccessibilitySortDirection accessibilitySortDirection API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityRowHeaderUIElements API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilitySelectedCells API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityVisibleCells API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilityColumnHeaderUIElements API_AVAILABLE(macos(10.10));`
- `@property NSRange accessibilityRowIndexRange API_AVAILABLE(macos(10.10));`
- `@property NSRange accessibilityColumnIndexRange API_AVAILABLE(macos(10.10));`
- `@property NSInteger accessibilityInsertionPointLineNumber API_AVAILABLE(macos(10.10));`
- `@property NSRange accessibilitySharedCharacterRange API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray *accessibilitySharedTextUIElements API_AVAILABLE(macos(10.10));`
- `@property NSRange accessibilityVisibleCharacterRange API_AVAILABLE(macos(10.10));`
- `@property NSInteger accessibilityNumberOfCharacters API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSString *accessibilitySelectedText API_AVAILABLE(macos(10.10));`
- `@property NSRange accessibilitySelectedTextRange API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray<NSValue *> *accessibilitySelectedTextRanges API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityToolbarButton API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilityModal) BOOL accessibilityModal API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityProxy API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilityMain) BOOL accessibilityMain API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityFullScreenButton API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityGrowArea API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSString *accessibilityDocument API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityDefaultButton API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityCloseButton API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityZoomButton API_AVAILABLE(macos(10.10));`
- `@property (nullable, strong) id accessibilityMinimizeButton API_AVAILABLE(macos(10.10));`
- `@property (getter = isAccessibilityMinimized) BOOL accessibilityMinimized API_AVAILABLE(macos(10.10));`
- `@property (nullable, copy) NSArray<NSAccessibilityCustomAction *> *accessibilityCustomActions API_AVAILABLE(macos(10.13));`

## protocol NSAccessibilityButton

```objc
@protocol NSAccessibilityButton <NSAccessibilityElement>
```
- Inherits from: `NSAccessibilityElement`
- Declared in: `NSAccessibilityProtocols.h`

- `- (nullable NSString *)accessibilityLabel;`
- `- (BOOL)accessibilityPerformPress;`

## protocol NSAccessibilityCheckBox

```objc
@protocol NSAccessibilityCheckBox <NSAccessibilityButton>
```
- Inherits from: `NSAccessibilityButton`
- Declared in: `NSAccessibilityProtocols.h`

- `- (nullable NSNumber *)accessibilityValue;`

## protocol NSAccessibilityColor

```objc
@protocol NSAccessibilityColor
```
- Declared in: `NSAccessibilityColor.h`

- `@property(readonly) NSString *accessibilityName;`

## protocol NSAccessibilityContainsTransientUI

```objc
@protocol NSAccessibilityContainsTransientUI <NSAccessibilityElement>
```
- Inherits from: `NSAccessibilityElement`
- Declared in: `NSAccessibilityProtocols.h`

- `- (BOOL)accessibilityPerformShowAlternateUI;`
- `- (BOOL)accessibilityPerformShowDefaultUI;`
- `- (BOOL)isAccessibilityAlternateUIVisible;`

## protocol NSAccessibilityCustomRotorItemSearchDelegate

```objc
@protocol NSAccessibilityCustomRotorItemSearchDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSAccessibilityCustomRotor.h`

- `- (nullable NSAccessibilityCustomRotorItemResult *)rotor:(NSAccessibilityCustomRotor *)rotor resultForSearchParameters:(NSAccessibilityCustomRotorSearchParameters *)searchParameters;`

## protocol NSAccessibilityElement

```objc
@protocol NSAccessibilityElement <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSAccessibilityProtocols.h`

- `- (NSRect)accessibilityFrame;`
- `- (nullable id)accessibilityParent;`
- `- (BOOL)isAccessibilityFocused;`
- `- (NSString *)accessibilityIdentifier;`

## protocol NSAccessibilityElementLoading

```objc
@protocol NSAccessibilityElementLoading <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSAccessibilityProtocols.h`

- `- (nullable id<NSAccessibilityElement>)accessibilityElementWithToken:(NSAccessibilityLoadingToken)token;`
- `- (NSRange)accessibilityRangeInTargetElementWithToken:(NSAccessibilityLoadingToken)token;`

## protocol NSAccessibilityGroup

```objc
@protocol NSAccessibilityGroup <NSAccessibilityElement>
```
- Inherits from: `NSAccessibilityElement`
- Declared in: `NSAccessibilityProtocols.h`

## protocol NSAccessibilityImage

```objc
@protocol NSAccessibilityImage <NSAccessibilityElement>
```
- Inherits from: `NSAccessibilityElement`
- Declared in: `NSAccessibilityProtocols.h`

- `- (nullable NSString *)accessibilityLabel;`

## protocol NSAccessibilityLayoutArea

```objc
@protocol NSAccessibilityLayoutArea <NSAccessibilityGroup>
```
- Inherits from: `NSAccessibilityGroup`
- Declared in: `NSAccessibilityProtocols.h`

- `- (NSString *)accessibilityLabel;`
- `- (nullable NSArray *)accessibilityChildren;`
- `- (nullable NSArray *)accessibilitySelectedChildren;`
- `@property (readonly, strong) id accessibilityFocusedUIElement;`

## protocol NSAccessibilityLayoutItem

```objc
@protocol NSAccessibilityLayoutItem <NSAccessibilityGroup>
```
- Inherits from: `NSAccessibilityGroup`
- Declared in: `NSAccessibilityProtocols.h`

- `- (void)setAccessibilityFrame:(NSRect)frame;`

## protocol NSAccessibilityList

```objc
@protocol NSAccessibilityList <NSAccessibilityTable>
```
- Inherits from: `NSAccessibilityTable`
- Declared in: `NSAccessibilityProtocols.h`

## protocol NSAccessibilityNavigableStaticText

```objc
@protocol NSAccessibilityNavigableStaticText <NSAccessibilityStaticText>
```
- Inherits from: `NSAccessibilityStaticText`
- Declared in: `NSAccessibilityProtocols.h`

- `- (nullable NSString *)accessibilityStringForRange:(NSRange)range;`
- `- (NSInteger)accessibilityLineForIndex:(NSInteger)index;`
- `- (NSRange)accessibilityRangeForLine:(NSInteger)lineNumber;`
- `- (NSRect)accessibilityFrameForRange:(NSRange)range;`

## protocol NSAccessibilityOutline

```objc
@protocol NSAccessibilityOutline <NSAccessibilityTable>
```
- Inherits from: `NSAccessibilityTable`
- Declared in: `NSAccessibilityProtocols.h`

## protocol NSAccessibilityProgressIndicator

```objc
@protocol NSAccessibilityProgressIndicator <NSAccessibilityGroup>
```
- Inherits from: `NSAccessibilityGroup`
- Declared in: `NSAccessibilityProtocols.h`

- `- (nullable NSNumber *)accessibilityValue;`

## protocol NSAccessibilityRadioButton

```objc
@protocol NSAccessibilityRadioButton <NSAccessibilityButton>
```
- Inherits from: `NSAccessibilityButton`
- Declared in: `NSAccessibilityProtocols.h`

- `- (nullable NSNumber *)accessibilityValue;`

## protocol NSAccessibilityRow

```objc
@protocol NSAccessibilityRow <NSAccessibilityGroup>
```
- Inherits from: `NSAccessibilityGroup`
- Declared in: `NSAccessibilityProtocols.h`

- `- (NSInteger)accessibilityIndex;`
- `- (NSInteger)accessibilityDisclosureLevel;`

## protocol NSAccessibilitySlider

```objc
@protocol NSAccessibilitySlider <NSAccessibilityElement>
```
- Inherits from: `NSAccessibilityElement`
- Declared in: `NSAccessibilityProtocols.h`

- `- (nullable NSString *)accessibilityLabel;`
- `- (nullable id)accessibilityValue;`
- `- (BOOL)accessibilityPerformIncrement;`
- `- (BOOL)accessibilityPerformDecrement;`

## protocol NSAccessibilityStaticText

```objc
@protocol NSAccessibilityStaticText <NSAccessibilityElement>
```
- Inherits from: `NSAccessibilityElement`
- Declared in: `NSAccessibilityProtocols.h`

- `- (nullable NSString *)accessibilityValue;`
- `- (nullable NSAttributedString *)accessibilityAttributedStringForRange:(NSRange)range;`
- `- (NSRange)accessibilityVisibleCharacterRange;`

## protocol NSAccessibilityStepper

```objc
@protocol NSAccessibilityStepper <NSAccessibilityElement>
```
- Inherits from: `NSAccessibilityElement`
- Declared in: `NSAccessibilityProtocols.h`

- `- (nullable NSString *)accessibilityLabel;`
- `- (BOOL)accessibilityPerformIncrement;`
- `- (BOOL)accessibilityPerformDecrement;`
- `- (nullable id)accessibilityValue;`

## protocol NSAccessibilitySwitch

```objc
@protocol NSAccessibilitySwitch <NSAccessibilityButton>
```
- Inherits from: `NSAccessibilityButton`
- Declared in: `NSAccessibilityProtocols.h`

- `- (nullable NSString *)accessibilityValue;`
- `- (BOOL)accessibilityPerformIncrement;`
- `- (BOOL)accessibilityPerformDecrement;`

## protocol NSAccessibilityTable

```objc
@protocol NSAccessibilityTable <NSAccessibilityGroup>
```
- Inherits from: `NSAccessibilityGroup`
- Declared in: `NSAccessibilityProtocols.h`

- `- (nullable NSString *)accessibilityLabel;`
- `- (nullable NSArray<id<NSAccessibilityRow>> *)accessibilityRows;`
- `- (nullable NSArray<id<NSAccessibilityRow>> *)accessibilitySelectedRows;`
- `- (void)setAccessibilitySelectedRows:(NSArray<id<NSAccessibilityRow>> *)selectedRows;`
- `- (nullable NSArray<id<NSAccessibilityRow>> *)accessibilityVisibleRows;`
- `- (nullable NSArray *)accessibilityColumns;`
- `- (nullable NSArray *)accessibilityVisibleColumns;`
- `- (nullable NSArray *)accessibilitySelectedColumns;`
- `- (nullable NSString *)accessibilityHeaderGroup API_DEPRECATED_WITH_REPLACEMENT("accessibilityHeader", macos(10.9,10.14));`
- `- (nullable NSArray *)accessibilitySelectedCells;`
- `- (nullable NSArray *)accessibilityVisibleCells;`
- `- (nullable NSArray *)accessibilityRowHeaderUIElements;`
- `- (nullable NSArray *)accessibilityColumnHeaderUIElements;`

## protocol NSAlertDelegate

```objc
@protocol NSAlertDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSAlert.h`

- `- (BOOL)alertShowHelp:(NSAlert *)alert NS_SWIFT_UI_ACTOR;`

## protocol NSAlignmentFeedbackToken

```objc
@protocol NSAlignmentFeedbackToken <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSAlignmentFeedbackFilter.h`

## protocol NSAnimatablePropertyContainer

```objc
@protocol NSAnimatablePropertyContainer
```
- Declared in: `NSAnimation.h`

- `- (instancetype)animator API_AVAILABLE(macos(10.5));`
- `- (nullable id)animationForKey:(NSAnimatablePropertyKey)key API_AVAILABLE(macos(10.5));`
- `+ (nullable id)defaultAnimationForKey:(NSAnimatablePropertyKey)key API_AVAILABLE(macos(10.5));`
- `@property (readwrite, copy) NSDictionary<NSAnimatablePropertyKey, id> *animations API_AVAILABLE(macos(10.5));`

## protocol NSAnimationDelegate

```objc
@protocol NSAnimationDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSAnimation.h`

- `- (BOOL)animationShouldStart:(NSAnimation *)animation NS_SWIFT_NONISOLATED;`
- `- (void)animationDidStop:(NSAnimation *)animation NS_SWIFT_NONISOLATED;`
- `- (void)animationDidEnd:(NSAnimation *)animation NS_SWIFT_NONISOLATED;`
- `- (float)animation:(NSAnimation *)animation valueForProgress:(NSAnimationProgress)progress NS_SWIFT_NONISOLATED;`
- `- (void)animation:(NSAnimation *)animation didReachProgressMark:(NSAnimationProgress)progress NS_SWIFT_NONISOLATED;`

## protocol NSAppearanceCustomization

```objc
@protocol NSAppearanceCustomization <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSAppearance.h`

- `@property (nullable, strong) NSAppearance *appearance API_AVAILABLE(macos(10.9));`
- `@property (readonly, strong) NSAppearance *effectiveAppearance API_AVAILABLE(macos(10.9));`

## protocol NSApplicationDelegate

```objc
@protocol NSApplicationDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSApplication.h`

- `- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)sender NS_SWIFT_UI_ACTOR;`
- `- (void)application:(NSApplication *)application openURLs:(NSArray<NSURL *> *)urls NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.13));`
- `- (BOOL)application:(NSApplication *)sender openFile:(NSString *)filename NS_SWIFT_UI_ACTOR;`
- `- (void)application:(NSApplication *)sender openFiles:(NSArray<NSString *> *)filenames NS_SWIFT_UI_ACTOR;`
- `- (BOOL)application:(NSApplication *)sender openTempFile:(NSString *)filename NS_SWIFT_UI_ACTOR;`
- `- (BOOL)applicationShouldOpenUntitledFile:(NSApplication *)sender NS_SWIFT_UI_ACTOR;`
- `- (BOOL)applicationOpenUntitledFile:(NSApplication *)sender NS_SWIFT_UI_ACTOR;`
- `- (BOOL)application:(id)sender openFileWithoutUI:(NSString *)filename NS_SWIFT_UI_ACTOR;`
- `- (BOOL)application:(NSApplication *)sender printFile:(NSString *)filename NS_SWIFT_UI_ACTOR;`
- `- (NSApplicationPrintReply)application:(NSApplication *)application printFiles:(NSArray<NSString *> *)fileNames withSettings:(NSDictionary<NSPrintInfoAttributeKey, id> *)printSettings showPrintPanels:(BOOL)showPrintPanels NS_SWIFT_UI_ACTOR;`
- `- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender NS_SWIFT_UI_ACTOR;`
- `- (BOOL)applicationShouldHandleReopen:(NSApplication *)sender hasVisibleWindows:(BOOL)hasVisibleWindows NS_SWIFT_UI_ACTOR;`
- `- (nullable NSMenu *)applicationDockMenu:(NSApplication *)sender NS_SWIFT_UI_ACTOR;`
- `- (NSError *)application:(NSApplication *)application willPresentError:(NSError *)error NS_SWIFT_UI_ACTOR;`
- `- (void)application:(NSApplication *)application didRegisterForRemoteNotificationsWithDeviceToken:(NSData *)deviceToken NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)application:(NSApplication *)application didFailToRegisterForRemoteNotificationsWithError:(NSError *)error NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)application:(NSApplication *)application didReceiveRemoteNotification:(NSDictionary<NSString *, id> *)userInfo NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (BOOL)applicationSupportsSecureRestorableState:(NSApplication *)app NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(12.0));`
- `- (nullable id)application:(NSApplication *)application handlerForIntent:(INIntent *)intent NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(12.0));`
- `- (void)application:(NSApplication *)app willEncodeRestorableState:(NSCoder *)coder NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)application:(NSApplication *)app didDecodeRestorableState:(NSCoder *)coder NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (BOOL)application:(NSApplication *)application willContinueUserActivityWithType:(NSString *)userActivityType NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.10));`
- `- (BOOL)application:(NSApplication *)application continueUserActivity:(NSUserActivity *)userActivity restorationHandler:(void(^)(NSArray<id<NSUserActivityRestoring>> *restorableObjects))restorationHandler NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.10));`
- `- (void)application:(NSApplication *)application didFailToContinueUserActivityWithType:(NSString *)userActivityType error:(NSError *)error NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.10));`
- `- (void)application:(NSApplication *)application didUpdateUserActivity:(NSUserActivity *)userActivity NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.10));`
- `- (void)application:(NSApplication *)application userDidAcceptCloudKitShareWithMetadata:(CKShareMetadata *)metadata NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12));`
- `- (BOOL)application:(NSApplication *)sender delegateHandlesKey:(NSString *)key NS_SWIFT_UI_ACTOR;`
- `- (BOOL)applicationShouldAutomaticallyLocalizeKeyEquivalents:(NSApplication *)application NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(12.0));`
- `- (void)applicationWillFinishLaunching:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)applicationDidFinishLaunching:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)applicationWillHide:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)applicationDidHide:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)applicationWillUnhide:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)applicationDidUnhide:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)applicationWillBecomeActive:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)applicationDidBecomeActive:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)applicationWillResignActive:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)applicationDidResignActive:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)applicationWillUpdate:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)applicationDidUpdate:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)applicationWillTerminate:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)applicationDidChangeScreenParameters:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)applicationDidChangeOcclusionState:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.9));`
- `- (void)applicationProtectedDataWillBecomeUnavailable:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(12.0));`
- `- (void)applicationProtectedDataDidBecomeAvailable:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(12.0));`

## protocol NSBrowserDelegate

```objc
@protocol NSBrowserDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSBrowser.h`

- `- (NSInteger)browser:(NSBrowser *)sender numberOfRowsInColumn:(NSInteger)column NS_SWIFT_UI_ACTOR;`
- `- (void)browser:(NSBrowser *)sender createRowsForColumn:(NSInteger)column inMatrix:(NSMatrix *)matrix NS_SWIFT_UI_ACTOR;`
- `- (NSInteger)browser:(NSBrowser *)browser numberOfChildrenOfItem:(nullable id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (id)browser:(NSBrowser *)browser child:(NSInteger)index ofItem:(nullable id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (BOOL)browser:(NSBrowser *)browser isLeafItem:(nullable id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (nullable id)browser:(NSBrowser *)browser objectValueForItem:(nullable id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (CGFloat)browser:(NSBrowser *)browser heightOfRow:(NSInteger)row inColumn:(NSInteger)columnIndex NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (nullable id)rootItemForBrowser:(NSBrowser *)browser NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (void)browser:(NSBrowser *)browser setObjectValue:(nullable id)object forItem:(nullable id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (BOOL)browser:(NSBrowser *)browser shouldEditItem:(nullable id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (void)browser:(NSBrowser *)sender willDisplayCell:(id)cell atRow:(NSInteger)row column:(NSInteger)column NS_SWIFT_UI_ACTOR;`
- `- (nullable NSString *)browser:(NSBrowser *)sender titleOfColumn:(NSInteger)column NS_SWIFT_UI_ACTOR;`
- `- (BOOL)browser:(NSBrowser *)sender selectCellWithString:(NSString *)title inColumn:(NSInteger)column NS_SWIFT_UI_ACTOR;`
- `- (BOOL)browser:(NSBrowser *)sender selectRow:(NSInteger)row inColumn:(NSInteger)column NS_SWIFT_UI_ACTOR;`
- `- (BOOL)browser:(NSBrowser *)sender isColumnValid:(NSInteger)column NS_SWIFT_UI_ACTOR;`
- `- (void)browserWillScroll:(NSBrowser *)sender NS_SWIFT_UI_ACTOR;`
- `- (void)browserDidScroll:(NSBrowser *)sender NS_SWIFT_UI_ACTOR;`
- `- (CGFloat)browser:(NSBrowser *)browser shouldSizeColumn:(NSInteger)columnIndex forUserResize:(BOOL)forUserResize toWidth:(CGFloat)suggestedWidth NS_SWIFT_UI_ACTOR;`
- `- (CGFloat)browser:(NSBrowser *)browser sizeToFitWidthOfColumn:(NSInteger)columnIndex NS_SWIFT_UI_ACTOR;`
- `- (void)browserColumnConfigurationDidChange:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (BOOL)browser:(NSBrowser *)browser shouldShowCellExpansionForRow:(NSInteger)row column:(NSInteger)column NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)browser:(NSBrowser *)browser writeRowsWithIndexes:(NSIndexSet *)rowIndexes inColumn:(NSInteger)column toPasteboard:(NSPasteboard *)pasteboard NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (NSArray<NSString *> *)browser:(NSBrowser *)browser namesOfPromisedFilesDroppedAtDestination:(NSURL *)dropDestination forDraggedRowsWithIndexes:(NSIndexSet *)rowIndexes inColumn:(NSInteger)column API_DEPRECATED("Use NSFilePromiseReceiver objects instead", macos(10.5,10.13));`
- `- (BOOL)browser:(NSBrowser *)browser canDragRowsWithIndexes:(NSIndexSet *)rowIndexes inColumn:(NSInteger)column withEvent:(NSEvent *)event NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (nullable NSImage *)browser:(NSBrowser *)browser draggingImageForRowsWithIndexes:(NSIndexSet *)rowIndexes inColumn:(NSInteger)column withEvent:(NSEvent *)event offset:(NSPointPointer)dragImageOffset NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (NSDragOperation)browser:(NSBrowser *)browser validateDrop:(id <NSDraggingInfo>)info proposedRow:(NSInteger *)row column:(NSInteger *)column dropOperation:(NSBrowserDropOperation *)dropOperation NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)browser:(NSBrowser *)browser acceptDrop:(id <NSDraggingInfo>)info atRow:(NSInteger)row column:(NSInteger)column dropOperation:(NSBrowserDropOperation)dropOperation NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (nullable NSString *)browser:(NSBrowser *)browser typeSelectStringForRow:(NSInteger)row inColumn:(NSInteger)column NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)browser:(NSBrowser *)browser shouldTypeSelectForEvent:(NSEvent *)event withCurrentSearchString:(nullable NSString *)searchString NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (NSInteger)browser:(NSBrowser *)browser nextTypeSelectMatchFromRow:(NSInteger)startRow toRow:(NSInteger)endRow inColumn:(NSInteger)column forString:(nullable NSString *)searchString NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (nullable NSViewController *)browser:(NSBrowser *)browser previewViewControllerForLeafItem:(id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (nullable NSViewController *)browser:(NSBrowser *)browser headerViewControllerForItem:(nullable id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (void)browser:(NSBrowser *)browser didChangeLastColumn:(NSInteger)oldLastColumn toColumn:(NSInteger)column NS_SWIFT_UI_ACTOR;`
- `- (NSIndexSet *)browser:(NSBrowser *)browser selectionIndexesForProposedSelection:(NSIndexSet *)proposedSelectionIndexes inColumn:(NSInteger)column NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`

## protocol NSCandidateListTouchBarItemDelegate

```objc
@protocol NSCandidateListTouchBarItemDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSCandidateListTouchBarItem.h`

- `- (void)candidateListTouchBarItem:(NSCandidateListTouchBarItem *)anItem beginSelectingCandidateAtIndex:(NSInteger)index NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2)) API_UNAVAILABLE(macCatalyst);`
- `- (void)candidateListTouchBarItem:(NSCandidateListTouchBarItem *)anItem changeSelectionFromCandidateAtIndex:(NSInteger)previousIndex toIndex:(NSInteger)index NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2)) API_UNAVAILABLE(macCatalyst);`
- `- (void)candidateListTouchBarItem:(NSCandidateListTouchBarItem *)anItem endSelectingCandidateAtIndex:(NSInteger)index NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2)) API_UNAVAILABLE(macCatalyst);`
- `- (void)candidateListTouchBarItem:(NSCandidateListTouchBarItem *)anItem changedCandidateListVisibility:(BOOL)isVisible NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2)) API_UNAVAILABLE(macCatalyst);`

## protocol NSChangeSpelling

```objc
@protocol NSChangeSpelling
```
- Declared in: `NSSpellProtocol.h`

- `- (void)changeSpelling:(nullable id)sender;`

## protocol NSCloudSharingServiceDelegate

```objc
@protocol NSCloudSharingServiceDelegate <NSSharingServiceDelegate>
```
- Inherits from: `NSSharingServiceDelegate`
- Declared in: `NSSharingService.h`

- `- (void)sharingService:(NSSharingService *)sharingService didCompleteForItems:(NSArray *)items error:(nullable NSError *)error;`
- `- (NSCloudKitSharingServiceOptions)optionsForSharingService:(NSSharingService *)cloudKitSharingService shareProvider:(NSItemProvider *)provider;`
- `- (void)sharingService:(NSSharingService *)sharingService didSaveShare:(CKShare *)share;`
- `- (void)sharingService:(NSSharingService *)sharingService didStopSharing:(CKShare *)share;`

## protocol NSCloudSharingValidation

```objc
@protocol NSCloudSharingValidation <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSToolbarItem.h`

- `- (nullable CKShare *)cloudShareForUserInterfaceItem:(id <NSValidatedUserInterfaceItem>)item NS_SWIFT_UI_ACTOR;`

## protocol NSCollectionLayoutContainer

```objc
@protocol NSCollectionLayoutContainer <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `@property(readonly) NSSize contentSize;`
- `@property(readonly) NSSize effectiveContentSize;`
- `@property(readonly) NSDirectionalEdgeInsets contentInsets;`
- `@property(readonly) NSDirectionalEdgeInsets effectiveContentInsets;`

## protocol NSCollectionLayoutEnvironment

```objc
@protocol NSCollectionLayoutEnvironment <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `@property(readonly) id<NSCollectionLayoutContainer> container;`

## protocol NSCollectionLayoutVisibleItem

```objc
@protocol NSCollectionLayoutVisibleItem <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSCollectionViewCompositionalLayout.h`

- `@property CGFloat alpha;`
- `@property NSInteger zIndex;`
- `@property(getter=isHidden) BOOL hidden;`
- `@property NSPoint center;`
- `@property(readonly) NSString *name;`
- `@property(readonly) NSIndexPath *indexPath;`
- `@property(readonly) NSRect frame;`
- `@property(readonly) NSRect bounds;`
- `@property(readonly) NSCollectionElementCategory representedElementCategory;`
- `@property(readonly,nullable) NSString *representedElementKind;`

## protocol NSCollectionViewDataSource

```objc
@protocol NSCollectionViewDataSource <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSCollectionView.h`

- `- (NSInteger)collectionView:(NSCollectionView *)collectionView numberOfItemsInSection:(NSInteger)section NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (NSCollectionViewItem *)collectionView:(NSCollectionView *)collectionView itemForRepresentedObjectAtIndexPath:(NSIndexPath *)indexPath NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (NSInteger)numberOfSectionsInCollectionView:(NSCollectionView *)collectionView NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (NSView *)collectionView:(NSCollectionView *)collectionView viewForSupplementaryElementOfKind:(NSCollectionViewSupplementaryElementKind)kind atIndexPath:(NSIndexPath *)indexPath NS_SWIFT_UI_ACTOR;`

## protocol NSCollectionViewDelegate

```objc
@protocol NSCollectionViewDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSCollectionView.h`

- `- (BOOL)collectionView:(NSCollectionView *)collectionView canDragItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths withEvent:(NSEvent *)event NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (BOOL)collectionView:(NSCollectionView *)collectionView canDragItemsAtIndexes:(NSIndexSet *)indexes withEvent:(NSEvent *)event NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (BOOL)collectionView:(NSCollectionView *)collectionView writeItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths toPasteboard:(NSPasteboard *)pasteboard API_DEPRECATED("Use -collectionView:pasteboardWriterForItemAtIndexPath: instead", macos(10.11, 10.15));`
- `- (BOOL)collectionView:(NSCollectionView *)collectionView writeItemsAtIndexes:(NSIndexSet *)indexes toPasteboard:(NSPasteboard *)pasteboard API_DEPRECATED("Use -collectionView:pasteboardWriterForItemAtIndexPath: instead", macos(10.6, 10.15));`
- `- (NSArray<NSString *> *)collectionView:(NSCollectionView *)collectionView namesOfPromisedFilesDroppedAtDestination:(NSURL *)dropURL forDraggedItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths API_DEPRECATED("Use NSFilePromiseReceiver objects instead", macos(10.11,10.13));`
- `- (NSArray<NSString *> *)collectionView:(NSCollectionView *)collectionView namesOfPromisedFilesDroppedAtDestination:(NSURL *)dropURL forDraggedItemsAtIndexes:(NSIndexSet *)indexes API_DEPRECATED("Use NSFilePromiseReceiver objects instead", macos(10.6,10.13));`
- `- (NSImage *)collectionView:(NSCollectionView *)collectionView draggingImageForItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths withEvent:(NSEvent *)event offset:(NSPointPointer)dragImageOffset NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (NSImage *)collectionView:(NSCollectionView *)collectionView draggingImageForItemsAtIndexes:(NSIndexSet *)indexes withEvent:(NSEvent *)event offset:(NSPointPointer)dragImageOffset NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (NSDragOperation)collectionView:(NSCollectionView *)collectionView validateDrop:(id <NSDraggingInfo>)draggingInfo proposedIndexPath:(NSIndexPath * _Nonnull * _Nonnull)proposedDropIndexPath dropOperation:(NSCollectionViewDropOperation *)proposedDropOperation NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (NSDragOperation)collectionView:(NSCollectionView *)collectionView validateDrop:(id <NSDraggingInfo>)draggingInfo proposedIndex:(NSInteger *)proposedDropIndex dropOperation:(NSCollectionViewDropOperation *)proposedDropOperation NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (BOOL)collectionView:(NSCollectionView *)collectionView acceptDrop:(id <NSDraggingInfo>)draggingInfo indexPath:(NSIndexPath *)indexPath dropOperation:(NSCollectionViewDropOperation)dropOperation NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (BOOL)collectionView:(NSCollectionView *)collectionView acceptDrop:(id <NSDraggingInfo>)draggingInfo index:(NSInteger)index dropOperation:(NSCollectionViewDropOperation)dropOperation NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (nullable id <NSPasteboardWriting>)collectionView:(NSCollectionView *)collectionView pasteboardWriterForItemAtIndexPath:(NSIndexPath *)indexPath NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (nullable id <NSPasteboardWriting>)collectionView:(NSCollectionView *)collectionView pasteboardWriterForItemAtIndex:(NSUInteger)index NS_SWIFT_UI_ACTOR;`
- `- (void)collectionView:(NSCollectionView *)collectionView draggingSession:(NSDraggingSession *)session willBeginAtPoint:(NSPoint)screenPoint forItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)collectionView:(NSCollectionView *)collectionView draggingSession:(NSDraggingSession *)session willBeginAtPoint:(NSPoint)screenPoint forItemsAtIndexes:(NSIndexSet *)indexes NS_SWIFT_UI_ACTOR;`
- `- (void)collectionView:(NSCollectionView *)collectionView draggingSession:(NSDraggingSession *)session endedAtPoint:(NSPoint)screenPoint dragOperation:(NSDragOperation)operation NS_SWIFT_UI_ACTOR;`
- `- (void)collectionView:(NSCollectionView *)collectionView updateDraggingItemsForDrag:(id <NSDraggingInfo>)draggingInfo NS_SWIFT_UI_ACTOR;`
- `- (NSSet<NSIndexPath *> *)collectionView:(NSCollectionView *)collectionView shouldChangeItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths toHighlightState:(NSCollectionViewItemHighlightState)highlightState NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)collectionView:(NSCollectionView *)collectionView didChangeItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths toHighlightState:(NSCollectionViewItemHighlightState)highlightState NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (NSSet<NSIndexPath *> *)collectionView:(NSCollectionView *)collectionView shouldSelectItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (NSSet<NSIndexPath *> *)collectionView:(NSCollectionView *)collectionView shouldDeselectItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)collectionView:(NSCollectionView *)collectionView didSelectItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)collectionView:(NSCollectionView *)collectionView didDeselectItemsAtIndexPaths:(NSSet<NSIndexPath *> *)indexPaths NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)collectionView:(NSCollectionView *)collectionView willDisplayItem:(NSCollectionViewItem *)item forRepresentedObjectAtIndexPath:(NSIndexPath *)indexPath NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)collectionView:(NSCollectionView *)collectionView willDisplaySupplementaryView:(NSView *)view forElementKind:(NSCollectionViewSupplementaryElementKind)elementKind atIndexPath:(NSIndexPath *)indexPath NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)collectionView:(NSCollectionView *)collectionView didEndDisplayingItem:(NSCollectionViewItem *)item forRepresentedObjectAtIndexPath:(NSIndexPath *)indexPath NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)collectionView:(NSCollectionView *)collectionView didEndDisplayingSupplementaryView:(NSView *)view forElementOfKind:(NSCollectionViewSupplementaryElementKind)elementKind atIndexPath:(NSIndexPath *)indexPath NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (NSCollectionViewTransitionLayout *)collectionView:(NSCollectionView *)collectionView transitionLayoutForOldLayout:(NSCollectionViewLayout *)fromLayout newLayout:(NSCollectionViewLayout *)toLayout NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`

## protocol NSCollectionViewDelegateFlowLayout

```objc
@protocol NSCollectionViewDelegateFlowLayout <NSCollectionViewDelegate>
```
- Inherits from: `NSCollectionViewDelegate`
- Declared in: `NSCollectionViewFlowLayout.h`

- `- (NSSize)collectionView:(NSCollectionView *)collectionView layout:(NSCollectionViewLayout*)collectionViewLayout sizeForItemAtIndexPath:(NSIndexPath *)indexPath NS_SWIFT_UI_ACTOR;`
- `- (NSEdgeInsets)collectionView:(NSCollectionView *)collectionView layout:(NSCollectionViewLayout*)collectionViewLayout insetForSectionAtIndex:(NSInteger)section NS_SWIFT_UI_ACTOR;`
- `- (CGFloat)collectionView:(NSCollectionView *)collectionView layout:(NSCollectionViewLayout*)collectionViewLayout minimumLineSpacingForSectionAtIndex:(NSInteger)section NS_SWIFT_UI_ACTOR;`
- `- (CGFloat)collectionView:(NSCollectionView *)collectionView layout:(NSCollectionViewLayout*)collectionViewLayout minimumInteritemSpacingForSectionAtIndex:(NSInteger)section NS_SWIFT_UI_ACTOR;`
- `- (NSSize)collectionView:(NSCollectionView *)collectionView layout:(NSCollectionViewLayout*)collectionViewLayout referenceSizeForHeaderInSection:(NSInteger)section NS_SWIFT_UI_ACTOR;`
- `- (NSSize)collectionView:(NSCollectionView *)collectionView layout:(NSCollectionViewLayout*)collectionViewLayout referenceSizeForFooterInSection:(NSInteger)section NS_SWIFT_UI_ACTOR;`

## protocol NSCollectionViewElement

```objc
@protocol NSCollectionViewElement <NSObject, NSUserInterfaceItemIdentification>
```
- Inherits from: `NSObject, NSUserInterfaceItemIdentification`
- Declared in: `NSCollectionView.h`

- `- (void)prepareForReuse NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)applyLayoutAttributes:(NSCollectionViewLayoutAttributes *)layoutAttributes NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)willTransitionFromLayout:(NSCollectionViewLayout *)oldLayout toLayout:(NSCollectionViewLayout *)newLayout NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)didTransitionFromLayout:(NSCollectionViewLayout *)oldLayout toLayout:(NSCollectionViewLayout *)newLayout NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (NSCollectionViewLayoutAttributes *)preferredLayoutAttributesFittingAttributes:(NSCollectionViewLayoutAttributes *)layoutAttributes NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`

## protocol NSCollectionViewPrefetching

```objc
@protocol NSCollectionViewPrefetching <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSCollectionView.h`

- `- (void)collectionView:(NSCollectionView *)collectionView prefetchItemsAtIndexPaths:(NSArray<NSIndexPath *> *)indexPaths NS_SWIFT_UI_ACTOR;`
- `- (void)collectionView:(NSCollectionView *)collectionView cancelPrefetchingForItemsAtIndexPaths:(NSArray<NSIndexPath *> *)indexPaths NS_SWIFT_UI_ACTOR;`

## protocol NSCollectionViewSectionHeaderView

```objc
@protocol NSCollectionViewSectionHeaderView <NSCollectionViewElement>
```
- Inherits from: `NSCollectionViewElement`
- Declared in: `NSCollectionView.h`

- `@property (nullable, weak) IBOutlet NSButton *sectionCollapseButton NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12));`

## protocol NSColorChanging

```objc
@protocol NSColorChanging <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSColorPanel.h`

- `- (void)changeColor:(nullable NSColorPanel *)sender;`

## protocol NSColorPickingCustom

```objc
@protocol NSColorPickingCustom <NSColorPickingDefault>
```
- Inherits from: `NSColorPickingDefault`
- Declared in: `NSColorPicking.h`

- `- (BOOL)supportsMode:(NSColorPanelMode)mode NS_SWIFT_UI_ACTOR;`
- `- (NSColorPanelMode)currentMode NS_SWIFT_UI_ACTOR;`
- `- (NSView *)provideNewView:(BOOL)initialRequest NS_SWIFT_UI_ACTOR;`
- `- (void)setColor:(NSColor *)newColor NS_SWIFT_UI_ACTOR;`

## protocol NSColorPickingDefault

```objc
@protocol NSColorPickingDefault
```
- Declared in: `NSColorPicking.h`

- `- (nullable instancetype)initWithPickerMask:(NSUInteger)mask colorPanel:(NSColorPanel *)owningColorPanel NS_SWIFT_UI_ACTOR;`
- `- (NSImage *)provideNewButtonImage NS_SWIFT_UI_ACTOR;`
- `- (void)insertNewButtonImage:(NSImage *)newButtonImage in:(NSButtonCell *)buttonCell NS_SWIFT_UI_ACTOR;`
- `- (void)viewSizeChanged:(nullable id)sender NS_SWIFT_UI_ACTOR;`
- `- (void)alphaControlAddedOrRemoved:(nullable id)sender NS_SWIFT_UI_ACTOR;`
- `- (void)attachColorList:(NSColorList *)colorList NS_SWIFT_UI_ACTOR;`
- `- (void)detachColorList:(NSColorList *)colorList NS_SWIFT_UI_ACTOR;`
- `- (void)setMode:(NSColorPanelMode)mode NS_SWIFT_UI_ACTOR;`
- `- (NSString *)buttonToolTip NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (NSSize)minContentSize NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`

## protocol NSComboBoxCellDataSource

```objc
@protocol NSComboBoxCellDataSource <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSComboBoxCell.h`

- `- (NSInteger)numberOfItemsInComboBoxCell:(NSComboBoxCell *)comboBoxCell;`
- `- (id)comboBoxCell:(NSComboBoxCell *)comboBoxCell objectValueForItemAtIndex:(NSInteger)index;`
- `- (NSUInteger)comboBoxCell:(NSComboBoxCell *)comboBoxCell indexOfItemWithStringValue:(NSString *)string;`
- `- (nullable NSString *)comboBoxCell:(NSComboBoxCell *)comboBoxCell completedString:(NSString *)uncompletedString;`

## protocol NSComboBoxDataSource

```objc
@protocol NSComboBoxDataSource <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSComboBox.h`

- `- (NSInteger)numberOfItemsInComboBox:(NSComboBox *)comboBox NS_SWIFT_UI_ACTOR;`
- `- (nullable id)comboBox:(NSComboBox *)comboBox objectValueForItemAtIndex:(NSInteger)index NS_SWIFT_UI_ACTOR;`
- `- (NSUInteger)comboBox:(NSComboBox *)comboBox indexOfItemWithStringValue:(NSString *)string NS_SWIFT_UI_ACTOR;`
- `- (nullable NSString *)comboBox:(NSComboBox *)comboBox completedString:(NSString *)string NS_SWIFT_UI_ACTOR;`

## protocol NSComboBoxDelegate

```objc
@protocol NSComboBoxDelegate <NSTextFieldDelegate>
```
- Inherits from: `NSTextFieldDelegate`
- Declared in: `NSComboBox.h`

- `- (void)comboBoxWillPopUp:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)comboBoxWillDismiss:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)comboBoxSelectionDidChange:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)comboBoxSelectionIsChanging:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`

## protocol NSControlTextEditingDelegate

```objc
@protocol NSControlTextEditingDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSControl.h`

- `- (void)controlTextDidBeginEditing:(NSNotification *)obj NS_SWIFT_UI_ACTOR;`
- `- (void)controlTextDidEndEditing:(NSNotification *)obj NS_SWIFT_UI_ACTOR;`
- `- (void)controlTextDidChange:(NSNotification *)obj NS_SWIFT_UI_ACTOR;`
- `- (BOOL)control:(NSControl *)control textShouldBeginEditing:(NSText *)fieldEditor NS_SWIFT_UI_ACTOR;`
- `- (BOOL)control:(NSControl *)control textShouldEndEditing:(NSText *)fieldEditor NS_SWIFT_UI_ACTOR;`
- `- (BOOL)control:(NSControl *)control didFailToFormatString:(NSString *)string errorDescription:(nullable NSString *)error NS_SWIFT_UI_ACTOR;`
- `- (void)control:(NSControl *)control didFailToValidatePartialString:(NSString *)string errorDescription:(nullable NSString *)error NS_SWIFT_UI_ACTOR;`
- `- (BOOL)control:(NSControl *)control isValidObject:(nullable id)obj NS_SWIFT_UI_ACTOR;`
- `- (BOOL)control:(NSControl *)control textView:(NSTextView *)textView doCommandBySelector:(SEL)commandSelector NS_SWIFT_UI_ACTOR;`
- `- (NSArray<NSString *> *)control:(NSControl *)control textView:(NSTextView *)textView completions:(NSArray<NSString *> *)words forPartialWordRange:(NSRange)charRange indexOfSelectedItem:(NSInteger *)index NS_SWIFT_UI_ACTOR;`

## protocol NSDatePickerCellDelegate

```objc
@protocol NSDatePickerCellDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSDatePickerCell.h`

- `- (void)datePickerCell:(NSDatePickerCell *)datePickerCell validateProposedDateValue:(NSDate * _Nonnull *_Nonnull)proposedDateValue timeInterval:(nullable NSTimeInterval *)proposedTimeInterval NS_SWIFT_UI_ACTOR;`

## protocol NSDockTilePlugIn

```objc
@protocol NSDockTilePlugIn <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSDockTile.h`

- `- (void)setDockTile:(nullable NSDockTile*)dockTile;`
- `- (nullable NSMenu*)dockMenu;`

## protocol NSDraggingDestination

```objc
@protocol NSDraggingDestination <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSDragging.h`

- `- (NSDragOperation)draggingEntered:(id <NSDraggingInfo>)sender NS_SWIFT_UI_ACTOR;`
- `- (NSDragOperation)draggingUpdated:(id <NSDraggingInfo>)sender NS_SWIFT_UI_ACTOR;`
- `- (void)draggingExited:(nullable id <NSDraggingInfo>)sender NS_SWIFT_UI_ACTOR;`
- `- (BOOL)prepareForDragOperation:(id <NSDraggingInfo>)sender NS_SWIFT_UI_ACTOR;`
- `- (BOOL)performDragOperation:(id <NSDraggingInfo>)sender NS_SWIFT_UI_ACTOR;`
- `- (void)concludeDragOperation:(nullable id <NSDraggingInfo>)sender NS_SWIFT_UI_ACTOR;`
- `- (void)draggingEnded:(id<NSDraggingInfo>)sender NS_SWIFT_UI_ACTOR;`
- `- (BOOL)wantsPeriodicDraggingUpdates NS_SWIFT_UI_ACTOR;`
- `- (void)updateDraggingItemsForDrag:(nullable id <NSDraggingInfo>)sender NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`

## protocol NSDraggingInfo

```objc
@protocol NSDraggingInfo <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSDragging.h`

- `- (void)slideDraggedImageTo:(NSPoint)screenPoint NS_SWIFT_UI_ACTOR;`
- `- (nullable NSArray<NSString *> *)namesOfPromisedFilesDroppedAtDestination:(NSURL *)dropDestination API_DEPRECATED("Use NSFilePromiseReceiver objects instead", macos(10.0,10.13));`
- `- (void)enumerateDraggingItemsWithOptions:(NSDraggingItemEnumerationOptions)enumOpts forView:(nullable NSView *)view classes:(NSArray<Class> *)classArray searchOptions:(NSDictionary<NSPasteboardReadingOptionKey, id> *)searchOptions usingBlock:(void (^)(NSDraggingItem *draggingItem, NSInteger idx, BOOL *stop))block NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)resetSpringLoading NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `@property (nullable, readonly) NSWindow *draggingDestinationWindow NS_SWIFT_UI_ACTOR;`
- `@property (readonly) NSDragOperation draggingSourceOperationMask NS_SWIFT_UI_ACTOR;`
- `@property (readonly) NSPoint draggingLocation NS_SWIFT_UI_ACTOR;`
- `@property (readonly) NSPoint draggedImageLocation NS_SWIFT_UI_ACTOR;`
- `@property (nullable, readonly) NSImage *draggedImage API_DEPRECATED("Use NSDraggingItem objects instead", macos(10.0, 11.0));`
- `@property (readonly) NSPasteboard *draggingPasteboard NS_SWIFT_UI_ACTOR;`
- `@property (nullable, readonly) id draggingSource NS_SWIFT_UI_ACTOR;`
- `@property (readonly) NSInteger draggingSequenceNumber NS_SWIFT_UI_ACTOR;`
- `@property NSDraggingFormation draggingFormation NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `@property BOOL animatesToDestination NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `@property NSInteger numberOfValidItemsForDrop NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `@property (readonly) NSSpringLoadingHighlight springLoadingHighlight NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`

## protocol NSDraggingSource

```objc
@protocol NSDraggingSource <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSDragging.h`

- `- (NSDragOperation)draggingSession:(NSDraggingSession *)session sourceOperationMaskForDraggingContext:(NSDraggingContext)context NS_SWIFT_UI_ACTOR;`
- `- (void)draggingSession:(NSDraggingSession *)session willBeginAtPoint:(NSPoint)screenPoint NS_SWIFT_UI_ACTOR;`
- `- (void)draggingSession:(NSDraggingSession *)session movedToPoint:(NSPoint)screenPoint NS_SWIFT_UI_ACTOR;`
- `- (void)draggingSession:(NSDraggingSession *)session endedAtPoint:(NSPoint)screenPoint operation:(NSDragOperation)operation NS_SWIFT_UI_ACTOR;`
- `- (BOOL)ignoreModifierKeysForDraggingSession:(NSDraggingSession *)session NS_SWIFT_UI_ACTOR;`

## protocol NSDrawerDelegate

```objc
@protocol NSDrawerDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSDrawer.h`

- `- (BOOL)drawerShouldOpen:(NSDrawer *)sender API_DEPRECATED("Drawers are deprecated;`
- `- (BOOL)drawerShouldClose:(NSDrawer *)sender API_DEPRECATED("Drawers are deprecated;`
- `- (NSSize)drawerWillResizeContents:(NSDrawer *)sender toSize:(NSSize)contentSize API_DEPRECATED("Drawers are deprecated;`
- `- (void)drawerWillOpen:(NSNotification *)notification API_DEPRECATED("Drawers are deprecated;`
- `- (void)drawerDidOpen:(NSNotification *)notification API_DEPRECATED("Drawers are deprecated;`
- `- (void)drawerWillClose:(NSNotification *)notification API_DEPRECATED("Drawers are deprecated;`
- `- (void)drawerDidClose:(NSNotification *)notification API_DEPRECATED("Drawers are deprecated;`

## protocol NSEditor

```objc
@protocol NSEditor <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSKeyValueBinding.h`

- `- (void)discardEditing NS_SWIFT_UI_ACTOR;`
- `- (BOOL)commitEditing NS_SWIFT_UI_ACTOR;`
- `- (void)commitEditingWithDelegate:(nullable id)delegate didCommitSelector:(nullable SEL)didCommitSelector contextInfo:(nullable void *)contextInfo NS_SWIFT_UI_ACTOR;`
- `- (BOOL)commitEditingAndReturnError:(NSError **)error NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`

## protocol NSEditorRegistration

```objc
@protocol NSEditorRegistration <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSKeyValueBinding.h`

- `- (void)objectDidBeginEditing:(id<NSEditor>)editor NS_SWIFT_UI_ACTOR;`
- `- (void)objectDidEndEditing:(id<NSEditor>)editor NS_SWIFT_UI_ACTOR;`

## protocol NSFilePromiseProviderDelegate

```objc
@protocol NSFilePromiseProviderDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSFilePromiseProvider.h`

- `- (NSString *)filePromiseProvider:(NSFilePromiseProvider*)filePromiseProvider fileNameForType:(NSString *)fileType NS_SWIFT_UI_ACTOR;`
- `- (void)filePromiseProvider:(NSFilePromiseProvider*)filePromiseProvider writePromiseToURL:(NSURL *)url completionHandler:(void (^)(NSError * _Nullable errorOrNil))completionHandler NS_SWIFT_NONISOLATED;`
- `- (NSOperationQueue *)operationQueueForFilePromiseProvider:(NSFilePromiseProvider*)filePromiseProvider NS_SWIFT_UI_ACTOR;`

## protocol NSFontChanging

```objc
@protocol NSFontChanging <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSFontPanel.h`

- `- (void)changeFont:(nullable NSFontManager *)sender NS_SWIFT_UI_ACTOR;`
- `- (NSFontPanelModeMask)validModesForFontPanel:(NSFontPanel *)fontPanel NS_SWIFT_UI_ACTOR;`

## protocol NSGestureRecognizerDelegate

```objc
@protocol NSGestureRecognizerDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSGestureRecognizer.h`

- `- (BOOL)gestureRecognizer:(NSGestureRecognizer *)gestureRecognizer shouldAttemptToRecognizeWithEvent:(NSEvent *)event NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (BOOL)gestureRecognizerShouldBegin:(NSGestureRecognizer *)gestureRecognizer NS_SWIFT_UI_ACTOR;`
- `- (BOOL)gestureRecognizer:(NSGestureRecognizer *)gestureRecognizer shouldRecognizeSimultaneouslyWithGestureRecognizer:(NSGestureRecognizer *)otherGestureRecognizer NS_SWIFT_UI_ACTOR;`
- `- (BOOL)gestureRecognizer:(NSGestureRecognizer *)gestureRecognizer shouldRequireFailureOfGestureRecognizer:(NSGestureRecognizer *)otherGestureRecognizer NS_SWIFT_UI_ACTOR;`
- `- (BOOL)gestureRecognizer:(NSGestureRecognizer *)gestureRecognizer shouldBeRequiredToFailByGestureRecognizer:(NSGestureRecognizer *)otherGestureRecognizer NS_SWIFT_UI_ACTOR;`
- `- (BOOL)gestureRecognizer:(NSGestureRecognizer *)gestureRecognizer shouldReceiveTouch:(NSTouch *)touch NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`

## protocol NSGlyphStorage

```objc
@protocol NSGlyphStorage
```
- Declared in: `NSGlyphGenerator.h`

- `- (void)insertGlyphs:(const NSGlyph *)glyphs length:(NSUInteger)length forStartingGlyphAtIndex:(NSUInteger)glyphIndex characterIndex:(NSUInteger)charIndex;`
- `- (void)setIntAttribute:(NSInteger)attributeTag value:(NSInteger)val forGlyphAtIndex:(NSUInteger)glyphIndex;`
- `- (NSAttributedString *)attributedString;`
- `- (NSUInteger)layoutOptions;`

## protocol NSHapticFeedbackPerformer

```objc
@protocol NSHapticFeedbackPerformer <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSHapticFeedback.h`

- `- (void)performFeedbackPattern:(NSHapticFeedbackPattern)pattern performanceTime:(NSHapticFeedbackPerformanceTime)performanceTime;`

## protocol NSIgnoreMisspelledWords

```objc
@protocol NSIgnoreMisspelledWords
```
- Declared in: `NSSpellProtocol.h`

- `- (void)ignoreSpelling:(nullable id)sender;`

## protocol NSImageDelegate

```objc
@protocol NSImageDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSImage.h`

- `- (nullable NSImage *)imageDidNotDraw:(NSImage *)sender inRect:(NSRect)rect NS_SWIFT_NONISOLATED;`
- `- (void)image:(NSImage *)image willLoadRepresentation:(NSImageRep *)rep API_DEPRECATED("This method is no longer called on 10.4 or later.", macos(10.0, 10.4));`
- `- (void)image:(NSImage *)image didLoadRepresentationHeader:(NSImageRep *)rep API_DEPRECATED("This method is no longer called on 10.4 or later.", macos(10.0, 10.4));`
- `- (void)image:(NSImage *)image didLoadPartOfRepresentation:(NSImageRep *)rep withValidRows:(NSInteger)rows API_DEPRECATED("This method is no longer called on 10.4 or later.", macos(10.0, 10.4));`
- `- (void)image:(NSImage *)image didLoadRepresentation:(NSImageRep *)rep withStatus:(NSImageLoadStatus)status API_DEPRECATED("This method is no longer called on 10.4 or later.", macos(10.0, 10.4));`

## protocol NSInputServerMouseTracker

```objc
@protocol NSInputServerMouseTracker
```
- Declared in: `NSInputServer.h`

- `- (BOOL) mouseDownOnCharacterIndex:(NSUInteger)index atCoordinate:(NSPoint)point withModifier:(NSUInteger)flags client:(null_unspecified id)sender API_DEPRECATED("", macos(10.0,10.6));`
- `- (BOOL) mouseDraggedOnCharacterIndex:(NSUInteger)index atCoordinate:(NSPoint)point withModifier:(NSUInteger)flags client:(null_unspecified id)sender API_DEPRECATED("", macos(10.0,10.6));`
- `- (void) mouseUpOnCharacterIndex:(NSUInteger)index atCoordinate:(NSPoint)point withModifier:(NSUInteger)flags client:(null_unspecified id)sender API_DEPRECATED("", macos(10.0,10.6));`

## protocol NSInputServiceProvider

```objc
@protocol NSInputServiceProvider
```
- Declared in: `NSInputServer.h`

- `- (void) insertText:(null_unspecified id)string client:(null_unspecified id)sender API_DEPRECATED("", macos(10.0,10.6));`
- `- (void) doCommandBySelector:(null_unspecified SEL)selector client:(null_unspecified id)sender API_DEPRECATED("", macos(10.0,10.6));`
- `- (void) markedTextAbandoned:(nullable id)sender API_DEPRECATED("", macos(10.0,10.6));`
- `- (void) markedTextSelectionChanged:(NSRange)newSel client:(null_unspecified id)sender API_DEPRECATED("", macos(10.0,10.6));`
- `- (void) terminate:(nullable id)sender API_DEPRECATED("", macos(10.0,10.6));`
- `- (BOOL) canBeDisabled API_DEPRECATED("", macos(10.0,10.6));`
- `- (BOOL) wantsToInterpretAllKeystrokes API_DEPRECATED("", macos(10.0,10.6));`
- `- (BOOL) wantsToHandleMouseEvents API_DEPRECATED("", macos(10.0,10.6));`
- `- (BOOL) wantsToDelayTextChangeNotifications API_DEPRECATED("", macos(10.0,10.6));`
- `- (void) inputClientBecomeActive:(nullable id)sender API_DEPRECATED("", macos(10.0,10.6));`
- `- (void) inputClientResignActive:(nullable id)sender API_DEPRECATED("", macos(10.0,10.6));`
- `- (void) inputClientEnabled:(nullable id)sender API_DEPRECATED("", macos(10.0,10.6));`
- `- (void) inputClientDisabled:(nullable id)sender API_DEPRECATED("", macos(10.0,10.6));`
- `- (void) activeConversationWillChange:(null_unspecified id)sender fromOldConversation:(NSInteger)oldConversation API_DEPRECATED("", macos(10.0,10.6));`
- `- (void) activeConversationChanged:(null_unspecified id)sender toNewConversation:(NSInteger)newConversation API_DEPRECATED("", macos(10.0,10.6));`

## protocol NSLayoutManagerDelegate

```objc
@protocol NSLayoutManagerDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSLayoutManager.h`

- `- (NSUInteger)layoutManager:(NSLayoutManager *)layoutManager shouldGenerateGlyphs:(const CGGlyph *)glyphs properties:(const NSGlyphProperty *)props characterIndexes:(const NSUInteger *)charIndexes font:(NSFont *)aFont forGlyphRange:(NSRange)glyphRange API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (CGFloat)layoutManager:(NSLayoutManager *)layoutManager lineSpacingAfterGlyphAtIndex:(NSUInteger)glyphIndex withProposedLineFragmentRect:(NSRect)rect API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (CGFloat)layoutManager:(NSLayoutManager *)layoutManager paragraphSpacingBeforeGlyphAtIndex:(NSUInteger)glyphIndex withProposedLineFragmentRect:(NSRect)rect API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (CGFloat)layoutManager:(NSLayoutManager *)layoutManager paragraphSpacingAfterGlyphAtIndex:(NSUInteger)glyphIndex withProposedLineFragmentRect:(NSRect)rect API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (NSControlCharacterAction)layoutManager:(NSLayoutManager *)layoutManager shouldUseAction:(NSControlCharacterAction)action forControlCharacterAtIndex:(NSUInteger)charIndex API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (BOOL)layoutManager:(NSLayoutManager *)layoutManager shouldBreakLineByWordBeforeCharacterAtIndex:(NSUInteger)charIndex API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (BOOL)layoutManager:(NSLayoutManager *)layoutManager shouldBreakLineByHyphenatingBeforeCharacterAtIndex:(NSUInteger)charIndex API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (NSRect)layoutManager:(NSLayoutManager *)layoutManager boundingBoxForControlGlyphAtIndex:(NSUInteger)glyphIndex forTextContainer:(NSTextContainer *)textContainer proposedLineFragment:(NSRect)proposedRect glyphPosition:(NSPoint)glyphPosition characterIndex:(NSUInteger)charIndex API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (BOOL)layoutManager:(NSLayoutManager *)layoutManager shouldSetLineFragmentRect:(inout NSRect *)lineFragmentRect lineFragmentUsedRect:(inout NSRect *)lineFragmentUsedRect baselineOffset:(inout CGFloat *)baselineOffset inTextContainer:(NSTextContainer *)textContainer forGlyphRange:(NSRange)glyphRange API_AVAILABLE(macos(10.11), ios(9.0), tvos(9.0));`
- `- (void)layoutManagerDidInvalidateLayout:(NSLayoutManager *)sender API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0));`
- `- (void)layoutManager:(NSLayoutManager *)layoutManager didCompleteLayoutForTextContainer:(nullable NSTextContainer *)textContainer atEnd:(BOOL)layoutFinishedFlag API_AVAILABLE(macos(10.0), ios(7.0), tvos(9.0));`
- `- (void)layoutManager:(NSLayoutManager *)layoutManager textContainer:(NSTextContainer *)textContainer didChangeGeometryFromSize:(NSSize)oldSize API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (nullable NSDictionary<NSAttributedStringKey, id> *)layoutManager:(NSLayoutManager *)layoutManager shouldUseTemporaryAttributes:(NSDictionary<NSAttributedStringKey, id> *)attrs forDrawingToScreen:(BOOL)toScreen atCharacterIndex:(NSUInteger)charIndex effectiveRange:(nullable NSRangePointer)effectiveCharRange API_AVAILABLE(macos(10.5));`

## protocol NSMenuDelegate

```objc
@protocol NSMenuDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSMenu.h`

- `- (void)menuNeedsUpdate:(NSMenu*)menu NS_SWIFT_UI_ACTOR;`
- `- (NSInteger)numberOfItemsInMenu:(NSMenu*)menu NS_SWIFT_UI_ACTOR;`
- `- (BOOL)menu:(NSMenu*)menu updateItem:(NSMenuItem*)item atIndex:(NSInteger)index shouldCancel:(BOOL)shouldCancel NS_SWIFT_UI_ACTOR;`
- `- (BOOL)menuHasKeyEquivalent:(NSMenu*)menu forEvent:(NSEvent*)event target:(_Nullable id* _Nonnull)target action:(_Nullable SEL* _Nonnull)action NS_SWIFT_UI_ACTOR;`
- `- (void)menuWillOpen:(NSMenu *)menu API_AVAILABLE(macos(10.5)) NS_SWIFT_UI_ACTOR;`
- `- (void)menuDidClose:(NSMenu *)menu API_AVAILABLE(macos(10.5)) NS_SWIFT_UI_ACTOR;`
- `- (void)menu:(NSMenu *)menu willHighlightItem:(nullable NSMenuItem *)item API_AVAILABLE(macos(10.5)) NS_SWIFT_UI_ACTOR;`
- `- (NSRect)confinementRectForMenu:(NSMenu *)menu onScreen:(nullable NSScreen *)screen API_AVAILABLE(macos(10.6)) NS_SWIFT_UI_ACTOR;`

## protocol NSMenuItemValidation

```objc
@protocol NSMenuItemValidation <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSMenu.h`

- `- (BOOL)validateMenuItem:(NSMenuItem *)menuItem NS_SWIFT_UI_ACTOR;`

## protocol NSOpenSavePanelDelegate

```objc
@protocol NSOpenSavePanelDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSSavePanel.h`

- `- (BOOL)panel:(id)sender shouldEnableURL:(NSURL *)url NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (BOOL)panel:(id)sender validateURL:(NSURL *)url error:(NSError **)outError NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (void)panel:(id)sender didChangeToDirectoryURL:(nullable NSURL *)url NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (nullable NSString *)panel:(id)sender userEnteredFilename:(NSString *)filename confirmed:(BOOL)okFlag NS_SWIFT_UI_ACTOR;`
- `- (void)panel:(id)sender willExpand:(BOOL)expanding NS_SWIFT_UI_ACTOR;`
- `- (void)panelSelectionDidChange:(nullable id)sender NS_SWIFT_UI_ACTOR;`
- `- (nullable NSString *)panel:(id)sender displayNameForType:(UTType *)type API_AVAILABLE(macos(15.0)) NS_SWIFT_UI_ACTOR;`
- `- (void)panel:(id)sender didSelectType:(nullable UTType *)type API_AVAILABLE(macos(15.0)) NS_SWIFT_UI_ACTOR;`

## protocol NSOutlineViewDataSource

```objc
@protocol NSOutlineViewDataSource <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSOutlineView.h`

- `- (NSInteger)outlineView:(NSOutlineView *)outlineView numberOfChildrenOfItem:(nullable id)item NS_SWIFT_UI_ACTOR;`
- `- (id)outlineView:(NSOutlineView *)outlineView child:(NSInteger)index ofItem:(nullable id)item NS_SWIFT_UI_ACTOR;`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView isItemExpandable:(id)item NS_SWIFT_UI_ACTOR;`
- `- (nullable id)outlineView:(NSOutlineView *)outlineView objectValueForTableColumn:(nullable NSTableColumn *)tableColumn byItem:(nullable id)item NS_SWIFT_UI_ACTOR;`
- `- (void)outlineView:(NSOutlineView *)outlineView setObjectValue:(nullable id)object forTableColumn:(nullable NSTableColumn *)tableColumn byItem:(nullable id)item NS_SWIFT_UI_ACTOR;`
- `- (nullable id)outlineView:(NSOutlineView *)outlineView itemForPersistentObject:(id)object NS_SWIFT_UI_ACTOR;`
- `- (nullable id)outlineView:(NSOutlineView *)outlineView persistentObjectForItem:(nullable id)item NS_SWIFT_UI_ACTOR;`
- `- (void)outlineView:(NSOutlineView *)outlineView sortDescriptorsDidChange:(NSArray<NSSortDescriptor *> *)oldDescriptors NS_SWIFT_UI_ACTOR;`
- `- (nullable id <NSPasteboardWriting>)outlineView:(NSOutlineView *)outlineView pasteboardWriterForItem:(id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)outlineView:(NSOutlineView *)outlineView draggingSession:(NSDraggingSession *)session willBeginAtPoint:(NSPoint)screenPoint forItems:(NSArray *)draggedItems NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)outlineView:(NSOutlineView *)outlineView draggingSession:(NSDraggingSession *)session endedAtPoint:(NSPoint)screenPoint operation:(NSDragOperation)operation NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView writeItems:(NSArray *)items toPasteboard:(NSPasteboard *)pasteboard API_DEPRECATED("Use -outlineView:pasteboardWriterForItem: instead", macos(10.0, 10.15));`
- `- (void)outlineView:(NSOutlineView *)outlineView updateDraggingItemsForDrag:(id <NSDraggingInfo>)draggingInfo NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (NSDragOperation)outlineView:(NSOutlineView *)outlineView validateDrop:(id <NSDraggingInfo>)info proposedItem:(nullable id)item proposedChildIndex:(NSInteger)index NS_SWIFT_UI_ACTOR;`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView acceptDrop:(id <NSDraggingInfo>)info item:(nullable id)item childIndex:(NSInteger)index NS_SWIFT_UI_ACTOR;`
- `- (NSArray<NSString *> *)outlineView:(NSOutlineView *)outlineView namesOfPromisedFilesDroppedAtDestination:(NSURL *)dropDestination forDraggedItems:(NSArray *)items API_DEPRECATED("Use NSFilePromiseReceiver objects instead", macos(10.0,10.13));`

## protocol NSOutlineViewDelegate

```objc
@protocol NSOutlineViewDelegate <NSControlTextEditingDelegate>
```
- Inherits from: `NSControlTextEditingDelegate`
- Declared in: `NSOutlineView.h`

- `- (nullable NSView *)outlineView:(NSOutlineView *)outlineView viewForTableColumn:(nullable NSTableColumn *)tableColumn item:(id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (nullable NSTableRowView *)outlineView:(NSOutlineView *)outlineView rowViewForItem:(id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)outlineView:(NSOutlineView *)outlineView didAddRowView:(NSTableRowView *)rowView forRow:(NSInteger)row NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)outlineView:(NSOutlineView *)outlineView didRemoveRowView:(NSTableRowView *)rowView forRow:(NSInteger)row NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)outlineView:(NSOutlineView *)outlineView willDisplayCell:(id)cell forTableColumn:(nullable NSTableColumn *)tableColumn item:(id)item NS_SWIFT_UI_ACTOR;`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView shouldEditTableColumn:(nullable NSTableColumn *)tableColumn item:(id)item NS_SWIFT_UI_ACTOR;`
- `- (BOOL)selectionShouldChangeInOutlineView:(NSOutlineView *)outlineView NS_SWIFT_UI_ACTOR;`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView shouldSelectItem:(id)item NS_SWIFT_UI_ACTOR;`
- `- (NSIndexSet *)outlineView:(NSOutlineView *)outlineView selectionIndexesForProposedSelection:(NSIndexSet *)proposedSelectionIndexes NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView shouldSelectTableColumn:(nullable NSTableColumn *)tableColumn NS_SWIFT_UI_ACTOR;`
- `- (void)outlineView:(NSOutlineView *)outlineView mouseDownInHeaderOfTableColumn:(NSTableColumn *)tableColumn NS_SWIFT_UI_ACTOR;`
- `- (void)outlineView:(NSOutlineView *)outlineView didClickTableColumn:(NSTableColumn *)tableColumn NS_SWIFT_UI_ACTOR;`
- `- (void)outlineView:(NSOutlineView *)outlineView didDragTableColumn:(NSTableColumn *)tableColumn NS_SWIFT_UI_ACTOR;`
- `- (NSString *)outlineView:(NSOutlineView *)outlineView toolTipForCell:(NSCell *)cell rect:(NSRectPointer)rect tableColumn:(nullable NSTableColumn *)tableColumn item:(id)item mouseLocation:(NSPoint)mouseLocation NS_SWIFT_UI_ACTOR;`
- `- (CGFloat)outlineView:(NSOutlineView *)outlineView heightOfRowByItem:(id)item NS_SWIFT_UI_ACTOR;`
- `- (nullable NSTintConfiguration *)outlineView:(NSOutlineView *)outlineView tintConfigurationForItem:(id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(11.0));`
- `- (nullable NSString *)outlineView:(NSOutlineView *)outlineView typeSelectStringForTableColumn:(nullable NSTableColumn *)tableColumn item:(id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (nullable id)outlineView:(NSOutlineView *)outlineView nextTypeSelectMatchFromItem:(id)startItem toItem:(id)endItem forString:(NSString *)searchString NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView shouldTypeSelectForEvent:(NSEvent *)event withCurrentSearchString:(nullable NSString *)searchString NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView shouldShowCellExpansionForTableColumn:(nullable NSTableColumn *)tableColumn item:(id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView shouldTrackCell:(NSCell *)cell forTableColumn:(nullable NSTableColumn *)tableColumn item:(id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (nullable NSCell *)outlineView:(NSOutlineView *)outlineView dataCellForTableColumn:(nullable NSTableColumn *)tableColumn item:(id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView isGroupItem:(id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView shouldExpandItem:(id)item NS_SWIFT_UI_ACTOR;`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView shouldCollapseItem:(id)item NS_SWIFT_UI_ACTOR;`
- `- (void)outlineView:(NSOutlineView *)outlineView willDisplayOutlineCell:(id)cell forTableColumn:(nullable NSTableColumn *)tableColumn item:(id)item NS_SWIFT_UI_ACTOR;`
- `- (CGFloat)outlineView:(NSOutlineView *)outlineView sizeToFitWidthOfColumn:(NSInteger)column NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView shouldReorderColumn:(NSInteger)columnIndex toColumn:(NSInteger)newColumnIndex NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView shouldShowOutlineCellForItem:(id)item NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (BOOL)outlineView:(NSOutlineView *)outlineView userCanChangeVisibilityOfTableColumn:(NSTableColumn *)column NS_SWIFT_UI_ACTOR NS_SWIFT_NAME(outlineView(_:userCanChangeVisibilityOf:)) API_AVAILABLE(macos(14.0));`
- `- (void)outlineView:(NSOutlineView *)outlineView userDidChangeVisibilityOfTableColumns:(NSArray <NSTableColumn *> *)columns NS_SWIFT_NAME(outlineView(_:userDidChangeVisibilityOf:)) NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(14.0));`
- `- (void)outlineViewSelectionDidChange:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)outlineViewColumnDidMove:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)outlineViewColumnDidResize:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)outlineViewSelectionIsChanging:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)outlineViewItemWillExpand:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)outlineViewItemDidExpand:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)outlineViewItemWillCollapse:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)outlineViewItemDidCollapse:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`

## protocol NSPageControllerDelegate

```objc
@protocol NSPageControllerDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSPageController.h`

- `- (NSPageControllerObjectIdentifier)pageController:(NSPageController *)pageController identifierForObject:(id)object NS_SWIFT_UI_ACTOR;`
- `- (NSViewController *)pageController:(NSPageController *)pageController viewControllerForIdentifier:(NSPageControllerObjectIdentifier)identifier NS_SWIFT_UI_ACTOR;`
- `- (NSRect)pageController:(NSPageController *)pageController frameForObject:(nullable id)object NS_SWIFT_UI_ACTOR;`
- `- (void)pageController:(NSPageController *)pageController prepareViewController:(NSViewController *)viewController withObject:(nullable id)object NS_SWIFT_UI_ACTOR;`
- `- (void)pageController:(NSPageController *)pageController didTransitionToObject:(id)object NS_SWIFT_UI_ACTOR;`
- `- (void)pageControllerWillStartLiveTransition:(NSPageController *)pageController NS_SWIFT_UI_ACTOR;`
- `- (void)pageControllerDidEndLiveTransition:(NSPageController *)pageController NS_SWIFT_UI_ACTOR;`

## protocol NSPasteboardItemDataProvider

```objc
@protocol NSPasteboardItemDataProvider <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSPasteboardItem.h`

- `- (void)pasteboard:(nullable NSPasteboard *)pasteboard item:(NSPasteboardItem *)item provideDataForType:(NSPasteboardType)type NS_SWIFT_NONISOLATED;`
- `- (void)pasteboardFinishedWithDataProvider:(NSPasteboard *)pasteboard NS_SWIFT_NONISOLATED;`

## protocol NSPasteboardReading

```objc
@protocol NSPasteboardReading <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSPasteboard.h`

- `+ (NSArray<NSPasteboardType> *)readableTypesForPasteboard:(NSPasteboard *)pasteboard;`
- `+ (NSPasteboardReadingOptions)readingOptionsForType:(NSPasteboardType)type pasteboard:(NSPasteboard *)pasteboard;`
- `- (nullable id)initWithPasteboardPropertyList:(id)propertyList ofType:(NSPasteboardType)type;`

## protocol NSPasteboardTypeOwner

```objc
@protocol NSPasteboardTypeOwner <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSPasteboard.h`

- `- (void)pasteboard:(NSPasteboard *)sender provideDataForType:(NSPasteboardType)type;`
- `- (void)pasteboardChangedOwner:(NSPasteboard *)sender;`

## protocol NSPasteboardWriting

```objc
@protocol NSPasteboardWriting <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSPasteboard.h`

- `- (NSArray<NSPasteboardType> *)writableTypesForPasteboard:(NSPasteboard *)pasteboard;`
- `- (NSPasteboardWritingOptions)writingOptionsForType:(NSPasteboardType)type pasteboard:(NSPasteboard *)pasteboard;`
- `- (nullable id)pasteboardPropertyListForType:(NSPasteboardType)type;`

## protocol NSPathCellDelegate

```objc
@protocol NSPathCellDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSPathCell.h`

- `- (void)pathCell:(NSPathCell *)pathCell willDisplayOpenPanel:(NSOpenPanel *)openPanel NS_SWIFT_UI_ACTOR;`
- `- (void)pathCell:(NSPathCell *)pathCell willPopUpMenu:(NSMenu *)menu NS_SWIFT_UI_ACTOR;`

## protocol NSPathControlDelegate

```objc
@protocol NSPathControlDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSPathControl.h`

- `- (BOOL)pathControl:(NSPathControl *)pathControl shouldDragItem:(NSPathControlItem *)pathItem withPasteboard:(NSPasteboard *)pasteboard NS_SWIFT_UI_ACTOR;`
- `- (BOOL)pathControl:(NSPathControl *)pathControl shouldDragPathComponentCell:(NSPathComponentCell *)pathComponentCell withPasteboard:(NSPasteboard *)pasteboard NS_SWIFT_UI_ACTOR;`
- `- (NSDragOperation)pathControl:(NSPathControl *)pathControl validateDrop:(id <NSDraggingInfo>)info NS_SWIFT_UI_ACTOR;`
- `- (BOOL)pathControl:(NSPathControl *)pathControl acceptDrop:(id <NSDraggingInfo>)info NS_SWIFT_UI_ACTOR;`
- `- (void)pathControl:(NSPathControl *)pathControl willDisplayOpenPanel:(NSOpenPanel *)openPanel NS_SWIFT_UI_ACTOR;`
- `- (void)pathControl:(NSPathControl *)pathControl willPopUpMenu:(NSMenu *)menu NS_SWIFT_UI_ACTOR;`

## protocol NSPopoverDelegate

```objc
@protocol NSPopoverDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSPopover.h`

- `- (BOOL)popoverShouldClose:(NSPopover *)popover NS_SWIFT_UI_ACTOR;`
- `- (BOOL)popoverShouldDetach:(NSPopover *)popover NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.10));`
- `- (void)popoverDidDetach:(NSPopover *)popover NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.10));`
- `- (nullable NSWindow *)detachableWindowForPopover:(NSPopover *)popover NS_SWIFT_UI_ACTOR;`
- `- (void)popoverWillShow:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)popoverDidShow:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)popoverWillClose:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)popoverDidClose:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`

## protocol NSPreviewRepresentableActivityItem

```objc
@protocol NSPreviewRepresentableActivityItem <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSPreviewRepresentingActivityItem.h`

- `@property (strong, readonly) id item;`
- `@property (nullable, copy, readonly) NSString *title;`
- `@property (nullable, strong, readonly) NSItemProvider *imageProvider;`
- `@property (nullable, strong, readonly) NSItemProvider *iconProvider;`

## protocol NSPrintPanelAccessorizing

```objc
@protocol NSPrintPanelAccessorizing
```
- Declared in: `NSPrintPanel.h`

- `- (NSArray<NSDictionary<NSPrintPanelAccessorySummaryKey, NSString *> *> *)localizedSummaryItems NS_SWIFT_UI_ACTOR;`
- `- (NSSet<NSString *> *)keyPathsForValuesAffectingPreview NS_SWIFT_UI_ACTOR;`

## protocol NSRuleEditorDelegate

```objc
@protocol NSRuleEditorDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSRuleEditor.h`

- `- (NSInteger)ruleEditor:(NSRuleEditor *)editor numberOfChildrenForCriterion:(nullable id)criterion withRowType:(NSRuleEditorRowType)rowType NS_SWIFT_UI_ACTOR;`
- `- (id)ruleEditor:(NSRuleEditor *)editor child:(NSInteger)index forCriterion:(nullable id)criterion withRowType:(NSRuleEditorRowType)rowType NS_SWIFT_UI_ACTOR;`
- `- (id)ruleEditor:(NSRuleEditor *)editor displayValueForCriterion:(id)criterion inRow:(NSInteger)row NS_SWIFT_UI_ACTOR;`
- `- (nullable NSDictionary<NSRuleEditorPredicatePartKey, id> *)ruleEditor:(NSRuleEditor *)editor predicatePartsForCriterion:(id)criterion withDisplayValue:(id)value inRow:(NSInteger)row NS_SWIFT_UI_ACTOR;`
- `- (void)ruleEditorRowsDidChange:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`

## protocol NSScrubberDataSource

```objc
@protocol NSScrubberDataSource <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSScrubber.h`

- `- (NSInteger)numberOfItemsForScrubber:(NSScrubber *)scrubber NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`
- `- (__kindof NSScrubberItemView *)scrubber:(NSScrubber *)scrubber viewForItemAtIndex:(NSInteger)index NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`

## protocol NSScrubberDelegate

```objc
@protocol NSScrubberDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSScrubber.h`

- `- (void)scrubber:(NSScrubber *)scrubber didSelectItemAtIndex:(NSInteger)selectedIndex NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`
- `- (void)scrubber:(NSScrubber *)scrubber didHighlightItemAtIndex:(NSInteger)highlightedIndex NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`
- `- (void)scrubber:(NSScrubber *)scrubber didChangeVisibleRange:(NSRange)visibleRange NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`
- `- (void)didBeginInteractingWithScrubber:(NSScrubber *)scrubber NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`
- `- (void)didFinishInteractingWithScrubber:(NSScrubber *)scrubber NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`
- `- (void)didCancelInteractingWithScrubber:(NSScrubber *)scrubber NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`

## protocol NSScrubberFlowLayoutDelegate

```objc
@protocol NSScrubberFlowLayoutDelegate <NSScrubberDelegate>
```
- Inherits from: `NSScrubberDelegate`
- Declared in: `NSScrubberLayout.h`

- `- (NSSize)scrubber:(NSScrubber *)scrubber layout:(NSScrubberFlowLayout *)layout sizeForItemAtIndex:(NSInteger)itemIndex;`

## protocol NSSearchFieldDelegate

```objc
@protocol NSSearchFieldDelegate <NSTextFieldDelegate>
```
- Inherits from: `NSTextFieldDelegate`
- Declared in: `NSSearchField.h`

- `- (void)searchFieldDidStartSearching:(NSSearchField *)sender NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)searchFieldDidEndSearching:(NSSearchField *)sender NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`

## protocol NSSeguePerforming

```objc
@protocol NSSeguePerforming <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSStoryboardSegue.h`

- `- (void)prepareForSegue:(NSStoryboardSegue *)segue sender:(nullable id)sender NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.10));`
- `- (void)performSegueWithIdentifier:(NSStoryboardSegueIdentifier)identifier sender:(nullable id)sender NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.10));`
- `- (BOOL)shouldPerformSegueWithIdentifier:(NSStoryboardSegueIdentifier)identifier sender:(nullable id)sender NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.10));`

## protocol NSServicesMenuRequestor

```objc
@protocol NSServicesMenuRequestor <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSApplication.h`

- `- (BOOL)writeSelectionToPasteboard:(NSPasteboard *)pboard types:(NSArray<NSPasteboardType> *)types;`
- `- (BOOL)readSelectionFromPasteboard:(NSPasteboard *)pboard;`

## protocol NSSharingServiceDelegate

```objc
@protocol NSSharingServiceDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSSharingService.h`

- `- (void)sharingService:(NSSharingService *)sharingService willShareItems:(NSArray *)items NS_SWIFT_UI_ACTOR;`
- `- (void)sharingService:(NSSharingService *)sharingService didFailToShareItems:(NSArray *)items error:(NSError *)error NS_SWIFT_UI_ACTOR;`
- `- (void)sharingService:(NSSharingService *)sharingService didShareItems:(NSArray *)items NS_SWIFT_UI_ACTOR;`
- `- (NSRect)sharingService:(NSSharingService *)sharingService sourceFrameOnScreenForShareItem:(id)item NS_SWIFT_UI_ACTOR;`
- `- (nullable NSImage *)sharingService:(NSSharingService *)sharingService transitionImageForShareItem:(id)item contentRect:(NSRect *)contentRect NS_SWIFT_UI_ACTOR;`
- `- (nullable NSWindow *)sharingService:(NSSharingService *)sharingService sourceWindowForShareItems:(NSArray *)items sharingContentScope:(NSSharingContentScope *)sharingContentScope NS_SWIFT_UI_ACTOR;`
- `- (nullable NSView *)anchoringViewForSharingService:(NSSharingService *)sharingService showRelativeToRect:(NSRect *)positioningRect preferredEdge:(NSRectEdge *)preferredEdge NS_SWIFT_UI_ACTOR;`

## protocol NSSharingServicePickerDelegate

```objc
@protocol NSSharingServicePickerDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSSharingService.h`

- `- (NSArray<NSSharingService *> *)sharingServicePicker:(NSSharingServicePicker *)sharingServicePicker sharingServicesForItems:(NSArray *)items proposedSharingServices:(NSArray<NSSharingService *> *)proposedServices;`
- `- (nullable id <NSSharingServiceDelegate>)sharingServicePicker:(NSSharingServicePicker *)sharingServicePicker delegateForSharingService:(NSSharingService *)sharingService;`
- `- (void)sharingServicePicker:(NSSharingServicePicker *)sharingServicePicker didChooseSharingService:(nullable NSSharingService *)service;`
- `- (nullable NSArray<NSSharingCollaborationModeRestriction *> *)sharingServicePickerCollaborationModeRestrictions:(NSSharingServicePicker *)sharingServicePicker API_AVAILABLE(macos(15.0)) API_UNAVAILABLE(ios, watchos, tvos);`

## protocol NSSharingServicePickerToolbarItemDelegate

```objc
@protocol NSSharingServicePickerToolbarItemDelegate <NSSharingServicePickerDelegate>
```
- Inherits from: `NSSharingServicePickerDelegate`
- Declared in: `NSSharingServicePickerToolbarItem.h`

- `- (NSArray *)itemsForSharingServicePickerToolbarItem:(NSSharingServicePickerToolbarItem *)pickerToolbarItem NS_SWIFT_UI_ACTOR;`

## protocol NSSharingServicePickerTouchBarItemDelegate

```objc
@protocol NSSharingServicePickerTouchBarItemDelegate <NSSharingServicePickerDelegate>
```
- Inherits from: `NSSharingServicePickerDelegate`
- Declared in: `NSSharingServicePickerTouchBarItem.h`

- `- (NSArray *)itemsForSharingServicePickerTouchBarItem:(NSSharingServicePickerTouchBarItem *)pickerTouchBarItem NS_SWIFT_UI_ACTOR;`

## protocol NSSoundDelegate

```objc
@protocol NSSoundDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSSound.h`

- `- (void)sound:(NSSound *)sound didFinishPlaying:(BOOL)flag NS_SWIFT_UI_ACTOR;`

## protocol NSSpeechRecognizerDelegate

```objc
@protocol NSSpeechRecognizerDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSSpeechRecognizer.h`

- `- (void)speechRecognizer:(NSSpeechRecognizer *)sender didRecognizeCommand:(NSString *)command NS_SWIFT_UI_ACTOR;`

## protocol NSSpeechSynthesizerDelegate

```objc
@protocol NSSpeechSynthesizerDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSSpeechSynthesizer.h`

- `- (void)speechSynthesizer:(NSSpeechSynthesizer *)sender didFinishSpeaking:(BOOL)finishedSpeaking NS_SWIFT_UI_ACTOR;`
- `- (void)speechSynthesizer:(NSSpeechSynthesizer *)sender willSpeakWord:(NSRange)characterRange ofString:(NSString *)string NS_SWIFT_UI_ACTOR;`
- `- (void)speechSynthesizer:(NSSpeechSynthesizer *)sender willSpeakPhoneme:(short)phonemeOpcode NS_SWIFT_UI_ACTOR;`
- `- (void)speechSynthesizer:(NSSpeechSynthesizer *)sender didEncounterErrorAtIndex:(NSUInteger)characterIndex ofString:(NSString *)string message:(NSString *)message NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (void)speechSynthesizer:(NSSpeechSynthesizer *)sender didEncounterSyncMessage:(NSString *)message NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`

## protocol NSSplitViewDelegate

```objc
@protocol NSSplitViewDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSSplitView.h`

- `- (BOOL)splitView:(NSSplitView *)splitView canCollapseSubview:(NSView *)subview NS_SWIFT_UI_ACTOR;`
- `- (BOOL)splitView:(NSSplitView *)splitView shouldCollapseSubview:(NSView *)subview forDoubleClickOnDividerAtIndex:(NSInteger)dividerIndex API_DEPRECATED("NSSplitView no longer supports collapsing sections via double-click. This delegate method is never called.", macos(10.5, 10.15));`
- `- (CGFloat)splitView:(NSSplitView *)splitView constrainMinCoordinate:(CGFloat)proposedMinimumPosition ofSubviewAt:(NSInteger)dividerIndex NS_SWIFT_UI_ACTOR;`
- `- (CGFloat)splitView:(NSSplitView *)splitView constrainMaxCoordinate:(CGFloat)proposedMaximumPosition ofSubviewAt:(NSInteger)dividerIndex NS_SWIFT_UI_ACTOR;`
- `- (CGFloat)splitView:(NSSplitView *)splitView constrainSplitPosition:(CGFloat)proposedPosition ofSubviewAt:(NSInteger)dividerIndex NS_SWIFT_UI_ACTOR;`
- `- (void)splitView:(NSSplitView *)splitView resizeSubviewsWithOldSize:(NSSize)oldSize NS_SWIFT_UI_ACTOR;`
- `- (BOOL)splitView:(NSSplitView *)splitView shouldAdjustSizeOfSubview:(NSView *)view NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (BOOL)splitView:(NSSplitView *)splitView shouldHideDividerAtIndex:(NSInteger)dividerIndex NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (NSRect)splitView:(NSSplitView *)splitView effectiveRect:(NSRect)proposedEffectiveRect forDrawnRect:(NSRect)drawnRect ofDividerAtIndex:(NSInteger)dividerIndex NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (NSRect)splitView:(NSSplitView *)splitView additionalEffectiveRectOfDividerAtIndex:(NSInteger)dividerIndex NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (void)splitViewWillResizeSubviews:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)splitViewDidResizeSubviews:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`

## protocol NSSpringLoadingDestination

```objc
@protocol NSSpringLoadingDestination <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSDragging.h`

- `- (void)springLoadingActivated:(BOOL)activated draggingInfo:(id <NSDraggingInfo>)draggingInfo NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)springLoadingHighlightChanged:(id <NSDraggingInfo>)draggingInfo NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (NSSpringLoadingOptions)springLoadingEntered:(id <NSDraggingInfo>)draggingInfo NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (NSSpringLoadingOptions)springLoadingUpdated:(id <NSDraggingInfo>)draggingInfo NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)springLoadingExited:(id <NSDraggingInfo>)draggingInfo NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (void)draggingEnded:(id <NSDraggingInfo>)draggingInfo NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`

## protocol NSStackViewDelegate

```objc
@protocol NSStackViewDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSStackView.h`

- `- (void)stackView:(NSStackView *)stackView willDetachViews:(NSArray<NSView *> *)views NS_SWIFT_UI_ACTOR;`
- `- (void)stackView:(NSStackView *)stackView didReattachViews:(NSArray<NSView *> *)views NS_SWIFT_UI_ACTOR;`

## protocol NSStandardKeyBindingResponding

```objc
@protocol NSStandardKeyBindingResponding <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSResponder.h`

- `- (void)insertText:(id)insertString;`
- `- (void)doCommandBySelector:(SEL)selector;`
- `- (void)moveForward:(nullable id)sender;`
- `- (void)moveRight:(nullable id)sender;`
- `- (void)moveBackward:(nullable id)sender;`
- `- (void)moveLeft:(nullable id)sender;`
- `- (void)moveUp:(nullable id)sender;`
- `- (void)moveDown:(nullable id)sender;`
- `- (void)moveWordForward:(nullable id)sender;`
- `- (void)moveWordBackward:(nullable id)sender;`
- `- (void)moveToBeginningOfLine:(nullable id)sender;`
- `- (void)moveToEndOfLine:(nullable id)sender;`
- `- (void)moveToBeginningOfParagraph:(nullable id)sender;`
- `- (void)moveToEndOfParagraph:(nullable id)sender;`
- `- (void)moveToEndOfDocument:(nullable id)sender;`
- `- (void)moveToBeginningOfDocument:(nullable id)sender;`
- `- (void)pageDown:(nullable id)sender;`
- `- (void)pageUp:(nullable id)sender;`
- `- (void)centerSelectionInVisibleArea:(nullable id)sender;`
- `- (void)moveBackwardAndModifySelection:(nullable id)sender;`
- `- (void)moveForwardAndModifySelection:(nullable id)sender;`
- `- (void)moveWordForwardAndModifySelection:(nullable id)sender;`
- `- (void)moveWordBackwardAndModifySelection:(nullable id)sender;`
- `- (void)moveUpAndModifySelection:(nullable id)sender;`
- `- (void)moveDownAndModifySelection:(nullable id)sender;`
- `- (void)moveToBeginningOfLineAndModifySelection:(nullable id)sender;`
- `- (void)moveToEndOfLineAndModifySelection:(nullable id)sender;`
- `- (void)moveToBeginningOfParagraphAndModifySelection:(nullable id)sender;`
- `- (void)moveToEndOfParagraphAndModifySelection:(nullable id)sender;`
- `- (void)moveToEndOfDocumentAndModifySelection:(nullable id)sender;`
- `- (void)moveToBeginningOfDocumentAndModifySelection:(nullable id)sender;`
- `- (void)pageDownAndModifySelection:(nullable id)sender;`
- `- (void)pageUpAndModifySelection:(nullable id)sender;`
- `- (void)moveParagraphForwardAndModifySelection:(nullable id)sender;`
- `- (void)moveParagraphBackwardAndModifySelection:(nullable id)sender;`
- `- (void)moveWordRight:(nullable id)sender;`
- `- (void)moveWordLeft:(nullable id)sender;`
- `- (void)moveRightAndModifySelection:(nullable id)sender;`
- `- (void)moveLeftAndModifySelection:(nullable id)sender;`
- `- (void)moveWordRightAndModifySelection:(nullable id)sender;`
- `- (void)moveWordLeftAndModifySelection:(nullable id)sender;`
- `- (void)moveToLeftEndOfLine:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)moveToRightEndOfLine:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)moveToLeftEndOfLineAndModifySelection:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)moveToRightEndOfLineAndModifySelection:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)scrollPageUp:(nullable id)sender;`
- `- (void)scrollPageDown:(nullable id)sender;`
- `- (void)scrollLineUp:(nullable id)sender;`
- `- (void)scrollLineDown:(nullable id)sender;`
- `- (void)scrollToBeginningOfDocument:(nullable id)sender;`
- `- (void)scrollToEndOfDocument:(nullable id)sender;`
- `- (void)transpose:(nullable id)sender;`
- `- (void)transposeWords:(nullable id)sender;`
- `- (void)selectAll:(nullable id)sender;`
- `- (void)selectParagraph:(nullable id)sender;`
- `- (void)selectLine:(nullable id)sender;`
- `- (void)selectWord:(nullable id)sender;`
- `- (void)indent:(nullable id)sender;`
- `- (void)insertTab:(nullable id)sender;`
- `- (void)insertBacktab:(nullable id)sender;`
- `- (void)insertNewline:(nullable id)sender;`
- `- (void)insertParagraphSeparator:(nullable id)sender;`
- `- (void)insertNewlineIgnoringFieldEditor:(nullable id)sender;`
- `- (void)insertTabIgnoringFieldEditor:(nullable id)sender;`
- `- (void)insertLineBreak:(nullable id)sender;`
- `- (void)insertContainerBreak:(nullable id)sender;`
- `- (void)insertSingleQuoteIgnoringSubstitution:(nullable id)sender API_AVAILABLE(macos(10.5));`
- `- (void)insertDoubleQuoteIgnoringSubstitution:(nullable id)sender API_AVAILABLE(macos(10.5));`
- `- (void)changeCaseOfLetter:(nullable id)sender;`
- `- (void)uppercaseWord:(nullable id)sender;`
- `- (void)lowercaseWord:(nullable id)sender;`
- `- (void)capitalizeWord:(nullable id)sender;`
- `- (void)deleteForward:(nullable id)sender;`
- `- (void)deleteBackward:(nullable id)sender;`
- `- (void)deleteBackwardByDecomposingPreviousCharacter:(nullable id)sender;`
- `- (void)deleteWordForward:(nullable id)sender;`
- `- (void)deleteWordBackward:(nullable id)sender;`
- `- (void)deleteToBeginningOfLine:(nullable id)sender;`
- `- (void)deleteToEndOfLine:(nullable id)sender;`
- `- (void)deleteToBeginningOfParagraph:(nullable id)sender;`
- `- (void)deleteToEndOfParagraph:(nullable id)sender;`
- `- (void)yank:(nullable id)sender;`
- `- (void)complete:(nullable id)sender;`
- `- (void)setMark:(nullable id)sender;`
- `- (void)deleteToMark:(nullable id)sender;`
- `- (void)selectToMark:(nullable id)sender;`
- `- (void)swapWithMark:(nullable id)sender;`
- `- (void)cancelOperation:(nullable id)sender;`
- `- (void)makeBaseWritingDirectionNatural:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)makeBaseWritingDirectionLeftToRight:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)makeBaseWritingDirectionRightToLeft:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)makeTextWritingDirectionNatural:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)makeTextWritingDirectionLeftToRight:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)makeTextWritingDirectionRightToLeft:(nullable id)sender API_AVAILABLE(macos(10.6));`
- `- (void)quickLookPreviewItems:(nullable id)sender API_AVAILABLE(macos(10.8));`
- `- (void)showContextMenuForSelection:(nullable id)sender API_AVAILABLE(macos(15.0));`

## protocol NSTabViewDelegate

```objc
@protocol NSTabViewDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTabView.h`

- `- (BOOL)tabView:(NSTabView *)tabView shouldSelectTabViewItem:(nullable NSTabViewItem *)tabViewItem NS_SWIFT_UI_ACTOR;`
- `- (void)tabView:(NSTabView *)tabView willSelectTabViewItem:(nullable NSTabViewItem *)tabViewItem NS_SWIFT_UI_ACTOR;`
- `- (void)tabView:(NSTabView *)tabView didSelectTabViewItem:(nullable NSTabViewItem *)tabViewItem NS_SWIFT_UI_ACTOR;`
- `- (void)tabViewDidChangeNumberOfTabViewItems:(NSTabView *)tabView NS_SWIFT_UI_ACTOR;`

## protocol NSTableViewDataSource

```objc
@protocol NSTableViewDataSource <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTableView.h`

- `- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView NS_SWIFT_UI_ACTOR;`
- `- (nullable id)tableView:(NSTableView *)tableView objectValueForTableColumn:(nullable NSTableColumn *)tableColumn row:(NSInteger)row NS_SWIFT_UI_ACTOR;`
- `- (void)tableView:(NSTableView *)tableView setObjectValue:(nullable id)object forTableColumn:(nullable NSTableColumn *)tableColumn row:(NSInteger)row NS_SWIFT_UI_ACTOR;`
- `- (void)tableView:(NSTableView *)tableView sortDescriptorsDidChange:(NSArray<NSSortDescriptor *> *)oldDescriptors NS_SWIFT_UI_ACTOR;`
- `- (nullable id <NSPasteboardWriting>)tableView:(NSTableView *)tableView pasteboardWriterForRow:(NSInteger)row NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)tableView:(NSTableView *)tableView draggingSession:(NSDraggingSession *)session willBeginAtPoint:(NSPoint)screenPoint forRowIndexes:(NSIndexSet *)rowIndexes NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)tableView:(NSTableView *)tableView draggingSession:(NSDraggingSession *)session endedAtPoint:(NSPoint)screenPoint operation:(NSDragOperation)operation NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)tableView:(NSTableView *)tableView updateDraggingItemsForDrag:(id <NSDraggingInfo>)draggingInfo NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (BOOL)tableView:(NSTableView *)tableView writeRowsWithIndexes:(NSIndexSet *)rowIndexes toPasteboard:(NSPasteboard *)pboard API_DEPRECATED("Use -tableView:pasteboardWriterForRow: instead", macos(10.4, 10.15));`
- `- (NSDragOperation)tableView:(NSTableView *)tableView validateDrop:(id <NSDraggingInfo>)info proposedRow:(NSInteger)row proposedDropOperation:(NSTableViewDropOperation)dropOperation NS_SWIFT_UI_ACTOR;`
- `- (BOOL)tableView:(NSTableView *)tableView acceptDrop:(id <NSDraggingInfo>)info row:(NSInteger)row dropOperation:(NSTableViewDropOperation)dropOperation NS_SWIFT_UI_ACTOR;`
- `- (NSArray<NSString *> *)tableView:(NSTableView *)tableView namesOfPromisedFilesDroppedAtDestination:(NSURL *)dropDestination forDraggedRowsWithIndexes:(NSIndexSet *)indexSet API_DEPRECATED("Use NSFilePromiseReceiver objects instead", macos(10.0,10.13));`

## protocol NSTableViewDelegate

```objc
@protocol NSTableViewDelegate <NSControlTextEditingDelegate>
```
- Inherits from: `NSControlTextEditingDelegate`
- Declared in: `NSTableView.h`

- `- (nullable NSView *)tableView:(NSTableView *)tableView viewForTableColumn:(nullable NSTableColumn *)tableColumn row:(NSInteger)row NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (nullable NSTableRowView *)tableView:(NSTableView *)tableView rowViewForRow:(NSInteger)row NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)tableView:(NSTableView *)tableView didAddRowView:(NSTableRowView *)rowView forRow:(NSInteger)row NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)tableView:(NSTableView *)tableView didRemoveRowView:(NSTableRowView *)rowView forRow:(NSInteger)row NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)tableView:(NSTableView *)tableView willDisplayCell:(id)cell forTableColumn:(nullable NSTableColumn *)tableColumn row:(NSInteger)row NS_SWIFT_UI_ACTOR;`
- `- (BOOL)tableView:(NSTableView *)tableView shouldEditTableColumn:(nullable NSTableColumn *)tableColumn row:(NSInteger)row NS_SWIFT_UI_ACTOR;`
- `- (NSString *)tableView:(NSTableView *)tableView toolTipForCell:(NSCell *)cell rect:(NSRectPointer)rect tableColumn:(nullable NSTableColumn *)tableColumn row:(NSInteger)row mouseLocation:(NSPoint)mouseLocation NS_SWIFT_UI_ACTOR;`
- `- (BOOL)tableView:(NSTableView *)tableView shouldShowCellExpansionForTableColumn:(nullable NSTableColumn *)tableColumn row:(NSInteger)row NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)tableView:(NSTableView *)tableView shouldTrackCell:(NSCell *)cell forTableColumn:(nullable NSTableColumn *)tableColumn row:(NSInteger)row NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (nullable NSCell *)tableView:(NSTableView *)tableView dataCellForTableColumn:(nullable NSTableColumn *)tableColumn row:(NSInteger)row NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)selectionShouldChangeInTableView:(NSTableView *)tableView NS_SWIFT_UI_ACTOR;`
- `- (BOOL)tableView:(NSTableView *)tableView shouldSelectRow:(NSInteger)row NS_SWIFT_UI_ACTOR;`
- `- (NSIndexSet *)tableView:(NSTableView *)tableView selectionIndexesForProposedSelection:(NSIndexSet *)proposedSelectionIndexes NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)tableView:(NSTableView *)tableView shouldSelectTableColumn:(nullable NSTableColumn *)tableColumn NS_SWIFT_UI_ACTOR;`
- `- (void)tableView:(NSTableView *)tableView mouseDownInHeaderOfTableColumn:(NSTableColumn *)tableColumn NS_SWIFT_UI_ACTOR;`
- `- (void)tableView:(NSTableView *)tableView didClickTableColumn:(NSTableColumn *)tableColumn NS_SWIFT_UI_ACTOR;`
- `- (void)tableView:(NSTableView *)tableView didDragTableColumn:(NSTableColumn *)tableColumn NS_SWIFT_UI_ACTOR;`
- `- (CGFloat)tableView:(NSTableView *)tableView heightOfRow:(NSInteger)row NS_SWIFT_UI_ACTOR;`
- `- (nullable NSString *)tableView:(NSTableView *)tableView typeSelectStringForTableColumn:(nullable NSTableColumn *)tableColumn row:(NSInteger)row NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (NSInteger)tableView:(NSTableView *)tableView nextTypeSelectMatchFromRow:(NSInteger)startRow toRow:(NSInteger)endRow forString:(NSString *)searchString NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)tableView:(NSTableView *)tableView shouldTypeSelectForEvent:(NSEvent *)event withCurrentSearchString:(nullable NSString *)searchString NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)tableView:(NSTableView *)tableView isGroupRow:(NSInteger)row NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (CGFloat)tableView:(NSTableView *)tableView sizeToFitWidthOfColumn:(NSInteger)column NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (BOOL)tableView:(NSTableView *)tableView shouldReorderColumn:(NSInteger)columnIndex toColumn:(NSInteger)newColumnIndex NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (NSArray<NSTableViewRowAction *> *)tableView:(NSTableView *)tableView rowActionsForRow:(NSInteger)row edge:(NSTableRowActionEdge)edge NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.11));`
- `- (BOOL)tableView:(NSTableView *)tableView userCanChangeVisibilityOfTableColumn:(NSTableColumn *)column NS_SWIFT_NAME(tableView(_:userCanChangeVisibilityOf:)) API_AVAILABLE(macos(14.0));`
- `- (void)tableView:(NSTableView *)tableView userDidChangeVisibilityOfTableColumns:(NSArray <NSTableColumn *> *)columns NS_SWIFT_NAME(tableView(_:userDidChangeVisibilityOf:)) API_AVAILABLE(macos(14.0));`
- `- (void)tableViewSelectionDidChange:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)tableViewColumnDidMove:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)tableViewColumnDidResize:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)tableViewSelectionIsChanging:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`

## protocol NSTextAttachmentCell

```objc
@protocol NSTextAttachmentCell <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTextAttachmentCell.h`

- `- (void)drawWithFrame:(NSRect)cellFrame inView:(nullable NSView *)controlView NS_SWIFT_UI_ACTOR;`
- `- (BOOL)wantsToTrackMouse NS_SWIFT_UI_ACTOR;`
- `- (void)highlight:(BOOL)flag withFrame:(NSRect)cellFrame inView:(nullable NSView *)controlView NS_SWIFT_UI_ACTOR;`
- `- (BOOL)trackMouse:(NSEvent *)theEvent inRect:(NSRect)cellFrame ofView:(nullable NSView *)controlView untilMouseUp:(BOOL)flag NS_SWIFT_UI_ACTOR;`
- `- (NSSize)cellSize NS_SWIFT_NONISOLATED;`
- `- (NSPoint)cellBaselineOffset NS_SWIFT_NONISOLATED;`
- `- (void)drawWithFrame:(NSRect)cellFrame inView:(nullable NSView *)controlView characterIndex:(NSUInteger)charIndex NS_SWIFT_UI_ACTOR;`
- `- (void)drawWithFrame:(NSRect)cellFrame inView:(nullable NSView *)controlView characterIndex:(NSUInteger)charIndex layoutManager:(NSLayoutManager *)layoutManager NS_SWIFT_UI_ACTOR;`
- `- (BOOL)wantsToTrackMouseForEvent:(NSEvent *)theEvent inRect:(NSRect)cellFrame ofView:(nullable NSView *)controlView atCharacterIndex:(NSUInteger)charIndex NS_SWIFT_UI_ACTOR;`
- `- (BOOL)trackMouse:(NSEvent *)theEvent inRect:(NSRect)cellFrame ofView:(nullable NSView *)controlView atCharacterIndex:(NSUInteger)charIndex untilMouseUp:(BOOL)flag NS_SWIFT_UI_ACTOR;`
- `- (NSRect)cellFrameForTextContainer:(NSTextContainer *)textContainer proposedLineFragment:(NSRect)lineFrag glyphPosition:(NSPoint)position characterIndex:(NSUInteger)charIndex NS_SWIFT_NONISOLATED;`
- `@property (nullable, assign) NSTextAttachment *attachment NS_SWIFT_NONISOLATED;`

## protocol NSTextAttachmentContainer

```objc
@protocol NSTextAttachmentContainer <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTextAttachment.h`

- `- (nullable NSImage *)imageForBounds:(CGRect)imageBounds textContainer:(nullable NSTextContainer *)textContainer characterIndex:(NSUInteger)charIndex API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), visionos(1.0)) API_UNAVAILABLE(watchos);`
- `- (CGRect)attachmentBoundsForTextContainer:(nullable NSTextContainer *)textContainer proposedLineFragment:(CGRect)lineFrag glyphPosition:(CGPoint)position characterIndex:(NSUInteger)charIndex API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0), visionos(1.0)) API_UNAVAILABLE(watchos);`

## protocol NSTextAttachmentLayout

```objc
@protocol NSTextAttachmentLayout <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTextAttachment.h`

- `- (nullable NSImage *)imageForBounds:(CGRect)bounds attributes:(NSDictionary<NSAttributedStringKey, id> *)attributes location:(id <NSTextLocation>)location textContainer:(nullable NSTextContainer *)textContainer API_AVAILABLE(macos(12.0), ios(15.0), tvos(15.0), watchos(8.0), visionos(1.0));`
- `- (CGRect)attachmentBoundsForAttributes:(NSDictionary<NSAttributedStringKey, id> *)attributes location:(id <NSTextLocation>)location textContainer:(nullable NSTextContainer *)textContainer proposedLineFragment:(CGRect)proposedLineFragment position:(CGPoint)position API_AVAILABLE(macos(12.0), ios(15.0), tvos(15.0), watchos(8.0), visionos(1.0));`
- `- (nullable NSTextAttachmentViewProvider *)viewProviderForParentView:(nullable NSView *)parentView location:(id <NSTextLocation>)location textContainer:(nullable NSTextContainer *)textContainer API_AVAILABLE(macos(12.0), ios(15.0), tvos(15.0), visionos(1.0)) API_UNAVAILABLE(watchos);`

## protocol NSTextCheckingClient

```objc
@protocol NSTextCheckingClient <NSTextInputClient, NSTextInputTraits>
```
- Inherits from: `NSTextInputClient, NSTextInputTraits`
- Declared in: `NSTextCheckingClient.h`

- `- (nullable NSAttributedString *)annotatedSubstringForProposedRange:(NSRange)range actualRange:(nullable NSRangePointer)actualRange;`
- `- (void)setAnnotations:(NSDictionary<NSAttributedStringKey, NSString *> *)annotations range:(NSRange)range;`
- `- (void)addAnnotations:(NSDictionary<NSAttributedStringKey, NSString *> *)annotations range:(NSRange)range;`
- `- (void)removeAnnotation:(NSAttributedStringKey)annotationName range:(NSRange)range;`
- `- (void)replaceCharactersInRange:(NSRange)range withAnnotatedString:(NSAttributedString *)annotatedString;`
- `- (void)selectAndShowRange:(NSRange)range;`
- `- (nullable NSView *)viewForRange:(NSRange)range firstRect:(nullable NSRectPointer)firstRect actualRange:(nullable NSRangePointer)actualRange;`
- `- (nullable NSCandidateListTouchBarItem *)candidateListTouchBarItem;`

## protocol NSTextContent

```objc
@protocol NSTextContent
```
- Declared in: `NSTextContent.h`

- `@property (nullable, copy) NSTextContentType contentType API_AVAILABLE(macos(11.0));`

## protocol NSTextContentManagerDelegate

```objc
@protocol NSTextContentManagerDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTextContentManager.h`

- `- (nullable NSTextElement *)textContentManager:(NSTextContentManager *)textContentManager textElementAtLocation:(id <NSTextLocation>)location;`
- `- (BOOL)textContentManager:(NSTextContentManager *)textContentManager shouldEnumerateTextElement:(NSTextElement *)textElement options:(NSTextContentManagerEnumerationOptions)options;`

## protocol NSTextContentStorageDelegate

```objc
@protocol NSTextContentStorageDelegate <NSTextContentManagerDelegate>
```
- Inherits from: `NSTextContentManagerDelegate`
- Declared in: `NSTextContentManager.h`

- `- (nullable NSTextParagraph *)textContentStorage:(NSTextContentStorage *)textContentStorage textParagraphWithRange:(NSRange)range;`

## protocol NSTextDelegate

```objc
@protocol NSTextDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSText.h`

- `- (BOOL)textShouldBeginEditing:(NSText *)textObject NS_SWIFT_UI_ACTOR;`
- `- (BOOL)textShouldEndEditing:(NSText *)textObject NS_SWIFT_UI_ACTOR;`
- `- (void)textDidBeginEditing:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)textDidEndEditing:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)textDidChange:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`

## protocol NSTextElementProvider

```objc
@protocol NSTextElementProvider <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTextContentManager.h`

- `- (nullable id <NSTextLocation>)enumerateTextElementsFromLocation:(nullable id <NSTextLocation>)textLocation options:(NSTextContentManagerEnumerationOptions)options usingBlock:(BOOL (NS_NOESCAPE ^)(NSTextElement *element))block;`
- `- (void)replaceContentsInRange:(NSTextRange *)range withTextElements:(nullable NSArray<NSTextElement *> *)textElements;`
- `- (void)synchronizeToBackingStore:(nullable void (^)(NSError * _Nullable error))completionHandler;`
- `- (nullable id <NSTextLocation>)locationFromLocation:(id <NSTextLocation>)location withOffset:(NSInteger)offset;`
- `- (NSInteger)offsetFromLocation:(id <NSTextLocation>)from toLocation:(id <NSTextLocation>)to;`
- `- (nullable NSTextRange *)adjustedRangeFromRange:(NSTextRange *)textRange forEditingTextSelection:(BOOL)forEditingTextSelection;`
- `@property (strong, readonly) NSTextRange *documentRange;`

## protocol NSTextFieldDelegate

```objc
@protocol NSTextFieldDelegate <NSControlTextEditingDelegate>
```
- Inherits from: `NSControlTextEditingDelegate`
- Declared in: `NSTextField.h`

- `- (nullable NSArray *)textField:(NSTextField *)textField textView:(NSTextView *)textView candidatesForSelectedRange:(NSRange)selectedRange NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`
- `- (NSArray<NSTextCheckingResult *> *)textField:(NSTextField *)textField textView:(NSTextView *)textView candidates:(NSArray<NSTextCheckingResult *> *)candidates forSelectedRange:(NSRange)selectedRange NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`
- `- (BOOL)textField:(NSTextField *)textField textView:(NSTextView *)textView shouldSelectCandidateAtIndex:(NSUInteger)index NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`

## protocol NSTextFinderBarContainer

```objc
@protocol NSTextFinderBarContainer <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTextFinder.h`

- `- (void)findBarViewDidChangeHeight;`
- `- (nullable NSView *)contentView;`
- `@property (nullable, strong) NSView *findBarView;`
- `@property (getter=isFindBarVisible) BOOL findBarVisible;`

## protocol NSTextFinderClient

```objc
@protocol NSTextFinderClient <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTextFinder.h`

- `- (NSString *)stringAtIndex:(NSUInteger)characterIndex effectiveRange:(NSRangePointer)outRange endsWithSearchBoundary:(BOOL *)outFlag;`
- `- (NSUInteger)stringLength;`
- `- (void)scrollRangeToVisible:(NSRange)range;`
- `- (BOOL)shouldReplaceCharactersInRanges:(NSArray<NSValue *> *)ranges withStrings:(NSArray<NSString *> *)strings;`
- `- (void)replaceCharactersInRange:(NSRange)range withString:(NSString *)string;`
- `- (void)didReplaceCharacters;`
- `- (NSView *)contentViewAtIndex:(NSUInteger)index effectiveCharacterRange:(NSRangePointer)outRange;`
- `- (nullable NSArray<NSValue *> *)rectsForCharacterRange:(NSRange)range;`
- `- (void)drawCharactersInRange:(NSRange)range forContentView:(NSView *)view;`
- `@property (getter=isSelectable, readonly) BOOL selectable;`
- `@property (readonly) BOOL allowsMultipleSelection;`
- `@property (getter=isEditable, readonly) BOOL editable;`
- `@property (readonly, strong) NSString *string;`
- `@property (readonly) NSRange firstSelectedRange;`
- `@property (copy) NSArray<NSValue *> *selectedRanges;`
- `@property (readonly, copy) NSArray<NSValue *> *visibleCharacterRanges;`

## protocol NSTextInput

```objc
@protocol NSTextInput
```
- Declared in: `NSInputManager.h`

- `- (void) insertText:(null_unspecified id)string API_DEPRECATED("", macos(10.0,10.6));`
- `- (void) doCommandBySelector:(null_unspecified SEL)selector API_DEPRECATED("", macos(10.0,10.6));`
- `- (void) setMarkedText:(null_unspecified id)string selectedRange:(NSRange)selRange API_DEPRECATED("", macos(10.0,10.6));`
- `- (void) unmarkText API_DEPRECATED("", macos(10.0,10.6));`
- `- (BOOL) hasMarkedText API_DEPRECATED("", macos(10.0,10.6));`
- `- (NSInteger) conversationIdentifier API_DEPRECATED("", macos(10.0,10.6));`
- `- (null_unspecified NSAttributedString *) attributedSubstringFromRange:(NSRange)range API_DEPRECATED("", macos(10.0,10.6));`
- `- (NSRange) markedRange API_DEPRECATED("", macos(10.0,10.6));`
- `- (NSRange) selectedRange API_DEPRECATED("", macos(10.0,10.6));`
- `- (NSRect) firstRectForCharacterRange:(NSRange)range API_DEPRECATED("", macos(10.0,10.6));`
- `- (NSUInteger)characterIndexForPoint:(NSPoint)point API_DEPRECATED("", macos(10.0,10.6));`
- `- (null_unspecified NSArray*) validAttributesForMarkedText API_DEPRECATED("", macos(10.0,10.6));`

## protocol NSTextInputClient

```objc
@protocol NSTextInputClient
```
- Declared in: `NSTextInputClient.h`

- `- (void)insertText:(id)string replacementRange:(NSRange)replacementRange;`
- `- (void)doCommandBySelector:(SEL)selector;`
- `- (void)setMarkedText:(id)string selectedRange:(NSRange)selectedRange replacementRange:(NSRange)replacementRange;`
- `- (void)unmarkText;`
- `- (NSRange)selectedRange;`
- `- (NSRange)markedRange;`
- `- (BOOL)hasMarkedText;`
- `- (nullable NSAttributedString *)attributedSubstringForProposedRange:(NSRange)range actualRange:(nullable NSRangePointer)actualRange;`
- `- (NSArray<NSAttributedStringKey> *)validAttributesForMarkedText;`
- `- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(nullable NSRangePointer)actualRange;`
- `- (NSUInteger)characterIndexForPoint:(NSPoint)point;`
- `- (NSAttributedString *)attributedString;`
- `- (CGFloat)fractionOfDistanceThroughGlyphForPoint:(NSPoint)point;`
- `- (CGFloat)baselineDeltaForCharacterAtIndex:(NSUInteger)anIndex;`
- `- (NSInteger)windowLevel;`
- `- (BOOL)drawsVerticallyForCharacterAtIndex:(NSUInteger)charIndex API_AVAILABLE(macos(10.6));`
- `- (NSTextCursorAccessoryPlacement)preferredTextAccessoryPlacement;`
- `- (void)insertAdaptiveImageGlyph:(NSAdaptiveImageGlyph *)adaptiveImageGlyph replacementRange:(NSRange)replacementRange NS_SWIFT_NAME(insert(_:replacementRange:)) API_AVAILABLE(macos(15.0));`
- `@property (readonly) NSRect unionRectInVisibleSelectedRange API_AVAILABLE(macos(14.0));`
- `@property (readonly) NSRect documentVisibleRect API_AVAILABLE(macos(14.0));`
- `@property (readonly) BOOL supportsAdaptiveImageGlyph API_AVAILABLE(macos(15.0));`

## protocol NSTextInputTraits

```objc
@protocol NSTextInputTraits
```
- Declared in: `NSTextCheckingClient.h`

- `@property NSTextInputTraitType autocorrectionType;`
- `@property NSTextInputTraitType spellCheckingType;`
- `@property NSTextInputTraitType grammarCheckingType;`
- `@property NSTextInputTraitType smartQuotesType;`
- `@property NSTextInputTraitType smartDashesType;`
- `@property NSTextInputTraitType smartInsertDeleteType;`
- `@property NSTextInputTraitType textReplacementType;`
- `@property NSTextInputTraitType dataDetectionType;`
- `@property NSTextInputTraitType linkDetectionType;`
- `@property NSTextInputTraitType textCompletionType;`
- `@property NSTextInputTraitType inlinePredictionType API_AVAILABLE(macos(14.0));`
- `@property NSTextInputTraitType mathExpressionCompletionType API_AVAILABLE(macos(15.0));`
- `@property NSWritingToolsBehavior writingToolsBehavior API_AVAILABLE(macos(15.0));`
- `@property NSWritingToolsResultOptions allowedWritingToolsResultOptions API_AVAILABLE(macos(15.0));`

## protocol NSTextLayoutManagerDelegate

```objc
@protocol NSTextLayoutManagerDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTextLayoutManager.h`

- `- (NSTextLayoutFragment *)textLayoutManager:(NSTextLayoutManager *)textLayoutManager textLayoutFragmentForLocation:(id <NSTextLocation>)location inTextElement:(NSTextElement *)textElement;`
- `- (BOOL)textLayoutManager:(NSTextLayoutManager *)textLayoutManager shouldBreakLineBeforeLocation:(id <NSTextLocation>)location hyphenating:(BOOL)hyphenating;`
- `- (nullable NSDictionary<NSAttributedStringKey, id> *)textLayoutManager:(NSTextLayoutManager *)textLayoutManager renderingAttributesForLink:(id)link atLocation:(id <NSTextLocation>)location defaultAttributes:(NSDictionary<NSAttributedStringKey, id> *)renderingAttributes;`

## protocol NSTextLayoutOrientationProvider

```objc
@protocol NSTextLayoutOrientationProvider
```
- Declared in: `NSLayoutManager.h`

- `@property (readonly) NSTextLayoutOrientation layoutOrientation API_AVAILABLE(macos(10.7), ios(7.0), tvos(9.0));`

## protocol NSTextLocation

```objc
@protocol NSTextLocation <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTextRange.h`

- `- (NSComparisonResult)compare:(id <NSTextLocation>)location API_AVAILABLE(macos(12.0), ios(15.0), tvos(15.0), watchos(8.0), visionos(1.0));`

## protocol NSTextSelectionDataSource

```objc
@protocol NSTextSelectionDataSource <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTextSelectionNavigation.h`

- `- (void)enumerateSubstringsFromLocation:(id <NSTextLocation>)location options:(NSStringEnumerationOptions)options usingBlock:(void (NS_NOESCAPE ^)(NSString * _Nullable substring, NSTextRange *substringRange, NSTextRange * _Nullable enclosingRange, BOOL *stop))block;`
- `- (nullable NSTextRange *)textRangeForSelectionGranularity:(NSTextSelectionGranularity)selectionGranularity enclosingLocation:(id <NSTextLocation>)location;`
- `- (nullable id <NSTextLocation>)locationFromLocation:(id <NSTextLocation>)location withOffset:(NSInteger)offset;`
- `- (NSInteger)offsetFromLocation:(id <NSTextLocation>)from toLocation:(id <NSTextLocation>)to;`
- `- (NSTextSelectionNavigationWritingDirection)baseWritingDirectionAtLocation:(id <NSTextLocation>)location;`
- `- (void)enumerateCaretOffsetsInLineFragmentAtLocation:(id<NSTextLocation>)location usingBlock:(void (NS_NOESCAPE ^)(CGFloat caretOffset, id <NSTextLocation> location, BOOL leadingEdge, BOOL * stop))block;`
- `- (nullable NSTextRange *)lineFragmentRangeForPoint:(CGPoint)point inContainerAtLocation:(id <NSTextLocation>)location;`
- `- (void)enumerateContainerBoundariesFromLocation:(id <NSTextLocation>)location reverse:(BOOL)reverse usingBlock:(void (NS_NOESCAPE ^)(id <NSTextLocation> boundaryLocation, BOOL *stop))block;`
- `- (NSTextSelectionNavigationLayoutOrientation)textLayoutOrientationAtLocation:(id <NSTextLocation>)location;`
- `@property (strong, readonly) NSTextRange *documentRange;`

## protocol NSTextStorageDelegate

```objc
@protocol NSTextStorageDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTextStorage.h`

- `- (void)textStorage:(NSTextStorage *)textStorage willProcessEditing:(NSTextStorageEditActions)editedMask range:(NSRange)editedRange changeInLength:(NSInteger)delta API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`
- `- (void)textStorage:(NSTextStorage *)textStorage didProcessEditing:(NSTextStorageEditActions)editedMask range:(NSRange)editedRange changeInLength:(NSInteger)delta API_AVAILABLE(macos(10.11), ios(7.0), tvos(9.0));`

## protocol NSTextStorageObserving

```objc
@protocol NSTextStorageObserving <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTextStorage.h`

- `- (void)processEditingForTextStorage:(NSTextStorage *)textStorage edited:(NSTextStorageEditActions)editMask range:(NSRange)newCharRange changeInLength:(NSInteger)delta invalidatedRange:(NSRange)invalidatedCharRange;`
- `- (void)performEditingTransactionForTextStorage:(NSTextStorage *)textStorage usingBlock:(void (NS_NOESCAPE ^) (void))transaction;`
- `@property (nullable, strong) NSTextStorage *textStorage;`

## protocol NSTextViewDelegate

```objc
@protocol NSTextViewDelegate <NSTextDelegate>
```
- Inherits from: `NSTextDelegate`
- Declared in: `NSTextView.h`

- `- (BOOL)textView:(NSTextView *)textView clickedOnLink:(id)link atIndex:(NSUInteger)charIndex NS_SWIFT_UI_ACTOR;`
- `- (void)textView:(NSTextView *)textView clickedOnCell:(id <NSTextAttachmentCell>)cell inRect:(NSRect)cellFrame atIndex:(NSUInteger)charIndex NS_SWIFT_UI_ACTOR;`
- `- (void)textView:(NSTextView *)textView doubleClickedOnCell:(id <NSTextAttachmentCell>)cell inRect:(NSRect)cellFrame atIndex:(NSUInteger)charIndex NS_SWIFT_UI_ACTOR;`
- `- (void)textView:(NSTextView *)view draggedCell:(id <NSTextAttachmentCell>)cell inRect:(NSRect)rect event:(NSEvent *)event atIndex:(NSUInteger)charIndex NS_SWIFT_UI_ACTOR;`
- `- (NSArray<NSPasteboardType> *)textView:(NSTextView *)view writablePasteboardTypesForCell:(id<NSTextAttachmentCell>)cell atIndex:(NSUInteger)charIndex NS_SWIFT_UI_ACTOR;`
- `- (BOOL)textView:(NSTextView *)view writeCell:(id<NSTextAttachmentCell>)cell atIndex:(NSUInteger)charIndex toPasteboard:(NSPasteboard *)pboard type:(NSPasteboardType)type NS_SWIFT_UI_ACTOR;`
- `- (NSRange)textView:(NSTextView *)textView willChangeSelectionFromCharacterRange:(NSRange)oldSelectedCharRange toCharacterRange:(NSRange)newSelectedCharRange NS_SWIFT_UI_ACTOR;`
- `- (NSArray<NSValue *> *)textView:(NSTextView *)textView willChangeSelectionFromCharacterRanges:(NSArray<NSValue *> *)oldSelectedCharRanges toCharacterRanges:(NSArray<NSValue *> *)newSelectedCharRanges NS_SWIFT_UI_ACTOR;`
- `- (BOOL)textView:(NSTextView *)textView shouldChangeTextInRanges:(NSArray<NSValue *> *)affectedRanges replacementStrings:(nullable NSArray<NSString *> *)replacementStrings NS_SWIFT_UI_ACTOR;`
- `- (NSDictionary<NSAttributedStringKey, id> *)textView:(NSTextView *)textView shouldChangeTypingAttributes:(NSDictionary<NSString *, id> *)oldTypingAttributes toAttributes:(NSDictionary<NSAttributedStringKey, id> *)newTypingAttributes NS_SWIFT_UI_ACTOR;`
- `- (void)textViewDidChangeSelection:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)textViewDidChangeTypingAttributes:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (nullable NSString *)textView:(NSTextView *)textView willDisplayToolTip:(NSString *)tooltip forCharacterAtIndex:(NSUInteger)characterIndex NS_SWIFT_UI_ACTOR;`
- `- (NSArray<NSString *> *)textView:(NSTextView *)textView completions:(NSArray<NSString *> *)words forPartialWordRange:(NSRange)charRange indexOfSelectedItem:(nullable NSInteger *)index NS_SWIFT_UI_ACTOR;`
- `- (BOOL)textView:(NSTextView *)textView shouldChangeTextInRange:(NSRange)affectedCharRange replacementString:(nullable NSString *)replacementString NS_SWIFT_UI_ACTOR;`
- `- (BOOL)textView:(NSTextView *)textView doCommandBySelector:(SEL)commandSelector NS_SWIFT_UI_ACTOR;`
- `- (NSInteger)textView:(NSTextView *)textView shouldSetSpellingState:(NSInteger)value range:(NSRange)affectedCharRange NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (nullable NSMenu *)textView:(NSTextView *)view menu:(NSMenu *)menu forEvent:(NSEvent *)event atIndex:(NSUInteger)charIndex NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (NSDictionary<NSTextCheckingOptionKey, id> *)textView:(NSTextView *)view willCheckTextInRange:(NSRange)range options:(NSDictionary<NSTextCheckingOptionKey, id> *)options types:(NSTextCheckingTypes *)checkingTypes NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (NSArray<NSTextCheckingResult *> *)textView:(NSTextView *)view didCheckTextInRange:(NSRange)range types:(NSTextCheckingTypes)checkingTypes options:(NSDictionary<NSTextCheckingOptionKey, id> *)options results:(NSArray<NSTextCheckingResult *> *)results orthography:(NSOrthography *)orthography wordCount:(NSInteger)wordCount NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (nullable NSURL *)textView:(NSTextView *)textView URLForContentsOfTextAttachment:(NSTextAttachment *)textAttachment atIndex:(NSUInteger)charIndex NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (nullable NSSharingServicePicker *)textView:(NSTextView *)textView willShowSharingServicePicker:(NSSharingServicePicker *)servicePicker forItems:(NSArray *)items NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.8));`
- `- (nullable NSUndoManager *)undoManagerForTextView:(NSTextView *)view NS_SWIFT_UI_ACTOR;`
- `- (NSArray<NSTouchBarItemIdentifier> *)textView:(NSTextView *)textView shouldUpdateTouchBarItemIdentifiers:(NSArray<NSTouchBarItemIdentifier> *)identifiers NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`
- `- (nullable NSArray *)textView:(NSTextView *)textView candidatesForSelectedRange:(NSRange)selectedRange NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`
- `- (NSArray<NSTextCheckingResult *> *)textView:(NSTextView *)textView candidates:(NSArray<NSTextCheckingResult *> *)candidates forSelectedRange:(NSRange)selectedRange NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`
- `- (BOOL)textView:(NSTextView *)textView shouldSelectCandidateAtIndex:(NSUInteger)index NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`
- `- (void)textViewWritingToolsWillBegin:(NSTextView *)textView NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(15.0));`
- `- (void)textViewWritingToolsDidEnd:(NSTextView *)textView NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(15.0));`
- `- (NSArray<NSValue *> *)textView:(NSTextView *)textView writingToolsIgnoredRangesInEnclosingRange:(NSRange)enclosingRange NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(15.0));`
- `- (BOOL)textView:(NSTextView *)textView clickedOnLink:(null_unspecified id)link API_DEPRECATED("Use -textView:clickedOnLink:atIndex: instead", macos(10.0,10.6));`
- `- (void)textView:(NSTextView *)textView clickedOnCell:(null_unspecified id <NSTextAttachmentCell>)cell inRect:(NSRect)cellFrame API_DEPRECATED("Use -textView:clickedOnCell:inRect:atIndex: instead", macos(10.0,10.6));`
- `- (void)textView:(NSTextView *)textView doubleClickedOnCell:(null_unspecified id <NSTextAttachmentCell>)cell inRect:(NSRect)cellFrame API_DEPRECATED("Use -textView:doubleClickedOnCell:inRect:atIndex: instead", macos(10.0,10.6));`
- `- (void)textView:(NSTextView *)view draggedCell:(null_unspecified id <NSTextAttachmentCell>)cell inRect:(NSRect)rect event:(null_unspecified NSEvent *)event API_DEPRECATED("Use -textView:draggedCell:inRect:event:atIndex: instead", macos(10.0,10.6));`

## protocol NSTextViewportLayoutControllerDelegate

```objc
@protocol NSTextViewportLayoutControllerDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTextViewportLayoutController.h`

- `- (CGRect)viewportBoundsForTextViewportLayoutController:(NSTextViewportLayoutController *)textViewportLayoutController;`
- `- (void)textViewportLayoutController:(NSTextViewportLayoutController *)textViewportLayoutController configureRenderingSurfaceForTextLayoutFragment:(NSTextLayoutFragment *)textLayoutFragment;`
- `- (void)textViewportLayoutControllerWillLayout:(NSTextViewportLayoutController *)textViewportLayoutController;`
- `- (void)textViewportLayoutControllerDidLayout:(NSTextViewportLayoutController *)textViewportLayoutController;`

## protocol NSTokenFieldCellDelegate

```objc
@protocol NSTokenFieldCellDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTokenFieldCell.h`

- `- (NSArray *)tokenFieldCell:(NSTokenFieldCell *)tokenFieldCell completionsForSubstring:(NSString *)substring indexOfToken:(NSInteger)tokenIndex indexOfSelectedItem:(NSInteger *)selectedIndex NS_SWIFT_UI_ACTOR;`
- `- (NSArray *)tokenFieldCell:(NSTokenFieldCell *)tokenFieldCell shouldAddObjects:(NSArray *)tokens atIndex:(NSUInteger)index NS_SWIFT_UI_ACTOR;`
- `- (nullable NSString *)tokenFieldCell:(NSTokenFieldCell *)tokenFieldCell displayStringForRepresentedObject:(id)representedObject NS_SWIFT_UI_ACTOR;`
- `- (nullable NSString *)tokenFieldCell:(NSTokenFieldCell *)tokenFieldCell editingStringForRepresentedObject:(id)representedObject NS_SWIFT_UI_ACTOR;`
- `- (nullable id)tokenFieldCell:(NSTokenFieldCell *)tokenFieldCell representedObjectForEditingString: (NSString *)editingString NS_SWIFT_UI_ACTOR;`
- `- (BOOL)tokenFieldCell:(NSTokenFieldCell *)tokenFieldCell writeRepresentedObjects:(NSArray *)objects toPasteboard:(NSPasteboard *)pboard NS_SWIFT_UI_ACTOR;`
- `- (nullable NSArray *)tokenFieldCell:(NSTokenFieldCell *)tokenFieldCell readFromPasteboard:(NSPasteboard *)pboard NS_SWIFT_UI_ACTOR;`
- `- (nullable NSMenu *)tokenFieldCell:(NSTokenFieldCell *)tokenFieldCell menuForRepresentedObject:(id)representedObject NS_SWIFT_UI_ACTOR;`
- `- (BOOL)tokenFieldCell:(NSTokenFieldCell *)tokenFieldCell hasMenuForRepresentedObject:(id)representedObject NS_SWIFT_UI_ACTOR;`
- `- (NSTokenStyle)tokenFieldCell:(NSTokenFieldCell *)tokenFieldCell styleForRepresentedObject:(id)representedObject NS_SWIFT_UI_ACTOR;`

## protocol NSTokenFieldDelegate

```objc
@protocol NSTokenFieldDelegate <NSTextFieldDelegate>
```
- Inherits from: `NSTextFieldDelegate`
- Declared in: `NSTokenField.h`

- `- (nullable NSArray *)tokenField:(NSTokenField *)tokenField completionsForSubstring:(NSString *)substring indexOfToken:(NSInteger)tokenIndex indexOfSelectedItem:(nullable NSInteger *)selectedIndex NS_SWIFT_UI_ACTOR;`
- `- (NSArray *)tokenField:(NSTokenField *)tokenField shouldAddObjects:(NSArray *)tokens atIndex:(NSUInteger)index NS_SWIFT_UI_ACTOR;`
- `- (nullable NSString *)tokenField:(NSTokenField *)tokenField displayStringForRepresentedObject:(id)representedObject NS_SWIFT_UI_ACTOR;`
- `- (nullable NSString *)tokenField:(NSTokenField *)tokenField editingStringForRepresentedObject:(id)representedObject NS_SWIFT_UI_ACTOR;`
- `- (nullable id)tokenField:(NSTokenField *)tokenField representedObjectForEditingString:(NSString *)editingString NS_SWIFT_UI_ACTOR;`
- `- (BOOL)tokenField:(NSTokenField *)tokenField writeRepresentedObjects:(NSArray *)objects toPasteboard:(NSPasteboard *)pboard NS_SWIFT_UI_ACTOR;`
- `- (nullable NSArray *)tokenField:(NSTokenField *)tokenField readFromPasteboard:(NSPasteboard *)pboard NS_SWIFT_UI_ACTOR;`
- `- (nullable NSMenu *)tokenField:(NSTokenField *)tokenField menuForRepresentedObject:(id)representedObject NS_SWIFT_UI_ACTOR;`
- `- (BOOL)tokenField:(NSTokenField *)tokenField hasMenuForRepresentedObject:(id)representedObject NS_SWIFT_UI_ACTOR;`
- `- (NSTokenStyle)tokenField:(NSTokenField *)tokenField styleForRepresentedObject:(id)representedObject NS_SWIFT_UI_ACTOR;`

## protocol NSToolbarDelegate

```objc
@protocol NSToolbarDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSToolbar.h`

- `- (nullable NSToolbarItem *)toolbar:(NSToolbar *)toolbar itemForItemIdentifier:(NSToolbarItemIdentifier)itemIdentifier willBeInsertedIntoToolbar:(BOOL)flag NS_SWIFT_UI_ACTOR;`
- `- (NSArray<NSToolbarItemIdentifier> *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar NS_SWIFT_UI_ACTOR;`
- `- (NSArray<NSToolbarItemIdentifier> *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar NS_SWIFT_UI_ACTOR;`
- `- (NSArray<NSToolbarItemIdentifier> *)toolbarSelectableItemIdentifiers:(NSToolbar *)toolbar NS_SWIFT_UI_ACTOR;`
- `- (NSSet<NSToolbarItemIdentifier> *)toolbarImmovableItemIdentifiers:(NSToolbar *)toolbar NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(13.0), ios(16.0));`
- `- (BOOL)toolbar:(NSToolbar *)toolbar itemIdentifier:(NSToolbarItemIdentifier)itemIdentifier canBeInsertedAtIndex:(NSInteger)index NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(13.0), ios(16.0));`
- `- (void)toolbarWillAddItem:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)toolbarDidRemoveItem:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`

## protocol NSToolbarItemValidation

```objc
@protocol NSToolbarItemValidation <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSToolbarItem.h`

- `- (BOOL)validateToolbarItem:(NSToolbarItem *)item NS_SWIFT_UI_ACTOR;`

## protocol NSTouchBarDelegate

```objc
@protocol NSTouchBarDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTouchBar.h`

- `- (nullable NSTouchBarItem *)touchBar:(NSTouchBar *)touchBar makeItemForIdentifier:(NSTouchBarItemIdentifier)identifier NS_SWIFT_UI_ACTOR;`

## protocol NSTouchBarProvider

```objc
@protocol NSTouchBarProvider <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSTouchBar.h`

- `@property (strong, readonly, nullable) NSTouchBar *touchBar NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.12.2));`

## protocol NSUserActivityRestoring

```objc
@protocol NSUserActivityRestoring <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSUserActivity.h`

- `- (void)restoreUserActivityState:(NSUserActivity *)userActivity NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.10));`

## protocol NSUserInterfaceCompression

```objc
@protocol NSUserInterfaceCompression
```
- Declared in: `NSUserInterfaceCompression.h`

- `- (void)compressWithPrioritizedCompressionOptions:(NSArray<NSUserInterfaceCompressionOptions *> *)prioritizedOptions;`
- `- (NSSize)minimumSizeWithPrioritizedCompressionOptions:(NSArray<NSUserInterfaceCompressionOptions *> *)prioritizedOptions;`
- `@property (readonly, copy) NSUserInterfaceCompressionOptions *activeCompressionOptions;`

## protocol NSUserInterfaceItemIdentification

```objc
@protocol NSUserInterfaceItemIdentification
```
- Declared in: `NSUserInterfaceItemIdentification.h`

- `@property (nullable, copy) NSUserInterfaceItemIdentifier identifier;`

## protocol NSUserInterfaceItemSearching

```objc
@protocol NSUserInterfaceItemSearching <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSUserInterfaceItemSearching.h`

- `- (void)searchForItemsWithSearchString:(NSString *)searchString resultLimit:(NSInteger)resultLimit matchedItemHandler:(void (^)(NSArray *items))handleMatchedItems;`
- `- (NSArray<NSString *> *)localizedTitlesForItem:(id)item;`
- `- (void)performActionForItem:(id)item;`
- `- (void)showAllHelpTopicsForSearchString:(NSString *)searchString;`

## protocol NSUserInterfaceValidations

```objc
@protocol NSUserInterfaceValidations
```
- Declared in: `NSUserInterfaceValidation.h`

- `- (BOOL)validateUserInterfaceItem:(id <NSValidatedUserInterfaceItem>)item NS_SWIFT_UI_ACTOR;`

## protocol NSValidatedUserInterfaceItem

```objc
@protocol NSValidatedUserInterfaceItem
```
- Declared in: `NSUserInterfaceValidation.h`

- `@property (readonly, nullable) SEL action NS_SWIFT_UI_ACTOR;`
- `@property (readonly) NSInteger tag NS_SWIFT_UI_ACTOR;`

## protocol NSViewContentSelectionInfo

```objc
@protocol NSViewContentSelectionInfo <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSView.h`

- `@property (readonly) NSRect selectionAnchorRect API_AVAILABLE(macos(15.0));`

## protocol NSViewControllerPresentationAnimator

```objc
@protocol NSViewControllerPresentationAnimator <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSViewController.h`

- `- (void)animatePresentationOfViewController:(NSViewController *)viewController fromViewController:(NSViewController *)fromViewController NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.10));`
- `- (void)animateDismissalOfViewController:(NSViewController *)viewController fromViewController:(NSViewController *)fromViewController NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.10));`

## protocol NSViewLayerContentScaleDelegate

```objc
@protocol NSViewLayerContentScaleDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSView.h`

- `- (BOOL)layer:(CALayer *)layer shouldInheritContentsScale:(CGFloat)newScale fromWindow:(NSWindow *)window NS_SWIFT_NONISOLATED API_AVAILABLE(macos(10.7));`

## protocol NSViewToolTipOwner

```objc
@protocol NSViewToolTipOwner <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSView.h`

- `- (NSString *)view:(NSView *)view stringForToolTip:(NSToolTipTag)tag point:(NSPoint)point userData:(nullable void *)data NS_SWIFT_UI_ACTOR;`

## protocol NSWindowDelegate

```objc
@protocol NSWindowDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSWindow.h`

- `- (BOOL)windowShouldClose:(NSWindow *)sender NS_SWIFT_UI_ACTOR;`
- `- (nullable id)windowWillReturnFieldEditor:(NSWindow *)sender toObject:(nullable id)client NS_SWIFT_UI_ACTOR;`
- `- (NSSize)windowWillResize:(NSWindow *)sender toSize:(NSSize)frameSize NS_SWIFT_UI_ACTOR;`
- `- (NSRect)windowWillUseStandardFrame:(NSWindow *)window defaultFrame:(NSRect)newFrame NS_SWIFT_UI_ACTOR;`
- `- (BOOL)windowShouldZoom:(NSWindow *)window toFrame:(NSRect)newFrame NS_SWIFT_UI_ACTOR;`
- `- (nullable NSUndoManager *)windowWillReturnUndoManager:(NSWindow *)window NS_SWIFT_UI_ACTOR;`
- `- (NSRect)window:(NSWindow *)window willPositionSheet:(NSWindow *)sheet usingRect:(NSRect)rect NS_SWIFT_UI_ACTOR;`
- `- (BOOL)window:(NSWindow *)window shouldPopUpDocumentPathMenu:(NSMenu *)menu NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (BOOL)window:(NSWindow *)window shouldDragDocumentWithEvent:(NSEvent *)event from:(NSPoint)dragImageLocation withPasteboard:(NSPasteboard *)pasteboard NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.5));`
- `- (NSSize)window:(NSWindow *)window willUseFullScreenContentSize:(NSSize)proposedSize NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (NSApplicationPresentationOptions)window:(NSWindow *)window willUseFullScreenPresentationOptions:(NSApplicationPresentationOptions)proposedOptions NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (nullable NSArray<NSWindow *> *)customWindowsToEnterFullScreenForWindow:(NSWindow *)window NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)window:(NSWindow *)window startCustomAnimationToEnterFullScreenWithDuration:(NSTimeInterval)duration NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)windowDidFailToEnterFullScreen:(NSWindow *)window NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (nullable NSArray<NSWindow *> *)customWindowsToExitFullScreenForWindow:(NSWindow *)window NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)window:(NSWindow *)window startCustomAnimationToExitFullScreenWithDuration:(NSTimeInterval)duration NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (nullable NSArray<NSWindow *> *)customWindowsToEnterFullScreenForWindow:(NSWindow *)window onScreen:(NSScreen *)screen NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.9));`
- `- (void)window:(NSWindow *)window startCustomAnimationToEnterFullScreenOnScreen:(NSScreen *)screen withDuration:(NSTimeInterval)duration NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.9));`
- `- (void)windowDidFailToExitFullScreen:(NSWindow *)window NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (NSSize)window:(NSWindow *)window willResizeForVersionBrowserWithMaxPreferredSize:(NSSize)maxPreferredFrameSize maxAllowedSize:(NSSize)maxAllowedFrameSize NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)window:(NSWindow *)window willEncodeRestorableState:(NSCoder *)state NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)window:(NSWindow *)window didDecodeRestorableState:(NSCoder *)state NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (NSArray<id<NSPreviewRepresentableActivityItem>> *_Nullable)previewRepresentableActivityItemsForWindow:(NSWindow *)window NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(13.2)) API_UNAVAILABLE(ios);`
- `- (nullable NSWindow *)windowForSharingRequestFromWindow:(NSWindow *)window NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(15.0));`
- `- (void)windowDidResize:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowDidExpose:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowWillMove:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowDidMove:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowDidBecomeKey:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowDidResignKey:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowDidBecomeMain:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowDidResignMain:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowWillClose:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowWillMiniaturize:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowDidMiniaturize:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowDidDeminiaturize:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowDidUpdate:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowDidChangeScreen:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowDidChangeScreenProfile:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowDidChangeBackingProperties:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)windowWillBeginSheet:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowDidEndSheet:(NSNotification *)notification NS_SWIFT_UI_ACTOR;`
- `- (void)windowWillStartLiveResize:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (void)windowDidEndLiveResize:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.6));`
- `- (void)windowWillEnterFullScreen:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)windowDidEnterFullScreen:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)windowWillExitFullScreen:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)windowDidExitFullScreen:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)windowWillEnterVersionBrowser:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)windowDidEnterVersionBrowser:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)windowWillExitVersionBrowser:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)windowDidExitVersionBrowser:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`
- `- (void)windowDidChangeOcclusionState:(NSNotification *)notification NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.9));`

## protocol NSWindowRestoration

```objc
@protocol NSWindowRestoration <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSWindowRestoration.h`

- `+ (void)restoreWindowWithIdentifier:(NSUserInterfaceItemIdentifier)identifier state:(NSCoder *)state completionHandler:(void (^)(NSWindow * _Nullable, NSError * _Nullable))completionHandler NS_SWIFT_UI_ACTOR API_AVAILABLE(macos(10.7));`

## protocol NSWritingToolsCoordinatorDelegate

```objc
@protocol NSWritingToolsCoordinatorDelegate <NSObject>
```
- Inherits from: `NSObject`
- Declared in: `NSWritingToolsCoordinator.h`

- `- (void)writingToolsCoordinator:(NSWritingToolsCoordinator *)writingToolsCoordinator requestsContextsForScope:(NSWritingToolsCoordinatorContextScope)scope completion:(void(^)(NSArray<NSWritingToolsCoordinatorContext *> *))completion NS_SWIFT_ASYNC_NAME(writingToolsCoordinator(_:contextsFor:));`
- `- (void)writingToolsCoordinator:(NSWritingToolsCoordinator *)writingToolsCoordinator replaceRange:(NSRange)range inContext:(NSWritingToolsCoordinatorContext *)context proposedText:(NSAttributedString *)replacementText reason:(NSWritingToolsCoordinatorTextReplacementReason)reason animationParameters:(NSWritingToolsCoordinatorAnimationParameters *__nullable)animationParameters completion:(void(^)(NSAttributedString *__nullable attributedString))completion;`
- `- (void)writingToolsCoordinator:(NSWritingToolsCoordinator *)writingToolsCoordinator selectRanges:(NSArray<NSValue * > *)ranges inContext:(NSWritingToolsCoordinatorContext *)context completion:(void(^)(void))completion NS_SWIFT_NAME(writingToolsCoordinator(_:select:in:completion:));`
- `- (void)writingToolsCoordinator:(NSWritingToolsCoordinator *)writingToolsCoordinator requestsBoundingBezierPathsForRange:(NSRange)range inContext:(NSWritingToolsCoordinatorContext *)context completion:(void(^)(NSArray<NSBezierPath *> *bezierPaths))completion NS_SWIFT_ASYNC_NAME(writingToolsCoordinator(_:boundingBezierPathsFor:context:));`
- `- (void)writingToolsCoordinator:(NSWritingToolsCoordinator *)writingToolsCoordinator requestsUnderlinePathsForRange:(NSRange)range inContext:(NSWritingToolsCoordinatorContext *)context completion:(void(^)(NSArray<NSBezierPath *> *bezierPaths))completion NS_SWIFT_ASYNC_NAME(writingToolsCoordinator(_:underlinePathsFor:context:));`
- `- (void)writingToolsCoordinator:(NSWritingToolsCoordinator *)writingToolsCoordinator prepareForTextAnimation:(NSWritingToolsCoordinatorTextAnimation)textAnimation forRange:(NSRange)range inContext:(NSWritingToolsCoordinatorContext *)context completion:(void(^)(void))completion;`
- `- (void)writingToolsCoordinator:(NSWritingToolsCoordinator *)writingToolsCoordinator requestsPreviewForTextAnimation:(NSWritingToolsCoordinatorTextAnimation)textAnimation ofRange:(NSRange)range inContext:(NSWritingToolsCoordinatorContext *)context completion:(void(^)(NSArray<NSTextPreview *> * _Nullable textPreviews))completion NS_SWIFT_ASYNC_NAME(writingToolsCoordinator(_:previewFor:range:context:));`
- `- (void)writingToolsCoordinator:(NSWritingToolsCoordinator *)writingToolsCoordinator requestsPreviewForRect:(NSRect)rect inContext:(NSWritingToolsCoordinatorContext *)context completion:(void(^)(NSTextPreview * _Nullable textPreview))completion NS_SWIFT_ASYNC_NAME(writingToolsCoordinator(_:previewFor:context:));`
- `- (void)writingToolsCoordinator:(NSWritingToolsCoordinator *)writingToolsCoordinator finishTextAnimation:(NSWritingToolsCoordinatorTextAnimation)textAnimation forRange:(NSRange)range inContext:(NSWritingToolsCoordinatorContext *)context completion:(void(^)(void))completion;`
- `- (void)writingToolsCoordinator:(NSWritingToolsCoordinator *)writingToolsCoordinator requestsSingleContainerSubrangesOfRange:(NSRange)range inContext:(NSWritingToolsCoordinatorContext *)context completion:(void(^)(NSArray<NSValue *> *))completion NS_SWIFT_ASYNC_NAME(writingToolsCoordinator(_:singleContainerSubrangesOf:in:));`
- `- (void)writingToolsCoordinator:(NSWritingToolsCoordinator *)writingToolsCoordinator requestsDecorationContainerViewForRange:(NSRange)range inContext:(NSWritingToolsCoordinatorContext *)context completion:(void(^)(NSView *))completion NS_SWIFT_ASYNC_NAME(writingToolsCoordinator(_:decorationContainerViewFor:in:));`
- `- (void)writingToolsCoordinator:(NSWritingToolsCoordinator *)writingToolsCoordinator willChangeToState:(NSWritingToolsCoordinatorState)newState completion:(void(^)(void))completion;`
- `- (void)writingToolsCoordinator:(NSWritingToolsCoordinator *)writingToolsCoordinator requestsRangeInContextWithIdentifierForPoint:(NSPoint)point completion:(void(^)(NSRange range, NSUUID *contextID))completion API_DEPRECATED("In macOS 15.4 and later, NSWritingToolsCoordinator automatically determines the location of the character at the specified point in your view's coordinate system and no longer calls this method.", macos(15.2, 15.4)) NS_SWIFT_ASYNC_NAME(writingToolsCoordinator(_:rangeInContextWithIdentifierFor:));`
