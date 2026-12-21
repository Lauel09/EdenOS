# EdenOS Inter-App Automation, `AppleEvents` (`AE`), `OpenScripting` / `osascript` / JXA, `ScriptingBridge`, `NSServices` & URL-Scheme Deep-Linking Architecture

**Track:** Research Track #25 (Slot #6 — Research-Only Architecture)  
**Target Repository:** `/Users/ariya/eden-os/EdenOS`  
**Architectures:** `arm64` (HVF) + `amd64` (TCG)  
**Policies:** Upstream-First (strictly zero GPL/AGPL), FREEDOM (zero TCC Automation prompts/blocks), File-Disjoint Phase 8 Work Packages (`P8-AUTO-1`..`P8-AUTO-3`)  
**Status:** Design Specification (Read-Only Research Deliverable)

---

## Executive Summary

Modern macOS applications—native AppKit apps, Electron/Chromium apps (VS Code, Slack, Discord), web browsers, Homebrew Cask installers, and developer CLIs—depend on a tightly coupled five-layer automation and handoff stack:

1. **`AE.framework` + `appleeventsd`** for typed `AEDesc` serialization, standard event suites (`oapp`/`odoc`/`pdoc`/`quit`/`rapp`/`GURL`), and cross-process single-instance delivery.
2. **`LaunchServices` + `NSWorkspace` + `/usr/bin/open`** for `CFBundleURLTypes` scheme indexing, per-user default URL handler persistence (`vscode://`, `slack://`, `mailto:`, OAuth browser→app callbacks), and single-instance file/URL forwarding.
3. **`OpenScripting.framework` (`OSA`) + `/usr/bin/osascript` + `NSAppleScript`** providing both JXA (`-l JavaScript`, backed directly by EdenOS's in-tree WebKit `JavaScriptCore.framework`) and the practical 95% AppleScript automation subset (`tell application ...`, `display dialog`, `display notification`, `do shell script`, clipboard, `System Events`).
4. **`ScriptingBridge.framework` + `/usr/bin/sdef`** for dynamic Objective-C automation proxies driven by `.sdef` XML dictionaries parsed with EdenOS's in-tree `Libraries/libxml2` (`MIT`).
5. **`NSServices`** for `Info.plist`-registered context actions dispatched over `NSPasteboard` (`pboard`) and `appleeventsd`.

A full audit of the EdenOS tree reveals that **all five layers are currently unimplemented, stubbed, or disconnected**: `AE.framework` is an empty placeholder dylib (`tools/tests/B2-substub.c`); `NSAppleEventDescriptor` uses a private incompatible memory header and logs a stub failure on `-sendEventWithOptions:timeout:error:`; `NSAppleScript` unconditionally returns `-1750`; `LaunchServices` (`LSRegistry.c`) lacks default URL scheme APIs and unconditionally `posix_spawn`s duplicate app instances with `argv[1]`; `NSWorkspace -openURL:` throws `NSInvalidAbstractInvocation()`; `NSApplication` lacks `application:openURLs:` and `NSServices`; `/usr/bin/open` misclassifies `mailto:` URIs and closes `stderr` before logging errors; and `OpenScripting`, `ScriptingBridge`, `appleeventsd`, `osascript`, and `sdef` do not exist anywhere in the tree.

Because every major open-source AppleEvents/AppleScript implementation (`darlinghq/darling`, `gnustep/libs-base`, `BushelScript`, `iamleeg/appscript`) is GPLv3, AGPLv3, or LGPLv2+ and/or incomplete stubs, EdenOS will follow an **Upstream-First reuse strategy over already-landed in-tree components**—reusing `JavaScriptCore.framework` (`P8-WEB-1`), `Libraries/libxml2` (`MIT`), `P8-APP-2` XPC, `AppKit` (`NSAlert`), `UserNotifications`/`usernoted` (`P8-DSK-2`), and `pboard` (`P8-DSK-1`)—paired with clean `MPL-2.0` implementations of `AE.framework`, `appleeventsd`, `OpenScripting`, `ScriptingBridge`, and `NSServices` split across three file-disjoint Phase 8 work packages (`P8-AUTO-1`..`P8-AUTO-3`).

---

## 1. Exact EdenOS Codebase Gap Audit

All findings below were verified directly against the EdenOS working tree on `main`.

### 1.1 Foundation AppleEvent & AppleScript Layer

| File | Exact Lines | Verified Current State / Gap |
|---|---|---|
| `Frameworks/Foundation/Headers/Foundation/NSAppleEventDescriptor.h` | `4–7`, `20–94` | Header comment explicitly states: *"the underlying AE framework is not implemented yet, so only local descriptor operations are provided."* Declares `NSAppleEventSendOptions` and full `NSAppleEventDescriptor` API. |
| `Frameworks/Foundation/NSAppleEventDescriptor.m` | `4–12`, `28–61` | Implements local descriptors using a private `F47HandleHeader` (`size_t size`) with custom magics `F47_LIST_MAGIC` (`0x37344c53`), `F47_RECORD_MAGIC` (`0x37345253`), `F47_EVENT_MAGIC` (`0x37344553`). |
| `Frameworks/Foundation/NSAppleEventDescriptor.m` | `43–48`, `383–398` | `initWithAEDescNoCopy:` / `_initWithAEDescNoCopyNoOwn:` accepts external `AEDesc`, but `F47HandleSize()` dereferences `((F47HandleHeader *)*handle - 1)->size`—**ABI-incompatible** with real `AE.framework` `AEDataStorage` handles. |
| `Frameworks/Foundation/NSAppleEventDescriptor.m` | `926–930` | `-sendEventWithOptions:timeout:error:` is a pure stub: logs `"NSAppleEventDescriptor: cannot send Apple events: AE.framework is not implemented"` and returns `nil` without populating `*error`. |
| `Frameworks/Foundation/NSAppleEventDescriptor.m` | `1007–1063` | `-coerceToDescriptorType:` only handles `utxt`, `TEXT`, `long`, `doub`, `enum`; missing `utf8`, `furl`, `list`, `reco`, and `AEInstallCoercionHandler` dispatch. |
| `Frameworks/Foundation/NSAppleEventManager.m` | `20–24`, `63–81` | Defines `F47ErrAEEventNotHandled = -1708` and timeouts, but `-setEventHandler:andSelector:forEventClass:andEventID:` only inserts into a process-local `_handlers` `NSMutableDictionary`. Never calls `AEInstallEventHandler` or registers with an IPC daemon. |
| `Frameworks/Foundation/NSAppleEventManager.m` | `83–112`, `122–194` | `-dispatchRawAppleEvent:withRawReply:handlerRefCon:` is never invoked by any Mach/XPC run-loop source; `suspendCurrentAppleEvent` / `resumeWithSuspensionID:` only retain local structs without holding an IPC reply channel. |
| `Frameworks/Foundation/NSAppleScript.m` | `76–115` | `-compileAndReturnError:` (lines `76–90`), `-executeAndReturnError:` (lines `92–104`), and `-executeAppleEvent:error:` (lines `106–115`) unconditionally fail with error code `-1750` (`"OSA component unavailable"`). |

### 1.2 CoreServices, `AE.framework` & `LaunchServices`

| File | Exact Lines | Verified Current State / Gap |
|---|---|---|
| `Frameworks/CoreServices/CoreServices.h` | `4–98` | Declares `AEDesc`, `AEKeyDesc`, `AppleEvent`, `DescType` constants (`typeBoolean`..`typeApplicationURL`), `AESendMode`, `kAutoGenerateReturnID`. **Zero `AE*` C function prototypes.** |
| `Frameworks/CoreServices/CoreServices.c` | `1–460` | Implements only `UCKeyTranslate`, `UCConvertSecondsToCFAbsoluteTime`, `FSPathMakeRefWithOptions`, `FSGetCatalogInfo`, `FSCopyObjectSync`. **Zero `AE*` symbols.** |
| `Frameworks/CoreServices/Makefile` | `19–30`, `69`, `75–121` | Re-exports `-Wl,-reexport_framework,AE` and `-Wl,-reexport_framework,LaunchServices`, but `#SUBDIR = LaunchServices` is commented out (line `69`), and `_stage_subframework_stubs` (lines `75–121`) compiles `tools/tests/B2-substub.c` into empty placeholder dylibs for `AE.framework` (`944.0.0`) and `LaunchServices.framework` (`1141.1.0`). |
| `Frameworks/CoreServices/LaunchServices/LaunchServices.h` | `145–176` | Declares `LSRegisterURL`, `LSCopyApplicationURLsForBundleIdentifier`, `LSOpenCFURLRef`, `LSOpenFromURLSpec`, `LSCopyDefaultApplicationURLForURL`, `LSCopyApplicationURLsForURL`, `LSFindApplicationForInfo`. **Missing:** `LSOpenURLsWithRole`, `LSCopyDefaultHandlerForURLScheme`, `LSSetDefaultHandlerForURLScheme`, `LSCopyAllHandlersForURLScheme`, `LSCopyDefaultRoleHandlerForContentType`, `LSSetDefaultRoleHandlerForContentType`. |
| `Frameworks/CoreServices/LaunchServices/LSRegistry.c` | `290–308`, `340–345` | Indexes `CFBundleURLTypes` → `CFBundleURLSchemes` into `ls_app_entry_t.schemes`, but ignores `CFBundleTypeRole`, `LSHandlerRank`, and per-user default handler preferences. Persists only raw bundle paths to `/var/db/eden-ls-registry.txt` (fallback `/tmp/eden-ls-registry.txt`). |
| `Frameworks/CoreServices/LaunchServices/LSRegistry.c` | `614–755` | `ls_spawn_app` (lines `614–634`) **always `posix_spawn`s a fresh process** passing at most `argv[1] = arg1`—dropping `itemURLs[1..]`, `taskArgs`, `taskEnv`, `kLSLaunchDontSwitch`, `kLSLaunchAndHide`, and `kLSLaunchNewInstance`. `LSOpenFromURLSpec` (lines `636–755`) performs no running-instance lookup, sends no `odoc`/`GURL` AppleEvents, and picks the first linear match in `g_entries[]`. |
| `Frameworks/CoreServices/LaunchServices/LaunchServices.mm` | `478`, `587` | Legacy ravynOS SQLite/Qt/X11 file (split-brain with `LSRegistry.c`). Line `478`: `if(launchFlags & kLSLaunchNewInstance) { // FIXME }`. Line `587`: `// FIXME: use GURL or odoc events instead of passing on cmd line`. |

### 1.3 AppKit (`NSWorkspace`, `NSApplication`, `NSServices`) & `/usr/bin/open`

| File | Exact Lines | Verified Current State / Gap |
|---|---|---|
| `Frameworks/AppKit/NSWorkspace.m` | `71–100` | `openFile:`, `openFile:withApplication:`, `openTempFile:`, `openFile:fromImage:at:inView:`, `openFile:withApplication:andDeactivate:`, and `openURL:` (line `97`) all throw `NSInvalidAbstractInvocation()`. Missing `openURLs:withApplicationAtURL:configuration:completionHandler:`, `URLForApplicationToOpenURL:`, `runningApplications`, `activateFileViewerSelectingURLs:`. |
| `Frameworks/AppKit/NSApplication.m` | `318–359` | `NSRunningApplication` stub returns current process's `bundleIdentifier`/`localizedName`/`bundleURL` for any `pid`; `activateWithOptions:`, `hide`, `unhide`, `terminate`, `forceTerminate` are local flag flips / no-ops. |
| `Frameworks/AppKit/NSApplication.m` | `1657–1689`, `2700–2712` | `openFiles` reads `NSUserDefaults` key `NSOpen` populated once from `argv` in `NSApplicationMain`. **`application:openURLs:` is completely absent** from `NSApplication.h` and `NSApplication.m`. No `AEInstallEventHandler` registration for `oapp`/`odoc`/`pdoc`/`quit`/`rapp`/`GURL`. |
| `Frameworks/AppKit/NSApplication.m` | `2543–2566`, `2746–2753` | `servicesMenu` looks up `_NSServicesMenu`, but `setServicesMenu:`, `validRequestorForSendType:returnType:`, `NSUpdateDynamicServices()`, and `NSPerformService()` call `NSUnimplementedMethod()` / `NSUnimplementedFunction()`. `servicesProvider` returns `nil`; `setServicesProvider:` and `registerServicesMenuSendTypes:returnTypes:` are no-ops. |
| `Frameworks/AppKit/NSApplication.m` | `2679–2686` | `-_reopen` calls `applicationShouldHandleReopen:hasVisibleWindows:`, but nothing dispatches incoming `rapp` AppleEvents to it. |
| `BSD/bin/open/open.m` | `99–100`, `144`, `162–190`, `215–264` | Four distinct defects: (1) `-F` / `--fresh` calls `unimplemented(arg)` (lines `99–100`); (2) line `144` checks `strstr([arg cString], "://") != NULL`, misclassifying `mailto:`, `tel:`, `data:` as filesystem paths; (3) lines `162–164` close fds `0, 1, 2` *before* calling `LSOpenFromURLSpec`, causing lines `172–190` to `fprintf(stderr, ...)` to a closed fd; (4) lines `215–264` call legacy `LaunchServices.mm` symbols (`LSFindRecordInDatabase*`, `LSFindAppsForUTI`) absent from `LSRegistry.c`. |

### 1.4 Verified Absent Components & Landed In-Tree Foundations

- **Completely absent anywhere in the repository:** `OpenScripting.framework`, `ScriptingBridge.framework`, `appleeventsd`, `/usr/bin/osascript`, `/usr/bin/osacompile`, `/usr/bin/osadecompile`, `/usr/bin/sdef`. `Frameworks/Carbon/Carbon.c` (lines `1–160`) contains only TIS keyboard layout stubs.
- **Verified landed in-tree foundations ready for direct reuse:**
  - `Frameworks/JavaScriptCore/` (`P8-WEB-1`, `DONE`): Full upstream WebKit `JSCOnly` 4-tier JIT + Wasm (`libJavaScriptCore.dylib`) plus `JSCoreObjC.m` (`JSContext`, `JSValue`, `JSVirtualMachine`, `JSExport`, block-to-JS bridging, and dual-arch `arm64`/`x86_64` GPR+FPR ObjC invoker).
  - `Libraries/libxml2/`: Full in-tree `MIT`-licensed `libxml2` (`tree.c`, `parser.c`, `xpath.c`, `xmlreader.c`).
  - `Frameworks/UserNotifications/` (`P8-DSK-2`, `DONE`): Complete `UserNotifications.h`/`.m` + `usernoted` XPC daemon.
  - `P8-APP-2` XPC (`DONE`) and `P8-DSK-1` `pboard` (`DONE`): Mach/XPC session transport and system pasteboard daemon.

---

## 2. First-Principles Apple/macOS Mechanism Analysis

### 2.1 `AppleEvents` (`AE`) Wire Protocol & Cross-Process Transport (`appleeventsd`)

#### 2.1.1 `AEDesc` Memory & Flattened Wire Representation

Binary-compatible macOS clients pass `AEDesc` by value (`{ DescType descriptorType; AEDataStorage dataHandle; }`), where `AEDataStorage` is an opaque double-indirected `OpaqueAEDataStorageType **` (`void **`) matching Carbon Handle ABI.

**Unifying `AE.framework` and `NSAppleEventDescriptor`:**  
`Frameworks/CoreServices/AE/` must own the single canonical `AEDataStorage` allocator (`AEHandle`):

```c
#define EDEN_AE_MAGIC 0x45444145u /* 'EDAE' */

typedef struct EdenAEStorage {
    uint32_t magic;       /* EDEN_AE_MAGIC */
    uint32_t flags;       /* bit 0: is_list, bit 1: is_record, bit 2: is_event */
    DescType descType;    /* canonical 4CC */
    uint32_t refCount;    /* atomic retain/release for copy-on-write & NoCopy */
    size_t   byteLength;  /* payload length for scalar/blob types */
    void    *payload;     /* scalar bytes OR EdenAEListBody* OR EdenAEEventBody* */
} EdenAEStorage;

/* AEDataStorage is (OpaqueAEDataStorageType **): a pointer to a pointer to the
 * contiguous payload bytes for scalar descriptors (so legacy *desc.dataHandle
 * dereferences work), with an EdenAEStorage header stored at ((EdenAEStorage*)ptr - 1)
 * or via an internal side-table for structured containers (list/record/event). */
```

`NSAppleEventDescriptor` MUST drop its private `F47HandleHeader` (`F47_LIST_MAGIC`/`F47_RECORD_MAGIC`/`F47_EVENT_MAGIC`) and delegate directly to `AECreateDesc`, `AEDuplicateDesc`, `AEDisposeDesc`, `AEGetDescData`, `AECreateList`, `AEPutDesc`, `AEPutParamDesc`, `AEGetParamDesc`, `AECoerceDesc`, and `AESendMessage`. This guarantees zero-copy interoperability between `NSAppleEventDescriptor -aeDesc` / `-initWithAEDescNoCopy:` and C `AE*` callers (Electron, Chromium, SDL, Qt, Cocoa apps).

#### 2.1.2 Core `DescType` 4CCs & Coercion Matrix

| `DescType` | 4CC | Wire / Payload Representation |
|---|---|---|
| `typeNull` | `'null'` | 0 bytes |
| `typeBoolean` | `'bool'` | 1 byte (`0x00` or `0x01`) |
| `typeSInt32` / `typeLongInteger` | `'long'` | 4-byte host-endian `int32_t` (big-endian in flattened wire format) |
| `typeSInt64` | `'comp'` | 8-byte `int64_t` |
| `typeIEEE64BitFloatingPoint` | `'doub'` | 8-byte IEEE-754 `double` |
| `typeUTF8Text` | `'utf8'` | UTF-8 bytes (no NUL terminator) |
| `typeUnicodeText` | `'utxt'` | UTF-16 host-endian code units (UTF-16BE on wire) |
| `typeChar` | `'TEXT'` | MacRoman/UTF-8 compatibility text |
| `typeFileURL` | `'furl'` | UTF-8 `file:///...` RFC 3986 URL bytes |
| `typeAEList` | `'list'` | Ordered sequence of `AEDesc` items (1-indexed in AE API!) |
| `typeAERecord` | `'reco'` | Keyed map of `AEKeyword` (4CC) → `AEDesc` |
| `typeAppleEvent` | `'aevt'` | Event header (`eventClass`, `eventID`, `returnID`, `transactionID`, target `AEDesc`) + attribute map + parameter map |
| `typeApplicationBundleID` | `'bund'` | UTF-8 bundle identifier (e.g. `com.microsoft.VSCode`) |
| `typeKernelProcessID` | `'kpid'` | 4-byte `pid_t` |
| `typeProcessSerialNumber` | `'psn '` | 8-byte `{ uint32_t highLongOfPSN; uint32_t lowLongOfPSN; }` |
| `typeObjectSpecifier` | `'obj '` | Record with `keyAEDesiredClass` (`'want'`), `keyAEContainer` (`'from'`), `keyAEKeyForm` (`'form'`), `keyAEKeyData` (`'seld'`) |
| `typeType` / `typeEnumerated` | `'type'` / `'enum'` | 4-byte `OSType` 4CC |

**Flattened Wire Format (`AESizeOfFlattenedDesc` / `AEFlattenDesc` / `AEUnflattenDesc`):**  
Apple's `dle2` flattened descriptor header (`'dle2'`, version `0x00000001`, total size, recursive TLV `[4B type][4B length][payload]`, with container items encoded as `[4B count][items...]`, records as `[4B count]([4B keyword][child TLV])...`, and `typeAppleEvent` carrying `[4B class][4B id][4B returnID][4B txnID][attrs TLV][params TLV]`). All multi-byte integers are serialized in big-endian so `arm64` and `amd64` produce byte-identical streams.

#### 2.1.3 Exported `AE.framework` C API Surface

`Frameworks/CoreServices/AE/` compiles as a real Mach-O dylib at `/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/AE.framework/Versions/A/AE` (compatibility `0.0.0`, current `944.0.0`) and is re-exported by `CoreServices.framework` (`CoreServices.reexports`):

- **Descriptor lifecycle:** `AECreateDesc`, `AEDuplicateDesc`, `AEDisposeDesc`, `AEGetDescData`, `AEGetDescDataSize`, `AEReplaceDescData`, `AEGetDescDataRange`.
- **Lists & Records:** `AECreateList`, `AECountItems`, `AEPutDesc`, `AEPutPtr`, `AEGetNthDesc`, `AEGetNthPtr`, `AEDeleteItem`, `AEPutParamDesc`, `AEPutParamPtr`, `AEGetParamDesc`, `AEGetParamPtr`, `AEDeleteParam`, `AEGetAttributeDesc`, `AEGetAttributePtr`, `AEPutAttributeDesc`, `AEPutAttributePtr`.
- **Event construction & dispatch:** `AECreateAppleEvent`, `AEInstallEventHandler`, `AERemoveEventHandler`, `AEGetEventHandler`, `AEProcessAppleEvent`, `AESendMessage`, `AESuspendTheCurrentEvent`, `AEResumeTheCurrentEvent`.
- **Coercion & Flattening:** `AECoerceDesc`, `AECoercePtr`, `AEInstallCoercionHandler`, `AERemoveCoercionHandler`, `AESizeOfFlattenedDesc`, `AEFlattenDesc`, `AEUnflattenDesc`.
- **Object Specifiers (`AEObjects`):** `CreateObjSpecifier`, `CreateOffsetDescriptor`, `CreateCompDescriptor`, `CreateLogicalDescriptor`, `AEResolve`, `AEInstallObjectAccessor`.
- **FREEDOM Permission API:** `AEDeterminePermissionToAutomateTarget(const AEAddressDesc *target, AEEventClass theAEEventClass, AEEventID theAEEventID, Boolean askUserIfNeeded)` — always returns `noErr` (`0`) for same-UID targets (see §2.6).

#### 2.1.4 Standard Event Suites Required by Unmodified macOS Apps

| Suite | `AEEventClass` | `AEEventID` | Direct Parameter (`----`) | AppKit / Cocoa Handler |
|---|---|---|---|---|
| **Core Suite** | `'aevt'` | `'oapp'` (Open App) | none | `applicationShouldOpenUntitledFile:` / `applicationOpenUntitledFile:` |
| **Core Suite** | `'aevt'` | `'odoc'` (Open Docs) | `typeAEList` of `typeFileURL` (`'furl'`) | `application:openURLs:` → fallback `application:openFiles:` → `NSDocumentController` |
| **Core Suite** | `'aevt'` | `'pdoc'` (Print Docs) | `typeAEList` of `typeFileURL` (`'furl'`) | `application:printFiles:withSettings:showPrintPanels:` |
| **Core Suite** | `'aevt'` | `'quit'` (Quit) | optional `savo` (`yes `/`no  `/`ask `) | `[NSApp terminate:nil]` |
| **Core Suite** | `'aevt'` | `'rapp'` (Reopen) | none | `applicationShouldHandleReopen:hasVisibleWindows:` |
| **Internet Suite** | `'GURL'` | `'GURL'` (Get URL) | `typeUTF8Text` / `typeUnicodeText` URL string | `NSAppleEventManager` `'GURL'/'GURL'` handler (Electron/Chromium/Slack) → fallback `NSApplicationDelegate` `application:openURLs:` |
| **Standard / Scripting** | `'core'` | `'getd'`, `'setd'`, `'crel'`, `'delo'`, `'cwin'`, `'exis'`, `'cnte'` | `typeObjectSpecifier` (`'obj '`) | `NSScriptCommand` / `ScriptingBridge` / `AEResolve` |

#### 2.1.5 `appleeventsd` XPC Architecture (Over `P8-APP-2` XPC)

`Services/appleeventsd/` is a per-user launchd session agent (`com.apple.coreservices.appleevents`) registered in `/System/Library/LaunchAgents/com.apple.coreservices.appleevents.plist`.

```
  Sender Process (open / Browser / osascript / App A)
        │  AESendMessage(event, reply, sendMode, timeout)
        │  1. Flatten AppleEvent -> bytes (dle2)
        │  2. xpc_connection_send_message_with_reply_sync()
        ▼
  ┌──────────────────────────────────────────────────────────┐
  │            appleeventsd (per-user XPC agent)             │
  │  Registry: pid -> { bundleID, psn, euid, xpc_peer,       │
  │                     ready_for_events, pending_queue[] }  │
  │  • Target resolution: kpid -> pid, bund -> running pid,  │
  │    psn -> pid (normalizes both arm64 & amd64)            │
  │  • FREEDOM UID check: sender_euid == target_euid || root │
  │  • If target is running & ready: forward XPC dict        │
  │  • If target is launching (cold start): enqueue event    │
  │    in pending_queue[pid] until target sends `ready`      │
  └──────────────────────────┬───────────────────────────────┘
                             │  XPC event push over target's
                             │  persistent peer connection
                             ▼
  Target App (NSApplication / CFRunLoop)
        │  dispatch_async(dispatch_get_main_queue(), ^{
        │      AEUnflattenDesc -> AEProcessAppleEvent(&ev, &reply)
        │      send flattened reply back to appleeventsd
        │  })
```

**Key protocol invariants:**
- **Registration (`op: "register"`):** On `AEInstallEventHandler` or `NSApplication -finishLaunching`, `AE.framework` lazily opens an XPC connection to `com.apple.coreservices.appleevents`, sending `{ op: "register", pid, bundle_id, exec_path, ready: false }`. Once `NSApplication -finishLaunching` finishes posting `NSApplicationDidFinishLaunchingNotification`, it sends `{ op: "ready", pid }`, draining any queued cold-launch `odoc`/`GURL` events in FIFO order.
- **Single-Instance Delivery Without Duplicate Processes:** When `LaunchServices` or `AESendMessage` targets a bundle ID (`typeApplicationBundleID`) that is already registered in `appleeventsd`, `appleeventsd` routes the event directly to the existing PID's XPC peer and wakes its main `CFRunLoop` / `dispatch_main_queue`, activating the window via `SkyLight` (`SLSSetFrontProcessWithOptions`) unless `kLSLaunchDontSwitch` is set.
- **Cold-Launch Queueing:** When `LaunchServices` launches a not-yet-running app with initial files or URLs, it sends `{ op: "enqueue_launch", bundle_id, pid, event_data }` to `appleeventsd` *before* resuming/signaling the child (or immediately after `posix_spawn` with the child PID). When the child registers and flips `ready: true`, `appleeventsd` immediately delivers the queued `odoc`/`GURL` event—preventing the classic race where a cold-launched Electron or AppKit app misses its OAuth callback URL.
- **Reply Modes & Timeouts:** `kAEWaitReply` blocks the sender's `xpc_connection_send_message_with_reply_sync` up to `timeoutInTicks` (`1 tick = 1/60 s`, default `kAEDefaultTimeout = 3600` ticks = 60s), returning `errAETimeout` (`-1712`) on expiry. `kAENoReply` returns immediately after `appleeventsd` accepts the message. `kAEQueueReply` delivers the reply asynchronously via the sender's own `appleeventsd` peer connection (`'aevt'/'ansr'`).

---

### 2.2 URL Scheme Deep-Linking, Single-Instance Handoff & `/usr/bin/open`

#### 2.2.1 `CFBundleURLTypes` Indexing & Per-User Default Handler Persistence

1. **Indexing (`LSRegistry.c` + `LSURLSchemes.c`):** During `LSRegisterURL` and app discovery (`/Applications`, `/System/Applications`, `/System/Library/CoreServices`, `~/Applications`), parse each bundle's `Info.plist` `CFBundleURLTypes` array:
   - `CFBundleURLSchemes` (array of lowercase-normalized scheme strings, e.g. `vscode`, `slack`, `mailto`, `http`, `https`, `eden-oauth`)
   - `CFBundleTypeRole` (`Editor` / `Viewer` / `Shell` / `None`)
   - `LSHandlerRank` (`Owner` > `Default` > `Alternate` > `None`)
2. **Per-User Default Handler Store:** Persist user overrides in Apple's exact path:  
   `~/Library/Preferences/com.apple.LaunchServices/com.apple.launchservices.secure.plist`  
   under the standard `LSHandlers` array of dictionaries (`{ "LSHandlerURLScheme": "vscode", "LSHandlerRoleAll": "com.microsoft.VSCode" }`), serialized via `CoreFoundation` `CFPropertyListCreateData` (`kCFPropertyListXMLFormat_v1_0` / binary) with atomic `rename(2)`.
3. **Resolution Order for `LSCopyDefaultHandlerForURLScheme(CFStringRef scheme)`:**
   1. Exact lowercase scheme match in user's `LSHandlers` plist (verifying the target bundle ID is still installed in `LSRegistry`).
   2. Highest `LSHandlerRank` (`Owner` > `Default` > `Alternate`) among registered bundles declaring `scheme` in `CFBundleURLTypes`.
   3. Tie-break by newest `CFBundleVersion`, then `/Applications` over `/System/Applications`.
4. **New Exported `LaunchServices` APIs (in `LSURLSchemes.c`):**
   - `CFStringRef LSCopyDefaultHandlerForURLScheme(CFStringRef inURLScheme)`
   - `OSStatus LSSetDefaultHandlerForURLScheme(CFStringRef inURLScheme, CFStringRef inHandlerBundleID)`
   - `CFArrayRef LSCopyAllHandlersForURLScheme(CFStringRef inURLScheme)`
   - `OSStatus LSOpenURLsWithRole(CFArrayRef inURLs, LSRolesMask inRole, const AEKeyDesc *inAEParam, const LSApplicationParameters *inAppParams, ProcessSerialNumber *outPSNs, CFIndex inMaxPSNCount)`

#### 2.2.2 Single-Instance Handoff & `NSApplicationDelegate` Delivery

When `LSOpenURLsWithRole` / `LSOpenFromURLSpec` / `NSWorkspace -openURL:` is invoked:

1. **Classify URLs:** Separate `file://` URLs (`kAEOpenDocuments` / `'odoc'`) from non-file scheme URLs (`'GURL'` / `'GURL'`, e.g. `vscode://...`, `slack://...`, `mailto:...`, `https://...`).
2. **Resolve Target Bundle:** If explicit app URL or bundle ID is given, use it; else resolve via `LSCopyDefaultHandlerForURLScheme` (for non-file URLs) or UTI role handler (for `file://` URLs).
3. **Check Running Instance via `appleeventsd`:** Query `{ op: "lookup", bundle_id }`:
   - **Already running & `!(launchFlags & kLSLaunchNewInstance)`:** Build `odoc` (list of `typeFileURL`) or `GURL` (UTF-8 URL string) `AppleEvent`, send via `AESendMessage`, and bring the target to front unless `kLSLaunchDontSwitch` is set.
   - **Not running (or `kLSLaunchNewInstance`):** `posix_spawn` the executable with clean environment + `--args` (if any), register its cold-launch `odoc`/`GURL` event with `appleeventsd` via `enqueue_launch`, and return its PID/PSN.
4. **AppKit Reception (`NSApplication+AppleEvents.m`):**
   - Install default handlers in `NSApplication -finishLaunching` via `NSAppleEventManager` for `'aevt'/'oapp'`, `'aevt'/'odoc'`, `'aevt'/'pdoc'`, `'aevt'/'quit'`, `'aevt'/'rapp'`, and `'GURL'/'GURL'`.
   - For `'GURL'/'GURL'`: if the app (e.g., Electron/Chromium) installed its own `NSAppleEventManager` handler for `'GURL'/'GURL'`, that handler wins automatically (standard macOS precedence); otherwise AppKit invokes `-[delegate application:openURLs:]` with `@[url]`.
   - For `'aevt'/'odoc'`: extract `typeFileURL` list; call `-[delegate application:openURLs:]` if implemented, else `-[delegate application:openFiles:]`, else `[[NSDocumentController sharedDocumentController] openDocumentWithContentsOfURL:display:completionHandler:]`.
   - For `'aevt'/'rapp'`: call `[self _reopen]` (`applicationShouldHandleReopen:hasVisibleWindows:`).
   - For `'aevt'/'quit'`: call `[self terminate:nil]`.

#### 2.2.3 `/usr/bin/open` Full Flag Parity & Bug Fixes

Repair `BSD/bin/open/open.m` to link against active `LSRegistry.c` + `LSURLSchemes.c` + `AE.framework` and support full macOS flag parity:

- **Fix RFC 3986 URI detection (line `144`):** Replace `strstr(arg, "://")` with proper RFC 3986 scheme validation (`^[A-Za-z][A-Za-z0-9+.-]*:`) so `mailto:user@example.com`, `tel:+15551234`, `vscode://...`, and `https://...` are all recognized as URLs, while `foo/bar:baz` remains a filesystem path.
- **Fix fd-close bug (lines `162–190`):** Never close fds `0/1/2` in the `open` process itself; pass `posix_spawn_file_actions` or redirect only inside the spawned child when `--stdin`/`--stdout`/`--stderr` are specified, so `open` always prints diagnostic errors to `stderr` and exits non-zero on failure.
- **Complete flag support:** `-a <app>` (name or path), `-b <bundle_id>`, `-n` (`kLSLaunchNewInstance`), `-g` (`kLSLaunchDontSwitch`), `-W` (wait for target process exit via `kqueue` `EVFILT_PROC`/`NOTE_EXIT`), `-F` (`--fresh`, sets `EDEN_LAUNCH_FRESH=1` to bypass window restoration), `-R` (reveal in `Filer.app` via `NSWorkspace -activateFileViewerSelectingURLs:`), `-t` (default text editor via `public.plain-text` UTI), `-e` (`TextEdit.app`), `-f` (read `stdin` into `/tmp/open-stdin-XXXXXX.txt` and open in editor), `--args` (forward remaining argv to launched app).

---

### 2.3 `OpenScripting` (`OSA`), `osascript`, JXA (In-Tree `JavaScriptCore`) & Practical AppleScript

#### 2.3.1 `OpenScripting.framework` (`OSA`) Architecture

Create `Frameworks/OpenScripting/` (`/System/Library/Frameworks/OpenScripting.framework`, re-exported by `Carbon.framework`) exposing the standard Carbon OSA C ABI:

- **Component Registry:** Two built-in OSA language components:
  - `'jscr'` (`JavaScript`, JXA) — backed by `Frameworks/JavaScriptCore` (`P8-WEB-1`).
  - `'ascr'` (`AppleScript`) — backed by EdenOS's clean `MPL-2.0` practical AppleScript front-end targeting the shared `OSA`/`AE` runtime.
- **Core OSA C API:** `OpenDefaultComponent(kOSAComponentType, subType)`, `CloseComponent`, `OSACompile`, `OSAExecute`, `OSADoScript`, `OSADisplay`, `OSALoad`, `OSAStore`, `OSADispose`, `OSACopyScriptError`, `OSAScriptError`, `OSASetDefaultScriptingComponent`, `OSAGetDefaultScriptingComponent`.
- **`NSAppleScript` Wiring (`Frameworks/Foundation/NSAppleScript.m`):** Replace the `-1750` stubs with direct calls to `OpenDefaultComponent('osa ', 'ascr')`, `OSACompile`, `OSAExecute`, `OSAExecuteEvent`, and `OSADisplay`, returning real `NSAppleEventDescriptor` results and populated `NSDictionary` error info (`NSAppleScriptErrorNumber`, `NSAppleScriptErrorMessage`, `NSAppleScriptErrorRange`).

#### 2.3.2 JXA (`osascript -l JavaScript`) Over In-Tree `JavaScriptCore.framework`

JXA reuses EdenOS's upstream WebKit `JavaScriptCore.framework` (`P8-WEB-1`, zero duplicate JS engines) via `JSContext` + `JSObjectMake` (`JSClassCreate` custom traps for `getProperty`/`setProperty`/`callAsFunction`):

- **`Application(nameOrBundleIDOrPID)` & `Application.currentApplication()`:**
  - Resolves target via `LSRegistry` (by name, bundle ID, or PID) and loads its `.sdef` dictionary (if present) using `Libraries/libxml2`.
  - Returns a JS `Proxy` / `JSClassRef` object supporting:
    - Core methods: `.activate()`, `.quit()`, `.open(paths)`, `.running()`, `.name()`, `.id()`, `.properties()`.
    - `.sdef`-driven element collections (`app.windows`, `app.documents`, `.byName(...)`, `.byId(...)`, `[0]`, `.whose({...})`) and commands, translating calls into `AppleEvents` (`getd`/`setd`/command 4CCs) sent via `AESendMessage`.
- **Standard Additions (`app.includeStandardAdditions = true`):**
  - `displayDialog(text, opts)` / `displayAlert(title, opts)` → invokes `AppKit` `NSAlert` (or headless fallback if no WindowServer session) with buttons, default answer text field, icon, and `givingUpAfter` timeout, returning `{ buttonReturned, textReturned, gaveUp }`.
  - `displayNotification(text, opts)` → posts directly via `Frameworks/UserNotifications` (`P8-DSK-2` `usernoted`) with `withTitle`, `subtitle`, `soundName`.
  - `doShellScript(cmd, opts)` → executes `/bin/sh -c <cmd>` via `posix_spawn` + pipe capture, returning stdout (with `\r` normalization matching macOS) or throwing an `OSAError` with exit status on non-zero exit.
  - `pathTo(folderType, opts)` → resolves `desktop`, `documents`, `downloads`, `home folder`, `temporary items`, `applications folder`, `library folder` via `NSSearchPathForDirectoriesInDomains`.
  - `theClipboard()` / `setTheClipboardTo(str)` → reads/writes `NSPasteboard.generalPasteboard` (`P8-DSK-1` `pboard`).
  - `delay(seconds)`, `Path(posixPath)` (`.toString()`), `Automation.getDisplayString(val)`.
- **`ObjC.import(frameworkName)` Bridge:**
  - `dlopen`s `/System/Library/Frameworks/<Name>.framework/<Name>` and exposes ObjC classes on the global `$` namespace (e.g. `ObjC.import('Foundation'); $.NSString.stringWithUTF8String('hi')`, `ObjC.unwrap(...)`, `ObjC.wrap(...)`) reusing `JSCoreObjC.m`'s existing ObjC type-encoding marshaler and `objc_msgSend` invoker on both `arm64` and `amd64`.

#### 2.3.3 Practical AppleScript Front-End (`osascript -l AppleScript`)

Rather than attempting to reimplement 30 years of obscure Classic MacOS Carbon AppleScript dialects (resource forks, `aete` binary resources, HyperCard quirks), EdenOS implements a **clean, deterministic `MPL-2.0` recursive-descent parser + AST evaluator** (`Frameworks/OpenScripting/AppleScript/`) covering the **95%+ real-world macOS automation surface** used by Homebrew Cask, VS Code, Electron apps, CI/developer scripts, and installers:

- **Application Targeting:** `tell application "X" to <stmt>`, multi-line `tell application "X" ... end tell`, `tell application id "com.foo.bar"`, `tell current application`, `using terms from application "X"`.
- **Core Commands:** `activate`, `quit`, `open <alias|POSIX file|list>`, `reopen`, `do script <cmd>`, `launch`, `running` (`application "X" is running`).
- **Standard Additions:** `display dialog ... [with title ...] [buttons {...}] [default button ...] [default answer ...] [giving up after N]`, `display notification ... [with title ...] [subtitle ...] [sound name ...]`, `do shell script <cmd> [with administrator privileges]`, `POSIX path of <path>`, `POSIX file <str>`, `path to <folder> [from user domain]`, `the clipboard`, `set the clipboard to <val>`, `delay <num>`, `current date`, `system attribute <envvar>`, `quoted form of <str>`, `log <val>`.
- **Language Core:** `set <var> to <expr>`, `copy <expr> to <var>`, `get <expr>`, `property <name> : <expr>`, `return <expr>`, `if ... then ... [else if ...] [else ...] end if`, `repeat N times`, `repeat with x in list`, `repeat with i from A to B [by S]`, `repeat while/until`, `exit repeat`, `try ... on error [errMsg] [number errNum] ... end try`, `on run [argv] ... end run`, user handlers `on foo(a, b) ... end foo`, lists `{a, b}`, records `{k:v}`, string concatenation `&`, `count of`, `item N of`, `text items of` (with `AppleScript's text item delimiters`), `as string`/`as integer`/`as number`/`as list`/`as alias`.
- **`System Events` Built-In Target:** `tell application "System Events"` supporting `processes`, `application processes`, `name of every process`, `unix id of process "X"`, `exists process "X"`, `bundle identifier of process "X"`, `frontmost of process "X"` (backed by `appleeventsd` + `sysctl` `KERN_PROC_ALL`), and `keystroke "..." [using {command down, shift down}]` / `key code N` (backed by `CGEventPost` when WindowServer is active).

#### 2.3.4 `/usr/bin/osascript` CLI Parity

Implement `BSD/usr.bin/osascript/osascript.m` supporting:
- `-l <language>` (`AppleScript` default, `JavaScript` for JXA)
- `-e <statement>` (repeatable; multiple `-e` flags joined by `\n`)
- `-s <flags>` (`h` human-readable, `e` errors to stderr, `s` source/recompilable, `o` errors to stdout)
- `-i` (interactive REPL mode)
- Script file argument or `stdin` when neither `-e` nor file is given, plus trailing script arguments forwarded to `on run argv` / `function run(argv)`.

---

### 2.4 `ScriptingBridge.framework` & `.sdef` XML Parser (`/usr/bin/sdef`)

1. **`.sdef` XML Parser (`Frameworks/ScriptingBridge/SBSdefParser.m`):**
   - Uses EdenOS's in-tree `Libraries/libxml2` (`xmlReadMemory` / `xmlReadFile`) to parse Apple's `sdef(5)` schema (`<dictionary>`, `<suite>`, `<class>`, `<class-extension>`, `<property>`, `<element>`, `<command>`, `<direct-parameter>`, `<parameter>`, `<result>`, `<enumeration>`, `<enumerator>`, `<cocoa name="..." key="..."/>`).
   - Locates target dictionaries by reading `OSAScriptingDefinition` from the target bundle's `Info.plist` (under `Contents/Resources/<name>.sdef`), falling back to built-in Standard Suite + System Events `.sdef` definitions.
2. **Dynamic ObjC Proxy Runtime (`SBApplication`, `SBObject`, `SBElementArray`):**
   - `+[SBApplication applicationWithBundleIdentifier:]`, `+[SBApplication applicationWithURL:]`, `+[SBApplication applicationWithProcessIdentifier:]`.
   - `SBObject` holds an `AE` target address + lazy `NSAppleEventDescriptor` (`typeObjectSpecifier` `'obj '`).
   - Overrides `-methodSignatureForSelector:` and `-forwardInvocation:` to map ObjC selectors (e.g. `-windows`, `-documents`, `-setName:`, `-quit`, `-open:`) against the parsed `.sdef` table:
     - Property getter → builds `formPropertyID` specifier and sends `'core'/'getd'` (or returns child `SBObject` for reference properties).
     - Property setter (`setFoo:`) → sends `'core'/'setd'` with `keyAEData`.
     - Element collection (`windows`, `documents`) → returns `SBElementArray` backed by `formAbsolutePosition` (`kAEAll`).
     - Command selector → builds `AppleEvent` with command's 4CC class/id and labeled parameters, sends via `AESendMessage`, and coerces the reply into `NSString`/`NSNumber`/`NSArray`/`NSDictionary`/`NSURL`/`SBObject`.
   - `SBElementArray` supports `objectWithName:`, `objectWithID:`, `objectAtLocation:`, `arrayByApplyingSelector:`, `get`, and `NSFastEnumeration`.
3. **`/usr/bin/sdef` CLI (`BSD/usr.bin/sdef/sdef.m`):**
   - Given a path to an `.app` bundle (or bundle ID), locates and prints its normalized `.sdef` XML to `stdout` (used by developers and `sdp`/tooling).

---

### 2.5 `NSServices` (Services Menu & Context Actions)

1. **Service Discovery (`LaunchServices` + `NSServices` Registry):**
   - Extend bundle indexing (`LSURLSchemes.c` / `NSServicesRegistry.m`) to record each app's `Info.plist` `NSServices` entries: `NSMenuItem.default`, `NSMessage`, `NSPortName`, `NSSendTypes`, `NSReturnTypes`, `NSKeyEquivalent.default`, `NSRequiredContext`.
2. **AppKit Integration (`Frameworks/AppKit/NSApplication+Services.m`):**
   - Implement `servicesMenu`, `setServicesMenu:`, `servicesProvider`, `setServicesProvider:`, `registerServicesMenuSendTypes:returnTypes:`, `validRequestorForSendType:returnType:`, `NSUpdateDynamicServices()`, and `NSPerformService(NSString *itemName, NSPasteboard *pboard)`.
   - Populate the application's `_NSServicesMenu` dynamically when opened, filtering services whose `NSSendTypes` match the first responder's `validRequestorForSendType:returnType:`.
3. **Cross-Process Invocation:**
   - Caller writes selection data to a unique named `NSPasteboard` (`[NSPasteboard pasteboardWithUniqueName]` backed by `P8-DSK-1` `pboard`), then sends an `appleeventsd` XPC service request (`{ op: "perform_service", port_name, message, pboard_name, user_data }`).
   - Target provider app looks up `NSApp.servicesProvider`, invokes `-[provider <NSMessage>:userData:error:]` with the shared `NSPasteboard`, and replies with success or error string; caller reads back `NSReturnTypes` from the same `NSPasteboard` and calls `readSelectionFromPasteboard:`.

---

### 2.6 FREEDOM Policy Compliance (Non-Negotiable)

EdenOS enforces the **FREEDOM** policy across the entire automation stack:

- **Zero TCC Automation Prompts or Denials:** `appleeventsd`, `AE.framework`, `OpenScripting`, `ScriptingBridge`, and `osascript` MUST NEVER check `NSAppleEventsUsageDescription`, `com.apple.security.automation.apple-events`, or any TCC database, and MUST NEVER return `-1743` (`errAEEventNotPermitted`) for automation within the logged-in user's session.
- **`AEDeterminePermissionToAutomateTarget()` Contract:** Immediately returns `noErr` (`0`) whenever the caller's effective UID (`geteuid()`) matches the target's effective UID (or caller is `root`), regardless of `askUserIfNeeded`.
- **Unix UID Isolation Preserved:** `appleeventsd` inspects `xpc_connection_get_euid(peer)` on every incoming request; cross-UID targeting by a non-root process returns `errAEEventNotPermitted` (`-1743`), preserving standard multi-user Unix security without artificial macOS TCC friction.

---

## 3. Upstream-First Evaluation Matrix (STRICTLY ZERO GPL/AGPL)

| Capability | Candidate Upstream / In-Tree Component | Version / Source | License | Dual-Arch (`arm64` + `amd64`) | Verdict & Rationale |
|---|---|---|---|---|---|
| **JXA JS Engine** | In-tree `Frameworks/JavaScriptCore` (`P8-WEB-1`, WebKit `JSCOnly` + `JSCoreObjC.m`) | WebKit `JSCOnly` (already built & landed) | `BSD-2-Clause` + `LGPL-2.1` (dynamic dylib) | Verified `arm64` + `amd64` | **REUSE IN-TREE.** Zero duplicate JS engines; `JSContext`/`JSExport`/ObjC bridge already works on both arches. |
| **`.sdef` XML Parser** | In-tree `Libraries/libxml2` | In-tree `libxml2` | `MIT` | Verified `arm64` + `amd64` | **REUSE IN-TREE.** Full DOM/XPath XML parser already built; zero duplicate XML parsers. |
| **IPC Transport (`appleeventsd`)** | In-tree `P8-APP-2` XPC (`libxpc` / `launchd`) | Landed on `main` | `MPL-2.0` / `APSL-2.0` | Verified `arm64` + `amd64` | **REUSE IN-TREE.** Native Mach/XPC peer connections + `xpc_connection_get_euid()`. |
| **Standard Additions UI & Clipboard** | In-tree `AppKit` (`NSAlert`), `UserNotifications` (`P8-DSK-2`), `pboard` (`P8-DSK-1`) | Landed on `main` | `MPL-2.0` / `MIT` | Verified `arm64` + `amd64` | **REUSE IN-TREE.** Zero duplicate notification/clipboard/dialog daemons. |
| **`AE` / `Carbon` / `ScriptingBridge` Reference** | `darlinghq/darling` (`src/external/darling-corefoundation`, `AE`, `ScriptingBridge`) | `github.com/darlinghq/darling` | **GNU GPL v3.0** | Partial stubs | **REJECT (GPLv3).** Violates EdenOS zero-GPL policy and lacks real `appleeventsd` transport. |
| **Foundation `NSAppleEvent*` / `NSAppleScript`** | `gnustep/libs-base` | `github.com/gnustep/libs-base` | **LGPL-2.0+** (docs GPLv3) | Stubs only | **REJECT.** Minimal stubs without macOS `AE`/`OSA` wire compatibility. |
| **AppleScript Runtime / Parser** | `BushelScript/BushelScript` | `github.com/BushelScript/BushelScript` | **Mixed GPLv3 + MIT** | Swift-only | **REJECT (GPLv3).** Different language, not OSA-compatible. |
| **Appscript (ObjC/Python)** | `iamleeg/appscript` | `github.com/iamleeg/appscript` | **AGPL-3.0-or-later** | Legacy macOS | **REJECT (AGPLv3).** Violates EdenOS zero-AGPL policy. |
| **Appscript (Legacy Python)** | `py-appscript` (SourceForge / xlwings) | Legacy 1.x | Public Domain (parts MIT) | Python-only, relies on Apple's `AE.framework` | **REFERENCE ONLY.** Wraps macOS `AE.framework` rather than implementing it; no C/ObjC runtime. |
| **AppleScript Bytecode Tooling** | `pberba/applescript-tools` | `github.com/pberba/applescript-decompiler` | `MIT` | Python 3.10+ | **REFERENCE ONLY.** Decompiler for `.scpt` malware analysis, not an embeddable C/ObjC OSA engine. |
| **`AE.framework`, `appleeventsd`, `OpenScripting`, `ScriptingBridge`, `NSServices`** | Clean EdenOS implementation over in-tree XPC + JSC + libxml2 + AppKit | Net-new EdenOS | `MPL-2.0` | Native `arm64` + `amd64` | **BUILD CLEAN `MPL-2.0`.** Small, well-specified surface built entirely on landed upstream engines (`JSC`, `libxml2`, `XPC`). |

---

## 4. File-Disjoint Phase 8 Work Packages (`P8-AUTO-1`..`P8-AUTO-3`) & Dual-Arch Verification Gates

### 4.1 Dependency Graph & Non-Overlap Coordination

To guarantee **zero merge conflicts** with existing Roadmap packages:
- **`P8-APPS-1`** owns `LSRegistry.c` UTI/handler-rank upgrades; **`P8-AUTO-1`** isolates URL-scheme preference persistence and `LSOpenURLsWithRole` into a new companion file `Frameworks/CoreServices/LaunchServices/LSURLSchemes.c` (plus header additions) and sequences after `P8-APPS-1` if both are active.
- **`P8-APP-4`** and **`P8-DSK-4`** touch `Frameworks/AppKit/NSWorkspace.m` and `Frameworks/Foundation/NSAppleEventManager.m`; **`P8-AUTO-1`** places AppKit's AppleEvent reception in a dedicated category `Frameworks/AppKit/NSApplication+AppleEvents.m` and provides the canonical `AE.framework` + `appleeventsd` backend that `P8-APP-4`'s `NSWorkspace.m` and `NSAppleEventManager.m` call into (or wires `NSAppleEventManager.m` once `P8-APP-4` lands).
- **`P8-AUTO-1` → `P8-AUTO-2` → `P8-AUTO-3`** are strictly file-disjoint from each other; `P8-AUTO-2` and `P8-AUTO-3` can even run in parallel once `P8-AUTO-1`'s `AE.framework` headers and `appleeventsd` are landed.

### 4.2 Work Package Definitions

#### `P8-AUTO-1`: `AE.framework`, `appleeventsd`, URL-Scheme Deep-Linking & `/usr/bin/open` Single-Instance Handoff
- **Depends on:** `P8-APP-2` (XPC, landed), `P8-APPS-1` (UTI `LSRegistry.c`), `P8-APP-4` (`NSWorkspace.m` / `NSAppleEventManager.m` coordination).
- **File Ownership (Disjoint):**
  - `Frameworks/CoreServices/AE/**` (real `AE.framework` dylib: `AEDataModel.c`, `AEPackObject.c`, `AECoercion.c`, `AEFlatten.c`, `AEXPCClient.c`, `AE.h`, `AEDataModel.h`, `AppleEvents.h`, `Makefile`)
  - `Frameworks/CoreServices/Makefile` (replace `B2-substub.c` AE placeholder with real `AE` subframework build)
  - `Services/appleeventsd/**` (`appleeventsd.c`, `Makefile`, `com.apple.coreservices.appleevents.plist`)
  - `Frameworks/Foundation/NSAppleEventDescriptor.m` (replace `F47HandleHeader` with real `AE.framework` `AEDataStorage` + real `AESendMessage`)
  - `Frameworks/CoreServices/LaunchServices/LSURLSchemes.c` + `LSURLSchemes.h` (`LSCopyDefaultHandlerForURLScheme`, `LSSetDefaultHandlerForURLScheme`, `LSCopyAllHandlersForURLScheme`, `LSOpenURLsWithRole`, `com.apple.launchservices.secure.plist` persistence)
  - `Frameworks/AppKit/NSApplication+AppleEvents.m` (`oapp`/`odoc`/`pdoc`/`quit`/`rapp`/`GURL` default handlers + `application:openURLs:` delegate dispatch + `appleeventsd` `ready` handshake)
  - `BSD/bin/open/open.m` (fix RFC 3986 URI detection, fix stderr fd-close bug, implement `-a`/`-b`/`-n`/`-g`/`-W`/`-F`/`-R`/`-t`/`-e`/`-f`/`--args` over `LSOpenURLsWithRole`)
  - `tools/tests/HB-P8-AUTO-1-ae-urlscheme-gate.sh`
- **Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):**
  1. `AE` unit test: `AECreateDesc`/`AECreateList`/`AECreateAppleEvent`/`AEFlattenDesc`/`AEUnflattenDesc` byte-identical round-trip across `typeBoolean`, `typeSInt32`, `typeIEEE64BitFloatingPoint`, `typeUTF8Text`, `typeUnicodeText`, `typeFileURL`, `typeAEList`, `typeAERecord`, `typeObjectSpecifier`.
  2. `NSAppleEventDescriptor` interop test: `initWithAEDescNoCopy:` wrapping a C `AECreateAppleEvent` succeeds without crashing and round-trips parameters.
  3. **OAuth Deep-Link Single-Instance Gate:** Register a test `.app` claiming `eden-oauth://` via `LSRegisterURL` + `LSSetDefaultHandlerForURLScheme`; cold-launch via `/usr/bin/open "eden-oauth://callback?code=abc123"` → verify queued `GURL` arrives after `applicationDidFinishLaunching:` with exact query string; invoke `/usr/bin/open "eden-oauth://callback?code=xyz789"` a second time → verify **same PID** receives second `GURL` (no duplicate instance spawned).
  4. **File Open & Quit Gate:** `/usr/bin/open -a TestApp /tmp/a.txt /tmp/b.txt` delivers both URLs in a single `odoc` list to the running instance; `/usr/bin/open "mailto:dev@eden.local"` routes to registered `mailto` handler (not treated as a file path); `AESendMessage('aevt'/'quit')` cleanly terminates the test app.
  5. **FREEDOM Gate:** `AEDeterminePermissionToAutomateTarget()` returns `noErr` (`0`) for same-UID target with zero prompts.

#### `P8-AUTO-2`: `OpenScripting` (`OSA`), `JavaScriptCore`-Backed JXA, Practical AppleScript, `NSAppleScript` & `/usr/bin/osascript`
- **Depends on:** `P8-AUTO-1` (`AE.framework` + `appleeventsd`), `P8-WEB-1` (`JavaScriptCore`, landed), `P8-DSK-1` (`pboard`, landed), `P8-DSK-2` (`UserNotifications`, landed).
- **File Ownership (Disjoint):**
  - `Frameworks/OpenScripting/**` (`OpenScripting.h`, `OSAComponent.m`, `JXA/JXARuntime.m`, `JXA/JXAObjCBridge.m`, `JXA/JXAStandardAdditions.m`, `AppleScript/ASLexer.c`, `AppleScript/ASParser.c`, `AppleScript/ASEval.m`, `AppleScript/ASSystemEvents.m`, `Makefile`)
  - `Frameworks/Foundation/NSAppleScript.m` (replace `-1750` stubs with `OpenScripting` OSA calls)
  - `BSD/usr.bin/osascript/**` (`osascript.m`, `Makefile`)
  - `tools/tests/HB-P8-AUTO-2-osascript-jxa-gate.sh`
- **Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):**
  1. **JXA Gate (`osascript -l JavaScript`):** Verify `Application.currentApplication()` + `includeStandardAdditions = true`: `doShellScript("echo hello-jxa")` returns `"hello-jxa"`; `setTheClipboardTo("eden-clip")` + `theClipboard()` round-trips through `pboard`; `displayNotification("Build complete", {withTitle: "EdenOS"})` delivers via `usernoted`; `ObjC.import("Foundation"); $.NSString.stringWithUTF8String("ok").UTF8String` returns `"ok"`.
  2. **Practical AppleScript Gate (`osascript -l AppleScript`):** Execute `do shell script "uname -m"`, `set the clipboard to "as-ok"; the clipboard`, `POSIX path of (path to home folder)`, `if`/`repeat`/`try on error` control flow, `tell application "System Events" to get name of every process`, and `tell application "TestApp" to quit` (verifying `TestApp` receives `'aevt'/'quit'` and exits `0`).
  3. **`NSAppleScript` Cocoa API Gate:** Compile and execute both a script returning an integer/string `NSAppleEventDescriptor` and a syntax-error script returning structured `NSAppleScriptErrorNumber`/`NSAppleScriptErrorMessage`.
  4. **FREEDOM Gate:** All cross-app `osascript` calls succeed without TCC prompts or `-1743` errors.

#### `P8-AUTO-3`: `ScriptingBridge.framework`, `.sdef` XML Parser (`/usr/bin/sdef`) & `NSServices` AppKit Dispatch
- **Depends on:** `P8-AUTO-1` (`AE.framework` + `appleeventsd`), `P8-DSK-1` (`pboard`, landed), in-tree `Libraries/libxml2`.
- **File Ownership (Disjoint):**
  - `Frameworks/ScriptingBridge/**` (`ScriptingBridge.h`, `SBApplication.m`, `SBObject.m`, `SBElementArray.m`, `SBSdefParser.m`, `Makefile`)
  - `BSD/usr.bin/sdef/**` (`sdef.m`, `Makefile`)
  - `Frameworks/AppKit/NSApplication+Services.m` (`servicesMenu`, `setServicesMenu:`, `servicesProvider`, `setServicesProvider:`, `registerServicesMenuSendTypes:returnTypes:`, `validRequestorForSendType:returnType:`, `NSUpdateDynamicServices`, `NSPerformService`)
  - `tools/tests/HB-P8-AUTO-3-sbridge-services-gate.sh`
- **Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG, `FAILS=0`):**
  1. **`.sdef` Parser & `/usr/bin/sdef` Gate:** Parse a test app bundle's `TestApp.sdef` via `Libraries/libxml2` and verify `/usr/bin/sdef /tmp/TestApp.app` outputs valid XML containing its suites, classes, properties, and commands.
  2. **`ScriptingBridge` Dynamic Proxy Gate:** Instantiate `[SBApplication applicationWithBundleIdentifier:@"org.eden.TestApp"]`, read a property (`'core'/'getd'`), set a property (`'core'/'setd'`), enumerate an `SBElementArray` (`windows` / `objectWithName:`), and invoke a custom `.sdef` command over `appleeventsd` — verifying exact round-trip values on both `arm64` and `amd64`.
  3. **`NSServices` Pasteboard Round-Trip Gate:** Register a service provider app with `Info.plist` `NSServices` (`NSMessage: "uppercaseSelection"`, `NSSendTypes: ["public.utf8-plain-text"]`, `NSReturnTypes: ["public.utf8-plain-text"]`); invoke `NSPerformService(@"Uppercase Selection", pboard)` from a second process with `"eden automation"` on `pboard` → verify provider receives the service message, transforms the pasteboard string, and caller reads back `"EDEN AUTOMATION"`.
