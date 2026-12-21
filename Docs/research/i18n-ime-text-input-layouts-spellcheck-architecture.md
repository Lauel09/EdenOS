# EdenOS Internationalization, Keyboard Layouts, IME, Emoji, Spellchecking & Locale Architecture (Research #19)

**Status:** Architecture & Research Proposal (Slot #6 — Research-Only)  
**Target Architectures:** `arm64` + `amd64` (dual-arch Mach-O, Apple binary-compatible ABI)  
**Scope:** Keyboard Layouts (`.keylayout` / `'uchr'`), `HIToolbox` Text Input Sources (TIS) & `UCKeyTranslate`, Cocoa Text Input (`NSTextInputContext` / `NSTextInputClient` / Key Bindings / `InputMethodKit`), Upstream Permissive IME Engines, Harmony Emoji & Character Viewer, Spellchecking (`NSSpellChecker` / `eden-spelld` / `NaturalLanguage`), Locale / ICU 78.3 / `tzdata` / BiDi & RTL UI Readiness.  
**Policy Compliance:** Upstream-First, Zero GPL/AGPL, Zero LGPL-3.0-only, FREEDOM Policy (no TCC/Input-Monitoring gates, no code-signing/entitlement gates on `~/Library/Input Methods/*.app`), Brand Hygiene (no Apple trademarks or proprietary font/dictionary assets).

---

## 1. Executive Summary & Current EdenOS Gap Audit

EdenOS already possesses strong foundational primitives for internationalization — most notably **ICU 78.3** (`Libraries/ICU/`) compiled into `/usr/lib/libicucore.A.dylib` with the full 32 MB `icudt78l.dat` data bundle, a vendored **libxkbcommon 1.6.0 (MIT)** in `CoreServices/WindowServer/libxkbcommon/`, and active Phase 8 tracks for HarfBuzz/CoreText shaping (`P8-FONT-1..4`), `libxpc`/`NSXPCConnection` (`P8-APP-2`), and Harmony UI (`P8-HARM-1..4`, complete). However, the text-input, keyboard-layout, IME, spellchecking, and locale/tzdata layers between HID events and AppKit/Carbon clients are either hardcoded US-QWERTY stubs or completely absent.

### 1.1 Concrete Codebase Gap Audit (`file:line` Inventory)

| Subsystem | Current EdenOS Implementation (`file:line`) | State | Real-App Breakage Impact |
| :--- | :--- | :--- | :--- |
| **HIToolbox TIS (`Carbon.framework`)** | `Frameworks/Carbon/Carbon.c:10-13` exports only 3 symbols (`kTISPropertyUnicodeKeyLayoutData`, `kTISPropertyInputSourceID`, `kTISNotifySelectedKeyboardInputSourceChanged`). `LMGetKbdType()` hardcoded to `40` (`:24-27`). `TISCopyCurrentKeyboardLayoutInputSource` / `TISSelectInputSource` track only a process-local `CFStringRef` defaulting to `"com.apple.keylayout.US"` (`:30-124`). `TISCreateInputSourceList` is missing. `TISGetInputSourceProperty(..., kTISPropertyUnicodeKeyLayoutData)` returns a 64-byte dummy `s_us_uchr_stub[64]` (`:128-161`) with zeroed table offsets. | Stubbed | Chromium/Electron (`ui/events/keycodes/keyboard_code_conversion_mac.mm`), `winit`/Alacritty, and MacVim read `kTISPropertyUnicodeKeyLayoutData` to parse `'uchr'` tables directly or pass them to `UCKeyTranslate`; zeroed offsets crash or drop all non-US keys. |
| **CoreServices `UCKeyTranslate`** | `Frameworks/CoreServices/CoreServices.c:32-99` uses static US-QWERTY ASCII tables (`s_vk_lower[128]`, `s_vk_upper[128]`), ignores `keyLayoutPtr`, `keyAction`, `keyboardType`, and `keyTranslateOptions`, unconditionally zeros `*deadKeyState = 0` (`:75`), and ignores `Option`/`AltGr`. | Stubbed | Dead keys (`Option+e` + `e` → `é`), Option-layer symbols (`Option+3` → `£`/`#`), German QWERTZ, French AZERTY, JIS, Russian, Arabic, and Devanagari layouts fail completely. |
| **CoreGraphics `CGEvent` Unicode** | `Frameworks/CoreGraphics/CGEvent.m:46` hardcodes `Y1_DEFAULT_KEYBOARD_TYPE 40`. `CGEventKeyboardGetUnicodeString` unconditionally sets `*actualStringLength = 0` (`:154-156`); `CGEventKeyboardSetUnicodeString` is an empty no-op (`:158-160`). | Stubbed | Electron, SDL2, GLFW, and Accessibility/automation tools inspecting `CGEventKeyboardGetUnicodeString` receive empty strings. |
| **SkyLightServer & `libxkbcommon`** | `CoreServices/SkyLightServer/SkyLightServer.c:3961-4050` translates raw USB HID usages (`0xE3`/`0xE7` Cmd, `0x2B` Tab, etc.) for WM shortcuts only. Meanwhile `CoreServices/WindowServer/libxkbcommon/Makefile:1-56` already builds real **libxkbcommon 1.6.0 (MIT)** with a checked-in bison parser and a US-only compose header (`eden-us-compose.h:1-30`), while `Libraries/MiscLibs/libxkbcommon-stub.a` exists separately (`eden-xkb-impl.h:10-14`). | Fragmented | Layout state is not shared system-wide across `SkyLightServer`, `Carbon` TIS, and `AppKit`; only US compose is compiled in. |
| **`NSTextInputContext` & `NSView.inputContext`** | `Frameworks/AppKit/NSView.m:1197-1213` caches `-inputContext` in a fixed 64-entry static array (`s_views[64]`, `s_ctxs[64]`, leaks on dealloc, fails >64 views). `Frameworks/AppKit/NSView.m:2551-2601` implements `NSTextInputContext` as a 50-line inline stub hardcoding `selectedKeyboardInputSource` → `@"com.apple.keylayout.US"`, no-op `invalidateCharacterCoordinates` and `discardMarkedText`, and `handleEvent:` blindly forwarding to `[_client interpretKeyEvents:@[event]]`. | Stubbed | All CJK/Indic IME composition, dead-key preedit underlines, and input-source switching are non-functional. |
| **`NSTextInputClient` & `NSTextView`** | `Frameworks/AppKit/NSTextView.subproj/NSTextView.h:54` & `NSTextInput.h:11-12` conform only to deprecated 10.0 `@protocol NSTextInput`. `@protocol NSTextInputClient` does not exist anywhere in `Frameworks/AppKit/`. `NSTextView.m` lacks `setMarkedText:selectedRange:replacementRange:`, `unmarkText`, `hasMarkedText`, `markedRange`, `attributedSubstringForProposedRange:actualRange:`, `validAttributesForMarkedText`, and 2-arg `firstRectForCharacterRange:actualRange:` (only legacy 1-arg view-space rect at `:2874`; `characterIndexForPoint:` at `:2885` is `NSUnimplementedMethod()`). | Missing | Chromium/Electron (`RenderWidgetHostViewCocoa`), WebKit (`WKWebView`), Alacritty (`winit`), and Harmony `TextEdit`/`Terminal` require `NSTextInputClient` + screen-space `firstRectForCharacterRange:actualRange:` to position IME candidate windows. |
| **Cocoa Key Bindings** | `Frameworks/AppKit/NSResponder.m:67-124` delegates to `NSKeyboardBindingManager` (`NSKeyboardBindingManager.m:19-40`), which parses legacy Cocotron `StandardKeyBindings.keyBindings` (`"command,0x0078" = "cut:"`), not Apple's `StandardKeyBinding.dict` / `~/Library/KeyBindings/DefaultKeyBinding.dict` (`"^a" = "moveToBeginningOfParagraph:"`). | Divergent | Emacs-style macOS bindings (`Ctrl+A/E/K/Y/N/P/F/B/D/H/T`), multi-stroke chords, and user `DefaultKeyBinding.dict` customizations do not work. |
| **`InputMethodKit.framework`** | `Frameworks/InputMethodKit/` does not exist (`0` files). | Missing | Out-of-process IMEs (`/System/Library/Input Methods/*.app`, `~/Library/Input Methods/*.app`) cannot register `IMKServer`, handle events via `IMKInputController`, or show `IMKCandidates`. |
| **Spellchecking (`NSSpellChecker` / `NSSpellEngine`)** | `Frameworks/AppKit/NSSpellChecker.m:53-55` crashes/returns nil via `[[NSSpellEngine allSpellEngines] objectAtIndex:0]` (0 `.spellEngine` bundles exist). `:94-105` has a static variable-shadowing bug in `userPreferredLanguages` returning `nil`. `:187,219,255,286,321,334,344-348,382-406` are `NSUnimplementedMethod()`. `Frameworks/Foundation/NSSpellEngine.m:45-77` is 100% `NSUnimplementedMethod()`. `NSOrthography.m:49-53` ignores its `script` parameter. `NSTextView.m:461-479` returns a hardcoded 9-word Cocotron array for completions. | Broken | Spellchecking, squiggly underlines, context-menu guesses, and async `requestCheckingOfString:...` fail in `TextEdit`, WebKit, and Electron. |
| **`NaturalLanguage` & `CFStringTokenizer`** | `Frameworks/NaturalLanguage/` and `NSLinguisticTagger` do not exist. `Frameworks/CoreFoundation/A8CFStringTokenizer.c` wraps ICU `ubrk_*` for word/sentence/line/paragraph and `Any-Latin` transliteration, but `kCFStringTokenizerAttributeLanguage`, `derivedSubTokens`, and `CFStringTokenizerCopyBestStringLanguage` are unimplemented stubs logging to stderr. | Partial | Word selection (`Option+Arrow`/double-click) works for Latin via ICU, but language detection, CJK/Thai tokenization tuning, and `NLTagger`/`NSLinguisticTagger` clients fail. |
| **Locale, `tzdata`, BiDi & RTL UI** | `Libraries/ICU/Makefile:1-85` builds ICU 78.3 with full `icudt78l.dat`. `CFDateFormatter.c`, `CFNumberFormatter.c`, `CFCalendar.c` use ICU, **but** `Frameworks/Foundation/NSLocale.m` stubs `+commonISOCurrencyCodes` (`:281`), ignores `AppleLanguages` in `+preferredLanguages` (`:286-293`), hardcodes only `"USD"`/`"EUR"` in currency display names (`:425-429`), and returns `nil` for non-English country names (`:433-449`). `NSTimeZone_posix.m:341-343` confirms `/usr/share/zoneinfo` & `/var/db/timezone/zoneinfo` are absent from the sysroot. `NSUserInterfaceLayoutDirection` has `0` hits in `Frameworks/AppKit/`. | Partial | Non-English locale display names, multi-language fallback (`AppleLanguages`), timezone lookups (`NSTimeZone`), and RTL layout mirroring fail. |

### 1.2 Integration Seams with Existing Phase 8 Work Packages

To prevent duplication across the Phase 8 roadmap:
- **`P8-UX-3` (`Docs/research/display-colorsync-hid-input-architecture.md:309`)**: Scoped `libxkbcommon` behind `UCKeyTranslate`/`TISInputSource`. This memo refines and completes that seam: **do not vendor a second copy of `libxkbcommon`** — promote the existing `CoreServices/WindowServer/libxkbcommon/` (1.6.0, MIT) and pair it with a real binary `'uchr'` compiler + `UCKeyTranslate` `'uchr'` state machine so unmodified macOS apps reading `kTISPropertyUnicodeKeyLayoutData` receive valid Apple binary `'uchr'` tables.
- **`P8-APP-2` (`Docs/research/electron-chromium-app-compat-architecture.md:374`)**: Delivers `libxpc`, `NSXPCConnection`, `NSXPCListener`, and `.xpc` service spawning. Both `InputMethodKit` (`IMKServer` ↔ `NSTextInputContext`) and `eden-spelld` (`NSSpellChecker`) build directly on `P8-APP-2` XPC transport.
- **`P8-FONT-2/3/4` (`Docs/research/macos-font-rendering-architecture.md`)**: Stages `Noto-COLRv1.ttf` (SIL OFL-1.1), HarfBuzz 14.4 (MIT) + ICU `ubidi`/`ubrk`/`uscript` in `CoreText`, and fixes UTF-16 surrogate pairs and `COLRv1` color emoji rendering. Our Emoji Picker and Indic/Arabic/CJK IMEs rely directly on `P8-FONT-2..4` for glyph shaping and color emoji display.
- **`P8-HARM-1..4` (`Docs/fleet/ROADMAP.md:385-390`, DONE)**: Harmony design system, `CoreUISymbols`, `SystemUIServer`, and `SystemSettings` provide the backdrop materials, semantic Light/Dark tokens, menu bar extra host, and settings pane host for Input Source switching, Keyboard settings, and the Emoji & Character Viewer popover.
- **`P8-APPS-2` & `P8-APPS-7` (`Docs/research/core-apps-productivity-suite-architecture.md:262,267`)**: Harmony `Terminal.app` (`libvterm`) and `TextEdit.app` are first-class consumers of `NSTextInputClient`, `NSSpellChecker`, and `IMKServer`.

---

## 2. Keyboard Layouts, `'uchr'` Binary Format & `HIToolbox` Text Input Sources (TIS)

### 2.1 Apple `'uchr'` Binary Format & `UCKeyTranslate()` State Machine

Unmodified macOS applications (Chromium/Electron, `winit`, SDL2, JVM, Qt) do not merely call `UCKeyTranslate()` with opaque pointers — many inspect the `CFDataRef` returned by `TISGetInputSourceProperty(src, kTISPropertyUnicodeKeyLayoutData)` directly as a `const UCKeyboardLayout *` (`<Carbon/HIToolbox/UnicodeUtilities.h>` / `<CoreServices/CarbonCore/UnicodeUtilities.h>`). Therefore, EdenOS **must** ship real, spec-compliant big/little-endian host-byte-order `'uchr'` binary blobs and implement the exact `UCKeyTranslate()` interpreter.

#### Exact `'uchr'` Binary Header & Subtable ABI (`UnicodeUtilities.h`)
All offsets are `ByteOffset` (`uint32_t`) relative to the start of `UCKeyboardLayout` (host endianness on `arm64`/`amd64`, matching macOS `kUCKeyLayoutHeaderFormat = 0x1002`):

```c
enum {
    kUCKeyLayoutHeaderFormat = 0x1002,
    kUCKeyLayoutFeatureInfoFormat = 0x2001,
    kUCKeyModifiersToTableNumFormat = 0x3001,
    kUCKeyToCharTableIndexFormat = 0x4001,
    kUCKeyStateRecordsIndexFormat = 0x5001,
    kUCKeyStateTerminatorsFormat = 0x6001,
    kUCKeySequenceDataIndexFormat = 0x7001
};

struct UCKeyboardTypeHeader {
    uint32_t keyboardTypeFirst;           // e.g. 0 or 40 (ANSI), 41 (ISO), 42 (JIS)
    uint32_t keyboardTypeLast;
    uint32_t keyModifiersToTableNumOffset; // -> UCKeyModifiersToTableNum
    uint32_t keyToCharTableIndexOffset;    // -> UCKeyToCharTableIndex
    uint32_t keyStateRecordsIndexOffset;   // -> UCKeyStateRecordsIndex (0 if no dead keys)
    uint32_t keyStateTerminatorsOffset;    // -> UCKeyStateTerminators (0 if none)
    uint32_t keySequenceDataIndexOffset;   // -> UCKeySequenceDataIndex (0 if no multi-UTF16 outputs)
};

struct UCKeyboardLayout {
    uint16_t keyLayoutHeaderFormat;        // 0x1002
    uint16_t keyLayoutDataVersion;         // 0x0000
    uint32_t keyLayoutFeatureInfoOffset;   // -> UCKeyLayoutFeatureInfo (maxOutputLength)
    uint32_t keyboardTypeCount;
    struct UCKeyboardTypeHeader keyboardTypeList[1]; // variable length
};
```

#### `UCKeyTranslate()` Execution Algorithm (`CoreServices/CarbonCore`)
Signature:
```c
OSStatus UCKeyTranslate(
    const UCKeyboardLayout *keyLayoutPtr,
    uint16_t virtualKeyCode,     // macOS kVK_* (0x00..0x7F), masked with 0x7F
    uint16_t keyAction,          // kUCKeyActionDown=0, Up=1, AutoKey=2, Display=3
    uint32_t modifierKeyState,   // (CarbonEventModifiers >> 8) & 0xFF (bit0=Cmd,1=Shift,2=AlphaLock,3=Opt,4=Ctrl...)
    uint32_t keyboardType,       // LMGetKbdType(): 40=ANSI, 41=ISO, 42=JIS
    OptionBits keyTranslateOptions, // kUCKeyTranslateNoDeadKeysMask = (1 << 0)
    uint32_t *deadKeyState,      // 0 = ground state; >0 = 1-based dead-key state index
    UniCharCount maxStringLength,
    UniCharCount *actualStringLength,
    UniChar unicodeString[]
);
```
1. **Select `UCKeyboardTypeHeader`:** Scan `keyboardTypeList[0..keyboardTypeCount-1]` for `keyboardTypeFirst <= keyboardType <= keyboardTypeLast`; fall back to index `0` if unmatched.
2. **Resolve Modifier Table:** Using `UCKeyModifiersToTableNum`, map `modifierKeyState & 0xFF` to `tableNum` (or `defaultTableNum` if out of `modifiersCount`).
3. **Lookup `UCKeyOutput` (`uint16_t`):** Index `keyToCharTableOffsets[tableNum][virtualKeyCode]` (guarding `virtualKeyCode < keyToCharTableSize`).
4. **Decode `UCKeyOutput` Tagged Value:**
   - Bits `15..14 == 0b01` (`kUCKeyOutputStateIndexMask = 0x4000`, index = `out & 0x3FFF`): look up `UCKeyStateRecord` in `UCKeyStateRecordsIndex`.
     - If `*deadKeyState == 0`: emit `stateZeroCharData` (or resolve sequence if `>= 0xFFFE`), set `*deadKeyState = stateZeroNextState` (unless `kUCKeyTranslateNoDeadKeysMask` is set, in which case emit terminator from `UCKeyStateTerminators` and leave `*deadKeyState = 0`).
     - If `*deadKeyState != 0`: search `UCKeyStateEntryTerminal` / `UCKeyStateEntryRange` (matching `stateEntryFormat` `0x0001` or `0x0002`) for `curState == *deadKeyState`. On hit, emit `charData` and update `*deadKeyState = nextState` (if range format). On miss, emit terminator for the previous `*deadKeyState` followed by the `stateZeroCharData` for the new key, and set `*deadKeyState = stateZeroNextState`.
   - Bits `15..14 == 0b10` (`kUCKeyOutputSequenceIndexMask = 0x8000`, index = `out & 0x3FFF`): emit multi-`UniChar` slice from `UCKeySequenceDataIndex` (`charSequenceOffsets[idx] .. charSequenceOffsets[idx+1]`).
   - Otherwise (`0x0000..0x3FFF` or `0xC000..0xFFFD`): literal single UTF-16 `UniChar` (if `*deadKeyState != 0`, first flush its terminator from `UCKeyStateTerminators`, reset `*deadKeyState = 0`, then append the literal). `0xFFFE` / `0xFFFF` (`kUCKeyOutputTestForIndexMask`) produce 0 characters.
5. **Action & Dead-Key Guard:** On `kUCKeyActionUp`, return 0 characters without mutating `*deadKeyState`. On `kUCKeyActionDisplay`, never leave a non-zero dead-key state (emit terminator immediately).

### 2.2 Upstream-First Layout Generation: `.keylayout` XML + `uchrc` Compiler + Existing `libxkbcommon`

Rather than hand-authoring 50+ binary `'uchr'` files or vendoring a second `libxkbcommon`:
1. **Promote Existing `libxkbcommon 1.6.0` (MIT):** Move/share `CoreServices/WindowServer/libxkbcommon/` as `/usr/lib/libxkbcommon.dylib` (eliminating `Libraries/MiscLibs/libxkbcommon-stub.a` duplication) for XKB/Wayland/evdev fallback and keycode diagnostics.
2. **Build-Time XML `.keylayout` → `'uchr'` Compiler (`tools/uchrc/`):** Write a small (~600 LoC, MIT/BSD) Python/C host build tool that parses standard macOS XML `.keylayout` (`<keyboard>`, `<layouts>`, `<modifierMap>`, `<keyMapSet>`, `<actions>`, `<terminators>`) and emits exact `'uchr'` binary blobs (for both `arm64` and `amd64`, both little-endian).
   - **Bonus:** At runtime, `HIToolbox` TIS can also parse user-installed `.keylayout` XML files dropped into `~/Library/Keyboard Layouts/` or `/Library/Keyboard Layouts/` using EdenOS's existing `Libraries/libxml2` (MIT) and compile them in-memory into `'uchr'` `CFDataRef`! This delivers 100% Ukelele / custom macOS `.keylayout` compatibility under the FREEDOM policy.
3. **Permissive Layout Corpus (50+ Global Layouts):** Generate standard XML `.keylayout` sources at build time from **Unicode CLDR Keyboard Data (`keyboards/osx/` + `keyboards/linux/`, Unicode License v3)** and **`xkeyboard-config` (MIT)** mapped through the canonical USB-HID → macOS `kVK_*` table (ANSI `40`, ISO `41` with `kVK_ISO_Section = 0x0A`, JIS `42` with `kVK_JIS_Yen = 0x5D`, `kVK_JIS_Underscore = 0x5E`, `kVK_JIS_Eisu = 0x66`, `kVK_JIS_Kana = 0x68`):
   - **Shipped Bundle:** `/System/Library/Keyboard Layouts/EdenKeyboardLayouts.bundle/Contents/Resources/` containing compiled `.uchr` + source `.keylayout` + `Info.plist` for 50+ layouts: US, US-International PC, ABC-Extended, UK/British, German (QWERTZ), French (AZERTY), French-PC, Spanish, Italian, Portuguese (BR/PT), Nordic (SE/NO/DK/FI), Dutch, Swiss (DE/FR), Polish, Czech, Turkish Q/F, Russian, Ukrainian, Greek, Arabic, Hebrew, Thai, Vietnamese (Telex/VNI), Japanese (Romaji/Kana JIS), Korean (2-Set/3-Set), Devanagari (InScript + QWERTY), Bengali, Tamil, Telugu, Gujarati, Gurmukhi, Kannada, Malayalam, Dvorak, and Colemak.

### 2.3 `HIToolbox` Text Input Sources (TIS) API & System-Wide State

Replace the process-local stub in `Frameworks/Carbon/Carbon.c` with a real `TISInputSourceRef` CFType backed by a shared system-wide state daemon (`eden-tisd` or hosted inside `SkyLightServer` / `SystemUIServer` via `CFNotificationCenterGetDistributedCenter()` + `notifyd` token `com.edenos.tis.selectedSource`):

- **Full Exported TIS Symbol Set (`Carbon.framework` / `HIToolbox`):**
  - Functions: `TISGetInputSourceProperty`, `TISCreateInputSourceList`, `TISCopyCurrentKeyboardInputSource`, `TISCopyCurrentKeyboardLayoutInputSource`, `TISCopyCurrentASCIICapableKeyboardInputSource`, `TISCopyCurrentASCIICapableKeyboardLayoutInputSource`, `TISCopyInputSourceForLanguage`, `TISCreateASCIICapableInputSourceList`, `TISSelectInputSource`, `TISDeselectInputSource`, `TISEnableInputSource`, `TISDisableInputSource`, `TISRegisterInputSource`, `LMGetKbdType`.
  - Property Keys (`CFStringRef` constants): `kTISPropertyInputSourceCategory` (`kTISCategoryKeyboardInputSource`, `kTISCategoryPaletteInputSource`, `kTISCategoryInkInputSource`), `kTISPropertyInputSourceType` (`kTISTypeKeyboardLayout`, `kTISTypeKeyboardInputMethodWithoutModes`, `kTISTypeKeyboardInputMethodModeEnabled`, `kTISTypeKeyboardInputMode`), `kTISPropertyInputSourceIsASCIICapable`, `kTISPropertyInputSourceIsEnableCapable`, `kTISPropertyInputSourceIsSelectCapable`, `kTISPropertyInputSourceIsEnabled`, `kTISPropertyInputSourceIsSelected`, `kTISPropertyInputSourceID`, `kTISPropertyBundleID`, `kTISPropertyInputModeID`, `kTISPropertyLocalizedName`, `kTISPropertyInputSourceLanguages`, `kTISPropertyUnicodeKeyLayoutData`, `kTISPropertyIconImageURL`.
  - Notifications: `kTISNotifySelectedKeyboardInputSourceChanged` (`"AppleSelectedInputSourcesChangedNotification"`), `kTISNotifyEnabledKeyboardInputSourcesChanged` (`"AppleEnabledInputSourcesChangedNotification"`).
- **Compatibility IDs:** Preserve standard source IDs (`com.apple.keylayout.US`, `com.apple.keylayout.German`, etc.) as aliases/primary IDs so apps like Electron, Karabiner-style tools, and Emacs/Vim macOS ports querying `kTISPropertyInputSourceID` match without patching.
- **`CGEventKeyboardGetUnicodeString` & `CGEventKeyboardSetUnicodeString` (`Frameworks/CoreGraphics/CGEvent.m`):** Populate the event's UTF-16 buffer during HID-to-`CGEvent` translation using `UCKeyTranslate` against the active `'uchr'` (or explicit override via `CGEventKeyboardSetUnicodeString`), matching macOS `CGEvent` semantics.
- **Harmony Integration:** `SystemUIServer` renders an Input Source menu bar extra (flag/script glyph via `CoreUISymbols` + dropdown list of enabled layouts/IMEs + `Ctrl+Space` / `Globe` switcher). Harmony `SystemSettings` → *Keyboard → Input Sources* manages enabled layouts via `TISEnableInputSource`/`TISDisableInputSource` persisted in `~/Library/Preferences/com.apple.HIToolbox.plist`.

---

## 3. Cocoa Text Input Architecture (`NSTextInputContext`, `NSTextInputClient`, Key Bindings & `InputMethodKit`)

### 3.1 Exact macOS Event-to-Text Pipeline

```text
USB HID Event (SkyLightServer)
  └─► CGEvent (kVK_*, modifierFlags, UCKeyTranslate UTF-16 characters)
        └─► NSWindow.sendEvent: → firstResponder.keyDown:
              └─► NSResponder.interpretKeyEvents:@[event]
                    └─► NSTextInputContext.handleEvent:event
                          ├─ (1) Active IME (InputMethodKit XPC -> IMKInputController)
                          │      ├─ returns YES: IME calls back client via XPC:
                          │      │    setMarkedText:selectedRange:replacementRange:
                          │      │    insertText:replacementRange: / unmarkText
                          │      │    doCommandBySelector:
                          │      └─ returns NO: fall through
                          ├─ (2) Dead-key state machine (UCKeyTranslate with context's deadKeyState)
                          │      ├─ dead key entered → setMarkedText: (underlined preedit)
                          │      └─ dead key resolved → insertText:replacementRange:
                          ├─ (3) Cocoa Key Bindings (DefaultKeyBinding.dict → StandardKeyBinding.dict)
                          │      ├─ chord prefix → store pending key-binding state
                          │      └─ selector / insertText → client.doCommandBySelector: / insertText:
                          └─ (4) Printable character → client.insertText:replacementRange:
```

### 3.2 `NSTextInputClient` Protocol & `NSTextInputContext` Rewrite

1. **Add `<AppKit/NSTextInputClient.h>` (`Frameworks/AppKit/NSTextInputClient.h`):**
   Define the complete macOS 10.5+ `@protocol NSTextInputClient`:
   - Required: `insertText:replacementRange:`, `doCommandBySelector:`, `setMarkedText:selectedRange:replacementRange:`, `unmarkText`, `selectedRange`, `markedRange`, `hasMarkedText`, `attributedSubstringForProposedRange:actualRange:`, `validAttributesForMarkedText`, `firstRectForCharacterRange:actualRange:`, `characterIndexForPoint:`.
   - Optional: `attributedString`, `fractionOfDistanceThroughGlyphForPoint:`, `baselineDeltaForCharacterAtIndex:`, `windowLevel`, `drawsVerticallyForCharacterAtIndex:`.
2. **Promote `NSTextInputContext` to its own class (`Frameworks/AppKit/NSTextInputContext.h/.m`):**
   - Remove the 50-line inline stub from `Frameworks/AppKit/NSView.m:2551-2601` and replace the leaky 64-entry `s_views[64]` array at `NSView.m:1197-1213` with an associated-object / ivar-backed `NSTextInputContext` created lazily when `[self conformsToProtocol:@protocol(NSTextInputClient)]` (and released cleanly in `dealloc`).
   - Implement `currentInputContext`, `initWithClient:`, `activate`/`deactivate`, `handleEvent:`, `discardMarkedText`, `invalidateCharacterCoordinates`, `acceptsGlyphInfo`, `allowedInputSourceLocales`, `keyboardInputSources`, `selectedKeyboardInputSource`, `localizedNameForInputSource:`, and `NSTextInputContextKeyboardSelectionDidChangeNotification`.
   - Maintain per-context `uint32_t _deadKeyState` and pending multi-stroke key-binding node.
   - Maintain backward compatibility for legacy `@protocol NSTextInput` views via a thin adapter inside `NSTextInputContext`.
3. **Upgrade `NSTextView` (`Frameworks/AppKit/NSTextView.subproj/NSTextView.m`):**
   - Adopt `@protocol NSTextInputClient`.
   - Store `_markedRange` (`{NSNotFound, 0}` when inactive) and apply `markedTextAttributes` (thin underline + semantic accent background) in `NSLayoutManager` temporary attributes so marked text never pollutes the undo stack until committed via `insertText:replacementRange:`.
   - Fix `firstRectForCharacterRange:actualRange:` to convert the glyph bounding box from view coordinates → window coordinates (`convertRect:toView:nil`) → **screen coordinates** (`[window convertRectToScreen:]`), HiDPI-scaled (`backingScaleFactor`), and implement `characterIndexForPoint:` using `NSLayoutManager` glyph hit-testing.
4. **Apple-Format Key Bindings (`StandardKeyBinding.dict` + `~/Library/KeyBindings/DefaultKeyBinding.dict`):**
   - Upgrade `NSKeyboardBindingManager` to load Apple property-list dictionaries in priority order:
     1. `/System/Library/Frameworks/AppKit.framework/Resources/StandardKeyBinding.dict`
     2. `~/Library/KeyBindings/DefaultKeyBinding.dict` (user overrides, including nested chord dicts like `"^x" = { "^s" = "saveDocument:"; };`)
   - Support full Apple modifier notation (`^` Ctrl, `~` Option, `$` Shift, `@` Command, `#` Numpad) and action selectors (`moveToBeginningOfParagraph:`, `moveToEndOfParagraph:`, `deleteToEndOfParagraph:`, `yank:`, `transpose:`, `insertNewline:`, `cancelOperation:`, etc.) plus array-of-selectors and `("insertText:", "…")` bindings. Keep fallback parsing of existing `StandardKeyBindings.keyBindings` until migrated.

### 3.3 `InputMethodKit.framework` Over `P8-APP-2` XPC/Mach IPC

Create `Frameworks/InputMethodKit/` exporting the Apple binary-compatible Objective-C API:
- **`IMKServer`:** Instantiated by an out-of-process IME bundle (`.app` in `/System/Library/Input Methods/` or `~/Library/Input Methods/`). Registers a Mach/XPC service endpoint (`InputMethodConnectionName` from `Info.plist`) with `launchd` / `P8-APP-2` `NSXPCListener`. **FREEDOM Policy:** Zero code-signing, notarization, or TCC/Input-Monitoring entitlement checks — any user-installed IME in `~/Library/Input Methods/*.app` is discovered automatically by `TIS` and launched on demand when selected.
- **`IMKInputController`:** Subclassed by each IME (e.g., `EdenRimeController`, `EdenMozcController`, `EdenHangulController`). Implements `inputText:key:modifiers:client:`, `handleEvent:client:`, `commitComposition:`, `activateServer:`, `deactivateServer:`, `menu`, `candidates:`, `candidateSelected:`, `candidateSelectionChanged:`.
- **`IMKCandidates`:** Renders the floating candidate window (horizontal, vertical, or grid style: `kIMKSingleRowSteppingCandidatePanel`, `kIMKSingleColumnScrollingCandidatePanel`, `kIMKScrollingGridCandidatePanel`) using Harmony's shared AppKit + `SkyLightServer` backdrop material (`NSVisualEffectView` popover material, Light/Dark `NSAppearance` semantic tokens, crisp Retina typography, numbered selection badges).
- **Candidate Window Positioning (HiDPI-Aware):**
  1. App's `NSTextInputContext` forwards `NSEvent` over `NSXPCConnection` to the active `IMKServer`.
  2. `IMKInputController` updates marked text (`[client setMarkedText:...]`) and queries `[client firstRectForCharacterRange:NSMakeRange(pos, 0) actualRange:NULL]` over the synchronous XPC proxy.
  3. `IMKCandidates` places its borderless `NSPanel` (`level = NSPopUpMenuWindowLevel + 1`, non-activating `NSWindowStyleMaskNonactivatingPanel`, `canJoinAllSpaces`) anchored below the returned screen-space rect — clamping to the active `NSScreen.visibleFrame` and flipping above the caret if near the bottom edge.
  4. On `invalidateCharacterCoordinates` (scroll/resize), `NSTextInputContext` notifies `IMKServer` to reposition or dismiss the candidate panel.

### 3.4 Real-App Compatibility Matrix

| Application / Toolkit | Exact `NSTextInputClient` / `TIS` Calls Used | EdenOS Requirement |
| :--- | :--- | :--- |
| **Chromium / Electron** (`ui/base/ime/mac`, `RenderWidgetHostViewCocoa`) | `TISCopyCurrentKeyboardInputSource`, `kTISPropertyUnicodeKeyLayoutData`, `kTISPropertyInputSourceLanguages`, `UCKeyTranslate`, `NSTextInputContext.handleEvent:`, full `NSTextInputClient` (`setMarkedText:selectedRange:replacementRange:`, `firstRectForCharacterRange:actualRange:`, `attributedSubstringForProposedRange:actualRange:`), `NSResponder.doCommandBySelector:`. | Binary `'uchr'` data, accurate `firstRectForCharacterRange:` in screen coords, `StandardKeyBinding.dict` selectors. |
| **`winit` / Alacritty / Zed** | `TISCopyCurrentKeyboardLayoutInputSource`, `UCKeyTranslate` with `kUCKeyTranslateNoDeadKeysMask` + dead-key state, `NSTextInputClient` (`insertText:replacementRange:`, `setMarkedText:`, `hasMarkedText`, `markedRange`, `selectedRange`, `firstRectForCharacterRange:actualRange:`), `discardMarkedText`. | Real `UCKeyTranslate` dead-key state machine + `NSTextInputContext` on custom `NSView`. |
| **WebKit (`WKWebView`)** | `NSTextInputContext` (`handleEvent:`, `invalidateCharacterCoordinates`), `NSTextInputClient`, `NSSpellChecker` async `requestCheckingOfString:...`. | Full `NSTextInputClient` + async XPC spellchecker. |
| **MacVim / Emacs (NS)** | `TISSelectInputSource` (ASCII mode switch on Esc), `TISCopyCurrentASCIICapableKeyboardInputSource`, `NSTextInputClient`, `DefaultKeyBinding.dict`. | `TISSelectInputSource` cross-process sync + ASCII-capable source query. |
| **Harmony `TextEdit` / `Terminal` (`P8-APPS-2/7`)** | `NSTextView` (`NSTextInputClient`, `NSSpellChecker`), `libvterm` view (`NSTextInputClient`), Emoji picker (`orderFrontCharacterPalette:`). | Upgraded `NSTextView` + `IMKServer` + Character Palette. |

---

## 4. Upstream Permissive IME Engines & Emoji / Character Palette

### 4.1 Strict License Audit of Upstream IME Engines & Dictionaries

Every candidate engine and dictionary was audited against EdenOS's **Zero GPL/AGPL and Zero LGPL-3.0-only** policy:

| Language / Script | Candidate Upstream | License | Verdict | Technical & License Rationale |
| :--- | :--- | :--- | :--- | :--- |
| **Chinese (Engine)** | `rime/librime` (v1.11+) | **BSD-3-Clause** | **APPROVED** | Modular C++17 IME core, cross-compiles cleanly for `arm64`/`amd64`, depends on permissive libs (`yaml-cpp` MIT, `leveldb` BSD-3, `marisa` BSD-2, `opencc` Apache-2.0, `glog` BSD-3). |
| **Chinese (Simplified Pinyin Dict)** | `rime/rime-pinyin-simp` | **Apache-2.0** | **APPROVED** | Derived from Android Pinyin IME (Apache-2.0). Clean, lightweight, zero copyleft taint. |
| **Chinese (Simp ↔ Trad Conversion)** | `BYVoid/OpenCC` | **Apache-2.0** | **APPROVED** | Standard open-source Traditional/Simplified/HK/TW converter used natively by `librime`. |
| **Chinese (Cantonese Jyutping)** | `rime/rime-cantonese` (core) | **CC-BY-4.0** | **APPROVED** | Core Jyutping schema & dictionaries are CC-BY-4.0 (exclude `jyut6ping3.maps` which is ODbL-1.0 to avoid share-alike data obligations). |
| **Chinese (Zhuyin/Cangjie Data)** | **Unicode Unihan** (`Unihan_Readings.txt`) + `moedict.tw` | **Unicode-3.0 / CC0-1.0** | **APPROVED** | Build-time generator emits clean Rime `.dict.yaml` for Bopomofo/Zhuyin and Cangjie without any LGPL-3.0 dependency. |
| **Chinese (Rejected Dicts)** | `rime-ice` (GPL-3.0), `rime-luna-pinyin` (LGPL-3.0), `rime-bopomofo` (LGPL-3.0), `rime-cangjie` (LGPL-3.0), `rime-essay` (LGPL-3.0) | **GPL-3.0 / LGPL-3.0** | **REJECTED** | Violates Zero GPL and Zero LGPL-3.0-only policy. Explicitly blocked by build-time SPDX check. |
| **Japanese (Kana-Kanji)** | `google/mozc` | **BSD-3-Clause** | **APPROVED** | Both C++ engine (`converter`, `composer`, `prediction`, `rewriter`) and `dictionary_oss` are BSD-3-Clause. Build only the headless `mozc_engine` library (`~12-18 MB` dictionary + `~4 MB` `.dylib`) wrapped in an `IMKServer` bundle (`EdenMozc.app`), skipping Chromium/Qt/Android GUI targets. |
| **Japanese (Rejected Engines)** | `ueno/libkkc`, `ueno/libskk` | **GPL-3.0-or-later** | **REJECTED** | GPL-3.0-only — prohibited. |
| **Korean (Hangul 2-Set / 3-Set)** | **Clean-room Hangul Jamo Automaton** (vs `libhangul` LGPL-2.1) | **MIT / BSD-2-Clause** (vs LGPL-2.1) | **RECOMMEND: Clean-room MIT/BSD** | Hangul composition is a deterministic ~250-LoC finite state machine governed by the Unicode Standard §3.12 formula (`S = 0xAC00 + (L × 21 + V) × 28 + T`) with compound vowel/coda tables. Writing a clean-room MIT/BSD `EdenHangul.app` `IMKServer` avoids even dynamic LGPL-2.1 compliance overhead (`libhangul`) and adds <50 KB binary footprint; optional Hanja lookup uses `Unihan` (Unicode-3.0). |
| **Indic & Complex Scripts** | **CLDR/XKB InScript & Phonetic `.keylayout`** + **ICU 78.3 Transliteration** (`utrans_*` `Latin-Devanagari`, `Latin-Bengali`, `Latin-Tamil`, `Latin-Telugu`, `Latin-Gujarati`, `Latin-Kannada`, `Latin-Malayalam`) + **`varnamproject/govarnam`** (MPL-1.1 / MIT optional) | **Unicode-3.0** (in-tree ICU 78.3) / **MPL-1.1** | **APPROVED** | Direct layouts (InScript + Phonetic QWERTY) handle native typing with zero IME overhead, shaped via `P8-FONT-3` HarfBuzz 14.4 (`MIT`) + ICU `ubidi_*`. For phonetic transliteration (e.g., typing `"namaste"` → `"नमस्ते"`), an `EdenIndic.app` `IMKServer` reuses in-tree ICU 78.3 `utrans_openU("Latin-Devanagari")` first (zero new dependencies), with optional `libvarnam` (MPL-1.1) for dictionary-ranked Malayalam/Hindi/Tamil candidates. |

### 4.2 System IME Bundles (`/System/Library/Input Methods/`)

Each engine ships as a standard macOS `.app` bundle using `InputMethodKit.framework`:
- `/System/Library/Input Methods/EdenPinyin.app` (`librime` + `rime-pinyin-simp` + `OpenCC` + Unihan Zhuyin/Cangjie + `rime-cantonese`)
- `/System/Library/Input Methods/EdenKana.app` (`mozc` BSD-3-Clause engine + `dictionary_oss`)
- `/System/Library/Input Methods/EdenHangul.app` (clean-room Hangul 2-Set/3-Set + Unihan Hanja)
- `/System/Library/Input Methods/EdenIndic.app` (ICU 78.3 transliteration + optional `varnam`)

### 4.3 Harmony Emoji & Character Viewer (`Ctrl+Cmd+Space` / Globe Key)

- **Trigger:** Global shortcut `Ctrl+Cmd+Space` (or `Fn`/Globe key, or `NSApplication.orderFrontCharacterPalette:`) launches/toggles `/System/Library/Input Methods/EdenCharacterPalette.app` (an `IMKServer` palette input source, `kTISCategoryPaletteInputSource`).
- **Data & Rendering:**
  - Emoji metadata, categories, skin-tone modifiers, ZWJ sequences, and multilingual search keywords compiled at build time from **Unicode CLDR `annotations/*.xml` + `annotationsDerived/*.xml` + Unicode `emoji-test.txt`** (**Unicode License v3**).
  - Glyph rendering uses `P8-FONT-2`/`P8-FONT-4`'s **`Noto-COLRv1.ttf`** (SIL OFL-1.1) — zero proprietary Apple Color Emoji assets.
  - Full Unicode blocks (Arrows, Math Symbols, Greek, Currency, Box Drawing, Dingbats) indexed from ICU 78.3 `u_charName()` / `ublock_getCode()` (`unames.icu` is already in `Libraries/ICU/source/data/in/`!).
- **UI & Delivery:** Floating Harmony popover (`NSVisualEffectView` popover material, Light/Dark semantic tokens, category sidebar with `CoreUISymbols`, live search bar, Recently Used persistence in `~/Library/Preferences/com.edenos.CharacterPalette.plist`). Clicking an emoji/symbol delivers it via `NSTextInputClient.insertText:replacementRange:` to the active app's focused input context (and falls back to `NSPasteboard` if no text client is focused).

---

## 5. Spellchecking, Autocorrect & Text Analysis (`NSSpellChecker`, `eden-spelld`, `NaturalLanguage`)

### 5.1 Architecture: `NSSpellChecker` → `eden-spelld` (XPC) → `Hunspell`

Mirroring macOS's `NSSpellChecker` → `AppleSpell` XPC architecture (building on `P8-APP-2` `NSXPCConnection`):
1. **Daemon (`CoreServices/eden-spelld`, LaunchAgent `com.edenos.spelld`):**
   - Loads `libhunspell.dylib` (**Hunspell**, tri-licensed **MPL-1.1 / LGPL-2.1 / GPL-2.0**, elected under **MPL-1.1**).
   - Holds dictionary caches (`.aff` + `.dic`) in memory across all client apps so a 2 MB dictionary is never duplicated per process.
   - Manages per-user learned words (`~/Library/Spelling/LocalDictionary`) and per-language word lists (`~/Library/Spelling/en`, etc.), plus user text replacements (`NSUserDictionaryReplacementItems` in global defaults).
   - Exposes an `NSXPCInterface` (`EdenSpellServiceProtocol`) with methods for:
     - `checkSpellingOfString:startingAt:language:wrap:documentTag:reply:`
     - `guessesForWord:language:reply:`
     - `completionsForPartialWord:language:reply:` (prefix trie / sorted dictionary scan replacing `NSTextView.m:461-479`'s hardcoded 9-word Cocotron list)
     - `checkTextInString:range:types:options:documentTag:reply:` (spelling + smart quotes + smart dashes + link/data-detector hooks)
     - `learnWord:language:` / `unlearnWord:language:` / `ignoreWord:documentTag:` / `closeDocumentTag:`
2. **AppKit `NSSpellChecker` Fixes (`Frameworks/AppKit/NSSpellChecker.m`):**
   - Replace the crashing `[[NSSpellEngine allSpellEngines] objectAtIndex:0]` (`:53-55`) with a lazy `NSXPCConnection` to `com.edenos.spelld` (with a direct in-process `Hunspell` fallback for headless/early-boot unit tests when `launchd` is absent).
   - Fix the static variable-shadowing bug in `userPreferredLanguages` (`:94-105`) to read `[NSLocale preferredLanguages]`.
   - Implement all currently stubbed methods: `countWordsInString:` (via `CFStringTokenizer`), `requestCheckingOfString:range:types:options:inSpellDocumentWithTag:completionHandler:` (async XPC dispatch on background queue, required by WebKit & Electron), `closeSpellDocumentWithTag:`, `completionsForPartialWordRange:inString:language:inSpellDocumentWithTag:`, `unlearnWord:`, `userQuotesArrayForLanguage:` (CLDR quotation marks via ICU), `userReplacementsDictionary`, `isAutomaticSpellingCorrectionEnabled`, `isAutomaticTextReplacementEnabled`, `correctionForWordRange:inString:language:inSpellDocumentWithTag:`, and `checkTextInRange:types:options:inSpellDocumentWithTag:orthography:wordCount:`.
3. **Fix `NSOrthography` (`Frameworks/Foundation/NSOrthography.m:49-53`):**
   - Fix `dominantLanguageForScript:` to actually look up the `script` argument in `[self languageMap]` instead of ignoring it and querying `[self dominantScript]`.

### 5.2 Strict Hunspell Dictionary License Allowlist

Dictionaries in `wooorm/dictionaries` and LibreOffice have **heterogeneous per-language licenses**. EdenOS's build fetch script (`tools/fetch-dictionaries.py`) **must enforce a strict SPDX allowlist** and fail the build if any GPL-only or LGPL-3.0-only dictionary is staged:

| Language | Upstream Source | License | Elected Terms | Status |
| :--- | :--- | :--- | :--- | :--- |
| `en_US`, `en_GB`, `en_CA`, `en_AU` | **SCOWL** (`wordlist.sourceforge.net` / `en-wordlist`) | MIT / BSD-like | MIT/BSD | **APPROVED** |
| `es_ES`, `fr_FR`, `pt_BR`, `pt_PT`, `nl_NL`, `ru_RU`, `sv_SE`, `pl_PL`, `it_IT`, `da_DK`, `nb_NO` | LibreOffice / Mozilla / `wooorm/dictionaries` | Tri-licensed `MPL-1.1 OR LGPL-2.1 OR GPL-2.0` (or `MPL-2.0`, `BSD-3-Clause`, `MIT`, `Apache-2.0`) | **MPL-1.1 / MPL-2.0 / MIT / BSD** | **APPROVED (per-file SPDX verified)** |
| `de_DE` (`igerman98` GPL-2.0/3.0-only) | `igerman98` | **GPL-2.0 / GPL-3.0 only** | — | **REJECTED** (use permissive German wordlist or exclude from default base image; users may still install their own `.aff`/`.dic` into `~/Library/Spelling/` under FREEDOM policy). |

### 5.3 `CFStringTokenizer`, `NSLinguisticTagger` & `NaturalLanguage.framework`

All text segmentation reuses **in-tree ICU 78.3** (`Libraries/ICU/`, `libicucore.A.dylib`) with zero new third-party dependencies:
1. **Complete `Frameworks/CoreFoundation/A8CFStringTokenizer.c`:**
   - Implement `CFStringTokenizerCopyBestStringLanguage(CFStringRef string, CFRange range)` using Unicode script detection (`uscript_getScript` in `libicucore`) + lightweight trigram language scoring for Latin/Cyrillic/Arabic scripts (returning BCP-47 tags like `"en"`, `"fr"`, `"de"`, `"es"`, `"ja"`, `"zh-Hans"`, `"ko"`, `"hi"`, `"ar"`).
   - Implement `kCFStringTokenizerAttributeLanguage` and `CFStringTokenizerCopyCurrentTokenAttribute` for `kCFStringTokenizerAttributeLatinTranscription` (already wired to `Any-Latin`) and `kCFStringTokenizerAttributeLanguage`.
2. **Add `NSLinguisticTagger` (`Frameworks/Foundation/NSLinguisticTagger.h/.m`) & `NaturalLanguage.framework` (`Frameworks/NaturalLanguage/`):**
   - Implement `NLTokenizer` (`NLTokenUnitWord`, `Sentence`, `Paragraph`, `Document`) directly on `CFStringTokenizer` / ICU `ubrk_*`.
   - Implement `NLLanguageRecognizer` (`dominantLanguageForString:`, `languageHypothesesWithMaximum:`) on the same script + trigram classifier used by `CFStringTokenizerCopyBestStringLanguage` (and `NSSpellChecker`'s automatic language detection `"Automatic by Language"`).
   - Implement `NLTagger` (`NLTagSchemeTokenType`, `NLTagSchemeScript`, `NLTagSchemeLanguage`, `NLTagSchemeLexicalClass` basic punctuation/whitespace/word/number classification).

---

## 6. Locale, ICU Data Packaging, BiDi & RTL UI Readiness

### 6.1 ICU 78.3 Data Packaging & Sysroot Audit (`arm64` + `amd64`)

- **Current State (`Libraries/ICU/Makefile:1-85`):** Builds ICU 78.3 with `--disable-renaming` and `--with-data-packaging=library`, producing `/usr/lib/libicucore.A.dylib` + `/usr/lib/libicudata.dylib` from the 32 MB `Libraries/ICU/source/data/in/icudt78l.dat`. Both `arm64` and `amd64` are little-endian, so `icudt78l.dat` is byte-identical across both architectures.
- **Verification Needed in Image Packaging:** Ensure `libicudata.dylib` (or `/usr/share/icu/icudt78l.dat` if split) is always staged into both `sysroot-arm64` and `sysroot-amd64` disk images, and verify `u_setDataDirectory("/usr/share/icu")` fallback if `libicudata` is ever packaged externally.

### 6.2 `NSLocale` & `tzdata` Fixes

1. **`Frameworks/Foundation/NSLocale.m` Gaps to Close:**
   - `+preferredLanguages` (`:286-293`): Read `AppleLanguages` array from `NSUserDefaults` (`NSGlobalDomain`), falling back to `LC_ALL`/`LANG` env vars and `@[@"en-US"]`.
   - `+commonISOCurrencyCodes` (`:281`): Implement via ICU `ucurr_openISOCurrencies(UCURR_COMMON | UCURR_NON_DEPRECATED, &err)`.
   - `displayNameForKey:NSLocaleCurrencyCode` (`:425-429`): Replace hardcoded `"USD"`/`"EUR"` with ICU `ucurr_getName(code, localeID, UCURR_LONG_NAME, &isChoice, &len, &err)`.
   - `displayNameForKey:NSLocaleCountryCode` (`:433-449`): Replace English-only `NSLocaleCountryNames.inc` with ICU `uloc_getDisplayCountry()` so every locale (`fr`, `ja`, `hi`, `ar`, `de`, etc.) returns properly localized country names.
   - Add `NSLocaleLanguageDirection` (`+characterDirectionForLanguage:`, `+lineDirectionForLanguage:`) backed by ICU `uloc_getCharacterOrientation()` / `uloc_getLineOrientation()` (`ULOC_LAYOUT_RTL` → `NSLocaleLanguageDirectionRightToLeft`).
2. **IANA `tzdata` Staging (`/usr/share/zoneinfo` & `/var/db/timezone/zoneinfo`):**
   - `Frameworks/CoreFoundation/CFTimeZone.c:55,175` expects `/usr/share/zoneinfo` + `zone.tab`; `Frameworks/Foundation/platform_posix/NSTimeZone_posix.m:341-343` notes it is missing from the sysroot; `tools/tests/C230-survey.c:2630` checks `/var/db/timezone/zoneinfo`.
   - **Action:** Stage compiled IANA `tzdata` (**Public Domain**, compiled with `zic -b fat`) into `/var/db/timezone/zoneinfo` (plus `zone.tab`, `zone1970.tab`, `iso3166.tab`) and create a symlink `/usr/share/zoneinfo -> /var/db/timezone/zoneinfo` (matching macOS!) plus `/etc/localtime` default symlink.

### 6.3 BiDi (`ubidi_*`) & RTL UI Readiness (`NSUserInterfaceLayoutDirection`)

- **Text Shaping & BiDi Seam:** `P8-FONT-3` wires HarfBuzz 14.4 + ICU `ubidi_open` / `ubidi_setPara` / `ubidi_getVisualRun` into `CoreText` (`CTLine.m` / `CTTypesetter.m`), replacing `_EdenStringIsRightToLeft` (`CTLine.m:985-1008`). Ensure `NSStringDrawing` and `NSLayoutManager` pass explicit paragraph base writing direction (`NSWritingDirectionNatural` / `LeftToRight` / `RightToLeft`) into `CTTypesetter`.
- **AppKit `NSUserInterfaceLayoutDirection` Hooks (`Frameworks/AppKit/`):**
  - Define `NSUserInterfaceLayoutDirection` (`NSUserInterfaceLayoutDirectionLeftToRight = 0`, `NSUserInterfaceLayoutDirectionRightToLeft = 1`) in `NSUserInterfaceLayout.h`.
  - Implement `NSApplication.userInterfaceLayoutDirection` (derived from `[NSLocale characterDirectionForLanguage:NSLocale.preferredLanguages.firstObject]`, overridable via `-AppleTextDirection YES` / `-NSForceRightToLeftWritingDirection YES` launch args for testing).
  - Implement `NSView.userInterfaceLayoutDirection` (inheriting from superview/window/app unless explicitly set) and `NSStackView` / `NSTextField` / `NSScrollView` RTL alignment flipping (`NSTextAlignmentNatural` → right-aligned in RTL).

---

## 7. Dual-Arch (`arm64` + `amd64`) Verification & Parity Gate Design

All parity probes live under `tools/tests/` and must pass on both `arm64` and `amd64` sysroots with **zero skips** and **byte-for-byte host-vs-guest parity** against macOS:

1. **`tools/tests/i18n_uchr_parity.c` (Host-vs-Guest `UCKeyTranslate` & TIS Probe):**
   - Compiles and runs identically on macOS host and EdenOS (`arm64` + `amd64`).
   - Exercises `TISCopyCurrentKeyboardLayoutInputSource`, `TISCreateInputSourceList`, `TISGetInputSourceProperty(..., kTISPropertyUnicodeKeyLayoutData)`, and `UCKeyTranslate` across:
     * US layout: standard ASCII, Shift, Option symbols (`Option+3`, `Option+e`), dead-key sequences (`Option+e` + `e` → `é`, `Option+e` + `x` → `´x`, `Option+u` + `u` → `ü`, `Option+n` + `n` → `ñ`), `kUCKeyTranslateNoDeadKeysMask`, and `kUCKeyActionUp` no-op invariant.
     * Non-US layouts: German QWERTZ (`kVK_ANSI_Y`/`Z` swap, `ü/ö/ä/ß`, AltGr `@`/`€`), French AZERTY (`A/Q`, `W/Z`, `^` dead key), Japanese JIS (`kVK_JIS_Yen`), Devanagari InScript (`क` + `्` + `ष`), Arabic, Russian.
     * Verifies `TISSelectInputSource` fires `kTISNotifySelectedKeyboardInputSourceChanged` across two separate processes and updates `CGEventKeyboardGetUnicodeString`.
2. **`tools/tests/i18n_imk_roundtrip.m` (Headless `NSTextInputContext` + `IMKServer` Probe):**
   - Spawns a mock `IMKServer` test bundle via `P8-APP-2` XPC, attaches an `NSTextView` (`NSTextInputClient`) in a headless `NSWindow` (at both `1x` and `2x` `backingScaleFactor`), feeds synthetic `NSEvent` keystrokes (`"nihao"` + `"1"`), and asserts:
     * `hasMarkedText == YES` and `markedRange` covers `"nihao"` during composition.
     * `firstRectForCharacterRange:actualRange:` returns accurate screen-space HiDPI coordinates.
     * Candidate commit invokes `insertText:@"你好" replacementRange:...`, clears `hasMarkedText == NO`, and leaves undo stack with a single atomic insertion.
     * Verifies `DefaultKeyBinding.dict` Emacs bindings (`Ctrl+A`, `Ctrl+E`, `Ctrl+K`) and multi-stroke chord (`Ctrl+X Ctrl+S`) invoke exact `doCommandBySelector:` selectors.
     * Verifies CJK/Indic/Hangul engine unit tests (`librime` `"nihao"` → `"你好"`, `mozc` `"konnnitiha"` → `"こんにちは"`, Hangul `ㅎ+ㅏ+ㄴ` → `"한"`).
3. **`tools/tests/i18n_spell_locale_parity.m` (`NSSpellChecker`, `CFStringTokenizer`, `NSLocale`, `NSTimeZone` Probe):**
   - Verifies `NSSpellChecker` sync + async `requestCheckingOfString:...` via `eden-spelld` XPC detects `"helo"` / `"teh"`, returns `"hello"` / `"the"` in `guessesForWordRange:`, supports `learnWord:` / `unlearnWord:`, and returns real dictionary completions (never Cocotron's 9-word stub).
   - Verifies `CFStringTokenizer` word/sentence boundaries for English, Japanese (no spaces), Thai, and `CFStringTokenizerCopyBestStringLanguage` + `NLLanguageRecognizer`.
   - Verifies `NSLocale` `+preferredLanguages`, `+commonISOCurrencyCodes`, localized country/currency display names in `en`, `fr`, `ja`, `hi`, `ar`, and `NSTimeZone` lookups for `America/New_York`, `Asia/Kolkata`, `Asia/Tokyo`, `UTC`.
   - Verifies `NSUserInterfaceLayoutDirectionRightToLeft` when launched with `-AppleTextDirection YES`.
4. **Build-Time License Gate (`tools/check-i18n-licenses.py`):**
   - Scans every vendored IME engine, dictionary (`.dict.yaml`, `.aff`, `.dic`), layout, and emoji data manifest; fails CI if any `GPL*` or `LGPL-3.0*` license is present.

---

## 8. Proposed Work-Package Breakdown (`P8-I18N-1` .. `P8-I18N-5`)

*(For Director review — `Docs/fleet/ROADMAP.md` was NOT modified.)*

| WP | Title & Scope | Dependencies | Owned Paths (File-Disjoint) | Upstream & License | Acceptance Gate |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **`P8-I18N-1`** | **Binary `'uchr'` Compiler, `UCKeyTranslate`, TIS Daemon & 50+ Global Layouts** — Promote in-tree `libxkbcommon 1.6.0` (no duplicate vendoring), build `tools/uchrc` XML→`'uchr'` compiler, implement full `UCKeyTranslate` dead-key state machine, full `Carbon` TIS API + distributed notifications, `CGEventKeyboardGetUnicodeString`, and 50+ CLDR/XKB `.keylayout`/`.uchr` bundles. | `P8-UX-3` (replaces/completes stub seam) | `tools/uchrc/`, `Frameworks/Carbon/`, `Frameworks/CoreServices/CoreServices.c`, `Frameworks/CoreGraphics/CGEvent.m`, `CoreServices/WindowServer/libxkbcommon/`, `System/Library/Keyboard Layouts/` | In-tree `libxkbcommon 1.6.0` (MIT), CLDR keyboards (Unicode-3.0), `xkeyboard-config` (MIT) | `i18n_uchr_parity` passes 100% byte-for-byte vs macOS host on `arm64` + `amd64` (US, DE, FR, JIS, RU, AR, Devanagari, dead keys). |
| **`P8-I18N-2`** | **`NSTextInputClient`, `NSTextInputContext`, Apple Key Bindings & `InputMethodKit.framework`** — Add `NSTextInputClient.h`, rewrite `NSTextInputContext` (removing `NSView.m` stub & 64-entry leak), upgrade `NSTextView` marked text + screen-space `firstRectForCharacterRange:actualRange:`, Apple `StandardKeyBinding.dict` + `DefaultKeyBinding.dict`, and build `InputMethodKit.framework` (`IMKServer`, `IMKInputController`, `IMKCandidates` with Harmony materials) over `P8-APP-2` XPC. | `P8-I18N-1`, `P8-APP-2`, `P8-HARM-1` | `Frameworks/InputMethodKit/`, `Frameworks/AppKit/NSTextInputClient.h`, `Frameworks/AppKit/NSTextInputContext.{h,m}`, `Frameworks/AppKit/NSView.m`, `Frameworks/AppKit/NSResponder.m`, `Frameworks/AppKit/NSKeyboardBinding/`, `Frameworks/AppKit/NSTextView.subproj/` | Clean-room Apple ABI + Harmony design system | `i18n_imk_roundtrip` passes on `arm64` + `amd64`; Chromium/Electron, `winit`, and Harmony `TextEdit` compose & position candidate windows accurately at 1x/2x HiDPI. |
| **`P8-I18N-3`** | **Upstream Permissive IME Suite (CJK + Indic) & Harmony Emoji/Character Viewer** — Ship `EdenPinyin.app` (`librime` + `rime-pinyin-simp` + `OpenCC` + Unihan Zhuyin/Cangjie + `rime-cantonese`), `EdenKana.app` (`mozc` BSD-3), `EdenHangul.app` (clean-room MIT/BSD), `EdenIndic.app` (ICU 78.3 translit), `EdenCharacterPalette.app` (CLDR annotations + `Noto-COLRv1`), plus `SystemUIServer` Input Source menu bar extra & `SystemSettings` Keyboard/Input Sources pane. | `P8-I18N-2`, `P8-FONT-2`, `P8-FONT-3`, `P8-FONT-4`, `P8-HARM-4` | `contrib/librime/`, `contrib/mozc/`, `contrib/opencc/`, `System/Library/Input Methods/`, `CoreServices/SystemUIServer/` (input source extra), `CoreServices/SystemSettings/` (Keyboard/Input Sources pane) | `librime` (BSD-3), `rime-pinyin-simp` (Apache-2.0), `OpenCC` (Apache-2.0), `rime-cantonese` (CC-BY-4.0), `mozc` (BSD-3), `CLDR`/`Unihan` (Unicode-3.0), `Noto-COLRv1` (OFL-1.1) | Live QEMU visual critique (2x screenshots) of candidate popup, Emoji Picker, and menu bar switcher in Light & Dark modes; `check-i18n-licenses.py` passes with 0 GPL/LGPL-3. |
| **`P8-I18N-4`** | **Spellchecking (`NSSpellChecker` + `eden-spelld` + `Hunspell`) & `NaturalLanguage.framework`** — Vendor `Hunspell` (MPL-1.1) + SPDX-allowlisted SCOWL/MPL dictionaries, build `eden-spelld` XPC daemon, fix `NSSpellChecker.m` & `NSOrthography.m`, complete `A8CFStringTokenizer.c` language detection, and add `NSLinguisticTagger` + `NaturalLanguage.framework` (`NLTokenizer`, `NLLanguageRecognizer`, `NLTagger`) over in-tree ICU 78.3. | `P8-APP-2` | `contrib/hunspell/`, `CoreServices/eden-spelld/`, `Frameworks/AppKit/NSSpellChecker.{h,m}`, `Frameworks/Foundation/NSOrthography.m`, `Frameworks/Foundation/NSLinguisticTagger.{h,m}`, `Frameworks/CoreFoundation/A8CFStringTokenizer.c`, `Frameworks/NaturalLanguage/`, `System/Library/Spelling/` | `Hunspell` (MPL-1.1), `SCOWL` (MIT/BSD), SPDX-verified MPL dictionaries, in-tree `ICU 78.3` (Unicode-3.0) | `i18n_spell_locale_parity` spellcheck & tokenizer suites pass on `arm64` + `amd64`; `check-i18n-licenses.py` blocks all GPL-only dicts (`igerman98`, etc.). |
| **`P8-I18N-5`** | **Locale Completeness, IANA `tzdata` Packaging & RTL UI Readiness** — Fix `NSLocale.m` (`preferredLanguages`, `commonISOCurrencyCodes`, ICU localized country/currency display names, character/line direction), stage IANA `tzdata` into `/var/db/timezone/zoneinfo` + `/usr/share/zoneinfo` symlink, verify `icudt78l.dat` in both arch images, and wire `NSUserInterfaceLayoutDirection` across AppKit (`NSApplication`, `NSView`, `NSStackView`, `NSTextField`). | `P8-FONT-3` (for CoreText `ubidi_*` seam) | `Frameworks/Foundation/NSLocale.m`, `Frameworks/AppKit/NSUserInterfaceLayout.{h,m}`, `Frameworks/AppKit/NSApplication.m`, `tools/` (tzdata/icudata image staging), `BSD/` (zoneinfo packaging) | In-tree `ICU 78.3` (Unicode-3.0), IANA `tzdata` (Public Domain) | `i18n_spell_locale_parity` locale/timezone/RTL assertions pass on `arm64` + `amd64`; zero `SKIP no /var/db/timezone/zoneinfo` in `C230-survey`. |
