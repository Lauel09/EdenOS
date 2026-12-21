# EdenOS App Persistence & Sync Architecture (`CoreData`, `SwiftData`, `cfprefsd` / `NSUserDefaults` App Groups, & FREEDOM Local/Self-Hosted `CloudKit` / `NSUbiquitousKeyValueStore`)

**Track:** Research Track #33 (Research-Only Architecture Memo)  
**Status:** Proposed for Director Review (Stage 33: `P8-DATA-1`..`P8-DATA-4`)  
**Target Architectures:** Dual-arch `arm64` (HVF) + `amd64` (TCG, `-mno-avx -mno-avx2`)  
**Policy Baseline:** Upstream-First, Zero-GPL/AGPL, FREEDOM (Zero Apple ID / iCloud / Sandbox Entitlement Lock-in)

---

## 1. Executive Summary

Unmodified macOS Cocoa, Electron/helper, and SwiftUI apps depend on four tightly coupled persistence layers at launch and runtime: **`CoreData.framework`**, **`SwiftData.framework`**, **`cfprefsd` / `CFPreferences` / `NSUserDefaults` (including App Groups)**, and **`CloudKit.framework` / `NSUbiquitousKeyValueStore` / `NSFileManager` ubiquity hooks**.

Our codebase audit of `/Users/ariya/eden-os/EdenOS` reveals four critical gaps that currently break real macOS apps:

1. **CoreData (`Frameworks/CoreData/`) duplicates SQLite and uses a non-Apple flat blob schema:** `Makefile:54,56,118` compiles a private 9.09 MB hidden copy of `sqlite3.c` (`sqlite_embed.c`) instead of linking in-tree `BSD/lib/libsqlite3` (SQLite `3.46.0`), and `NSSQLitePersistentStore.m:37-45` inherits from `NSAtomicStore` storing all objects as opaque blobs in a single `Z_OBJECT` table loaded entirely into RAM. It cannot open Apple-created CoreData `.sqlite` stores, fails to load `.momd` bundles (`NSManagedObjectModel.m:31-52,77-90`), corrupts entity tables by duplicating uppercase keys (`NSManagedObjectModel.m:68-69`), computes non-Apple FNV-1a entity version hashes (`NSEntityDescription.m:566-606`), and executes `NSManagedObjectContext` `performBlock:`/`performBlockAndWait:` synchronously without queues or locks (`NSManagedObjectContext.m:97-105`).
2. **SwiftData (`SwiftData.framework`) is absent:** No `SwiftData` overlay or `@Model`/`ModelContainer`/`ModelContext`/`#Predicate` runtime exists in `Libraries/SwiftOverlays/`.
3. **`cfprefsd` / `CFPreferences` / `NSUserDefaults` lack App Group containers, shmem caching, XML fallback, and cross-process notifications:** `CoreServices/cfprefsd/store.c:55-120` resolves `~/Library/Containers/<cid>/Data/Library/Preferences` and `~/Library/Preferences`, but has **zero support** for `~/Library/Group Containers/<group>/Library/Preferences/<group>.plist`. `cfprefsd` already implements a lock-free mmap generation table (`store.c:139-184`), yet `Frameworks/CoreFoundation/CFPrefsdClient.c:35-38,159-340` **never calls `CFPREFS_OP_SHMEM_INFO`**, forcing a synchronous XPC round-trip on every single preference read. `store.c:186-229` + `bplist.c` reject XML plists (`<?xml ...`). `NSUserDefaults.m:360-367,577,603` lacks App Group routing, cross-process `NSUserDefaultsDidChangeNotification`, and KVO notifications. `BSD/usr.bin/defaults/defaults.c` omits `-currentHost`/`-host`, `-app`, `-globalDomain`, `rename`, `import`, `export`, `find`, `-array-add`, `-dict-add`, and file-path domains advertised in its own `help()`.
4. **`CloudKit.framework`, `NSUbiquitousKeyValueStore`, and `NSFileManager` ubiquity/App Group APIs do not exist:** Zero `*CloudKit*` or `*Ubiquit*` files exist under `Frameworks/`, and `NSFileManager.m` lacks `containerURLForSecurityApplicationGroupIdentifier:`, `ubiquityIdentityToken`, and `URLForUbiquityContainerIdentifier:`.

**Architectural Recommendation:** Harden EdenOS's existing `CoreData.framework` directly over in-tree `BSD/lib/libsqlite3` + `Libraries/ICU` (rejecting heavy Rust/non-Apple-schema CRDT dependencies like `cr-sqlite` and `automerge-swift`), layer a thin Swift 6.2 `SwiftData` overlay on top of `CoreData` + `libswiftObservation`, complete `cfprefsd` App Group + shmem + `notify_post` wiring, and deliver a FREEDOM local-first `CloudKit.framework` + `NSUbiquitousKeyValueStore` backed by SQLite with optional opt-in self-hosted sync over `Libraries/EdenDAV` (WebDAV) or S3-compatible object storage. This cleanly supersedes the earlier stub-only `CoreData`/`CloudKit` items in `P8-APP-6` (`Docs/fleet/ROADMAP.md:421`) into four file-disjoint Stage 33 work packages (`P8-DATA-1`..`P8-DATA-4`).

---

## 2. Grounded Codebase Audit (`file:line` Inventory)

### 2.1 `Frameworks/CoreData/**`

| File & Line(s) | Current Implementation | Defect / Gap vs. macOS 13–15 ABI |
|---|---|---|
| `Frameworks/CoreData/Makefile:54,56,118` & `sqlite_embed.c:1-3` | Compiles `${.CURDIR:H:H}/contrib/sqlite3/sqlite3.c` (SQLite `3.46.0`, 9.09 MB) directly into `CoreData.framework` with hidden visibility. | **Duplicate SQLite vendoring violation.** Duplicates `BSD/lib/libsqlite3/public/Makefile` (`libsqlite3.so.0`, `-DSQLITE_THREADSAFE=1`, plus `P8-FS-4`'s `-DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_JSON1`). Must remove `sqlite_embed.c` and link `-lsqlite3`. |
| `Frameworks/CoreData/Info.plist:10-16` & `Makefile` | `CFBundleIdentifier = org.cocotron.CoreData`, `CFBundleVersion = 1.0`. No macOS `current-version` (`1518` in host `MacOSX.sdk` `CoreData.tbd`). | Apps/dyld version checks and bundle-ID lookups fail against `com.apple.CoreData`. |
| `Frameworks/CoreData/NSSQLitePersistentStore.m:37-45,404-500` | Subclasses `NSAtomicStore`. `F23CreateSchema` creates flat tables `Z_METADATA (Z_KEY, Z_VALUE)`, `Z_OBJECT (Z_ENTITY, Z_REFERENCE, Z_DATA BLOB)`, `Z_PRIMARYKEY (Z_ENTITY, Z_NEXT)`, `Z_HISTORY_TX/CH/STATE`. `load:` pulls every row of `Z_OBJECT` into RAM. | Incompatible with macOS CoreData SQLite stores (`Z<ENTITY>`, `Z_PK`, `Z_ENT`, `Z_OPT`, `Z_PRIMARYKEY(Z_ENT, Z_NAME, Z_SUPER, Z_MAX)`, `Z_METADATA(Z_VERSION, Z_UUID, Z_PLIST)`, `Z_MODELCACHE`, `ZCHANGE`/`ZTRANSACTION`/`ZTRANSACTIONSTRING`). No WAL mode (`PRAGMA journal_mode=WAL`), no `NSSQLitePragmasOption`, no external binary storage (`._<store>_SUPPORT/_EXTERNAL_DATA/`), OOM on large stores. |
| `Frameworks/CoreData/NSSQLitePersistentStore.m:281-402` | `_migrateToModel:` rewrites `Z_OBJECT` blobs using only `renamingIdentifier` + `defaultValue`. | Ignores `NSMappingModel`, `NSMigrationManager`, and `NSStagedMigrationManager`. |
| `Frameworks/CoreData/NSManagedObjectModel.m:31-52,77-90` | `mergedModelFromBundles:` searches only `pathsForResourcesOfType:@"mom"`. `initWithContentsOfURL:` reads `url` directly as `NSData`. | Fails (`nil`) on `.momd` directories (standard Xcode output), ignores `VersionInfo.plist` (`NSManagedObjectModel_CurrentVersionName`), ignores `.omo` optimized models. |
| `Frameworks/CoreData/NSManagedObjectModel.m:63-75` | `initWithCoder:` inserts every entity **twice** into `_entities`: once under `[entity name]` and again under `[[entity name] uppercaseString]` (`L68-69`). | Corrupts `entities` count, breaks `entitiesByName` iteration and `entityVersionHashesByName`. Omits `NSConfigurations`, `NSEntityVersionHashes`, `NSLocalizationDictionary`. |
| `Frameworks/CoreData/NSEntityDescription.m:566-606` & `NSAttributeDescription.m:82-101` | Computes `versionHash` via custom `F27FNV1a` + Murmur-mix 32-byte digest; ignores `NSStoredVersionHash` from `.mom`/`VersionInfo.plist`. | Guaranteed hash mismatch against `momc`-compiled models and macOS stores, breaking lightweight migration detection. |
| `Frameworks/CoreData/NSAttributeDescription.m:35-36,137-159` | `_valueTransformerName` logs `"UNIMPLEMENTED"`; `allowsExternalBinaryDataStorage` and `allowsCloudEncryption` are unused booleans. | Transformable attributes (`NSSecureUnarchiveFromDataTransformerName`) and external binary blobs do not work. |
| `Frameworks/CoreData/NSManagedObjectContext.m:97-105,296-410,509-670,997-1009` | `performBlock:`/`performBlockAndWait:` invoke `block()` synchronously with zero queue/locking. `executeFetchRequest:` scans all in-memory cache nodes and runs `[storeObjects filterUsingPredicate:]`. `NSBatchInsert/Update/DeleteRequest` materialize all `NSManagedObject`s in RAM and call `[self save:]` (`dictionaryHandler`/`managedObjectHandler` ignored at `L522-528`). `setQueryGenerationFromToken:error:` only retains token pointer. | Data races under concurrent contexts; zero SQL pushdown for `NSPredicate` / `NSFetchRequest`; batch operations OOM; no WAL read-snapshot pinning (`NSQueryGenerationToken`). |
| `Frameworks/CoreData/NSPersistentContainer.m:141-143,180-204` | `initWithName:` creates empty `[[NSManagedObjectModel alloc] init]` instead of loading `<name>.momd`/`.mom` from `[NSBundle mainBundle]`. `performBackgroundTask:` runs synchronously on caller thread. `loadPersistentStoresWithCompletionHandler:` ignores `shouldAddStoreAsynchronously`, doesn't `mkdir -p` `defaultDirectoryURL`, doesn't run `NSStagedMigrationManager`. | Standard `NSPersistentContainer(name: "AppModel")` fails to find any entities at launch. |
| `Frameworks/CoreData/NSPersistentStoreCoordinator.m:125-128,157-159` | `migratePersistentStore:...` is `NSUnimplementedMethod()`; `performBlockAndWait:` runs unlocked. | Store migration API crashes; coordinator lock missing. |
| `Frameworks/CoreData/NSStagedMigrationManager.m:1-36` | Passive data holder only; never invoked during store load. | macOS 14+ staged migrations (`NSLightweightMigrationStage`, `NSCustomMigrationStage`) are no-ops. |
| `Frameworks/CoreData/NSFetchedResultsController.m:59-68,187-245` | Observes only `NSManagedObjectContextDidSaveNotification` and re-executes full `performFetch:` on every save. | Misses unsaved `NSManagedObjectContextObjectsDidChangeNotification` edits; no incremental diffing (`controller:didChangeObject:atIndexPath:forChangeType:newIndexPath:`). |
| Missing macOS 13–15 symbols (`CoreData.tbd` `current-version: 1518`) | Absent: `NSCompositeAttributeDescription`, `NSPersistentCloudKitContainer`, `NSPersistentCloudKitContainerOptions`, `NSPersistentCloudKitContainerEvent`, `NSCloudKitMirroringDelegate`, `NSCoreDataCoreSpotlightDelegate`. | Unmodified macOS 13–15 binaries linking these ObjC classes fail at `dyld` bind time. |

### 2.2 `CoreServices/cfprefsd/**`, `CoreFoundation`, `Foundation`, & `defaults(1)`

| File & Line(s) | Current Implementation | Defect / Gap vs. macOS ABI |
|---|---|---|
| `CoreServices/cfprefsd/main.c:69-76,94-98,309-316` | 6 XPC ops (`GET=1, SET=2, SYNC=3, COPY_KEY_LIST=4, APP_VALUE=5, SHMEM_INFO=6`) on `com.apple.cfprefsd.daemon` / `com.apple.cfprefsd.agent` serial queue. Mutates global `g_store.env.home_dir = req_home`. | Does not accept App Group / container path parameter (`CFPreferencesContainer`). No cross-process `notify_post` on write. |
| `CoreServices/cfprefsd/store.c:55-120,139-298` | Resolves `/Library/Managed Preferences`, `~/Library/Containers/<cid>/Data/Library/Preferences`, `~/Library/Preferences`, `ByHost`, `/Library/Preferences`. Has lock-free mmap shmem generation table (`CFPREFS_SHMEM_SLOTS`) and atomic `mkstemp` + `fchmod` + `fsync` + `rename()` + dir `fsync`. | **Zero support** for `~/Library/Group Containers/<group>/Library/Preferences/<group>.plist`. `read_plist_file` (`L186-229`) calls `bp_decode` (`bplist.c`) only — rejects valid XML plists (`<?xml ...`) written by external tools or legacy apps. |
| `Frameworks/CoreFoundation/CFPrefsdClient.c:35-38,159-340` & `CFPreferences.c:252-403` | Bridges `CFPreferences*` to `_CFPrefsd*` XPC with fallback to local `CFXMLPreferencesDomain`. | **Never calls `CFPREFS_OP_SHMEM_INFO` (op 6).** Every `CFPreferencesCopyValue` / `CopyAppValue` incurs a synchronous XPC round-trip with zero local cache or generation-counter validation. No container/App Group XPC key. |
| `Frameworks/Foundation/NSUserDefaults/NSUserDefaults.m:192-267,360-386,577-615` | `initWithSuiteName:` calls `[self init]` + `addSuiteNamed:suitename`, persisting to `~/Library/Preferences/<suitename>.plist`. `NSUserDefaultsDidChangeNotification` fires only on in-process `setObject:forKey:`/`removeObjectForKey:`. `initWithUser:`, `resetStandardUserDefaults`, `objectIsForcedForKey:` are `NSUnimplementedMethod()`. | Fails to route App Group suite names to `~/Library/Group Containers/<suite>/Library/Preferences/<suite>.plist`. Cross-process writes never trigger `NSUserDefaultsDidChangeNotification` or KVO (`willChangeValueForKey:`/`didChangeValueForKey:`). |
| `BSD/usr.bin/defaults/defaults.c:307-370` | Implements `read`, `read-type`, `write`, `delete`, `domains`, `help`. | Missing `-currentHost`/`-host`, `-app`, `-globalDomain`, `rename`, `import`, `export`, `find`, `-array-add`, `-dict-add`, `-date`, and direct `.plist` file-path domains (despite `help()` advertising them at `L307-347`). |

### 2.3 Ubiquity, App Groups & `CloudKit`

- **`Frameworks/CloudKit/`:** Does not exist (0 files). Host `MacOSX.sdk` `CloudKit.tbd` specifies `install-name: /System/Library/Frameworks/CloudKit.framework/Versions/A/CloudKit`, `current-version: 2300.147.2`.
- **`NSUbiquitousKeyValueStore`:** Does not exist (0 files anywhere in `Frameworks/Foundation/`).
- **`Frameworks/Foundation/NSFileManager.m` & `Headers/Foundation/NSFileManager.h`:** Missing `containerURLForSecurityApplicationGroupIdentifier:`, `ubiquityIdentityToken`, `URLForUbiquityContainerIdentifier:`, `isUbiquitousItemAtURL:`, `startDownloadingUbiquitousItemAtURL:error:`, and `evictUbiquitousItemAtURL:error:`.

### 2.4 Seam Alignment with `Docs/fleet/ROADMAP.md` & Existing Research Memos

| Existing WP / Memo | Seam Boundary (Zero Overlap) |
|---|---|
| `P8-APP-6` (`ROADMAP.md:421`) | Previously scoped minimal `CoreData` fixes + ABI-only `CloudKit` stub returning `CKErrorNotAuthenticated`. Just as `P8-VPN-3` (`:475`) superseded `NetworkExtension` and `P8-AUTH-1` (`:507`) superseded `LocalAuthentication` from `P8-APP-6`, **Stage 33 (`P8-DATA-1`..`P8-DATA-4`) supersedes `CoreData` and `CloudKit` from `P8-APP-6`** with full-featured local-first implementations. |
| `P8-FS-4` (`ROADMAP.md:367`) | Enables `-DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_JSON1` in `BSD/lib/libsqlite3/Makefile`. `P8-DATA-1` consumes `libsqlite3.so.0` directly without touching `BSD/lib/libsqlite3` (except depending on `P8-FS-4` for FTS5/JSON1 and ensuring `public/Makefile` matches). |
| `P8-SUI-1..4` (`swiftui-combine-attributegraph-architecture.md`) | Provides `libswiftObservation.dylib`, `Combine.framework`, `AttributeGraph`, and `SwiftUI` (`@Query` integrates with `Observation` + `SwiftData` in `P8-DATA-2`). |
| `P8-DEV-1..2` (`developer-toolchain-sdk-swift-homebrew-architecture.md`) | Provides Swift 6.2 `swiftc` + `SwiftPM` + `Libraries/SwiftOverlays/*` build pipeline (`-enable-library-evolution`, `-mno-avx -mno-avx2` on `amd64`). `P8-DATA-2` adds `Libraries/SwiftOverlays/SwiftData/`. |
| `P8-APP-2` (DONE) | Provides `libxpc` + `NSXPCConnection` used by `cfprefsd` and `CFPrefsdClient.c`. |
| `P8-FS-3` (DONE) & `P8-DOC-2` | `fseventsd` + `filecoordinationd` (`NSFileCoordinator`). `P8-DATA-4` adds `NSFileManager+AppGroupsUbiquity.m` as a separate category file so it stays strictly file-disjoint from `P8-DOC-2`'s `NSFileManager.m` edits. |
| `P8-NET-1` (DONE), `P8-NET-4`, `P8-PIM-3` | `OpenSSL 3.5` + Keychain (`P8-NET-1`), `NSURLSession` (`P8-NET-4`), and shared `Libraries/EdenDAV` (`P8-PIM-3`, `MPL-2.0` WebDAV client). `P8-DATA-4`'s optional FREEDOM self-hosted sync backend reuses `Libraries/EdenDAV` + `NSURLSession` + Keychain with zero duplicate HTTP/WebDAV/TLS stacks. |

---

## 3. Deep-Dive Technical Architecture & Apple Binary ABI Fidelity

### 3.1 `CoreData.framework` (SQLite Store, `.momd`/`.mom`, Predicates, Concurrency, Migrations)

#### A. Compiled `.momd` / `.mom` / `.omo` Data Model Loading
- **`.momd` Bundle Layout:** A `.momd` directory compiled by Apple's `momc` contains:
  - `VersionInfo.plist` (binary or XML plist) with keys:
    - `NSManagedObjectModel_CurrentVersionName` (NSString, e.g., `"AppModel 2"`)
    - `NSManagedObjectModel_VersionHashes` (NSDictionary: `{ "<VersionName>": { "<EntityName>": <32-byte SHA-256 NSData> } }`)
  - `<VersionName>.mom` (an `NSKeyedArchiver` binary plist archiving an `NSManagedObjectModel` graph: `NSEntityDescription`, `NSAttributeDescription`, `NSRelationshipDescription`, `NSFetchedPropertyDescription`, `NSFetchIndexDescription`, `NSFetchRequest`, `NSVersionIdentifiers`, `NSConfigurations`, `NSEntityVersionHashes`).
  - Optional `<VersionName>.omo` (Apple's compact optimized model format introduced in macOS 10.12+). When both `.omo` and `.mom` exist, `.mom` is always present for backward compatibility; `initWithContentsOfURL:` should load `<CurrentVersionName>.mom` first (and support `.omo` fallback/parsing if a bundle strips `.mom`).
- **Canonical Entity Version Hash:**
  - If the decoded `.mom` or `VersionInfo.plist` already contains `NSStoredVersionHash` / `NSEntityVersionHashes`, preserve that exact 32-byte digest verbatim so `momc`-compiled models match macOS stores byte-for-byte.
  - For programmatically constructed `NSEntityDescription`s (and SwiftData runtime schemas), compute Apple's canonical **SHA-256** (via `OpenSSL 3.5` `EVP_sha256` from `P8-NET-1` or `CommonCrypto` `CC_SHA256`) over sorted canonical property descriptors (entity name/renamingIdentifier, superclass hash, sorted non-transient attribute names/types/optionality/modifiers, sorted relationship names/destinations/minCount/maxCount/deleteRule) — replacing the non-standard `F27FNV1a` hash.
- **Fix `initWithCoder:` Bug:** Remove the duplicate `[[entity name] uppercaseString]` insertion in `NSManagedObjectModel.m:68-69`; decode `NSConfigurations` and `NSEntityVersionHashes`.

#### B. Apple-Compatible CoreData SQLite Schema
Replace the `NSAtomicStore` flat-blob `Z_OBJECT` design with a true relational `NSIncrementalStore`-style SQLite backend (`NSSQLitePersistentStore`) linking `BSD/lib/libsqlite3` (`libsqlite3.so.0`):
- **Core Metadata & Sequencing Tables:**
  - `Z_PRIMARYKEY (Z_ENT INTEGER PRIMARY KEY, Z_NAME VARCHAR, Z_SUPER INTEGER, Z_MAX INTEGER)` — deterministic 1-based entity IDs (`Z_ENT`) sorted alphabetically by root entity hierarchy (matching Apple's single-table inheritance layout where child entities share their root entity's `Z<ROOT_ENTITY>` table and differentiate via `Z_ENT`).
  - `Z_METADATA (Z_VERSION INTEGER PRIMARY KEY, Z_UUID VARCHAR(255), Z_PLIST BLOB)` — `Z_PLIST` is a `bplist00` dict containing `NSStoreType = "SQLite"`, `NSStoreUUID`, `NSStoreModelVersionHashes`, `NSStoreModelVersionIdentifiers`, `NSPersistenceFrameworkVersion = 1518`, `NSStoreModelVersionChecksumKey`.
  - `Z_MODELCACHE (Z_CONTENT BLOB)` — gzipped `NSKeyedArchiver` copy of the store's `NSManagedObjectModel` (enabling lightweight migration without needing the old `.mom` file on disk).
- **Per-Entity Tables (`Z<UPPERCASE_ENTITY>`):**
  - System columns: `Z_PK INTEGER PRIMARY KEY`, `Z_ENT INTEGER`, `Z_OPT INTEGER` (optimistic locking counter incremented on each update).
  - Attribute columns: `Z<UPPERCASE_ATTR>` mapped to SQLite affinities (`INTEGER` for Int16/32/64/Bool, `FLOAT` for Float/Double/Date as CFAbsoluteTime, `DECIMAL`/`TEXT` for Decimal, `VARCHAR` for String/URI, `BLOB` for Binary/UUID/Transformable).
  - Relationships:
    - To-one: `Z<UPPERCASE_REL> INTEGER` (+ `Z<SEQ>_<UPPERCASE_REL> INTEGER` if target is an inherited sub-entity).
    - Many-to-many: join table `Z_<ROOT_ENT><UPPERCASE_REL> (Z_<SRC_ENT><SRC_REL> INTEGER, Z_<DST_ENT><DST_REL> INTEGER, Z_FOK_<DST_REL> INTEGER)` for ordered relationships.
- **WAL, Checkpointing & Query Generations:**
  - Default to `PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL; PRAGMA foreign_keys=OFF;` (CoreData enforces referential integrity and delete rules in-engine), honoring caller-supplied `NSSQLitePragmasOption`.
  - Implement `NSQueryGenerationToken` using SQLite WAL read transactions (`BEGIN DEFERRED` + dummy read on a dedicated read connection) so pinned contexts observe a consistent snapshot across concurrent writers.
- **Persistent History Tracking (`NSPersistentHistoryTrackingKey`):**
  - Apple schema tables: `ZTRANSACTION (Z_PK, Z_ENT, Z_OPT, ZBUNDLEID, ZPROCESSID, ZCONTEXTNAME, ZAUTHOR, ZQUERYGEN, ZTIMESTAMP)`, `ZCHANGE (Z_PK, Z_ENT, Z_OPT, ZCHANGETYPE, ZENTITY, ZENTITYPK, ZTRANSACTIONID, ZCOLUMNS, ZTOMBSTONE0..N)`, `ZTRANSACTIONSTRING (Z_PK, Z_ENT, Z_OPT, ZNAME)`.
  - Automatically populated inside the same SQLite write transaction when `NSPersistentHistoryTrackingKey = @YES` is set. Enables `NSPersistentHistoryChangeRequest` (`fetchHistoryAfterToken:`, `deleteHistoryBeforeToken:`) and drives `NSPersistentCloudKitContainer` / FREEDOM sync!
- **External Binary Storage (`allowsExternalBinaryDataStorage`):**
  - Threshold: blobs `>= 128 KB` (Apple's heuristic) stored as content-addressed UUID files under `.<store_basename>_SUPPORT/_EXTERNAL_DATA/<UUID>`, with a 1-byte prefix (`0x01` inline vs. `0x02` + UTF-8 UUID reference) in the SQLite column, cleaned up atomically on delete/rollback.

#### C. `NSPredicate` → SQLite Query Compiler (with ICU)
- Translate `NSCompoundPredicate` (`AND`, `OR`, `NOT`) and `NSComparisonPredicate` (`==`, `!=`, `<`, `<=`, `>`, `>=`, `IN`, `BETWEEN`, `BEGINSWITH`, `ENDSWITH`, `CONTAINS`, `LIKE`, `MATCHES`) directly to parameterized SQLite `WHERE` clauses with `JOIN` generation for keypaths (`author.name == %@`) and `EXISTS (SELECT 1 FROM ...)` for `ANY`/`ALL`/`NONE` and `SUBQUERY(...)`.
- Register custom SQLite functions backed by in-tree **`Libraries/ICU`** (`ucol_open`, `unorm2_getNFDInstance`, `uregex_open`):
  - `COREDATA_CONTAINS_CD(haystack, needle)` / `COREDATA_BEGINSWITH_CD` / `COREDATA_ENDSWITH_CD` for `[c]` (case-insensitive), `[d]` (diacritic-insensitive), and `[cd]` Unicode folding.
  - `COREDATA_MATCHES(str, pattern, flags)` for ICU regex `MATCHES`.
  - Register `NSLocalizedStandardCompare` collation via `sqlite3_create_collation_v2` using ICU `UCollator` (`UCOL_NUMERIC_COLLATION`).
- **Batch Requests:** Compile `NSBatchUpdateRequest` to `UPDATE Z<ENTITY> SET ... WHERE ...`, `NSBatchDeleteRequest` to `DELETE FROM Z<ENTITY> WHERE ...` (with cascading tombstone logging if history tracking is enabled), and `NSBatchInsertRequest` to prepared multi-row `INSERT` inside a single transaction supporting `objectsToInsert`, `dictionaryHandler`, and `managedObjectHandler`.

#### D. Concurrency, Context Merging, FRC & Migrations
- **`NSManagedObjectContext` Concurrency:** Each `NSPrivateQueueConcurrencyType` context owns a serial `dispatch_queue_t` (`dispatch_queue_set_specific` for re-entrancy detection so nested `performBlockAndWait:` never deadlocks); `NSMainQueueConcurrencyType` dispatches to `dispatch_get_main_queue()`. `NSPersistentStoreCoordinator` uses an internal recursive/serial queue protecting store mutations.
- **`NSFetchedResultsController`:** Subscribe to `NSManagedObjectContextObjectsDidChangeNotification` for live incremental insert/update/move/delete diffs (computing exact old/new `NSIndexPath`s and section counts) and `NSManagedObjectContextDidSaveNotification` for cross-context merges.
- **Lightweight & Staged Migrations:**
  - Lightweight (`NSMigratePersistentStoresAutomaticallyOption` + `NSInferMappingModelAutomaticallyOption`): diff `Z_MODELCACHE` (or source model) against destination model via entity/property version hashes and `renamingIdentifier`; generate `ALTER TABLE` / shadow-table copy (`CREATE TABLE Z<E>_NEW ...; INSERT INTO ...; DROP TABLE; ALTER TABLE RENAME`) atomically in a transaction, updating `Z_PRIMARYKEY`, `Z_METADATA`, and `Z_MODELCACHE`.
  - Staged (`NSStagedMigrationManager`): iterate `stages` (`NSLightweightMigrationStage`, `NSCustomMigrationStage`), executing `willMigrateHandler` / `didMigrateHandler` in sequence when `NSPersistentStoreDescription.migrationManager` is set.

---

### 3.2 `SwiftData.framework` (Swift 6.2 Overlay over `CoreData`)

Host `MacOSX.sdk` `SwiftData.tbd` exports `ModelContainer`, `ModelContext`, `PersistentModel`, `Schema`, `ModelConfiguration`, `FetchDescriptor`, `SortDescriptor`, `SchemaMigrationPlan`, and `MigrationStage` (`install-name: /System/Library/Frameworks/SwiftData.framework/Versions/A/SwiftData`, `current-version: 0`). On Darwin, Apple's `SwiftData` is a Swift-native API layer backed directly by `CoreData`'s SQLite store engine (`NSPersistentContainer` / `NSManagedObjectModel` / `NSManagedObjectContext`) plus `Observation` (`ObservationRegistrar`) and `Foundation.Predicate` (`#Predicate`).

**EdenOS `SwiftData` Design (`Libraries/SwiftOverlays/SwiftData/`):**
- **Macro Plugin (`SwiftDataMacros` via `SwiftSyntax` from `P8-DEV-1`):**
  - `@Model` macro synthesizes `PersistentModel` + `Observable` conformance, `_$backingData: any BackingData<Self>`, `_$observationRegistrar: ObservationRegistrar`, `schemaMetadata: [Schema.PropertyMetadata]`, and tracked getters/setters (`getValue(forKey:)` / `setValue(forKey:to:)`).
  - `@Attribute`, `@Relationship`, `@Transient`, `#Unique`, `#Index` metadata attributes attached to `Schema.PropertyMetadata`.
- **Runtime Schema → `NSManagedObjectModel` Bridge:**
  - `Schema([ModelA.self, ModelB.self])` reflects `schemaMetadata` and dynamically builds an `NSEntityDescription` graph (mapping Swift `Int`/`Double`/`String`/`Bool`/`Date`/`UUID`/`Data`/`URL`/`Codable` structs/enums to `NSAttributeDescription` + relationships + unique constraints + composite indexes).
- **`ModelContainer` & `ModelContext`:**
  - `ModelContainer` wraps `NSPersistentContainer` (supporting `ModelConfiguration(url:, isStoredInMemoryOnly:, allowsSave:, groupContainer:, cloudKitDatabase:)` — where `groupContainer: .identifier(...)` resolves via `NSFileManager.containerURLForSecurityApplicationGroupIdentifier:` and `cloudKitDatabase` bridges to FREEDOM `NSPersistentCloudKitContainer`!).
  - `ModelContext` wraps `NSManagedObjectContext` (`mainContext` on `@MainActor`, background contexts on private queues), supports `autosaveEnabled`, `insert`, `delete`, `save`, `fetch(_: FetchDescriptor<T>)`, `fetchCount`, `fetchIdentifiers`, `enumerate`, and `transaction`.
- **`#Predicate` → `NSPredicate` Translator:**
  - Walk `Foundation.Predicate<T>` expression trees (`PredicateExpressions.Equal`, `Conjunction`, `Disjunction`, `Negation`, `KeyPath`, `Value`, `SequenceContains`, `StringLocalizedStandardContains`, `Comparison`, `OptionalFlatMap`) and lower them to `NSPredicate` so `CoreData`'s SQLite compiler pushes them directly down to SQL!
- **SwiftUI `@Query` Integration:**
  - `@Query` property wrapper (cooperating with `P8-SUI-4` `SwiftUI` + `P8-SUI-1` `libswiftObservation`) subscribes to `ModelContext.didSave` and `ObservationRegistrar` notifications to trigger minimal view invalidations.

---

### 3.3 `cfprefsd`, `CFPreferences`, `NSUserDefaults` & App Groups

#### A. App Group Path Resolution (FREEDOM Policy)
- **Layout:** `~/Library/Group Containers/<groupID>/Library/Preferences/<groupID>.plist` (matching macOS 10.10–15 layout).
- **FREEDOM Rule:** Never check Apple code-signing entitlements (`com.apple.security.application-groups`) or sandbox profiles. Any process running as the user has normal Unix `uid`/`gid` access (`0700` directory, `0600` plist) to `~/Library/Group Containers/<groupID>/`.
- **`cfprefsd` Protocol Extension:** Add optional XPC string key `"container"` (`CFPREFS_KEY_CONTAINER`) to ops `GET`, `SET`, `SYNC`, `COPY_KEY_LIST`, `APP_VALUE`, and `SHMEM_INFO`. When `"container"` is an App Group ID (e.g., `group.com.example.suite` or `<TEAMID>.com.example.shared`), `store.c:cfprefs_resolve_path` resolves `<home>/Library/Group Containers/<container>/Library/Preferences/<domain>.plist` and auto-creates intermediate directories (`0700`).

#### B. Shmem Generation-Counter Client Cache & Cross-Process Notification
- **Shmem Fast Path (`CFPrefsdClient.c`):**
  - On first preference access, call `CFPREFS_OP_SHMEM_INFO` (op 6) once to obtain the read-only `shm_open` / `mmap` generation table (already created by `cfprefsd` in `store.c:139-184`).
  - Maintain a thread-safe per-domain cache (`domain -> { uint32_t gen, CFDictionaryRef dict }`).
  - On `CFPreferencesCopyValue` / `CopyAppValue`, perform a single `atomic_load_explicit(&shmem[slot], memory_order_acquire)`: if unchanged, serve directly from the in-process cache in ~20 ns with **zero XPC traffic**; on mismatch, fetch fresh dictionary via XPC and update the cached generation.
- **Cross-Process `NSUserDefaultsDidChangeNotification` & KVO:**
  - When `cfprefsd` commits an atomic write (`store.c:232-298`), emit `notify_post("com.apple.cfprefsd.domain.<hash>")` (via `libnotify` / `notifyd` or XPC event stream).
  - `NSUserDefaults` registers a `notify_register_dispatch` observer for its active domains (including App Group suites): on external change, invalidate the local `CFPreferences` cache, fire KVO for observed keys, and post `NSUserDefaultsDidChangeNotification` on the main queue.
- **XML Plist Fallback (`store.c`):**
  - Inspect the first 8 bytes in `read_plist_file`: if `bplist00`, decode with `bplist.c`; if `<?xml` or `<!DOCTYPE`, parse with `libxml2` (already in-tree) into `bp_node_t` and re-encode as `bplist00` on next write (matching macOS `cfprefsd` behavior).
- **`defaults(1)` CLI Parity (`BSD/usr.bin/defaults/defaults.c`):**
  - Implement `-currentHost`/`-host`, `-app <Name>`, `-globalDomain`/`NSGlobalDomain`, `rename`, `import`, `export`, `find`, `-array-add`, `-dict-add`, `-date`, and direct `/path/to/file.plist` domain arguments so `defaults` matches its own `help()` text and macOS scripts.

---

### 3.4 FREEDOM Local-First & Self-Hosted `CloudKit.framework` & `NSUbiquitousKeyValueStore`

Unmodified macOS apps routinely link `CloudKit.framework` and invoke `CKContainer.default()`, `accountStatus`, `privateCloudDatabase`, `NSPersistentCloudKitContainer`, `NSUbiquitousKeyValueStore.default`, or `NSFileManager.url(forUbiquityContainerIdentifier:)` during startup. Returning `CKErrorNotAuthenticated` breaks offline-capable apps that expect a working private database or KVS store; attempting to contact Apple's `api.apple-cloudkit.com` violates EdenOS's FREEDOM policy.

#### A. Local-First Default Mode (Works 100% Offline, Zero Apple ID)
- **Storage Location:** `~/Library/Application Support/EdenCloud/<containerID>/`:
  - `cloudkit.sqlite` (WAL mode, linking `libsqlite3`): stores zones (`ck_zones`), records (`ck_records` with `record_type`, `zone_id`, `record_name`, `change_tag`, `created_at`, `modified_at`, `fields_bplist`, `deleted`), assets (`assets/<uuid>` for `CKAsset`), subscriptions (`ck_subscriptions`), and monotonically increasing server change tokens (`ck_change_log` for `CKFetchRecordZoneChangesOperation` and `CKSyncEngine`).
  - `kvs.sqlite` (or atomic `bplist00` under `~/Library/Preferences/EdenUbiquitousKVS/<bundleID>.plist`) for `NSUbiquitousKeyValueStore`.
  - `~/Library/Mobile Documents/<containerID>/Documents/` for `NSFileManager.URLForUbiquityContainerIdentifier:` (with `ubiquityIdentityToken` returning a stable local `NSCoding`-compliant `EdenUbiquityToken` representing the local user's sync profile — or `nil` if the user explicitly disables cloud containers in System Settings).
- **Full Apple `CloudKit.framework` ABI (`current-version: 2300.147.2`):**
  - Core types: `CKContainer`, `CKDatabase` (private/shared/public scopes), `CKRecord`, `CKRecordID`, `CKRecordZone`, `CKRecordZoneID`, `CKAsset`, `CKReference`, `CKQuery`, `CKServerChangeToken`, `CKSubscription`, `CKNotification`, `CKShare`, `CKUserIdentity`, `CKOperationConfiguration`, `CKSyncEngine` (macOS 14+).
  - Operations: `CKFetchRecordsOperation`, `CKModifyRecordsOperation` (honoring `savePolicy`: `ifServerRecordUnchanged`, `changedKeys`, `allKeys`, conflict `CKErrorServerRecordChanged` with ancestor/client/server records), `CKQueryOperation`, `CKFetchRecordZonesOperation`, `CKModifyRecordZonesOperation`, `CKFetchDatabaseChangesOperation`, `CKFetchRecordZoneChangesOperation`, `CKModifySubscriptionsOperation`, `CKAcceptSharesOperation`.
  - `accountStatusWithCompletionHandler:` returns `CKAccountStatusAvailable` in local-first mode so apps initialize their private database and `NSPersistentCloudKitContainer` without error banners or degraded read-only mode.
  - **`NSPersistentCloudKitContainer`** (in `CoreData.framework`, dynamically bridging to `CloudKit.framework`): uses `CoreData`'s `NSPersistentHistoryTransaction` log to mirror entity changes into local `CKRecord`s (`CD_<EntityName>`) and import remote `CKRecord` changes back into the SQLite store.

#### B. Optional FREEDOM Self-Hosted Sync Engine (Opt-In)
- **Configuration:** User-controlled via `~/Library/Preferences/org.edenos.EdenCloud.plist` (or System Settings → Sync):
  - `mode`: `"local"` (default — zero network traffic), `"webdav"` (Nextcloud / ownCloud / Radicale / any RFC 4918 WebDAV server), or `"s3"` (MinIO / Garage / Backblaze B2 / AWS S3-compatible).
  - Credentials stored securely in `securityd` Keychain (`P8-NET-1`); optional client-side end-to-end encryption (AES-256-GCM via `OpenSSL 3.5` `EVP_aes_256_gcm`, key derived via Argon2id/PBKDF2 from user passphrase in Keychain) so the self-hosted server only sees opaque ciphertext blobs.
- **Sync Protocol (Zero Server-Side Custom Code Required):**
  - Append-only change-log bundles (`<container>/changes/<deviceID>/<seq>.edencb`, bplist00 + optional AES-GCM envelope) + periodic compacted snapshots (`<container>/snapshots/<epoch>.edensnap`) + content-addressed `CKAsset` blobs (`<container>/assets/<sha256>`).
  - Transport reuses **`Libraries/EdenDAV`** (`P8-PIM-3`, `MPL-2.0` over `NSURLSession` + `libxml2`) for WebDAV and **`NSURLSession`** (`P8-NET-4` / `libcurl`) with AWS SigV4 signing (`OpenSSL 3.5` HMAC-SHA256) for S3.
  - Conflict resolution: per-record `change_tag` + hybrid logical clock (HLC) LWW with full 3-way conflict surfacing (`CKErrorServerRecordChanged`) to apps that handle conflicts explicitly (e.g., `NSPersistentCloudKitContainer` merges at attribute granularity).
  - `NSUbiquitousKeyValueStore` syncs via the same backend (`<bundleID>/kvs.edencb`) and posts `NSUbiquitousKeyValueStoreDidChangeExternallyNotification` with `NSUbiquitousKeyValueStoreServerChange` + `NSUbiquitousKeyValueStoreChangedKeysKey`.

---

## 4. Upstream-First & Zero-GPL Dependency Matrix

Every dependency is audited for **Zero-GPL/AGPL**, permissive licensing (`MIT`/`BSD`/`Apache-2.0`/`MPL-2.0`/Public Domain), dual-arch (`arm64` + `amd64` `-mno-avx -mno-avx2`) cross-build feasibility, and deduplication against in-tree EdenOS libraries.

| Component / Candidate | Upstream Repo & Version | License | Decision | Rationale & Deduplication |
|---|---|---|---|---|
| **SQLite Engine** | In-tree `contrib/sqlite3` (`3.46.0`) via `BSD/lib/libsqlite3` (`libsqlite3.so.0`) | Public Domain | **USE IN-TREE** | Eliminate duplicate `Frameworks/CoreData/sqlite_embed.c`. Inherit `-DSQLITE_THREADSAFE=1` + `P8-FS-4`'s `-DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_JSON1`. |
| **Unicode Folding / Regex / Collation** | In-tree `Libraries/ICU` | Unicode-3.0 (MIT-like) | **USE IN-TREE** | Powers `CONTAINS[cd]`, `BEGINSWITH[cd]`, `MATCHES`, and `NSLocalizedStandardCompare` custom SQLite functions/collations. |
| **SHA-256 / AES-256-GCM / HMAC-SHA256** | In-tree `OpenSSL 3.5` (`P8-NET-1`) | Apache-2.0 | **USE IN-TREE** | Canonical CoreData entity version hashes, E2E sync encryption, S3 SigV4 signing. |
| **WebDAV & HTTP/TLS Transport** | In-tree `Libraries/EdenDAV` (`P8-PIM-3`) + `NSURLSession` (`P8-NET-4` / `libcurl`) + `libxml2` | MPL-2.0 / curl (MIT-like) / MIT | **USE IN-TREE** | Zero duplicate HTTP/WebDAV/XML parsers; XML plist fallback in `cfprefsd` uses in-tree `libxml2`. |
| **XPC & Notifications** | In-tree `libxpc` (`P8-APP-2`) + `notifyd` | BSD-2-Clause / APSL-2.0 | **USE IN-TREE** | Drives `cfprefsd` IPC, shmem handoff, and cross-process `NSUserDefaultsDidChangeNotification`. |
| **`groue/GRDB.swift`** | `https://github.com/groue/GRDB.swift` (`v7.12.1`) | MIT | **REJECT for `CoreData`; OPTIONAL app ecosystem** | Swift-only library; cannot back ObjC `CoreData.framework` or Apple `Z<ENTITY>` schema. Note: works out-of-the-box for third-party Swift apps on EdenOS once `libsqlite3.so.0` + `P8-FS-4` FTS5 are enabled. |
| **`pointfreeco/sqlite-data`** | `https://github.com/pointfreeco/sqlite-data` (2025–2026) | MIT | **REJECT for `SwiftData.framework`** | Uses non-Apple `@Table` / `@FetchAll` API over GRDB, not binary-compatible with Apple's `SwiftData` (`@Model` / `ModelContainer` / `ModelContext` / `PersistentModel`). |
| **`pointfreeco/swift-sharing`** | `https://github.com/pointfreeco/swift-sharing` (`v2.x`) | MIT | **REJECT (App-level only)** | Useful for third-party SwiftUI apps, not a system persistence framework. |
| **`automerge/automerge-swift`** | `https://github.com/automerge/automerge-swift` (`v0.6.x` / `automerge 0.12.0`) | MIT | **REJECT** | Pulls in a full Rust `1.98.1` + UniFFI cross-compilation toolchain for dual-arch builds; CloudKit and CoreData sync use record-level change tags & attribute merges, not rich-text CRDTs. |
| **`vlcn-io/cr-sqlite`** | `https://github.com/vlcn-io/cr-sqlite` (`v0.16.3`) | MIT | **REJECT** | Pre-1.0 extension requiring Rust build tooling and non-Apple CRR virtual tables/triggers that break Apple CoreData `Z<ENTITY>` / `Z_METADATA` SQLite compatibility. |
| **Apple `CoreData` / `SwiftData` / `CloudKit`** | Closed-source on Darwin | N/A | **CLEAN-ROOM HARDENING** | Harden EdenOS's existing `Frameworks/CoreData` over in-tree `libsqlite3` + `ICU`, add thin Swift 6.2 `SwiftData` overlay over `CoreData`, and implement clean-room `CloudKit` + `NSUbiquitousKeyValueStore` over `libsqlite3` + `EdenDAV`. |

---

## 5. FREEDOM Policy Invariants

1. **Zero Apple ID / iCloud Lock-In:** Neither `CloudKit.framework`, `NSUbiquitousKeyValueStore`, nor `NSPersistentCloudKitContainer` ever contacts Apple servers (`*.icloud.com`, `api.apple-cloudkit.com`) or requires an Apple ID. All apps get a working local-first private database and KVS out of the box.
2. **Zero App Sandbox / Entitlement Lockout:** `cfprefsd`, `NSUserDefaults(suiteName:)`, and `NSFileManager.containerURLForSecurityApplicationGroupIdentifier:` never deny access due to missing Apple code-signing entitlements (`com.apple.security.application-groups`, `com.apple.developer.icloud-container-identifiers`). Standard POSIX user ownership (`0700`/`0600`) under `~/Library/Group Containers/<groupID>/` and `~/Library/Application Support/EdenCloud/` governs access.
3. **Transparent Owner Control & Local-Only Default:** Network sync is strictly **off by default** (`mode = "local"`). Users explicitly configure WebDAV or S3 endpoints and optional client-side E2E encryption keys in their own preferences/Keychain, with full inspectability of every local SQLite database and change-log file.

---

## 6. Proposed Stage 33 Work-Package Breakdown (`P8-DATA-1`..`P8-DATA-4`)

All four work packages are strictly **file-disjoint**, supersede the stub-only `CoreData`/`CloudKit` scope of `P8-APP-6`, and carry deterministic dual-arch (`arm64` + `amd64`) host-first verification gates.

### `P8-DATA-1`: Relational `CoreData.framework` Over In-Tree `libsqlite3` + `ICU`
- **Dependencies:** `P8-FS-4` (`libsqlite3` FTS5/JSON1), `P8-NET-1` (`OpenSSL 3.5` SHA-256).
- **Owned Paths:**
  - `Frameworks/CoreData/**` (remove `sqlite_embed.c`; update `Makefile` to link `-lsqlite3 -licui18n -licuuc -lcrypto`, set `CFBundleIdentifier = com.apple.CoreData`, `current-version = 1518`; rewrite `NSSQLitePersistentStore.m`, `NSManagedObjectModel.m`, `NSEntityDescription.m`, `NSAttributeDescription.m`, `NSManagedObjectContext.m`, `NSPersistentContainer.m`, `NSPersistentStoreCoordinator.m`, `NSBatchRequests.m`, `NSFetchedResultsController.m`, `NSPersistentHistoryTransaction.m`, `NSStagedMigrationManager.m`; add `NSSQLitePredicateCompiler.m`, `NSCompositeAttributeDescription.m`, `NSPersistentCloudKitContainer.m`).
  - `Tests/CoreData/**` (new unit + integration test suite).
- **Dual-Arch Verification Gates (`arm64` + `amd64`):**
  1. **Zero duplicate SQLite check:** `nm -u CoreData` shows `sqlite3_open_v2` imported dynamically from `libsqlite3.so.0`; `sqlite_embed.c` deleted.
  2. **Host `momc` Interop Gate:** Compile a real multi-version `.xcdatamodeld` (with relationships, inheritance, unique constraints, transformable + external binary attributes) using host macOS `xcrun momc` into a `.momd` bundle; load it on EdenOS (`arm64` + `amd64`), verify entity version hashes match `VersionInfo.plist` byte-for-byte, insert 10,000 rows via `NSBatchInsertRequest`, query with `CONTAINS[cd]` / `SUBQUERY` / `NSFetchRequest` SQL pushdown, verify WAL + `NSQueryGenerationToken` snapshot isolation across 4 concurrent `NSPrivateQueueConcurrencyType` contexts, run lightweight + `NSStagedMigrationManager` v1→v2 migration, and verify `sqlite3` schema inspection (`Z_PRIMARYKEY`, `Z_METADATA`, `Z_MODELCACHE`, `Z<ENTITY>`, `ZTRANSACTION`/`ZCHANGE`).
  3. **macOS Store Open Gate:** Open a SQLite store created by Apple's `CoreData` on macOS, read existing rows, mutate, and verify macOS `CoreData` can re-open the mutated store cleanly.

### `P8-DATA-2`: `SwiftData.framework` Swift 6.2 Overlay (`@Model`, `ModelContainer`, `#Predicate`, `@Query`)
- **Dependencies:** `P8-DATA-1`, `P8-DEV-1` (Swift 6.2 `swiftc` + `SwiftSyntax`), `P8-SUI-1` (`libswiftObservation`), `P8-SUI-4` (`SwiftUI`).
- **Owned Paths:**
  - `Libraries/SwiftOverlays/SwiftData/**` (`SwiftData` module + `SwiftDataMacros` compiler plugin + `.swiftinterface` / `.tbd` with `install-name: /System/Library/Frameworks/SwiftData.framework/Versions/A/SwiftData`).
  - `Tests/SwiftData/**`.
- **Dual-Arch Verification Gates (`arm64` + `amd64`):**
  1. Build `SwiftData.framework` and `SwiftDataMacros` for both `arm64` and `amd64` (`-enable-library-evolution`, `-mno-avx -mno-avx2` on `amd64`).
  2. Compile and run a Swift 6.2 test app defining `@Model` classes with `@Attribute(.unique)`, `@Relationship(deleteRule: .cascade)`, `#Predicate` filtering (`&&`, `||`, `.localizedStandardContains`), `ModelContainer` + `ModelContext` CRUD + `SchemaMigrationPlan` (`MigrationStage.lightweight` & `.custom`), and verify underlying SQLite store conforms to `CoreData` schema and triggers `Observation` / `@Query` updates.

### `P8-DATA-3`: `cfprefsd` App Groups, Shmem Cache, Cross-Process Sync & `defaults(1)` Parity
- **Dependencies:** `P8-APP-2` (`libxpc`, DONE).
- **Owned Paths:**
  - `CoreServices/cfprefsd/**` (`main.c`, `store.c`, `bplist.c`, `xmlplist.c` using in-tree `libxml2`).
  - `Frameworks/CoreFoundation/CFPrefsdClient.c`, `Frameworks/CoreFoundation/CFPreferences.c`.
  - `Frameworks/Foundation/NSUserDefaults/NSUserDefaults.m`.
  - `BSD/usr.bin/defaults/defaults.c`.
  - `Tests/CFPreferences/**`.
- **Dual-Arch Verification Gates (`arm64` + `amd64`):**
  1. **Multi-Process App Group Stress Gate:** Spawn 2 independent processes using `[[NSUserDefaults alloc] initWithSuiteName:@"group.org.edenos.test"]`; verify persistence at `~/Library/Group Containers/group.org.edenos.test/Library/Preferences/group.org.edenos.test.plist` with zero entitlement errors; verify Process B receives `NSUserDefaultsDidChangeNotification` and KVO callback within `< 100 ms` of Process A's write; run 1,000 concurrent read/write iterations with zero plist corruption.
  2. **Shmem Cache Hit Gate:** Measure 10,000 repeated `CFPreferencesCopyAppValue` reads and assert `<= 2` XPC round-trips (confirming `CFPREFS_OP_SHMEM_INFO` lock-free fast path).
  3. **XML Fallback & `defaults(1)` Gate:** Hand-write an XML plist, read/update via `cfprefsd`, verify conversion to `bplist00`; verify `defaults -currentHost write/read`, `defaults -globalDomain`, `defaults import/export`, `defaults rename`, `-array-add`, and `-dict-add` on both `arm64` and `amd64`.

### `P8-DATA-4`: FREEDOM `CloudKit.framework`, `NSUbiquitousKeyValueStore` & Ubiquity/App Group Hooks
- **Dependencies:** `P8-DATA-1` (for `NSPersistentCloudKitContainer` bridge), `P8-NET-1` (`OpenSSL 3.5` + Keychain), `P8-NET-4` (`NSURLSession`), `P8-PIM-3` (`Libraries/EdenDAV`).
- **Owned Paths:**
  - `Frameworks/CloudKit/**` (new framework, `install-name: /System/Library/Frameworks/CloudKit.framework/Versions/A/CloudKit`, `current-version: 2300.147.2`, local SQLite store + `CKSyncEngine` + optional WebDAV/S3 sync engine).
  - `Frameworks/Foundation/NSUbiquitousKeyValueStore.m`, `Frameworks/Foundation/Headers/Foundation/NSUbiquitousKeyValueStore.h`, `Frameworks/Foundation/NSFileManager+AppGroupsUbiquity.m` (file-disjoint from `P8-DOC-2`'s `NSFileManager.m`).
  - `Tests/CloudKit/**`.
- **Dual-Arch Verification Gates (`arm64` + `amd64`):**
  1. **Offline Local-First Round-Trip Gate:** With network disabled, verify `CKContainer.default().accountStatus` returns `.available`, `CKModifyRecordsOperation` + `CKQueryOperation` + `CKFetchRecordZoneChangesOperation` + `CKAsset` round-trip cleanly across process restarts, conflict policy returns `CKErrorServerRecordChanged`, and `NSUbiquitousKeyValueStore.default` persists across relaunch.
  2. **`NSPersistentCloudKitContainer` & Ubiquity Gate:** Verify `NSFileManager.containerURLForSecurityApplicationGroupIdentifier:` and `URLForUbiquityContainerIdentifier:` return valid writable URLs without entitlements; verify `NSPersistentCloudKitContainer` mirrors CoreData inserts into local `CloudKit` records.
  3. **Self-Hosted WebDAV Loopback Sync Gate:** Spin up a local loopback WebDAV server in the test harness, configure `mode = "webdav"` with AES-256-GCM E2E encryption, sync Device A → WebDAV → Device B, verify ciphertext-only storage on server, clean record/asset/KVS convergence on Device B, and `NSUbiquitousKeyValueStoreDidChangeExternallyNotification` delivery on both `arm64` and `amd64`.
