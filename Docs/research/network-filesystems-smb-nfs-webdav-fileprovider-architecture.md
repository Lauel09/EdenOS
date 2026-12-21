# EdenOS Network File Sharing & Cloud Storage VFS Architecture
**Research Slot #6 — Dual-Arch (`arm64` HVF + `amd64` TCG) Design Memo**  
**Scope:** SMB2/SMB3, NFSv3/NFSv4, WebDAV, `NetFS.framework`, `FileProvider.framework`, and Atlas (`Filer.app`) / `DiskArbitration` Integration  
**Policy:** Strict Upstream-First · Zero GPL/AGPL · EdenOS FREEDOM Policy · Dual-Arch Parity

---

## Executive Summary

EdenOS already possesses most of the foundational primitives required for first-class macOS-compatible network file sharing and modern cloud storage integration: an in-tree XNU `Kernel/xnu/bsd/nfs/` kernel stack, a landed dual-arch `EdenFUSE` kernel extension + OpenBSD `libfuse.dylib` (`P8-FS-1`), `securityd` Keychain with Internet Password APIs (`P8-NET-1`), Heimdal 7.8.0 `Kerberos.framework` + `GSS.framework` (including `libheimntlm`), `mDNSResponder` Bonjour (`P8-NET-2`), Mach/XPC service activation (`P8-APP-2`), OpenSSL 3.5 `libcrypto`/`libssl`, `libcurl`, `Libraries/libxml2` (`MIT`), and `contrib/sqlite3`.

What is missing is the unifying network VFS layer, protocol clients, `NetFS.framework`, `FileProvider.framework` (`fileproviderd`), and Harmony UI wiring in Atlas (`Filer.app`). This memo audits the exact committed codebase (`file:line` verified), analyzes the Apple/macOS mechanisms from first principles, selects a **strictly zero-GPL/AGPL, upstream-first** component matrix, and defines four file-disjoint Phase 8 work packages (`P8-NETFS-1` through `P8-NETFS-4`, Stage 26) that cleanly separate kernel/VFS/framework work from Harmony GUI work.

**Core Architectural Decisions:**
1. **SMB2/SMB3 Client (+ optional lightweight LAN server / CI test server):** Dynamic `LGPL-2.1` **`sahlberg/libsmb2` (soname 7, v7.x)** linked against EdenOS's in-tree OpenSSL 3.5 `libcrypto.3.dylib` (SMB 3.1.1 AES-128/256-GCM & AES-128-CCM encryption, AES-CMAC signing) and Heimdal 7.8.0 `GSS.framework` (SPNEGO/Kerberos + NTLMv2), wrapped in a userspace `EdenFUSE` daemon `/sbin/mount_smbfs` with Apple `AAPL` create-context xattr/FinderInfo support. Rejects Samba (`GPLv3`), Linux `ksmbd` (`GPLv2`), `smbnetfs` (`GPLv2`), FreeBSD `netsmb` (SMB1-only), and stale Apple OSS `smb-759.0` (5+ years old, heavy kext burden).
2. **NFSv3 / NFSv4 Client:** Use EdenOS's **in-tree XNU `Kernel/xnu/bsd/nfs/`** kernel client for zero-copy UBC performance and native VFS semantics, closing the `arm64`/`amd64` config parity gap in `Kernel/xnu/config/MASTER.arm64.qemu_virt` (enabling `config_nfs4` and `config_nfs_gss`), paired with Apple OSS **`mount_nfs` / `showmount`** (`apple-oss-distributions/NFS`, `NFS-343.100.5`, `APSL-2.0`/`BSD`).
3. **WebDAV Client:** Clean `MPL-2.0` `/sbin/mount_webdav` daemon over `EdenFUSE` + in-tree `libcurl` (`curl`/MIT, OpenSSL 3.5 TLS) + `Libraries/libxml2` (`MIT`), with bounded TTL metadata caching and streaming writes. Rejects `davfs2` (`GPLv3`) and `gvfs` (GNOME/GPL stack).
4. **`NetFS.framework` & Mount Dispatch:** Clean `MPL-2.0` `NetFS.framework` (`NetFSMountURLSync`/`Async`/`Probe`) backed by `securityd` Keychain (`kSecClassInternetPassword`) and a fixed generic `/sbin/mount` dispatcher invoking `/sbin/mount_<fstype>`.
5. **`FileProvider.framework` (macOS 13–15 API):** Clean `MPL-2.0` `FileProvider.framework` + `fileproviderd` (`P8-APP-2` XPC daemon) + `SQLite3` metadata/anchor store + `EdenFUSE` on-demand materializing VFS at `~/Library/CloudStorage/<Provider>-<Domain>`, supporting dataless placeholders, on-demand hydration, dirty write-back, conflict versioning, eviction, and Atlas cloud status badges.

---

## 1. Exact EdenOS Codebase Audit (`file:line` Verified)

All findings below were audited against committed `HEAD` files in `/Users/ariya/eden-os/EdenOS`, explicitly avoiding uncommitted edits from active build slots (`P8-IMG-1`, `P0-DESK-1/2`, `P8-MEDIA-3`, `P8-SUI-2`, `P8-FS-2`, `P8-NET-4`).

### 1.1 XNU Kernel NFS Stack & Dual-Arch Config Asymmetry
- **Top-level kernel config:** `Makefile:23` builds `KERNEL_CONFIGS = RELEASE`.
- **In-tree XNU NFS source (`Kernel/xnu/bsd/nfs/`):** Full 32-file Apple XNU NFS stack is present, including `nfs_vfsops.c`, `nfs_vnops.c`, `nfs4_subs.c`, `nfs4_vnops.c`, `nfs_bio.c`, `nfs_socket.c`, `nfs_subs.c`, `nfs_syscalls.c`, `nfs_lock.c`, `nfs_gss.c`, `nfs_serv.c`, `nfs_upcall.c`, and `gss/{gss_krb5_mech.c,ccrypto.c}`.
- **Build gating:**
  - `Kernel/xnu/bsd/nfs/nfs_conf.h:32-42` maps `NFSCLIENT` → `CONFIG_NFS_CLIENT=1` and `NFSSERVER` → `CONFIG_NFS_SERVER=1`.
  - `Kernel/xnu/bsd/conf/files:32-34, 93-122, 176` gates `nfs4_subs.c`/`nfs4_vnops.c` on `config_nfs4`, `nfs_gss.c`/`gss/*` on `config_nfs_gss`, and `nfs_serv.c`/`nfs_upcall.c` on `nfsserver`.
  - `Kernel/xnu/bsd/vfs/vfs_conf.c:94, 114, 127-143, 298-339` registers `FT_NFS = 2` with `&nfs_vfsops` under `#if CONFIG_NFS_CLIENT`, plus NFSv4 hooks under `#if CONFIG_NFS4`.
  - `Kernel/xnu/bsd/nfs/nfs_vfsops.c:268-270, 341-359, 1197-1272` parses Apple's XDR-encoded `NFS_MATTR_*` mount argument buffer (the exact wire format generated by Apple OSS `/sbin/mount_nfs`).
- **Critical `arm64` vs `amd64` Parity Gap:**
  - **`amd64` (`Kernel/xnu/config/MASTER.x86_64:27, 31, 61`):**
    - `FILESYS_BASE` (L27) includes `namedstreams`, `config_appledouble`, `config_triggers`, `config_dataless_files`.
    - `NFS = [ nfsclient nfsserver config_nfs4 config_nfs_gss ]` (L31), included in `RELEASE` (L61).
  - **`arm64` (`Kernel/xnu/config/MASTER.arm64.qemu_virt:33, 37-39, 70`):**
    - `FILESYS_BASE` (L33) omits `config_dataless_files`, `config_appledouble`, and `config_triggers`.
    - `NFS_RELEASE = [ nfsclient ]` (L38), included in `RELEASE` (L70). **`config_nfs4`, `config_nfs_gss`, and `nfsserver` are ALL disabled on `arm64` `RELEASE`**, and even `NFS_DEV`/`NFS_DEBUG` (L37, L39) omit `config_nfs4`.
- **Upcall Daemon Dependencies in XNU NFS:**
  - `Kernel/xnu/bsd/nfs/nfs_lock.c:103, 189, 315-350` issues Mach RPCs (`host_get_lockd_port` → `lockd_request()` / `lockd_shutdown()`) for NFSv3 NLM advisory byte-range locks. When `lockd` is absent, `nfs_lockd_send_request()` returns `ENOTSUP` (L322), and `nfs3_lockd_request()` automatically disables NLM locks for that mount if `NFS_LOCK_MODE_DISABLED` or `local_lock` is requested (L554–572). NFSv4 handles locking natively in-protocol without `rpc.lockd`.
  - `Kernel/xnu/bsd/nfs/nfs_gss.c:105, 811-835, 976-1010` issues Mach RPCs (`host_get_gssd_port` → `mach_gss_lookup` → `mach_gss_init_sec_context_v3`) for `RPCSEC_GSS` (`sec=krb5`/`krb5i`/`krb5p`), while `AUTH_SYS` (`sec=sys`) requires zero upcalls.

### 1.2 Mount Utilities, `EdenFUSE` (`P8-FS-1`), and `libfuse`
- **Committed `HEAD:BSD/sbin/Makefile`:** Builds only `mount_hfs`, `fsck`, `mount`, `launchd`, `dmesg`, `reboot`, `shutdown`, `ping`. No `mount_nfs`, `mount_smbfs`, or `mount_webdav` exist.
- **Committed `HEAD:BSD/sbin/mount/mount.c`:**
  - L22 hardcodes `#define MOUNT_HFS "/sbin/mount_hfs"`.
  - L74–86 `getopt(argc, argv, "vat:uo:wfrn")` ignores `-t` and `-o`.
  - L115–134 rejects any mountpoint other than `"/"` and unconditionally `execv(MOUNT_HFS, ...)` with `-o update`. **Generic `/sbin/mount_<fstype>` dispatch does not exist yet** (coordinate cleanly with Slot #5 `P8-FS-2` once merged, as `P8-FS-2` touches `BSD/sbin/Makefile` for `mount_apfs`/`mount_exfat`).
- **`EdenFUSE` (`Kernel/Extensions/EdenFUSE/`, `P8-FS-1` DONE):**
  - `EdenFUSE.h:20-31`: `struct edenfuse_mount_args` defines `magic`, `fd`, `minor`, `fsname[64]`, `max_read`, `max_write` (4096–131072, default 65536), and flags `EDENFUSE_MNT_ALLOW_OTHER` (`1u<<0`), `EDENFUSE_MNT_DEFAULT_PERM` (`1u<<1`).
  - `edenfuse_vfs.c:321-383`: `efuse_vfs_mount()` works end-to-end with UBC `mmap`/`pagein`/`pageout` (L687–856), `getattrlistbulk` + `FUSE_READDIRPLUS` (L945–1077), full xattr vnops (`getxattr:1654`, `setxattr:1696`, `removexattr:1732`, `listxattr:1749`), and `add_fsevent()` notifications across all mutations (L714, 893, 1351, 1384, 1423, 1456, 1508, 1726, 1743).
  - **Four Concrete `EdenFUSE` Gaps for Network & Cloud VFS:**
    1. **Always marked local (`MNT_LOCAL`):** `edenfuse_vfs.c:1855` sets `VFS_TBLLOCALVOL` in `vfe.vfe_flags`, so XNU sets `MNT_LOCAL` on every FUSE mount. Network mounts (`smbfs`, `webdav`) must clear `MNT_LOCAL` (`vfs_clearflags(mp, MNT_LOCAL)`) via a new `EDENFUSE_MNT_REMOTE` mount flag so `statfs()`, `DiskArbitration`, and Atlas treat them as network volumes rather than local disks.
    2. **Hardcoded `f_fstypename`:** `edenfuse_vfs.c:377` hardcodes `strlcpy(sfs->f_fstypename, "fuse", ...)`. Adding an optional `fstype_sub[16]` field (e.g., `"smbfs"`, `"webdav"`, `"fileprovider"`) allows `statfs().f_fstypename`, `mount`, `DiskArbitration`, and `NetFS` to identify exact volume types.
    3. **No kernel cache invalidation (`FUSE_NOTIFY_*`) or `vnop_advlock`:** `edenfuse_vfs.c` has no `vnop_advlock` entry (L1805–1842) and no unsolicited daemon→kernel `FUSE_NOTIFY_INVAL_INODE` / `FUSE_NOTIFY_INVAL_ENTRY` handler. Both are needed for POSIX locking on SMB and remote-change invalidation in `FileProvider` / SMB change-notify.
    4. **Zero `va_flags` pass-through:** `efuse_vnop_getattr` (L503) hardcodes `VATTR_RETURN(vap, va_flags, 0)`. Supporting `SF_DATALESS` (when `config_dataless_files` is enabled on `arm64`) or `com.apple.fileprovider.*` xattrs allows Finder/Atlas and apps to recognize unhydrated cloud placeholders.
- **`Libraries/libfuse/` (`P8-FS-1` DONE):** OpenBSD `libfuse` (`ISC`) built dual-arch as `/usr/lib/libfuse.dylib` (`Makefile:1-58`), already exposing `setxattr`/`getxattr`/`listxattr`/`removexattr` (`include/fuse/fuse.h:63-66`, `src/fuse.c:776-835`).

### 1.3 Frameworks, Auth, Discovery, XPC & In-Tree Libraries
- **`Frameworks/`:** 49 frameworks exist; **`NetFS.framework`, `FileProvider.framework`, and `NetAuth` do not exist**.
- **Keychain (`P8-NET-1` DONE):**
  - `Frameworks/Security/eden/Security.h:371, 745-762` declares `kSecClassInternetPassword`, `kSecProtocolTypeHTTP = 'http'`, `kSecProtocolTypeHTTPS = 'htps'`, `kSecProtocolTypeCIFS = 'cifs'`, `kSecProtocolTypeSMB = 'smb '`, `kSecAuthenticationTypeNTLM`, `kSecAuthenticationTypeHTTPBasic`, `kSecAuthenticationTypeHTTPDigest`, and `SecKeychainFindInternetPassword` / `SecKeychainAddInternetPassword`.
  - `Frameworks/Security/eden/SecEdenKeychain.c:124-275, 2016-2055` implements both functions over `securityd` (`$HOME/Library/Keychains/.securityd.sock`) with encrypted SQLite3 + AES-256-GCM fallback, auto-unlocked at login per FREEDOM policy.
- **Kerberos & GSSAPI (DONE):**
  - `Frameworks/Kerberos/Makefile:2, 24-42` and `Frameworks/GSS/Makefile:2, 24-40` wrap upstream **Heimdal 7.8.0** (`BSD-3-Clause`, built by `tools/build-heimdal-openldap.sh`) behind Apple binary-compatible `Kerberos.framework` and `GSS.framework` (including `libkrb5.a`, `libgssapi.a`, `libheimntlm`, `gssapi_spnego.h`).
- **Bonjour (`P8-NET-2` DONE):** `BSD/usr.sbin/mDNSResponder/`, `SysApps/mDNSResponder/com.apple.mDNSResponder.plist`, and `Frameworks/Foundation/NSNetService/{NSNetServices.m,bonjour.m}` (`libdns_sd`) are landed and operational for `_smb._tcp`, `_nfs._tcp`, and `_webdav._tcp`/`_webdavs._tcp` service browsing/registration.
- **XPC (`P8-APP-2` DONE):** `Libraries/Libsystem/libxpc/`, `BSD/sbin/launchd/b14xpc.c`, and `Frameworks/Foundation/{NSXPCConnection.m,NSXPCListener.*}` provide out-of-band Mach port transport, `xpc_main()`, and `.app/Contents/XPCServices/*.xpc` / `LaunchAgents` on-demand spawning.
- **HTTP/TLS, XML, SQLite3 (In-Tree):**
  - `contrib/curl/` + `tools/build-sysroot-pcre-curl.sh` provide `libcurl` (`curl`/MIT) linked against `P8-NET-1` **OpenSSL 3.5** (`libssl.3.dylib`, `libcrypto.3.dylib`, `Apache-2.0`), `nghttp2`, `c-ares`, `libzstd`, `libz`.
  - `Libraries/libxml2/` (`MIT`, Apple OSS libxml2 2.9.13) is staged as `/usr/lib/libxml2.2.dylib` (`Libraries/Makefile:15, 23`).
  - `contrib/sqlite3/` (`Public Domain`, SQLite 3.46.0) is staged as `/usr/lib/libsqlite3.dylib`.

### 1.4 `DiskArbitration`, `LaunchServices`, Atlas (`Filer.app`), and `SystemSettings`
- **`DiskArbitration` (`HEAD:Frameworks/DiskArbitration/DiskArbitration.c`):**
  - L43 already exports `kDADiskDescriptionVolumeNetworkKey = CFSTR("DAVolumeNetwork")`.
  - L1032–1045: `DADiskCreateFromVolumePath()` calls `da_resolve_mount_bsd_name(st.f_mntfromname, st.f_mntonname, ...)`, which only resolves `/dev/disk*` BSD block device names. Network mounts (`//user@host/share`, `host:/export`, WebDAV endpoints) have no `/dev/disk*` node, so `DADiskCreateFromVolumePath` and `DADiskUnmount`/`DADiskEject` need a non-block network-mount path keyed by `f_mntonname` + `(st.f_flags & MNT_LOCAL) == 0`.
- **`LaunchServices` (`Frameworks/CoreServices/LaunchServices/LSRegistry.c:636-765`):**
  - `LSOpenFromURLSpec()` already dispatches non-`file` URLs by matching `CFBundleURLSchemes` across registered `.app` bundles (L734–764). Currently no bundle registers `smb`, `cifs`, `nfs`, `dav`, or `davs` — registering them on `Filer.app` (or a `NetAuthAgent` helper) automatically makes `open` on network URLs work system-wide.
- **Atlas (`CoreServices/Filer/`):**
  - `FLFileModel.m:248-307`: `locationSidebarItems` scans `/Volumes/*` via `statfs()`, assigning `"opticaldiscdrive"` or `"externaldrive"`. Missing: `"Network"` sidebar item, `"Cloud Storage"` (`~/Library/CloudStorage/*`) section, network-mount icon (`externaldrive.connected.to.line.below` / `server.rack`), and FileProvider cloud status badges.
  - `FilerMain.m:94-110`: `Go` menu lacks `"Network"` (`⇧⌘K`) and `"Connect to Server…"` (`⌘K`).
  - `FLFileOps.m:346-375`: `ejectVolumeAtPath:` calls `unmount(path, 0)` directly (plus `hdiutil detach`), without `DiskArbitration` / `NetFS` unmount coordination.
- **`CoreServices/SystemSettings/`:** Currently has `SSAppController`, `SSBackend`, `SSPaneViews`, `SSTheme`. Note that `Docs/fleet/ROADMAP.md` assigns `SSSharingPane.*` to `P8-SEC-6` (Remote Login / SSH), so any File Sharing toggle must cleanly extend or coordinate with `P8-SEC-6` without overlapping files.

### 1.5 `Docs/fleet/ROADMAP.md` Dependency & Ownership Boundaries
`Docs/fleet/ROADMAP.md` currently spans **Stages 1–25** (Stage 25 = `P8-AUTO-1..3`). Our proposed work packages form **Stage 26 (`P8-NETFS-1`..`P8-NETFS-4`)** with these exact boundaries:
- **Landed prerequisites (DONE):** `P8-FS-1` (`EdenFUSE` + `libfuse`), `P8-NET-1` (`securityd` + OpenSSL 3.5), `P8-NET-2` (`mDNSResponder` Bonjour), `P8-APP-2` (`libxpc` + `NSXPCConnection`), `P8-HARM-4` (`Filer.app` Harmony shell).
- **Active slots to stay disjoint from:** `P8-FS-2` (`mount_apfs`, `mount_exfat`, `diskarbitrationd`, `DiskArbitration`, `diskutil`, `DiskImageMounter`), `P8-NET-4` (`CFNetwork`, `NSURLSession`), `P8-SEC-6` (`SSSharingPane.*`).

---

## 2. First-Principles Apple/macOS Mechanism Analysis

### 2.1 `NetFS.framework`, URL Dispatch & Mount Lifecycle
On macOS, `NetFS.framework` (`/System/Library/Frameworks/NetFS.framework`) is the single C entry point used by Finder (`Cmd+K`), `mount`, Automounter, and third-party apps to mount network volumes:

```c
int NetFSMountURLSync(CFURLRef url, CFURLRef mountpath,
                      CFStringRef user, CFStringRef passwd,
                      CFMutableDictionaryRef open_options,
                      CFMutableDictionaryRef mount_options,
                      CFArrayRef *mountpoints);

int NetFSMountURLAsync(CFURLRef url, CFURLRef mountpath,
                       CFStringRef user, CFStringRef passwd,
                       CFMutableDictionaryRef open_options,
                       CFMutableDictionaryRef mount_options,
                       AsyncRequestID *requestID,
                       dispatch_queue_t dispatchq,
                       NetFSMountURLBlock mount_report);

int NetFSMountURLCancel(AsyncRequestID requestID);
CFStringRef NetFSMountURLProbe(CFStringRef hostname);
```

**End-to-End Flow on EdenOS:**
1. **URL Normalization & Scheme Routing:** Parse `smb`, `cifs`, `nfs`, `http`, `https`, `dav`, and `davs` URLs (supporting `[domain;]user[:pass]@host[:port]/share`).
2. **Credential Resolution (`securityd` Keychain):**
   - If `kNetFSUseGuestKey` is false and `passwd` is `NULL`, query `SecKeychainFindInternetPassword()` with `serverName = host`, `accountName = user`, `port`, and protocol `kSecProtocolTypeSMB` / `kSecProtocolTypeCIFS` / `kSecProtocolTypeHTTP` / `kSecProtocolTypeHTTPS`.
   - For SMB with an active Heimdal Kerberos TGT (`gss_acquire_cred`), prefer SPNEGO/Kerberos automatically without prompting.
   - When invoked interactively (unless `kNAUIOptionKey == kNAUIOptionNoUI`), invoke the Harmony auth sheet (in Atlas / `NetAuthAgent`), optionally saving credentials via `SecKeychainAddInternetPassword()`.
3. **Mountpoint Allocation:** If `mountpath == NULL` (or `kNetFSMountAtMountDirKey` is not set), create `/Volumes/<ShareName>` (appending `-1`, `-2`, … on collision, mode `0700` owned by caller UID). If the exact `(scheme, host, share)` is already mounted, return the existing mountpoint unless `kNetFSForceNewSessionKey` is set.
4. **Protocol Helper Spawn:** Dispatch via `posix_spawn` to `/sbin/mount_smbfs`, `/sbin/mount_nfs`, or `/sbin/mount_webdav` passing credentials securely over a private pipe/FD (never on `argv`, avoiding `ps` password leaks).
5. **`DiskArbitration` Notification:** Once `mount()` succeeds, `diskarbitrationd` observes the VFS mount event (`MNT_LOCAL == 0`), publishes `kDADiskDescriptionVolumeNetworkKey = kCFBooleanTrue`, and triggers `DARegisterDiskAppearedCallback` so Atlas immediately adds the volume under Locations with an eject button. On eject (`DADiskUnmount`), `unmount()` tears down the FUSE/NFS mount, cleans up the `/Volumes/<ShareName>` directory, and fires `DiskDisappeared`.

### 2.2 SMB2 / SMB3 Protocol & macOS `AAPL` Extensions
Real-world Windows Server, Synology/TrueNAS/Samba, and macOS File Sharing servers disable SMB1 completely. EdenOS's SMB client must natively support:
- **Dialect Negotiation:** SMB `2.0.2`, `2.1`, `3.0`, `3.0.2`, and **`3.1.1`** (mandatory pre-auth integrity SHA-512 hash + negotiate contexts).
- **Authentication:**
  - **NTLMv2 (NTLMSSP)** for workgroup/NAS shares (using `libsmb2`'s hardened NTLMSSP + OpenSSL 3.5 crypto).
  - **Kerberos / SPNEGO** (and **IAKerb**) for Active Directory / enterprise environments via EdenOS's landed Heimdal 7.8.0 `GSS.framework` (`libgssapi` + `libkrb5`).
  - Guest / anonymous fallback when `kNetFSUseGuestKey` is set.
- **Transport Security (Signing & Encryption):**
  - SMB2 HMAC-SHA256 signing; SMB3 AES-128-CMAC signing (and GMAC on 3.1.1).
  - SMB3.0/3.0.2 **AES-128-CCM** and SMB3.1.1 **AES-128-GCM / AES-256-GCM** session & share encryption via OpenSSL 3.5 `libcrypto.3.dylib` (zero duplicate crypto).
- **Apple `AAPL` Create Context & macOS Metadata:**
  - Send the `SMB2_CREATE_AAPL` (`"AAPL"`) create context on root open (`kAAPL_SERVER_QUERY`) to detect macOS / Samba `vfs_fruit` servers.
  - When `AAPL` is negotiated: enable macOS FinderInfo (`com.apple.FinderInfo`), resource forks (`com.apple.ResourceFork`), POSIX mode bits (`kAAPL_UNIX_BASED`), and NTFS Alternate Data Streams (`<file>:<xattr>:$DATA`) mapped cleanly onto `EdenFUSE`'s `getxattr`/`setxattr`/`listxattr`/`removexattr` callbacks.
  - When connecting to non-`AAPL` servers (plain Windows/Linux NAS): fall back gracefully to `._<filename>` AppleDouble sidecar files for xattrs when `setxattr` is invoked, and synthesize clean Unix `uid`/`gid`/`mode` from mount options (`-u`, `-g`, `-f`, `-d`).
- **Performance & Reliability:** Compounded SMB2 requests (`CREATE` + `QUERY_INFO` + `CLOSE` in one RTT), credit-based async pipelining, `READDIRPLUS` attribute caching with short TTL (2–5 s), durable handles/reconnect on transient sleep/wake, and `SMB2_CHANGE_NOTIFY` wired to `FUSE_NOTIFY_INVAL_ENTRY`.
- **Bonjour Discovery:** Browse `_smb._tcp.local.` via `mDNSResponder` (`DNSServiceBrowse` / `NSNetServiceBrowser`), resolving hostnames, ports, and `model=` TXT records (for server icons in Atlas's Network view).

### 2.3 NFSv3 / NFSv4: In-Tree XNU Kernel Client vs Userspace FUSE (`libnfs`)

| Dimension | In-Tree XNU `Kernel/xnu/bsd/nfs/` + Apple OSS `mount_nfs` | Userspace FUSE (`sahlberg/libnfs` + `EdenFUSE`) |
|---|---|---|
| **I/O & Page Cache** | Direct XNU UBC zero-copy page cache, read-ahead, write-behind, native `mmap` | Double copy through `/dev/fuse` + userspace daemon + socket buffers |
| **NFSv3 & NFSv4** | Both already implemented in `Kernel/xnu/bsd/nfs/` (`nfs4_vnops.c`, `nfs_vnops.c`) | Both supported in `libnfs` (`nfs4/nfs4.c`) |
| **Kernel Config Work** | Small: add `config_nfs4 config_nfs_gss` to `MASTER.arm64.qemu_virt` (`amd64` already has them) | None in XNU NFS, but adds another long-lived FUSE daemon |
| **CLI & ABI Parity** | 100% native macOS `mount_nfs` flags (`-o vers=3/4,tcp,udp,resvport,nolocks,sec=sys/krb5`) and `statfs().f_fstypename == "nfs"` | Custom wrapper needed to translate `mount_nfs` flags |
| **Locking & Kerberos** | NFSv4 locking is native in-kernel; NFSv3 NLM uses `rpc.lockd` Mach port (or `-o nolocks`/`locallocks`); Kerberos uses `gssd` Mach port | Userspace `libnfs` lacks full NLM server callback daemon; GSSAPI requires custom glue |
| **Licensing** | `APSL-2.0` / `BSD` (already in-tree + Apple OSS `NFS-343.100.5`) | Core `LGPL-2.1`, **but `libnfs/utils/` is `GPLv3`** (strictly forbidden to ship) |

**Verdict:** **Use EdenOS's in-tree XNU kernel NFS client + Apple OSS `mount_nfs` / `showmount` (`APSL-2.0`/`BSD`).** Enabling `config_nfs4` and `config_nfs_gss` in `MASTER.arm64.qemu_virt` achieves immediate `arm64`/`amd64` kernel parity with superior throughput and native VFS/UBC semantics. For NFSv3 mounts when `rpc.lockd` is not running, default to `locallocks` (matching macOS behavior when NLM is unavailable) and optionally port Apple OSS `rpc.lockd` / `gssd` in a later hardening pass if Kerberos NFS (`sec=krb5p`) is required.

### 2.4 WebDAV Client (`mount_webdav`) over `EdenFUSE`
`mount_webdav` runs as a lightweight userspace `EdenFUSE` daemon (`EDENFUSE_MNT_REMOTE`, `fstype_sub = "webdav"`) built directly over EdenOS's in-tree `libcurl` + `Libraries/libxml2`:
- **Protocol Mapping:**
  - `readdir` / `getattr` → `PROPFIND` (`Depth: 1` for directories, `Depth: 0` for single entries), parsing `<D:multistatus>` / `<D:response>` (`getcontentlength`, `getlastmodified`, `resourcetype`, `getetag`) with `libxml2` (`xmlReadMemory` with `XML_PARSE_NONET` enabled and entity expansion disabled to block XXE).
  - `mkdir` → `MKCOL`; `unlink` / `rmdir` → `DELETE`; `rename` → `MOVE` (with `Overwrite: T`); `copy` → `COPY`.
  - `read` → HTTP `GET` with `Range: bytes=start-end` (falling back to cached full `GET` if server omits `Accept-Ranges: bytes`).
  - `write` → Stage dirty random writes in a bounded per-handle temporary file in `/tmp/.webdav-cache-<uid>/` and flush atomically via streaming `PUT` (with `If-Match: <etag>` when available) on `fsync`/`release`, avoiding broken partial-PUT semantics on Nextcloud/Apache/nginx WebDAV servers.
  - Optional `LOCK` / `UNLOCK` (`If:` header token tracking) when `OPTIONS` advertises `DAV: 2`.
- **Caching & Auth:** Bounded LRU metadata cache (5 s TTL, invalidated immediately on local mutations), persistent HTTP/1.1 & HTTP/2 connection pooling via `CURLM` multi-handle, TLS verification via OpenSSL 3.5 + EdenOS system trust store, and Basic / Digest / Bearer / Negotiate (SPNEGO) auth via `libcurl` + `securityd` Keychain.

### 2.5 `FileProvider.framework` & `fileproviderd` (macOS 13–15 Replicated VFS)
Modern cloud sync clients (Dropbox, Google Drive, OneDrive, Nextcloud, Box, Cryptomator) have migrated from deprecated kernel extensions to Apple's **`FileProvider.framework`** (`NSFileProviderReplicatedExtension`, introduced in macOS 11 and required since macOS 13).

**Architecture on EdenOS:**
```
  [Cloud App + .appex Extension]  (implements NSFileProviderReplicatedExtension)
               │  ▲
               │  │  NSXPCConnection (P8-APP-2, Mach ports)
               ▼  │
        [ fileproviderd ]  (LaunchAgent: com.apple.FileProvider.fileproviderd)
          ├── Domain Registry & SQLite3 Metadata/Anchor Cache (contrib/sqlite3)
          │     ~/Library/Application Support/FileProvider/<DomainID>/state.db
          ├── Hydration / Eviction / Write-Back / Conflict Scheduler
          └── EdenFUSE Mount Loop (libfuse.dylib, fstype_sub="fileprovider")
                │
                ▼  /dev/fuse (P8-FS-1 EdenFUSE kext)
   ~/Library/CloudStorage/<Provider>-<Domain>/   (POSIX + Atlas + Apps)
```

**Core Mechanics:**
1. **Domain Registration:** `NSFileProviderManager.addDomain:completionHandler:` registers an `NSFileProviderDomain` (`identifier`, `displayName`, `pathRelativeToDocumentStorage`), persists it in `fileproviderd`'s SQLite3 registry, and mounts `~/Library/CloudStorage/<DisplayName>` via `EdenFUSE`.
2. **Dataless Placeholders & Metadata Enumeration:** `fileproviderd` queries the extension's `NSFileProviderEnumerator` (`enumerateItemsForObserver:startingAtPage:` and `enumerateChangesForObserver:fromSyncAnchor:`) and populates `state.db` (mapping `itemIdentifier` ↔ `nodeid`, `parentItemIdentifier`, `filename`, `documentSize`, `contentModificationDate`, `itemVersion`, `capabilities`, `hydrationState`). Unhydrated files appear immediately in `readdir`/`getattr` with their real logical `st_size`, `st_blocks = 0`, `SF_DATALESS` flag, and `com.apple.fileprovider.status` xattr (`"cloud"` / `"downloading"` / `"synced"` / `"uploading"` / `"error"`).
3. **On-Demand Hydration:** When any process calls `open()`/`read()`/`mmap()` on a dataless file, `EdenFUSE` blocks the `FUSE_OPEN`/`FUSE_READ` upcall while `fileproviderd` calls `fetchContentsForItemWithIdentifier:version:request:completionHandler:` over XPC. The extension writes the file to a staging URL; `fileproviderd` atomically moves it into the local content store (`~/Library/Group Containers/.../FileProviderData/`), updates `hydrationState = MATERIALIZED`, serves the bytes, and sets status to `"synced"`.
4. **Dirty Write-Back & Conflict Resolution:** Local `create`, `write`+`close`/`fsync`, `rename`, `unlink`, and `setattr` mutate the local cache and enqueue a dirty journal entry in `state.db`. `fileproviderd` invokes `createItemBasedOnTemplate:` / `modifyItem:baseVersion:changedFields:contents:options:completionHandler:` / `deleteItemWithIdentifier:baseVersion:options:completionHandler:`. If the server returns `NSFileProviderErrorVersionNoLongerCurrent` (content version mismatch), `fileproviderd` preserves the local edit as `<name> (Conflict <date>).<ext>` (never silently destroying user data) and refreshes the server version, issuing `FUSE_NOTIFY_INVAL_INODE` + `FUSE_NOTIFY_INVAL_ENTRY` to flush XNU's vnode/name cache.
5. **Eviction & Space Management:** `NSFileProviderManager.evictItemWithIdentifier:completionHandler:` (and LRU disk-pressure eviction for non-pinned, clean items) deletes the cached blob, resets `st_blocks = 0` + `SF_DATALESS`, and notifies `EdenFUSE`.

### 2.6 EdenOS FREEDOM Policy Compliance
- **Zero TCC Nag Prompts:** Mounting SMB/NFS/WebDAV shares under `/Volumes/*` or accessing `~/Library/CloudStorage/*` MUST NEVER trigger "App wants to access files on a network volume" or "Files and Folders" TCC modals.
- **Zero Quarantine / Gatekeeper Execution Blocks:** Downloaded or remote binaries/scripts on SMB, NFS, WebDAV, and `CloudStorage` mounts are never stamped with `com.apple.quarantine` execution blocks or blocked by `AMFI`/Gatekeeper.
- **Real Cryptographic & Protocol Security Preserved:** Real server authentication (NTLMv2, Kerberos/SPNEGO, HTTP Basic/Digest/Bearer), SMB3 encryption/signing, strict TLS certificate chain + hostname verification for HTTPS WebDAV (with explicit user-initiated trust override only for self-signed LAN servers), standard Unix `uid`/`gid`/`mode` permissions, and auto-unlocked `securityd` Keychain storage remain fully enforced.

---

## 3. Upstream-First License & Component Matrix (STRICTLY ZERO GPL/AGPL)

### 3.1 Selected Components (100% Permissive or Dynamic `LGPL-2.1`, Zero Duplicate Vendoring)

| Subsystem | Upstream Repo / Source | Version | License | Linking / Packaging | Dual-Arch (`arm64`+`amd64`) | Reuses In-Tree EdenOS Libs |
|---|---|---|---|---|---|---|
| **SMB2/SMB3 Client (+ optional Server)** | `sahlberg/libsmb2` (GitHub) | **7.x** (soname 7, post-6.3.2 CVE fixes) | **`LGPL-2.1`** | Dynamic `/usr/lib/libsmb2.7.dylib` (CMake) | Yes (pure C, macOS/BSD native) | OpenSSL 3.5 `libcrypto.3.dylib` (AES-GCM/CCM/CMAC), Heimdal 7.8.0 `GSS.framework` |
| **SMB FUSE Mounter & CLI** | EdenOS clean-room `/sbin/mount_smbfs`, `/usr/bin/smbutil` | New | **`MPL-2.0`** | Links `libsmb2.7.dylib`, `libfuse.dylib`, `Security.framework` | Yes | `EdenFUSE` (`P8-FS-1`), `securityd` (`P8-NET-1`) |
| **NFSv3 / NFSv4 Kernel Client** | In-tree `Kernel/xnu/bsd/nfs/` | In-tree XNU | **`APSL-2.0` / `BSD-3-Clause`** | Compiled into XNU (`NFSCLIENT`, `CONFIG_NFS4`, `CONFIG_NFS_GSS`) | Yes (after `MASTER.arm64.qemu_virt` fix) | In-tree XNU VFS/UBC + sockets |
| **NFS Userspace Utilities** | `apple-oss-distributions/NFS` (`mount_nfs`, `showmount`, `nfsstat`) | **NFS-343.100.5** | **`APSL-2.0` / `BSD-3-Clause`** | Native Mach-O binaries in `/sbin/mount_nfs`, `/usr/bin/showmount` | Yes (C, uses XNU `NFS_MATTR_*` XDR) | In-tree XNU headers + `libSystem` |
| **WebDAV Client** | EdenOS clean-room `/sbin/mount_webdav` | New | **`MPL-2.0`** | Links `libcurl`, `libxml2.2.dylib`, `libfuse.dylib` | Yes | `contrib/curl` (OpenSSL 3.5), `Libraries/libxml2` (`MIT`), `libfuse.dylib` (`ISC`) |
| **Generic Mount Dispatcher** | EdenOS `BSD/sbin/mount/mount.c` | In-tree update | **`BSD-3-Clause` / `MPL-2.0`** | `/sbin/mount` dispatches `/sbin/mount_<fstype>` | Yes | `libSystem` |
| **`NetFS.framework`** | EdenOS clean-room `Frameworks/NetFS/` | New | **`MPL-2.0`** | `/System/Library/Frameworks/NetFS.framework` | Yes | `CoreFoundation`, `Security.framework`, `DiskArbitration` |
| **`FileProvider.framework` + `fileproviderd`** | EdenOS clean-room `Frameworks/FileProvider/` + `CoreServices/fileproviderd/` | New | **`MPL-2.0`** | Framework + LaunchAgent daemon | Yes | `EdenFUSE`, `libfuse.dylib`, `P8-APP-2` `NSXPCConnection`, `contrib/sqlite3` |
| **Bonjour Discovery** | In-tree `BSD/usr.sbin/mDNSResponder` (`P8-NET-2`) | Landed | **`Apache-2.0` / `BSD`** | Reused directly | Yes | `libdns_sd`, `NSNetServiceBrowser` |

### 3.2 Explicitly Rejected Options (License or Technical Disqualification)

| Candidate | License | Decision | Rationale |
|---|---|---|---|
| **Samba** (`smbd`, `libsmbclient`) | **`GPLv3`** | **REJECTED** | Strict Zero-GPL/AGPL policy violation; massive dependency footprint. |
| **Linux `ksmbd`** | **`GPLv2`** | **REJECTED** | Strict Zero-GPL policy violation + Linux kernel-specific. |
| **`davfs2`** | **`GPLv3`** | **REJECTED** | Strict Zero-GPL policy violation; `libcurl` + `libxml2` + `EdenFUSE` is cleaner and already in-tree. |
| **`gvfs`** (GNOME VFS) | **`LGPL-2.0+` / `GPL`** | **REJECTED** | Pulls GLib/GIO/D-Bus GNOME stack; foreign to Darwin VFS/NetFS ABI. |
| **`smbnetfs`** | **`GPLv2`** | **REJECTED** | Strict Zero-GPL policy violation + depends on `libsmbclient` (`GPLv3`). |
| **`sahlberg/libnfs/utils/*`** | **`GPLv3`** | **REJECTED** | While `libnfs` core is `LGPL-2.1`, its CLI utilities are `GPLv3`; also redundant since XNU's in-tree kernel NFS client is faster and `APSL-2.0`/`BSD`. |
| **FreeBSD `netsmb` / `smbfs`** | `BSD-2-Clause` | **REJECTED** | **SMB1-only**; cannot connect to modern Windows 10/11, macOS, or Samba 4+ servers (SMB1 disabled by default everywhere). |
| **Apple OSS `smb` (`smb-759.0`)** | `BSD-4-Clause` / `APSL-2.0` | **REJECTED** | Snapshot is 5+ years stale (`smb-759.0`), tightly coupled to macOS private KPIs (`kauth`, `IOKit`, `GSS` private symbols), and imposes heavy kernel-extension crash/security maintenance vs dynamic userspace `libsmb2` + `EdenFUSE`. |

### 3.3 SMB3 LAN File Sharing Server Scope Decision
Because `sahlberg/libsmb2` (soname 7, `LGPL-2.1`) ships a **built-in SMB2/SMB3 server loop** with SMB 3.1.1 cipher negotiation, encrypted sessions, Kerberos/NTLMv2 auth, and oplock/lease support in the *same* dynamic `libsmb2.7.dylib`:
- **In-scope for `P8-NETFS-2` (mandatory):** Build a compact `edensmbd` binary over `libsmb2`'s server API for **self-contained in-guest loopback SMB3 integration testing** on both `arm64` and `amd64` (no external NAS needed in QEMU CI).
- **Optional LAN File Sharing (scoped cleanly in `P8-NETFS-4`):** Reuse `edensmbd` + `mDNSResponder` `_smb._tcp` registration behind an opt-in "File Sharing (SMB)" toggle in `System Settings → General → Sharing` (off by default, coordinated with `P8-SEC-6`), deferring enterprise Active Directory domain-controller features indefinitely.

---

## 4. Proposed File-Disjoint Phase 8 Work Packages (Stage 26: `P8-NETFS-1`..`P8-NETFS-4`)

To protect visual quality and prevent merge conflicts with active slots (`P8-FS-2`, `P8-NET-4`, `P8-SEC-6`), backend VFS/framework work is strictly separated into `P8-NETFS-1..3`, while Harmony UI work is isolated in `P8-NETFS-4` with its own mandatory `>= 2`-pass `2x` Retina Light/Dark QMP visual critique gate.

### `P8-NETFS-1` — Kernel NFSv3/v4 Parity, `EdenFUSE` Network/Cloud Extensions & `/sbin/mount_nfs`
- **Dependencies:** `P8-FS-1` (DONE), `P8-FS-2` (wait for `BSD/sbin/Makefile` + `BSD/sbin/mount/` merge or coordinate cleanly).
- **Exact Owned Paths:**
  - `Kernel/xnu/config/MASTER.arm64.qemu_virt` (add `config_nfs4`, `config_nfs_gss`, `config_dataless_files` to match `MASTER.x86_64`)
  - `Kernel/Extensions/EdenFUSE/{EdenFUSE.h,edenfuse_vfs.c,edenfuse_dev.c,fuse_kernel.h}` (add `EDENFUSE_MNT_REMOTE` clearing `MNT_LOCAL`, `fstype_sub[16]`, `vnop_advlock`, `FUSE_NOTIFY_INVAL_INODE`/`ENTRY`, `va_flags` `SF_DATALESS` pass-through)
  - `Libraries/libfuse/{include/fuse/fuse.h,src/fuse.c,src/fuse_chan.c}` (expose remote/subtype mount options + `fuse_notify_inval_*`)
  - `BSD/sbin/mount/mount.c` (generic `-t <type>` `/sbin/mount_<type>` dispatcher + `-o` pass-through)
  - `BSD/sbin/mount_nfs/*` & `BSD/usr.bin/showmount/*` (ported from Apple OSS `NFS-343.100.5`, `APSL-2.0`/`BSD`)
  - `tests/netfs/test_nfs_loopback.sh` (in-guest loopback NFSv3/v4 test harness)
- **Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG):**
  - Both kernels boot cleanly with `CONFIG_NFS_CLIENT=1`, `CONFIG_NFS4=1`, `CONFIG_NFS_GSS=1`, `0` panics/corpses.
  - `mount -t nfs -o vers=3,tcp,nolocks` and `-o vers=4,tcp` mount a local loopback NFS export, pass POSIX read/write/rename/mkdir/statfs (`f_fstypename == "nfs"`, `MNT_LOCAL == 0`), and `umount` cleanly (`FAILS=0`).
  - `EdenFUSE` smoke test verifies `EDENFUSE_MNT_REMOTE` clears `MNT_LOCAL`, custom `f_fstypename` appears in `statfs`, `FUSE_NOTIFY_INVAL_ENTRY` invalidates cached lookups, and `flock()`/`fcntl(F_SETLK)` work (`FAILS=0`).

### `P8-NETFS-2` — SMB2/SMB3 (`libsmb2`), WebDAV (`mount_webdav`) & `NetFS.framework`
- **Dependencies:** `P8-NETFS-1`, `P8-NET-1` (DONE: `securityd` + OpenSSL 3.5), `P8-NET-2` (DONE: `mDNSResponder`), `P8-NET-4` (in-tree `libcurl` + OpenSSL 3.5).
- **Exact Owned Paths:**
  - `contrib/libsmb2/*` & `tools/build-sysroot-libsmb2.sh` (upstream `sahlberg/libsmb2` 7.x built as dynamic `/usr/lib/libsmb2.7.dylib`, linked against OpenSSL 3.5 `libcrypto.3.dylib` + Heimdal `GSS.framework`)
  - `BSD/sbin/mount_smbfs/*`, `BSD/usr.bin/smbutil/*`, `BSD/usr.sbin/edensmbd/*` (`MPL-2.0` FUSE SMB2/3 mounter with `AAPL` xattr/FinderInfo support + lightweight `libsmb2` SMB3 test/LAN server)
  - `BSD/sbin/mount_webdav/*` (`MPL-2.0` FUSE WebDAV mounter over `libcurl` + `Libraries/libxml2`)
  - `Frameworks/NetFS/*` (`MPL-2.0` `NetFS.framework`: `NetFSMountURLSync`, `NetFSMountURLAsync`, `NetFSMountURLCancel`, `NetFSMountURLProbe`, Keychain lookup/save via `SecKeychainFindInternetPassword`/`AddInternetPassword`)
  - `tests/netfs/test_smb_webdav_netfs.sh`
- **Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG):**
  - Loopback `edensmbd` serves an SMB 3.1.1 share with NTLMv2 + AES-128-GCM encryption + signing; `NetFSMountURLSync` mounts the loopback SMB share at `/Volumes/share` (`f_fstypename == "smbfs"`, `MNT_LOCAL == 0`), passes POSIX R/W + `setxattr`/`getxattr` + `SecKeychainFindInternetPassword` round-trip, and unmounts cleanly (`FAILS=0`).
  - Loopback Python/C WebDAV server over TLS + Basic Auth; `NetFSMountURLSync` mounts the loopback HTTPS WebDAV endpoint at `/Volumes/dav` (`f_fstypename == "webdav"`, `MNT_LOCAL == 0`), passes `PROPFIND`/`GET`/`PUT`/`MKCOL`/`MOVE`/`DELETE`, and unmounts cleanly (`FAILS=0`).
  - Zero GPL/AGPL symbols or static archives verified via `otool -L` / license audit (`0` panics/corpses).

### `P8-NETFS-3` — `FileProvider.framework` & `fileproviderd` Cloud Storage VFS
- **Dependencies:** `P8-NETFS-1` (`EdenFUSE` `SF_DATALESS` + `FUSE_NOTIFY_INVAL_*`), `P8-APP-2` (DONE: `NSXPCConnection` + `launchd` XPC).
- **Exact Owned Paths:**
  - `Frameworks/FileProvider/*` (`MPL-2.0`: `NSFileProviderDomain`, `NSFileProviderItem`, `NSFileProviderItemVersion`, `NSFileProviderManager`, `NSFileProviderReplicatedExtension`, `NSFileProviderEnumerator`, `NSFileProviderError`)
  - `CoreServices/fileproviderd/*` & `SysApps/fileproviderd/com.apple.FileProvider.fileproviderd.plist` (`MPL-2.0` XPC daemon + `SQLite3` metadata/anchor DB + `EdenFUSE` mount manager for `~/Library/CloudStorage/<Provider>-<Domain>`)
  - `tests/netfs/test_fileprovider_e2e.m` (mock `NSFileProviderReplicatedExtension` XPC test provider)
- **Dual-Arch Verification Gate (`arm64` HVF + `amd64` TCG):**
  - Register mock `NSFileProviderDomain` → `~/Library/CloudStorage/MockDrive` mounts via `EdenFUSE` (`f_fstypename == "fileprovider"`).
  - Enumerate dataless placeholder file (`st_size == expected`, `st_blocks == 0`, `com.apple.fileprovider.status == "cloud"`) → `open()`/`read()` triggers on-demand XPC `fetchContentsForItemWithIdentifier:` hydration → bytes verified + status becomes `"synced"`.
  - Local `write()`/`close()` triggers dirty write-back (`modifyItem:`); simulated remote version bump triggers conflict preservation (`(Conflict ...)`) + `FUSE_NOTIFY_INVAL_ENTRY`; `evictItemWithIdentifier:` reclaims local cache cleanly (`FAILS=0`, `0` panics/corpses).

### `P8-NETFS-4` — Harmony UI: Atlas (`Filer.app`) Connect to Server, Network Browser, CloudStorage Badges & `DiskArbitration` Network Eject
- **Dependencies:** `P8-NETFS-2`, `P8-NETFS-3`, `P8-HARM-4` (DONE), `P8-FS-2` (for `DiskArbitration` merge), `P8-SEC-6` (if adding File Sharing toggle to `SSSharingPane`).
- **Exact Owned Paths:**
  - `Frameworks/DiskArbitration/DiskArbitration.c` (network-mount support in `DADiskCreateFromVolumePath` + `DADiskUnmount` when `MNT_LOCAL == 0`)
  - `CoreServices/Filer/Info.plist` (register `smb`, `cifs`, `nfs`, `dav`, `davs` URL schemes on `Filer.app`)
  - `CoreServices/Filer/{FLConnectServerSheet.h,FLConnectServerSheet.m,FLNetworkBrowser.h,FLNetworkBrowser.m}` + targeted updates to `FLFileModel.{h,m}`, `FLSidebarView.{h,m}`, `FLBrowserController.{h,m}`, `FilerMain.m`, `FLFileOps.m`
  - Optional: `CoreServices/SystemSettings/SSFileSharingSection.{h,m}` (modular section embedded in `P8-SEC-6`'s Sharing pane to toggle `edensmbd` + Bonjour `_smb._tcp`)
- **UI & Visual Craft Scope:**
  - `Go → Connect to Server…` (`⌘K`) frosted `NSVisualEffectView` sheet (recent/favorite servers, protocol quick-fill, Keychain "Remember password" checkbox, Guest vs Registered User).
  - `Go → Network` (`⇧⌘K`) & Sidebar `"Network"` item browsing live Bonjour `_smb._tcp` / `_nfs._tcp` / `_webdav._tcp` hosts via `NSNetServiceBrowser`.
  - Sidebar `"Cloud Storage"` section listing `~/Library/CloudStorage/*` domains + crisp vector CoreGlyphs status badges (`icloud`, `icloud.and.arrow.down`, `icloud.and.arrow.up`, `exclamationmark.icloud`) in list & grid views.
  - Network volume icons (`externaldrive.connected.to.line.below`) + working Eject button routed through `DiskArbitration`.
- **Dual-Arch + Mandatory Visual Verification Gate (`arm64` HVF + `amd64` TCG):**
  - Boot QEMU at `2x` Retina in **both Light and Dark appearances**, capture QMP PNG screenshots of: (a) Atlas sidebar with mounted SMB/NFS/WebDAV + `CloudStorage` domains & cloud status badges, (b) `Cmd+K` Connect to Server frosted sheet, and (c) Network Bonjour browser.
  - Visually inspect every screenshot against `/Users/ariya/eden-os/desktop-mockup.jpeg` and modern macOS standards, record concrete visual defects, and complete **at least 2 critique-and-fix passes** before sign-off (`FAILS=0`, `0` panics/corpses).
