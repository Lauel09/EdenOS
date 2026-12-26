# Disk Utility — Clean-Room Specification and Backend Audit

> **Host reference:** `macOS 26.0` (Build `25A354`, `arm64`), Disk Utility `22.7`.
> **Implementation status:** Step 3 (read-only app, live updates, mount/unmount/eject) implemented in `Applications/DiskUtility` (`install path: /System/Applications/Utilities/Disk Utility.app`). Step 4 (destructive actions) is **not approved yet**; all destructive and unsupported controls remain disabled.
> **Measurement caveat:** Host reference screenshots and Accessibility/Screen Recording measurements were not available when this document was written. In strict compliance with clean-room rules, no disassembly, decompiling, nib inspection, or asset copying was performed. Every unmeasured dimension, color delta, and host layout detail is explicitly marked **`unknown`**, and menus/shortcuts derived from public Apple documentation are marked **`unchecked`**. Do **not** treat the current Step 3 layout as visually matched to macOS until measured against reference screenshots.
> **Centralized layout constants:** All provisional EdenOS point dimensions live in a single header, [`Applications/DiskUtility/DULayoutMetrics.h`](../../Applications/DiskUtility/DULayoutMetrics.h), so they can be updated cleanly once host reference screenshots are provided.
> **Privacy & safety:** All serial numbers, UUIDs, usernames, and host volume names are excluded. No host screenshots were saved or committed.

---

## Part 1 — Clean-Room Specification (macOS Disk Utility 22.7 on macOS 26.0 / 25A354)

### 1.1 Main Window & Layout Geometry (Logical Points)

| Element | macOS 26.0 Measurement (pt) | Status | Provisional EdenOS Constant (`DULayoutMetrics.h`) |
|---|---|---|---|
| Default main window frame | `1120 x 485 pt` (observed via `CGWindowListCopyWindowInfo`) | Observed | `kDUMainWindowDefaultWidth = 860`, `kDUMainWindowDefaultHeight = 520` (sized for 1280x800 VM viewport) |
| Minimum main window size | `unknown` | `unknown` | `680 x 420 pt` |
| Window style | Unified titlebar + toolbar (`Titled \| Closable \| Miniaturizable \| Resizable \| FullSizeContentView`) | Public AppKit | Standard `NSWindow` + `NSToolbar` |
| Titlebar + toolbar combined height | `unknown` | `unknown` | Governed by Harmony / AppKit (`HM_TITLEBAR_HEIGHT_PT`, `HM_TOOLBAR_HEIGHT_PT`) |
| Sidebar default / min / max width | `unknown` | `unknown` | `228 pt` default, `180-320 pt` |
| Detail pane minimum width | `unknown` | `unknown` | `440 pt` |
| Sidebar group / item row height | `unknown` | `unknown` | `22 pt` / `28 pt` |
| Detail header height & hero icon size | `unknown` | `unknown` | `64 pt` height, `56 x 56 pt` icon |
| Capacity usage bar height & corner radius | `unknown` | `unknown` | `20 pt` height, `4 pt` corner radius |
| Metadata key-value grid spacing & row height | `unknown` | `unknown` | `22 pt` row height, `96 pt` label width, `16 pt` column gap |
| Info window (`Cmd+I`) default / min size | `unknown` | `unknown` | `440 x 480 pt` default, `360 x 300 pt` min |

### 1.2 Sidebar Hierarchy & View States

Disk Utility provides two sidebar modes controlled from the **View** menu and the **View** toolbar popup button:

1. **Show Only Volumes (`Cmd+1`, unchecked):**
   - Groups displayed: **Internal**, **External**, **Disk Images** (empty groups hidden).
   - Lists user-facing volumes directly under their group without physical disk or container parent rows.
2. **Show All Devices (`Cmd+2`, unchecked):**
   - Groups displayed: **Internal**, **External**, **Disk Images**.
   - Hierarchical `NSOutlineView`:
     - Level 0: Non-selectable group header (`Internal`, `External`, `Disk Images`).
     - Level 1: Physical disk or disk image media.
     - Level 2: Partition / Container (direct volumes for HFS+/FAT/ExFAT; container for APFS).
     - Level 3: Volumes inside a container (APFS volumes; snapshots nested if enabled).
3. **Row presentation:**
   - Leading icon (`18 x 18 pt` provisional; exact macOS 26.0 pt `unknown`), dimmed when unmounted.
   - Title in primary label color when mounted/whole disk, secondary label color when unmounted; turns white on active selection highlight.
   - Inline trailing eject button on ejectable external disks and attached disk images (exact macOS 26.0 size/visibility behavior: `unknown`).
   - Empty / loading placeholder copy: `unknown`.
4. **Live updates:**
   - Disks and volumes appear, update mount/name state, and disappear live via `DiskArbitration` callbacks scheduled on the main `CFRunLoop`.
   - When the selected disk disappears, selection falls back cleanly to the next valid disk/volume.

### 1.3 Toolbar Items (Left to Right)

Exact toolbar icon sizes, inter-item spacing, and divider styling on macOS 26.0 are `unknown`. Standard AppKit `NSToolbar` layout is used so Modern and Classic Harmony themes control chrome automatically.

| Position | Label | Control | Enabled / Disabled Rules (Step 3 vs. Step 4) |
|---|---|---|---|
| Left | **View** | Pull-down popup (`Show Only Volumes`, `Show All Devices`, `Show APFS Snapshots` disabled) | Always enabled |
| Flexible space | — | Spacer | — |
| Right cluster | **Volume + / -** | Add / Delete APFS Volume | Disabled (APFS write gap) |
| Right cluster | **First Aid** | Push button | Disabled in Step 3 (Step 4 not approved) |
| Right cluster | **Partition** | Push button | Disabled in Step 3 (Step 4 not approved) |
| Right cluster | **Erase** | Push button | Disabled in Step 3 (Step 4 not approved) |
| Right cluster | **Restore** | Push button | Disabled in Step 3 (Step 4 not approved) |
| Right cluster | **Unmount** / **Mount** | Dynamic toggle push button | Enabled for non-boot mountable volumes; label switches dynamically between **Unmount** and **Mount**. Disabled for the boot volume (`/`) and unmountable whole disks. |
| Right cluster | **Info** | Push button (`Cmd+I`, unchecked) | Enabled whenever any disk or volume is selected |

### 1.4 Detail Pane (Right Split)

1. **Header area:**
   - Large device/volume icon (exact pt `unknown`; provisional `56 x 56 pt`).
   - Primary title: Volume name (or media name for a whole disk).
   - Subtitle: Filesystem personality or partition scheme and location (`Internal` / `External` / `Disk Image`).
   - Right-aligned total capacity formatted in decimal SI units (`NSByteCountFormatterCountStyleFile`).
2. **Capacity Usage Bar:**
   - Horizontal rounded bar with proportional segments using shared semantic theme colors:
     - Mounted volume: **Used** + **Available** (with legend swatches and formatted byte counts below).
     - Whole disk: proportional partition segments + unallocated track (or empty bar if unpartitioned).
     - Unmounted volume: neutral track with `Not Mounted` status label.
3. **Metadata Two-Column Grid:**
   - **Volume selected:** Location, Mount Point, Capacity, Available, Used, Type, Device (`diskNsM`), Owners, Writable, Connection.
   - **Whole disk selected:** Location, Capacity, Partition Map, Child Count, Device (`diskN`), Type, Connection, S.M.A.R.T. Status, Writable.

### 1.5 Info Window (`Cmd+I`, unchecked)

- Separate resizable utility panel titled `<Name> Info`.
- Scrollable two-column property table displaying `DiskArbitration` + `statfs(2)` attributes: Device Identifier, BSD Name, Whole Disk, Volume Name, Mount Point, File System, Content / Partition Type, Total / Used / Available Capacity, Block Size, Protocol, Location, Removable, Ejectable, Writable, Media Kind.
- Exact macOS 26.0 panel dimensions and whether the panel tracks selection changes or binds per disk: `unknown`.

### 1.6 Menu Bar & Keyboard Shortcuts (All Marked `unchecked` Against macOS 26.0)

Menu items and shortcuts below follow Apple's public Disk Utility documentation and must be checked against host macOS 26.0 screenshots/captures when available:

| Menu | Item | Shortcut (unchecked) | Step 3 State / Notes |
|---|---|---|---|
| **Disk Utility** | About Disk Utility | — | Enabled |
| | Hide Disk Utility / Hide Others / Show All | `Cmd+H` / `Opt+Cmd+H` / — | Enabled |
| | Quit Disk Utility | `Cmd+Q` | Enabled |
| **File** | New Image -> Blank Image... | `Cmd+N` | Disabled (Step 4) |
| | New Image -> Image from Folder... | `Shift+Cmd+N` | Disabled (Step 4) |
| | New Image -> Image from Selection... | `Opt+Cmd+N` | Disabled (Step 4) |
| | Open Disk Image... | `Opt+Cmd+O` | Disabled in Step 3 (Step 4) |
| | Mount / Unmount | `unknown` | Enabled for non-boot volumes |
| | Eject | `Cmd+E` | Enabled for non-boot ejectable disks only |
| | Show in Atlas *(macOS: Show in Finder)* | `unknown` | Enabled for mounted volumes (opens mount path via `NSWorkspace`) |
| | Get Info | `Cmd+I` | Enabled when a disk or volume is selected |
| | RAID Assistant... | — | Disabled (gap: no software RAID backend) |
| | Close | `Cmd+W` | Enabled |
| **Edit** | Undo / Redo / Cut / Copy / Paste / Select All | `Cmd+Z` / `Shift+Cmd+Z` / `Cmd+X` / `Cmd+C` / `Cmd+V` / `Cmd+A` | Standard AppKit |
| | First Aid | `unknown` | Disabled (Step 4) |
| | Erase... | `Shift+Cmd+E` | Disabled (Step 4) |
| | Partition... | `Shift+Cmd+P` | Disabled (Step 4) |
| | Restore... | `Shift+Cmd+R` | Disabled (Step 4) |
| | Add / Delete APFS Volume... | `unknown` | Disabled (APFS write gap) |
| **View** | Show Only Volumes | `Cmd+1` | Enabled (checked when active) |
| | Show All Devices | `Cmd+2` | Enabled (checked when active) |
| | Show APFS Snapshots | `unknown` | Disabled (APFS snapshot gap) |
| | Hide / Show Sidebar | `Ctrl+Cmd+S` | Enabled |
| | Show / Hide Toolbar | `Opt+Cmd+T` | Standard AppKit |
| | Enter Full Screen | `Ctrl+Cmd+F` | Standard AppKit |
| **Images** | Verify... / Convert... / Resize... / Scan Image for Restore... / Attach... | — | Disabled (Step 4 / backend gaps) |
| **Window** | Minimize / Zoom / Bring All to Front | `Cmd+M` / — / — | Standard AppKit |
| **Help** | Disk Utility Help | — | Standard AppKit |

### 1.7 Sheets, Progress States, Confirmations & Errors (Step 4 — Not Approved Yet)

Exact macOS 26.0 sheet sizes, button orders, and copy are `unknown`. Step 4 sheets (First Aid, Erase, Partition, Restore, New Blank Image, New Image from Folder/Device) will attach as modal window sheets (`beginSheet:completionHandler:`), require explicit confirmation, enforce privileged boot-disk and TOCTOU checks (see [`Docs/design/disk-utility-permissions.md`](disk-utility-permissions.md)), stream live backend output into a collapsible **Show Details** log, and surface real exit codes/errors on failure without ever faking completion.

### 1.8 Appearance States (Light, Dark, Active, Inactive; Modern & Classic)

Exact macOS 26.0 luminance/contrast values are `unknown`. `Applications/DiskUtility` uses exclusively semantic `NSColor` tokens (`windowBackgroundColor`, `controlBackgroundColor`, `labelColor`, `secondaryLabelColor`, `separatorColor`, `controlAccentColor`, `selectedContentBackgroundColor`, `unemphasizedSelectedContentBackgroundColor`) and standard AppKit controls, plus `Resources/HarmonyIcons/{modern,classic}/disk-utility.svg`, so a single layout adapts automatically to Light, Dark, Active, Inactive, Modern, and Classic themes without hardcoded private chrome.

---

## Part 2 — EdenOS Disk Backend Audit

Audited in-tree components:
- `BSD/usr.sbin/diskutil/diskutil.c`
- `CoreServices/diskarbitrationd/main.c`
- `Frameworks/DiskArbitration/{DiskArbitration.c,DADiskProbe.c,DADisk.h,DASession.h}`
- `BSD/sbin/{Makefile,newfs_hfs,fsck_hfs,newfs_msdos,fsck_msdos,mount_msdos,mount,mount_hfs,mount_apfs,mount_exfat,fsck}`
- `Kernel/Extensions/msdosfs/`
- `CoreServices/DiskImageMounter/` and `tools/image/dmg/`

| # | Operation | Current EdenOS State | Known Gaps & Limitations |
|---|---|---|---|
| 1 | **List** | Working via `DiskArbitration.framework` + `diskarbitrationd` + `diskutil list [-plist]`. Detects GPT, MBR, HFS+/HFSX, APFS, FAT12/16/32, and exFAT. | None for enumeration. |
| 2 | **Info** | Working via `DADiskCopyDescription()` + `statfs(2)` (for mounted capacity/used/available). | `diskutil info` omits free/used byte counts; Disk Utility supplements with `statfs(2)`. |
| 3 | **Mount** | Working via `DADiskMount` + `/sbin/mount_hfs`, `/sbin/mount_exfat`, `/sbin/mount_apfs` (R/O FUSE). `/sbin/mount_msdos` is now built and staged for `arm64` and `amd64`. | **Runtime gap:** `mount_msdos` currently fails in the VM with `rc=71` (`msdos filesystem is not available`) because `/System/Library/Extensions/msdosfs.kext` is staged on disk but not auto-loaded at boot and the guest lacks `kextd`/`/sbin/kextload`. |
| 4 | **Unmount** | Working via `DADiskUnmount` and `diskutil unmount` / `unmountDisk`. Whole-disk unmount now checks boot-disk protection before unmounting any partition. | `diskarbitrationd` socket (`0666`) still lacks `LOCAL_PEERCRED` enforcement (covered in `disk-utility-permissions.md`). |
| 5 | **Eject** | Working via `DADiskEject` and `diskutil eject`. `DADiskProbe.c` now checks ejectability, rejects the boot disk before unmounting any volume, and propagates real `open()` / `DKIOCEJECT` errors. | None for ejectable/removable media. |
| 6 | **First Aid** | `/sbin/fsck_hfs` and `/sbin/fsck_msdos` (staged for both arches; verified on scratch `/dev/rdisk2`) exist in-tree. | `diskutil verifyVolume` hardcodes `/sbin/fsck_hfs -n`; no `repairVolume` verb yet; no `fsck_apfs` or `fsck_exfat`. Disabled in UI (Step 4). |
| 7 | **Erase** | `/sbin/newfs_hfs` and `/sbin/newfs_msdos` (staged for both arches; verified on scratch `/dev/rdisk2`) exist in-tree. | No `diskutil eraseVolume` / `eraseDisk` verbs yet; no `newfs_apfs` or `newfs_exfat`; `DADiskRename` returns `kDAReturnUnsupported`. Disabled in UI (Step 4). |
| 8 | **Partition** | `DADiskProbe.c` parses GPT/MBR; kernel parses partition schemes. | No `gpt` / `fdisk` / `diskutil partitionDisk` CLI in sysroot; live kernel partition re-probe after raw GPT write must be verified in Step 4. Disabled in UI. |
| 9 | **Restore** | `/bin/dd` and `/usr/bin/dmg` exist. | No `asr` binary in sysroot; block-copy restore needs a `diskutil` verb in Step 4. Disabled in UI. |
| 10 | **Disk Images** | `DiskImageMounter` and `/usr/bin/dmg` inspect/extract/FUSE-mount `.dmg` and raw images read-only. | No `hdiutil` in sysroot; no UDIF compressed image creation, conversion, or resize. Disabled in UI (Step 4). |

### Permanently Disabled Gaps (Until Upstream/OS Backends Exist)
- APFS creation, volume add/delete, repair, and snapshots (only read-only FUSE `mount_apfs` exists).
- ExFAT formatting and repair (only `mount_exfat` exists).
- Software RAID (`RAID Assistant`).
- Encrypted volumes (FileVault / CoreStorage / APFS Encrypted) and multi-pass secure erase.
- UDIF compressed image conversion (`Images -> Convert`) and `Scan Image for Restore`.
