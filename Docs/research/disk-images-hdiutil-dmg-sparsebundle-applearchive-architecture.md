<!-- SPDX-License-Identifier: MPL-2.0 -->
# Research Track #38: macOS Disk Images (`hdiutil`, `DiskImages2` / `diskimagesiod`, UDIF `.dmg`, `.sparseimage` / `.sparsebundle`, Encrypted `.dmg`, `DiskImageMounter.app`) & `AppleArchive` (`aa`) Architecture

**Status:** Research & Architecture Proposal (Read-Only Analysis)  
**Target Repository:** `/Users/ariya/eden-os/EdenOS`  
**Scope:** End-to-end architecture for macOS-compatible virtual block disk images, `hdiutil(1)`, `DiskImages2` + `IOEdenDiskImage.kext` + `diskimagesiod`, `AppleArchive.framework` + `aa(1)`, and Harmony `DiskImageMounter.app`.  
**Policy Constraints:** UPSTREAM-FIRST (zero GPL / zero LGPL in Base OS; zero duplicate vendoring of `Libraries/` or `contrib/`), FREEDOM Policy (zero Gatekeeper/notarization/quarantine/SLA mount blocks), Dual-Arch Parity (`arm64` HVF + `amd64` TCG `-mno-avx -mno-avx2`), Harmony Visual Craft (heavy Gaussian backdrop blur OFF by default; Phosphor `MIT` icons; zero Apple trademarks).

---

## 1. Verified EdenOS Codebase Inventory & Cross-Track Boundary Matrix

Every file and line citation below was verified directly in `/Users/ariya/eden-os/EdenOS`.

### 1.1 Existing Disk Image, Block Storage, Compression, Crypto & Archive Inventory

| Component / Area | Verified Path (`file:line`) | Current State & Exact Capabilities | Critical Gaps for Full macOS Compatibility |
| :--- | :--- | :--- | :--- |
| **`hdiutil(1)`** | *Absent* (only zsh completion exists at `BSD/usr.bin/zsh/Completion/Darwin/Command/_hdiutil`) | Not implemented. | Missing entirely; blocks Homebrew Cask, `create-dmg`, Electron Builder, Sparkle, and macOS build/install scripts. |
| **`AppleArchive` / `aa(1)`** | *Absent* (`BSD/usr.bin/aa`, `Frameworks/AppleArchive` absent) | Not implemented. | Blocks modern macOS OTA, Xcode/SDK `.aar`/`.yaa` archives and `AppleArchive.framework` C/Swift ABI consumers. |
| **`DiskImages2` / `diskimagesiod`** | *Absent* (`PrivateFrameworks/DiskImages*`, `IOHDIXController` absent) | Not implemented. | No virtual `IOBlockStorageDevice` backing; `.dmg` images cannot be attached as `/dev/diskN` block devices. |
| **`DiskImageMounter.app` (FUSE engine)** | `CoreServices/DiskImageMounter/dmg_fuse.c:1-650`, `dmg_fuse.h:1-35`, `Makefile:1-125`, `Info.plist:1-58` | Read-only FUSE 2.6 server (`-lfuse -llzfse -lz.1 -lbz2.1.0`) for UDIF + raw HFS+/APFS. Handles `ZERO` (`0`), `RAW` (`1`), `IGNORE` (`2`), `ZLIB` (`0x80000005`), `BZIP2` (`0x80000006`), `LZFSE` (`0x80000007`), `COMMENT` (`0x7FFFFFFE`), `LAST` (`0xFFFFFFFF`). `Info.plist` registers `.dmg`/`.img` UTIs. | No ADC (`0x80000004`), no LZMA/`ULMO` (`0x80000008`), no `koly`/`mish` CRC-32 verification, no `encrcdsa` encryption, no `.sparseimage`/`.sparsebundle`, no R/W support (`EROFS`), no GPT/APM/MBR parser (sequential `blkx` probe), no HFS+ extents overflow (>8 extents fail), no APFS `decmpfs`/xattrs/symlinks, naive `strstr("<data>")` XML scan, 4-slot LRU cache, single global `g_stream`. **`Makefile` omits `-mno-avx -mno-avx2` on `amd64`.** |
| **`DiskImageMounter.app` (UI & Orchestrator)** | `CoreServices/DiskImageMounter/DiskImageMounter.m:1-1100`, `hfs_extract.h:1-36`, `macho_arch.h` | AppKit GUI + headless CLI (`--install`, `--mount-only`, `--eject`, `--fuse-serve`). Prefers EdenFUSE (`DiskImageMounter.m:393-458`), falls back to `/usr/bin/dmg -H` + `hfs_extract_volume` (`DiskImageMounter.m:461-519`), uses `DiskArbitration` for `/dev/disk*` (`DiskImageMounter.m:244-319`). Honors FREEDOM policy (`DiskImageMounter.m:11-12`). | Uses `NSVisualEffectView` behind-window blur (`DiskImageMounter.m:625-632`), acts only as an app-installer window rather than a fast mount progress/password sheet + Atlas auto-open; no encrypted `.dmg` passphrase prompt; does not register `.sparseimage`/`.sparsebundle`/`.iso`/`.cdr`. |
| **Strict-Denim `/usr/bin/dmg`** | `tools/image/dmg/package.toml`, `tools/image/dmg/src/main.den:1-265`, `src/udif.den:1-250` | Strict-Denim (`MPL-2.0`, `[checks] unproved = "error"`) inspector/extractor (`dmg [-l] [-i] [-x dir] [-H file.hfs] [-p n] image.dmg`, `main.den:8`). Parses 512-byte `koly` + `mish` + GPT (`main.den:38-67`); pure-Denim ZERO/RAW/IGNORE/ADC/ZLIB/LZFSE decoders. | Loads entire `.dmg` into RAM (`fs.read(image)` at `main.den:191`), no BZIP2, no LZMA, no CRC-32 verification, no encryption, no sparse formats, no mounting or creation. Keep intact as lightweight standalone extractor; do not overload into `hdiutil`. |
| **`diskarbitrationd` & `diskutil`** | `CoreServices/diskarbitrationd/main.c:1-547`, `BSD/usr.sbin/diskutil/diskutil.c:1-606` | Event-driven `CFRunLoop` + IOKit `IOServiceAddMatchingNotification("IOMedia")` (`diskarbitrationd/main.c:503-522`), server-side `DADissenterRef` arbitration (`main.c:171-334`). `diskutil` supports `list`/`info`/`mount`/`unmount`/`unmountDisk`/`eject`/`apfs list`/`verifyVolume` with `-plist` (`diskutil.c:218-605`). | Already ready to automatically discover, mount, and eject any `IOMedia` published by a virtual `IOBlockStorageDevice` kext — **zero edits needed** in `diskarbitrationd` or `diskutil`. |
| **`IOStorageFamily` & Partition Schemes** | `Kernel/Extensions/IOStorageFamily/IOBlockStorageDevice.cpp:1-218`, `IOGUIDPartitionScheme.cpp:1-460`, `IOApplePartitionScheme.cpp:1-452`, `IOFDiskPartitionScheme.cpp`, `IOMediaBSDClient.cpp` | Full Apple `APSL-2.0` storage stack: `IOBlockStorageDevice` -> `IOBlockStorageDriver` -> `IOMedia` -> `IOGUIDPartitionScheme` (GPT with CRC-32 validation, `IOGUIDPartitionScheme.cpp:250-325`), `IOApplePartitionScheme` (APM big-endian `Block0`/`dpme`, `IOApplePartitionScheme.cpp:240-310`), `IOFDiskPartitionScheme` (MBR), `IOMediaBSDClient` (`/dev/diskN`, `/dev/rdiskN`, `/dev/diskNsM`). | Complete and active on both `arm64` and `amd64` (`Kernel/Extensions/Makefile:8-19`). |
| **`IOVirtIOBlock` (Reference Model)** | `Kernel/Extensions/IOVirtIOBlock/IOVirtIOBlockDisk.h:1-58`, `IOVirtIOBlockDisk.cpp:1-190` | Clean, minimal (~190 LOC) `IOBlockStorageDevice` subclass showing exact EdenOS XNU KPI conventions: `kIOPropertyProtocolCharacteristicsKey` (`Virtual Interface`), `kIOMaximumByteCountReadKey`, `doAsyncReadWrite` (`buffer->prepare()` / `complete()`), `doSynchronize`, `reportBlockSize`, `reportMaxValidBlock`, `reportMediaState`, `reportWriteProtection`. | Template blueprint for `IOEdenDiskImage.kext`. |
| **`EdenFUSE` & Kernel/User FS** | `Kernel/Extensions/EdenFUSE/EdenFUSE.h:1-87`, `Kernel/Extensions/{hfs,msdosfs,AppleFileSystemDriver}`, `BSD/sbin/{mount_apfs,mount_hfs,mount_exfat,fsck_hfs,newfs_hfs}` | In-kernel HFS+/HFSX (`hfs.kext`) and FAT/MSDOS (`msdosfs.kext`), plus userspace read-only `mount_apfs` (`BSD/sbin/mount_apfs/mount_apfs.c`) and `mount_exfat` over `EdenFUSE` (`/dev/fuse`, `EDENFUSE_MAX_DEVS 16`). | Mounting a virtual `/dev/diskNsM` automatically works with `mount_hfs`, `mount_msdos`, `mount_apfs`, `mount_exfat`, `fsck_hfs`, and `newfs_hfs`. |
| **Compression & XML & Archive Libs** | `Libraries/libcompression/{compression.h,libcompression.c:1-492,Makefile}`, `contrib/lzfse/LICENSE`, `Libraries/zlib/zlib.h:42-47`, `Libraries/liblzma/Makefile:1-5`, `BSD/lib/bzip2/bzip2.plist:1-29`, `contrib/libarchive/COPYING`, `Libraries/libxml2/VERSION` | In-tree permissive libraries: `zlib` 1.3.2 (`Zlib`), `contrib/lzfse` (`BSD-3-Clause`), `liblzma.5.dylib` XZ Utils 5.8.3 (`0BSD`), `libbz2.1.0.dylib` bzip2 1.0.6 (`bzip2-1.0.6`), `libxml2` 2.9.13 (`MIT`), `contrib/libarchive` (`BSD-2-Clause`), and `/usr/lib/libcompression.dylib` (`MPL-2.0`, `-mno-avx -mno-avx2` on `amd64`). | `libcompression.c:199-245` already wraps `COMPRESSION_LZFSE`, `COMPRESSION_LZ4`/`LZ4_RAW`, `COMPRESSION_ZLIB` (raw deflate `-MAX_WBITS`), and `COMPRESSION_LZMA` (XZ container). Note: UDIF `UDZO` uses **zlib-wrapped** deflate (`+MAX_WBITS`), so UDIF `UDZO` calls `zlib` (`inflateInit`/`deflateInit`) directly while `ULFO`/`ULMO` and `AppleArchive` use `libcompression.dylib`. |
| **OpenSSL 3.5.10 LTS** | `tools/build-net-crypto-upstream.sh:1-340` (no `Libraries/OpenSSL/` source dir) | Out-of-tree reproducible dual-arch build of OpenSSL `3.5.10` LTS (`Apache-2.0`) staged at `sysroot-{arm64,amd64}/usr/lib/lib{crypto,ssl}.3.dylib` + headers. Configured with `shared no-tests no-dso no-async no-engine no-legacy` (`build-net-crypto-upstream.sh:213`). | **Critical verified detail:** Even with `no-legacy`, OpenSSL 3.5's **default** provider includes `EVP_des_ede3_cbc()`, `EVP_aes_128_cbc()`, `EVP_aes_256_cbc()`, `PKCS5_PBKDF2_HMAC_SHA1()`, and `HMAC(EVP_sha1(), ...)` — everything required for `encrcdsa` v1 and v2 encrypted `.dmg` with zero hand-rolled crypto. |

### 1.2 Strict Zero-File-Overlap Cross-Track Boundary Matrix

| Roadmap Track / WP | Owned Paths (`Docs/fleet/ROADMAP.md`) | `P8-DMG-1..4` Relationship & Zero-Overlap Rule |
| :--- | :--- | :--- |
| **`P8-FS-1..3`** (`ROADMAP.md:375-380`) | `Kernel/Extensions/{IOVirtIOFS,EdenFUSE}/**`, `Libraries/libfuse/**`, `Frameworks/DiskArbitration/**`, `CoreServices/diskarbitrationd/**`, `BSD/usr.sbin/diskutil/**`, `BSD/sbin/{mount_exfat,mount_apfs}/**`, `contrib/lzfse/**`, `CoreServices/fseventsd/**`, `Frameworks/FSEvents/**` | **ZERO OVERLAP.** `P8-DMG-1..3` never modify `EdenFUSE`, `diskarbitrationd`, `diskutil`, `mount_apfs`, or `contrib/lzfse`. `IOEdenDiskImage.kext` publishes standard `IOMedia` objects consumed transparently by `diskarbitrationd`, `diskutil`, `mount_hfs`, and `mount_apfs`. `P8-DMG-4` (DiskImageMounter UI overhaul) sequences strictly **after** `P8-FS-2` completes. |
| **`P8-SEC-4`** (`ROADMAP.md:427`) | `Kernel/Extensions/IOEdenCrypt/**`, `BSD/usr.sbin/edencrypt/**`, `BSD/usr.bin/fdesetup/**` (also mentions `CoreServices/DiskImageMounter/**` & `Kernel/Extensions/Makefile`) | **EXPLICIT SEPARATION:** `P8-SEC-4` owns **LUKS2 / FileVault full-disk encryption** (`IOEdenCrypt.kext`, `edencrypt`, `fdesetup`). `P8-DMG-1` owns **`encrcdsa` v1/v2 encrypted `.dmg`** in userspace `diskimagesiod` (via OpenSSL 3.5 `libcrypto.3.dylib`). `P8-DMG-4` owns the `DiskImageMounter.app` encrypted-`.dmg` passphrase sheet (so `P8-SEC-4` should drop `CoreServices/DiskImageMounter/**` from its file ownership). Single-line `SUBDIR` additions to `Kernel/Extensions/Makefile` are serialized via WP ordering (`P8-DMG-1` appends `IOEdenDiskImage`). |
| **`P8-PKG-1..3`** (`ROADMAP.md:479-481`) | `tools/build-xar.sh`, `Libraries/libbom/**`, `BSD/usr.bin/{lsbom,mkbom,xattr,pkgbuild,productbuild,ditto}/**`, `PrivateFrameworks/PackageKit/**`, `BSD/usr.sbin/{installer,pkgutil}/**`, `CoreServices/Installer/**` | **ZERO OVERLAP.** `DiskImageMounter.app` hands off nested `.pkg`/`.mpkg` bundles on mounted `.dmg` volumes to `/System/Library/CoreServices/Installer.app` via `LSOpenCFURLRef` / `posix_spawn` (read-only interface). |
| **`P8-ACCEL-4`** (`ROADMAP.md:504`) | `tools/build-compression-deps.sh`, `Libraries/libcompression/**`, `Frameworks/Foundation/{Headers/Foundation/NSData.h,NSData/*}` | **ZERO OVERLAP.** `P8-DMG-1..3` consume `/usr/lib/libcompression.dylib` (`<compression.h>`) **read-only**. `P8-DMG-3` (`AppleArchive`) depends on `P8-ACCEL-4` for hardened `LZFSE`/`LZMA`/`ZLIB`/`LZ4` streaming and `contrib/lzfse` deduplication. |
| **`P8-BKP-4`** (`ROADMAP.md:552`) | `CoreServices/SystemSettings/Panes/SSBackupPane.{h,m}`, `CoreServices/Filer/AtlasHistoryController.{h,m}`, `Applications/Utilities/MigrationAssistant.app/**`, `BSD/usr.sbin/eden-migrate/**` | **ZERO OVERLAP.** `P8-BKP-4` consumes read-only Time Machine `.sparsebundle` volumes by invoking `/usr/bin/hdiutil attach -readonly -nobrowse -noverify -plist <backup.sparsebundle>` (delivered by `P8-DMG-1` + `P8-DMG-2`). |

---

## 2. Exact Apple macOS Mechanics (First-Principles Binary & Kernel Architecture)

### 2.1 UDIF (`.dmg`) On-Disk Format

A Universal Disk Image Format (UDIF) `.dmg` consists of: (1) an optional `encrcdsa` encryption envelope (Section 2.2), (2) a flat data fork containing compressed/raw block runs, (3) an XML property list (`<plist version="1.0">`) holding `resource-fork` entries (`blkx`, `plst`, `cSum`, `size`, optional legacy SLA `LPic`/`STR#`/`TEXT`), and (4) a **512-byte big-endian `koly` trailer** at `file_size - 512`.

#### 2.1.1 512-Byte `koly` Trailer Layout (All Integers Big-Endian)

| Offset | Size | Field | Description / Exact Value |
| :--- | :--- | :--- | :--- |
| `0x000` | 4 | `signature` | `0x6B6F6C79` (`"koly"`) |
| `0x004` | 4 | `version` | `4` (`0x00000004`) |
| `0x008` | 4 | `header_size` | `512` (`0x00000200`) |
| `0x00C` | 4 | `flags` | Bit 0 (`0x1`): flattened; Bit 1 (`0x2`): internet-enabled |
| `0x010` | 8 | `running_data_fork_offset` | Usually `0` |
| `0x018` | 8 | `data_fork_offset` | Byte offset of compressed data fork (typically `0`) |
| `0x020` | 8 | `data_fork_length` | Byte length of data fork |
| `0x028` | 8 | `rsrc_fork_offset` | Resource fork offset (`0` if flattened) |
| `0x030` | 8 | `rsrc_fork_length` | Resource fork length |
| `0x038` | 4 | `segment_number` | Multi-segment index (`1` for single-file `.dmg`) |
| `0x03C` | 4 | `segment_count` | Total segments (`1` for single-file `.dmg`) |
| `0x040` | 16 | `segment_id` | 128-bit UUID |
| `0x050` | 136 | `data_fork_checksum` | `uint32 type` (`2` = CRC-32), `uint32 size` (`32` bits), `uint32 data[32]` (`data[0]` = IEEE 802.3 CRC-32) |
| `0x0D8` | 8 | `xml_offset` | Byte offset of XML plist (`<plist>`) |
| `0x0E0` | 8 | `xml_length` | Byte length of XML plist |
| `0x0E8` | 120 | `reserved1` | Zero-padded |
| `0x160` | 136 | `master_checksum` | `uint32 type` (`2` = CRC-32), `uint32 size` (`32`), `uint32 data[32]` (`data[0]` = CRC-32 over all `mish.checksum.data[0]` big-endian uint32s in `blkx` order) |
| `0x1E8` | 4 | `image_variant` | `1` = UDIF device image, `2` = UDIF partition image |
| `0x1EC` | 8 | `sector_count` | Total virtual 512-byte sectors of the disk image |
| `0x1F4` | 12 | `reserved2` | Zero-padded |

#### 2.1.2 `blkx` / `mish` Chunk Table & Run Entries (Big-Endian)

Inside the XML plist at `/plist/dict/key["resource-fork"]/dict/key["blkx"]/array`, each `<dict>` entry contains `ID`, `Name`/`CFName`, `Attributes`, and a Base64-encoded `<data>` blob whose decoded payload is a **204-byte `mish` header** followed by `block_count` **40-byte run entries**:

- **`mish` Header (204 bytes, big-endian):**
  - `+0x00` (4): `signature` = `0x6D697368` (`"mish"`)
  - `+0x04` (4): `version` = `1`
  - `+0x08` (8): `first_sector` (starting 512-byte LBA of this partition/band on the virtual disk)
  - `+0x10` (8): `sector_count` (length in 512-byte sectors)
  - `+0x18` (8): `data_start` (byte offset added to each run's `comp_offset` relative to `koly.data_fork_offset`)
  - `+0x20` (4): `buffers_needed` (max decompressed buffer in 512-byte sectors)
  - `+0x24` (4): `block_descriptors` (partition ID)
  - `+0x28` (24): `reserved`
  - `+0x40` (136): `checksum` (`type=2` CRC-32 over uncompressed partition data)
  - `+0xC8` (4): `block_count` (number of 40-byte run entries immediately following)

- **`blkx` Run Entry (40 bytes, big-endian):**
  - `+0x00` (4): `entry_type` (block codec tag)
  - `+0x04` (4): `comment` (opaque/reserved)
  - `+0x08` (8): `sector_number` (relative to `mish.first_sector`)
  - `+0x10` (8): `sector_count` (uncompressed length in 512-byte sectors)
  - `+0x18` (8): `comp_offset` (byte offset relative to `koly.data_fork_offset + mish.data_start`)
  - `+0x20` (8): `comp_length` (compressed byte length in data fork)

#### 2.1.3 UDIF Block Types, Codecs, CRC-32 & Partition Tables

| `entry_type` | UDIF Format Name | Decoding Mechanism (In-Tree Permissive Library) |
| :--- | :--- | :--- |
| `0x00000000` | Zero-fill | `memset(dst, 0, sector_count * 512)` |
| `0x00000001` | Raw (`UDRO`/`UDRW`) | Direct `pread()` copy (`comp_length == sector_count * 512`) |
| `0x00000002` | Ignore / Unallocated | `memset(dst, 0, sector_count * 512)` |
| `0x80000004` | Apple Data Compression (ADC) | Clean `MPL-2.0` 60-LOC LZSS decoder (3 opcodes: literal `0x80..0xFF`, 2-byte match `0x00..0x3F`, 3-byte match `0x40..0x7F`; matches `tools/image/dmg/src/adc.den`) |
| `0x80000005` | `UDZO` (zlib) | `Libraries/zlib` (`inflateInit` / `deflateInit`, RFC 1950 zlib-wrapped deflate — **not** raw deflate) |
| `0x80000006` | `UDBZ` (bzip2) | `BSD/lib/bzip2` (`BZ2_bzBuffToBuffDecompress` / `BZ2_bzBuffToBuffCompress`) |
| `0x80000007` | `ULFO` (LZFSE) | `/usr/lib/libcompression.dylib` (`COMPRESSION_LZFSE` -> `contrib/lzfse`) |
| `0x80000008` | `ULMO` (LZMA) | `/usr/lib/libcompression.dylib` (`COMPRESSION_LZMA`) or `Libraries/liblzma` (`lzma_stream_decoder` / `lzma_alone_decoder` fallback for raw LZMA1/XZ) |
| `0x7FFFFFFE` | Comment | Metadata marker (e.g., `+beg`, `+end`); no sectors emitted |
| `0xFFFFFFFF` | Terminator | End of `mish` run table |

- **CRC-32 Verification:** `hdiutil verify` (and `attach` unless `-noverify`) computes IEEE 802.3 CRC-32 via `zlib`'s `crc32()` over each `mish` partition's uncompressed sectors, compares against `mish.checksum.data[0]`, and verifies `koly.master_checksum.data[0]` against the CRC-32 of the concatenated big-endian `mish.checksum.data[0]` array.
- **Inner Partition Maps:** Because `diskimagesiod` exposes the **entire virtual disk** (`0 .. koly.sector_count - 1`) via `IOEdenDiskImage.kext`, XNU's in-kernel `IOGUIDPartitionScheme` (`GPT`), `IOApplePartitionScheme` (`APM`), and `IOFDiskPartitionScheme` (`MBR`) automatically parse partition tables and spawn `/dev/diskNsM` slices for HFS+, APFS, FAT32/ExFAT, and ISO-9660/UDF — with zero partition-parsing code duplicated in `diskimagesiod`.
- **Legacy SLA (`LPic`/`STR#`/`TEXT`) & FREEDOM Policy:** Some commercial `.dmg` images embed Software License Agreement resources in the XML plist (`LPic`, `STR#`, `TEXT`, `RTF `). Under **EdenOS FREEDOM Policy**, mounting is **never blocked** on SLA acceptance UI, Gatekeeper, notarization, or `com.apple.quarantine` xattrs. To stay 100% compatible with Homebrew Cask and automation scripts (`yes | hdiutil attach ...` and `hdiutil attach -nobrowse -noverify -noautoopen -plist`), `hdiutil attach` drains any piped `stdin` non-blockingly when SLA resources are present (preventing `SIGPIPE` on `yes |`) and proceeds straight to attach/mount without interactive blocking.

---

### 2.2 Encrypted `.dmg` (`encrcdsa` v1 & v2) — Zero Hand-Rolled Crypto

Encrypted disk images wrap an arbitrary UDIF `.dmg` or `.sparseimage` inside an `encrcdsa` container. **All cryptography MUST link `/usr/lib/libcrypto.3.dylib` (OpenSSL 3.5.10 LTS, `Apache-2.0`, `tools/build-net-crypto-upstream.sh:213`)** — zero hand-rolled AES, 3DES, PBKDF2, or HMAC code.

#### Header Layout Comparison

- **v1 (Legacy Trailer, 1276 bytes at `EOF - 1276`):** Magic `"cdsaencr"` (or identified by `kdf_algorithm=103`, `enc_algorithm=17` 3DES-EDE-CBC). Key derivation uses PBKDF2-HMAC-SHA1 (`PKCS5_PBKDF2_HMAC_SHA1`) to derive a 24-byte 3DES-EDE key + 8-byte IV, which decrypts the wrapped 16-byte AES-128 data key and 20-byte HMAC-SHA1 key (`kdf_prng_salt`, `kdf_iteration_count`, `wrapped_aes_key`, `wrapped_hmac_sha1_key`).
- **v2 (Modern Header, 512+ bytes at offset `0x000`, Big-Endian):**

| Offset | Size | Field | Exact Value / Meaning |
| :--- | :--- | :--- | :--- |
| `0x000` | 8 | `signature` | `"encrcdsa"` (`65 6E 63 72 63 64 73 61`) |
| `0x008` | 4 | `version` | `2` |
| `0x00C` | 4 | `enc_iv_size` | `4` (32-bit big-endian chunk index) |
| `0x010` | 4 | `enc_algorithm` | `2` = AES (`EVP_aes_128_cbc` / `EVP_aes_256_cbc`) |
| `0x014` | 4 | `enc_mode` | `1` = CBC |
| `0x018` | 4 | `key_bits` | `128` (`AES-128`) or `256` (`AES-256`) |
| `0x01C` | 4 | `block_size` | `4096` bytes (`0x1000`) |
| `0x020` | 8 | `data_size` | Plaintext payload byte length |
| `0x028` | 8 | `data_offset` | Byte offset where encrypted chunks start (typically `0x1000`) |
| `0x030` | 16 | `uuid` | Image UUID |
| `0x040` | 4 | `key_header_size` | Size of key slot table (follows at `0x048`, containing passphrase blob: `kdf_algorithm=103` PBKDF2-HMAC-SHA1, `kdf_iterations`, `kdf_salt[20]`, `blob_enc_iv[8]`, `blob_enc_key_bits=192` 3DES-EDE-CBC, `blob_enc_data` holding raw `aes_key[16|32] || hmac_key[20]`) |

#### Chunk Decryption / Encryption Algorithm (4096-byte Random-Access Chunks)
For chunk index `c = floor(plaintext_offset / block_size)`:
1. Compute per-chunk IV: `iv_full = HMAC-SHA1(hmac_key, be32(c))` (`HMAC(EVP_sha1(), ...)`). Truncate to first 16 bytes for AES-CBC.
2. Decrypt/encrypt chunk `c` (`min(block_size, data_size - c * block_size)` bytes) at file offset `data_offset + c * block_size` using `EVP_aes_128_cbc()` or `EVP_aes_256_cbc()` with `EVP_CIPHER_CTX_set_padding(ctx, 0)` (no PKCS#7 padding; partial final chunk uses CTS or zero-padded block per `data_size`).
3. Because each 4 KiB chunk is independently addressable via `c`, `diskimagesiod` performs $O(1)$ random-access decryption directly behind the virtual block device without decrypting the whole image to `/tmp`.

---

### 2.3 `.sparseimage` (`UDSP`) & `.sparsebundle` (`UDSB`) + Time Machine Compatibility

#### 2.3.1 `.sparseimage` (`UDSP`) Single-File Sparse Format
- **Header (4096 bytes at offset `0x000`, Big-Endian):**
  - `+0x00` (4): `magic` = `"sprs"` (`0x73707273`)
  - `+0x04` (4): `version` = `3`
  - `+0x08` (4): `sectors_per_band` (typically `2048` = 1 MiB bands)
  - `+0x0C` (4): `flags` (`1`)
  - `+0x10` (4): `total_sectors_low` (32-bit legacy; see `+0x1C` for 64-bit)
  - `+0x1C` (8): `total_sectors_64` (full 64-bit sector count)
  - `+0x40` (`1008 * 4` bytes): `band_index_map[]` — maps logical band `b` -> 1-based physical band slot (`0` = unallocated/zero-filled). If virtual size exceeds `1008` bands, continuation header blocks appear every `1010` bands.
- **Dynamic Allocation & Compaction:** Reads from unallocated bands (`slot == 0`) return zeros immediately without disk I/O. Writes allocate the next free physical band slot and update `band_index_map[b]`. `hdiutil compact` scans allocated bands, identifies all-zero bands, swaps trailing allocated bands into freed holes, updates the index map, and calls `ftruncate()`.

#### 2.3.2 `.sparsebundle` (`UDSB`) Directory-Backed Sparse Format
A `.sparsebundle` is a directory bundle optimized for incremental backup and rsync/network filesystems:
```text
Backup.sparsebundle/
├── Info.plist        # CFBundleInfoDictionaryVersion, band-size (default 8388608 = 8 MiB),
│                     # diskimage-bundle-type = com.apple.diskimage.sparsebundle,
│                     # size (uint64 total bytes), bundle-backingstore-version = 1
├── Info.bckup        # Exact backup copy of Info.plist
├── token             # Empty lock/marker file (used for advisory flock() exclusivity)
└── bands/
    ├── 0             # Lowercase hex band number (0, 1, ..., 9, a, b, ..., f, 10, ...)
    ├── 1             # Each file is <= band-size bytes (short tail reads zero-padded)
    └── 2a4f          # Missing band file == all-zero band (sparse hole)
```
- **Band Geometry:** Logical byte offset `off` maps to `band_idx = off / band_size` and `band_off = off % band_size`, stored at `bands/<lowercase-hex-band_idx>`.
- **Compaction (`hdiutil compact`):** Scans `bands/*`; any band whose bytes are all zero (or whose sectors are reported unmapped/free via `TRIM`/`UNMAP` or HFS+/APFS bitmap scan) is `unlink()`ed, reclaiming space atomically without copying other bands.
- **Time Machine Read-Only Compatibility (`P8-BKP-4`):** macOS Time Machine network backups are standard `UDSB` `.sparsebundle` bundles containing either a GPT-partitioned HFS+ volume (`Backups.backupdb`) or a GPT-partitioned APFS container (`*.backup`). Supporting `hdiutil attach -readonly -nobrowse -noverify <TM.sparsebundle>` via `IOEdenDiskImage.kext` exposes `/dev/diskNs2` directly to `mount_hfs -r` and `mount_apfs`, satisfying `P8-BKP-4` (`MigrationAssistant` / `eden-migrate`) with zero special-case code.

---

### 2.4 Kernel Block Device vs. Userspace Daemon Architecture (`DiskImages2` vs. `IOHDIXController` vs. FUSE-Only)

#### Architectural Comparison

| Dimension | FUSE-Only (`dmg_fuse.c` today) | Legacy `IOHDIXController.kext` (macOS 10.1–10.15) | **Modern `DiskImages2` (`IOEdenDiskImage.kext` + `diskimagesiod`) — RECOMMENDED** |
| :--- | :--- | :--- | :--- |
| **Attack Surface / Stability** | Userspace safe, **but** must reimplement every filesystem parser (HFS+, APFS, FAT32, ExFAT, ISO-9660, UDF) and GPT/APM/MBR in userland. | Complex in-kernel driver with large surface area; legacy KPIs deprecated by Apple in macOS 11+. | **Minimal (~450–600 LOC) kernel shim** (`IOBlockStorageDevice` + shared-memory ring). All UDIF XML, zlib/bzip2/LZFSE/LZMA, `encrcdsa` OpenSSL 3.5 crypto, and sparse band logic stay isolated in userspace `diskimagesiod`. |
| **Native FS & Partition Support** | Broken for APFS `decmpfs`/xattrs/symlinks, HFS+ extents overflow, FAT32/ExFAT, UDF/ISO, `fsck_hfs`, `newfs_hfs`. | Full native `IOMedia` stack. | **100% native XNU stack unmodified:** `IOGUIDPartitionScheme`, `IOApplePartitionScheme`, `IOFDiskPartitionScheme`, `IOMediaBSDClient` (`/dev/diskN`), `mount_hfs`, `mount_apfs`, `mount_msdos`, `mount_exfat`, `fsck_hfs`, `newfs_hfs`, `diskarbitrationd`, and `diskutil` all work out of the box! |
| **Read-Write & Create Support** | Read-only (`EROFS`). | Full R/W (`UDRW`, `UDSP`, `UDSB`). | Full R/W (`UDRW`, `UDSP`, `UDSB`, shadow files `-shadow`) + `hdiutil create -fs HFS+` works by attaching an empty R/W virtual disk and running `/sbin/newfs_hfs`! |
| **Performance** | Extra VFS/FUSE bounce per file op; 4-slot chunk cache. | Fast block I/O. | Zero-copy shared-memory data ring (`IOBufferMemoryDescriptor` mapped once into `diskimagesiod`), kernel buffer cache (`ubc`) handles file/block caching automatically, `diskimagesiod` maintains a 64 MiB LRU decompressed-chunk cache. |

#### `IOEdenDiskImage.kext` (~450–600 LOC) + `diskimagesiod` Design

Modeled directly on `Kernel/Extensions/IOVirtIOBlock/IOVirtIOBlockDisk.{h,cpp}` (`IOVirtIOBlockDisk.cpp:22-190`):

```text
  [hdiutil / DiskImageMounter / MigrationAssistant]
                │  XPC / AF_UNIX (/var/run/diskimagesiod.sock)
                ▼
  [diskimagesiod (LaunchDaemon, /usr/libexec/diskimagesiod)]
     ├── Format Backends: UDIF (koly/mish), UDSP (sprs), UDSB (bands/), Raw, Shadow
     ├── Crypto Filter:   encrcdsa v1/v2 (OpenSSL 3.5 libcrypto.3.dylib)
     ├── Codec Layer:     zlib, libbz2, libcompression (LZFSE/LZMA), ADC
     └── Worker Pool:     mmap'd 4 MiB shared ring + /dev/edendmgctl ioctl doorbell
                ▲
                │  Zero-copy IOBufferMemoryDescriptor shared ring + completion ioctl
                ▼
  [IOEdenDiskImage.kext (Kernel/Extensions/IOEdenDiskImage/)]
     ├── IOEdenDiskImageController : IOService  (exposes /dev/edendmgctl)
     └── IOEdenDiskImageDevice     : IOBlockStorageDevice
            │  publishes standard IOMedia (Virtual Interface, Removable=true, Ejectable=true)
            ▼
  [IOStorageFamily (UNMODIFIED)]
     ├── IOBlockStorageDriver -> IOMedia (whole disk /dev/diskN)
     ├── IOGUIDPartitionScheme / IOApplePartitionScheme / IOFDiskPartitionScheme
     └── IOMediaBSDClient (/dev/diskNs1, /dev/diskNs2, /dev/rdiskNs2)
            │
            ▼
  [diskarbitrationd (UNMODIFIED)] -> mount_hfs / mount_apfs / mount_msdos / Atlas
```

- **Kernel Control Plane (`/dev/edendmgctl`):**
  - `EDEN_DMG_IOC_ATTACH`: passes `{ uint64_t block_count; uint32_t block_size; uint32_t flags (READONLY|REMOVABLE); char image_path[256]; }` -> allocates an `IOEdenDiskImageDevice` subclass of `IOBlockStorageDevice`, allocates a 4 MiB `IOBufferMemoryDescriptor` shared ring (32 request slots × 128 KiB max transfer), maps it into `diskimagesiod`'s address space, calls `registerService()`, and returns `{ uint32_t unit_id; char bsd_name[32]; uint64_t ring_vaddr; }`.
  - `EDEN_DMG_IOC_WAIT_REQ`: blocks `diskimagesiod` worker thread until `doAsyncReadWrite()` or `doSynchronize()` or `doEjectMedia()` enqueues a descriptor `{ req_id, op (READ|WRITE|FLUSH|UNMAP|EJECT), lba, nblks, ring_offset }`. For `WRITE`, the kernel copies bytes from the caller's `IOMemoryDescriptor` into the ring slot before waking userspace.
  - `EDEN_DMG_IOC_COMPLETE_REQ`: userspace writes read payload into the ring slot and submits `{ req_id, io_return, bytes_transferred }`; kernel copies into `IOMemoryDescriptor` (for `READ`), calls `buffer->complete()`, and invokes `IOStorage::complete(completion, status, actualByteCount)`.
  - `EDEN_DMG_IOC_DETACH` (and automatic cleanup on `diskimagesiod` fd close / crash): marks media absent, completes all in-flight I/Os with `kIOReturnNotAttached` (preventing kernel hangs!), and terminates `IOEdenDiskImageDevice`, causing `IOStorageFamily` + `diskarbitrationd` to emit `DA_EVT_DISK_DISAPPEARED`.
- **Key IOKit Properties Published by `IOEdenDiskImageDevice`:**
  - `kIOPropertyProtocolCharacteristicsKey`: `PhysicalInterconnect = "Disk Image"`, `PhysicalInterconnectLocation = "File"`.
  - `kIOBlockStorageDeviceTypeKey = kIOBlockStorageDeviceTypeGeneric`, `reportEjectability() = true`, `reportRemovability() = true`, `reportWriteProtection() = fReadOnly`.
  - `kIOMaximumByteCountReadKey = 131072`, `kIOMaximumByteCountWriteKey = 131072` (matches 128 KiB ring slot).

---

### 2.5 `hdiutil(1)` Full CLI & `-plist` Output Contract

To support Homebrew Cask (`brew install --cask`), `create-dmg`, Electron Builder, Sparkle, and macOS build scripts, `/usr/bin/hdiutil` must implement the following verbs and exact `-plist` schemas:

| Verb | Required Flags & Idioms | Behavior & `-plist` Output Contract |
| :--- | :--- | :--- |
| **`attach` / `mount`** | `-plist`, `-nobrowse`, `-noverify`, `-verify`, `-noautoopen`, `-autoopen`, `-readonly`, `-readwrite`, `-mountpoint <dir>`, `-mountroot <dir>`, `-nomount`, `-mount required\|optional\|suppressed`, `-stdinpass`, `-passphrase <pw>`, `-shadow [file]`, `-quiet` | Attaches image via `diskimagesiod`, waits for `IOMedia` + `diskarbitrationd` mount (unless `-nomount`), passes `MNT_DONTBROWSE` on `-nobrowse`, drains piped `stdin` on SLA (`yes \| hdiutil attach`), emits XML plist with top-level `system-entities` array of dicts: `content-hint`, `dev-entry` (`/dev/diskN`, `/dev/diskNsM`), `mount-point` (`/Volumes/...`), `potentially-mountable`, `unmapped-content-hint`, `volume-kind`. |
| **`detach` / `unmount` / `eject`** | `<dev\|mountpoint>`, `-force`, `-quiet` | Unmounts all mounted slices via `DiskArbitration` (`DADiskUnmount` with `kDADiskUnmountOptionWhole \| (force ? Force : 0)`), then sends `DETACH` to `diskimagesiod`. |
| **`info`** | `-plist` | Emits XML plist with `framework` version and `images` array of currently attached images (`image-path`, `image-alias`, `blockcount`, `blocksize`, `writeable`, `autodiskmount`, `system-entities`). |
| **`create`** | `-srcfolder <dir>`, `-volname <name>`, `-fs <HFS+\|HFS+J\|APFS\|FAT32\|ExFAT>`, `-format <UDRW\|UDRO\|UDZO\|ULFO\|ULMO\|UDBZ\|UDSP\|UDSB\|UDTO>`, `-size <N[b\|k\|m\|g\|t]>`, `-encryption [AES-128\|AES-256]`, `-stdinpass`, `-layout <GPTSPUD\|SPUD\|MBRSPUD\|NONE>`, `-ov`, `-plist` | Creates target disk image: for `-srcfolder`, calculates tree size + 15% overhead, creates sparse/UDRW backing, attaches `-nomount`, partitions (GPT/APM/MBR), formats via `/sbin/newfs_hfs` (or FAT/ExFAT), copies tree preserving symlinks/permissions/xattrs, detaches, and converts to requested `-format` (and wraps in `encrcdsa` if `-encryption`). |
| **`convert`** | `<src>`, `-format <UDRW\|UDRO\|UDZO\|ULFO\|ULMO\|UDBZ\|UDSP\|UDSB\|UDTO>`, `-o <dst>`, `-imagekey zlib-level=N`, `-encryption`, `-stdinpass`, `-ov`, `-plist` | Streams blocks from any readable input image (UDIF, sparse, encrypted, raw) and writes any target format with accurate `koly`/`mish` CRC-32 checksums. |
| **`verify`** | `<image>`, `-stdinpass`, `-plist`, `-quiet` | Verifies `koly` + every `mish` CRC-32 checksum (and `encrcdsa` key unwrap if encrypted). Exit 0 on pass, non-zero on mismatch. |
| **`imageinfo`** | `<image>`, `-format`, `-plist` | Emits XML plist with `Format` (`UDZO`/`ULFO`/`ULMO`/`UDBZ`/`UDSP`/`UDSB`/`UDRW`), `Format Description`, `Checksum Type`, `Checksum Value`, `Properties` (`Encrypted`, `Compressed`, `Checksummed`, `Software License Agreement`), `Size Information` (`Total Bytes`, `Compressed Bytes`, `Compressed Ratio`), `Partitions`. |
| **`compact`** | `<sparseimage\|sparsebundle>` | Reclaims zeroed/unallocated bands (`UDSP` compaction + `ftruncate`; `UDSB` `unlink()` of zero bands). |
| **`resize`** | `-size <N\|min>`, `-limits`, `<image>` | Resizes `UDRW`/`UDSP`/`UDSB` virtual sector count (updating `sprs` header or `UDSB/Info.plist` + GPT backup header). |
| **`makehybrid`** | `-o <dst.iso>`, `-iso`, `-joliet`, `-udf`, `-hfs`, `-default-volume-name <name>`, `<src>` | Delegates ISO-9660/Joliet/RockRidge/UDF image generation directly to in-tree **`contrib/libarchive`** (`BSD-2-Clause`, `archive_write_set_format_iso9660`) — zero GPL `genisoimage`/`cdrtools`. |
| **`checksum`** | `<image>`, `-type <CRC32\|MD5\|SHA1\|SHA256>` | Computes image checksum via `zlib` `crc32()` or OpenSSL 3.5 `EVP_Digest()`. |
| **`udifrez` / `flatten` / `unflatten`** | `<image>`, `-xml <plist>` | Embeds/extracts XML `resource-fork` (`LPic`/`STR#`/`TEXT`/`plst`) or converts between dual-fork and flattened UDIF. |

---

### 2.6 `AppleArchive.framework` & `/usr/bin/aa` (`.aar` / `.yaa`)

Modern macOS OTA updates, Xcode SDKs, and developer toolchains distribute `.aar` / `.yaa` archives via `/usr/bin/aa` and `AppleArchive.framework` (introduced in macOS 11).

#### 2.6.1 Wire Format (`YAA1` / `AA01` & Parallel Compression Framing)
- **Raw Archive Stream (uncompressed `.yaa` / inner stream of `.aar`):** Concatenated self-describing entries. Each entry begins with:
  - `magic` (4 bytes): `"YAA1"` (`0x59 0x41 0x41 0x31`) or `"AA01"` (`0x41 0x41 0x30 0x31`).
  - `header_size` (2 bytes, **little-endian** `uint16`): total header byte length including magic & size.
  - **TLV Field Descriptors** (3-byte ASCII key + 1-byte type tag + little-endian value):
    - `TYP` (`1` = 1-byte uint): entry type (`'F'` file, `'D'` directory, `'L'` symlink, `'B'`/`'C'`/`'P'`/`'S'` special, `'M'` metadata).
    - `PAT` (`P` = `uint16 len` + UTF-8 path string): relative POSIX path.
    - `LNK` (`P`): symlink target path.
    - `UID`, `GID`, `MOD` (`1`/`2`/`4` = uint8/16/32): owner, group, POSIX mode.
    - `MTM`, `CTM`, `BTM` (`S` = `int64 sec`, `T` = `int64 sec + uint32 nsec`): timestamps.
    - `FLG` (`1`/`2`/`4`): BSD `chflags`.
    - `DAT` (`A`/`B`/`C` = `uint16`/`uint32`/`uint64` payload size): declares `N` bytes of file data immediately following the header.
    - `XAT` (`A`/`B`/`C`): extended attributes blob.
    - `SH2` / `CK2` (`H` = 32-byte SHA-256 or 4-byte CRC-32): optional entry integrity hash.
  - **Entry Payloads:** Immediately follow the header in exact declaration order (`DAT`, `XAT`, etc.).
- **Parallel Block Compression Wrapper (`.aar` = `pbze` / `AA` Parallel Blocks):**
  - Wraps the raw `YAA1` stream into fixed-size independent blocks (default 4 MiB uncompressed) prefixed by a lightweight block header `{ magic="pbze" or "bvx2"/XZ/zlib, flags, block_size, raw_size, comp_size }`, compressed in parallel across a GCD worker pool (`dispatch_apply`) using **`/usr/lib/libcompression.dylib`** (`COMPRESSION_LZFSE` default, `COMPRESSION_LZMA`, `COMPRESSION_ZLIB`, `COMPRESSION_LZ4`).
  - Because `P8-ACCEL-4` owns and hardens `/usr/lib/libcompression.dylib` (`Libraries/libcompression/compression.h`), `AppleArchive.framework` adds **zero** codec duplication.

#### 2.6.2 C & Swift ABI (`AppleArchive.framework`)
Export Apple-compatible C symbols from `/System/Library/Frameworks/AppleArchive.framework/AppleArchive` (with umbrella header `<AppleArchive/AppleArchive.h>` + modulemap for Swift):
- **Byte Streams:** `AAByteStream`, `AAFileStreamOpenWithPath`, `AAFileStreamOpenWithFD`, `AAByteStreamRead`, `AAByteStreamWrite`, `AAByteStreamPRead`, `AAByteStreamSeek`, `AAByteStreamClose`.
- **Compression Streams:** `AACompressionOutputStreamOpen(AAByteStream dst, AACompressionAlgorithm alg, size_t block_size, AAFlagSet flags, int n_threads)`, `AADecompressionInputStreamOpen(AAByteStream src, size_t n_threads, AAFlagSet flags)`.
- **Archive & Entry Streams:** `AAHeader`, `AAHeaderCreate`, `AAHeaderSetField*`, `AAHeaderGetField*`, `AAArchiveStream`, `AAEncodeArchiveOutputStreamOpen`, `AADecodeArchiveInputStreamOpen`, `AAExtractArchiveOutputStreamOpen`, `AAArchiveStreamProcess`, `AAArchiveStreamWritePathList`, `AAArchiveStreamClose`.
- **`/usr/bin/aa` CLI Verbs:** `archive -d <dir> -o <out.aar> [-a lzfse|lzma|zlib|lz4|raw] [-t <threads>]`, `extract -i <in.aar> -d <dir> [-t <threads>]`, `list -i <in.aar>`, `convert`, `verify`, `append`, `manifest`.

---

### 2.7 Harmony `DiskImageMounter.app` UI Specification

The current `DiskImageMounter.app` (`CoreServices/DiskImageMounter/DiskImageMounter.m:625-720`) uses `NSVisualEffectView` behind-window blur and acts as a standalone drag-to-Applications installer window. Under EdenOS's **Harmony Design System** and macOS workflow expectations:
1. **Architecture:** Rebase `DiskImageMounter.app` onto `DiskImages2.framework` / `/usr/bin/hdiutil` (removing its private `dmg_fuse.c` / `hfs_extract.c` duplication once `P8-DMG-1` + `P8-DMG-2` land, while retaining CLI headless test flags for backwards compatibility).
2. **Fast Mount Progress Sheet (380 × 124 pt):** Compact floating utility sheet showing Phosphor `MIT` disk-image vector icon (`hard-drive` / `disc`), image filename, live verification/mount stage label (`"Verifying checksum..."` -> `"Attaching volume..."`), determinate `NSProgressIndicator`, and `Skip` (skips CRC-32 verify) / `Cancel` buttons. Auto-dismisses immediately on mount completion and opens the mounted `/Volumes/<Name>` folder in **Atlas** (`/System/Library/CoreServices/Filer.app`).
3. **Encrypted `.dmg` Passphrase Sheet (400 × 172 pt):** Triggered when `DiskImages2` returns `ENCRYPTION_REQUIRED` for `encrcdsa` v1/v2 images. Displays Phosphor `lock-key` icon, image name, `NSSecureTextField` passphrase input, optional `"Remember password in Keychain"` checkbox (wired to `Security.framework` Keychain), inline shake/error feedback on wrong passphrase, and `Cancel` / `Unlock` primary accent button.
4. **Harmony Visual Tokens (Non-Negotiable):**
   - **Heavy Gaussian backdrop blur OFF by default:** Use crisp opaque/tinted Harmony semantic surface tokens (`NSColor.windowBackgroundColor`, `controlBackgroundColor`, `separatorColor`, `labelColor`, `secondaryLabelColor`, `controlAccentColor`) across both **Modern** and **Classic** Light/Dark `NSAppearance` modes.
   - **Icons & Trademarks:** Exclusively Phosphor (`MIT`) vector glyphs via CoreGlyphs/AppKit; zero Apple trademarks or macOS branding strings.
   - **Dual-Mode Support:** Automatically registers `.dmg`, `.sparseimage`, `.sparsebundle`, `.iso`, `.cdr`, `.img` in `Info.plist`.

---

## 3. Upstream-First Permissive License Audit (ZERO GPL / ZERO LGPL in Base OS)

### 3.1 In-Tree Permissive Reuse (Zero Duplicate Vendoring)

| Library / Component | Verified In-Tree Path | Version | SPDX License | Role in `P8-DMG-1..4` |
| :--- | :--- | :--- | :--- | :--- |
| **`zlib`** | `Libraries/zlib/zlib.h:42` (`/usr/lib/libz.1.dylib`) | `1.3.2` | `Zlib` | UDIF `UDZO` (`0x80000005`) zlib-wrapped inflate/deflate + IEEE 802.3 `crc32()` for `koly`/`mish` verification. |
| **`lzfse`** | `contrib/lzfse/` (via `/usr/lib/libcompression.dylib`) | `1.0` | `BSD-3-Clause` | UDIF `ULFO` (`0x80000007`) & `AppleArchive` default LZFSE codec (consumed via `libcompression.dylib`). |
| **`liblzma` (XZ Utils)** | `Libraries/liblzma/Makefile:2` (`/usr/lib/liblzma.5.dylib`) | `5.8.3` | `0BSD` | UDIF `ULMO` (`0x80000008`) LZMA/XZ decode/encode + `AppleArchive` LZMA codec. |
| **`libcompression`** | `Libraries/libcompression/` (`/usr/lib/libcompression.dylib`) | EdenOS (`P8-ACCEL-4`) | `MPL-2.0` | Unified streaming/buffer codec layer for `AppleArchive.framework` and `ULFO`/`ULMO`. |
| **`bzip2`** | `BSD/lib/bzip2/bzip2.plist:6-8` (`/usr/lib/libbz2.1.0.dylib`) | `1.0.6` | `bzip2-1.0.6` | UDIF `UDBZ` (`0x80000006`) bzip2 decode/encode. |
| **`OpenSSL`** | `tools/build-net-crypto-upstream.sh:24` (`/usr/lib/libcrypto.3.dylib`) | `3.5.10 LTS` | `Apache-2.0` | `encrcdsa` v1/v2 PBKDF2-HMAC-SHA1, 3DES-EDE-CBC key unwrap, AES-128/256-CBC chunk cipher, HMAC-SHA1 chunk IVs, `hdiutil checksum` MD5/SHA1/SHA256. |
| **`libxml2`** | `Libraries/libxml2/VERSION:1` (`/usr/lib/libxml2.2.dylib`) | `2.9.13` | `MIT` | Robust XML plist parsing (`blkx`/`mish`/SLA) — replaces fragile `strstr()` in `dmg_fuse.c` (or via `CFPropertyListCreateWithData`). |
| **`libarchive`** | `contrib/libarchive/COPYING` (`/usr/lib/libarchive.2.dylib`) | `3.x` | `BSD-2-Clause` | `hdiutil makehybrid` ISO-9660/Joliet/RockRidge/UDF creation & reading. |
| **`IOStorageFamily`** | `Kernel/Extensions/IOStorageFamily/` | Apple OSS | `APSL-2.0` | In-kernel `IOBlockStorageDevice`, `IOBlockStorageDriver`, `IOGUIDPartitionScheme`, `IOApplePartitionScheme`, `IOFDiskPartitionScheme`, `IOMediaBSDClient`. |

### 3.2 Explicitly Audited & REJECTED GPL / LGPL / CDDL Traps

| Upstream Project | Repo URL | License | Verdict & Reason |
| :--- | :--- | :--- | :--- |
| **`dmg2img`** (vu1tur / Lekensteyn) | `https://github.com/Lekensteyn/dmg2img` | **`GPL-2.0`** | **REJECTED.** Copyleft `GPL-2.0` forbidden in EdenOS Base OS. |
| **`darling-dmg`** (DarlingHQ) | `https://github.com/darlinghq/darling-dmg` | **`GPL-3.0`** | **REJECTED.** Copyleft `GPL-3.0` forbidden; also FUSE-only read-only architecture. |
| **`libdmg-hfsplus`** (planetbeing / Mozilla) | `https://github.com/planetbeing/libdmg-hfsplus` | **`GPL-3.0`** | **REJECTED.** Copyleft `GPL-3.0` forbidden; Chromium's own `README.chromium` also flags it as unsafe for untrusted inputs. |
| **`7-Zip` / `p7zip`** | `https://www.7-zip.org/` | **`LGPL-2.1` + unRAR** | **REJECTED.** `LGPL` + non-free unRAR restriction forbidden in Base OS. |
| **`cdrtools` / `genisoimage` (`cdrkit`)** | `https://sourceforge.net/projects/cdrtools/` / Debian `cdrkit` | **`CDDL-1.0` / `GPL-2.0`** | **REJECTED.** `GPL-2.0` / `CDDL` avoided; `contrib/libarchive` (`BSD-2-Clause`) already provides ISO-9660/UDF generation. |

### 3.3 Permissive Reference Implementations Audited

| Project | Repo URL | Language & License | Assessment for EdenOS |
| :--- | :--- | :--- | :--- |
| **`dmgwiz`** (`v1.1.1`) | `https://github.com/citruz/dmgwiz` | Rust (`MIT`) | Clean permissive reference for UDIF `koly`/`mish` and `encrcdsa` v1/v2 decryption, but Rust-only, extraction-only (no block device, no `ULMO`/LZMA, no CRC-32 verify, no sparse/write). |
| **`apple-dmg`** (`v0.5`) | `https://crates.io/crates/apple-dmg` | Rust (`Apache-2.0 OR MIT`) | Permissive reference for UDIF/GPT parsing, but Rust-only and lacks `IOBlockStorageDevice`, `encrcdsa`, `UDSB`, and `hdiutil` semantics. |
| **`libNeoAppleArchive`** | `https://github.com/0xilis/libNeoAppleArchive` | C (`MIT`) | Permissive reference for `YAA1`/`AA01` TLV wire format and AEA profiles, **but** explicitly declares it is *not* API-compatible with Apple's `AppleArchive.framework` (`AAArchiveStream`/`AAByteStream`) and bundles its own `lzfse`/`lzraven` submodules. |

**Recommendation:** Implement `IOEdenDiskImage.kext`, `diskimagesiod`, `DiskImages2.framework`, `/usr/bin/hdiutil`, and `AppleArchive.framework` + `/usr/bin/aa` as clean, first-party **`MPL-2.0`** C11/ObjC components that **exclusively call EdenOS's existing permissive in-tree libraries** (`zlib`, `libbz2`, `libcompression`, `liblzma`, OpenSSL 3.5 `libcrypto.3`, `libxml2`/`CoreFoundation`, `libarchive`). This achieves 100% upstream-first codec/crypto reuse, zero GPL/LGPL contamination, zero duplicate vendoring, and exact Apple binary ABI compatibility.

---

## 4. Dual-Arch Constraints (`arm64` HVF + `amd64` TCG) & Staged Work Packages (`P8-DMG-1` .. `P8-DMG-4`)

### 4.1 Dual-Arch Correctness & TCG Safety Invariants

1. **Explicit Endianness Discipline:**
   - **Big-endian on disk:** UDIF `koly` trailer, `mish` header, 40-byte `blkx` run entries, `encrcdsa` v1/v2 headers, `encrcdsa` 32-bit chunk IV indices, `.sparseimage` `sprs` header/band map, and APM `Block0`/`dpme`.
   - **Little-endian on disk:** GPT headers/entries, APFS `nx_superblock_t`, `AppleArchive` `YAA1` `header_size` and TLV integer fields.
   - Use `<libkern/OSByteOrder.h>` (`OSSwapBigToHostInt64`, `OSSwapLittleToHostInt32`, etc.) or explicit byte-shift helpers (`read_be64`, `read_le16`) everywhere — never cast raw byte buffers directly to packed structs.
2. **Alignment Safety on `arm64`:** `mish` Base64-decoded buffers and `YAA1` TLV streams are arbitrarily byte-aligned. Always use `memcpy()` into aligned locals rather than unaligned pointer dereferences to avoid `arm64` alignment faults and UB under `-O2`.
3. **`amd64` QEMU TCG `-mno-avx -mno-avx2` Compliance:**
   - Every new `Makefile` (`IOEdenDiskImage`, `diskimagesiod`, `DiskImages2`, `hdiutil`, `AppleArchive`, `aa`) AND the existing `CoreServices/DiskImageMounter/Makefile` (currently missing these flags) MUST pass `-mno-avx -mno-avx2` when `ARCH == amd64`/`x86_64` to avoid `SIGILL` under QEMU TCG.
   - OpenSSL 3.5 (`libcrypto.3.dylib`) uses runtime `CPUID` dispatch and is already verified TCG-safe on `amd64`.
4. **Deterministic Host-Generated QEMU Test Fixtures:**
   - Generate fixtures once on the macOS host using Apple's native `/usr/bin/hdiutil` and `/usr/bin/aa`, then mount/verify inside both `arm64` HVF and `amd64` TCG EdenOS QEMU guests:
     - `fixture-udzo-hfs.dmg` (`hdiutil create -format UDZO -fs HFS+`)
     - `fixture-ulfo-apfs.dmg` (`hdiutil create -format ULFO -fs APFS`)
     - `fixture-ulmo-hfs.dmg` (`hdiutil create -format ULMO -fs HFS+`)
     - `fixture-udbz-hfs.dmg` (`hdiutil create -format UDBZ -fs HFS+`)
     - `fixture-enc-aes256.dmg` (`hdiutil create -format UDZO -encryption AES-256 -stdinpass`)
     - `fixture-tm.sparsebundle` (`hdiutil create -type SPARSEBUNDLE -fs HFS+ -size 64m`)
     - `fixture-sla.dmg` (UDIF with embedded `LPic`/`STR#`/`TEXT` SLA resource fork)
     - `fixture-sdk.aar` (`aa archive -a lzfse -d <dir> -o fixture-sdk.aar`)

### 4.2 Staged, Strictly File-Disjoint Work Packages (`P8-DMG-1` .. `P8-DMG-4`)

| WP ID | Title | Strictly Owned Paths (Zero Overlap) | Dependencies | Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG) |
| :--- | :--- | :--- | :--- | :--- |
| **`P8-DMG-1`** | **Kernel Virtual Block Device & `diskimagesiod` + `DiskImages2.framework`** | `Kernel/Extensions/IOEdenDiskImage/**`, `Kernel/Extensions/Makefile` (1-line `SUBDIR` append), `CoreServices/diskimagesiod/**`, `PrivateFrameworks/DiskImages2/**` | `P8-FS-1..2`, `P8-NET-1` (OpenSSL 3.5), `P8-ACCEL-4` (`libcompression`) | Boot `arm64` + `amd64` QEMU; attach host-created `UDZO`, `ULFO`, `ULMO`, `UDBZ`, `UDSP`, `UDSB`, and AES-256 `encrcdsa` fixtures via `DiskImages2` test harness; confirm `/dev/diskN` + `diskNsM` appear in `diskutil list`, `mount_hfs`/`mount_apfs` mount cleanly, SHA-256 of extracted payload matches host 100%, R/W write + `compact` + clean `detach` leaves zero leaked `IOMedia` or kernel panics. |
| **`P8-DMG-2`** | **`/usr/bin/hdiutil` Full CLI & `-plist` Contract** | `BSD/usr.bin/hdiutil/**`, `BSD/usr.bin/Makefile` (1-line `SUBDIR` append) | `P8-DMG-1` | Run full Homebrew Cask idiom (`yes \| hdiutil attach -nobrowse -noverify -noautoopen -plist fixture-sla.dmg`), parse XML plist with `plutil -lint`, verify `hdiutil info -plist`, `hdiutil imageinfo -plist`, `hdiutil verify`, `hdiutil create -srcfolder -format UDZO/ULFO/UDSB -encryption AES-256`, `hdiutil convert`, `hdiutil compact`, `hdiutil makehybrid -iso -joliet`, and `hdiutil detach` on both `arm64` and `amd64`. Cross-verify EdenOS-created `.dmg` attaches cleanly on host macOS `hdiutil verify`! |
| **`P8-DMG-3`** | **`AppleArchive.framework` & `/usr/bin/aa` (`.aar`/`.yaa`)** | `Frameworks/AppleArchive/**`, `BSD/usr.bin/aa/**`, `Frameworks/Makefile` & `BSD/usr.bin/Makefile` (1-line `SUBDIR` appends) | `P8-ACCEL-4` (`libcompression`) | Extract host-created `fixture-sdk.aar` (`LZFSE`, `LZMA`, `ZLIB`, `LZ4`) inside `arm64` + `amd64` guests preserving symlinks/modes/xattrs; create new `.aar` inside EdenOS via `/usr/bin/aa archive -t 4` and verify host macOS `/usr/bin/aa extract` decodes it bit-for-bit; run C ABI unit tests (`AAArchiveStream`, `AAByteStream`, `AACompressionOutputStream`). |
| **`P8-DMG-4`** | **Harmony `DiskImageMounter.app` UI Overhaul** | `CoreServices/DiskImageMounter/**` (rebase onto `DiskImages2`/`hdiutil`; fix `Makefile` `-mno-avx -mno-avx2`) | `P8-DMG-2`, `P8-FS-2` | Functional gate on `arm64` + `amd64`: double-click/open `.dmg`, `.sparsebundle`, and AES-256 encrypted `.dmg` -> verify passphrase sheet unlock, progress sheet, auto-open in **Atlas**, and clean Eject. **Visual Craft Gate (Non-Negotiable):** Boot QEMU, capture `2x` Retina Light + Dark QMP PNG screenshots of both the mount progress sheet and encrypted-`.dmg` passphrase sheet, visually critique against `/Users/ariya/eden-os/desktop-mockup.jpeg` (verifying heavy Gaussian backdrop blur is OFF by default, Phosphor `MIT` icons, crisp Retina typography, zero Apple trademarks), and run `>= 2` critique-and-fix passes. |

---

## 5. Open Architectural Questions & Risks for Director Review

1. **Coordinating `CoreServices/DiskImageMounter/**` with `P8-SEC-4`:** `Docs/fleet/ROADMAP.md:427` currently lists `CoreServices/DiskImageMounter/**` under `P8-SEC-4` alongside `IOEdenCrypt.kext` and `fdesetup`. **Recommendation:** Reassign encrypted-`.dmg` (`encrcdsa`) and `DiskImageMounter.app` exclusively to `P8-DMG-1` + `P8-DMG-4` so `P8-SEC-4` stays focused on LUKS2 / FileVault FDE (`IOEdenCrypt.kext`, `edencrypt`, `fdesetup`) with zero merge conflict.
2. **Deprecation of `dmg_fuse.c` & `hfs_extract.c`:** Once `P8-DMG-1` (`IOEdenDiskImage.kext` + `diskimagesiod`) proves dual-arch green, should `P8-DMG-4` remove `CoreServices/DiskImageMounter/{dmg_fuse.c,hfs_extract.c}` completely or retain a fallback behind `DMG_MOUNTER_FORCE_EXTRACT=1`? **Recommendation:** Remove `dmg_fuse.c` to eliminate duplicate UDIF/HFS/APFS parsers and single-source everything through `DiskImages2`, keeping `/usr/bin/dmg` (`tools/image/dmg/`) untouched as the standalone strict-Denim extractor.
3. **APFS Read-Write `.dmg` Creation (`hdiutil create -fs APFS`):** EdenOS currently ships read-only `mount_apfs` (`BSD/sbin/mount_apfs/mount_apfs.c`) and read-write `newfs_hfs` + `hfs.kext`. Until a write-capable `newfs_apfs` / APFS driver lands, `hdiutil create` should default to `HFS+` (`-fs HFS+`) and return a clear diagnostic if `-fs APFS` creation is requested, while `hdiutil attach` supports **reading** both HFS+ and APFS `.dmg`/`.sparsebundle` images natively via `mount_hfs` and `mount_apfs`.
4. **Apple Encrypted Archive (`.aea`) Scope in `P8-DMG-3`:** Standard `.aar`/`.yaa` covers Xcode/SDK/CLI usage; Apple OTA `.aea` (HKDF-SHA256 + AES-CTR + ECDSA-P256 signed envelopes) is rarely needed by third-party macOS apps. **Recommendation:** Implement full `.aar`/`.yaa` + `AppleArchive.framework` C/Swift ABI in `P8-DMG-3` and defer `.aea` symmetric/ECDSA profiles to a follow-up ticket unless OTA ingestion is prioritized.
5. **Virtual Disk Resource Limits:** Cap concurrent `IOEdenDiskImageDevice` attachments at `32` units (4 MiB shared ring each, allocated on-demand on attach and freed on detach) to bound wired kernel memory in 2–4 GiB QEMU VMs.
