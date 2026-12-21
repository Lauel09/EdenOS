# Research Track #27: QuickLook (`QuickLookUI` / `QuickLookThumbnailing`), Dynamic LaunchServices & `UTType` (`lsd` / `lsregister`), and Coordinated Document Architecture (`filecoordinationd` / `NSFileCoordinator` / `NSDocument` Autosave & `NSFileVersion`)

**Status:** Engineering Architecture & Design Memo (Read-Only Research Track #27)  
**Target Tree:** `/Users/ariya/eden-os/EdenOS` (`arm64` + `amd64` dual-arch parity)  
**Policies:** Upstream-First (zero GPL/AGPL, zero duplicate vendoring), EdenOS FREEDOM Policy (zero SIP/Gatekeeper/AMFI/TCC/quarantine blocks), Harmony Design System (`2x` Retina Light + Dark), Strict File-Disjoint Work Packages (`P8-DOC-1`..`P8-DOC-4`)  

---

## Executive Summary

Unmodified macOS productivity apps (`TextEdit`, `Preview`, `Hex Fiend`, `MacVim`, `Skim`, Electron/Chromium apps), AppKit file dialogs (`NSOpenPanel`/`NSSavePanel`), Harmony Atlas (`CoreServices/Filer`), and Stage 26 `FileProvider` cloud mounts all depend on three tightly coupled macOS document subsystems:

1. **Dynamic LaunchServices (`lsd` / `lsregister`) + `UniformTypeIdentifiers` (`UTType`):** Today EdenOS has **four disconnected, partially overlapping implementations** (`CoreServices/lsd/`, `Frameworks/CoreServices/LaunchServices/LSRegistry.c`, legacy ravynOS `LaunchServices.mm`/`UTTypes.mm`, and static-table `Frameworks/UniformTypeIdentifiers/UTType.m`). None of them talk to `lsd` over Mach/XPC, `lsd` never harvests `.app/Contents/Info.plist` bundles or watches `FSEvents`, `UTType` cannot resolve app-exported/imported UTIs, and `NSWorkspace` document/icon/type methods still raise `NSInvalidAbstractInvocation()`.
2. **QuickLook (`QuickLook.framework`, `QuickLookUI.framework`, `QuickLookThumbnailing.framework`, `quicklookd`, `qlmanage`):** Completely absent from `Frameworks/` and `CoreServices/`. Atlas (`Filer.app`) uses a hardcoded extension switch (`FLFileModel.m:83-135`) and has no Spacebar `QLPreviewPanel` or async `QLThumbnailGenerator` thumbnails. Yet EdenOS already possesses almost every rendering engine needed for built-in QuickLook generators (`PDFium`, `ImageIO`/`OpenJPEG`, `FFmpeg`/`AVFoundation`, `WebKit`, `libarchive`, `PlutoSVG`).
3. **Coordinated Document Architecture (`filecoordinationd`, `NSFileCoordinator`, `NSFilePresenter`, `NSDocument` Autosave-in-Place, `NSFileVersion`):** `NSFileCoordinator.m` is single-process only with broken async completion waiting (`edenSaveChanges`/`edenAccommodateDeletion`) and an empty `itemAtURL:didMoveToURL:` stub; `NSFileVersion` and `NSFileManager replaceItemAtURL:` do not exist (even though XNU already implements `exchangedata` and `clonefileat`); `NSDocument` lacks `autosavesInPlace`, `preservesVersions`, `NSFilePresenter` conformance, and atomic swap; and Atlas (`FLFileOps.m`) performs raw uncoordinated renames/moves/deletes.

This memo documents the exact `file:line` audit of the current tree, analyzes Apple's macOS mechanisms and verified SDK ABI from first principles, defines a strictly permissive (zero-GPL/AGPL) upstream-first reuse plan, and specifies four file-disjoint Phase 8 work packages (`P8-DOC-1`..`P8-DOC-4`) with host-vs-guest parity gates on both `arm64` HVF and `amd64` TCG.

---

## 1. Current EdenOS Baseline & Gap Matrix (`file:line` Verified)

### 1.1 LaunchServices & `UniformTypeIdentifiers` (Four-Way Fragmentation)

| Component | Exact Path & Lines | What Works Today | Concrete Gaps & Bugs |
| :--- | :--- | :--- | :--- |
| **`lsd` Daemon** | `CoreServices/lsd/main.c:77-237`, `lsdb.{h,c}` (1,292 LOC), `uti.{h,c}` (862 LOC), `Docs/specs/lsd.md` | Clean-room `BSD-2-Clause` daemon with cycle-safe UTI DAG (`uti.c`), `dyn.a` base32 codec, macOS-precedence handler ranking (`lsdb.c:604-748`), and `LSDB` v1 CRC32 binary snapshot (`lsdb.c:856-967`). | `main.c:77-115` exposes only 5 text-line commands (`PING`, `UTI_EXT`, `CONFORMS`, `HANDLER_UTI`, `HANDLER_URL`) over `/tmp/eden-lsd-%s-%u.sock` (`main.c:218-221`). Zero Mach/XPC services (`com.apple.lsd.mapdb`, `modifydb`, `open`, `openurl`); starts with **0 bundles** (no `Info.plist` directory harvesting); zero `FSEvents` watcher; zero `lsregister` CLI; zero framework clients connect to it. |
| **`CoreServices` Subframework Wiring** | `Frameworks/CoreServices/Makefile:73,120-121`; `Frameworks/CoreServices/LaunchServices/Makefile:5-9` | `CoreServices` re-exports `LaunchServices` with Apple install name `.../LaunchServices.framework/Versions/A/LaunchServices` (`1141.1.0` / `1.0.0`). | `CoreServices/Makefile:73` comments out `#SUBDIR = LaunchServices` and stages an empty `B2-substub.c` placeholder (`lines 120-121`). `LaunchServices/Makefile:5` still lists legacy ravynOS `LaunchServices.mm`, `LSAppRecord.mm`, `UTTypes.mm`, `LSIPC.mm` (`-lsqlite3 -llaunch`), leaving `LSRegistry.c` and `LSIconCache.c` disconnected from the subframework Makefile. |
| **`LSRegistry.c`** | `Frameworks/CoreServices/LaunchServices/LSRegistry.c:1-997` | In-process `.app` bundle scanner (`ls_scan_dir_locked`, `L340-367`), `LSRegisterURL`, `LSCopyItemInfoForURL`, `LSOpenFromURLSpec` via `posix_spawn`. | Flat in-process array persisted as plain-text path list `/var/db/eden-ls-registry.txt` (`L285-336`). Parses ONLY `CFBundleTypeExtensions` (`L229-247`) — ignores `LSItemContentTypes`, `UTExportedTypeDeclarations`, `UTImportedTypeDeclarations`, `CFBundleTypeRole`, `LSHandlerRank`. Ignores `inRoleMask` in `LSCanURLAcceptURL` (`L592`) and `LSCopyApplicationURLsForURL` (`L623`), picks arbitrary index `0` in `LSCopyDefaultApplicationURLForURL` (`L664`). Hardcoded 12-entry `kUTIMap[]` (`L714-728`) and broken 2-rule `UTTypeConformsTo` (`L774-791`) claiming every UTI conforms to `public.item`/`public.data`. Missing `LS*RoleHandlerForContentType`, `LS*HandlerForURLScheme`, `LSApplicationWorkspace`. |
| **Legacy `UTTypes.mm`** | `Frameworks/CoreServices/LaunchServices/UTTypes.mm:1-322` | Queries legacy ravynOS SQLite `types` table. | `UTTypeEqual` dynamic loop has index bug (`CFArrayGetValueAtIndex(allTags1, 0)` instead of `x`, `L63`); `UTTypeCreatePreferredIdentifierForTag` has `// FIXME: create a dynamic type` (`L164, L183`); `UTTypeCopyDeclaration`, `UTTypeCopyDeclaringBundleURL`, `UTTypeCopyDescription` commented out (`L318-320`). |
| **`LSIconCache.c`** | `Frameworks/CoreServices/LaunchServices/LSIconCache.c:1-687` | Solid 4-tier `.app` bundle icon resolver (`Assets.car` via `CoreUI` -> `CFBundleIconFile` via `ImageIO` -> `AppIcon.icns` -> generic fallback) with 64-entry thread-safe LRU cache (`L171-244`), cleanly `dlopen`-decoupled from `CoreGraphics`/`ImageIO`/`CoreUI`. | Resolves only `.app` bundle icons; lacks document-type icons (`CFBundleTypeIconFile`, `UTTypeIconName`, document-badge compositing for UTI types) and is not wired into `NSWorkspace iconForFile:` / `iconForContentType:`. |
| **`UniformTypeIdentifiers`** | `Frameworks/UniformTypeIdentifiers/UTType.m:1-538`, `UTTypeTable.m:1-440` (140 rows), `UTType.h:1-90` | Clean `UTType` class with Apple-compatible `dyn.a` base32 encoder/decoder (`UTType.m:104-216`), `NSSecureCoding`, and 140 static built-in types. | Serves **exclusively** from compiled-in `ut_decl_table` (`UTType.m:73-84`) — zero `lsd` IPC and zero app-declared `UTExportedTypeDeclarations` / `UTImportedTypeDeclarations`. `localizedDescription` (`L286-288`), `version` (`L290-292`), and `referenceURL` (`L294-296`) always return `nil`. `exportedTypeWithIdentifier:conformingToType:` / `importedTypeWithIdentifier:conformingToType:` ignore `parentType` (`L345-359`). Missing `UTAdditions.h` (`NSString`/`NSURL` categories) and `NSItemProvider+UTType.h`. |
| **`NSWorkspace`** | `Frameworks/AppKit/NSWorkspace.m:32-194` | Abstract base class defining selectors. | `iconForFile:` (`L32`), `iconForFileType:` (`L42`), `localizedDescriptionForType:` (`L47`), `type:conformsToType:` (`L62`), `typeOfFile:error:` (`L67`), `openURL:` (`L97`), `absolutePathForAppBundleWithIdentifier:` (`L167`) all call `NSInvalidAbstractInvocation()`. Missing modern `UTType` methods (`iconForContentType:`, `URLForApplicationToOpenContentType:`, `URLsForApplicationsToOpenContentType:`, `URLForApplicationToOpenURL:`). |

### 1.2 QuickLook & Atlas (`Filer.app`) / Panels

| Component | Exact Path & Lines | What Works Today | Concrete Gaps & Bugs |
| :--- | :--- | :--- | :--- |
| **`QuickLook`, `QuickLookUI`, `QuickLookThumbnailing`** | `Frameworks/` (absent) | None (0 files matching `*QuickLook*`). | Entire QuickLook framework triad, `quicklookd` daemon, worker isolation, disk thumbnail cache, and `qlmanage` CLI do not exist. |
| **Atlas (`Filer.app`)** | `CoreServices/Filer/FLFileModel.m:83-135`, `FLBrowserController.m:115-130,663-680,1252-1259`, `FLFileOps.m:54-345` | Working Harmony file browser with `FLInspectorPanel` (`Cmd+I`), `LSOpenCFURLRef` launch (`FLFileOps.m:61`), drag-drop, Trash, and `/Volumes` `statfs` sidebar. | `_classifyKindAndSymbol:` (`FLFileModel.m:83-135`) hardcodes extensions instead of querying `UTType`/`LaunchServices`. Zero `QLThumbnailGenerator` async thumbnails. `FLBrowserController.m:115-130` `keyDown:` has no Spacebar (`keyCode == 49`) `QLPreviewPanel` toggle and no `QLPreviewPanelController` / `QLPreviewPanelDataSource` conformance. |
| **`NSOpenPanel` / `NSSavePanel`** | `Frameworks/AppKit/NSOpenPanel.m:1-147`, `NSSavePanel.m:1-278` | Basic modal & sheet open/save panels with `allowedFileTypes` associated object (`NSSavePanel.m:208-214`). | Missing `allowedContentTypes` (`NSArray<UTType *> *`, macOS 11+ standard), missing UTI-based file filtering, and missing Spacebar / sidebar `QLPreviewView` preview. |

### 1.3 Coordinated Document Architecture (`filecoordinationd`, `NSFileCoordinator`, `NSDocument`, `NSFileVersion`)

| Component | Exact Path & Lines | What Works Today | Concrete Gaps & Bugs |
| :--- | :--- | :--- | :--- |
| **`filecoordinationd`** | `CoreServices/` (absent) | None. | No cross-process file coordination daemon exists. |
| **`NSFileCoordinator` / `NSFilePresenter`** | `Frameworks/Foundation/NSFileCoordinator.m:1-373`, `Headers/Foundation/NSFileCoordinator.h`, `Headers/Foundation/NSFilePresenter.h` | Single-process recursive lock (`gAccessLock`, `L26`) and in-process `gPresenters` list (`L27-28`); full `NSFilePresenter` protocol header. | **Single-process only** (zero Mach/XPC arbitration across apps). **Bug 1:** `edenSaveChanges` (`L101-118`) and `edenAccommodateDeletion` (`L121-138`) immediately execute `done = YES; [condition signal];` right after calling the async presenter method, bypassing completion-handler synchronization! **Bug 2:** `itemAtURL:willMoveToURL:` (`L342-358`) prematurely delivers `presentedItemDidMoveToURL:` while `itemAtURL:didMoveToURL:` (`L360-361`) is an empty no-op. **Bug 3:** `cancel` (`L371`) only sets `_isCancelled = YES`; `outError` is always `nil`; zero `FileProvider` materialization hook. |
| **`NSFileVersion`** | `Frameworks/Foundation/` (absent; forward-declared in `NSFilePresenter.h:4,23-25,30-32`) | Forward declaration only. | Entire `NSFileVersion` class and local document revision store (`/.DocumentRevisions-V100` / per-user store) are missing. |
| **`NSFileManager` Atomic Replace & XNU Syscalls** | `Kernel/xnu/bsd/kern/syscalls.master:324,733,822`, `vfs_syscalls.c:7722-8020,9823-9935`; `Frameworks/Foundation/NSFileManager.m` | XNU kernel **already implements** `exchangedata` (syscall 223), `clonefileat` (syscall 462), and `fclonefileat` (syscall 517). | `NSFileManager` has **zero** `replaceItemAtURL:withItemAtURL:backupItemName:options:resultingItemURL:error:` and zero `URLForDirectory:NSItemReplacementDirectory:...` support. |
| **`NSDocument` / `NSDocumentController`** | `Frameworks/AppKit/NSDocument.m:1-1155`, `NSDocumentController.m:1-515` | Basic Cocotron open/save/undo/recent-documents lifecycle. | `hasUnautosavedChanges` (`NSDocument.m:286`), `NSChangeReadOtherContents`/`NSChangeAutosaved` (`L394-396`), `autosaveDocumentWithDelegate:...` (`L522-528`), `setAutosavingDelay:` (`NSDocumentController.m:142-145`), and `reopenDocumentForURL:...` (`NSDocumentController.m:345-348`) all call `NSUnimplementedMethod()`. Zero `+autosavesInPlace`, zero `+preservesVersions`, zero `NSFilePresenter` conformance, zero `NSFileCoordinator` wrapping; `writeSafelyToURL:` (`NSDocument.m:495-504`) writes directly in place without atomic temp-file swap. `NSDocumentController.m:126-140,213-220` matches only `CFBundleTypeExtensions`, ignoring `LSItemContentTypes`/`UTType`. |
| **Atlas (`Filer.app`) File Ops** | `CoreServices/Filer/FLFileOps.m:97-127,216-291,314-345` | Works for single-app local filesystem edits. | `renameItemAtPath:`, `pasteItemsIntoDirectory:`, `moveItemToTrash:`, and `copyDroppedURLs:` call raw `NSFileManager` without `NSFileCoordinator`, so open documents in other apps never receive `presentedItemDidMoveToURL:` or `accommodatePresentedItemDeletionWithCompletionHandler:`. |

---

## 2. Apple/macOS Architecture Deep-Dive (First Principles)

### 2.1 Verified Host macOS SDK ABI & Framework Install Names

Verified directly against `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk` TBDs and headers:

| Framework | Apple `LC_ID_DYLIB` Install Name | `current-version` / `compat` | Primary Public Classes / Symbols |
| :--- | :--- | :--- | :--- |
| `LaunchServices` | `/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/LaunchServices` | `1141.1` / `1.0.0` | `LSRegisterURL`, `LSCanURLAcceptURL`, `LSCopyDefaultRoleHandlerForContentType`, `LSCopyAllRoleHandlersForContentType`, `LSSetDefaultRoleHandlerForContentType`, `LSCopyDefaultHandlerForURLScheme`, `LSSetDefaultHandlerForURLScheme`, `LSCopyDefaultApplicationURLForURL`, `LSCopyApplicationURLsForURL`, `LSCopyApplicationURLsForBundleIdentifier`, `LSCopyItemInfoForURL`, `LSOpenCFURLRef`, `LSOpenFromURLSpec`, `LSApplicationWorkspace`, `UTType*` C API |
| `UniformTypeIdentifiers` | `/System/Library/Frameworks/UniformTypeIdentifiers.framework/Versions/A/UniformTypeIdentifiers` | `709` / `1.0.0` | `UTType`, `UTTagClassFilenameExtension`, `UTTagClassMIMEType`, `UTType*` constants, `NSString (UTAdditions)`, `NSURL (UTAdditions)`, `NSItemProvider (UTType)` |
| `QuickLook` | `/System/Library/Frameworks/QuickLook.framework/Versions/A/QuickLook` | `0` / `1.0.0` | `QLThumbnailImageCreate`, `QLThumbnailRequest*`, `QLPreviewRequest*`, `kQLThumbnailOptionIconModeKey`, `kQLThumbnailOptionScaleFactorKey` |
| `QuickLookThumbnailing` | `/System/Library/Frameworks/QuickLookThumbnailing.framework/Versions/A/QuickLookThumbnailing` | `0` / `1.0.0` | `QLThumbnailGenerator`, `QLThumbnailGenerationRequest`, `QLThumbnailRepresentation`, `QLThumbnailProvider`, `QLFileThumbnailRequest`, `QLThumbnailReply` |
| `QuickLookUI` | `/System/Library/Frameworks/QuickLookUI.framework/Versions/A/QuickLookUI` | `0` / `1.0.0` | `QLPreviewPanel`, `QLPreviewPanelDataSource`, `QLPreviewPanelDelegate`, `NSObject (QLPreviewPanelController)`, `QLPreviewItem`, `NSURL (QLPreviewConvenienceAdditions)`, `QLPreviewView`, `QLPreviewProvider`, `QLPreviewReply`, `QLFilePreviewRequest`, `QLPreviewingController` |

---

### 2.2 Dynamic LaunchServices (`lsd` / `lsregister`) & `UniformTypeIdentifiers`

#### 2.2.1 End-to-End Architecture

```
  .app / .appex / .qlgenerator bundles on disk
  (/Applications, /System/Applications, /System/Library/CoreServices, ~/Applications)
                        │
        startup scan + FSEvents (P8-FS-3 fseventsd) + lsregister CLI
                        ▼
  ┌─────────────────────────────────────────────────────────────────────┐
  │  /usr/libexec/lsd  (LaunchDaemon + per-user LaunchAgent)            │
  │  Mach/XPC Services (via P8-APP-2 libxpc):                           │
  │   • com.apple.lsd.mapdb     (read-only snapshot / UTI / query)      │
  │   • com.apple.lsd.modifydb  (register, unregister, set-default)     │
  │   • com.apple.lsd.open      (bundle/document launch + AE handoff)   │
  │   • com.apple.lsd.openurl   (URL scheme dispatch + AE kAEGetURL)    │
  │  Storage: SQLite3 WAL (/var/db/lsd/lsd.sqlite & ~/Library/Caches/   │
  │           com.apple.LaunchServices/lsd-user.sqlite) +               │
  │           read-only mmap binary snapshot (generation-stamped)       │
  └───────────────────┬─────────────────────────────────────────────────┘
                      │ XPC + zero-copy mmap read path
        ┌─────────────┼──────────────────────┬──────────────────┐
        ▼             ▼                      ▼                  ▼
  LaunchServices  UniformTypeIdentifiers  NSWorkspace      AppleEvents (P8-AUTO)
  (C + ObjC API)  (UTType + UTAdditions)  (AppKit)         (kAEOpenDocuments /
                                                            kAEGetURL)
```

#### 2.2.2 `Info.plist` Harvesting Rules
When `lsd` scans or `LSRegisterURL` registers a bundle (`.app`, `.appex`, `.qlgenerator`, `.framework`), it parses `Contents/Info.plist` (or `Info.plist` for flat bundles):
- **Identity & Flags:** `CFBundleIdentifier`, `CFBundleName`, `CFBundleDisplayName`, `CFBundleExecutable`, `CFBundleVersion`, `CFBundleShortVersionString`, `CFBundlePackageType`, `CFBundleSignature`, `LSUIElement`, `LSBackgroundOnly`, `CFBundleIconName`, `CFBundleIconFile`.
- **UTI Declarations:**
  - `UTExportedTypeDeclarations` (authoritative — owned by the declaring bundle; overrides imported declarations for the same UTI).
  - `UTImportedTypeDeclarations` (advisory — used only when no built-in or exported declaration exists, or merged for missing tags).
  - Fields extracted per UTI: `UTTypeIdentifier`, `UTTypeDescription`, `UTTypeConformsTo` (string or array of strings), `UTTypeTagSpecification` (`public.filename-extension`, `public.mime-type`, `com.apple.ostype`, `com.apple.nspboard-type`), `UTTypeVersion`, `UTTypeReferenceURL`, `UTTypeIconName` / `UTTypeIconFile`.
- **Document Types (`CFBundleDocumentTypes`):**
  - `LSItemContentTypes` (preferred modern array of UTIs) AND legacy `CFBundleTypeExtensions` / `CFBundleTypeMIMETypes` / `CFBundleTypeOSTypes` (mapped to UTIs via the UTI registry so legacy apps work identically).
  - `CFBundleTypeRole` (`Editor` = `0x4`, `Viewer` = `0x2`, `Shell` = `0x8`, `None` = `0x1`).
  - `LSHandlerRank` (`Owner` = 3, `Default` = 2, `Alternate` = 1, `None` = 0; default is `Default` if omitted).
  - `CFBundleTypeIconFile` / `CFBundleTypeName` / `LSTypeIsPackage`.
- **URL Schemes (`CFBundleURLTypes`):** `CFBundleURLSchemes`, `CFBundleTypeRole`, `LSHandlerRank`.
- **App Extensions (`NSExtension`):** `NSExtensionPointIdentifier` (`com.apple.quicklook.preview`, `com.apple.quicklook.thumbnail`, `com.apple.fileprovider-nonui`, etc.) and `NSExtensionAttributes.QLSupportedContentTypes` — allowing `quicklookd` and `fileproviderd` to discover plugins via `lsd` with zero duplicate filesystem scanning!

#### 2.2.3 UTI Conformance DAG & `dyn.*` Dynamic Tag Codec
- **Case-insensitivity:** All UTI identifiers and filename extensions compare ASCII case-insensitively (`UTTypeEqual`).
- **DAG Traversal:** Cycle-safe BFS over `conforms_to` edges from `uti` to `ancestor`. Reflexive (`conformsTo(X, X) == true`). Shortest edge distance `d(uti, ancestor)` drives handler specificity ranking (direct UTI match `d=0` beats parent `d=1`, e.g., `com.adobe.pdf` handler beats `public.data` handler).
- **Dynamic UTIs (`dyn.a...`):** When a tag (extension or MIME type) has no declared UTI matching the optional `conformingToType:` constraint, synthesize an Apple-identical dynamic UTI:
  - Alphabet (32 chars, omitting `i, j, l, o`): `abcdefghkmnpqrstuvwxyz0123456789`.
  - Payload: `"?0=<parent_code>:<class_key>=<tag>"` (or `"<class_key>=<tag>"` when parent is absent), encoded as 5-bit base32 prefixed with `"dyn.a"`.
  - Standard Apple short parent codes (already verified in `UTType.m:149-166`): `public.data`=`"6"`, `public.text`=`"7"`, `public.plain-text`=`"8"`, `public.utf16-plain-text`=`"9"`, `public.image`=`"B"`, `public.video`=`"C"`, `public.audio`=`"D"`, `public.directory`=`"E"`, `public.folder`=`"F"`, `com.apple.package`=`"10"`, `public.url`=`"11"`, `public.utf16-external-plain-text`=`"12"`, `public.content`=`"13"`.
  - Tag class keys: `public.filename-extension`=`"1"`, `public.mime-type`=`"3"`, `com.apple.ostype`=`"4"`, `com.apple.nspboard-type`=`"5"`.
  - Dynamic UTIs decode losslessly for `tags`, `preferredFilenameExtension`, `preferredMIMEType`, and `conformsToType:` (via decoded parent).
- **UniformTypeIdentifiers Synchronization:** `UTType` queries `lsd`'s read-only mapped snapshot (falling back to the compiled-in 140-type `ut_decl_table` during early boot before `lsd` starts). `localizedDescription`, `version`, `referenceURL`, and `exportedTypeWithIdentifier:conformingToType:` / `importedTypeWithIdentifier:conformingToType:` resolve against both built-ins and dynamically harvested bundle declarations. `UTAdditions` (`NSString` & `NSURL` categories) appends the preferred extension when the existing extension does not conform to `contentType`.

#### 2.2.4 Default-Handler Ranking & `lsregister` CLI
Handler resolution (`LSCopyDefaultRoleHandlerForContentType`, `LSCopyAllRoleHandlersForContentType`, `LSCopyDefaultHandlerForURLScheme`) follows strict macOS precedence (already prototyped in `CoreServices/lsd/lsdb.c`):
1. Explicit per-user override (`LSHandlers` persisted in `lsd-user.sqlite` via `LSSetDefaultRoleHandlerForContentType` / `LSSetDefaultHandlerForURLScheme`, also mirrored to `com.apple.LaunchServices.secure.plist` for third-party tool compatibility).
2. UTI conformance specificity (minimum BFS distance `d` in the UTI DAG).
3. `LSHandlerRank` (`Owner` > `Default` > `Alternate`; `None` excluded from default selection).
4. Role specificity (`Editor` > `Viewer` > `Shell` when `kLSRolesAll`).
5. Highest `CFBundleVersion` (numeric dotted-tuple compare).
6. Domain priority (`/Applications` > `/System/Applications` > `~/Applications` > `/System/Library/CoreServices` > other).

**`/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/LaunchServices.framework/Versions/A/Support/lsregister`** (symlinked to `/usr/bin/lsregister` for convenience):
- `-dump`: Prints registered bundles, UTIs, document roles, URL schemes, and user overrides.
- `-f <path>` / `-u <path>`: Force-register or unregister a bundle.
- `-r`: Recursive directory registration.
- `-kill -r -domain local -domain system -domain user`: Resets and rebuilds the SQLite registry cleanly.
- `-seed`: Re-seeds standard Apple core UTIs + system app domains.

**Cross-Memo Composition (`P8-AUTO` AppleEvents & `P8-FS-3` FSEvents):**
- `LSOpenFromURLSpec` / `NSWorkspace openURL:` resolves the target bundle via `lsd` (`com.apple.lsd.open` / `openurl`), spawns it if not running, and delegates single-instance `kAEOpenDocuments` (`'odoc'`) / `kAEGetURL` (`'GURL'`) delivery to `P8-AUTO-1`'s `appleeventsd` (zero duplicated AppleEvent transport).
- `lsd` subscribes to `P8-FS-3`'s `fseventsd` on `/Applications`, `/System/Applications`, `/System/Library/CoreServices`, and `~/Applications` to automatically register/unregister `.app` bundles when Atlas drag-installs or trashes an app.

---

### 2.3 QuickLook (`QuickLook`, `QuickLookUI`, `QuickLookThumbnailing`, `quicklookd`, `qlmanage`)

#### 2.3.1 Process Isolation & Data Flow

```
  Atlas (Filer.app) / NSOpenPanel / Third-Party App
    │                                         │
    │ QLPreviewPanel (Spacebar)               │ QLThumbnailGenerator.sharedGenerator
    │ QLPreviewView                           │ (async thumbnail requests)
    ▼                                         ▼
  QuickLookUI.framework               QuickLookThumbnailing.framework
    │                                         │
    └──────────────────┬──────────────────────┘
                       │ P8-APP-2 XPC (com.apple.quicklook / com.apple.quicklook.ThumbnailsAgent)
                       ▼
  ┌─────────────────────────────────────────────────────────────────────┐
  │  /usr/libexec/quicklookd  (per-user LaunchAgent)                    │
  │  • Disk + Memory Thumbnail Cache (SQLite3 WAL + blob dir)           │
  │    ~/Library/Caches/com.apple.QuickLook.thumbnailcache/             │
  │  • Generator Router (queries lsd UTI conformance DAG):              │
  │    1. Registered 3rd-party QLPreviewProvider / QLThumbnailProvider  │
  │    2. Legacy .qlgenerator CFPlugIn bundles                          │
  │    3. Built-in EdenOS generators (PDF, Image, Media, Web, Archive,  │
  │       Code/Text, Folder/Bundle)                                     │
  │  • Ephemeral Worker Pool Supervision (/usr/libexec/quicklookd-worker)│
  └───────────────────┬─────────────────────────────────────────────────┘
                      │ XPC + IOSurface / mach_vm shared memory
                      ▼
  ┌─────────────────────────────────────────────────────────────────────┐
  │  /usr/libexec/quicklookd-worker (crash-isolated child process)      │
  │  • RLIMIT_AS = 512 MiB, RLIMIT_CPU = 10s, watchdog = 8s             │
  │  • Corrupt PDF / malformed JPEG / broken MP4 crashes ONLY worker;   │
  │    quicklookd detects SIGSEGV/SIGABRT/timeout, blacklists bad       │
  │    (dev, ino, mtime) for 60s, and returns clean UTI icon fallback.  │
  └─────────────────────────────────────────────────────────────────────┘
```

#### 2.3.2 `QuickLookUI`: Responder-Chain Arbitration & HUD Chrome
- **`QLPreviewPanel : NSPanel`** (singleton via `+sharedPreviewPanel`, existence check `+sharedPreviewPanelExists`):
  - **Responder-Chain Walk:** Whenever the key window or first responder changes (and on `orderFront:` / `updateController`), `QLPreviewPanel` walks `[mainWindow firstResponder]` up `nextResponder` -> `window` -> `windowController` -> `window.delegate` -> `NSApp` -> `NSApp.delegate`, calling `-[obj acceptsPreviewPanelControl:panel]`.
  - When a new controller accepts control: calls `-[oldController endPreviewPanelControl:panel]`, updates `currentController`, calls `-[newController beginPreviewPanelControl:panel]` (where the controller sets `panel.dataSource` and `panel.delegate`), and calls `reloadData`.
  - **Keyboard & Navigation:** Spacebar (`keyCode == 49`) or Escape closes the panel; Left/Right arrows step `currentPreviewItemIndex` when `numberOfPreviewItemsInPreviewPanel:` > 1; Up/Down/unhandled keys forward to `-[delegate previewPanel:handleEvent:]` so Atlas can move selection in the file list while the preview panel stays open and updates live!
  - **Zoom Transition & Fullscreen:** Queries `-[delegate previewPanel:sourceFrameOnScreenForPreviewItem:]` and `transitionImageForPreviewItem:contentRect:` for smooth panel open/close; supports `enterFullScreenMode:withOptions:` / `exitFullScreenModeWithOptions:`.
  - **`QLPreviewItem` Protocol:** `previewItemURL` (required), `previewItemTitle` (optional), `previewItemDisplayState` (optional). `NSURL (QLPreviewConvenienceAdditions)` conforms to `QLPreviewItem` out of the box (`previewItemURL` returns `self`, `previewItemTitle` returns `lastPathComponent`).
- **`QLPreviewView : NSView`:** Embeddable preview widget (`initWithFrame:style:` with `QLPreviewViewStyleNormal` / `QLPreviewViewStyleCompact`) used inside `NSOpenPanel` and Atlas's `FLInspectorPanel`.
- **Harmony Design System HUD Chrome (`P8-HARM`):**
  - Uses AppKit + SkyLight semantic `NSAppearance` tokens (Light + Dark), crisp `2x` Retina typography, vector system symbols (Open With, Share/Reveal, Fullscreen, Prev/Next), and original Harmony window controls (no Apple traffic-light clones).
  - Respects Harmony's opt-in backdrop blur setting (clean translucent/elevated surface token by default for 60 Hz efficiency; frosted vibrancy when backdrop blur is enabled).

#### 2.3.3 `QuickLookThumbnailing`: Progressive Delivery, Retina Scaling & Caching
- **`QLThumbnailGenerator.sharedGenerator`:**
  - `generateRepresentationsForRequest:updateHandler:` delivers progressive representations (`QLThumbnailRepresentationTypeIcon` immediately from `LSIconCache` -> `LowQualityThumbnail` if fast-embedded EXIF/preview exists -> `Thumbnail` from `quicklookd-worker`).
  - `generateBestRepresentationForRequest:completionHandler:` delivers the highest-quality matching representation.
  - `cancelRequest:` cancels in-flight XPC work cleanly (critical when scrolling fast in Atlas Icon View).
- **`QLThumbnailGenerationRequest`:** Carries `fileAtURL`, `size` (points), `scale` (`2.0` on Retina), `representationTypes`, `minimumDimension`, `iconMode` (draws subtle page curl/frame + UTI badge on document thumbnails), and optional `contentType` (`UTType *`).
- **Disk & Memory Cache (`quicklookd`):**
  - Cache key: `(st_dev, st_ino, mtime_sec, mtime_nsec, file_size, bucket_px, scale_x100, icon_mode, content_type_id)` where `bucket_px` quantizes requests to `{64, 128, 256, 512}` px to maximize hit rate.
  - Metadata in `SQLite3` WAL (`thumbnails.sqlite`) with LRU eviction (default 256 MiB cap); compressed RGBA/PNG or raw BGRA8 blobs in sharded subdirectories, transferred to clients via `IOSurface` (or `mach_vm` shared memory) to avoid copying megabytes over XPC.

#### 2.3.4 Multi-Format Built-In Generators (100% In-Tree Upstream Reuse)

| File Category (UTI Subtree) | Built-In Generator Engine | Reuse Source in EdenOS | Thumbnail Strategy | Full Preview (`QLPreviewPanel`) |
| :--- | :--- | :--- | :--- | :--- |
| **PDF** (`com.adobe.pdf`) | **PDFium** (`libpdfium.dylib`) | `contrib/pdfium` (`P8-IMG-1`, `BSD-3-Clause`/`Apache-2.0`) | Render page 0 via `FPDF_RenderPageBitmap` at target `bucket_px` | Multi-page scrollable `PDFView` / page-strip canvas with zoom & text selection |
| **Raster Images** (`public.image`: PNG, JPEG, GIF, TIFF, WebP, AVIF, JP2, EXR, ICNS, BMP) | **ImageIO** (`CGImageSourceCreateThumbnailAtIndex`) | `Frameworks/ImageIO` + `contrib/openjpeg` + `libjpeg-turbo` (`P8-IMG-2`) | Fast subsampled IDCT / embedded EXIF thumbnail decode | Zoomable `NSImageView` with pixel dimensions & color profile info in HUD |
| **Vector Graphics** (`public.svg-image`) | **PlutoSVG** | `Libraries/PlutoSVG` (`MIT`) | Rasterize SVG to RGBA bitmap at exact `2x` size | Crisp resolution-independent rasterization |
| **Audio & Video** (`public.audiovisual-content`: MP4, MOV, MKV, WebM, MP3, FLAC, AAC, WAV) | **FFmpeg** (`libavformat`/`libavcodec`/`libswscale`) / `AVFoundation` | `P8-MEDIA-3` (`FFmpeg n7.1.2` + `dav1d`) | Seek to 10% duration (or cover art atom for audio), decode 1 keyframe | Inline playback scrubber (play/pause, timeline, mute) backed by `AVPlayer` |
| **HTML / RTF / Markdown** (`public.html`, `public.rtf`, `net.daringfireball.markdown`) | **WebKit** (`WKWebView` / offline sandboxed load, network disabled) or `NSAttributedString` | `Frameworks/WebKit` (`P8-WEB`) | Offscreen snapshot of top viewport | Sandboxed read-only rendered document view (no external network fetches) |
| **Source Code & Structured Text** (`public.source-code`, `public.json`, `public.xml`, `com.apple.property-list`, `public.plain-text`) | **`tree-sitter`** (`MIT`) + built-in light/dark token palette | New tiny C library (`contrib/tree-sitter`, `MIT`) | First 30 lines rendered on crisp paper-card miniature | Scrollable monospace (`Menlo`/`SF Mono`) syntax-highlighted view with line numbers |
| **Archives** (`public.archive`: ZIP, TAR, GZ, BZ2, XZ, 7z, CPIO) | **`libarchive`** | `contrib/libarchive` (`BSD-2-Clause`, already in tree!) | Archive badge + entry count | Tree/list summary of archive entries, compressed/uncompressed sizes, total count |
| **Folders / Bundles / Generic** (`public.folder`, `com.apple.application-bundle`, fallback) | `LSIconCache` + `stat()`/`lsd` | `LSIconCache.c` + `lsd` | Bundle `Assets.car`/`.icns` or UTI icon | Large `2x` icon + kind, size, item count, modified date, default app |

---

### 2.4 Coordinated Document Architecture (`filecoordinationd`, `NSFileCoordinator`, `NSDocument`, `NSFileVersion`)

#### 2.4.1 `filecoordinationd` Global Claim Arbitration State Machine

`filecoordinationd` runs as a per-user `LaunchAgent` (and root `LaunchDaemon` for system-domain files) publishing Mach service `com.apple.FileCoordination` over `P8-APP-2` XPC:

1. **Canonical Path & Node Indexing:** Each claim targets a canonicalized path AND its `(st_dev, st_ino)` (when the file exists). Claims are indexed in a prefix trie so a write/move/delete claim on `/Users/a/Docs` automatically conflicts with any claim or presenter on `/Users/a/Docs/report.txt`.
2. **Claim Compatibility Matrix:**
   - `Read` vs `Read`: **Compatible** (concurrent readers allowed unless a pending `Write` is queued ahead for fairness — writer-starvation prevention).
   - `Read` vs `Write` or `Write` vs `Write`: **Incompatible** (FIFO queued).
   - **Re-entrancy (`purposeIdentifier`):** Two claims sharing the same `purposeIdentifier` (e.g., an app's own `NSDocument` coordinator calling a helper coordinator with the same purpose ID) are **non-blocking** against each other and do not ask their own `NSFilePresenter` to relinquish.
3. **Deadlock Detection & Timeouts:**
   - `filecoordinationd` maintains a directed wait-for graph `ClientA -> ClaimB -> OwnerClientC`. Before enqueuing a blocked claim, cycle detection runs; if a cycle is detected, the newer claim is immediately failed with `NSCocoaErrorDomain` (`NSFileReadUnknownError` / `NSFileWriteUnknownError`) rather than hanging forever.
   - Every presenter RPC (`relinquish`, `saveChanges`, `accommodateDeletion`) has a 30-second watchdog timeout; if a presenter process crashes, `xpc_connection_set_event_handler` (`XPC_ERROR_CONNECTION_INVALID`) immediately revokes all its active claims and unregisters its presenters so no file is ever wedged.
4. **Exact macOS Presenter Callback Ordering:**
   - **Read Claim (without `NSFileCoordinatorReadingWithoutChanges`):**
     1. If target resides in a Stage 26 `FileProvider` domain (`~/Library/CloudStorage/*`) and is a dataless placeholder (and `ImmediatelyAvailableMetadataOnly` is NOT set), `filecoordinationd` invokes `fileproviderd` XPC `materialize(url)` before granting the claim.
     2. For each matching remote/local `NSFilePresenter` (excluding the claim's own presenter): send `relinquishPresentedItemToReader:` -> wait for presenter's `reacquirer` registration -> send `savePresentedItemChangesWithCompletionHandler:` -> wait for completion handler (fixing the current `NSFileCoordinator.m:109-112` bug!).
     3. Grant claim to reader; execute `reader(newURL)` block.
     4. Release claim; invoke deferred `reacquirer()` on relinquished presenters.
   - **Write Claim (including `ForMoving`, `ForReplacing`, `ForDeleting`):**
     1. For each matching presenter: send `relinquishPresentedItemToWriter:` -> wait for `reacquirer` registration.
     2. If `ForDeleting`: send `accommodatePresentedItemDeletionWithCompletionHandler:` -> wait for completion handler; if presenter returns an `NSError`, abort claim and propagate error to caller!
     3. Grant claim to writer; execute `writer(newURL)` block.
     4. If writer calls `itemAtURL:willMoveToURL:` followed by filesystem move and `itemAtURL:didMoveToURL:`: `filecoordinationd` updates the presenter's tracked URL in the trie and delivers `presentedItemDidMoveToURL:newURL` **only after `didMoveToURL:`** (fixing the premature delivery bug in `NSFileCoordinator.m:342-361`!).
     5. Release claim; invoke `reacquirer()` on presenters, followed by `presentedItemDidChange` (for content writes); if inside a `FileProvider` mount, notify `fileproviderd` of dirty write-back.

#### 2.4.2 Atomic Crash-Safe Saves (`NSFileManager replaceItemAtURL:`)
`-[NSFileManager replaceItemAtURL:withItemAtURL:backupItemName:options:resultingItemURL:error:]` uses XNU's already-present syscalls:
1. Ensure `newItemURL` is on the same filesystem as `originalItemURL` (if cross-device, copy into a sibling `.eden-replace-XXXXXX` staging directory via `URLForDirectory:NSItemReplacementDirectory:...`).
2. `fsync()` the staged file descriptor (and directory entries for packages).
3. Copy preserved metadata (POSIX mode, xattrs, creation date) from `originalItemURL` to `newItemURL` unless `NSFileManagerItemReplacementWithoutDeletingBackupItem` specifies otherwise.
4. **Atomic Swap:**
   - On HFS+ volumes: call XNU `exchangedata(orig, new, 0)` (syscall 223, `vfs_syscalls.c:9823`) — atomically swaps file data while preserving the original inode/file ID so open file descriptors and bookmarks remain valid!
   - On APFS / `EdenFUSE` / `IOVirtIOFS` / `tmpfs` (where `exchangedata` returns `ENOTSUP`): fall back to `rename(new, orig)` (with optional `clonefileat` CoW backup when `backupItemName != nil`).
5. `fsync()` parent directory; remove or keep backup per `options`.

#### 2.4.3 `NSDocument` Autosave-in-Place & `NSFileVersion` Local Revision Store
- **`NSDocument` Modern Lifecycle:**
  - Conforms to `<NSFilePresenter>`; automatically registers with `[NSFileCoordinator addFilePresenter:self]` when `fileURL != nil` and unregisters on `close`/`dealloc`.
  - `+ (BOOL)autosavesInPlace` (default `NO` for legacy subclass compat; subclasses like `TextEdit` override to `YES`) and `+ (BOOL)preservesVersions` (defaults to `[self autosavesInPlace]`).
  - `updateChangeCount:` properly tracks `NSChangeDone`, `NSChangeUndone`, `NSChangeRedone`, `NSChangeCleared`, `NSChangeAutosaved` (clears `hasUnautosavedChanges` without clearing `isDocumentEdited` when `autosavesInPlace == NO`, or clears both when `autosavesInPlace == YES`), and `NSChangeReadOtherContents`.
  - `NSDocumentController.autosavingDelay` (default 15.0s) drives a debounced `NSTimer` that invokes `autosaveWithImplicitCancellability:completionHandler:` wrapped in `NSFileCoordinator` (`coordinateWritingItemAtURL:options:NSFileCoordinatorWritingForReplacing`).
  - `writeSafelyToURL:ofType:forSaveOperation:error:` stages to `NSItemReplacementDirectory`, archives a pre-overwrite `NSFileVersion` when `preservesVersions == YES`, and commits atomically via `NSFileManager replaceItemAtURL:`.
  - Live external change handling: `presentedItemDidMoveToURL:` updates `self.fileURL` and window title bar live when Atlas renames/moves an open document; `presentedItemDidChange` reloads cleanly when unedited or flags conflict when dirty; `accommodatePresentedItemDeletionWithCompletionHandler:` closes or marks untitled cleanly.
- **`NSFileVersion` Local Version Store:**
  - Stored in per-user `~/Library/Application Support/EdenOS/DocumentRevisions/` (or volume-local `.DocumentRevisions-V100/` when writable) managed via `filecoordinationd` XPC + `SQLite3` WAL (`revisions.sqlite`).
  - Revision blobs stored content-addressed (SHA-256 via in-tree OpenSSL `libcrypto`) using XNU `clonefileat()` CoW clones where supported (zero extra disk blocks on APFS!) or `zlib`-compressed blobs on HFS+/tmpfs.
  - Full public API: `+currentVersionOfItemAtURL:`, `+otherVersionsOfItemAtURL:`, `+unresolvedConflictVersionsOfItemAtURL:`, `+versionOfItemAtURL:forPersistentIdentifier:`, `+addVersionOfItemAtURL:withContentsOfURL:options:error:`, `+temporaryDirectoryURLForNewVersionOfItemAtURL:`, `-replaceItemAtURL:options:error:`, `-removeAndReturnError:`, `+removeOtherVersionsOfItemAtURL:error:`.
  - Stage 26 `FileProvider` conflict versions register directly as `isConflict = YES`, `isResolved = NO` entries and notify active presenters via `presentedItemDidGainVersion:`.

---

## 3. Upstream-First Library & Reuse Evaluation (Dual-Arch `arm64` + `amd64`, Permissive Licenses Only)

### 3.1 Reuse & Upstream Selection Matrix

| Subsystem Component | Selected Implementation / Upstream | License | Already in EdenOS? | Dual-Arch (`arm64`+`amd64`) | Rationale & Rejected Alternatives |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **`lsd` Persistent Registry, Thumbnail Cache Index, `NSFileVersion` Metadata** | **`SQLite3 3.46.0`** (`contrib/sqlite3`) | Public Domain | **YES** | Verified | Reuse in-tree `libsqlite3.dylib` in WAL mode. Zero new deps. |
| **QuickLook PDF Generator** | **`PDFium`** (`contrib/pdfium`, `P8-IMG-1`) | `BSD-3-Clause` / `Apache-2.0` | **YES** (Stage 13) | Verified | Reuses in-tree `FreeType`, `libjpeg-turbo`, `libpng`, `zlib`, `ICU`, `lcms2`. Reject `Poppler` (GPLv2), `MuPDF` (AGPLv3). |
| **QuickLook Image & Thumbnail Generator** | **`ImageIO`** (`Frameworks/ImageIO`, `contrib/openjpeg`, `libjpeg-turbo`, `libpng`, `P8-IMG-2`) | `MPL-2.0` / `BSD-2/3-Clause` | **YES** | Verified | Subsampled IDCT + `OpenJPEG` + `libwebp` + `libavif`. Reject `libheif` (LGPLv3). |
| **QuickLook Vector SVG Generator** | **`PlutoSVG`** (`Libraries/PlutoSVG`) | `MIT` | **YES** | Verified | Tiny pure-C SVG rasterizer already in tree. |
| **QuickLook Audio/Video Generator** | **`FFmpeg n7.1.2` + `dav1d`** (`P8-MEDIA-3` / `AVFoundation`) | `LGPL-2.1` (dylib) / `BSD-2-Clause` | **YES** | Verified | Keyframe extraction + inline `AVPlayer` playback. Zero duplicate codecs. |
| **QuickLook Archive Preview Generator** | **`libarchive`** (`contrib/libarchive`) | `BSD-2-Clause` | **YES** | Verified | Supports ZIP, TAR, GZ, BZ2, XZ, 7z, CPIO, XAR out of the box. |
| **QuickLook HTML / Rich Preview** | **`WebKit`** (`Frameworks/WebKit`, `P8-WEB`) | `BSD-2-Clause` / `LGPL-2.1` (dylib) | **YES** | Verified | Sandboxed offline rendering for HTML/Markdown. |
| **QuickLook Source Code Syntax Highlighting** | **`tree-sitter` (core C runtime)** + permissive grammars (`c`, `cpp`, `objc`, `swift`, `python`, `rust`, `javascript`, `json`, `bash`, `markdown`) | `MIT` | **NEW** (`contrib/tree-sitter`) | Pure C11, zero deps | Battle-tested incremental C11 parser, `MIT`, trivial dual-arch build, ~150 KB core. Reject `GNU source-highlight` (GPLv3), `Pygments` (Python runtime). |
| **Bundle & Document Icon Cache** | **`LSIconCache.c`** (`Frameworks/CoreServices/LaunchServices/LSIconCache.c`) + `CoreUI` (`Assets.car`) | `MPL-2.0` | **YES** | Verified | Extend existing 4-tier `dlopen`-decoupled LRU cache with UTI document icons instead of rewriting. |
| **UTI Core Hierarchy & MIME Mapping** | Existing **`CoreServices/lsd/uti.c`** + **`UniformTypeIdentifiers/UTTypeTable.m`** expanded from Apple `UTCoreTypes.h` | `BSD-2-Clause` / `MPL-2.0` | **YES** | Verified | **Reject `shared-mime-info`** (GPL-2.0) and **reject Darling/GNUstep LaunchServices** (GPLv3/LGPL). Consolidate `lsd/uti.c` + `UTTypeTable.m` into one single source of truth. |
| **Atomic File Copy/Metadata** | **Apple OSS `copyfile`** (`Libraries/Libsystem/copyfile/`) + XNU `exchangedata`/`clonefileat` | `APSL-2.0` | **YES** | Verified | Native Darwin metadata/xattr/ACL preservation during `replaceItemAtURL:`. |
| **`lsd` XPC Server, `quicklookd`, `filecoordinationd`, `NSFileVersion`** | **Clean-room `MPL-2.0`** over `P8-APP-2` `libxpc` | `MPL-2.0` | Clean-room | Native `arm64` + `amd64` | No permissively licensed open-source equivalents exist (macOS daemons are closed-source; Darling is GPLv3). |

### 3.2 Clean-Room IPC & Schema Specifications (Where No Upstream Exists)

#### 3.2.1 `lsd` SQLite3 WAL Schema (`/var/db/lsd/lsd.sqlite` & `~/Library/Caches/com.apple.LaunchServices/lsd-user.sqlite`)
```sql
CREATE TABLE bundles (
    bundle_id       TEXT NOT NULL,
    path            TEXT PRIMARY KEY,
    executable      TEXT NOT NULL,
    display_name    TEXT NOT NULL,
    version         TEXT NOT NULL DEFAULT '',
    short_version   TEXT NOT NULL DEFAULT '',
    package_type    INTEGER NOT NULL DEFAULT 0,
    creator         INTEGER NOT NULL DEFAULT 0,
    domain_rank     INTEGER NOT NULL, -- 0=/Applications, 1=/System/Applications, 2=~/Applications, 3=CoreServices, 4=other
    flags           INTEGER NOT NULL DEFAULT 0, -- bit0=UIElement, bit1=BackgroundOnly, bit2=Package
    icon_name       TEXT,
    icon_file       TEXT,
    mtime_ns        INTEGER NOT NULL
);
CREATE INDEX idx_bundles_bid ON bundles(bundle_id COLLATE NOCASE);

CREATE TABLE utis (
    identifier      TEXT PRIMARY KEY COLLATE NOCASE,
    decl_kind       INTEGER NOT NULL, -- 0=builtin, 1=exported, 2=imported
    declaring_path  TEXT,
    description     TEXT,
    version         TEXT,
    reference_url   TEXT,
    icon_name       TEXT,
    icon_file       TEXT
);
CREATE TABLE uti_conforms (
    uti             TEXT NOT NULL COLLATE NOCASE,
    parent_uti      TEXT NOT NULL COLLATE NOCASE,
    PRIMARY KEY (uti, parent_uti)
);
CREATE TABLE uti_tags (
    uti             TEXT NOT NULL COLLATE NOCASE,
    tag_class       INTEGER NOT NULL, -- 0=ext, 1=mime, 2=pboard, 3=ostype
    tag_value       TEXT NOT NULL COLLATE NOCASE,
    ordinal         INTEGER NOT NULL DEFAULT 0, -- 0 = preferred
    PRIMARY KEY (uti, tag_class, tag_value)
);
CREATE INDEX idx_uti_tags_lookup ON uti_tags(tag_class, tag_value COLLATE NOCASE);

CREATE TABLE doc_handlers (
    bundle_path     TEXT NOT NULL REFERENCES bundles(path) ON DELETE CASCADE,
    uti             TEXT NOT NULL COLLATE NOCASE,
    role_mask       INTEGER NOT NULL,
    handler_rank    INTEGER NOT NULL,
    icon_file       TEXT
);
CREATE INDEX idx_doc_handlers_uti ON doc_handlers(uti COLLATE NOCASE);

CREATE TABLE url_handlers (
    bundle_path     TEXT NOT NULL REFERENCES bundles(path) ON DELETE CASCADE,
    scheme          TEXT NOT NULL COLLATE NOCASE,
    handler_rank    INTEGER NOT NULL
);
CREATE TABLE user_overrides (
    kind            INTEGER NOT NULL, -- 0=uti, 1=url_scheme
    key             TEXT NOT NULL COLLATE NOCASE,
    role_mask       INTEGER NOT NULL DEFAULT 0xFFFFFFFF,
    bundle_id       TEXT NOT NULL,
    PRIMARY KEY (kind, key, role_mask)
);
CREATE TABLE extensions (
    bundle_path     TEXT NOT NULL REFERENCES bundles(path) ON DELETE CASCADE,
    point_id        TEXT NOT NULL, -- e.g. com.apple.quicklook.preview
    supported_utis  TEXT NOT NULL  -- JSON array of UTIs
);
```

#### 3.2.2 XPC Message Schemas (`P8-APP-2` `libxpc`)
- **`com.apple.lsd.mapdb` / `modifydb` / `open` / `openurl`:**
  - `{ op: "snapshot_fd" }` -> `{ status: 0, generation: u64, fd: xpc_fd }` (zero-copy read-only mmap snapshot for `UTType` & `LaunchServices` fast path).
  - `{ op: "register", path: string, update: bool }` -> `{ status: i32, generation: u64 }`.
  - `{ op: "set_default_uti", uti: string, role: u32, bundle_id: string }` -> `{ status: i32 }`.
  - `{ op: "query_handlers", uti: string, role: u32 }` -> `{ status: i32, bundles: [{ bundle_id, path, executable, rank }] }`.
  - `{ op: "open_urls", app_path?: string, urls: [string], flags: u32 }` -> `{ status: i32, launched_app: string, pid: i32 }`.
- **`com.apple.quicklook.ThumbnailsAgent` & `com.apple.quicklook`:**
  - `{ op: "thumbnail", request_id: u64, path: string, content_type?: string, width: f64, height: f64, scale: f64, icon_mode: bool, rep_types: u64 }` -> streamed replies `{ rep_type: i64, iosurface_id?: u32, shmem_fd?: fd, px_w: u32, px_h: u32, bpr: u32, content_rect: [f64;4], error?: i32 }`.
  - `{ op: "cancel", request_id: u64 }` -> `{ status: 0 }`.
  - `{ op: "preview", request_id: u64, path: string, content_type?: string, max_w: u32, max_h: u32, scale: f64, page?: u32 }` -> `{ kind: "bitmap"|"pdf"|"html"|"code"|"media"|"archive"|"generic", payload..., metadata: dict }`.
- **`com.apple.FileCoordination` (`filecoordinationd`):**
  - Presenter registration: `{ op: "add_presenter", presenter_id: string, url: string, dev: u64, ino: u64, primary_url?: string }` (on persistent bidirectional XPC connection).
  - Claim acquisition: `{ op: "claim", claim_id: string, purpose_id: string, intents: [{ url, is_write, read_opts, write_opts }] }` -> daemon orchestrates presenter RPCs (`relinquish_reader`, `relinquish_writer`, `save_changes`, `accommodate_deletion`) and replies `{ status: 0, resolved_urls: [string] }` (or error on deadlock/cancellation/denial).
  - Move notification: `{ op: "will_move", claim_id: string, old_url: string, new_url: string }` and `{ op: "did_move", claim_id: string, old_url: string, new_url: string }`.
  - Release: `{ op: "release_claim", claim_id: string, did_modify: bool }`.
  - Version store ops: `{ op: "version_add" | "version_list" | "version_replace" | "version_remove", url: string, ... }`.

---

## 4. EdenOS FREEDOM Policy & Dual-Arch (`arm64` + `amd64`) Considerations

1. **FREEDOM Policy (Non-Negotiable):**
   - **Zero Quarantine / Gatekeeper / AMFI / SIP Blocks:** `lsd` never checks `com.apple.quarantine`, never invokes Gatekeeper/notarization gates, and never refuses to register or launch unsigned or ad-hoc signed `.app` bundles. `quicklookd` loads unsigned/ad-hoc `.qlgenerator` and `.appex` plugins freely (still crash-isolated in `quicklookd-worker` for stability, never blocked for missing Apple signatures).
   - **Zero TCC Prompts:** `filecoordinationd`, `lsd`, and `quicklookd` never present macOS TCC permission nag dialogs blocking the machine owner from accessing `~/Desktop`, `~/Documents`, `~/Downloads`, or external `/Volumes`.
   - **Standard UNIX Security Preserved:** Every daemon enforces strict POSIX `uid`/`gid`/mode checks using `xpc_connection_get_euid()` / `getegid()` (never allowing a non-root user to read another user's private files via `quicklookd` or hijack another user's `LSHandlers` / `NSFileVersion` store). `lsd` separates system domain (`/var/db/lsd/lsd.sqlite`, root-owned) from per-user domain (`~/Library/Caches/com.apple.LaunchServices/lsd-user.sqlite`, user-owned `0700`).
2. **Dual-Arch (`arm64` + `amd64`) Parity:**
   - Struct ABI alignment: `LSItemInfoRecord` preserves `#pragma pack(push, 2)` (`LaunchServices.h:118-125`), and all XPC messages use explicit typed `xpc_dictionary` fields (zero raw struct-over-wire endianness/padding assumptions).
   - `tree-sitter` and all C/ObjC frameworks build identically for `aarch64-apple-darwin` and `x86_64-apple-darwin` via the unified dual-arch sysroot (`P8-DEV-1`), with zero hardcoded QEMU device paths.
   - `IOSurface` BGRA8 thumbnail/preview handoff works identically on both `arm64` HVF and `amd64` TCG (with `mach_vm` shared-memory fallback when headless/software-composited).
3. **Harmony Design System (`P8-HARM`) Visual Standards:**
   - `QLPreviewPanel` HUD, `QLPreviewView`, and Atlas thumbnail/icon cards must use shared AppKit + SkyLight semantic tokens (`NSAppearance` Light + Dark), `2x` Retina vector symbols, and Harmony's opt-in backdrop blur policy — zero ad-hoc opaque per-app color hacks.

---

## 5. Proposed Staged Work Packages (`P8-DOC-1`..`P8-DOC-4`) — Strict File-Disjointness & Verification Gates

Proposed as **Stage 27** (cleanly following Stage 25 `P8-AUTO-1..3` and Stage 26 `P8-NETFS-1..4`, with zero path overlap against any active Phase 8 worker):

| WP ID | Scope & Deliverables | Strictly Owned Paths (File-Disjoint) | Dependencies | Verification Gate & Dual-Arch Pass Criteria |
| :--- | :--- | :--- | :--- | :--- |
| **`P8-DOC-1`** | **Unified Dynamic LaunchServices & `UniformTypeIdentifiers`:** Upgrade `lsd` with `P8-APP-2` XPC Mach services (`mapdb`, `modifydb`, `open`, `openurl`), SQLite WAL persistence, `Info.plist` harvesting (`CFBundleDocumentTypes`, `UTExported/ImportedTypeDeclarations`, `CFBundleURLTypes`, `NSExtension`), `P8-FS-3` `FSEvents` auto-registration, and read-only mmap snapshot. Build `lsregister` CLI. Unify `LaunchServices.framework` (replacing legacy `LSRegistry.c`/`UTTypes.mm` split, enabling `CoreServices/Makefile` subframework build, extending `LSIconCache.c` for document icons, adding `LS*RoleHandler*` & `LSApplicationWorkspace`). Wire `UniformTypeIdentifiers` (`UTType` + `UTAdditions`) to `lsd` snapshot. Wire `NSWorkspace` concrete backing. | `CoreServices/lsd/**`, `BSD/usr.bin/lsregister/**`, `Frameworks/CoreServices/LaunchServices/**`, `Frameworks/CoreServices/Makefile` (subframework hook only), `Frameworks/UniformTypeIdentifiers/**`, `Frameworks/AppKit/NSWorkspace.{h,m}`, `SystemLibrary/LaunchDaemons/com.apple.lsd.plist`, `SystemLibrary/LaunchAgents/com.apple.lsd.plist`, `tools/tests/HB-P8-doc-1-lsd-gate.sh` | `P8-APP-2` (XPC), `P8-FS-3` (`fseventsd`, soft fallback to polling if absent) | **`HB-P8-doc-1-lsd-gate.sh`** (`arm64` HVF + `amd64` TCG): (1) Host-vs-guest parity test on `UTType` (`dyn.a` round-trip, conformance DAG, `UTAdditions`); (2) Install unsigned test `.app` exporting custom UTI `org.eden.testdoc` -> auto-registered via `lsd` + `lsregister -dump`; (3) `LSCopyDefaultRoleHandlerForContentType` + `LSSetDefaultRoleHandlerForContentType` persists across `lsd` restart; (4) `NSWorkspace` `iconForFile:` / `typeOfFile:error:` / `URLForApplicationToOpenURL:` pass. |
| **`P8-DOC-2`** | **Coordinated Document Engine (`filecoordinationd`, `NSFileCoordinator`, `NSFileManager replaceItemAtURL:`, `NSFileVersion`):** Implement `filecoordinationd` XPC daemon (`com.apple.FileCoordination`) with path-prefix trie, wait-for deadlock detection, 30s presenter watchdog, crash cleanup, and Stage 26 `FileProvider` hydration hook. Upgrade `NSFileCoordinator.m` to cross-process XPC (fixing `edenSaveChanges`, `edenAccommodateDeletion`, and `didMoveToURL:` bugs). Implement `NSFileManager replaceItemAtURL:...` using XNU `exchangedata`/`clonefileat` + `fsync`. Implement `NSFileVersion` + SQLite WAL + CoW/compressed revision store. | `CoreServices/filecoordinationd/**`, `SystemLibrary/LaunchAgents/com.apple.FileCoordination.plist`, `Frameworks/Foundation/NSFileCoordinator.m`, `Frameworks/Foundation/NSFileVersion.{h,m}`, `Frameworks/Foundation/Headers/Foundation/NSFileVersion.h`, `Frameworks/Foundation/NSFileManager+AtomicReplace.m`, `tools/tests/HB-P8-doc-2-coord-gate.sh` | `P8-APP-2` (XPC), `contrib/sqlite3`, soft hook to `P8-NETFS-4` (`fileproviderd`) | **`HB-P8-doc-2-coord-gate.sh`** (`arm64` HVF + `amd64` TCG): (1) Two-process test: Process A registers `NSFilePresenter`, Process B runs `coordinateWritingItemAtURL:` move -> Process A receives exact sequence `relinquish` -> `didMoveToURL:` -> `reacquirer`; (2) Process A killed mid-claim -> `filecoordinationd` revokes claim within 500ms, Process B proceeds without deadlock; (3) `replaceItemAtURL:` preserves inode on HFS+ and survives simulated crash; (4) `NSFileVersion` add/list/replace/remove + conflict version round-trip passes. |
| **`P8-DOC-3`** | **Out-of-Process QuickLook Core & `QuickLookThumbnailing`:** Vendor `contrib/tree-sitter` (`MIT`) + core permissive grammars. Build `/usr/libexec/quicklookd` + crash-isolated `/usr/libexec/quicklookd-worker` (`RLIMIT_AS`/`RLIMIT_CPU`/watchdog + `IOSurface`/shmem). Implement `QuickLook.framework` (C API + legacy `.qlgenerator` bridge) and `QuickLookThumbnailing.framework` (`QLThumbnailGenerator`, progressive delivery, `2x` Retina `iconMode`, SQLite WAL + LRU disk cache). Implement built-in generators reusing `PDFium`, `ImageIO`, `PlutoSVG`, `FFmpeg`, `WebKit`, `libarchive`, `tree-sitter`. Build `/usr/bin/qlmanage`. | `contrib/tree-sitter/**`, `CoreServices/quicklookd/**`, `BSD/usr.bin/qlmanage/**`, `Frameworks/QuickLook/**`, `Frameworks/QuickLookThumbnailing/**`, `SystemLibrary/LaunchAgents/com.apple.quicklookd.plist`, `tools/tests/HB-P8-doc-3-qlcore-gate.sh` | `P8-DOC-1` (`lsd` + `UTType`), `P8-APP-2` (XPC), `P8-IMG-1/2` (`PDFium`/`ImageIO`), `P8-MEDIA-3` (`FFmpeg`) | **`HB-P8-doc-3-qlcore-gate.sh`** (`arm64` HVF + `amd64` TCG): (1) `qlmanage -t -s 256 -f 2` generates valid `512x512` PNG thumbnails for PDF, PNG, JPEG, SVG, MP4, ZIP, and `.c` source file; (2) Cache hit verified (<5ms second request); (3) **Crash-isolation test:** feed deliberately malformed/corrupt PDF + truncated image -> worker crashes/recovers, `quicklookd` stays alive (same PID), returns icon fallback without crashing client; (4) Unsigned `.qlgenerator` / `QLThumbnailProvider` loads freely (FREEDOM policy). |
| **`P8-DOC-4`** | **`QuickLookUI.framework`, `NSDocument` Autosave-in-Place, `NSOpenPanel`/`NSSavePanel` `UTType`, & Atlas (`Filer.app`) Integration:** Implement `QuickLookUI.framework` (`QLPreviewPanel` responder-chain arbitration, Harmony Light+Dark HUD chrome, `QLPreviewView`, `QLPreviewItem`, `QLPreviewProvider`). Upgrade `NSDocument` + `NSDocumentController` (`autosavesInPlace`, `preservesVersions`, `NSFilePresenter` conformance, `NSFileCoordinator` atomic saves, `UTType` matching, `NSFileVersion` revert). Add `allowedContentTypes` + `QLPreviewView` to `NSOpenPanel`/`NSSavePanel`. Wire Atlas (`Filer.app`) to `UTType` kinds, async `QLThumbnailGenerator`, Spacebar `QLPreviewPanel`, and `NSFileCoordinator`-wrapped `FLFileOps`. | `Frameworks/QuickLookUI/**`, `Frameworks/AppKit/NSDocument.{h,m}`, `Frameworks/AppKit/NSDocumentController.{h,m}`, `Frameworks/AppKit/NSOpenPanel.{h,m}`, `Frameworks/AppKit/NSSavePanel.{h,m}`, `CoreServices/Filer/FLFileModel.m`, `CoreServices/Filer/FLFileOps.m`, `CoreServices/Filer/FLBrowserController.m`, `CoreServices/Filer/FLInspectorPanel.m`, `tools/tests/HB-P8-doc-4-ui-gate.sh` | `P8-DOC-1`, `P8-DOC-2`, `P8-DOC-3`, `P8-HARM` (Harmony Design System) | **`HB-P8-doc-4-ui-gate.sh`** (`arm64` HVF + `amd64` TCG): (1) Open `NSDocument` test app (`autosavesInPlace=YES`), rename its file from Atlas -> app window title & `fileURL` update live via `filecoordinationd` + `NSFilePresenter`, autosave creates `NSFileVersion` snapshot; (2) Press Spacebar in Atlas on PDF, image, and `.c` file -> `QLPreviewPanel` opens smoothly, arrow keys switch items live; (3) **Mandatory Visual Critique Gate:** Boot QEMU, capture `2x` Retina Light + Dark QMP PNG screenshots of Atlas thumbnails + `QLPreviewPanel` HUD, inspect against `/Users/ariya/eden-os/desktop-mockup.jpeg` with >=2 critique-and-fix passes. |

---

## 6. Recommended Execution Order & Cross-Track Coordination

1. **Parallel Start:** `P8-DOC-1` (LaunchServices + `UTType`) and `P8-DOC-2` (`filecoordinationd` + `NSFileVersion`) have **zero file or runtime overlap** and can execute concurrently in two separate worker slots.
2. **Wave 2:** Once `P8-DOC-1` lands, `P8-DOC-3` (`quicklookd` + `QuickLookThumbnailing` + built-in generators) builds cleanly on unified `UTType` + `lsd` extension discovery.
3. **Wave 3:** `P8-DOC-4` (`QuickLookUI` + `NSDocument` + Atlas integration) combines `P8-DOC-1..3` and completes the full end-to-end user experience with mandatory `2x` Retina Light + Dark visual verification.
4. **Zero Duplication with Existing Phase 8 Tracks:**
   - Reuses `P8-AUTO-1` (`appleeventsd`) for single-instance `kAEOpenDocuments`/`kAEGetURL` handoff.
   - Reuses `P8-FS-3` (`fseventsd`) for live `.app` bundle watching in `lsd`.
   - Reuses `P8-NETFS-4` (`fileproviderd`) via clean XPC hydration/write-back hooks in `filecoordinationd`.
   - Reuses `P8-IMG-1` (`PDFium`), `P8-IMG-2` (`ImageIO`/`OpenJPEG`), `P8-MEDIA-3` (`FFmpeg`), `P8-WEB` (`WebKit`), `contrib/libarchive`, `Libraries/PlutoSVG`, and `contrib/sqlite3` — introducing only **one** small new permissive upstream (`contrib/tree-sitter`, `MIT`).
