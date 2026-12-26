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

## Work items
| # | Ticket | Problem | Required work | Status |
|---|---|---|---|---|
| 1 | `USB-1` | `IOUSBFamily` / `EdenXHCIPort` transfer layer drops actual lengths, truncates Interrupt-IN to one packet, ignores timeouts, frees timed-out DMA bounce buffers without Stop EP + Set TR Deq, has a no-op `UIMAbortPipe`, and stalls pipes on timeout | Fix all six transfer-layer defects below across `IOUSBFamily` and `EdenXHCIPort` (blocks `BT-1` on real hardware) | IN PROGRESS |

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

## Blocks
- `BT-1` (`Docs/fleet/tracks/bluetooth.md`): `ACCEPTED, HARDWARE TEST BLOCKED BY USB-1`.

## Log
- `USB-1` (opened from `BT-1` review of `fcf01783c`): Recorded initial four `IOUSBFamily` / `EdenXHCIPort` transfer-layer defects.
- `USB-1` (updated from `BT-1` review of `a0685d03c`): Added findings #5 (`UIMAbortPipe()` no-op) and #6 (`kIOReturnError` on bulk timeout stalling the pipe).
- `USB-1` (rebased onto `track/amd64-boot` `2d660422a` on `track/usb`): Removed outdated `track/laptop-usb` note, re-verified all six findings and line numbers against `2d660422a`, and began baseline testing and implementation.
