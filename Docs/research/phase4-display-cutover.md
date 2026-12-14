<!-- SPDX-License-Identifier: MPL-2.0 -->
# Phase 4 Display, Compositor, Input & AppKit Cutover Specification (`UNMODIFIED-COCOA-GATE`)

Status: Normative architecture and wire-protocol contract for CANON Phase 4 (`UNMODIFIED-COCOA-GATE`).
Scope: `Kernel/Extensions/IOSurface/`, `Frameworks/IOSurface/`, `CoreServices/SkyLightServer/`, `Frameworks/SkyLight/`, `Frameworks/QuartzCore/`, and `Frameworks/AppKit/`.
Clean-room provenance:
- `Docs/CANON.md` (Phase 4A-4F, Frozen Tree Rule on `CoreServices/WindowServer`)
- `AGENTS.md` (Sources of truth, Freedom policy, arm64-first portability, host-vs-guest parity rules)
- `spec: Docs/specs/macos-compat-audit.md` (Wave 3 Phase 4 decomposition)
- `spec: Docs/specs/skylight-bootstrap.md`, `spec: Docs/specs/skylight-mig.md`, `spec: Docs/specs/skylight-abi-audit.md`, `spec: Docs/specs/skylight-slps-1.md`, `spec: Docs/specs/skylight-missing-1.md` .. `skylight-missing-8.md`, `spec: Docs/specs/sls-statusbar-required-space.md`
- `spec: Docs/compat/W8.md`, `spec: Docs/hid/W2.md`, `spec: Docs/arm64/W4.md` .. `Docs/arm64/W7.md`, `spec: Docs/arm64/A14.md`
- `Apple: xnu-12377/iokit/Kernel/IOUserClient.cpp`, `Apple: xnu-12377/osfmk/device/iokit_rpc.c`, `Apple: xnu-12377/osfmk/kern/ipc_kobject.c`, `Apple: xnu-12377/config/Private.exports`
- `SDK: IOSurface/IOSurfaceRef.h`, `SDK: CoreGraphics/CGWindow.h`, `SDK: CoreGraphics/CGWindowLevel.h`, `SDK: CoreGraphics/CGEvent.h`, `SDK: CoreGraphics/CGEventTypes.h`, `SDK: AppKit/NSWindow.h`, `SDK: AppKit/NSEvent.h`
- `host probe: tools/tests/W8-iosurface.c`, `host probe: tools/tests/W6-window-probe.c`, `host probe: tools/tests/W7-display-window-probe.c`

---

## 1. Architecture Overview & Cutover Boundaries

CANON Phase 4 retires the legacy `ravynOS` display path (`CoreServices/WindowServer` using POSIX `shm_open` backing stores, `<WindowServer/rpc.h>` synchronous Mach messages, and secondary-thread `machServiceLoop:` event pipes) without modifying or deleting files in `CoreServices/WindowServer` (Frozen Tree Rule, `Docs/CANON.md`).

Stock macOS SDK arm64 Cocoa `.app` binaries and EdenOS system apps converge on a single Apple-faithful pipeline:

```text
[VirtIOInput / USB HID / PS2 kexts]
        |  IOHIDEventQueue (shared memory ring, W2)
        v
[ravyn-hidd]  ("com.apple.iohideventsystem")
        |  W2HIDWireMsg (msgh_id = 0x57324556 'W2EV')
        v
[SkyLightServer]  (/System/Library/CoreServices/SkyLightServer)
  |-- Mach bootstrap ports (9 services in com.apple.WindowServer.plist):
  |     com.apple.windowserver.active
  |     com.apple.windowserver
  |     com.apple.CARenderServer
  |     com.apple.CoreDisplay.Notification
  |     com.apple.CoreDisplay.master
  |     com.apple.SkyLight.Cursor
  |     com.apple.WindowServer.Service
  |     com.apple.accessibility.mediaaccessibilityd
  |     com.apple.VirtualDisplay
  |-- Session & Window Registry (40xxx session MIG + 30xxx window MIG)
  |-- Compositor Core (CARenderServerCore, 501xx CARenderProto RPCs)
  |     maps global IOSurfaceIDs via IOSurfaceLookup() -> z-ordered dirty-rect blit
  |     presents composited scanout + cursor overlay to /dev/fb (GOP / ramfb / virtio-gpu)
  |-- Input Router (hid_event_cb + 50114 synthetic post -> hit-test / focus -> 248B ring)
        |                                       ^
        | 24B msgh_id=0 doorbell on client[0]   | 30xxx / 40xxx MIG + 50101..50114 RPCs
        | + 50110 CA_MSG_DEQUEUE_EVENT pull     | + global IOSurfaceID / kernel Mach port
        v                                       |
[SkyLight.framework] <--> [CoreGraphics.framework] <--> [QuartzCore.framework]
        ^                                                       ^
        | SLSNewWindow / SLSOrderWindow / SLSGetEventPort       | CAContext / CALayer
        +-----------------------+-------------------------------+
                                |
                       [AppKit.framework]
                         - NSWindow: IOSurface backing + O2Surface + CAContext
                         - NSApplication: main CFRunLoop CFMachPort source (no thread)
                         - NSEvent: SLSEventRecord -> CGEventRef -> NSEvent
                         - NSMenu: in-process NSMenuBarWindow (level 24) + NSMenuWindow (level 101)
```

### Current Gaps Addressed by This Specification

1. **`IOSurface` Mach port lifetime (`Kernel/Extensions/IOSurface/IOSurfaceRoot.cpp`, `Frameworks/IOSurface/IOSurface.m`)**:
   - `IOSurfaceCreateMachPort` currently allocates a user-space receive+send port watched by `Z2PortWatcherThread` inside the creator process and records `Rec::machRefs` on the creator's `IOSurfaceUserClient`.
   - Causes the two remaining `KNOWN-DIFF` entries in `tools/tests/W8-compare.py`:
     - `W8B afterdeath INUSE`: host `1`, guest `0` (creator `_exit(7)` triggers `IOSurfaceUserClient::clientClose() -> dropAllRecords()`, subtracting `machRefs` from `s->globalUse` and turning the user-space port into `MACH_PORT_TYPE_DEAD_NAME` while another task still holds a send right).
     - `W8 afterportdealloc INUSE`: host `0`, guest `1` (`mach_port_deallocate` on the caller's send right does not fire `MACH_NOTIFY_NO_SENDERS` because `Z2PortWatcherThread` still holds a send/receive reference and never calls `kW8SelDecUse`).
2. **`SkyLightServer` incomplete compositor, window ordering, bootstrap list, and input routing (`CoreServices/SkyLightServer/`)**:
   - `SkyLightServer.c:28` still includes `"com.apple.iohideventsystem"` in `kNames[]` (10 entries vs 9 in `com.apple.WindowServer.plist`), colliding with `ravyn-hidd`.
   - `SkyLightServer.c` stores `swin { id, x, y, w, h, onscreen }` per connection (`MAX_WIN = 64`) without window levels, alpha, opacity, `CAContext` / `IOSurfaceID` bindings, cross-connection z-order list, hit-testing, active keyboard focus, or dirty-rect compositing from `swin` to `/dev/fb`.
   - `hid_event_cb` (`SkyLightServer.c:515`) sends the 24-byte `msgh_id = 0` wakeup on `c->client[0]` without queuing a 248-byte (`0xf8`) `SLSEventRecord` for client retrieval.
3. **`SkyLight.framework` client gaps (`Frameworks/SkyLight/`)**:
   - `SkyLight.h:39-43` defines `kCGSOrderAbove = 0, kCGSOrderBelow = -1, kCGSOrderOut = 2`, contradicting Apple's `CGWindowOrderingMode` / `NSWindowOrderingMode` (`Out = 0, Above = 1, Below = -1`, verified by `host probe: tools/tests/W6-window-probe.c` line 130 calling `SLSOrderWindow(n, w, 1, 0)` to order a window onscreen).
   - `SkyLight.c:35,1841-1940` still `#include`s `<WindowServer/message.h>` and `<WindowServer/rpc.h>` for cursor location/visibility (`SLSGetCurrentCursorLocation`, `SLSWarpCursorPosition`, `SLSShowCursor`, `SLSHideCursor`).
   - `SLSSetWindowLevel`, `SLSSetWindowAlpha`, `SLSSetWindowOpacity`, `SLSSetWindowProperty`, and `SLSFlushWindow*` mutate client-local structs without notifying `SkyLightServer`.
4. **`AppKit.framework` hardcoded `WindowServer` coupling (`Frameworks/AppKit/`)**:
   - `Makefile:492,508,521,614` adds `-I${ROOT_SOURCE_DIR}/CoreServices`, leaves `WindowServer.backend` in `DIRS`, omits `-framework SkyLight -framework IOSurface`, and marks `CGSOrderedWindowNumbers` `UNDEFINED_OK`.
   - `NSDisplay.h`, `NSWindow.m`, and `NSApplication.m` `#import <WindowServer/message.h>` and `<WindowServer/rpc.h>`, allocate backing stores via `shm_open("/ws.win.<pid>.<num>")` (hitting XNU's 31-byte `PSHMNAMLEN` limit), spawn a secondary `machServiceLoop:` thread, and forward main menus to `WindowServer` via `CODE_MENU_FOR_APP`.
   - `NSThemeFrame.m:53-70` loads window control PNGs from `/System/Library/CoreServices/WindowServer.app/Contents/Resources/`.

---

## 2. Deliverable 1A: `IOSurface` Kernel Send-Right & `MACH_NOTIFY_NO_SENDERS` Contract

### 2.1 Verified XNU `IKOT_IOKIT_IDENT` Kernel Mechanism

XNU 12377 provides first-class kernel kobject Mach ports with automatic no-senders notification for arbitrary `OSObject` instances via `IOUserClient`:

- `IOUserClient::copyPortNameForObjectInTask(task_t task, OSObject *object, mach_port_name_t *port_name)` (`Apple: xnu-12377/iokit/Kernel/IOUserClient.cpp:1898-1908`)
- `IOUserClient::copyObjectForPortNameInTask(task_t task, mach_port_name_t port_name, OSObject **object)` (`Apple: xnu-12377/iokit/Kernel/IOUserClient.cpp:1910-1921`)
- Both symbols are exported in `Apple: xnu-12377/config/Private.exports:144-145` (`com.apple.kpi.private`). `Kernel/Extensions/IOSurface/Info.plist` (`OSBundleLibraries`) adds `<key>com.apple.kpi.private</key><string>8.0.0</string>` alongside `bsd`, `iokit`, `libkern`, and `mach`.

Exact XNU lifecycle verified against `IOUserClient.cpp`, `iokit_rpc.c`, and `ipc_kobject.c`:

1. **Token Allocation**: Each `IOSurfaceCreateMachPort(surface)` call creates a distinct `IOSurfacePortToken : public OSObject` in `IOSurfaceRoot.kext` (not shared across calls, matching macOS where two `IOSurfaceCreateMachPort` calls on the same `IOSurfaceRef` yield distinct Mach ports, each holding one `globalUse` count until its own send rights reach zero).
2. **Send-Right Creation (`copyPortNameForObjectInTask`)**:
   - Calls `IOMachPort::makeSendRightForTask(current_task(), token, IKOT_IOKIT_IDENT)` (`IOUserClient.cpp:1903`).
   - Inside `iokit_make_send_right` (`iokit_rpc.c:262-295`):
     - `iokit_port_for_object(token, IKOT_IOKIT_IDENT)` allocates an `IOMachPort` wrapping a kernel `ipc_port_t` created via `iokit_alloc_object_port(..., IPC_KOBJECT_ALLOC_NSREQUEST)` (`ipc_kobject.c:921-924`), which pre-arms `port->ip_nsrequest = port` (`ip_mscount = 0`), calls `token->taggedRetain(OSTypeID(OSCollection))`, and sets `machPort->mscount = 1`.
     - `ipc_port_make_send(port)` increments `port->ip_mscount` (`0 -> 1`) and `port->ip_srights` (`0 -> 1`).
     - `ipc_object_copyout(task->itk_space, port, MACH_MSG_TYPE_PORT_SEND, ...)` inserts a pure `MACH_PORT_TYPE_SEND` right into `current_task()` and writes `*port_name`.
   - User space holds **only** send rights (`MACH_PORT_TYPE_SEND`); the kernel owns the kobject receive side, so creator process exit never turns the port into `MACH_PORT_TYPE_DEAD_NAME` for surviving recipients.
   - Cross-task `mach_msg` transfers (`MACH_MSG_TYPE_COPY_SEND`, `MACH_MSG_TYPE_MOVE_SEND`) increment/decrement `ip_srights` without modifying `ip_mscount` (`ip_mscount` remains `1`).
3. **Cross-Task Lookup (`copyObjectForPortNameInTask`)**:
   - Any task holding a send right passes its task-local `mach_port_name_t` to `IOSurfaceUserClient` selector `kW8SelLookupMachPort`.
   - `IOUserClient::copyObjectForPortNameInTask(current_task(), portName, &obj)` looks up `IKOT_IOKIT_IDENT` in `current_task()->itk_space` and returns a retained `OSObject *`.
   - Kext validates `IOSurfacePortToken *tok = OSDynamicCast(IOSurfacePortToken, obj)` and `tok->root == fRoot`, attaches/increments a `Rec` on the **caller's** `IOSurfaceUserClient` (`r->refs++`, `s->refs++`), populates `W8SurfaceInfo` + `s->id`, and calls `obj->release()`.
4. **Last Send-Right Deallocation (`MACH_NOTIFY_NO_SENDERS`)**:
   - When the final send right in all tasks is destroyed (via `mach_port_deallocate`, `mach_port_mod_refs(..., -1)`, or task death `ipc_space_terminate`), `ip_srights` drops `1 -> 0` and Mach synchronously invokes `ipc_kobject_notify` (`ipc_kobject.c:1143`, `case IKOT_IOKIT_IDENT`) with `MACH_NOTIFY_NO_SENDERS` (`not_count = 1`).
   - `iokit_notify -> iokit_no_senders` (`iokit_rpc.c:357`) invokes `IOMachPort::noMoreSendersForObject(token, IKOT_IOKIT_IDENT, &mscount)` (`IOUserClient.cpp:421-452`).
   - `machPort->mscount <= *mscount` (`1 <= 1`) holds; `IOMachPort` destroys the kernel port and calls `token->taggedRelease(OSTypeID(OSCollection))`, triggering `IOSurfacePortToken::free()`.
   - `IOSurfacePortToken::free()` acquires `fRoot->fLock`, decrements `fSurf->globalUse` (clamped at `0`) and `fSurf->refs`, calls `fRoot->maybeDestroyLocked(fSurf)`, releases `fRoot`, and calls `OSObject::free()`.

### 2.2 Port-Ownership State Machine

```text
                        IOSurfaceCreate()
                               |
                               v
             +-----------------------------------+
             | Surface S alive                   |
             | S.refs = 1 (creator UC Rec)       |
             | S.globalUse = 0                   |
             +-----------------------------------+
                               |
         IOSurfaceCreateMachPort(S) [kW8SelCreateMachPort = 11]
         Allocates Token T: S.refs++, S.globalUse++
         copyPortNameForObjectInTask(task_A, T) -> ip_srights=1, ip_mscount=1
                               |
                               v
             +-----------------------------------+
             | Token T active (IKOT_IOKIT_IDENT) |<------------------+
             | ip_srights = N (N >= 1)           |                   |
             | S.globalUse >= 1, S.refs >= 1     |   mach_msg COPY_SEND /
             +-----------------------------------+   MOVE_SEND to task_B
               |                               |     (N -> N+1 or N)
   task_A _exit(7):                            +---------------------+
   task_A UC clientClose drops task_A Rec (S.refs--),
   task_A space termination drops task_A send right (N -> N-1).
   If task_B holds send right (N >= 1):
     - Token T stays alive!
     - S.globalUse stays >= 1! (Fixes W8B afterdeath INUSE = 1)
     - task_B IOSurfaceLookupFromMachPort [kW8SelLookupMachPort = 12] SUCCEEDS!
               |
               | Last holder calls mach_port_deallocate() or exits (ip_srights: 1 -> 0)
               v
     XNU fires MACH_NOTIFY_NO_SENDERS (not_count = 1)
     -> ipc_kobject_notify -> IOMachPort::noMoreSendersForObject
     -> Token T::free():
          lock(fRoot->fLock)
          S.globalUse--   (Fixes W8 afterportdealloc INUSE = 0)
          S.refs--
          maybeDestroyLocked(S)
          unlock(fRoot->fLock)
```

### 2.3 `W8IOSurfaceABI.h` & Kext Layout Additions

Existing `W8SurfaceInfo` (`80 B`), `W8CreateArgs` (`72 B`), and selectors `0..10` in `Frameworks/IOSurface/W8IOSurfaceABI.h` remain unchanged so pre-cutover binaries do not break during staged builds. Append selectors `11` and `12`:

```c
/* Provenance: clean-room Eden kext/framework ABI (spec: Docs/compat/W8.md) */
enum {
    kW8SelCreate = 0,
    kW8SelLookup = 1,
    kW8SelRelease = 2,
    kW8SelLock = 3,
    kW8SelUnlock = 4,
    kW8SelGetSeed = 5,
    kW8SelIncUse = 6,
    kW8SelDecUse = 7,
    kW8SelMachPortRef = 8,      /* Retired by Phase 4; retained as no-op/compat stub */
    kW8SelLookupCapable = 9,
    kW8SelGetGlobalUse = 10,
    kW8SelCreateMachPort = 11,  /* scalarIn[0]=surfaceID -> scalarOut[0]=mach_port_name_t (SEND) */
    kW8SelLookupMachPort = 12,  /* scalarIn[0]=mach_port_name_t -> scalarOut[0]=surfaceID, structOut=W8SurfaceInfo (80B) */
    kW8SelNum = 13
};

_Static_assert(sizeof(struct W8SurfaceInfo) == 80, "W8SurfaceInfo size");
_Static_assert(sizeof(struct W8CreateArgs) == 72, "W8CreateArgs size");
```

Selector dispatch table entries in `IOSurfaceUserClient::sMethods[kW8SelNum]` (`Kernel/Extensions/IOSurface/IOSurfaceRoot.cpp`):

| Selector | Name | `scalarInputCount` | `structureInputSize` | `scalarOutputCount` | `structureOutputSize` | Return Codes |
|---|---|---|---|---|---|---|
| `11` | `mCreateMachPort` | `1` (`surfaceID`) | `0` | `1` (`portName`) | `0` | `kIOReturnSuccess`, `kIOReturnNotFound` (unknown/unheld `surfaceID`), `kIOReturnNoMemory` |
| `12` | `mLookupMachPort` | `1` (`portName`) | `0` | `1` (`surfaceID`) | `80` (`sizeof(W8SurfaceInfo)`) | `kIOReturnSuccess`, `kIOReturnBadArgument` (`portName == 0` or non-`IOSurfacePortToken` port), `kIOReturnNoMemory` |

`IOSurfacePortToken` class contract (`Kernel/Extensions/IOSurface/IOSurfaceRoot.cpp`):

```cpp
class IOSurfacePortToken : public OSObject {
    OSDeclareDefaultStructors(IOSurfacePortToken)
public:
    IOSurfaceRoot *fRoot;       /* retained */
    W8Surf        *fSurf;       /* accounted via fSurf->refs & fSurf->globalUse under fRoot->fLock */
    bool           fAccounted;

    static IOSurfacePortToken *withSurfaceLocked(IOSurfaceRoot *root, W8Surf *surf);
    void free() APPLE_KEXT_OVERRIDE;
};
```

- `withSurfaceLocked(root, surf)` (called while holding `root->fLock`): calls `OSObject::init()`, `root->retain()`, increments `surf->refs++` and `surf->globalUse++`, sets `fAccounted = true`. If `copyPortNameForObjectInTask` subsequently fails, `mCreateMachPort` immediately calls `token->release()`, which runs `free()` to roll back `globalUse` and `refs`.
- `IOSurface.m` cutover:
  - Delete `Z2PortEntry`, `gZ2Ports`, `Z2PortWatcherThread`, `Z2_QUERY_ID`, and `Z2_REPLY_ID` completely (`Frameworks/IOSurface/IOSurface.m:1047-1160`).
  - `IOSurfaceCreateMachPort(IOSurfaceRef s)`: calls `IOConnectCallScalarMethod(conn, kW8SelCreateMachPort, &inId, 1, &outPort, &outCnt)` and returns `(mach_port_t)outPort` (or `MACH_PORT_NULL` on error).
  - `IOSurfaceLookupFromMachPort(mach_port_t port)`: returns `NULL` if `port == MACH_PORT_NULL`; calls `IOConnectCallMethod(conn, kW8SelLookupMachPort, &inPort, 1, NULL, 0, &outId, &outCnt, &info, &infoSize)`, maps backing memory via `IOConnectMapMemory64(conn, (uint32_t)outId, mach_task_self(), &addr, &mapSize, kIOMapAnywhere)`, and wraps the result in a retained `_IOSurface` CF instance (dropping the `kW8SelLookupMachPort` `Rec` ref on `CFRelease` via `kW8SelRelease`, identical to `IOSurfaceLookup`).

---

## 3. Deliverable 1B: 248-Byte (`0xf8`) SkyLight Event Record & Input Routing Protocol

### 3.1 Proven Host Facts vs `INFO_NEEDED` Boundaries

| Fact | Proven Value | Source |
|---|---|---|
| `SLSEventRecord` total size | `248` bytes (`0xf8`) | `spec: Docs/specs/skylight-abi-audit.md` Sec. 3 (`SLSClearEvent` zeroes `0xf8` bytes) |
| `CGEventCreateData` / `SLEventCreateData` flattened CFData length | `200` bytes (`0xc8`) | `spec: Docs/specs/skylight-missing-4.md` row 11 |
| `SLSGetEventPort` connection wakeup message | `24`-byte header-only Mach message (`msgh_id = 0`, `msgh_size = 24`) delivered to `c->client[0]` | `spec: Docs/arm64/W7.md`, `spec: Docs/specs/skylight-mig.md` |
| Exact internal Apple field offsets within `0x00..0xf7` | `INFO_NEEDED: internal field offsets of Apple's 248-byte SLSEventRecord and 200-byte SLEventCreateData buffer (sources tried: macOS 15/26 SDK CoreGraphics/CGEventTypes.h, Apple open source IOHIDFamily, host probes W6/W7)` | Per `AGENTS.md`, never guess closed struct offsets; stock Cocoa apps consume events via `CGEvent*` / `NSEvent` accessors rather than peeking raw `SLSEventRecord` offsets |
| Exact Apple MIG `msgh_id` used inside `SLSGetNextEventRecordInternal` | `INFO_NEEDED: Apple private event-dequeue MIG msgh_id (sources tried: W6/W7 MIG traces)` | Implemented in Eden `CARenderProto` range (`CA_MSG_DEQUEUE_EVENT = 50110`) |

### 3.2 Exact C Layout: `SLSEventRecord` (`248` Bytes)

Defined in `CoreServices/SkyLightServer/CARenderProto.h` (shared by `SkyLightServer`, `SkyLight.framework`, and `CoreGraphics.framework`). Every 64-bit integer and IEEE-754 `double` sits on a natural 8-byte boundary so zero unaligned loads occur on arm64:

```c
/* Provenance: total size 248B (spec: Docs/specs/skylight-abi-audit.md),
 * 200B serialized prefix (spec: Docs/specs/skylight-missing-4.md).
 * Internal field offsets are Eden-private clean-room layout (Apple offsets: INFO_NEEDED). */
#define SLS_EVENT_WIRE_MAGIC   0x534C4556u /* 'SLEV' */
#define SLS_EVENT_WIRE_VERSION 1u

/* Eden internal window-lifecycle pseudo-events carried over SLSEventRecord
 * when event_type == kCGEventNull (0) and subtype != 0: */
enum {
    kSLSSubtypeNone              = 0,
    kSLSSubtypeWindowActivated   = 0x4501,
    kSLSSubtypeWindowDeactivated = 0x4502,
    kSLSSubtypeWindowExposed     = 0x4503,
    kSLSSubtypeWindowMoved       = 0x4504,
    kSLSSubtypeScreenChanged     = 0x4505
};

/* Delivery flags in wire_tail.delivery_flags */
#define SLS_EVFLAG_MOUSE_GRABBED   (1u << 0)
#define SLS_EVFLAG_KEY_FOCUS       (1u << 1)
#define SLS_EVFLAG_SYNTHETIC       (1u << 2)
#define SLS_EVFLAG_COALESCED       (1u << 3)

typedef struct __attribute__((packed, aligned(8))) SLSEventRecord {
    /* --- 200-byte (0x00..0xc7) CGEventCreateData / SLEventCreateData prefix --- */
    uint32_t magic;              /* 0x00 (  0): SLS_EVENT_WIRE_MAGIC */
    uint16_t version;            /* 0x04 (  4): SLS_EVENT_WIRE_VERSION */
    uint16_t record_size;        /* 0x06 (  6): 248 in-memory, 200 in CFData */
    uint32_t event_type;         /* 0x08 (  8): CGEventType (SDK: CoreGraphics/CGEventTypes.h) */
    uint32_t subtype;            /* 0x0c ( 12): kSLSSubtype* or NSEventSubtype */
    uint64_t timestamp_ns;       /* 0x10 ( 16): monotonic nanoseconds since boot */
    uint64_t event_serial;       /* 0x18 ( 24): monotonic server sequence number */
    double   screen_x;           /* 0x20 ( 32): top-left global screen X (CG points) */
    double   screen_y;           /* 0x28 ( 40): top-left global screen Y (CG points) */
    double   window_x;           /* 0x30 ( 48): hit window top-left relative X */
    double   window_y;           /* 0x38 ( 56): hit window top-left relative Y */
    double   delta_x;            /* 0x40 ( 64): mouse delta X */
    double   delta_y;            /* 0x48 ( 72): mouse delta Y */
    uint64_t flags;              /* 0x50 ( 80): CGEventFlags bitmask */
    uint32_t window_id;          /* 0x58 ( 88): target CGWindowID (0 if desktop) */
    uint32_t mouse_button;       /* 0x5c ( 92): CGMouseButton (0=left, 1=right, 2=center) */
    uint32_t button_mask;        /* 0x60 ( 96): pressed mouse buttons bitmask */
    int32_t  click_count;        /* 0x64 (100): 1=single, 2=double, 3=triple */
    float    pressure;           /* 0x68 (104): 0.0f .. 1.0f */
    uint16_t keycode;            /* 0x6c (108): macOS virtual keycode (kVK_*) */
    uint16_t is_autorepeat;      /* 0x6e (110): 0 or 1 */
    uint16_t uni_len;            /* 0x70 (112): UTF-16 length in uni_chars (0..16) */
    uint16_t unmod_uni_len;      /* 0x72 (114): UTF-16 length in unmod_chars (0..8) */
    uint16_t uni_chars[16];      /* 0x74 (116): UTF-16 characters with modifiers */
    uint16_t unmod_chars[8];     /* 0x94 (148): UTF-16 characters without modifiers */
    uint32_t scroll_is_pixel;    /* 0xa4 (164): 1 = pixel units, 0 = line units */
    double   scroll_dy;          /* 0xa8 (168): vertical scroll delta (Axis 1) */
    double   scroll_dx;          /* 0xb0 (176): horizontal scroll delta (Axis 2) */
    int64_t  target_pid;         /* 0xb8 (184): target process PID */
    uint64_t user_data;          /* 0xc0 (192): kCGEventSourceUserData */

    /* --- 48-byte (0xc8..0xf7) SkyLightServer connection routing tail --- */
    struct {
        uint32_t conn_ticket;    /* 0xc8 (200): target CGSConnectionID */
        uint32_t context_id;     /* 0xcc (204): target window CAContext ID */
        uint32_t hid_usage_page; /* 0xd0 (208): USB HID usage page */
        uint32_t hid_usage;      /* 0xd4 (212): USB HID usage */
        uint64_t sender_id;      /* 0xd8 (216): IOHIDEventSenderID */
        int32_t  window_level;   /* 0xe0 (224): hit-tested CGWindowLevel */
        uint32_t delivery_flags; /* 0xe4 (228): SLS_EVFLAG_* */
        uint64_t reserved[2];    /* 0xe8 (232): zero-padded to 248 bytes */
    } wire_tail;
} SLSEventRecord;

_Static_assert(sizeof(SLSEventRecord) == 248, "SLSEventRecord must be 0xf8 bytes");
_Static_assert(__builtin_offsetof(SLSEventRecord, screen_x) == 32, "8B align screen_x");
_Static_assert(__builtin_offsetof(SLSEventRecord, flags) == 80, "8B align flags");
_Static_assert(__builtin_offsetof(SLSEventRecord, scroll_dy) == 168, "8B align scroll_dy");
_Static_assert(__builtin_offsetof(SLSEventRecord, wire_tail) == 200, "200B CGEventData prefix");
```

### 3.3 `IOHIDEvent` -> `SkyLightServer` Translation, Focus & Doorbell Protocol

1. **HID Ingestion (`SkyLightServer.c:hid_event_cb`)**:
   - Receives `IOHIDEventRef` from `ravyn-hidd` via `IOHIDEventSystemClientScheduleWithRunLoop` (`spec: Docs/hid/W2.md`).
   - **Pointer events (`kIOHIDEventTypePointer`)**:
     - Reads `(dx, dy)` (or absolute tablet coordinates if absolute flag set) and `buttonMask` via `IOHIDEventGetFloatValue` / `IOHIDEventGetIntegerValue`.
     - Updates global cursor `(g_cursor.x, g_cursor.y)` clamped to `[0, disp_w - 1] x [0, disp_h - 1]` and schedules cursor-rect damage redraw if `(x, y)` moved.
     - Computes `CGEventType` transitions from `prev_buttons ^ buttonMask`:
       - Bit 0 `0->1`: `kCGEventLeftMouseDown` (`1`); `1->0`: `kCGEventLeftMouseUp` (`2`); held + move: `kCGEventLeftMouseDragged` (`6`).
       - Bit 1 `0->1`: `kCGEventRightMouseDown` (`3`); `1->0`: `kCGEventRightMouseUp` (`4`); held + move: `kCGEventRightMouseDragged` (`7`).
       - Bit 2..N `0->1`: `kCGEventOtherMouseDown` (`25`); `1->0`: `kCGEventOtherMouseUp` (`26`); held + move: `kCGEventOtherMouseDragged` (`27`).
       - No buttons + move: `kCGEventMouseMoved` (`5`).
     - Multi-click detection: increments `click_count` (`1 -> 2 -> 3`) when `mouseDown` occurs within `500 ms` and `|dx| <= 4, |dy| <= 4` of prior `mouseDown` on the same `window_id` and `mouse_button`; otherwise resets `click_count = 1`.
   - **Scroll events (`kIOHIDEventTypeScroll`)**:
     - Emits `kCGEventScrollWheel` (`22`) with `scroll_dy`, `scroll_dx`, `scroll_is_pixel`.
   - **Keyboard events (`kIOHIDEventTypeKeyboard`)**:
     - Reads USB HID `(usagePage = 0x07, usage)` and `down` (`0` or `1`).
     - Maps USB HID usage `0x04..0xe7` to macOS virtual keycode (`kVK_*`, `SDK: Carbon/HIToolbox/Events.h`) and US-ANSI UTF-16 `uni_chars` / `unmod_chars` via a self-contained static table in `SkyLightServer.c`.
     - Modifier usages (`0xe0..0xe7`, CapsLock `0x39`): updates global `g_modifiers` (`kCGEventFlagMaskShift = 0x00020000`, `Control = 0x00040000`, `Alternate = 0x00080000`, `Command = 0x00100000`, `AlphaShift = 0x00010000`) and emits `kCGEventFlagsChanged` (`12`).
     - Non-modifier keys: emits `kCGEventKeyDown` (`10`) or `kCGEventKeyUp` (`11`).
2. **Hit-Testing, Mouse Grab & Active Focus**:
   - **Pointer Grab**: On `mouseDown`, `g_grab_wid` and `g_grab_ticket` latch to the hit window until all mouse buttons return to `0` (`button_mask == 0`), ensuring drag and `mouseUp` reach the originating window even if the cursor leaves its bounds.
   - **Top-Down Hit-Test** (when `g_grab_wid == 0`): Iterates global onscreen windows front-to-back (descending `(level, sublevel, order_seq)`), choosing the first window whose `(x <= cx < x + w) && (y <= cy < y + h)` and whose `ignores_mouse == 0`. Sets `window_id = win->id`, `window_x = cx - win->x`, `window_y = cy - win->y`.
   - **Click-to-Focus**: On `mouseDown` hitting a window with `level < kCGPopUpMenuWindowLevel (101)` belonging to `conn_B != g_active_conn` (or `win->id != g_active_wid` when `win->can_become_key`):
     - Enqueues `(kCGEventNull, kSLSSubtypeWindowDeactivated, old_wid)` on `g_active_conn` (if alive).
     - Updates `g_active_conn = conn_B`, `g_active_wid = win->id`.
     - Enqueues `(kCGEventNull, kSLSSubtypeWindowActivated, win->id)` on `conn_B` ahead of the `mouseDown` record.
   - **Keyboard Routing**: `kCGEventKeyDown`, `kCGEventKeyUp`, and `kCGEventFlagsChanged` route to `(g_active_conn, g_active_wid)`.
3. **Per-Connection Ring Queue & Doorbell Coalescing**:
   - Each `sconn` maintains a fixed 64-slot ring buffer `SLSEventRecord ev_ring[64]` (`ev_head`, `ev_tail`, `ev_count`, `bool doorbell_armed`).
   - Consecutive `kCGEventMouseMoved` / `*MouseDragged` / `kCGEventScrollWheel` records for the same `window_id` coalesce in place into the newest unread tail slot (`SLS_EVFLAG_COALESCED`), accumulating `delta_x += dx`, `delta_y += dy`, `scroll_dx += sdx`, `scroll_dy += sdy` so rapid mouse motion never drops button/key transitions.
   - When `ev_count` transitions `0 -> 1` (or `doorbell_armed == false`), `SkyLightServer` sends the proven **24-byte header-only Mach wakeup** (`msgh_bits = MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND)`, `msgh_size = 24`, `msgh_remote_port = c->client[0]`, `msgh_id = 0`) with `MACH_SEND_TIMEOUT` (`timeout = 0`, non-blocking so a stalled client can never deadlock `SkyLightServer`) and sets `doorbell_armed = true`.
   - Client runloop wakes on `SLSGetEventPort(cid, &port)`, calls `SLSGetNextEventRecordInternal(cid, &rec)` -> sends `CA_MSG_DEQUEUE_EVENT` (`50110`, up to 4 records batched into a small client-side staging ring in `SkyLight.c`), and `SkyLightServer` resets `doorbell_armed = false` once `ev_count == 0` (or re-rings immediately if `remaining > 0`).

---

## 4. Deliverable 1C: Window Lifecycle, `CAContext` Commit & Compositor Wire Contract

### 4.1 Bootstrap Service Contract (`CoreServices/SkyLightServer/`)

`SkyLightServer.c` `kNames[]` MUST match the 9 MachServices declared in `CoreServices/SkyLightServer/com.apple.WindowServer.plist` (removing `"com.apple.iohideventsystem"` which belongs exclusively to `ravyn-hidd` per `spec: Docs/hid/W2.md`):

1. `com.apple.windowserver.active`
2. `com.apple.windowserver`
3. `com.apple.CARenderServer`
4. `com.apple.CoreDisplay.Notification`
5. `com.apple.CoreDisplay.master`
6. `com.apple.SkyLight.Cursor`
7. `com.apple.WindowServer.Service`
8. `com.apple.accessibility.mediaaccessibilityd`
9. `com.apple.VirtualDisplay`

All 9 bootstrap ports join a single Mach port set `g_pset` alongside every active connection's `sconn->port[0]` and `sconn->port[1]`.

### 4.2 `CGWindowOrderingMode` Enum Fix (`Frameworks/SkyLight/SkyLight.h`)

`host probe: tools/tests/W6-window-probe.c` (line 130, compiled against the macOS SDK) passes `place = 1` to `SLSOrderWindow` to order a window onscreen, matching `SDK: AppKit/NSWindow.h` (`NSWindowOut = 0, NSWindowAbove = 1, NSWindowBelow = -1`). `Frameworks/SkyLight/SkyLight.h` MUST be corrected to:

```c
/* Provenance: SDK: AppKit/NSWindow.h NSWindowOrderingMode & host probe: tools/tests/W6-window-probe.c */
typedef enum {
    kCGSOrderOut   =  0,
    kCGSOrderAbove =  1,
    kCGSOrderBelow = -1
} CGSWindowOrderingMode;
```

Both `SkyLight.c` and `SkyLightServer.c` (`30010`) MUST treat `place == kCGSOrderOut (0)` as ordering out (`onscreen = false`), `place == kCGSOrderAbove (1)` as inserting directly above `otherWid` (or at the top of the window's `(level, sublevel)` band when `otherWid == 0`), and `place == kCGSOrderBelow (-1)` as inserting directly below `otherWid` (or at the bottom of the band when `otherWid == 0`).

### 4.3 Host-Verified `40xxx` Session & `30xxx` Window MIG Messages

All existing host-verified MIG layouts (`spec: Docs/specs/skylight-mig.md`, `spec: Docs/arm64/W6.md`) remain unchanged on the wire:

| Req ID | Rep ID | Operation | Request Layout | Reply Layout | Server State Action |
|---|---|---|---|---|---|
| `40202` | `40302` | `SLSMainConnectionID` / `SLSNewConnection` | `108 B` complex, 5 descriptors (`c0` client event port, `c1` client notify port, 2 null ports, 1 OOL) | `120 B` complex, 2 `MAKE_SEND` descriptors (`p0`, `p1`), `{0,1,ticket,0xa9,0,0x25}` + 36B UUID + NUL | Allocates `sconn`, stores `client[0..1]`, arms `MACH_NOTIFY_NO_SENDERS` (`mscount=1`) on `p0`, adds `p0,p1` to `g_pset`. |
| `40254` | `40354` | Post-connect handshake 1 | `24 B` header | `40 B` `{NDR, kr=0, 0x10}` | No-op ack. |
| `40273` | `40373` | Post-connect handshake 2 | `24 B` header | `48 B` `{NDR, kr=0, 0x4000, 0x4000, 0x8000}` | Shared/display limits ack. |
| `40208` | `40308` | Sub-channel open | `24 B` header | `56 B` complex, 1 `MAKE_SEND` port + `{0,1,counter,0xa9}` | Returns `p1` send right. |
| `40204` | `40304` | `SLSReleaseConnection` | `28 B` `{hdr, NDR_lo}` (or port death `MACH_NOTIFY_NO_SENDERS` on `p0`) | `36 B` `{NDR, kr=0}` | Destroys all `swin` and bound `CAContext`s owned by `sconn`, triggers compositor damage for any onscreen windows, deallocates `client[0..1]`, destroys `p0,p1`. |
| `30263` | `30363` | `SLSNewWindow` | `76 B` complex, 1 OOL region (`36 B`: `{0x80000000, 2, y0, 4, x0, x1, y1, 2, 0x7fffffff}`) + `{0,1,backing(2),x_f32,y_f32,0x109,0,0,0,0x24}` | `68 B` complex, 1 `MOVE_SEND` per-window port + `{0,1,wid,0x000d3457,0x00030007,1,0xdf7d28d9}` | Allocates global `wid`, creates `swin` (`x = x0 + (int)x_f32` or region bounds `(x0, y0, x1-x0, y1-y0)`, `level = 0`, `alpha = 1.0f`, `opaque = 1`, `onscreen = 0`), deallocates OOL region (`mach_vm_deallocate`). |
| `30610` | `30710` | Window post-init 1 | `40 B` `{hdr, 0, 1, wid, val}` | `36 B` `{hdr, 0, 1, 0}` | Stores `win->init_flag = val`. |
| `30025` | *(none)* | Empty shape init (one-way) | `60 B` complex, 12B OOL `{0x80000000,2,0x7fffffff}` + `{0,1,wid,0,0xc}` | One-way | Deallocates OOL buffer. |
| `30006` | *(none)* | `SLSMoveWindow` (one-way) | `44 B` `{hdr, 0, 1, wid, float x, float y}` | One-way | Updates `(win->x, win->y)` in top-left global CG coordinates; unions old and new rects into compositor damage if `win->onscreen`. |
| `30242` | `30342` | `SLSSetWindowShape` | `88 B` complex, 36B OOL region + `{0,1,wid,float ox,float oy,...}` | `36 B` `{hdr, 0, 1, 0}` | Parses 36B box `{x0,y0,x1,y1}`, updates `(win->x, win->y, win->w, win->h)`, marks union of old+new bounds dirty if `win->onscreen`, deallocates OOL buffer. |
| `30010` | `30110` | `SLSOrderWindow` | `44 B` `{hdr, 0, 1, wid, int32_t place, uint32_t otherWid}` | `36 B` `{hdr, 0, 1, 0}` | Reorders `win` in global z-list per Sec. 4.2 (`0`=Out, `1`=Above, `-1`=Below), marks `win` rect dirty, composites immediately to `/dev/fb`. |
| `30059` | `30159` | Window existence check | `36 B` `{hdr, 0, 1, wid}` | `36 B` `{hdr, 0, 1, kr}` | `kr = 0` if `wid` exists, else `KERN_INVALID_ARGUMENT`. |
| `30005` | *(none)* | `SLSReleaseWindow` (one-way) | `36 B` `{hdr, 0, 1, wid}` | One-way | Removes `win` from global z-list, clears focus/grab if held, composites old rect if `onscreen`, destroys per-window port. |

### 4.4 Eden `CARenderProto.h` Extensions (`50107..50114`)

Per `AGENTS.md`, private Apple MIG IDs whose wire layouts have not been captured from a host trace are marked `INFO_NEEDED` and NEVER assigned guessed `30xxx`/`40xxx` numbers. Eden places window-surface binding, window metadata sync, dirty-rect flush, event pull, cursor control, global window-list queries, focus activation, and synthetic `CGEventPost` injection in `CoreServices/SkyLightServer/CARenderProto.h` (`50107..50114`, replies `50207..50214`), accepted on both `com.apple.CARenderServer` and `sconn->port[0]`:

- `INFO_NEEDED: Apple private MIG IDs for SLSSetWindowLevel, SLSSetWindowAlpha, SLSSetWindowOpacity, SLSFlushWindowContentRegion, SLSGetCurrentCursorLocation, SLSGetOnScreenWindowList, SLPostEventRecord (sources tried: macOS SDK headers, W6/W7 probes)`

```c
/* Appended to CoreServices/SkyLightServer/CARenderProto.h (MPL-2.0) */
#define CA_MSG_BIND_WINDOW_CONTEXT  50107 /* reply 50207 */
#define CA_MSG_SET_WINDOW_PARAMS    50108 /* reply 50208 */
#define CA_MSG_FLUSH_WINDOW         50109 /* reply 50209 */
#define CA_MSG_DEQUEUE_EVENT        50110 /* reply 50210 */
#define CA_MSG_CURSOR_OP            50111 /* reply 50211 */
#define CA_MSG_QUERY_WINDOW_LIST    50112 /* reply 50212 */
#define CA_MSG_ACTIVATE_WINDOW      50113 /* reply 50213 */
#define CA_MSG_POST_EVENT           50114 /* reply 50214 */

/* CA_MSG_BIND_WINDOW_CONTEXT flags */
#define CA_BIND_HAS_CONTEXT_ID      (1u << 0)
#define CA_BIND_HAS_SURFACE_ID      (1u << 1)

typedef struct ca_msg_bind_win_req {
    mach_msg_header_t header;       /* 0x00 (24B) */
    uint32_t conn_ticket;           /* 0x18 */
    uint32_t wid;                   /* 0x1c */
    uint32_t context_id;            /* 0x20: CAContext.contextId (0 = unbind/none) */
    uint32_t surface_id;            /* 0x24: global IOSurfaceID backing window (0 = none) */
    uint32_t flags;                 /* 0x28: CA_BIND_* */
    uint32_t reserved;              /* 0x2c */
} ca_msg_bind_win_req_t;
_Static_assert(sizeof(ca_msg_bind_win_req_t) == 48, "ca_msg_bind_win_req_t size");

typedef struct ca_msg_bind_win_rep {
    mach_msg_header_t header;       /* 0x00 (24B) */
    int32_t  status;                /* 0x18 */
    uint32_t bound_generation;      /* 0x1c */
} ca_msg_bind_win_rep_t;
_Static_assert(sizeof(ca_msg_bind_win_rep_t) == 32, "ca_msg_bind_win_rep_t size");

/* Window parameter update flags */
#define CA_WPARAM_LEVEL             (1u << 0)
#define CA_WPARAM_SUBLEVEL          (1u << 1)
#define CA_WPARAM_ALPHA             (1u << 2)
#define CA_WPARAM_OPAQUE            (1u << 3)
#define CA_WPARAM_EVENT_MASK        (1u << 4)
#define CA_WPARAM_TAGS              (1u << 5)

/* Tag bits in ca_msg_win_params_req_t.tags */
#define CA_WTAG_IGNORES_MOUSE       (1ull << 0)
#define CA_WTAG_CANNOT_BECOME_KEY   (1ull << 1)
#define CA_WTAG_HAS_SHADOW          (1ull << 2)

typedef struct ca_msg_win_params_req {
    mach_msg_header_t header;       /* 0x00 (24B) */
    uint32_t conn_ticket;           /* 0x18 */
    uint32_t wid;                   /* 0x1c */
    uint32_t present_mask;          /* 0x20: CA_WPARAM_* bitmask of fields to apply */
    int32_t  level;                 /* 0x24: CGWindowLevel (normal=0, floating=3, mainMenu=24, status=25, modal=8, popUpMenu=101) */
    int32_t  sublevel;              /* 0x28 */
    float    alpha;                 /* 0x2c: 0.0f .. 1.0f */
    uint32_t opaque;                /* 0x30: 1 = opaque fast blit, 0 = premultiplied SourceOver */
    uint32_t reserved;              /* 0x34 */
    uint64_t event_mask;            /* 0x38 */
    uint64_t tags;                  /* 0x40: CA_WTAG_* */
} ca_msg_win_params_req_t;
_Static_assert(sizeof(ca_msg_win_params_req_t) == 72, "ca_msg_win_params_req_t size");

typedef struct ca_msg_win_params_rep {
    mach_msg_header_t header;       /* 0x00 (24B) */
    int32_t  status;                /* 0x18 */
    uint32_t reserved;              /* 0x1c */
} ca_msg_win_params_rep_t;
_Static_assert(sizeof(ca_msg_win_params_rep_t) == 32, "ca_msg_win_params_rep_t size");

typedef struct ca_msg_flush_win_req {
    mach_msg_header_t header;       /* 0x00 (24B) */
    uint32_t conn_ticket;           /* 0x18 */
    uint32_t wid;                   /* 0x1c */
    int32_t  dirty_x;               /* 0x20: window-local top-left X (0,0,0,0 = full window) */
    int32_t  dirty_y;               /* 0x24: window-local top-left Y */
    uint32_t dirty_w;               /* 0x28 */
    uint32_t dirty_h;               /* 0x2c */
} ca_msg_flush_win_req_t;
_Static_assert(sizeof(ca_msg_flush_win_req_t) == 48, "ca_msg_flush_win_req_t size");

typedef struct ca_msg_flush_win_rep {
    mach_msg_header_t header;       /* 0x00 (24B) */
    int32_t  status;                /* 0x18 */
    uint32_t present_seq;           /* 0x1c */
    uint32_t frame_crc;             /* 0x20 */
    uint32_t reserved;              /* 0x24 */
} ca_msg_flush_win_rep_t;
_Static_assert(sizeof(ca_msg_flush_win_rep_t) == 40, "ca_msg_flush_win_rep_t size");

#define CA_DEQUEUE_BATCH_MAX 4

typedef struct ca_msg_dequeue_ev_req {
    mach_msg_header_t header;       /* 0x00 (24B) */
    uint32_t conn_ticket;           /* 0x18 */
    uint32_t max_events;            /* 0x1c: 1 .. CA_DEQUEUE_BATCH_MAX */
} ca_msg_dequeue_ev_req_t;
_Static_assert(sizeof(ca_msg_dequeue_ev_req_t) == 32, "ca_msg_dequeue_ev_req_t size");

typedef struct ca_msg_dequeue_ev_rep {
    mach_msg_header_t header;       /* 0x00 (24B) */
    int32_t  status;                /* 0x18 */
    uint32_t count;                 /* 0x1c: 0 .. CA_DEQUEUE_BATCH_MAX */
    uint32_t remaining;             /* 0x20: unread events still queued on sconn */
    uint32_t reserved;              /* 0x24 */
    SLSEventRecord events[CA_DEQUEUE_BATCH_MAX]; /* 0x28 (4 * 248 = 992B) */
} ca_msg_dequeue_ev_rep_t;
_Static_assert(sizeof(ca_msg_dequeue_ev_rep_t) == 1032, "ca_msg_dequeue_ev_rep_t size");

enum {
    CA_CURSOR_OP_GET_STATE    = 0,
    CA_CURSOR_OP_WARP         = 1,
    CA_CURSOR_OP_SHOW         = 2,
    CA_CURSOR_OP_HIDE         = 3,
    CA_CURSOR_OP_SET_SURFACE  = 4
};

typedef struct ca_msg_cursor_req {
    mach_msg_header_t header;       /* 0x00 (24B) */
    uint32_t conn_ticket;           /* 0x18 */
    uint32_t op;                    /* 0x1c: CA_CURSOR_OP_* */
    double   x;                     /* 0x20 */
    double   y;                     /* 0x28 */
    uint32_t surface_id;            /* 0x30: global BGRA IOSurfaceID for custom cursor */
    uint32_t seed_in;               /* 0x34 */
    float    hot_x;                 /* 0x38 */
    float    hot_y;                 /* 0x3c */
} ca_msg_cursor_req_t;
_Static_assert(sizeof(ca_msg_cursor_req_t) == 64, "ca_msg_cursor_req_t size");

typedef struct ca_msg_cursor_rep {
    mach_msg_header_t header;       /* 0x00 (24B) */
    int32_t  status;                /* 0x18 */
    uint32_t visible;               /* 0x1c */
    double   x;                     /* 0x20 */
    double   y;                     /* 0x28 */
    uint32_t button_mask;           /* 0x30 */
    uint32_t seed_out;              /* 0x34 */
} ca_msg_cursor_rep_t;
_Static_assert(sizeof(ca_msg_cursor_rep_t) == 56, "ca_msg_cursor_rep_t size");

#define CA_WLIST_ONSCREEN_ONLY      (1u << 0)
#define CA_WLIST_HIT_TEST_POINT     (1u << 1)
#define CA_WLIST_MAX_IDS            128

typedef struct ca_msg_wlist_req {
    mach_msg_header_t header;       /* 0x00 (24B) */
    uint32_t caller_ticket;         /* 0x18 */
    uint32_t target_ticket;         /* 0x1c: 0 = all connections */
    uint32_t flags;                 /* 0x20: CA_WLIST_* */
    uint32_t below_wid;             /* 0x24: 0 = from top-most */
    double   hit_x;                 /* 0x28: top-left global screen X */
    double   hit_y;                 /* 0x30: top-left global screen Y */
} ca_msg_wlist_req_t;
_Static_assert(sizeof(ca_msg_wlist_req_t) == 56, "ca_msg_wlist_req_t size");

typedef struct ca_msg_wlist_rep {
    mach_msg_header_t header;       /* 0x00 (24B) */
    int32_t  status;                /* 0x18 */
    uint32_t total_count;           /* 0x1c */
    uint32_t returned_count;        /* 0x20 */
    uint32_t hit_wid;               /* 0x24: front-most matching window when CA_WLIST_HIT_TEST_POINT */
    uint32_t wids[CA_WLIST_MAX_IDS];/* 0x28 (512B, ordered front-to-back) */
} ca_msg_wlist_rep_t;
_Static_assert(sizeof(ca_msg_wlist_rep_t) == 552, "ca_msg_wlist_rep_t size");

typedef struct ca_msg_activate_req {
    mach_msg_header_t header;       /* 0x00 (24B) */
    uint32_t conn_ticket;           /* 0x18 */
    uint32_t wid;                   /* 0x1c: 0 = activate connection without changing key wid */
    int32_t  client_pid;            /* 0x20 */
    uint32_t flags;                 /* 0x24 */
} ca_msg_activate_req_t;
_Static_assert(sizeof(ca_msg_activate_req_t) == 40, "ca_msg_activate_req_t size");

typedef struct ca_msg_activate_rep {
    mach_msg_header_t header;       /* 0x00 (24B) */
    int32_t  status;                /* 0x18 */
    uint32_t active_wid;            /* 0x1c */
    uint32_t active_ticket;         /* 0x20 */
    uint32_t reserved;              /* 0x24 */
} ca_msg_activate_rep_t;
_Static_assert(sizeof(ca_msg_activate_rep_t) == 40, "ca_msg_activate_rep_t size");

/* Synthetic event injection (backs CGEventPost / CGEventPostToPid / SLEventPostEventToPSN) */
enum {
    CA_POST_TAP_HID     = 0,        /* Route through server hit-test / focus router */
    CA_POST_TAP_SESSION = 1,        /* Route through session hit-test / focus router */
    CA_POST_TO_PID      = 2         /* Route directly to connection owning target_pid */
};

typedef struct ca_msg_post_ev_req {
    mach_msg_header_t header;       /* 0x00 (24B) */
    uint32_t conn_ticket;           /* 0x18 */
    uint32_t mode;                  /* 0x1c: CA_POST_* */
    int64_t  target_pid;            /* 0x20: used when mode == CA_POST_TO_PID */
    SLSEventRecord event;           /* 0x28 (248B, 8-byte aligned) */
} ca_msg_post_ev_req_t;
_Static_assert(sizeof(ca_msg_post_ev_req_t) == 288, "ca_msg_post_ev_req_t size");

typedef struct ca_msg_post_ev_rep {
    mach_msg_header_t header;       /* 0x00 (24B) */
    int32_t  status;                /* 0x18 */
    uint32_t delivered_ticket;      /* 0x1c */
} ca_msg_post_ev_rep_t;
_Static_assert(sizeof(ca_msg_post_ev_rep_t) == 32, "ca_msg_post_ev_rep_t size");
```

### 4.5 `CAContext` Attach/Commit & Z-Ordered `IOSurface` Scanout Pipeline

1. **Two Composable Window Content Paths (Unified in `CARenderServerCore`)**:
   - **Path A -- Direct Window `IOSurface` (`CA_BIND_HAS_SURFACE_ID`)**: Standard Cocoa views (`drawRect:` via Onyx2D `O2Surface` wrapping a global `IOSurfaceRef`) bind `surface_id` to `wid` via `CA_MSG_BIND_WINDOW_CONTEXT` (`50107`) and flush damaged regions via `CA_MSG_FLUSH_WINDOW` (`50109`).
   - **Path B -- `CAContext` Layer Tree (`CA_BIND_HAS_CONTEXT_ID`)**: Layer-backed views (`wantsLayer = YES`, `NSViewBackingLayer`, or direct `QuartzCore` clients using `[CAContext remoteContextWithOptions:]`) commit flattened `ca_layer_node_t` trees (`CA_MSG_COMMIT_TREE = 50103`, each node optionally carrying its own `iosurface_id`) and bind `context_id` to `wid` via `CA_MSG_BIND_WINDOW_CONTEXT` (`50107`). When AppKit creates a `CAContext` for an `NSWindow`, the root `CALayer.contents` holds the window's base `IOSurfaceRef` and child `NSViewBackingLayer`s attach as sublayers, so a single `CA_MSG_COMMIT_TREE` composites both traditional `drawRect:` content and sublayer hierarchies in one pass.
   - **Unbound Stand-Alone `CAContext`s** (such as `W7` / `CARenderServer` unit probes that commit `present_now = 1` without creating an `SLSNewWindow`): remain supported as synthetic top-level entries at `(level = ctx->level, x = 0, y = 0)` so all existing `W7` probes remain 100% green.
2. **Global Z-Order Invariant**:
   - `SkyLightServer` maintains a single doubly-linked list of all onscreen `swin` instances across all connections (`MAX_GLOBAL_WINDOWS = 512`), kept sorted bottom-to-top by `(win->level, win->sublevel, z_pos)`.
   - Standard Apple `CGWindowLevel` ordering (`SDK: CoreGraphics/CGWindowLevel.h`):
     - Desktop: `-2147483628` (`kCGDesktopWindowLevel`)
     - Normal app windows: `0` (`kCGNormalWindowLevel`)
     - Floating panels (`NSPanel`): `3` (`kCGFloatingWindowLevel`)
     - Modal panels: `8` (`kCGModalPanelWindowLevel`)
     - Main menu bar: `24` (`kCGMainMenuWindowLevel`)
     - Status bar: `25` (`kCGStatusWindowLevel`)
     - Pop-up / pull-down menus: `101` (`kCGPopUpMenuWindowLevel`)
     - Screen saver / cursor overlay: composited last above all windows.
3. **Dirty-Rect Compositing & Hardware Scanout (`CARenderServerCore.c`)**:
   - Display geometry (`disp_w`, `disp_h`, `disp_bpp`, `disp_stride`) is discovered dynamically at startup from `/dev/fb` (`FBIOGTYPE` + `FBIO_GETLINEWIDTH`, supporting UEFI GOP, QEMU `ramfb`, and `virtio-gpu` without hardcoded resolutions, falling back to `1280x800x32` headless `IOSurface` only when `/dev/fb` is absent).
   - Given damaged screen rectangle `D = clamp(dirty_rect, [0..disp_w, 0..disp_h])`:
     1. Fill `D` in `g_disp.comp_surface` (`BGRA8888`, premultiplied alpha) with the desktop background color (`#1E2229`, neutral dark slate; non-botanical per user UI baseline).
     2. Cache `IOSurfaceRef` handles per `(wid, surface_id)` inside `SkyLightServer` (releasing the old `IOSurfaceRef` only on resize or `SLSReleaseWindow`, avoiding repeated `IOConnectMapMemory64` syscalls per frame).
     3. Walk onscreen `swin`s bottom-to-top whose screen bounds `(win->x, win->y, win->w, win->h)` intersect `D`:
        - Compute intersection `I = intersect(D, win_bounds)`.
        - If `win->opaque && win->alpha >= 0.999f` and bound to a direct `IOSurface` without rounded clipping: `memcpy` each scanline of `I` directly (`4 * I.w` bytes/row).
        - Otherwise: composite premultiplied `BGRA8888` (`out = src * win_alpha + dst * (1 - src_a * win_alpha)`) or rasterize bound `ca_layer_node_t` subtree clipped to `I` translated by `(win->x, win->y)`.
     4. If cursor is visible and `(cursor_x - hot_x, cursor_y - hot_y, cur_w, cur_h)` intersects `D`, alpha-blend either the bound custom cursor `IOSurface` (`CA_CURSOR_OP_SET_SURFACE`) or a built-in 16x24 clean anti-aliased arrow cursor bitmap over `D`.
     5. Copy **only** scanlines `D.y .. D.y + D.h - 1`, columns `D.x .. D.x + D.w - 1` from `g_disp.comp_surface` to `g_disp.fb_map` (`32bpp` direct `memcpy` per row; `16bpp` `BGRA8888 -> RGB565` pack).

---

## 5. Deliverable 2: Exact AppKit Cutover Interface (Zero `WindowServer.backend`)

### 5.1 Coordinate-Space Transform Rule (Single Boundary Principle)

- **AppKit (`NSScreen`, `NSWindow`, `NSEvent locationInWindow`)**: Origin `(0, 0)` is **bottom-left** of the primary screen (`[NSScreen screens][0]`) or window, `+Y` points **up**.
- **SkyLight / CoreGraphics (`SLSNewWindow`, `SLSMoveWindow`, `SLSSetWindowShape`, `SLSEventRecord`, `CGEventGetLocation`)**: Origin `(0, 0)` is **top-left** of the primary display, `+Y` points **down**.
- **Single Boundary Conversion** (implemented once in `NSWindow.m` and `NSEvent_CoreGraphics.m`, using `CGFloat H = CGDisplayPixelsHigh(CGMainDisplayID())`):
  - `NSRect -> SkyLight top-left`: `sls_x = nsFrame.origin.x`, `sls_y = H - (nsFrame.origin.y + nsFrame.size.height)`.
  - `SkyLight top-left rect (sls_x, sls_y, w, h) -> NSRect`: `nsFrame = NSMakeRect(sls_x, H - sls_y - h, w, h)`.
  - `SkyLight screen point (sx, sy) -> AppKit global screen NSPoint`: `NSMakePoint(sx, H - sy)`.
  - `SkyLight window-local point (wx, wy) -> AppKit window-local NSPoint`: `NSMakePoint(wx, winHeight - wy)` (note: Onyx2D's window backing `O2Surface` already stores row `0` at the top of the bitmap, matching `IOSurface` top-to-bottom scanline order with zero pixel-row flipping!).

### 5.2 Complete File-by-File AppKit Seam Replacement

`CoreServices/WindowServer` is untouched. Every link, header, asset, and IPC seam inside `Frameworks/AppKit/` moves cleanly onto `SkyLight`, `QuartzCore`, `CoreGraphics`, and `IOSurface`:

| AppKit File | Legacy `WindowServer` Seam Removed | Phase 4 `SkyLight` + `CAContext` + `IOSurface` Replacement |
|---|---|---|
| `Frameworks/AppKit/Makefile` | `-I${ROOT_SOURCE_DIR}/CoreServices` (line 492), `CGSOrderedWindowNumbers` in `UNDEFINED_OK` (line 508), `WindowServer.backend` in `DIRS` (line 614). | Remove `-I.../CoreServices` and `WindowServer.backend`; add `-framework SkyLight -framework IOSurface` to `LDFLAGS`; drop `CGSOrderedWindowNumbers` from `UNDEFINED_OK` (exported by `SkyLight.c` and forwarded by `CoreGraphics`). |
| `Frameworks/AppKit/NSDisplay.h` & `NSDisplay.m` | `#ifdef __WSRPC #import <WindowServer/message.h> #endif` (`NSDisplay.h:25-27`). | Remove `<WindowServer/message.h>`. `-[NSDisplay screens]` queries `CGGetActiveDisplayList` + `CGDisplayBounds(id)` (`SkyLight` -> `CA_MSG_GET_DISPLAY_INFO 50106`), constructing `NSScreen` with live framebuffer dimensions and `visibleFrame` reserving `24 pt` top menu bar height (`spec: Docs/specs/sls-statusbar-required-space.md`). |
| `Frameworks/AppKit/NSWindow-Private.h` & `Frameworks/AppKit/NSWindow.m` | `#import <WindowServer/{message,rpc}.h>`, `_windowServerRPC`, `shmPath`, `shm_open`, `ftruncate`, `mmap`, `munmap`, `shm_unlink`, `CODE_WINDOW_*` synchronous Mach messages (`NSWindow.m:64-65,246-263,328-382,1152-1160,1277-1340,3134-3195`). | Add ivars `IOSurfaceRef _ioSurface; uint32_t _ioSurfaceID; CAContext *_caContext; CGSWindowID _slsWindowID;`. Allocate backing store via global `IOSurfaceCreate` (`'BGRA'`, `4 B/px`, `kIOSurfaceIsGlobal = kCFBooleanTrue`), wrap `IOSurfaceGetBaseAddress(_ioSurface)` + `IOSurfaceGetBytesPerRow(_ioSurface)` in `O2Surface` + `O2Context_builtin_FT`, register window via `SLSNewWindow(SLSMainConnectionID(), kCGSBackingBuffered, ...)` (`_number = (int)_slsWindowID`), bind `[CAContext remoteContext]` + `_ioSurfaceID` via `SLSWindowBindContextAndSurface` (`50107`), sync level/alpha/opaque/ignoresMouseEvents via `50108`, flush via `SLSFlushWindowContentRegion` (`50109`), order via `SLSOrderWindow` (`30010`), move/resize via `SLSMoveWindow` (`30006`) / `SLSSetWindowShape` (`30242`) + `IOSurface` reallocation on size change, hit-test `[NSWindow windowNumberAtPoint:belowWindowWithWindowNumber:]` via `50112`, query `+mouseLocationOutsideOfEventStream` via `SLSGetCurrentCursorLocation` (`50111`), and release via `SLSReleaseWindow` (`30005`). |
| `Frameworks/AppKit/NSThemeFrame.m` | Hardcoded `/System/Library/CoreServices/WindowServer.app/Contents/Resources/{close,mini,zoom}*.png` image loads (`NSThemeFrame.m:53-70`). | Vector Onyx2D path drawing for standard 12pt x 12pt window controls: active fills `#FF5F57` (close, `#E0443E` 0.5pt stroke), `#FEBC2E` (miniaturize, `#DEA123` stroke), `#28C840` (zoom, `#1AAB29` stroke), inactive fill `#8C8C8C`, and hover dark glyphs (`x`, `-`, `+` in `#4A0002` / `#5C3B00` / `#004D0D`). Zero external PNG dependencies. |
| `Frameworks/AppKit/NSApplication.m` | `#import <WindowServer/{message,rpc}.h>`, `WsAppMessage`, `_wsSvcPort`, `_wsReplyPort`, `machServiceLoop:` secondary thread, `_machEventPipe`, `CODE_APP_*` and `sendMenusToWindowServer` (`CODE_MENU_FOR_APP`). | Attach `CFMachPortRef` wrapping `SLSGetEventPort(SLSMainConnectionID(), &evPort)` directly to `CFRunLoopGetMain()` in `kCFRunLoopCommonModes`, `NSDefaultRunLoopMode`, `NSModalPanelRunLoopMode`, and `NSEventTrackingRunLoopMode` (single-threaded main-runloop pump; zero secondary threads). Drain events via `SLSGetNextEventRecordInternal` -> `CGEventRef` -> `[NSEvent eventWithCGEvent:]` -> `[_display postEvent:e atStart:NO]`. Register process with `_SLPSRegisterWithServer` / `SLSMainConnectionID()`. Render main menu bar in-process via `NSMenuBarWindow` (see Sec. 5.4). |
| `Frameworks/AppKit/NSEvent.subproj/NSEvent_CoreGraphics.m` | Incomplete `+eventWithCGEvent:` stub (missing window lookup, local coordinate flip, clickCount, key characters, scroll deltas, and window activation pseudo-events). | Full conversion from `CGEventRef` (backed by 248B `SLSEventRecord`) to `NSEvent`: resolves `NSWindow *win = [NSApp windowWithWindowNumber:(NSInteger)window_id]`, computes bottom-left `locationInWindow`, maps `CGEventFlags` -> `NSEventModifierFlags` (`1:1` bit positions `16..23`), populates `characters` / `charactersIgnoringModifiers` / `keyCode` / `isARepeat`, populates `scrollingDeltaX` / `scrollingDeltaY` / `hasPreciseScrollingDeltas`, and dispatches `kSLSSubtypeWindowActivated` / `Deactivated` directly to `[win makeKeyWindow]` / `[NSApp _handleServerWindowActivation:]`. |
| `Frameworks/AppKit/NSCursor.m` | Cursor visibility / image stubs not wired to `SkyLightServer`. | `+hide` / `+unhide` call `SLSHideCursor(cid)` / `SLSShowCursor(cid)` (`50111`); `-set` converts `NSImage` CGImage to a small `BGRA` global `IOSurfaceRef` (cached on `NSCursor`) and calls `SLSSetCursorFromSurface(cid, surfID, hotSpot)` (`50111`). |

### 5.3 Interactive Titlebar Drag & Live Resize Without `WindowServer`

Legacy `CoreServices/WindowServer` drew window chrome server-side and moved windows internally. In macOS (and Eden Phase 4), `NSThemeFrame` draws client-side inside the window's `IOSurface`:

- **`-[NSWindow requestMove:]`** (invoked by `NSThemeFrame -mouseDown:` on the titlebar background):
  - Captures initial global mouse location `p0 = [NSEvent mouseLocation]` and initial `frame0 = [self frame]`.
  - Runs a tight modal tracking loop calling `[NSApp nextEventMatchingMask:(NSEventMaskLeftMouseDragged | NSEventMaskLeftMouseUp) untilDate:[NSDate distantFuture] inMode:NSEventTrackingRunLoopMode dequeue:YES]`.
  - On each `NSEventTypeLeftMouseDragged`, computes `newOrigin = NSMakePoint(frame0.origin.x + (p.x - p0.x), frame0.origin.y + (p.y - p0.y))`, clamping top edge below the `24 pt` menu bar, and calls `[self setFrameOrigin:newOrigin]` -> `SLSMoveWindow(cid, _slsWindowID, sls_x, sls_y)` (zero backing-store reallocation, instant compositor blit!).

### 5.4 In-Process Menu Bar & Pull-Down Menus (`NSMenuBarWindow` + `NSMenuWindow`)

`Frameworks/AppKit/NSMenu.subproj/` **already** implements `NSMenuBarView` (`NSMenuBarView.m`), `NSMenuView` (`NSMenuView.m`), `NSMenuWindow` popup creation, and `_trackMenuBarItemAtIndex:withEvent:` (`NSMenu.m`). Legacy `NSApplication.m:sendMenusToWindowServer` bypassed `NSMenuBarView` by serializing titles over `CODE_MENU_FOR_APP` to the frozen `WindowServer`.

Phase 4 replaces `sendMenusToWindowServer` cleanly inside `Frameworks/AppKit/`:

1. When `[NSApp setMainMenu:menu]` is called (and the app becomes active, or on `[NSApp finishLaunching]` for foreground `NSApplicationActivationPolicyRegular` apps), `NSApplication` creates/updates a single borderless private `_menuBarWindow` (`NSBorderlessWindowMask`, frame `(0, screenH - 24, screenW, 24)`, `level = NSMainMenuWindowLevel (24)`, `_cannotBecomeKey = YES` via `CA_WTAG_CANNOT_BECOME_KEY` so clicking the menu bar does not steal key focus from the document window).
2. `_menuBarWindow.contentView` hosts `[[NSMenuBarView alloc] initWithFrame:NSMakeRect(0, 0, screenW, 24)]` bound to `[NSApp mainMenu]`.
3. Clicking a top-bar menu item delivers `NSEventTypeLeftMouseDown` directly to `_menuBarWindow` -> `NSMenuBarView -mouseDown:` -> highlights the title, creates the pull-down `NSMenuWindow` (`NSBorderlessWindowMask`, `level = NSPopUpMenuWindowLevel (101)`), orders it onscreen via `SLSOrderWindow(..., kCGSOrderAbove, 0)`, tracks `MouseDragged` / `MouseUp` in `NSEventTrackingRunLoopMode`, fires `[item action]` via `[NSApp sendAction:to:from:]`, and closes the `NSMenuWindow` via `SLSOrderWindow(..., kCGSOrderOut, 0)` / `SLSReleaseWindow`.

---

## 6. Deliverable 3: Self-Contained Single-Directory Fleet Lane Briefs & `<2s` Differential Probes

Per `AGENTS.md` (arm64-first, bulk code writing vs single bulk tester, strict host-then-guest pass criteria), each lane owns **one source directory** for implementation edits, compiles only its target (`cmake --build --preset arm64 --target <target> -j2`), never boots QEMU directly, and pairs with a self-contained `<2s` C/ObjC differential probe under `tools/tests/` queued via `fleet/test-requests/<lane>.md`.

Dependency DAG across the four lanes:

```text
[P4-IOSURFACE-PORTLIFE]          [P4-SKYLIGHT-SERVER]
(Kernel/Extensions/IOSurface/)   (CoreServices/SkyLightServer/)
   |                                       |
   | (+ companion W8 userland switch       | (publishes CARenderProto.h 50107..50114
   |  in Frameworks/IOSurface/)            |  & 248B SLSEventRecord)
   v                                       v
   +------------------> [P4-SKYLIGHT-CLIENT]
                        (Frameworks/SkyLight/)
                                   |
                                   v
                        [P4-APPKIT-CUTOVER]
                        (Frameworks/AppKit/)
```

---

### Lane 1: `P4-IOSURFACE-PORTLIFE`

- **Single-Directory Write Ownership**: `Kernel/Extensions/IOSurface/`
  - Files modified:
    - `Kernel/Extensions/IOSurface/Info.plist` (add `com.apple.kpi.private` `8.0.0` to `OSBundleLibraries`)
    - `Kernel/Extensions/IOSurface/IOSurfaceRoot.cpp` (implement `IOSurfacePortToken`, add selectors `11` `mCreateMachPort` and `12` `mLookupMachPort`, keep selectors `0..10` ABI-compatible so staged rootfs images continue working before and after userland switch)
  - Companion userland handoff (`P4-IOSURFACE-USER`, `Frameworks/IOSurface/` only: `W8IOSurfaceABI.h` + `IOSurface.m` deleting `Z2PortWatcherThread` and calling selectors `11`/`12`, plus updating `tools/tests/W8-compare.py` `KNOWN` set to empty `{}`).
- **Build Target**: `cmake --build --preset arm64 --target IOSurfaceRoot -j2` (and `IOSurface` for companion userland handoff).
- **Implementation Checklist**:
  1. Declare `IOSurfacePortToken : public OSObject` in `IOSurfaceRoot.cpp` holding retained `IOSurfaceRoot *fRoot` and pointer `W8Surf *fSurf`.
  2. In `mCreateMachPort` (selector `11`, `1 scalarIn -> 1 scalarOut`): verify caller `IOSurfaceUserClient` holds a `Rec` for `surfaceID`; under `fRoot->fLock`, create `IOSurfacePortToken` (`s->refs++`, `s->globalUse++`), unlock, call `IOUserClient::copyPortNameForObjectInTask(current_task(), token, &portName)`, set `args->scalarOutput[0] = portName`, and `token->release()` creation ref.
  3. In `mLookupMachPort` (selector `12`, `1 scalarIn -> 1 scalarOut + 80B W8SurfaceInfo`): call `IOUserClient::copyObjectForPortNameInTask(current_task(), (mach_port_name_t)args->scalarInput[0], &obj)`, `OSDynamicCast(IOSurfacePortToken, obj)`, attach/increment `Rec` on caller `IOSurfaceUserClient` (`r->refs++`, `s->refs++`), copy `W8SurfaceInfo` + `s->id`, and `obj->release()`.
  4. In `IOSurfacePortToken::free()`: acquire `fRoot->fLock`, decrement `fSurf->globalUse` and `fSurf->refs`, call `fRoot->maybeDestroyLocked(fSurf)`, unlock, `fRoot->release()`, `OSObject::free()`.
  5. Verify `IOSurfaceUserClient::dropAllRecords()` no longer touches `globalUse` for kernel Mach port tokens (only explicit `r->uses` incremented via `kW8SelIncUse` are subtracted on client death).
- **`<2s` Host-vs-Guest Differential Probe (`tools/tests/P4-iosurface-portlife.c` + existing `tools/tests/W8-iosurface.c`)**:
  - Links only `-framework IOSurface -framework CoreFoundation`, runs in `<80 ms` on both macOS host and arm64 guest with zero sleeps:
    1. **Check 1 (`PORT_TYPE_SEND_ONLY`)**: Create global `64x64` `'BGRA'` `IOSurfaceRef`, call `p1 = IOSurfaceCreateMachPort(s)` and `p2 = IOSurfaceCreateMachPort(s)`; verify `p1 != p2`, `mach_port_type(mach_task_self(), p1, &ptype)` equals `MACH_PORT_TYPE_SEND` (zero `MACH_PORT_TYPE_RECEIVE` bit in user space), and `IOSurfaceIsInUse(s) == true`.
    2. **Check 2 (`INDEPENDENT_TOKEN_DEALLOC`)**: Deallocate `p1`; verify `IOSurfaceIsInUse(s) == true` (`p2` is still alive). Deallocate `p2`; verify `IOSurfaceIsInUse(s) == false` synchronously on the very next instruction (`MACH_NOTIFY_NO_SENDERS` fired synchronously in `mach_port_deallocate`).
    3. **Check 3 (`CREATOR_DEATH_SURVIVAL`)**: `fork()` child; child creates global `IOSurface`, writes magic `0x4544454E` at pixel `(0,0)`, creates `bport = IOSurfaceCreateMachPort(bs)`, sends `bport` (`MACH_MSG_TYPE_MOVE_SEND`) to parent over inherited Mach port, releases `CFRelease(bs)`, and calls `_exit(0)`. Parent `waitpid()`s for child exit, then verifies:
       - `mach_port_type(mach_task_self(), bport)` is still `MACH_PORT_TYPE_SEND` (NOT `DEAD_NAME`),
       - `looked = IOSurfaceLookupFromMachPort(bport)` is non-NULL,
       - `*(uint32_t *)IOSurfaceGetBaseAddress(looked) == 0x4544454E`,
       - `IOSurfaceIsInUse(looked) == true`,
       - `mach_port_deallocate(mach_task_self(), bport)` drops `IOSurfaceIsInUse(looked)` to `false` immediately.
    4. **Check 4 (`W8_ZERO_DIFF`)**: Existing `tools/tests/W8-iosurface` + `W8-compare.py` reports `known=0 bad=0`.

---

### Lane 2: `P4-SKYLIGHT-SERVER`

- **Single-Directory Write Ownership**: `CoreServices/SkyLightServer/`
  - Files modified:
    - `CoreServices/SkyLightServer/CARenderProto.h` (add `SLSEventRecord` 248B struct + `_Static_assert`s and message structs `50107..50114` / `50207..50214`)
    - `CoreServices/SkyLightServer/CARenderServerCore.h` & `CARenderServerCore.c` (z-ordered global window compositor, cached `IOSurfaceLookup` handles, dirty-rect scanout blit + cursor overlay to `/dev/fb`)
    - `CoreServices/SkyLightServer/SkyLightServer.c` (trim `kNames[]` to 9 plist services; fix `30010` ordering `Out=0/Above=1/Below=-1`; arm `MACH_NOTIFY_NO_SENDERS` on `sconn->port[0]` for connection reaping; implement `50107..50114`; implement `IOHIDEvent -> SLSEventRecord` translation, hit-testing, click-to-focus, mouse grab, 64-slot ring coalescing, and 24B `msgh_id=0` doorbell)
- **Build Target**: `cmake --build --preset arm64 --target SkyLightServer -j2`
- **Implementation Checklist**:
  1. Remove `"com.apple.iohideventsystem"` from `kNames[]` in `SkyLightServer.c` so all 9 bootstrap check-ins succeed cleanly alongside `ravyn-hidd`.
  2. Arm `mach_port_request_notification(mach_task_self(), c->port[0], MACH_NOTIFY_NO_SENDERS, 1, c->port[0], MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev)` on connection creation (`40202`) and reap all `swin`s, bound `CAContext`s, and `c->client[0..1]` send rights on `msgh_id == MACH_NOTIFY_NO_SENDERS` (`70`).
  3. Upgrade `swin` to global z-ordered registry (`MAX_GLOBAL_WINDOWS = 512`) with `(x, y, w, h, level, sublevel, alpha, opaque, tags, event_mask, context_id, surface_id, cached_surf, onscreen, order_seq)`.
  4. Implement `50107` (`BIND_WINDOW_CONTEXT`), `50108` (`SET_WINDOW_PARAMS`), `50109` (`FLUSH_WINDOW`), `50110` (`DEQUEUE_EVENT`), `50111` (`CURSOR_OP`), `50112` (`QUERY_WINDOW_LIST`), `50113` (`ACTIVATE_WINDOW`), and `50114` (`POST_EVENT`).
  5. Wire `hid_event_cb` (`Pointer`, `Keyboard`, `Scroll`) and `50114` (`POST_EVENT`) -> hit-test / grab / focus -> `SLSEventRecord` ring -> 24B `msgh_id=0` doorbell on `c->client[0]`.
- **`<2s` Host-vs-Guest Differential Probe (`tools/tests/P4-skylight-compositor-probe.c`)**:
  - Links `-framework SkyLight -framework IOSurface -framework CoreGraphics -framework CoreFoundation` (runs in `<150 ms`):
    1. **Host & Guest Public/SLS Parity Checks**:
       - Opens two independent connections `c1 = SLSNewConnection(0, &cid1)` and `c2 = SLSNewConnection(0, &cid2)`; verifies `cid1 != 0 && cid2 != 0 && cid1 != cid2` and `SLSGetEventPort(cid1, &ep1) == 0 && ep1 != 0`.
       - Creates `w1` (`100, 100, 200, 200`, level `0`) on `cid1` and `w2` (`150, 150, 200, 200`, level `0`) on `cid2`, orders `w1` in (`kCGSOrderAbove = 1`), then `w2` above `w1` (`kCGSOrderAbove = 1, w1`), queries onscreen window order and hit-test at `(120, 120)` -> `w1`, `(175, 175)` -> `w2`; raises `w1` to `kCGFloatingWindowLevel (3)` and verifies `(175, 175)` now hits `w1`; orders `w1` out (`kCGSOrderOut = 0`) and verifies `(175, 175)` hits `w2` again.
       - `fork()`s a child connection that creates an onscreen window and calls `_exit(0)` without `SLSReleaseWindow`; parent waits `50 ms` (`waitpid` + one round-trip RPC) and verifies the dead child's `wid` was automatically reaped from the onscreen window list.
    2. **Compositor Pixel Verification (via `CGWindowListCreateImage` / compositor readback)**:
       - Binds red opaque `IOSurface` (`0xFFFF0000` BGRA -> Blue=0, Green=0, Red=255, Alpha=255) to bottom window `w_bot` and 50%-alpha green premultiplied `IOSurface` (`0x80008000`) to overlapping top window `w_top`, flushes, and verifies the composited overlap pixel equals `0xFF00807F` (+/- 1 LSB rounding).

---

### Lane 3: `P4-SKYLIGHT-CLIENT`

- **Single-Directory Write Ownership**: `Frameworks/SkyLight/`
  - Files modified:
    - `Frameworks/SkyLight/SkyLight.h` (fix `CGSWindowOrderingMode` to `Out=0, Above=1, Below=-1`; declare `SLSEventRecord`, `SLSGetNextEventRecordInternal`, `SLSWindowBindContextAndSurface`, `SLSFlushWindowContentRegion`, `SLSGetOnScreenWindowList`, `SLSFindWindowByGeometry`, `SLSSetCursorFromSurface`, `CGSOrderedWindowNumbers`)
    - `Frameworks/SkyLight/SkyLight.c` (delete `#include <WindowServer/{message,rpc}.h>` completely; route cursor ops through `CA_MSG_CURSOR_OP 50111`; sync `SLSSetWindowLevel`, `SLSSetWindowAlpha`, `SLSSetWindowOpacity`, `SLSSetWindowEventMask`, `SLSSetWindowTags` via `CA_MSG_SET_WINDOW_PARAMS 50108`; implement `SLSFlushWindow*` via `50109`; implement `SLSGetNextEventRecordInternal` + `SLEventCreateNextEvent` / `CGEventCreateData` 200B prefix bridge via `50110`; implement `SLEventPostEvent` / `SLEventPostEventToPSN` / `SLPostEventRecord` via `50114`; implement `SLSGetOnScreenWindowList`, `CGSOrderedWindowNumbers`, and `SLSFindWindowByGeometry` via `50112`; sync `_SLPSSetFrontProcessWithOptions` via `50113`; keep Freedom-policy `SLPreflightListenEventAccess` / `SLRequestListenEventAccess` / `SLPreflightScreenCaptureAccess` returning `true` tagged `FREEDOM`)
- **Build Target**: `cmake --build --preset arm64 --target SkyLight -j2`
- **Implementation Checklist**:
  1. Remove all `#include <WindowServer/...>` headers from `SkyLight.c`; verify `rg 'WindowServer/' Frameworks/SkyLight/` returns zero matches.
  2. Fix `kCGSOrderOut = 0, kCGSOrderAbove = 1, kCGSOrderBelow = -1` in `SkyLight.h` and `SkyLight.c`.
  3. Wire `SLSGetCurrentCursorLocation`, `SLSWarpCursorPosition`, `SLSShowCursor`, `SLSHideCursor`, `SLSSetCursorFromSurface`, and `SLSGetGlobalCursorDataSize` to `CA_MSG_CURSOR_OP` (`50111`).
  4. Wire `SLSGetNextEventRecordInternal(cid, void *out248)` (`SLSClearEvent` zeroes `248 B`) to client-staged `CA_MSG_DEQUEUE_EVENT` (`50110`), wire `SLEventPostEvent` / `SLEventPostEventToPSN` / `SLPostEventRecord` (`CGEventPost` / `CGEventPostToPid`) to `CA_MSG_POST_EVENT` (`50114`), and bridge `SLEventCreateData` (`200 B` prefix) / `SLEventCreateFromData`.
  5. Export `CGSOrderedWindowNumbers` alongside `SLSGetOnScreenWindowList` (`CA_MSG_QUERY_WINDOW_LIST 50112`) so both existing AppKit call sites and stock third-party frameworks resolve cleanly.
- **`<2s` Host-vs-Guest Differential Probe (`tools/tests/P4-skylight-client-probe.c`)**:
  - Compiled against dynamically resolved `SkyLight.framework` + `CoreGraphics.framework` (`dlsym` for private `SLS*` symbols so the exact same C file compiles cleanly with host `clang` on macOS and guest toolchain, `<120 ms` runtime):
    1. **Check 1 (`EVENT_RECORD_SIZE_248_AND_DATA_200`)**: Allocates 264B canary buffer (`0xAA`), calls `SLSClearEvent(buf + 8)`, verifies bytes `[8..255]` (`248 B`) are `0x00` while canary bytes `[0..7]` and `[256..263]` remain `0xAA`. Creates a `CGEventCreateKeyboardEvent(NULL, 0, true)` and verifies `CFDataGetLength(CGEventCreateData(NULL, ev)) == 200` and round-tripping via `CGEventCreateFromData` preserves `CGEventGetType`, `CGEventGetIntegerValueField(kCGKeyboardEventKeycode)`, and `CGEventGetFlags`.
    2. **Check 2 (`WINDOW_LIFECYCLE_AND_ORDER_MODES`)**: Verifies `SLSMainConnectionID() != 0`, `SLSNewWindow` -> `SLSOrderWindow(..., 1 /*Above*/, 0)` -> `SLSGetOnScreenWindowList` contains `wid`, `SLSSetWindowLevel(..., 3)` -> `SLSGetWindowLevel` returns `3`, `SLSSetWindowAlpha(..., 0.5f)` -> `SLSGetWindowAlpha` returns `0.5f`, `SLSOrderWindow(..., 0 /*Out*/, 0)` removes `wid` from onscreen list, `SLSReleaseWindow` succeeds.
    3. **Check 3 (`CURSOR_OPS_NO_WS`)**: Calls `SLSWarpCursorPosition(cid, 320.0, 240.0)` and `SLSGetCurrentCursorLocation(cid, &pt)`, verifying `pt.x == 320.0 && pt.y == 240.0` (on headless/VM guest and active host session).
    4. **Check 4 (`FREEDOM_ACCESS_APIS`)**: Verifies `CGPreflightScreenCaptureAccess()` and `CGPreflightListenEventAccess()` return `true` in EdenOS (tagged `FREEDOM` where an un-entitled terminal binary on macOS returns `false`, per `AGENTS.md` Freedom policy).

---

### Lane 4: `P4-APPKIT-CUTOVER`

- **Single-Directory Write Ownership**: `Frameworks/AppKit/`
  - Files modified:
    - `Frameworks/AppKit/Makefile`
    - `Frameworks/AppKit/NSDisplay.h`, `Frameworks/AppKit/NSDisplay.m`
    - `Frameworks/AppKit/NSScreen.m`
    - `Frameworks/AppKit/NSWindow-Private.h`, `Frameworks/AppKit/NSWindow.m`
    - `Frameworks/AppKit/NSThemeFrame.m`
    - `Frameworks/AppKit/NSApplication.m`
    - `Frameworks/AppKit/NSEvent.subproj/NSEvent_CoreGraphics.m`
    - `Frameworks/AppKit/NSCursor.m`
- **Build Target**: `cmake --build --preset arm64 --target AppKit -j2`
- **Implementation Checklist**:
  1. Remove all `<WindowServer/...>` imports, `shm_open` backing-store code, `WsAppMessage`, `machServiceLoop:` thread, and `WindowServer.app/Contents/Resources/*.png` paths; verify `rg 'WindowServer' Frameworks/AppKit/` returns zero functional references.
  2. Implement global `IOSurface` window backing store + `O2Surface` + `[CAContext remoteContext]` + `SLSNewWindow` / `SLSOrderWindow` / `SLSMoveWindow` / `SLSSetWindowShape` / `SLSFlushWindowContentRegion` / `SLSReleaseWindow` in `NSWindow.m`, applying the Sec. 5.1 Y-flip at the `NSWindow <-> SLS` boundary.
  3. Draw vector Onyx2D close/miniaturize/zoom controls in `NSThemeFrame.m` and implement client-driven modal titlebar dragging in `-[NSWindow requestMove:]`.
  4. Replace `machServiceLoop:` in `NSApplication.m` with a main-runloop `CFMachPortRef` source on `SLSGetEventPort(SLSMainConnectionID(), &port)` added to `kCFRunLoopCommonModes` + modal/event-tracking modes, draining `SLSEventRecord -> CGEventRef -> [NSEvent eventWithCGEvent:]`.
  5. Wire in-process `_menuBarWindow` (`level = NSMainMenuWindowLevel = 24`, `24 pt` height, hosting `NSMenuBarView` + `NSMenuWindow` pull-downs at `level = NSPopUpMenuWindowLevel = 101`) when `[NSApp setMainMenu:]` is active.
- **`<2s` Host-vs-Guest Differential Probe (`tools/tests/P4-cocoa-cutover-probe.m`)**:
  - **Compiled once on the macOS host** with stock Apple `/usr/bin/clang -arch arm64 -fobjc-arc -framework Cocoa -framework QuartzCore -framework CoreGraphics` (zero Eden headers, proving CANON Phase 4 `UNMODIFIED-COCOA-GATE` binary compatibility) and executed unmodified on both the macOS host and EdenOS arm64 guest in `<400 ms` (auto-terminates via `NSTimer` with a hard 1.5s watchdog):
    1. **Check 1 (`SCREEN_AND_APP_BOOTSTRAP`)**: Calls `[NSApplication sharedApplication]`, `[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular]`, verifies `[[NSScreen screens] count] >= 1`, `mainScreen.frame.size.width >= 640`, and `mainScreen.visibleFrame.size.height <= mainScreen.frame.size.height - 20`.
    2. **Check 2 (`WINDOW_RENDER_AND_LAYER_BACKING`)**: Creates a titled `NSWindow` (`320x200` at `(100, 200)`), attaches a custom `NSView` subclass whose `-drawRect:` fills pure blue (`[NSColor colorWithSRGBRed:0 green:0 blue:1 alpha:1]`) plus a child `NSView` with `wantsLayer = YES` and `layer.backgroundColor = CGColorCreateGenericRGB(1, 0, 0, 1)`, sets `[NSApp setMainMenu:testMenu]` with a `"File" -> "Ping"` `NSMenuItem` (`action:@selector(onMenuPing:)`), and calls `[win makeKeyAndOrderFront:nil]`. Verifies `[win windowNumber] > 0`, `[win isVisible] == YES`, and `CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly, kCGNullWindowID)` contains `[win windowNumber]`.
    3. **Check 3 (`SYNTHETIC_CLICK_AND_KEY_DISPATCH`)**: Inside the first `CFRunLoop` timer tick after display, posts synthetic `CGEventCreateMouseEvent` (`LeftMouseDown` + `LeftMouseUp` at the window's content center) and `CGEventCreateKeyboardEvent` (`KeyDown` + `KeyUp` for `'a'`, keycode `0`) via `CGEventPostToPid(getpid(), ev)` (traversing `50114 CA_MSG_POST_EVENT` -> `SkyLightServer` -> 24B `msgh_id=0` doorbell -> `50110 CA_MSG_DEQUEUE_EVENT` -> `[NSEvent eventWithCGEvent:]`), verifying `-mouseDown:`, `-mouseUp:`, and `-keyDown:` fire on `pthread_main_np() == 1` with `[[event characters] isEqualToString:@"a"]` and matching window-local coordinates.
    4. **Check 4 (`MENU_OPEN_AND_ACTION`)**: Invokes menu bar tracking / `[mainMenu performKeyEquivalent:]` (Cmd+P) and synthetic click on the `"File"` menu bar rect `(24, 12)`, verifying `NSMenuDelegate -menuWillOpen:` and `onMenuPing:` fire in order and `[NSApp terminate:nil]` exits `0` with identical `CHECK 1..4 PASS` lines on host and guest.
