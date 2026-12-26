# Disk Utility — Step 4 Permissions and Privilege Design

> **Status:** Design document only (no Step 4 code implemented). Step 4 awaits explicit review and approval.
> **Scope:** Security, privilege separation, caller authorization, `diskarbitrationd` access control, and privileged boot-disk / TOCTOU protection for destructive disk operations (First Aid, Erase, Partition, Restore, and disk image creation).

---

## 1. Current Runtime Privilege State (Measured in EdenOS `arm64` VM)

The following privilege and ownership state was measured directly inside a live `arm64` EdenOS desktop VM with an extra 64 MiB scratch disk attached on AHCI (`ahci0.1` -> `disk2`):

### 1.1 Process UID / GID Ownership

Measured via `ps -ax -o pid,uid,gid,user,comm` and `id`:

| Process / Component | Measured UID:GID | Notes |
|---|---|---|
| `launchd` (PID 1) | `0:0` (`root:wheel`) | System PID 1 |
| `loginwindow` | `0:0` (`root:wheel`) | Desktop session manager (booted with `--autologin`) |
| `diskarbitrationd` | `0:0` (`root:wheel`) | System disk arbitration daemon |
| `SkyLightServer` | `0:0` (`root:wheel`) | Window server / compositor |
| `Dock` | `0:0` (`root:wheel`) | **Gap:** inherits `uid=0` from `loginwindow` under `--autologin`; GUI applications launched by `Dock` therefore currently inherit `uid=0` (`root`) |
| `SystemUIServer` | `0:0` (`root:wheel`) | Inherits `uid=0` from `loginwindow` |
| `Alacritty` (launched by `loginwindow`) | `0:0` (`root:wheel`) | Spawns the user shell as `uid=501` |
| User `launchd` & interactive `-zsh` | `501:20` (`staff`) | `id` reports `uid=501 gid=20(staff) groups=20(staff),4294967295` |
| `Disk Utility` (launched from user shell) | `501:20` (`staff`) | Runs unprivileged when started from the console user session |
| `diskutil` (launched from user shell) | `501:20` (`staff`) | Runs unprivileged; delegates mount/unmount/eject to `diskarbitrationd` |

Additional account-database observations in the guest:
- `/etc/passwd` currently contains only `root` (`uid=0`); `uid=501` has no `/etc/passwd` entry.
- `/etc/group` defines `wheel:*:0:root`, `operator:*:5:root`, and `staff:*:20:`.

**Required desktop session prerequisite before Step 4:**
`loginwindow` must drop credentials (`setgid(20)` / `initgroups` / `setuid(501)`) when launching user-session processes (`Dock`, `SystemUIServer`, and user GUI apps), and `/etc/passwd` + `/etc/group` (or directory services) must define the console user (`uid=501`, primary group `staff`, supplementary admin group `wheel` or `admin` if designated as system owner). Otherwise, launching Disk Utility from the Dock runs the entire GUI process as `root`, bypassing all privilege separation.

### 1.2 Raw and Block Device Permissions (`/dev/disk*`, `/dev/rdisk*`)

Measured via `ls -l /dev/disk* /dev/rdisk*` and a direct read probe:

- Every `/dev/disk*` and `/dev/rdisk*` node is owned by `root:operator` with mode `0640` (`crw-r-----` / `brw-r-----`).
- Reading `/dev/rdisk2` (`head -c 512 /dev/rdisk2`) as `uid=501` (`gid=20`) fails with `Permission denied` (`EACCES`).
- Only `uid=0` (`root`) has write access to `/dev/disk*` and `/dev/rdisk*`; members of `operator` (`gid=5`) have read-only access; regular console users (`uid=501`, `staff`) have neither read nor write access to raw disk devices.

### 1.3 `diskarbitrationd` IPC Socket (`/var/run/diskarbitrationd.sock`)

Measured via `ls -l /var/run/diskarbitrationd.sock` and audited in `CoreServices/diskarbitrationd/main.c`:

- `/var/run/diskarbitrationd.sock` is owned by `root:wheel` with mode `0666` (`srw-rw-rw-`).
- `diskarbitrationd` runs as `uid=0` and executes `mount`, `unmount`, and `eject` directly with root privileges.
- `diskarbitrationd` currently performs **no peer credential checks** (`LOCAL_PEERCRED` / `LOCAL_PEERPID` is never queried on `accept()`). Any local process — regardless of UID, session, or sandbox — can connect to the socket and trigger root-privileged mount, unmount, and eject operations on any disk not blocked by the boot-disk guard.

---

## 2. Authorization and Confirmation Flow for Destructive Actions (EdenOS vs. macOS)

### 2.1 How macOS Handles Destructive Disk Operations

On macOS:
1. **Unprivileged UI:** `Disk Utility.app` runs as the logged-in console user (`uid=501`) and never opens `/dev/rdisk*` directly.
2. **Privileged Daemon Boundary:** All mutating disk operations are mediated by privileged root daemons (`diskmanagementd` via `StorageKit.framework` / `DiskManagement.framework`, plus `diskarbitrationd` for mount/unmount/eject/arbitration).
3. **Explicit User Confirmation:** Before invoking the privileged daemon, Disk Utility presents an in-window modal sheet that explicitly names the target disk or volume, the operation, and the new format/scheme/partition layout, requiring an explicit destructive button click (`Erase`, `Apply`, `Restore`, `Run`).
4. **Authorization Check:** `diskmanagementd` validates caller rights through Security/Authorization Services (`AuthorizationCreate` / `AuthorizationCopyRights` against rights such as `system.privilege.admin` or `com.apple.diskmanagement.*`), prompting for administrator credentials (or Touch ID) when required by policy. For CLI `diskutil`, destructive verbs either run via `diskmanagementd` with interactive authorization or require `sudo`/`root` when direct block access is needed.
5. **Independent Daemon Enforcement:** `diskmanagementd` and the kernel independently verify the target disk state, refuse destructive mutations on the active boot volume / APFS system volume group, and coordinate clean unmounts via `diskarbitrationd` before writing to raw media.

### 2.2 Proposed EdenOS Design (Step 4)

EdenOS separates unprivileged presentation from privileged disk mutation while remaining true to its user-first, no-lockdown philosophy (no Gatekeeper, SIP, AMFI, or TCC blocks against the machine owner; authorization exists strictly to prevent accidental data loss and unauthorized elevation by non-admin/background processes):

1. **Unprivileged App Process:** `Disk Utility.app` always runs as the console user (`uid >= 501`), never setuid-root and never as `uid=0`.
2. **Privileged Storage Helper / Daemon (`diskmanagementd` or privileged `diskutil` service):**
   - Runs as `root:wheel`, started on demand by `launchd` via a Unix domain socket (`/var/run/diskmanagementd.sock`, mode `0660 root:wheel` or `0666` with strict `LOCAL_PEERCRED` verification).
   - Provides a narrow, typed request protocol for Step 4 operations (`first_aid`, `erase_volume`, `erase_disk`, `partition_disk`, `restore`, `create_image`) and delegates execution to the single shared disk engine (`diskutil` / `/sbin/fsck_*` / `/sbin/newfs_*`) without duplicating disk logic in the UI.
   - Streams structured progress and stdout/stderr lines back to the caller for the sheet's collapsible **Show Details** log.
3. **Two-Step Confirmation and Rights Acquisition:**
   - **Step A — Informed UI Confirmation Sheet:** Disk Utility displays a modal confirmation sheet naming the exact volume/device, capacity, BSD identifier, and target partition/format changes. Destructive buttons remain disabled for the boot disk and any unsupported format.
   - **Step B — Rights Acquisition / Owner Authorization:**
     - **Single-user / owner-console model (EdenOS default):** If the caller's `LOCAL_PEERCRED` UID matches the active console user (verified against `loginwindow` session state) AND that user is a member of the local `wheel`/`admin` group:
       - If the user has a password set, the authorization broker (future `SecurityAgent` / `authd` prompt, or an interactive credential sheet mediated by `loginwindow`) verifies the user's password once and mints a short-lived, single-operation authorization token bound to the specific operation and target identity token (Section 4).
       - On passwordless auto-login / dev images (where the console owner explicitly opted out of a login password), the broker verifies active console ownership + explicit confirmation nonce from the confirmation sheet, without silently permitting background non-console processes to format disks.
     - **Non-admin local user:** Must authenticate as an administrator (`wheel`/`admin`) via the authorization prompt; if authentication is cancelled or fails, the privileged service rejects the request with `EACCES`.
     - **CLI `diskutil`:** Destructive verbs (`repairVolume`, `eraseVolume`, `eraseDisk`, `partitionDisk`, `restore`) require either `euid == 0` (`sudo diskutil ...`) or an interactive authorization token via the same privileged service. Unprivileged non-interactive background scripts cannot erase or repartition disks.
4. **Comparison Summary:**

| Aspect | macOS | EdenOS (Proposed Step 4) |
|---|---|---|
| GUI process UID | Console user (`501`) | Console user (`501`) — requires fixing `Dock` `uid=0` inheritance |
| Raw `/dev/rdisk*` access | Root daemon only (`diskmanagementd`) | Root daemon/helper only (`/dev/rdisk*` stays `0640 root:operator`) |
| Authorization mechanism | `Security.framework` / `authd` (`system.privilege.admin`) | `LOCAL_PEERCRED` + console-session check + password/owner authorization token (no SIP/AMFI/TCC lockdown) |
| Confirmation UI | Modal sheet naming target & changes | Modal sheet naming target, capacity, BSD ID, and changes |
| Boot-disk enforcement | Enforced in `diskmanagementd` and kernel | Enforced unconditionally in privileged service, `diskarbitrationd`, and `diskutil` |

---

## 3. `diskarbitrationd` Socket Access Control Policy

`/var/run/diskarbitrationd.sock` must remain accessible to unprivileged clients so GUI apps and `diskutil` can observe disk events and mount/unmount removable media, **but** `diskarbitrationd` must stop blindly trusting every connected client.

### 3.1 Caller Identification

On every `accept()` of a client connection on `/var/run/diskarbitrationd.sock`, `diskarbitrationd` must record the immutable peer identity:
- `getsockopt(fd, SOL_LOCAL, LOCAL_PEERCRED, &xucred, &len)` -> effective UID (`cr_uid`) and supplementary GIDs (`cr_groups[]`).
- `getsockopt(fd, SOL_LOCAL, LOCAL_PEERPID, &pid, &len)` -> peer PID (for audit logging and session lookup).
- Active console session UID queried from `loginwindow` (e.g., via session state file `/var/run/console.uid` owned `0644 root:wheel` or a `loginwindow` IPC query) so `diskarbitrationd` knows which UID owns the interactive desktop session.
- If `LOCAL_PEERCRED` fails for any reason, `diskarbitrationd` must fail closed and drop the connection.

### 3.2 Caller-by-Operation Permission Matrix

| Operation | `root` (`uid=0`) | Active Console User (`uid == console_uid`, `wheel`/`staff`) | Other Local Users (`uid != 0`, not active console) | Unprivileged Background Daemon |
|---|---|---|---|---|
| **List / Inspect / Subscribe** (`list`, `info`, appear/change/disappear notifications) | Allowed | Allowed | Allowed (read-only metadata) | Allowed (read-only metadata) |
| **Mount** — external / removable / disk image | Allowed | Allowed | Denied (`kDAReturnNotPrivileged`) | Denied (`kDAReturnNotPrivileged`) |
| **Mount** — internal non-boot volume | Allowed | Allowed if `wheel`/`admin` (or with auth token); Denied otherwise | Denied (`kDAReturnNotPrivileged`) | Denied (`kDAReturnNotPrivileged`) |
| **Unmount / Eject** — external / removable / disk image | Allowed | Allowed (if mounted by console user or no other user holds it) | Denied (`kDAReturnNotPrivileged`) | Denied (`kDAReturnNotPrivileged`) |
| **Unmount** — internal non-boot volume | Allowed | Allowed if `wheel`/`admin`; Denied otherwise | Denied (`kDAReturnNotPrivileged`) | Denied (`kDAReturnNotPrivileged`) |
| **Unmount / Eject** — boot volume `/` or boot whole disk (`diskN`) or sibling partition hosting system root | **Denied (`kDAReturnBusy`)** | **Denied (`kDAReturnBusy`)** | **Denied (`kDAReturnNotPrivileged`)** | **Denied (`kDAReturnNotPrivileged`)** |
| **Register Approval / Dissenter Callbacks** (ability to veto unmounts/ejects) | Allowed | Allowed for own session mounts; bounded timeout (e.g., 5 s) so a stalled client cannot DoS unmount | Denied (`kDAReturnNotPrivileged`) | Denied (`kDAReturnNotPrivileged`) |
| **Claim / Exclusive Device Lock** | Allowed | Allowed on non-boot external/removable media only | Denied | Denied |
| **Destructive Operations** (First Aid repair, Erase, Partition, Restore) | Handled by privileged storage service, not `diskarbitrationd` | Via privileged storage service + explicit auth token | Denied | Denied |

Additional hardening for `diskarbitrationd`:
- **Mount-point validation:** Reject caller-supplied mount paths containing `..`, symlinks, or paths outside `/Volumes/` unless the caller is `uid=0`. Create mount directories under `/Volumes/` with `O_NOFOLLOW` and verify ownership.
- **No blind trust of client flags:** `kDADiskUnmountOptionForce` is permitted only for `uid=0` or an active console `wheel`/`admin` user on non-boot media.

---

## 4. Privileged Boot-Disk Protection and Anti-Renumbering (TOCTOU) Defense

UI disablement in `Disk Utility.app` is strictly a convenience. **All boot-disk protection and target identity verification must be enforced unconditionally in privileged code** (`diskarbitrationd`, the privileged storage service, and `diskutil` before any `open("/dev/rdisk*", O_RDWR)` or `unmount(2)`/`DKIOCEJECT` call).

### 4.1 Boot-Disk and Sibling-Partition Protection

Before executing any destructive operation (First Aid repair, Erase, Partition, Restore target), whole-disk unmount, or eject:

1. **Resolve the active root mount from the kernel** (never trust a cached name or client-provided flag):
   - Call `statfs("/", &st)` and normalize `st.f_mntfromname` (stripping `/dev/` and any leading `r`, e.g., `/dev/disk1s1` -> `disk1s1`).
   - Because XNU/EdenOS root mounts frequently report a synthetic `f_mntfromname` such as `root_device` or `/dev/root`, fall back to matching `stat("/").st_dev` against `st_rdev` of `/dev/disk*` block device nodes (matching `da_resolve_mount_bsd_name` in `Frameworks/DiskArbitration/DADiskProbe.c`).
   - Derive the root whole-disk BSD name `boot_whole` by stripping the `s<N>` slice suffix (e.g., `disk1s1` -> `disk1`).
   - If neither `f_mntfromname` nor `st_dev` resolves to a valid `disk<N>` BSD name, **fail closed** and refuse destructive operations.
2. **Resolve the target's whole disk** (`target_whole`) using the same canonicalization (resolving symlinks and `/dev/rdisk*` -> `disk*`, then stripping any `s<N>` slice suffix).
3. **Whole-disk and sibling-partition rules:**
   - **Whole-disk operations** (Erase Disk, Partition Disk, Restore to whole disk, whole-disk Unmount, Eject): if `target_whole == boot_whole`, **unconditionally refuse** with `EBUSY` / `kDAReturnBusy`.
   - **Partition / volume operations** (Erase Volume, Restore to volume, First Aid repair requiring unmount, Unmount):
     - If `target == boot_vol` (the `/` volume itself): **unconditionally refuse**.
     - If `target_whole == boot_whole` (a **sibling partition** on the boot disk, such as an EFI System Partition `disk1s0`, Recovery partition, or secondary system partition): **refuse by default** for Erase, Partition, Restore, and Unmount. In particular:
       - Partition table modifications (`partitionDisk`) affect the entire GPT/MBR of `boot_whole` and are unconditionally forbidden while booted from `boot_whole`.
       - Sibling system partitions (ESP `C12A7328-F81F-11D2-BA4B-00A0C93EC93B`, Apple Boot / Recovery `426F6F74-0000-11AA-AA11-00306543ECAC`, or any partition currently mounted as `/`, `/System`, `/boot`, `/private/var`, or swap) are unconditionally protected from Erase, Restore, and Unmount.
       - Any future explicit opt-in to format a non-system user data partition on `boot_whole` must still verify the partition is not mounted as a system mount, is not an ESP/Boot/Recovery GUID, and must never touch the partition table of `boot_whole` (format-in-place only). For initial Step 4, refusing all destructive actions on `boot_whole` and all its slices (`target_whole == boot_whole`) is the safest and clearest rule.
4. **Live-mount re-check:** Also scan `getfsstat()` for any active system mount points (`/`, `/dev`, `/System`, `/private/var`, `/tmp`) residing on the target disk or slice, refusing if found.

### 4.2 Defense Against BSD Device Renumbering Between Confirmation and Action (TOCTOU)

On Darwin/XNU, BSD disk unit numbers (`disk2`, `disk3`) are assigned dynamically as media attach and detach. If a user selects an external scratch drive `disk2`, clicks **Erase…**, unplugs `disk2` and plugs in a backup drive while the confirmation sheet is open (or another drive attaches/detaches), the kernel can reassign `disk2` to a completely different physical disk before the user clicks **Erase**.

To prevent destroying the wrong disk, privileged execution must **never** accept a bare BSD name like `"disk2"` as sufficient authorization:

1. **Snapshot Target Identity Token (minted at sheet-open / inspect time):**
   When Disk Utility opens a destructive confirmation sheet for a target, it requests a **Target Identity Descriptor** from `diskarbitrationd` (or the privileged storage service) containing:
   - `generation`: a 64-bit monotonic media-topology generation counter maintained by `diskarbitrationd` (incremented on every `IOMedia` attach or detach event).
   - `bsd_name`: expected BSD name (e.g., `disk2` or `disk2s1`).
   - `io_registry_entry_id`: the kernel `IORegistryEntryGetRegistryEntryID()` 64-bit unique ID of the target `IOMedia` object (strictly unique for the lifetime of that specific attached media instance; a newly plugged disk receives a new registry entry ID even if it reuses `disk2`).
   - `media_uuid`: GPT Disk GUID (for whole disks) or GPT Partition Unique UUID (for GPT slices), plus volume UUID if present; explicitly marked `none` for raw/MBR disks lacking UUIDs.
   - `media_size_bytes` and `block_size`: exact byte size and block size from `DKIOCGETBLOCKCOUNT` / `DKIOCGETBLOCKSIZE`.
   - `whole_disk_bsd_name` and `is_whole`: whether the target is a whole disk or slice.
   - `issued_at`: monotonic timestamp; tokens expire after a short window (e.g., 120 seconds).
2. **Confirmation UI Binds to the Token:**
   The confirmation sheet displays the exact identity fields (volume/media name, formatted capacity, BSD identifier) captured in the token. If `diskarbitrationd` delivers a `Disappeared` event for that `io_registry_entry_id` while the sheet is open, Disk Utility immediately cancels/disables the sheet and informs the user that the disk was disconnected.
3. **Privileged Re-Verification Under Exclusive Open:**
   When the privileged service receives the confirmed request carrying the Target Identity Token:
   - Verify the token has not expired.
   - Re-query `IOMedia` for the current device matching `bsd_name`.
   - Verify **every** identity field matches:
     - `io_registry_entry_id` matches identically (guarantees the exact same kernel media object, defeating rapid unplug/replug renumbering).
     - `media_size_bytes` and `block_size` match identically.
     - `media_uuid` (if non-empty) matches identically.
     - `whole_disk_bsd_name` is still not `boot_whole` (re-checked live via `statfs("/")`).
   - Open the target raw device `/dev/rdisk*` with `O_RDWR | O_EXLOCK` (after coordinating unmount via `diskarbitrationd`) and re-verify `fstat` / `DKIOCGETBLOCKCOUNT` + `DKIOCGETBLOCKSIZE` + `IORegistryEntryID` on the opened descriptor before writing a single sector.
   - If **any** check mismatches (or the generation counter changed and the `io_registry_entry_id` no longer resolves to `bsd_name`), abort immediately with a clear error (`Target disk changed or was disconnected before the operation started; no data was modified`) and require the user to inspect and re-confirm.

---

## 5. Summary of Prerequisites Before Implementing Step 4

1. Fix `loginwindow` / `Dock` session credential drop so `Dock` and GUI apps launch as the console user (`uid=501`, `gid=20`), not `uid=0`, and ensure `uid=501` is defined in `/etc/passwd` and `/etc/group`.
2. Add `LOCAL_PEERCRED` + console-session policy enforcement to `CoreServices/diskarbitrationd/main.c` per Section 3.
3. Introduce the privileged storage execution boundary (using the Target Identity Token and boot-disk/sibling-partition rules in Section 4) before wiring any destructive operation in `Applications/DiskUtility`.
4. Implement Step 4 operations strictly one at a time (First Aid -> Erase -> Partition -> Restore -> Disk Images), each with on-disk verification tests against an extra scratch disk only.
