# Behistun 1.1.0 probe: EdenOS arm64 compatibility gaps

Probe date: 2026-12-28. This document records gaps found by using an unmodified Behistun 1.1.0 as a probe against an EdenOS arm64 VM. It is documentation only; no fix or probe stub is part of this change.

## Probe setup

| Item | Value |
|---|---|
| Behistun | `1.1.0`, tag `d57a312bc16e305828ca798f72139efd3d24065b`, cloned unmodified outside the EdenOS tree |
| EdenOS | `origin/main` at `03b7501f71` (`[SKYLIGHT][APPKIT][SETTINGS] Fix desktop lag, resize stretch, zoom gap and Settings crashes (#169)`), in an isolated worktree |
| VM | arm64 HVF QEMU, 1280x800 at 1x, headless, autologin, EdenOS sysroot built from the worktree |
| Static audit | `otool -L`, `dyld_info -imports`, `nm -gU --defined-only`, and framework re-export walking against `build/sysroot-arm64` |
| Runtime evidence | QEMU serial logs, VM screenshots, `~/Library/Logs/DiagnosticReports/*.ips`, and small native/static probes |

**Blocker affecting coverage:** no Mac OS X 10.6 Snow Leopard or 10.4 Tiger/Classic guest root is available in this environment. Behistun's `ppcx` needs those Apple libraries to load real PowerPC executables, so guest-side tests, the goldengate probes, launch-agent daemons, and end-to-end audio/pasteboard/printing/OpenGL workflows could not be run. They are listed under **Could not test** rather than being called passes or failures.

## 1. Static missing symbols first (no VM)

The audit checked every arm64 Behistun binary against the EdenOS arm64 sysroot. Counts below are strong imports; weak missing imports are called out separately. The exact missing-symbol lists are in the appendix.

| Binary / component | Imports | Missing dylibs | Missing strong symbols | Weak missing dylibs | Missing dylib names |
|---|---:|---:|---:|---:|---|
| Behistun Launcher (includes Setup) | 215 | 0 | 1 | 0 | - |
| ppcx translator | 1320 | 1 | 107 | 0 | `/usr/lib/libffi.dylib` |
| rlaunch | 95 | 0 | 12 | 0 | - |
| behistun-kc | 23 | 0 | 0 | 0 | - |
| libppcexec.dylib | 27 | 0 | 0 | 0 | - |
| hfs2hfsplus | 43 | 0 | 0 | 0 | - |
| gl/arm64/libEGL.dylib | 84 | 1 | 0 | 0 | `/System/Library/Frameworks/Metal.framework/Versions/A/Metal` |
| gl/arm64/libGLESv2.dylib | 254 | 1 | 0 | 1 | `/System/Library/Frameworks/Metal.framework/Versions/A/Metal` |
| gl/arm64/libgl4es.dylib | 56 | 0 | 0 | 0 | - |
| Classic app | 204 | 0 | 20 | 0 | - |
| Behistun Media | 130 | 2 | 11 | 0 | `/System/Library/Frameworks/Photos.framework/Versions/A/Photos`, `/System/Library/Frameworks/iTunesLibrary.framework/Versions/A/iTunesLibrary` |
| Behistun Panel | 154 | 1 | 5 | 0 | `/System/Library/Frameworks/WebKit.framework/Versions/A/WebKit` |
| behistun-saveragent | 75 | 0 | 0 | 0 | - |
| Preference Pane Host | 0 | 0 | 0 | 0 | - (not an arm64 binary; no arm64 imports audited) |
| Saver Host | 0 | 0 | 0 | 0 | - (not an arm64 binary; no arm64 imports audited) |
| versioncue/controller | 0 | 0 | 0 | 0 | - (not an arm64 binary; no arm64 imports audited) |
| libvcjvm.dylib | 0 | 0 | 0 | 0 | - (not an arm64 binary; no arm64 imports audited) |
| libjavashim.dylib | 0 | 0 | 0 | 0 | - (not an arm64 binary; no arm64 imports audited) |

Notable non-missing results: `behistun-kc`, `libppcexec.dylib`, `hfs2hfsplus`, `libgl4es.dylib`, and `behistun-saveragent` had zero missing arm64 symbols in this audit. `Preference Pane Host`, `Saver Host`, `versioncue/controller`, `libvcjvm.dylib`, and `libjavashim.dylib` are PPC or x86_64 and have no arm64 slice, so they were not in the arm64 symbol audit.

## 2. Probe rounds: temporary stubs added versus real missing pieces

Every temporary probe change was marked `EDEN_TEMP_STUB`, logged to stderr, and was reverted before this document was committed. No Behistun file was modified or committed. The table separates real gaps from probe-only artifacts. Counts are methods for AppKit rounds and symbols for ppcx rounds.

| Round | Area | Stubs added | Really missing | Probe artifacts / notes |
|---|---|---:|---:|---|
| 0 | Foundation link/reexport | 0 methods (rebuilt Foundation once after CoreAutoLayout existed) | 1 real build-order gap (`NSLayoutConstraint` via Foundation) | Clean build lacked the re-export; rebuilding with CoreAutoLayout present added it. See BUILD-1. |
| 1 | AppKit `NSTextField` / `NSSearchField` | 14 methods | 14 | Launcher crashed on `setPlaceholderString:` then `setSendsSearchStringImmediately:`; 12 other NSSearchField forwarders were added for the same control-level gap, only one was hit in this run. |
| 2 | AppKit Launcher/Setup widgets | 19 methods | 19 | 20 were attempted; `-[NSTextView setAutomaticSpellingCorrectionEnabled:]` already existed and was removed before build (1 candidate not missing). |
| 3 | AppKit Launcher/Setup window and icon APIs | 6 methods | 6 | `NSWorkspace iconForFile:` and `NSWindow setSubtitle:` were runtime crashes; `iconForFiles:` and related methods are the same family. |
| 4 | AppKit `NSColor` | 1 method | 1 | `-[NSColor CGColor]` was a runtime crash while Setup updated its sidebar. |
| L0 | `libffi` (ppcx load dependency) | 9 symbols in a probe dylib | 9 | `/usr/lib/libffi.dylib` was absent. The probe type objects are zero placeholders, so this only unblocked load and never implemented libffi calls. |
| P1 | ppcx load symbols: OpenDirectory + CoreMIDI | 20 symbols | 20 | OpenDirectory 11 + first 9 CoreMIDI load-time symbols. |
| P2 | ppcx load symbols: CoreServices | 23 symbols | 23 | Spotlight/LaunchServices/Resource Manager symbols. |
| P3 | ppcx load symbols: Carbon, CoreGraphics, OpenGL, SystemConfiguration, AudioToolbox | 17 symbols | 17 | 3 + 6 + 4 + 2 + 2. |
| P4 | ppcx lazy symbols | 0 | 38 still missing after P3 | Static audit reports 12 CoreMIDI and 26 ApplicationServices symbols still absent; ppcx started without them in these runs (likely lazy binding), so they were not stubbed. |

Totals: **40 AppKit methods** were added as temporary stubs; **40 are real missing methods** (1 candidate was a duplicate/false positive, not counted). For `ppcx`, **60 framework symbols plus 9 libffi symbols** were temporarily supplied; all 69 are real static gaps. **38 ppcx symbols remain unstubbed and unverified at runtime.**

### What did run cleanly after the load stubs

These are recorded so the document does not imply that everything failed.

- `ppcx` executes its normal CLI on EdenOS: no arguments prints `usage: ppcx [--root DIR] [-t] PROGRAM [ARG...]` and exits 64; a missing file reports `ppcx: /tmp/nonexistent: cannot open` and exits 66.
- A hand-built static PowerPC Mach-O probe (no Snow Leopard root needed) loaded at fixed low address `0x10000`, wrote `HELLO_FROM_STATIC_PPC` via PowerPC `sc` write, exited 0, and traced as `[load] ... __TEXT 00010000-00011000` / `[sys] 4(...)` / `[sys] 1(...)` / `[exit] 0`.
- `PPCX_JITSTATS=1` reported `[jit] 2 blocks, 7 instructions native, 2 by the interpreter, 2 lookups missed...`; `PPCX_JIT=0` (interpreter) and `PPCX_JITMB=4` also ran the probe successfully.
- Mach trap probe `sc` with `r0 = -28` reached `[mach] trap -28(...)` and printed `MACH_TRAP_TASK_SELF_OK`.
- A static PPC probe reading address 0 produced `ppcx: guest SIGBUS at 00000000 (page zero)` and `[kernel] ERROR: pid ... killed by signal 10 (SIGBUS)`, showing the guest-fault reporting path is alive.
- On EdenOS, `dlopen` loaded `libGLESv2.dylib`, `libgl4es.dylib`, and `OpenGL.framework`; `libEGL.dylib` failed with its Metal dependency (BUILD-3).
- LaunchAgent plists placed in `/Library/LaunchAgents` were accepted by launchd: `launchctl asuser 501 launchctl load ...` returned 0 and `launchctl list` showed `com.behistun.ppc.pboard`, `com.behistun.ppc.coreservicesd`, and `com.behistun.ppc.fontd`. The jobs did not stay running because of ENV-1 and the absent guest binaries.

## 3. Gap table

Columns: **ID**, **Area**, **What Behistun calls**, **What macOS does**, **What EdenOS does**, **Evidence**, **Cause (file:line if known)**, **Severity**, **Blocks**. Guesses are marked `[guess]`.

### Build, link and missing frameworks

| ID | Area | What Behistun calls | What macOS does | What EdenOS does | Evidence | Cause | Severity | Blocks |
|---|---|---|---|---|---|---|---|---|
| BUILD-1 | Foundation / CoreAutoLayout re-export | Launcher imports `_OBJC_CLASS_$_NSLayoutConstraint` from `Foundation` | Foundation re-exports `CoreAutoLayout` (and `NSLayoutConstraint`), so dyld binds the class through Foundation | Clean-build Foundation has no `LC_REEXPORT_DYLIB` for CoreAutoLayout; dyld fails before `main`. Rebuilding Foundation when `CoreAutoLayout.framework` already exists adds the re-export and the same Launcher advances | `probe_env.log`: `dyld: Symbol not found: _OBJC_CLASS_$_NSLayoutConstraint ... Expected in: .../Foundation`; `otool -l` before and after manual Foundation rebuild | `Frameworks/Foundation/Makefile:430-432` only re-exports CoreAutoLayout if its binary already exists; `cmake/targets/40-frameworks.cmake:94` builds Foundation before `:149` CoreAutoLayout | Blocker | Launcher/Setup startup; any app importing NSLayoutConstraint through Foundation |
| BUILD-2 | libffi | `ppcx` links `/usr/lib/libffi.dylib` for its GL/FFI bridge | macOS/Behistun's build environment provides libffi; Behistun ships/runs against it | `/usr/lib/libffi.dylib` is absent and the sysroot exports none of the 9 imported ffi symbols | Static audit: missing dylib plus 9 symbols; after a probe libffi.dylib was staged, `ppcx` advanced to the next dyld error | Not built/staged in EdenOS (`find sysroot-arm64 -name '*ffi*'` finds only headers) | Blocker | `ppcx` load; Behistun OpenGL path that uses libffi |
| BUILD-3 | Metal framework | `libEGL.dylib` (and weakly `libGLESv2.dylib`) load `/System/Library/Frameworks/Metal.framework`; `ppcx` Metal backend dlopens these from `/Library/Behistun/gl/arm64` | Metal.framework exists; ANGLE/gl4es can render through Metal | `Metal.framework` is absent; `dlopen(libEGL)` fails: `Library not loaded: .../Metal.framework/Versions/A/Metal (no such file)`. `libGLESv2` loads only because its Metal link is weak. `OpenGL.framework` itself loads | `probe_system.log` / `probe_dlopen`: exact dlopen errors for libEGL and Metal; static audit of libEGL/libGLESv2 | Metal is only appended to the default framework set when out-of-tree `libeden_vkmetal.dylib` exists (`cmake/targets/40-frameworks.cmake:186-194`); no Metal framework is staged | Major | `ppcx` Metal/ANGLE rendering path; any Behistun component requiring Metal; VM fallback when host OpenGL is unaccelerated |
| BUILD-4 | WebKit framework | Behistun Panel imports `WKWebView`, `WKWebViewConfiguration`, `WKUserScript`, `WKUserContentController` from `/System/Library/Frameworks/WebKit.framework` | WebKit.framework is present | WebKit.framework is absent; Panel cannot load those classes | Static audit `Panel`: missing WebKit.framework, 4 WK* classes plus `_kCATransitionFade`; `probe_system.log` dlopen reports no such file | CMake skips WebKit unless WPE WebKit libs are staged (`cmake/targets/40-frameworks.cmake:196-200`) | Major | Behistun Panel |
| BUILD-5 | Photos framework | Behistun Media imports `PHAsset`, `PHAssetCollection`, `PHCollection`, `PHCollectionList`, `PHFetchOptions`, `PHImageManager`, `PHImageRequestOptions`, `PHPhotoLibrary`, `PHVideoRequestOptions` | Photos.framework provides these classes | Photos.framework is absent | Static audit `Media`: missing Photos.framework and 9 PH* classes; `probe_system.log` dlopen no such file | No Photos framework target/staged framework in EdenOS sysroot | Major | Behistun Media (Photos browser) |
| BUILD-6 | iTunesLibrary framework | Behistun Media imports `ITLibrary` from `/System/Library/Frameworks/iTunesLibrary.framework` | iTunesLibrary.framework provides `ITLibrary` | iTunesLibrary.framework is absent | Static audit `Media`: missing iTunesLibrary.framework and `_OBJC_CLASS_$_ITLibrary`; `probe_system.log` dlopen no such file | No iTunesLibrary framework target/staged framework in EdenOS sysroot | Major | Behistun Media (Music browser) |

### ppcx translator (symbols, load, and runtime probes)

| ID | Area | What Behistun calls | What macOS does | What EdenOS does | Evidence | Cause | Severity | Blocks |
|---|---|---|---|---|---|---|---|---|
| PPX-1 | OpenDirectory symbols | `ppcx` imports `kODSessionDefault` plus 10 `ODNode*`/`ODQuery*`/`ODRecord*` functions | OpenDirectory.framework exports them | EdenOS's OpenDirectory.framework lacks all 11; first dyld failure is `_kODSessionDefault` | `probe_ppcx.log` before stubbing: `Symbol not found: _kODSessionDefault ... Expected in: .../OpenDirectory`; static audit 11 symbols | Symbols are absent from `Frameworks/OpenDirectory/EdenOpenDirectory.m` / built framework (no exact line; not exported) | Blocker before probe stub | `ppcx` startup |
| PPX-2 | CoreMIDI load-time symbols | `ppcx` imports 9 MIDI device/endpoint/entity getters | CoreMIDI.framework exports them | First 9 CoreMIDI symbols absent; supplied temporarily in probe P1 | Static audit and `probe_ppcx.log` progression; after P1 next failure moved to CoreServices | Not exported by `Frameworks/CoreMIDI/CoreMIDI.c` | Blocker before probe stub | `ppcx` startup; MIDI bridge |
| PPX-3 | CoreMIDI lazy symbols | `ppcx` imports remaining 12 `MIDIEntityGetSource`, external-device, object-property, `MIDISendSysex`, and `MIDIThruConnection*` functions | CoreMIDI exposes these for MIDI apps | Still absent after probe P3; `ppcx` starts without resolving them in our runs `[guess: lazy binding]` | Static audit lists 12; P4 left them unstubbed, no runtime call reached | Not exported by `Frameworks/CoreMIDI/CoreMIDI.c` | Major | Behistun CoreMIDI bridge when a guest app uses those calls |
| PPX-4 | CoreServices Spotlight/LaunchServices/Resource symbols | `ppcx` imports 15 functions (`LS*`, `MDItem*`, `MDQuery*`, `NewHandle`) and 8 `kMDItem*` constants | CoreServices exports Spotlight metadata/query, LaunchServices, and classic Handle APIs | All 23 absent in EdenOS CoreServices; `ppcx` dyld stopped on `_kMDItemContentModificationDate` before stubbing | `probe_ppcx.log` after P1: `Symbol not found: _kMDItemContentModificationDate ... Expected in: .../CoreServices`; static audit 23 | Not exported by `Frameworks/CoreServices/CoreServices.c` / umbrella binary | Blocker before probe stub | `ppcx` startup; Spotlight/LaunchServices bridge paths |
| PPX-5 | Carbon symbols | `ppcx` imports `_kTISTypeKeyboardInputMethodModeEnabled`, `_kTISTypeKeyboardInputMethodWithoutModes`, `_AHRegisterHelpBookWithURL` | Carbon/HIToolbox exports these | All 3 absent; first load failure after CoreServices stubs was `_kTISTypeKeyboardInputMethodModeEnabled` | `probe_ppcx.log` after P2; static audit 3 | Not exported by `Frameworks/Carbon/Carbon.c` | Blocker before probe stub | `ppcx` startup; keyboard/help paths |
| PPX-6 | CoreGraphics symbols | `ppcx` imports `CGCursorIsVisible`, `CGDisplayBitsPerPixel`, `CGDisplayIsCaptured`, `CGEventPostToPid`, `CGEventTapCreateForPid`, `CGPreflightPostEventAccess` | CoreGraphics exports display/cursor/event security APIs | All 6 absent; supplied in probe P3 | Static audit 6; `probe_ppcx.log` progresses from load failure to working CLI only after P3 | Not exported by EdenOS CoreGraphics | Blocker before probe stub | `ppcx` startup; event posting/access checks; display queries |
| PPX-7 | OpenGL CGL symbols | `ppcx` imports `CGLDescribeRenderer`, `CGLDestroyRendererInfo`, `CGLQueryRendererInfo`, `CGLUpdateContext` | OpenGL/CGL exports renderer info and context update | All 4 absent in EdenOS OpenGL.framework; supplied in probe P3 | Static audit 4; `probe_ppcx.log` success after P3 | Not implemented/exported by `Frameworks/OpenGL/OpenGL.c` / `gl_dispatch.c` | Blocker before probe stub | `ppcx` startup; CGL renderer probing/context updates |
| PPX-8 | SystemConfiguration symbols | `ppcx` imports `SCDynamicStoreCopyDHCPInfo`, `SCDynamicStoreCopyLocation` | SystemConfiguration exports these | Both absent; supplied in probe P3 | Static audit 2; `probe_ppcx.log` success after P3 | Not exported by `Frameworks/SystemConfiguration` | Blocker before probe stub | `ppcx` startup; network/location bridge |
| PPX-9 | AudioToolbox symbols | `ppcx` imports `AudioServicesGetProperty`, `AudioServicesSetProperty` | AudioToolbox exports AudioServices property getters/setters | Both absent; supplied in probe P3 | Static audit 2; `probe_ppcx.log` success after P3 | Not exported by `Frameworks/AudioToolbox` | Blocker before probe stub | `ppcx` startup; AudioServices user-alert/sound property paths |
| PPX-10 | ApplicationServices lazy speech/Process symbols | `ppcx` imports 26 symbols: 23 SpeechSynthesis/`CopyPhonemes*`/`SpeakCFString`/`TextToPhonemes` and `GetFrontProcess`/`SameProcess`/`GetProcessPID` | ApplicationServices/SpeechSynthesis/Process Manager provide them | All 26 are absent from EdenOS ApplicationServices; `ppcx` starts without resolving them in our runs `[guess: lazy binding]` | Static audit lists 26; no runtime call reached because guest speech/process app not run | Not exported by `Frameworks/ApplicationServices/ApplicationServices.c` / SpeechSynthesis | Major | Behistun speech bridge and Process Manager bridge when called |

### Behistun Launcher and Setup (AppKit/Foundation behavior)

| ID | Area | What Behistun calls | What macOS does | What EdenOS does | Evidence | Cause | Severity | Blocks |
|---|---|---|---|---|---|---|---|---|
| L-1 | NSTextField placeholder | Launcher: `s.searchField.placeholderString = @"Filter"` (`main.m:1092`) | NSTextField/NSSearchField expose `placeholderString`/`setPlaceholderString:` and forward to the field cell | `NSTextField` has no placeholder accessors; first exception is `-[NSSearchField setPlaceholderString:]` unrecognized | `probe_launcher.log` first crash: `NSInvalidArgumentException: -[NSSearchField setPlaceholderString:]`; probe round 1 log `-[NSTextField setPlaceholderString:Filter]` | Header/implementation absent in `Frameworks/AppKit/NSTextField.h:13-40` and `NSTextField.m:34`; cell side exists at `NSTextFieldCell.m:189,223` | Blocker before stub | Launcher/Setup startup |
| L-2 | NSSearchField control forwarding | Launcher: `s.searchField.sendsSearchStringImmediately = YES` (`main.m:1094`); Settings uses search fields | NSSearchField exposes sends/recents/menu/button cell properties and forwards them to NSSearchFieldCell | Control-level forwarders are absent; first runtime crash after L-1 is `-[NSSearchField setSendsSearchStringImmediately:]`; 11 related forwarders also absent | `probe_launcher.log`: unrecognized selector `setSendsSearchStringImmediately:`; probe round 1 added 12 methods and log shows `setSendsSearchStringImmediately:1` | `Frameworks/AppKit/NSSearchField.m:17-32` has only recent-search forwarding; cell methods exist at `NSSearchFieldCell.m:68-127` | Blocker before stub | Launcher/Setup startup; search field behavior |
| L-3 | NSTextField wrapping factory | Launcher/Setup create many labels with `[NSTextField wrappingLabelWithString:]` (`main.m:932,981`; `setup.m:255,384`) | AppKit returns a wrapping, non-editable label with intrinsic height | Class method missing; exception `+[NSTextField wrappingLabelWithString:]: unrecognized selector` | `probe_launcher.log` crash after L-2; round 2 log shows 90 calls; without stub Setup text content is blank | `Frameworks/AppKit/NSTextField.h:38-39` lists only `labelWithString:`/`textFieldWithString:`; no wrapping factory in `NSTextField.m` | Blocker before stub | Launcher/Setup UI text and layout |
| L-4 | NSImageView factory and modern configuration | Launcher/Setup use `[NSImageView imageViewWithImage:]`, `imageView.symbolConfiguration = ...`, `imageView.contentTintColor = ...` (`main.m:696,975`; `setup.m:411,481,495`) | NSImageView provides factory, symbol configuration, and content tint; macOS renders template/symbol images | Factory and both property pairs absent; probe round 2 added 5 methods; first factory call returns nil/x0 in log | `probe_launcher.log`/`probe_setup3.log` show `+[NSImageView imageViewWithImage:]`, `setSymbolConfiguration:`, `setContentTintColor:` stub calls | `Frameworks/AppKit/NSImageView.h:13-40` and `NSImageView.m:15` lack these APIs | Major | Launcher/Setup icons, status badges, Setup cards |
| L-5 | NSButton checkbox factory | Setup uses `[NSButton checkboxWithTitle:target:action:]` (`setup.m:864,916`) | AppKit creates a checkbox button with title/target/action | Class method absent; probe round 2 added stub but it was not reached in the Snow Leopard/Classic chooser path | Static audit / Behistun source; no runtime invocation in our path | `Frameworks/AppKit/NSButton.h:18-19` has only title/image factories | Major | Setup PowerPC Java / iDVD extra pages |
| L-6 | NSControl `sizeThatFits:` | Setup `header:` calls `[b sizeThatFits:NSMakeSize(548, 400)]` (`setup.m:471` and others) | NSControl returns a fitted size for the proposed size | Method absent from EdenOS NSControl; probe round 2 added stub returning `(0,0)`; it was not invoked because preceding nil label stub short-circuited `[nil sizeThatFits:]` | Static host-vs-Eden header/API gap; not observed in log because label stub returned nil | `Frameworks/AppKit/NSControl.h:20-110` has `sizeToFit` but no `sizeThatFits:` | Major | Setup dynamic text height/layout |
| L-7 | NSTableView drop target API | Launcher drag validation calls `[tv setDropRow:-1 dropOperation:NSTableViewDropOn]` (`main.m:1433`) | NSTableView stores drop row/operation | Method absent; probe round 2 added stub; not reached without a drag | Static audit / Behistun source; no runtime invocation | `Frameworks/AppKit/NSTableView.h` lacks `setDropRow:dropOperation:` | Minor | Launcher drag-and-drop acceptance |
| L-8 | NSTextView scrollable factory | Launcher install log window calls `[NSTextView scrollableTextView]` (`main.m:715`) | AppKit returns a scrollable text view inside a scroll view | Class method absent; probe round 2 added stub returning nil; not reached in this path | Static audit / Behistun source; no runtime invocation | `Frameworks/AppKit/NSTextView.subproj/NSTextView.h` lacks `scrollableTextView` | Minor | Launcher installation log viewer |
| L-9 | NSTextView automatic substitution setters | Behistun code calls `setAutomaticDashSubstitutionEnabled:`, `setAutomaticQuoteSubstitutionEnabled:`, `setAutomaticTextReplacementEnabled:` (e.g. settings/text views) | NSTextView exposes substitution toggles | These three are absent; `setAutomaticSpellingCorrectionEnabled:` already exists at `NSTextView.m:3193` and was a false-positive candidate | Probe round 2 log; only the spelling-correction candidate was a duplicate | Missing methods in `Frameworks/AppKit/NSTextView.subproj/NSTextView.m` (existing spelling check at ~3193) | Minor | Text editing behavior in Launcher/Setup text views |
| L-10 | NSResponder accessibility properties | Setup radio cards set `accessibilityRole`, `accessibilityLabel`, `accessibilityValue` (`setup.m:599`) | NSResponder/NSView supports NSAccessibility label/role/value properties | NSResponder lacks all getter/setter pairs; round 2 added 6 stubs; setters were invoked 9 times each in Setup logs | `probe_setup3.log`: `-[NSResponder setAccessibilityRole:AXRadioButton]`, `setAccessibilityLabel:...`, `setAccessibilityValue:...` | Not declared/implemented on `NSResponder` (`Frameworks/AppKit/NSResponder.m:20`); `NSAccessibility.m` implements other element APIs | Minor | Accessibility semantics; potential future AppKit clients using responder properties |
| L-11 | NSWorkspace file icons | Launcher enumerating applications calls `[[NSWorkspace sharedWorkspace] iconForFile:path]` (`main.m:403,696`; `launcher.saves` uses `iconForFile:wrapperFor`) | `iconForFile:` returns an NSImage for the file/bundle (or generic icon) | `iconForFile:`/`iconForFiles:` call `NSInvalidAbstractInvocation`; first crash after widget stubs is `-iconForFile: only defined for abstract class` | `probe_launcher.log` after round 2: exception at `NSWorkspace.m:131`; after round 3 stubs log shows `iconForFile:/Applications/Alacritty.app` etc | `Frameworks/AppKit/NSWorkspace.m:131-139` leaves file icon APIs abstract; generic `iconForFileType:` is implemented at `:265` | Blocker before stub | Launcher app list icons, empty-state icons, wrapper icons |
| L-12 | NSWindow subtitle | Launcher/Setup set `w.subtitle` / `self.win.subtitle` (`main.m:693,1175`) | NSWindow exposes `subtitle` and `setSubtitle:` (macOS 11+) in the titlebar | Both methods absent; exception `-[NSWindow setSubtitle:]: unrecognized selector` | `probe_launcher.log` crash after L-11; round 3 log `-[NSWindow setSubtitle:0 items]` | `Frameworks/AppKit/NSWindow.h:174-414` declares title methods but no subtitle; `NSWindow.m` lacks implementation | Blocker before stub | Launcher main window/status and Setup install window |
| L-13 | NSButton destructive action | Launcher alert button calls `a.buttons.firstObject.hasDestructiveAction = YES` (`main.m:1723`) | NSButton exposes `hasDestructiveAction`/`setHasDestructiveAction:` (macOS 11+) | Property pair absent; probe round 3 added stubs but alert path was not reached in our run | Static audit / Behistun source; no runtime invocation | `Frameworks/AppKit/NSButton.h:12-19` lacks property | Minor | Destructive-action styling/semantics in confirmation alerts |
| L-14 | NSColor CGColor | Setup sidebar layer background reads `[NSColor ...].CGColor` (`setup.m:460`) | NSColor exposes `CGColor` property returning a CGColorRef | Getter absent; Setup crashes after clicking Continue with `-[NSColor_CGColor CGColor]: unrecognized selector`; round 4 stub returns NULL and Setup advances to Welcome and Snow Leopard pages | `probe_setup2.log` exception; `probe_setup3.log` shows `-[NSColor CGColor]` calls and screenshot `setup3.png`; `probe_setup_agents.log` reaches Snow Leopard page | `Frameworks/AppKit/NSColor.subproj/NSColor.h:151` has `colorWithCGColor:` but no `CGColor`; `NSColor_CGColor.h:12` has `_colorRef` but no public getter | Blocker before stub | Setup sidebar/appearance layers; any app reading NSColor.CGColor |

### Environment, tools, launch agents, printing and pasteboard

| ID | Area | What Behistun calls | What macOS does | What EdenOS does | Evidence | Cause | Severity | Blocks |
|---|---|---|---|---|---|---|---|---|
| ENV-1 | `/bin/bash` | Behistun `scripts/behistun` starts with `#!/bin/bash`; launch agents execute `/Library/Behistun/behistun ...`; `install.sh` also uses bash | `/bin/bash` exists; scripts/agents execute directly | `/bin/bash` is absent (`EdenOS` has `/bin/sh` and `/bin/zsh`); direct exec reports `/bin/sh: /Library/Behistun/behistun: command not found`, exit 127; launchd registers the agent label (`launchctl list`) but no process remains | `probe_agents2.log`: `ls /bin/bash` -> no such file; `/Library/Behistun/behistun` -> exit 127; agent load `launchctl list` shows PID 142 then `no_process`; `probe_setup_agents.log` loads pboard/coreservicesd/fontd but no running process | No `/bin/bash` target in EdenOS sysroot; Behistun uses `scripts/behistun:1` shebang | Blocker | All Behistun launch agents (pboard, coreservicesd, fontd, distnoted, etc.), direct launcher/helper scripts, Setup/install shell entry |
| ENV-2 | `/usr/bin/open` | Behistun launcher/script uses `/usr/bin/open` to open apps/Classic subsystem (`scripts/behistun` `BEHISTUN_LAUNCHER` path; `setup.m` link/browser actions via NSWorkspace) | macOS ships `/usr/bin/open` | `/usr/bin/open` absent | `probe_system.log` file probe: `ls: /usr/bin/open: No such file or directory` | Not present in sysroot / no target | Major | Opening Classic subsystem, generated launcher apps, external URLs/documents via shell |
| ENV-3 | `/usr/bin/osascript` | Behistun `oah_alert` tries to display alerts via `/usr/bin/osascript`; setup/launcher may use it for fallback alerts | macOS ships `/usr/bin/osascript` (AppleScript/UI scripting) | `/usr/bin/osascript` absent | `probe_system.log` file probe; `scripts/behistun` oah_alert guard checks `/usr/bin/osascript` | Not present in sysroot / no target | Minor | Fallback alerts when no terminal is attached |
| ENV-4 | `/usr/libexec/PlistBuddy` | Behistun `scripts/behistun` and mkwrapper/setup read `Info.plist` keys (`CFBundleExecutable`, `BehistunGuestApp`, etc.) with PlistBuddy | macOS ships `/usr/libexec/PlistBuddy` | `/usr/libexec/PlistBuddy` absent | `probe_system.log` file probe; `scripts/behistun` calls it in app/launcher resolution | Not present in sysroot / no target | Major | Launcher wrapper/patched-app bundle lookup, Setup metadata, `scripts/behistun` bundle parsing |
| ENV-5 | `/usr/bin/defaults` | Behistun `scripts/behistun` reads `defaults read com.behistun Retina`; Test/launcher preferences use UserDefaults | macOS ships `/usr/bin/defaults` | `/usr/bin/defaults` absent | `probe_system.log` file probe | Not present in sysroot / no target | Minor | Retina preference lookup from shell; command-line preferences operations |
| ENV-6 | `/usr/bin/plutil` | Behistun `scripts/behistun` converts/validates Info.plist with `/usr/bin/plutil -convert xml1` before setting `CFProcessPath` | macOS ships `/usr/bin/plutil` | `/usr/bin/plutil` absent | `probe_system.log` file probe | Not present in sysroot / no target | Major | Correct `CFProcessPath` set/validation for bundles; plist tooling in launcher scripts |
| ENV-7 | `/usr/bin/hdiutil` | Behistun Setup lists/attaches/detaches disc images with `/usr/bin/hdiutil` (`setup.m:104,113,120,169`) and Launcher Mount Disc Image / `wsmount` path | macOS ships `hdiutil` | `/usr/bin/hdiutil` absent | `probe_system.log` file probe | Not present in sysroot / no target | Blocker | Setup Snow Leopard disc image import and Launcher Mount Disc Image |
| ENV-8 | Printing/CUPS daemon and tools | `ppcx` main sets `CUPS_SERVER` only if `/private/var/run/cupsd` exists (`translator/src/main.c:108`); Behistun printing uses CUPS/PM/PrintCore from host | macOS runs cupsd with a socket and ships `/usr/bin/lp`, `/usr/bin/lpstat`, `/usr/bin/lpr`, `/usr/sbin/cupsd`, `/usr/sbin/lpc` | `/private/var/run/cupsd` and all cupsd/lp/lpstat/lpr/lpc binaries are absent; EdenOS stages only `libcups.2.dylib` (see `cmake/targets/50-userland-and-probes.cmake:781`) | `probe_system.log` file probe: every path `No such file or directory` | No CUPS daemon/tools built or launched in EdenOS sysroot; `ppcx` socket detection in Behistun `main.c:108` finds nothing | Major | Behistun printing bridge, PMServerCreatePrinterList/printer enumeration, Save as PDF/Print workflows |
| ENV-9 | launchd overrides warning | `launchctl asuser 501 launchctl load /Library/LaunchAgents/com.behistun.ppc.pboard.plist` | macOS launchd stores overrides cleanly | Command returns 0 and registers job, but prints `[launchd] ERROR: /private/var/db/launchd.db/com.apple.launchd.peruser.501/overrides.plist: Cannot parse a NULL or zero-length data` | `probe_agents2.log` / `probe_setup_agents.log` repeated on each load | `[guess]` launchd creates/reads a zero-length overrides plist in the fresh VM; not yet traced in EdenOS launchd source | Minor | Cosmetic launchctl/launchd error noise; not proven to block job registration |
| LA-1 | Behistun launch agents | Behistun installs plists for `com.behistun.ppc.pboard`, `.coreservicesd`, `.fontd`, `.fontworker`, `.distnoted`, `.helpd`, `.PubSub.Agent`, `.syncservices.SyncServer`, classic agents; each executes `/Library/Behistun/behistun <SnowLeopard guest daemon>` | launchd accepts agent plists and runs the helper daemons; pboard/fontd/coreservicesd communicate over Mach named services | Plists load and appear in `launchctl list`, but processes do not stay running because `/bin/bash` is missing and the guest Snow Leopard daemon binaries are absent from our test root; no helper service is available to guest apps | `probe_setup_agents.log` and `probe_agents2.log`: loads succeed, `launchctl list` shows labels, `ps` shows `no_process`, no `/Users/eden/Library/Logs/Behistun` log | ENV-1 plus absent Behistun Snow Leopard root payload (not an EdenOS-only cause) | Blocker | Behistun pboard, font server, coreservicesd, distributed notifications, helpd, classic helper agents |
| PB-1 | Pasteboard bridge | Behistun's `com.behistun.ppc.pboard` agent runs Snow Leopard `/usr/sbin/pboard` via `/Library/Behistun/behistun`, and `ppcx` `nbroker` exposes `com.behistun.ppc.namebroker` / `com.behistun.ppc.pasteboard.1`; host side syncs NSPasteboard through `clip.c` | Pasteboard server and `pbpaste`/`pbcopy` work; guest and host pasteboards synchronize | Agent plist loads but cannot stay running (ENV-1 + absent guest binary); EdenOS does have `/usr/libexec/pboard` and `com.apple.pboard` in `launchctl list`, but a Behistun guest pasteboard round-trip could not be executed; no pasteboard-specific host failure was observed | `probe_setup_agents.log` launchctl list; `probe_system.log` filesystem; `probe_goldengate.log` missing guest root | ENV-1 and absent Snow Leopard guest root; host EdenOS pboard presence noted but untested with Behistun | Blocker for Behistun guest clipboard sync | PowerPC app copy/paste and drag clipboard sync |

### Other Behistun arm64 components (static audit)

| ID | Area | What Behistun calls | What macOS does | What EdenOS does | Evidence | Cause | Severity | Blocks |
|---|---|---|---|---|---|---|---|---|
| RL-1 | rlaunch helper | `rlaunch` imports `_GetProcessForPID`, `_IsProcessVisible`, `_AEResumeTheCurrentEvent`, `_AESuspendTheCurrentEvent`, `_ShowHideProcess`, and 7 AppleEvent descriptor functions from ApplicationServices/Carbon/CoreServices | macOS exports AppleEvent/Process APIs; rlaunch manages patched-app launch/activation | All 12 symbols are missing from EdenOS frameworks; `rlaunch` with no args exited 0 in our quick check, so the functional path was not exercised | Static audit `rlaunch` 12 missing symbols; `probe_goldengate.log` only shows no-arg exit 0 | Not exported by EdenOS ApplicationServices/Carbon/CoreServices | Major | Patched-app/native launcher behavior and AppleEvent activation |
| CL-1 | Classic subsystem app | `Classic` imports 20 symbols: 2 ApplicationServices, 4 CoreGraphics display-mode symbols, 14 CoreServices Resource Manager/File Manager/text-encoding/LaunchServices symbols | macOS/Behistun ship these APIs for Classic environment and resource/display handling | All 20 are absent from EdenOS frameworks; Classic not launched in this probe due no Tiger/Mac OS 9 root | Static audit `Classic` 20 missing symbols | Missing exports in EdenOS ApplicationServices/CoreGraphics/CoreServices; classic app also needs Tiger/Mac OS 9 guest root | Major | Behistun Subsystem for Classic and classic launch agents |
| SA-1 | Saver/helper binary | `behistun-saveragent` imports 75 symbols | macOS exports them | Static audit found 0 missing arm64 symbols; runtime not tested | `symbol-audit-exact.json` | No arm64 static gap found | Info | No static gap found; runtime unverified |

## 4. Could not test (explicit)

- **Guest PowerPC execution through real Snow Leopard libraries:** no Snow Leopard export/disc image was present. Running `ppcx` on goldengate probes failed before executing guest PPC code: `ppcx: /usr/lib/dyld: no PowerPC code` (and `/Library/Behistun/usr/lib/dyld` is absent). Consequently all `tests/goldengate/*` probes and Behistun's `tests/ppc` differential suite were **not executed**. The static PPC probes above only exercise the translator core, not Snow Leopard frameworks.
- **Behistun Setup end-to-end install:** requires Snow Leopard media, `/usr/bin/hdiutil`, `/bin/bash`, `/usr/bin/plutil`, `/usr/libexec/PlistBuddy`, `osascript`, etc. Setup chooser -> Welcome -> Snow Leopard page was reached with probe stubs, but no disc import, update download, or install ran. Content looked blank because the probe stubs return nil/zero, not because that is EdenOS's real rendering.
- **Launch-agent daemons and launchd MachServices:** plists were loaded, but guest daemons are in the missing Snow Leopard root; no real pboard/fontd/coreservicesd/distnoted/helpd handshake was tested.
- **Audio:** host `coreaudiod` was running (`coreaudiod: ready service=com.apple.audio.audiohald ... devices=1` in serial log) and the ppcx Audio/ CoreMIDI symbols were only statically audited/stubbed. No guest CoreAudio HAL, Sound Manager, CoreMIDI, recording, or playback test ran.
- **Pasteboard:** no guest `pboard` or `clip.c` synchronization round-trip was run; only host presence and launch-agent load behavior were checked.
- **Printing:** no CUPS server exists and no guest printing/PrintCore/PDF job was attempted; only missing socket/tools and ppcx's `CUPS_SERVER` check were observed.
- **OpenGL/Metal guest rendering:** no PPC guest GL app ran. Host `dlopen` tests only show Metal/ANGLE dependency failure; host OpenGL framework itself loaded.
- **GUI interaction beyond two Setup clicks:** Continue and Get Started were clicked via QMP; real Launcher app scanning, patch/unpatch, drag/drop, open panels, menu commands, and real macOS visual parity were not exhaustively exercised.
- **Classic:** no Tiger/Mac OS 9 root; Classic app's static missing symbols only.
- **`behistun-kc`, `hfs2hfsplus`, `rlaunch` functional paths:** static audit and minimal CLI invocation only. `behistun-kc` was not left running because it waited on stdin; no keychain item operation was tested.
- **x86_64/PPC-only Behistun components:** `Preference Pane Host`, `Saver Host`, `versioncue/controller`, `libvcjvm.dylib`, `libjavashim.dylib` are not arm64 slices and were not audited as arm64 binaries.

## Appendix A: Full static missing-symbol list

Generated from the pre-VM audit of the unmodified Behistun 1.1.0 arm64 binaries against the EdenOS arm64 sysroot. Names are dyld symbol spellings (leading underscore included).

### Behistun Launcher (includes Setup)

- `Foundation` (1): `_OBJC_CLASS_$_NSLayoutConstraint`

### ppcx

Missing dylibs: `/usr/lib/libffi.dylib`.

- `ApplicationServices` (26): `_ContinueSpeech`, `_CopyPhonemesFromText`, `_CopySpeechProperty`, `_CountVoices`, `_DisposeSpeechChannel`, `_GetFrontProcess`, `_GetIndVoice`, `_GetProcessPID`, `_GetSpeechInfo`, `_GetSpeechPitch`, `_GetSpeechRate`, `_GetVoiceDescription`, `_GetVoiceInfo`, `_NewSpeechChannel`, `_PauseSpeechAt`, `_SameProcess`, `_SetSpeechInfo`, `_SetSpeechPitch`, `_SetSpeechProperty`, `_SetSpeechRate`, `_SpeakCFString`, `_SpeechBusy`, `_SpeechBusySystemWide`, `_StopSpeech`, `_StopSpeechAt`, `_TextToPhonemes`
- `AudioToolbox` (2): `_AudioServicesGetProperty`, `_AudioServicesSetProperty`
- `Carbon` (3): `_AHRegisterHelpBookWithURL`, `_kTISTypeKeyboardInputMethodModeEnabled`, `_kTISTypeKeyboardInputMethodWithoutModes`
- `CoreGraphics` (6): `_CGCursorIsVisible`, `_CGDisplayBitsPerPixel`, `_CGDisplayIsCaptured`, `_CGEventPostToPid`, `_CGEventTapCreateForPid`, `_CGPreflightPostEventAccess`
- `CoreMIDI` (21): `_MIDIDeviceGetEntity`, `_MIDIDeviceGetNumberOfEntities`, `_MIDIEndpointGetEntity`, `_MIDIEndpointGetRefCons`, `_MIDIEndpointSetRefCons`, `_MIDIEntityGetDestination`, `_MIDIEntityGetDevice`, `_MIDIEntityGetNumberOfDestinations`, `_MIDIEntityGetNumberOfSources`, `_MIDIEntityGetSource`, `_MIDIGetExternalDevice`, `_MIDIGetNumberOfExternalDevices`, `_MIDIObjectGetDataProperty`, `_MIDIObjectGetDictionaryProperty`, `_MIDIObjectGetProperties`, `_MIDISendSysex`, `_MIDIThruConnectionCreate`, `_MIDIThruConnectionDispose`, `_MIDIThruConnectionFind`, `_MIDIThruConnectionGetParams`, `_MIDIThruConnectionSetParams`
- `CoreServices` (23): `_LSCopyAllRoleHandlersForContentType`, `_LSGetApplicationForURL`, `_LSOpenApplication`, `_MDItemCopyAttribute`, `_MDItemCopyAttributeNames`, `_MDItemCopyAttributes`, `_MDItemCreateWithURL`, `_MDQueryCreate`, `_MDQueryExecute`, `_MDQueryGetResultAtIndex`, `_MDQueryGetResultCount`, `_MDQuerySetMaxCount`, `_MDQuerySetSearchScope`, `_MDQueryStop`, `_NewHandle`, `_kMDItemContentModificationDate`, `_kMDItemContentType`, `_kMDItemContentTypeTree`, `_kMDItemDisplayName`, `_kMDItemFSName`, `_kMDItemFSSize`, `_kMDItemKind`, `_kMDItemPath`
- `OpenDirectory` (11): `_ODNodeCopyRecord`, `_ODNodeCreateWithName`, `_ODNodeCreateWithNodeType`, `_ODQueryCopyResults`, `_ODQueryCreateWithNode`, `_ODRecordCopyDetails`, `_ODRecordCopyValues`, `_ODRecordGetRecordName`, `_ODRecordGetRecordType`, `_ODRecordVerifyPassword`, `_kODSessionDefault`
- `OpenGL` (4): `_CGLDescribeRenderer`, `_CGLDestroyRendererInfo`, `_CGLQueryRendererInfo`, `_CGLUpdateContext`
- `SystemConfiguration` (2): `_SCDynamicStoreCopyDHCPInfo`, `_SCDynamicStoreCopyLocation`
- `libffi` (missing dylib; 9 imports): `_ffi_call`, `_ffi_prep_cif`, `_ffi_type_double`, `_ffi_type_float`, `_ffi_type_pointer`, `_ffi_type_sint32`, `_ffi_type_sint64`, `_ffi_type_uint8`, `_ffi_type_void`

### rlaunch

- `ApplicationServices` (2): `_GetProcessForPID`, `_IsProcessVisible`
- `Carbon` (3): `_AEResumeTheCurrentEvent`, `_AESuspendTheCurrentEvent`, `_ShowHideProcess`
- `CoreServices` (7): `_AECountItems`, `_AEDuplicateDesc`, `_AEGetAttributePtr`, `_AEGetNthDesc`, `_AEGetNthPtr`, `_AEInitializeDesc`, `_AEPutAttributeDesc`

### gl/arm64/libEGL.dylib

Missing dylibs: `/System/Library/Frameworks/Metal.framework/Versions/A/Metal`.


### gl/arm64/libGLESv2.dylib

Missing dylibs: `/System/Library/Frameworks/Metal.framework/Versions/A/Metal`.

Weak missing dylibs: `/System/Library/Frameworks/Metal.framework/Versions/A/Metal`.


### Classic

- `ApplicationServices` (2): `_GetFrontProcess`, `_GetProcessPID`
- `CoreGraphics` (4): `_CGConfigureDisplayMode`, `_CGDisplayBestModeForParametersAndRefreshRate`, `_CGSConfigureDisplayMode`, `_CGSGetDisplayModeDescriptionOfLength`
- `CoreServices` (14): `_CloseResFile`, `_Count1Resources`, `_CurResFile`, `_FSGetVolumeInfo`, `_FSOpenResFile`, `_FSResolveAliasFileWithMountFlags`, `_FSResolveAliasWithMountFlags`, `_Get1IndResource`, `_Get1Resource`, `_GetTextEncodingBase`, `_LSCopyKindStringForURL`, `_SetResLoad`, `_UpgradeScriptInfoToTextEncoding`, `_UseResFile`

### Behistun Media

Missing dylibs: `/System/Library/Frameworks/Photos.framework/Versions/A/Photos`, `/System/Library/Frameworks/iTunesLibrary.framework/Versions/A/iTunesLibrary`.

- `AVFoundation` (1): `_AVAssetExportPreset1280x720`
- `Photos` (missing dylib; 9 imports): `_OBJC_CLASS_$_PHAsset`, `_OBJC_CLASS_$_PHAssetCollection`, `_OBJC_CLASS_$_PHCollection`, `_OBJC_CLASS_$_PHCollectionList`, `_OBJC_CLASS_$_PHFetchOptions`, `_OBJC_CLASS_$_PHImageManager`, `_OBJC_CLASS_$_PHImageRequestOptions`, `_OBJC_CLASS_$_PHPhotoLibrary`, `_OBJC_CLASS_$_PHVideoRequestOptions`
- `iTunesLibrary` (missing dylib; 1 imports): `_OBJC_CLASS_$_ITLibrary`

### Behistun Panel

Missing dylibs: `/System/Library/Frameworks/WebKit.framework/Versions/A/WebKit`.

- `QuartzCore` (1): `_kCATransitionFade`
- `WebKit` (missing dylib; 4 imports): `_OBJC_CLASS_$_WKUserContentController`, `_OBJC_CLASS_$_WKUserScript`, `_OBJC_CLASS_$_WKWebView`, `_OBJC_CLASS_$_WKWebViewConfiguration`

