# SkyLight WindowServer wire facts (macOS 27.0 reference)

Clean-room record of interoperability facts from the reference server's wire notes. No implementation code or comments are copied; field layouts, orderings and constants only.

## Transport and framing

- Requests are Mach messages to the WindowServer service port; replies return on a per-thread reply port.
- A non-Mach transport carries `[Mach message, msgh_size bytes][out-of-line payloads in descriptor order]` as one datagram per message.
- A port descriptor's `name` indexes the file descriptors passed alongside the message (1-based; `0` means none). `msgh_local_port` of a delivered request identifies the server-side connection.
- Mach header (64-bit, 24 bytes): `bits, size, remote_port, local_port, voucher_port, id`. A complex message adds `u32 descriptor_count` at `0x18`; descriptors start at `0x1c`.
- Port descriptor (12 bytes): `name, pad, pad2:16, disposition:8, type:8`. Out-of-line descriptor (16 bytes): `address:64, deallocate:8, copy:8, pad:8, type:8, size:32`.
- Observed `CreateWindow` request bits: `0x80001513` (complex, `COPY_SEND` `0x13`, `MAKE_SEND_ONCE` `0x15` shifted by 8).
- Reply message id is the request id plus `100`; an error reply uses id `71` carrying the return code.
- Server validation: a non-complex call that should be complex, or a wrong `msgh_size`, returns `0xfffffed0` (`MIG_BAD_ARGUMENTS`); a complex call with a wrong descriptor type or size returns `0xfffffed4` (`MIG_TYPE_ERROR`).

## Subsystems

- Five MIG subsystems, each a header `{server, start_id, end_id, max_message_size}` followed by 40-byte routine descriptors recording argument count and maximum reply size.
- Ranges: `29000..29041` (max `0x44`), `30000..30646` (max `0x12060`, 647 slots, 67 unused), `32000..32073` (`0x1034`), `33000..33028` (`0x38`), `34000..34009` (`0x48`).
- Entry `i` has id `start + i`; 728 routines are named.
- Connection routines (`NewConnectionPort`, `GetEventShmem`, cursor visibility) live in `32000`; display routines live in `34000`.
- Simple message layout: 24-byte header, 8-byte NDR at `0x18`, arguments from `0x20`. Simple reply: header, NDR, `i32 retcode` at `0x20`, 36 bytes total.

## Selected routine layouts

| id | routine | facts |
|---|---|---|
| 30005 | TerminateWindow | 36 B, `u32 wid`@`0x20`; releases a window held by the connection, returns 0 either way |
| 30006 | MoveWindow | 44 B, `wid`@`0x20`, `i32 x`@`0x24`, `i32 y`@`0x28`; moves origin to `(x,y)`; without rights returns `1000` |
| 30010 | OrderWindow | 44 B, `wid`, `i32 op`@`0x24` (1 above, -1 below, 0 out), `u32 relative`@`0x28`; without rights returns `1000` |
| 30012 | SetWindowLevel | 40 B, `wid`, `i32 level`@`0x24`; without rights ignored, returns 0 |
| 30041 | SetWindowListAlpha | 44 B, `wid`, `u32 a`@`0x24` (float bits), `u32 b`@`0x28` (unconfirmed) |
| 30008 | MoveWindowList | variable: `i32 dx`@`0x20`, `i32 dy`@`0x24`, `u32 n`@`0x28` (`n <= 0x400`), `n` ids from `0x2c`; size `0x2c + 4n`; relative move; windows need rights (types 1 or 4) or are skipped; `n = 0` gives `1000`, bad size `-304` |
| 30011 | OrderWindowList | `u32 n`, `n` ids, `u32 m`, `m` ops, `u32 k`, `k` relatives; counts `<= 0x400`, size `0x2c + 4(n+m+k)`; bad size `-304`; per-index pairing inferred |
| 30013 | GetWindowLevel | 36 B request, 40 B reply (`i32 level`@`0x24`); unknown window gives `1000` with a 36 B reply |
| 30014 | FindWindow | 56 B request (`u32 wid`@`0x20` ignored, coords at `0x28`/`0x2c`); 52 B reply, `u32 window id`@`0x2c`, `u32 owner connection id`@`0x30` |
| 30042 | GetWindowAlpha | 36 B request, 40 B reply, `float alpha`@`0x24`; unknown window still returns 0 with alpha 0 |
| 30059 | GetWindowShapeBounds | 36 B request; 52 B reply, four `i32` at `0x24..0x30` = window-relative x, y, width, height |
| 30060 | GetWindowFrameBounds | 36 B request; 68 B reply, four unaligned `double` at `0x24` (x, y, w, h); null rect has x/y `+inf`, w/h 0; unknown gives `1000` |
| 30063 | GetWindowCount | 36 B request, connection id@`0x20`; 40 B reply, window count |
| 30068 | GetOnScreenWindowCount | 36 B request, connection id@`0x20`; 40 B reply, ordered-in window count |
| 30070 | GetWindowOwner | 36 B request; 48 B reply, owner connection id@`0x24`, rights@`0x28`, 0@`0x2c`; missing window or connection gives `1000` |
| 30051 | SetWindowEventMask | 40 B, `wid`, `i32 mask`; needs rights; stored at window+`0x7bc`; bit meanings unknown |
| 30434 | SetWindowSubLevel | 40 B, `wid`, `i32`@`0x24` cast to 16-bit; needs rights or ignored; returns 0 |
| 30435 | GetWindowSubLevel | 36 B request; 40 B reply, sign-extended short; unknown `1000` |
| 32000 | NewConnectionPort | complex, count=2, port descriptors A@`0x1c` and B@`0x28` (both `MOVE_SEND`), NDR@`0x34`, `u32`@`0x3c`, `u32 name_len`@`0x40` (`<= 0x400`), padded name from `0x44`, four `u32`; size `pad4(name_len) + 0x54`. Reply 0x40: count=2, port `MOVE_SEND`@`0x1c`, memory-entry port `MOVE_SEND`@`0x28`, NDR@`0x34`, `u32`@`0x3c`. Wrong disposition `-300`; bad size/count `-304`; port/memory-entry construction failure `1000`. The second reply port maps the 64-byte read-only session shared state |
| 32001 | ConnectionGetPIDAndVersion | 36 B, connection id@`0x20`; reply `0x2c`, `pid`@`0x24`, audit-token pidversion@`0x28`; unknown connection `1002` |
| 30124 | WarpCursorPosition | 44 B, `i32 x`@`0x20`, `i32 y`@`0x24`, `float interval`@`0x28`; warps first, then validates `0 <= interval <= 10` (else `1007`); disallowed `1003` |
| 30134 | SetCursorScale | 36 B, `float`@`0x20`; values `0 < f < 16` update the session scale, other values are ignored; returns 0 |
| 30135 | GetCursorScale | 24 B header only; reply `0x28`, `float`@`0x24` (stored session scale, default 1.0) |
| 30121 | PostEventRecord | `i32 a`@`0x20`, `float interval`@`0x24`, `u32 use_current_flags`@`0x28`, `u32`@`0x2c`, `u32`@`0x30`, `u32 record_len`@`0x34` (`<= 0x4000`), record from `0x38`; size `pad4(record_len) + 0x38`; bad size `-304`, empty `1001`, undecodable `1000`, forbidden sender `1002` |
| 30090 | AddSurface | 36 B, `wid`; write access required (else `1000`); 40 B reply, surface id@`0x24` from a global counter |
| 30091 | RemoveSurface | 40 B, `wid`, `sid`; write access required (else `1000`); unknown surface ignored; returns 0 |
| 30093 | BindSurface | 52 B, `wid`@`0x20`, `sid`@`0x24`, `i32 kind`@`0x28`, `u32 a`@`0x2c`, `u32 b`@`0x30`; unknown surface `1001`, no write access `1000`; kind 0 unbind; kind 1 bind another window's backing (`b` = window, needs type 2 else `1004`); kind 2 display accelerator (`b` = unit < 0x20 or id); kind 4 bind CA layer context (`b` = context id); kind 3 `1001`; other kinds succeed as no-op |
| 30097 | FlushSurface | complex 72 B, count=1, OOL region@`0x1c`, NDR@`0x2c`, `wid`@`0x34`, `sid`@`0x38`, `flags`@`0x3c`, `tag`@`0x40`, `region_size`@`0x44`; empty region means whole surface; unknown window `1000`, unknown surface `1001`, bad region `1000`; bad shape `-304`/`-300` |
| 30109 | GetSurfaceBinding | 40 B, `wid`, `sid`; 48 B reply, kind@`0x24`, a@`0x28`, b@`0x2c`; unknown `1000` |

## CreateWindow (30263)

- Request 76 B: header (24), `u32 descriptor_count = 1`@`0x18`, OOL descriptor@`0x1c` (type 1, copy 1, size = region bytes), NDR@`0x2c`, `i32 window_type`@`0x34`, `u32 region_size`@`0x38` (must match descriptor size), `u32 flags`@`0x3c`, `u64 tags`@`0x40`, `u32 ca_context_id`@`0x48`.
- Accepted `window_type` values: `2`, `3`, `5`; others return `1001`. Live probes rejected 0 and 1 with `1000` and accepted 2.
- Success reply 68 B, complex: header, `descriptor_count = 1`, port descriptor@`0x1c` (disposition `0x11` = `MOVE_SEND`) carrying shared-window-state memory, NDR@`0x28`, `u32 window_id`@`0x30`, then `u32` at `0x34`, `0x38`, `0x3c` (shared state), `0x40` (colour profile id). Failure reply is simple (36 B) with the return code.
- The window shape is the region bytes; the origin is the region origin.

## Rights

- `_connection_holds_rights_on_window(conn, type, wid, ...)` with types 1 and 4 guards `MoveWindow`, `OrderWindow`, `SetWindowListAlpha`.
- The creating connection holds all rights to its windows; no other connection holds any.

## Region serialisation (CGS region OOL payload)

Little-endian `i32` words, y-banded rectangle list:

```
0x80000000, 2                      header
y_top                              first band top; 0x7fffffff for empty (then nothing follows)
repeat: n, (n-2) x values, y_next  band: n = 2 + 2*runs; x pairs are [start,end); y_next is band bottom
last band: n = 2, y_next = 0x7fffffff
```

Fractional rectangles round outward; adjacent bands with identical runs merge; negative values are two's complement.

## Modern event record bytes

Produced by `CGEventCreateData` and decoded on the server path of `PostEventRecord`; big-endian:

```
u32 2                              leading word
repeat until end:
  u32 tag                          bits 31..16: 1 = integer, 2 = float; bits 15..14: width class; bits 13..0: field id
  value                            class 1 (0x4000): 32-bit word; class 3 (0xc000): two floats if float, else 32-bit word;
                                   class 0: 64-bit integer
```

- Event-specific field ids follow `CGEventField` (1 click state, 2 pressure, 3 button number, 9 keycode).
- Header fields seen on every event: `0x35`, `0x36`, `0x37` event type, `0x38` location (two floats), `0x39` second location, `0x3a` timestamp (64-bit), `0x3b` flags, `0x33`, `0x34`, `0xa9` second timestamp, `0x6a`, `0x6b`.
- Mouse events add `0x07`, `0x00..0x06`, `0x59..0x5c`, `0x6c` (1 for down events), `0x3c..0x3f`.
- Key events add `0x09`, `0x08`, `0x0a` (keyboard type `0x5c`), `0x4c..0x52` (`0x4d`, `0x4e`, `0x52` carry characters), `0x7f`, `0x80`.
- Scroll events carry `0x0b`, `0x0c`, `0x0d`, `0x58`, `0x89`, `0x5d..0x64`, `0xad`, `0xaf..0xb2`.

## Surface exchange facts

- Attach/bind/flush messages carry identifiers only (surface id, bind kind, context ids); no buffer handle travels in them. Pixels reach macOS's compositor through other channels: CA remote context for kind 4, accelerator for kind 2.
- IOSurface facts: width, height, pixel format, bytes per element. Row stride is aligned to 128 bytes (100 px BGRA -> 512, 640 -> 2560, 1 -> 128). Allocation is rounded up to 16 KiB (32768 for 100x50). A global surface id exists and the surface can be exported as a transferable Mach port and looked up again.
- Reference implementation's private transport: buffer import message `39020` and release `39021`; client sends width, height, DRM fourcc (`AR24` = BGRA), stride, offset, modifier with a dma-buf or anonymous shared-memory descriptor; server returns a buffer id. Surface binds with kind 4 and `b = buffer id`; frames commit with `FlushSurface`.

## Key focus and cursor facts

| id | routine | request | reply |
|---|---|---|---|
| 30136 | ModifyKeyFocus | `0x28`: release byte@`0x20` (1 = release theft-id 0), options@`0x24`; connection = `msgh_local_port` | simple |
| 30137 | StealKeyFocusReturningID | `0x24`: options@`0x20` | `0x28` with theft id@`0x24` on success, `0x24` simple on error |
| 30138 | ReleaseKeyFocusWithID | `0x24`: theft id@`0x20` (0 = plain focus) | simple |
| 30139 | GetKeyFocusProcess | header only | `0x30`: PSN hi@`0x24`, PSN lo@`0x28`, byte@`0x2c` nobody stole; `-600` if none |
| 30140 | GetTypingFocusProcess | header only | `0x28`: pid@`0x24`; `-600` if none |
| 32016..32019 | Hide / Show / Obscure / RevealCursor | `0x24`: connection id@`0x20` (Show `0x28`, force byte@`0x24`) | simple; Hide `1000` and Obscure `1001` for unknown connection, Show/Reveal always 0 |

- Theft ids come from one counter shared by all connections: starts `0x65`, wraps `0x7fffffff` -> `0x65`.
- `StealKeyFocusReturningID` returns `1010` when the caller already holds key focus and asks for it (options bit 9) or already has it by default; `-600` for an unknown connection.
- Hide counts are per connection; force-show clears the connection's count; obscure lasts until the mouse moves.
- Not modelled: lost-key-focus notifications to the previous holder, process-front permission check, OS-assigned PSNs (the process pid stands in for the low word, matching Eden HIServices).

## Registered cursors (`30128..30133`)

- Name requests carry `{offset, length <= 0x80, bytes}` from `0x20`.
- `RegisterCursorWithData` is complex; its OOL descriptor holds BGRA premultiplied pixels (`cols * rows * frames`, frames stacked), followed by the name and eleven `u32` fields: global, set-now, cols, rows, width/height in points, hotspot in pixels, pixel count, frames, frame duration.
- Error codes: `-304` bad size; `-300` bad descriptor type or pixel-count mismatch; `1001` invalid dimensions (points > `0x400`, zero, or more pixels than supplied); `1007` unknown name (Set/GetSize/GetData); `1000` removing `com.apple.coregraphics.*` names.
- Set shows the first frame scaled to its size in points; animation is not played.
- `GetData` reply order: size in points, then hotspot in points. Pixels are stored BGRA (caller supplies A, R, G, B bytes, premultiplied unless flags bit 0). Row bytes = `cols * 4`; frames stack vertically (8x8 two-frame cursor reads back as 8x16, frames = 2). Duration is a float. Register's seed is 0 when the cursor is not set immediately.
