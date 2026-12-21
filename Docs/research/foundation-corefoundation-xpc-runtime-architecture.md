<!-- SPDX-License-Identifier: MPL-2.0 -->
# Foundation, CoreFoundation & XPC Runtime Architecture on EdenOS

**Research Track:** `#49` (Research-Only)  
**Target Codebase:** `/Users/ariya/eden-os/EdenOS`  
**Date:** 2026-12-21  
**Status:** Architectural Design & Codebase Audit (Pending Director Review for `Docs/fleet/ROADMAP.md` Promotion)

---

## Executive Summary

`CoreFoundation.framework` (`Frameworks/CoreFoundation/`), `Foundation.framework` (`Frameworks/Foundation/`), `libxpc` (`Libraries/Libsystem/libxpc/`), and the Swift `Foundation` overlay (`Libraries/SwiftOverlays/Foundation/`) form the runtime floor underneath every AppKit, SwiftUI, CLI, daemon, and unmodified macOS binary on EdenOS. While EdenOS already ships Apple APSL-2.0 `CoreFoundation`, ICU 78.3.0 (`Libraries/ICU/`), Apple OSS `libxml2 2.9.13` (`Libraries/libxml2/`), Mach-backed `libxpc`, and a working `NSXPCConnection` baseline, **`Frameworks/Foundation/` still carries substantial legacy Cocotron code** with severe correctness, concurrency, ABI, and parity defects:

1. **Broken `NSRunLoop` ↔ `CFRunLoop` + GCD Main-Queue Bridge:** `Frameworks/Foundation/NSRunLoop/NSRunLoop.m:133-135` implements `-getCFRunLoop` as `return (CFRunLoopRef)self;`, casting a Cocotron `NSRunLoop` object directly to a `CFRunLoopRef`. `NSRunLoop` never enters `CFRunLoopRunSpecific()` and never drains `_dispatch_main_queue_callback_4CF` (`Frameworks/CoreFoundation/CFRunLoop.c:62-72, 1593`).
2. **Incomplete & Leaky Toll-Free Bridging:** `CFSetupFoundationBridging()` (`Frameworks/CoreFoundation/CFBridging.c:48-77`) bridges only 7 CF types (`CFString`, `CFBoolean`, `CFArray`, `CFDictionary`, `CFSet`, `CFData`, `CFNumber`, `CFUUID`), leaving `CFDate`, `CFURL`, `CFLocale`, `CFCalendar`, `CFTimeZone`, `CFError`, `CFCharacterSet`, `CFAttributedString`, `CFStream`, and `CFRunLoopTimer` unbridged. `Frameworks/Foundation/NSCFTypeClasses.m` hardcodes `CFUUIDGetTypeID()` for all `__NSCFType` instances (`L35`), leaks `NSArray` in `__NSCFDictionary -keyEnumerator` (`L55-61`) and `__NSCFSet -objectEnumerator` (`L72-78`), compares `__NSCFNumber` via lossy `doubleValue` (`L115`), and still compiles a temporary `f2_hang_watchdog` constructor (`L125-190`).
3. **Minimal Swift `Foundation` Overlay Despite In-Tree `swift-foundation`:** `Libraries/SwiftOverlays/Foundation/` contains only 3 small bridge files (~450 LOC total), while Apple's `Apache-2.0` `swift-foundation` (`FoundationEssentials` + `FoundationInternationalization` + `FoundationMacros`) is already checked out at `../build/swift-src/swift-foundation/Sources/`.
4. **`NSSecureCoding` Bypassed & Hand-Rolled Cocotron XML:** `NSKeyedArchiver.m:38-46` silently ignores `requiringSecureCoding:` and `error:`; `NSKeyedUnarchiver.m:206-223` instantiates the entire untrusted object graph *before* checking `NSObjectGraphInClasses`; `NSXPCConnection.m:164, 187` calls insecure `unarchiveObjectWithData:` without enforcing `NSXPCInterface` `classesForSelector:` allowlists; and `Frameworks/Foundation/xml/` is 100% hand-rolled Cocotron code with 23+ `NSUnimplementedMethod()` stubs while `Libraries/libxml2` (`2.9.13`, `MIT`) sits unlinked in-tree.
5. **Thread-Unsafe `NSRegularExpression` & Non-ICU Formatters:** `NSRegularExpression.m:79, 127-148` mutates a single shared `URegularExpression *_internal` across concurrent threads without `uregex_clone()`; `NSByteCountFormatter.m:11` hardcodes English unit strings; `NSNumberFormatter.m:1374-1377, 1427-1433` collapses ISO/plural/accounting currency styles; and `NSJSONSerialization.m:432, 515, 587` uses locale-dependent `strtod()` and `%.17g`.
6. **Multi-Threaded `fork()` Hazard & Legacy Thread-Per-Queue `NSOperationQueue`:** `NSTask_posix.m:167-220` calls `fork()` and invokes ObjC methods in the child process (deadlock/UB in multi-threaded Cocoa/GCD apps) instead of `posix_spawn`; `NSOperationQueue.m:36-37` spawns a dedicated persistent `NSThread` per queue instead of dispatching onto `libdispatch` (`underlyingQueue`); and `NSFileManager.m:311-321` contains a raw `*(uintptr_t *)self = ...` isa-overwrite hack.

This memo provides a `file:line`-grounded audit across all six architectural pillars, enforces EdenOS's **Dual-Arch Parity (`arm64` + `amd64` SSE2 `-mno-avx -mno-avx2 -mno-fma`)**, **Upstream-First / Zero-GPL/LGPL**, **Compiled Languages Only**, and **Freedom / Privacy / Opt-In-by-Default** policies, and proposes **5 strictly file-disjoint Work Packages (`P8-FND-1` .. `P8-FND-5`)** with host-vs-guest dual-arch verification gates.

---

## Non-Negotiable Policy Alignment

| EdenOS Policy | Enforcement Across `CoreFoundation` / `Foundation` / `libxpc` |
|---|---|
| **Dual-Arch Parity (`arm64` + `amd64`)** | All tagged-pointer bit masks (`arm64` MSB bit 63 vs. `amd64` LSB bit 0), `NSMethodSignature` / XPC reply-block trampolines (AAPCS64 HFA vs. SysV AMD64 XMM/GP), `CFType` structs, and upstream builds (`swift-foundation`, `ICU 78.3`, `libxml2`) must compile and pass identically on `arm64` and `amd64` (`-mno-avx -mno-avx2 -mno-fma`). |
| **Upstream-First & Zero-GPL/LGPL** | Reuse in-tree `Libraries/ICU` (78.3.0, `Unicode-3.0`), `Libraries/libxml2` (2.9.13, `MIT`), `Libraries/libcompression` (`MPL-2.0`/`BSD-3-Clause`), `Libraries/zlib` (`Zlib`), `Frameworks/CoreFoundation` (`APSL-2.0`), `libdispatch` (`Apache-2.0`), and `../build/swift-src/swift-foundation` (`Apache-2.0`). Explicitly reject GNUstep (`LGPL-2.1+`), GLib (`LGPL-2.1+`), and duplicate vendoring. |
| **Compiled Languages Only** | C, C++, Objective-C, Swift, and Denim only. Zero Rust/Go/Zig dependencies. |
| **Freedom, Privacy & Opt-In-by-Default** | Zero sandbox, entitlement, code-signing, TCC, or quarantine enforcement in `NSFileManager`, `NSBundle`, `NSURL`, `NSProcessInfo`, `NSXPCConnection`, or `libxpc`. Keep Apple API/ABI signatures (`startAccessingSecurityScopedResource` → `YES`, `setCodeSigningRequirement:` → benign no-op, `audit_token_t` reports real kernel `pid`/`uid`/`gid`/`asid`). `NSXMLDocument`/`NSXMLParser` default to `XML_PARSE_NONET` (zero silent network/XXE fetches). Zero cloud phone-home or telemetry. |

---

## Pillar 1: Toll-Free Bridging, `CoreFoundation` ↔ `Foundation` & Swift `Foundation` Overlay Parity

### 1.1 Codebase Audit (`file:line`)

#### A. Toll-Free Bridging Table & `__NSCF*` Concrete Faces
- **`Frameworks/CoreFoundation/CFBridging.c:48-77`:** `CFSetupFoundationBridging()` registers only 8 entries in `__CFRuntimeObjCClassTable[]`: `kNSCFTypeString` (`NSCFString`), `CFBoolean` (`NSNumber_BOOL`), `CFArray` (`__NSCFArray`), `CFDictionary` (`__NSCFDictionary`), `CFSet` (`__NSCFSet`), `CFData` (`__NSCFData`), `CFNumber` (`__NSCFNumber`), and `CFUUID` (`__NSCFType`).
- **Unbridged CoreFoundation types:** `CFDate` ↔ `NSDate`, `CFURL` ↔ `NSURL`, `CFLocale` ↔ `NSLocale`, `CFCalendar` ↔ `NSCalendar`, `CFTimeZone` ↔ `NSTimeZone`, `CFError` ↔ `NSError`, `CFCharacterSet` ↔ `NSCharacterSet`, `CFAttributedString` ↔ `NSAttributedString`, `CFReadStream`/`CFWriteStream` ↔ `NSInputStream`/`NSOutputStream`, and `CFRunLoopTimer` ↔ `NSTimer` have **no** `__NSCF*` ObjC faces registered. Passing a `CFDateRef` or `CFErrorRef` to ObjC code crashes or falls back to bare `NSObject` behavior.
- **Concrete bugs in `Frameworks/Foundation/NSCFTypeClasses.m`:**
  - `NSCFTypeClasses.m:35`: `__NSCFType -_cfTypeID` returns `(unsigned)CFUUIDGetTypeID()` unconditionally for *all* `__NSCFType` instances instead of querying `_CFRuntimeGetTypeID((CFTypeRef)self)`.
  - `NSCFTypeClasses.m:55-61` (`__NSCFDictionary -keyEnumerator`) and `NSCFTypeClasses.m:72-78` (`__NSCFSet -objectEnumerator`): `[[NSArray alloc] initWithObjects:...]` is **never autoreleased**, leaking an `NSArray` on every enumeration.
  - `NSCFTypeClasses.m:115`: `__NSCFNumber -isEqualToNumber:` evaluates `[self doubleValue] == [other doubleValue]`, corrupting equality for 64-bit integers (`> 2^53`), `UInt64`, `NaN`, and `CFBoolean` vs. integer `CFNumber`.
  - `NSCFTypeClasses.m:82-88`: `__NSCFData` omits `mutableBytes`, `setLength:`, and `replaceBytesInRange:withBytes:length:`.
  - `NSCFTypeClasses.m:39-51`: `__NSCFArray` omits `countByEnumeratingWithState:objects:count:`, `copyWithZone:`, `mutableCopyWithZone:`, and immutable-container guards (`NSInternalInconsistencyException` on mutating an immutable `CFArrayRef`).
  - `NSCFTypeClasses.m:125-190`: Temporary `f2_hang_watchdog` constructor (`__attribute__((constructor))` spawning a diagnostic thread checking `/etc/f2trace.cfg`) is still compiled into `Foundation`.
- **Tagged Pointer Strings (`Frameworks/CoreFoundation/F53BridgedClasses.m:142-203`):**
  - `NSTaggedPointerString` and `NSIndirectTaggedPointerString` are implemented as regular heap objects wrapping an `NSString *_storage` ivar, and `+ (void)_setAsTaggedStringClass` (`L192`) is an empty no-op. Any unmodified macOS binary or Swift runtime fast path inspecting `objc_isTaggedPointer()` or calling `NSTaggedPointerString` methods on tagged pointers fails or takes slow paths.

#### B. `NSString` Unicode Normalization, Encoding & Grapheme Clusters
- **`Frameworks/Foundation/NSString/NSString.m:1764-1853`:** `rangeOfComposedCharacterSequenceAtIndex:` (`L1789`), `rangeOfComposedCharacterSequencesForRange:` (`L1793`), and the four normalization methods (`L1839-1853`) are already backed by ICU `ubrk_open(UBRK_CHARACTER, ...)` and `unorm2_get{NFC,NFD,NFKC,NFKD}Instance`.
- **Concrete gaps:**
  - `NSString.m:1754-1762`: `stringByFoldingWithOptions:locale:` ignores `locale` (`(void)locale;`) and explicitly skips `NSWidthInsensitiveSearch` (`/* fullwidth forms kept: no width table */`).
  - `NSString.m:1768-1786`: `NSComposedCharacterRange()` allocates a full UTF-16 copy and opens/closes a new `UBreakIterator` on *every* invocation (turning character-by-character iteration into $O(N^2)$).
  - Missing `enumerateSubstringsInRange:options:usingBlock:` (`ByComposedCharacterSequences`, `ByWords`, `ByLines`, `BySentences`, `ByParagraphs`, `Reverse`, `SubstringNotRequired`).
  - Remaining `NSUnimplementedMethod()` stubs at `NSString.m:716, 999, 1105, 1887, 1892`.
  - Legacy encoding fragmentation: `Frameworks/Foundation/NSString/` contains 10+ Cocotron encoding classes (`NSString_isoLatin1.m`, `NSString_isoLatin2.m`, `NSString_macOSRoman.m`, `NSString_win1252.m`, `NSString_nextstep.m`, `NSStringEncoder.m`) duplicating `CFStringEncodingConverter.c` + `Libraries/ICU` `ucnv_*`.

#### C. `NSURL` RFC 3986, Bookmarks & `URLResourceKey`s
- **`Frameworks/Foundation/NSURL/NSURL.m` (1,219 lines):** Built on a Cocotron RFC 1808 parser (`L20-22`) with piecemeal RFC 3986 patches (`L359, 469, 566, 590, 969`).
- **Concrete gaps:**
  - Six `NSUnimplementedMethod()` stubs at `NSURL.m:864, 1079, 1084, 1089, 1094, 1099` covering bookmark creation/resolution (`bookmarkDataWithOptions:...`, `URLByResolvingBookmarkData:...`), security-scoped resource hooks (`startAccessingSecurityScopedResource` / `stopAccessingSecurityScopedResource`), and `setResourceValue:forKey:error:`.
  - `NSURL.m:1107`: `resourceValuesForKeys:error:` supports only a narrow key subset (missing `NSURLContentModificationDateKey`, `NSURLCreationDateKey`, `NSURLFileSizeKey`, `NSURLTotalFileAllocatedSizeKey`, `NSURLIsSymbolicLinkKey`, `NSURLIsHiddenKey`, `NSURLIsReadableKey`, `NSURLIsWritableKey`, `NSURLIsExecutableKey`, `NSURLFileResourceTypeKey`, `NSURLCanonicalPathKey`, `NSURLVolumeURLKey`, `NSURLContentTypeKey`). *(Note: `NSURLIsExcludedFromBackupKey` is owned by `P8-BKP-1`.)*
  - `NSURL` is not toll-free bridged to `CFURLRef` (`Frameworks/CoreFoundation/CFURL.c` is 214 KB of Apple APSL-2.0 RFC 3986 + bookmark/resource-key infrastructure).

#### D. `NSRunLoop` ↔ `CFRunLoop` + `libdispatch` Main-Queue Integration & `NSTimer`
- **CRITICAL DEFECT (`Frameworks/Foundation/NSRunLoop/NSRunLoop.m:133-135`):**
  ```objc
  - (CFRunLoopRef)getCFRunLoop {
      return (CFRunLoopRef)self;
  }
  ```
  `NSRunLoop` is a Cocotron ObjC class backed by `NSRunLoopState` (`select()`/`poll()`), **not** a `CFRunLoopRef`. Passing `[[NSRunLoop mainRunLoop] getCFRunLoop]` to any `CFRunLoop*` API (`CFRunLoopAddSource`, `CFRunLoopAddTimer`, `CFRunLoopAddObserver`, `CFRunLoopWakeUp`) causes memory corruption or crashes.
- **Broken GCD Main-Queue Integration:** `Frameworks/CoreFoundation/CFRunLoop.c:62-72, 1593` already hooks `_dispatch_main_queue_callback_4CF`, but because `NSRunLoop.m:142-252` runs Cocotron's `NSRunLoopState` loop instead of `CFRunLoopRunSpecific()`, blocks submitted to `dispatch_get_main_queue()` **never execute** inside `[[NSRunLoop mainRunLoop] run]` or `runMode:beforeDate:`.
- `NSRunLoop.m:254-260`: `addPort:forMode:` and `removePort:forMode:` are `NSUnimplementedMethod()`.
- **`Frameworks/Foundation/NSTimer/NSTimer.m` (98 lines) & `NSTimer_concrete.m`:** Not bridged to `CFRunLoopTimerRef`, missing `tolerance` property, and missing block-based `scheduledTimerWithTimeInterval:repeats:block:` / `timerWithTimeInterval:repeats:block:`.

#### E. `NSNumber` / `NSValue` / `NSIndexPath` / `NSOrderedCollectionDifference` ABI
- **`Frameworks/Foundation/NSNumber/NSNumber.m:455-478`:** `_getValue:forType:` truncates `unsigned long long` (`Q`) through `[self longLongValue]` and omits `kCFNumberCGFloatType` and exact int64/uint64/double cross-type comparison rules.
- **`Frameworks/Foundation/NSValue/NSValue.m:136-143`:** `initWithCoder:` and `encodeWithCoder:` are `NSUnimplementedMethod()`, missing `NSSecureCoding` and `getValue:size:`.
- **`Frameworks/Foundation/NSIndexPath.m:149-156`:** `encodeWithCoder:` and `initWithCoder:` are `NSUnimplementedMethod()`, missing `NSSecureCoding` and `getIndexes:range:`.
- **`Frameworks/Foundation/NSOrderedCollectionDifference.m:1-145`:** Missing `isEqual:`, `hash`, `debugDescription`, and `NSArray` `-differenceFromArray:` / `-arrayByApplyingDifference:`.

#### F. Swift `Foundation` Overlay Parity
- **`Libraries/SwiftOverlays/Foundation/`** currently has only 3 files: `EdenFoundationOverlayP7.swift` (282 lines), `EdenFoundationURLDataBridgeP7.swift` (2.8 KB), and `EdenFoundationBridgeP7ObjC.m` (160 lines). It bridges only `Notification`, `Array`/`Dictionary`/numeric `_bridgeToObjectiveC()`, `String: CVarArg`, and `NSPredicate(format:_:)`.
- Missing essential Swift value types: `Data`, `URL`, `Date`, `UUID`, `IndexPath`, `IndexSet`, `CharacterSet`, `Locale`, `Calendar`, `TimeZone`, `Measurement`, `URLComponents`, `JSONEncoder`/`JSONDecoder`, `PropertyListEncoder`/`PropertyListDecoder`, `AttributedString`, and `Decimal`.
- **In-tree upstream asset:** `../build/swift-src/swift-foundation/Sources/` (`Apache-2.0`) is already present on disk with full `FoundationEssentials`, `FoundationInternationalization`, `FoundationMacros`, and `_FoundationCShims`.

### 1.2 Target Architecture (Pillar 1)
1. **Complete Toll-Free Bridge Matrix:** Register `__NSCFDate`, `__NSCFURL`, `__NSCFLocale`, `__NSCFCalendar`, `__NSCFTimeZone`, `__NSCFError`, `__NSCFCharacterSet`, `__NSCFAttributedString`, `__NSCFInputStream`, `__NSCFOutputStream`, and `__NSCFTimer` in `CFSetupFoundationBridging()`. Fix `__NSCFType -_cfTypeID` to return `_CFRuntimeGetTypeID((CFTypeRef)self)`, fix the `keyEnumerator`/`objectEnumerator` leaks, implement exact Apple `NSNumber` cross-type comparison (int64 vs. uint64 vs. double vs. NaN), and delete `f2_hang_watchdog`.
2. **True `CFRunLoop`-Backed `NSRunLoop` & `NSTimer`:** Store a real `CFRunLoopRef _cfRunLoop` (obtained from `CFRunLoopGetCurrent()` / `CFRunLoopGetMain()`) inside `NSRunLoop`, return it from `-getCFRunLoop`, and route `-runMode:beforeDate:`, `-acceptInputForMode:beforeDate:`, `-addTimer:forMode:`, `-performBlock:inModes:`, and `-addPort:forMode:` (`NSMachPort` → `CFMachPortCreateRunLoopSource`) directly through `CFRunLoopRunSpecific()`. This automatically unifies `NSRunLoop`, `CFRunLoop`, `NSTimer`, `CFMachPort`, and `_dispatch_main_queue_callback_4CF` on both `arm64` and `amd64`.
3. **Dual-Arch Tagged Pointers (`arm64` + `amd64`):** Wire `NSTaggedPointerString` to `objc4`'s real tagged-pointer class registration (`OBJC_TAG_NSString`) with architecture-neutral helper macros (`_objc_makeTaggedPointer` / `_objc_getTaggedPointerValue`) so `arm64` (MSB tag bit 63) and `amd64` (LSB tag bit 0) share one implementation.
4. **ICU-Backed `NSString` Fast Path:** Pool per-thread `UBreakIterator` (`UBRK_CHARACTER`/`WORD`/`LINE`/`SENTENCE`) in TLS for $O(1)$ amortized grapheme/substring enumeration, implement `enumerateSubstringsInRange:options:usingBlock:`, and route `stringByFoldingWithOptions:locale:` (including `NSWidthInsensitiveSearch` and Turkic locale case folding) through ICU `unorm2`/`u_strFoldCase`.
5. **FREEDOM `NSURL` Bookmarks & Resource Keys:** Implement `bookmarkDataWithOptions:` / `URLByResolvingBookmarkData:` using a compact `bplist00` path+volume-UUID+inode bookmark payload; `startAccessingSecurityScopedResource` unconditionally returns `YES` (zero sandbox/TCC lockdown).
6. **Swift `Foundation` Overlay via In-Tree `swift-foundation`:** Cross-compile `../build/swift-src/swift-foundation` (`FoundationEssentials` + `FoundationInternationalization`, `Apache-2.0`) with `-enable-library-evolution` (and `-mno-avx -mno-avx2 -mno-fma` on `amd64`) and bridge it into `libswiftFoundation.dylib` alongside `EdenFoundationBridgeP7ObjC.m`.

---

## Pillar 2: Serialization, Archiving & Querying

### 2.1 Codebase Audit (`file:line`)

| Component | Audited Files & Exact Line Citations | Concrete Defects & Gaps |
|---|---|---|
| **`NSKeyedArchiver` / `NSKeyedUnarchiver` & `NSSecureCoding`** | `NSKeyedArchiver.m:38-46`<br>`NSKeyedUnarchiver.m:176-227, 560-602`<br>`NSCoder.m` | 1. `archivedDataWithRootObject:requiringSecureCoding:error:` (`NSKeyedArchiver.m:38-46`) **ignores** `requiresSecureCoding` and `error` completely.<br>2. `unarchivedObjectOfClasses:fromData:error:` (`NSKeyedUnarchiver.m:206-223`) decodes the entire graph *before* checking `NSObjectGraphInClasses` (`L210-213`), defeating pre-instantiation `NSSecureCoding` checks and breaking `initWithCoder:` implementations that call `decodeObjectOfClasses:forKey:` / `requiresSecureCoding` / `allowedClasses`.<br>3. Missing `decodingFailurePolicy` (`NSDecodingFailurePolicySetErrorAndReturn`), `failWithError:`, `decodeTopLevelObjectOfClasses:forKey:error:`, and `decodeValueOfObjCType:at:` struct/array handling (`L580-601`). |
| **`NSPropertyListSerialization` & `bplist00`** | `NSPropertyList/NSPropertyListReader.m:23-30`<br>`NSPropertyList/NSPropertyList.m`<br>`NSPropertyList/NSPropertyListWriter_*.m`<br>`CoreFoundation/CFBinaryPList.c` | `NSPropertyListReader.m:23-30` already delegates reading to `CFPropertyListCreateWithData`, but legacy Cocotron readers/writers (`NSPropertyListReader_binary1.m`, `NSPropertyListWriter_xml1.m`, `NSOldXML*.m`) remain in the tree and `NSPropertyList.m` still has mixed write paths instead of unconditionally delegating all formats (`bplist00`, XML1, OpenStep) to `CFPropertyListCreateData` / `CFPropertyListCreateWithData`. |
| **`NSJSONSerialization`** | `NSJSONSerialization.m:51, 432, 469-473, 515, 587, 609, 680, 722, 776` | Supports `SortedKeys`, `WithoutEscapingSlashes`, `FragmentsAllowed`, `AllowFragments`, `PrettyPrinted`, **but**:<br>1. Uses locale-dependent `strtod()` (`L432, 515`), corrupting decimal parsing under comma-decimal `LC_NUMERIC` locales.<br>2. Formats doubles with `snprintf("%.17g")` (`L587`), emitting `0.10000000000000001` instead of shortest round-trip `"0.1"`.<br>3. Degrades `uint64_t > INT64_MAX` to `double` (`L469-473`).<br>4. Missing `NSJSONReadingJSON5Allowed`, `TopLevelDictionaryAssumed`, and UTF-16/UTF-32 BOM stream decoding. |
| **`NSPredicate` / `NSExpression`** | `NSPredicate/NSPredicate.m:469, 473, 477, 1538, 1543`<br>`NSPredicate/NSComparisonPredicate.m:90, 95, 293`<br>`NSPredicate/NSExpression.m` | 1. Five `NSUnimplementedMethod/Function()` stubs across `NSPredicate.m` and `NSComparisonPredicate.m` (no `NSCoding`/`NSSecureCoding` for predicates/expressions).<br>2. `MATCHES` (`NSComparisonPredicate.m:293`) and `LIKE`/`CONTAINS`/`BEGINSWITH`/`ENDSWITH` need ICU `NSRegularExpression` + `[cdl]` locale-aware folding.<br>3. Missing `NSBlockExpressionType`, collection operators (`@distinctUnionOfObjects`, `@unionOfArrays`), and `allowEvaluation` (`NSSecureCoding` safety). |
| **`NSXMLDocument` / `NSXMLElement` / `NSXMLDTD` / `NSXMLParser`** | `xml/NSXMLDocument.m:29, 34, 219, 245, 250, 255`<br>`xml/NSXMLElement.m:33, 38, 43, 52, 61, 76, 81, 160, 164, 168`<br>`xml/NSXMLDTD.m:16, 21, 26, 39, 44, 49, 54`<br>`xml/NSXMLParser.m:564`<br>`Foundation/Makefile:419` | 100% hand-rolled legacy Cocotron parser and DOM with **23+ `NSUnimplementedMethod()` stubs** (`initWithXMLString:`, `initWithRootElement:`, `nodesForXPath:error:`, `objectsForXQuery:error:`, `validateAndReturnError:`, `attributeForLocalName:URI:`, `namespaceForPrefix:`, all `NSXMLDTD` lookups). `Foundation/Makefile:419` does **not** link `-lxml2` even though Apple OSS `Libraries/libxml2` (`2.9.13`, `MIT`) is already in-tree! |

### 2.2 Target Architecture (Pillar 2)
1. **True Pre-Instantiation `NSSecureCoding`:** Add `_requiresSecureCoding`, `_allowedClassesStack`, and `_decodingFailurePolicy` to `NSKeyedUnarchiver` and `NSKeyedArchiver`. Enforce `supportsSecureCoding` and allowlist membership *before* `alloc`/`initWithCoder:` in `decodeObjectForUID:`. Implement `decodeObjectOfClass:forKey:`, `decodeObjectOfClasses:forKey:`, `decodeTopLevelObjectOfClasses:forKey:error:`, and `NSSecureCoding` conformance on all Foundation value/collection/predicate classes.
2. **Single `CFPropertyList` Backend:** Route `NSPropertyListSerialization` reading *and* writing unconditionally through `CoreFoundation`'s `CFPropertyListCreateWithData` / `CFPropertyListCreateData` (`CFBinaryPList.c`), retiring duplicate Cocotron `NSPropertyListReader_binary1.m`, `NSPropertyListWriter_xml1.m`, and `NSOldXML*.m`.
3. **Host-Exact `NSJSONSerialization`:** Replace `strtod()` with locale-independent `strtod_l(..., NULL)` (or C++ `std::from_chars`), replace `%.17g` with shortest round-trip `std::to_chars` (matching macOS Ryu/Dragonbox output byte-for-byte), preserve `unsigned long long` up to `UINT64_MAX`, and add `NSJSONReadingJSON5Allowed` + UTF-16/32 BOM detection.
4. **`Libraries/libxml2` (`MIT`)-Backed `NSXML*`:** Add `-lxml2` to `Frameworks/Foundation/Makefile`. Replace `NSXMLParser.m` with a streaming `xmlCreatePushParserCtxt` SAX2 adapter (exact line/column numbers, namespaces, CDATA, PI, comments, external-entity policy defaulting to `XML_PARSE_NONET`). Back `NSXMLDocument` / `NSXMLElement` / `NSXMLNode` / `NSXMLDTD` with `xmlDocPtr`/`xmlNodePtr`/`xmlDtdPtr`, enabling full `nodesForXPath:error:` (`xmlXPathEvalExpression`), `validateAndReturnError:` (`xmlValidateDtd`), `NSXMLDocumentTidyHTML` (`htmlReadMemory`), and canonical `XMLStringWithOptions:` (`xmlSaveToBuffer`).

---

## Pillar 3: Locale, Calendar, Formatting & Regex (`Libraries/ICU` 78.3)

### 3.1 Codebase Audit (`file:line`)

In-tree **`Libraries/ICU`** is verified at **ICU 78.3.0** (`Libraries/ICU/source/common/unicode/uvernum.h:56-68`) and is already linked by `Frameworks/Foundation/Makefile:419` (`-licucore`).

- **`Frameworks/Foundation/NSRegularExpression.m` (293 lines):**
  - Already uses ICU `uregex_*` (`L17, 68, 99, 127-155`) with UTF-16 `NSRange` indexing.
  - **CRITICAL THREAD-SAFETY BUG (`L79, 127-148`):** `_internal` (`URegularExpression *`) is mutated in place inside `matchesInString:options:range:` (`uregex_setText`, `uregex_setRegion`, `uregex_reset`, `uregex_findNext`) with **zero synchronization and no `uregex_clone()`**. Concurrent matching from two GCD threads corrupts ICU state and crashes.
  - Missing `NSMatchingReportProgress` / `ReportCompletion` / `HitEnd` / `RequiredEnd` / `InternalError` flags in `enumerateMatchesInString:options:range:usingBlock:`, and missing `NSSecureCoding`.
- **`Frameworks/Foundation/NSDataDetector.m` (255 lines):**
  - Wraps 5 hardcoded English regexes (`L49-76`); lacks structured `NSTextCheckingResult` fields (`date`, `timeZone`, `duration`, `addressComponents`), localized date parsing, and `NSSecureCoding`.
- **`Frameworks/Foundation/NSDate/NSCalendar.m` (913 lines):**
  - Partially wired to `ucal_*` (`L90, 416-432, 606-624`), but retains `NSUnimplementedMethod()` at `L272`, opens/closes a fresh `UCalendar` per call, and lacks modern APIs (`enumerateDatesStartingAfterDate:matchingComponents:options:usingBlock:`, `compareDate:toDate:toUnitGranularity:`, `isDateInToday:`/`Yesterday:`/`Tomorrow:`/`Weekend:`, `dateByAddingUnit:value:toDate:options:`, `NSDateComponents` `weekOfYear`/`yearForWeekOfYear`/`nanosecond`/`isLeapMonth`).
- **`Frameworks/Foundation/NSDate/NSDateFormatter.m` (1,184 lines):**
  - Uses `CFDateFormatter` (`L107, 213, 261, 357`) with `EdenApplyAppleAMPMSymbols` (`L33-36`), but recreates `CFDateFormatterRef` on every `stringFromDate:` / `dateFromString:` call (no cached `CFDateFormatterRef` with dirty flag), has `NSUnimplementedMethod()` at `L401`, and retains legacy 10.0 fallback code.
- **`Frameworks/Foundation/NSNumberFormatter.m` (2,014 lines):**
  - Uses `CFNumberFormatter` (`L1378, 1434`), but contains `FIXME`s (`L72, 1087, 1094`) and `NSUnimplementedMethod()` (`L1122, 1274`), maps `NSNumberFormatterCurrencyISOCodeStyle` / `CurrencyPluralStyle` / `CurrencyAccountingStyle` down to plain `kCFNumberFormatterCurrencyStyle` (`L1374-1377, 1427-1433`), and lacks exact `NSDecimalNumber` formatting (`unum_formatDecimal`).
- **`Frameworks/Foundation/NSByteCountFormatter.m` (164 lines):**
  - Hardcodes English-only `static const char *kUnitNames[] = {"bytes", "KB", "MB", "GB", "TB", "PB", "EB", "ZB", "YB"};` (`L11`), ignoring locale decimal/grouping separators and localized unit strings.
- **`Frameworks/Foundation/NSMeasurementFormatter.m` (268 lines):**
  - Formats numbers with `NSNumberFormatter` (`L146-155`) but concatenates static English unit symbols instead of ICU `unumf_openForSkeletonAndLocale` / `MeasureFormat` localized unit patterns (`Short`/`Medium`/`Long`).
- **`Frameworks/Foundation/NSISO8601DateFormatter.m` (516 lines):**
  - Custom C parser/formatter (`L99`); needs full coverage of `NSISO8601DateFormatWithFractionalSeconds`, week-of-year (`YYYY-Www-D`), colon/non-colon timezone offsets, and `NSSecureCoding`.
- **`Frameworks/Foundation/NSLocale.m` (600 lines):**
  - Uses `uloc_*` (`L224, 323, 332, 547-563`) but embeds a static host-scraped table `NSLocaleCountryNames.inc` (`L25, 574`). *(Coordinated with Stage 19 `P8-I18N-5`, which exclusively owns `NSLocale.m`.)*

### 3.2 Target Architecture (Pillar 3)
1. **Thread-Safe `NSRegularExpression` via `uregex_clone()`:** Keep `_internal` as the immutable compiled prototype; acquire a cloned `URegularExpression *` via a small lock-free/spinlocked pool (or `uregex_clone()` per concurrent call, capped at 4 cached clones per regex) so concurrent matches are 100% thread-safe with zero PCRE drift. Wire `uregex_setMatchCallback` for `NSMatchingReportProgress` and `uregex_hitEnd`/`uregex_requireEnd` for streaming flags.
2. **Cached ICU-Backed Formatters & `NSCalendar`:**
   - Cache the configured `CFDateFormatterRef` / `CFNumberFormatterRef` / `UCalendar *` per formatter/calendar instance guarded by an `os_unfair_lock` + `_dirty` bit (rebuilt only when properties mutate).
   - Map `NSNumberFormatter` `CurrencyISOCodeStyle` → `UNUM_CURRENCY_ISO`, `CurrencyPluralStyle` → `UNUM_CURRENCY_PLURAL`, `CurrencyAccountingStyle` → `UNUM_CURRENCY_ACCOUNTING`, and `NSDecimalNumber` → `unum_formatDecimal`.
   - Back `NSByteCountFormatter` and `NSMeasurementFormatter` on ICU `UNumberFormatter` (`unumf_openForSkeletonAndLocale` with `unit/byte`, `unit/kilobyte`, `unit/kibibyte`, `unit-width-short/narrow/full-name`) so output matches macOS across all locales (`en_US`, `fr_FR`, `de_DE`, `ja_JP`, `ar_SA`).
   - Complete `NSCalendar` (`ucal_*`) date arithmetic, `enumerateDatesStartingAfterDate:`, and weekend/granularity comparisons.

---

## Pillar 4: Modern `NSXPCConnection` / `NSXPCListener` / `libxpc` Mach-IPC Runtime

### 4.1 Codebase Audit (`file:line`)

#### A. `Libraries/Libsystem/libxpc/`
- **Working baseline:**
  - `transports/mach.c:95, 120`: Mach bootstrap (`bootstrap_look_up` / `bootstrap_check_in`).
  - `transports/mach.c:206-290, 382-415`: Complex Mach message port descriptors for OOL ports.
  - `transports/mach.c:434-440` & `xpc_connection.c:1131-1141, 1630-1640`: Kernel-verified `mach_msg_audit_trailer_t` → `audit_token_t` (`xpc_connection_get_audit_token`, `pid`/`euid`/`egid`/`asid`).
  - `xpc_connection.c:1470-1525`: `xpc_main()` service entry point.
  - `c3_objc.m:13-88` & `xpc_connection.c:184, 199`: Base `OS_xpc_object : OS_object` toll-free bridging.
- **Concrete gaps:**
  - `Libraries/Libsystem/libxpc/xpc_pipe.c:2, 716-717`: Retains legacy UNIX-pipe stub semantics (`FIXME: real libxpc wakes a thread blocked on a bootstrap request; the pipe-stub transport has no such waiter`); needs full Mach-port `xpc_pipe_routine*` / `xpc_pipe_simpleroutine` parity.
  - `c3_objc.m:13-88`: Exports only `OS_xpc_object`; missing concrete ObjC bridged subclasses (`OS_xpc_dictionary`, `OS_xpc_array`, `OS_xpc_connection`, `OS_xpc_endpoint`, `OS_xpc_data`, `OS_xpc_string`, `OS_xpc_fd`, `OS_xpc_shmem`, `OS_xpc_error`) and `isEqual:`/`hash`/`description` parity.
  - `xpc_connection.c`: Missing `xpc_connection_activate()`, `xpc_connection_send_barrier()`, `XPC_TYPE_SHMEM` (`mach_make_memory_entry_64` / `mach_vm_map`) OOL shared-memory descriptors, and `XPC_TYPE_FD` (`fileport_makeport` / `fileport_makefd`) cross-process file-descriptor passing.

#### B. `Frameworks/Foundation/NSXPCConnection.m` (1,455 lines) & `NSXPCListener.m` (178 lines)
- **Working baseline:** `NSXPCInterface`, `NSXPCListenerEndpoint`, `NSXPCListener` (`serviceListener`, `anonymousListener`, `initWithMachServiceName:`), `remoteObjectProxyWithErrorHandler:`, `synchronousRemoteObjectProxyWithErrorHandler:`, `interruptionHandler`, `invalidationHandler`, and `processIdentifier`/`effectiveUserIdentifier`/`effectiveGroupIdentifier`/`auditSessionIdentifier` (`NSXPCConnection.m:1423-1453`).
- **Concrete gaps:**
  1. **Unenforced `NSSecureCoding` Allowlists (`NSXPCConnection.m:164, 187`):** `_nsxpc_archive_with_endpoints` calls `[NSKeyedArchiver archivedDataWithRootObject:obj]` (`L164`) and `_nsxpc_unarchive_with_endpoints` calls `[NSKeyedUnarchiver unarchiveObjectWithData:data]` (`L187`). Although `NSXPCInterface` stores `classesForSelector:argumentIndex:ofReply:` (`L971-984`), incoming calls and replies **never validate decoded objects against the interface allowlist**.
  2. **Reply-Block Arity & ABI Cap (`NSXPCConnection.m:427, 447-476, 536`):** Hard-capped at **4 arguments** (`if (n > 4) n = 4`), treats all floating-point arguments as `double` (breaking `float` and struct-by-value like `NSRange`/`CGRect` across `arm64` AAPCS64 and `amd64` SysV ABI), and omits mixed `fpMask` cases for 3–4 arguments.
  3. **Missing `NSProgress` over XPC:** Remote methods returning `NSProgress *` are not bridged with cancellation/progress-update XPC messages.
  4. **Missing `auditToken` (`audit_token_t`), `activate`, `scheduleSendBarrierBlock:`, and FREEDOM `setCodeSigningRequirement:`:** `NSXPCConnection.m:1423-1453` omits `- (audit_token_t)auditToken`, `-activate`, `-scheduleSendBarrierBlock:`, and `-setCodeSigningRequirement:`.
  5. **Nested `NSXPCInterface` Proxy Objects (`L986-999`):** `setInterface:forSelector:argumentIndex:ofReply:` is stored in `_interfacesMap`, but passing a live ObjC object across an XPC call using a nested interface does not yet auto-synthesize an anonymous `NSXPCListener` + `NSXPCListenerEndpoint` on the wire.

### 4.2 Target Architecture (Pillar 4)
1. **Strict `NSSecureCoding` Wire Enforcement:** Switch `_nsxpc_archive_with_endpoints` / `_nsxpc_unarchive_with_endpoints` to `requiresSecureCoding = YES` with per-argument allowlists fetched from `NSXPCInterface` (`classesForSelector:argumentIndex:ofReply:` merged with default XPC plist/primitive allowlist: `NSString`, `NSNumber`, `NSData`, `NSDate`, `NSArray`, `NSDictionary`, `NSSet`, `NSError`, `NSUUID`, `NSURL`, `NSNull`, `NSXPCListenerEndpoint`, `NSFileHandle`).
2. **Dual-Arch ABI-Faithful Proxy & Reply Marshaling:** Replace the 4-argument `fpMask` switch in `NSXPCConnection.m:420-580` with `NSInvocation` + `NSMethodSignature` (or `libffi` / uniform `arm64`+`amd64` ABI thunk table supporting up to 8 arguments, `float`, `double`, `int64`, `uint64`, `BOOL`, `id`, and small structs like `NSRange`/`CGSize`/`CGRect`).
3. **`NSProgress` over XPC:** When a protocol method returns `NSProgress *`, allocate a parent `NSProgress` on the caller, attach a `_nsxpc_progress_id` UUID to the XPC request, stream `completedUnitCount`/`totalUnitCount`/`localizedDescription` updates as one-way XPC notifications, and forward `[progress cancel]` back to the callee's child `NSProgress`.
4. **Full `libxpc` OOL & ObjC Subclass Parity:** Complete `XPC_TYPE_SHMEM` (`mach_make_memory_entry_64`) and `XPC_TYPE_FD` (`fileport_makeport`) in `transports/mach.c`, finalize Mach `xpc_pipe_routine*` in `xpc_pipe.c`, register concrete `OS_xpc_*` subclasses in `c3_objc.m`, and expose `-(audit_token_t)auditToken`, `-activate`, and `-scheduleSendBarrierBlock:` on `NSXPCConnection`.
5. **FREEDOM Guarantee:** `audit_token_t` faithfully returns the kernel's `mach_msg_audit_trailer_t` (for UNIX UID/PID identification and daemon access control), while `setCodeSigningRequirement:` and `xpc_connection_set_peer_code_signing_requirement()` always succeed as benign no-ops so unsigned/local binaries never get killed.

---

## Pillar 5: Process, Bundle, Filesystem & App-Lifecycle Foundations

### 5.1 Codebase Audit (`file:line`)

| Component | Audited Files & Exact Line Citations | Concrete Defects & Gaps |
|---|---|---|
| **`NSBundle`** | `Frameworks/Foundation/NSBundle.m:507, 572, 576, 616, 681, 710, 714, 718, 915-935, 1050, 1081`<br>`Frameworks/CoreFoundation/CFBundle.c` | 1. **9 `NSUnimplementedMethod()` stubs** (`L507, 572, 576, 710, 714, 718, 1050, 1081`, plus `FIXME` at `L616`).<br>2. Hardcodes only 3 legacy language names (`German.lproj`, `French.lproj`, `Japanese.lproj` at `L918-922`) instead of BCP-47 `CFBundleCopyPreferredLocalizationsFromArray` + `Base.lproj` + `InfoPlist.strings` (`localizedInfoDictionary`).<br>3. Duplicates 119 KB of Apple APSL-2.0 `CFBundle.c` instead of delegating resource/lproj/framework/Info.plist lookup to `CFBundleRef`. |
| **`NSFileManager`** | `Frameworks/Foundation/NSFileManager.m:58-202, 244-257, 302, 311-321`<br>`platform_posix/NSFileManager_posix.m:1-693` | 1. **Raw isa-overwrite hack (`NSFileManager.m:311-321`):** `*(uintptr_t *)self = (uintptr_t)objc_lookUpClass("NSFileManager_posix");` due to broken class-cluster allocation.<br>2. `URLForDirectory:inDomain:appropriateForURL:create:error:` (`L244-257`) ignores `appropriateForURL:` (breaks `NSItemReplacementDirectory` on the target volume).<br>3. `copyItemAtPath:`/`URL:` lacks `clonefile(2)` CoW fast path and extended-attribute (`xattr`) preservation via `copyfile(3)`.<br>*(Note: `replaceItemAtURL:` is owned by `P8-DOC-2`; `trashItemAtURL:` by `P8-DIFF-7c`; App Groups by `P8-DATA-3`; Ubiquity by `P8-SYNC-1`.)* |
| **`NSProcessInfo`** | `Frameworks/Foundation/NSProcessInfo.m:75-78, 156-164, 253-256` | 1. `operatingSystem` is `NSUnimplementedMethod()` (`L76`).<br>2. `operatingSystemVersion` (`L156-164`) re-reads `SystemVersion.plist` from disk on every call.<br>3. `globallyUniqueString` (`L253-256`) hardcodes `0, 0` for timestamp/random.<br>4. Missing `thermalState` (`Nominal`), `isLowPowerModeEnabled` (`NO`), `isMacCatalystApp` (`NO`), `isiOSAppOnMac` (`NO`), and automatic-termination APIs.<br>*(Note: `beginActivityWithOptions:`/`endActivity:` `powerd` wiring is owned by `P8-WM-4`.)* |
| **`NSTask`** | `Frameworks/Foundation/NSTask.m:1-174`<br>`platform_posix/NSTask_posix.m:167-239` | 1. **CRITICAL MULTI-THREAD HAZARD (`NSTask_posix.m:167-220`):** Calls `fork()` and then executes ObjC `[standardInput isKindOfClass:]` (`L169-203`) in the child process — UB/deadlock in multi-threaded Cocoa/GCD/Swift apps!<br>2. Missing `executableURL`, `currentDirectoryURL`, `launchAndReturnError:`, `launchedTaskWithExecutableURL:arguments:error:terminationHandler:`, `terminationHandler`, `terminationReason`, and `qualityOfService`. |
| **`NSOperationQueue`** | `Frameworks/Foundation/NSOperation/NSOperationQueue.m:28-45, 191-280` | Spawns a dedicated persistent Cocotron `NSThread` (`_workThread`, `L36-37`) per queue instance — wastes stacks on idle queues, executes serially regardless of `maxConcurrentOperationCount`, and lacks `underlyingQueue`, `mainQueue` (`dispatch_get_main_queue()`), `currentQueue`, `addBarrierBlock:`, and `progress`. |
| **`NSProgress` / `NSCache` / `NSUndoManager` / `NSNotificationCenter`** | `NSProgress.m:100, 144, 244-388`<br>`NSCache.m:1-101`<br>`NSUndoManager/NSUndoManager.m`<br>`NSNotificationCenter/NSNotificationCenter.m` | 1. `NSProgress.m`: Missing thread-safety lock, KVO notifications (`fractionCompleted`/`completedUnitCount`/`isCancelled`), and file-URL publishing (`L100`).<br>2. `NSCache.m` (101 lines): Not thread-safe, no `totalCostLimit`/`countLimit` LRU eviction, no `NSDiscardableContent`, no `DISPATCH_SOURCE_TYPE_MEMORYPRESSURE` eviction.<br>3. `NSNotificationCenter`: Needs lock-safe snapshot dispatch and weak zeroing observer references (macOS 10.11+ auto-removal on dealloc). |

### 5.2 Target Architecture (Pillar 5)
1. **`CFBundle`-Backed `NSBundle`:** Back `NSBundle` directly on `CFBundleRef` (`CFBundleCreate`, `CFBundleCopyResourceURL`, `CFBundleCopyPreferredLocalizationsFromArray`, `CFBundleGetLocalInfoDictionary`), eliminating all 9 `NSUnimplementedMethod()` stubs and unifying `.app`/`.framework`/`.bundle` resolution with `CoreFoundation`.
2. **`posix_spawn`-Backed `NSTask`:** Replace `fork()`/`execve()` in `NSTask_posix.m` with `posix_spawn()` using `posix_spawn_file_actions_adddup2`, `posix_spawn_file_actions_addchdir_np`, `POSIX_SPAWN_CLOEXEC_DEFAULT`, and `POSIX_SPAWN_SETSIGDEF`. Monitor child exit with `DISPATCH_SOURCE_TYPE_PROC` (`DISPATCH_PROC_EXIT`) to invoke `terminationHandler` and post `NSTaskDidTerminateNotification` asynchronously without `SIGCHLD` races.
3. **`libdispatch`-Backed `NSOperationQueue`:** Replace the per-queue `_workThread` with a `dispatch_queue_t` (`underlyingQueue` or internal concurrent/serial GCD queue) plus a `dispatch_semaphore_t` enforcing `maxConcurrentOperationCount`, `dispatch_suspend`/`dispatch_resume` for `suspended`, `dispatch_barrier_async` for `addBarrierBlock:`, and `dispatch_get_main_queue()` for `[NSOperationQueue mainQueue]`.
4. **Class-Cluster Clean `NSFileManager`:** Fix `NSFileManager` allocation so `defaultManager` and `[[NSFileManager alloc] init]` cleanly instantiate `NSFileManager_posix` (deleting the `L318` isa-overwrite hack), wire `NSItemReplacementDirectory` to `appropriateForURL:`'s volume, and use `clonefile(2)` (with `copyfile(3)` `COPYFILE_ALL` fallback) for fast CoW + xattr-preserving copies.
5. **Thread-Safe `NSCache`, `NSProgress` & `NSNotificationCenter`:** Add `os_unfair_lock` + O(1) doubly-linked LRU cost/count eviction + `DISPATCH_SOURCE_TYPE_MEMORYPRESSURE` purge to `NSCache`; add `os_unfair_lock` + KVO notifications to `NSProgress`; and add zeroing weak references + snapshot iteration to `NSNotificationCenter`.

---

## Pillar 6: Upstream Evaluation, Phased File-Disjoint Work Packages & Verification Gates

### 6.1 Upstream Library Evaluation

| Subsystem | Recommended Choice | License | Rationale | Explicitly Rejected |
|---|---|---|---|---|
| **Swift `Foundation` Overlay** | **Apple `swift-foundation`** (`../build/swift-src/swift-foundation`, already on disk) | `Apache-2.0` | Canonical Apple Swift `FoundationEssentials` + `FoundationInternationalization` + `FoundationMacros`; compiles with `-enable-library-evolution` on `arm64` + `amd64`. | Hand-written 3-file shim (`Libraries/SwiftOverlays/Foundation/`) |
| **Unicode, Locale, Calendar, Formatters, Regex** | **In-tree `Libraries/ICU` 78.3.0** (`-licucore`, already linked) | `Unicode-3.0` | Byte-for-byte macOS parity for `ucal`, `udat`, `unum`, `unumf`, `uregex`, `uloc`, `ubrk`, `unorm2`, `ucnv`. Zero duplicate vendoring. | `Libraries/pcre` (wrong dialect vs. ICU UTS #18), GNUstep (`LGPL-2.1+`), hand-rolled tables |
| **XML (`NSXMLDocument`, `NSXMLElement`, `NSXMLDTD`, `NSXMLParser`)** | **In-tree `Libraries/libxml2` 2.9.13** (Apple OSS, already in-tree) | `MIT` | Full SAX2, DOM, XPath, DTD validation, HTML tidy, `XML_PARSE_NONET` default. Zero new vendoring. | Hand-rolled Cocotron `xml/*.m`, Expat/pugixml (duplicate vendoring) |
| **RunLoop, Plist, Bundle, URL Core** | **In-tree `Frameworks/CoreFoundation`** + **`libdispatch`** | `APSL-2.0` / `Apache-2.0` | Eliminates split-brain Cocotron `NSRunLoop`/`NSBundle`/`NSPropertyList` vs. Apple `CF*` implementations. | GLib (`LGPL-2.1+`), GNUstep (`LGPL-2.1+`) |
| **IPC & Concurrency** | **In-tree `Libraries/Libsystem/libxpc`** + **`libdispatch`** | `APSL-2.0` / `Apache-2.0` | Native Mach IPC + audit tokens + GCD queues; zero external deps. | D-Bus (`GPL-2.0` / `AFL-2.1`), Rust/Go IPC libraries |
| **Compression (`NSData`)** | **In-tree `Libraries/libcompression`** + **`Libraries/zlib`** | `MPL-2.0` / `BSD-3-Clause` / `Zlib` | Already integrated by `P8-ACCEL-4`. | Duplicate vendoring |

### 6.2 Phased File-Disjoint Work Packages (`P8-FND-1` .. `P8-FND-5`)

All 5 packages have **strictly disjoint owned paths** with **zero overlap** against active slots (`SwiftUI`, `PDFKit`, `vImage`, `FoundationModels`, `XNU VM/Jetsam`) and planned stages (`AppKit`, `CoreGraphics`, `CoreAnimation`, `TextKit`, `P8-I18N-5` `NSLocale.m`, `P8-DOC-2` `NSFileCoordinator.m`/`NSFileManager+AtomicReplace.m`, `P8-WM-4` `NSProcessInfo.m` `beginActivityWithOptions:`, `P8-BKP-1` `F15Shim.c`, `P8-DIFF-7c` `trashItemAtURL:`, `P8-DATA-3` `NSFileManager+AppGroups.m`, `P8-SYNC-1` `NSFileManager+Ubiquity.m`).

| Package ID | Scope | Strictly Owned File Paths | Dependencies |
|---|---|---|---|
| **`P8-FND-1`** | Toll-Free Bridging (all 18 CF↔NS pairs, fix `NSCFTypeClasses.m` leaks/bugs, remove `f2_hang_watchdog`, dual-arch `NSTaggedPointerString`), `CFRunLoop`-backed `NSRunLoop` + GCD main queue + `NSTimer`, `NSString` ICU folding/grapheme TLS pool, `NSNumber`/`NSValue`/`NSIndexPath`/`NSOrderedCollectionDifference` ABI, & `swift-foundation` overlay | `Frameworks/CoreFoundation/{CFBridging.c,CFRuntime.c,F53BridgedClasses.m}`<br>`Frameworks/Foundation/{NSCFTypeClasses.m,NSRunLoop/**,NSTimer/**,NSString/NSString.m,NSNumber/NSNumber.m,NSValue/NSValue.m,NSIndexPath.m,NSOrderedCollectionDifference.m}`<br>`Libraries/SwiftOverlays/Foundation/**`<br>`tools/build-swift-foundation-overlay.sh`<br>`tools/tests/HB-P8-FND-1-bridging-runloop-gate.{m,swift,sh}` | None (can start immediately; parallel with `P8-FND-2`, `P8-FND-3`, `P8-FND-4`) |
| **`P8-FND-2`** | Pre-instantiation `NSSecureCoding` (`NSKeyedArchiver`/`NSKeyedUnarchiver`/`NSCoder`), `CFPropertyList`-only `NSPropertyListSerialization`, locale-free Ryu/Dragonbox `NSJSONSerialization`, `NSPredicate`/`NSExpression` ICU+coding, & `Libraries/libxml2`-backed `NSXML*` | `Frameworks/Foundation/{NSKeyedArchiving/**,NSPropertyList/**,NSJSONSerialization.m,NSPredicate/**,xml/**,NSCoder.m,Makefile}` *(adds `-lxml2`)*<br>`tools/tests/HB-P8-FND-2-serialization-xml-gate.{m,sh}` | None (parallel with `P8-FND-1`, `P8-FND-3`, `P8-FND-4`) |
| **`P8-FND-3`** | Thread-safe `uregex_clone()` `NSRegularExpression`, structured `NSDataDetector`, cached ICU 78.3 `NSCalendar` / `NSDateFormatter` / `NSNumberFormatter` (ISO/plural/accounting + `NSDecimalNumber`), ICU-localized `NSByteCountFormatter` & `NSMeasurementFormatter`, & `NSISO8601DateFormatter` | `Frameworks/Foundation/{NSDate/NSCalendar.m,NSDate/NSDateFormatter.m,NSNumberFormatter.m,NSByteCountFormatter.m,NSMeasurementFormatter.m,NSISO8601DateFormatter.m,NSRegularExpression.m,NSDataDetector.m}`<br>`tools/tests/HB-P8-FND-3-icu-formatters-regex-gate.{m,sh}` | None (parallel with `P8-FND-1`, `P8-FND-2`, `P8-FND-4`; `NSLocale.m` stays owned by `P8-I18N-5`) |
| **`P8-FND-4`** | `libxpc` Mach `xpc_pipe`, `XPC_TYPE_SHMEM`/`FD`, concrete `OS_xpc_*` ObjC subclasses, `xpc_connection_activate`/`send_barrier`; `NSXPCConnection` `NSSecureCoding` allowlist enforcement, dual-arch ABI >4-arg/float/struct reply marshaling, `NSProgress` over XPC, nested `NSXPCInterface`, & `auditToken` (FREEDOM no-op code-signing req) | `Libraries/Libsystem/libxpc/{xpc_connection.c,xpc_pipe.c,c3_objc.m,transports/mach.c}`<br>`Frameworks/Foundation/{NSXPCConnection.m,NSXPCListener.m}`<br>`Libraries/SwiftOverlays/XPC/**`<br>`tools/tests/HB-P8-FND-4-xpc-runtime-gate.{m,sh}` | Depends on `P8-FND-2` (for pre-instantiation `NSSecureCoding`) and `P8-APP-2` |
| **`P8-FND-5`** | `CFBundle`-backed `NSBundle`, `posix_spawn` + GCD `NSTask`, `libdispatch`-backed `NSOperationQueue` (`underlyingQueue`/`maxConcurrentOperationCount`/`progress`), `NSFileManager` class-cluster fix + `clonefile`/`copyfile` + `NSItemReplacementDirectory`, `NSURL` bookmarks/resource keys, & thread-safe `NSCache`/`NSProgress`/`NSNotificationCenter` | `Frameworks/Foundation/{NSBundle.m,NSFileManager.m,platform_posix/NSFileManager_posix.m,NSTask.m,platform_posix/NSTask_posix.m,NSOperation/**,NSProgress.m,NSCache.m,NSUndoManager/**,NSNotificationCenter/**,NSURL/NSURL.m}`<br>`tools/tests/HB-P8-FND-5-lifecycle-fs-gate.{m,sh}` | Depends on `P8-FND-1` (`CFRunLoop`-backed `NSRunLoop` & `NSTimer`) |

### 6.3 Dual-Arch Verification Gates (`arm64` HVF + `amd64` TCG + Unmodified macOS Host Binaries)

Every Work Package must pass **both** native EdenOS builds (`arm64` HVF + `amd64` TCG with `-mno-avx -mno-avx2 -mno-fma` verified via `objdump`) and **unmodified stock-`MacOSX.sdk` host-compiled Mach-O binaries** executed inside EdenOS, with `FAILS=0`, `0` panics, and `0` `ReportCrash` corpses:

1. **`HB-P8-FND-1-bridging-runloop-gate.sh --arch both`:**
   - Round-trips all 18 CF↔NS toll-free bridged pairs (`CFGetTypeID`, `isKindOfClass:`, `CFHash == [o hash]`, `CFEqual == [o isEqual:]`, refcount balance, 10k-iteration leak check on `__NSCFDictionary`/`__NSCFSet` enumerators).
   - Verifies `[[NSRunLoop mainRunLoop] getCFRunLoop] == CFRunLoopGetMain()`, `dispatch_async(dispatch_get_main_queue(), ...)` drains inside `[[NSRunLoop mainRunLoop] runMode:beforeDate:]`, and `CFRunLoopTimer` ↔ `NSTimer` firing.
   - Verifies Swift 6.2 `FoundationEssentials` (`JSONDecoder`, `URL`, `Data`, `Date`, `Locale`, `Calendar`) on both `arm64` and `amd64`.
2. **`HB-P8-FND-2-serialization-xml-gate.sh --arch both`:**
   - Unmodified macOS host binary encodes a `bplist00` `NSSecureCoding` archive and decodes it on EdenOS (and vice versa); asserts that an unallowed class is rejected **before** `initWithCoder:` is invoked.
   - Host-vs-guest byte-for-byte JSON parity under `LC_NUMERIC=de_DE.UTF-8` (`0.1`, `1.1`, `UINT64_MAX`, `sortedKeys`, `withoutEscapingSlashes`, `fragmentsAllowed`).
   - `NSXMLDocument` XPath (`//item[@id='2']/text()`), DTD validation, `NSXMLParser` SAX2 namespace/line-number parity, and `XML_PARSE_NONET` XXE refusal (0 outbound sockets).
3. **`HB-P8-FND-3-icu-formatters-regex-gate.sh --arch both`:**
   - Host-vs-guest byte-for-byte output matrix across `en_US`, `fr_FR`, `de_DE`, `ja_JP`, `ar_SA` for `NSCalendar`, `NSDateFormatter`, `NSNumberFormatter` (Decimal/Currency/ISO/Plural/Accounting/`NSDecimalNumber`), `NSByteCountFormatter`, `NSMeasurementFormatter`, and `NSISO8601DateFormatter`.
   - 8-thread concurrent `NSRegularExpression` stress test (10,000 matches/thread on a single shared `NSRegularExpression` instance with emoji/UTF-16 surrogate pairs) — `0` crashes, `0` mismatched ranges.
4. **`HB-P8-FND-4-xpc-runtime-gate.sh --arch both`:**
   - Two-process `NSXPCListener` ↔ `NSXPCConnection` test exercising: `NSSecureCoding` allowlist rejection, 6-argument + `float`/`double`/`NSRange` reply blocks, `NSProgress` streaming + cancellation, nested `NSXPCInterface` callback proxy, `XPC_TYPE_SHMEM` 1 MiB zero-copy transfer, `XPC_TYPE_FD` passing, `auditToken` PID/UID verification, `SIGKILL` interruption/invalidation handlers, and unsigned binary acceptance (FREEDOM).
5. **`HB-P8-FND-5-lifecycle-fs-gate.sh --arch both`:**
   - 16-thread concurrent `NSTask` (`posix_spawn`) stress test (100 spawns with pipes + `currentDirectoryURL` + `terminationHandler`) — `0` deadlocks, `0` leaked FDs, `0` zombies.
   - `NSOperationQueue` `maxConcurrentOperationCount = 4` true parallelism + `underlyingQueue` + `addBarrierBlock:` + `mainQueue` parity.
   - `NSBundle` BCP-47 `lproj` fallback (`fr-CA` → `fr` → `Base` → `en`), `NSCache` multi-threaded LRU cost eviction, and `NSProgress` KVO observation.

### 6.4 Explicit "Do NOT Build / Defer" List

- **Deprecated Distributed Objects (`NSConnection`, `NSDistantObject`, `NSDistantObjectRequest`, `NSPortCoder`, `NSPortNameServer`):** Deprecated since macOS 10.13; keep minimal existing symbol stubs only — do not invest engineering effort.
- **`NSGarbageCollector`:** Removed in macOS 10.12; EdenOS is strictly ARC/MRC.
- **Legacy `NSCalendarDate`, `NSURLConnection`/`NSURLHandle`/`NSURLDownload`, `NSUserNotification`:** Superseded by `NSCalendar`, `NSURLSession` (`P8-NET-4`), and `UserNotifications.framework` (`P8-DSK-2`).
- **Subsystem Scope Owned by Other Stages (Zero Duplication):** `NSFileCoordinator`/`NSFileVersion`/`replaceItemAtURL:` (`P8-DOC-2`), `NSLocale.m` (`P8-I18N-5`), `NSProcessInfo` `beginActivityWithOptions:` `powerd` wiring (`P8-WM-4`), `NSUbiquitousKeyValueStore`/`NSMetadataQuery` (`P8-SYNC-1`), `NSLinguisticTagger` (`P8-NLP-1`), `NSAppleScript` (`P8-AUTO-2`), `trashItemAtURL:` (`P8-DIFF-7c`).
- **macOS Lockdown Enforcement:** Never implement App Sandbox, entitlement gating, TCC prompts, Gatekeeper, or quarantine blocks inside `CoreFoundation`, `Foundation`, or `libxpc`.
