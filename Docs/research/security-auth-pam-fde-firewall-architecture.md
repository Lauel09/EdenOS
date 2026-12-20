<!-- SPDX-License-Identifier: MPL-2.0 -->
# Research Track #15: Multi-User OS Security, OpenPAM, OpenDirectory, Authorization, FREEDOM Full-Disk Encryption, Packet Filter (`pf`) Firewall & OpenSSH Architecture (`arm64` + `amd64`)

**Status:** Read-Only Architecture Specification — Ready for Director Audit & Phase 8 Promotion (`P8-SEC-1`..`P8-SEC-6`)  
**Role:** Principal OS Security, Auth & Storage-Crypto Architect (Research-Only Slot #6)  
**Target Architectures:** `arm64` (Apple Silicon / QEMU `virt` / bare-metal ARM64) + `amd64` (x86_64 QEMU `q35` / bare-metal UEFI)  
**Policy Constraints:** Upstream-First · Zero GPL/AGPL · Zero Duplicate Vendoring · **FREEDOM Policy (Non-Negotiable)**  
**Builds On (Zero Duplication):** `P8-NET-1` (OpenSSL 3.5 LTS + `securityd` encrypted Keychain), `P8-HW-1`/`P8-HW-4` (`EdenBoot` UEFI 2.10 + 4-partition GPT A/B + `EdenOS Data`), `P8-HARM-1..4` (Harmony Design System & `System Settings.app`), `P8-DSK-4` (`powerd`), `P8-DEV-3` (FREEDOM `lldb`/`DTrace`), `P8-APP-1` (FREEDOM `sandbox`/JIT/`csops`)

---

## 1. Executive Summary & Security Architecture Map

EdenOS has crossed 91% of its 6-layer bottom-up roadmap and delivered single-user desktop login (`loginwindow` + `eden-auth`), encrypted Keychain design (`P8-NET-1`), and dual-slot bare-metal boot (`P8-HW-1`). However, an evidence-backed audit of the live codebase reveals **six critical multi-user security gaps** that prevent EdenOS from operating as a hardened daily-driver OS:

1. **No PAM & Split-Brain User Database:** `/usr/lib/libpam.2.dylib` does not exist; `BSD/usr.bin/passwd/passwd.c` cannot compile (`<security/openpam.h>` missing); `BSD/usr.bin/sudo` (real ISC-licensed **Sudo 1.9.15p5** already in tree) is unwired and unbuilt; `Frameworks/OpenDirectory` and `Frameworks/DirectoryService` have no Makefiles; and `loginwindow`/`login` rely on a bespoke `/etc/eden-passwd` flat file invisible to `getpwnam(3)` and `mbr_check_membership(3)`.
2. **All GUI Sessions Run as `UID 0 (root)`:** `CoreServices/loginwindow/loginwindow.c:1384-1431` sets `USER`/`HOME` environment variables when spawning `Dock.app`, `SystemUIServer`, and user apps, **without calling `setuid()`, `setgid()`, `initgroups()`, or `setaudit_addr()`**. `loginwindow` also hardcodes a single user from `/etc/eden-login-user` (no multi-user avatar picker), lacks `SACLockScreenImmediate`/`CGSession -suspend`, and never unlocks `securityd`'s login keychain.
3. **In-Process Mock `Authorization.framework` & Broken Non-Root `SMJobBless`:** `Frameworks/Security/eden/SecEdenAuthorization.c:136-385` unconditionally grants every `AuthorizationCopyRights` call in-process, stores `AuthorizationExternalForm` in a process-local static array (`g_ext[64]`, breaking cross-process IPC), and hard-fails `AuthorizationExecuteWithPrivileges` (`-60031`) for non-root callers. `Frameworks/ServiceManagement/ServiceManagement.m:312-355` (`SMJobBless`) attempts to write `/Library/PrivilegedHelperTools` in-process, failing with `EACCES` for normal users.
4. **No At-Rest Full-Disk Encryption:** `EdenOS Data` (`p4` in `P8-HW-4`) is unencrypted HFS+, `Kernel/Extensions/corecrypto/algorithms/e7_aes.c` implements only table-based (cache-timing-vulnerable) software AES-ECB/CBC with no XTS mode and no AES-NI/ARMv8-Crypto acceleration, and `DiskImageMounter` has zero encrypted `.dmg` support.
5. **No Userspace Firewall & `arm64` `pflog` Kernel Gap:** XNU 6153.141.1 ships full `pf` (`pf.c`, `pf_ioctl.c`, `if_pflog.c`, `kpi_socketfilter.c`), **but** `Kernel/xnu/config/MASTER.arm64.qemu_virt:45` omits `pflog` (unlike `MASTER.x86_64:37`), and zero `pfctl`, `pflogd`, `/etc/pf.conf`, or `socketfilterfw` exists in userland.
6. **OpenSSH Linked Against EOL OpenSSL 3.0.18 Without PAM/BSM + Incomplete Settings Security Panes:** `tools/build-openssh.sh:18,219` statically links OpenSSH 9.9p2 against OpenSSL 3.0.18 without `--with-pam` or `--with-audit=bsm`; `Libraries/openbsm` builds `libbsm.0.dylib` but omits `auditd`/`praudit`; and `System Settings.app` lacks `Privacy & Security`, `Firewall`, and `Sharing / Remote Login` panes.

### Unified Multi-User Security Architecture (FREEDOM-Compliant)

Every layer enforces **real UNIX privilege separation and owner-controlled cryptography** while strictly forbidding Apple lockdown mechanisms (zero SIP/rootless, zero Gatekeeper/notarization blocks, zero AMFI code-signing kills, zero TCC blocks on the machine owner, zero T2/Activation Lock/iCloud-forced escrow):

```
+---------------------------------------------------------------------------------------------------+
|                             HARMONY USERLAND & DESKTOP SHELL (UID >= 501)                         |
|  loginwindow (avatar picker, lock, FUS)  |  SecurityAgent (GUI auth sheet)  |  System Settings    |
|  ssh / sudo / passwd / dscl / sysadminctl / pfctl / socketfilterfw / edencrypt / fdesetup         |
+--------------------+-------------------------------+------------------------------+---------------+
                     |                               |                              |
                     v                               v                              v
+------------------------------------+  +-----------------------------+  +--------------------------+
|   AUTH & IDENTITY PLANE (P8-SEC-1) |  |  PRIVILEGE PLANE (P8-SEC-3) |  |   NETWORK & AUDIT PLANE  |
|  /usr/lib/libpam.2.dylib (OpenPAM) |  |  authd (com.apple.authd)    |  |   (P8-SEC-5 / P8-SEC-6)  |
|  pam_opendirectory -> opendirectoryd  |  /var/db/auth.db (SQLite3)  |  |  pfctl / pflogd          |
|  /var/db/dslocal/nodes/Default/    |  |  security_authtrampoline    |  |  socketfilterfw (path)   |
|    {users,groups}/*.plist          |  |  SMJobBless privileged RPC  |  |  sshd (OpenSSH 9.9p2 +   |
|  Synced /etc/{passwd,master.passwd}|  |  (ZERO code-sign gates!)    |  |   OpenSSL 3.5 + OpenPAM) |
|  pam_keychain -> securityd (P8-NET)|  |                             |  |  auditd / libbsm (BSM)   |
+--------------------+---------------+  +--------------+--------------+  +------------+-------------+
                     |                                 |                              |
                     v                                 v                              v
+---------------------------------------------------------------------------------------------------+
|                              XNU KERNEL (arm64 + amd64, FREEDOM POLICY)                           |
|  Process & Session: setuid/setgid/initgroups · audit_session (asid) · launchd gui/<uid> Aqua      |
|  Storage Crypto (P8-SEC-4): IOEdenCrypt (IOFilterScheme) · LUKS2 header · AES-256-XTS (AES-NI/CE) |
|  Network Filter (P8-SEC-5): /dev/pf + pflog0 (arm64+amd64) · IOEdenAppFirewall (sflt_register)    |
|  Hardening (P8-SEC-6): sugid_coredump=0 · ASLR · non-JIT W^X · MAP_JIT & lldb/dtrace UNRESTRICTED |
+---------------------------------------------------------------------------------------------------+
                     ^
                     | Master Volume Key via UEFI Boot-Time Memory (wiped immediately post-mount)
+---------------------------------------------------------------------------------------------------+
|                   PRE-BOOT UNLOCK: EdenBoot UEFI 2.10 (P8-HW-1) / Early-Userland                  |
|   GPT p4 (EdenOS Data) LUKS2 Header · Argon2id KDF · Passphrase OR 24-char Base32 Recovery Key    |
+---------------------------------------------------------------------------------------------------+
```

---

## 2. Deep-Dive Pillar 1: OpenPAM (`libpam.2.dylib`), Password Hashing & Multi-User Directory (`OpenDirectory` / `dscl` / `sysadminctl`)

### 2.1 Apple macOS Mechanism
- **PAM ABI:** macOS ships upstream **OpenPAM** as `/usr/lib/libpam.2.dylib` (symlinked from `/usr/lib/libpam.dylib`), headers in `/usr/include/security/{pam_appl.h,pam_modules.h,pam_types.h,openpam.h}`, modules in `/usr/lib/pam/pam_*.so.2`, and per-service stacks in `/etc/pam.d/{login,sudo,su,authorization,screensaver,sshd,passwd,chkpasswd}`.
- **Local Directory Store:** Authoritative local accounts live in `/var/db/dslocal/nodes/Default/users/<name>.plist` and `/var/db/dslocal/nodes/Default/groups/<name>.plist` (binary or XML plists, `0600 root:wheel` for users containing `ShadowHashData`). `opendirectoryd` serves Mach/XPC RPCs (`com.apple.system.opendirectoryd.api` and `com.apple.system.opendirectoryd.membership`) consumed by `OpenDirectory.framework`, `libsystem_info` (`ds_module.c` and `membership.c`), `dscl`, and `sysadminctl`.
- **Password Hash Schema (`ShadowHashData`):** Inside each user plist, `ShadowHashData` is an array containing a binary plist `NSData` blob whose dictionary holds `SALTED-SHA512-PBKDF2` (`{ entropy: <128B>, iterations: <uint32>, salt: <32B> }`). macOS `PBKDF2-HMAC-SHA512` uses 100,000+ iterations; EdenOS can additionally store an `EDEN-ARGON2ID` key in the same `ShadowHashData` dictionary for memory-hard verification while maintaining full `SALTED-SHA512-PBKDF2` compatibility with macOS tooling.

### 2.2 Concrete EdenOS Codebase Audit (`file:line`)

| Component & Location | Current State & Concrete Defects | License |
| :--- | :--- | :--- |
| `BSD/lib/libcrypt/Makefile:1-34`, `crypt.c:1-30` | FreeBSD `libcrypt` (`crypt-md5.c`, `crypt-nthash.c`, `crypt-sha256.c`, `crypt-sha512.c`). Missing `PBKDF2-SHA512` and `Argon2id`; not wired into `BSD/lib/Makefile` as a dylib. | `BSD-2-Clause` |
| `BSD/libexec/eden-auth/eden-auth.c:23-295` | Clean constant-time (`ct_memeq`, L31-41) `PBKDF2-HMAC-SHA512` (100,000 iters, 16B salt, 32B DK via `CCKeyDerivationPBKDF`) verifying/updating `/etc/eden-passwd` (`0600 root:wheel`, atomic `mkstemp`+`rename`). **Gaps:** No PAM integration, no `Argon2id`, no `dslocal` plist sync, no `securityd` keychain unlock. | `MPL-2.0` |
| `BSD/usr.bin/login/Makefile:1-2`, `login.c:36-78` | Explicitly notes "no PAM/utmp dependency (neither exists in this tree yet)". Contains hacky `lookup_eden_passwd()` fallback because `getpwnam()` only reads `/etc/passwd` and misses `/etc/eden-passwd`. Excluded from `BSD/usr.bin/Makefile`. | `BSD-3-Clause` |
| `BSD/usr.bin/passwd/passwd.c:47-55` | FreeBSD PAM-based `passwd(1)` (`#include <security/pam_appl.h>`, `<security/openpam.h>`). Cannot compile today; excluded from `BSD/usr.bin/Makefile`. | `BSD-3-Clause` |
| `BSD/usr.bin/sudo/LICENSE.md:1-18`, `NEWS:1`, `Makefile:1-22` | **Real upstream Sudo 1.9.15p5 (`ISC` license — zero GPL!) is already vendored in tree.** However, `Makefile:1-22` is a broken legacy ravynOS autotools wrapper (`--with-bsm-audit --with-logincap`, missing `--with-pam`, broken cross-compile flags, excluded from `BSD/usr.bin/Makefile`). | `ISC` |
| `Frameworks/OpenDirectory/` & `Frameworks/DirectoryService/` | Unmodified Apple OSS sources (`APPLE_LICENSE`, Xcode projects only). **No Makefiles**; absent from `Frameworks/Makefile:1-80`. | `APSL-2.0` |
| `Libraries/Libsystem/libsystem_info/lookup.subproj/libinfo.c:206,415` & `membership.subproj/membership.c:653-725` | `getpwnam`/`getgrnam` fall back to `file_module.c` (`/etc/passwd`, `/etc/group`) because `opendirectoryd` does not exist; `mbr_check_membership_ext` (L706) calls `_od_rpc_call("mbr_check_membership", ...)` when `DS_AVAILABLE` is set (returning `EIO` without `opendirectoryd`) or degrades to `compatibility_check_membership()`. | `APSL-2.0` |

### 2.3 Upstream-First Evaluation & License Compliance
- **OpenPAM (`libpam.2.dylib`):** Vendor upstream **OpenPAM** (`20230627` "Zingiber" or latest `2025` release, `BSD-3-Clause`, `https://www.openpam.org/`). Compiles cleanly with Clang for `arm64` + `amd64`, zero external dependencies beyond `libSystem`, exact macOS ABI (`/usr/lib/libpam.2.dylib` with `-compatibility_version 3.0.0 -current_version 3.0.0`).
- **Argon2id:** Reuse **OpenSSL 3.5 LTS** (`P8-NET-1`, `Apache-2.0`) which natively includes **RFC 9106 Argon2id** (`EVP_KDF_fetch(NULL, "ARGON2ID", NULL)` / `OSSL_KDF_PARAM_ARGON2_*`)! Zero need to vendor `libargon2` separately.
- **`sudo`:** Build the **already-vendored `BSD/usr.bin/sudo` (1.9.15p5, `ISC`)** with `--with-pam --with-bsm-audit --disable-shared-libutil --enable-static-sudoers --with-secure-path` and `04755 root:wheel` staging. Optionally offer OpenBSD `doas` (`ISC`) only as a secondary package via Homebrew, not replacing `sudo` (which macOS scripts/Homebrew expect).
- **`opendirectoryd` + `OpenDirectory.framework`:** Build a clean, lightweight **`MPL-2.0` `opendirectoryd`** LaunchDaemon serving the local `dslocal` plist store (`/var/db/dslocal/nodes/Default/{users,groups}/*.plist`) over XPC (`com.apple.system.opendirectoryd.api` + `com.apple.system.opendirectoryd.membership`), backed by a thin `MPL-2.0` `OpenDirectory.framework` wrapper (avoiding the massive legacy C++ `DirectoryService` LDAP/ActiveDirectory monolith while preserving the exact `ODSession`/`ODNode`/`ODQuery`/`ODRecord` and `CFOpenDirectory` C/ObjC ABI).

### 2.4 Exact Architectural & ABI Design Spec

1. **OpenPAM Runtime & Modules (`/usr/lib/libpam.2.dylib`, `/usr/lib/pam/`):**
   - Stage `/usr/lib/libpam.2.dylib` + `/usr/lib/libpam.dylib` symlink + `/usr/include/security/{pam_appl.h,pam_modules.h,pam_types.h,openpam.h}`.
   - Implement core modules (`BSD-3-Clause` / `MPL-2.0`) under `/usr/lib/pam/`:
     - `pam_opendirectory.so.2`: Primary auth/account/password module. Talks to `opendirectoryd` (with direct root-only read fallback to `/var/db/dslocal/nodes/Default/users/<u >.plist` + `/etc/eden-passwd` for early single-user boot). Verifies `EDEN-ARGON2ID` (default for new hashes: `m=65536 KiB`, `t=3`, `p=1`, 16B salt, 32B tag via OpenSSL 3.5 `EVP_KDF`), `SALTED-SHA512-PBKDF2` (macOS `ShadowHashData` & `eden-auth` `$pbkdf2-sha512$`), and legacy `crypt(3)` hashes in constant time.
     - `pam_unix.so.2`: Standard `/etc/master.passwd` fallback for POSIX tools.
     - `pam_rootok.so.2`, `pam_permit.so.2`, `pam_deny.so.2`, `pam_env.so.2`, `pam_nologin.so.2`, `pam_group.so.2`, `pam_self.so.2`.
     - `pam_keychain.so.2`: On `pam_sm_authenticate` (captures `PAM_AUTHTOK` in locked memory) + `pam_sm_open_session`, sends the verified password over Mach/XPC to `P8-NET-1` `securityd` (`com.apple.SecurityServer`) to auto-unlock `~/Library/Keychains/login.keychain-db` and immediately `explicit_bzero()`s the buffer. On `pam_sm_chauthtok`, re-wraps the login keychain master key with the new password.
   - Stage canonical `/etc/pam.d/` policies:
     - `/etc/pam.d/login`, `/etc/pam.d/sshd`: `auth required pam_opendirectory.so.2`, `auth optional pam_keychain.so.2`, `account required pam_nologin.so.2`, `account required pam_opendirectory.so.2`, `session required pam_env.so.2`, `session optional pam_keychain.so.2`.
     - `/etc/pam.d/sudo`: `auth sufficient pam_rootok.so.2`, `auth required pam_opendirectory.so.2`, `account required pam_permit.so.2`, `session required pam_permit.so.2`.
     - `/etc/pam.d/su`, `/etc/pam.d/authorization`, `/etc/pam.d/screensaver`, `/etc/pam.d/passwd`.

2. **Canonical Dual-Sync User & Group Store (`/var/db/dslocal` + `/etc/passwd`):**
   - Authoritative directory: `/var/db/dslocal/nodes/Default/users/<name>.plist` (`0600 root:wheel`) and `/var/db/dslocal/nodes/Default/groups/<name>.plist` (`0644 root:wheel`).
   - Exact Apple plist keys supported: `name`, `uid`, `gid`, `realname`, `home`, `shell`, `generateduid` (RFC 4122 UUID), `picture` (avatar path), `passwd` (`"********"`), `ShadowHashData` (binary plist containing `EDEN-ARGON2ID` + `SALTED-SHA512-PBKDF2`), `GroupMembership`, `GroupMembers` (UUIDs).
   - **Atomic POSIX Sync:** Every write through `opendirectoryd` (`dscl`, `sysadminctl`, `passwd`, `Setup Assistant`, `System Settings`) atomically regenerates `/etc/passwd` (`0644`), `/etc/master.passwd` (`0600`), and `/etc/group` (`0644`) via `mkstemp` + `fsync` + `rename` so unmodified BSD tools, `libsystem_info` `file_module.c`, and early-boot single-user shells always see consistent UIDs/GIDs/homes. Retire `/etc/eden-passwd` into a read-only migration path imported on first boot by `opendirectoryd`.
   - **`libsystem_info` Wiring:** Enable `ds_module.c` and `membership.c` (`mbr_uid_to_uuid`, `mbr_gid_to_uuid`, `mbr_check_membership`) against `opendirectoryd` with fast in-process fallback to `/etc/passwd` + `/etc/group` when `opendirectoryd` is not yet started (e.g., PID 1 early boot).
   - **CLIs:** Implement `/usr/bin/dscl` (`. -read`, `. -list`, `. -create`, `. -append`, `. -delete`, `. -passwd` on `/Users` and `/Groups`) and `/usr/sbin/sysadminctl` (`-addUser`, `-deleteUser`, `-admin`, `-password`, `-fullName`, `-home`, `-secureTokenStatus` no-op/compat under FREEDOM). Wire `/usr/bin/passwd`, `/usr/bin/login`, `/usr/bin/su`, and `/usr/bin/sudo` to `libpam.2.dylib`.

---

## 3. Deep-Dive Pillar 2: GUI Login, Screen Lock, Fast User Switching & Per-User Sessions (`loginwindow` + `SkyLight` + `launchd`)

### 3.1 Apple macOS Mechanism
- **Session Lifecycle:** `launchd` starts `loginwindow` in the `LoginWindow` Aqua context. Upon PAM authentication (`pam_start("authorization", ...)` / `pam_opendirectory` + `pam_keychain`), `loginwindow` creates a new kernel BSM audit session (`audit_session_join` / `setaudit_addr` with `AU_ASSIGN_ASID`), establishes the user's `gui/<uid>` `launchd` Aqua domain, drops privileges via `initgroups(user, gid)` + `setgid(gid)` + `setuid(uid)` for all user agents (`Dock`, `SystemUIServer`, `cfprefsd`, `pboard`, `usernoted`, user LaunchAgents), and hands console ownership to that `asid`.
- **Screen Lock:** Triggered via `Cmd+Ctrl+Q`, Apple/Eden Menu → Lock Screen, `powerd` idle/lid-close notification, `SACLockScreenImmediate()` (in `PrivateFrameworks/login.framework`), or `/System/Library/CoreServices/Menu Extras/User.menu/Contents/Resources/CGSession -suspend`. `loginwindow` raises a `kCGShieldingWindowLevel` window with exclusive HID grab in `SkyLightServer` while keeping all user processes running underneath; unlocking verifies PAM (`screensaver` stack) and unlocks `securityd`'s login keychain.
- **Fast User Switching (FUS):** `CGSession -switchToUserID <uid>` or Menu Bar User Switcher suspends the active `SkyLight` session (retaining its windows/surfaces in an inactive `sl_session_t` slot keyed by `asid`/`uid`) and displays the `loginwindow` user picker. Selecting another user either creates a new `gui/<uid2>` session or resumes their existing `sl_session_t` with zero app termination.

### 3.2 Concrete EdenOS Codebase Audit (`file:line`)

| Component & Location | Current State & Concrete Defects |
| :--- | :--- |
| `CoreServices/loginwindow/loginwindow.c:646-663` | `lw_pick_login_user()` reads a **single** username from `/etc/eden-login-user` (defaulting to `"root"`). No enumeration of `UID >= 501` users from `dslocal`, no user avatar picker, no "Other…" username input. |
| `CoreServices/loginwindow/loginwindow.c:667-708` | Calls `/usr/libexec/eden-auth` via `posix_spawn` instead of `libpam.2.dylib`. Never calls `pam_open_session` or unlocks `securityd` login keychain. |
| `CoreServices/loginwindow/loginwindow.c:1384-1431` | **CRITICAL PRIVILEGE BUG:** `spawn_session_agent()` spawns `Dock.app`, `SystemUIServer`, and `Alacritty.app` via `posix_spawn` **as `UID 0 (root)`** — never calls `initgroups()`, `setgid()`, `setuid()`, or `setaudit_addr()`. Only `USER`/`LOGNAME`/`HOME` env vars are set! |
| `CoreServices/loginwindow/loginwindow.c:1469-1555` | `lw_signal_uid_processes(uid, sig)` skips `uid < 500` (so when desktop apps run as root, logout sweep misses them unless caught by `bootout`). `launchctl bootout gui/<uid>` is invoked at L1536. |
| `CoreServices/SkyLightServer/SkyLightServer.c:245,1236,1275,2384` | Implements `shield_active` (HID grab during lock) and `g_session_resets` (full window sweep on logout), **but has no `sl_session_t` table keyed by `uid`/`asid`**. Cannot isolate two concurrent graphical users or switch between them without destroying windows. |
| `BSD/sbin/launchd/core.c:5336,12584-12760`, `b14xpc.c:488-534` | Already implements `gui/<uid>` domain creation and `jobmgr_b14_bootout_gui_domain(uid)` (`P7-T6`). However, spawned `gui/<uid>` jobs need mandatory `setgid`/`initgroups`/`setuid` + `audit_session_join()` credential enforcement and per-UID Mach bootstrap namespace isolation. |

### 3.3 Exact Architectural & ABI Design Spec

1. **Real Multi-User Privilege Drop & `gui/<uid>` Aqua Session:**
   - `loginwindow` enumerates all interactive users (`uid >= 501` with valid shell and non-locked password) from `opendirectoryd` / `/var/db/dslocal/nodes/Default/users/*.plist`, rendering a Harmony user avatar picker (`P8-HARM-1..3` semantic tokens, Phosphor icons, opt-in blur OFF by default, zero Apple trademarks) plus an optional "Other…" login sheet.
   - Preserve headless CI auto-login (`eden.autologin=1`, `/etc/eden-autologin`), automatically targeting the primary `UID 501` user (or explicitly configured user) rather than `root`.
   - On PAM `login` success:
     1. Create/join a unique kernel BSM audit session (`audit_session_self()` / `setaudit_addr()` with `AU_ASSIGN_ASID`) so every child inherits `asid`.
     2. Ensure `/Users/<name>` exists with `0750 <uid>:staff` and `~/Library/{Preferences,Keychains,Caches,LaunchAgents}` exist.
     3. Bootstrap `gui/<uid>` in `launchd` (`launchctl bootstrap gui/<uid> /System/Library/LaunchAgents`) where `launchd` enforces `setgid(gid)` → `initgroups(user, gid)` → `setuid(uid)` → `audit_session_join(asid)` before `execve()` for **every** Aqua agent (`Dock`, `SystemUIServer`, `cfprefsd`, `pboard`, `usernoted`, `securityd` user session).
     4. `pam_keychain.so.2` unlocks `~/Library/Keychains/login.keychain-db` in `securityd` (`P8-NET-1`).
     5. Verify `getuid() == uid && geteuid() == uid` (non-zero!) for `Dock`, `SystemUIServer`, and every launched `.app`.

2. **Instant Screen Lock & `powerd` Integration:**
   - Expose `SACLockScreenImmediate()` in `/System/Library/PrivateFrameworks/login.framework/login` (Mach/XPC message `com.apple.loginwindow.lock` to `loginwindow`) and `/System/Library/CoreServices/Menu Extras/User.menu/Contents/Resources/CGSession` (`-suspend`, `-switchToUserID <uid>`).
   - Wire `SkyLightServer` hotkey `Cmd+Ctrl+Q`, `SystemUIServer` Eden Menu → `Lock Screen`, and `P8-DSK-4` `powerd` (`kIOMessageSystemWillSleep` / lid-close / idle timer configured in `Settings -> Privacy & Security`) to `SACLockScreenImmediate()`.
   - During lock: `SkyLightServer` enforces `shield_active = 1` (drops all HID events for non-shield windows), `loginwindow` displays only the locked user's avatar + Harmony password pill + "Switch User" button, authenticates via PAM `screensaver` stack, and re-unlocks `securityd`'s login keychain if locked on sleep.

3. **Fast User Switching (FUS) in `SkyLightServer` + `loginwindow`:**
   - Introduce `sl_session_t` in `SkyLightServer` (max 8 concurrent GUI sessions, keyed by `uint32_t session_uid` + `au_asid_t asid`).
   - Every Mach connection to `SkyLightServer` extracts the caller's `audit_token_t` (`MACH_RCV_TRAILER_AUDIT`) to bind the client's windows/surfaces strictly to its `uid`/`asid` — preventing user B's processes from reading, capturing (`CGWindowListCreateImage`), or injecting `CGEventPost` into user A's active session!
   - Switching sessions (`SLSSwitchActiveSession(asid)` — root/`loginwindow`-only RPC) atomically swaps the compositor's active scene list and HID target in `< 16 ms` without tearing down the background user's `gui/<uid>` processes or `IOSurface` backing stores.

---

## 4. Deep-Dive Pillar 3: `Authorization.framework` (`authd` + `SecurityAgent` GUI Prompt) & `SMJobBless`

### 4.1 Apple macOS Mechanism
- **Architecture:** `Security.framework` exports `AuthorizationCreate`, `AuthorizationCopyRights`, `AuthorizationCopyRightsAsync`, `AuthorizationMakeExternalForm`, `AuthorizationCreateFromExternalForm`, `AuthorizationRightGet/Set/Remove`, and `AuthorizationExecuteWithPrivileges`.
- **Daemon & Policy DB:** Calls serialize over XPC/Mach to **`authd`** (`com.apple.authd`, running as `root`). `authd` evaluates rights against **`/var/db/auth.db`** (SQLite3 database replacing legacy `/etc/authorization` plist) containing rules (`class`: `user` | `rule` | `evaluate-mechanisms`, `group`: `admin`, `timeout`: `300`, `shared`: `true`, `authenticate-user`: `true`).
- **Interactive Prompt (`SecurityAgent`):** When a rule requires user authentication and `kAuthorizationFlagInteractionAllowed` is set, `authd` invokes **`SecurityAgent.app`** (`/System/Library/CoreServices/SecurityAgent.app`, running in the caller's active `asid` Aqua session) to present a native modal sheet displaying the requesting app's icon/name, localized right prompt, username, and password field. `SecurityAgent` verifies credentials via PAM (`authorization` stack) and returns a signed/opaque credential token to `authd`.
- **Externalization & Privileged Execution:** `AuthorizationMakeExternalForm` returns a 32-byte unforgeable random token (256-bit `CCRandomGenerateBytes`) registered in `authd`'s kernel-authenticated table (bound to the creator's `asid` + `uid`), allowing a privileged helper or `SMJobBless` daemon to validate it via `AuthorizationCreateFromExternalForm`. `AuthorizationExecuteWithPrivileges` invokes a small `04755 root:wheel` trampoline (`/usr/libexec/security_authtrampoline`) that validates the `system.privilege.admin` right with `authd` before `execv()`ing the requested tool.

### 4.2 Concrete EdenOS Codebase Audit (`file:line`)

| Component & Location | Current State & Concrete Defects |
| :--- | :--- |
| `Frameworks/Security/eden/SecEdenAuthorization.c:136-186` | `AuthorizationCreate` and `AuthorizationCopyRights` are **unconditional in-process stubs** (`return 0;`). They never check UID/admin group, never consult `/etc/authorization.plist`, and never prompt via PAM or GUI. |
| `Frameworks/Security/eden/SecEdenAuthorization.c:193-227` | `AuthorizationMakeExternalForm` writes `"EDENAU01"` + a process-local incrementing `uint64_t` into `g_ext[AUTH_MAX]`. **Completely broken across processes:** any helper calling `AuthorizationCreateFromExternalForm` gets `-60010`. |
| `Frameworks/Security/eden/SecEdenAuthorization.c:239-348` | `AuthorizationRightGet/Set/Remove` directly read/write `/etc/authorization.plist` in-process (requiring the caller to already be `euid == 0`). No default macOS system rights table (`system.privilege.admin`, `system.preferences`, `com.apple.ServiceManagement.blesshelper`, `system.install.software`) is seeded. |
| `Frameworks/Security/eden/SecEdenAuthorization.c:360-385` | `AuthorizationExecuteWithPrivileges` immediately fails with `-60031` (`sec_unimpl_once("AuthorizationExecuteWithPrivileges without root")`) for any non-root user. |
| `Frameworks/ServiceManagement/ServiceManagement.m:235-355` | `SMJobBless` (L312-355) ignores `AuthorizationRef` and copies the helper directly to `/Library/PrivilegedHelperTools` in-process, failing with `EACCES` for non-root users. |

### 4.3 Exact Architectural & ABI Design Spec (FREEDOM-Compliant)

1. **`authd` (`/usr/libexec/authd`, LaunchDaemon `com.apple.authd`, `MPL-2.0`):**
   - Backed by in-tree **`/usr/lib/libsqlite3.dylib`** (`Public Domain`, WAL mode) at `/var/db/auth.db` (`0600 root:wheel`), pre-seeded with standard macOS rights: `system.privilege.admin`, `system.preferences`, `system.preferences.security`, `system.preferences.network`, `system.preferences.accounts`, `system.install.software`, `com.apple.ServiceManagement.blesshelper`, `com.apple.ServiceManagement.daemons.modify`, `system.login.console`, `system.login.screensaver`, `org.edenos.fde.manage`, `org.edenos.firewall.manage`.
   - Tracks live `AuthorizationRef` handles server-side keyed by 256-bit cryptographically random `AuthorizationExternalForm.bytes[32]` (`CCRandomGenerateBytes`) + caller `audit_token_t` (`pid`, `uid`, `asid`) + per-right expiry timestamps (`timeout`, default 300s, `shared` credential cache per `asid`).
   - Evaluates rules:
     - If caller `euid == 0` → allow immediately.
     - If rule `class == "allow"` → allow immediately.
     - If cached valid credential in same `asid` satisfies `group` (`admin` / GID 80) → allow without re-prompting.
     - If `kAuthorizationFlagInteractionAllowed` is NOT set → return `errAuthorizationInteractionNotAllowed` (`-60008`).
     - Otherwise, dispatch prompt request to `SecurityAgent` in the caller's `asid` (or CLI TTY fallback via `pam_ttyconv` if no Aqua session exists).
   - **FREEDOM Rule:** `authd` NEVER checks code signatures, Team IDs, entitlements, or notarization on the requesting application or target helper binary. Identity shown in `SecurityAgent` is resolved honestly from `proc_pidpath()` + bundle `CFBundleDisplayName` / icon.

2. **`SecurityAgent.app` (`/System/Library/CoreServices/SecurityAgent.app`, `MPL-2.0`):**
   - Native AppKit + Harmony modal sheet (`P8-HARM-1..3`, `NSModalPanelWindowLevel`, Light/Dark semantic tokens, Phosphor `lock` / `shield` icon, opt-in blur OFF by default).
   - Displays: `"[AppName] is trying to [right description]. Enter an administrator's name and password to allow this."` + app icon, Username field (pre-filled with current user if in `admin` group), Secure Password field, Cancel / Authenticate buttons, and spring-shake on bad password.
   - Authenticates strictly via `libpam.2.dylib` (`pam_start("authorization", ...)`), checks `admin` group membership via `mbr_check_membership` / `getgrnam("admin")`, and returns the result to `authd`.

3. **`security_authtrampoline` & Real Non-Root `SMJobBless`:**
   - `/usr/libexec/security_authtrampoline` (`04755 root:wheel`): invoked by `AuthorizationExecuteWithPrivileges`, validates the caller's `AuthorizationExternalForm` with `authd` for `system.privilege.admin`, sets up the bidirectional `communicationsPipe`, and `execv()`s `pathToTool` as `root`.
   - `SMJobBless` (`Frameworks/ServiceManagement/ServiceManagement.m`): sends `(AuthorizationExternalForm, executableLabel, srcToolPath)` to `authd`'s `bless_helper` XPC verb. `authd` verifies the `com.apple.ServiceManagement.blesshelper` right (prompting via `SecurityAgent` if needed), verifies `srcToolPath` is a valid Mach-O executable owned by the caller or in `/Applications`, atomically installs it to `/Library/PrivilegedHelperTools/<label>` (`0755 root:wheel`), writes `/Library/LaunchDaemons/<label>.plist` (`0644 root:wheel`), and calls `launchctl bootstrap system` — **with zero `SMAuthorizedClients` code-signature rejection under FREEDOM policy**.

---

## 5. Deep-Dive Pillar 4: FREEDOM Full-Disk Encryption (At-Rest Data Volume Encryption — Zero Lock-In)

### 5.1 Apple macOS Mechanism vs. EdenOS FREEDOM Design

| Dimension | Apple FileVault 2 (APFS + T2/SEP) | EdenOS FREEDOM FDE (`IOEdenCrypt` + LUKS2) |
| :--- | :--- | :--- |
| **Root of Trust / Hardware Lock-In** | Bound to proprietary T2 / Apple Silicon Secure Enclave UID key; logic-board failure permanently bricks data if recovery key lost. | **Zero hardware lock-in.** Pure software + CPU AES instructions (`AES-NI` / `ARMv8-Crypto`), standard GPT partition (`p4` `EdenOS Data`). |
| **Key Escrow** | Pushes iCloud escrow & MDM institutional keys; Activation Lock bricks resale/reuse. | **Zero cloud escrow.** 100% owner-controlled passphrase + printable **24-character Base32 Recovery Key** (`XXXX-XXXX-XXXX-XXXX-XXXX-XXXX`, 120 bits entropy). |
| **On-Disk Format** | Proprietary undocumented APFS keybag + CoreStorage metadata. | **Standard LUKS2-compatible header** (`16 MiB` binary + JSON metadata area, `AES-256-XTS`, `Argon2id`, `4096`-byte sectors) — inspectable & unlockable from any Linux/BSD/EdenOS Live-USB! |
| **System vs. Data Split** | APFS Volume Group (Sealed SSV System + Encrypted Data). | `P8-HW-4` 4-partition GPT: `p1` EFI (unencrypted), `p2`/`p3` System A/B (unencrypted OS binaries), **`p4` `EdenOS Data` (LUKS2-encrypted)** containing `/Users`, `/Applications`, Keychains, `/private/var`, `/etc/eden-local`. |

### 5.2 Concrete EdenOS Codebase Audit (`file:line`)

| Component & Location | Current State & Concrete Defects |
| :--- | :--- |
| `Kernel/Extensions/IOStorageFamily/IOFilterScheme.cpp:1-50` | Full Apple OSS (`APSL-2.0`) `IOFilterScheme : IOStorage` class already compiled and staged on **both `arm64` and `amd64`** (`Kernel/Extensions/Makefile:10,16`). Ready to subclass for `IOEdenCrypt`. |
| `Kernel/Extensions/corecrypto/algorithms/e7_aes.c:1-60` | Clean-room FIPS-197 software AES with `sbox[256]` lookup tables (**vulnerable to cache-timing attacks**), ECB/CBC only. **Missing:** `AES-256-XTS` (IEEE 1619), hardware `AES-NI` (`amd64`), hardware `ARMv8-Crypto` (`arm64`), and constant-time software fallback. |
| `Kernel/Extensions/IOVirtIOBlock/`, `IONVMEFamily/`, `EdenAHCIPort/` | All publish standard `IOMedia` → `IOGUIDPartitionScheme` children (`disk0s4`), so an `IOFilterScheme` matching `Content Hint = EDEN-LUKS2-DATA` or GPT Type GUID `CA7D7CCB-63ED-4C53-861C-1742536059CC` (standard LUKS partition GUID) attaches automatically across VirtIO-Blk, NVMe, SATA, and USB MSC. |
| `CoreServices/DiskImageMounter/` | No encrypted `.dmg` (Apple UDIF `encrcdsa` / LUKS2 `.edencryp` image) unlock prompt or block-filter attach path. |
| `Docs/research/baremetal-boot-installer-oobe-ota-architecture.md:175-200` | Defines `p4` (`EdenOS Data`, mounted at `/System/Volumes/Data`) and `EdenBoot` UEFI 2.10 (`P8-HW-1`). Currently `p4` is plaintext HFS+ with no pre-boot key handoff. |

### 5.3 Upstream-First Evaluation & Kernel Crypto Acceleration
- **Cipher & Mode:** **AES-256-XTS** (IEEE P1619 / NIST SP 800-38E: 512-bit key = `K1` 256-bit data cipher + `K2` 256-bit tweak cipher, `4096`-byte sector units, plain64 LE sector number tweak).
- **KDF:** **Argon2id** (RFC 9106) for all LUKS2 keyslots (default `m=262144 KiB` / `256 MiB`, `t=4`, `p=4`, scaled down automatically on low-RAM VMs `<= 2 GiB` to `64 MiB`). Userspace `edencrypt` / `fdesetup` uses **OpenSSL 3.5 LTS** (`EVP_KDF` `ARGON2ID` + `EVP_aes_256_xts()`, `Apache-2.0`); `EdenBoot` UEFI links a small freestanding C99 Argon2id (`CC0-1.0` / `Apache-2.0` reference `phc-winner-argon2` core, ~800 LoC, zero deps).
- **Kernel AES-256-XTS Implementation (`IOEdenCrypt`):**
  - **`amd64`:** Runtime `CPUID` check for `AES-NI` (`ECX` bit 25) + `PCLMULQDQ` → hardware `aesenc`/`aesdec` wrapped in XNU `kernel_fpu_begin()`/`kernel_fpu_end()` (or `machine_thread_fpu` save/restore).
  - **`arm64`:** Runtime `ID_AA64ISAR0_EL1.AES` check → ARMv8 Crypto Extension (`aese`/`aesmc`/`aesd`/`aesimc`) wrapped in XNU `kernel_neon_begin()`/`kernel_neon_end()`.
  - **Constant-Time Software Fallback (QEMU TCG / no-CE CPUs):** Embed **BearSSL `aes_ct64`** (`MIT`, already in tree at `BSD/lib/libbearssl/`! Zero duplicate vendoring, 100% constant-time bitsliced AES with zero lookup tables and zero FPU/NEON dependency).

### 5.4 Exact Architectural & ABI Design Spec

1. **On-Disk LUKS2-Compatible Format (`p4` `EdenOS Data` & Removable Volumes):**
   - Standard **LUKS2** binary header at offset `0` (`4096` bytes, magic `"LUKS\xba\xbe"`, version `2`) + secondary backup header at `16 KiB` + JSON metadata area (`16 MiB` total header alignment, data payload starts at `16 MiB`).
   - Supports up to **8 independent keyslots** (e.g., Slot 0 = owner passphrase, Slot 1 = printable 24-char Base32 Recovery Key, Slot 2..7 = additional local admin users or YubiKey/keyfile). Changing a password or rotating a user keyslot **only re-encrypts the 512-bit volume master key in that keyslot** (`< 1 s`, zero re-encryption of disk data).
   - **Offline Recovery Guarantee:** Because the header is 100% standard LUKS2 (`aes-xts-plain64`, `keysize=512`, `sector_size=4096`, `argon2id`), booting any Linux or EdenOS Live-USB and running `cryptsetup open /dev/nvme0n1p4 edendata` (or `edencrypt unlock`) mounts the HFS+ Data volume immediately.

2. **Two-Path Unlock Flow (Pre-Boot UEFI + Early-Userland):**
   - **Path A (Recommended Default — Early-Userland Graphical Unlock on `p2`/`p3`):** Since `p2`/`p3` (`EdenOS System A/B`) holds only public OS binaries (no user data, no secrets), `EdenBoot` boots XNU + `System` directly in `< 1 s`, starts minimal `SkyLightServer` + `edencrypt-unlock` (Harmony fullscreen unlock prompt using full USB/HID/trackpad/HiDPI drivers!), derives the 512-bit volume key via OpenSSL 3.5 Argon2id, passes it to `IOEdenCrypt` via `IOConnectCallStructMethod(kIOEdenCryptUnlock)`, mounts `p4` at `/System/Volumes/Data`, binds firmlinks, and hands off to `loginwindow` (with single-sign-on option to auto-login the unlocking user).
   - **Path B (Optional Full-Pre-Boot `EdenBoot` UEFI Unlock):** For setups encrypting `p2`/`p3` or requiring pre-kernel unlock, `EdenBoot` (`P8-HW-1`) prompts on UEFI GOP framebuffer, derives the master key via freestanding Argon2id, places a single page-aligned `eden_fde_key_handoff_t` struct in UEFI `EfiLoaderData` memory pointed to by `boot_args->fde_handoff_phys` (or DeviceTree `/chosen/eden,fde-key-phys` on `arm64`), and `IOEdenCrypt::start()` copies the key into wired kernel memory and **immediately `explicit_bzero()`s and unmaps the handoff page** before `launchd` starts.

3. **`IOEdenCrypt` Kernel Extension (`Kernel/Extensions/IOEdenCrypt/`, `MPL-2.0`):**
   - Subclass of `IOFilterScheme` (`IOStorageFamily`). Probes any `IOMedia` whose first 6 bytes match `"LUKS\xba\xbe"` (version 2).
   - While locked: exposes a read-only `IOEdenCryptUserClient` (root-only `kauth_cred_issuser()`) and does **not** publish a child `IOMedia` (preventing accidental raw mount/fsck).
   - On `kIOEdenCryptUnlock(key[64], data_offset)`: validates header digest, initializes `AES-256-XTS` key schedule, and publishes a child `IOMedia` (`Whole=false`, `ContentHint="Apple_HFS"`, `Size = providerSize - data_offset`, `PreferredBlockSize = 4096`).
   - Intercepts `read()`/`write()` on 4 KiB sectors: encrypts bounce buffers before forwarding to `provider->write()` (never mutating caller's dirty UBC pages in place!) and decrypts in-place on `read()` completion.
   - On `kIOEdenCryptLock` / `systemWillPowerOff`: flushes provider cache, terminates child `IOMedia`, and `explicit_bzero()`s all key schedules.

4. **CLIs, Encrypted `.dmg` & Settings Integration:**
   - `/usr/sbin/edencrypt` (`format`, `unlock`, `lock`, `status`, `add-key`, `revoke-key`, `recovery-key`, `benchmark`) + macOS-compatible `/usr/bin/fdesetup` wrapper (`status`, `enable`, `disable`, `changerecovery`, `list`).
   - `DiskImageMounter`: detects LUKS2 or Apple UDIF `encrcdsa` (`PBKDF2-HMAC-SHA1` + `AES-128/256-CBC` per Apple open spec) `.dmg` images, prompts via Harmony password sheet (with optional "Remember in Keychain" via `P8-NET-1` `securityd`), and attaches via `IOEdenCrypt` / `dmg` block device.
   - `System Settings -> Privacy & Security -> Disk Encryption`: one-click toggle (performs online in-place conversion or guided format + prints/saves 24-char Base32 Recovery Key).

---

## 6. Deep-Dive Pillar 5: Packet Filter Firewall (`pf` in XNU + `pfctl` + Per-App `ApplicationFirewall`)

### 6.1 Apple macOS Mechanism
- **Packet Filter (`pf`):** XNU includes a ported OpenBSD `pf` engine exposing `/dev/pf` (`PFDEV_PF`) and `/dev/pfm` (`PFDEV_PFM`) via `pf_ioctl.c`, plus `pflog0` BPF capture interface (`DLT_PFLOG`, `if_pflog.c`). Configured via `/sbin/pfctl` reading `/etc/pf.conf` and modular anchors in `/etc/pf.anchors/*` (e.g., `com.apple`).
- **Application Firewall (`ALF`):** macOS's `socketfilterfw` (`/usr/libexec/ApplicationFirewall/socketfilterfw`) registers a kernel Socket Filter (`sflt_register` on `PF_INET`/`PF_INET6`) that intercepts `sf_listen` / `sf_bind` / `sf_connect_in`, queries a userland policy daemon (`socketfilterfw`) over a kernel control socket (`PF_SYSTEM` / `SYSPROTO_CONTROL`), and permits/blocks incoming connections per application. (Apple's implementation ties rules to Code Signing Designated Requirements — **EdenOS MUST NOT do this; EdenOS matches by canonical binary path / bundle path under FREEDOM policy**.)

### 6.2 Concrete EdenOS Codebase Audit (`file:line`)

| Component & Location | Current State & Concrete Defects |
| :--- | :--- |
| `Kernel/xnu/bsd/net/pf.c`, `pf_ioctl.c:523-531`, `pf_norm.c`, `pf_ruleset.c`, `pf_table.c`, `pf_if.c`, `pf_osfp.c`, `pf_pbuf.c` | Complete XNU 6153.141.1 `pf` implementation is in tree; `pf_ioctl.c:523-531` registers `/dev/pf` and `/dev/pfm` via `cdevsw_add` + `devfs_make_node`. |
| `Kernel/xnu/config/MASTER.x86_64:37` vs `MASTER.arm64.qemu_virt:45` & `MASTER.arm64:39-40` | **CRITICAL DUAL-ARCH ASYMMETRY:** `MASTER.x86_64:37` enables `# PF = [ pf pflog ]` in `RELEASE`, whereas `MASTER.arm64.qemu_virt:45` and `MASTER.arm64.bcm2837:42` only enable `# PF = [ pf ]` — **`if_pflog.c` / `pflog0` is NOT compiled on `arm64`!** |
| `Kernel/xnu/bsd/net/if_pflog.c:127-203`, `bsd/kern/bsd_init.c:920` | `pfloginit()` is already called unconditionally in `bsd_init.c:920` (guarded by `#if NPFLOG`), attaching `pflog` cloner + `bpfattach(..., DLT_PFLOG, PFLOG_HDRLEN)`. Enabling `pflog` in `MASTER.arm64.qemu_virt` immediately unlocks `pflog0` on `arm64`. |
| `Kernel/xnu/bsd/kern/kpi_socketfilter.c:97-1500` | Full XNU Socket Filter KPI (`sflt_register`, `sflt_register_internal`, `sf_attach`, `sf_listen`, `sf_connect_in`, `sf_data_in`) is compiled and exported in `BSDKernel.exports`. |
| `BSD/sbin/` & `BSD/usr.sbin/` | **Zero `pfctl`, zero `pflogd`, zero `/etc/pf.conf`, zero `socketfilterfw`.** |

### 6.3 Upstream-First Evaluation & License Compliance
- **`pfctl`:** Port **Apple OSS `pfctl`** (from Apple `network_cmds` / OpenBSD `sbin/pfctl`, **`BSD-2-Clause` / `ISC`**, zero GPL). Using Apple's `network_cmds` `pfctl` is **critical** because XNU's `pfvar.h` ioctl structs (`DIOCADDRULE`, `DIOCCHANGERULE`, `pfioc_rule`, `pf_rule`) diverged from modern OpenBSD/FreeBSD `pf` (Apple added `DIOCINSERTRULE`, `pf_tagname`, and 64-bit `user_addr_t` ioctl shims). Compiling Apple's `pfctl` directly against in-tree `Kernel/xnu/bsd/net/pfvar.h` guarantees 100% ioctl struct ABI parity on both `arm64` and `amd64`!
- **`pflogd`:** Port **OpenBSD `pflogd`** (`ISC` license) linking in-tree/staged `libpcap` (`BSD-3-Clause`) to capture `pflog0` packets into `/var/log/pflog` (readable by `tcpdump -r /var/log/pflog`).
- **Application Firewall (`IOEdenAppFirewall` + `socketfilterfw`):** Clean-room **`MPL-2.0`** kext (`~450 LoC` using XNU `sflt_register` + `ctl_register`) + userland `socketfilterfw` daemon/CLI (`~700 LoC`, storing policy in `/Library/Preferences/com.apple.alf.plist`).

### 6.4 Exact Architectural & ABI Design Spec

1. **Kernel Parity (`arm64` + `amd64`):**
   - Update `Kernel/xnu/config/MASTER.arm64.qemu_virt:45`, `MASTER.arm64.bcm2837:42`, and `MASTER.arm64:39` to `# PF = [ pf pflog ]` (matching `MASTER.x86_64:37`).
   - Audit `Kernel/xnu/bsd/net/pf.c` and `pf_ioctl.c` for `arm64` alignment / `copyin`/`copyout` 64-bit ioctl struct safety (`DIOCSTART`, `DIOCSTOP`, `DIOCXBEGIN`, `DIOCADDRULE`, `DIOCXCOMMIT`, `DIOCGETSTATUS`).
   - Stage `/sbin/pfctl` + `/usr/sbin/pflogd` + `/etc/pf.conf` + `/etc/pf.anchors/com.edenos` + LaunchDaemon `/System/Library/LaunchDaemons/com.edenos.pf.plist` (default: enabled with stateful outbound pass + loopback pass + anchor load, keeping SSH/mDNS/local dev ports configurable).

2. **FREEDOM Application Firewall (`IOEdenAppFirewall.kext` + `socketfilterfw`):**
   - **Modes:**
     1. `Off` (default on fresh install for zero-friction dev/CI, one-click toggle ON in `Settings -> Network -> Firewall`).
     2. `Enabled (Per-App Policy)`: allows established/outbound traffic, permits system services (`mDNSResponder`, `configd`, `sshd` if Remote Login enabled), and checks per-app allow/deny table keyed by **canonical `realpath()` executable path** (or `.app` bundle path) resolved in-kernel via `proc_pidpath()`.
     3. `Block All Incoming`: drops all unsolicited inbound `TCP`/`UDP` except loopback (`lo0`) and essential DHCP/ICMPv6 ND.
     4. `Stealth Mode`: activates a `pf` anchor rule (`com.edenos/stealth`) silently dropping unsolicited ICMP echo (`ping`) and closed-port `TCP RST`/`ICMP Unreachable` probes.
   - **Zero Code-Signature Lock-In:** Unmodified unsigned binaries, Homebrew tools, local `swift build` / `cargo run` servers, and ad-hoc signed apps are all first-class citizens in the allow/deny table — never silently rejected for lacking an Apple Developer ID signature.
   - **CLI Parity:** `/usr/libexec/ApplicationFirewall/socketfilterfw` supports `--getglobalstate`, `--setglobalstate on|off`, `--getstealthmode`, `--setstealthmode on|off`, `--getblockall`, `--setblockall on|off`, `--add <path>`, `--remove <path>`, `--blockapp <path>`, `--unblockapp <path>`, `--listapps`.

---

## 7. Deep-Dive Pillar 6: System Audit (`OpenBSM`), OpenSSH, Privilege Hygiene & Harmony Settings Integration

### 7.1 Concrete EdenOS Codebase Audit (`file:line`)

| Component & Location | Current State & Concrete Defects |
| :--- | :--- |
| `Libraries/openbsm/libbsm/Makefile:1-41`, `Libraries/Makefile:15` | `libbsm.0.dylib` (`BSD-2/3-Clause`) is already built and staged! XNU `Kernel/xnu/config/MASTER:555` defines `CONFIG_AUDIT` and `bsd/security/audit/*.c` is complete. **Gaps:** `openbsm/bin/{auditd,praudit,auditreduce,audit}` are not built/staged; `/etc/security/audit_control` is absent; `loginwindow`/`sudo`/`sshd` do not emit BSM login/auth records. |
| `tools/build-openssh.sh:18,219-228` | Builds upstream **OpenSSH Portable 9.9p2** (`BSD`/`ISC`) dual-arch, **but** statically links EOL **OpenSSL 3.0.18** (`OPENSSL_VER=3.0.18`) and omits `--with-pam` and `--with-audit=bsm`. Stale FreeBSD Makefiles in `BSD/usr.sbin/sshd/Makefile` and `BSD/usr.bin/ssh/Makefile` reference nonexistent `${SRCTOP}/secure/ssh.mk`. |
| `Kernel/xnu/bsd/kern/kern_core.c:125`, `kern_exec.c:3294-3335`, `kern_cs.c:108-176`, `subr_log.c:1311` | `sugid_coredump = 0` (safe!), ASLR enabled by default (`_POSIX_SPAWN_DISABLE_ASLR` opt-out), `cs_process_enforcement_enable = 0` (FREEDOM-compliant, preserves `MAP_JIT` and unsigned binaries). `log_dmesg` (`subr_log.c:1311`) lacks a `kern.dmesg_restrict` toggle. |
| `CoreServices/SystemSettings/SSAppController.m:230-295`, `SSBackend.m:1433-1680` | Currently has 7 panes (`About`, `Appearance`, `Displays`, `Sound`, `Network`, `Keyboard & Mouse`, `Users & Login`). Missing: **Privacy & Security** (FDE, Screen Lock timer, Audit), **Firewall** (`pf` + `socketfilterfw`), **Sharing / Remote Login** (`sshd`), and multi-user **Users & Groups** CRUD + `AuthorizationCopyRights` lock button. |

### 7.2 Exact Architectural & ABI Design Spec

1. **OpenSSH 9.9p2+ Unified on `P8-NET-1` OpenSSL 3.5 LTS + `P8-SEC-1` OpenPAM + `OpenBSM`:**
   - Update `tools/build-openssh.sh` to drop the duplicate OpenSSL 3.0.18 download/static build and instead link dynamically against `P8-NET-1`'s sysroot `/usr/lib/libcrypto.3.dylib` (`OpenSSL 3.5 LTS`, `Apache-2.0`), `/usr/lib/libpam.2.dylib` (`--with-pam`), and `/usr/lib/libbsm.0.dylib` (`--with-audit=bsm`).
   - Stage `/usr/sbin/sshd`, `/usr/bin/{ssh,scp,sftp,ssh-keygen,ssh-agent,ssh-add}`, `/etc/ssh/sshd_config` (`UsePAM yes`, `PermitRootLogin prohibit-password`, `PasswordAuthentication yes`, `KbdInteractiveAuthentication yes`, `Subsystem sftp /usr/libexec/sftp-server`), and `/System/Library/LaunchDaemons/ssh.plist` (`Disabled: true` by default; toggled via `Settings -> Sharing -> Remote Login` or `launchctl load -w`).
   - Remove stale broken FreeBSD Makefiles in `BSD/usr.bin/ssh*` and `BSD/usr.sbin/sshd` (or convert them into thin wrappers invoking `tools/build-openssh.sh`).

2. **OpenBSM Audit Trail (`auditd` + `praudit`):**
   - Build `Libraries/openbsm/bin/{auditd,praudit,auditreduce,audit}` + `Libraries/openbsm/libauditd` and stage `/etc/security/{audit_control,audit_class,audit_event,audit_user}` + `/System/Library/LaunchDaemons/com.apple.auditd.plist`.
   - Emit structured BSM records for `loginwindow` login/unlock/logout, `sudo` privilege escalation, `authd` right grants, `sshd` logins, and `edencrypt` volume unlocks (never logging passwords!).

3. **Kernel Hardening Defaults Preserving FREEDOM (`P8-DEV-3` & `P8-APP-1`):**
   - Keep `kern.sugid_coredump = 0` (`kern_core.c:125`) — setuid/setgid binaries never dump memory containing `/etc/master.passwd` or key material.
   - Keep ASLR enabled by default (`kern_exec.c:3294`), honoring `_POSIX_SPAWN_DISABLE_ASLR` for `lldb` debugging.
   - Enforce **non-JIT `W^X`** (`VM_PROT_WRITE | VM_PROT_EXECUTE` rejected on regular `mmap`/`mprotect` unless `MAP_JIT` is set) while keeping **`MAP_JIT` unconditionally permitted** without entitlements (`P8-APP-1`) and keeping `cs_process_enforcement_enable = 0` (zero AMFI kills).
   - Keep `task_for_pid()` same-UID non-root debugging and benign `PT_DENY_ATTACH` (`P8-DEV-3`) intact.
   - Add `sysctl` `security.eden.dmesg_restrict` (default `0` for developer ergonomics; `1` restricts `log_dmesg` to `root`/`admin`).

4. **Harmony `System Settings.app` Security Panes (Strictly Separated UI Polish Pass):**
   - **Users & Groups:** List all `UID >= 501` users from `opendirectoryd`, Add/Delete User sheet, Admin toggle (`admin` group), Avatar picker, Password change (via PAM + `securityd` keychain re-wrap), Automatic Login toggle, gated by a real `AuthorizationCopyRights("system.preferences.accounts")` lock button.
   - **Privacy & Security:** Disk Encryption (`edencrypt` status, Enable/Disable, View/Rotate 24-char Recovery Key), Lock Screen (idle timeout, require password after sleep/lid-close wired to `powerd`), Audit Log status (`auditd`).
   - **Network → Firewall:** Master Firewall toggle (`pf` + `socketfilterfw`), Stealth Mode, Block All Incoming, and Per-App Allow/Deny table (`NSOpenPanel` to add any app by path).
   - **General → Sharing (Remote Login):** Toggle `sshd` LaunchDaemon, display `ssh <user>@<ip>` command, manage `~/.ssh/authorized_keys`.

---

## 8. Critical Pitfalls & Anti-Patterns (Must Avoid)

1. **GPL Contamination Trap (`sudo` / `cryptsetup` / `iptables` / `PAM`):** Never vendor Linux-PAM (dual BSD/GPL), `cryptsetup` (`GPL-2.0+`), or GNU crypto. Use **OpenPAM (`BSD-3-Clause`)**, in-tree **Sudo 1.9.15p5 (`ISC`)**, **OpenSSL 3.5 (`Apache-2.0`)**, in-tree **BearSSL `aes_ct64` (`MIT`)**, Apple OSS **`pfctl` (`BSD-2-Clause`/`ISC`)**, and clean-room **`MPL-2.0`** `IOEdenCrypt`/`edencrypt`/`authd`.
2. **Breaking FREEDOM / `MAP_JIT` / `lldb`:** Never enable `cs_process_enforcement_enable = 1`, never require code signatures in `authd`, `SMJobBless`, or `socketfilterfw`, and never restrict `MAP_JIT` or same-UID `task_for_pid()`.
3. **Encrypting `p4` Without Locking Out Recovery:** Always require the user to acknowledge/save their 24-char Base32 Recovery Key before finalizing `edencrypt format`, keep `p1`/`p2`/`p3` unencrypted so `EdenBoot` + `System` always boot into recovery/unlock UI, and keep LUKS2 headers 100% standard so any Live-USB can recover data offline.
4. **`arm64` vs `amd64` `pf` Kernel Panic & Ioctl Mismatch Traps:** Never use FreeBSD/OpenBSD `pfctl` headers against XNU `pf_ioctl.c` — struct offsets differ and cause `EINVAL` or kernel panics on `copyin()`. Always compile Apple `network_cmds` `pfctl` against in-tree `Kernel/xnu/bsd/net/pfvar.h`, and enable `pflog` in `MASTER.arm64.qemu_virt` before testing `pflog0` on `arm64`.
5. **In-Place Buffer Mutation in `IOEdenCrypt`:** Encrypting an `IOMemoryDescriptor` in-place during `write()` corrupts live UBC filesystem cache pages! Always encrypt into a pooled bounce `IOBufferMemoryDescriptor` before forwarding to `provider->write()`.
6. **Plaintext Password Leaks:** Never pass passwords on command-line `argv[]` (visible in `ps`), never log `PAM_AUTHTOK` to `syslog`/`os_log`/stderr, enforce `0600 root:wheel` on `/var/db/dslocal/nodes/Default/users/*.plist`, `/etc/master.passwd`, and `/var/db/auth.db`, and `explicit_bzero()` all password/key buffers immediately after use.
7. **Running Desktop Agents as Root:** Once `P8-SEC-2` lands, `loginwindow` MUST drop to `UID >= 501` for user sessions while preserving `eden.autologin=1` CI compatibility (auto-logging into the `UID 501` `eden` user, or explicit `root` only when a legacy headless gate explicitly sets `eden.autologin_user=root`).

---

## 9. Proposed Phased Work-Package Breakdown (`P8-SEC-1` .. `P8-SEC-6`)

### 9.1 Disjointness Verification Against Existing `P8-*` Tracks

| Existing Track | Owned Paths | Overlap with `P8-SEC-1..6` |
| :--- | :--- | :--- |
| `P8-NET-1..4` | `Frameworks/Security/eden/{SecEdenTLS,SecEdenTrust,SecEdenKeychain,SecEdenKeys,SecEdenRSA,SecEdenEC}.c`, `Services/securityd/**` | **ZERO** (`P8-SEC-3` owns only `SecEdenAuthorization.c`, `Services/authd/**`, `CoreServices/SecurityAgent/**`, `Frameworks/ServiceManagement/**`; `P8-SEC-1` consumes `P8-NET-1` OpenSSL 3.5 & `securityd` IPC) |
| `P8-HW-1..5` | `tools/bootloader/**`, `CoreServices/{InstallEdenOS,SetupAssistant}/**`, `Services/softwareupdated/**` | **ZERO** (`P8-SEC-4` owns `Kernel/Extensions/IOEdenCrypt/**`, `BSD/usr.sbin/edencrypt/**`, `BSD/usr.bin/fdesetup/**`; optional pre-boot UEFI handoff is a clean 1-struct ABI hook after `P8-HW-1` lands) |
| `P8-HARM-1..4` | `Libraries/PlutoSVG/**`, `PrivateFrameworks/CoreUI/**`, `Frameworks/AppKit/**`, `CoreServices/SystemSettings/{SSTheme.*,SSAppearance*}` | **ZERO** (`P8-SEC-6` adds new `SSSecurityPane.*`, `SSFirewallPane.*`, `SSSharingPane.*` after `P8-HARM-4` lands, strictly separated from backend plumbing) |
| `P8-DEV-1..4` | `Developer/**`, `Kernel/xnu/bsd/{vm/vm_unix.c,kern/mach_process.c}`, `BSD/usr.bin/sandbox-exec/**` | **ZERO** (`P8-SEC-5` touches only `Kernel/xnu/config/MASTER.arm64*` `pflog` + `bsd/net/pf*`; `P8-SEC-6` touches only `subr_log.c` `dmesg_restrict`) |
| `P8-APP-1..6` | `Libraries/Libsystem/{libsystem_sandbox,libxpc}/**`, `Frameworks/Security/eden/SecEdenCode.c` | **ZERO** |

### 9.2 Dependency Graph & Parallelization

```
P8-NET-1 (OpenSSL 3.5 LTS + securityd)     P8-HW-1 / P8-HW-4 (EdenBoot + GPT p4)
    │                                          │
    ├──▶ P8-SEC-1 (OpenPAM + opendirectoryd    ├──▶ P8-SEC-4 (IOEdenCrypt LUKS2 FDE
    │        + sudo + dscl + sysadminctl)      │        + AES-NI/ARMv8-CE + edencrypt)
    │        │                                 │        [PARALLEL with P8-SEC-1 & P8-SEC-5]
    │        ├──▶ P8-SEC-2 (Multi-user loginwindow + SkyLight sessions + Lock/FUS + launchd UID)
    │        ├──▶ P8-SEC-3 (authd + SecurityAgent + Authorization.framework + SMJobBless)
    │        │        [P8-SEC-2 & P8-SEC-3 run IN PARALLEL after P8-SEC-1]
    │        └──▶ P8-SEC-6 (OpenSSH 9.9p2/OpenSSL 3.5/PAM + OpenBSM auditd + Settings Security UI)
    │                 [Starts after P8-SEC-1..5 & P8-HARM-4]
    │
    └──▶ P8-SEC-5 (XNU arm64 pflog + Apple pfctl + pflogd + IOEdenAppFirewall + socketfilterfw)
             [100% INDEPENDENT — runs IN PARALLEL with P8-SEC-1 & P8-SEC-4 on Wave 1!]
```

- **Wave 1 (3-way Parallel):** `P8-SEC-1`, `P8-SEC-4`, and `P8-SEC-5` have zero mutual file or build dependencies.
- **Wave 2 (2-way Parallel):** `P8-SEC-2` and `P8-SEC-3` execute concurrently once `P8-SEC-1` stages `libpam.2.dylib` and `opendirectoryd`.
- **Wave 3 (Integration & Harmony UI):** `P8-SEC-6` wires OpenSSH + OpenBSM + Settings panes (with mandatory `>= 2`-pass `2x` Retina Light + Dark QMP PNG visual critique).

### 9.3 Detailed Work Packages & Dual-Arch Verification Gates (`FAILS=0`)

| WP | Owned Paths (Strictly Disjoint) | Core Deliverables | Dual-Arch Verification Gate (`arm64` + `amd64`, `FAILS=0`) |
| :--- | :--- | :--- | :--- |
| **`P8-SEC-1`** | `Libraries/OpenPAM/**`, `Services/opendirectoryd/**`, `Frameworks/OpenDirectory/**`, `Libraries/Libsystem/libsystem_info/{lookup.subproj/ds_module.c,membership.subproj/membership.c}`, `BSD/usr.bin/{sudo,passwd,login,su,dscl}/**`, `BSD/usr.sbin/sysadminctl/**`, `etc/pam.d/**`, `tools/tests/HB-P8-SEC-1-pam-od-sudo-gate.sh` | Stage `/usr/lib/libpam.2.dylib` + 9 PAM modules (`pam_opendirectory`, `pam_keychain`, `pam_unix`, `pam_rootok`, etc.); `opendirectoryd` over `/var/db/dslocal` plists (`Argon2id` via OpenSSL 3.5 + `PBKDF2-SHA512`) with atomic `/etc/{passwd,master.passwd,group}` sync; build vendored ISC Sudo 1.9.15p5 (`--with-pam`); stage `dscl`, `sysadminctl`, `passwd`, `login`, `su`. | `HB-P8-SEC-1-pam-od-sudo-gate.sh --arch both`: Create two users (`alice` admin UID 501, `bob` standard UID 502) via `sysadminctl`; verify `getpwnam`, `mbr_check_membership`, `dscl . -read /Users/alice`, PAM `Argon2id` + `PBKDF2` auth (pass + reject wrong pw), `sudo -u root id` (`alice` PASS, `bob` DENIED), `passwd` rotation, and `pam_keychain` auto-unlock of `securityd` login keychain. |
| **`P8-SEC-2`** | `CoreServices/loginwindow/**`, `PrivateFrameworks/login/**`, `CoreServices/SkyLightServer/{SkyLightServer.c,CARenderProto.h}` (session table only), `BSD/sbin/launchd/core.c` (`gui/<uid>` `setuid`/`asid` enforcement), `BSD/usr.bin/CGSession/**`, `tools/tests/HB-P8-SEC-2-multiuser-session-lock-gate.sh` | Multi-user Harmony `loginwindow` avatar picker; real `setuid`/`setgid`/`initgroups` + `asid` in `gui/<uid>` Aqua sessions (zero root user apps); `SACLockScreenImmediate` + `CGSession -suspend/-switchToUserID` + `Cmd+Ctrl+Q` + `powerd` lock hook; `SkyLightServer` per-`asid`/`uid` window isolation & Fast User Switching; `>= 2`-pass `2x` Light/Dark QMP PNG visual critique of `loginwindow` picker & lock screen. | `HB-P8-SEC-2-multiuser-session-lock-gate.sh --arch both`: Boot with `alice` (501) + `bob` (502); login as `alice`, verify `Dock`/`SystemUIServer` run as `UID 501` (never 0) and login keychain unlocked; trigger `SACLockScreenImmediate()`, verify HID shield blocks background input, unlock via PAM; Fast User Switch to `bob` (502), verify `alice`'s apps stay alive & isolated from `bob`; clean logout of both (`0` orphan processes). |
| **`P8-SEC-3`** | `Services/authd/**`, `CoreServices/SecurityAgent/**`, `BSD/libexec/security_authtrampoline/**`, `Frameworks/Security/eden/SecEdenAuthorization.c`, `Frameworks/ServiceManagement/ServiceManagement.m`, `tools/tests/HB-P8-SEC-3-authd-smjobbless-gate.sh` | `authd` LaunchDaemon over SQLite3 `/var/db/auth.db`; Harmony `SecurityAgent.app` modal prompt (PAM `authorization` stack, zero code-sign requirement); cross-process 256-bit `AuthorizationExternalForm`; setuid `security_authtrampoline` for `AuthorizationExecuteWithPrivileges`; real non-root `SMJobBless` via `authd`; `>= 2`-pass `2x` Light/Dark QMP PNG critique of `SecurityAgent` sheet. | `HB-P8-SEC-3-authd-smjobbless-gate.sh --arch both`: As non-root `alice` (501), call `AuthorizationCopyRights("system.privilege.admin", InteractionAllowed)` → `SecurityAgent` sheet renders & authenticates → verify `AuthorizationMakeExternalForm`/`CreateFromExternalForm` across two processes → verify `AuthorizationExecuteWithPrivileges` runs `/usr/bin/id` as `euid=0` → verify unsigned `SMJobBless` installs & launches helper in `/Library/PrivilegedHelperTools` as `root`. |
| **`P8-SEC-4`** | `Kernel/Extensions/IOEdenCrypt/**`, `Kernel/Extensions/Makefile` (add `IOEdenCrypt`), `BSD/usr.sbin/edencrypt/**`, `BSD/usr.bin/fdesetup/**`, `CoreServices/DiskImageMounter/` (encrypted `.dmg` hook), `tools/tests/HB-P8-SEC-4-fde-luks2-gate.sh` | `IOEdenCrypt.kext` (`IOFilterScheme`, LUKS2 header, `AES-256-XTS` with `AES-NI` on `amd64`, `ARMv8-Crypto` on `arm64`, BearSSL `aes_ct64` constant-time fallback, bounce-buffered writes); `edencrypt` + `fdesetup` CLIs (`Argon2id` via OpenSSL 3.5, 24-char Base32 Recovery Key); early-userland `edencrypt-unlock` & encrypted `.dmg` support in `DiskImageMounter`. | `HB-P8-SEC-4-fde-luks2-gate.sh --arch both`: Format a 64 MiB secondary virtio-blk disk with `edencrypt format` (LUKS2 + Argon2id + Recovery Key); verify raw disk contains zero plaintext (`strings` check); unlock with passphrase, format HFS+, write 16 MiB SHA-256 test payload, unmount & lock; verify locked device rejects mount; re-unlock using ONLY the 24-char Base32 Recovery Key and verify byte-exact SHA-256 roundtrip + throughput benchmark. |
| **`P8-SEC-5`** | `Kernel/xnu/config/MASTER.arm64{,.qemu_virt,.bcm2837}` (add `pflog`), `Kernel/Extensions/IOEdenAppFirewall/**`, `BSD/sbin/pfctl/**`, `BSD/usr.sbin/pflogd/**`, `BSD/libexec/ApplicationFirewall/**`, `etc/pf.conf`, `etc/pf.anchors/com.edenos`, `tools/tests/HB-P8-SEC-5-pf-firewall-gate.sh` | Enable `pflog` in `arm64` XNU configs; port Apple `network_cmds` `pfctl` (`BSD-2-Clause`/`ISC`) + OpenBSD `pflogd` (`ISC`) + `/etc/pf.conf`; implement `IOEdenAppFirewall.kext` (`sflt_register`, path-based under FREEDOM) + `socketfilterfw` CLI (Stealth Mode, Block All Incoming, per-app allow/deny). | `HB-P8-SEC-5-pf-firewall-gate.sh --arch both`: Verify `/dev/pf` and `pflog0` exist on both arches; load `block drop in log proto tcp to any port 18080` via `pfctl -f`, confirm TCP connect fails and `pflog0` captures the dropped packet; switch to `pass`, confirm connect succeeds; enable `socketfilterfw`, block an unsigned test server by path (confirm inbound connection refused), then unblock and confirm connection succeeds. |
| **`P8-SEC-6`** | `tools/build-openssh.sh`, `etc/ssh/sshd_config`, `Libraries/openbsm/{bin,libauditd}/Makefile`, `etc/security/audit_*`, `Kernel/xnu/bsd/kern/subr_log.c` (`dmesg_restrict`), `CoreServices/SystemSettings/{SSSecurityPane.*,SSFirewallPane.*,SSSharingPane.*,SSUsersPane*}`, `tools/tests/HB-P8-SEC-6-ssh-audit-settings-gate.sh` | Retarget OpenSSH 9.9p2 to shared `OpenSSL 3.5` + `OpenPAM` + `libbsm` (remove OpenSSL 3.0.18); stage `auditd`/`praudit`; add `security.eden.dmesg_restrict` + verify `sugid_coredump=0`/ASLR/non-JIT `W^X` while preserving `MAP_JIT` & `lldb`; add Harmony Settings panes (`Users & Groups` CRUD, `Privacy & Security`, `Firewall`, `Sharing/Remote Login`) with `>= 2`-pass `2x` Light/Dark QMP PNG visual critique. | `HB-P8-SEC-6-ssh-audit-settings-gate.sh --arch both`: Verify `otool -L /usr/sbin/sshd` links `/usr/lib/libcrypto.3.dylib`, `libpam.2.dylib`, `libbsm.0.dylib` (zero OpenSSL 3.0); SSH loopback auth (both Ed25519 key and PAM password) + 4 MiB `scp` SHA-256 check; verify `praudit` shows login/sudo BSM records with zero plaintext passwords; verify `sugid_coredump==0` + `MAP_JIT` still works; verify Settings panes toggle `sshd`, `socketfilterfw`, and `edencrypt` status cleanly in Light + Dark `2x` QMP PNGs. |
