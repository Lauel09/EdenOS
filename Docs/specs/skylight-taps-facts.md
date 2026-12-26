# SkyLight event tap facts

Clean-room facts from the reference server's event-tap notes. Covers tap registration, delivery messages, the serialized event token stream and flow control.

## Registry and delivery messages

- `PlaceTap` (`32028`) / `PlaceTapOnConnection` (`32029`) return a tap proxy id; that port/descriptor receives tap notifications.
- The server-to-tap message uses the CGYEventTap subsystem: id `1` = `PostEventTapData`, id `2` = `PostEventTapDataOOL`; reply ids are `+100`, and the client answers with the return code at `0x20`.
- `PostEventTapData` (id 1): simple message, size `pad4(n) + 0x30`, `n <= 0x4000`; `u32@0x20` event type (`0` = data stream follows, else a bare event of that type), `u32@0x24` sequence, `u32@0x28` tap proxy id (value returned by `PlaceTap`), `u32@0x2c` `n`, data from `0x30`.
- `PostEventTapDataOOL` (id 2): complex, one OOL descriptor (address@`0x1c`), size `0x44`; type@`0x34`, sequence@`0x38`, proxy id@`0x3c`, `n`@`0x28` repeated at `0x40`.
- Data stream: records of `u32 token (0)`, `u32 length`, then `length` bytes of a serialized `CGEvent` (as `SLEventCreateFromDataAndSource` reads); it ends when fewer than 8 bytes remain.
- The tap callback may replace, keep or drop each event. Survivors return through `PostFilteredEventTapData` (`32035` family) and are acknowledged with `EventTapSendDataProcessedAck` (`32033`).
- Taps whose event mask lacks the event's type are not called. A callback returning a corrupt event disables the tap (`disableEventTap`).

## Token stream (version 1)

- Leading `u32` version (1, 2 or 3), then 32-bit tokens; tokens are big-endian and the stream ends when fewer than 4 bytes remain.
- Token low 12 bits = field id (`< 0xb5`, 181 fields); bits 12..14 = size/type class (1..4); bits 31..16 = payload multiplier for repeated fields.
- Version-1 descriptor table has 181 entries of 16 bytes; only eleven fields use a specialised decoder, the rest use the generic decoder.
- Generic field: 32-bit token `0x0001_xxxx` (high half 1); low 12 bits field id; bit 15 clear = integer, with size class 0 = 8 bytes, 1 = 1 byte, 2 = 2 bytes, 4 = 4 bytes, value big-endian zero-extended; bit 15 set with class 4 = big-endian IEEE float stored as double. Field `0xa9` (timestamp) passes through `convert_time` when the reader is not the server.
- Versions 2 and 3 have their own descriptor tables; layout of the version header and the eleven specialised decoders is unfinished in the reference notes.

### Eleven specialised fields

Offsets are into the `0xf8`-byte `SLSEventRecord`; stream values are big-endian.

| token | payload | stored at |
|---|---|---|
| `0x24027` | two `u32` | `u32` at `+0x74` and `+0x78` |
| `0x1002a` | `u64` | `+0x58` |
| `0x2c038` | two floats | doubles at `+0x10` and `+0x18` (location) |
| `0x2c039` | two floats | doubles at `+0x20` and `+0x28` |
| `0x4052` | `n x 4` bytes, `n = token >> 16`, UTF-16 unit in last two bytes of each cell | `SLSEventRecordSetUnicodeString` |
| `0x4054` | `min(n, 15) x u32`, `n = token >> 16` | `+0x8c` array |
| `0x106d` | `n` raw bytes, `n = token >> 16` | `decode_bytes` |
| `0x40ac` | `u32` array | `SLSEventRecordSetAuditToken` |
| `0x10ae`, `0x10b3` | `n` raw bytes | `decode_bytes` |
| `0xc0b4` | transform | `SLSEventRecordSetLocalToDesktopTransform` |

### Record field mapping

- Event type is field `0x37` (`u32` at `+8`); CGEventType numbers: 1..7 mouse, 10/11/12 key down/up/flags-changed, 22 scroll.
- Other integer fields: `0x65` flags word (`+0x54`), `0x32` u32 at `+4`, `0x35`/`0x36` u16 at `+0`/`+2`, `0x3a` u64 at `+0x30`, `0x3b` u32 at `+0x38`, `0x33`/`0x34` u32 at `+0x3c`/`+0x40`, `0x29` u32 at `+0x48`, `0x2b`/`0x2c` u32 at `+0x4c`/`+0x50`, `0x2d` u32 at `+0x60`, `0x57` u64 at `+0x68`, `0x55` u32 at `+0x7c`, `0xa9` timestamp in extension record.
- Fields below `0x20` depend on event type: for keyboard events (10..12), field 9 is key code (u16 at `+0x90`) and field 8 is auto-repeat; for mouse events field 0 is event number, 1 click state, 2 pressure, 3 button.

## Reference implementation status facts

- Its record builder already produces the real format (leading version word 2, tokens `0x00014000|id` for 32-bit integers, `0x00010000|id` for 64-bit, `0x0002c000|id` for float pairs).
- Listen-only delivery (option bit 0): every mouse and key event queued for a window is serialized, filtered by type mask, and pushed to the tapping connection as a notification of type `0x54415044` whose payload is the `PostEventTapData` body: `u32 0`, sequence, tap id, length, then the data stream (token 0, event length, record).
- Active taps (option bit 0 clear) are served for key down/up: event held in a queue, offered to the first matching tap; client replies with `PostFilteredEventTapData` style 0 (tap id, sequence, surviving events; none = dropped). Survivors continue through later taps and then reach windows. A tap that does not answer within the tap timeout is disabled and the original event continues.
- A tap that does not acknowledge is bounded; modifier-flag changes, mouse and scroll events were not held in the reference.
- `EventTapSendDataProcessedAck` (`32033`) answers `0x3ef` for an unknown tap id.

## Flow control

- A client acknowledges every data message with `EventTapSendDataProcessedAck` carrying tap id and the sequence number of the message.
- The server keeps acknowledged sequence numbers in flight (at most 2, forgotten after 1.5 s).
- Pointer motion (types 5..7) arriving while the in-flight window is full is held; newer motion replaces held motion and is delivered when an acknowledgement frees a slot. Other events (buttons, keys) flush held motion and are sent immediately.
