# EdenOS Open-Standards Cloud Sync (`CloudKit`, `NSUbiquitousKeyValueStore`, Ubiquity Containers), `MultipeerConnectivity` & LAN Continuity (`LocalDrop` / Universal Clipboard / Handoff) Architecture

**Track:** Research Track #42 (Slot #6 — Research-Only Architecture Memo)  
**Status:** Proposed for Director Review (`P8-SYNC-1`..`P8-SYNC-4`)  
**Target Architectures:** Dual-arch `arm64` (HVF) + `amd64` (TCG, `-mno-avx -mno-avx2`)  
**Policy Baseline:** FREEDOM (Zero Apple ID / iCloud / Entitlement Lock-In), UPSTREAM-FIRST, ZERO-GPL/LGPL, Harmony Visual Craft, `P8-PERF-1` Zero-Idle Lazy Activation

---

## Executive Summary

Unmodified macOS AppKit and SwiftUI applications routinely link `CloudKit.framework` and `MultipeerConnectivity.framework`, persist lightweight settings in `NSUbiquitousKeyValueStore`, open documents via `NSFileManager` ubiquity APIs (`URLForUbiquityContainerIdentifier:`, `ubiquityIdentityToken`), query cloud documents via `NSMetadataQuery`, or advertise `NSUserActivity` (Handoff) and peer-to-peer file drops via `NSSharingService`.

Our read-only audit of `/Users/ariya/eden-os/EdenOS` establishes that while EdenOS already exports several Foundation ubiquity string constants (`NSConstantKeys.m:36-39,108-149`), `NSFileCoordinator` ubiquity callbacks (`NSFileCoordinator.m:417-422`), and an in-process `NSUserActivity` stub (`NSUserActivity.m:1-183`), **the entire sync and peer-to-peer stack is missing**:
1. **`CloudKit.framework` and `MultipeerConnectivity.framework` do not exist** under `Frameworks/` (53 directories), and no `cloudd`, `bird`, `syncdefaultsd`, or continuity daemon exists under `CoreServices/` (22 entries) or `Services/` (2 entries).
2. **`NSUbiquitousKeyValueStore` is completely absent** (0 files in `Frameworks/Foundation/`), **`NSFileManager` has zero ubiquity methods** (`NSFileManager.m`, `NSFileManager.h`, `NSFileManager_posix.m`), and **`NSMetadataQuery.m:1-7` / `NSMetadataItem.m:1-7` are empty 7-line license-only files**.
3. **Critical Roadmap Seam Discovery (`Stage 33 P8-DATA-4`):** `Docs/fleet/ROADMAP.md` (Stage 33) already scopes `P8-DATA-4` (`Frameworks/CloudKit/**`, `NSUbiquitousKeyValueStore.{h,m}`, `NSFileManager+AppGroupsUbiquity.m`) for local-first SQLite + opt-in WebDAV/S3 sync, but omits the lazy background sync daemon (`eden-cloudd`), `.icloud` placeholder/eviction + `FileProvider` (`P8-NETFS-3`) integration, `NSMetadataQuery` ubiquity scopes, `MultipeerConnectivity.framework`, and all LAN Continuity (`LocalDrop`, Universal Clipboard, `NSUserActivity` Handoff, LAN Peer Sync).

**Architectural Recommendation:** Build a clean, **zero-GPL/LGPL**, **zero-Apple-ID** sync and continuity architecture atop EdenOS's existing in-tree libraries (`BSD/lib/libsqlite3` `3.46.0`, `OpenSSL 3.5.10 LTS`, `contrib/curl` + `ngtcp2`/`nghttp2`/`nghttp3`, `BSD/usr.sbin/mDNSResponder`, `Libraries/EdenDAV`, `Libraries/libcompression`, `libxpc`, `securityd`, `pboard`, `usernoted`), structured around **two lazy-activated `launchd` `MachServices` daemons** (`eden-cloudd` unifying `cloudd` + `syncdefaultsd` + `bird`; `eden-continuityd` serving `LocalDrop` via **LocalSend Protocol v2.1** wire compatibility, Universal Clipboard, `NSUserActivity` Handoff, and LAN Peer Sync) plus a standalone **`MultipeerConnectivity.framework`** using `mDNSResponder` + `OpenSSL 3.5` TLS 1.3 / DTLS 1.2–1.3 (with optional `ngtcp2` QUIC). Backend plumbing (`P8-SYNC-1`..`P8-SYNC-3`) is strictly separated from Harmony UI (`P8-SYNC-4`).

---

## 1. Grounded Codebase Audit (`file:line` Inventory)

### 1.1 Foundation Ubiquity, Metadata & Handoff

| File & Line(s) | Current Implementation | Gap / Defect vs. macOS 13–15 ABI |
|---|---|---|
| `Frameworks/Foundation/NSUserActivity.m:1-183` & `Headers/Foundation/NSUserActivity.h:1-66` | Clean-room in-process implementation (`initWithActivityType:`, `userInfo`, `webpageURL`, `needsSave`, `becomeCurrent` `:139-146` invoking `userActivityWillSave:`). | `isEligibleForHandoff` hardcoded `YES` (`:134`), `isEligibleForSearch`/`PublicIndexing`/`Prediction` hardcoded `NO` (`:135-137`) and declared `readonly` in header (`:58-61`, macOS is `readwrite`). `getContinuationStreamsWithCompletionHandler:` (`:157-166`) returns a dummy empty `NSInputStream` + memory `NSOutputStream` with zero network/IPC transport. `deleteSavedUserActivitiesWithPersistentIdentifiers:` (`:168-174`) and `deleteAllSavedUserActivitiesWithCompletionHandler:` (`:176-181`) detach a thread calling `handler()` with no persistence. Zero `eden-continuityd` IPC for cross-device Handoff advertisement or `userActivityWasContinued:` / `didReceiveInputStream:outputStream:`. |
| `Frameworks/Foundation/NSConstantKeys.m:11,36-39,108-138,146,149` | Exports `NSUserActivityTypeBrowsingWeb` (`:11`), `NSUbiquityIdentityDidChangeNotification` (`:36`), `NSUbiquitousKeyValueStoreDidChangeExternallyNotification` (`:37`), `NSUbiquitousKeyValueStoreChangedKeysKey` (`:38`), `NSUbiquitousKeyValueStoreChangeReasonKey` (`:39`), and 30 `NSMetadataUbiquitous*` / `NSMetadataQueryUbiquitous*` constants (`:108-138,146,149`). | Symbols resolve at dyld link time, but no runtime class or daemon ever posts these notifications or populates these metadata attributes. |
| `Frameworks/Foundation/NSFileCoordinator.m:417-422` & `Headers/Foundation/NSFilePresenter.h:21-22` | Implements `-itemAtURL:didChangeUbiquityAttributes:` forwarding to `-presentedItemDidChangeUbiquityAttributes:` on registered presenters; declares `observedPresentedItemUbiquityAttributes`. | Hook is ready for `eden-cloudd` (`bird`) to notify active document presenters of upload/download/conflict state transitions, but nothing currently invokes it. |
| `Frameworks/Foundation/NSFileManager.m` (451 L), `Headers/Foundation/NSFileManager.h` (182 L), `platform_posix/NSFileManager_posix.m` (693 L) | Standard POSIX file operations. **0 matches** for `ubiquit` or `containerURL`. | Missing `ubiquityIdentityToken`, `URLForUbiquityContainerIdentifier:`, `isUbiquitousItemAtURL:`, `setUbiquitous:itemAtURL:destinationURL:error:`, `startDownloadingUbiquitousItemAtURL:error:`, `evictUbiquitousItemAtURL:error:`, `URLForPublishingUbiquitousItemAtURL:expirationDate:error:`, and `containerURLForSecurityApplicationGroupIdentifier:`. |
| `Frameworks/Foundation/NSUbiquitousKeyValueStore.*` | **Absent** (0 files matching `*Ubiquit*` in `Frameworks/Foundation/`). | Any binary referencing `_OBJC_CLASS_$_NSUbiquitousKeyValueStore` fails at dyld bind time. |
| `Frameworks/Foundation/NSMetadata/NSMetadataQuery.m:1-7`, `NSMetadataItem.m:1-7`, `NSMetadataQueryResultGroup.m:1-7`, `NSMetadataQueryAttributeValueTuple.m:1-7` | All 4 `.m` files and 4 `.h` headers are **7-line empty MIT license comments** with zero ObjC declarations or implementations. | `NSMetadataQuery` (`NSMetadataQueryUbiquitousDocumentsScope`, `NSMetadataQueryUbiquitousDataScope`, `NSMetadataItemIsUbiquitousKey`) is completely non-functional. |

### 1.2 Missing Frameworks & System Daemons

- **`Frameworks/` (53 entries):** `CloudKit.framework` and `MultipeerConnectivity.framework` are **absent**. (`FileProvider.framework` is also absent, scoped in Stage 26 `P8-NETFS-3`.)
- **`CoreServices/` (22 entries) & `Services/` (2 entries: `coreaudiod`, `securityd`):** No `cloudd`/`eden-cloudd`, `bird`, `syncdefaultsd`, or `eden-continuityd` daemon exists.
- **`CoreServices/SystemSettings/`:** Contains `SSAppController.{h,m}`, `SSBackend.{h,m}`, `SSPaneViews.{h,m}`, `SSTheme.{h,m}`, `main.m`. No "Sync & Continuity" pane exists yet.

### 1.3 In-Tree Reusable Libraries (NEVER Duplicate)

| Capability | In-Tree Path / Owner WP | License | Reuse in Track #42 (`P8-SYNC-1..4`) |
|---|---|---|---|
| **SQLite3 (`3.46.0`, WAL, FTS5, JSON1)** | `contrib/sqlite3/sqlite3.c` via `BSD/lib/libsqlite3` (`libsqlite3.so.0`, `P8-FS-4`) | Public Domain | Local-first `CloudKit` container DBs, `NSUbiquitousKeyValueStore` store, ubiquity file state DB, trusted peer registry in `eden-continuityd`. |
| **OpenSSL 3.5.10 LTS** | Unified sysroot `libssl.3.dylib` + `libcrypto.3.dylib` (`P8-NET-1`) | Apache-2.0 | TLS 1.3 + mTLS (Ed25519/ECDSA P-256) for `LocalDrop` & Continuity; DTLS 1.2–1.3 + TLS 1.3 for `MultipeerConnectivity`; AES-256-GCM E2EE, PBKDF2/HKDF, SHA-256, AWS SigV4 HMAC-SHA256. |
| **libcurl + HTTP/2 & HTTP/3 (`nghttp2`/`ngtcp2`/`nghttp3`)** | `contrib/curl` rebuilt in `P8-NET-4` (`NSURLSession`) + `ngtcp2` in `P8-NET-3` | curl (MIT-like) / MIT | `eden-cloudd` remote sync transport (WebDAV + S3 SigV4); optional QUIC stream/datagram backend (`ngtcp2`) for `MCSession`. |
| **mDNSResponder (`1096.100.3`)** | `BSD/usr.sbin/mDNSResponder` + `libdns_sd` (`P8-NET-2`) | Apache-2.0 / BSD-3-Clause | Bonjour `_<service>._tcp` advertise/browse in `MultipeerConnectivity`; `_localsend._tcp` + `_eden-continuity._tcp` LAN discovery in `eden-continuityd`. |
| **WebDAV Client (`Libraries/EdenDAV`)** | `Libraries/EdenDAV` (`P8-PIM-3`, over `NSURLSession` + `Libraries/libxml2`) | MPL-2.0 / MIT | Reused directly by `eden-cloudd` for Nextcloud/ownCloud/RFC 4918 WebDAV sync (zero duplicate WebDAV/XML code). |
| **JSON Serialization** | `Frameworks/Foundation/NSJSONSerialization.m` (in-tree) + optional `yyjson` (`0.13.0`, `MIT`) if pure-C daemon parsing is needed | MIT | `NSJSONSerialization` handles all LocalSend v2.1 / Continuity JSON payloads in ObjC daemons with zero new dependency. |
| **Compression** | `Libraries/libcompression` (`lzfse`/`lz4`/`zlib`/`lzma`), `BSD/lib/libzstd` | BSD / MIT / Public Domain | Delta journal & snapshot compression in `eden-cloudd` and Universal Clipboard payload compression. |
| **IPC, Keychain, Pasteboard, Notifications** | `libxpc` (`P8-APP-2`), `Services/securityd` (`P8-NET-1`), `CoreServices/pboard` (`P8-DSK-1`), `CoreServices/usernoted` (`P8-DSK-2`), `BSD/usr.sbin/notifyd` | BSD / MPL-2.0 / APSL-2.0 | XPC MachServices, auto-unlocked Keychain storage for sync credentials/E2EE master keys/mTLS client certs, Universal Clipboard pasteboard bridge, `LocalDrop` notifications. |

### 1.4 Cross-Reference Matrix (Zero Overlap / Zero Duplicate Daemons)

| Related Research Spec & Stage | Exact Seam Boundary with Track #42 (`P8-SYNC-1..4`) |
|---|---|
| **`coredata-swiftdata-cfprefsd-persistence-sync-architecture.md` (Stage 33: `P8-DATA-1..4`)** | **`P8-DATA-1..3`** own `CoreData`, `SwiftData`, and `cfprefsd`/`NSUserDefaults`/App Groups. **`P8-DATA-4`** currently scopes `Frameworks/CloudKit/**`, `NSUbiquitousKeyValueStore.{h,m}`, and `NSFileManager+AppGroupsUbiquity.m` (in-process local SQLite + WebDAV/S3). **Track #42 (`P8-SYNC-1`)** either (a) layers the lazy `eden-cloudd` daemon + `bird` `.icloud`/Ubiquity + `NSMetadataQuery` cleanly on top of `P8-DATA-4`, **or** (b) absorbs `P8-DATA-4` into `P8-SYNC-1` (recommended Director Decision #1 below) so all `CloudKit`/KVS/Ubiquity code lives in one cohesive stage without cross-stage edits. |
| **`network-filesystems-smb-nfs-webdav-fileprovider-architecture.md` (Stage 26: `P8-NETFS-1..4`)** | `P8-NETFS-3` owns `FileProvider.framework` + `fileproviderd` (`~/Library/CloudStorage/<Domain>`) over `EdenFUSE`. Track #42 **does not** build a second FUSE filesystem for Ubiquity: `eden-cloudd` registers a built-in `NSFileProviderReplicatedExtension` (`org.edenos.UbiquityFileProvider`) with `fileproviderd` when remote Ubiquity sync is active, and uses direct local POSIX directories (`~/Library/Mobile Documents/<container>/Documents/`) in Local-Only mode. |
| **`networking-bonjour-security-keychain-architecture.md` (Stage 8: `P8-NET-1..4`)** | Track #42 consumes `OpenSSL 3.5` + `securityd` (`P8-NET-1`), `mDNSResponder` / `libdns_sd` (`P8-NET-2`), `Network.framework` / `ngtcp2` (`P8-NET-3`), and `NSURLSession` / `libcurl` (`P8-NET-4`) read-only with zero changes to those layers. |
| **`desktop-services-pboard-notifications-a11y-cups-power-architecture.md` (Stage 11: `P8-DSK-1..5`)** | `P8-DSK-1` owns `CoreServices/pboard` (`com.apple.pasteboard.1`) and `NSPasteboard`. Track #42's Universal Clipboard runs inside `eden-continuityd` as a **client** of `pboard` (polling/subscribing to `changeCount` via `notifyd` + pushing/pulling `public.utf8-plain-text`, `public.png`, `public.url` payloads `< 4 MiB` with an origin-tag loop-prevention marker). `LocalDrop` receive banners use `P8-DSK-2` `UserNotifications` (`usernoted`). |
| **`app-extensions-pluginkit-servicemanagement-sharing-architecture.md` (Stage 34: `P8-EXT-1..4`)** | `P8-EXT-4` owns `Frameworks/AppKit/NSSharingService.{h,m}` and defines `NSSharingServiceNameSendViaAirDrop`. Track #42 provides the XPC backend (`org.edenos.continuityd.localdrop`) that `NSSharingServiceNameSendViaAirDrop` invokes when sharing files/URLs/text to nearby peers. |
| **`system-performance-boot-memory-compositor-architecture.md` (`P8-PERF-1`)** | `P8-PERF-1` mandates `RunAtLoad = false, KeepAlive = false` with `MachServices` lazy activation and `JetsamProperties` for non-boot daemons. Both `eden-cloudd` and `eden-continuityd` strictly obey this: **0 bytes RAM / 0% CPU at idle boot** until an app calls `CloudKit`/`KVS`/Ubiquity or the user enables Continuity/LocalDrop. |

---

## 2. Apple/macOS Exact Technical Mechanisms & ABI Surface

### 2.1 `CloudKit.framework` (`cloudd` / `eden-cloudd`)
Host `MacOSX.sdk` `CloudKit.tbd` specifies `install-name: /System/Library/Frameworks/CloudKit.framework/Versions/A/CloudKit`, `current-version: 2300.147.2`. Real macOS/SwiftUI apps rely on the following exact runtime contracts:
- **`CKContainer`:** `+defaultContainer` (derived from `iCloud.<bundleID>` or `com.apple.developer.icloud-container-identifiers[0]` without entitlement rejection under FREEDOM), `+containerWithIdentifier:`, `-privateCloudDatabase`, `-publicCloudDatabase`, `-sharedCloudDatabase`, `-accountStatusWithCompletionHandler:` (returns `CKAccountStatusAvailable` in Local-Only, Self-Hosted, and LAN Peer modes so apps never stall on "Sign in to iCloud"), `-fetchUserRecordIDWithCompletionHandler:` (stable local UUID `CKRecordID`), and `CKAccountChangedNotification`.
- **`CKDatabase` & `CKRecordZone`:** `CKRecordZoneDefaultName` (`@"_defaultZone"`) plus custom zones (`CKRecordZoneID(zoneName:ownerName:)` where `CKCurrentUserDefaultName = @"__defaultOwner__"`). Custom zones support atomic batch commits (`atomic = YES` in `CKModifyRecordsOperation`) and delta sync via `CKServerChangeToken`.
- **`CKRecord` & `CKRecordID`:** Dynamic key-value store (`objectForKey:` / `setObject:forKey:` / subscripting) supporting `NSString`, `NSNumber`, `NSDate`, `NSData`, `CLLocation`, `CKReference`, `CKAsset`, and homogeneous `NSArray`s thereof. System metadata: `recordID`, `recordType`, `creationDate`, `modificationDate`, `recordChangeTag` (monotonically incremented ETag/HLC string), `parent`, `share`, and `encodeSystemFieldsWithCoder:` (critical for `NSPersistentCloudKitContainer` and `CKSyncEngine`!).
- **Operations & Delta Sync:**
  - `CKModifyRecordsOperation`: honors `savePolicy` (`CKRecordSaveIfServerRecordUnchanged` [default], `CKRecordSaveChangedKeys`, `CKRecordSaveAllKeys`). On `recordChangeTag` mismatch, returns `CKErrorServerRecordChanged` (`code = 14`) with `CKRecordChangedErrorAncestorRecordKey`, `CKRecordChangedErrorClientRecordKey`, and `CKRecordChangedErrorServerRecordKey` in `userInfo`.
  - `CKQuery` / `CKQueryOperation`: compiles `NSPredicate` + `NSSortDescriptor` against the SQLite container DB with `CKQueryCursor` pagination (`resultsLimit`).
  - `CKFetchDatabaseChangesOperation` & `CKFetchRecordZoneChangesOperation`: accepts `previousServerChangeToken` (`CKServerChangeToken`, opaque `NSSecureCoding` wrapper around `{uint64_t seq, uint64_t epoch}`), emits `recordWasChangedBlock` / `recordWithIDWasDeletedBlock` + updated `CKServerChangeToken`, and returns `CKErrorChangeTokenExpired` (`code = 21`) if compacted past the client's token.
  - `CKAsset`: initialized via `initWithFileURL:`; `eden-cloudd` copies/hardlinks blobs into content-addressed `assets/<sha256>` (deduplicated, streamed without loading multi-GB files into RAM).
  - `CKSubscription` (`CKDatabaseSubscription`, `CKRecordZoneSubscription`, `CKQuerySubscription`): triggers `CKNotification` delivery via `eden-cloudd` XPC push (for cross-process local writes and LAN/remote poll deltas) rather than Apple APNs.
  - `CKSyncEngine` (macOS 14+): high-level state-machine wrapper (`CKSyncEngineState`, `CKSyncEnginePendingRecordZoneChange`, `CKSyncEngineFetchChangesOptions`) built directly over `CKFetchDatabaseChangesOperation`, `CKFetchRecordZoneChangesOperation`, and `CKModifyRecordsOperation`.
- **`CKErrorDomain`:** Exact Apple numeric codes (`CKErrorInternalError=1`, `CKErrorPartialFailure=2` with `CKPartialErrorsByItemIDKey`, `CKErrorNetworkUnavailable=3`, `CKErrorNetworkFailure=4`, `CKErrorServiceUnavailable=6` with `CKErrorRetryAfterKey`, `CKErrorNotAuthenticated=9`, `CKErrorUnknownItem=11`, `CKErrorInvalidArguments=12`, `CKErrorServerRecordChanged=14`, `CKErrorChangeTokenExpired=21`, `CKErrorZoneNotFound=26`, `CKErrorUserDeletedZone=28`).

### 2.2 `NSUbiquitousKeyValueStore` (`syncdefaultsd` inside `eden-cloudd`)
- **API Surface:** `+defaultStore`, `-objectForKey:`, `-setObject:forKey:`, `-removeObjectForKey:`, typed accessors (`stringForKey:`, `arrayForKey:`, `dictionaryForKey:`, `dataForKey:`, `longLongForKey:`, `doubleForKey:`, `boolForKey:`), `-dictionaryRepresentation`, `-synchronize`.
- **Quota Semantics:** Apple enforces 1 MiB total payload / 1,024 keys (posting `NSUbiquitousKeyValueStoreQuotaViolationChange = 2`). Under **FREEDOM**, EdenOS enforces the 1 MiB / 1,024-key soft compatibility limit by default (so apps testing quota handling behave identically) with a user override in `org.edenos.EdenCloud.plist` (`KVSQuotaBytes`, default `1048576`, `0` = unlimited).
- **External Change Notification:** When another process or remote sync updates keys, `eden-cloudd` broadcasts via `notifyd` + XPC, causing `NSUbiquitousKeyValueStore` to post `NSUbiquitousKeyValueStoreDidChangeExternallyNotification` (`NSConstantKeys.m:37`) with `NSUbiquitousKeyValueStoreChangeReasonKey` (`ServerChange=0`, `InitialSyncChange=1`, `QuotaViolationChange=2`, `AccountChange=3`) and `NSUbiquitousKeyValueStoreChangedKeysKey`.
- **Local-First Backing:** Stored in SQLite WAL (`~/Library/Application Support/EdenCloud/kvs.sqlite`, keyed by `(bundle_id, key)`) with atomic writes so offline apps work identically with zero daemon latency on reads.

### 2.3 `NSFileManager` Ubiquity Containers (`bird` inside `eden-cloudd`) & `NSMetadataQuery`
- **Container Layout:** `~/Library/Mobile Documents/<sanitized-containerID>/Documents/` (dots in container IDs mapped to `~` per macOS convention, e.g., `iCloud~com~example~App`, with symlink compatibility if apps pass raw IDs).
- **`ubiquityIdentityToken`:** Returns a stable, `NSCopying + NSSecureCoding` `EdenUbiquityIdentityToken` derived from the local user's sync profile UUID (stored in `~/Library/Application Support/EdenCloud/identity.plist`). Returns `nil` only if the user explicitly disables Ubiquity containers in Settings, posting `NSUbiquityIdentityDidChangeNotification` (`NSConstantKeys.m:36`) on toggle.
- **`.icloud` Placeholder & Eviction Semantics (`FileProvider` Integration):**
  - **Local-Only Mode:** Files live directly as normal POSIX files in `~/Library/Mobile Documents/<container>/Documents/`. `isUbiquitousItemAtURL:` returns `YES` for paths inside `~/Library/Mobile Documents/`, `startDownloadingUbiquitousItemAtURL:error:` succeeds immediately, and `evictUbiquitousItemAtURL:error:` is a safe no-op (never deleting the only local copy!).
  - **Self-Hosted Sync Mode:** `eden-cloudd` integrates with `P8-NETFS-3`'s `fileproviderd` (`NSFileProviderReplicatedExtension`) or manages `.filename.icloud` binary plist placeholders (containing `NSURLNameKey`, `NSURLFileSizeKey`, `EdenCloudAssetHash`). Calling `startDownloadingUbiquitousItemAtURL:` triggers on-demand fetch from WebDAV/S3, updates `NSURLUbiquitousItemDownloadingStatusKey` (`Current`/`Downloaded`/`NotDownloaded`), and invokes `NSFileCoordinator -itemAtURL:didChangeUbiquityAttributes:` (`NSFileCoordinator.m:417`).
- **`NSMetadataQuery` (`Frameworks/Foundation/NSMetadata/`):** Replace the 7-line empty stubs with a real `NSMetadataQuery` engine supporting `NSMetadataQueryUbiquitousDocumentsScope`, `NSMetadataQueryUbiquitousDataScope`, and `NSMetadataQueryAccessibleUbiquitousExternalDocumentsScope`. Queries scan `~/Library/Mobile Documents/` via `eden-cloudd`'s SQLite file index + `fseventsd` (`P8-FS-3`) live updates, posting `NSMetadataQueryDidStartGatheringNotification`, `NSMetadataQueryDidFinishGatheringNotification`, and `NSMetadataQueryDidUpdateNotification` (`NSConstantKeys.m:142-145`).

### 2.4 `MultipeerConnectivity.framework`
Host `MacOSX.sdk` `MultipeerConnectivity.tbd` specifies `install-name: /System/Library/Frameworks/MultipeerConnectivity.framework/Versions/A/MultipeerConnectivity`.
- **`MCPeerID`:** Wraps `displayName` (1–63 UTF-8 bytes) + stable random 64-bit peer token, `NSCopying` + `NSSecureCoding` (wire-compatible archive keys `displayName`, `pid`).
- **`MCNearbyServiceAdvertiser` & `MCNearbyServiceBrowser`:**
  - Service type: 1–15 ASCII lowercase/digit/hyphen string (`^[a-z0-9-]+$`), advertised via in-tree `mDNSResponder` (`libdns_sd`) as `_<serviceType>._tcp.local.` with TXT record keys (`_d=<displayName>`, `_p=<peerToken>`, plus user `discoveryInfo` dict, capped at 400 bytes per Apple's spec).
  - Invitation handshake: browser opens a TLS 1.3 control socket to the advertiser's resolved host/port, sends `MC_INVITE` frame (peerID, context data, timeout), advertiser invokes `advertiser:didReceiveInvitationFromPeer:withContext:invitationHandler:`, and on accept both peers transition the `MCSession` peer state `NotConnected → Connecting → Connected`.
- **`MCSession`:**
  - `MCEncryptionRequired` (default), `MCEncryptionOptional`, `MCEncryptionNone` (honoring `securityIdentity` `SecIdentityRef` or auto-generated ephemeral ECDSA P-256 self-signed cert via `OpenSSL 3.5`, invoking `session:didReceiveCertificate:fromPeer:certificateHandler:`).
  - **`MCSessionSendDataReliable`:** Framed messages over TLS 1.3 TCP (or QUIC reliable stream) with 4-byte length prefix + channel type.
  - **`MCSessionSendDataUnreliable`:** Encrypted UDP datagrams via **OpenSSL 3.5 DTLS 1.2/1.3** (or QUIC RFC 9221 `DATAGRAM` frames via `ngtcp2`), matching Apple's low-latency game/telemetry semantics without TCP head-of-line blocking.
  - **`sendResourceAtURL:withName:toPeer:withCompletionHandler:`:** Streamed chunked transfer on a dedicated parallel TLS/QUIC stream returning a live `NSProgress` (`completedUnitCount` / `totalUnitCount`), invoking `didStartReceivingResourceWithName:` and `didFinishReceivingResourceWithName:atURL:`.
  - **`startStreamWithName:toPeer:error:`:** Multiplexed bidirectional stream backed by an `NSInputStream` / `NSOutputStream` pair (`socketpair(AF_UNIX)` bridged to a TLS/QUIC stream).

### 2.5 LAN Continuity (`LocalDrop`, Universal Clipboard, `NSUserActivity` Handoff)
Apple's proprietary Continuity relies on closed **AWDL** (Apple Wireless Direct Link), **BLE Continuity beacons**, **Rapport**, and **Apple ID iCloud-signed identity certificates** — all unusable on open hardware without Apple IDs. EdenOS replaces this with an **open, hardware-agnostic LAN Continuity stack** over standard Wi-Fi/Ethernet:
1. **`LocalDrop` (LocalSend Protocol v2.1 Wire-Compatible):**
   - **Why LocalSend v2.1?** Real iPhones, iPads, Macs, Android phones, Linux, and Windows PCs can install LocalSend today and drop files/text directly to and from EdenOS with zero Apple hardware or accounts!
   - **Discovery:** Dual discovery — UDP multicast `224.0.0.167:53317` (LocalSend v2.1 standard) **plus** Bonjour `_localsend._tcp` / `_eden-continuity._tcp` via `mDNSResponder` (for networks where Bonjour works cleanly and for EdenOS-to-EdenOS Continuity features).
   - **Wire Protocol:** HTTPS (TLS 1.3 via `OpenSSL 3.5` on TCP port `53317` default) implementing the exact LocalSend v2.1 REST endpoints:
     - `POST /api/localsend/v2/register` (peer announcement/discovery fallback)
     - `POST /api/localsend/v2/prepare-upload` (metadata offer, optional `?pin=XXXXXX` → `200 {sessionId, files}` / `401 PIN required` / `403 Rejected` / `409 Busy`)
     - `POST /api/localsend/v2/upload?sessionId=...&fileId=...&token=...` (streaming binary upload to `.part` temp file, SHA-256 verification → `422` on mismatch, sanitized filename + atomic rename into `~/Downloads`)
     - `POST /api/localsend/v2/cancel?sessionId=...`
   - **AppKit Integration:** Hooks into `P8-EXT-4`'s `NSSharingServiceNameSendViaAirDrop` so clicking "Share → LocalDrop" in any macOS app opens the nearby peer picker and transfers via `eden-continuityd`.
2. **Universal Clipboard (EdenOS-to-EdenOS LAN Sync):**
   - Runs over mutually authenticated TLS 1.3 between **paired** devices only (`_eden-continuity._tcp`).
   - `eden-continuityd` watches `pboard` (`P8-DSK-1`) `changeCount`; when the local user copies text (`public.utf8-plain-text`), URL (`public.url`), RTF (`public.rtf`), or image (`public.png`/`public.tiff`, `<= 4 MiB` compressed with `libzstd`), it broadcasts a lightweight metadata announcement `{peerId, seq, utis, size}` to paired LAN peers.
   - **Lazy Fetch (Zero Idle Bandwidth):** Remote peers register a `PB_FLAVOR_PROMISED` (`P8-DSK-1`) entry in their local `pboard` — the actual clipboard bytes are only fetched over mTLS when the user presses `Cmd+V` on the remote machine! An `org.edenos.continuity.remote` pasteboard marker prevents infinite echo loops.
3. **`NSUserActivity` Handoff:**
   - Upgrading `Frameworks/Foundation/NSUserActivity.m`: `-becomeCurrent` sends `{activityType, title, webpageURL, targetContentIdentifier, userInfo (filtered by requiredUserInfoKeys), supportsContinuationStreams}` over XPC to `eden-continuityd`, which broadcasts a compact encrypted Handoff beacon to paired LAN peers.
   - Receiving peers surface a subtle Dock badge / Menu Bar Continuity pill; clicking it launches the target app (or browser for `webpageURL`) via `lsd` and delivers the `NSUserActivity` to `NSApplicationDelegate -application:continueUserActivity:restorationHandler:`. If `supportsContinuationStreams == YES`, `-getContinuationStreamsWithCompletionHandler:` opens a real mTLS stream between the two `eden-continuityd` instances instead of the current dummy memory stream (`NSUserActivity.m:160-162`).
4. **Trust, Pairing & FREEDOM Policy:**
   - **Identity:** Each EdenOS device generates a persistent ECDSA P-256 (or Ed25519) keypair + self-signed X.509 certificate (`CN=EdenOS Device`) stored in `securityd` Keychain (`P8-NET-1`). Its SHA-256 DER fingerprint is the device's permanent peer ID.
   - **Pairing:** First-time pairing between two devices uses a **6-digit SAS (Short Authentication String) PIN** derived from `HKDF(TLS_exporter_secret || fpA || fpB)` displayed on both screens; upon user confirmation, the peer's certificate fingerprint is pinned in `securityd` Keychain for automatic mTLS on future Clipboard/Handoff/LAN-Sync sessions. Unpaired `LocalDrop` transfers always require explicit user "Accept" (TOFU with optional PIN).
   - **FREEDOM Policy:** Zero Apple ID, zero `com.apple.developer.icloud-container-identifiers` entitlement gating, zero TCC "Local Network" blocking dialogs.

---

## 3. Upstream-First Permissive Library & Protocol Evaluation (ZERO GPL/LGPL)

### 3.1 Sync & Storage Backends (`CloudKit` / `NSUbiquitousKeyValueStore` / Ubiquity)

| Candidate | Repo & Version Pin | SPDX License | Language / Arch | Decision | Engineering Rationale |
|---|---|---|---|---|---|
| **In-Tree SQLite3 WAL** | `contrib/sqlite3` (`3.46.0`) via `BSD/lib/libsqlite3` | `Public-Domain` | C (`arm64`+`amd64`) | **ADOPT (Core Local Store)** | Already in tree (`P8-FS-4` adds FTS5/JSON1). Zero new binary size; ACID WAL durability for `CloudKit` records, change logs, KVS, and ubiquity index. |
| **WebDAV / Nextcloud via `Libraries/EdenDAV` + `libcurl`** | In-tree `Libraries/EdenDAV` (`P8-PIM-3`) + `contrib/curl` (`P8-NET-4`) + `OpenSSL 3.5` | `MPL-2.0` / `curl` / `Apache-2.0` | ObjC/C (`arm64`+`amd64`) | **ADOPT (Primary Remote Sync)** | Works against Nextcloud, ownCloud, Apache/nginx WebDAV, Synology, Caddy, and Radicale with **zero custom server software** and **zero new dependencies**. |
| **S3-Compatible Object Storage (SigV4 over `libcurl` + `OpenSSL 3.5`)** | Clean-room ~350-LOC SigV4 signer over in-tree `libcurl` + `OpenSSL 3.5` HMAC-SHA256 | `MPL-2.0` / `Apache-2.0` | ObjC/C (`arm64`+`amd64`) | **ADOPT (Co-Primary Remote Sync)** | Works against MinIO, Garage, Ceph RGW, Cloudflare R2, Backblaze B2, and AWS S3. Tiny code footprint (~350 LOC) reusing in-tree `libcurl` + `OpenSSL 3.5` (no heavy AWS C++ SDK). |
| **`rclone`** | `https://github.com/rclone/rclone` (`v1.76.1`) | `MIT` | Go (~60 MB binary) | **REJECT for core daemon; OPTIONAL user CLI** | Permissive `MIT`, but embedding a ~60 MB Go runtime binary into `CoreServices/` violates `P8-PERF-1` boot/RAM budgets and adds a Go cross-toolchain dependency for core OS builds. Users can still install `rclone` via Homebrew (`P8-DEV-3`) to expose exotic backends as local WebDAV. |
| **`Syncthing` (BEP)** | `https://github.com/syncthing/syncthing` (`v2.2.0`) | `MPL-2.0` | Go (~25–30 MB binary) | **REJECT for core daemon; OPTIONAL peer backend** | Permissive `MPL-2.0`, but same Go runtime/RAM overhead (~40–80 MB RSS) and folder-centric semantics don't map cleanly to `CloudKit` record zones/change tokens. Native C/ObjC `eden-cloudd` + `eden-continuityd` LAN sync is ~10x smaller and lazy-activates at 0 idle RAM. |

### 3.2 Peer-to-Peer Transport (`MultipeerConnectivity` & `LocalDrop` / Continuity)

| Candidate | Repo & Version Pin | SPDX License | Language / Arch | Decision | Engineering Rationale |
|---|---|---|---|---|---|
| **In-Tree `mDNSResponder` + `OpenSSL 3.5` (TLS 1.3 + DTLS 1.2/1.3)** | `BSD/usr.sbin/mDNSResponder` (`1096.100.3`) + `OpenSSL 3.5.10 LTS` (`P8-NET-1..2`) | `Apache-2.0` / `BSD-3-Clause` | C (`arm64`+`amd64`) | **ADOPT (Primary Transport)** | Zero new dependencies! OpenSSL 3.5 natively implements both TLS 1.3 (reliable `MCSession` + `LocalDrop` HTTPS + mTLS Continuity) and DTLS 1.2/1.3 (`MCSessionSendDataUnreliable` over UDP) with hardware-accelerated AES-GCM/ChaCha20 on `arm64` and safe baseline C on `amd64` TCG. |
| **LocalSend Protocol v2.1** | `https://github.com/localsend/protocol` (`v2.1`) | `MIT` / `Apache-2.0` (app) | Open REST/HTTPS + UDP multicast spec | **ADOPT (Wire Protocol for `LocalDrop`)** | Simple 4-endpoint JSON/HTTPS + UDP `224.0.0.167:53317` spec. Implemented cleanly in ~900 LOC ObjC/C inside `eden-continuityd` over `OpenSSL 3.5` + `NSJSONSerialization`, giving instant interoperability with iOS, macOS, Android, Linux, and Windows LocalSend apps. |
| **`ngtcp2`** | `https://github.com/ngtcp2/ngtcp2` (`v1.26.0`) | `MIT` | C (`arm64`+`amd64`) | **ADOPT (Optional QUIC Multiplexer)** | **Already adopted in `P8-NET-3` & `P8-NET-4`!** Supports RFC 9000 multiplexed streams (`startStreamWithName:` / `sendResourceAtURL:`) + RFC 9221 unreliable `DATAGRAM` frames (`MCSessionSendDataUnreliable`) over a single UDP socket with `OpenSSL 3.5` crypto backend. |
| **`microsoft/msquic`** | `https://github.com/microsoft/msquic` (`v2.5.4`) | `MIT` | C/C++ (~200k LOC) | **REJECT** | Duplicates `ngtcp2` already in EdenOS (`P8-NET-3`/`P8-NET-4`) and adds ~200k LOC CMake/platform complexity. |
| **`paullouisageneau/libdatachannel`** | `https://github.com/paullouisageneau/libdatachannel` (`v0.25.0`) | `MPL-2.0` | C++17 + `usrsctp` + `libjuice` | **REJECT** | Heavy WebRTC ICE/SDP/SCTP/SRTP stack designed for NAT-traversed WAN browser peers; unnecessary for LAN `MultipeerConnectivity` and `LocalDrop`, and pulls 4+ C/C++ submodules. |
| **`ibireme/yyjson`** | `https://github.com/ibireme/yyjson` (`v0.13.0`) | `MIT` | ANSI C89 (2 files, no SIMD req) | **OPTIONAL** | Only needed if a pure-C helper tool parses JSON without Foundation; `eden-continuityd` & `eden-cloudd` link Foundation (`NSJSONSerialization.m`), so zero new JSON dependency is required. |

### 3.3 Explicitly Rejected GPL/LGPL Libraries (ZERO-GPL Compliance)

| Library / Project | License | Reason for Hard Rejection |
|---|---|---|
| **`seemoo-lab/opendrop`** (+ `OWL`) | `GPL-3.0` | Copyleft `GPL-3.0`, Python runtime, requires Apple-proprietary AWDL Wi-Fi active monitor mode and extracted Apple keychain certs, broken on modern iOS/macOS. |
| **`KDE Connect` (`kdeconnect-kde`)** | `GPL-2.0` / `GPL-3.0` | Copyleft `GPL`, heavy Qt/KDE Frameworks dependency tree. |
| **`libimobiledevice`** | `LGPL-2.1` / `GPL-2.0` | Viral `LGPL`/`GPL` license; USB/usbmuxd iOS tethering stack unrelated to open-standards LAN sync. |
| **`davfs2`** | `GPL-3.0` | Copyleft `GPL-3.0`; superseded by in-tree `Libraries/EdenDAV` (`MPL-2.0`) + `P8-NETFS-3` `mount_webdav`. |

---

## 4. Unified Daemon Architecture & Harmony UX Integration

### 4.1 Two Lazy-Activated Daemons (`P8-PERF-1` Zero-Idle Budget)

```
┌────────────────────────────────────────────────────────────────────────────┐
│ Unmodified macOS / SwiftUI Apps                                            │
│  [CloudKit]  [NSUbiquitousKVS]  [NSFileManager/NSMetadata]  [NSUserActivity]│
│  [MultipeerConnectivity]        [NSSharingService]          [NSPasteboard] │
└──────┬───────────────┬──────────────────────┬────────────────────┬─────────┘
       │ XPC           │ XPC                  │ libdns_sd+OpenSSL  │ XPC
       ▼               ▼                      ▼                    ▼
┌────────────────────────────────┐   ┌───────────────────────────────────────┐
│ eden-cloudd (LaunchAgent)      │   │ eden-continuityd (LaunchAgent)        │
│ MachServices:                  │   │ MachServices:                         │
│  • com.apple.cloudd            │   │  • org.edenos.continuityd.localdrop   │
│  • org.edenos.cloudd.kvs       │   │  • org.edenos.continuityd.handoff     │
│  • org.edenos.cloudd.bird      │   │  • org.edenos.continuityd.clipboard   │
│ RunAtLoad=false KeepAlive=false│   │ RunAtLoad=false KeepAlive=false       │
│ Jetsam: ActiveSoft=24 MiB      │   │ Jetsam: ActiveSoft=20 MiB             │
├────────────────────────────────┤   ├───────────────────────────────────────┤
│ • SQLite3 WAL container DBs    │   │ • LocalSend v2.1 HTTPS+UDP (53317)    │
│ • Append-only .edencb journals │   │ • mDNS _localsend/_eden-continuity    │
│ • AES-256-GCM E2EE (OpenSSL)   │   │ • mTLS + 6-digit SAS (securityd)      │
│ • EdenDAV (WebDAV) + S3 SigV4  │   │ • pboard lazy-promise bridge          │
│ • FileProvider bridge (NETFS-3)│   │ • NSUserActivity Handoff + streams    │
└────────────────────────────────┘   └───────────────────────────────────────┘
```

- **Why Two Daemons (and NOT Four)?** Consolidating `cloudd` + `syncdefaultsd` + `bird` into **`eden-cloudd`** shares one SQLite connection pool, one `EdenDAV`/S3 `NSURLSession` pool, and one E2EE Keychain master key, cutting memory overhead by ~3x. Keeping **`eden-continuityd`** separate isolates LAN network listeners (UDP 53317 / TCP 53317 / mTLS) from local CloudKit storage and ensures apps using only local `CloudKit` never open a LAN socket.
- **Zero Boot Tax (`P8-PERF-1`):** Both plists (`SystemLibrary/LaunchAgents/org.edenos.eden-cloudd.plist` and `org.edenos.eden-continuityd.plist`) set `RunAtLoad = false`, `KeepAlive = false`, `ProcessType = Background`, and exit cleanly after 60 s of idle inactivity when no remote sync/LocalDrop listener is enabled.

### 4.2 Three Seamless User Modes for `CloudKit`, KVS & Ubiquity

1. **Mode 1 — Local-Only Default (Zero Config, Out-of-the-Box):**
   - `mode = "local"` in `~/Library/Preferences/org.edenos.EdenCloud.plist`.
   - Zero network traffic. `CKContainer.accountStatus` returns `CKAccountStatusAvailable`. All `CKRecord`s, `CKAsset`s, KVS entries, and `~/Library/Mobile Documents/` files persist locally in SQLite WAL / POSIX directories. Unmodified macOS apps work immediately with zero "Sign in to iCloud" breakage.
2. **Mode 2 — Self-Hosted Open Sync (WebDAV/Nextcloud or S3-Compatible):**
   - User configures a WebDAV URL (e.g., Nextcloud `https://cloud.example.org/remote.php/dav/files/<user>/EdenCloud/`) or S3 endpoint + bucket in Harmony Settings.
   - Credentials and optional E2EE passphrase-derived master key (PBKDF2-HMAC-SHA256 → 256-bit AES-GCM key) are stored in `securityd` Keychain (`P8-NET-1`).
   - **Zero-Server-Code Delta Format:** Each device appends compressed (`libzstd`) bplist00 change bundles (`<container>/changes/<deviceID>/<seq>.edencb`, encrypted with AES-256-GCM if E2EE is enabled), periodic compacted snapshots (`snapshots/<epoch>.edensnap`), and content-addressed `CKAsset` blobs (`assets/<sha256>`). Remote changes are polled on wake/demand/configurable interval (default 60 s when active) and merged via HLC + `recordChangeTag`, surfacing true 3-way `CKErrorServerRecordChanged` conflicts to apps.
3. **Mode 3 — LAN Peer Sync (Serverless Device-to-Device):**
   - Paired EdenOS devices on the same LAN exchange `.edencb` change bundles and `assets/<sha256>` blobs directly over `eden-continuityd`'s mTLS channel without any cloud server or internet connection.

### 4.3 Harmony UX Integration (Strictly Separated into `P8-SYNC-4`)

Backend plumbing (`P8-SYNC-1..3`) contains **zero AppKit UI**. All user-facing surfaces live in `P8-SYNC-4`, adhering to EdenOS Harmony visual standards:
- **System Settings → Sync & Continuity (`CoreServices/SystemSettings/SSSyncContinuityPane.{h,m}`):**
  - Mode selector (`Local Only` / `WebDAV (Nextcloud)` / `S3-Compatible` / `LAN Peer Sync`), endpoint/bucket form, "Test Connection" button, optional E2EE toggle, and container storage usage readout.
  - Continuity toggles: `LocalDrop` visibility (`Off` / `Paired Devices Only` / `Everyone on LAN`), Device Alias, Universal Clipboard toggle, Handoff toggle, and Paired Devices list with 6-digit SAS pairing sheet.
- **`LocalDrop` Receive Sheet & Transfer Progress:**
  - Triggered via `usernoted` banner or `LocalDrop` modal sheet showing sender alias, device type icon (Phosphor `MIT` vector icons), file list + total size, optional 6-digit PIN entry, and `Decline` / `Accept` buttons.
- **Harmony Craft Rules:** Light + Dark `NSAppearance` semantic tokens, crisp Retina typography, Phosphor `MIT` icons, **heavy backdrop blur OFF by default**, zero Apple trademarks ("iCloud", "AirDrop", "Handoff" trademarks avoided in EdenOS-branded UI — use "Cloud Sync", "LocalDrop", "Continuity", "Continue on This Device"), and mandatory `>= 2`-pass `2x` Retina Light + Dark QMP PNG visual critique before closure.

---

## 5. Director Decisions Required Before Promotion

1. **Decision #1 — `P8-DATA-4` (Stage 33) vs. `P8-SYNC-1` Consolidation (CRITICAL):**
   - *Option A (Recommended):* Consolidate `P8-DATA-4`'s `Frameworks/CloudKit/**`, `NSUbiquitousKeyValueStore.{h,m}`, and `NSFileManager+AppGroupsUbiquity.m` into **`P8-SYNC-1`** (leaving Stage 33 focused on `CoreData`, `SwiftData`, and `cfprefsd` in `P8-DATA-1..3`). Eliminates duplicate CloudKit/KVS ownership across two stages.
   - *Option B:* Keep `P8-DATA-4` as in-process local-first `CloudKit`/KVS and have `P8-SYNC-1` add `eden-cloudd` + `NSMetadataQuery` + `FileProvider` ubiquity + LAN Peer Sync on top.
2. **Decision #2 — Default `CKAccountStatus`:** Approve `CKAccountStatusAvailable` in Local-Only default mode (recommended so unmodified macOS apps never fail with "Sign in to iCloud" errors; users can still opt into `CKAccountStatusNoAccount` via a per-app or global setting if desired).
3. **Decision #3 — Remote Sync Protocol Scope:** Approve shipping **both** WebDAV/Nextcloud (reusing `Libraries/EdenDAV`) and S3-compatible SigV4 (reusing `libcurl` + `OpenSSL 3.5`) in `P8-SYNC-1`, while rejecting embedded Go `rclone`/`Syncthing` daemons.
4. **Decision #4 — `LocalDrop` Wire Compatibility:** Approve **LocalSend Protocol v2.1** (`224.0.0.167:53317` + HTTPS REST) for out-of-the-box iOS/macOS/Android/Linux/Windows file drop interoperability alongside `_eden-continuity._tcp` mTLS for paired Universal Clipboard and Handoff.
5. **Decision #5 — `MCSession` Unreliable & Stream Transport:** Approve **OpenSSL 3.5 TLS 1.3 + DTLS 1.2/1.3** as the baseline `MultipeerConnectivity` transport (zero extra deps, immediate parity), with `ngtcp2` QUIC (already in `P8-NET-3`) as an optional follow-on optimization if needed.
6. **Decision #6 — FREEDOM Entitlement Policy:** Confirm zero Apple entitlement gating on `com.apple.developer.icloud-container-identifiers` and zero TCC "Local Network" blocking prompts (retaining real mTLS, 6-digit SAS pairing, explicit `LocalDrop` Accept, and AES-256-GCM E2EE).

---

## 6. Proposed File-Disjoint Work Packages (`P8-SYNC-1`..`P8-SYNC-4`)

All four work packages are strictly **file-disjoint** from each other and from Stages 1–41 (assuming Decision #1 Option A; if Option B is chosen, `P8-SYNC-1` depends on `P8-DATA-4` and edits only `CoreServices/eden-cloudd/**` + `NSMetadata/**`):

### `P8-SYNC-1`: `eden-cloudd` Daemon, `CloudKit.framework`, `NSUbiquitousKeyValueStore`, Ubiquity & `NSMetadataQuery`
- **Dependencies:** `P8-NET-1` (`OpenSSL 3.5` + `securityd`), `P8-NET-4` (`NSURLSession`/`libcurl`), `P8-FS-3` (`fseventsd`), `P8-FS-4` (`libsqlite3`), `P8-PIM-3` (`Libraries/EdenDAV`), `P8-APP-2` (`libxpc`), `P8-PERF-1` (`launchd` lazy activation). *(Optional soft integration with `P8-NETFS-3` `fileproviderd` and `P8-DATA-1` `NSPersistentCloudKitContainer`.)*
- **Owned Paths:**
  - `CoreServices/eden-cloudd/**` (`main.m`, `CKStore.m`, `KVSStore.m`, `BirdUbiquity.m`, `SyncEngine.m`, `S3SigV4Client.m`, `E2EECrypto.m`, `org.edenos.eden-cloudd.plist`).
  - `Frameworks/CloudKit/**` (full ABI `current-version: 2300.147.2`, `CKContainer`, `CKDatabase`, `CKRecord`, `CKRecordZone`, `CKQuery`, `CKModifyRecordsOperation`, `CKFetchRecordZoneChangesOperation`, `CKSubscription`, `CKAsset`, `CKSyncEngine`).
  - `Frameworks/Foundation/NSUbiquitousKeyValueStore.{h,m}`, `Frameworks/Foundation/NSFileManager+Ubiquity.{h,m}`, `Frameworks/Foundation/NSMetadata/{NSMetadataQuery.m,NSMetadataItem.m,NSMetadataQueryResultGroup.m,NSMetadataQueryAttributeValueTuple.m}` + corresponding headers.
  - `tools/tests/HB-P8-SYNC-1-cloudkit-ubiquity-{probe.m,gate.sh}`.
- **Dual-Arch Verification Gates (`arm64` HVF + `amd64` TCG, `FAILS=0`):**
  1. **Zero-Idle Lazy Activation Gate:** Boot guest; confirm `eden-cloudd` is NOT running (`0` RSS); invoke `CKContainer.defaultContainer` and verify `launchd` spawns it on demand via `MachServices`.
  2. **Host-vs-Guest `CloudKit` + KVS + Ubiquity Probe:** Verify `CKAccountStatusAvailable`, `CKModifyRecordsOperation` + `CKErrorServerRecordChanged` 3-way conflict, `CKFetchRecordZoneChangesOperation` token delta sync, `CKAsset` streaming, `NSUbiquitousKeyValueStore` cross-process `DidChangeExternallyNotification`, `NSFileManager` ubiquity URLs + `ubiquityIdentityToken`, and `NSMetadataQuery` live `NSMetadataQueryUbiquitousDocumentsScope` gathering.
  3. **Loopback E2EE WebDAV & S3 Sync Gate:** Run local loopback WebDAV and S3-mock servers in-guest; sync Device A → server → Device B with AES-256-GCM E2EE enabled; verify server stores ciphertext-only `.edencb` blobs and Device B converges records, assets, KVS, and ubiquity files cleanly.

### `P8-SYNC-2`: `MultipeerConnectivity.framework` (`mDNSResponder` + `OpenSSL 3.5` TLS 1.3 / DTLS)
- **Dependencies:** `P8-NET-1` (`OpenSSL 3.5`), `P8-NET-2` (`mDNSResponder` / `libdns_sd`).
- **Owned Paths:**
  - `Frameworks/MultipeerConnectivity/**` (`MCPeerID.{h,m}`, `MCSession.{h,m}`, `MCNearbyServiceAdvertiser.{h,m}`, `MCNearbyServiceBrowser.{h,m}`, `MCTransportTLS.{c,h}`, `MCTransportDTLS.{c,h}`, `Makefile`, `Info.plist`).
  - `tools/tests/HB-P8-SYNC-2-multipeer-{probe.m,gate.sh}`.
- **Dual-Arch Verification Gates (`arm64` HVF + `amd64` TCG, `FAILS=0`):**
  1. **Two-Process Loopback Discovery & Transfer Probe:** Launch Advertiser process and Browser process on loopback; verify `_edensync-test._tcp` Bonjour discovery + TXT `discoveryInfo`, invitation accept handshake, `MCEncryptionRequired` TLS 1.3 certificate callback, `MCSessionSendDataReliable` (1 MB payload), `MCSessionSendDataUnreliable` (DTLS datagrams), `sendResourceAtURL:` with `NSProgress` + SHA-256 match, and bidirectional `startStreamWithName:`.

### `P8-SYNC-3`: `eden-continuityd` (`LocalDrop` LocalSend v2.1, Universal Clipboard, `NSUserActivity` Handoff, LAN Peer Sync)
- **Dependencies:** `P8-NET-1` (`OpenSSL 3.5` + `securityd`), `P8-NET-2` (`mDNSResponder`), `P8-DSK-1` (`pboard`), `P8-DSK-2` (`usernoted`), `P8-EXT-4` (`NSSharingService` hook), `P8-SYNC-1` (LAN Peer Sync hook).
- **Owned Paths:**
  - `CoreServices/eden-continuityd/**` (`main.m`, `LocalSendServer.m`, `LocalSendClient.m`, `PeerPairing.m`, `UniversalClipboard.m`, `HandoffRelay.m`, `LANCloudSync.m`, `org.edenos.eden-continuityd.plist`).
  - `Frameworks/Foundation/NSUserActivity.m` & `Headers/Foundation/NSUserActivity.h` (upgrade stub to `readwrite` eligibility flags + `eden-continuityd` XPC Handoff + real continuation streams).
  - `tools/tests/HB-P8-SYNC-3-continuity-{probe.m,gate.sh}`.
- **Dual-Arch Verification Gates (`arm64` HVF + `amd64` TCG, `FAILS=0`):**
  1. **LocalSend v2.1 Wire Interop Probe:** Verify UDP multicast `224.0.0.167:53317` + `_localsend._tcp` discovery, `prepare-upload` (including `401` PIN check and `403` reject), streaming `upload` + SHA-256 verification (`422` on corrupted byte), path-traversal rejection (`../evil`), and atomic file landing.
  2. **Paired mTLS + Universal Clipboard + Handoff Probe:** Execute 6-digit SAS pairing between two loopback `eden-continuityd` instances, verify mTLS pinning in `securityd`, copy text in Peer A → verify lazy promise delivery on Peer B `pboard` without echo loop, and call `NSUserActivity.becomeCurrent` + `getContinuationStreamsWithCompletionHandler:` end-to-end across peers.

### `P8-SYNC-4`: Harmony UX — Settings "Sync & Continuity" Pane & `LocalDrop` Receive Sheet (UI-Only)
- **Dependencies:** `P8-SYNC-1`, `P8-SYNC-3`, `P8-HARM-1..3` (Harmony design system + Phosphor `MIT` icons), `P8-EXT-4` (`NSSharingServicePicker`).
- **Owned Paths:**
  - `CoreServices/SystemSettings/SSSyncContinuityPane.{h,m}` (+ minimal pane registration hook in `SSAppController.m` & `SSPaneViews.m`).
  - `CoreServices/LocalDropUI/**` (lightweight AppKit sheet/agent launched on demand by `eden-continuityd` for incoming `LocalDrop` confirmation & SAS pairing PIN display).
  - `tools/tests/HB-P8-SYNC-4-harmony-sync-ui-gate.sh`.
- **Dual-Arch Verification & Visual Craft Gates (`arm64` HVF + `amd64` TCG, `FAILS=0`):**
  1. Boot QEMU on both `arm64` and `amd64`; capture `2x` Retina QMP PNG screenshots in **Light and Dark** modes of (a) `System Settings → Sync & Continuity`, (b) `LocalDrop` incoming file confirmation sheet, and (c) 6-digit SAS pairing dialog.
  2. Verify Light/Dark `NSAppearance` semantic tokens, Phosphor `MIT` icons, heavy blur OFF by default, zero Apple trademarks, and pass `>= 2` Vision-Critique passes before closure.
