# Harden first, then ship four desktop features

**Bottom line.** All four features fit the current tree without GPL code or a new kernel extension, but each sits on a defect or a wrong assumption that must be fixed first. `pkgutil --uninstall` already ships and can delete files it does not own. AppKit window-level constants hold enum indices instead of levels. Third-party status items have no client window, image path or menu. The kernel content filter sends the TCP SYN before its verdict. The text path the feature must change is the Onyx2D cache, not the 4 MiB AppKit atlas. Recommended order: receipt safety and window levels, then uninstall, menu bar shelf, Keep on Top, LCD smoothing, and the firewall last.

**Evidence labels.** `[code]` read in the tree (static reading only). `[web]` external source. `[design]` proposal or inference, untested. No EdenOS code was built, booted or run for this document. The one execution was a standalone scratch C test of the blend kernels (section 7.6).

All paths are repo-relative. `X/` = `Kernel/xnu/`. `SKY` = `CoreServices/SkyLightServer/SkyLightServer.c`. `SUI` = `CoreServices/SystemUIServer/SystemUIServer.m`.

## 1. Corrections to the starting premises

| # | Premise | Finding | Evidence |
|---|---|---|---|
| 1 | `pkgutil --uninstall` is to be designed | It exists, runs with no preview, and has data-loss hazards (3.2). It is an EdenOS extension; the Apple man page has no such option | [code] `PrivateFrameworks/PackageKit/PKReceipt.m:337-422`; [web] [pkgutil(1)](https://keith.github.io/xcode-man-pages/pkgutil.1.html) |
| 2 | The pkg research doc's gap table is current | It lists PackageKit and `pkgutil` as missing; both exist | [code] `Docs/research/pkg-installer-software-distribution-architecture.md:39-56` |
| 3 | `Ice` is MIT | `Ice` is GPL-3.0. Rejected | [web] [LICENSE](https://raw.githubusercontent.com/jordanbaird/Ice/main/LICENSE), fetched |
| 4 | `Pearcleaner` is Apache-2.0 | Apache-2.0 **with Commons Clause** (removes the right to sell). Not open source. Rejected | [web] [LICENSE.md](https://raw.githubusercontent.com/alienator88/Pearcleaner/main/LICENSE.md), fetched |
| 5 | `NS*WindowLevel` values are correct | They equal `CGWindowLevelKey` indices (Normal = 4, not 0; PopUpMenu = 11, not 101) | [code] `Frameworks/AppKit/NSWindow.h:58-68`, `Frameworks/CoreGraphics/CGWindowLevel.h:26-49`, `CGDirectDisplay.m:1269-1274` |
| 6 | Menu bar overflow is a layout feature | Excess items are silently dropped (`break` at SUI:1721), and the status item ABI is incomplete (5.1) | [code] |
| 7 | A content filter can block before any packet leaves | TCP attach returns without waiting; `tcp_connect` then runs. Only `soisconnected()` is withheld. A denied destination still receives a SYN and may complete the handshake | [code] `X/bsd/netinet/tcp_usrreq.c:483,522`; `X/bsd/net/content_filter.c:2773-2815`; no `cfil` reference in `tcp_output.c` |
| 8 | The 4 MiB AppKit atlas is the glyph budget | `O2Font_freetype` glyphs are forwarded to Onyx2D, whose cache is 32 MiB. The atlas serves only other `FT_Face` fonts | [code] `Frameworks/AppKit/O2Context_builtin_FT.m:443-455`; `Frameworks/Onyx2D/O2Context_builtin.m:648` |
| 9 | 1440p panels are 1x | A framebuffer of 2560x1440 or more defaults to 2x today, so LCD smoothing would never apply there (decided fix: 7.4) | [code] `CoreServices/SkyLightServer/CARenderServerCore.c:432-439` |
| 10 | FreeType needs an LCD filter enabled | In-tree FreeType is 2.14.3 with `FT_CONFIG_OPTION_SUBPIXEL_RENDERING` undefined: `FT_RENDER_MODE_LCD` already yields Harmony output, and `FT_Library_SetLcdFilter` returns Unimplemented | [code] `Frameworks/Onyx2D/freetype/include/freetype/config/ftoption.h:126`; [web] [FreeType LCD reference](https://freetype.org/freetype2/docs/reference/ft2-lcd_rendering.html) |
| 11 | EDID reliably gives subpixel order | It usually does not; detection can only pre-select, never enable (7.4) | [web] [KDE 472340](https://bugs.kde.org/show_bug.cgi?id=472340) |
| 12 | Stage 46 paths are accurate | `SysApps/{Atlas,Settings}.app` and `SysApps/SystemUIServer` do not exist. Real paths: `CoreServices/{Filer,SystemSettings,SystemUIServer}` | [code] `Docs/fleet/ROADMAP.md:609-611` |

## 2. Hard constraints

1. **Licensing:** no GPL, AGPL or LGPL code is copied, linked, ported or used as an implementation reference.
2. **Compiled languages:** this OS uses only C/C++, Swift, Denim and Objective-C (`AGENTS.md`, Principles). All compiled components proposed here are C or Objective-C. No proposed component or dependency adds another compiled language. The rule does not cover shell or Python scripts.
3. **Dual arch:** `arm64` and `amd64`; `amd64` is SSE2 baseline, zero AVX.
4. **ABI:** unmodified macOS apps keep working (`NSStatusItem`, `NSWindowLevel`, CoreText, NSURLSession/BSD sockets, `.pkg` receipts).
5. **Opt-in:** firewall OFF; LCD smoothing OFF, and unavailable at 2x or above; uninstall always previews and defaults to Trash.
6. Zero telemetry. No Apple or competitor trademarks in UI text.
7. **No custom end-user GUI apps** (`Docs/fleet/ROADMAP.md` section 0, rule 3): UI lives in System Settings, Atlas and SystemUIServer. No `EdenGuard.app`, no standalone uninstaller app.

### 2.1 License and language audit

| Upstream | License | Language | Use |
|---|---|---|---|
| XNU (`content_filter`, NECP, pf) | APSL 2.0; `pf.c` also BSD | C/C++ | In tree. Patches stay APSL, published |
| mDNSResponder | Apache-2.0 / BSD-3 | C | In tree; small patch |
| FreeType 2.14.3 | **FTL option** (not its GPLv2 option) | C | In tree |
| `libbom` (xcbuild) | BSD-3 | C/C++ | In tree |
| `libdisplay-info` | MIT ([LICENSE](https://android.googlesource.com/platform/external/libdisplay-info/+/refs/heads/main/LICENSE)) | C (Python build script) | Optional, later; `hwdata` license unchecked |
| Skia mask-gamma model | BSD-3 | C++ | Concept only |
| PowerToys Always On Top | MIT | C++/C# | UX behaviour only ([docs](https://learn.microsoft.com/en-us/windows/powertoys/always-on-top)); no code |
| Hidden Bar, Rectangle | MIT | Swift | Behaviour only; no code needed |
| Dozer | MPL-2.0 | Swift | Behaviour only; copy nothing |
| Homebrew Cask | unverified here | Ruby | Compatibility behaviour to support only ([docs](https://docs.brew.sh/rubydoc/Cask/Pkg.html)); no code, no dependency |
| **Rejected:** LuLu | GPL-3.0 ([LICENSE](https://raw.githubusercontent.com/objective-see/LuLu/master/LICENSE.md)) | Objective-C | Not read for implementation |
| **Rejected:** OpenSnitch, Portmaster | GPL-3.0 (third-party listings) | Go/Python, Go | Not used |
| **Rejected:** Little Snitch | proprietary | n/a | Public user docs for behaviour concepts only |
| **Rejected:** Ice | GPL-3.0 | Swift | Allowed language, rejected license; forks inherit it |
| **Rejected:** Bartender | proprietary ([terms](https://www.macbartender.com/terms/)) | n/a | No reverse engineering |
| **Rejected:** AppCleaner, CleanMyMac | freeware / proprietary (license texts not read) | n/a | Not used |
| **Rejected:** Pearcleaner | Apache-2.0 + Commons Clause | Swift | No code or matching tables |
| **Rejected:** bomutils | GPL-2.0 | C++ | Not used |
| **Rejected:** MacType, cairo LCD filter, Linux DRM code | GPL or LGPL/MPL | C/C++ | Not used |

Languages of external projects are from general knowledge except where a source is linked.

**GPL-3.0 `Frameworks/CoreText/gperf`: removed** (owner decision, 2026-12-21). Unused: `Frameworks/CoreText/Makefile` builds `fontconfig` only and takes `gperf` from the host. The one path reference found is the unused `fontconfig/Makefile.freebsd-old`. Not build-tested. This covers the `gperf` part of `P8-FONT-3`.

## 3. Clean uninstall: ownership is computed, deletion is a rename

### 3.1 What exists `[code]`

- `pkgutil` implements `--pkgs`, `--files`, `--pkg-info[-plist]`, `--file-info[-plist]`, `--forget`, `--uninstall` and more; no dry run (`BSD/usr.sbin/pkgutil/pkgutil.m:24-45,341-360`).
- Receipts: `/var/db/receipts/<id>.{plist,bom}`. The BOM has mode, uid, gid, size, link target and a cksum CRC-32, but no SHA-256 (`Libraries/libbom/bom_paths.h:25-80`).
- Install rollback state is in memory only; a crash mid-install is unrecoverable (`PKInstallClient.m:81-95,555-563`). Scripts are discarded with the stage directory.
- `Installer.app` still writes receipts through its own `pkg_engine.m` (`P8-PKG-3` rebases it).
- No app-uninstall code. No `trashItemAtURL` in Foundation; no `recycleURLs` in `NSWorkspace`; `cfprefsd` has no delete or flush op (`CoreServices/cfprefsd/main.c:73-80`).
- Atlas is `CoreServices/Filer/`. Its trash code records no original location and permanently deletes items already in `~/.Trash` (`FLFileOps.m:259-293`).

### 3.2 Defects in shipped code (fix before adding features)

| ID | Defect | Required fix |
|---|---|---|
| H1 | Fail-open on other receipts: an unreadable BOM yields nil, so that package claims nothing and its files can be removed (`PKReceipt.m:372-374`). Unparseable plists are skipped the same way | Abort the plan. Override only by `--ignore-broken-receipt <id>` |
| H2 | Fail-open on the target: a BOM read error becomes `@[]`, nothing is removed, and the receipt is still forgotten (`:356-357,421`) | Abort; keep receipt |
| H3 | `unlink` errors are ignored; receipt forgotten anyway | Mark receipt `partial`; keep it |
| H4 | If no BOM exists and generation fails, the receipt writer BOMs `sc.dstRoot`, the whole destination, possibly `/` (`PKInstallClient.m:486-495,573-576`). A later uninstall treats all of it as owned | Never BOM a destination; BOM the stage tree only, else fail the install |
| H5 | Protected list is not prefixed with the volume, so `--volume` is unprotected | Compare volume-relative canonical paths |
| H6 | Exact string comparison: case or normalization variants and `/etc` vs `private/etc` defeat sharing protection; only the final component is `lstat`ed | Resolve parents; compare `(st_dev, st_ino)` and folded path |
| H7 | BOM paths are not checked for `..` | Reject the receipt |
| H8 | Receipt write failure is only a warning; install reports success | Fail and roll back |
| H9 | `--forget` appends an unvalidated identifier to the receipts path (`:311-335`) | Restrict to `[A-Za-z0-9._-]+`, no leading dot |

### 3.3 `.pkg` data model `[design]`

Apple-format receipts stay byte-compatible. EdenOS-only data goes in a sibling tree so third-party parsers never see new files:

```
/var/db/receipts/<id>.plist, <id>.bom           unchanged
/var/db/eden/uninstall/<id>/manifest.plist      root:wheel 0644, built from the STAGED tree
/var/db/eden/uninstall/<id>/hooks/              verified hook copies
/var/db/eden/uninstall-journal/<txid>/journal
<vol>/.eden-uninstall/<txid>/files/<seq>        root 0700 quarantine
/var/db/eden/pkg.lock                           flock shared by install and uninstall
```

```
manifest: { schema:1, pkgid, version, volumeUUID, prefix,
  entries:[{ rel, type, size, sha256?, linkTarget?, mode, uid, gid,
             preexisting:bool, config:bool }],
  hooks:{ preuninstall?:{rel,sha256}, postuninstall?:{rel,sha256} },
  pkgSignature:{ status, signerCN? } }
```

```objc
typedef NS_ENUM(uint8_t, EDAction) { EDRemove, EDKeep };
typedef NS_ENUM(uint8_t, EDReason) {
  EDOwned, EDShared, EDModified, EDPreexisting, EDProtected, EDMissing,
  EDTypeChanged, EDMountpoint, EDSymlinkParent, EDHardlinkExternal, EDForeignFile };

@interface EDPlanItem : NSObject
@property NSString *path; @property dev_t dev; @property ino_t ino;
@property mode_t type; @property off_t size; @property struct timespec mtime;
@property EDAction action; @property EDReason reason;
@property NSArray<NSString *> *sharedBy;
@end
/* EDPlan: planID, pkgid, createdAt, receiptDBGeneration, items,
   runningProcesses[{pid,pidversion,path}], launchdJobs[{domain,label,plist}], totals */
```

**Reference counting** is derived from all BOMs at plan time. No persisted counters: they drift after `--forget`, crashes or legacy installs.

1. Take `pkg.lock`. Load every receipt; any load failure aborts (H1).
2. Build two sets from all *other* receipts: canonical path (NFD and case folded per `pathconf(_PC_CASE_SENSITIVE)`) and `(dev, ino)`, including every ancestor directory.
3. Classify each target BOM entry. A hit in either set means `EDKeep/EDShared`.
4. **Modified** (SHA-256, or size + CRC-32 for legacy receipts, or link target differs): keep by default; `--remove-modified` moves it to Trash. Legacy previews say "integrity: weak".
5. Symlinks: act on the link, never follow. A directory replaced by a symlink: keep.
6. Hardlinks: removing one name is safe; do not count its bytes as freed if other names remain.
7. Unknown files inside an owned directory (plugins, caches) keep the directory and are listed.
8. Never cross a mount point.
9. Denylist after canonicalization: the current list plus `/private/*` roots, `/System/**`, `/bin`, `/sbin`, `/usr/{bin,sbin,lib,libexec,share}/**` (`/usr/local/**` allowed), `/Users`, home top-level folders, the `/Library/{LaunchDaemons,LaunchAgents,Frameworks,Preferences,Application Support}` directories themselves. Base-OS receipts are refused.
10. Shared frameworks: keep if another receipt claims them or any installed Mach-O load command references the install name.

EdenOS has no SIP by design (`Docs/research/security-auth-pam-fde-firewall-architecture.md:25`), so the denylist is uninstaller policy, not a kernel guarantee.

### 3.4 Transaction and rollback

```c
struct ed_jrec { uint32_t magic, len, type, seq; /* payload[len] */ uint32_t crc32; };
enum { J_BEGIN=1, J_HOOK_PRE, J_INTENT, J_DONE, J_RECEIPT_MOVED,
       J_HOOK_POST, J_COMMIT, J_ABORT };
/* J_INTENT payload: src, quarantine_dst, dev, ino */
```

1. `BEGIN` (plan hash), `fcntl(F_FULLFSYNC)`.
2. Run `preuninstall`; non-zero aborts with nothing changed.
3. `bootout` owned launchd jobs.
4. Per item: re-`fstatat`; require the same `(dev, ino, type, size, mtime)` or downgrade to keep. Write and sync `INTENT`; `renameatx_np(..., RENAME_EXCL)` into the same-volume quarantine; write `DONE`. No `unlink` before commit.
5. Remove emptied owned directories deepest first, journaled with mode and owner for recreation.
6. Move receipt and sidecar into quarantine; run `postuninstall` (non-zero is reported, not rolled back, since script effects are irreversible); `COMMIT`.

Recovery (boot, or next `pkgutil` run): no `COMMIT` means rename back in reverse order and re-`bootstrap`; `COMMIT` means finish the Trash hand-off or purge.

Walk paths one component at a time with `openat(O_NOFOLLOW)`; `O_NOFOLLOW_ANY` was not found in `X/bsd/sys/fcntl.h`. `RENAME_EXCL` and `F_FULLFSYNC` are declared; per-filesystem support is unverified. A plan whose `receiptDBGeneration` changed is refused.

**Hooks** are an opt-in EdenOS extension (`Scripts/eden.preuninstall`, `eden.postuninstall`; macOS ignores them). Copy at install, verify SHA-256 before running, install-script argv and environment, 120 s timeout. The preview lists them; `--no-scripts` skips them. Never run a vendor `uninstall` script discovered by name.

### 3.5 Drag-and-drop `.app`: auto-select exact identifiers only

**Identity set**, read before anything moves: `CFBundleIdentifier` of the app and every nested bundle (`Contents/{PlugIns,XPCServices,Helpers,Library/{LoginItems,LaunchServices,SystemExtensions}}`), Team ID and `application-groups` from each code signature, `SMPrivilegedExecutables` keys, embedded launchd plists.

```
evidence: { path, category, kind: exactID|nestedID|containerMetadata|programInsideBundle|
            pkgReceipt|appGroup, class: AUTO|REVIEW|INFO, size, dev, ino, sharedBy:[appID] }
```

| Location (user `~/Library` unless absolute) | AUTO (pre-checked) only if | Otherwise |
|---|---|---|
| `Preferences/<id>.plist`, `ByHost/<id>.<uuid>.plist` | exact ID | not listed |
| `Caches`, `HTTPStorages`, `WebKit`, `Logs`, `Application Scripts`, `Cookies` entries | name is exactly `<id>` | not listed |
| `Saved Application State/<id>.savedState` | exact ID | not listed |
| `Application Support/<id>` | exact ID | folder matching only the app name: REVIEW |
| `Containers/<id>` | directory or container metadata equals an ID in the set | not listed |
| `Group Containers/<gid>` | never AUTO | sole claimant of an entitled group: REVIEW; any other claimant or same-Team app: KEEP |
| `LaunchAgents`, `/Library/{LaunchAgents,LaunchDaemons,PrivilegedHelperTools}` | `Program`, `ProgramArguments[0]` or `BundleProgram` resolves inside the bundle, or label is in `SMPrivilegedExecutables` with matching signer | label prefix only: REVIEW |

Guardrails:
- No substring, prefix or fuzzy matching: `com.foo.App` never matches `com.foo.App2`.
- Reject malformed or single-component IDs and `com.apple.`, `com.eden.`, `org.edenos.` IDs.
- If any other installed copy has the same ID (any volume or user), offer only the bundle.
- Never scan Documents, Desktop, Downloads, Pictures, Movies, Music or cloud folders. Container `Data/` symlinks to user folders: move the link, never the target. Warn if `Data/Documents` holds real files.
- Never touch `/System` or `/Library/Frameworks`.
- A receipt-owned app routes to the receipt plan (3.3) and merges with this one.
- Current user only. System items are offered only if no other user has the app; other homes are never modified.
- System and network extensions are INFO only; use the vendor's deactivation.

**Sequence:** enumerate; preview; quit the app and helpers (match executable path and pidversion, not name; polite terminate, ask before `SIGKILL`); unregister login items; `launchctl bootout gui/<uid>/<label>` or `system/<label>` (exit 113 means already gone, `BSD/sbin/launchd/b14xpc.c:489-536`; never set `disable`); `CFPreferencesAppSynchronize`; move plists to Trash; flush `cfprefsd`; move remaining items; move the bundle last; LaunchServices unregister; commit.

**cfprefsd flush.** Add `CFPREFS_OP_FLUSH_DOMAIN {domain, host, container}`: drop the cache entry without write-back and bump the shared-memory generation, because an external rename does not bump it (`store.c:209-216,520-545`). Do not use `defaults delete`: it destroys data before Trash can preserve it. The daemon takes the home directory from the client (`main.c:101-113`) with no visible credential check, so the new op must authorize by audit token.

**Privileged boundary.** A root XPC service `org.edenos.uninstall` owns system items. It re-derives the plan itself and never accepts paths from a client:

```
plan    {target: pkgid | app path, volume}              -> {planID, items[], generation}
apply   {planID, selected:[index], mode: trash|purge, noScripts, authRef?} -> {txid}
restore {txid}            purge {txid, authRef?}        list {}
```

### 3.6 Trash-first UX

- Add `-[NSFileManager trashItemAtURL:resultingItemURL:error:]` and `-[NSWorkspace recycleURLs:completionHandler:]`. Non-home volumes use `/.Trashes/<uid>/` (convention, unverified). No silent cross-device copy-then-delete.
- One uninstall is one Trash folder, `Uninstalled <App> <timestamp>/`, with `eden-restore.plist {txid, items:[{orig, stored, mode, uid, gid, flags, launchdDomain?, label?}]}`. Restore never overwrites a newer file and re-bootstraps jobs.
- Root-owned items stay in root-only quarantine, referenced by the manifest, so a user cannot alter a LaunchDaemon and have it restored as root. Empty Trash calls `purge {txid}`.
- Atlas: "Uninstall..." context item, and an offer (never automatic) when an app is trashed. Sheet rows show path, size and evidence: AUTO checked, REVIEW unchecked, KEEP greyed with reason. Primary button "Move to Trash". "Delete Permanently..." is secondary, confirms counts and bytes, and has no Return binding.
- Package-only installs (no `.app`) are reachable from the CLI and from the same Atlas sheet.

### 3.7 CLI

```
pkgutil --uninstall <id> [--dry-run] [--plist] [--yes] [--purge] [--remove-modified]
        [--no-scripts] [--ignore-broken-receipt <id>] [--volume <path>]
pkgutil --uninstall-undo <txid>
eden-uninstall plan <App|bundle-id> [--plist] | apply <planID> [--purge --yes] | restore <txid>
```

Without `--yes`, print the preview and prompt; without a TTY, preview only and exit non-zero. This changes current behaviour: `tools/tests/HB-P8-PKG-2-gate.sh:522` calls `--uninstall` with no flags and needs `--yes`. All documented Apple options and output keys are unchanged.

**Compatibility note:** tools such as Homebrew Cask delete listed files themselves and then run `--forget`; they do not get cross-receipt protection, as on macOS.

### 3.8 Failure modes and gates

| Failure | Behaviour |
|---|---|
| Corrupt or missing BOM (any receipt) | Abort before changes |
| Read-only volume | Fail at preflight |
| `uchg` or `EPERM` item | Keep, report, receipt state `partial` |
| Concurrent install | Blocks on `pkg.lock` |
| Power loss | Journal replay |
| App still running | Ask; CLI exits with a distinct code unless `--force` |
| Upgrade dropped files (orphans) | Not solved by uninstall; installer should diff old and new manifests |

Gates: shared file across two packages; case-variant and `/etc` alias sharing; `..` in a crafted BOM; corrupt second receipt; BOM-less package never yields a root-wide BOM; modified config kept; directory swapped for a symlink to Documents mid-run; hardlink pair; `--volume`; kill at every journal step then recover to an identical tree; dry run leaves the tree hash unchanged; `--forget` leaves files; app fixture with decoys (`<id>2`, `<id>.other`, same display name, shared group) where the AUTO set equals a golden list; restore is complete; preferences do not resurrect after reinstall.

## 4. Eden Guard: content filter plus NECP, silent until asked

### 4.1 Interception path

XNU already compiles `content_filter`, NECP, socket filters and pf for both arches `[code]` (`X/config/MASTER.{arm64,arm64.qemu_virt,x86_64}`; built objects under `out/`). Runtime presence of the `com.apple.content-filter` control socket is unverified.

| Criterion | cfil + NECP | `sflt_register` kext | pf | `NEFilterDataProvider` |
|---|---|---|---|---|
| Process identity | pid, effective pid, audit token | socket fields only | none | via audit token |
| Hold pending a verdict | native | no | no | native (sits on cfil) |
| UDP per destination | built in | hand-built | stateful, not per app | built in |
| Exists in EdenOS | kernel: yes | KPI yes, no kext | kernel: yes, no tools | planned `P8-VPN-3` |
| Off cost | stock branches | none if unloaded | none if disabled | n/a |

**Decision: `eden-guardd` speaks the cfil control protocol directly and installs an NECP session.** `[design]`
- `sflt` is rejected: returning `EJUSTRETURN` from `sf_connect_out` makes `connect` report success and `pru_connect` never runs (`X/bsd/kern/uipc_socket.c:1744-1757`); sleeping there stalls non-blocking clients. The KPI is also deprecated (`kpi_socketfilter.h:58-63`).
- pf has no process identity. It remains an optional global anchor, never per-app.
- `NEFilterDataProvider` is the public API for third-party filters (`P8-VPN-3`). It takes its own NECP filter unit; cfil supports stacked filters (`content_filter.c:2660-2690`).

**Boundary.** Kernel: hold, pass or drop per flow. Daemon (root): identity, rules, verdicts, logs. UI (console user): prompts and editing over XPC.

**Enable:** connect the control socket; `setsockopt(CFIL_OPT_NECP_CONTROL_UNIT)`; `necp_session_open`; add a high-order PASS for the daemon, then `ALL_INTERFACES -> SOCKET_FILTER(unit)`; apply.
**Disable:** close the NECP session first (no new attaches), then the control socket (held flows pass).
**Off:** no daemon, session or socket. TCP attach exits on a zero filter unit or `cfil_active_count == 0` (`content_filter.c:2838-2885`). The guarantee is "no hooks beyond stock XNU", not literally zero instructions.

**Flows.** TCP: attach at `connect`/`connectx`/accept; `soisconnected()` waits for the verdict. UDP (including QUIC): per-destination flows, data held, dropped flows return `EPIPE`; connection migration raises a new prompt-eligible flow. DNS: ordinary flows from mDNSResponder (4.4). Dropped TCP sockets are made defunct (`content_filter.c:4595-4640`); the errno an app observes is untraced.

### 4.2 Kernel patch list (tracked under `tools/xnu/patches/`)

| # | Gap `[code]` | Patch `[design]` |
|---|---|---|
| K1 | SYN is sent before the verdict (correction 7) | When a flow is pending, skip the initial `tcp_output` and do not arm the SYN timer; send from `cfil_sock_received_verdict`; on drop send nothing. Cover IPv4, IPv6, connectx |
| K2 | TFO initial data is unfiltered (`content_filter.c:591,4909`) | While a filter is active, disable TFO and preconnect data |
| K3 | cfil attaches only to INET TCP/UDP and skips MPTCP subflows (`content_filter.c:2835-2843`); `mptcp_enable` defaults to 1 | **Decided for v1:** set `net.inet.mptcp.enable=0` while Guard is active (restoring the prior value on disable) **and** refuse `PF_MULTIPATH` socket creation (`mptcp_usr_attach` returning `EPROTONOSUPPORT`) while a content filter is active; no subflow-layer patch |
| K4 | Audit token is looked up by pid at event dispatch (`content_filter.c:3135-3300`) | Append `e_upid` and pidversion to the attach event; readers honor `cfm_len` |
| K5 | A hung agent stalls flows indefinitely | Optional per-unit verdict timeout |

**K3 note `[code]`, untested.** `net.inet.mptcp.enable=0` alone only gates MPTCP options on the wire (`netinet/tcp_output.c:330,1535`, `mptcp_opt.c:347`), not `socket(PF_MULTIPATH)` creation, so a multipath socket would still connect as plain TCP over a subflow that cfil skips. Refusing `PF_MULTIPATH` attach (`mptcp_usr_attach` -> `EPROTONOSUPPORT`) while `cfil_active_count > 0` closes the bypass without touching the subflow layer; the `7g` gate must verify that `NSURLSession` and multipath callers fall back cleanly to regular TCP. Connections opened before enable still stay unfiltered.

Attach also fails open if unit attach fails (`content_filter.c:2886-2891`); strict mode needs that changed.

**Documented bypasses:** sockets connected before enable (list and offer to close); `SOF1_CONTENT_FILTER_SKIP`; loopback (`net.necp.pass_loopback=1`), so a local proxy launders traffic; root use of BPF or raw sockets; kernel-originated NFS/SMB; VPN and proxy helpers; fd passing (the verdict is made at attach). ICMP and raw coverage must be tested.

### 4.3 Attribution

```
identity { pid, pidversion, uid, euid,
           exec_path (canonical), bundle_id?, cdhash?, file_sha256? }
hash cache key: (fsid, inode, size, mtime_ns, ctime_ns)
```

1. Take pid and pidversion from the audit token (`val[5]`, `val[7]`; pidversion is a global fork counter, `X/bsd/kern/kern_fork.c:1247`).
2. Check pidversion through `PROC_PIDUNIQIDENTIFIERINFO`, resolve `proc_pidpath` and `csops_audittoken`, check pidversion again. Gone or mismatched means unknown, never a cached identity.
3. Match on canonical path, plus bundle root for `.app`. Bundle ID alone is spoofable and is never the sole key. Optional hash pin: mismatch downgrades to Ask.
4. Delegated sockets (`SO_DELEGATED`, privileged): subject is the effective process. If the delegator is not an allowlisted system daemon, both identities must be allowed.
5. Interpreters are identified as the interpreter; argv and parent app are display context only.

No notarization or designated-requirement gating (`security-auth-pam-fde-firewall-architecture.md:268-284`).

### 4.4 Domain names

The filter sees addresses. Patch mDNSResponder (in tree, Apache-2.0) to publish `{client audit token, qname, cname chain, answers, ttl}` to the daemon, which keeps `IP -> names` until `max(ttl, 60 s)`. Prefer the same app's entry. An ambiguous CDN address never matches a domain **allow** unless unique for that app or confirmed by SNI. SNI is peeked from the first outbound bytes; it is app-controlled, so it may narrow a deny but not widen an allow. DoH, DoT and hardcoded IPs show the address only; never match on reverse DNS. The daemon performs no lookups while a flow is pending.

### 4.5 Rules

Store: `/var/db/edenguard/rules.plist`, root:wheel 0600, atomic replace, `schema` field.

```c
typedef struct {
  uint8_t  uuid[16];
  uint8_t  action;       /* 1 allow, 2 deny, 3 ask */
  uint8_t  app_match;    /* any | exec_path | bundle | path+sha256 */
  uint8_t  remote_match; /* any | host | domain_suffix | cidr4 | cidr6 |
                            class(loopback|linklocal|lan|multicast) */
  uint8_t  proto;        /* 0 any, 6 tcp, 17 udp */
  uint16_t port_lo, port_hi;  /* host order; 0,0 = any */
  uint8_t  lifetime;     /* once | process(pid,pidversion) | session(boot,uid) |
                            until(ts) | permanent */
  uint8_t  origin;       /* user | builtin | imported */
  uint32_t uid;          /* UINT32_MAX = all users, admin authorization */
  uint64_t created_ns, expires_ns;
} eg_rule_t;             /* path, bundle id, host, address/prefix stored alongside */
```

**Precedence:** built-in safety rules; specific app over any app; exact host/IP over longer suffix or prefix over class over any; specific port over range over any; protocol; deny wins ties; otherwise mode default. IPv4-mapped IPv6 is normalized before matching.

**Modes:** Silent-Allow with log (default on first enable), Alert (second explicit opt-in), Silent-Deny.

**Safety allows** (visible, bound to system-volume executable paths): loopback; `eden-guardd`; mDNSResponder on 53, 853, 5353; DHCP (67/68, 546/547); NTP (123); link-local and ND. "Allow local network" defaults on: RFC 1918, `fc00::/7`, `fe80::/10`, multicast, checked against interface prefixes. Apps doing their own DNS are subject to rules.

**Lockout recovery:** `edenguardctl disable` (console root or sudo); safe mode or boot-arg `eden_guard=0` skips the daemon; "Disable for 5 minutes"; strict mode never applies to loopback, DHCP or the local console; enabling during an SSH session requires confirmation within 60 s or reverts.

### 4.6 Control protocol

Kernel to daemon: stock `cfil_msg_*` (`X/bsd/net/content_filter.h:146-213`, `PRIVATE`), plus the K4 extension. Loop: `SOCKET_ATTACHED` -> identify -> evaluate -> `CFM_OP_DATA_UPDATE` with maximum pass offsets, or `CFM_OP_DROP`; Ask sends no verdict yet.

Daemon to UI, XPC service `org.edenos.guard`, dictionaries with `v:uint64`, `type:string`:

```
prompt   {flow_id, nonce:data16, app:{pid,pidversion,uid,path,bundle_id?,sha256?,via_path?},
          remote:{addr:data4|16, port, host?, sni?, host_confidence}, proto, deadline_ms}
verdict  {flow_id, nonce, action, remote_scope, port_scope, lifetime, duration_s?}
rules.list | rules.put | rules.delete {rule, auth_ref?}
mode.get | mode.set {enabled, mode, strict, allow_lan}
monitor.subscribe {since_seq}
event    {seq, ts, app, remote, proto, verdict, rule_uuid?, bytes_in, bytes_out}
status   {active, filter_unit, held_flows, drops, last_error}
```

Coalesce prompts per (app, host, port); one answer releases all matching flows. Cap held flows at 64 per app, then apply the default.

### 4.7 UI (Harmony)

- System Settings Firewall pane: toggle OFF, mode, rules, per-app connection list with "new since last review". No map or GeoIP.
- Optional menu extra, off by default.
- Alert mode: non-modal card that never steals focus, one per app with a queue count; Allow or Deny with lifetime once, until quit, or permanent; no re-prompt after deny. On first switching to Alert, review the last 24 h of observed traffic to avoid a prompt storm.
- Logs local, ring buffer with a retention setting. No blocklist downloads.

Little Snitch's public docs likewise recommend starting in a silent mode ([operation modes](https://help.obdev.at/littlesnitch6/concepts-opmodes)).

### 4.8 Failure and tamper

| Event | Default | Strict (opt-in) |
|---|---|---|
| Daemon crash | cfil passes held flows and NECP policy vanishes (`content_filter.c:1319-1450`, `necp.c:658-668`). launchd restarts; UI shows "not protecting" | Needs a separate NECP holder installing DROP, or a kernel drop-on-disconnect patch |
| Daemon hung | Internal watchdog aborts, releasing flows | Same, then drop |
| No UI or console user | Apply silent default, log | Deny, log |
| Unanswered prompt | Resolve to mode default after about 25 s; do not persist | Deny once |
| Early boot | Unprotected until daemon is up | Early NECP job |

An Apple engineer reports that macOS drops unresolved `NEFilterDataProvider` flows on provider crash ([forum](https://developer.apple.com/forums/thread/850772)); the XNU disconnect path above passes them. State fail-open in the UI and docs.

Mutations go only through XPC with peer audit token and an authorization right (`org.edenos.guard.manage`) for permanent or all-user rules. Prompt replies are accepted only from the console user's signed-in agent with the nonce; reject synthetic clicks if WindowServer can mark them. **Root malware can always disable the firewall.**

### 4.9 Arch and gates

Scalar C/Objective-C, no SIMD, no kext. Both targets are little-endian LP64: ports and addresses arrive in network order; `memcpy` messages out of the receive buffer and honor `cfm_len`. pflog is absent from arm64 configs (affects only pf logging). Whether the arm64 kernel is PAC-enabled is unchecked.

Gates: off state shows no filter and unchanged throughput; TCP4/6 allow and deny with a packet capture proving no SYN on deny; connected and unconnected UDP; connectx with TFO; MPTCP (`PF_MULTIPATH` connect with the sysctl at 0, which must be shown filtered or refused; prior value restored on disable); NSURLSession unchanged when allowed; daemon killed mid-hold; pid-reuse stress; loopback, DHCP and DNS survive Silent-Deny; lockout recovery. Scale timeouts for TCG.

## 5. Menu Bar Shelf: repair status items before adding overflow

### 5.1 Current state `[code]`

- SystemUIServer draws all items into a fixed 540 pt strip (SUI:57-58,3382-3421); overflow `break`s (SUI:1721). Cap 16 items system-wide, 48-byte titles (`StatusBarIPC.h:27-28`). The menu bar damage band is hard-coded to 480/960 px (SKY:856,2362,2506).
- `button.window` is nil; only basic ADD/UPDATE are sent, so images never reach the server; `popUpStatusItemMenu:` is empty (`NSStatusItem.m:496`); length and visibility do not sync.
- `setImage:` calls `[self _update]`, for which no definition was found (probable runtime exception; unverified).
- Right click only dismisses menus; `ITEM_CLICKED` carries no button or modifiers (SUI:3074-3083).
- `UPDATE`/`REMOVE` match by sequential `item_id` with no sender check, and `pid` comes from the message body (SUI:2544-2729).
- `NSPopover` without a positioning window falls back to a fixed (120,120) rect (`NSPopover.m:208-227`).

### 5.2 Phase 0: ABI repair

1. One `NSStatusBarWindow` per item (borderless, level 25, never key). It is not composited itself: the button renders to an IOSurface sent with the update; SystemUIServer draws it. `frame`, `screen`, `windowNumber` are valid.
2. Implement `_update`, `popUpStatusItemMenu:`, synced `setLength:`/`setVisible:`/`setEnabled:`, variable (-1) and square (-2) lengths, `sendActionOn:`.
3. The client synthesizes an `NSEvent` on the status window so `NSApp.currentEvent` distinguishes right and control click; a `menu` opens, otherwise target/action follows the mask.
4. Enlarge the 256-byte receive buffer before adding larger messages (an oversize message ends the callback thread). Watch the server port for death and re-register.
5. Take pid/uid from the audit trailer; reject update/remove from non-owners.

### 5.3 Wire additions

IDs 62011-62015 were not found in current headers. All structs fixed-width with `_Static_assert` on size and offsets for both arches.

```c
#define SUI_MSG_REGISTER_ITEM2  62011  /* client -> server */
#define SUI_MSG_LAYOUT_CHANGED  62012  /* server -> client */
#define SUI_MSG_ITEM_EVENT      62013  /* server -> client */
#define SUI_MSG_SET_ITEM_PROPS  62014  /* client -> server */
#define SUI_MSG_SHELF_CONTROL   62015  /* settings -> server: query, hide, reorder */

enum { SUI_PLACE_BAR, SUI_PLACE_OVERFLOW, SUI_PLACE_SHELF_OPEN,
       SUI_PLACE_USER_HIDDEN, SUI_PLACE_REMOVED };

typedef struct {
  uint32_t item_id, placement, layout_gen, display_id;
  int32_t  x, y, w, h;            /* top-left global points */
  float    preferred_position;    /* points from right edge */
} sui_item_layout_t;

typedef struct {
  mach_msg_header_t header; mach_msg_body_t body;
  mach_msg_port_descriptor_t callback_port;
  float length, preferred_position;          /* < 0 = none */
  uint32_t visible, behavior, icon_surface_id, flags;
  char autosave_name[64], title[SUI_TITLE_MAX], tooltip[96];
} sui_msg_register2_t;

typedef struct {
  mach_msg_header_t header;
  sui_item_layout_t layout;                  /* frame travels with the event */
  uint32_t event_type, modifiers, click_count;
  int32_t  screen_x, screen_y;
  uint64_t timestamp_ns;
} sui_msg_item_event_t;
```

Clients apply a layout only if `layout_gen` is newer, then post `NSWindowDidMoveNotification`. Existing 62001-62010 messages and the 16-entry query reply remain; `SHELF_CONTROL` pages beyond 16.

### 5.4 Layout and behaviour

1. Per display: right bound is left of system extras (never hidden); left bound is the end of app menu titles plus a gap, or the right auxiliary area beside a notch.
2. Order by `preferred_position` from the right; new items go leftmost.
3. Fill; if items remain, reserve a chevron (about 22 pt) and mark the rest `OVERFLOW`. Never drop.
4. Size the surface and damage band dynamically. Relayout on app switch, scale or mode change, add, remove or resize; debounce 100 ms. Raise caps to 128 total, 16 per process.

**Shelf:** popover-level server window under the bar, right-aligned to the chevron, wrapping rows; closes on Esc, outside click or after the item's menu. Only overflow happens by default; user hiding is opt-in.

**Frames and visibility.** `isVisible` stays `YES` for space-induced hiding ([Apple](https://developer.apple.com/documentation/appkit/nsstatusitem/isvisible)). While hidden, report the chevron's rect with the item's width; never push items off screen, which breaks apps that anchor panels from `button.window.frame`. On opening the shelf, push the new frame **before** delivering any event. An app-initiated popover on a hidden item anchors at the chevron. Menus open below the item, clamped to the screen. These hidden-frame values are a design choice; macOS values are undocumented.

**Reorder and removal.** Command-drag within bar and shelf. The client, never SystemUIServer, writes its own defaults: `NSStatusItem Preferred Position <autosaveName>` (key form from a [user report](https://github.com/Mortennn/Dozer/issues/69)) and a visibility key (name unverified). Default names `Item-0`, `Item-1`, ... Drag-off requires `RemovalAllowed` (set `visible = NO` with KVO; honor `TerminationOnRemoval`).

**Failures.** Dead name: reap, relayout, close its slot or menu. All server sends use timeouts (about 100 ms). SystemUIServer restart: clients re-register. Full-screen autohide keeps revealed frames. v1 multi-display: the frame follows the display with the active menu bar.

**Gates:** unmodified-ABI probe (`button.window != nil`, on-screen frame, `isVisible` unchanged when overflowed); 40 items; left vs right click; popover anchor within 2 pt; kill client; restart server; foreign update rejected; host comparison of defaults keys.

## 6. Keep on Top: a compositor band that never changes `level`

### 6.1 Prerequisite: fix the level constants

```objc
NSNormalWindowLevel = 0,       NSFloatingWindowLevel = 3,
NSSubmenuWindowLevel = 3,      NSTornOffMenuWindowLevel = 3,
NSModalPanelWindowLevel = 8,   NSMainMenuWindowLevel = 24,
NSStatusWindowLevel = 25,      NSPopUpMenuWindowLevel = 101,
NSScreenSaverWindowLevel = 1000
```

Today unmodified binaries pass 0 while EdenOS-built windows sit at 4, so EdenOS windows cover them. `_level` goes raw to the server (`NSWindow.m:303,3508`). Rebuild all AppKit consumers and audit server thresholds (`level >= 20`, `>= 25`, SKY:665,901,1893,2552) and the menu bar at level 26.

### 6.2 Ordering

Add `bool pinned, fs_suspended` to `struct swin` (SKY:156-190). One comparator replaces the five copies (SKY:361,869,905,1397,3658):

```c
static int swin_band(const struct swin *root) {
    return root->pinned && !root->fs_suspended &&
           root->level >= 0 && root->level < 3;
}
/* draw and hit order: (level, band, z_order). Children use
   max(child->level, root->level) and the root's band. */
```

Result: normal < pinned normal < floating 3 < modal 8 < dock 20 < menu 24 < status 25 < popup 101 < shield. **Focus selection keeps `(level, z_order)`**; a biased key would hand focus to the pinned window after every close. Pinned windows keep MRU order among themselves.

| Case | Behaviour |
|---|---|
| Level >= 3 | Pin disabled; a later app level change keeps the flag, inactive |
| Child, drawer, sheet | Inherits root band; needs `P8-WM-1` `parent_wid` (sheets have no server link today) |
| Level-0 modal or open panel from the focused app overlapping a pinned window | Lift dialog into band 1 above it until closed; needs an AppKit modal hint |
| Menus, popovers, alerts, Dock | Above, once 6.1 lands |
| Minimize, hide | Flag retained |
| Window release or client death | Flag discarded |
| Spaces | Follows the window's Space. "All Spaces" is a separate server-side bit; `collectionBehavior` unchanged |
| Full-screen Space | Pinned windows from other Spaces are not shown. A pinned window going full screen or tiled is suspended, then restored |
| Overview / show desktop | Laid out normally with a pin badge |
| Screen lock | Shield above; shortcut blocked |

### 6.3 Entry points, wire, authorization

- Window menu "Keep on Top" with checkmark, from AppKit and from the SystemUIServer-rendered menu (covers non-AppKit apps).
- Right-click on the server-recognized titlebar band; a small pin glyph only while pinned. No permanent button (would change `standardWindowButton:` geometry).
- Rebindable shortcut, default Control+Option+Command+T, handled server-side and registered through the `P8-WM-3` registry for conflicts.

```c
#define CA_MSG_WIN_SET_PINNED  50170   /* unused in current headers; outside WM spec range */
#define CA_NOTIFY_PIN_CHANGED  50331
typedef struct { mach_msg_header_t header;
  uint32_t wid, op /* off,on,toggle,query */, source /* titlebar,hotkey,menu,socket */;
} ca_msg_win_set_pinned_req_t;
/* reply: status {OK, BADWID, DENIED, INELIGIBLE}, pinned, effective */
```

Accept only from server input paths, the owning connection, SystemUIServer (by audit token), or the opt-in 0600 WM socket. Also add the missing ownership check to `handle_win_set_attrs` (SKY:1866-1935).

`-[NSWindow level]`, `CGSGetWindowLevel` and `kCGWindowLayer` return the app's value. A cross-process window list returns effective front-to-back order and should carry focus and owner pid, since "first layer-0 window" may no longer be the focused one. Today `CGWindowListCopyWindowInfo` is process-local (`Frameworks/SkyLight/SkyLight.c:597-611`); the global list is `P8-WM-1` work. State is runtime-only in v1.

**Arch:** integer comparisons only. **Gates:** order plus pixel probes for click-another-window, menu, popover, alert, Dock, focus after close, sheet movement, full-screen suspend/restore, unchanged reported level, foreign request denied.

## 7. LCD smoothing: opaque 1x destinations only

### 7.1 Placement

Implement in `Frameworks/Onyx2D/O2Context_builtin.m` and `O2GraphicsState`; CoreText reaches it through `CGContextShowGlyphs*` (`CTFont.m:1182`, `CTLine.m:1230`). Leave the AppKit atlas grayscale: adding LCD there has no visible effect for FreeType fonts.

Keep **Harmony** (current build). It supports geometry in RGB order with fixed offsets `{-21,0},{0,0},{21,0}` ([FreeType LCD reference](https://freetype.org/freetype2/docs/reference/ft2-lcd_rendering.html)). A visual A/B against the ClearType-style filter is advisable before freezing; switching loses `SetLcdGeometry`.

- **BGR/VBGR:** swap coverage channels 0 and 2 at blit time. Never call `FT_Library_SetLcdGeometry`: the library handle is shared and cached glyphs would go stale.
- **LCD bitmap:** width `3*w` bytes, pitch padded to 4; pixel at `buf + y*pitch + 3*x`.
- **LCD_V:** rows `3*h`; channels at `buf + 3*y*pitch + x`, `+pitch`, `+2*pitch`. Reading the rasterizer, row 0 = R is VRGB; confirm with a hairline golden test.
- Clip using logical dimensions. `bitmap_left/top` already include filter padding.

### 7.2 Eligibility (all required, else grayscale)

1. Global opt-in on; effective geometry RGB, BGR, VRGB or VBGR; effective scale exactly 1.0; no fractional scaling or scaled VM window.
2. `shouldAntialias`, `allowsFontSmoothing`, `shouldSmoothFonts`, style != 0.
3. Context is a window backing store to which AppKit assigned a geometry (new private property, default None). Bitmap, PDF, print, image and layer contexts stay None.
4. Fast path: fill, normal blend, axis-aligned positive scale, not color or MONO.
5. Not inside a transparency layer.
6. Per pixel: destination alpha 255.

Surfaces are BGRA premultiplied with one alpha, and SkyLight composites with one `sa` per pixel (`CARenderServerCore.c:1116-1140`), so per-channel coverage cannot survive translucency. For `d.a < 255`, use `cov = (cov_r + cov_g + cov_b + 1) / 3` in the existing grayscale branch. For runs known translucent (non-opaque window, vibrancy, persistent `alphaValue < 1`), request the grayscale key up front. `SetFontSmoothingBackgroundColor` sets polarity only; it never permits LCD on transparency. Menus, sidebars and vibrant surfaces therefore stay mostly grayscale.

Transient fades, window animations, overview thumbnails, screenshots and recordings carry the baked fringes. This is inherent; document it.

### 7.3 Blend math

Existing convention: gamma 2.0 linearization (not the IEC sRGB curve), 12-bit linear, `div255(x) = (x + 127) / 255`.

```
effA = fgA * mask / 255
pol  = lum(fg) > lum(dst)              /* once per pixel; lum = (54R+183G+19B)/256 */
for c in {R,G,B}:
    a_c = div255(covLUT_LCD[pol][style][cov_c] * effA)
    L_c = div255(fgLin12_c * a_c + srgb8ToLin12[d_c] * (255 - a_c))
    out_c = lin12ToSrgb8[L_c]
out_a = 255
if (a_R | a_G | a_B) == 0: leave pixel untouched
```

Tables: 256 x u16, 4096 x u8, 2 x 4 x 256 x u8. `kBetaLCD[2][4]` starts from the grayscale betas and LCD stem darkening may need a smaller horizontal factor; both are **untuned**. Check the generated tables in, or gate on a table hash, so both arches agree.

### 7.4 Geometry and settings

Precedence: per-display override; else scale != 1 means None; else a DisplayID or VESA Display Device Data Block layout may **pre-select** the picker; else unknown, and the user chooses from a visual test pattern. Never auto-enable. Field encodings must come from the VESA document, which was not read.

- **OLED:** no reliable EDID signal established. Warn in Settings; treat non-stripe layouts (PenTile, triangular, WRGB) as grayscale ([background](https://pcmonitors.info/articles/qd-oled-and-woled-fringing-issues/)).
- **Rotation:** v1 sets None unless overridden. `SLDisplayRotation` is a stub returning 0. Later mapping from panel RGB: 0 RGB, 90 VRGB, 180 BGR, 270 VBGR (define the sign when rotation exists).
- EdenOS has no DRM/KMS; `IOVirtIOGPU` fetches EDID for scanout 0 only. v1 needs no `libdisplay-info`.
- Publish IOKit `DisplaySubPixelLayout` 1/2 only for stripe RGB/BGR, else 0.
- Storage, per user and host: `org.edenos.fontrendering { LCDSmoothing: NO, DisplayOverrides: { "<vendor>-<product>-<serial>": {Layout} } }`; fall back to connector index for missing or duplicate serials; not `CGDirectDisplayID`.
- Honor `AppleFontSmoothing` 0-3 as strength only and `CGFontRenderingFontSmoothingDisabled` as off ([community reference](https://eclecticlight.co/2019/08/15/global-defaults-in-macos-mojave/)); neither enables LCD.
- UI label: "LCD text smoothing (standard-resolution displays)".
- On any geometry change, post a distributed notification, update context properties and mark views for redisplay; a window straddling unlike displays renders grayscale.

**Default scale (decided, 2026-12-21; owned by `P8-DIFF-2`).** Replaces the resolution-only rule in `compute_default_scale` (`CARenderServerCore.c:432-439`):

```
if EDID physical size is valid:  ppi = hypot(w_px, h_px) / (hypot(w_mm, h_mm) / 25.4)
                                 scale = ppi >= 150 ? 2 : 1
else:                            current resolution heuristic   /* e.g. QEMU virtual displays */
```

Valid `[design]`: both dimensions nonzero (preferred detailed timing, else the base block's cm fields, both nonzero); implausible values (PPI under 50 or over 600) count as invalid. An explicit user scale still wins. Using 150 PPI keeps 27" 4K panels (163 PPI) at readable 2x while putting 24"/27" 1440p panels (109–122 PPI) at 1x.

| Panel | PPI | Scale |
|---|---|---|
| 27" 2560x1440 | 109 | 1x (was 2x) |
| 24" 2560x1440 | 122 | 1x (was 2x) |
| 27" 3840x2160 | 163 | 2x |
| 24" 3840x2160 | 184 | 2x |
| 14" 2560x1440 | 210 | 2x |
| 27" 5120x2880 | 218 | 2x |

`P8-DIFF-2` gate: each row from a synthetic EDID, plus the invalid-size fallback.

### 7.5 Cache budget

- Key stays 24 bytes: `raster_flags` bits 5-6 = `lcd_mode {gray, LCD, LCD_V}` (`O2Context_builtin.m:650-660`). BGR is not in the key.
- Add an LCD byte sub-counter capped at **4 MiB inside** the 32 MiB Onyx2D cache, with LRU eviction and memory-pressure purge. Over about 48 px use grayscale. The `P8-PERF-3` atlas is untouched.
- Estimate, not measured: a 7x9 glyph grows from 63 B to 252 B. At 8 phases, 95 ASCII glyphs are 760 entries, about 192 KB per size. The 4096-slot limit binds near 1 MiB for small glyphs.
- Keep 8 horizontal phases (the key comment says quarter-pixel; the code uses eighths). Check `O2GlyphSnapshot.inlineBuf` for added heap fallbacks.

### 7.6 SIMD

Table lookups stay scalar; vectorize the 8-pixel multiply-add per channel. Unaligned loads; chunks with all-zero coverage are skipped; translucent pixels and tails are scalar. A scratch C test (outside the repo, `arm64` host) checked `(x+127) * 0x80808081 >> 39 == (x+127)/255` over the needed range; the NEON kernel matched scalar on random vectors; the SSE2 kernel was compiled but **not executed**. The `(t+(t>>8)+(t>>16))>>8` shortcut is inexact here.

```c
/* NEON */
static inline uint16x4_t div255r(uint32x4_t x){
  uint32x4_t y = vaddq_u32(x, vdupq_n_u32(127));
  uint64x2_t l = vmull_n_u32(vget_low_u32(y),  0x80808081u),
             h = vmull_n_u32(vget_high_u32(y), 0x80808081u);
  uint32x4_t q = vcombine_u32(vshrn_n_u64(l,32), vshrn_n_u64(h,32));
  return vmovn_u32(vshrq_n_u32(q,7));
}
static void mix(uint16_t o[8], uint16_t fg, const uint16_t bg[8], const uint16_t ca[8]){
  uint16x8_t a = vld1q_u16(ca), b = vld1q_u16(bg), inv = vsubq_u16(vdupq_n_u16(255), a);
  uint32x4_t lo = vmlal_u16(vmull_n_u16(vget_low_u16(a),fg),  vget_low_u16(b),  vget_low_u16(inv));
  uint32x4_t hi = vmlal_u16(vmull_n_u16(vget_high_u16(a),fg), vget_high_u16(b), vget_high_u16(inv));
  vst1q_u16(o, vcombine_u16(div255r(lo), div255r(hi)));
}
/* SSE2 */
static inline __m128i div255r(__m128i x){
  const __m128i m = _mm_set1_epi32((int)0x80808081u);
  __m128i y = _mm_add_epi32(x, _mm_set1_epi32(127));
  __m128i e = _mm_srli_epi64(_mm_mul_epu32(y, m), 39);
  __m128i o = _mm_srli_epi64(_mm_mul_epu32(_mm_srli_epi64(y,32), m), 39);
  return _mm_or_si128(e, _mm_slli_epi64(o, 32));
}
static void mix(uint16_t o[8], uint16_t fg, const uint16_t bg[8], const uint16_t ca[8]){
  __m128i a = _mm_loadu_si128((const __m128i*)ca), b = _mm_loadu_si128((const __m128i*)bg);
  __m128i inv = _mm_sub_epi16(_mm_set1_epi16(255), a), f = _mm_set1_epi16((short)fg);
  __m128i lo = _mm_madd_epi16(_mm_unpacklo_epi16(f,b), _mm_unpacklo_epi16(a,inv));
  __m128i hi = _mm_madd_epi16(_mm_unpackhi_epi16(f,b), _mm_unpackhi_epi16(a,inv));
  _mm_storeu_si128((__m128i*)o, _mm_packs_epi32(div255r(lo), div255r(hi)));
}
```

Measure before shipping SIMD; scalar may meet the frame budget.

**Gates:** default off is byte-identical to the current golden; opt-in opaque 1x shows R != B on vertical edges; BGR equals channel-swapped RGB for gray colors; VRGB row test; translucent, layer, bitmap, 2x and rotated cases give R == G == B for gray text; smoothing disabled by API gives grayscale; advances unchanged; LCD bytes <= 4 MiB and warm hit rate >= 95%; arm64 and amd64 hashes equal; no AVX, SSSE3 or SSE4 in the LCD object; 1x Light and Dark screenshots reviewed (not only 2x). macOS since 10.14 is not expected to produce LCD output, so host comparison covers API state and grayscale; LCD pixels are an enumerated EdenOS difference.

## 8. Roadmap: one `P8-DIFF-7` family, safety fixes first

None of the four features is in `P8-DIFF-1..6` (`ROADMAP.md:607-614`). Add a seventh item with lettered sub-items. It is a family for numbering only; each letter is an independently gated ticket.

| Order | ID | Owned paths | Gate (`tools/tests/`) | Depends on | Serialize with |
|---|---|---|---|---|---|
| 1 | **7a** Receipt safety (3.2) | `PrivateFrameworks/PackageKit/**`, `BSD/usr.sbin/pkgutil/**`, one-line edit to `HB-P8-PKG-2-gate.sh` | `HB-P8-DIFF-7a-receipt-safety-gate.sh` | `P8-PKG-2` | `P8-PKG-3` |
| 1 | **7b** Window levels (6.1) | `Frameworks/AppKit/NSWindow.{h,m}`, threshold audit in SKY | `HB-P8-DIFF-7b-window-levels-gate.sh` | none | `P8-WM-1` (assign to its owner if open) |
| 2 | **7c** Uninstall | new `PrivateFrameworks/AppFootprint/**`, `Services/uninstalld/**`, `BSD/usr.bin/eden-uninstall/**`, `CoreServices/Filer/{FLUninstall*,FLFileOps.*}`, `CoreServices/cfprefsd/**`, trash APIs in Foundation and `NSWorkspace` | `HB-P8-DIFF-7c-uninstall-gate.sh` | 7a, `P8-SEC-3`, `P8-APP-2`, `P8-HARM-4` | `P8-DIFF-3` (Atlas), `P8-WM-4` |
| 3 | **7d** Menu Bar Shelf | `CoreServices/SystemUIServer/{SystemUIServer.m,StatusBarIPC.h}`, `Frameworks/AppKit/{NSStatusBar,NSStatusItem,NSStatusBarWindow}.{h,m}`, `NSScreen`, damage band in SKY | `HB-P8-DIFF-7d-menubar-shelf-gate.sh` | 7b, `P8-WM-1` | `P8-DIFF-1`, 7e |
| 4 | **7e** Keep on Top | `CoreServices/SkyLightServer/{SkyLightServer.c,CARenderProto.h,SLChromeRender.c}`, Window menu hook in `NSApplication.m` | `HB-P8-DIFF-7e-keep-on-top-gate.sh` | 7b, `P8-WM-1..3` | `P8-DIFF-2`, `P8-WM-4`, 7d |
| 5 | **7f** LCD smoothing | `Frameworks/Onyx2D/{O2Context_builtin.*,O2GraphicsState.*}`, private hook in CoreGraphics and `NSWindow`, `CoreServices/SystemSettings/SSFontSmoothing*` | `HB-P8-DIFF-7f-lcd-text-gate.sh` | `P8-DIFF-2` (including the PPI scale rule), `P8-PERF-3`, `P8-UX-2` | 7b, 7e |
| 6 | **7g** Eden Guard | `Services/eden-guardd/**`, `BSD/usr.sbin/edenguardctl/**`, XNU patches, mDNSResponder hook, `CoreServices/SystemSettings/SSGuardPane.*`, `CoreServices/SystemUIServer/Guard*` | `HB-P8-DIFF-7g-guard-gate.sh` | `P8-SEC-5`, `P8-SEC-3`, `P8-APP-2`, `P8-HARM-4` | `P8-SEC-6`, `P8-VPN-3/4`, 7d |

Shared registration files (`SSAppController.m`, `SystemUIServer.m`, `SkyLightServer.c`) take one owner at a time; `P8-PERF-3` and `P8-VPN-4` also list some of them. Current slot ownership and completion state were not audited.

**Gate policy.**
- `AGENTS.md` says "Build and test arm64 only" unless authorized. **Owner authorization (2026-12-21), for 7a..7g:**

| Tickets | `arm64` | `amd64` |
|---|---|---|
| 7a..7g | HVF gate | cross-compile plus static and unit checks |
| 7f, 7g | HVF gate | also a **TCG guest boot** (unrun SSE2 blend; XNU cfil/NECP patches) |
| 7a..7e | HVF gate | TCG boot deferred to a milestone sweep |

  The x86_64 boot shim also requires `fleet/x86-boot-allowed`; the coordinator creates it for the 7f and 7g runs.
- `AGENTS.md` also requires each probe to run on the macOS host first and match per check in the guest, with host output committed. EdenOS-only features (uninstall engine, Guard, pin, shelf UI, LCD pixels) are compared where the host has equivalent behaviour (receipts, `NSStatusItem`, window levels, CoreText API state); other differences are listed with reasons.
- Each gate: `FAILS=0` on every arch run listed above, structure layouts `_Static_assert`ed, parsers (BOM, plist, filter messages) fuzzed, UI reviewed from screenshots. A deferred `amd64` boot is recorded as pending, not passed.

## 9. Open and unverified

| Area | Item |
|---|---|
| All | Nothing built or booted. Defects in 3.2 and 5.1 are from reading code and need reproducing tests |
| Uninstall | Hostile-BOM safety of `libbom` and `PKPayloadStreamer`; container metadata support; entitlement extraction in guest; filesystem support for the rename and sync flags; default case sensitivity; Apple's error strings and exit codes |
| Guard | Runtime availability of cfil; errno on drop; NECP evaluation for unbound sockets; ICMP/raw coverage; per-send overhead after a pass verdict; byte counters (`CFM_OP_STATS`); whether NSURLSession delegates; multipath caller fallback on `EPROTONOSUPPORT` (K3); code-signing state (cdhash may be empty); mDNSResponder hook points; K1 feasibility |
| Shelf | `_update` failure; macOS hidden-item frames; visibility defaults key name; command-drag convention |
| Keep on Top | `beginModalSession` level; titlebar hit-test coverage |
| LCD | No visual or performance measurement; LCD tuning constants; SSE2 execution; VRGB sign |
| Licenses | `hwdata`; Homebrew; AppCleaner and CleanMyMac texts; OpenSnitch and Portmaster license files |

## 10. Conclusion

The differentiators are mostly policy on top of mechanisms EdenOS already has: BOM receipts, XNU content filtering, a server-owned menu bar and compositor, and FreeType Harmony. The risk is in the foundations. Ship 7a and 7b as bug fixes regardless of whether the features proceed, and do not advertise the firewall as blocking connections until K1 and a packet capture prove that a denied flow sends nothing.
