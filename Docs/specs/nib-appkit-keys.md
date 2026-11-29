# AppKit object key schema in modern compiled nibs — facts-only specification

Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)). Sources: host compiled `.nib` files on macOS 26.0 (25A354), Apple Silicon arm64, under `/System/Library/CoreServices/Finder.app`, `/System/Applications`, `/System/Library/Frameworks`, `/System/Library/PrivateFrameworks` and `/Applications`, read with a byte-walking parser kept outside the repo (`re/R1/dump_nib.py`, `re/R3/analyze_keys.py`); the Mothers Ruin Software write-up *Archaeology — UIKit NIB Archives* (<https://www.mothersruin.com/software/Archaeology/reverse/uinib.html>), read, not copied; host probes through the public `NSKeyedArchiver` and AppKit configuration APIs (`re/R3/flagsprobe.m`, `flagsprobe2.m`, `flagsprobe3.m`, `enumcheck.m`, kept outside the repo); the macOS SDK headers `NSText.h`, `NSView.h`, `NSWindow.h`, `NSEvent.h`, `NSButtonCell.h`, `NSColorSpace.h`; and this repository's `Docs/specs/nib-archive.md` (R1) for the container layout and type-code table. Contains no Apple code.

Method: black-box observation of host files, public-API host probes and SDK header comparison. No disassembly, no Ghidra and no reverse-engineering tool was used for this item. Evidence key: **H** = byte observation of a host `.nib` file; **P** = controlled host probe that configured an object through public AppKit API, archived it with `NSKeyedArchiver` and compared the resulting keyed archive; **SDK** = macOS SDK header; **W** = public third-party format write-up; **D** = host decode/`NSNib` observation recorded in `nib-archive.md`. Type codes (0 int8, 1 int16, 2 int32, 3 int64, 4 false, 5 true, 6 float, 7 double, 8 bytes, 9 nil, 10 reference) and the VInt32 encoding are defined in `nib-archive.md` §1.2 and §1.5; they are not repeated here. Integer values below are reported as the signed values carried by their type code; where bit positions are discussed they are computed on the unsigned 32-bit representation.

## 1. Scope and corpus

The corpus is every file whose name ends in `.nib` and whose first ten bytes are `NIBArchive` under the five root directories listed above: 6,200 `.nib` files inspected, 4,993 NIBArchive files parsed, 1,658,885 object entries, 243 distinct class names (H). All counts in section 2 are per **archive**, out of N = 4,993; a class heading also gives the number of archives containing that class and the number of object instances of it. A key can occur more than once in one object, so per-key object-instance counts are not given here. Binary-property-list `keyedobjects.nib` files are a different container (R1 §2) and are excluded.

The corpus has `formatVersion` 1 in all 4,993 archives; `coderVersion` 10 in 4,985 and 9 in 8 (H). These counts supersede the smaller sample in `nib-archive.md` §4.

## 2. Per-class key tables

Each row gives the key name as it appears in the archive's key-name table, the stored type code(s) with occurrence counts, the number of archives containing the key, and the observed payload. Reference payloads name the class of the referenced object resolved through the objects and class-name tables (H). Rect, size, point, edge-inset and colour-component values are stored as a `NSString` reference or as a code-8 bytes payload; the spec records only what was observed, not how the implementer should parse that text.

#### NSObject — present in 4993/4993 archives, 4993 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `IB.objectdata` | reference (4904) | 4904 | targets NSIBObjectData (4904) | H |
| `IB.systemFontUpdateVersion` | int8 (4904) | 4904 | ints 1 | H |
| `UINibTopLevelObjectsKey` | reference (89) | 89 | targets NSArray (89) | H |
| `UINibObjectsKey` | reference (89) | 89 | targets NSArray (89) | H |
| `UINibConnectionsKey` | reference (89) | 89 | targets NSArray (89) | H |
| `UINibVisibleWindowsKey` | reference (89) | 89 | targets NSArray (89) | H |
| `UINibAccessibilityConfigurationsKey` | reference (89) | 89 | targets NSArray (89) | H |
| `UINibTraitStorageListsKey` | reference (89) | 89 | targets NSArray (89) | H |
| `UINibKeyValuePairsKey` | reference (89) | 89 | targets NSArray (89) | H |
| `IBUINibLNEVersionKey` | int8 (41) | 41 | ints 1 | H |

#### NSIBObjectData — present in 4904/4993 archives, 4904 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSRoot` | reference (4904) | 4904 | targets NSCustomObject (4904) | H |
| `NSVisibleWindows` | reference (4904) | 4904 | targets NSMutableSet (4904) | H |
| `NSConnections` | reference (4904) | 4904 | targets NSMutableArray (4904) | H |
| `NSObjectsKeys` | reference (4904) | 4904 | targets NSArray (4904) | H |
| `NSObjectsValues` | reference (4904) | 4904 | targets NSArray (4904) | H |
| `NSOidsKeys` | reference (4904) | 4904 | targets NSArray (4904) | H |
| `NSOidsValues` | reference (4904) | 4904 | targets NSArray (4904) | H |
| `NSAccessibilityConnectors` | reference (4904) | 4904 | targets NSMutableArray (4904) | H |
| `NSAccessibilityOidsKeys` | reference (4904) | 4904 | targets NSArray (4904) | H |
| `NSAccessibilityOidsValues` | reference (4904) | 4904 | targets NSArray (4904) | H |

#### NSCustomObject — present in 4904/4993 archives, 10807 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSClassName` | reference (10807) | 4904 | targets NSString (10807) | H |
| `IBClassReference` | reference (8495) | 3888 | targets IBClassReference (8495) | H |
| `IBMainMenu` | reference (5) | 5 | targets NSMenu (5) | H |

#### NSWindowTemplate — present in 1957/4993 archives, 2711 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSWindowBacking` | int8 (2711) | 1957 | ints 2 | H |
| `NSWindowRect` | reference (2711) | 1957 | targets NSString (2711) | H |
| `NSWTFlags` | int32 (2299), int64 (407), int8 (5) | 1957 | ints 27 distinct, min -1610612736, max 1618481152 | H |
| `NSWindowTitle` | reference (2711) | 1957 | targets NSString (1525), NSLocalizableString (1185), NSMutableString (1) | H |
| `NSWindowSubtitle` | nil (63), reference (2648) | 1957 | targets NSString (2648); nil 63 | H |
| `NSWindowClass` | reference (2711) | 1957 | targets NSString (2710), NSMutableString (1) | H |
| `NSViewClass` | nil (2683), reference (28) | 1957 | targets NSToolbar (23), NSMutableString (3), NSClassSwapper (2); nil 2683 | H |
| `NSUserInterfaceItemIdentifier` | nil (2602), reference (109) | 1957 | targets NSString (109); nil 2602 | H |
| `NSWindowView` | reference (2711) | 1957 | targets NSView (2642), NSClassSwapper (68), NSVisualEffectView (1) | H |
| `NSScreenRect` | reference (2711) | 1957 | targets NSString (2711) | H |
| `NSWindowIsRestorable` | false (401), true (2310) | 1957 | true 2310; false 401 | H |
| `NSMaxSize` | reference (2686) | 1937 | targets NSString (2686) | H |
| `NSMinFullScreenContentSize` | reference (2640) | 1886 | targets NSString (2640) | H |
| `NSMaxFullScreenContentSize` | reference (2640) | 1886 | targets NSString (2640) | H |
| `NSWindowStyleMask` | int16 (36), int32 (48), int8 (2545) | 1878 | ints 26 distinct, min 1, max 32897 | H |
| `NSWindowContentMinSize` | reference (1141) | 655 | targets NSString (1141) | H |
| `NSMinSize` | reference (1122) | 639 | targets NSString (1122) | H |
| `IBClassReference` | reference (1242) | 605 | targets IBClassReference (1242) | H |
| `NSFrameAutosaveName` | reference (670) | 361 | targets NSString (670) | H |
| `NSWindowCollectionBehavior` | int16 (210), int8 (10) | 146 | ints 15 distinct, min 1, max 4608 | H |
| `NSWindowContentMaxSize` | reference (109) | 105 | targets NSString (109) | H |
| `NSTitlebarAppearsTransparent` | true (54) | 53 | true 54 | H |
| `NSWindowTitleVisibility` | int8 (53) | 50 | ints 1 | H |
| `NSWindowTabbingMode` | int8 (47) | 45 | ints 2 | H |
| `NSWindowToolbarStyle` | int8 (36) | 32 | ints 1, 2, 3 | H |
| `NSWindowAnimationBehavior` | int8 (19) | 19 | ints 2, 3, 4, 5 | H |
| `NSAutorecalculatesContentBorderThicknessMinY` | false (10) | 10 | false 10 | H |
| `NSContentBorderThicknessMinY` | double (9) | 9 | double e.g. 24.0, 32.0, 35.0 | H |
| `NSWindowAllowNontitledResizable` | true (8) | 8 | true 8 | H |
| `NSTitlebarSeparatorStyle` | int8 (5) | 5 | ints 1 | H |
| `NSAppearance` | reference (5) | 5 | targets NSAppearance (5) | H |
| `NSAutorecalculatesContentBorderThicknessMaxY` | false (3) | 3 | false 3 | H |
| `NSWindowTabbingIdentifier` | reference (1) | 1 | targets NSString (1) | H |

#### NSView — present in 2672/4993 archives, 7498 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSNextResponder` | nil (4424), reference (3074) | 2672 | targets NSBox (1886), NSTabView (804), NSClassSwapper (169), NSStackView (82); nil 4424 | H |
| `NSNibTouchBar` | nil (7498) | 2672 | nil 7498 | H |
| `NSViewWantsBestResolutionOpenGLSurface` | true (7498) | 2672 | true 7498 | H |
| `IBNSSafeAreaLayoutGuide` | nil (7488), reference (10) | 2672 | targets IBNSViewAutolayoutGuide (10); nil 7488 | H |
| `IBNSLayoutMarginsGuide` | nil (7488), reference (10) | 2672 | targets IBNSViewAutolayoutGuide (10); nil 7488 | H |
| `IBNSClipsToBounds` | int8 (7498) | 2672 | ints 0 | H |
| `NSvFlags` | int16 (7458), int64 (4), int8 (25) | 2662 | ints 12, 256, 268, 274, 280 | H |
| `NSSubviews` | reference (6603) | 2446 | targets NSMutableArray (6603) | H |
| `NSFrameSize` | reference (5164) | 2353 | targets NSString (5164) | H |
| `NSViewConstraints` | reference (2797) | 1739 | targets NSArray (2797) | H |
| `NSSuperview` | reference (3078) | 1196 | targets NSBox (1890), NSTabView (804), NSClassSwapper (169), NSStackView (82) | H |
| `NSFrame` | reference (2334) | 725 | targets NSString (2334) | H |
| `NSNextKeyView` | reference (1151) | 557 | targets NSTextField (546), NSTabView (224), NSButton (101), NSMatrix (66) | H |
| `NSDoNotTranslateAutoresizingMask` | true (288) | 194 | true 288 | H |
| `NSViewIsLayerTreeHost` | true (151) | 145 | true 151 | H |
| `NSViewClipsToBoundsKeyName` | true (49) | 47 | true 49 | H |
| `NSHuggingPriority` | reference (36) | 26 | targets NSString (36) | H |
| `NSAntiCompressionPriority` | reference (23) | 16 | targets NSString (23) | H |
| `NSReuseIdentifierKey` | reference (23) | 15 | targets NSString (23) | H |
| `NSViewLayoutGuides` | reference (9) | 7 | targets NSArray (9) | H |
| `NSAppearance` | reference (5) | 5 | targets NSAppearance (5) | H |

#### NSMenu — present in 1627/4993 archives, 6412 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSTitle` | reference (6412) | 1627 | targets NSString (4004), NSLocalizableString (2407), NSMutableString (1) | H |
| `NSMenuItems` | reference (6412) | 1627 | targets NSMutableArray (6412) | H |
| `NSMenuFont` | reference (328) | 328 | targets NSFont (328) | H |
| `NSNoAutoenable` | true (384) | 197 | true 384 | H |
| `NSName` | reference (623) | 131 | targets NSString (623) | H |
| `NSMenuExcludeMarkColumn` | true (5) | 3 | true 5 | H |
| `NSMenuIdentifier` | reference (5) | 2 | targets NSString (5) | H |

#### NSMenuItem — present in 1095/4993 archives, 25940 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSTitle` | reference (25940) | 1095 | targets NSString (15435), NSLocalizableString (10505) | H |
| `NSKeyEquiv` | reference (25940) | 1095 | targets NSString (25940) | H |
| `NSMnemonicLoc` | int32 (25940) | 1095 | ints 2147483647 | H |
| `NSOnImage` | reference (25940) | 1095 | targets NSCustomResource (25743), NSImage (197) | H |
| `NSMixedImage` | reference (25940) | 1095 | targets NSCustomResource (25743), NSImage (197) | H |
| `NSAllowsKeyEquivalentLocalization` | false (1), true (25935) | 1094 | true 25935; false 1 | H |
| `NSAllowsKeyEquivalentMirroring` | false (9), true (25927) | 1094 | true 25927; false 9 | H |
| `NSMenu` | reference (25856) | 1083 | targets NSMenu (25347), NSClassSwapper (509) | H |
| `NSHiddenInRepresentation` | false (24877) | 1046 | false 24877 | H |
| `NSAction` | reference (9745) | 948 | targets NSString (9745) | H |
| `NSTarget` | reference (9742) | 948 | targets NSPopUpButtonCell (7401), NSMenu (2080), NSClassSwapper (261) | H |
| `NSKeyEquivModMask` | int32 (16079) | 847 | ints 524288, 1048576, 1179648, 1310720, 1572864, 1703936, 1835008 | H |
| `NSState` | int64 (49), int8 (1714) | 598 | ints 1 | H |
| `NSTag` | int16 (1086), int32 (243), int64 (206), int8 (4658) | 516 | ints 133 distinct, min -1, max 1920365172 | H |
| `NSIsDisabled` | true (3616) | 422 | true 3616 | H |
| `NSIsSeparator` | true (3392) | 416 | true 3392 | H |
| `NSSubmenu` | reference (2127) | 182 | targets NSMenu (2080), NSClassSwapper (47) | H |
| `NSIsHidden` | true (464) | 148 | true 464 | H |
| `NSImage` | reference (219) | 67 | targets NSCustomResource (219) | H |
| `NSIsAlternate` | true (222) | 49 | true 222 | H |
| `NSMenuItemIdentifier` | reference (546) | 27 | targets NSString (546) | H |
| `NSHasActionImage` | true (870) | 26 | true 870 | H |
| `NSActionImage` | reference (870) | 26 | targets NSCustomResource (870) | H |
| `NSAttributedTitle` | reference (27) | 13 | targets NSAttributedString (27) | H |
| `NSKEAllowedWhenHidden` | true (65) | 11 | true 65 | H |
| `NSAllowedForLimitedAppMode` | true (16) | 8 | true 16 | H |
| `NSIndent` | int8 (13) | 4 | ints 1 | H |
| `NSRepObject` | reference (48) | 2 | targets NSNumber (36), NSKeyPathExpression (12) | H |
| `NSOffImage` | reference (1) | 1 | targets NSCustomResource (1) | H |

#### NSButton — present in 2669/4993 archives, 14783 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSNextResponder` | nil (106), reference (14677) | 2669 | targets NSView (9316), NSCustomView (3950), NSStackView (713), NSClassSwapper (627); nil 106 | H |
| `NSNibTouchBar` | nil (14783) | 2669 | nil 14783 | H |
| `NSvFlags` | int16 (14515), int64 (261), int8 (7) | 2669 | ints -2147483380, 268 | H |
| `NSViewWantsBestResolutionOpenGLSurface` | true (14783) | 2669 | true 14783 | H |
| `IBNSSafeAreaLayoutGuide` | nil (14783) | 2669 | nil 14783 | H |
| `IBNSLayoutMarginsGuide` | nil (14783) | 2669 | nil 14783 | H |
| `IBNSClipsToBounds` | int8 (14783) | 2669 | ints 0 | H |
| `NSEnabled` | true (14783) | 2669 | true 14783 | H |
| `NSCell` | reference (14783) | 2669 | targets NSButtonCell (14601), NSClassSwapper (182) | H |
| `NSAllowsLogicalLayoutDirection` | false (7353), true (7430) | 2669 | true 7430; false 7353 | H |
| `NSControlSize` | int8 (14783) | 2669 | ints 0, 1, 2 | H |
| `NSControlContinuous` | false (14782), true (1) | 2669 | true 1; false 14782 | H |
| `NSControlRefusesFirstResponder` | false (14758), true (25) | 2669 | true 25; false 14758 | H |
| `NSControlUsesSingleLineMode` | false (14783) | 2669 | false 14783 | H |
| `NSControlTextAlignment` | int8 (14783) | 2669 | ints 0, 1, 2, 4 | H |
| `NSControlLineBreakMode` | int8 (14783) | 2669 | ints 0, 1, 2, 4, 5 | H |
| `NSControlWritingDirection` | int64 (14783) | 2669 | ints -1 | H |
| `NSControlSendActionMask` | int32 (1), int8 (14782) | 2669 | ints 4 | H |
| `NSSuperview` | reference (14677) | 2653 | targets NSView (9316), NSCustomView (3950), NSStackView (713), NSClassSwapper (627) | H |
| `NSFrame` | reference (14666) | 2649 | targets NSString (14666) | H |
| `IBNSShadowedSymbolConfiguration` | nil (14217), reference (5) | 2580 | targets IBNSImageSymbolConfiguration (5); nil 14217 | H |
| `NSDoNotTranslateAutoresizingMask` | true (7843) | 1911 | true 7843 | H |
| `NSControlSize2` | int8 (10819) | 1563 | ints 0, 1, 3 | H |
| `NSHuggingPriority` | reference (2979) | 953 | targets NSString (2979) | H |
| `NSViewConstraints` | reference (2098) | 902 | targets NSArray (2098) | H |
| `NSNextKeyView` | nil (9), reference (1146) | 384 | targets NSButton (492), NSTextField (267), NSTabView (149), NSBox (92); nil 9 | H |
| `NSTag` | int16 (51), int64 (25), int8 (639) | 274 | ints 52 distinct, min -27, max 10201 | H |
| `NSReuseIdentifierKey` | reference (485) | 246 | targets NSString (485) | H |
| `NSAntiCompressionPriority` | reference (582) | 243 | targets NSString (582) | H |
| `NSFrameSize` | reference (117) | 67 | targets NSString (117) | H |
| `NSControlSizeExtraLarge` | false (97) | 42 | false 97 | H |
| `NSSubviews` | reference (178) | 29 | targets NSMutableArray (178) | H |
| `NSViewIsLayerTreeHost` | true (41) | 22 | true 41 | H |
| `NSControlAllowsExpansionToolTips` | true (22) | 7 | true 22 | H |
| `NSViewAlphaValue` | double (10) | 7 | double e.g. 0.5000000000000001, 0.5976056338028167, 0.735 | H |
| `NSViewShadow` | reference (5) | 5 | targets NSShadow (5) | H |
| `NSDragTypes` | reference (3) | 2 | targets NSMutableSet (3) | H |

#### NSButtonCell — present in 3011/4993 archives, 19636 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSCellFlags` | int32 (13813), int64 (5636), int8 (187) | 3011 | ints -2147483648, -2080374784, -2080374720, -2079326144, 0, 67108864, 67108928 | H |
| `NSCellFlags2` | int16 (58), int32 (12806), int8 (6772) | 3011 | ints 16 distinct, min 0, max 268697600 | H |
| `NSContents` | reference (19449) | 3011 | targets NSString (11597), NSLocalizableString (7852) | H |
| `NSButtonFlags` | int32 (9985), int64 (9651) | 3011 | ints 20 distinct, min -2046803968, max 1212174592 | H |
| `NSButtonFlags2` | int16 (6941), int32 (131), int8 (12564) | 3011 | ints 20 distinct, min 0, max 268435585 | H |
| `NSKeyEquivalent` | reference (19139) | 3011 | targets NSString (19133), NSMutableString (6) | H |
| `NSPeriodicDelay` | int16 (19636) | 3011 | ints 400 | H |
| `NSPeriodicInterval` | int8 (19636) | 3011 | ints 75 | H |
| `NSAuxButtonType` | int64 (173), int8 (19463) | 3011 | ints 0, 2, 3, 4, 5, 6, 7 | H |
| `NSSupport` | reference (19262) | 2979 | targets NSFont (19262) | H |
| `NSAlternateContents` | reference (19245) | 2979 | targets NSString (19225), NSLocalizableString (20) | H |
| `NSControlView` | nil (2), reference (16131) | 2952 | targets NSButton (14601), NSClassSwapper (870), NSMatrix (496), NSSearchField (128); nil 2 | H |
| `NSBezelStyle` | int8 (18821) | 2889 | ints 11 distinct, min 0, max 15 | H |
| `NSControlSize2` | int8 (14934) | 1818 | ints 0, 1, 3 | H |
| `NSAlternateImage` | reference (9133) | 1625 | targets NSButtonImageSource (9081), NSCustomResource (51), NSImage (1) | H |
| `NSNormalImage` | reference (2239) | 654 | targets NSCustomResource (1884), NSImage (355) | H |
| `NSTag` | int16 (52), int32 (369), int64 (111), int8 (1651) | 491 | ints 23 distinct, min -1, max 1399156324 | H |
| `NSCellIdentifier` | reference (524) | 250 | targets NSString (524) | H |
| `NSAction` | reference (374) | 114 | targets NSString (374) | H |
| `NSTarget` | reference (374) | 114 | targets NSSearchFieldCell (346), NSClassSwapper (28) | H |
| `NSAccessibilityOverriddenAttributes` | reference (187) | 114 | targets NSMutableArray (187) | H |
| `NSContentTintColor` | reference (171) | 69 | targets NSColor (171) | H |
| `NSControlSizeExtraLarge` | false (95) | 42 | false 95 | H |
| `NSBezelTintColor` | reference (33) | 24 | targets NSColor (33) | H |
| `NSImageSymbolConfiguration` | reference (8) | 8 | targets NSImageSymbolConfiguration (8) | H |
| `NSIsSpringLoaded` | true (3) | 2 | true 3 | H |

#### NSTextField — present in 3687/4993 archives, 27321 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSNextResponder` | nil (144), reference (27177) | 3687 | targets NSView (14452), NSCustomView (9907), NSClassSwapper (1274), NSStackView (773); nil 144 | H |
| `NSNibTouchBar` | nil (27321) | 3687 | nil 27321 | H |
| `NSvFlags` | int16 (26893), int64 (407), int8 (21) | 3687 | ints -2147483380, 12, 266, 268 | H |
| `NSViewWantsBestResolutionOpenGLSurface` | true (27321) | 3687 | true 27321 | H |
| `IBNSSafeAreaLayoutGuide` | nil (27321) | 3687 | nil 27321 | H |
| `IBNSLayoutMarginsGuide` | nil (27321) | 3687 | nil 27321 | H |
| `IBNSClipsToBounds` | int8 (27321) | 3687 | ints 0 | H |
| `NSEnabled` | true (27321) | 3687 | true 27321 | H |
| `NSCell` | reference (27321) | 3687 | targets NSTextFieldCell (27204), NSClassSwapper (117) | H |
| `NSAllowsLogicalLayoutDirection` | false (16394), true (10927) | 3687 | true 10927; false 16394 | H |
| `NSControlSize` | int8 (27321) | 3687 | ints 0, 1, 2 | H |
| `NSControlContinuous` | false (27222), true (99) | 3687 | true 99; false 27222 | H |
| `NSControlRefusesFirstResponder` | false (27258), true (63) | 3687 | true 63; false 27258 | H |
| `NSControlUsesSingleLineMode` | false (26153), true (1168) | 3687 | true 1168; false 26153 | H |
| `NSControlTextAlignment` | int8 (27321) | 3687 | ints 0, 1, 2, 3, 4 | H |
| `NSControlLineBreakMode` | int8 (27321) | 3687 | ints 0, 1, 2, 4, 5 | H |
| `NSControlWritingDirection` | int64 (27309), int8 (12) | 3687 | ints -1 | H |
| `NSControlSendActionMask` | int32 (99), int8 (27222) | 3687 | ints 4, 65540 | H |
| `NSTextFieldAlignmentRectInsetsVersion` | int8 (27321) | 3687 | ints 2 | H |
| `NSSuperview` | nil (6), reference (27177) | 3676 | targets NSView (14452), NSCustomView (9907), NSClassSwapper (1274), NSStackView (773); nil 6 | H |
| `NSFrame` | reference (26963) | 3657 | targets NSString (26963) | H |
| `NSAllowsWritingTools` | true (12236) | 2332 | true 12236 | H |
| `NSTextFieldAllowsWritingToolsAffordance` | false (11981) | 2324 | false 11981 | H |
| `NSDoNotTranslateAutoresizingMask` | true (11288) | 2233 | true 11288 | H |
| `NSControlSize2` | int8 (20303) | 2232 | ints 0, 1, 2, 3 | H |
| `NSAntiCompressionPriority` | reference (5077) | 1609 | targets NSString (5077) | H |
| `NS.resolvesNaturalAlignmentWithBaseWritingDirection` | false (7045) | 1474 | false 7045 | H |
| `NSHuggingPriority` | reference (5008) | 1344 | targets NSString (5008) | H |
| `NSViewConstraints` | reference (2346) | 981 | targets NSArray (2346) | H |
| `NSNextKeyView` | nil (7), reference (5083) | 877 | targets NSTextField (2441), NSSecureTextField (621), NSPopUpButton (464), NSImageView (454); nil 7 | H |
| `NSPreferredMaxLayoutWidth` | double (1469) | 678 | double e.g. 4.0, 12.0, 18.0, 20.0, 29.0, 36.0, … | H |
| `NSTextFieldLineBreakStrategyVersion` | int8 (1740) | 640 | ints 2 | H |
| `NSLineBreakStrategy` | int32 (1740) | 640 | ints 65535 | H |
| `NSControlAutosetMaxLayoutWidth` | true (954) | 457 | true 954 | H |
| `NSFrameSize` | reference (358) | 188 | targets NSString (358) | H |
| `NSReuseIdentifierKey` | reference (313) | 158 | targets NSString (313) | H |
| `NSControlAllowsExpansionToolTips` | true (253) | 120 | true 253 | H |
| `NSTag` | int16 (7), int64 (1), int8 (330) | 113 | ints 32 distinct, min -1, max 1001 | H |
| `NSViewIsLayerTreeHost` | true (642) | 111 | true 642 | H |
| `NSControlSizeExtraLarge` | false (27) | 19 | false 27 | H |
| `NSSubviews` | reference (24) | 6 | targets NSMutableArray (24) | H |
| `NSViewAlphaValue` | double (2) | 2 | double e.g. 0.75, 0.8 | H |
| `NSViewShadow` | reference (3) | 2 | targets NSShadow (3) | H |
| `NSViewClipsToBoundsKeyName` | true (1) | 1 | true 1 | H |

#### NSTextFieldCell — present in 3959/4993 archives, 33429 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSCellFlags` | int32 (27954), int64 (5475) | 3959 | ints 15 distinct, min -1805647871, max 603979840 | H |
| `NSCellFlags2` | int16 (1134), int32 (31988), int64 (155), int8 (152) | 3959 | ints 72 distinct, min 1024, max 1346638592 | H |
| `NSSupport` | reference (33429) | 3959 | targets NSFont (33429) | H |
| `NSBackgroundColor` | reference (33429) | 3959 | targets NSColor (33429) | H |
| `NSTextColor` | reference (33429) | 3959 | targets NSColor (33429) | H |
| `NSContents` | reference (31384) | 3954 | targets NSString (21080), NSLocalizableString (10159), NSDecimalNumberPlaceholder (86), NSNumber (54) | H |
| `NSControlView` | nil (931), reference (30446) | 3947 | targets NSTextField (27204), NSClassSwapper (1453), NSTableView (1349), NSComboTableView (259); nil 931 | H |
| `NSControlSize2` | int8 (24356) | 2329 | ints 0, 1, 2, 3 | H |
| `NSDrawsBackground` | true (5267) | 1198 | true 5267 | H |
| `NSFormatter` | reference (2432) | 536 | targets NSClassSwapper (1902), NSNumberFormatter (425), NSDateFormatter (97), NSByteCountFormatter (8) | H |
| `NSPlaceholderString` | reference (884) | 449 | targets NSString (670), NSLocalizableString (214) | H |
| `NSCharacterPickerEnabled` | true (1566) | 243 | true 1566 | H |
| `NSCellIdentifier` | reference (376) | 210 | targets NSString (376) | H |
| `NSAutomaticTextCompletionDisabled` | true (141) | 68 | true 141 | H |
| `NSAllowedInputLocales` | reference (111) | 56 | targets NSMutableArray (111) | H |
| `NSTag` | int16 (13), int64 (26), int8 (128) | 51 | ints 25 distinct, min -1, max 4918 | H |
| `NSTextBezelStyle` | int8 (52) | 46 | ints 1 | H |
| `NSControlBorderShape` | int8 (398) | 36 | ints 2 | H |
| `NSControlSizeExtraLarge` | false (41) | 31 | false 41 | H |

#### NSNibOutletConnector — present in 4836/4993 archives, 70171 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSSource` | reference (70171) | 4836 | targets NSCustomObject (54423), NSClassSwapper (6794), NSCustomView (2636), NSTextField (1298) | H |
| `NSDestination` | reference (70171) | 4836 | targets NSTextField (19145), NSButton (11593), NSCustomView (7191), NSClassSwapper (5818) | H |
| `NSLabel` | reference (70171) | 4836 | targets NSString (70171) | H |
| `NSChildControllerCreationSelectorName` | nil (70086) | 4835 | nil 70086 | H |

#### NSNibControlConnector — present in 2926/4993 archives, 27719 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSSource` | reference (27719) | 2926 | targets NSMenuItem (12665), NSButton (9199), NSPopUpButton (1440), NSTextField (893) | H |
| `NSLabel` | reference (27719) | 2926 | targets NSString (27719) | H |
| `NSDestination` | reference (17888) | 2874 | targets NSCustomObject (15274), NSClassSwapper (853), NSCustomView (797), NSWindowTemplate (437) | H |

#### NSColor — present in 4197/4993 archives, 34223 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSColorSpace` | int8 (34223) | 4197 | ints 1, 3, 4, 6 | H |
| `NSCustomColorSpace` | reference (13325) | 4190 | targets NSColorSpace (13325) | H |
| `NSComponents` | bytes (13282) | 4190 | bytes e.g. `1 1`, `0 1`, `0.6666666667 1` | H |
| `NSWhite` | bytes (14750) | 4176 | bytes e.g. `1\x00`, `0\x00`, `0.602715373\x00` | H |
| `NSCatalogName` | reference (17459) | 4170 | targets NSString (17459) | H |
| `NSColorName` | reference (17459) | 4170 | targets NSString (17459) | H |
| `NSColor` | reference (17459) | 4170 | targets NSColor (17459) | H |
| `NSLinearExposure` | bytes (5806) | 1797 | bytes e.g. `1` | H |
| `NSRGB` | bytes (2014) | 732 | bytes e.g. `0 0 0.9981992245\x00`, `1 0 0\x00`, `0.5960784314 0.5960784314 0.5960784314` | H |

#### NSFont — present in 4261/4993 archives, 13592 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSName` | reference (13592) | 4261 | targets NSString (13592) | H |
| `NSSize` | double (13592) | 4261 | double e.g. 9.0, 10.0, 11.0, 12.0, 13.0, 14.0, … | H |
| `NSfFlags` | int16 (11969), int8 (1623) | 4261 | ints 13 distinct, min 16, max 4883 | H |
| `NSTextStyleDescriptor` | reference (1512) | 1267 | targets NSFontDescriptor (1512) | H |
| `NSHasWidth` | false (1295) | 1186 | false 1295 | H |
| `NSFontUsesAppearanceFontSize` | true (218) | 218 | true 218 | H |

#### NSImage — present in 183/4993 archives, 771 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSImageFlags` | int32 (771) | 183 | ints 549453824, 549650432 | H |
| `NSReps` | reference (771) | 183 | targets NSMutableArray (766), NSArray (5) | H |
| `NSColor` | reference (771) | 183 | targets NSColor (771) | H |
| `NSResizingMode` | int8 (771) | 183 | ints 0 | H |
| `NSSize` | reference (761) | 174 | targets NSString (761) | H |
| `NSTintColor` | nil (448) | 60 | nil 448 | H |
| `NSAlignmentRectInNormalizedCoordinates` | reference (395) | 19 | targets NSString (395) | H |
| `NSIsTemplate` | true (394) | 18 | true 394 | H |
| `NSAccessibilityDescription` | reference (394) | 18 | targets NSString (394) | H |

#### NSCustomResource — present in 2090/4993 archives, 6120 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSClassName` | reference (6120) | 2090 | targets NSString (6120) | H |
| `NSResourceName` | reference (6120) | 2090 | targets NSString (6120) | H |
| `IBNamespaceID` | nil (3633), reference (2487) | 2090 | targets NSString (2487); nil 3633 | H |
| `IBDesignSize` | reference (6120) | 2090 | targets NSValue (6120) | H |
| `IBDesignImageConfiguration` | nil (6004), reference (116) | 2090 | targets IBImageConfiguration (116); nil 6004 | H |
| `NSCatalogName` | reference (1221) | 203 | targets NSString (1221) | H |
| `NSImageSymbolConfiguration` | reference (43) | 28 | targets NSImageSymbolConfiguration (43) | H |
| `NSImageIsTemplate` | reference (83) | 25 | targets NSNumber (83) | H |
| `NSImageVariableValue` | double (5) | 5 | double e.g. 0.8, 1.0 | H |

#### NSColorSpace — present in 4190/4993 archives, 4718 object instances

| Key | Stored type code(s) | Archives | Observed values / targets | Evidence |
|---|---|---:|---|---|
| `NSID` | int8 (4701) | 4190 | ints 2, 4, 7, 9 | H |
| `NSICC` | reference (4680) | 4190 | targets NSData (4680) | H |
| `NSModel` | int8 (4173) | 4173 | ints 0 | H |
| `NSSpaceID` | int8 (17) | 17 | ints 12 | H |


## 3. Flags words — controlled bit observation

NSCoding implementations shared by `NSKeyedArchiver` and the nib encoder write the same key names and integer values: a fresh `NSButtonCell` archived on the host produced `NSCellFlags` 67108864, `NSCellFlags2` 134217728, `NSButtonFlags` −2038415360 and `NSButtonFlags2` 1, values also observed in host nibs (P, H). The probes below configure one property at a time and compare the archived integers; bit numbers are positions in the unsigned 32-bit value. Only bits whose change was actually observed are assigned. `NSWindow` raises `NSCocoaErrorDomain` code 4866, "does not support archiving", when passed to `NSKeyedArchiver` (P), so window-template flag words could not be split by this route.

### 3.1 `NSvFlags` (NSView, NSButton, NSTextField)

Stored as int16 in 7,458 of the 7,498 NSView instances, int8 in 25 and int64 in 4 (H). A plain `NSView` archived with no autoresizing mask gives 256 (0x00000100) (P). Setting one `NSAutoresizingMaskOptions` bit at a time produced exactly the SDK bit values (SDK: `NSView.h`; P):

| Bit | Value added | SDK constant | Evidence |
|---:|---:|---|---|
| 0 | 1 | `NSViewMinXMargin` | SDK, P (256 → 257) |
| 1 | 2 | `NSViewWidthSizable` | SDK, P (256 → 258) |
| 2 | 4 | `NSViewMaxXMargin` | SDK, P (256 → 260) |
| 3 | 8 | `NSViewMinYMargin` | SDK, P (256 → 264) |
| 4 | 16 | `NSViewHeightSizable` | SDK, P (256 → 272) |
| 5 | 32 | `NSViewMaxYMargin` | SDK, P (256 → 288) |

The baseline bit 8 (value 256) and the high bit seen in some host values such
as −2147483380 are **settled in §9 (s12 E0 leg 2)**: bit 8 is
`autoresizesSubviews` and bit 31 is `hidden`. `wantsLayer` is not packed into
this word: it writes the separate key `NSViewIsLayerTreeHost` as true (P).

### 3.2 `NSCellFlags` and `NSCellFlags2` (NSButtonCell, NSTextFieldCell)

`NSCellFlags` baseline 0x04000000 (bit 26) in a default cell (P); observed as int32 in 13,813 of 19,636 NSButtonCell values and 27,954 of 33,429 NSTextFieldCell values, with the rest int64/int8 (H).

| Word | Bit | Observed change | Evidence |
|---|---:|---|---|
| NSCellFlags | 31 | set for `NSControlStateValueOn` and `NSControlStateValueMixed` (0x04000000 → 0x84000000) | P |
| NSCellFlags | 29 | **set** when `enabled` is NO (0x04000000 → 0x24000000); s12 re-probe corrected the earlier "cleared" wording | P |
| NSCellFlags | 23 | set for `bordered` YES on NSTextFieldCell (0x04000000 → 0x04800000) | P |
| NSCellFlags | 22 | set for `bezeled` YES on NSTextFieldCell (0x04000000 → 0x04400000) | P |
| NSCellFlags | 6 | set for `NSLineBreakByTruncatingTail` on NSButtonCell (0x04000000 → 0x04000040) | P |
| NSCellFlags2 | 26–28 | alignment field: 0 → 0, `NSTextAlignmentCenter` → bit 27, `NSTextAlignmentRight` → bit 26, justified → bits 26+27, natural → bit 28 | P, SDK: `NSText.h` |
| NSCellFlags2 | 17 | set for `NSControlSizeSmall` (0x08000000 → 0x08020000 for a button cell; 0 → 131072 for a text cell) | P |
| NSCellFlags2 | 11 | set for `NSLineBreakByTruncatingTail` (0x08000000 → 0x08000800) | P |

On this host the SDK's `TARGET_ABI_USES_IOS_VALUES` branch is in effect: a compiled probe printed `NSTextAlignmentLeft=0`, `Center=1`, `Right=2`, `Justified=3`, `Natural=4` (P, SDK: `NSText.h`). Default `NSCellFlags2` differs by class: 0x08000000 for NSButtonCell (alignment centre) and 0 for NSTextFieldCell (alignment left) (P). INFO_NEEDED: meaning of baseline `NSCellFlags` bit 26 and of the further high bits seen in host values (sources tried: public cell setters and host nib byte observation).

s12 (E0) re-probe over 15 additional public `NSTextFieldCell` setters
(`re/probes/E0-cell.m`, output `re/E0-cell.host.txt` / `re/E0-cell-flags.txt`)
confirmed the bit-29 direction above and added: `setEditable:YES` → bits
21, 26, 28 (0x14200000); `setWraps:NO` → bit 6 (0x04000040);
`setUsesSingleLineMode:YES` → `NSCellFlags2` bit 6 (64);
`setTruncatesLastVisibleLine:YES` → `NSCellFlags2` bit 8 (256);
`setAllowsEditingTextAttributes:YES` → `NSCellFlags2` bit 30 (0x40000000).
No setter probed clears baseline bit 26, so its meaning remains
`INFO_NEEDED`; no name was invented.

### 3.3 `NSButtonFlags` and `NSButtonFlags2` (NSButtonCell)

Baseline `NSButtonFlags` 0x86804000 and `NSButtonFlags2` 1 for a default cell (P).

| Word | Bit(s) | Observed change | Evidence |
|---|---:|---|---|
| NSButtonFlags | 22 | set when `image` or `alternateImage` is present (0x86804000 → 0x86c04000) | P |
| NSButtonFlags | 19–21 | image position: `NSImageLeft` → bits 19,20,21 (0x86b84000); `NSImageAbove` → bit 19 (0x86884000) | P |
| NSButtonFlags | 15 | set for `transparent` YES (0x86804000 → 0x8680c000) | P |
| NSButtonFlags2 | 0–5 | bezel style: styles 0–7 stored as the same number 0–7; styles 8–15 stored as 32–39 | P (16 variants) |
| NSButtonFlags2 | 3 | set for `showsBorderOnlyWhileMouseInside` YES (1 → 9) | P |
| NSButtonFlags2 | 1–2 | set for `transparent` YES (1 → 6) | P |

Host nib `NSButtonFlags2` values include 0, 2, 35, 129 and 167 (H). The 0x80 bit in 129 and 167 was not produced by any public setter used here.

s12 (E0) settled bit 7: a controlled probe (`re/probes/E0-button.m`,
`re/E0-button.host.txt` / `re/E0-button-flags.txt`) set `imageScaling:` to
each of the four SDK values and read `NSButtonFlags2` back from an
`NSKeyedArchiver` archive. With the default bit 0 (1) present:
`NSImageScaleProportionallyDown` (0) → 129 (bits 7+0),
`NSImageScaleAxesIndependently` (1) → 193 (bits 7+6+0),
`NSImageScaleNone` (2) → 1 (bit 0), and
`NSImageScaleProportionallyUpOrDown` (3) → 65 (bits 6+0). Bits 7 and 6 are
therefore a two-bit `imageScaling` field with the observed encoding
`value = (bit7 ? 0 : 2) + (bit6 ? 1 : 0)`. A second, independent check patching
the 0x80 bit in a host nib's `NSButtonFlags2` value 129 to 0 changed the
instantiated button's public `imageScaling` from 0 to 2 (`re/probes/E0-nibbutton.m`).
This is the meaning of the previously unexplained 0x80 bit; the remaining
unassigned bits in both words stay `INFO_NEEDED` (sources tried as above plus
the four scaling values and a nib byte patch; SDK declares no flag layout).

### 3.4 `NSfFlags` (NSFont)

Observed as int16 in 11,969 of 13,592 NSFont values and int8 in 1,623 (H); observed values include 16, 1040, 1044, 1558, 2072 and 3100 (H). Controlled probes gave: explicitly named fonts (Helvetica, Menlo, Menlo-Bold) 0x00000010; system font 0x00000410; bold system font 0x00000810; italic system font 0x00000450; `userFixedPitchFontOfSize:` 0x00000210 (P). Bit 4 is set in all probed fonts; bit 10 is set for system fonts and absent for explicitly named ones; bit 11 changed with the bold trait; bit 6 changed with the italic trait; bit 9 was set only for `userFixedPitchFontOfSize:` and not for Menlo (P). INFO_NEEDED: the semantic name of bits 4, 6, 9, 10 and 11 and of the further bits seen in host values (sources tried: named fonts, system font, bold/italic trait conversions, fixed-pitch font, SDK font headers, which declare no `NSfFlags` layout).

### 3.5 `NSKeyEquivModMask` (NSMenuItem)

Single-property probes produced 131072 for shift, 262144 for control, 524288 for option and 1048576 for command; these are exactly the SDK `NSEventModifierFlags` values `1 << 17`, `1 << 18`, `1 << 19` and `1 << 20` (P, SDK: `NSEvent.h`). The function modifier is not stored: setting it logged a host warning and produced no `NSKeyEquivModMask` key (P). Host nibs contain 1048576, 1572864, 524288, 1310720, 1179648 and 1703936 among other combinations of these four bits (H). `NSState` is absent for the off state, 1 for on and −1 for mixed (P); host nibs observed 1 (H).

### 3.6 Window-template words (`NSWindowStyleMask`, `NSWindowCollectionBehavior`, `NSWTFlags`)

All 26 observed `NSWindowStyleMask` values (1, 2, 3, 7, 8, 9, 11, 13, 15, 17, 19, 23, 27, 65, 67, 81, 145, 147, 271, 8339, 32769, 32771, 32775, 32783, 32785, 32897) decompose exactly into the SDK `NSWindowStyleMask` bits: 0 Titled, 1 Closable, 2 Miniaturizable, 3 Resizable, 4 UtilityWindow, 6 DocModalWindow, 7 NonactivatingPanel, 8 TexturedBackground, 12 UnifiedTitleAndToolbar, 13 HUDWindow, 14 FullScreen, 15 FullSizeContentView (H, SDK: `NSWindow.h`). All 15 observed `NSWindowCollectionBehavior` values (1, 2, 17, 64, 128, 160, 256, 258, 264, 320, 512, 528, 4425, 4426, 4608) decompose exactly into the SDK bits: 0 CanJoinAllSpaces, 1 MoveToActiveSpace, 2 Managed, 3 Transient, 4 Stationary, 5 ParticipatesInCycle, 6 IgnoresCycle, 7 FullScreenPrimary, 8 FullScreenAuxiliary, 9 FullScreenNone, 11 FullScreenAllowsTiling, 12 FullScreenDisallowsTiling (H, SDK: `NSWindow.h`). This is a value-to-header correspondence, not a one-property probe: `NSWindow` cannot be archived (P).

Observed `NSWTFlags` values span −1610612736 to 1618481152 across 27 distinct values in 2,711 NSWindowTemplate objects (H). INFO_NEEDED: meaning of `NSWTFlags` bits (sources tried: host nib byte observation, public `NSWindow` setters through `NSKeyedArchiver`, which raises code 4866, SDK `NSWindow.h` for candidate constants). INFO_NEEDED: meaning of `NSImageFlags` values 549453824 and 549650432 (sources tried: host nib byte observation, SDK `NSImage.h`).

### 3.7 Other enumerations observed in host nibs

`NSColor`'s `NSColorSpace` key takes 1, 3, 4 and 6 in the corpus (H). Public-API probes gave 1 for calibrated, sRGB and Display P3 colours, 2 for device colours, 3 for catalog black/white and 6 for `controlAccentColor` and `controlTextColor` (P); value 4 was not reproduced. These values do not match the SDK `NSColorSpaceModel` enum (SDK: `NSColorSpace.h`). INFO_NEEDED: meaning of value 4 and of the `NSColorSpace` encoding (sources tried: host nib byte observation, public colour constructors, SDK `NSColorSpace.h`).

Observed but unmapped integer enumerations: `NSWindowTitleVisibility` 1; `NSWindowTabbingMode` 2; `NSWindowToolbarStyle` 1, 2, 3; `NSWindowAnimationBehavior` 2, 3, 4, 5; `NSTitlebarSeparatorStyle` 1; `NSTextFieldAlignmentRectInsetsVersion` 2; `NSTextFieldLineBreakStrategyVersion` 2; `NSLineBreakStrategy` 65535; `NSControlSize2` 0, 1, 2, 3; `NSControlSendActionMask` 4 and 65540; `NSControlWritingDirection` −1; `NSMnemonicLoc` 2147483647; `NSAuxButtonType` −1, 2, 3, 4, 5, 7 (H). **Settled in §8 (s12 E0) except `NSMnemonicLoc`.** The identifiers are nib coder keys, not SDK property names; §8 maps their values to SDK-declared enum constants using the SDK headers and public setters.

## 4. Gaps in `nib-archive.md` settled by this corpus

### 4.1 The `LNE` trailer

The corpus contains 41 archives whose last four bytes are `4c 4e 45 00` (H). Every one of those 41 has `IBUINibLNEVersionKey` (int8 value 1) in its root object and the seven `UINib*` root keys; none has `IB.objectdata`. Conversely, all 4,904 archives with an `IB.objectdata` root have no trailer. A further 48 archives use the seven `UINib*` root keys without `IBUINibLNEVersionKey`, and none of those has a trailer. The observed condition is therefore exact in this corpus: the four-byte trailer accompanies the `UINib*` root schema only when `IBUINibLNEVersionKey` is present. This refines R1 §1.7 and §3.3, which associated the trailer with the whole LNE root schema. INFO_NEEDED: the writer rule that emits the trailer on other hosts or OS releases (sources tried: 4,993 archives, byte-walk correlation with root keys and coderVersion, host decode).

### 4.2 coderVersion 9 versus 10

The eight version-9 archives are all in third-party bundles: six `keyedobjects-*.nib` files in Sparkle frameworks under `/Applications/Transmission.app` (including `SUUpdateAlert.nib/keyedobjects-101300.nib`) and two under `/Applications/Utilities/LogiMgr Uninstaller.app` (H). All eight use the `IB.objectdata` root schema, have no trailer, use the same four-table layout and the same type codes as version-10 archives. Every key seen in a version-9 archive also occurs in at least one version-10 archive, except `NSPlaceholderImage`, which was seen only in version 9. INFO_NEEDED: any behavioural difference between the two coder versions (sources tried: full byte-walk of both, root-key comparison, per-key presence comparison, host decode recorded in R1 §1.7).

### 4.3 Version tags in real bundles

Among real host nib directories, `keyedobjects-101300.nib` occurs 120 times (6 of coderVersion 9, 114 of 10), `keyedobjects-110000.nib` 83 times (1 of version 9, 69 of version 10, 13 binary property lists), `keyedobjects-101500.nib` 5 times (all version 10), and `keyedobjects-101400.nib` once (binary property list) (H). Directory tag sets are `101300` + `110000` in 64 directories, `101300` alone in 55, `110000` alone in 13, `101500` + `110000` in 5, and `101300` + `101400` + `110000` in 1 (H). This is consistent with R1 §2's controlled observation that the highest accepted tag present is opened. INFO_NEEDED: the rule mapping a tag number to an OS release (sources tried: 39 controlled host probes in R1 and the 209 real tagged files counted here).

## 5. `.storyboardc` bundles (stretch)

53 `.storyboardc` directories were found under `/System/Applications` and `/Applications` (H). Each holds an `Info.plist` and one or more flat `.nib` files; some nib names contain a `-view-` segment and are not referenced by the plist (H). Two key sets occur:

| Style | Bundles | Info.plist keys | Evidence |
|---|---:|---|---|
| AppKit | 36 | `NSStoryboardVersion` (integer 1), `NSStoryboardMainMenu` (string, observed value `MainMenu`), `NSViewControllerIdentifiersToNibNames` (dict), `NSViewControllerIdentifiersToUUIDs` (dict); 14 of the 36 also have `NSStoryboardDesignatedEntryPointIdentifier` (string) | H |
| UIKit | 17 | `UIStoryboardVersion` (integer 1), `UIViewControllerIdentifiersToNibNames` (dict); 15 of the 17 also have `UIStoryboardDesignatedEntryPointIdentifier` (string) | H |

In all 53 maps, every identifier is equal to its nib-name value; no remapped identifier was observed (H). The designated entry point value names one of the mapped identifiers, for example `NSWindowController-4Ei-PA-Ywd` in `Notes.app/.../Settings.storyboardc` and `UIViewController-01J-lp-oVM` in `Magnifier.app/.../LaunchScreen.storyboardc` (H). The `NSViewControllerIdentifiersToUUIDs` values are uppercase hyphenated UUID strings; the `-view-` nib filenames embed a UUID prefix and two six-character identifiers (H). **Load-time requirements are settled in §11 (s12 E0 leg 2)** for the AppKit style; the UIKit style is not determinable on this host (§11).

## 6. Index of `INFO_NEEDED` items

- Baseline bit 26 and further high bits of `NSCellFlags`; unassigned `NSCellFlags2` bits (§3.2).
- `NSButtonFlags2` bit 7 and remaining unassigned button-cell bits (§3.3).
- Semantics of `NSfFlags` bits (§3.4).
- `NSWTFlags`, `NSImageFlags` and `NSMnemonicLoc` in §3.7 (the other §3.7 enumerations and `NSColorSpace` values are settled in §7/§8).
- Writer rule for the `LNE` trailer, behavioural difference between coderVersion 9 and 10, and the tag-to-OS-release mapping (§4).

## 7. s12 (E0) addition — `NSColorSpace` coder values from public constructors

Clean-room note: this section settles the `NSColorSpace` value-4 item in the
§6 index. A host Objective-C program constructs `NSColor` objects with public
AppKit APIs, archives each with `NSKeyedArchiver`, and reads the resulting
`NSColorSpace` integer from the `$objects` array. No disassembly or private
API was used. Probe `re/probes/E0-color.m`, raw output
`re/E0-color.host.txt` and `re/E0-color-values.txt` are outside the
repository. Evidence: **P7** = host public-API probe.

[P7] Controlled constructor → archived `NSColorSpace` value:

| Constructor | Value | Evidence |
|---|---:|---|
| `colorWithCalibratedRed:green:blue:alpha:`, `colorWithSRGBRed:…`, `colorWithCalibratedHue:…` | 1 | P7 |
| `colorWithDeviceRed:…`, `colorWithDeviceHue:…` | 2 | P7 |
| `colorWithCalibratedWhite:alpha:`, `colorWithGenericGamma22White:alpha:`, `colorWithWhite:alpha:`, `blackColor`, `whiteColor`, `clearColor` | 3 | P7 |
| `colorWithDeviceWhite:alpha:` | **4** | P7 |
| `colorWithDeviceCyan:magenta:yellow:black:alpha:` | **5** | P7 |
| `controlTextColor`, `labelColor`, `secondaryLabelColor`, `placeholderTextColor`, `separatorColor`, `selectedTextBackgroundColor`, `controlBackgroundColor`, `windowBackgroundColor`, `controlAccentColor`, `systemBlueColor`, `colorWithCatalogName:@"System" colorName:` | 6 (sometimes with a second value 1 or 3 in a dynamic/colour hierarchy) | P7 |
| `colorWithPatternImage:` | 10 (with a nested 3) | P7 |

**Settled:** the previously unmapped host value 4 is produced by the device
white/gray constructor, and value 5 by the device CMYK constructor; value 6 is
the dynamic/catalog system-colour family and value 10 the pattern colour
family. These are constructor-to-coder-value observations, not a claim that
the SDK `NSColorSpaceModel` enum uses the same numbers (§3.7 already notes it
does not). Remaining bits and enumerations in the §6 index are unchanged.

### 7.2 `NSfFlags` bits from a broader constructor sweep

Clean-room note: same method and evidence tag as §7; probe
`re/probes/E0-font.m`, output `re/E0-font.host.txt` and
`re/E0-font-flags.txt` (raw). Every font was archived separately and its
`NSfFlags` integer read from the `$objects` array.

| Constructor | `NSfFlags` | Bits set |
|---|---:|---|
| `fontWithName:@"Helvetica"/@"Menlo" size:13`, their bold forms, and symbolic-bold/mono/vertical descriptors | 16 | 4 |
| `fontWithName:@"Helvetica-Oblique"/@"Menlo-Italic"`, system font converted with `NSFontItalicTrait` | 80 | 4, 6 |
| `systemFontOfSize:` | 1040 | 4, 10 |
| `boldSystemFontOfSize:` | 2064 | 4, 11 |
| `userFontOfSize:` | 272 | 4, 8 |
| `userFixedPitchFontOfSize:` | 528 | 4, 9 |
| Weight descriptors (ultralight … black) | 16 | 4 |

**Settled as correlations, not as SDK names:** bit 4 is present in every probed
font; bit 6 accompanies the italic/oblique forms; bit 9 accompanies
`userFixedPitchFontOfSize:` but **not** the `NSFontMonoSpaceTrait` descriptor;
bit 10 accompanies `systemFontOfSize:` (including its italic conversion) but
not `boldSystemFontOfSize:`; bit 11 accompanies `boldSystemFontOfSize:`; bit 8
accompanies `userFontOfSize:`. The SDK declares no `NSfFlags` bit names, so no
symbolic name is invented. Bits seen in host nibs beyond these values remain
`INFO_NEEDED` (sources now additionally tried: 23 public constructors and
trait/weight descriptors).

### 7.3 `NSWTFlags` cannot be generated with either public encoder

[P7] An `NSWindow` passed as the root object of the private
`UINibEncoder` (`re/probes/E0-nswindow.m`) raises
`NSInvalidArgumentException` "does not support archiving" from
`-[NSWindow encodeWithCoder:]`. This confirms from the encoder side the
§3.7 observation that `NSKeyedArchiver` rejects the same object (code 4866):
no controlled public-API archive with an `NSWTFlags` value could be produced,
so the bit meanings stay `INFO_NEEDED` (sources tried: both encoders, public
window setters and SDK `NSWindow.h`). No bit meaning was inferred.

### 7.4 `NSImageFlags` values 549453824 and 549650432

[P7] A host probe archives `NSImage` objects made with public setters and
reads `NSImageFlags` from the `$objects` array (`re/probes/E0-image.m`,
`re/E0-image.host.txt` / `re/E0-image-flags.txt`). Baseline is 0x20c00000
(549453824, bits 22, 23, 29). `setCacheMode:` writes the SDK enum value into
bits 16–17: default 0 → 0x20c00000, always 1 → 0x20c10000, bySize 2 →
0x20c20000, never 3 → **0x20c30000 (549650432)**. `setDataRetained:YES`
adds bit 26 (0x24c00000); `setScalesWhenResized:YES` adds bit 27
(0x28c00000). `setTemplate:`, `setResizingMode:` and `setSize:` did not
change the word. This settles the two values left open in §3.7/§6; baseline
bits 22, 23 and 29 remain `INFO_NEEDED` (sources tried: public image setters,
host nib bytes and SDK `NSImage.h`).

## 8. s12 (E0) leg 2 — the §3.7 enumeration values

Clean-room note: this section settles the `INFO_NEEDED` enumeration item in the
§6 index. Evidence: **SDK** = a value read from the installed SDK header (all
five SDKs were checked where a symbol might be versioned; the values agree);
**P8** = host probes `re/probes/E0-enums.m`, `E0-enums2.m` and `E0-enums3.m`
(raw output `re/E0-enums.host.txt`, `re/E0-enums-archive.txt`,
`re/E0-enums2.host.txt`, `re/E0-enums2-detail.txt`, `re/E0-enums3.host.txt`,
outside the repository) that print SDK enum constants, read public getters,
and archive objects made with public setters, then read coder keys from the
`$objects` array; **H** = the §3.7 host-nib byte corpus. No disassembly or
private API was used.

### 8.1 Window-only keys (value identity with SDK enums)

`NSWindow` cannot be archived with `NSKeyedArchiver` (code 4866; §7.3), so
these are established by the P8 getter probe plus the SDK header. Setters were
read back through public getters; the archived-nib values in column 2 equal
the SDK raw constants.

| Coder key / values seen in nibs (H) | SDK constant (SDK) | Evidence |
|---|---|---|
| `NSWindowTitleVisibility` 1 | `NSWindowTitleHidden` = 1 (`NSWindow.h:229-232`) | SDK, P8 getter |
| `NSWindowTabbingMode` 2 | `NSWindowTabbingModeDisallowed` = 2 (`NSWindow.h:266-270`) | SDK, P8 getter |
| `NSWindowToolbarStyle` 1 / 2 / 3 | `NSWindowToolbarStyleExpanded` / `Preference` / `Unified` = 1 / 2 / 3 (`NSWindow.h:243-249`) | SDK, P8 getter |
| `NSWindowAnimationBehavior` 2 / 3 / 4 / 5 | `NSWindowAnimationBehaviorNone` / `DocumentWindow` / `UtilityWindow` / `AlertPanel` = 2 / 3 / 4 / 5 (`NSWindow.h:161-168`) | SDK, P8 getter |
| `NSTitlebarSeparatorStyle` 1 | `NSTitlebarSeparatorStyleNone` = 1 (`NSWindow.h:272-277`) | SDK, P8 getter |

The getter probe read 0 for every default and, after the corresponding public
setter, 1 / 2 / 3 / 5 respectively (P8). These are value identities between a
nib coder key and the SDK enum; the nib key names themselves are not SDK API.

### 8.2 Keys written by public setters

| Coder key / value | Correlation established | Evidence |
|---|---|---|
| `NSControlWritingDirection` −1 / 0 / 1 | `-[NSControl setBaseWritingDirection:]` with `NSWritingDirectionNatural` / `LeftToRight` / `RightToLeft` writes −1 / 0 / 1; SDK `NSText.h:20-24` declares the same constants | SDK, P8 |
| `NSLineBreakStrategy` 1 / 2 / 65535 | `-[NSTextField setLineBreakStrategy:]` with `NSLineBreakStrategyPushOut` / `HangulWordPriority` / `Standard` writes 1 / 2 / 65535 (`NSParagraphStyle.h:37-47`); the value 0 (`None`) is omitted from the archive | SDK, P8 |
| `NSControlSize2` 3 | `-[NSButton setControlSize:NSControlSizeLarge]` writes `NSControlSize2` = 3 and `NSControlSizeExtraLarge` = false (`NSCell.h:90-96`); values 0/1/2 were written to the legacy `NSControlSize` key instead, so their identity with `Regular`/`Small`/`Mini` rests on the value match with the SDK enum only | SDK, P8 |
| `NSControlSendActionMask` 4 / 65540 | `-[NSControl sendActionOn:]` writes the accepted event bits: 4 (`NSEventMaskLeftMouseUp`) and 65540 = 4 + 65536 (`NSEventMaskPeriodic`, `NSEventTypePeriodic` = 16, `NSEvent.h`). Bits for other mouse, key and drag events were dropped by the setter | SDK, P8 |
| `NSAuxButtonType` −1 / 0…8 | `-[NSButton setButtonType:]` writes `NSButtonType` verbatim: 0 `MomentaryLight`, 1 `PushOnPushOff`, 2 `Toggle`, 3 `Switch`, 4 `Radio`, 5 `MomentaryChange`, 6 `OnOff`, 7 `MomentaryPushIn`, 8 `Accelerator` (`NSButtonCell.h:16-25`); −1 is the value when no button type was set | SDK, P8 |
| `NSTextFieldAlignmentRectInsetsVersion` 2 | Every archived `NSTextField` on this host writes 2, with or without any inset setter; it is the host encoder's default version value | P8 |
| `NSTextFieldLineBreakStrategyVersion` 2 | Written only when a non-`None` `lineBreakStrategy` is set (1, 2 or 65535); absent for strategy 0. The value 2 is the version that accompanies the newer strategy key | P8 |

`NSMnemonicLoc` 2147483647 stays `INFO_NEEDED` as to its semantic name: the
public but deprecated `-[NSButton setTitleWithMnemonic:]` (which the SDK says
only strips the ampersand, `NSButton.h:185-186`) did not write the key into a
controlled archive (P8); §12 shows where the value is emitted on this host.

## 9. s12 (E0) leg 2 — `NSvFlags` bit 8 and the high bit

Clean-room note: this section settles the two `NSvFlags` items in §3.1/§6.
Evidence: **P9** = host probes `re/probes/E0-viewflags.m` and
`E0-viewround.m` (raw output `re/E0-viewflags.host.txt`,
`re/E0-viewflags-*.plist`, `re/E0-viewround.host.txt`, outside the
repository) that apply one public `NSView` setter per fresh view, archive it
with `NSKeyedArchiver`, read the `NSvFlags` integer from `$objects`, and
round-trip the archive with `NSKeyedUnarchiver` back through public getters.
No disassembly or private API was used.

| Setting | `NSvFlags` written | Round-tripped getter (P9) |
|---|---:|---|
| default view | 256 = 0x00000100 | `autoresizesSubviews` YES, `hidden` NO |
| `setAutoresizesSubviews:NO` | key **absent** (zero value omitted) | `autoresizesSubviews` NO |
| `setAutoresizesSubviews:YES` | 256 | YES |
| `setHidden:YES` | −2147483392 = 0x80000100 | `hidden` YES, `autoresizesSubviews` YES |
| `setFocusRingType:NSFocusRingTypeNone` | 4352 = 0x00001100 | `focusRingType` = `NSFocusRingTypeNone` (1) |

**Settled:** bit 8 (0x100) is `autoresizesSubviews` = YES; bit 31 (0x80000000)
is `hidden` = YES. The host value −2147483380 (0x8000010C) in §3.1 is
`hidden` + `autoresizesSubviews` plus bits 2 and 3, whose meaning is not
addressed here. `setWantsLayer:YES` leaves `NSvFlags` at 256 and writes the
separate `NSViewIsLayerTreeHost` = true key (already recorded in §3.1).
Other public setters swept (`alphaValue`, `identifier`, `frameOrigin`,
`postsFrameChangedNotifications`, `postsBoundsChangedNotifications`,
`allowsVibrancy`) left `NSvFlags` at 256 (P9).

## 10. s12 (E0) leg 2 — wider cell/image setter sweep (negative results)

Clean-room note: this section records additional sources tried for the two
baseline-bit items that remain `INFO_NEEDED` in §6. Evidence: **P10** = host
probes `re/probes/E0-flags3.m`, `E0-cellimg.m`, `E0-cellimg3.m` (raw output
`re/E0-flags3.host.txt`, `re/E0-cellimg.host.txt`, `re/E0-cellimg3.host.txt`
and controlled archives, outside the repository) applying one public setter
per fresh `NSTextFieldCell` / `NSButtonCell` / `NSImage` and reading the
flag word from `$objects`. No disassembly or private API.

New correlations from the sweep (P10), all on `NSCellFlags` from a
0x04000000 baseline:
- `setHighlighted:YES` → 0x44000000 (bit 30); `setState:On/Mixed` →
  0x84000000 (bit 31); `setSelectable:YES` → 0x04200001 (bit 21 plus bit 0);
  `setScrollable:YES` → 0x04100400; `setSendsActionOnEndEditing:YES` →
  0x04000000 with `NSCellFlags2` bit 22; `setFocusRingType:None` →
  `NSCellFlags2` bit 15; `setControlSize:Small` → `NSCellFlags2` bit 17;
  `setAllowsMixedState:YES` → `NSCellFlags2` bit 24.
- `-[NSTextFieldCell setImage:]` (plain or symbol image) → 0x08000000, i.e.
  bit 26 clear and bit 27 set. `NSButtonCell` with an image kept 0x04000000
  for every `NSCellImagePosition` value. No setter was found that gives a
  semantic name to baseline bit 26, so it stays `INFO_NEEDED` (sources now
  additionally tried: 21 more public cell setters and both cell classes).

For `NSImageFlags`, the construction paths and setters swept (`initWithSize:`,
`imageNamed:`, system-symbol image, `setFlipped:`, `setSize:`,
`setMatchesOnlyOnBestFittingAxis:`, `setAccessibilityDescription:`) left bits
22, 23 and 29 at their baseline values; `setFlipped:YES` added only bit 19,
and `imageNamed:@"NSApplicationIcon"` added bits 27 and 31. These three
baseline bits stay `INFO_NEEDED` (sources now additionally tried: four
construction paths and five more public setters). No meaning was guessed.

## 11. s12 (E0) leg 2 — AppKit `.storyboardc` load-time keys

Clean-room note: this section settles the §5/§6 `INFO_NEEDED` item for the
AppKit style. Evidence: **P11** = host probe `re/probes/E0-sb-load.m` and
`E0-sb-view.m` with the reproducible transcript `re/E0-sb-run.sh` / output
`re/E0-sb.host.txt` (outside the repository). A copy of
`Notes.app/.../Base.lproj/Settings.storyboardc` was placed in a minimal
bundle; one plist key or one nib file was removed per variant, then
`+[NSStoryboard storyboardWithName:bundle:]`,
`-instantiateInitialController` and `-instantiateControllerWithIdentifier:`
were called, and a controller's `view` was forced to load. No disassembly or
private API was used.

| Variant | `storyboardWithName:` | `instantiateInitialController` | `instantiateControllerWithIdentifier:` |
|---|---|---|---|
| unmodified | OK | `NSWindowController` | OK for both identifiers |
| remove `NSViewControllerIdentifiersToNibNames` | NSInvalidArgumentException, "Info.plist exists, but is invalid" | same | same |
| remove `NSStoryboardDesignatedEntryPointIdentifier` | OK | returns **nil** | OK |
| remove `NSStoryboardMainMenu` | OK | OK | OK |
| remove `NSStoryboardVersion` | OK | OK | OK |
| remove `NSViewControllerIdentifiersToUUIDs` | OK | OK | OK |
| remove a mapped controller nib | OK | OK for unrelated identifiers | exception for the removed identifier |

**Settled (P11):** `NSViewControllerIdentifiersToNibNames` is the one key
required to recognise the bundle as a compiled storyboard; its values name the
per-controller nib files (pointing `SettingsGeneral` at the window-controller
nib made that identifier instantiate an `NSWindowController`).
`NSStoryboardDesignatedEntryPointIdentifier` selects the object returned by
`instantiateInitialController`; without it that call returns nil. The other
three AppKit keys are not required for these load and instantiation calls.

**`-view-` nib selection (P11):** the `1BC-Lb-rnx-view-Kqi-fP-fPr.nib` file is
not read during storyboard load or controller instantiation; it is loaded
lazily when the controller's `view` is first accessed. Removing it raises
`NSInternalInconsistencyException` naming that exact nib; renaming the file
does not change the name looked up, and editing the plist's UUID map does not
change it either. The name is therefore recorded in the controller's own nib,
not derived from the plist map in this probe.

The UIKit-style keys (`UIStoryboardVersion`,
`UIViewControllerIdentifiersToNibNames`,
`UIStoryboardDesignatedEntryPointIdentifier`) could not be probed on this
host: the UIKit classes are absent (already observed in the s12 nib decoder
probes), so the same load test cannot be run. This is recorded as not
determinable on this host, not guessed.

---

## 12. s12 (E0) leg 2 — where `NSMnemonicLoc` is emitted

Clean-room note: **P12** = host probes `re/probes/E0-mnemonic.m` and
`E0-mnemonic2.m` (output outside the repository) archive `NSMenuItem` and
`NSButton` objects through public APIs and read `NSMnemonicLoc` from the
`$objects` array. No disassembly or private API.

| Object / constructor | `NSMnemonicLoc` |
|---|---:|
| `NSButton` with `setTitleWithMnemonic:@"&Save"` | key absent |
| `NSMenuItem` with plain `initWithTitle:action:keyEquivalent:` | **2147483647** (`0x7fffffff`) |
| `NSMenuItem` with `setTitleWithMnemonic:@"&Save"` | 2147483647 |
| `NSMenuItem` with titles `&Save`, `Sa&ve`, `Sav&e`, `Save&`, `&`, `&&Save` | 2147483647 in every case |

**Settled as an emission fact:** on this host `NSMenuItem`'s encoder always
writes `NSMnemonicLoc` = `INT32_MAX`, independent of the title's ampersand
position; `NSButton` never writes the key. This explains the value seen in
host nibs (§3.7) as a menu-item sentinel. The symbolic meaning of the integer
and of the sentinel are `INFO_NEEDED` (sources now additionally tried: seven
controlled `NSMenuItem` titles and one `NSButton` title). No name was
invented.

---

Independent interoperability research. Not affiliated with or endorsed by Apple. macOS is a trademark of Apple Inc. Host: macOS 26.0 (25A354), Apple Silicon arm64. Method: black-box file and public-API probe observation. License: CC BY-SA 4.0.
