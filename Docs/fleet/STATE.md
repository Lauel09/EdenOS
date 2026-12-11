# Fleet state (maintained by COORD)
last COORD run: 2026-12-11 23:15

Running (7 workers = max-1; COORD has the last slot; all PIDs alive):
- A11 savant: launchd/Sockets fd-passing (D9-D11). r4 FAIL: SCT-OK, launch_msg ENOENT
  follows the Sockets key, daemons never start. Reading r4, fixing launchd/liblaunch.
- A12 deepseek: Foundation + /dev/fb. D12 fdntest SIGSEGV (Foundation arm64), D14 needs
  ramfb GOP (virtio-gpu-pci has no linear FB). Actively narrowing fdntest (fdn-run-5 ok to `file`).
- A13 deepseek: ravyndesk diagnostic desktop. r2 draw-only pixel PASS; full gate (click/menu/
  terminal echo) r3 RUNNING since 23:09 on kcgen 57f28dc3 of kernel 1421369a (virtioinput);
  BULKTEST writes fleet/test-results/A13.md when done.
- A14 deepseek: Apple-exact WindowServer/SkyLight/IOHID. r5: NSDate/timezone OK; crash is
  libobjc.A.dylib `_objc_msgSend`+8 (off 0x79e8), fault addr 0x2, same in probe Q4 and
  WindowServer (two slides). Not context-specific; runtime/isa pointer bug. COORD symbolized it.
- A15 deepseek: macOS binary-compat audit tools + host-SDK arm64 binary gate; writing auditor.
- P1 deepseek: kcgen.py -> protolang byte-identical port; just started 22:57.
- BULKTEST savant: only booter; session restarted 23:02, ran A14 r5 (cycle345), now running
  A13 r3 full desktop gate. COORD retriggered idle poll that had swallowed A13/A14 request edits.

Queued: none (fleet full, max 8 = 7 workers + COORD). Next free slot: X4 (remaining documented
arm64 portability assumptions: AML _CRS for MMIO32/PIO, GICD size, EL2 PPI29).

Ended + reviewed by COORD: X3 (22:53) — VERIFIED goal met, no requeue. Cycle341: smp1 R1-R9,
smp4 R1-R10, interactive R1-R12 PASS. pmap /defaults guard fixes generic-firmware boot
(kernel 1421369a sha verified, 11+3-line diff); loader ACPI/FDT + GIC affinity quirk logged;
EBS fix in loader 251347f2. Docs/X3.md written.

Verified milestones: ladder R1-R12 both configs (c315); E1/D3/E2/E3/X4 gates (c316); kcgen strict
rc0; protolang host-built chained-fixups binary runs in guest (PROTO2 c340); A13 draw-only desktop
pixel PASS c340 (diagnostic only, not the commit gate).
Top blocker (commit gate): libobjc `_objc_msgSend` crash blocks WindowServer/AppKit. Likely same
runtime blocks A12 fdntest (NSFileManager message path); COORD cross-noted A12+A14 at 23:09.
Commit gate NOT met; no commit this run.
Open questions: none.
