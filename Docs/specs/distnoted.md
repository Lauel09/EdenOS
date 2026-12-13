# `/usr/sbin/distnoted` — Clean-Room Distributed Notifications Daemon Specification

Clean-room interoperability specification for EdenOS's distributed notification broker (`/usr/sbin/distnoted`), backing `CFNotificationCenterGetDistributedCenter()` and `NSDistributedNotificationCenter`.

## 1. Launchd Registration

Matches macOS `/System/Library/LaunchDaemons/com.apple.distnoted.xpc.daemon.plist` and `/System/Library/LaunchAgents/com.apple.distnoted.xpc.agent.plist`:

- **System Daemon** (`com.apple.distnoted.xpc.daemon`):
  - `ProgramArguments`: `["/usr/sbin/distnoted", "daemon"]`
  - `MachServices`: `com.apple.distributed_notifications@0v3`, `com.apple.distributed_notifications@1v3`
  - `UserName`: `_distnote`, `GroupName`: `_distnote`, `KeepAlive`: `true`, `EnableTransactions`: `true`, `POSIXSpawnType`: `Interactive`
- **User Agent** (`com.apple.distnoted.xpc.agent`):
  - `ProgramArguments`: `["/usr/sbin/distnoted", "agent"]`
  - `MachServices`: `com.apple.distributed_notifications@Uv3`
  - `LimitLoadToSessionType`: `Background`, `KeepAlive`: `true`, `EnableTransactions`: `true`, `POSIXSpawnType`: `Interactive`

## 2. Subscription & Wildcard Matching

Each observer registration is scoped to a connected client (`peer_id`) and carries:
- `token` (`uint64_t`): unique registration ID returned to the client for targeted removal.
- `name` (`const char *`, optional): `NULL` matches any notification name; otherwise exact UTF-8 match.
- `object` (`const char *`, optional): `NULL` matches any notification object; otherwise exact UTF-8 match.
- `suspension_behavior` (`dn_suspension_t`): matches Apple `CFNotificationSuspensionBehavior`:
  - `DN_SUSPEND_DROP` (`1`): drop notifications while the observer's peer is suspended.
  - `DN_SUSPEND_COALESCE` (`2`): hold at most one pending notification per `(name, object)` key while suspended, replacing any earlier queued payload with the newest one.
  - `DN_SUSPEND_HOLD` (`3`): FIFO-queue all notifications while suspended (bounded by per-peer queue limit) and flush in order on resume.
  - `DN_SUSPEND_DELIVER_IMMEDIATELY` (`4`): deliver immediately even while the peer is suspended.

## 3. Posting & Delivery Semantics

- `post(name, object, userinfo_bytes, options)`:
  - `DN_POST_DELIVER_IMMEDIATELY` (`1 << 0`): bypasses `Drop`/`Coalesce`/`Hold` for all matching observers and delivers immediately.
  - `DN_POST_TO_ALL_SESSIONS` (`1 << 1`): flags cross-session broadcast eligibility.
- Delivery callbacks execute **outside** the broker mutex on copied notification snapshots so slow or re-entrant peers never deadlock the broker.
- On `set_suspended(peer_id, false)`, all coalesced and held notifications for `peer_id` are drained and delivered in FIFO order.
- On peer disconnect (`peer_disconnected(peer_id)`), all observer registrations and queued notifications for `peer_id` are immediately reclaimed.
