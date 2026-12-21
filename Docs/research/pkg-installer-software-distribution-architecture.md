<!-- SPDX-License-Identifier: MPL-2.0 -->
# EdenOS macOS `.pkg` / `.mpkg` Software Packaging, Receipt Database, Installer CLI/GUI & Third-Party Distribution Architecture

**Status:** Research & Architecture Specification (Slot #6 — Read-Only Architect)  
**Date:** 2026-12-21  
**Target Architectures:** `arm64` (HVF) & `amd64` (TCG)  
**Policy Compliance:** Upstream-First (Zero GPL/AGPL; permissive licenses only: MIT, BSD-2/3-Clause, Apache-2.0, ISC, MPL-2.0, APSL-2.0, 0BSD) · FREEDOM Policy (Full Unix permissions + transparent signature inspection; zero Gatekeeper/notarization/quarantine installation blocks)

---

## Executive Summary

Unmodified macOS software distribution relies on three tightly coupled pillars: (1) flat `.pkg`/`.mpkg` installer archives (`xar` + `Distribution` XML/JS + `PackageInfo` + `pbzx`/`gzip` `cpio` `Payload` + `BOMStore` + `Scripts`), (2) the persistent receipt database (`/var/db/receipts/<id>.{plist,bom}`) queried by `/usr/sbin/pkgutil`, `/usr/bin/lsbom`, and Homebrew Cask, and (3) both headless CLI (`/usr/sbin/installer`) and interactive GUI (`/System/Library/CoreServices/Installer.app`) front-ends backed by a shared `PackageKit.framework`.

Our codebase audit reveals that EdenOS already has a surprisingly strong foundation—including dual-arch `/usr/lib/libarchive.2.dylib` (with `xar` read/write and `liblzma`/`xz` compiled in), dual-arch `/usr/lib/libxar.1.dylib` (Apple OSS `BSD-3-Clause`), dual-arch `OpenSSL 3.5.10 LTS` (`libcrypto.3.dylib`), dual-arch `JavaScriptCore.framework` (`P8-WEB-1`), Facebook `xcbuild`'s BSD-3-Clause `libbom` in-tree, and a working Phase 7 `CoreServices/Installer.app` (`P7-T13`)—yet **seven critical production gaps** block unmodified real-world `.pkg` installers (Python.org, Node.js, Go, AWS CLI, Homebrew Cask `pkg` stanzas, audio plugins, Apple CLT) and `Sparkle`-based app auto-updaters:

1. **Missing canonical CLI binaries:** `/usr/sbin/installer`, `/usr/sbin/pkgutil` (only a 4-flag Denim subset exists at `/usr/bin/pkgutil`), `/usr/bin/mkbom`, `/usr/bin/pkgbuild`, `/usr/bin/productbuild`, `/usr/bin/xattr`, and `/usr/bin/hdiutil` are absent from both `sysroot-arm64` and `sysroot-amd64`.
2. **Broken `pbzx` + XZ in `/usr/bin/pkgutil` & 512 MiB RAM cap in `Installer.app`:** `tools/clt/pkgutil/src/pbzx.den` parses a 12-byte chunk header instead of Apple's 16-byte `(uint64 uncomp_len, uint64 comp_len)` header and rejects XZ chunks outright; `CoreServices/Installer/pkg_payload.c` buffers entire decompressed CPIO payloads in RAM up to a 512 MiB hard cap and drops hardlinks, `uid`/`gid`, `chflags`, and `xattr`s.
3. **Zero `Distribution` JS evaluation:** `CoreServices/Installer/pkg_engine.m` ignores `<script>`, `<installation-check>`, `<volume-check>`, `<choices-outline>` dynamic predicates, `<license>`, `<conclusion>`, `<relocate>`, and `auth="root"`.
4. **Zero X.509/CMS signature verification & incomplete `libxar`:** `tools/build-xar.sh` explicitly disables `HAVE_LIBLZMA` and omits `libcrypto.3.dylib`, while `/usr/bin/xar` (Denim) is read-only without `-c`, `--dump-toc`, or `<signature>` support.
5. **No `PackageKit.framework` & no receipt query/uninstall stack:** Install logic lives inside `Installer.app` rather than a shared private framework, and `/usr/bin/pkgutil` cannot query `/var/db/receipts/` (`--pkgs`, `--files`, `--pkg-info-plist`, `--forget`), which breaks Homebrew Cask `pkg` install/uninstall immediately.
6. **Incomplete `ditto` & missing `xattr`:** `BSD/usr.bin/ditto/ditto.c` ignores `-k` (`--keepParent`), `-j`, `--sequesterRsrc`, hardlinks, and xattrs; `/usr/bin/xattr` is missing, breaking `brew install --cask` quarantine stripping and `Sparkle` extraction.
7. **No `authd`/`SecurityAgent` (`P8-SEC-3`) elevation & incomplete `Installer.app` Harmony UX:** `Installer.app` cannot elevate for `auth="root"` packages when launched by a non-root user, lacks signature inspection UI, license sheet, choice customization, and has not completed Harmony `2x` Retina Light/Dark visual critique.

---

## 1. Exact EdenOS Codebase Gap Audit (`file:line` Evidence)

### 1.1 Archive, Compression, XML, Crypto & JS Substrates

| Subsystem | Exact Codebase Path & Lines | Dual-Arch Status (`arm64` + `amd64`) | Verified Capabilities & Concrete Gaps |
|---|---|---|---|
| **`libarchive` (`3.5.3`)** | `contrib/libarchive/config.h:5,151,630,648,675-687,736,1075`; `BSD/lib/libarchive/Makefile:14`; `tools/tests/C2-build.sh:26-36,70-79` | **PRESENT** (`sysroot-{arm64,amd64}/usr/lib/libarchive.2.dylib`, compat `9.0.0`, current `9.2.0`) | `config.h:678,681` comment out `HAVE_LIBXML_XMLREADER_H` / `HAVE_LIBXML_XMLWRITER_H`, **but `tools/tests/C2-build.sh:34` overrides them with `-DHAVE_LIBXML2=1 -DHAVE_LIBXML_XMLREADER_H=1 -DHAVE_LIBXML_XMLWRITER_H=1`** and links `libz.1.dylib`, `libbz2.1.0.dylib`, `liblzma.5.dylib`, `libiconv.2.dylib`, `libxml2.2.dylib`. Verified via `nm -gU` on both sysroots: `_archive_read_support_format_xar`, `_archive_write_set_format_xar`, `_archive_read_support_format_cpio`, `_archive_write_set_format_cpio_{odc,newc,bin,pwb}`, `_archive_read_support_filter_{gzip,xz,lzma}`, and `_archive_write_add_filter_{gzip,xz,lzma}` are **all compiled in and exported on both arches**. **Gap:** `HAVE_LIBZSTD` / `HAVE_ZSTD_H` are `#undef` (`config.h:687,1075`) and `libzstd` is not linked; `HAVE_LIBCRYPTO` is `#undef` (`config.h:636`, uses CommonCrypto via `ARCHIVE_CRYPTO_*_LIBSYSTEM 1` at `config.h:33,69,93,123,141`). |
| **`libxar` (Apple OSS)** | `tools/build-xar.sh:21,115-171`; in-tree copy also at `Developer/Default.xctoolchain/xar/` | **PRESENT** (`sysroot-{arm64,amd64}/usr/lib/libxar.1.dylib`, compat `1.0.0`, current `1.3.0`) | Built from `apple-oss-distributions/xar` (`BSD-3-Clause`), links `libz.1.dylib`, `libbz2.1.0.dylib`, `libxml2.2.dylib`. **Gaps:** (1) `tools/build-xar.sh:133` explicitly `#undef HAVE_LIBLZMA` and omits `liblzma.5.dylib`; (2) omits `libcrypto.3.dylib` (OpenSSL), so XAR CMS/X.509 signature helpers cannot verify OpenSSL chains; (3) does not build/stage the `/usr/bin/xar` CLI from `xar/src/xar.c`. |
| **`liblzma` (`XZ 5.8.3`)** | `Libraries/liblzma/Makefile:1-97` (`0BSD`) | **PRESENT** (`sysroot-{arm64,amd64}/usr/lib/liblzma.5.dylib`, compat `6.0.0`, current `6.3.0`) | Full 114-symbol XZ Utils 5.8.3 including `stream_decoder_mt.c` and `stream_encoder_mt.c` + ARM64/x86 BCJ filters. Ready for direct linking by streaming `pbzx` decoder and `libxar`. |
| **`libxml2` (`2.9.13`)** | `Libraries/libxml2/Makefile:1-12` (`MIT`) | **PRESENT** (`sysroot-{arm64,amd64}/usr/lib/libxml2.2.dylib`) | Full XML DOM, `xmlReader`, `xmlWriter`, XPath. Already linked by both `libarchive` and `libxar`. |
| **`OpenSSL 3.5.10 LTS`** | `tools/build-net-crypto-upstream.sh:4-10,24,180-232` (`Apache-2.0`) | **PRESENT** (`sysroot-{arm64,amd64}/usr/lib/libcrypto.3.dylib`, `libssl.3.dylib`, `/etc/ssl/cert.pem`) | Full `libcrypto` with `CMS_verify`, `CMS_get0_signers`, `X509_STORE_CTX`, `EVP_DigestVerify`, Ed25519 (`EVP_PKEY_ED25519`), and Mozilla CA bundle at `/etc/ssl/cert.pem`. Ready for `xar` CMS `<signature>` verification. |
| **`JavaScriptCore` (`P8-WEB-1`)** | `Frameworks/JavaScriptCore/Makefile:1-66`; `JSContext.h`, `JSContextRef.h`, `JSObjectRef.h`, `JSCoreObjC.m` | **PRESENT** (`sysroot-{arm64,amd64}/System/Library/Frameworks/JavaScriptCore.framework`) | Re-exports upstream WebKit JSCOnly (`BSD-2-Clause` + `LGPL-2.1` dynamic `.dylib`) with full Objective-C `JSContext`/`JSValue`/`JSExport` and C `JSGlobalContextCreate` APIs. Zero need for a second JS engine. |
| **`xcbuild/libbom`** | `Developer/Default.xctoolchain/xcbuild/Libraries/libbom/` (`Headers/bom/bom_format.h:1-130`, `Sources/bom.c`, `bom_tree.c`, `bom_memory.c`, `Tools/lsbom.cpp`, `Tools/dump_bom.c`) | **In-tree source only** (not staged to sysroot) | Facebook `xcbuild` (`BSD-3-Clause`, `Developer/Default.xctoolchain/xcbuild/LICENSE:1-25`) provides clean big-endian `BOMStore` + `BOMTree` reader/writer structs (`bom_header`, `bom_index`, `bom_variables`, `bom_tree`, `bom_tree_entry`). |

### 1.2 Packaging CLI Tools, `ditto`, `xattr`, LaunchServices & `Installer.app`

| Component | Exact Codebase Path & Lines | Sysroot Status (`arm64` / `amd64`) | Concrete Audit Findings & Gaps |
|---|---|---|---|
| **`/usr/bin/xar`** | `tools/denim/xar/src/main.den:1-460` | **PRESENT** (Denim read-only subset) | Only supports `-t`, `-x`, `-v`, `-C`, `-f` (`main.den:337`). **Missing:** `-c` (create), `--dump-toc`, `--extract-certs`, `--dump-header`, symlink extraction (`main.den:415-456` only handles `directory` and `file`), `bzip2`/`lzma`/`xz` entry encodings (`main.den:449`), and `<signature>` parsing. |
| **`/usr/bin/lsbom`** | `tools/denim/lsbom/src/main.den:1-385` | **PRESENT** (Denim read-only subset) | Parses `BOMStore` `Paths` B-tree and supports `-s`, `-f`, `-d`, `-l` (`main.den:315-345`). **Missing:** `-p <flags>` custom output columns (used by scripts and `pkgutil`), `-m` (mtime), `-c`/`-b` (device nodes), `-x` (no mode), `--arch`, `Size64` (>4 GiB files), and `HLIndex` (hardlinks). |
| **`/usr/bin/mkbom`** | *Not present* (`BSD/usr.bin/Makefile:19-23`) | **MISSING** (`arm64` & `amd64`) | Required to generate `/var/db/receipts/<id>.bom` for packages missing a `Bom` and required by `/usr/bin/pkgbuild`. |
| **`/usr/sbin/pkgutil` & `/usr/bin/pkgutil`** | `tools/clt/pkgutil/src/main.den:1-278`, `pbzx.den:1-66`; `BSD/usr.sbin/Makefile:7` | `/usr/sbin/pkgutil`: **MISSING**; `/usr/bin/pkgutil`: **PRESENT** (4-flag subset) | Only supports `--expand`, `--bom`, `--payload-files`, `--payload-extract` (`main.den:7`). **Bugs & Gaps:** (1) `pbzx.den:42-51` parses a wrong 12-byte chunk header (`clen: u64, flags: u32`) instead of Apple's 16-byte `(uncomp_len: u64, comp_len: u64)`; (2) `main.den:198` hard-errors on XZ `pbzx` chunks (`"pbzx payload uses XZ compression, which is not supported yet"`); (3) missing all receipt DB queries (`--pkgs`, `--pkgs=<regex>`, `--files`, `--only-files`, `--only-dirs`, `--pkg-info`, `--pkg-info-plist`, `--file-info`, `--forget`), `--expand-full`, `--flatten`, `--check-signature`, `--volume`; (4) wrong canonical path (`/usr/bin/pkgutil` vs macOS `/usr/sbin/pkgutil` hardcoded by Homebrew Cask). |
| **`/usr/sbin/installer`** | *Not present* (`BSD/usr.sbin/Makefile:7`) | **MISSING** (`arm64` & `amd64`) | `CoreServices/Installer/Installer.m:735-830` only exposes custom `--inspect` / `--install` / `--target` flags on the GUI binary, NOT Apple's `/usr/sbin/installer` CLI (`-pkg`, `-target`, `-verboseR`, `-dumplog`, `-pkginfo`, `-showChoiceChangesXML`, `-applyChoiceChangesXML`, `-allowUntrusted`, `-plist`). |
| **`/usr/bin/pkgbuild` & `/usr/bin/productbuild`** | *Not present* (`BSD/usr.bin/Makefile:19-23`) | **MISSING** (`arm64` & `amd64`) | Notice `tools/tests/HB-P7-pkg-installer-gate.sh:177,232,272` had to invoke host macOS `/usr/bin/pkgbuild` and `/usr/bin/productbuild` to build test fixtures because EdenOS cannot build `.pkg` files natively yet. |
| **`/usr/bin/xattr`** | *Not present* (`BSD/usr.bin/Makefile:19-23`; kernel `vfs_xattr` and `<sys/xattr.h>` exist) | **MISSING** (`arm64` & `amd64`) | Syscalls `getxattr`/`setxattr`/`listxattr`/`removexattr` exist in XNU and `libSystem`, but the `/usr/bin/xattr` CLI (`-l`, `-p`, `-w`, `-d`, `-c`, `-r`, `-s`) is missing. Homebrew Cask invokes `/usr/bin/xattr -d com.apple.quarantine` and `-r`. |
| **`/usr/bin/ditto`** | `BSD/usr.bin/ditto/ditto.c:1-289` | **PRESENT** (`arm64` & `amd64`) | Uses `copyfile(3)` and `libarchive`. **Gaps:** `-k`/`--keepParent` is parsed (`ditto.c:262`) but never applied; `-j` is ignored (`ditto.c:267-268`); default `-c` writes zip instead of CPIO unless `-k` is passed; missing `--sequesterRsrc`, `--rsrc`, `-V`, `--bom`; `extract_one` (`ditto.c:167-212`) skips hardlinks, xattrs, and `chflags`. |
| **`CoreServices/Installer.app`** | `CoreServices/Installer/{Installer.m,pkg_engine.h,pkg_engine.m,pkg_payload.h,pkg_payload.c,Info.plist,Makefile}` | **PRESENT** (`arm64` & `amd64`, verified by `HB-P7-pkg-installer-gate.sh`) | **Confirmed: `CoreServices/Installer.app` IS the macOS `.pkg`/`.mpkg` installer (`com.apple.installer`), NOT the OS disk installer** (OS disk/Live-USB installer is separate under `P8-HW` in `Docs/research/baremetal-boot-installer-oobe-ota-architecture.md`). **Gaps:** (1) `pkg_engine.m:351` shells out to `/usr/bin/pkgutil --expand`; (2) no Distribution JS evaluation (`pkg_engine.m:241-333` only parses `<title>`, `<welcome>`, `<readme>`, `<pkg-ref>`); (3) `pkg_engine.m:492-498` sets `DSTVOLUME` but omits `TARGET_VOLUME` and `INSTALLER_SECURE_TEMP`; (4) `pkg_payload.c:83` caps in-memory decompressed CPIO at 512 MiB and drops hardlinks, `uid`/`gid`, `chflags`, and `xattr`s; (5) no rollback on failure; (6) no X.509/CMS signature check or display; (7) no `authd`/`SecurityAgent` elevation; (8) no Customize choices or License agreement step. |
| **`LaunchServices` UTI Binding** | `Frameworks/CoreServices/LaunchServices/LSRegistry.c:432,755-768`; `UTCoreTypes.h:1-91`; `CoreServices/Installer/Info.plist:25-60` | **PARTIAL** | `Installer.app/Contents/Info.plist:25-60` correctly declares `pkg`/`mpkg` extensions and UTIs (`com.apple.installer-package-archive`, `com.apple.installer-package`, `com.apple.installer-meta-package`). **Gaps:** `LSRegistry.c:755-768` (`kUTIMap`) omits `pkg` and `mpkg` (so `UTTypeCreatePreferredIdentifierForTag("public.filename-extension", "pkg")` returns `NULL`), and `LSRegistry.c:432` lists `.pkg` in `is_package_path()` (for legacy bundle `.pkg` dirs) without declaring `com.apple.installer-package-archive` conformance to `public.archive`/`public.data`. |
| **`PrivateFrameworks/PackageKit.framework`** | *Not present* (`PrivateFrameworks/` only has `CoreAutoLayout`, `CoreUI`, `CoreUtils`, `UIFoundation`, `ktrace`) | **MISSING** (`arm64` & `amd64`) | Required as the single shared engine behind `/usr/sbin/installer`, `/usr/sbin/pkgutil`, and `CoreServices/Installer.app`, and linked dynamically by third-party macOS installer tools. |
| **`/var/db/receipts/`** | Created on-demand by `pkg_engine.m:546` | **MISSING** from base sysroot | Base sysroot should pre-stage `/var/db/receipts` (`0755 root:wheel`) so read-only `pkgutil --pkgs` succeeds cleanly on a fresh boot. |

---

## 2. First-Principles Apple/macOS `.pkg` & Distribution Mechanism Analysis

### 2.1 Flat `.pkg` / Product Archive Wire Format

A modern macOS flat `.pkg` (component package or multi-component product/distribution archive) is a **XAR 1.x** container (`xar!` magic):

1. **XAR Binary Header (28 bytes, big-endian):**
   - `0x00`: `magic[4]` = `"xar!"` (`0x78617221`)
   - `0x04`: `size` (`uint16_t`, typically `28`)
   - `0x06`: `version` (`uint16_t`, `1`)
   - `0x08`: `toc_length_compressed` (`uint64_t`)
   - `0x10`: `toc_length_uncompressed` (`uint64_t`)
   - `0x18`: `cksum_alg` (`uint32_t`: `0`=none, `1`=SHA-1, `2`=MD5, `3`=SHA-256, `4`=SHA-512)
2. **Compressed XML Table of Contents (TOC):**
   - Zlib-compressed UTF-8 XML starting at byte `header.size`, followed immediately by the **heap** at `heap_base = header.size + toc_length_compressed`.
   - `<toc>` contains:
     - `<checksum style="sha1|sha256"><offset>0</offset><size>20|32</size></checksum>` — hash of the compressed TOC stored at the start of the heap.
     - `<signature style="RSA">` and/or `<x-signature style="CMS">` — `<offset>` and `<size>` in heap pointing to raw RSA signature bytes or a DER-encoded PKCS#7/CMS `SignedData` blob (with embedded timestamp + certificate chain), plus `<KeyInfo xmlns="http://www.w3.org/2000/09/xmldsig#"><X509Data><X509Certificate>...</X509Certificate></X509Data></KeyInfo>` base64-encoded leaf + intermediate DER certificates.
     - `<file id="N">` tree — `<name>`, `<type>` (`file`/`directory`/`symlink`), `<mode>`, `<uid>`, `<gid>`, `<data>` (`<offset>`, `<length>`, `<size>`, `<encoding style="application/octet-stream|application/x-gzip|application/x-bzip2|application/x-lzma">`, `<extracted-checksum>`, `<archived-checksum>`).
3. **Component vs. Distribution Layout:**
   - **Component `.pkg`:** Top-level `PackageInfo`, `Bom`, `Payload`, optional `Scripts` (gzipped CPIO).
   - **Distribution `.pkg` (Product Archive):** Top-level `Distribution` XML, optional `Resources/` (localized `.lproj/` Welcome/ReadMe/License/Conclusion/background assets), and one or more `<Component>.pkg/` directories each containing `PackageInfo`, `Bom`, `Payload`, and optional `Scripts`.

### 2.2 `Distribution` XML & Sandboxed `Distribution` JS Evaluator (via In-Tree `JavaScriptCore`)

Real-world macOS `.pkg` installers (Python.org, Node.js, Go, AWS CLI, Homebrew Casks, Apple CLT) rely heavily on `Distribution` XML + embedded `<script>` blocks to check OS version, CPU architecture, disk space, and toggle `<choice>` visibility/selection:

- **XML Elements to Support:**
  - `<title>`, `<welcome file="..."/>`, `<readme file="..."/>`, `<license file="..."/>`, `<conclusion file="..."/>`, `<options customize="allow|always|never" require-scripts="false" hostArchitectures="arm64,x86_64" rootVolumeOnly="true"/>`, `<domains enable_anywhere="..." enable_currentUserHome="..." enable_localSystem="..."/>`.
  - `<installation-check script="..."/>` and `<volume-check script="..."/>` — invoke JS functions returning `true`/`false` or setting `my.result.{type,title,message}` (`Fatal`, `Warning`, `Notice`).
  - `<choices-outline><line choice="..."/></choices-outline>` and `<choice id="..." title="..." description="..." start_selected="..." start_enabled="..." start_visible="..." selected="..." enabled="..." visible="..." customLocation="..." customLocationAllowAlternateVolumes="..."><pkg-ref id="..."/></choice>`.
  - `<pkg-ref id="..." version="..." installKBytes="..." auth="root|none" onConclusion="None|RequireRestart|RequireLogout">#Sub.pkg</pkg-ref>`.
- **Sandboxed `JavaScriptCore` Host Bridge (`P8-WEB-1` — Zero Duplicate JS Engines):**
  - Instantiate a dedicated `JSGlobalContextCreate(NULL)` (or `JSContext` via `JavaScriptCore.framework`) per package inspection/install session.
  - Inject the exact Apple Installer JS standard object model:
    - `system.version`: `{ ProductName: "macOS", ProductVersion: "15.0", ProductBuildVersion: "24A335", ProductUserVisibleVersion: "15.0" }` (read from `/System/Library/CoreServices/SystemVersion.plist` or `sw_vers`).
    - `system.compareVersions(vA, vB)` — Apple numeric dot-separated comparator returning `-1`, `0`, `1`.
    - `system.sysctl(name)` — whitelisted read-only `sysctlbyname(3)` (`hw.machine`, `hw.ncpu`, `hw.memsize`, `hw.optional.arm64`, `hw.cputype`, `hw.cpusubtype`, `kern.osrelease`, `machdep.cpu.brand_string`).
    - `system.files`: `fileExistsAtPath(p)`, `plistAtPath(p)`, `bundleAtPath(p)` (read-only).
    - `system.applications`: `fromIdentifier(bundleId)` (backed by `LSCopyApplicationURLsForBundleIdentifier`).
    - `system.ioregistry`: `fromPath(path)`, `matchingClass(cls)` (safe stub returning `null`/empty array when IOKit node is absent, never throwing).
    - `system.log(msg)`, `system.localizedString(key)`, `system.localizedStandardString(key)`, `system.localizedStringWithFormat(key, ...)`.
    - `my.target`: `{ mountpoint, availableKilobytes, systemVersion, receiptForIdentifier(id) }` (reads `/var/db/receipts/<id>.plist`).
    - `my.choice`: `{ id, selected, enabled, visible, packageUpgradeAction }` (dynamic getter/setter bound to choice model).
    - `my.result`: `{ type, title, message }`.
  - **Safety:** Never expose arbitrary process execution (`system.run` / `system.runOnce`) unless explicitly enabled for legacy trusted scripts; cap JS execution watchdog to 5 seconds so malformed scripts cannot hang `Installer.app`.

### 2.3 Component `PackageInfo` XML

- `<pkg-info format-version="2" identifier="..." version="..." install-location="/..." auth="root|none" relocatable="true|false" postinstall-action="none|restart|logout">`
- `<payload numberOfFiles="..." installKBytes="..."/>`
- `<bundle id="..." CFBundleIdentifier="..." path="./Foo.app" CFBundleShortVersionString="..." CFBundleVersion="..."/>`
- `<bundle-version><bundle id="..."/></bundle-version>`
- `<relocate><bundle id="..."/></relocate>` — resolve existing installed bundle via `LSCopyApplicationURLsForBundleIdentifier` if `relocatable="true"` and target is `/`.
- `<scripts><preinstall file="./preinstall"/><postinstall file="./postinstall"/></scripts>` — honor custom script filenames in addition to default `preinstall`/`postinstall` (and legacy `preflight`/`postflight`).

### 2.4 Streaming `Payload` & `pbzx` Architecture (Zero-OOM)

`CoreServices/Installer/pkg_payload.c` currently loads the entire compressed `Payload` and buffers the entire uncompressed CPIO stream in RAM (capped at 512 MiB). Real-world packages (e.g., Apple CLT > 1.5 GiB, Xcode SDKs, DAW sample libraries) exceed this cap.

**Streaming Pipeline Design (`libpkgkit` / `libpbzx`):**
1. **Magic Detection on First 16 Bytes:**
   - `"pbzx"` (`0x70627A78`):
     - Header: 4-byte magic `"pbzx"` + 8-byte big-endian `flags` (`uint64_t`, chunk size/flags; bit 24 = `0x01000000` indicates more chunks).
     - Loop while `flags & (1ULL << 24)` (or until EOF):
       - Read 16-byte chunk header: `uint64_t flags_or_uncomp` (big-endian; lower 24 bits / value = uncompressed chunk length, typically 16 MiB = `0x01000000`) + `uint64_t comp_len` (big-endian).
       - If `comp_len == 0x01000000` (uncompressed chunk, i.e., `comp_len == uncomp_len` and does not start with XZ magic): stream `comp_len` raw bytes directly to the CPIO sink.
       - Else if first 6 bytes == `0xFD '7' 'z' 'X' 'Z' 0x00`: stream `comp_len` bytes through `lzma_stream_decoder(&strm, UINT64_MAX, LZMA_CONCATENATED)` (linked directly to `/usr/lib/liblzma.5.dylib`) in 64 KiB slices into the CPIO sink.
       - Else if first 2 bytes == `0x1F 0x8B`: stream through `zlib` `inflateInit2(&zs, 15 + 32)`.
       - Note: Validate XZ footer `"YZ"` (`0x59 0x5A`) on each XZ chunk.
   - `0x1F 0x8B`: gzip-compressed CPIO stream.
   - `0xFD 0x37 0x7A 0x58 0x5A 0x00`: raw XZ-compressed CPIO stream.
   - `070707` / `070701` / `070702`: uncompressed CPIO stream.
2. **Streaming CPIO Extraction via `libarchive.2.dylib`:**
   - Feed decoded 64 KiB chunks into `archive_read_open()` with custom read callback + `archive_read_support_format_cpio()` and `archive_write_disk_new()` with flags:
     - `ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_PERM | ARCHIVE_EXTRACT_FFLAGS | ARCHIVE_EXTRACT_XATTR | ARCHIVE_EXTRACT_SECURE_NODOTDOT | ARCHIVE_EXTRACT_SECURE_SYMLINKS`
     - Add `ARCHIVE_EXTRACT_OWNER` when `geteuid() == 0` (preserving `root:wheel` / `root:admin` ownership).
   - **Why `libarchive` instead of custom CPIO:** `libarchive.2.dylib` already handles `odc`, `newc`, `crc`, `bin`, **hardlink resolution (`nlink > 1`)**, `chflags`, `xattr`s, device nodes, FIFOs, and path-traversal hardening natively in constant ~2 MiB RAM!

### 2.5 Apple BOM (`BOMStore` / `BOMTree`) Binary Format Specification

Both `lsbom` (read) and `mkbom` (write) operate on Apple's big-endian `BOMStore` format:

- **Header (512 bytes at offset 0):**
  - `magic[8]` = `"BOMStore"`, `version` (`uint32_t` = `1`), `numberOfBlocks` (`uint32_t`), `indexOffset` (`uint32_t`), `indexLength` (`uint32_t`), `varsOffset` (`uint32_t`), `varsLength` (`uint32_t`).
- **Block Table (`BOMBlockTable` at `indexOffset`):**
  - `uint32_t count`, followed by `count` entries of `{ uint32_t address; uint32_t length; }` (index 0 is null block `{0,0}`), followed by `BOMFreeList` (`uint32_t count` + free spans).
- **Named Variables (`BOMVars` at `varsOffset`):**
  - `uint32_t count`, followed by `{ uint32_t blockIndex; uint8_t nameLen; char name[nameLen]; }`.
  - Standard variables: `"Paths"` (primary B-tree of files/dirs/symlinks), `"HLIndex"` (hardlink B-tree), `"Size64"` (64-bit file sizes for files >= 4 GiB), `"VIndex"` (version index), `"BomInfo"` (`version`, `numberOfPaths`, `numberOfInfoEntries`, per-arch `BOMInfoEntry`).
- **B-Tree (`BOMTree`):**
  - Header (21 bytes): `magic[4] = "tree"`, `version = 1`, `child` (root node block index), `blockSize` (typically 4096), `pathCount`, `unknown3 = 0`.
  - Nodes (`BOMPaths`): `uint16_t isLeaf`, `uint16_t count`, `uint32_t forward`, `uint32_t backward`, followed by `count` pairs of `{ uint32_t valueIndex; uint32_t keyIndex; }`.
  - Key block (`BOMPathIndices` / `BOMFile`): `uint32_t parent` (parent `BOMPathInfo1.id`, `0` for root `.`) + NUL-terminated component `name`.
  - Value block (`BOMPathInfo1`): `uint32_t id`, `uint32_t index` (block index of `BOMPathInfo2`).
  - Metadata block (`BOMPathInfo2`): `uint8_t type` (`1`=file, `2`=dir, `3`=symlink, `4`=dev), `uint8_t unknown0`, `uint16_t architecture`, `uint16_t mode` (POSIX `st_mode`), `uint32_t user`, `uint32_t group`, `uint32_t modtime`, `uint32_t size`, `uint8_t unknown1`, `uint32_t checksum` (CRC-32 / `cksum` POSIX polynomial `0x04C11DB7` for files/symlinks, or `devType` for devices), plus for symlinks (`type == 3`): `uint32_t linkNameLength` + NUL-terminated `linkName`.

### 2.6 `Scripts` Archive & Exact Apple Execution Environment

Component `Scripts` (gzipped CPIO) is extracted to a private mode-`0700` temp directory (`INSTALLER_TEMP`). Before `Payload` extraction, `preinstall` (or legacy `preflight`) executes; after `Payload` extraction, `postinstall` (or legacy `postflight`) executes:
- **Positional Arguments:**
  - `$0`: full path to script (e.g., `$INSTALLER_TEMP/preinstall`)
  - `$1`: full path to `.pkg` file (`PACKAGE_PATH`)
  - `$2`: default destination directory (`DSTROOT`, e.g., `/Applications` or `/usr/local`)
  - `$3`: target volume mountpoint (`TARGET_VOLUME`, e.g., `/`)
  - `$4`: root directory of running OS (`/`)
- **Required Environment Variables:**
  - `PACKAGE_PATH` = `$1`
  - `INSTALLER_TEMP` = temporary staging dir (cleaned up after install)
  - `INSTALLER_SECURE_TEMP` = secure mode-`0700` temp dir
  - `DSTROOT` = `$2`
  - `DSTVOLUME` = `$3`
  - `TARGET_VOLUME` = `$3` *(currently missing in `pkg_engine.m:492-498`!)*
  - `SCRIPT_NAME` = `"preinstall"` / `"postinstall"`
  - `COMMAND_LINE_INSTALL` = `"1"` (only when invoked via `/usr/sbin/installer` or CLI mode)
  - `USER` / `HOME` / `PATH=/usr/bin:/bin:/usr/sbin:/sbin`

### 2.7 Receipt Database, Atomic Staging & Clean Uninstall (`/var/db/receipts/`)

- **Receipt Schema:** For every installed component `<id>`, write atomically (`.tmp` + `rename(2)`):
  - `/var/db/receipts/<id>.bom` — copied from component `Bom`, or generated via `libbom`/`mkbom` from the staged payload tree if the component lacked a `Bom`.
  - `/var/db/receipts/<id>.plist` — XML plist containing exact Apple keys:
    - `PackageFileName` (`NSString`)
    - `PackageIdentifier` (`NSString`)
    - `PackageVersion` (`NSString`)
    - `InstallDate` (`NSDate`)
    - `InstallPrefixPath` (`NSString`, relative to volume root without leading `/`, e.g. `Applications` or `""` for `/`)
    - `InstallProcessName` (`NSString`, `"installer"` or `"Installer"`)
    - `PackageGroups` (`NSArray`, optional)
- **Atomic Staging & Rollback Semantics:**
  1. Extract each component payload into a staging directory on the **same filesystem** as `targetDir` (e.g., `<targetVolume>/.eden-pkg-stage.<pid>/`) so final `rename(2)` is atomic and cross-device `EXDEV` never occurs.
  2. Before overwriting existing files/bundles, move overwritten targets into `<stage>/rollback/` (recording a manifest of newly created paths vs. backed-up paths).
  3. If `preinstall` fails, payload extraction fails, or `atomic_commit` fails mid-way: restore backed-up paths from `<stage>/rollback/`, unlink newly created files in reverse depth order, remove `<stage>`, and **do not write receipts**.
  4. If `postinstall` fails: log exit status, return non-zero, and mark install failed (matching macOS `installer` semantics).
- **Safe Receipt-Driven Uninstall & `--forget`:**
  - `pkgutil --forget <id>` removes `/var/db/receipts/<id>.{plist,bom}` only (does not delete installed files, matching macOS).
  - `pkgutil --uninstall <id>` (EdenOS safe extension, plus Homebrew Cask's own receipt-driven deletion flow): reads `<id>.bom` + `InstallPrefixPath`, **cross-checks all other receipts in `/var/db/receipts/*.bom`** so shared files/directories (e.g., `/usr/local/bin`, `/Applications`) are never deleted while another package still claims them, unlinks uniquely-owned regular files/symlinks, `rmdir`s empty uniquely-owned directories bottom-up, and removes the receipt.

### 2.8 CLI Surface Parity Matrix

| Tool | Canonical Path | Required Flags & Behavior |
|---|---|---|
| **`installer`** | `/usr/sbin/installer` | `-pkg <path>`, `-target <vol\|CurrentUserHomeDirectory>`, `-verbose` / `-verboseR` (prints `installer:PHASE:...` & `installer:%<float>` progress lines), `-dumplog`, `-pkginfo` (prints package name/id/version), `-showChoiceChangesXML` (XML plist of choices), `-applyChoiceChangesXML <plist>`, `-allowUntrusted` (accepted silently per FREEDOM), `-plist` (XML output), `-lang <iso>`. |
| **`pkgutil`** | `/usr/sbin/pkgutil` (+ symlink `/usr/bin/pkgutil` for compat) | `--pkgs`, `--pkgs=<regex>`, `--pkgs-plist`, `--files <id>`, `--only-files`, `--only-dirs`, `--pkg-info <id>`, `--pkg-info-plist <id>` *(must emit `pkgid`, `pkg-version`, `volume`, `install-location`, `install-time` — exact keys Homebrew Cask parses!)*, `--file-info <path>`, `--file-info-plist <path>`, `--expand <pkg> <dir>`, `--expand-full <pkg> <dir>` *(expands `Payload` too)*, `--flatten <dir> <pkg>`, `--forget <id>`, `--check-signature <pkg>`, `--payload-files <pkg>`, `--bom <pkg>`, `--volume <path>`. |
| **`lsbom`** | `/usr/bin/lsbom` | `-f` (files), `-d` (dirs), `-l` (symlinks), `-c` (char dev), `-b` (block dev), `-s` (paths only), `-m` (mtime), `-x` (no mode), `-p <flags>` (`c`, `f`, `F`, `g`, `G`, `m`, `M`, `s`, `S`, `t`, `T`, `u`, `U`, `/`), `-fls <file>` / bundled flags (`-fls` = files+links+paths-only, used by scripts). |
| **`mkbom`** | `/usr/bin/mkbom` | `mkbom [-u uid] [-g gid] [-i filelist] <dir> <bomfile>` — walks directory tree, computes POSIX `cksum` CRC-32 for regular files/symlinks, emits valid `BOMStore` with `Paths`, `BomInfo`, `HLIndex`, and `Size64` (when needed). |
| **`pkgbuild`** | `/usr/bin/pkgbuild` | `--root <dir>`, `--component <bundle>`, `--component-plist <plist>`, `--identifier <id>`, `--version <ver>`, `--install-location <path>`, `--scripts <dir>`, `--ownership <recommended\|preserve\|preserve-other>`, `--compression <legacy\|latest>`, `--sign <identity>` (optional), `<output.pkg>`. |
| **`productbuild`** | `/usr/bin/productbuild` | `--distribution <xml>`, `--package <pkg>`, `--package-path <dir>`, `--resources <dir>`, `--synthesize` (auto-generate `Distribution` XML), `--identifier <id>`, `--version <ver>`, `--sign <identity>` (optional), `<output.pkg>`. |
| **`xattr`** | `/usr/bin/xattr` | `-l` (long), `-p <attr>` (print), `-w <attr> <val>` (write), `-d <attr>` (delete), `-c` (clear all), `-r` (recursive), `-s` (operate on symlink itself), `-x` (hex). Directly wraps `listxattr`/`getxattr`/`setxattr`/`removexattr`. |
| **`xar`** | `/usr/bin/xar` | Upstream Apple OSS `xar` CLI (`-c`, `-x`, `-t`, `-f`, `-C`, `-v`, `--dump-toc`, `--dump-header`, `--extract-certs`, `--compression=none\|gzip\|bzip2\|lzma`). |

### 2.9 FREEDOM Policy Compliance (Non-Negotiable)

- **Transparent Signature Inspection, Never Blocking:**
  - `PackageKit.framework` reads `<signature>` / `<x-signature>` from the XAR TOC via `libxar.1.dylib` and verifies the CMS `SignedData` / RSA digest and X.509 certificate chain via in-tree `OpenSSL 3.5.10` (`libcrypto.3.dylib`, using `/etc/ssl/cert.pem` + Apple Developer ID root certs if present).
  - `pkgutil --check-signature <pkg>` and `Installer.app`'s header lock badge transparently report exact status:
    - `Status: signed by a developer certificate` (with full CN, Org, Team ID, SHA-256 fingerprint, validity dates)
    - `Status: signed (untrusted / self-signed / expired certificate)`
    - `Status: package is unsigned`
  - **FREEDOM Invariant:** `/usr/sbin/installer` and `Installer.app` **NEVER** refuse, quarantine, or block installation of unsigned, ad-hoc, self-signed, expired, or unnotarized `.pkg` files. `-allowUntrusted` is accepted as a compatibility no-op. No Gatekeeper (`syspolicyd` / `AMFI`) or Apple notarization ticket checks are ever enforced.
- **Privilege Elevation:**
  - Packages with `auth="root"` (or targeting root-owned paths like `/Applications`, `/usr/local`, `/Library`) honor standard Unix permissions:
    - CLI (`/usr/sbin/installer`): requires `geteuid() == 0` (user invokes via `sudo installer -pkg ... -target /`) unless `-target CurrentUserHomeDirectory` or writable prefix.
    - GUI (`Installer.app`): requests `system.install.software` right via `Authorization.framework` (`authd` + `SecurityAgent`, `P8-SEC-3`), spawning a privileged `packagekitd` / `installer` helper on approval.

### 2.10 `Homebrew Cask` & `Sparkle.framework` Compatibility Audit

#### A. Homebrew Cask (`brew install --cask` / `brew uninstall --cask`)
Inspecting Homebrew's `Library/Homebrew/cask/{artifact/pkg.rb,pkg.rb,installer.rb,quarantine.rb}` invocation surface:
1. **Unpacking:**
   - `.dmg`: `/usr/bin/hdiutil attach -plist -nobrowse -readonly -mountrandom <dir> <dmg>` and `hdiutil detach` *(handled by `P8-DSK` / `DiskImageMounter`; ensure `/usr/bin/hdiutil` CLI parity is tracked as a cross-dependency)*.
   - `.zip` / `.tar.*`: `/usr/bin/ditto -x -k <zip> <dir>` (requires fixing `ditto`'s `-k` flag and symlink/xattr extraction) and `/usr/bin/tar`.
   - `.pkg`: `sudo -E -- /usr/sbin/installer -pkg <path> -target / -verboseR` (plus `-applyChoiceChangesXML <tmp.plist>` when Cask specifies `choices:`).
2. **Quarantine Clearing:**
   - `/usr/bin/xattr -p com.apple.quarantine <path>` and `/usr/bin/xattr -r -d com.apple.quarantine <path>` (also uses `ditto --noqtn`). Providing real `/usr/bin/xattr` ensures Homebrew Cask's `Quarantine.release!` succeeds with exit code `0`.
3. **Uninstall (`uninstall pkgutil: "com.vendor.*"`):**
   - `/usr/sbin/pkgutil --pkgs=<regex>` — enumerates matching installed receipt IDs.
   - `/usr/sbin/pkgutil --pkg-info-plist <id>` — reads `volume` and `install-location` (Homebrew hard-errors if `install-location` is missing from plist!).
   - `/usr/sbin/pkgutil --files <id>` / `--only-files` / `--only-dirs` — lists paths to remove.
   - `/usr/bin/lsbom -s` / `-fls` — occasionally invoked by Cask `uninstall` scripts.
   - `sudo /usr/sbin/pkgutil --forget <id>` — deletes receipt after file removal.
4. **Bundle Registration:**
   - LaunchServices registration (`LSRegisterURL`) and `/usr/bin/osascript` (optional for quit-app hooks; graceful fallback if app not running).

#### B. `Sparkle.framework` (`sparkle-project/Sparkle`, MIT)
Unmodified macOS apps (iTerm2, Cyberduck, CotEditor, Nova, etc.) bundle `Sparkle.framework` (`1.x` or `2.x`) inside `MyApp.app/Contents/Frameworks/Sparkle.framework` — **EdenOS does NOT vendor Sparkle in the OS.** To run unmodified Sparkle-enabled apps seamlessly:
1. **Appcast Fetch & Parsing:** Uses `NSURLSession` (HTTPS via OpenSSL 3.5 + `/etc/ssl/cert.pem`) and `NSXMLParser` (Foundation + `libxml2`).
2. **EdDSA (`Ed25519`) Verification:** Sparkle bundles its own `ed25519` C code (zero OS crypto dependency for EdDSA); for Apple Code Signing fallback checks, Sparkle calls `SecStaticCodeCheckValidity` (`Security.framework`) — under FREEDOM, `Security.framework` must not hard-block unsigned/ad-hoc updates when EdDSA passes or when Sparkle checks team IDs.
3. **Archive Extraction:** Sparkle invokes `/usr/bin/ditto -x -k` (`.zip`), `/usr/bin/tar -xJf` (`.tar.xz` via `libarchive` + `liblzma`), `/usr/bin/hdiutil attach` (`.dmg`), or `/usr/sbin/installer -pkg ... -target /` (`.pkg` updates, via `AuthorizationExecuteWithPrivileges` / `authd` for Sparkle 1.x or XPC Installer service for Sparkle 2.x).
4. **Atomic Bundle Swap & Relaunch:** Uses `NSFileManager replaceItemAtURL:withItemAtURL:...` (atomic rename swap), clears `com.apple.quarantine` via `removexattr(2)`, and relaunches via `NSWorkspace` / `LSOpenCFURLRef`.

---

## 3. Upstream-First Evaluation Matrix (STRICTLY ZERO GPL/AGPL)

| Component | Candidate Upstream | Version / Repo | License | Verdict | Dual-Arch Feasibility & Integration Notes |
|---|---|---|---|---|---|
| **XAR Library & CLI** | Apple OSS `xar` | `xar-498` (`apple-oss-distributions/xar`) | **BSD-3-Clause** | **ADOPT (Upgrade existing `tools/build-xar.sh`)** | Already staged as `/usr/lib/libxar.1.dylib` (`arm64` + `amd64`). Enable `HAVE_LIBLZMA=1` (link `/usr/lib/liblzma.5.dylib`), link `/usr/lib/libcrypto.3.dylib` (OpenSSL 3.5) for full TOC `<signature>` CMS/RSA support, and build `/usr/bin/xar` from `xar/src/xar.c` (replacing the read-only Denim subset). |
| **CPIO & General Archives** | Apple OSS `libarchive` | `3.5.3` (in-tree `contrib/libarchive`) | **BSD-2-Clause** | **REUSE AS-IS** | Already built and staged for both `arm64` + `amd64` via `tools/tests/C2-build.sh` with `xar` read/write, `cpio` (`odc`/`newc`/`bin`/`pwb`), `gzip`, `bzip2`, and `xz`/`lzma` enabled. Use directly inside `PackageKit.framework` for streaming CPIO extraction with hardlinks/xattrs/chflags. |
| **BOM (`libbom`, `lsbom`, `mkbom`)** | `hogliux/bomutils` | `master` (`github.com/hogliux/bomutils`) | **GPL-2.0** | **REJECT (GPL-2.0 VIOLATION)** | Strictly prohibited by EdenOS zero-GPL policy. |
| **BOM (`libbom`, `lsbom`, `mkbom`)** | Facebook `xcbuild/Libraries/libbom` + EdenOS `MPL-2.0` `mkbom`/`lsbom` | In-tree `Developer/Default.xctoolchain/xcbuild/Libraries/libbom` | **BSD-3-Clause** (+ **MPL-2.0** for Eden CLI) | **ADOPT** | Already in-tree! Pure C (`bom.c`, `bom_tree.c`, `bom_memory.c`) with zero external dependencies, trivial `arm64` + `amd64` compile into `/usr/lib/libbom.dylib` (or static lib inside `PackageKit`), paired with clean `MPL-2.0` `mkbom` writer & full-flag `lsbom` (supporting `-p`, `-fls`, `Size64`, `HLIndex`). |
| **PBZX Stream Decoder** | `NiklasRosenstein/pbzx` / `tpoechtrager/pbzx` / `PHPdev32` | `v1.0.2` | **GPL-3.0** | **REJECT (GPL-3.0 VIOLATION)** | Strictly prohibited by EdenOS zero-GPL policy. |
| **PBZX Stream Decoder** | Clean-room streaming `libpbzx` over in-tree `liblzma.5.dylib` (`XZ 5.8.3`, `0BSD`) | EdenOS-original (~250 LOC C11) | **MPL-2.0** + **0BSD** (`liblzma`) | **ADOPT** | `pbzx` is a trivial 12-byte header + 16-byte chunk-framed wrapper around standard XZ streams. All real compression/decompression is delegated to upstream `XZ 5.8.3` (`/usr/lib/liblzma.5.dylib`, `0BSD`) and `zlib` (`/usr/lib/libz.1.dylib`). Constant ~64 KiB streaming memory footprint. |
| **Distribution JS Engine** | In-tree `JavaScriptCore.framework` (`P8-WEB-1`) | WebKit JSCOnly (`Frameworks/JavaScriptCore`) | **BSD-2-Clause + LGPL-2.1 (dynamic)** | **REUSE AS-IS** | Already built and staged for `arm64` + `amd64`. Zero duplicate JS engines (`quickjs` not needed here). |
| **XML & CMS Signatures** | In-tree `Libraries/libxml2` (`2.9.13`) + `OpenSSL 3.5.10 LTS` | `libxml2.2.dylib` + `libcrypto.3.dylib` | **MIT** + **Apache-2.0** | **REUSE AS-IS** | Both already staged dual-arch. Use `CMS_verify` / `X509_STORE_CTX` in `libcrypto.3.dylib` for XAR TOC `<signature>` inspection. |
| **App Auto-Update (`Sparkle`)** | `sparkle-project/Sparkle` | `2.x` (`2.10.x`) | **MIT** | **COMPATIBILITY TARGET (Do Not Vendor)** | Third-party macOS apps bundle `Sparkle.framework` themselves. EdenOS satisfies its OS contract (`ditto -x -k`, `tar -xJf`, `/usr/sbin/installer`, `xattr`, `NSURLSession`, `NSFileManager` atomic replace, `authd`). |

---

## 4. File-Disjoint Phase 8 Work Packages (`P8-PKG-1`..`P8-PKG-3`) & Dual-Arch Verification Gates

Each work package owns a strictly disjoint file set so parallel fleet workers never collide, and each has an automated `arm64` HVF + `amd64` TCG verification gate.

### Package `P8-PKG-1`: Core Packaging Libraries, Archive/BOM/PBZX Plumbing & Builder CLIs
- **Owned Paths (File-Disjoint):**
  - `tools/build-xar.sh` (enable `HAVE_LIBLZMA=1`, link `liblzma.5.dylib` + `libcrypto.3.dylib`, build and stage `/usr/bin/xar` alongside `/usr/lib/libxar.1.dylib`)
  - `Libraries/libbom/` (new `Makefile` wrapping in-tree `xcbuild/Libraries/libbom` `BSD-3-Clause` + `MPL-2.0` `BOMPathInfo2`/`Size64`/`HLIndex`/CRC-32 write helpers -> `/usr/lib/libbom.dylib`)
  - `BSD/usr.bin/lsbom/` (full-flag `lsbom` supporting `-f`, `-d`, `-l`, `-c`, `-b`, `-s`, `-m`, `-x`, `-p <fmt>`, `-fls`, `Size64`, `HLIndex`, replacing limited `tools/denim/lsbom` staging)
  - `BSD/usr.bin/mkbom/` (new `MPL-2.0` `/usr/bin/mkbom` over `libbom`)
  - `BSD/usr.bin/xattr/` (new `MPL-2.0` `/usr/bin/xattr` wrapping `<sys/xattr.h>`)
  - `BSD/usr.bin/ditto/ditto.c` (fix `-k`/`--keepParent`, `-j`, `--sequesterRsrc`, `-V`, CPIO default, hardlink/xattr/`chflags` extraction)
  - `BSD/usr.bin/pkgbuild/` & `BSD/usr.bin/productbuild/` (new `MPL-2.0` package builders emitting Apple-compatible flat component & distribution `.pkg`s with `pbzx`+`xz` or `gzip` payloads, `Bom`, `PackageInfo`, `Distribution`, and optional CMS `--sign` via `OpenSSL 3.5`)
  - `tools/tests/HB-P8-PKG-1-gate.sh`
- **Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG):**
  1. `lipo -archs` + `otool -L` hygiene check on `/usr/lib/libxar.1.dylib`, `/usr/lib/libbom.dylib`, `/usr/bin/{xar,lsbom,mkbom,xattr,ditto,pkgbuild,productbuild}` (zero `/opt/homebrew` or `/usr/local` linkage).
  2. In-guest round-trip: `pkgbuild` builds a component `.pkg` with hardlinks, symlinks, xattrs, `0755` binary, and `preinstall`/`postinstall` -> `productbuild` wraps 2 components + `Distribution` XML (with JS `<installation-check>`) + `Resources/` -> `xar --dump-toc` verifies XML TOC -> `lsbom -fls` and `lsbom -p fMUGs` match exact expected paths/modes/sizes/CRC-32 -> `ditto -c -k` / `ditto -x -k` round-trips `.app` bundle preserving parent dir, symlinks, and xattrs -> `xattr -w` / `-l` / `-d com.apple.quarantine` passes.
  3. Real upstream `.pkg` test: `xar -t` + streaming `pbzx`+`xz` payload extraction on a real unmodified macOS `.pkg` (e.g., AWS CLI or Go `.pkg` fixture staged in test dir) extracts with 0 errors and < 32 MiB RSS.

### Package `P8-PKG-2`: `PackageKit.framework`, `/var/db/receipts/`, `Distribution` JS (`JavaScriptCore`), `/usr/sbin/installer` & `/usr/sbin/pkgutil`
- **Owned Paths (File-Disjoint):**
  - `PrivateFrameworks/PackageKit/` (new `MPL-2.0` `PackageKit.framework`: `PKArchive`, `PKDistribution`, `PKDistributionController` with sandboxed `JavaScriptCore` bridge, `PKPayloadStreamer` with streaming `pbzx` + `libarchive` CPIO extraction, `PKReceipt` for `/var/db/receipts/`, `PKSignatureVerifier` via `libxar` + `OpenSSL 3.5` CMS, atomic stage-and-rollback `PKInstallClient`, `LSRegisterURL` integration)
  - `BSD/usr.sbin/installer/` (Apple-compatible `/usr/sbin/installer` CLI over `PackageKit.framework`: `-pkg`, `-target`, `-verboseR`, `-dumplog`, `-pkginfo`, `-showChoiceChangesXML`, `-applyChoiceChangesXML`, `-allowUntrusted`, `-plist`)
  - `BSD/usr.sbin/pkgutil/` (full Apple-compatible `/usr/sbin/pkgutil` over `PackageKit.framework` + `libxar` + `libbom`: `--pkgs`, `--pkgs=<regex>`, `--files`, `--only-files`, `--only-dirs`, `--pkg-info`, `--pkg-info-plist`, `--file-info`, `--expand`, `--expand-full`, `--flatten`, `--forget`, `--uninstall`, `--check-signature`, `--payload-files`, `--bom`, `--volume`; installs symlink `/usr/bin/pkgutil -> ../sbin/pkgutil`)
  - `Frameworks/CoreServices/LaunchServices/LSRegistry.c` (add `pkg` -> `com.apple.installer-package-archive` and `mpkg` -> `com.apple.installer-meta-package` to `kUTIMap` and `UTTypeConformsTo`)
  - `tools/tests/HB-P8-PKG-2-gate.sh`
- **Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG):**
  1. `installer -pkg <dist.pkg> -target / -verboseR` executes `Distribution` JS (`system.version.ProductVersion`, `system.sysctl("hw.machine")`, `system.compareVersions`, `my.target.availableKilobytes`), applies `-applyChoiceChangesXML` to deselect one optional component, runs `preinstall`/`postinstall` with verified `PACKAGE_PATH`, `INSTALLER_TEMP`, `DSTROOT`, `TARGET_VOLUME`, `$1..$4`, and registers installed `.app` via `LSRegisterURL`.
  2. Rollback test: a component whose `preinstall` exits `1` leaves target filesystem and `/var/db/receipts/` 100% untouched.
  3. FREEDOM + Signature test: install an **unsigned** `.pkg` (succeeds without `-allowUntrusted` or blocks), AND inspect a **self-signed CMS `.pkg`** via `pkgutil --check-signature` (reports exact CN/SHA-256 fingerprint and installs cleanly).
  4. Homebrew Cask compatibility sequence: `pkgutil --pkgs=org\.edenos\..*` -> `pkgutil --pkg-info-plist <id>` (verifies `install-location` and `volume` keys) -> `pkgutil --files <id>` -> `pkgutil --uninstall <id>` (preserves shared `/usr/local/bin` claimed by second receipt) -> `pkgutil --forget <id>`.
  5. Sparkle compat probe: verifies `ditto -x -k`, `tar -xJf`, `xattr -d com.apple.quarantine`, atomic `.app` swap, and `/usr/sbin/installer` invocation succeed identically on `arm64` and `amd64`.

### Package `P8-PKG-3`: Harmony `CoreServices/Installer.app` Upgrade, `authd` Elevation & Visual Critique
- **Owned Paths (File-Disjoint):**
  - `CoreServices/Installer/` (`Installer.m`, `Makefile`, `Info.plist`; retire duplicated `pkg_engine.m` / `pkg_payload.c` by linking `PrivateFrameworks/PackageKit.framework`)
  - **Note on Naming:** `CoreServices/Installer.app` is already cleanly established as the macOS `.pkg`/`.mpkg` installer (`com.apple.installer`), distinct from the `P8-HW` bare-metal Live-USB OS installer (which lives in its own Live-USB/OOBE app). No rename is needed, preserving 1:1 macOS path parity (`/System/Library/CoreServices/Installer.app`) and `DiskImageMounter.app` handoff compatibility.
  - **Functional & Visual Scope:**
    - Rebase onto `PackageKit.framework` (inherits streaming `pbzx`, `Distribution` JS, rollback, and CMS signature verification automatically).
    - Add dynamic wizard steps driven by `Distribution` XML: **Introduction** (with clickable signature status badge & certificate detail popover — transparent FREEDOM display), **Read Me**, **License** (Agree/Disagree sheet), **Destination Select**, **Installation Type / Customize** (checkbox tree bound to `PKDistributionController` JS choices), **Installation** (live progress + `authd`/`SecurityAgent` elevation sheet for `auth="root"`), and **Summary**.
    - Align with EdenOS Harmony design system (`NSVisualEffectView` sidebar respecting opt-in blur setting, Light/Dark `NSAppearance` semantic tokens, crisp Retina vector symbols, zero ad-hoc opaque color hacks).
  - `tools/tests/HB-P8-PKG-3-visual-gate.sh`
- **Dual-Arch & Visual Verification Gate (`arm64` HVF + `amd64` TCG):**
  1. Functional parity: all `HB-P7-pkg-installer-gate.sh` checks pass plus Customize choice toggling, License sheet acceptance, signature popover inspection, and `authd` elevation for `auth="root"` package.
  2. **Mandatory Visual Critique (`>= 2` passes):** Boot QEMU (`arm64` + `amd64`), capture `2x` Retina **Light** and **Dark** QMP PNG screenshots across Introduction (with signature badge), Customize, Installation progress, and Summary steps; visually inspect against `/Users/ariya/eden-os/desktop-mockup.jpeg` and modern macOS Installer standards; log concrete visual defects and complete at least 2 critique-and-fix passes before declaring PASS.
