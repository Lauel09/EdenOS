# `/usr/libexec/pboard` — Clean-Room Pasteboard Daemon Specification

Clean-room interoperability specification for EdenOS's system pasteboard daemon (`/usr/libexec/pboard`, LaunchAgent `com.apple.pboard`, Mach service `com.apple.pasteboard.1`).

## 1. Launchd Registration

Matches macOS `/System/Library/LaunchAgents/com.apple.pboard.plist`:
- `Label`: `com.apple.pboard`
- `ProgramArguments`: `["/usr/libexec/pboard"]`
- `MachServices`:
  - `com.apple.pasteboard.1`: `true`
  - `com.apple.coreservices.uauseractivitypasteboardclient.xpc`: `true`
- `EnableTransactions`: `true`
- `POSIXSpawnType`: `Interactive`

## 2. Canonical Pasteboard Names & Aliases

| AppKit / Legacy Name | Canonical CoreServices Name |
| --- | --- |
| `NSGeneralPboard` | `com.apple.pasteboard.clipboard` |
| `NSFindPboard` | `com.apple.pasteboard.find` |
| `NSDragPboard` | `com.apple.pasteboard.drag` |
| `NSFontPboard` | `com.apple.pasteboard.font` |
| `NSRulerPboard` | `com.apple.pasteboard.ruler` |

Passing `NULL` or `""` for creation allocates a unique pasteboard (`com.apple.pasteboard.unique.<N>`) scoped until explicitly released or all owners disconnect.

## 3. Synchronization & Ownership Semantics

- Each pasteboard maintains a monotonically increasing `uint64_t change_count` (starting at `1` on creation) and an `owner_peer_id`.
- `clear(pb, peer_id)` removes all items, invalidates any pending promises on that pasteboard, assigns `owner_peer_id = peer_id`, and increments `change_count`.
- `sync(pb, peer_id, client_known_gen)` returns:
  - `PB_SYNC_MODIFIED` (`1 << 0`) if `pb.change_count != client_known_gen`
  - `PB_SYNC_CLIENT_IS_OWNER` (`1 << 1`) if `pb.owner_peer_id == peer_id`

## 4. Items, UTI Flavors & Flags

- Each pasteboard holds an ordered list of items identified by stable `uint64_t item_id` values.
- Each item holds one or more UTI-keyed flavor entries with `PasteboardFlavorFlags`:
  - `PB_FLAVOR_NO_FLAGS` (`0`)
  - `PB_FLAVOR_SENDER_ONLY` (`1 << 0`): visible only when `requester_peer_id == pb.owner_peer_id`
  - `PB_FLAVOR_SENDER_TRANSLATED` (`1 << 1`)
  - `PB_FLAVOR_NOT_SAVED` (`1 << 2`)
  - `PB_FLAVOR_REQUEST_ONLY` (`1 << 3`): omitted from `copy_flavors`, retrievable only by explicit UTI lookup
  - `PB_FLAVOR_SYSTEM_TRANSLATED` (`1 << 8`): synthesized on-the-fly by `pboard`
  - `PB_FLAVOR_PROMISED` (`1 << 9`): data not yet materialized; resolved lazily via owner callback

## 5. Lazy Promise Resolution

1. Owning peer puts a flavor with `PB_FLAVOR_PROMISED` and zero bytes.
2. When any peer requests that flavor's bytes, `pboard` releases the store lock and invokes the owner's promise resolver (`(pb_name, item_id, uti, owner_peer_id)`).
3. On success, `pboard` re-acquires the lock, verifies `pb.change_count` has not advanced, caches the materialized bytes on the item, clears `PB_FLAVOR_PROMISED`, and returns the data.
4. If the owning peer disconnects (`pb_store_peer_disconnected`), all unfulfilled promises owned by that peer are marked failed so readers immediately receive `PB_ERR_PROMISE_FAILED` instead of blocking.

## 6. On-the-Fly UTI & Text Translation

- Legacy `NSPasteboardType` names (`NSStringPboardType`, `NSRTFPboardType`, `NSTIFFPboardType`, `NSPDFPboardType`, `NSHTMLPboardType`, `NSFilenamesPboardType`, `NSURLPboardType`, `NSPasteboardTypePNG`) resolve seamlessly to/from their canonical UTIs (`public.utf8-plain-text`, `public.rtf`, `public.tiff`, `com.adobe.pdf`, `public.html`, `public.file-url`, `public.url`, `public.png`).
- Text representations (`public.utf8-plain-text`, `public.utf16-plain-text`, `public.utf16-external-plain-text`) transcode on-the-fly with full Unicode surrogate-pair support, returning `PB_FLAVOR_SYSTEM_TRANSLATED`.
