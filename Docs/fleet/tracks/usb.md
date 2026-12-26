# Track: USB host & family fixes

Branch: `track/usb` (worktree `tracks/usb/EdenOS`), branched from `track/amd64-boot` (`2d660422a`, which includes `cc5811bd6` on `EdenXHCIPort`). (The earlier note about uncommitted work on `track/laptop-usb` was outdated and has been removed.) Rules: `AGENTS.md`, section "Tracks".

Tracks `IOUSBFamily` and `EdenXHCIPort` transfer-layer defects discovered during `BT-1` review that block real USB Bluetooth hardware (and any other driver relying on variable-length Interrupt-IN/Bulk-IN transfers or per-call timeouts).

## Current defects (verified against base `2d660422a`)
- `IOUSBPipe::Read`, `IOUSBPipeV2::Read`, `IOUSBPipe::ControlRequest`, `IOUSBController::Read`/`DeviceRequest`, `EdenXHCIUSBBus::UIMDeviceRequest`/`UIMReadWrite`, and `EdenXHCIPort::{bulkTransfer,interruptTransfer}` do not propagate actual transferred byte counts back to callers (or compute `bufferSizeRemaining` properly).
- `EdenXHCIPort::configureInterruptInEndpoint` clamps `intrMaxPkt` to `64` and `EdenXHCIPort::interruptTransfer` returns at most one endpoint `wMaxPacketSize` packet per transfer, truncating multi-packet Interrupt-IN transfers (e.g. 257-byte Bluetooth HCI events).
- Per-call `noDataTimeout` / `completionTimeout` (and `reqCount`) values are ignored by `IOUSBController` and replaced with hardcoded values (`1000 ms` control in `EdenXHCIPort::controlTransfer`, `20 ms` interrupt and `5000 ms` bulk in `EdenXHCIUSBBus::UIMReadWrite`).
- `EdenXHCIUSBBus::UIMReadWrite` and `EdenXHCIPort::controlTransfer` free DMA bounce buffers immediately on timeout while the TRB is still queued on the xHCI ring, without issuing Stop Endpoint + Set TR Dequeue Pointer, creating a DMA use-after-free.
- `EdenXHCIUSBBus::UIMAbortPipe` returns `kIOReturnSuccess` without cancelling pending transfers, so `IOUSBPipe::Abort()` cannot wake a blocked read during teardown.
- `EdenXHCIUSBBus::UIMDeviceRequest` and `EdenXHCIUSBBus::UIMReadWrite` (bulk path) return `kIOReturnError` instead of `kIOUSBTransactionTimeout` on timeout, causing `IOUSBPipe::Read`/`Write` to mark the pipe stalled until `ClearStall()`.
- `EdenXHCIPort::configureBulkEndpoints` required both Bulk-IN and Bulk-OUT endpoints at once, `EdenXHCIUSBBus` used a single `fBulkConfigured` boolean per slot (blocking the second bulk direction), and `IOUSBDevice::GetPipeZero` created pipe 0 via the 4-argument `IOUSBPipe::ToEndpoint` overload (leaving the device pointer unset).

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `USB-1` | `IOUSBFamily` / `EdenXHCIPort` transfer layer drops actual lengths, truncates Interrupt-IN to one packet, ignores timeouts, frees timed-out DMA bounce buffers without Stop EP + Set TR Deq, has a no-op `UIMAbortPipe`, stalls pipes on timeout, and blocks independent bulk IN/OUT pipe setup | Fix all seven transfer-layer defects below across `IOUSBFamily` and `EdenXHCIPort` and preserve data across timeouts/stops/short packets (blocks `BT-1` on real hardware) | READY FOR REVIEW |

## Detailed findings for `USB-1` (line numbers on `2d660422a`)

1. **Actual byte count (`bytesRead` / `wLenDone`) not returned for control, bulk, and interrupt:**
   - `Kernel/Extensions/IOUSBFamily/src/IOUSBPipe.cpp:695-705` (`IOUSBPipe::Read`) and `Kernel/Extensions/IOUSBFamily/src/IOUSBPipeV2.cpp:122-128` (`IOUSBPipeV2::Read`) initialize `*bytesRead = reqCount` and pass `&IOUSBSyncCompletion`; `IOUSBPipe.cpp:1244-1255,1294-1305` (`ControlRequest`) initializes `request->wLenDone = request->wLength` and passes `&IOUSBSyncCompletion`.
   - `Kernel/Extensions/IOUSBFamily/src/IOUSBController.cpp:17` defines `IOUSBSyncCompletion` as an empty function (`{ }`), `IOUSBController::Read` (`IOUSBController.cpp:137-143`) passes `buffer->getLength()` instead of remaining bytes, and `IOUSBController::DeviceRequest` (`IOUSBController.cpp:67-76,120-134`) passes `wLenDone` instead of remaining bytes.
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIUSBBus.cpp:99-115` (`UIMDeviceRequest`) calls `fPort->controlTransfer` without capturing `&done` and overwrites `request->wLenDone = request->wLength`, even though `EdenXHCIPort::controlTransfer` (`EdenXHCIPort.cpp:1515-1522,1551`) already tracks `shortResidual` for EP0.
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIPort.cpp:1716-1755` (`interruptTransfer`) and `:1767-1848` (`bulkTransfer`) ignore the 24-bit residual field (`evStatus & 0xFFFFFF`) in the xHCI Transfer Event TRB and never return actual transferred lengths.
   - **Required fix:** Propagate actual transferred lengths (including short packets) from xHCI Transfer Event TRBs through `EdenXHCIPort::{controlTransfer,interruptTransfer,bulkTransfer}` and `EdenXHCIUSBBus::{UIMDeviceRequest,UIMReadWrite}` back to `IOUSBController`, `IOUSBPipe`, and `IOUSBPipeV2` (`bytesRead`, `wLenDone`, and async `bufferSizeRemaining`).

2. **Interrupt-IN returns at most one max-size packet (and clamps `intrMaxPkt` to 64):**
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIPort.cpp:1699-1713` (`configureInterruptInEndpoint`) clamps `reportLen` to `64`, and `EdenXHCIPort.cpp:1716-1755` (`interruptTransfer`) arms a single Normal TRB of `intr.intrMaxPkt` bytes and copies at most `min(intr.intrMaxPkt, len)` bytes.
   - USB Bluetooth HCI events can be up to 257 bytes (`2B` header + `255B` parameters) while Full-Speed/High-Speed Interrupt-IN `wMaxPacketSize` is typically 16 or 64 bytes.
   - **Required fix:** Support multi-packet Interrupt-IN transfers up to the requested length (with `TRB_ISP | TRB_IOC` terminating on a short packet or full requested length, returning exact bytes received) while keeping single-packet HID reports (`EdenXHCIHID`) working with zero regression.

3. **Caller timeouts are ignored:**
   - `Kernel/Extensions/IOUSBFamily/src/IOUSBController.cpp:78-92` (`DeviceRequest` timeout overloads) and `:145-169` (`Read`/`Write` timeout overloads) discard `noDataTimeout`, `completionTimeout`, and `reqCount`.
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIPort.cpp:1508` hardcodes `1000 ms` in `controlTransfer`.
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIUSBBus.cpp:128,142` hardcodes `20 ms` for interrupt reads and `5000 ms` for bulk reads/writes.
   - `EdenXHCIPort::waitTransferEvent` (`EdenXHCIPort.cpp:923-957`) counts loop iterations instead of monotonic elapsed time, which can expire early on spurious wakeups.
   - **Required fix:** Thread `noDataTimeout` / `completionTimeout` (and `reqCount`) through `IOUSBController` and `EdenXHCIUSBBus` into `EdenXHCIPort::{controlTransfer,interruptTransfer,bulkTransfer}`, honouring caller timeouts using monotonic deadlines and keeping today's defaults when `0` is passed.

4. **Timed-out or aborted transfer left on xHCI ring before freeing DMA buffer:**
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIUSBBus.cpp:132-148` allocates a contiguous DMA `bounce` buffer, passes it to `fPort->bulkTransfer`, and unconditionally calls `bounce->release()` on return — even when `bulkTransfer()` timed out with the TRB still queued on the xHCI endpoint ring.
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIPort.cpp:1508-1549` (`controlTransfer`) similarly frees `xferMem` on timeout without stopping or advancing the EP0 dequeue pointer.
   - If the USB device completes the transfer later, the xHCI controller DMAs directly into freed kernel memory.
   - **Required fix:** On timeout or abort across control, bulk, and interrupt endpoints, issue xHCI Stop Endpoint (falling back to Reset Endpoint if halted) followed by Set TR Dequeue Pointer to remove the pending TD from the ring before releasing the DMA buffer.

5. **`UIMAbortPipe()` is a no-op and cannot wake blocked reads:**
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIUSBBus.cpp:85-88` (`EdenXHCIUSBBus::UIMAbortPipe`) returns `kIOReturnSuccess` and does nothing.
   - `IOUSBPipe::Abort()` therefore cannot wake a blocked synchronous read, so teardown waits up to `5 s` for an idle bulk read to time out.
   - **Required fix:** Cancel any pending transfer on the endpoint's xHCI ring (Stop Endpoint + Set TR Dequeue Pointer) and wake the blocked caller immediately with `kIOReturnAborted`.

6. **Timeout returns `kIOReturnError`, stalling the pipe:**
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIUSBBus.cpp:112-114` (`UIMDeviceRequest`) and `:142-149` (`UIMReadWrite` bulk path) return `kIOReturnError` when `controlTransfer()` or `bulkTransfer()` times out.
   - `Kernel/Extensions/IOUSBFamily/src/IOUSBPipe.cpp:708-715,903-911` (`IOUSBPipe::Read`/`Write`) sets `_CORRECTSTATUS = kIOUSBPipeStalled` for every synchronous error except `kIOUSBTransactionTimeout` and `kIOReturnAborted`, causing subsequent transfers to fail with `kIOUSBPipeStalled` until `ClearStall()`.
   - **Required fix:** Return `kIOUSBTransactionTimeout` (never `kIOReturnError` or `kIOReturnTimeout`) on control, bulk, and interrupt timeouts, while keeping real I/O errors (`TRB_CC_STALL`, `TRB_CC_USB_TX_ERR`, etc.) as errors.

7. **Independent Bulk-IN / Bulk-OUT pipe setup and `IOUSBDevice::GetPipeZero` device pointer (fixed in `2dfa9d77b`):**
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIPort.cpp:1605-1647` (`configureBulkEndpoints`) unconditionally computed both `inDCI = inEp * 2 + 1` and `outDCI = outEp * 2` and set `ic->control.addFlags = (1 << 0) | (1 << inDCI) | (1 << outDCI)` while zeroing `ic->slot`. Because `UIMOpenPipe()` opens one endpoint direction at a time, calling `configureBulkEndpoints()` with `inEp = 0` or `outEp = 0` attempted to configure an invalid DCI (`0` or `1`) and dropped existing slot context entries.
   - `Kernel/Extensions/EdenXHCIPort/EdenXHCIUSBBus.{h,cpp}` (`fBulkConfigured[64]`, `UIMOpenPipe:41-59`) tracked bulk configuration with a single boolean per slot, so opening Bulk-IN prevented a subsequent Bulk-OUT `UIMOpenPipe()` call on the same slot from configuring the OUT ring (and vice versa).
   - `Kernel/Extensions/IOUSBFamily/src/IOUSBDevice.cpp:394` (`IOUSBDevice::GetPipeZero`) called the 4-argument `IOUSBPipe::ToEndpoint(&_endpointZero, _speed, _address, _controller)` overload, leaving `_expansionData->_device` unset instead of binding `this` via `IOUSBPipe::ToEndpoint(&_endpointZero, this, _controller, NULL)`.
   - **Fix (in `2dfa9d77b`):** Made `configureBulkEndpoints()` preserve `dc->slot` and `maxDCI` and configure `inEp` and/or `outEp` independently, split `fBulkConfigured[64]` into `fBulkInConfigured[64]` and `fBulkOutConfigured[64]`, and updated `IOUSBDevice::GetPipeZero()` to pass `this`.

## Blocks & Follow-ups
- `BT-1` (`Docs/fleet/tracks/bluetooth.md`): `ACCEPTED, HARDWARE TEST BLOCKED BY USB-1`.
- **Bluetooth driver follow-up (do not change on `track/usb`):** `EdenUSBBluetoothHCI` must keep partial bulk data returned alongside `kIOUSBTransactionTimeout` (i.e. when `Read()` returns `kIOUSBTransactionTimeout` with `bytesRead > 0`, pass those bytes into the ACL reassembly path rather than discarding them).

## Resolution & Verification (`track/usb`, base `2d660422a`)

### Commits on `track/usb`
- `5c1932e71`: Re-verified `USB-1` findings against `track/amd64-boot` (`2d660422a`) and removed outdated `track/laptop-usb` note.
- `2dfa9d77b`: Added ASan+UBSan xHCI simulator test harness (`tools/tests/unittests/usb/`) exercising the real `IOUSBFamily` and `EdenXHCIPort` sources (no mocked `IOUSBPipe` or `IOUSBController`), and fixed Finding #7 (`configureBulkEndpoints` independent IN/OUT setup, split `fBulkInConfigured`/`fBulkOutConfigured`, and `IOUSBDevice::GetPipeZero`).
- `28f979523` (F1): Propagated actual transferred byte counts (`bytesRead`, `wLenDone`, async `bufferSizeRemaining`) for control, bulk, and interrupt pipes including short packets.
- `5cccac502` (F2): Supported multi-packet Interrupt-IN transfers (e.g. 257-byte Bluetooth HCI events) up to requested length via `TRB_ISP | TRB_IOC` while preserving single-packet HID boot reports.
- `86573b7a6` (F3): Threaded `noDataTimeout`, `completionTimeout`, and `reqCount` through `IOUSBController` -> `EdenXHCIUSBBus` -> `EdenXHCIPort` with monotonic deadlines (`clock_get_uptime` / `clock_interval_to_deadline`); `0` retains defaults (`1000 ms` control, `20 ms` interrupt, `5000 ms` bulk).
- `10e7f7b01` (F4): Added `EdenXHCIPort::stopAndDequeueEndpoint()` (Stop Endpoint, Reset Endpoint fallback if halted, then Set TR Dequeue Pointer) before releasing DMA buffers on control, bulk, and interrupt timeout/abort.
- `e2cf00117` (F5): Implemented `EdenXHCIPort::abortEndpoint()` and wired `EdenXHCIUSBBus::UIMAbortPipe` to cancel pending xHCI transfers and wake blocked callers immediately with `kIOReturnAborted`.
- `28577cdc7` (F6): Returned `kIOUSBTransactionTimeout` on control, bulk, and interrupt timeouts (never `kIOReturnError` or `kIOReturnTimeout`, leaving pipes unstalled), preserved `kIOUSBPipeStalled` / `kIOReturnIOError` on real xHCI errors, fixed `recoverHaltedEndpoint()` ring selection for EP0 and Interrupt-IN, and mirrored `IOUSBPipe`'s sync-error stall rule in `IOUSBPipeV2`.
- `69c4b3d80`: Recorded round-1 `USB-1` verification evidence.
- `5651b18eb` (R1–R4 tests): Extended `xhci_sim` (packet-by-packet delivery across cancel, completion-just-before-Stop, unanswered Stop with Context State Error on Set TR Dequeue while running, single-event short-packet mode) and added failing-first tests `r1`–`r4`.
- `e18df9c8d` (Review item 1): Kept Interrupt-IN TD and endpoint-owned DMA buffer queued across idle timeouts so subsequent reads collect multi-packet events without cancelling mid-event; cancel only on abort, pipe close, device removal, or changed request length.
- `6c854be1e` (Review item 2): Updated `stopAndDequeueEndpoint()` and its control, bulk, and interrupt callers to drain and inspect transfer events for the active TD after Stop Endpoint: return `kIOReturnSuccess` with full data if the TD completed before Stop took effect, or copy partial bytes and report exact `bytesRead`/`wLenDone` alongside `kIOUSBTransactionTimeout` or `kIOReturnAborted`.
- `c369bf9cc` (Review item 3): Checked `stopAndDequeueEndpoint()` and `recoverHaltedEndpoint()` return status on control, bulk, and interrupt paths; when cancellation is unconfirmed, retain the DMA buffer on a per-slot deferred-reclaim list until slot disable (`freeSlotResources`) or controller teardown instead of freeing it while the controller may still DMA into it.
- `ceed02190` (Review item 4): Accepted a short-packet event (`TRB_CC_SHORT_PACKET`) on any TRB of the current chained TD as immediate TD completion (matching QEMU `xhci_xfer_report` single-event semantics), and ignored stale events belonging to older TDs on the ring.
- `96d31de03` (Round 3 review items 1–5 + hot-unplug race): Refused new transfers on going-away slots before touching ring/DMA state (and kept the going-away flag until re-address), reported 0 bytes for stale `STOPPED` / `STOPPED_SHORT_PACKET` events, retained device context and rings until reset when Disable Slot is unconfirmed (clearing DCBAA first), returned `kIOReturnTimeout` when `abortEndpoint` fails to quiesce a transfer, matched slots by recorded root port so bulk-only slots tear down on unplug, and added the QEMU USB disk-removal-during-read test to `HB-L6-usb-xhci-gate.sh`.

### Verification logs (stored in `../build/evidence/`)
- **Unit tests (real `IOUSBFamily` + `EdenXHCIPort` vs xHCI simulator, ASan + UBSan):**
  - Round 1 before (`usb1-unit-before.log`): 6/6 FAIL (`f1`–`f6`).
  - Round 1 after (`usb1-unit-after.log`): `f1`–`f6` PASS (0 failures).
  - Round 2 before (`usb1-r2-unit-before.log`, on `5651b18eb`): `f1`–`f6` PASS; `r1`–`r4` FAIL:
    - `r1`: `maxPkt=64` delivered `44/60` intact 257-byte events; `maxPkt=16` delivered `0/60`.
    - `r2`: completion-just-before-Stop lost reports (`R2a` Interrupt `0/20`, `R2b` Bulk `0/10`, `R2c` Control `0/5`); Bulk-IN 5 ms polls delivered `1/100` intact (`R2d`); all 6 partial-on-Stop checks returned `0` bytes.
    - `r3`: all 5 unanswered-Stop/Reset cases (`R3a`–`R3e`) freed DMA buffers while transfers remained active (`dmaAfterFree > 0`).
    - `r4`: single-event short-packet on 128 KB chained TD (`1000` bytes returned) timed out (`0xe0004021`, `bytesRead=0`) on both Bulk-IN (`R4a`) and Interrupt-IN (`R4b`).
  - Round 2 after (`usb1-r2-unit-after.log`, on `ceed02190`): `ALL 10 CASES PASSED (ASan + UBSan clean)`:
    - `f1`–`f6`: PASS.
    - `r1`: `maxPkt=64` `60/60` intact; `maxPkt=16` `60/60` intact; changed-length and abort cancel paths PASS.
    - `r2`: `R2a` `20/20`, `R2b` `10/10`, `R2c` `5/5`, `R2d` `100/100` (`6400/6400` bytes across `77` partial timeouts), all 6 partial-on-Stop checks PASS.
    - `r3`: `R3a`–`R3e` PASS (0 DMA writes to freed memory; deferred buffers freed only on slot disable/teardown).
    - `r4`: `R4a` Bulk-IN `kr=0x0 bytesRead=1000`, `R4b` Interrupt-IN `kr=0x0 bytesRead=1000`, `R4c` dual-event stale-event filtering PASS on both Bulk-IN and Interrupt-IN.
- **Dual-arch kext build & link (`usb1-r2-kext-build.log`):**
  - `arm64`: `IOUSBFamily.kext` and `EdenXHCIPort.kext` rebuilt, `plutil -lint` OK, `verify-bin.sh arm64` PASS, linked into `sysroot-arm64/System/Library/Kernels/kernelcache` via `tools/image/kcgen.py --format coalesced` (without `--allow-unresolved-kernel`: `18268160` bytes, `30` kexts, `7` library kexts, `0` unresolved symbols).
  - `amd64` (`x86_64`): `IOUSBFamily.kext` and `EdenXHCIPort.kext` rebuilt, `plutil -lint` OK, `verify-bin.sh x86_64` PASS (`0` leaks, `0` AVX). `tools/image/kcgen.py` is arm64-only (`CPU_TYPE_ARM64`), and no `amd64` kernelcache builder exists in this repository (`tools/mkimage.sh` loads raw `kernel` + on-disk kexts via in-kernel `kxld` on `amd64`); `amd64` kext linkage was verified both statically via `tools/compat/kxld-symcheck --sysroot ../build/sysroot-amd64 --arch x86_64` (`PASS: 44 kexts verified against kernel`, `0` unresolved) and live via in-kernel `kxld` during the `amd64` QEMU boot.
- **QEMU USB Mass Storage & HID regression gates (`tools/tests/HB-L6-usb-xhci-gate.sh`):**
  - `arm64` (`usb1-r2-qemu-arm64.log`): PASS (`22s`; xHCI init, USB MSC 256 KB write/fsync/F_FULLFSYNC SHA-256 roundtrip `5ba81343...` + clean unmount, USB kbd + tablet `IOHIDEventService`, `0` panics).
  - `amd64` (`usb1-r2-qemu-amd64.log`): PASS (`55s`; xHCI init, USB MSC 256 KB write/fsync/F_FULLFSYNC SHA-256 roundtrip `5ba81343...` + clean unmount, USB kbd + tablet `IOHIDEventService`, `0` panics).
- **QEMU USB keyboard press & release verification (`usb1-r2-qemu-kbd.log`):**
  - Booted `arm64` QEMU with `qemu-xhci` + `usb-kbd` as the sole keyboard (no `virtio-keyboard-pci`), opened `EdenXHCIKeyboardService` directly via `IOHIDEventServiceUserClient` (`IOSharedDataQueue`), and injected 16 real key presses and 16 releases (letters `e`, `d`, `e`, `n`, space, digits `1`, `2`, `Shift_L` + `a` chord, `Return`, 2-key rollover `q` down / `w` down / `q` up / `w` up, `Backspace`, `Tab`, `Up`, `Escape`).
  - Result: `32/32` events received (`16` presses `down=1`, `16` releases `down=0`) in exact order with `0` dropped events and `0` kernel panics/`SIGSEGV`.
- **Desktop gate:** desktop did not come up, cause unknown, not tested on the base branch. Track branch uses `build/gui-gate/paused` and `HB-GUI-interact-gate.sh --arch arm64 --build-only`.
- **Laptop USB image (`P1-HW-1`, built from `ed91032ca`):**
  - Built via `HB-P1-HW-1-laptop-usb-build-gate.sh` (`P1_HW_1_OUT=tracks/usb/artifacts/p1-hw-1-laptop-usb`, log `usb1-p1-hw-1-build-gate.log`): PASS (including negative truncated-image and GPT-corruption checks).
  - Image path: `tracks/usb/artifacts/p1-hw-1-laptop-usb/usb.img` (`tracks/amd64-boot/artifacts` left untouched).
  - Size: `665845760` bytes (`635 MiB`, GPT + FAT32 ESP `RAVYNUSB` + `400 MiB` `ravyn/root.img`, `boot-args=rd=md0`).
  - SHA-256: `95adf9e1e58ca03da5d83a05c8b63681955979cf40d6a7a14c519b202fb69329`.
  - In-image kext match (extracted from `usb.img` ESP `::/System/Library/Extensions/` and verified byte-for-byte with `cmp` and `shasum -a 256` against `../build/sysroot-amd64` built from `ed91032ca`):
    - `EdenXHCIPort`: `cbc7942061c5a99502d0c932ffde31e5e1fbed5fcba4ac8fb0bedec2427829d5` (`194296` bytes), `Info.plist`: `df2e556182066b7e1569118b36712bac16c4ce442fb33b142e45b64951b471fe`.
    - `IOUSBFamily`: `197dc37922187d5ddcd145d300761520c9c62b9557d68e509c514abe144eaf19` (`215328` bytes), `Info.plist`: `f97f3df172b436ddb29d536d27a4712990ee1aa0987226799cb0dcbe009ecfc1`.
  - QEMU `amd64` emulated USB-stick boot (`usb1-p1-hw-1-qemu-boot.log`, `usb1-p1-hw-1-loader.log`): booted a CoW copy of `usb.img` on `qemu-xhci` (`usb-storage`, `bootindex=0`, `q35`, `Skylake-Client`, `8G`, `4` vCPUs, OVMF). OVMF booted `BOOTX64.EFI`, staged `49` kexts and the `400 MiB` `rd=md0` ramdisk, wrote `\ravyn\loader.log` (`191` lines), XNU `x86_64` probed `EdenXHCIPort` (`pci1b36,d`) and enumerated the USB stick (`slot 1`, SuperSpeed, `bulkIn=ep1(1024)` / `bulkOut=ep2(1024)`, `usbdisk0` `1300480` x `512` B), mounted `md0`, started `launchd[1]`, reached `login:` at `35.2s`, and brought `WindowServer` to `A0WS-READY` (`0` panics/`SIGSEGV`). Original `usb.img` SHA-256 verified unchanged afterward.

### Round 3 review fixes (commit `96d31de03`)
- **Simulator suite (`usb1-r3-unit-before.log`, `usb1-r3-r5-before.log`, `usb1-r3-r5-after.log`, `usb1-r3-unit-after.log`, ASan + UBSan):**
  - Before fixes: `f1`–`f6` and `r1`–`r4` PASS; new `r5`–`r9` FAIL (r5 UBSan/ASan invalid access in `bulkTransfer` during unplug, r6 bulk-only slot not cleaned up, r7 stale STOPPED event reported non-zero bytes, r8 `abortEndpoint` returned success while a transfer stayed active, r9 ASan heap-use-after-free on unconfirmed Disable Slot) — 5/15 PASS.
  - After fixes: `ALL 15 CASES PASSED (ASan + UBSan clean)`.
  - `r5` includes `R5a`–`R5d` unplug during bulk IN/OUT, control, interrupt IN; `R5e` new-transfer refusal on a going-away slot; and `R5f` post-teardown refusal after rings are released (`kIOReturnNoDevice`). `R5f` failed before the race fix with status `0xe00002bc` (`usb1-r3-r5-before.log`) and passes after (`usb1-r3-r5-after.log`).
- **Dual-arch kext build, kernelcache link and linkage check (`usb1-r3-kext-build.log`):**
  - `arm64`: `IOUSBFamily.kext` + `EdenXHCIPort.kext` rebuilt from clean object dirs, `plutil -lint` OK, `verify-bin.sh arm64` PASS, `kcgen.py` coalesced kernelcache `18268160` bytes / `30` kexts / `7` library kexts / `0` unresolved (`B1-kc: PASS`, SHA-256 prefix `b17038f0dd123cde`).
  - `amd64` (`x86_64`): rebuilt from clean object dirs, `plutil -lint` OK, `verify-bin.sh x86_64` PASS (`0` leaks, `0` AVX), `tools/compat/kxld-symcheck --sysroot ../build/sysroot-amd64 --arch x86_64` PASS (`44` kexts verified against kernel).
- **QEMU USB gates with new disk-removal-during-read test (`usb1-r3-qemu-arm64.log`, `usb1-r3-qemu-amd64.log`):**
  - `HB-L6-usb-xhci-gate.sh` now attaches QMP (`-qmp unix:...`) and gives the USB stick device `id=usbstickdev`. After the normal roundtrip/unmount checks, the probe opens the raw character device (`/dev/rdiskN...`) and reads in a loop; when it prints `HOT-UNPLUG-READY` the host issues QMP `device_del usbstickdev` and expects a clean read error, `[EdenXHCIPort] hotplug: Port N removed slot=1`, `HOT-UNPLUG-PASS` and `0` panics.
  - `arm64` (HVF): PASS (all 15 checks; `HOT-UNPLUG-PASS iters=258 errno=5`, Port 2 disconnected and slot 1 removed, 0 panics).
  - `amd64` (TCG): PASS (all 15 checks; `HOT-UNPLUG-PASS iters=61 errno=5`, Port 2 disconnected and slot 1 removed, 0 panics).
  - Before the race fix, the same test panicked on `amd64` (`usb1-r3-qemu-amd64-hotplug-panic.log`, `usb1-r3-qemu-amd64-hotplug-panic.serial.log`): general protection fault in `IOMemoryDescriptor::getPhysicalAddress()` called from `EdenXHCIPort::bulkTransfer` on a ring already freed by `freeSlotResources()` (the going-away check ran after ring `getPhysicalAddress()`, and `freeSlotResources()` had cleared `fSlotGoingAway`). Fixed by checking `fSlotGoingAway` under `fEventWaitLock` before reading or dereferencing ring pointers and keeping the flag set until `addressDevice()` re-arms the slot; `r5f` covers it in the simulator.

### Round 4 review fixes (commit `163ebf65e`)
- **Item 1 (stale disk/device cannot reach a reused slot):**
  - Added per-slot nonzero generation tokens (`fSlotToken[64]`, assigned fresh in `addressDevice()`, cleared in `releaseSlotNubs()`/`freeSlotResources()`) plus token-checked owned transfer variants (`bulkTransferOwned`, `controlTransferOwned`, `interruptTransferOwned`, `abortEndpointOwned`, `recoverHaltedEndpointOwned`, `configure*Owned`, `closeInterruptInEndpointOwned`, token-aware `botTransfer`). `EdenXHCIUSBBus` passes `Endpoint::ownerToken` through `IOUSBController`/`IOUSBDevice`/`IOUSBPipe`, and `IOUSBPipe`/`IOUSBDevice` reject inactive devices with `kIOReturnNoDevice`.
  - On port disconnect `releaseSlotNubs()` clears `fMSC[]`, `fDiskNubs[]`, `fUSBDevices[]` and the slot token under `fEventWaitLock`, invalidates/terminates/detaches the disk nub and generic `IOUSBDevice`; `fSlotGoingAway` stays set until re-address. The `EdenXHCIMassStorageDisk` keeps its token and `fInvalidated` flag, propagates `kIOReturnNoDevice` through `scsiReadWrite10()`/`doAsyncReadWrite()`/`doSynchronize()`/`botTransfer()`, and does not retry or recover after `NoDevice`. Updated the stale comment above `hotplugThread()`.
  - `IOMediaBSDClient::terminate()` now removes the devfs block/char names immediately for an open minor (while keeping the obsolete minor for the open vnode so stale writes fail through the terminated driver); `MinorTable::remove()` tolerates already-removed nodes. This makes the unplugged `/dev/disk*` nodes disappear even with the old fd still open.
- **Item 2 (stalled transfer marked finished too early):**
  - `bulkTransfer()` now leaves `fXferActive` set through `recoverHaltedEndpointInternal()` on STALL and clears it only after recovery returns.
  - `recoverHaltedEndpointInternal()` claims/owns `fXferActive` itself for standalone callers (ClearPipeStall, CSW retry), checks slot token/going-away before RESET_EP, ClearFeature and Set TR Dequeue, and skips recovery/retries on stale slots.
  - `interruptTransfer()` keeps active through report-buffer use/cc handling and runs STALL recovery before clearing; `controlTransfer()` audit confirmed active is held across inline Stop/Reset/Set TR Dequeue and all exit paths.
- **Simulator (ASan + UBSan, `usb1-r4-unit-before.log` / `usb1-r4-unit-after.log`):**
  - Before (`163ebf65e` parent): 15/17 PASS; `r10` FAIL (6 failures: old `fMSC/fDiskNubs` not cleared, old read/write reached the new disk, 3 transfers on new bulk OUT), `r11` FAIL (3 failures: active cleared before STALL recovery, teardown freed context early, standalone recovery did not mark active).
  - After: `ALL 17 CASES PASSED (ASan + UBSan clean)`; `r10` unplugs the slot-3 disk, replugs a second disk onto the same slot, verifies old read/write complete with `kIOReturnNoDevice`, zero OUT transfers reach the new disk, and new disk I/O works; `r11` covers STALL inside bulk transfer held in RESET_EP across unplug and standalone recovery across unplug.
- **Dual-arch kext build and linkage (`usb1-r4-kext-build.log`):**
  - `arm64`: `IOUSBFamily.kext`, `EdenXHCIPort.kext`, `IOStorageFamily.kext` rebuilt from clean object dirs, `plutil -lint` OK, `verify-bin.sh arm64` PASS; `kcgen.py` coalesced kernelcache relinked (`B1-kc: PASS`, SHA-256 prefix `e768e3603bf5db43`).
  - `amd64` (`x86_64`): same three kexts rebuilt from clean object dirs, `plutil -lint` OK, `verify-bin.sh x86_64` PASS (`0` leaks, `0` AVX); `kxld-symcheck --sysroot ../build/sysroot-amd64 --arch x86_64` PASS (`44` kexts verified against kernel).
- **QEMU USB gates (`usb1-r4-qemu-arm64-before.log`, `usb1-r4-qemu-arm64.log`, `usb1-r4-qemu-amd64.log`):**
  - Before (`arm64`): old `/dev/disk1s1`/`/dev/rdisk1s1` node stayed present and old-fd write returned `512` bytes (reached new disk); replug cycles failed after QMP drive removal. After fixing stale ownership/terminate + IOMediaBSDClient + QMP blockdev reuse:
  - `arm64` (HVF): PASS, all `23/23` checks, `0` kernel panics. `HOT-UNPLUG-NODE-GONE dev=/dev/disk1s1 raw=/dev/rdisk1s1`; second disk size `8388608`, SHA-256 `e75b80b6816508a650a9526746c8992aaf1f80760d684ac1ba5ab82320b8d0a0`; old fd write `ret=-1 errno=6`; second disk SHA unchanged; `20/20` unplug/replug cycles verified size/pattern with `REPLUG-ALL-PASS cycles=20`.
  - `amd64` (TCG, approved): PASS, all `23/23` checks, `0` kernel panics; same size/SHA/old-fd/no-change checks on `/dev/disk0s1` (`/dev/rdisk0s1`), old fd write `ret=-1 errno=6`, `20/20` cycles verified, `REPLUG-ALL-PASS cycles=20`.

### Untested without physical hardware
- Real Intel AX201 (`8087:0026`) USB Bluetooth traffic (multi-packet 257-byte HCI events, ACL bulk transfers, firmware download and re-enumeration).
- Real xHCI silicon quirks (Intel PCH/Ice Lake/Tiger Lake xHCI Stop Endpoint / Set TR Dequeue timing, unanswered Stop / Context State Error handling on real controllers, ERDP EHB handling, MSI/MSI-X edge cases, split 64-bit MMIO registers).
- Physical USB hot-unplug mid-transfer on real xHCI silicon (the QEMU model's disk-removal-during-read path passes on `arm64` and `amd64`), and SuperSpeed hub port resets / endpoint halts.

## Log
- `USB-1` (opened from `BT-1` review of `fcf01783c`): Recorded initial four `IOUSBFamily` / `EdenXHCIPort` transfer-layer defects.
- `USB-1` (updated from `BT-1` review of `a0685d03c`): Added findings #5 (`UIMAbortPipe()` no-op) and #6 (`kIOReturnError` on bulk timeout stalling the pipe).
- `USB-1` (rebased onto `track/amd64-boot` `2d660422a` on `track/usb`): Removed outdated `track/laptop-usb` note, re-verified all six findings and line numbers against `2d660422a`, and began baseline testing and implementation.
- `USB-1` (round 1, commits `2dfa9d77b`..`28577cdc7`): Implemented F1–F6 and Finding #7; ASan+UBSan tests `f1`–`f6` and dual-arch `HB-L6-usb-xhci-gate.sh` passed.
- `USB-1` (round 2, commits `5651b18eb`..`ceed02190`): Fixed persistent Interrupt-IN TD across idle timeouts, preserved completed/partial data on Stop Endpoint, retained DMA buffers on unconfirmed cancel, completed chained TDs on first short-packet event and ignored stale events; all 10 ASan+UBSan tests (`f1`–`f6`, `r1`–`r4`), dual-arch kext build/link, dual-arch `HB-L6-usb-xhci-gate.sh`, and live QEMU USB keyboard press/release verification (`32/32`) passed. Recorded Finding #7, Bluetooth follow-up, and desktop gate status. Status: `READY FOR REVIEW`.
- `USB-1` (accepted at `ed91032ca`): Review accepted; status set to `ACCEPTED, AWAITING HARDWARE TEST`. Built laptop USB image via `HB-P1-HW-1-laptop-usb-build-gate.sh` (`tracks/usb/artifacts/p1-hw-1-laptop-usb/usb.img`, `665845760` bytes, SHA-256 `95adf9e1e58ca03da5d83a05c8b63681955979cf40d6a7a14c519b202fb69329`), confirmed `EdenXHCIPort` and `IOUSBFamily` inside the image match `ed91032ca` byte-for-byte, and booted a copy in QEMU `amd64` from `qemu-xhci` (`usb-storage`) through `BOOTX64.EFI`, `EdenXHCIPort`/`usbdisk0`, `md0` mount, `launchd`, `login:` (`35.2s`), and `WindowServer` (`A0WS-READY`, `0` panics).
- `USB-1` (round 3, commit `96d31de03`): Fixed the unplug-during-transfer races (refuse new transfers before ring DMA, keep the going-away flag until re-address), stale stop-event byte counts, unconfirmed Disable Slot retention with DCBAA cleared first, `abortEndpoint` timeout reporting, and bulk-only slot teardown by root port; added the QEMU USB disk-removal-during-read test. All 15 ASan+UBSan simulator cases, dual-arch kext build/link, and `arm64` + `amd64` `HB-L6-usb-xhci-gate.sh` (including hot-unplug reads, 0 panics) passed. Status: `READY FOR REVIEW`.
- `USB-1` (round 4, commit `163ebf65e`): Fixed stale disk/device ownership with per-slot generation tokens, owned transfer paths, `fMSC[]`/`fDiskNubs[]`/`fUSBDevices[]` cleanup and disk/device termination on unplug, immediate devfs node removal for open minors, and kept `fXferActive` set through STALL recovery in bulk/interrupt/control/CSW-retry paths. All 17 ASan+UBSan simulator cases, dual-arch rebuild + kernelcache/linkage checks, and `arm64` + `amd64` USB gates (23/23 checks each, old node gone, second disk size/SHA unchanged after stale fd write, 20/20 replug cycles, 0 panics) passed. Status: `READY FOR REVIEW`.
