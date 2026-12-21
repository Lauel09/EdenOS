<!-- SPDX-License-Identifier: MPL-2.0 -->
# Research Track #39: Writable APFS (`apfs.kext` vs. R/W `mount_apfs`), `newfs_apfs` / `fsck_apfs`, `diskutil apfs`, `clonefile(2)` & `fs_snapshot_*` COW Snapshots Architecture

**Author:** Research Worker (Slot #6)  
**Target Codebase:** `/Users/ariya/eden-os/EdenOS`  
**Scope:** Read-Only Architectural Design & Verification Blueprint (for Director Review)  
**Unblocks:** `P8-BKP-2` (Tier-2 COW `tmutil localsnapshots`), `P8-DMG-2` (`hdiutil create -fs APFS`), `P8-FS-2` (R/W APFS & full `diskutil apfs`), `P8-HW-3`/`P8-HW-4` (APFS root/installer targets), modern macOS toolchains (`cp -c`, `ditto`, `NSFileManager`, Homebrew, SwiftPM, Xcode, `git`).

---

## Executive Summary & Architectural Decision

**Unambiguous Recommendation: Option C — Shared Portable C11 `libapfs` Core + Native In-Kernel XNU VFS `apfs.kext` + Userspace Tooling (`newfs_apfs`, `fsck_apfs`, `mount_apfs`, `diskutil apfs`).**

1. **Why FUSE-Only (`mount_apfs` over `EdenFUSE`) Is Structurally Insufficient:**
   - XNU already wires `#462 clonefileat`, `#517 fclonefileat`, and `#518 fs_snapshot` natively into VFS (`VNOP_CLONEFILE`, `VFS_VGET_SNAPDIR`, `VFS_IOCTL` with `VFSIOC_MOUNT_SNAPSHOT` / `VFSIOC_REVERT_SNAPSHOT`, and `getattrlistbulk(FSOPT_LIST_SNAPSHOT)`).
   - `Kernel/Extensions/EdenFUSE/` (`fuse_kernel.h`, `edenfuse_vfs.c:487`) implements only FUSE 7.31 opcodes (`FUSE_LOOKUP`..`FUSE_COPY_FILE_RANGE = 47`), has **zero** `vnop_clonefile`, **zero** `vfs_vget_snapdir`, **zero** `vfs_ioctl`, and advertises neither `VOL_CAP_INT_CLONE` nor `VOL_CAP_INT_SNAPSHOT`.
   - Crucially, `Kernel/xnu/bsd/vfs/vfs_syscalls.c:12971-13009` checks `mp->mnt_devvp` (falling back to `vnode_lookup(f_mntfromname)`) for `KAUTH_VNODE_WRITE_DATA` on snapshot mutations, returning `ENXIO` for synthetic FUSE mounts without a real block device vnode.
   - FUSE cannot boot as rootfs without an initrd daemon, incurs double-caching + context-switch penalties on every 4 KiB metadata/data block instead of using XNU's Unified Buffer Cache (`ubc`), and complicates crash-consistent `F_FULLFSYNC` / `DKIOCSYNCHRONIZE` barriers.
2. **Why a Shared Portable C11 `libapfs` Core (`Libraries/libapfs/`, `MPL-2.0`) Wins:**
   - Writing APFS B-tree mutation, Fletcher-64 checksumming, OMAP lookup/update, Space Manager (`spaceman` / `cib` / `cab` / bitmap) allocation, extent refcounting (`apfs_extentref_tree`), snapshot metadata trees, `decmpfs` decompression, and case-insensitive UTF-8 hashing **once** in freestanding C11 behind a thin `apfs_io_ops_t` + `apfs_mem_ops_t` vtable eliminates drift between the kernel driver and userspace tools.
   - The exact same verified core compiles into:
     - `Kernel/Extensions/apfs/apfs.kext` (in-kernel XNU VFS + UBC + `buf_biowait`/`VNOP_STRATEGY` + `DKIOCSYNCHRONIZE` barriers, native `VNOP_CLONEFILE` & `fs_snapshot_*`),
     - `BSD/sbin/newfs_apfs` and `BSD/sbin/fsck_apfs` (offline creation, deterministic consistency verification, crash-recovery repair),
     - `BSD/sbin/mount_apfs` (thin `mount("apfs", ...)` syscall front-end for `apfs.kext`, preserving an optional `--fuse-ro` diagnostic fallback if needed),
     - Host-side unit/fuzz/crash-cut test harnesses that cross-validate images directly against real macOS `/sbin/fsck_apfs -n`.
3. **Zero-GPL / Zero-LGPL Clean-Room Strategy:**
   - Every known open-source R/W APFS implementation (`linux-apfs-rw`, `apfsprogs`, `apfs-fuse`, `libfsapfs`, `sleuthkit`) is **GPL-2.0**, **LGPL-3.0+**, or **CPL-1.0/IPL-1.0** and is **strictly rejected**.
   - Permissive upstream repos (`blacktop/go-apfs` Apache-2.0, `pomologie/apfs` Apache-2.0, `go-darwin/apfs` BSD-3-Clause) are read-only or Go syscall bindings, unsuitable for direct C11 kernel embedding.
   - EdenOS therefore implements a clean-room `MPL-2.0` C11 `libapfs` directly from Apple's published *Apple File System Reference* (2020-06-22), reusing existing in-tree permissive libraries (`contrib/lzfse`, `Libraries/zlib`, `Libraries/libcompression`, `Libraries/ICU`, `OpenSSL 3.5.10`, `IOStorageFamily`) with **zero duplication**.

---

## 1. Verified EdenOS Codebase Inventory

All paths and line numbers below were verified directly against `/Users/ariya/eden-os/EdenOS`.

### 1.1 Existing APFS Read-Only Driver (`BSD/sbin/mount_apfs/`)
- **`BSD/sbin/mount_apfs/Makefile` (`MPL-2.0`):** Builds `PROG = mount_apfs` from `mount_apfs.c`, installed to `/sbin`, linking `-lfuse -llzfse -lz.1 -lpthread -lSystem` against `Libraries/libfuse/include`, `Libraries/zlib`, and `contrib/lzfse/src`.
- **`BSD/sbin/mount_apfs/mount_apfs.c` (44,207 bytes, FUSE 26 single-threaded `-s -o ro`):**
  - **Already Parsed (Read-Only):**
    - Unaligned-safe LE/BE helpers (`rd_le16/32/64`, `rd_be32`), block I/O via `pread()` (`apfs_pread_all` at `:144`, `apfs_read_block` at `:158`).
    - GPT APFS container partition GUID (`7C3457EF-0000-11AA-AA11-00306543ECAC`) auto-detection plus `-o offset=N,vol=N,fsname=...`.
    - `NXSB` container superblock and checkpoint descriptor scan for highest `xid` (`apfs_open_volume` at `:1033`).
    - Container and volume OMAP B-tree traversal (`apfs_omap_lookup`, max depth 16).
    - `APSB` volume superblock (`vol_xid`, `vol_omap_pa`, `cat_root_oid`, `vol_name`).
    - Catalog B-tree traversal (`cat_traverse_node`, fixed & variable KV) supporting `APFS_TYPE_INODE` (3), `APFS_TYPE_XATTR` (4, inline & dstream up to 64 MiB), `APFS_TYPE_FILE_EXTENT` (8), `APFS_TYPE_DIR_REC` (9, hashed & unhashed keys), and `INO_EXT_TYPE_DSTREAM` (8) xfields.
    - Symlinks (`com.apple.fs.symlink` xattr or dstream) and transparent `com.apple.decmpfs` decompression (types 3/4 zlib, 7/8 LZVN, 11/12 LZFSE, including ResourceFork chunk tables).
    - FUSE callbacks: `apfs_getattr` (`:820`), `apfs_readdir` (`:855`), `apfs_readlink` (`:872`), `apfs_open` (`:900`, rejects `O_WRONLY|O_RDWR|O_CREAT|O_TRUNC` with `-EROFS`), `apfs_read` (`:910`), `apfs_getxattr` (`:941`), `apfs_listxattr` (`:995`), `apfs_statfs` (`:1007`, hardcodes `f_bfree=0, f_bavail=0`), `destroy`.
  - **Missing for R/W & Full APFS Parity:**
    - **Zero Fletcher-64 checksum verification or generation** on `obj_phys_t` blocks (corrupted blocks are silently trusted).
    - **Zero Checkpoint Mapping (`checkpoint_map_phys_t`)**, Space Manager (`spaceman_phys_t`, `cib`, `cab`, free-space bitmaps), or physical block allocator.
    - **Zero B-tree mutation** (insert, delete, update, split, merge, key rebalancing) and zero COW OMAP / XID commit protocol.
    - **Zero `apfs_extentref_tree`** (physical extent refcounting required for O(1) `clonefile(2)` and snapshot-safe block freeing).
    - **Zero `snap_meta_tree`** or `-s <snapshot>` read-only snapshot mounting.
    - **Zero `SIBLING_LINK` / `SIBLING_MAP`** (hardlinks) and zero `DSTREAM_ID` refcounting.
    - **Case-sensitive `strcmp()` only** — no case-insensitive / Unicode normalization-insensitive directory hashing (`apfs_hash_filename`).
    - **Zero write ops** (`write`, `create`, `mkdir`, `unlink`, `rmdir`, `rename`, `setattr`, `setxattr`, `removexattr`, `fsync`) and single global `g_apfs` mutex.

### 1.2 Existing Kernel Filesystem Extensions (`AppleFileSystemDriver`, `hfs`, `EdenFUSE`)
- **`Kernel/Extensions/AppleFileSystemDriver/AppleFileSystemDriver.cpp` (14,316 bytes, `APSL-2.0`):**
  - **NOT a VFS filesystem kext.** It is a legacy `IOService` boot-UUID matcher that listens for `IOMedia` notifications (`Apple_HFS`, `Apple_HFSX`, `Apple_Boot`, `Apple_Recovery`), reads HFS/HFS+ volume UUIDs (`readHFSUUID`), computes v3 MD5 UUIDs, and publishes `boot-uuid-media`. It never calls `vfs_fsadd()` and implements no `vfsops`/`vnops`. (It can optionally be extended later to recognize APFS volume UUIDs for `boot-uuid=` boot-arg matching, or `apfs.kext` can publish `boot-uuid-media` directly.)
- **`Kernel/Extensions/hfs/` (`APSL-2.0`):**
  - Reference model for an in-kernel XNU VFS filesystem kext (`core/`, `fs/`, `Makefile`, `kmod_info.c`, `hfs_encodings/`, `libhfs_metadata/`). Registers via `vfs_fsadd(&vfe, &vfs_handle)` at `Kernel/Extensions/hfs/core/hfs_iokit.cpp:115`.
- **`Kernel/Extensions/EdenFUSE/` (`BSD-2-Clause`) & `Libraries/libfuse/`:**
  - Registers via `vfs_fsadd(&vfe, &g_vfs_table)` at `Kernel/Extensions/EdenFUSE/edenfuse_vfs.c:2004`.
  - `Kernel/Extensions/EdenFUSE/fuse_kernel.h` implements FUSE 7.31 (`FUSE_LOOKUP`..`FUSE_COPY_FILE_RANGE = 47`) with **no** `FUSE_CLONEFILE` or `FUSE_SNAPSHOT_*` opcodes.
  - `Kernel/Extensions/EdenFUSE/edenfuse_vfs.c:487` advertises only `VOL_CAP_INT_ATTRLIST | VOL_CAP_INT_READDIRATTR | VOL_CAP_INT_EXTENDED_ATTR`. Grepping `Kernel/Extensions/EdenFUSE/` yields **0 matches** for `vnop_clonefile`, `VOL_CAP_INT_CLONE`, `VOL_CAP_INT_SNAPSHOT`, and `vfs_ioctl`.

### 1.3 XNU Syscalls, VFS KPI & `copyfile(3)`
XNU (`Kernel/xnu/bsd/`) **already has the complete macOS ABI and VFS dispatch layer wired**:
- **Syscall Table (`Kernel/xnu/bsd/kern/syscalls.master`):**
  - `:733` — `#462 clonefileat(int src_dirfd, user_addr_t src, int dst_dirfd, user_addr_t dst, uint32_t flags)`
  - `:822` — `#517 fclonefileat(int src_fd, int dst_dirfd, user_addr_t dst, uint32_t flags)`
  - `:823` — `#518 fs_snapshot(uint32_t op, int dirfd, user_addr_t name1, user_addr_t name2, user_addr_t data, uint32_t flags)`
- **Headers (`Kernel/xnu/bsd/sys/`):**
  - `clonefile.h:34-38`: `CLONE_NOFOLLOW` (`0x0001`), `CLONE_NOOWNERCOPY` (`0x0002`), `CLONE_ACL` (`0x0004`), `CLONE_NOFOLLOW_ANY` (`0x0008`), `CLONE_RESOLVE_BENEATH` (`0x0010`).
  - `snapshot.h:64-69`: `SNAPSHOT_OP_CREATE` (`0x01`), `SNAPSHOT_OP_DELETE` (`0x02`), `SNAPSHOT_OP_RENAME` (`0x03`), `SNAPSHOT_OP_MOUNT` (`0x04`), `SNAPSHOT_OP_REVERT` (`0x05`), `SNAPSHOT_OP_ROOT` (`0x06`).
  - `attr.h:372-373`: `VOL_CAP_INT_CLONE` (`0x00010000`), `VOL_CAP_INT_SNAPSHOT` (`0x00020000`).
  - `attr.h:269,276-277`: `VOL_CAP_FMT_DECMPFS_COMPRESSION` (`0x00010000`), `VOL_CAP_FMT_64BIT_OBJECT_IDS` (`0x00020000`), `VOL_CAP_FMT_SHARED_SPACE` (`0x00800000`), `VOL_CAP_FMT_VOL_GROUPS` (`0x01000000`).
  - `attr.h:59,472`: `FSOPT_LIST_SNAPSHOT` (`0x00000040`), `ATTR_CMNEXT_CLONEID` (`0x00000100`).
  - `mount.h:779-801`: `VFSIOC_MOUNT_SNAPSHOT`, `VFSIOC_REVERT_SNAPSHOT`, `VFSIOC_ROOT_SNAPSHOT`, `VFSIOC_MOUNT_BYROLE`.
- **VFS Dispatch (`Kernel/xnu/bsd/vfs/`):**
  - `vfs_syscalls.c:7863`: `clonefile_internal()` validates flags, `EEXIST`, `EXDEV`, `EINVAL` (rejects non-reg/lnk/dir or root/mountpoint), runs kauth/MAC checks, calls `VNOP_CLONEFILE(fvp, tdvp, &tvp, cnp, &nva, vnop_flags, ctx)`, and emits `FSE_CLONE` + `FSE_CREATE_*` FSEvents.
  - `kpi_vfs.c:5618-5663`: `VNOP_CLONEFILE` KPI is already compiled and exported to kexts.
  - `vfs_syscalls.c:12440-12680,12953-13040`: `fs_snapshot()` enforces `PRIV_VFS_SNAPSHOT`, checks `mp->mnt_devvp` write auth, verifies `VOL_CAP_INT_SNAPSHOT`, resolves the virtual snapshot directory via `vnode_get_snapdir()` (`VFS_VGET_SNAPDIR`), and dispatches `SNAPSHOT_OP_CREATE` -> `vn_create(snapdvp, ...)`, `SNAPSHOT_OP_DELETE` -> `VNOP_REMOVE(snapdvp, ...)`, `SNAPSHOT_OP_RENAME` -> `VNOP_RENAME(snapdvp, ...)`, `SNAPSHOT_OP_MOUNT` -> `kernel_mount(..., KERNEL_MOUNT_SNAPSHOT)` -> `VFS_IOCTL(VFSIOC_MOUNT_SNAPSHOT)`, `SNAPSHOT_OP_REVERT` -> `VFS_IOCTL(VFSIOC_REVERT_SNAPSHOT)` (fallback `APFSIOC_REVERT_TO_SNAPSHOT`).
- **`copyfile(3)` (`Libraries/Libsystem/copyfile/copyfile.c`):**
  - `:1037,1069`: `copyfile_clone()` **already calls `clonefileat(AT_FDCWD, state->src, AT_FDCWD, state->dst, cloneFlags)`** when `COPYFILE_CLONE` or `COPYFILE_CLONE_FORCE` is passed, automatically falling back to data copy on `ENOTSUP`/`EXDEV` for `COPYFILE_CLONE`. Once `apfs.kext` implements `VNOP_CLONEFILE`, `copyfile(3)`, `cp -c`, `ditto`, and `NSFileManager` gain O(1) COW cloning automatically.

### 1.4 Disk Tooling & In-Tree Reusable Libraries
- **`BSD/usr.sbin/diskutil/diskutil.c`:** Implements only `diskutil apfs list [-plist]` (`:750-878`, `:894`, `:931-932`). Missing: `createContainer`, `addVolume`, `deleteVolume`, `deleteContainer`, `listSnapshots`, `deleteSnapshot`, `resizeContainer`, `eraseVolume`, `changeVolumeRole`.
- **`BSD/sbin/newfs_hfs/` & `BSD/sbin/fsck_hfs/`:** Reference patterns for `/sbin/newfs_*` and `/sbin/fsck_*` CLI layout and Makefiles.
- **`CoreServices/diskarbitrationd/main.c`:** Delegates probing and mounting to `DiskArbitration/DADiskProbe.h` (`da_probe_all_disks` at `:122`, `da_probe_disk_description` at `:277,511`, `da_perform_mount` at `:558`, `da_perform_unmount` at `:582`). Has **0** direct `apfs` or `/sbin/mount_` references in `main.c`; APFS probe/mount integration lives in `DiskArbitration` library helpers and `/sbin/mount_apfs`.
- **In-Tree Reusable Permissive Libraries (Zero-Duplication Rule):**
  - `contrib/lzfse/` (`BSD-3-Clause`) & `Libraries/libcompression/` (`MPL-2.0`): LZFSE and LZVN encode/decode for `com.apple.decmpfs` (types 7/8/11/12).
  - `Libraries/zlib/` (`Zlib`, 1.3.2): deflate/inflate for `com.apple.decmpfs` (types 3/4).
  - `Libraries/ICU/` (`Unicode-3.0`, ICU 78.3): Unicode case folding & NFD/canonical decomposition reference tables (from which we generate a compact, static, freestanding C11 case-folding/normalization lookup table for `libapfs` so `apfs.kext` has zero runtime C++/ICU dependency in kernel space).
  - `tools/build-net-crypto-upstream.sh`: builds `OpenSSL 3.5.10 LTS` (`Apache-2.0`, `libcrypto`) for userspace tools if optional software APFS volume encryption or UUID/CSPRNG helpers are needed.
  - `Kernel/Extensions/IOStorageFamily/` (`APSL-2.0`): `IOGUIDPartitionScheme`, `IOMedia`, `IOMediaBSDClient`, `IOFilterScheme` for block device I/O, GPT partition type `7C3457EF-0000-11AA-AA11-00306543ECAC`, and `DKIOCSYNCHRONIZE` flush barriers.

### 1.5 Cross-Track Zero-Overlap Boundary Matrix (`Docs/fleet/ROADMAP.md`)

| Existing Track | Owned Scope in `ROADMAP.md` | Boundary / Interface with `P8-APFS-1..4` (Zero File Overlap) |
|---|---|---|
| **`P8-FS-1`** (DONE) | `IOVirtIOFS`, `EdenFUSE`, `libfuse` | **Untouched.** `apfs.kext` is a native XNU VFS kext; `EdenFUSE` is not modified. |
| **`P8-FS-2`** | `DiskArbitration`, `diskarbitrationd`, `DiskImageMounter`, `diskutil`, `mount_exfat`, R/O `mount_apfs`, `contrib/lzfse` | `P8-APFS-4` upgrades `BSD/sbin/mount_apfs` (to invoke `mount("apfs", ...)`), extends `diskutil apfs` subcommands, and coordinates with `DiskArbitration` probing only after `P8-FS-2` closes or via a dedicated `diskutil_apfs.c` module. `contrib/lzfse` is reused read-only. |
| **`P8-FS-3`** (DONE) | `fseventsd`, `FSEvents.framework` | **Untouched.** XNU VFS emits `FSE_CLONE` / `FSE_CREATE_*` / `FSE_CONTENT_MODIFIED` automatically when `apfs.kext` executes VNOPs. |
| **`P8-FS-4`** | `libsqlite3` FTS5, `mds`, `lsd`, `Filer`, `Metadata`/`CoreSpotlight` | **Untouched.** Benefits automatically from native APFS xattrs, `ATTR_CMN_FILEID`, and FSEvents. |
| **`P8-BKP-1..4`** | `libedenbackup`, `backupd`, `tmutil` (Tier-1 HFS+ `/.eden-local-snapshots/`) | **Untouched by APFS track.** `P8-BKP-2` already probes `VOL_CAP_INT_SNAPSHOT` / `fs_snapshot_*` and upgrades seamlessly to Tier-2 APFS COW snapshots once `apfs.kext` advertises `VOL_CAP_INT_SNAPSHOT`. |
| **`P8-DMG-1..4`** | `IOEdenDiskImage.kext`, `diskimagesiod`, `DiskImages2`, `hdiutil`, `AppleArchive` | **Untouched by APFS track.** Once `/sbin/newfs_apfs` and `apfs.kext` land, `hdiutil create -fs APFS` can invoke `/sbin/newfs_apfs` cleanly via standard CLI contract. |
| **`P8-SEC-4`** | `IOEdenCrypt.kext` (`IOFilterScheme`, LUKS2, AES-256-XTS), `edencrypt`, `fdesetup` | **Strict separation.** Full-disk encryption remains in `IOEdenCrypt.kext` below the block layer (`IOMedia` -> `IOEdenCrypt` -> `apfs.kext`). APFS track does **not** implement T2/SEP keybags or duplicate LUKS2. |
| **`P8-HW-2..5`** | Bare-metal `NVMe`/`AHCI`/`xHCI`, Live-USB `InstallEdenOS`, `softwareupdated` A/B OTA | **Untouched.** `InstallEdenOS` and `softwareupdated` consume `/sbin/newfs_apfs`, `/sbin/fsck_apfs`, and `fs_snapshot_create` as standard system utilities. |

---

## 2. First-Principles Apple APFS Mechanics & Core Architectural Trade-Off

### 2.1 On-Disk Structures & Crash-Consistent COW Commit Protocol

Every APFS metadata block (default `nx_block_size = 4096` bytes, all fields **little-endian**) begins with `obj_phys_t` (32 bytes):
- `o_cksum` (`uint64_t`): **Fletcher-64 checksum** computed over bytes `[8 .. block_size)` as 32-bit LE words modulo $2^{32}-1$:
  - `sum1 = (sum1 + word) % 0xFFFFFFFF`, `sum2 = (sum2 + sum1) % 0xFFFFFFFF`,
  - `check1 = 0xFFFFFFFF - ((sum1 + sum2) % 0xFFFFFFFF)`, `check2 = 0xFFFFFFFF - ((sum1 + check1) % 0xFFFFFFFF)`,
  - `o_cksum = ((uint64_t)check2 << 32) | check1`.
  - Verification invariant: running Fletcher-64 over the *entire* block `[0 .. block_size)` (including `o_cksum`) yields `(0, 0)` (or `0xFFFFFFFF` mod $2^{32}-1$). Every block read in `libapfs` MUST verify `o_cksum` before parsing; every block written MUST stamp `o_cksum` immediately before writeback.
- `o_oid` (`uint64_t`), `o_xid` (`uint64_t`): Object ID and Transaction ID.
- `o_type` (`uint32_t`, low 16 bits = object type, high 16 bits = storage flags: `OBJ_VIRTUAL = 0x00000000`, `OBJ_EPHEMERAL = 0x80000000`, `OBJ_PHYSICAL = 0x40000000`), `o_subtype` (`uint32_t`).

**Core Container & Volume Hierarchy:**
1. **NX Container Superblock (`nx_superblock_t`, magic `NXSB` `0x4253584E`):** Block 0 holds the initial/backup superblock; the circular **Checkpoint Descriptor Area** (`nx_xp_desc_base`, `nx_xp_desc_blocks`) holds alternating `checkpoint_map_phys_t` (maps ephemeral OIDs -> physical addresses in the Checkpoint Data Area `nx_xp_data_base`) and `nx_superblock_t` checkpoint superblocks. Mounting scans the entire descriptor ring, validates Fletcher-64 on every block, and selects the valid `NXSB` with the **highest `o_xid`** whose referenced checkpoint map(s) also validate.
2. **Object Map (`omap_phys_t`, `OBJECT_TYPE_OMAP`):** A B-tree mapping `(virtual OID, xid) -> (flags, size, paddr)`. Both the container (`nx_omap_oid`, physical) and each volume (`apfs_omap_oid`, physical) have an OMAP. Lookup finds the entry with matching `ok_oid` and the **largest `ok_xid <= target_xid`** — this is the exact mechanism that makes O(1) snapshots possible (a snapshot simply pins a historical `xid` so old OMAP mappings are preserved instead of overwritten).
3. **Space Manager (`spaceman_phys_t`, ephemeral OID `nx_spaceman_oid`):** Tracks physical block allocation via a 2-level hierarchy:
   - **Chunk Info Block (`cib`, `chunk_info_block_t`)** arrays referenced by **Chunk Address Blocks (`cab`)** (or directly from `spaceman_device_t` for containers $\le$ a few hundred GiB).
   - Each `chunk_info_t` describes a fixed chunk of physical blocks (typically 32,768 blocks = 128 MiB per 4 KiB bitmap block) with `ci_xid`, `ci_addr`, `ci_block_count`, `ci_free_count`, and `ci_bitmap_addr`.
   - **Free Queue B-trees (`spaceman_free_queue_t`):** Blocks freed during transaction `T` are queued with `sfq_xid = T` and NOT returned to the allocation bitmap until transaction `T` is committed and no longer referenced by the previous checkpoint (preventing crash-time overwrite of live checkpoint blocks!).
4. **Volume Superblock (`apfs_superblock_t`, magic `APSB` `0x42535041`, virtual OID in `nx_fs_oid[i]`):** Stores `apfs_omap_oid`, `apfs_root_tree_oid` (virtual), `apfs_extentref_tree_oid` (physical), `apfs_snap_meta_tree_oid` (physical), `apfs_next_obj_id`, `apfs_volname`, `apfs_fs_flags` (`APFS_FS_UNENCRYPTED`, `APFS_FS_CASE_INSENSITIVE` / `APFS_FS_NORMALIZATION_INSENSITIVE`), `apfs_incompatible_features`, `apfs_vol_uuid`, `apfs_role`, and `apfs_num_snapshots`.
5. **Filesystem Catalog B-tree (`apfs_root_tree_oid`, virtual):** Variable-key/variable-value B-tree keyed by `(obj_id_and_type)` (60-bit `obj_id` + 4-bit `j_obj_types`):
   - `APFS_TYPE_INODE` (3): POSIX metadata + variable-length `xf_blob_t` extended fields (`INO_EXT_TYPE_NAME`, `INO_EXT_TYPE_DSTREAM`, `INO_EXT_TYPE_SPARSE_BYTES`, `INO_EXT_TYPE_DOCUMENT_ID`, `INO_EXT_TYPE_RDEV`).
   - `APFS_TYPE_XATTR` (4): Inline (`XATTR_DATA_EMBEDDED`) or extent-backed (`XATTR_DATA_STREAM`) extended attributes, including `com.apple.decmpfs` and `com.apple.ResourceFork`.
   - `APFS_TYPE_SIBLING_LINK` (5) & `APFS_TYPE_SIBLING_MAP` (12): Hardlink support (directory entry points to `inode_id`; sibling records map `sibling_id <-> parent_id + name`).
   - `APFS_TYPE_DSTREAM_ID` (6): Reference count for shared data streams (`private_id`).
   - `APFS_TYPE_FILE_EXTENT` (8): Maps `(private_id, logical_addr) -> (length_and_flags, phys_block_num, crypto_id)`.
   - `APFS_TYPE_DIR_REC` (9): Maps `(parent_id, name_len_and_hash, name[]) -> (file_id, date_added, flags)`. On case-insensitive volumes, the 22-bit hash in `name_len_and_hash` is `CRC32C` (polynomial `0x82F63B78`) over the UTF-32 codepoints produced by APFS's Unicode case-folding + NFD normalization (`apfs_hash_filename`).
6. **Extent Reference Tree (`apfs_extentref_tree_oid`, physical B-tree):** Keyed by `phys_block_num`, value `j_phys_ext_val_t` (`len_and_kind`, `owning_obj_id`, `refcnt`). When `clonefile(2)` clones a file, it creates a new inode and copies the `FILE_EXTENT` records pointing to the **same `phys_block_num`**, incrementing `refcnt` in `apfs_extentref_tree` (O(extents) metadata work, O(0) data copy). On write to a shared extent (`refcnt > 1`), COW allocates new physical blocks, decrements the old extent's `refcnt`, and updates the writer's `FILE_EXTENT` record.
7. **Snapshot Metadata Tree (`apfs_snap_meta_tree_oid`, physical B-tree):** Stores `APFS_TYPE_SNAP_METADATA` (1, keyed by snapshot `xid` -> `j_snap_metadata_val_t` containing `extentref_tree_oid`, `sblock_oid`, `create_time`, `change_time`, `inum`, `extentref_tree_type`, `flags`, `name`) and `APFS_TYPE_SNAP_NAME` (2, keyed by snapshot name -> `snap_xid`).

**Exact Crash-Consistent COW Transaction Commit Protocol:**
```
1. Acquire container tx_lock; start transaction xid = nx_next_xid.
2. All dirty file data blocks -> allocate fresh physical blocks from spaceman (never overwriting blocks belonging to xid - 1); write data blocks + update FILE_EXTENT & extentref_tree.
3. For each modified B-tree leaf -> COW bottom-up to root:
   - Allocate new physical block for modified node; set o_xid = xid; stamp Fletcher-64.
   - Update parent's child pointer (physical paddr for physical trees; virtual OID in OMAP for virtual trees).
   - For virtual nodes: insert (oid, xid) -> new_paddr into volume OMAP (if snapshot pins old xid, keep old OMAP entry; otherwise delete old OMAP entry and enqueue old paddr into spaceman free queue for xid).
4. Write updated APSB (new virtual block in container OMAP), updated extentref_tree & snap_meta_tree roots, updated OMAPs, and updated Space Manager (ephemeral blocks in Checkpoint Data Area).
5. Issue storage write barrier / flush (DKIOCSYNCHRONIZE / F_FULLFSYNC) so ALL data, B-trees, OMAPs, and Checkpoint Data blocks are durable on media.
6. Write new checkpoint_map_phys_t + new nx_superblock_t (o_xid = xid, nx_next_xid = xid + 1) to the next slot in the circular Checkpoint Descriptor Area; stamp Fletcher-64.
7. Issue second storage write barrier / flush.
8. Only AFTER step 7 succeeds: drain prior-xid free queue entries back into spaceman bitmaps for future transactions.
```
**Crash Recovery Invariant:** A power cut at *any* byte before step 7 leaves the previous checkpoint's `NXSB`, OMAPs, B-trees, and data blocks 100% untouched. On next mount (or `fsck_apfs`), scanning the Checkpoint Descriptor Area discards any partially written `NXSB` (Fletcher-64 mismatch) and mounts the previous valid `xid` cleanly with zero journal replay required.

---

### 2.2 Core Architecture Trade-Off: In-Kernel `apfs.kext` vs. Userspace R/W `mount_apfs` vs. Shared Core

| Dimension | Option A: Pure In-Kernel `apfs.kext` | Option B: Userspace R/W `mount_apfs` (EdenFUSE) | **Option C (RECOMMENDED): Shared C11 `libapfs` Core + Native `apfs.kext` + Userspace Tools** |
|---|---|---|---|
| **Native `clonefile(2)` & `fs_snapshot_*`** | Full native XNU KPI (`VNOP_CLONEFILE`, `VFS_VGET_SNAPDIR`, `VFS_IOCTL`). | **Broken without major EdenFUSE protocol rewrite:** FUSE 7.31 lacks clone/snapshot opcodes; `vfs_syscalls.c:12971` rejects non-devvp mounts with `ENXIO`. | **Full native XNU KPI** via `apfs.kext`, zero hacks to `EdenFUSE`. |
| **Page Cache & Throughput** | Direct XNU `ubc` page cache, zero-copy `mmap`, `cluster_read`/`cluster_write`. | Double-buffered (kernel VFS -> `/dev/fuse` -> userspace -> block dev); severe latency on metadata-heavy builds (`git`, `SwiftPM`). | **Direct XNU `ubc` page cache** + native `cluster_io`. |
| **Rootfs / Installer Boot** | Yes (`vfs_mountroot` capable, `VFC_VFSLOCALARGS`). | No (requires userspace FUSE daemon & initrd). | **Yes**, unblocks APFS root volume in `P8-HW-3`/`P8-HW-4`. |
| **Code Reuse with `newfs_apfs` / `fsck_apfs`** | Risks code duplication between kernel and `/sbin` tools. | Shares parser with `mount_apfs`, still needs `newfs_apfs`/`fsck_apfs`. | **100% single source of truth:** freestanding C11 `libapfs` compiled into `apfs.kext`, `newfs_apfs`, `fsck_apfs`, and host fuzzers. |
| **Testing & Crash Isolation** | Kernel bugs panic guest if untested. | Crashes isolated to daemon process. | **Best of both:** 90% of APFS logic (`libapfs` B-trees, OMAP, spaceman, COW, refcounts) is unit-tested, fuzzed (ASan/UBSan), and power-cut-tested in userspace on host macOS *before* running in `apfs.kext`. |
| **Kernel Attack Surface** | ~4–5k LOC in kernel. | Minimal kernel change, but unviable ABI. | Thin ~1.5k LOC VFS glue (`apfs.kext`) + ~3.5k LOC pure, bounds-checked, fuzz-hardened `libapfs` core. |

**Architecture Diagram (Option C):**
```
Userspace:  newfs_apfs   fsck_apfs   mount_apfs (thin mount(2) CLI)   diskutil apfs
                \            |                 |                          /
                 \           |                 v (mount("apfs", ...))    / (DA + fs_snapshot + mount)
                  +----> [ Libraries/libapfs (Freestanding C11, MPL-2.0) ] <----+
                         (Fletcher-64, NXSB/APSB, OMAP, B-tree R/W, Spaceman,
                          ExtentRef, SnapMeta, decmpfs, UTF-8 Case/Norm Hash)
                                               ^
                                               | (compiled into kext with kernel I/O & lock ops)
Kernel (XNU):                    [ Kernel/Extensions/apfs/apfs.kext ]
                                 - vfs_fsadd("apfs", VFC_VFSLOCALARGS | VFC_VFSNATIVEXATTR)
                                 - VFS ops: mount, unmount, root, getattr, sync, vget_snapdir, ioctl
                                 - VNOPs: lookup, open, read/write (UBC), create, mkdir, remove,
                                          rename, symlink, link, getxattr/setxattr, clonefile
                                 - Block I/O: buf_biowait / VNOP_STRATEGY + DKIOCSYNCHRONIZE
```

---

### 2.3 `clonefile(2)`, `COPYFILE_CLONE` & `fs_snapshot_*` Semantics

1. **`clonefile(2)` / `clonefileat(2)` / `fclonefileat(2)` (`Kernel/xnu/bsd/vfs/vfs_syscalls.c:7737-7967`):**
   - **Pre-checks handled by XNU VFS:** Flag validation (`CLONE_NOFOLLOW`, `CLONE_NOOWNERCOPY`, `CLONE_ACL`, `CLONE_NOFOLLOW_ANY`, `CLONE_RESOLVE_BENEATH`), `EEXIST` if destination exists, `EXDEV` if `src` and `dst` are on different mounts, `EINVAL` for non-`VREG`/`VLNK`/`VDIR` or root/mountpoint directories, kauth & MAC authorization, and `FSE_CLONE` + `FSE_CREATE_*` FSEvents.
   - **Required `apfs_vnop_clonefile` behavior:**
     - Inside a single COW transaction: allocate new `inode_id` (and new `private_id` for the cloned file's dstream), duplicate inode attributes (applying `va_uid`/`va_gid`/`va_mode`/`va_flags` from `nva` per `VNODE_CLONEFILE_NOOWNERCOPY`), duplicate inline/dstream xattrs (including `com.apple.decmpfs` and `com.apple.ResourceFork`), insert `DIR_REC` in `tdvp`, and for each `FILE_EXTENT` of `src`, insert an identical `FILE_EXTENT` under `dst`'s `private_id` and increment `refcnt` in `apfs_extentref_tree`.
     - For `VDIR` cloning (supported by macOS APFS): recursively clone child entries within the same volume (bounded depth + loop guard) or return `ENOTSUP` only if unsupported; **we specify full `VREG`/`VLNK` + `VDIR` cloning** so `cp -c -R` and `NSFileManager.copyItem` work identically to macOS.
     - Expose `VOL_CAP_INT_CLONE` in `apfs_vfs_getattr` and `ATTR_CMNEXT_CLONEID` (`sys/attr.h:472`) returning the shared dstream `private_id` (or `inode_id` when uncloned).
   - **Consumers unblocked automatically:** `copyfile(3)` (`Libraries/Libsystem/copyfile/copyfile.c:1069`), `cp -c`, `ditto`, `NSFileManager`, Homebrew, SwiftPM, `git`.

2. **`fs_snapshot_*` (`Kernel/xnu/bsd/vfs/vfs_syscalls.c:12440-13040`):**
   - `apfs_vfs_getattr` advertises `VOL_CAP_INT_SNAPSHOT` (`sys/attr.h:373`).
   - `apfs_vfs_vget_snapdir(mp, &sdvp, ctx)` returns a cached virtual directory vnode (`VDIR`, `VSYSTEM`) representing the volume's `apfs_snap_meta_tree`.
   - `fs_snapshot_create(dirfd, name, flags)` -> `vn_create(snapdvp, ...)`:
     - Flushes all dirty UBC pages (`vflush` dirty data), commits the current transaction `xid`, inserts `APFS_TYPE_SNAP_METADATA` (recording current `apfs_root_tree` / `apfs_omap` state at `snap_xid`, `sblock_oid`, `create_time`, `name`) and `APFS_TYPE_SNAP_NAME` into `apfs_snap_meta_tree`, increments `apfs_num_snapshots`, and commits the new checkpoint. Future mutations preserve OMAP entries with `ok_xid <= snap_xid`.
   - `fs_snapshot_list(dirfd, attrlist, buf, bufsize, flags)` -> `getattrlistbulk(FSOPT_LIST_SNAPSHOT)` -> `VNOP_READDIRATTR` on `snapdvp`: enumerates `APFS_TYPE_SNAP_METADATA` entries returning `ATTR_CMN_NAME`, `ATTR_CMN_OBJID` (`snap_xid`), `ATTR_CMN_CRTIME`, `ATTR_CMN_MODTIME`.
   - `fs_snapshot_delete(dirfd, name, flags)` -> `VNOP_REMOVE(snapdvp, ...)`: removes `SNAP_NAME` & `SNAP_METADATA`, decrements `apfs_num_snapshots`, and reclaims physical blocks/OMAP entries that were pinned solely by the deleted `snap_xid` (checking adjacent surviving snapshots' XID ranges). Returns `EBUSY` if snapshot is currently mounted, `ENOENT` if absent.
   - `fs_snapshot_rename(dirfd, old, new, flags)` -> `VNOP_RENAME(snapdvp, ...)`: atomically updates `SNAP_NAME` and `SNAP_METADATA.name`.
   - `fs_snapshot_mount(dirfd, dir, snap, flags)` -> `VFS_IOCTL(mp, VFSIOC_MOUNT_SNAPSHOT, ...)`: creates a **read-only** (`MNT_RDONLY`) mount sharing the parent container's `nx_ctx` but pinning all OMAP lookups to `target_xid = snap_xid`.
   - `fs_snapshot_revert(dirfd, name, flags)` -> `VFS_IOCTL(mp, VFSIOC_REVERT_SNAPSHOT, ...)`: records `apfs_revert_to_xid = snap_xid` (or rolls back the volume's root tree to `snap_xid` on remount) and invalidates vnode/UBC caches.
   - **Seamless `P8-BKP-2` Upgrade:** `backupd` and `tmutil localsnapshots` already gate on `VOL_CAP_INT_SNAPSHOT` / `fs_snapshot_create`; once `apfs.kext` lands, `tmutil localsnapshot` automatically switches from Tier-1 HFS+ `/.eden-local-snapshots/` dedup copies to instant O(1) Tier-2 APFS COW snapshots (`com.apple.TimeMachine.<timestamp>.local`).

---

### 2.4 CLI & Tooling Contracts

1. **`newfs_apfs(8)` (`/sbin/newfs_apfs`):**
   - Flags: `-v <volname>` (default `Untitled`), `-e` (case-sensitive; default is case-insensitive + normalization-insensitive, matching macOS), `-s <size>` (container size for file-backed images), `-i` (container-only without initial volume, or `-A` add volume to existing container), `-C` (create new container), `-o <options>` (`nx-blocksize=4096`, `role=none|system|data|vm|preboot|recovery`).
   - Writes valid `NXSB` (block 0 + checkpoint descriptor ring), initial `checkpoint_map_phys_t`, `spaceman_phys_t` (`cib` + bitmaps marking metadata blocks allocated), container OMAP, `APSB`, volume OMAP, empty root catalog B-tree (root directory inode `ROOT_DIR_INO_NUM = 2`, parent `1`), empty `extentref_tree`, and empty `snap_meta_tree`, all with valid Fletcher-64 checksums.
2. **`fsck_apfs(8)` (`/sbin/fsck_apfs`):**
   - Flags: `-n` (verify read-only, never modify), `-y` (auto-repair), `-q` (quick superblock/checkpoint check, exit 0 if clean), `-l` (live read-only check on mounted volume), `-o` (overallocation check), `-S` (skip snapshot checks).
   - Verification passes: (1) Container `NXSB` & checkpoint ring Fletcher-64 + highest valid `xid`; (2) Checkpoint map & Space Manager bitmap consistency (no double-allocation, no leaked blocks); (3) Container & Volume OMAP B-tree structural + key-order checks; (4) Catalog B-tree inode/dirent/xattr/extent/dstream cross-checks (`nlink`, `size`, `private_id` refcounts); (5) `extentref_tree` physical extent refcount reconciliation against live catalog + snapshots; (6) `snap_meta_tree` integrity.
   - Exit codes: `0` clean, `8` corrupt/repairable (`-n`), `65`/`66` container/volume fatal error (matching macOS `fsck_apfs`).
3. **`mount_apfs(8)` (`/sbin/mount_apfs`):**
   - Flags: `-o rw|ro|noatime|nobrowse|nosuid|nodev`, `-s <snapshot>` (mount named snapshot read-only via `fs_snapshot_mount` / `APFS_MOUNT_SNAPSHOT`), `-v <vol_index|vol_name>` (select volume in multi-volume container).
   - Invokes `mount("apfs", mntpoint, mntflags, &apfs_mount_args)` to mount via `apfs.kext`.
4. **`diskutil apfs` (`BSD/usr.sbin/diskutil/`):**
   - Retains `list [-plist]` and adds:
     - `createContainer <diskSlice>` (sets GPT type `7C3457EF-0000-11AA-AA11-00306543ECAC` + runs `newfs_apfs -C`),
     - `addVolume <container> APFS[X] <name> [-role R] [-quota Q] [-reserve R]` (allocates new `APSB` in container's `nx_fs_oid[]`),
     - `deleteVolume <vol>` (unmounts, frees volume trees & OMAP via spaceman, clears `nx_fs_oid[]` slot),
     - `deleteContainer <container>` (unmounts all volumes, zeroes `NXSB`),
     - `listSnapshots <vol> [-plist]` (via `fs_snapshot_list`),
     - `deleteSnapshot <vol> -xid <xid> | -name <name>` (via `fs_snapshot_delete`),
     - `resizeContainer <container> <size|0>` (updates `nx_block_count` and extends/shrinks `spaceman` `cib` chunks),
     - `eraseVolume` / `changeVolumeRole`.

---

### 2.5 FREEDOM Policy & Encryption Boundary

- **Zero Apple Lock-In:** EdenOS APFS **explicitly omits** Apple Secure Boot, Sealed System Volume (SSV) cryptographic root-hash lockdown (`APFS_FS_SEALED_VOLUME` is readable if encountered on external macOS media, never enforced to lock users out of their own OS), T2/SEP hardware keybags, and iCloud Keychain escrow.
- **Encryption Boundary (`P8-SEC-4`):**
  - Full-disk / volume encryption in EdenOS is owned by **`P8-SEC-4` (`IOEdenCrypt.kext` `IOFilterScheme` LUKS2 AES-256-XTS + `fdesetup` / `edencrypt`)** sitting transparently below `apfs.kext`.
  - APFS volumes created by EdenOS default to `APFS_FS_UNENCRYPTED` on top of either raw `IOMedia` or `IOEdenCrypt` unlocked virtual media.
  - Optional future software-only APFS per-volume AES-XTS keybag decryption (for reading external macOS FileVault drives using user-supplied passphrase/PRK via in-tree `OpenSSL 3.5.10`) is explicitly deferred as a non-blocking follow-on, keeping `P8-APFS-1..4` focused on rock-solid unencrypted R/W APFS, COW clones, and snapshots.

---

## 3. Upstream-First & Strictly Zero-GPL / Zero-LGPL License Audit

### 3.1 Rejected Copyleft / Weak-Copyleft Repositories (STRICTLY FORBIDDEN)

| Repository | Exact URL | License (SPDX) | Capabilities | Verdict |
|---|---|---|---|---|
| **`linux-apfs-rw`** | `https://github.com/linux-apfs/linux-apfs-rw` | `GPL-2.0-only` | Linux kernel module with experimental R/W | **REJECT** — GPL-2.0 copyleft incompatible with EdenOS (`MPL-2.0`/`APSL-2.0`/`BSD`) kernel & userspace. |
| **`apfsprogs`** | `https://github.com/linux-apfs/apfsprogs` | `GPL-2.0-only` | `mkapfs`, `apfsck`, `apfs-snap` | **REJECT** — GPL-2.0 copyleft. |
| **`apfs-fuse`** | `https://github.com/sgan81/apfs-fuse` | `GPL-2.0-only` | Read-only C++ FUSE driver | **REJECT** — GPL-2.0 copyleft (and read-only). |
| **`libfsapfs`** | `https://github.com/libyal/libfsapfs` | `LGPL-3.0-or-later` | Read-only C library | **REJECT** — LGPL-3.0+ forbidden by EdenOS Zero-GPL/Zero-LGPL policy (and read-only, no snapshots). |
| **`sleuthkit` / `sleuthkit-APFS`** | `https://github.com/sleuthkit/sleuthkit` | `CPL-1.0` / `IPL-1.0` / `GPL-2.0-or-later` | Forensic read-only APFS parser | **REJECT** — CPL/IPL/GPL incompatible + forensic read-only only. |

### 3.2 Audited Permissive Upstream Repositories

| Repository | Exact URL | License (SPDX) | Language & Maturity | Suitability for EdenOS |
|---|---|---|---|---|
| **`blacktop/go-apfs`** | `https://github.com/blacktop/go-apfs` | `Apache-2.0` | Pure Go, actively maintained (`v1.0.37`), R/O parser (spec 2020-06-22, `decmpfs`, sealed volumes) | **Reference/Test Oracle Only** — Read-only Go; cannot embed in C11 XNU kext. Useful as an independent read-only cross-check tool if desired. |
| **`pomologie/apfs`** | `https://github.com/pomologie/apfs` | `Apache-2.0` | Rust (`no_std`), early-stage R/O reader (NXSB, checkpoint maps, Fletcher-64, basic reads) | **Not Suitable** — Read-only, Rust toolchain not used in XNU kext build, early stage. |
| **`go-darwin/apfs`** | `https://github.com/go-darwin/apfs` | `BSD-3-Clause` | Go syscall wrappers (`clonefile`) | **Not Suitable** — Userspace Go wrappers only, no filesystem implementation. |
| **FreeBSD / NetBSD / Haiku / PureDarwin** | N/A | N/A | No production permissive R/W APFS kernel driver exists in any BSD/Haiku/PureDarwin tree. | Confirms clean-room `MPL-2.0` C11 `libapfs` is the only viable permissive path. |

### 3.3 Zero-Duplication Reuse of In-Tree Permissive Libraries
- **Decompression (`com.apple.decmpfs`):** Link directly against `contrib/lzfse/` (`BSD-3-Clause`) and `Libraries/zlib/` (`Zlib` 1.3.2) in userspace, and compile the existing in-tree `lzfse`/`lzvn` and `zlib` inflate sources (no duplicate vendoring) into `apfs.kext` (or share XNU's built-in `libkern/zlib`).
- **Unicode Case-Folding / Normalization:** Generate a compact static C11 table at build time (or pre-generated checked-in header) from `Libraries/ICU/` (`Unicode-3.0`) Unicode 9.0/15.x `CaseFolding.txt` + NFD decomposition tables matching Apple's APFS `apfs_hash_filename` spec — zero C++/ICU runtime in kernel.
- **Crypto / UUIDs:** Reuse `OpenSSL 3.5.10 LTS` (`Apache-2.0`, `tools/build-net-crypto-upstream.sh`) or XNU `uuid_generate()` — zero custom crypto primitives.
- **Storage Stack:** Reuse `Kernel/Extensions/IOStorageFamily/` (`APSL-2.0`) directly for GPT + `IOMedia` + `DKIOCSYNCHRONIZE`.

---

## 4. Dual-Arch (`arm64` HVF + `amd64` TCG) Invariants & 4 Disjoint Work Packages

### 4.1 Dual-Arch Correctness, Fuzzing & Bidirectional Interop Invariants
1. **Endianness & Strict Alignment (`arm64` + `amd64`):**
   - All on-disk APFS structs MUST be read/written exclusively through inline unaligned-safe LE accessors (`apfs_rd_le16/32/64`, `apfs_wr_le16/32/64`) or `memcpy`-based decoders — never cast raw `uint8_t *` B-tree KV offsets to `uint64_t *` (prevents `arm64` alignment faults on variable-length KV payloads and UB under UBSan).
   - Static assertions (`_Static_assert`) on every APFS on-disk struct size (`sizeof(obj_phys_t) == 32`, `sizeof(nx_superblock_t) == 1384`, `sizeof(apfs_superblock_t) == 992`, etc.).
2. **Compiler & Kernel Safety (`amd64` TCG + `arm64` HVF):**
   - `apfs.kext` MUST compile with `-mno-avx -mno-avx2 -mno-sse -mno-sse2` (amd64) and `-mgeneral-regs-only` (arm64) so no floating-point/SIMD registers are touched in kernel context.
   - Zero recursion in kernel B-tree traversal (explicit fixed-depth stack `APFS_BTREE_MAX_DEPTH = 16`, preventing XNU 16 KiB kernel stack overflow).
3. **Deterministic Crash-Consistency & Fuzz Gate:**
   - Userspace fault-injection block device (`apfs_fault_bdev`) simulates power loss after every $k$-th block write (before barrier 1, between barrier 1 & barrier 2, and during `NXSB` write) across 1,000+ randomized file/dir/clone/snapshot ops, verifying `fsck_apfs -n` passes with `0` errors on every single cut point.
   - LibFuzzer / corpus test on malformed `NXSB`, OMAP, and catalog B-tree images under ASan + UBSan (`0` crashes, `0` OOB reads).
4. **Bidirectional Host macOS <-> EdenOS Interoperability Gate (NON-NEGOTIABLE):**
   - **EdenOS -> macOS:** Create an APFS image with EdenOS `newfs_apfs`, mount R/W inside both `arm64` HVF and `amd64` TCG QEMU guests, create files/dirs/xattrs/symlinks/hardlinks, run `cp -c` (`clonefile`), create/delete/rename `fs_snapshot_*` snapshots, unmount, export image to host Mac -> **MUST pass real host macOS `/sbin/fsck_apfs -n` with exit code 0 AND mount cleanly via `hdiutil attach` on host macOS with identical SHA-256 checksums!**
   - **macOS -> EdenOS:** Create & populate an APFS DMG/image on host macOS (`diskutil apfs` + `cp -c` + `tmutil` / `fs_snapshot_create` + `ditto --hfsCompression` LZFSE/LZVN/zlib files) -> attach to both `arm64` HVF and `amd64` TCG EdenOS guests -> **MUST mount R/W via `apfs.kext`, read compressed files, clone, create a new snapshot, pass EdenOS `fsck_apfs -n`, and still pass host macOS `/sbin/fsck_apfs -n` afterward!**

### 4.2 Four Strictly File-Disjoint Work Packages (`P8-APFS-1` .. `P8-APFS-4`)

| WP | Title & Scope | Strictly Owned File Paths (Zero Overlap) | Dependencies | Dual-Arch Verification Gate |
|---|---|---|---|---|
| **`P8-APFS-1`** | **Portable Freestanding C11 `libapfs` Core (`MPL-2.0`)** — Fletcher-64, `NXSB`/`APSB`, checkpoint ring & `checkpoint_map`, OMAP B-tree R/W, Space Manager (`spaceman`/`cib`/`cab`/bitmaps/free-queue), Catalog B-tree R/W (inodes, dirents, extents, xattrs, hardlinks, dstreams), `extentref_tree` refcounting, `snap_meta_tree`, `decmpfs` (reusing `lzfse`/`zlib`), UTF-8 case/norm hashing (`CRC32C`), COW commit engine, + host unit/fuzz/power-cut test suite. | `Libraries/libapfs/` (`include/apfs/*.h`, `src/*.c`, `Makefile`, `tests/*.c`) | None | Host macOS + EdenOS `arm64` & `amd64` unit tests, ASan/UBSan fuzz suite, 1,000-cut power-loss harness: `FAILS=0`, `0` leaks/UB. |
| **`P8-APFS-2`** | **Userspace Offline Tools: `newfs_apfs(8)` & `fsck_apfs(8)`** — Container/volume formatter (`-v`, `-e`, `-s`, `-i`, `-C`, `-o`) and full 6-pass verifier/repair tool (`-n`, `-y`, `-q`, `-l`, `-o`, `-S`) linked against `Libraries/libapfs`. | `BSD/sbin/newfs_apfs/` (`newfs_apfs.c`, `Makefile`, `newfs_apfs.8`), `BSD/sbin/fsck_apfs/` (`fsck_apfs.c`, `Makefile`, `fsck_apfs.8`) | `P8-APFS-1` | Images created by EdenOS `newfs_apfs` pass **host macOS `/sbin/fsck_apfs -n`** (`rc=0`) and mount on host macOS; EdenOS `fsck_apfs -n` passes on host-macOS-created APFS images and detects/repairs injected corruption (`FAILS=0`, `arm64` + `amd64`). |
| **`P8-APFS-3`** | **Native In-Kernel XNU VFS `apfs.kext`** — Full R/W XNU filesystem kext (`vfs_fsadd("apfs")`, UBC page cache, `cluster_read`/`cluster_write`, `DKIOCSYNCHRONIZE` COW barriers, `VNOP_CLONEFILE` + `ATTR_CMNEXT_CLONEID`, `VFS_VGET_SNAPDIR` + `VFSIOC_MOUNT_SNAPSHOT` + `VFSIOC_REVERT_SNAPSHOT`, `VOL_CAP_INT_CLONE \| VOL_CAP_INT_SNAPSHOT`, `decmpfs` reads, kext build integration). | `Kernel/Extensions/apfs/` (`apfs_vfs.c`, `apfs_vnops.c`, `apfs_clone.c`, `apfs_snapshot.c`, `apfs_bio.c`, `kmod_info.c`, `Info.plist`, `Makefile`) | `P8-APFS-1` | Boot both `arm64` HVF & `amd64` TCG QEMU guests: R/W mount, POSIX suite, `clonefile(2)` / `cp -c` / `COPYFILE_CLONE`, `fs_snapshot_create`/`list`/`rename`/`mount`/`revert`/`delete`, bidirectional host macOS `/sbin/fsck_apfs -n` check: `FAILS=0`, `0` panics, `0` corpses. |
| **`P8-APFS-4`** | **CLI & Ecosystem Integration: `mount_apfs(8)` + `diskutil apfs` + `P8-BKP-2`/`P8-DMG-2` Verification** — Switch `/sbin/mount_apfs` to `mount("apfs", ...)` (supporting `-o rw|ro`, `-s <snap>`, `-v <vol>`), add modular `diskutil apfs` subcommands (`createContainer`, `addVolume`, `deleteVolume`, `deleteContainer`, `listSnapshots`, `deleteSnapshot`, `resizeContainer`, `-plist`), and run end-to-end Tier-2 `tmutil localsnapshot` + `hdiutil create -fs APFS` integration gates. | `BSD/sbin/mount_apfs/` (`mount_apfs.c`, `Makefile`), `BSD/usr.sbin/diskutil/diskutil_apfs.c` (+ minimal dispatch hook in `diskutil.c`), `tests/apfs_e2e_test.sh` | `P8-APFS-2`, `P8-APFS-3` | Dual-arch (`arm64` HVF + `amd64` TCG) E2E gate: `diskutil apfs createContainer/addVolume/listSnapshots/deleteSnapshot/resizeContainer`, `tmutil localsnapshot` on APFS (Tier-2 COW), `hdiutil create -fs APFS`, bidirectional macOS interop: `FAILS=0`, `0` panics/corpses. |

---

## 5. Open Architectural Questions for Director Review

1. **Multi-Volume Container Sharing (`nx_fs_oid[]`) in `P8-APFS-3`:** Should `P8-APFS-3` support mounting multiple volumes from the **same** APFS container simultaneously (shared in-kernel `apfs_container_t` refcounted across `mount_t` instances with a container-wide COW transaction lock), or start with 1 mounted volume per container in `P8-APFS-3` and enable concurrent multi-volume mounts in `P8-APFS-4`? *(Recommendation: design `apfs_container_t` as refcounted from day 1 in `P8-APFS-3` — it is only ~150 LOC and is required for APFS System + Data + VM volume groups and `diskutil apfs addVolume`.)*
2. **Directory Cloning (`clonefile` on `VDIR`):** macOS APFS supports cloning entire directories atomically (within the same volume). Should `P8-APFS-3` implement bounded recursive `VDIR` cloning immediately, or ship `VREG`/`VLNK` cloning first and add `VDIR` cloning in `P8-APFS-4`? *(Recommendation: ship `VREG`+`VLNK`+`VDIR` in `P8-APFS-3` since `libapfs` already owns the catalog B-tree transaction and `NSFileManager` / `cp -c -R` rely on directory cloning.)*
3. **Fallback R/O FUSE Mode in `mount_apfs`:** Once `apfs.kext` lands in `P8-APFS-3`, should `BSD/sbin/mount_apfs` drop its legacy FUSE 26 codepath completely (shrinking `/sbin/mount_apfs` to a ~300 LOC `mount(2)` wrapper like `mount_hfs`) or retain a `--fuse-ro` diagnostic flag? *(Recommendation: drop the 44 KB FUSE parser from `mount_apfs` once `P8-APFS-3` passes dual-arch gates to eliminate duplicate code.)*
4. **Root-on-APFS Boot Timeline:** `P8-APFS-1..4` delivers full R/W APFS + `newfs_apfs` + `fsck_apfs` + `clonefile` + `fs_snapshot_*` for data volumes, DMGs, and external drives. Wiring XNU `vfs_mountroot` + `InstallEdenOS` (`P8-HW-3`) to boot `/` from APFS should remain a separate follow-on gate inside `P8-HW-3`/`P8-HW-4` after `P8-APFS-4` is green.
