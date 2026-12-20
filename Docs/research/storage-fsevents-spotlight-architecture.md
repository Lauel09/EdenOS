<!-- SPDX-License-Identifier: MPL-2.0 -->
# EdenOS Storage, Filesystems, `DiskArbitration`, `FSEvents` & Spotlight Architecture Specification (`arm64` + `amd64`)

**Track:** Research Track #8 (Slot #6 — Read-Only Architecture Specification)  
**Scope:** Kernel VFS & Filesystems (`HFS+`, `msdosfs`, `IOVirtIOFS`, `/dev/fuse`, `exFAT`, `APFS`), `DiskArbitration` (`diskarbitrationd`, `diskutil`, `DiskImageMounter`), Real-Time `FSEvents` (`/dev/fsevents`, `fseventsd`, `FSEvents.framework`), and Spotlight (`mds`, `mdworker`, `Metadata.framework`, `NSMetadataQuery`, `CoreSpotlight`, `LaunchServices`, `Filer.app`)  
**Target Architectures:** Dual-arch parity — `arm64` (QEMU HVF + bare metal) and `amd64` (QEMU TCG/KVM + bare metal) via isolated `../build/sysroot-{arm64,amd64}`  
**Policy Compliance:** Upstream-First, Strictly Permissive Licenses (0 GPL/AGPL), Zero Duplicate Vendoring, EdenOS FREEDOM Policy (no SIP/rootless sealed system volume, no quarantine execution blocks, no TCC Full Disk Access / Removable Volumes modal nags)

---

## Executive Summary

A line-by-line audit of EdenOS's storage, filesystem, event-watching, and metadata search stack reveals strong Apple OSS kernel foundations — full APSL-2.0 `HFS+` (including `getattrlistbulk`, `exchangedata`, `F_FULLFSYNC`, and an Eden-added deep-copy `clonefile`), `IOStorageFamily` (`IOGUIDPartitionScheme`, `IOFDiskPartitionScheme`, `IOMediaBSDClient`), `IONVMEFamily`/`IOVirtIOBlock` flush barriers, XNU's `vfs_fsevents.c` with `CONFIG_FSE` configured for both architectures, and a working clean-room `DiskArbitration` framework + `diskarbitrationd`. However, **six systemic architectural gaps** currently prevent real macOS desktop applications, developer toolchains (`git`, `chokidar`, `watchman`, IDEs), removable USB/SD media, macOS `.dmg`/APFS volumes, and instant Spotlight search from functioning at macOS parity:

1. **`IOVirtIOFS` Is Unbuilt & Incomplete:** `Kernel/Extensions/IOVirtIOFS` is omitted from `Kernel/Extensions/Makefile:7-19` on both `arm64` and `amd64`, lacks xattrs, symlinks, hardlinks, `F_FULLFSYNC`, `mmap`/UBC page cache, `kqfilt_add`, and `getattrlistbulk`, disables VFS name caching (`VNFS_NOCACHE | VNFS_CANTCACHE` at `virtiofs_vfs.c:167`), and scans inodes linearly (`O(N)`).
2. **No `exFAT`, `APFS`, or `/dev/fuse` Layer:** EdenOS has zero `exFAT` (modern USB/SD drives >4 GiB), zero `APFS` (interoperability with real macOS volumes and APFS `.dmg` images), and zero `/dev/fuse` VFS kext to host user-space filesystems safely outside XNU.
3. **Polling `DiskArbitration` & Disconnected `Filer.app`:** `CoreServices/diskarbitrationd/main.c:331-346` runs a 500 ms `poll()` busy-loop instead of event-driven IOKit `IOMedia` matching, checks in `DA_MACH_SERVICE` (`main.c:301`) without servicing Mach messages, probes only HFS+/FAT12/16/32 (`DADiskProbe.c:224-287`), and `CoreServices/Filer` neither subscribes to `DiskArbitration` nor watches directories for live changes.
4. **FD-Exhausting `FSEvents` & Missing `fseventsd`:** No `fseventsd` daemon exists. `Frameworks/FSEvents/FSEvents.c:368-454` opens an `EVFILT_VNODE` file descriptor for **every directory and regular file** recursively (exhausting `RLIMIT_NOFILE` on medium codebases), contains a typo `O_EVTONOTE` for `O_EVTONLY` (`FSEvents.c:29`) that falls back to `O_RDONLY` and **blocks volume unmount/eject**, and provides zero history replay or per-volume persistent event IDs.
5. **Completely Missing Spotlight & Empty `NSMetadataQuery`:** `Frameworks/Foundation/NSMetadata/*.m` are 1,073-byte license-header-only empty files; `Metadata.framework` and `SearchKit.framework` are empty `B2-substub.c` placeholders (`Frameworks/CoreServices/Makefile:114-129`); `CoreSpotlight`, `mds`, `mdworker`, `mdfind`, and `mdls` do not exist; and in-tree `SQLite3 3.46.0` (`BSD/lib/libsqlite3/Makefile`) is compiled **without `-DSQLITE_ENABLE_FTS5`**.
6. **Split-Brain `LaunchServices` & Current-Directory-Only `Filer` Search:** `Frameworks/CoreServices/Makefile:73` comments out `#SUBDIR = LaunchServices` (staging an empty stub instead while `CoreServices/lsd/` runs a separate flat in-memory database), and `CoreServices/Filer/FLFileModel.m:336-337` filters only the current directory's already-loaded array in memory.

This specification defines a cohesive, strictly permissive (0 GPL/AGPL, 0 duplicate vendoring), dual-arch (`arm64` + `amd64`) architecture decomposed into **four strictly disjoint Work Packages (`P8-FS-1..4`)** with automated host-vs-guest verification gates.

---

## 1. Concrete EdenOS Codebase Audit

### 1.1 Kernel VFS & Filesystems (`Kernel/xnu/bsd/vfs/`, `Kernel/Extensions/`, `Libraries/Libsystem/copyfile/`)

- **Built Kext Inventory (`Kernel/Extensions/Makefile:7-19`, `48-75`):**
  - `arm64` builds 20 kexts (`IOPCIFamily`, `IOStorageFamily`, `IONVMEFamily`, `IOVirtIOFamily`, `IOVirtIOBlock`, `msdosfs`, `hfs`, `AppleFileSystemDriver`, `EdenAHCIPort`, `IOGraphics`, `corecrypto`, `pthread`, `IOHIDFamily`, `EdenVirtIOHID`, `EdenXHCIPort`, `IOUSBFamily`, `IONetworkingFamily`, `EdenVirtIONet`, `EdenVirtIOConsole`, `IOSurface`) plus `hfs_encodings`. `amd64` adds `AppleAPIC`, `IOACPIFamily`, `AppleI386PCI`, `IOATAFamily`, `AppleIntelPIIXATA`, `ApplePS2Controller`.
  - **Defect:** `IOVirtIOFS` is **completely absent** from `SUBDIR` (`Kernel/Extensions/Makefile:7-19`) and the `kernelcache:` link list (`Makefile:48-75`) on both `arm64` and `amd64`.
- **`IOVirtIOFS` (`Kernel/Extensions/IOVirtIOFS/IOVirtIOFS.cpp` & `virtiofs_vfs.c`):**
  - Supports PCI `virtio-fs` (`0x105A`) and `virtio-9p` (`IOVirtIOFS.cpp:2`).
  - `IOVirtIOFS.cpp:96-114`: Defines only 19 FUSE opcodes (`LOOKUP`, `FORGET`, `GETATTR`, `SETATTR`, `MKDIR`, `UNLINK`, `RMDIR`, `RENAME`, `OPEN`, `READ`, `WRITE`, `STATFS`, `RELEASE`, `FSYNC`, `INIT`, `OPENDIR`, `READDIR`, `RELEASEDIR`, `CREATE`). **Missing:** `GETXATTR`, `SETXATTR`, `LISTXATTR`, `REMOVEXATTR`, `SYMLINK`, `READLINK`, `LINK`, `MKNOD`, `RENAME2`, `FALLOCATE`, `LSEEK` (sparse files), and `COPY_FILE_RANGE`.
  - `virtiofs_vfs.c:1133-1152`: Implements only 18 vnode ops (`default`, `lookup`, `getattr`, `setattr`, `open`, `close`, `read`, `write`, `readdir`, `create`, `remove`, `mkdir`, `rmdir`, `rename`, `fsync`, `inactive`, `reclaim`, `pathconf`). **Missing:** `getxattr`/`setxattr`/`removexattr`/`listxattr`, `symlink`/`readlink`/`link`/`mknod` (despite falsely advertising `VOL_CAP_FMT_SYMBOLICLINKS | VOL_CAP_FMT_HARDLINKS` at `virtiofs_vfs.c:366-367`), `ioctl` (no `F_FULLFSYNC`), `getattrlistbulk`, `clonefile`, `exchange`, `pagein`/`pageout`/`mmap`/`blockmap` (no UBC page cache / `mmap`), and `kqfilt_add` (so `kqueue` `EVFILT_VNODE` fails on VirtIO-FS).
  - `virtiofs_vfs.c:167`: Sets `VNFS_NOCACHE | VNFS_CANTCACHE`, disabling XNU's VFS name cache on every lookup.
  - `virtiofs_vfs.c:106-115`: Resolves inode numbers via an `O(N)` linear linked-list walk over `vmp->m_nodes` under a global `m_lock`.
  - `virtiofs_vfs.c:1120`: Hardcodes `_PC_CASE_SENSITIVE = 1` regardless of the underlying host volume (breaking case-insensitive macOS host APFS mounts).
  - Zero `add_fsevent` calls in `IOVirtIOFS` (relies exclusively on XNU syscall-level `add_fsevent` hooks; host-side mutations are invisible until re-stat).
- **`HFS+` (`Kernel/Extensions/hfs/`):**
  - Full Apple OSS APSL-2.0 driver with `hfs_vnop_getattrlistbulk` (`hfs_attrlist.c:157`, `hfs_vnops.c:7968,8031`), `hfs_vnop_exchange` (`hfs_vnops.c:2087,7991`), `F_FULLFSYNC` (`hfs_readwrite.c:2383`), full xattr/resource-fork support (`hfs_xattr.c`), and an Eden-added `hfs_vnop_clonefile` (`hfs_vnops.c:7867-7899,8033`) performing a kernel-space deep copy (`hfs_clone_vnode` + `hfs_clone_xattrs`, an appropriate non-CoW fallback for HFS+).
  - Emits `add_fsevent` at 16 sites in `hfs/core/hfs_vnops.c` and 3 sites in `hfs_readwrite.c` alongside XNU's VFS syscall hooks.
- **`msdosfs` (`Kernel/Extensions/msdosfs/msdosfs.kextproj/msdosfs.kmodproj/msdosfs_vnops.c`):**
  - Apple OSS APSL-2.0 FAT12/16/32 driver implementing AppleDouble `._*` xattrs (`msdosfs_vnops.c:2991-2994`), `F_FULLFSYNC` (`2939-2961`), symlinks (`2983-3015`), and UBC `pagein`/`pageout`/`blockmap`. **Missing:** `vnop_getattrlistbulk` (falls back to XNU's generic `vfs_attrlist.c:4196`), `vnop_clonefile`, `vnop_exchange`, and `add_fsevent`. Strictly limited to FAT32's 4 GiB max file size.
- **XNU VFS Syscalls & `copyfile(3)` (`Kernel/xnu/bsd/vfs/`, `Libraries/Libsystem/copyfile/copyfile.c`):**
  - `Kernel/xnu/bsd/vfs/vfs_syscalls.c` provides `clonefileat` (`line 7949`), `fclonefileat` (`line 7984`), `exchangedata` (`line 9823`), and 36 `#if CONFIG_FSE` event-emission blocks. `vfs_attrlist.c:3995` implements `getattrlistbulk` with a generic VFS fallback at `line 4196`.
  - `Libraries/Libsystem/copyfile/copyfile.c:48,632,668` already includes `<sys/clonefile.h>` and supports `COPYFILE_CLONE`.
- **Storage Block Drivers (`Kernel/Extensions/{IOStorageFamily,IONVMEFamily,EdenAHCIPort,IOVirtIOBlock}/`):**
  - `IOStorageFamily` contains full Apple OSS `IOGUIDPartitionScheme.cpp`, `IOFDiskPartitionScheme.cpp`, `IOApplePartitionScheme.cpp`, `IOMedia.cpp`, and `IOMediaBSDClient.cpp`.
  - `IONVMEFamily/IONVMEController.cpp:1391` and `IOVirtIOBlock/IOVirtIOBlock.cpp:910` implement `F_FULLFSYNC` flush barriers.
- **Missing Filesystems:** Repo-wide inspection confirms **zero** `exFAT`, **zero** `APFS`, and **zero** `/dev/fuse` kext or user-space FUSE filesystems exist in EdenOS.

### 1.2 `DiskArbitration` & Hot-Plug Mount Pipeline

- **`diskarbitrationd` (`CoreServices/diskarbitrationd/main.c`):**
  - Real daemon (not a stub) handling `DA_MSG_PING`, `DA_MSG_SUBSCRIBE`, `DA_MSG_LIST_DISKS`, `DA_MSG_GET_DISK_DESC`, `DA_MSG_MOUNT`, `DA_MSG_UNMOUNT`, `DA_MSG_EJECT`, `DA_MSG_CLAIM`, `DA_MSG_UNCLAIM`, and `DA_MSG_IS_CLAIMED` over `AF_UNIX` `DA_SOCK_PATH` (`main.c:306-326`).
  - **Defect 1 (500 ms Polling Loop):** `main.c:331-346` runs a `poll(..., 500)` busy-loop calling `refresh_and_broadcast(true)` (`da_probe_all_disks()`) twice per second instead of event-driven IOKit `IOServiceAddMatchingNotification(kIOMediaClass)` + `IOServiceAddInterestNotification`.
  - **Defect 2 (Unused Mach Service Port):** `main.c:301` calls `bootstrap_check_in` for `DA_MACH_SERVICE`, then never reads or dispatches Mach messages on `mach_srv` (all IPC runs over `AF_UNIX`, breaking macOS binaries that speak Apple's MIG wire protocol directly).
  - **Defect 3 (No Auto-Mount Policy / Approval IPC):** `Frameworks/DiskArbitration/DiskArbitration.c:1169-1213` registers `DARegisterDisk{Mount,Unmount,Eject}ApprovalCallback` locally in the client process (`line 1321`), but `diskarbitrationd/main.c` has no server-side approval arbitration phase (`DADissenter` round-trip across sessions) and no hot-plug auto-mount policy for removable GPT/MBR/exFAT/HFS+/FAT32 partitions.
- **Filesystem Probing (`Frameworks/DiskArbitration/DADiskProbe.c`):**
  - `DADiskProbe.c:224-287` detects only GPT (`"EFI PART"` at offset 512), HFS+/HFSX (`offset 1024`), FAT12/16/32 (`"FAT32"`/`"FAT"`), and MBR. **Missing:** `exFAT` (`"EXFAT   "` at boot sector offset 3) and `APFS` (`"NXSB"` container superblock magic at offset 32, GPT GUID `7C3457EF-0000-11AA-AA11-00306543ECAC`).
  - `DADiskProbe.c:816` defaults `fstype` to `"hfs"` and `da_perform_mount` (`883-981`) invokes kernel `mount(2)` only — no dispatch path to user-space FUSE mount helpers (`/sbin/mount_exfat`, `/sbin/mount_apfs`).
- **`.dmg` Mounting & CLI Tools (`CoreServices/DiskImageMounter/DiskImageMounter.m`, `BSD/usr.sbin/diskutil/diskutil.c`):**
  - `DiskImageMounter.m:339-404,476-560` mounts `/dev/disk*` via `DiskArbitration.framework` (`DADiskMount`/`DADiskUnmount`), but for `.dmg` files (`lines 506-559`) extracts UDIF/GPT partitions via `/usr/bin/dmg` and **copies all files out into a temporary directory** using `hfs_extract_volume()` (`line 547`) instead of attaching a read-only block/FUSE device and mounting live! It cannot open APFS `.dmg` images at all.
  - `BSD/usr.sbin/diskutil/diskutil.c:149-290` uses `DASession`/`DADisk*` for `list`/`mount`/`unmount`/`eject`, but lacks `apfs` and `exfat` filesystem recognition/formatting verbs, and no `Disk Utility.app` exists in `SysApps/`.
- **`Filer.app` Integration (`CoreServices/Filer/FLSidebarView.m`, `FLFileModel.m`):**
  - `FLFileModel.m:260-270` statically enumerates `/Volumes` via `contentsOfDirectoryAtPath:@"/Volumes"` only on manual refresh. `CoreServices/Filer/` has **zero** `DiskArbitration` (`DARegisterDiskAppearedCallback` / `DARegisterDiskDisappearedCallback`) references — hot-plugged USB drives or mounted `.dmg` images never appear live in the sidebar without a manual reload.

### 1.3 Real-Time `FSEvents` (`Kernel/xnu/bsd/vfs/vfs_fsevents.c`, `Frameworks/FSEvents/FSEvents.c`)

- **Kernel `/dev/fsevents` Readiness (`Kernel/xnu/bsd/vfs/vfs_fsevents.c`, `Kernel/xnu/config/MASTER*`):**
  - `vfs_fsevents.c` (68,878 bytes) is complete Apple OSS XNU code implementing `fsevents_init()` (`line 2491`), `/dev/fsevents` char device creation (`devfs_make_node`, `line 2507`), `FSEVENTS_CLONE_32`/`FSEVENTS_CLONE_64` ioctls (`lines 2321-2351`), and `add_fsevent()` (`line 360`).
  - `Kernel/xnu/config/MASTER:114,491` defines `options CONFIG_FSE` and `pseudo-device fsevents 1 init fsevents_init`, and both `MASTER.arm64.qemu_virt:33` and `MASTER.x86_64:27` include `config_fse` in `FILESYS_BASE`.
- **Missing `fseventsd` Daemon:** Zero `fseventsd` binary or launchd plist exists in `CoreServices/` or `SysApps/`. Nothing opens `/dev/fsevents`, drains the kernel event ring, or persists per-volume event logs.
- **Broken `FSEvents.framework` (`Frameworks/FSEvents/FSEvents.c`):**
  - `FSEvents.c:10-12` explicitly documents that there is no `fseventsd`, no persistent per-volume database, and no history replay.
  - **Critical Defect 1 (`O_EVTONOTE` Typo Breaks Unmount):** `FSEvents.c:29` checks `#if defined(O_EVTONOTE)` — a typo for Darwin's `O_EVTONLY` — so it always falls back to `O_RDONLY`. Holding open `O_RDONLY` descriptors on watched directories **prevents `DADiskUnmount`/`unmount(2)` with `EBUSY`**.
  - **Critical Defect 2 (Recursive Per-File `kqueue` FD Exhaustion):** `add_dir()` (`FSEvents.c:368-454`) opens a separate `kqueue` `EVFILT_VNODE` FD for **every directory and every regular file** under the watched root. Watching a 10,000-file repository (`chokidar`, `watchman`, VS Code, `Filer.app`) immediately hits `EMFILE` (`RLIMIT_NOFILE`) and fails silently on VirtIO-FS (which lacks `kqfilt_add`).
  - **Critical Defect 3 (Process-Local Ephemeral IDs & No Replay):** `FSEventsGetCurrentEventId()` (`line 1084`) returns a process-local counter `g_fs_event_id` (`line 91`); `FSEventsCopyUUIDForDevice()` (`line 1090`) generates a random per-boot UUID; `FSEventStreamStart()` (`lines 973-977`) emits only `kFSEventStreamEventFlagHistoryDone` with zero historical events; `FSEventsPurgeEventsForDeviceUpToEventId()` (`line 1126`) is an `[EDEN-UNIMPL]` no-op.
- **`Filer.app` Live Watching:** `CoreServices/Filer/` has **zero** `FSEventStream` or `kqueue` watchers (`FLBrowserController.m:1079` only refreshes on user-initiated actions). External terminal/app file changes never update open `Filer.app` windows.

### 1.4 Spotlight, Metadata Indexing & `LaunchServices`

- **Empty `NSMetadataQuery` (`Frameworks/Foundation/NSMetadata/`):**
  - `NSMetadataQuery.m`, `NSMetadataItem.m`, `NSMetadataQueryResultGroup.m`, and `NSMetadataQueryAttributeValueTuple.m` are all **1,073-byte license-header-only empty files** with zero classes or methods.
- **Stubbed `Metadata.framework` & Missing `CoreSpotlight` / `mds` / `mdworker`:**
  - `Frameworks/CoreServices/Makefile:27,122-123` re-exports `Metadata.framework` and `SearchKit.framework` as empty `B2-substub.c` placeholder dylibs. Zero `MDQuery*` or `MDItem*` symbols exist anywhere in `Frameworks/CoreServices/`.
  - `CoreSpotlight.framework` (`CSSearchableIndex`, `CSSearchableItem`, `CSSearchQuery`) does not exist.
  - `mds`, `mdworker`, `mdfind`, `mdls`, and `mdutil` do not exist.
- **In-Tree `SQLite3` Missing `FTS5` (`BSD/lib/libsqlite3/Makefile`):**
  - `contrib/sqlite3/sqlite3.c:149` bundles **SQLite 3.46.0** (`Public Domain`), which includes the full FTS5 engine in-source, yet `BSD/lib/libsqlite3/Makefile:14-31` omits `-DSQLITE_ENABLE_FTS5` and `-DSQLITE_ENABLE_JSON1`! Enabling FTS5 requires zero new vendored code.
- **Split-Brain `LaunchServices` (`Frameworks/CoreServices/LaunchServices/` vs. `CoreServices/lsd/`):**
  - `Frameworks/CoreServices/Makefile:73` comments out `#SUBDIR = LaunchServices` and lines `120-121` stage an empty `LaunchServices` stub, while `Frameworks/CoreServices/LaunchServices/LSRegistry.c` (clean-room `.app` scanner + minimal UTI table at `line 906`), `Frameworks/CoreServices/LaunchServices/LaunchServices.mm` (ravynOS SQLite-backed implementation at `lines 80-150`), and `CoreServices/lsd/{main.c,lsdb.c,uti.c}` (clean-room daemon with in-memory `lsdb.c`) exist as three disconnected partial implementations. Neither `lsd` nor `LSRegistry.c` subscribes to `FSEvents` to auto-register newly installed `.app` bundles.
- **`Filer.app` Search (`CoreServices/Filer/FLFileModel.m:336-337`, `FLBrowserController.m:1086`):**
  - Performs only an `O(N)` case-insensitive substring match against `item.name` and `item.kind` of the currently open directory's in-memory `self.allItems` array — no recursive folder search, no content search, and no Spotlight/Cmd+Space integration.

### 1.5 Concrete Defect & Gap Summary Matrix

| Area | Exact `file:line` | Defect vs. Real macOS | Severity |
|---|---|---|---|
| **VirtIO-FS Build** | `Kernel/Extensions/Makefile:7-19,48-75` | `IOVirtIOFS` kext omitted from `SUBDIR` and `kernelcache` on both `arm64` and `amd64`. | **Critical** |
| **VirtIO-FS VFS Ops** | `Kernel/Extensions/IOVirtIOFS/virtiofs_vfs.c:106-115,167,366-367,1120,1133-1152`; `IOVirtIOFS.cpp:96-114` | Missing xattrs, symlinks/hardlinks (despite advertising them), `F_FULLFSYNC`, `mmap`/UBC, `kqfilt_add`, `getattrlistbulk`; `VNFS_NOCACHE` kills lookup perf; `O(N)` inode list; hardcoded case-sensitive. | **Critical** |
| **Missing Filesystems** | `Kernel/Extensions/` (absent) | Zero `/dev/fuse` kext, zero `exFAT` (USB/SD >4 GiB), zero `APFS` (macOS volumes & APFS `.dmg`). | **Critical** |
| **`FSEvents` Unmount Bug & FD Exhaustion** | `Frameworks/FSEvents/FSEvents.c:29,91,368-454,973-977,1084-1126` | `O_EVTONOTE` typo falls back to `O_RDONLY` (blocks unmount/eject); recursive per-file `EVFILT_VNODE` exhausts `RLIMIT_NOFILE`; no `fseventsd`, no `/dev/fsevents`, no history replay or persistent event IDs. | **Critical** |
| **Spotlight / Metadata** | `Frameworks/Foundation/NSMetadata/NSMetadataQuery.m:1-30`; `Frameworks/CoreServices/Makefile:122-123` | `NSMetadataQuery`/`NSMetadataItem` are empty 1,073-byte files; `Metadata.framework` is an empty stub; zero `mds`/`mdworker`/`mdfind`/`mdls`/`CoreSpotlight`. | **Critical** |
| **`SQLite3` FTS5 Flag** | `BSD/lib/libsqlite3/Makefile:14-31` | In-tree SQLite 3.46.0 (`contrib/sqlite3/sqlite3.c:149`) compiled without `-DSQLITE_ENABLE_FTS5`. | **High** |
| **`diskarbitrationd` Polling & IPC** | `CoreServices/diskarbitrationd/main.c:301,331-346`; `Frameworks/DiskArbitration/DADiskProbe.c:224-287,816` | 500 ms `poll()` busy-loop instead of IOKit `IOMedia` notifications; unused Mach service port; no server-side approval arbitration; no `exFAT`/`APFS` probe or FUSE mount dispatch. | **High** |
| **`.dmg` Extraction Copy** | `CoreServices/DiskImageMounter/DiskImageMounter.m:506-559` | Extracts entire HFS+ `.dmg` via `hfs_extract_volume` into temp dir instead of live mounting; cannot open APFS `.dmg`. | **High** |
| **`Filer.app` Live Sync & Search** | `CoreServices/Filer/FLFileModel.m:260-270,336-337`; `FLBrowserController.m:1079-1086` | Zero `DiskArbitration` sidebar updates, zero `FSEvents` directory watching, and current-directory-only in-memory substring filter. | **High** |
| **`LaunchServices` Split** | `Frameworks/CoreServices/Makefile:73,120-121`; `CoreServices/lsd/lsdb.c` | `LaunchServices.framework` staged as empty stub; three disconnected partial implementations; no `FSEvents` auto-registration of `.app` bundles. | **Medium** |

---

## 2. First-Principles Analysis of Apple/macOS Mechanisms

### 2.1 Modern macOS VFS, Volume Stack & EdenOS FREEDOM Policy

1. **Fast Directory Enumeration (`getattrlistbulk(2)`):** Standard POSIX `readdir(3)` + `lstat(2)` requires $N+1$ syscalls and $N$ vnode lookups per directory. macOS's `getattrlistbulk(2)` fetches `ATTR_CMN_NAME`, `ATTR_CMN_OBJTYPE`, `ATTR_CMN_FILEID`, `ATTR_CMN_MODTIME`, `ATTR_FILE_DATALENGTH`, and `ATTR_CMN_FNDRINFO` in a single batched buffer (typically 64 KiB, returning ~400–800 entries per syscall). `HFS+` already implements `hfs_vnop_getattrlistbulk`; adding `FUSE_READDIRPLUS` to `IOVirtIOFS` and `EdenFUSE` delivers the same single-round-trip speedup to `Filer.app`, `git status`, and `mds`.
2. **Copy-on-Write (`clonefile(2)`) & `copyfile(3)`:** On APFS, `clonefile(2)` creates an instant `O(1)` CoW clone sharing extents. On non-CoW filesystems (`HFS+`, `exFAT`, `VirtIO-FS`, `msdosfs`), macOS `copyfile(3)` with `COPYFILE_CLONE` tries `clonefileat(2)` and falls back cleanly on `ENOTSUP` to a metadata-preserving data copy (`hfs_vnop_clonefile` already handles HFS+ in-kernel; `IOVirtIOFS` should map to `FUSE_COPY_FILE_RANGE` when the host supports it, else return `ENOTSUP` so `copyfile(3)` falls back cleanly).
3. **Extended Attributes & Resource Forks:** macOS relies heavily on xattrs (`com.apple.FinderInfo`, `com.apple.ResourceFork`, `com.apple.metadata:kMDItemWhereFroms`, `com.apple.quarantine`). Native filesystems (`HFS+`) store them in the attributes B-tree; `msdosfs` and `exFAT` store them transparently in AppleDouble `._<name>` sidecars; `IOVirtIOFS` and `/dev/fuse` forward `FUSE_{GET,SET,LIST,REMOVE}XATTR` directly.
4. **Event-Driven `DiskArbitration`:** Real macOS never polls `/dev`. When a NVMe, AHCI, VirtIO-Block, USB Mass Storage, or virtual `.dmg` block device attaches, `IOStorageFamily` publishes `IOMedia` -> `IOGUIDPartitionScheme`/`IOFDiskPartitionScheme` publishes child slice `IOMedia` nodes -> `IOMediaBSDClient` creates `/dev/diskNsM`. `diskarbitrationd` receives instant IOKit `IOServiceAddMatchingNotification(kIOMediaClass)` events, probes filesystem magic (HFS+, FAT, exFAT, APFS), runs registered `DADiskMountApprovalCallback` sessions (honoring `DADissenterRef`), mounts the volume (either via kernel `mount(2)` or a FUSE helper), and broadcasts `DADiskAppeared` / `DADiskDescriptionChanged` to `Filer.app`, `mds`, and `diskutil`.
5. **Clean `/dev/fuse` VFS Kext (`EdenFUSE`):** Placing `exFAT` (R/W), `APFS` (R/O), `sshfs`, and future filesystems (`ext4`, `ntfs`) in user space behind a lean, standard FUSE 7.x wire-protocol VFS kext (`/dev/fuse`) isolates filesystem parser bugs from XNU kernel panics while keeping full VFS, UBC page-cache (`mmap`), xattr, `FSEvents`, and `DiskArbitration` integration.
6. **EdenOS FREEDOM Policy Enforcement:**
   - **No SIP / Sealed System Volume:** Standard UNIX `uid`/`gid`/mode permissions govern all writes; root and authorized owner tools are never blocked by rootless/ROSV restrictions.
   - **No Quarantine Execution Blocks:** `com.apple.quarantine` xattrs are preserved read/write for macOS metadata compatibility (`LaunchServices`, `Filer.app`, browsers), but neither XNU nor `LaunchServices` blocks execution or prompts Gatekeeper modals.
   - **No TCC Nag Dialogs:** `Filer.app`, `mds`/`mdworker`, `diskutil`, and developer tools access home directories, external volumes, and `/Volumes/*` without Full Disk Access or Removable Volumes permission modals.

### 2.2 Real-Time `FSEvents` Pipeline

```
  [HFS+ / msdosfs / tmpfs / IOVirtIOFS / EdenFUSE]
                        |  add_fsevent() (XNU VFS + FS hooks, CONFIG_FSE=1)
                        v
              Kernel /dev/fsevents ring buffer (vfs_fsevents.c)
                        |  FSEVENTS_CLONE_64 ioctl -> read() stream
                        v
               /usr/libexec/fseventsd (root LaunchDaemon)
                 +- Coalesces rapid dir/file bursts (latency window)
                 +- Pairs renames via inode cookie (ItemRenamed)
                 +- Assigns monotonic 64-bit FSEventStreamEventId
                 +- Persists per-volume UUID + event journal
                    (/var/db/fseventsd/<vol-uuid>.sqlite WAL, zero root-volume clutter)
                        |  Mach IPC / AF_UNIX stream (com.apple.FSEvents)
                        v
         FSEvents.framework (FSEventStreamCreate / ScheduleWithRunLoop / SetDispatchQueue)
           +- Zero per-file FDs opened in client processes (0 unmount blocking!)
           +- Supports kFSEventStreamCreateFlagFileEvents & HistoryDone replay
           +- Feeds mds, lsd, Filer.app, chokidar, watchman, IDEs (<100 ms latency)
```

Using XNU's already-present `/dev/fsevents` eliminates the `O_EVTONOTE` unmount bug and `RLIMIT_NOFILE` exhaustion in one stroke: client apps hold **one** IPC connection to `fseventsd` regardless of whether they watch 10 files or 500,000 files, and `/dev/fsevents` receives events automatically from every VFS mount (HFS+, tmpfs, msdosfs, `IOVirtIOFS`, and `EdenFUSE`).

### 2.3 Spotlight Instant Search (`mds` + `mdworker` + `SQLite3 FTS5`)

```
  fseventsd (live file deltas) --+
  diskarbitrationd (volumes)   --+--> /usr/libexec/mds (Metadata Server)
  CoreSpotlight (app items)    --+        |
                                          +- Dispatches bounded batch jobs via IPC/pipes
                                          v
                                 /usr/libexec/mdworker (Isolated Extractor Pool)
                                   +- .app Info.plist + LaunchServices UTI (CoreFoundation)
                                   +- Plain text / source / Markdown / JSON (UTF-8, cap 256 KiB)
                                   +- XML / HTML / plist (in-tree libxml2)
                                   +- Image EXIF/dimensions (in-tree ImageIO)
                                   +- Audio/Video tags (P8-MEDIA-3 libavformat, dlopen/optional)
                                          |
                                          v
                   SQLite 3.46.0 WAL Index (/var/db/Spotlight-V100/store.db)
                     +- items(id, dev, ino, path, parent_path, name, uti, kind,
                     |        size, mtime, ctime, bundle_id, domain_id, attrs_json)
                     +- items_fts USING fts5(name, title, content, tokenize='unicode61')
                     +- Covering B-tree indexes on (dev, ino), (uti), (name COLLATE NOCASE), (mtime)
                                          |
          +-------------------------------+-------------------------------+
          v                               v                               v
   Metadata.framework             Foundation.framework             CoreSpotlight.framework
   (MDQuery / MDItem)             (NSMetadataQuery / Item)         (CSSearchableIndex/Query)
          |                               |                               |
          +--------------> mdfind / mdls / Filer.app / Cmd+Space <--------+
```

- **Query Compilation:** Apple's Spotlight predicate grammar (`kMDItemContentType == 'com.apple.application-bundle'`, `kMDItemFSName == '*report*'cd`, `kMDItemTextContent == 'kernel*'w`, boolean `&&` / `||` / `!`, and `NSPredicate` from `NSMetadataQuery`) compiles directly into parameterized SQL combining `items_fts MATCH ?` (BM25-ranked prefix/word search) with B-tree attribute filters.
- **Performance Target:** With SQLite WAL mode, `mmap_size = 64 MiB`, and `FTS5` prefix indexes (`prefix='2 3 4'`), 10,000 indexed files execute prefix + attribute queries in **<10 ms** (well under the 25 ms gate), and incremental `FSEvents` updates commit in <5 ms without blocking concurrent readers.

---

## 3. Upstream-First Evaluation (Strictly Permissive — Zero GPL)

### 3.1 FUSE Kernel & User-Space Library Layer

| Candidate | Upstream Source | Version | SPDX License | Assessment & Verdict |
|---|---|---|---|---|
| **FreeBSD `sys/fs/fusefs`** | FreeBSD src `sys/fs/fusefs` (e.g. `https://cgit.freebsd.org/src/commit/?id=37df9d3bba8577fcdd63382ff5a4a5cbb4aa55b4`) | FreeBSD 14.x (FUSE 7.24+) | `BSD-2-Clause` | Mature, well-tested BSD VFS FUSE client implementing FUSE 7.x wire protocol, `READDIRPLUS`, xattrs, writeback cache, `LSEEK`, `FALLOCATE`, and kqueue. **ADOPT (Reference / Port)** into `Kernel/Extensions/EdenFUSE` adapted to XNU KPI (`vnode_t`, `ubc_*`, `vfs_fsevents`). |
| **OpenBSD `sys/miscfs/fuse` & `lib/libfuse`** | OpenBSD src `sys/miscfs/fuse`, `lib/libfuse` | OpenBSD 7.x | `ISC` | Clean, minimal, 100% permissive C implementation of the `fuse.h` high-level API (`fuse_main`, `fuse_operations`). **ADOPT** as EdenOS's permissive `/usr/lib/libfuse.dylib` (extended with `fuse_lowlevel` wire helpers for high-throughput FS daemons). |
| **NetBSD `librefuse` (`puffs`)** | `https://www.netbsd.org/docs/puffs/refuse.pdf` | NetBSD 10.x | `BSD-2-Clause` | Permissive FUSE 2.6/3.x API compatibility shim; useful reference for FUSE 3.x API extensions alongside OpenBSD `libfuse`. |
| **`libfuse/libfuse` (Linux)** | `https://github.com/libfuse/libfuse` | 3.x | `LGPL-2.1-only` (lib) + `GPL-2.0-only` (`fusermount`) | **REJECT.** Contains GPL-2.0 utilities (`fusermount3`) and LGPL-2.1 library; unnecessary when ISC/BSD-2-Clause OpenBSD/NetBSD implementations exist. |
| **`macfuse/macfuse`** | `https://github.com/macfuse/macfuse` | 5.5.0 (3.8.3 last OSS) | Closed-source / Commercial (kext since 3.9, May 2019) | **REJECT.** Kernel extension is closed-source and commercially restricted; last open-source 3.8.3 (macOS 10.14) is 7+ years stale. |

### 3.2 `exFAT` Filesystem Support

| Candidate | Upstream Source | Version | SPDX License | Assessment & Verdict |
|---|---|---|---|---|
| **Microsoft exFAT Specification + Clean-Room `exfatfs` (FUSE)** | `https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification` | Rev 1.00 (Aug 2019) | Public Specification (OIN) -> **`MPL-2.0`** EdenOS impl | Microsoft published the complete byte-level exFAT specification in Aug 2019. A clean-room `MPL-2.0` read/write `mount_exfat` user-space daemon over `EdenFUSE` (handling 64-bit sizes, cluster bitmap + FAT chain allocation, UTF-16LE up-case table, checksum verification, and AppleDouble `._*` xattrs) is ~2,500 LOC, zero-GPL, crash-isolated, and trivially dual-arch (`arm64` + `amd64`). **ADOPT.** |
| **Haiku `exfat` Driver** | `https://github.com/haiku/haiku/tree/master/src/add-ons/kernel/file_systems/exfat` | master | `MIT` | Clean permissive C++ implementation, **read-only only**. Useful as a permissive structural reference for boot sector / directory-entry checksum validation. |
| **`relan/exfat` (`fuse-exfat`)** | `https://github.com/relan/exfat` | 1.4.0 | `GPL-2.0-or-later` | **REJECT (GPLv2+ violates zero-GPL policy).** |
| **Linux `fs/exfat`** | Linux kernel 5.7+ | 6.x | `GPL-2.0-only` | **REJECT (GPLv2 violates zero-GPL policy).** |

### 3.3 `APFS` Interoperability (Read-Only Volumes & `.dmg` Images)

| Candidate | Upstream Source | Version | SPDX License | Assessment & Verdict |
|---|---|---|---|---|
| **Apple *Apple File System Reference* + Clean-Room `apfs-fuse` (R/O) + `lzfse`** | `https://developer.apple.com/support/apple-file-system/Apple-File-System-Reference.pdf` + `https://github.com/lzfse/lzfse` | APFS Ref 2020-06-22; `lzfse` 1.0 | Public Spec + `BSD-3-Clause` (`lzfse`) + `Zlib` (in-tree) -> **`MPL-2.0`** EdenOS impl | **ADOPT.** Clean-room read-only `mount_apfs` daemon over `EdenFUSE` parsing `nx_superblock_t` (`NXSB`), checkpoint descriptor/omap B-trees, `apfs_superblock_t` (`APSB`), catalog B-tree (inodes, dir records, extents, xattrs, symlinks, hardlinks), and `decmpfs` compression (zlib + Apple OSS `lzfse`/`lzvn` `BSD-3-Clause`). Also integrates directly with `DiskImageMounter` to mount real macOS APFS `.dmg` images live without copying files. |
| **`sgan81/apfs-fuse`** | `https://github.com/sgan81/apfs-fuse` | master | `GPL-2.0-or-later` | **REJECT (GPLv2+ violates zero-GPL policy).** |
| **`linux-apfs/linux-apfs-rw`** | `https://github.com/linux-apfs/linux-apfs-rw` | 0.3.22 | `GPL-2.0-only` | **REJECT (GPLv2 violates zero-GPL policy).** |
| **`libyal/libfsapfs`** | `https://github.com/libyal/libfsapfs` | main | `LGPL-3.0-or-later` + `GPL-3.0` | **REJECT / AVOID.** Weak-copyleft LGPLv3 (plus GPL-3.0 tools) with heavy autotools multi-library dependency tree. |
| **The Sleuth Kit (`sleuthkit`) APFS** | Sleuth Kit upstream (`sleuthkit/sleuthkit`) | 4.15.0 | `Apache-2.0` / `IPL-1.0` / `CPL-1.0` | Mixed forensic license (`CPL-1.0` is weak copyleft); not needed when Apple's official APFS Reference spec + `BSD-3-Clause` `lzfse` cleanly supports a minimal read-only FUSE driver. |

### 3.4 Spotlight Index & Metadata Extractors (Zero Duplicate Vendoring)

- **Index Engine:** Reuse in-tree **`contrib/sqlite3` (SQLite 3.46.0, `Public Domain`)** by adding `-DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_JSON1` to `BSD/lib/libsqlite3/Makefile`. Zero new vendored code.
- **Metadata Extractors:** Reuse in-tree `CoreFoundation` (`CFPropertyListCreateWithData` for `.app` `Info.plist`), in-tree `libxml2` (`MIT`, already in `Libraries/`/`contrib/`) for HTML/XML/SVG text extraction, in-tree `ImageIO` for image dimensions/EXIF, and optional runtime `dlopen` of `P8-MEDIA-3`'s shared `libavformat.dylib` (`LGPL-2.1+`) for ID3/MP4/MKV media metadata tags.
- **UTI / Bundle Registry:** Unify `CoreServices/lsd/` (`BSD-2-Clause`) + `Frameworks/CoreServices/LaunchServices/` onto a single SQLite-backed LaunchServices database synchronized by `fseventsd`, eliminating the 3-way split.

---

## 4. Phased Implementation Blueprint & Disjoint Work Packages (`P8-FS-1..4`)

### 4.1 Dependency DAG

```
  P8-FS-1 (Kernel VFS + IOVirtIOFS + EdenFUSE /dev/fuse)
     |
     +------------------------------+
     v                              v
  P8-FS-2 (Event-Driven DA +     P8-FS-3 (fseventsd + Rebuilt
           exFAT R/W + APFS R/O           FSEvents.framework over
           + Live .dmg + diskutil)        /dev/fsevents)
     |                              |
     +--------------+---------------+
                    v
           P8-FS-4 (SQLite FTS5 + mds/mdworker + Metadata/NSMetadataQuery/
                    CoreSpotlight + mdfind/mdls + Unified LaunchServices +
                    Filer.app Live Sync & Spotlight Search)
```

- **Zero Path Overlap Verification:** None of `P8-FS-1..4` touch paths owned by `P8-FONT-*` (CoreText/FreeType/HarfBuzz), `P8-GPU-*` (IOSurface/VirtIOGPU/Mesa/Metal/SkyLight), `P8-SUI-*` (SwiftUI/AppKit chrome), `P8-MEDIA-*` (CoreAudio/AVFoundation/FFmpeg/VideoToolbox), `P8-WEB-*` (WebKit/JSC), `P8-UX-*` (WindowServer/Dock/MenuBar), or `P8-NET-*` (Network/CFNetwork/SystemConfiguration/mDNSResponder/Security).

### 4.2 Work Package Specifications

#### `P8-FS-1`: Kernel VFS Hardening, `IOVirtIOFS` Completion, & `/dev/fuse` Kext (`EdenFUSE`)
- **Owned Paths:**
  - `Kernel/Extensions/IOVirtIOFS/**`
  - `Kernel/Extensions/EdenFUSE/**` (new, `BSD-2-Clause`/`MPL-2.0`)
  - `Kernel/Extensions/Makefile` (add `IOVirtIOFS` and `EdenFUSE` to `arm64` + `amd64` `SUBDIR` and `kernelcache`)
  - `Libraries/libfuse/**` (new, OpenBSD `lib/libfuse` `ISC` + low-level wire helpers -> `/usr/lib/libfuse.dylib`)
  - `tools/tests/HB-P8-FS-1-vfs-fuse-gate.sh` (new)
- **Key Deliverables:**
  1. Enable `IOVirtIOFS` in `Kernel/Extensions/Makefile` for both `arm64` and `amd64`.
  2. Upgrade `IOVirtIOFS`: add FUSE opcodes `GETXATTR`/`SETXATTR`/`LISTXATTR`/`REMOVEXATTR`, `SYMLINK`/`READLINK`/`LINK`/`MKNOD`, `RENAME2`, `FALLOCATE`, `LSEEK`, `COPY_FILE_RANGE`, `READDIRPLUS`; implement `vnop_getattrlistbulk`, `vnop_ioctl` (`F_FULLFSYNC`), `vnop_kqfilt_add`, UBC `pagein`/`pageout`/`mmap`, hash-table inode cache (replacing `O(N)` list), VFS name caching (removing `VNFS_NOCACHE`), and host case-sensitivity detection.
  3. Implement `Kernel/Extensions/EdenFUSE` (`/dev/fuse` char device + `fuse` VFS type, ported from FreeBSD `sys/fs/fusefs` `BSD-2-Clause` to XNU KPI) with UBC `mmap`, xattrs, `READDIRPLUS`, `kqfilt_add`, and `add_fsevent()` emission on mutating ops.
  4. Build & stage `/usr/lib/libfuse.dylib` (OpenBSD `ISC`) into `../build/sysroot-{arm64,amd64}/usr/lib/`.
- **Verification Gate (`tools/tests/HB-P8-FS-1-vfs-fuse-gate.sh`):**
  - Dual-arch (`arm64` + `amd64`) QEMU boot with `-device vhost-user-fs-pci` (or VirtIO-FS/9P) + loopback FUSE smoke test (`memfs` over `/dev/fuse`).
  - Pass criteria: `IOVirtIOFS` xattr round-trip (`com.apple.quarantine` set/get/list/remove without blocking `execve`), symlink/hardlink, `mmap(PROT_READ|PROT_WRITE)` coherency, `getattrlistbulk` on 500 files <50 ms, `F_FULLFSYNC` succeeds, and `/dev/fuse` mount/read/write/xattr/unmount completes cleanly with `FAILS=0` on both `arm64` and `amd64`.

#### `P8-FS-2`: Event-Driven `DiskArbitration`, `exFAT` R/W + `APFS` R/O FUSE Drivers, & Live `.dmg`
- **Owned Paths:**
  - `Frameworks/DiskArbitration/**`
  - `CoreServices/diskarbitrationd/**`
  - `CoreServices/DiskImageMounter/**`
  - `BSD/usr.sbin/diskutil/**`
  - `BSD/sbin/mount_exfat/**` (new, clean-room `MPL-2.0` R/W exFAT FUSE daemon)
  - `BSD/sbin/mount_apfs/**` (new, clean-room `MPL-2.0` R/O APFS FUSE daemon + `contrib/lzfse/` `BSD-3-Clause`)
  - `tools/tests/HB-P8-FS-2-diskarb-fs-gate.sh` (new)
- **Key Deliverables:**
  1. Replace `CoreServices/diskarbitrationd/main.c:331-346` 500 ms `poll()` loop with IOKit `IOServiceAddMatchingNotification(kIOMediaClass)` + `kIOTerminatedNotification` on a dispatch source; wire server-side `DADisk{Mount,Unmount,Eject}ApprovalCallback` arbitration with `DADissenterRef` and optional auto-mount policy for removable volumes.
  2. Extend `DADiskProbe.c` to recognize `exFAT` (`"EXFAT   "` boot signature, volume label, serial UUID) and `APFS` (`"NXSB"` container superblock + GPT type GUID `7C3457EF-0000-11AA-AA11-00306543ECAC`), and dispatch FUSE-backed mounts to `/sbin/mount_exfat` and `/sbin/mount_apfs`.
  3. Implement `/sbin/mount_exfat` (`MPL-2.0`, Microsoft exFAT spec): full R/W, >4 GiB sparse/large files, UTF-16LE filenames, AppleDouble `._*` xattrs, `fsync`.
  4. Implement `/sbin/mount_apfs` (`MPL-2.0` + `contrib/lzfse` `BSD-3-Clause`): read-only APFS container/volume mounting (B-tree catalog, extents, symlinks, xattrs, zlib + LZFSE/LZVN `decmpfs`).
  5. Upgrade `DiskImageMounter` to attach HFS+ and APFS `.dmg` images via a read-only block/FUSE mount rather than copying files out via `hfs_extract_volume`; add `diskutil apfs list` and `diskutil eraseVolume ExFAT` support.
- **Verification Gate (`tools/tests/HB-P8-FS-2-diskarb-fs-gate.sh`):**
  - Attach a secondary VirtIO-Block disk (GPT + exFAT partition), an APFS `.dmg`, and an HFS+ `.dmg` inside QEMU (`arm64` + `amd64`).
  - Pass criteria: `DARegisterDiskAppearedCallback` fires within <250 ms of attach (0 polling CPU), `DADiskMount` mounts `exFAT` R/W with >4 GiB sparse file + xattr + SHA-256 round-trip, `mount_apfs` mounts real macOS APFS `.dmg` and verifies file checksums + LZFSE-compressed file reads, `DADiskUnmountApprovalCallback` dissent blocks unmount and approval allows clean `DADiskUnmount` + `DADiskEject` + `DARegisterDiskDisappearedCallback`; `FAILS=0` on both `arm64` and `amd64`.

#### `P8-FS-3`: Real-Time `FSEvents` Pipeline (`fseventsd` over `/dev/fsevents` + Rebuilt `FSEvents.framework`)
- **Owned Paths:**
  - `CoreServices/fseventsd/**` (new, `MPL-2.0` LaunchDaemon + `com.apple.fseventsd.plist`)
  - `Frameworks/FSEvents/**`
  - `tools/tests/HB-P8-FS-3-fsevents-gate.sh` (new)
- **Key Deliverables:**
  1. Build `/usr/libexec/fseventsd`: opens `/dev/fsevents`, issues `FSEVENTS_CLONE_64` ioctl to stream kernel VFS events across all mounted filesystems (HFS+, tmpfs, msdosfs, IOVirtIOFS, EdenFUSE), coalesces directory/file events, pairs renames by inode, assigns monotonic 64-bit `FSEventStreamEventId`, persists per-volume UUIDs and event journals in `/var/db/fseventsd/<vol-uuid>.sqlite` (WAL mode, bounded retention), and serves subscribers over `com.apple.FSEvents` IPC.
  2. Rewrite `Frameworks/FSEvents/FSEvents.c` as a thin `fseventsd` client: remove recursive per-file `kqueue` opening and the `O_EVTONOTE` bug completely; implement `FSEventStreamCreate`, `FSEventStreamScheduleWithRunLoop`, `FSEventStreamSetDispatchQueue`, `FSEventStreamStart`/`Stop`/`FlushSync`, `kFSEventStreamCreateFlagFileEvents`, historical replay from `sinceWhen`, `FSEventsGetCurrentEventId`, `FSEventsCopyUUIDForDevice`, `FSEventsGetLastEventIdForDeviceBeforeTime`, and `FSEventsPurgeEventsForDeviceUpToEventId`.
  3. Confirm `CONFIG_FSE` / `/dev/fsevents` is active at boot on both `arm64` and `amd64` kernels.
- **Verification Gate (`tools/tests/HB-P8-FS-3-fsevents-gate.sh`):**
  - Watch a 2,000-file directory tree on both HFS+ and VirtIO-FS/FUSE using `FSEventStreamCreate` (`kFSEventStreamCreateFlagFileEvents`).
  - Pass criteria: Client process holds `< 10` FDs (proving zero per-file FD exhaustion), create/modify/rename/delete events deliver in `< 100 ms` with accurate flags (`ItemCreated`, `ItemModified`, `ItemRenamed`, `ItemRemoved`), volume unmount succeeds immediately while watched (0 `EBUSY`), and restarting a stream with a prior `FSEventStreamEventId` replays missed events before `kFSEventStreamEventFlagHistoryDone`; `FAILS=0` on both `arm64` and `amd64`.

#### `P8-FS-4`: Spotlight Indexing Engine (`mds`/`mdworker`/`SQLite FTS5`), Unified `LaunchServices`, & `Filer.app` Live Integration
- **Owned Paths:**
  - `BSD/lib/libsqlite3/Makefile` (add `-DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_JSON1`)
  - `CoreServices/mds/**` (new, `MPL-2.0` `mds` + `mdworker` + `com.apple.metadata.mds.plist`)
  - `BSD/usr.bin/mdfind/**`, `BSD/usr.bin/mdls/**`, `BSD/usr.bin/mdutil/**` (new, `MPL-2.0`)
  - `Frameworks/Metadata/**` (new, replaces empty `CoreServices/.../Metadata.framework` stub)
  - `Frameworks/CoreSpotlight/**` (new, `CSSearchableIndex`, `CSSearchableItem`, `CSSearchQuery`)
  - `Frameworks/Foundation/NSMetadata/**` (implement `NSMetadataQuery`, `NSMetadataItem`, `NSMetadataQueryResultGroup`, `NSMetadataQueryAttributeValueTuple`)
  - `Frameworks/CoreServices/Makefile` & `Frameworks/CoreServices/LaunchServices/**` & `CoreServices/lsd/**` (unify `LaunchServices` onto `lsd` + `FSEvents` auto-registration, replacing stub)
  - `CoreServices/Filer/**` (wire `DiskArbitration` sidebar live updates, `FSEvents` live directory reload, and `MDQuery`/`NSMetadataQuery` Spotlight search)
  - `tools/tests/HB-P8-FS-4-spotlight-gate.sh` (new)
- **Key Deliverables:**
  1. Enable `-DSQLITE_ENABLE_FTS5 -DSQLITE_ENABLE_JSON1` in `BSD/lib/libsqlite3/Makefile` for both `arm64` and `amd64`.
  2. Implement `mds` + `mdworker`: subscribes to `fseventsd` + `diskarbitrationd`, indexes `/Applications`, `/System/Applications`, `/Users`, and mounted `/Volumes/*` into `/var/db/Spotlight-V100/store.db` (SQLite WAL + FTS5), extracting `.app` `Info.plist`/UTI, UTF-8 text/code, XML/HTML (`libxml2`), ImageIO EXIF, and optional `libavformat` media tags.
  3. Implement `Metadata.framework` (`MDQueryCreate`, `MDQueryExecute`, `MDQueryGetResultCount`, `MDQueryGetResultAtIndex`, `MDItemCreate`, `MDItemCopyAttribute`), `Foundation` `NSMetadataQuery`, `CoreSpotlight` (`CSSearchableIndex` indexing + `CSSearchQuery`), and CLI tools `mdfind`, `mdls`, `mdutil`.
  4. Unify `LaunchServices` (`Frameworks/CoreServices/LaunchServices` -> `lsd`) and connect `lsd` to `fseventsd` so newly copied `.app` bundles register automatically without manual rescan.
  5. Wire `Filer.app` (`FLSidebarView.m`, `FLBrowserController.m`, `FLFileModel.m`) to `DiskArbitration` (live volume appear/disappear/eject), `FSEvents` (live directory updates), and `MDQuery` (instant recursive + content Spotlight search).
- **Verification Gate (`tools/tests/HB-P8-FS-4-spotlight-gate.sh`):**
  - Populate 1,000 mixed files (`.app` bundles, `.c`/`.md` source files, `.plist`, `.png`) in a test corpus on both `arm64` and `amd64`.
  - Pass criteria: `mds` indexes all 1,000 files cleanly; `mdfind "kMDItemContentType == 'com.apple.application-bundle'"`, `mdfind "kMDItemFSName == '*report*'cd"`, `MDQuery`, `NSMetadataQuery`, and `CSSearchableIndex` return exact matches in `< 25 ms`; creating/renaming a file updates `mdfind` results within `< 200 ms` via `fseventsd`; `mdls` prints accurate `kMDItemContentType`, `kMDItemFSSize`, and `kMDItemFSName`; `Filer.app` headless/GUI smoke check confirms live sidebar + directory update; `FAILS=0` on both `arm64` and `amd64`.

### 4.3 Dual-Arch Build & Staging Plan (`arm64` + `amd64`)

Every work package builds cleanly for both architectures using isolated `../build/sysroot-arm64` and `../build/sysroot-amd64` (zero cross-arch contamination):
- **Kexts (`P8-FS-1`):** `Kernel/Extensions/Makefile` compiles `IOVirtIOFS.kext` and `EdenFUSE.kext` into both `arm64` (`QEMU virt` + bare metal) and `amd64` (`QEMU q35` + bare metal) `kernelcache` images.
- **Libraries & Frameworks (`P8-FS-1..4`):** `libsqlite3.dylib` (with FTS5), `libfuse.dylib`, `DiskArbitration.framework`, `FSEvents.framework`, `Metadata.framework`, `LaunchServices.framework`, `CoreSpotlight.framework`, and `Foundation.framework` stage into `../build/sysroot-{arm64,amd64}/usr/lib/` and `../build/sysroot-{arm64,amd64}/System/Library/Frameworks/`.
- **Daemons & Tools (`P8-FS-2..4`):** `diskarbitrationd`, `fseventsd`, `mds`, `mdworker`, `lsd` stage into `/usr/libexec/` with `launchd` plists in `/System/Library/LaunchDaemons/`; `mount_exfat`, `mount_apfs` stage into `/sbin/`; `mdfind`, `mdls`, `mdutil` stage into `/usr/bin/`.

### 4.4 Upstream Dependency & SPDX License Audit Table

| Component | Upstream Source | Version | SPDX License | In-Tree / Duplicate Check | Verdict |
|---|---|---|---|---|---|
| **`SQLite3` + `FTS5`** | `contrib/sqlite3/sqlite3.c` (in-tree) | `3.46.0` | `Public Domain` | Already in tree; enable `-DSQLITE_ENABLE_FTS5` in `BSD/lib/libsqlite3/Makefile` (0 duplicate vendoring). | **REUSE IN-TREE** |
| **`HFS+` & `msdosfs`** | `Kernel/Extensions/{hfs,msdosfs}` (in-tree Apple OSS) | Apple OSS | `APSL-2.0` | Already in tree and built on both arches. | **REUSE IN-TREE** |
| **`IOStorageFamily`, `IONVMEFamily`, `EdenAHCIPort`, `IOVirtIOBlock`** | `Kernel/Extensions/*` (in-tree) | Apple OSS / EdenOS | `APSL-2.0` / `MPL-2.0` | Already in tree with GPT/MBR + `F_FULLFSYNC`. | **REUSE IN-TREE** |
| **XNU `vfs_fsevents.c`** | `Kernel/xnu/bsd/vfs/vfs_fsevents.c` (in-tree) | Apple OSS | `APSL-2.0` | Already in tree with `CONFIG_FSE` configured. | **REUSE IN-TREE** |
| **`EdenFUSE` (`/dev/fuse` kext)** | FreeBSD `sys/fs/fusefs` (`https://cgit.freebsd.org/src/commit/?id=37df9d3bba8577fcdd63382ff5a4a5cbb4aa55b4`) | FreeBSD 14.x | `BSD-2-Clause` | Not in tree; port VFS layer to XNU KPI. | **ADOPT (Permissive)** |
| **`libfuse.dylib`** | OpenBSD `lib/libfuse` + NetBSD `librefuse` (`https://www.netbsd.org/docs/puffs/refuse.pdf`) | OpenBSD 7.x / NetBSD 10.x | `ISC` / `BSD-2-Clause` | Not in tree; replaces LGPL/GPL Linux `libfuse`. | **ADOPT (Permissive)** |
| **`lzfse` (APFS compression)** | Apple OSS `https://github.com/lzfse/lzfse` | `1.0` | `BSD-3-Clause` | Not in tree; small standalone C library (~3,500 LOC) for APFS `decmpfs`. | **ADOPT (Permissive)** |
| **`mount_exfat` (R/W)** | Clean-room from Microsoft exFAT Spec (`https://learn.microsoft.com/en-us/windows/win32/fileio/exfat-specification`) + Haiku `exfat` (`MIT`) ref | Spec 1.00 | `MPL-2.0` | Not in tree; zero GPL. | **BUILD CLEAN-ROOM (`MPL-2.0`)** |
| **`mount_apfs` (R/O)** | Clean-room from Apple *APFS Reference* (`https://developer.apple.com/support/apple-file-system/Apple-File-System-Reference.pdf`) + `lzfse` (`BSD-3-Clause`) + in-tree `zlib` | Spec 2020-06 | `MPL-2.0` | Not in tree; zero GPL. | **BUILD CLEAN-ROOM (`MPL-2.0`)** |
| **`libxml2` / `ImageIO` / `CoreFoundation`** | In-tree `Libraries/` & `Frameworks/` | In-tree | `MIT` / `APSL-2.0` / `MPL-2.0` | Already in tree; reused by `mdworker` (0 duplicate vendoring). | **REUSE IN-TREE** |
| **`relan/exfat` (`fuse-exfat`)** | `https://github.com/relan/exfat` | `1.4.0` | `GPL-2.0-or-later` | — | **REJECTED (GPL)** |
| **Linux `fs/exfat`** | Linux kernel | 6.x | `GPL-2.0-only` | — | **REJECTED (GPL)** |
| **`sgan81/apfs-fuse`** | `https://github.com/sgan81/apfs-fuse` | master | `GPL-2.0-or-later` | — | **REJECTED (GPL)** |
| **`linux-apfs/linux-apfs-rw`** | `https://github.com/linux-apfs/linux-apfs-rw` | `0.3.22` | `GPL-2.0-only` | — | **REJECTED (GPL)** |
| **`libfuse/libfuse` (Linux)** | `https://github.com/libfuse/libfuse` | `3.x` | `LGPL-2.1-only` + `GPL-2.0-only` | — | **REJECTED (GPL/LGPL)** |
| **`macfuse/macfuse` (3.9+)** | `https://github.com/macfuse/macfuse` | `5.5.0` | Closed-source / Commercial | — | **REJECTED (Closed)** |
| **`libyal/libfsapfs`** | `https://github.com/libyal/libfsapfs` | main | `LGPL-3.0-or-later` + `GPL-3.0` | — | **REJECTED (LGPLv3/GPLv3)** |

**Audit Summary:** **0 GPL/AGPL dependencies**, **0 closed-source dependencies**, **0 duplicate vendoring**, full **EdenOS FREEDOM Policy** compliance, and 100% **`arm64` + `amd64`** parity.
