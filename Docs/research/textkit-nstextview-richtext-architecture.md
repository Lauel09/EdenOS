# Track #45 — TextKit 1 & TextKit 2, `NSTextView`, Rich-Text Converters, `NSTextFinder`, & Font/Color Panels Architecture on EdenOS

**Status:** Research-Only Engineering Memo (Phase 8 Architecture Track #45)
**Targets:** `arm64` (HVF) + `amd64` (TCG, `-mno-avx -mno-avx2`)
**Policy Compliance:** Upstream-First (Zero GPL/LGPL) · FREEDOM & Opt-In-By-Default · Harmony Modern/Classic Visual Craft · Zero Cross-Stage Overlap

---

## 1. Executive Summary & Headline Findings

EdenOS's current AppKit/Foundation text stack is an early Cocotron-derived TextKit 1 skeleton (`NSTextView.subproj`, `RTF.subproj`, `NSAttributedString.m`) overlaid with a newer clean-room `PrivateFrameworks/UIFoundation` (`UIFoundation.m`) that **already re-exports through `AppKit.framework`**. Our mandatory codebase audit uncovered **five critical architectural realities** that govern Phase 8 execution:

1. **Live Duplicate-ObjC-Class ABI Collision (`UIFoundation` vs `AppKit`):** `Frameworks/AppKit/Makefile:L636` already links `-Wl,-reexport_framework,UIFoundation`, yet **both** `PrivateFrameworks/UIFoundation/UIFoundation.m` (`L635, L819, L847, L1006, L1056`) and `Frameworks/AppKit/` (`Makefile:L151, L223, L228, L229`) compile and export duplicate definitions of `NSParagraphStyle`, `NSMutableParagraphStyle`, `NSTextStorage`, `NSTextContainer`, and `NSLayoutManager`. Host macOS SDK verification (`MacOSX.sdk` `UIFoundation.tbd` + `AppKit.tbd`) confirms that **all 26 TextKit 1 & TextKit 2 model/layout classes belong exclusively in `UIFoundation.framework`**, re-exported by `AppKit.framework`, while `AppKit` directly owns `NSTextView`, `NSTextAttachmentCell`, `NSTextFinder`, `NSTextInsertionIndicator`, `NSFontPanel`, and `NSColorPanel`. Deduplicating into `UIFoundation.framework` is a prerequisite before landing TextKit 2 or shipping rich-text apps.
2. **Zero TextKit 2 & Zero `NSTextFinder`:** None of the 12 TextKit 2 classes (`NSTextContentManager`, `NSTextContentStorage`, `NSTextElement`, `NSTextParagraph`, `NSTextListElement`, `NSTextRange`, `NSTextLayoutManager`, `NSTextLayoutFragment`, `NSTextLineFragment`, `NSTextViewportLayoutController`, `NSTextSelection`, `NSTextSelectionNavigation`) or `NSTextFinder` exist anywhere in EdenOS.
3. **Eager Contiguous Layout & Duplicated BiDi/Shaping:** `NSLayoutManager.m:L491` eagerly typesets the entire document from glyph `0` on invalidation (`NSLayoutManager.m:L704–717` stubs invalidation with `NSLog`), `NSTypesetter_concrete.m:L24,L544,L789,L1071` relies on a legacy 1,524-line hand-rolled `NSBidiHelper.m` (1999–2009 ASMUS BiDi table) instead of `Libraries/ICU` (`ubidi_*`/`ubrk_*`), and `NSLayoutManager` bypasses `CoreText` (`CTTypesetter`/`CTLine`) entirely.
4. **Rich-Text Document Converters Are Mostly `NSUnimplementedMethod()`:** In `Frameworks/AppKit/NSAttributedString.m`, `initWithData:options:documentAttributes:error:` (`L56–59`), `initWithHTML:*` (`L66–79`), `initWithRTFD:*` (`L99–107`), `initWithURL:*` (`L109–117`), `dataFromRange:documentAttributes:error:` (`L298–301`), and `fileWrapperFromRange:documentAttributes:error:` (`L308–311`) are all unimplemented stubs. `RTFDFromRange:` (`L289–291`) mistakenly returns plain RTF bytes. Meanwhile, `Libraries/libxml2` (2.9.13 with `HTMLparser.c`), `contrib/libarchive` (ZIP/ODT/DOCX container I/O), `Libraries/ICU` (`libicucore.A.dylib`), and `Frameworks/Foundation/NSFileWrapper.m` (`L92, L119, L590`) are **already in-tree**.
5. **Roadmap Overlap Identified (`P8-APPS-1` vs Track #45):** `Docs/fleet/ROADMAP.md` currently assigns `Frameworks/AppKit/NSAttributedString*` and `contrib/md4c/**` to `P8-APPS-1`. Consolidating all `NSAttributedString` rich-text converters + `contrib/md4c` (v0.6.0, MIT) into Track #45 (`P8-TEXT-3`) eliminates file overlap cleanly while keeping `P8-APPS-1` focused on `NSDocument`/`NSWindowRestoration`/`LSRegistry`/`mpdecimal`/`tinyexpr`.

---

## 2. Mandatory Codebase Audit (`file:line` Inventory)

### 2.1 `PrivateFrameworks/UIFoundation/` vs `Frameworks/AppKit/` Duplicate-Class Audit

| File | Lines | Current Implementation Status | Key Defect / ABI Risk |
| :--- | ---: | :--- | :--- |
| `PrivateFrameworks/UIFoundation/Makefile` | 28 | Builds `/System/Library/PrivateFrameworks/UIFoundation.framework/Versions/A/UIFoundation` (`L4–7`, `current_version 908.0`, `L19`); links only `Foundation`/`CoreFoundation` (`L18`). | Does not yet link `CoreText` or `libicucore`; must become the single home of TextKit 1 + TextKit 2 classes. |
| `PrivateFrameworks/UIFoundation/UIFoundation.h` | 283 | Declares `UINibDecodedObject` (`L95`), `UINibDecoder` (`L108`), `NSParagraphStyle` (`L143`), `NSMutableParagraphStyle` (`L167`), `NSTextStorage` (`L208`), `NSTextContainer` (`L228`), `NSLayoutManager` (`L242`). | Missing TextKit 2 headers, `NSTypesetter`, `NSTextTab`, `NSTextList`, `NSTextTable*`, `NSTextAttachment*`. |
| `PrivateFrameworks/UIFoundation/UIFoundation.m` | 1,311 | Implements `UINibDecoder` (`L98`) plus clean-room `NSParagraphStyle` (`L635`), `NSMutableParagraphStyle` (`L819`), `NSTextStorage` (`L847`), `NSTextContainer` (`L1006`), `_UIFLineFragment` (`L1053`), `NSLayoutManager` (`L1056`). | **Duplicate ObjC classes** with `Frameworks/AppKit/` while `AppKit/Makefile:L636` passes `-Wl,-reexport_framework,UIFoundation`. |
| `Frameworks/AppKit/Makefile` | 730+ | Compiles `NSParagraphStyle.m` (`L151`), `NSTextAttachment*.m` (`L214–215`), `NSTextList.m` (`L218`), `NSTextTable/*.m` (`L219–221`), `NSTextView.subproj/*.m` (`L222–237`), `RTF.subproj/*.m` (`L262–263`), AND re-exports `UIFoundation` (`L636`). | Runtime nondeterminism (`Class X is implemented in both AppKit and UIFoundation`) until model/layout classes live solely in `UIFoundation`. |

### 2.2 `Frameworks/AppKit/NSTextView.subproj/` (33 Files)

| File | Lines | Current Implementation Status | Key Gaps |
| :--- | ---: | :--- | :--- |
| `NSTextView.h` / `NSTextView.m` | 238 / 3,394 | Legacy TextKit 1 `NSTextView : NSText <NSTextInput>` (`NSTextView.h:L54`). `initWithFrame:` (`NSTextView.m:L233`) creates `NSTextStorage`/`NSLayoutManager`/`NSTextContainer` eagerly; `layoutManager` (`L320–321`) returns `[_textContainer layoutManager]`. Pasteboard handles only `NSRTFPboardType` & `NSStringPboardType` (`L173, L228, L559, L566, L802`). | No `NSTextInputClient` conformance (only deprecated `<NSTextInput>` from `NSTextInput.h`, 14 lines). Zero TextKit 2 (`textLayoutManager`, `textContentStorage`, `WillSwitch`/`DidSwitch` notifications). Zero `NSTextFinderClient` / `usesFindBar`. Multiple `NSUnimplementedMethod()` stubs (`L101, L1920, L1924, L2879, L2884, L2888, L3139, L3144, L3153`). No `writingToolsBehavior` property. |
| `NSLayoutManager.h` / `NSLayoutManager.m` | 163 / 2,348 | Uses `NSTypesetter` (`L87, L106`) and `NSGlyphGenerator` (`L88, L107`). Calls legacy `NSBidiHelperProcessLine` (`L324, L329`). Eagerly lays out from glyph `0` (`L491`). | `invalidateGlyphsForCharacterRange:` (`L704–707`) and `invalidateLayoutForCharacterRange:` (`L714–717`) only `NSLog` + full relayout. No `allowsNonContiguousLayout`, no `CoreText` `CTLine` backing, `TODO` at `L482`. |
| `NSTypesetter_concrete.m` / `NSATSTypesetter.m` | 1,079 / 76 | Custom glyph-by-glyph line layout calling `NSBidiHelper` (`L24, L544, L789, L1060, L1071`). Basic `NSTextAttachmentCell` lookup (`L224–228`). | No `CTTypesetter`/`CTLine`, no ICU `ubrk_*` UAX #14 line breaking, no `exclusionPaths`, no `NSTextTable` layout, `NSUnimplementedMethod()` at `L957, L962`. |
| `NSBidiHelper.h` / `NSBidiHelper.m` | 29 / 1,524 | Hand-rolled UAX #9 BiDi engine (`Copyright 1999–2009 ASMUS, Inc.`, `L370`) loading external Unicode data tables (`L82–84`, fails silently if absent). | **Delete in `P8-TEXT-1`:** Superseded by in-tree `Libraries/ICU 78.3` (`ubidi_*`) via `CoreText` (`P8-FONT-3`). |
| `NSTextContainer.h` / `NSTextContainer.m` | 66 / 221 | Rectangular container with `containerSize` & `lineFragmentPadding`. | Missing `exclusionPaths`, `lineBreakMode`, `maximumNumberOfLines`, and TextKit 2 `textLayoutManager` weak back-reference. |
| `NSTextStorage.m` / `NSTextStorage_concrete.m` | 163 / 149 | Subclasses `NSMutableAttributedString`; wraps flat `_string` + `_rangeToAttributes`. | `O(N)` edits on large documents; no piece-table/gap-buffer or `NSTextContentStorage` bridge. |
| `NSUndoTextOperation.h` / `.m` | 80 / 282 | `NSUndoTyping` coalesces adjacent single-char inserts (`NSTextView.h:L12–13, L112`). | Needs attribute-change coalescing, BiDi/IME composition boundary breaks (`breakUndoCoalescing`), and TextKit 2 range anchoring. |
| `NSTextTab.m`, `NSSecureLayoutManager.m`, `NSSecureTextView.m`, `NSRangeArray.m`, `NSTextViewSharedData.m` | 126 / 33 / 52 / 57 / 80 | Basic Cocotron implementations. | `NSTextTab` needs `NSParagraphStyle` decimal/right/center alignment wiring in `CoreText` tab-stop layout. |

### 2.3 `Frameworks/AppKit/RTF.subproj/`, Attachments, Tables, Lists & Panels

| File | Lines | Current Implementation Status | Key Gaps |
| :--- | ---: | :--- | :--- |
| `RTF.subproj/NSRichTextReader.m` | 762 | Hand-rolled state machine parsing `\fonttbl` (`L407`), `\colortbl` (`L490`), basic `\u` Unicode (`L732`), and `.rtfd` `TXT.rtf` path (`L75–80`). | Drops `\pict` / `\NeXTGraphic` attachments, `\trowd` tables, `\listtable` lists, paragraph indents/tabs, hyperlinks (`{\field{\*\fldinst HYPERLINK ...}}`), and document attributes (`NSAuthor`, `NSPaperSize`, etc.). |
| `RTF.subproj/NSRichTextWriter.m` | 275 | Emits `{\rtf1\ansi ` (`L90`), `{\colortbl ` (`L142`), `{\fonttbl ` (`L150`), and basic font/color runs. | No UTF-16 `\uN?` escaping for non-ASCII, no paragraph style/tabs/lists/tables, no `\NeXTGraphic` / RTFD `NSFileWrapper` attachment serialization. |
| `AppKit/NSAttributedString.m` & `NSMutableAttributedString.m` | 419 / 160 | Only `initWithPath:` (`L81`), `initWithRTF:` (`L90`), and `RTFFromRange:` (`L293`) work. | `initWithData:options:`, `initWithHTML:*`, `initWithRTFD:*`, `initWithURL:*`, `dataFromRange:`, `fileWrapperFromRange:`, `containsAttachments`, `fontAttributesInRange:` are all `NSUnimplementedMethod()` (`L56–79, L99–130, L298–311`). |
| `NSTextAttachment.m` / `NSTextAttachmentCell.m` | 48 / 70 | Minimal `fileWrapper` + `attachmentCell` holder. | Missing modern macOS `contents`, `fileType`, `image`, `bounds`, `NSTextAttachmentViewProvider`, and `CTRunDelegate` sizing bridge. |
| `NSTextList.m` / `NSTextTable/{NSTextBlock,NSTextTable,NSTextTableBlock}.m` | 37 / 117 / 45 / 42 | Data holders only; `NSTextList -markerForItemNumber:` is `NSUnimplementedMethod()` (`L33`). | Need full list marker formatting (decimal/roman/alpha/disc/circle/square) and table cell geometry/border/background rendering. |
| `NSFontPanel.m` / `NSColorPanel.m` | 251 / 251 | Legacy `.nib`-driven panels (`NSColorPanel.m:L40`, `colorPickersMatrix` `L116–132`, `NSFontPanel.m:L77, L184`). | Zero `NSAppearance` / `Harmony Modern` / `Harmony Classic` semantic tokens, zero `CoreUI` / Phosphor (`MIT`) icons, legacy `NSMatrix` layout, no eyedropper/hex/sRGB-DisplayP3 picker parity. |
| `NSText.m`, `NSTextField.m`, `NSTextFieldCell.m` | 288 / 404 / 411 | Functional single-line/field-editor controls delegating to `NSTextView` field editor. | Must remain binary- and behavior-compatible as `NSTextView` gains TextKit 2 default + TextKit 1 fallback. |

### 2.4 `Frameworks/Foundation/`, `Frameworks/CoreText/`, & In-Tree Libraries

| Component | Exact Path & Lines | Current Status | Relevance to Track #45 |
| :--- | :--- | :--- | :--- |
| `NSAttributedString` backing | `Foundation/NSAttributedString/NSMutableAttributedString_concrete.m` (`L19–205`), `NSRangeEntries.m` (`L20–420`) | Contiguous `NSMutableString` + flat `NSRangeEntries` array (`NSRangeEntryInsert` `L104`, `NSRangeEntryAtIndex` `L181`). | Works for small strings, but `O(N)` shift on every edit for 100k-line docs; `NSTextStorage` / `NSTextContentStorage` needs a chunked/piece-table backing for `O(log N)` edits. |
| `NSUndoManager` | `Foundation/NSUndoManager/NSUndoManager.m` (476 L), `NSUndoGroup.m` (82 L) | Full grouping (`beginUndoGrouping`, `groupsByEvent`, `registerUndo`, `undoNestedGroup`). | Ready to back `NSTextView` coalesced typing/attribute/paste undo groups. |
| `NSDataDetector` & `NSTextCheckingResult` | `Foundation/NSDataDetector.m` (255 L, `L29–91`), `NSTextCheckingResult.m` (166 L) | **Already implemented locally using ICU `NSRegularExpression` (`uregex_*`)** for Link (`L49–55`), Phone (`L59–61`), Date (`L65–67`), and Address (`L71–73`). Zero network calls. | Wire directly into `NSTextView` as **strictly opt-in / OFF by default** smart link & data detection. |
| `NSFileWrapper` | `Foundation/NSFileWrapper.m` (634 L, `L92, L119, L590`) | Directory wrappers + `serializedRepresentation` / `initWithSerializedRepresentation:` already implemented. | Directly backs `NSRTFDTextDocumentType` bundle read/write & flat-RTFD pasteboard (`com.apple.flat-rtfd`). |
| `CoreText` | `CoreText/Makefile` (`L8–10`), `CTTypesetter.m` (217 L), `CTLine.m` (2,502 L), `KTShaping.m` (2,215 L) | Currently still uses `KTShaping.m` (`CTLine.m:L20`) until `P8-FONT-3` lands; `CTRunDelegate` callbacks (`getWidth`, `L396–403, L651–654, L792–795`) are already wired in `CTLine.m`. | **Single shaping & line-breaking engine** for both TextKit 1 and TextKit 2 once `P8-FONT-3` lands HarfBuzz 14.4 + ICU `ubidi`/`ubrk`/`uscript`. |
| In-Tree Libraries | `Libraries/ICU` (78.3, `libicucore.A.dylib`), `Libraries/libxml2` (2.9.13 with `HTMLparser.c`), `contrib/libarchive` (BSD-2-Clause), `Libraries/zlib` | All already vendored and dual-arch built. | Zero duplicate ZIP/XML/regex/BiDi/Unicode vendoring required. |

---

## 3. Cross-Stage Roadmap Boundary Matrix (Zero Overlap Guarantee)

Cross-checked against `Docs/fleet/ROADMAP.md` and `Docs/research/*.md`:

| Existing Stage | Owned Paths / Scope | Clean Boundary with Track #45 (`P8-TEXT-1..5`) |
| :--- | :--- | :--- |
| **Stage 3.5 (`P8-FONT-1..4`)** | `Libraries/HarfBuzz/**`, `Frameworks/CoreText/**` (replaces `KTShaping.m` with HarfBuzz + ICU `ubidi`/`ubrk`/`uscript`), deletes `O2Context_builtin_FT`/`KTFont_FT`, wires CoreText `NSStringDrawing`. | `P8-TEXT-*` **never edits `CoreText` shaping or glyph rasterization**; consumes `CTTypesetter`, `CTLine`, `CTRun`, `CTRunDelegate`, and `CTParagraphStyle` as public ABI. (`P8-TEXT-1` depends on `P8-FONT-3`.) |
| **Stage 11 (`P8-DSK-1`, DONE)** | `pboard` server, `NSPasteboardItem`, `NSDraggingSession`. | `P8-TEXT-4` registers rich-text UTIs (`public.rtf`, `com.apple.flat-rtfd`, `public.html`, `public.utf8-plain-text`) on top of `P8-DSK-1` without modifying `pboard`. |
| **Stage 12 (`P8-HARM-1..4`, DONE)** | `CoreUI`, `HarmonyTheme.car`, `HarmonySymbols.pack` (Phosphor MIT), `NSAppearance`, `EnableBackdropBlur=false` default. | `P8-TEXT-4` & `P8-TEXT-5` consume `NSColor` semantic catalog tokens + Phosphor icons via `NSImage imageWithSystemSymbolName:` (mapped to Harmony symbols, zero Apple SF Symbols) and respect `EnableBackdropBlur=false`. |
| **Stage 18 (`P8-APPS-1`, `P8-APPS-7`)** | `P8-APPS-1` currently lists `NSDocument*`, `NSWindowRestoration*`, **`NSAttributedString*`**, `contrib/{md4c,mpdecimal,tinyexpr}/**`; `P8-APPS-7` owns `Applications/TextEdit/**`. | **Overlap Resolution (Director Decision #2):** Move `Frameworks/AppKit/NSAttributedString*` converters + `contrib/md4c/**` out of `P8-APPS-1` into **`P8-TEXT-3`**. `Applications/TextEdit` (`P8-APPS-7`) becomes a thin consumer of `P8-TEXT-1..5`. |
| **Stage 19 (`P8-I18N-2`, `P8-I18N-4`)** | `P8-I18N-2`: `Frameworks/InputMethodKit/**`, `NSTextInputClient.h`, `NSTextInputContext.{h,m}`, `NSKeyboardBinding/**`. `P8-I18N-4`: `contrib/hunspell/**`, `eden-spelld`, `NSSpellChecker.{h,m}`, `NSOrthography.m`. | `P8-TEXT-4` implements `NSTextView <NSTextInputClient>` marked-text storage/drawing hooks and `NSSpellChecker` squiggle rendering against the exact `NSTextInputClient` / `NSSpellChecker` protocols owned by `P8-I18N-2`/`4` — **zero edits** to `InputMethodKit`, `NSTextInputContext`, or `NSSpellChecker`. |
| **Stage 4 (`P8-SUI-3`)** | `Frameworks/SwiftUICore/**`, `Frameworks/SwiftUI/**` (`Text`, `TextEditor`). | `P8-SUI-3` embeds `NSTextView` (TextKit 2) and `NSTextLayoutManager`; `P8-TEXT-*` never touches `SwiftUI*`. |
| **Stage 40 (`P8-PERF-3`)** | `SkyLightServer` damage-rect compositor, `CADisplayLink.m`, 4 MiB FreeType glyph atlas. | `P8-TEXT-2` emits tight `setNeedsDisplayInRect:` dirty rects on viewport scroll/edit so `P8-PERF-3`'s damage-rect compositor only blits changed line fragments. |
| **Stage 43 (`P8-NLP-1`)** | `contrib/fastText/**`, `Frameworks/NaturalLanguage/**`, `NSLinguisticTagger.{h,m}`, `A8CFStringTokenizer.c`. | `P8-TEXT-2` uses ICU `ubrk_*` directly for word/sentence/grapheme navigation (`NSTextSelectionNavigation`) and never touches `NaturalLanguage` or `NSLinguisticTagger`. |

---

## 4. Apple's TextKit 1 + TextKit 2 ABI & Compatibility Bridge

### 4.1 Exact macOS 14/15/26 Framework & Class Ownership (Verified Against Host `MacOSX.sdk`)

Verified directly against `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk`:
- **`AppKit.framework`** (`install-name: /System/Library/Frameworks/AppKit.framework/Versions/C/AppKit`, `compatibility-version: 45`) **re-exports**:
  - `/System/Library/PrivateFrameworks/UIFoundation.framework/Versions/A/UIFoundation`
  - `/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation`
  - `/System/Library/Frameworks/ApplicationServices.framework/Versions/A/ApplicationServices`
- **`UIFoundation.framework`** (`install-name: /System/Library/PrivateFrameworks/UIFoundation.framework/Versions/A/UIFoundation`, `allowable-clients: [AppKit, SwiftUICore, CoreTransferable, ...]`) is the **sole defining binary** of all 26 TextKit 1 + TextKit 2 model & layout classes:
  - **TextKit 1 (14 classes):** `NSTextStorage`, `NSLayoutManager`, `NSTextContainer`, `NSTypesetter`, `NSATSTypesetter`, `NSParagraphStyle`, `NSMutableParagraphStyle`, `NSTextTab`, `NSTextList`, `NSTextTable`, `NSTextTableBlock`, `NSTextBlock`, `NSTextAttachment`, `NSTextAttachmentViewProvider`.
  - **TextKit 2 (12 classes):** `NSTextContentManager`, `NSTextContentStorage`, `NSTextElement`, `NSTextParagraph`, `NSTextListElement`, `NSTextRange`, `NSTextLayoutManager`, `NSTextLayoutFragment`, `NSTextLineFragment`, `NSTextViewportLayoutController`, `NSTextSelection`, `NSTextSelectionNavigation` (plus `NSTextLocation` protocol).
- **`AppKit.framework`** directly owns the view/panel/UI classes (`NSText`, `NSTextView`, `NSTextAttachmentCell`, `NSTextFinder`, `NSTextInsertionIndicator`, `NSFontPanel`, `NSColorPanel`, `NSTextField`, `NSTextFieldCell`) and installs all 37 public TextKit headers under `AppKit.framework/Headers/` (which `#import` or re-declare the `UIFoundation` classes seamlessly).

**Mandatory EdenOS Cleanup (`P8-TEXT-1`):** Move `NSParagraphStyle*`, `NSTextTab`, `NSTextList`, `NSTextTable/*`, `NSTextAttachment`, `NSTextStorage*`, `NSTextContainer`, `NSLayoutManager`, `NSTypesetter*`, and `NSATSTypesetter` **out of `Frameworks/AppKit/Makefile` and into `PrivateFrameworks/UIFoundation/`** (removing the duplicate stub implementations in `UIFoundation.m:L635–1311`), and link `UIFoundation` against `CoreText`, `CoreGraphics`, `Foundation`, `CoreFoundation`, and `libicucore`. Because `Frameworks/AppKit/Makefile:L636` already passes `-Wl,-reexport_framework,UIFoundation`, every existing and third-party Mach-O binary linking `AppKit` resolves all TextKit 1 & 2 classes with **zero duplicate-class warnings** and 100% Apple ABI parity.

### 4.2 Dual-Mode `NSTextView` Architecture & Automatic TextKit 2 → TextKit 1 Fallback

On macOS 12–26, `NSTextView` defaults to **TextKit 2** when instantiated via `-[NSTextView initWithFrame:]`, `+[NSTextView scrollableTextView]`, or `+[NSTextView fieldEditor]`, and uses **TextKit 1** when instantiated via `-[NSTextView initWithFrame:textContainer:]` with a container whose `layoutManager != nil` or via legacy NIB decoding that wires an `NSLayoutManager`.

**Exact Runtime Fallback Protocol (verified in `MacOSX.sdk` `AppKit/Headers/NSTextView.h:L116–119, L702–703`):**
1. **Default TextKit 2 Graph:** `NSTextContentStorage` (holding `NSTextStorage` backing) ↔ `NSTextLayoutManager` ↔ `NSTextContainer` ↔ `NSTextView` (with `NSTextViewportLayoutController` driving visible fragment views/layers). `self.textLayoutManager` and `self.textContentStorage` are non-nil; `self._layoutManager` is `nil`.
2. **Automatic Reconfiguration Trigger:** The first time any caller invokes `-[NSTextView layoutManager]` (or `-[NSTextContainer layoutManager]` when attached to a TextKit 2 `NSTextView`):
   - Post `NSTextViewWillSwitchToNSLayoutManagerNotification` (object: `self`).
   - Detach `NSTextLayoutManager` from `NSTextContainer` and `NSTextContentStorage`.
   - Preserve the exact underlying `NSTextStorage` content, `selectedRanges`, `typingAttributes`, scroll offset, and undo stack.
   - Construct an `NSLayoutManager`, attach it to `NSTextStorage` and `NSTextContainer`, and switch `NSTextView`'s internal rendering/hit-testing delegate from `_EdenTK2Driver` to `_EdenTK1Driver`.
   - Set `textLayoutManager = nil`, `textContentStorage = nil`.
   - Post `NSTextViewDidSwitchToNSLayoutManagerNotification` (object: `self`).
3. **Third-Party App Compatibility:**
   - **CotEditor / Nova / TextEdit / SwiftUI `TextEditor`:** Probe `textView.textLayoutManager != nil` first; on EdenOS they stay in fast TextKit 2 viewport mode with zero fallback.
   - **Legacy Cocoa apps / MacVim / older editors:** Access `textView.layoutManager` directly; they seamlessly trigger the one-way fallback to TextKit 1 with identical `NSTextStorage` and `CoreText` shaping underneath.
   - **Reconfiguration Guard:** Once switched to TextKit 1, subsequent `.layoutManager` accesses are `O(1)` ivar reads; `textLayoutManager` remains `nil` for the lifetime of the view (matching macOS behavior).

---

## 5. Unified CoreText + ICU Engine Design (Zero Duplicated Shaping/Line-Breaking)

Both TextKit 1 (`NSLayoutManager`/`NSTypesetter`) and TextKit 2 (`NSTextLayoutManager`/`NSTextLayoutFragment`/`NSTextLineFragment`) sit atop a **single internal C/ObjC layout kernel (`_EdenTextEngine` in `UIFoundation`)** that delegates 100% of shaping, BiDi, and Unicode segmentation to `CoreText` (`P8-FONT-3`) + `Libraries/ICU 78.3`:

```
TextKit 1 (NSLayoutManager / NSTypesetter)   TextKit 2 (NSTextLayoutManager / NSTextLayoutFragment)
                    \                                        /
                     v                                      v
              +----------------------------------------------------+
              |   _EdenTextEngine (PrivateFrameworks/UIFoundation) |
              |  - Paragraph chunker & piece-table text store      |
              |  - Line wrapper (CTTypesetter + exclusionPaths)    |
              |  - Hit-testing, BiDi dual-caret & selection nav    |
              |  - Attachment (CTRunDelegate) & table/list layout  |
              +----------------------------------------------------+
                         |                              |
                         v                              v
         Frameworks/CoreText (P8-FONT-3)        Libraries/ICU 78.3
       CTTypesetter / CTLine / CTRun /         ubidi_* (UAX #9 BiDi)
       CTRunDelegate / HarfBuzz 14.4           ubrk_* (UAX #14/#29)
                                               uregex_* (NSTextFinder)
```

### 5.1 Viewport-Driven Non-Contiguous Layout & Performance Budget (`100,000+` Lines)

Target SLA: **`O(visible_lines)` layout per frame, `< 16 ms` scroll/edit frame time on `100,000+`-line documents, `< 32 MiB` layout/backing memory overhead** (on both `arm64` HVF and `amd64` TCG).

1. **Piece-Table / Chunked Rope Backing (`_EdenPieceTextStorage`):**
   - Replace flat `NSMutableString` + linear `NSRangeEntries` shifts inside `NSTextStorage` / `NSTextContentStorage` with a **UTF-16 piece table indexed by a small B-tree (fanout 32)** storing per-node `(utf16_len, newline_count)` summaries, paired with a **B-tree attribute run map**.
   - **Complexity:** Insert/delete at any offset is `O(log N)` (~1–3 µs even on a 10 MB / 100k-line file); line-number ↔ UTF-16 offset lookup is `O(log N)`; `NSTextLocation` (`_EdenTextLocation`) wraps a stable piece-node offset with generation counter.
   - **Memory:** Original file buffer is mmap'd or single-slab immutable; edits append to an append-only add buffer. A 100,000-line (~6 MB) source file uses ~6 MB raw text + ~1.5 MB B-tree/paragraph index = **< 10 MiB** before layout cache.
2. **Non-Contiguous Viewport Layout (`NSTextViewportLayoutController` & `allowsNonContiguousLayout`):**
   - **Paragraph Index (`_EdenParagraphIndex`):** A Fenwick / B-tree of paragraph heights initialized with an **estimated height** (`defaultLineHeight * max(1, ceil(paraChars / avgCharsPerLine))`) in `O(1)` per paragraph — **zero shaping off-screen**.
   - **Viewport Window:** `NSTextViewportLayoutController` computes `viewportBounds` expanded by an overdraw margin (`+1.5 × viewportHeight` above and below). Only paragraphs intersecting this window materialize `NSTextLayoutFragment` → `CTTypesetter` → `NSArray<NSTextLineFragment *>` (each wrapping a `CTLineRef`).
   - **Bounded LRU Fragment Cache:** Cap materialized `NSTextLayoutFragment` objects at **256 paragraphs** (~4–8 MiB including `CTLineRef` glyph runs). Evicted fragments retain their measured `CGFloat height` in `_EdenParagraphIndex` so scrollbar thumb geometry remains exact without jumpiness.
   - **TextKit 1 Non-Contiguous Parity:** `NSLayoutManager` sets `allowsNonContiguousLayout = YES` by default (matching modern AppKit) and delegates its line-fragment cache to the exact same `_EdenParagraphIndex` + 256-paragraph LRU cache.
   - **Tight Damage Rects for `P8-PERF-3`:** Single-character edits re-shape only the modified paragraph; if its height is unchanged, `NSTextView` invalidates only that paragraph's rect (`setNeedsDisplayInRect:`). If height changes, only the delta below the paragraph scrolls via `NSScrollView` bit-blit + dirty strip.

### 5.2 Caret Geometry, BiDi Dual Carets, Selection Navigation, Exclusions, Attachments & Vertical/CJK

- **Caret Geometry & Affinity (`NSSelectionAffinityUpstream` / `Downstream`):** At soft-wrap boundaries, `upstream` places the caret at the trailing visual edge of line $k$; `downstream` places it at the leading visual edge of line $k+1$ via `CTLineGetOffsetForStringIndex(line, charIdx, &secondaryOffset)`.
- **BiDi Split / Dual Carets (UAX #9):** When `CTLineGetOffsetForStringIndex` returns `primaryOffset != secondaryOffset` (at an LTR↔RTL run boundary), `NSTextView` renders a **primary caret** (solid, full height, directional flag matching current keyboard input direction) and a **secondary caret** (50% height or secondary tick at `secondaryOffset`), matching macOS AppKit.
- **`NSTextSelectionNavigation` (ICU UAX #29):** Word (`UBRK_WORD`), grapheme cluster (`UBRK_CHARACTER`), sentence (`UBRK_SENTENCE`), and line-boundary moves use thread-local pooled `UBreakIterator` instances (`Libraries/ICU 78.3`) so emoji ZWJ sequences, combining marks, and Indic/Arabic clusters never split mid-grapheme. Visual left/right arrow traversal walks `CTRun` visual order inside each `CTLine`.
- **Non-Rectangular `exclusionPaths`:** For each candidate line `y` in `NSTextContainer`, intersect the horizontal band `[y, y + lineHeight]` against each `NSBezierPath` in `exclusionPaths` (flattened to polylines and cached per container width) to yield available horizontal spans `[x_start, x_end]`, feeding each span width into `CTTypesetterSuggestLineBreak`.
- **Inline `NSTextAttachment` Sizing & Baseline Alignment:** Every `NSAttachmentCharacter` (`U+FFFC`) is assigned a `CTRunDelegateRef` (already supported in `Frameworks/CoreText/CTLine.m:L396–403, L651–654, L792–795`) whose `getAscent`/`getDescent`/`getWidth` callbacks query `attachment.bounds` (or `attachmentCell.cellSize` + `cellBaselineOffset`). `NSTextAttachmentViewProvider` embeds live `NSView` subviews positioned from the `NSTextLineFragment` attachment origin.
- **Vertical / CJK Text Layout (`NSLayoutOrientationVertical`):** Honor `kCTVerticalFormsAttributeName` on `CTLine` runs, rotate the `CGContext` $-90^\circ$ for vertical `NSTextContainer` layout, and use ICU `UBRK_LINE` with CJK kinsoku line-breaking rules (`lb=strict`/`normal`).

---

## 6. Upstream-First Rich-Text Document Converters (ZERO GPL/LGPL)

All converters live behind `NSAttributedString` / `NSMutableAttributedString` AppKit document methods (`initWithData:options:documentAttributes:error:`, `initWithURL:options:...`, `dataFromRange:documentAttributes:error:`, `fileWrapperFromRange:documentAttributes:error:`) in `Frameworks/AppKit/NSAttributedString+DocumentConverters.m` (or `UIFoundation` for cross-framework SwiftUI reuse).

### 6.1 Format-by-Format Upstream Evaluation Matrix

| Document Type | Apple Constant | Candidate Evaluation (License / Version / Deps) | Recommended Choice & Rationale |
| :--- | :--- | :--- | :--- |
| **RTF & RTFD** | `NSRTFTextDocumentType`, `NSRTFDTextDocumentType` | No clean, actively maintained permissive C RTF-to-styled-DOM library exists (`unrtf` is GPLv3 — **FORBIDDEN**; `librtf` is LGPL — **FORBIDDEN**; `rtf2html` is GPL). EdenOS already has clean-room `RTF.subproj/NSRichTextReader.m` (762 L) & `NSRichTextWriter.m` (275 L) + `Foundation/NSFileWrapper.m` (634 L). | **Upgrade EdenOS's clean-room `RTF.subproj`** (MPL-2.0): add full RTF 1.9 control words (`\uN?` UTF-16 + `\ucN`, `\ansicpg` via ICU `ucnv_*`, `\pard`/indents/tabs, `\listtable`/`\listoverride`, `\trowd`/`\cell`/`\row` → `NSTextTable`, `{\field{\*\fldinst HYPERLINK ...}}`, `\pict` & `\NeXTGraphic` → `NSTextAttachment` inside `NSFileWrapper` RTFD bundles, and `serializedRepresentation` for `com.apple.flat-rtfd`). Zero new deps. |
| **HTML** | `NSHTMLTextDocumentType` | **(A) `lexbor/lexbor`** (v2.7.0 / v3.0.0, **Apache-2.0**, zero deps, pure C99 HTML5 Living Standard + CSS parser, used by PHP 8.4 DOM). **(B) In-tree `Libraries/libxml2` 2.9.13** (`HTMLparser.c`, MIT) — HTML4 quirks parser only, no CSS parser. **(C) `WebKit` bridge** — massive multi-process launch overhead (50–150 ms + >60 MiB RAM) for simple rich-text conversion. | **Vendor `lexbor` (`contrib/lexbor`, Apache-2.0)** for `NSHTMLTextDocumentType` import (HTML5 DOM + inline/embedded CSS `font-family`/`font-size`/`font-weight`/`color`/`background-color`/`text-align`/`margin`/`ul`/`ol`/`table` → `NSAttributedString` in `< 2 ms`, zero WebKit launch). Implement clean HTML5+CSS serializer directly for export (`dataFromRange:`). *(Alternative: `Libraries/libxml2` `HTMLparser.c` + minimal CSS parser if zero new contrib library is preferred — flagged in Director Decision #3.)* |
| **Markdown** | `AttributedString(markdown:)` / `NSMarkdownDocumentType` | **(A) `mity/md4c`** (**v0.6.0**, **MIT**, single C99 file `md4c.c` + `md4c.h`, CommonMark 0.31.2 + GFM tables/tasklists/strikethrough/autolinks, zero deps, OSS-Fuzz tested, used by Qt/LibreOffice/Blender). **(B) `github/cmark-gfm`** (`0.29.0.gfm.13`, **BSD-2-Clause**, heavier AST + CMake + Python build scripts). | **Vendor `mity/md4c` v0.6.0 (`contrib/md4c`, MIT)** — 2-file drop-in C99 build (trivial dual-arch `arm64` + `amd64` `-mno-avx -mno-avx2` Makefile, zero Python/CMake build deps, streaming SAX push callbacks map directly to `NSMutableAttributedString` spans without intermediate AST). |
| **DOCX & ODT** | `NSOfficeOpenXMLTextDocumentType`, `NSOpenDocumentTextDocumentType` | ZIP container + XML (`word/document.xml`, `word/styles.xml`, `word/numbering.xml`, `word/_rels/document.xml.rels`, `word/media/*` for DOCX; `content.xml`, `styles.xml`, `Pictures/*` for ODT). Both **`contrib/libarchive`** (BSD-2-Clause, ZIP read/write) and **`Libraries/libxml2`** (MIT, streaming `xmlTextReader`) are **already in-tree**. | **Reuse in-tree `contrib/libarchive` + `Libraries/libxml2` — ZERO new third-party dependencies.** Streaming XML reader maps paragraphs, runs (`w:b`, `w:i`, `w:u`, `w:strike`, `w:color`, `w:rFonts`, `w:sz`), lists, tables (`w:tbl` → `NSTextTable`), hyperlinks, and embedded media (`NSTextAttachment`). Symmetric writer emits valid OOXML/ODT ZIP packages. |

### 6.2 Dual-Arch Cross-Build Hygiene (`arm64` + `amd64`)
- Both `mity/md4c` (v0.6.0) and `lexbor` (v2.7.0/3.0.0) are pure ISO C99 with zero x86 SIMD intrinsics required; compile with EdenOS's standard `amd64` `-mno-avx -mno-avx2` flags and `arm64` flags via thin BSD `Makefile`s under `contrib/`.
- **Strict Security Bounds on Untrusted Input:** Cap HTML/RTF nesting depth (`<= 256`), cap ZIP decompression ratio (`<= 100:1`, max uncompressed XML `<= 64 MiB`) in DOCX/ODT readers, and disable external entity/network fetching (`XML_PARSE_NONET | XML_PARSE_NOENT` off) in `libxml2` so opening a crafted rich-text file can **never** phone home or trigger XXE/zip-bomb DoS.

---

## 7. Interactive Editing, `NSTextFinder`, Pasteboard, Panels & FREEDOM Policy

### 7.1 `NSTextInputClient`, Undo Coalescing, `NSSpellChecker`, & Local-Only `NSDataDetector`
- **IME / Dead Keys (`NSTextInputClient` ↔ `P8-I18N-2`):** Upgrade `NSTextView` from legacy `<NSTextInput>` (`NSTextView.h:L54`) to full `<NSTextInputClient>` (`setMarkedText:selectedRange:replacementRange:`, `unmarkText`, `selectedRange`, `markedRange`, `hasMarkedText`, `attributedSubstringForProposedRange:actualRange:`, `firstRectForCharacterRange:actualRange:`, `characterIndexForPoint:`). Render marked text with standard underline/segment attributes and call `breakUndoCoalescing` on composition start/commit.
- **Undo Coalescing (`NSUndoManager`):** Coalesce consecutive typing/backspacing within the same word/run into one `NSUndoTyping` group; automatically break coalescing on arrow navigation, mouse click, paste, attribute change, IME commit, or `> 2.0 s` pause.
- **Spellchecking Squiggles (`NSSpellChecker` ↔ `P8-I18N-4`):** Render `NSSpellingStateAttributeName` (`NSSpellingStateSpellingFlag` red dotted underline, `NSSpellingStateGrammarFlag` green dotted underline) as temporary attributes in both TextKit 1 (`NSLayoutManager`) and TextKit 2 (`NSTextLayoutManager.addRenderingAttribute:value:forTextRange:`), querying `NSSpellChecker` asynchronously on a debounced idle timer (`350 ms`). **Strictly local Hunspell (`eden-spelld`), zero cloud spellcheck.**
- **Local-Only `NSDataDetector` (Opt-In):** Wire `Frameworks/Foundation/NSDataDetector.m` (already local ICU regex!) into `NSTextView.automaticLinkDetectionEnabled` / `automaticDataDetectionEnabled`, **defaulting to `NO` (opt-in)** so plain-text editing never mutates text or leaks URLs unless the user/app explicitly enables it.

### 7.2 `NSTextFinder` & `NSTextFinderClient` (Incremental Find & Replace Bar)
- Implement `NSTextFinder` and `NSTextFinderClient` in `Frameworks/AppKit/NSTextFinder.{h,m}` (currently absent).
- **Engine:** Back plain/case-insensitive/diacritic-insensitive/whole-word/regex search with `Libraries/ICU` (`usearch_*` for locale-aware collation search and `uregex_*` for regex, matching `NSRegularExpression`). Run incremental background chunked search on documents `> 50 KB` so typing in the Find bar never drops below 60 fps.
- **UI Bar (`usesFindBar = YES`):** Embeds cleanly in `NSScrollView.findBarView` (top-docked, `32 pt` single-row Find, `60 pt` expanded Find & Replace) using `Harmony Modern` / `Harmony Classic` semantic tokens (`controlBackgroundColor`, `separatorColor`, `findHighlightColor`), Phosphor (`MIT`) icons (`magnifying-glass`, `caret-up`, `caret-down`, `x`), and animated yellow match highlight indicator (`NSTextFinderActionShowFindInterface`, `NextMatch`, `PreviousMatch`, `Replace`, `ReplaceAll`).

### 7.3 Rich-Text `NSPasteboard` & Drag-and-Drop
- Expand `NSTextView`'s `writablePasteboardTypes` / `readablePasteboardTypes` (currently only `NSRTFPboardType` & `NSStringPboardType` at `NSTextView.m:L173, L559`) to full modern UTIs on top of `P8-DSK-1`:
  - Priority order: `com.apple.flat-rtfd` (`NSRTFDPboardType`) → `public.rtf` (`NSRTFPboardType`) → `public.html` (`NSHTMLPboardType`) → `public.utf8-plain-text` (`NSStringPboardType`).
- Implement `NSDraggingSource` / `NSDraggingDestination` for intra-view and cross-app rich-text & image-attachment drops with live insertion-point tracking caret.
- **FREEDOM Policy:** Zero TCC or "App X would like to paste from App Y" nag prompts — pasteboard reads/writes succeed immediately on user action.

### 7.4 `NSFontPanel` & `NSColorPanel` — Harmony Modern/Classic Integration
- Replace legacy `.nib` `NSMatrix` layouts (`NSFontPanel.m:L77`, `NSColorPanel.m:L40, L116`) with programmatic AutoLayout views styled strictly via `CoreUI` + `NSAppearance` (`Harmony Modern` default + `Harmony Classic` opt-in):
  - **`NSFontPanel`:** 3-column browser (Collections / Family / Typeface) + live Size stepper/slider + live preview strip + search filter field + typography actions (`Bold`/`Italic`/Underline/Strikethrough/Text Color/Shadow), Phosphor (`MIT`) icons (`text-aa`, `magnifying-glass`, `sliders-horizontal`).
  - **`NSColorPanel`:** Segmented picker bar using Phosphor (`MIT`) icons (`palette` Color Wheel, `sliders` RGB/HSB/CMYK/Grayscale Sliders + Hex `#RRGGBB` input, `swatches` Named/System Color Lists, `eyedropper` Screen Sampler via SkyLight readback), alpha opacity slider, and persistent favorite swatch tray (`NSUserDefaults`).
  - **Visual & Performance Invariants:** **Heavy backdrop blur strictly OFF by default** (opaque/tinted `NSColor.windowBackgroundColor` / `underPageBackgroundColor` surfaces honoring `EnableBackdropBlur=false` from `P8-HARM`); zero Apple trademarks or SF Symbols; Light + Dark `NSAppearance` parity.
- **AI / Writing Tools Policy:** Expose `@property NSWritingToolsBehavior writingToolsBehavior` (macOS 15 ABI compatibility) defaulting strictly to `NSWritingToolsBehaviorNone` (`0`) with zero automatic AI menu injection, zero cloud phone-home, and opt-in-only hook for local-only user-configured tools.

---

## 8. File-Disjoint Work-Package Breakdown (`P8-TEXT-1` .. `P8-TEXT-5`)

Every package is strictly file-disjoint with zero overlap against `P8-FONT`, `P8-I18N`, `P8-APPS`, `P8-SUI`, `P8-PERF-3`, and `P8-NLP-1`.

### `P8-TEXT-1` — `UIFoundation` Deduplication & CoreText/ICU TextKit 1 Engine
- **Depends on:** `P8-FONT-3` (HarfBuzz + ICU `CoreText`), `P8-FONT-4`.
- **Owned Files:**
  - `PrivateFrameworks/UIFoundation/Makefile`, `UIFoundation.h`, `UIFoundation.m` (keep `UINibDecoder`, remove duplicate stub TextKit classes)
  - `PrivateFrameworks/UIFoundation/TextKit1/{NSParagraphStyle.{h,m},NSMutableParagraphStyle.{h,m},NSTextTab.{h,m},NSTextList.{h,m},NSTextTable/*,NSTextAttachment.{h,m},NSTextStorage*.{h,m},NSTextContainer.{h,m},NSLayoutManager.{h,m},NSTypesetter*.{h,m},NSATSTypesetter.{h,m},_EdenTextEngine.{h,m},_EdenPieceTextStorage.{h,m}}`
  - `Frameworks/AppKit/Makefile` (remove duplicate TextKit 1 `.m` entries; keep `-Wl,-reexport_framework,UIFoundation` and public headers)
  - Delete obsolete `Frameworks/AppKit/NSTextView.subproj/NSBidiHelper.{h,m}`
- **Verification & Dual-Arch Probes (`arm64` HVF + `amd64` TCG):**
  - Host-vs-guest ABI probe: `nm`/`objc_copyClassList` confirms zero duplicate ObjC class warnings across `AppKit` + `UIFoundation`, and all 14 TextKit 1 classes resolve from `UIFoundation` via `AppKit` re-export.
  - CoreText+ICU parity test: LTR/RTL/Arabic/Devanagari/CJK/emoji ZWJ line breaking, `exclusionPaths`, `NSTextTable` + `NSTextList` + `NSTextAttachment` (`CTRunDelegate`) layout geometry matches host macOS within `<= 1.0 pt`.

### `P8-TEXT-2` — TextKit 2 Architecture, Viewport Controller & Dual-Mode `NSTextView` Bridge
- **Depends on:** `P8-TEXT-1`.
- **Owned Files:**
  - `PrivateFrameworks/UIFoundation/TextKit2/{NSTextLocation.h,NSTextRange.{h,m},NSTextElement.{h,m},NSTextParagraph.{h,m},NSTextListElement.{h,m},NSTextContentManager.{h,m},NSTextContentStorage.{h,m},NSTextLayoutManager.{h,m},NSTextLayoutFragment.{h,m},NSTextLineFragment.{h,m},NSTextViewportLayoutController.{h,m},NSTextSelection.{h,m},NSTextSelectionNavigation.{h,m},NSTextAttachmentViewProvider.{h,m}}`
  - `Frameworks/AppKit/Headers/{NSTextContentManager.h,NSTextElement.h,NSTextLayoutFragment.h,NSTextLayoutManager.h,NSTextLineFragment.h,NSTextListElement.h,NSTextRange.h,NSTextSelection.h,NSTextSelectionNavigation.h,NSTextViewportLayoutController.h}`
  - `Frameworks/AppKit/NSTextView.subproj/{NSTextView.{h,m},_EdenTextViewTK2Driver.{h,m},_EdenTextViewTK1Driver.{h,m},NSTextInsertionIndicator.{h,m}}`
- **Verification, Dual-Arch Probes & Perf Benchmarks:**
  - Dual-mode switching test: default `[NSTextView initWithFrame:]` has `textLayoutManager != nil`; accessing `.layoutManager` fires `NSTextViewWillSwitchToNSLayoutManagerNotification` → `DidSwitch`, preserves text/selection/undo, and sets `textLayoutManager == nil`.
  - **100k-line Benchmark (`arm64` HVF + `amd64` TCG):** Load a 100,000-line (~6 MB) mixed-script document; verify initial viewport render `< 30 ms`, scroll frame p95 `< 16 ms` (`arm64` HVF; scaled TCG budget recorded), mid-file typing latency `< 8 ms`, and RSS overhead `< 32 MiB`.
  - **Visual Critique Gate (`>= 2` passes, `2x` Retina Light + Dark QMP PNG):** Inspect `NSTextView` rendering BiDi split carets, selections, inline attachments, tables, and lists against `/Users/ariya/eden-os/desktop-mockup.jpeg`.

### `P8-TEXT-3` — Upstream-First Rich-Text Document Converters (RTF/RTFD/HTML/Markdown/DOCX/ODT)
- **Depends on:** `P8-TEXT-1`. *(Note: requires removing `NSAttributedString*` & `contrib/md4c` from `P8-APPS-1` per Director Decision #2.)*
- **Owned Files:**
  - `contrib/md4c/**` (upstream `mity/md4c` v0.6.0, MIT + thin BSD `Makefile`)
  - `contrib/lexbor/**` (upstream `lexbor` v2.7.0/3.0.0, Apache-2.0, HTML+CSS modules + thin BSD `Makefile` — pending Director Decision #3)
  - `Frameworks/AppKit/RTF.subproj/{NSRichTextReader.{h,m},NSRichTextWriter.{h,m}}`
  - `Frameworks/AppKit/NSAttributedString.{h,m}`, `NSMutableAttributedString.{h,m}`
  - `Frameworks/AppKit/DocumentConverters/{_EdenRTFDConverter.{h,m},_EdenHTMLConverter.{h,m},_EdenMarkdownConverter.{h,m},_EdenOOXMLConverter.{h,m},_EdenODTConverter.{h,m}}`
- **Verification & Dual-Arch Probes:**
  - Round-trip corpus test suite (`arm64` + `amd64`): RTF (UTF-16/tables/lists/colors/hyperlinks), RTFD (`NSFileWrapper` + PNG attachment), HTML5+CSS, CommonMark+GFM Markdown, DOCX, and ODT — verifying attribute preservation, zero memory leaks, and host-vs-guest parity.
  - Security fuzz/adversarial suite: deeply nested HTML/RTF (`> 256` levels), malformed UTF-8, XXE payloads, and zip-bomb DOCX/ODT rejected cleanly with `NSError` and zero network syscalls.

### `P8-TEXT-4` — Interactive Editing (`NSTextInputClient`, Undo, `NSTextFinder`, Spell Squiggles, DataDetector, Pasteboard/DnD)
- **Depends on:** `P8-TEXT-2`, `P8-TEXT-3`, `P8-I18N-2` (headers/protocol), `P8-I18N-4` (protocol), `P8-DSK-1` (DONE).
- **Owned Files:**
  - `Frameworks/AppKit/NSTextFinder.{h,m}`, `Frameworks/AppKit/NSTextFinderBarView.{h,m}`
  - `Frameworks/AppKit/NSTextView.subproj/{NSTextView+TextInputClient.m,NSTextView+PasteboardDragging.m,NSTextView+FindAndCheck.m,NSUndoTextOperation.{h,m}}`
- **Verification & Visual Critique Gate:**
  - Functional tests (`arm64` + `amd64`): marked-text IME composition + undo coalescing, incremental ICU regex Find & Replace across 100k lines (`< 50 ms`), `com.apple.flat-rtfd`/`public.rtf`/`public.html` copy-paste & drag-drop with zero TCC prompts, `automaticLinkDetectionEnabled == NO` & `writingToolsBehavior == None` by default.
  - **Visual Critique Gate (`>= 2` passes, `2x` Retina Light + Dark QMP PNG):** Inspect `NSTextFinder` bar (collapsed Find + expanded Find & Replace) and spell-squiggle highlights in both `Harmony Modern` and `Harmony Classic`.

### `P8-TEXT-5` — Harmony `NSFontPanel` & `NSColorPanel` Modernization
- **Depends on:** `P8-TEXT-1`, `P8-HARM-4` (DONE).
- **Owned Files:**
  - `Frameworks/AppKit/{NSFontPanel.{h,m},NSFontPanelCell.{h,m},NSColorPanel.{h,m},NSColorPicker*.{h,m}}`
- **Verification & Visual Critique Gate:**
  - Functional tests (`arm64` + `amd64`): live `changeFont:` / `changeColor:` target-action dispatch to `NSTextView`, Hex/RGB/HSB/CMYK/Wheel/Swatches parity, eyedropper sampling, and `EnableBackdropBlur == false` default verified.
  - **Visual Critique Gate (`>= 2` passes, `2x` Retina Light + Dark QMP PNG):** Inspect `NSFontPanel` and `NSColorPanel` (all picker tabs) in Light + Dark under `Harmony Modern` and `Harmony Classic` against `/Users/ariya/eden-os/desktop-mockup.jpeg` (zero SF Symbols, zero Apple trademarks, crisp Phosphor icons, balanced spacing).

---

## 9. Director Decisions Needed

1. **Deduplicate TextKit 1 into `PrivateFrameworks/UIFoundation` Immediately (`P8-TEXT-1`):**
   - *Recommendation:* **Approve.** Move all 14 TextKit 1 + 12 TextKit 2 model/layout classes into `UIFoundation.framework` and keep `AppKit`'s existing `-Wl,-reexport_framework,UIFoundation`. This fixes a live duplicate-ObjC-class collision today and matches Apple's exact macOS 14–26 ABI (enabling `SwiftUICore` to use `UIFoundation` directly too).
2. **Reassign `NSAttributedString*` Converters & `contrib/md4c` from `P8-APPS-1` to `P8-TEXT-3`:**
   - *Recommendation:* **Approve.** Eliminates file overlap in `Docs/fleet/ROADMAP.md` so `P8-APPS-1` owns `NSDocument`/`NSWindowRestoration`/`LSRegistry`/`mpdecimal`/`tinyexpr`, while `P8-TEXT-3` owns the complete rich-text converter suite (`RTF`/`RTFD`/`HTML`/`Markdown`/`DOCX`/`ODT`) and `contrib/md4c`.
3. **HTML Converter Engine — Vendor `lexbor` (Apache-2.0) vs Reuse In-Tree `Libraries/libxml2` `HTMLparser.c`:**
   - *Recommendation:* **Vendor `lexbor` (`contrib/lexbor`, Apache-2.0, HTML+CSS modules only).** `libxml2`'s `HTMLparser.c` is HTML4-only and lacks a CSS parser, meaning we would otherwise have to hand-roll a CSS tokenizer/cascade parser. `lexbor` is pure C99, zero-dependency, Apache-2.0, and avoids ever launching `WebKit` for `NSHTMLTextDocumentType`.
4. **Markdown Engine — `mity/md4c` v0.6.0 (MIT) vs `github/cmark-gfm` (BSD-2-Clause):**
   - *Recommendation:* **Approve `mity/md4c` v0.6.0 (MIT).** Already anticipated in `ROADMAP.md`, 2-file C99 drop-in with CommonMark 0.31.2 + GFM tables/tasklists/strikethrough, zero Python/CMake build dependencies, and streaming callbacks that map directly to `NSMutableAttributedString`.
5. **Default `NSTextView` Mode — TextKit 2 Default with Automatic TextKit 1 Fallback:**
   - *Recommendation:* **Approve.** Matches macOS 12–26 behavior: modern apps (TextEdit, Notes, SwiftUI `TextEditor`, CotEditor) get `O(visible_lines)` TextKit 2 viewport performance automatically, while legacy apps accessing `.layoutManager` transparently fall back to TextKit 1 on the same `CoreText`+ICU engine.
