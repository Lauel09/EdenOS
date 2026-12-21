# Research Track #36: Backup, Local Snapshots, Time Machine (`tmutil` / `backupd` / `CSBackup`), System Recovery (`asr`) & Migration Assistant Architecture for EdenOS

**Status:** Research Memo (Slot #6 — Research-Only)  
**Target Tree:** `/Users/ariya/eden-os/EdenOS` (`arm64` + `amd64` dual-arch)  
**Proposed Roadmap Placement:** Phase 8, Stage 36 (`P8-BKP-1` through `P8-BKP-4`)  
**Policy Compliance:** Upstream-First · Zero GPL/AGPL/LGPL in Core OS · Zero Duplicate Vendoring · FREEDOM Policy · Harmony Branding · Dual-Arch Parity (`arm64` HVF + `amd64` TCG `-mno-avx -mno-avx2`)

---

## 1. Executive Summary & Architectural Overview

A daily-driver macOS-compatible desktop OS requires four tightly coupled data-protection primitives: (1) **application-level backup exclusion APIs** (`CSBackupSetItemExcluded`, `NSURLIsExcludedFromBackupKey`) so real macOS apps stop backing up multi-gigabyte caches and SQLite WAL files; (2) **automated, deduplicated, end-to-end encrypted incremental backups** (`backupd` + `tmutil(8)`) accelerated by `FSEvents` rather than full-disk `stat()` crawls; (3) **local snapshots, atomic OS rollback, and block/file system recovery** (`tmutil localsnapshots`, `P8-HW-5` A/B slot rollback, `asr(8)`, Recovery Mode); and (4) **frictionless user migration** (`MigrationAssistant.app` / `eden-migrate`) from EdenOS backups, existing macOS Time Machine drives (HFS+ and read-only APFS via landed `mount_apfs`), or a live Mac/EdenOS peer over LAN.

### Key Architectural Decision: Native C11/ObjC Engine with Restic Repository v2 Compatibility

After evaluating `restic` (Go, `BSD-2-Clause`), `kopia` (Go, `Apache-2.0`), `rustic` (Rust, `Apache-2.0`/`MIT`), and `borg` (Python+C, `BSD-3-Clause`) against EdenOS's dual-arch cross-compilation toolchain, base-image footprint, and exact Darwin metadata requirements, **the recommended architecture is a lean native C11/C++17 library (`libedenbackup.dylib`) + `backupd` daemon built directly on EdenOS's already-staged permissive primitives**:

- **Chunking:** Vendored ~150-line Gear-hash **FastCDC** (MIT, pure C, zero SIMD required, safe under `-mno-avx -mno-avx2` on `amd64` TCG) or optional Rabin CDC compatibility mode.
- **Compression:** In-tree `libzstd` (`BSD/lib/libzstd`, `BSD-3-Clause`, built with `-DZSTD_DISABLE_ASM -DZSTD_MULTITHREAD=1`).
- **Cryptography:** In-tree **OpenSSL 3.5.10 LTS** (`libcrypto.3.dylib`, `Apache-2.0`) providing **AES-256-GCM** (or **XChaCha20-Poly1305**), **SHA-256**, **HKDF**, and **RFC 9106 Argon2id** (`EVP_KDF_fetch(NULL, "ARGON2ID", NULL)`).
- **Catalog & Deduplication Index:** In-tree **SQLite 3.46.0** (`BSD/lib/libsqlite3`, `Public Domain`, WAL mode).
- **Darwin Metadata Preservation:** In-tree Apple OSS **`copyfile(3)`** (`Libraries/Libsystem/copyfile`, `APSL-2.0`) for xattrs, resource forks, `FinderInfo`, POSIX ACLs (`filesec_t`), BSD `chflags`, hardlinks, and sparse files (`SEEK_HOLE`/`SEEK_DATA`/`F_PUNCHHOLE`).
- **Change Detection & Hot-Plug:** Landed **`fseventsd` (`P8-FS-3`)** for sub-second incremental directory dirtying and landed **`diskarbitrationd` (`P8-FS-2`)** for hot-plug USB/APFS/HFS+/exFAT backup volume detection.
- **Open-Format Interoperability (FREEDOM Policy):** Repository layout uses a documented, open JSON + content-addressed packfile format (`eden-backup-v1`) with an optional **restic repository v2** read/write profile (Rabin CDC + AES-256-CTR + Poly1305 + zstd) so users can inspect or restore EdenOS backups on macOS/Linux/BSD with standard upstream `restic` if desired — **zero proprietary lock-in, zero iCloud requirement, zero TCC Full-Disk-Access modal nags**.

### System Architecture Diagram

```
+======================================================================================+
|                           USER & APP INTERFACES                                      |
|  +------------------------+  +---------------------+  +---------------------------+  |
|  | Harmony SystemSettings |  | Atlas History /     |  | MigrationAssistant.app    |  |
|  | General -> Backup      |  | Snapshot Browser    |  | & /usr/sbin/eden-migrate  |  |
|  | (Modern/Classic L/D)   |  | (File Version Diff) |  | (Backup / macOS TM / LAN) |  |
|  +-----------+------------+  +----------+----------+  +-------------+-------------+  |
|              |                          |                           |                |
|  +-----------v------------+  +----------v----------+  +-------------v-------------+  |
|  | /usr/bin/tmutil(8)     |  | /usr/sbin/asr(8)    |  | App APIs (CoreServices /  |  |
|  | CLI (macOS-compatible) |  | Block/DMG/File Copy |  | CFURL / NSURL Exclusions) |  |
|  +-----------+------------+  +----------+----------+  +-------------+-------------+  |
+==============|==========================|===========================|================+
               | XPC / Mach / UNIX Socket |                           | xattr + plist
               | (/var/run/backupd.sock)  |                           v
+==============v==========================|============================================+
|                         CORE DAEMON: /usr/libexec/backupd                            |
|  +--------------------------------------------------------------------------------+  |
|  | Scheduler & Policy Engine                                                      |  |
|  |  - GFS Retention (24h hourly / 30d daily / weekly until <10% free)             |  |
|  |  - powerd (AC vs battery)  ·  diskarbitrationd (auto-trigger on plug-in)       |  |
|  |  - FSEvents Incremental Cursor (per-destination vol_uuid + last_event_id)      |  |
|  |  - Exclusion Resolver (sticky xattr + SkipPaths + default cache skip rules)    |  |
|  +---------------------------------------+----------------------------------------+  |
|                                          v                                           |
|  +--------------------------------------------------------------------------------+  |
|  | libedenbackup.dylib (Native C11 Engine — zero Go/Rust/Python runtime bloat)    |  |
|  |  [FastCDC/Rabin] -> [libzstd] -> [OpenSSL 3.5 AEAD + Argon2id] -> [SQLite3]    |  |
|  |  Metadata Codec: copyfile(3) xattrs, rsrc forks, ACLs, chflags, sparse holes   |  |
|  +----+------------------------+--------------------------+-----------------------+  |
+=======|========================|==========================|==========================+
        |                        |                          |
        v                        v                          v
+--------------------+  +------------------------+  +-------------------------------+
| LOCAL SNAPSHOTS    |  | REMOVABLE / LOCAL VOLS |  | NETWORK & CLOUD TARGETS       |
| /.eden-local-      |  | HFS+ / exFAT / APFS    |  | SMB 2/3 (/sbin/mount_smbfs)   |
|  snapshots/ (HFS+) |  | (diskarbitrationd)     |  | WebDAV  (/sbin/mount_webdav)  |
|  -> Future COW/APFS|  | + LUKS2 FDE (P8-SEC-4) |  | S3-Compat (OpenSSL SigV4)     |
| + P8-HW-5 A/B OTA  |  | + macOS TM R/O Import  |  | (Zero iCloud lock-in)         |
+--------------------+  +------------------------+  +-------------------------------+
```

---

## 2. Current EdenOS Inventory (Read-Only `file:line` Audit)

Every finding below was verified directly against `/Users/ariya/eden-os/EdenOS` via read-only inspection.

| Subsystem / Capability | Current Status | Exact `file:line` Evidence | Gap / Reusable Value for Stage 36 |
| :--- | :--- | :--- | :--- |
| **`NSURLIsExcludedFromBackupKey` / `kCFURLIsExcludedFromBackupKey` constants** | **Defined** | `Frameworks/CoreFoundation/A8NSConstants.c:52,257`; `Frameworks/CoreFoundation/CFURL.h:583,827` | String constants and `CFURLSetResourcePropertyForKey` declaration exist. |
| **`CFURL` resource property getter** | **Stubbed (`false`)** | `Frameworks/CoreFoundation/F15Shim.c:210,238-241` | Unconditionally returns `*out = boolVal(false); return true;`. Never reads `com.apple.metadata:com_apple_backup_excludeItem` xattr, parent directories, or `SkipPaths`. |
| **`CFURL` resource property setter** | **No-op** | `Frameworks/CoreFoundation/F15Shim.c:466-481` | Only handles `kCFURLIsHiddenKey` (`chflags 0x8000u`); silently returns `true` for `kCFURLIsExcludedFromBackupKey` without calling `setxattr`/`removexattr`. |
| **Foundation `NSURL` resource value APIs** | **Incomplete / Missing** | `Frameworks/Foundation/Headers/Foundation/NSURL.h:1-106`; `Frameworks/Foundation/NSURL/NSURL.m:1107-1126` | `resourceValuesForKeys:error:` only implements `NSURLNameKey` and `NSURLIsDirectoryKey`. `getResourceValue:forKey:error:` and `setResourceValue:forKey:error:` are **completely absent** — must be implemented and bridged to `CFURL` in `P8-BKP-1`. |
| **`CoreServices` `CSBackup*` APIs** | **Missing (0%)** | `Frameworks/CoreServices/CoreServices.h:1-180`; `Frameworks/CoreServices/CoreServices.reexports` | `CSBackupSetItemExcluded` and `CSBackupIsItemExcluded` do not exist anywhere in `Frameworks/`. Must be implemented in `CoreServices` (exported + re-exported). |
| **`backupd` / `tmutil(8)` / `asr(8)` / `MigrationAssistant`** | **Missing (0%)** | Repo-wide `find_by_name` (`*tmutil*`, `*backupd*`, `*asr*`) | Zero backup daemons, zero `tmutil`, zero Apple Software Restore `asr`, zero Migration Assistant app/CLI exist today. |
| **`FSEvents` (`fseventsd` + `FSEvents.framework`)** | **LANDED (`P8-FS-3`)** | `CoreServices/fseventsd/main.c:1-600+`; `CoreServices/fseventsd/fseventsd_proto.h:12-30`; `CoreServices/fseventsd/journal.h:27-57`; `Frameworks/FSEvents/FSEvents.h:42-67,89-121` | **Directly reusable.** Full `/dev/fsevents` reader, inode rename pairing, monotonic 64-bit `FSEventStreamEventId`, per-volume SQLite WAL journals in `/var/db/fseventsd/<vol-uuid>.sqlite`, IPC ops `FSED_REQ_{SUBSCRIBE,FLUSH,GET_CURRENT_ID,GET_DEV_UUID,GET_LAST_ID_BEFORE_TIME,PURGE_EVENTS}` and `MustScanSubDirs`/`EventIdsWrapped` flags. |
| **`DiskArbitration` (`diskarbitrationd` + `DADisk`)** | **LANDED (`P8-FS-2`)** | `CoreServices/diskarbitrationd/main.c:1-540`; `Frameworks/DiskArbitration/DADisk.h:39-96` | **Directly reusable.** Event-driven IOKit `IOMedia` notifications (`DA_EVT_DISK_{APPEARED,DESC_CHANGED,DISAPPEARED}`), server-side `DADissenterRef` unmount arbitration, full `kDADiskDescriptionVolume{Kind,Mountable,Name,Network,Path,Type,UUID}Key` and `Media{Removable,Encrypted,Size}` metadata. |
| **Filesystem Mount Helpers** | **LANDED (`P8-FS-2`)** | `BSD/sbin/mount_apfs/`, `BSD/sbin/mount_exfat/`, `BSD/sbin/mount_hfs/`, `BSD/sbin/newfs_hfs/`, `BSD/sbin/fsck_hfs/` | **Directly reusable.** Writable HFS+ + exFAT for local/removable backup drives; **read-only `mount_apfs`** enables direct macOS Time Machine APFS backup import in Migration Assistant! |
| **Compression (`libzstd` & `libcompression`)** | **In-Tree** | `BSD/lib/libzstd/Makefile:1-54` (`-DZSTD_MULTITHREAD=1 -DZSTD_DISABLE_ASM`); `Libraries/libcompression/{compression.h:21-29,Makefile:1-60}` | **Directly reusable.** `libzstd` (`BSD-3-Clause`) is already built with `ZSTD_DISABLE_ASM` (100% safe on `amd64` TCG without AVX/AVX2). |
| **Cryptography (`OpenSSL 3.5.10 LTS`)** | **In-Tree** | `tools/build-net-crypto-upstream.sh:1-25,180-232` (`/usr/lib/libcrypto.3.dylib`, `Apache-2.0`) | **Directly reusable.** Provides AES-256-GCM, XChaCha20-Poly1305, SHA-256, HKDF, HMAC-SHA256 (for S3 SigV4), and RFC 9106 **Argon2id** (`EVP_KDF_fetch`) with zero extra vendor deps. |
| **Catalog Database (`SQLite 3.46.0`)** | **In-Tree** | `BSD/lib/libsqlite3/Makefile:1-38`; `contrib/sqlite3/` (`Public Domain`, `-DSQLITE_THREADSAFE=1`) | **Directly reusable.** Ideal for chunk index, snapshot manifests, and `FSEvents` cursor persistence in WAL mode. |
| **Darwin Metadata Copy (`copyfile(3)`)** | **In-Tree** | `Libraries/Libsystem/copyfile/copyfile.c:1-1400+`; `Libraries/Libsystem/copyfile/xattr_flags.c:52-75` | **Directly reusable.** Preserves xattrs, resource forks (`XATTR_RESOURCEFORK_NAME`), `FinderInfo`, ACLs (`filesec_t`/`acl_to_text`), `chflags`, sparse files (`COPYFILE_DATA_SPARSE` via `SEEK_HOLE`/`SEEK_DATA`/`F_PUNCHHOLE`), AppleDouble pack/unpack. `xattr_flags.c:55,66` already classifies `com.apple.metadata:` as `"PS"` (`NO_EXPORT | SYNCABLE`). |
| **System Settings Catalog** | **Landed** | `CoreServices/SystemSettings/SSAppController.m:248-328` | `_buildPaneCatalog` registers 7 `SSPaneDescriptor` panes (`about`/"General", `appearance`, `displays`, `sound`, `network`, `keyboard`, `users`); `_normalizePaneID:` routes `x-apple.systempreferences:com.apple.preference.*` URLs — clean extension point for `backup` + `com.apple.preference.timemachine` compatibility alias. |
| **Cross-Stage Seams (Phase 8 Architecture)** | **Specified / Staged** | `Docs/research/baremetal-boot-installer-oobe-ota-architecture.md` (`P8-HW-4/5` 4-partition GPT + A/B HFS+ + `edenslotctl`/`softwareupdated`); `Docs/research/security-auth-pam-fde-firewall-architecture.md` (`P8-SEC-1` `opendirectoryd`, `P8-SEC-4` `IOEdenCrypt` LUKS2); `Docs/research/network-filesystems-smb-nfs-webdav-fileprovider-architecture.md` (`P8-NETFS-1..4` `mount_smbfs`/`mount_webdav`); `Docs/research/coredata-swiftdata-cfprefsd-persistence-sync-architecture.md` (`EdenDAV` + S3 SigV4); `Docs/fleet/ROADMAP.md:382` (`P8-DSK-4` `powerd`) | All upstream seams are cleanly defined; Stage 36 (`P8-BKP-1..4`) slots directly after Stage 35 (`P8-3D-1..4`) with zero file overlap. |

---

## 3. Detailed Technical Design (Pillars 1–5)

### Pillar 1: `CSBackup` & `NSURLIsExcludedFromBackupKey` Exclusion Semantics

macOS applications (Xcode, Homebrew, SQLite-backed apps, Chromium, Electron, Mail, Photos) routinely mark caches and regenerable databases as excluded from backups. Getting the exact macOS wire format and inheritance semantics right is mandatory for binary/source app compatibility.

#### 1.1 Exact On-Disk xattr Wire Format (Sticky Exclusions)
- **Extended attribute name:** `com.apple.metadata:com_apple_backup_excludeItem`
- **Extended attribute value:** A **binary property list (`bplist00`)** encoding a single `CFString` with exact value `"com.apple.backupd"` (61 bytes total, identical to macOS `bplist00` output from `CFPropertyListCreateData(..., kCFPropertyListBinaryFormat_v1_0, ...)`).
- **Sticky semantics:** Because the exclusion lives in the file/directory's xattr, moving or renaming the item within a volume preserves the exclusion automatically. `Libraries/Libsystem/copyfile/xattr_flags.c:55,66` already marks the `com.apple.metadata:` prefix as `"PS"` (`SYNCABLE`), so safe-save atomic rewrites preserve it.
- **Symlink handling:** Use `XATTR_NOFOLLOW` on `getxattr`/`setxattr`/`removexattr` when operating on symlinks directly (matching macOS `CSBackupSetItemExcluded` behavior), while `NSURL` resource property calls follow symlinks unless `NSURLIsSymbolicLinkKey` is requested without resolution.

#### 1.2 Fixed-Path Exclusions (`SkipPaths`)
- **Config file:** `/Library/Preferences/com.apple.TimeMachine.plist` (root-owned `0644`, binary or XML plist).
- **Key:** `SkipPaths` (`CFArray` of absolute `CFString` paths, e.g. `"/Users/ariya/VirtualMachines"`). Also honor `SkipSystemFiles` (`CFBoolean`) and `ExcludedVolumeUUIDs` (`CFArray` of volume UUID strings).
- **Semantics:** Unlike sticky xattr exclusions, a fixed-path exclusion applies to whatever resides at that path even if replaced or recreated, and does **not** follow the file if moved elsewhere. Writing `SkipPaths` requires root privileges (or IPC to `backupd` / `tmutil addexclusion -p`).

#### 1.3 `CoreServices` `CSBackup` C API (`Frameworks/CoreServices/CSBackup.h` & `CSBackup.c`)
Export exact Apple ABI symbols from `CoreServices.framework` (and re-export via `CoreServices.reexports`):
```c
OSStatus CSBackupSetItemExcluded(CFURLRef item, Boolean exclude, Boolean excludeByPath);
Boolean  CSBackupIsItemExcluded(CFURLRef item, Boolean *excludeByPath);
```
- **`CSBackupSetItemExcluded(item, exclude, excludeByPath)`**:
  - Extract POSIX path via `CFURLGetFileSystemRepresentation`. Return `paramErr` (`-50`) if non-file URL or invalid; return `fnfErr` (`-43`) if `lstat()` fails with `ENOENT`.
  - If `excludeByPath == false` (sticky):
    - If `exclude == true`: write the 61-byte `bplist00` (`"com.apple.backupd"`) to `com.apple.metadata:com_apple_backup_excludeItem` via `setxattr(..., XATTR_NOFOLLOW)`. Map `EACCES`/`EPERM` → `permErr` (`-54`), `ENOTSUP` → `errFSAttributeNotFound` (`-1402`).
    - If `exclude == false`: call `removexattr(..., XATTR_NOFOLLOW)`; treat `ENOATTR` as `noErr`.
  - If `excludeByPath == true` (fixed-path):
    - Send an IPC request to `backupd` (or mutate `/Library/Preferences/com.apple.TimeMachine.plist` `SkipPaths` directly if `geteuid() == 0`) to atomically add/remove the standardized canonical path.
- **`CSBackupIsItemExcluded(item, excludeByPath)`**:
  - **Direct check:** Check `getxattr(path, "com.apple.metadata:com_apple_backup_excludeItem", ...)` first; if present and decodes to `"com.apple.backupd"`, set `*excludeByPath = false` (if non-NULL) and return `true`.
  - **Fixed-path check:** Check cached `SkipPaths` (reloaded on `com.apple.TimeMachine.plist` mtime/inode change); if `path` matches an entry or is a descendant of an entry, set `*excludeByPath = true` and return `true`.
  - **Parent-directory inheritance:** Walk ancestor directories up to volume mount root (`st_dev` boundary). If any ancestor carries the sticky xattr, set `*excludeByPath = false` and return `true`.

#### 1.4 `CFURL` & `NSURL` Bridging (`F15Shim.c` + `NSURL.m`)
- In `Frameworks/CoreFoundation/F15Shim.c`:
  - `CFURLCopyResourcePropertyForKey` (`:238-241`): replace the hardcoded `false` with a call to the shared helper (calling `CSBackupIsItemExcluded` semantics directly in CF to avoid circular CF→CoreServices link dependency, using `getxattr` + `SkipPaths` check).
  - `CFURLSetResourcePropertyForKey` (`:466-481`): handle `kCFURLIsExcludedFromBackupKey` by accepting `CFBooleanRef` (`kCFBooleanTrue` / `kCFBooleanFalse`), writing/removing `com.apple.metadata:com_apple_backup_excludeItem`, and returning `false` with `CFErrorRef` (`kCFErrorDomainPOSIX` / `errno`) on failure.
- In `Frameworks/Foundation/NSURL/NSURL.m` & `Headers/Foundation/NSURL.h`:
  - Implement `- (BOOL)getResourceValue:(out id *)value forKey:(NSURLResourceKey)key error:(out NSError **)error` and `- (BOOL)setResourceValue:(id)value forKey:(NSURLResourceKey)key error:(out NSError **)error`, and extend `- (NSDictionary *)resourceValuesForKeys:error:` (`:1107-1126`) to bridge `NSURLIsExcludedFromBackupKey` (plus `NSURLIsHiddenKey`, `NSURLFileSizeKey`, etc.) directly to `CFURLCopyResourcePropertyForKey` / `CFURLSetResourcePropertyForKey`.

#### 1.5 Standard Default Exclusion Set
Shipped in `/System/Library/CoreServices/backupd.bundle/Contents/Resources/StdExclusions.plist` (exact macOS parity + opt-in developer profile):
- **Always excluded (system/transient):** `/private/var/vm/*` (swap/sleepimage), `/private/tmp/*`, `/tmp/*`, `/private/var/tmp/*`, `/private/var/run/*`, `/private/var/db/fseventsd/*`, `/.Spotlight-V100`, `/.fseventsd`, `/.Trashes`, `/.eden-local-snapshots`, `/Volumes/*`, `/dev`, `/System/Library/Caches/*`, `/Library/Caches/*`, `~/Library/Caches/*`, `~/Library/Logs/*`, `~/.Trash/*`, browser cache directories (`~/Library/Caches/org.chromium.*`, `~/Library/Application Support/*/Cache/*`), and any file/dir with sticky xattr `com.apple.metadata:com_apple_backup_excludeItem`.
- **Optional developer-friendly toggle** (enabled via Harmony Settings toggle or `com.apple.TimeMachine.plist` `EdenExcludeBuildArtifacts = true`, **OFF by default** for strict macOS parity unless opted in): skips `node_modules/`, Rust `target/`, Python `.venv/`/`__pycache__/`, CMake `build/` when a sibling manifest (`package.json`, `Cargo.toml`, `pyproject.toml`, `CMakeLists.txt`) exists.

---

### Pillar 2: Deduplicated, Content-Addressed, E2E-Encrypted Backup Engine (`backupd`)

#### 2.1 Upstream-First Engine Evaluation (Critical Toolchain & Metadata Analysis)

We evaluated 4 mature permissive upstream backup engines against EdenOS's constraints: (a) dual-arch cross-compilation (`arm64` + `amd64` with `-mno-avx -mno-avx2` on `amd64` TCG), (b) zero Go/Rust/Python base-OS runtime bloat, (c) native `FSEvents` cursor integration, and (d) bit-exact Darwin metadata (xattrs, resource forks, `FinderInfo`, POSIX ACLs, `chflags`, sparse holes, hardlinks).

| Candidate | License | Language / Runtime | Dual-Arch Cross-Compile & Size | Darwin Metadata & `FSEvents` Fit | Verdict |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **`restic/restic`** | `BSD-2-Clause` | Go (static binary ~25–30 MiB) | Requires Go toolchain targeting `darwin/arm64` + `darwin/amd64` (`GOAMD64=v1` for no AVX). Adds ~30 MiB Go runtime per arch; cgo/syscall layer assumes real XNU libSystem. | Preserves basic xattrs on Darwin, but **drops POSIX ACLs, BSD `chflags`, resource forks, and sparse holes**; no `FSEvents` cursor integration (always does full-tree `lstat` walk). | **Adopt repo v2 format spec** for interoperability; do **not** embed Go runtime in base OS. |
| **`kopia/kopia`** | `Apache-2.0` | Go (~35–45 MiB binary) | Same Go cross-compile & `GOAMD64=v1` cost; heavier runtime & memory footprint. | Drops Darwin ACLs/`chflags`/sparse holes; no `FSEvents` integration. | **Reject** for base OS (too heavy, metadata gaps). |
| **`rustic-rs/rustic`** | `Apache-2.0` / `MIT` | Rust (~18–25 MiB binary) | Requires full Rust cross-sysroot for `aarch64-apple-darwin` + `x86_64-apple-darwin` (`-C target-feature=-avx,-avx2`). | Restic-v2 compatible, but still lacks full Darwin `copyfile(3)` ACL/`chflags`/rsrc-fork fidelity and `FSEvents` integration. | **Reject** for base OS (Rust cross-sysroot overhead + metadata gaps). |
| **`borgbackup/borg`** | `BSD-3-Clause` | Python 3 + Cython + C | Pulls entire Python 3 runtime + `msgpack`/`xxhash` wheels into base OS (~80+ MiB). | Strong chunking, but Python runtime in a root system daemon (`backupd`) is unacceptable for Recovery Mode & base OS. | **Reject** (Python runtime weight). |
| **Native C11 `libedenbackup.dylib` (FastCDC + in-tree `libzstd` + `OpenSSL 3.5` + `SQLite3` + `copyfile(3)`)** | `MIT` / `BSD-3-Clause` / `Apache-2.0` / `Public Domain` / `APSL-2.0` | **Pure C11** (~250 KiB binary!) | **Zero new toolchains, zero new vendor libraries.** Reuses already-staged `libzstd` (`-DZSTD_DISABLE_ASM`), `libcrypto.3.dylib`, `libsqlite3`, `copyfile(3)`. Native `-mno-avx -mno-avx2` on `amd64`. | **100% Darwin metadata fidelity** (xattrs, resource forks, ACLs, `chflags`, hardlinks, sparse extents) + **native `FSEvents` C API** + **native `DiskArbitration` C API**. | **RECOMMENDED.** Also supports optional `restic` repo v2 compatibility profile for open-format restore on macOS/Linux. |
| `rsnapshot`, `duplicity`, `rdiff-backup`, `timeshift`, `btrbk`, `casync` | `GPL-2.0` / `GPL-3.0` / `LGPL-2.1` | Perl / Python / Vala / C | — | — | **EXPLICITLY REJECTED** (Zero GPL/AGPL/LGPL policy). |

#### 2.2 Content-Addressed Repository Format (`eden-backup-v1` + `restic-v2` Profile)

Every backup destination hosts a self-describing, owner-controlled repository directory (e.g., `/Volumes/BackupDrive/EdenBackup.edenrepo/` or `s3://bucket/prefix/`):

```
EdenBackup.edenrepo/
├── config                  # Encrypted JSON: format_version, repo_id (UUID), chunker_params, cipher, kdf
├── keys/<key-id>.json      # Argon2id-wrapped master key(s) (passphrase + optional 24-char recovery key)
├── data/<2-hex>/<sha256>   # Content-addressed packfiles (4–16 MiB), each blob zstd-compressed + AEAD-encrypted
├── index/<sha256>          # Encrypted pack-to-blob offset/size index (mirrors into local SQLite3 cache)
├── snapshots/<sha256>      # Encrypted snapshot manifest (timestamp, host, vol_uuid, fsevents_id, root_tree_id, stats)
└── locks/<lock-id>         # Advisory cooperative lockfile (hostname, pid, timestamp, exclusive flag)
```

- **Chunking (FastCDC):** Gear-hash FastCDC (256-entry 64-bit random table, min 512 KiB, avg 1 MiB, max 8 MiB, normalized chunking mask). Pure integer shifts/adds — deterministic across `arm64` and `amd64` with zero SIMD instructions.
- **Compression:** Per-chunk `ZSTD_compressCCtx` (level 3 default; skipped automatically if compressed size ≥ 95% of raw size to avoid wasting CPU on already-compressed media/DMGs).
- **End-to-End Encryption (AEAD + Key Derivation):**
  - Master key: 256-bit random `master_enc_key` + 256-bit `master_mac_key` (used for HMAC-SHA256 chunk IDs so identical plaintext across different repositories does not leak chunk hashes).
  - Key wrapping: User passphrase (or optional Keychain-stored random key) → **RFC 9106 Argon2id** via OpenSSL 3.5 `EVP_KDF_fetch(NULL, "ARGON2ID", NULL)` (`m=64 MiB`, `t=3`, `p=4`, 16-byte random salt) → AES-256-GCM wrap of master key. Wrong passphrase fails AEAD tag verification immediately (zero partial decryption).
  - Data blobs: **AES-256-GCM** (96-bit random nonce per blob, 128-bit auth tag, AAD = `repo_id || pack_type || blob_id`). Optional **XChaCha20-Poly1305** cipher suite selectable in `config`.
- **Darwin Metadata Tree Nodes (Canonical JSON/CBOR per directory):**
  Each directory tree object stores sorted child entries containing: `name`, `type` (`file|dir|symlink|fifo|dev`), `mode`, `uid`, `gid`, `size`, `mtime_ns`, `birthtime_ns`, `chflags` (`st_flags`), `inode` + `nlink` (for exact hardlink reconstruction), `acl_text` (via `acl_to_text(3)`), `xattrs` (map of `name -> chunk_id` or inline base64 for ≤ 4 KiB, including `com.apple.ResourceFork` and `com.apple.FinderInfo`), `sparse_extents` (`[(offset, length, chunk_ids[])]` discovered via `SEEK_DATA`/`SEEK_HOLE`), and `content_chunks` (ordered list of chunk IDs).
- **Local SQLite3 Index Cache (`/var/db/backupd/<dest-uuid>.sqlite`, WAL mode):**
  Caches `(chunk_id -> pack_id, offset, length)` and `(inode, mtime_ns, ctime_ns, size, flags -> file_tree_entry_hash)` so unchanged files skip re-reading and re-chunking completely.

#### 2.3 `FSEvents`-Accelerated Incremental Backups

Instead of walking hundreds of thousands of inodes on every hourly run, `backupd` directly consumes EdenOS's landed **`fseventsd` (`P8-FS-3`)**:

1. **Cursor Persistence:** Each completed snapshot stores `(volume_uuid, last_fsevent_id)` in both the encrypted snapshot manifest and `/var/db/backupd/<dest-uuid>.sqlite`.
2. **Incremental Query:** On the next backup cycle, `backupd` connects to `/var/run/fseventsd.sock` (`CoreServices/fseventsd/fseventsd_proto.h:12-30`), verifies `FSED_REQ_GET_DEV_UUID` matches the saved `volume_uuid`, and calls `FSEventStreamCreate` starting at `sinceWhen = last_fsevent_id` (plus `FSED_REQ_GET_CURRENT_ID` as the high-water mark).
3. **Directory-Scoped Rescan:** `fseventsd` replays only modified directory paths from `/var/db/fseventsd/<vol-uuid>.sqlite` until `kFSEventStreamEventFlagHistoryDone` (`Frameworks/FSEvents/FSEvents.h:97`). `backupd` rescans **only** those dirty directories (and their parent directory hashes up to `/`), reusing cached tree hashes for all untouched subtrees. Sub-second incremental backup for typical hourly deltas!
4. **Safe Fallback Triggers:** `backupd` automatically falls back to a full-tree `lstat()` crawl (still reusing chunk hashes for unchanged `(inode, mtime, ctime, size, chflags)`) whenever:
   - `volume_uuid` changed (reformatted/cloned volume),
   - `fseventsd` emits `kFSEventStreamEventFlagMustScanSubDirs`, `KernelDropped`, `UserDropped`, or `EventIdsWrapped` (`FSEvents.h:91-96`),
   - No prior snapshot exists for this destination, or
   - `--full` / weekly integrity verification is requested.

---

### Pillar 3: `tmutil(8)` CLI Parity, `backupd` Scheduling & Destination Support

#### 3.1 `tmutil(8)` Subcommand & Exit-Code Matrix (`/usr/bin/tmutil`)

All subcommands communicate with `backupd` over `/var/run/backupd.sock` (UNIX domain socket with `SO_PEERCRED`/`getpeereid` authorization; read-only queries allowed for any user, mutating system config requires root or `admin` group — zero TCC modals under FREEDOM Policy). Standard exit codes: `0` success, `1` operational error, `2` usage/argument error, `13` permission denied.

| Subcommand | Flags & Arguments | Exact Behavior |
| :--- | :--- | :--- |
| **`startbackup`** | `[--auto] [--block] [--rotation] [--destination <id>]` | Triggers backup cycle; `--block` streams progress until completion; `--auto` respects AC/battery and schedule gates. |
| **`stopbackup`** | — | Cleanly cancels active backup, flushes partial packfile checkpoint (resumable), releases repo lock. |
| **`status`** | `[-X]` | Prints current state (`Running`, `BackupPhase` = `Starting|FindingChanges|Copying|ThinningPostBackup|Finishing`, `Percent`, `FractionOfProgressBar`, `bytes`, `totalBytes`, `files`, `totalFiles`, `DestinationID`). `-X` outputs XML plist matching macOS `tmutil status -X`. |
| **`enable` / `disable`** | — | Toggles `AutoBackup` in `/Library/Preferences/com.apple.TimeMachine.plist` and notifies `backupd`. |
| **`setdestination`** | `[-a] [-p] <mount_point \| smb://... \| webdav://... \| s3://...>` | Configures backup destination (`-a` appends to multi-destination rotation; `-p` prompts for password/passphrase via tty and stores securely in System Keychain). |
| **`removedestination`** | `<destination_id>` | Removes destination UUID from `Destinations` array and cleans local index cache (never deletes remote backup data). |
| **`destinationinfo`** | `[-X]` | Lists all configured destinations with `Name`, `Kind` (`Local|Network|S3`), `URL`/`MountPoint`, `ID` (UUID), `LastDestination`. `-X` outputs XML plist. |
| **`listbackups`** | `[-m] [-t] [-d <mount_point>]` | Lists completed snapshots (`YYYY-MM-DD-HHMMSS`); `-t` prints timestamps only; `-m` mounts virtual view under `/Volumes/.edenbackup/<id>` (via FUSE or on-demand extraction). |
| **`latestbackup`** | `[-t] [-d <mount_point>]` | Prints path/timestamp of the most recent completed snapshot. |
| **`compare`** | `[-a] [-s] [-m] [-u] [<b1> <b2>]` | Diffs two snapshots (or latest snapshot vs. live filesystem) using tree hashes: reports added (`+`), removed (`-`), modified (`!`) paths and byte deltas. |
| **`restore`** | `[-v] <src> [<src2> ...] <dst>` | Restores files/directories from snapshot to `<dst>` preserving full Darwin metadata via `copyfile(3)` (xattrs, ACLs, `chflags`, hardlinks, sparse holes). |
| **`delete`** | `[-d <mount_point> -t <timestamp>] \| <snapshot_path>` | Deletes specified snapshot manifest and runs mark-and-sweep packfile GC (`prune`) to reclaim unreferenced chunks. |
| **`calculatedrift`** | `<machine_dir>` | Computes added/removed/changed byte statistics across consecutive snapshots in the destination. |
| **`addexclusion`** | `[-p] [-v] <item>` | Adds sticky xattr exclusion (default), fixed-path `SkipPaths` (`-p`), or volume exclusion (`-v`). |
| **`removeexclusion`** | `[-p] [-v] <item>` | Removes matching exclusion. |
| **`isexcluded`** | `[-X] <item>` | Prints `[Excluded] <path>` or `[Included] <path>` (or XML plist with `-X`), matching macOS `tmutil isexcluded` output format. |
| **`localsnapshots`** | `<mount_point>` | Creates an immediate local snapshot (HFS+ local dedup cache today; native COW snapshot when writable APFS lands) and prints `Created local snapshot with date: YYYY-MM-DD-HHMMSS`. |
| **`listlocalsnapshots`** | `<mount_point>` | Lists `com.apple.TimeMachine.YYYY-MM-DD-HHMMSS.local` identifiers. |
| **`thinlocalsnapshots`** | `<mount_point> [purge_amount] [urgency]` | Reclaims up to `purge_amount` bytes (urgency `1..4`) from oldest local snapshots and prints freed snapshot dates. |
| **`deletelocalsnapshots`** | `<date \| mount_point>` | Deletes a specific local snapshot date or all local snapshots on a volume. |

#### 3.2 GFS Retention Policy & Space Management
- **Schedule:** Hourly automatic backups (`3600s` interval, configurable in `com.apple.TimeMachine.plist` `BackupIntervalSeconds`).
- **Grandfather-Father-Son (GFS) Thinning:**
  - Keep **hourly** snapshots for the past **24 hours**.
  - Keep **daily** snapshots (1 per calendar day) for the past **30 days**.
  - Keep **weekly** snapshots (1 per ISO week) for all older backups until destination free space drops below **10% (or 5 GiB floor)**.
  - **Safety Invariant:** Automatic thinning **never** deletes the sole remaining complete snapshot on a destination, and **never** prunes chunks referenced by an active lock or in-progress restore.

#### 3.3 Power, Hot-Plug & Network Destination Awareness
- **Power Policy (`powerd`, `P8-DSK-4`):** `backupd` subscribes to `powerd` power-source notifications (`com.apple.system.powersources.source`). When on battery, automatic backups pause unless `BackupOnBattery = true` is set; manual `tmutil startbackup` always runs.
- **Hot-Plug Auto-Trigger (`diskarbitrationd`, `P8-FS-2`):** `backupd` registers `DARegisterDiskAppearedCallback` and `DARegisterDiskUnmountApprovalCallback` (`Frameworks/DiskArbitration/DADisk.h`). When a volume whose `kDADiskDescriptionVolumeUUIDKey` matches a configured destination appears, `backupd` waits 10 seconds for mount stabilization and triggers an incremental backup if > 60 minutes have elapsed since its last snapshot. Unmount approval cleanly pauses/checkpoints an active backup (returning `DADissenterRef` only if a commit is mid-fsync, releasing within ≤ 3 seconds).
- **Network & Object-Storage Destinations:**
  - **SMB 2/3 (`smb://`):** Auto-mounts via `P8-NETFS-1` `/sbin/mount_smbfs` (`libsmb2` 7.x), supports both direct repository directory and sparsebundle-compat layout.
  - **WebDAV (`webdav://` / `https://`):** Uses `P8-NETFS-2` `/sbin/mount_webdav` or `Libraries/EdenDAV` (`P8-DATA-4`) HTTP PUT/GET/PROPFIND.
  - **S3-Compatible (`s3://bucket/prefix`, `s3+https://endpoint/bucket/prefix`):** Direct chunk/pack upload via `NSURLSession` + AWS SigV4 using in-tree `OpenSSL 3.5` HMAC-SHA256 (reusing the same SigV4 helper planned in `P8-DATA-4`). Works with MinIO, Backblaze B2, Cloudflare R2, Garage, AWS S3 — **zero vendor lock-in**.

---

### Pillar 4: Local Snapshots, Atomic OS Rollback & `asr(8)` / Recovery Mode

#### 4.1 Local Snapshots on Current HFS+ vs. Future Writable COW/APFS
EdenOS currently runs HFS+ on `p2`/`p3` (System A/B) and `p4` (`EdenOS Data`, optionally LUKS2-encrypted via `P8-SEC-4`), with read-only APFS (`mount_apfs` from `P8-FS-2`). Because HFS+ lacks native filesystem-level COW snapshots, `backupd` implements a **two-tier local snapshot abstraction**:

1. **Tier 1 (Available Today on HFS+): Lightweight Local Deduplicated Snapshot Store (`/.eden-local-snapshots/`)**
   - Stored in a root-only (`0700`) local repository at `/System/Volumes/Data/.eden-local-snapshots/` using the exact same `libedenbackup.dylib` FastCDC + `libzstd` engine (unencrypted or FDE-protected since `p4` is already LUKS2-encrypted, avoiding double-encryption overhead).
   - Scoped to user data (`/Users`, `/Applications`, `/etc/eden-local`) + `FSEvents` deltas so creating an hourly local snapshot takes < 2 seconds and only stores changed chunks.
   - Auto-thinned aggressively: capped at **24 hours** or **10% of free disk space** (whichever is smaller), and immediately purges oldest snapshots when `statvfs()` reports < 15% free space or when `tmutil thinlocalsnapshots` is invoked.
   - Exposed via `tmutil listlocalsnapshots /` as `com.apple.TimeMachine.YYYY-MM-DD-HHMMSS.local` and browsable in Atlas History even when the external backup drive is disconnected.
2. **Tier 2 (Drop-In Upgrade When Writable APFS/COW Lands):**
   - `backupd` checks `statfs().f_fstypename` / `getattrlist(ATTR_VOL_CAPABILITIES, VOL_CAP_INT_SNAPSHOT)`. When a writable COW/APFS volume is present, `tmutil localsnapshots` transparently delegates to kernel `fs_snapshot_create()` / `fs_snapshot_list()` / `fs_snapshot_delete()` while keeping the exact same `tmutil` CLI and Atlas History API.

#### 4.2 OTA Pre-Update Snapshot & Atomic OS Rollback (`P8-HW-4` / `P8-HW-5` Integration)
EdenOS's A/B partition design (`baremetal-boot-installer-oobe-ota-architecture.md`) provides:
- `p1` (512 MiB FAT32 ESP, `\EFI\EDEN\EdenBoot.plist`), `p2` (System A, 16 GiB HFS+), `p3` (System B, 16 GiB HFS+), `p4` (`EdenOS Data`).
- `edenslotctl` + `TriesRemaining=2` automatic boot-failure fallback.

**Stage 36 Integration Contract with `softwareupdated` (`P8-HW-5`):**
1. Before `softwareupdated` flips the active boot slot from A → B (or applies an in-place data-schema migration), it calls `tmutil localsnapshots /System/Volumes/Data` tagged with `reason=pre-ota` and `os_version=<current>`.
2. If the new System B fails to reach healthy userspace within `TriesRemaining=2` boots, `EdenBoot` automatically rolls back to System A.
3. On rollback boot, `backupd` detects the slot-revert flag in `EdenBoot.plist` and offers (in Recovery Mode or first-login banner) to restore `/System/Volumes/Data` preferences/databases to the `pre-ota` local snapshot so user config schemas never mismatch the rolled-back OS.

#### 4.3 `asr(8)` (Apple Software Restore) & Recovery Environment
- **`/usr/sbin/asr`** (`P8-BKP-3`):
  - **CLI Parity:**
    - `asr restore --source <src> --target <dst> [--erase] [--noprompt] [--noverify] [--buffers <N>] [--buffersize <size>]`
    - `asr imagescan --source <image>` (computes/embeds SHA-256 block checksums in raw/DMG metadata)
    - `asr info --source <image>` (prints partition map, filesystem type, block size, checksum status)
  - **Execution Modes:**
    - *Block-level fast clone (`--erase`):* Unmounts target via `DiskArbitration`, streams raw partition/DMG/UDIF (zlib/zstd-compressed) blocks with double-buffered 4 MiB aligned I/O + SHA-256 verification, and expands HFS+ volume geometry if target > source.
    - *File-level restore (without `--erase`):* Copies source volume tree into target using `copyfile(3)` (`COPYFILE_ALL | COPYFILE_DATA_SPARSE`), preserving xattrs, ACLs, `chflags`, hardlinks, and symlinks.
- **Recovery Mode Boot Flow (`EdenBoot` Recovery Entry / `Cmd+R` or Boot Menu):**
  - Boots a minimal ramdisk/System-Recovery environment with Harmony Recovery Shell offering 4 owner-controlled actions:
    1. **Restore from EdenOS Backup** (mounts local/USB/SMB/WebDAV/S3 repo, unlocks via passphrase/recovery key, restores System + `EdenOS Data` via `libedenbackup`).
    2. **Roll Back OS Slot** (invokes `edenslotctl` to switch System A ↔ B + optionally revert `pre-ota` local snapshot).
    3. **Reinstall EdenOS** (re-flashes active System slot without touching `p4` `EdenOS Data`).
    4. **Disk Utility & Terminal** (`fsck_hfs`, `asr`, `tmutil`, `IOEdenCrypt` LUKS2 unlock).

---

### Pillar 5: Harmony Backup UI & Migration Assistant

#### 5.1 Harmony Branding & UI Integration (Zero Apple Trademarks)
- **Naming:** Never use *"Time Machine"* or Apple's starfield tunnel animation in user-facing UI (only keep `tmutil` CLI, `com.apple.TimeMachine.plist`, and `com.apple.preference.timemachine` URL alias for macOS script/app compatibility).
- **System Settings → General → Backup** (`CoreServices/SystemSettings/`):
  - Registers a `backup` `SSPaneDescriptor` in `SSAppController.m:_buildPaneCatalog` (and routes `x-apple.systempreferences:com.apple.preference.timemachine` in `_normalizePaneID:` to `backup`).
  - **Visual Spec:** Uses Harmony Modern + Classic Light/Dark design tokens, **heavy Gaussian backdrop blur OFF by default** (crisp opaque/subtle-surface cards), and **Phosphor `MIT` icons** (`clock-counter-clockwise`, `hard-drive`, `cloud-arrow-up`, `shield-check`, `folder-minus`).
  - **Controls:** Auto-backup toggle, Backup Now / Stop button with live progress bar + transfer rate, Destination list (Add Local Drive / SMB / WebDAV / S3, Remove, Encryption status badge, free-space meter), Schedule selector (Hourly / Daily / Manual + "Back up on battery" toggle), and Exclusions list (Add/Remove paths + optional "Exclude developer build folders" toggle).
- **Atlas History / Snapshot Browser:**
  - Accessible from Atlas toolbar ("History" button) or context menu ("Browse Previous Versions…") on any folder/file.
  - Clean split-pane Harmony view (zero 3D starfield gimmicks): left timeline rail listing local + external snapshot timestamps, center file/diff viewer showing changed files with size/date badges, and one-click **Restore** or **Restore Copy** action.

#### 5.2 Migration Assistant (`MigrationAssistant.app` & `/usr/sbin/eden-migrate`)
Supports both GUI wizard (invoked during OOBE `P8-HW-4` or post-install from `/Applications/Utilities/MigrationAssistant.app`) and headless CLI (`/usr/sbin/eden-migrate`) for automated testing and server/SSH workflows.

**What It Migrates (Granular Checkboxes):**
1. **User Accounts (`UID >= 501`):** Creates local directory records via `P8-SEC-1` `opendirectoryd` (`/var/db/dslocal/nodes/Default/users/*.plist` + `groups/*.plist`), preserves UID/GID mapping or remaps cleanly on collision, migrates login password hash (PBKDF2-SHA512) or prompts for new password.
2. **Home Directories:** `~/Documents`, `~/Desktop`, `~/Downloads`, `~/Pictures`, `~/Music`, `~/Movies`, `~/Library/Preferences`, `~/Library/Application Support`, `~/Library/Fonts` (excluding caches) with full `copyfile(3)` metadata fidelity.
3. **Keychain & Network Settings:** Imports user Keychain items into `securityd` (`P8-SEC-1`) and Wi-Fi/DNS/proxy preferences.
4. **Applications:** Migrates `/Applications/*.app` bundles (checking Mach-O architecture compatibility for `arm64`/`amd64` and flagging incompatible binaries).

**Three Supported Migration Sources:**
1. **EdenOS Backup Repository:** Local USB/HFS+/exFAT drive, SMB, WebDAV, or S3 repo via `libedenbackup.dylib`.
2. **Existing macOS Time Machine Backup (First-Class Switcher On-Ramp!):**
   - **HFS+ Time Machine (`Backups.backupdb/<Host>/<Date>/Macintosh HD/`):** Reads directly via EdenOS's native HFS+ driver (resolving HFS+ directory hardlinks `/.HFS+ Private Directory Data\r` transparently).
   - **APFS Time Machine (`.backup` snapshots on macOS 11+ drives):** Mounts read-only via EdenOS's **already-landed `BSD/sbin/mount_apfs` (`P8-FS-2`)**, reads snapshot root, and copies selected user homes, plists, and apps directly into EdenOS!
3. **Live Mac or EdenOS Machine over LAN:**
   - Source runs `eden-migrate --serve` (or Migration Assistant in "Send" mode), advertises `_eden-migrate._tcp` via mDNSResponder/Bonjour with TXT metadata (`arch`, `os`, `users_count`), and displays a 6-digit pairing code.
   - Receiver discovers peer, establishes a **TLS 1.3** connection (OpenSSL 3.5) authenticated via **SPAKE2 / PAKE** (or TLS-PSK derived from the 6-digit pairing code via Argon2id + short-auth-string confirmation), and streams deduplicated zstd-compressed tar/metadata archives directly to disk with resume support.

---

## 4. Upstream-First, License, FREEDOM Policy & Dual-Arch Toolchain Audit

### 4.1 Component & License Audit Table

| Component | Source / Upstream | License | In-Tree Today? | Dual-Arch (`arm64` + `amd64` `-mno-avx -mno-avx2`) | Notes |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **FastCDC Chunker** | Gear-hash FastCDC (Xia et al., ~150 LoC C11) | `MIT` | New (`libedenbackup`) | 100% pure C11 integer ops; zero SIMD | Deterministic chunk boundaries across `arm64` & `amd64`. |
| **Compression (`libzstd`)** | `BSD/lib/libzstd` (`sys/contrib/zstd`) | `BSD-3-Clause` | **Yes** (`BSD/lib/libzstd/Makefile:1-54`) | Already built with `-DZSTD_DISABLE_ASM` | Zero duplicate vendoring; TCG-safe. |
| **Crypto (`OpenSSL 3.5.10 LTS`)** | `tools/build-net-crypto-upstream.sh` (`/usr/lib/libcrypto.3.dylib`) | `Apache-2.0` | **Yes** | Shared dylib for both `arm64` & `amd64` | Provides AES-256-GCM, XChaCha20-Poly1305, SHA-256, HKDF, Argon2id, TLS 1.3. |
| **Index DB (`SQLite 3.46.0`)** | `BSD/lib/libsqlite3` (`contrib/sqlite3`) | `Public Domain` | **Yes** (`Makefile:1-38`) | Native C for both arches | WAL mode, `SQLITE_THREADSAFE=1`. |
| **Metadata Codec (`copyfile(3)`)** | `Libraries/Libsystem/copyfile` | `APSL-2.0` | **Yes** (`copyfile.c`, `xattr_flags.c`) | Native C for both arches | Full xattr, rsrc fork, ACL, `chflags`, sparse file support. |
| **`FSEvents` & `DiskArbitration`** | `CoreServices/{fseventsd,diskarbitrationd}` | `MIT` / `APSL-2.0` | **Yes** (`P8-FS-2/3`) | Landed on both arches | Zero polling; sub-second incremental deltas. |
| **Icons (Harmony UI)** | Phosphor Icons | `MIT` | **Yes** (Harmony asset set) | Vector/PNG `1x`/`2x` | Zero Apple SF Symbols / Time Machine trademarks. |
| **Explicitly Rejected Tools** | `rsnapshot`, `duplicity`, `rdiff-backup`, `casync`, `timeshift`, `btrbk` | `GPL` / `LGPL` | Never | — | Rejected under Zero-GPL/LGPL core OS policy. |
| **Explicitly Rejected Runtimes** | `restic` (Go), `kopia` (Go), `rustic` (Rust), `borg` (Python) | Permissive | Not in base OS | Adds 25–80 MiB runtime + drops Darwin ACL/`chflags`/rsrc | Adopt `restic` repo v2 spec as optional compat profile in C11 instead. |

### 4.2 FREEDOM Policy Guarantees
1. **Owner-Controlled & Open Format:** Every backup repository uses a documented JSON + packfile schema (with optional `restic` v2 compat). No proprietary opaque blobs, no cloud vendor lock-in, no iCloud account required.
2. **User-Owned Keys:** Encryption passphrases and 24-character Base32 recovery keys belong strictly to the owner (optionally stored in local `securityd` Keychain for unattended hourly runs, exportable anytime).
3. **Zero TCC Full-Disk-Access Modal Blocks:** `backupd` runs as a root LaunchDaemon with normal UNIX permissions; owners and CLI scripts (`tmutil`, `asr`, `eden-migrate`) never face artificial TCC/SIP denial dialogs when backing up or restoring their own machine.

---

## 5. Proposed Staged Implementation Plan (Stage 36: `P8-BKP-1`..`P8-BKP-4`)

Strictly file-disjoint work packages designed for parallel/staged fleet execution after Stage 35 (`P8-3D-1..4`), with mandatory dual-arch (`arm64` HVF + `amd64` TCG `-mno-avx -mno-avx2`) verification gates.

### `P8-BKP-1`: Backup Exclusion APIs (`CSBackup`, `CFURL`, `NSURL`, `StdExclusions.plist`)
- **Owned Files:**
  - `Frameworks/CoreFoundation/F15Shim.c` (real `kCFURLIsExcludedFromBackupKey` get/set + ancestor inheritance + `SkipPaths` read)
  - `Frameworks/Foundation/Headers/Foundation/NSURL.h`, `Frameworks/Foundation/NSURL/NSURL.m` (`getResourceValue:forKey:error:`, `setResourceValue:forKey:error:`, `resourceValuesForKeys:error:` bridging)
  - `Frameworks/CoreServices/CSBackup.h`, `Frameworks/CoreServices/CSBackup.c`, `Frameworks/CoreServices/CoreServices.h`, `Frameworks/CoreServices/CoreServices.reexports`
  - `CoreServices/backupd/StdExclusions.plist`
  - `tests/bkp/test_csbackup_exclusions.m`
- **Dependencies:** None (uses existing `setxattr`/`getxattr` + `CoreFoundation` binary plist APIs).
- **Dual-Arch Parity Gate (`arm64` + `amd64`):**
  - Host-vs-guest parity test comparing macOS host `NSURLIsExcludedFromBackupKey` + `CSBackupSetItemExcluded` xattr byte-for-byte (`61`-byte `bplist00` `"com.apple.backupd"`) against EdenOS guest.
  - Verify sticky xattr survives `rename(2)`, parent-directory inheritance propagates to child files, `excludeByPath=true` writes `SkipPaths` without touching xattr, and `removexattr` clears exclusion cleanly.

### `P8-BKP-2`: Core Engine (`libedenbackup.dylib`), `backupd`, `tmutil(8)` & Local Snapshots
- **Owned Files:**
  - `Libraries/libedenbackup/` (`fastcdc.c`, `crypto.c`, `repo.c`, `pack.c`, `meta_darwin.c`, `fsevents_cursor.c`, `s3_backend.c`, `Makefile`)
  - `CoreServices/backupd/` (`main.c`, `scheduler.c`, `gfs.c`, `local_snapshots.c`, `da_monitor.c`, `power_monitor.c`, `ipc_proto.h`, `com.apple.backupd.plist`, `Makefile`)
  - `BSD/usr.bin/tmutil/` (`tmutil.c`, `Makefile`)
  - `tests/bkp/test_backupd_tmutil.sh`
- **Dependencies:** `P8-BKP-1` (exclusion resolver), landed `P8-FS-2` (`diskarbitrationd`), landed `P8-FS-3` (`fseventsd`), `P8-DSK-4` (`powerd`), `P8-NETFS-1/2` (optional for SMB/WebDAV targets).
- **Dual-Arch Parity Gate (`arm64` + `amd64`):**
  - Create test tree containing regular files, 4 MiB sparse file (with `F_PUNCHHOLE`), hardlink pair, symlink, custom xattrs, resource fork, POSIX ACL, BSD `UF_IMMUTABLE`/`UF_HIDDEN` `chflags`, and an excluded cache file (`NSURLIsExcludedFromBackupKey=YES`).
  - Run `tmutil setdestination` + `tmutil startbackup --block`, modify 2 files, run incremental backup (assert `fseventsd` cursor advances and skipped unmodified files are not re-chunked), restore to clean directory, and assert **bit-exact** SHA-256 + xattr + resource fork + ACL + `chflags` + hardlink + sparse-block count parity + excluded file omitted.
  - **Crypto Gate:** Attempt restore with wrong passphrase → must fail AEAD tag check with non-zero exit code and zero plaintext written.
  - **Local Snapshots Gate:** Run `tmutil localsnapshots /`, `tmutil listlocalsnapshots /`, modify file, restore from local snapshot, run `tmutil thinlocalsnapshots / 10485760 4` and `tmutil deletelocalsnapshots`.
  - **GFS Gate:** Synthetic timestamp test verifying 24h hourly / 30d daily / weekly thinning and sole-snapshot preservation invariant.

### `P8-BKP-3`: `asr(8)`, Pre-OTA Snapshot Hook & Recovery Mode Integration
- **Owned Files:**
  - `BSD/usr.sbin/asr/` (`asr.c`, `block_clone.c`, `file_clone.c`, `dmg_reader.c`, `Makefile`)
  - `CoreServices/RecoveryShell/` (Recovery UI/CLI menu integrating Restore from Backup, Roll Back OS Slot, Reinstall, Disk Utility)
  - `CoreServices/backupd/ota_hook.c` (clean hook invoked by `P8-HW-5` `softwareupdated` before slot flip)
  - `tests/bkp/test_asr_recovery.sh`
- **Dependencies:** `P8-BKP-2` (`libedenbackup`), `P8-HW-4/5` (`EdenBoot` / `edenslotctl` / `softwareupdated`).
- **Dual-Arch Parity Gate (`arm64` + `amd64`):**
  - `asr imagescan` + `asr restore --source src.img --target /dev/rdiskX --erase --noprompt` verified by raw SHA-256 + `fsck_hfs` clean pass on both `arm64` HVF and `amd64` TCG.
  - File-level `asr restore` (without `--erase`) verified for xattr/ACL/`chflags` fidelity.
  - Simulated OTA slot-flip failure (`TriesRemaining=0` revert) verifying `pre-ota` local snapshot detection and clean rollback.

### `P8-BKP-4`: Harmony Backup UI (`SystemSettings` + Atlas History) & Migration Assistant (`MigrationAssistant.app` / `eden-migrate`)
- **Owned Files:**
  - `CoreServices/SystemSettings/Panes/SSBackupPane.{h,m}` + surgical registration in `CoreServices/SystemSettings/SSAppController.m` (`_buildPaneCatalog`, `_normalizePaneID:`)
  - `CoreServices/Atlas/AtlasHistoryController.{h,m}` (Snapshot Browser / Previous Versions UI)
  - `Applications/Utilities/MigrationAssistant.app/` (GUI wizard) & `BSD/usr.sbin/eden-migrate/` (CLI + macOS Time Machine HFS+/APFS R/O importer + Bonjour `_eden-migrate._tcp` + TLS 1.3 LAN transfer)
  - `tests/bkp/test_migration_e2e.sh`
- **Dependencies:** `P8-BKP-2` (`backupd` IPC), `P8-SEC-1` (`opendirectoryd` user creation), landed `P8-FS-2` (`mount_apfs` for macOS APFS Time Machine import).
- **Dual-Arch & Visual Parity Gate (`arm64` + `amd64`):**
  - End-to-end `eden-migrate` tests from (1) EdenOS backup repo, (2) synthetic macOS Time Machine HFS+ `Backups.backupdb` tree + read-only APFS test image, and (3) loopback LAN `_eden-migrate._tcp` + TLS 1.3 pairing-code transfer — verifying created `UID >= 501` account, home files, and preferences.
  - **Visual Gate:** `>= 2`-pass `2x` Retina QMP screenshot critique in **both Light and Dark themes** (Modern + Classic tokens) for `SystemSettings -> General -> Backup`, Atlas History Browser, and `MigrationAssistant.app` — verifying zero Apple trademarks, crisp Phosphor `MIT` icons, heavy Gaussian backdrop blur OFF by default, and zero clipping/overlap.

---

## 6. Open Questions & Risks for Director Review

1. **Restic v2 Interoperability Priority (`P8-BKP-2` vs. Follow-Up):** Implementing our native `eden-backup-v1` (FastCDC + AES-256-GCM + full Darwin metadata) in C11 is ~2,500 LoC. Adding a **restic repo v2** write/read compatibility mode (Rabin CDC + AES-256-CTR + Poly1305) adds ~900 LoC. *Recommendation:* Ship `eden-backup-v1` as default in `P8-BKP-2` (for full Darwin ACL/`chflags`/sparse fidelity) and expose `--format restic-v2` as an optional backend profile if cross-OS `restic` CLI inspection is desired in `P8-BKP-2` or a follow-up.
2. **HFS+ Directory Hardlinks on Legacy macOS Time Machine Drives:** macOS HFS+ Time Machine (`Backups.backupdb`) relies heavily on HFS+ directory hardlinks (`/.HFS+ Private Directory Data\r`). We should verify during `P8-BKP-4` whether EdenOS's `mount_hfs` kernel driver resolves HFS+ directory hardlinks transparently or if `eden-migrate` needs a lightweight userspace fallback reader for `Backups.backupdb` symlinks/inodes.
3. **Sparsebundle (`*.sparsebundle`) over SMB:** Real macOS Time Machine writes an HFS+/APFS disk image (`*.sparsebundle`, 8 MiB band files) onto SMB shares because SMB cannot always preserve all POSIX/HFS+ semantics natively. Because `libedenbackup.dylib` stores content-addressed encrypted packfiles (`data/<2-hex>/<sha256>`), it works natively on **any** SMB/WebDAV/S3 share without needing a fragile loopback disk image! Confirm whether we only need read-only `.sparsebundle` support inside `eden-migrate` (for importing legacy macOS network Time Machine backups) rather than writing `.sparsebundle` for new EdenOS backups. *(Recommendation: Yes — native packfiles for new backups, read-only `.sparsebundle` import in `eden-migrate`.)*
4. **FUSE Virtual Mount for `tmutil listbackups -m`:** Mounting snapshots as read-only directories under `/Volumes/.edenbackup/<timestamp>` requires `EdenFUSE` (`P8-FS-4`). If `P8-FS-4` is not yet landed when `P8-BKP-2` executes, `tmutil restore` and `tmutil compare` work directly against the repository without FUSE, and `listbackups -m` can gate on `EdenFUSE` availability cleanly.
5. **AMD64 TCG Encryption Throughput:** Without AES-NI/AVX on `amd64` TCG, OpenSSL 3.5 software AES-256-GCM runs at ~40–80 MB/s (and XChaCha20-Poly1305 often runs faster in pure software). Keeping Argon2id parameters tunable for QEMU smoke tests (while defaulting to OWASP `m=64 MiB, t=3, p=4` on bare metal/HVF) prevents TCG test timeouts without weakening production security.
