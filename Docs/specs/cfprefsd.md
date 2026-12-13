# Clean-Room Specification: `cfprefsd` (Darwin Preferences Service)

- **Component:** `/usr/sbin/cfprefsd` (`CoreServices/cfprefsd/`)
- **License:** `BSD-2-Clause` (clean-room EdenOS implementation)
- **Sources of truth:**
  - Host plists: `/System/Library/LaunchDaemons/com.apple.cfprefsd.xpc.daemon.plist`, `/System/Library/LaunchAgents/com.apple.cfprefsd.xpc.agent.plist`
  - SDK headers: `MacOSX.sdk/.../CoreFoundation.framework/Headers/CFPreferences.h`, `CFPropertyList.h`
  - Observable host behavior verified by `tools/tests/cfprefsd/cfprefsd_diff_test.c`

## 1. Launchd Service Contract (Host-Observed)

| Mode | Label | ProgramArguments | MachServices |
|---|---|---|---|
| System daemon | `com.apple.cfprefsd.xpc.daemon` | `/usr/sbin/cfprefsd daemon` | `com.apple.cfprefsd.daemon` |
| User agent | `com.apple.cfprefsd.xpc.agent` | `/usr/sbin/cfprefsd agent` | `com.apple.cfprefsd.agent` |

Both jobs use `POSIXSpawnType = Adaptive`, `EnableTransactions = true`, and `NumberOfFiles = 512` (soft/hard). The agent additionally sets `LimitLoadToSessionType = Background`, `EnablePressuredExit = true`, and `DrainMessagesOnFailedInit = true`.

## 2. Search-List Precedence (Highest to Lowest)

For `CFPreferencesCopyAppValue(key, appID)` / `NSUserDefaults`:

1. Managed per-user: `/Library/Managed Preferences/<user>/<domain>.plist` (read-only)
2. Managed global: `/Library/Managed Preferences/<domain>.plist` (read-only)
3. Current User / Current Host: `<home>/Library/Preferences/ByHost/<domain>.<HardwareUUID>.plist`
4. Current User / Any Host: `<home>/Library/Preferences/<domain>.plist`
5. Global Current User / Current Host: `<home>/Library/Preferences/ByHost/.GlobalPreferences.<HardwareUUID>.plist`
6. Global Current User / Any Host: `<home>/Library/Preferences/.GlobalPreferences.plist`
7. Any User / Current Host: `/Library/Preferences/ByHost/<domain>.<HardwareUUID>.plist`
8. Any User / Any Host: `/Library/Preferences/<domain>.plist`
9. Global Any User / Any Host: `/Library/Preferences/.GlobalPreferences.plist`

Domain aliases: `kCFPreferencesAnyApplication` and `NSGlobalDomain` normalize to `.GlobalPreferences`. Path traversal (`..`, NUL, leading/embedded `/` for non-path domains) is rejected with `EINVAL`.

## 3. On-Disk Storage & Atomic Persistence

- Format: Apple `bplist00` binary property list (8-byte magic `"bplist00"`, object table, offset table, 32-byte big-endian trailer).
- Writes: Merge dirty key deltas (supporting deletion tombstones) -> encode `bplist00` -> write sibling temp file (`mkstemp`) -> `fsync` -> `fchmod` (`0600` for user domains, `0644` for system domains) -> atomic `rename(2)` -> `fsync` parent directory.
- Security: Decoder enforces strict bounds checking, 64-level recursion limit, cycle detection, and overflow-checked offset/object counts.

## 4. Lock-Free Shared-Memory Generation Table

- Fixed 16 KiB shared-memory page (`4096` × `_Atomic uint32_t` slots).
- Slot `0`: daemon-wide epoch counter.
- Slots `1..4095`: per-domain generation counters allocated monotonically (wrapping cleanly into hash-aliased slots when >4095 domains exist).
- Clients cache `(domain, shmem_slot, seen_gen)` and validate freshness with a single `atomic_load_explicit(slot, memory_order_acquire)` before issuing an XPC read.

## 5. XPC Wire Protocol (Clean-Room EdenOS Contract)

Requests are XPC dictionaries carrying `"CFPreferencesOperation"` (`int64`):
- `1` (`GET`): fetch full `bplist00` payload + `shmem_index` + `generation` for `(domain, user, host)`.
- `2` (`SET`): apply `bplist00`-encoded delta dictionary (with optional `"delete_keys"` array) and atomically persist.
- `3` (`SYNC`): flush pending dirty state and return current `generation`.
- `4` (`COPY_KEY_LIST`): return array of keys for `(domain, user, host)`.
- `5` (`APP_VALUE`): resolve a single key across the full 9-tier search list and return `bplist00` value + winning tier.
- `6` (`SHMEM_INFO`): return shmem path/descriptor and slot index for a domain.
- Any unknown operation logs `[EDEN-UNIMPL] cfprefsd op=<n>` to stderr and replies with `error = ENOTSUP` (never silent success).
