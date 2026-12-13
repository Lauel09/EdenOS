---
name: fleet-state
description: Handoff snapshot of the eden fleet (lanes running, what each is for, what to do on lane done) — read first after /clear
metadata:
  type: project
---

Snapshot 2026-12-11 17:50: arm64 boots to login (R1-R9). Commits ea7f8d9ce5 (milestone) + 1b14c8aa7b (untrack host.txt); user signs commits (passphrase): stage + give them `! git commit -F <msg>`. A2g DONE 17:48: SMP4 R1-R10 PASS (cycle299, verified); committed 5c785539a3. Note: SGI routing uses plain-Aff0 because Aff3 routing fails under HVF — revisit for real hw (BOOT-CONTRACT §8). Running: X2, BULKTEST, A3e (login interaction R11/R12) (prompt has stay-alive note; it tends to end early — requeue). X1 DONE: x86_64 builds clean (3 breaks fixed), audit Docs/X1.md. Queued X2: replace QEMU-virt constants (PL011, ECAM) with DT discovery; loader/GIC parts left for after A2g. Open question for user: x86_64 guest boots never run (policy arm64-only) — ask if portability demand changes that.
clean.sh hooked into fleet.sh (effective on next fleet restart); interim loop pid in scratchpad/cleaner.pid.
Requeue BULKTEST (rm logs/BULKTEST.log.sid, copy done/BULKTEST.*) whenever it ends.
Previous: 2026-12-10 23:20: FLEET STOPPED by user ("let's stop all work"). fleet.sh, all lane.sh, bulktest-requeue.sh and monitors stopped; no QEMU/builds/opencode lanes left. Cause: muse-ember (only model in models.txt, see [[ember-only]]) hit OpenCode free usage limit; it persisted past the 1h cooldown.
Paused lanes (prompts in fleet/running/, sessions in logs/*.sid, resume by restarting `FLEET_MAX=6 nohup ./fleet.sh &` only when user asks): A1c kernel stuck after early marker 8 (R3); A2e TIMER-OK64 on 1/4 cpus, SGI not delivered; A3b libIOKit+fsck_hfs+HFS root image; A7b PCIe/AHCI kernel side (probe gate GREEN at ECAM 0x4010000000); BULKTEST. Done today: A1-A1b, A2-A2d, A3 (arm64 userland built, verified), A4, A4b, A5, A6, A6b, A7. Ladder highest R3.
Lane reports: /private/tmp/claude-501/s/279101233834/scratchpad/lanes/<LANE>-report.md; test results fleet/test-results/; progress fleet/progress/.
On lane done: read report, queue successor with the CONTEXT/RULES block copied from a done/*.txt prompt (python, not shell heredoc with apostrophes), keep 5+ lanes busy, stay silent unless milestone/question ([[eden-worker-workflow]]).

Commits: user loaded the signing key into ssh-agent (2026-12-11); try `git commit` directly first, fall back to giving the user the command for their own terminal.
x86_64 milestone boot DONE 2026-12-11 17:55 (BULKTEST cycle306): RELEASE_X86_64 to login: in 39s, PASS; x86-boot-allowed removed.
A3e DONE 18:24: R11 PASS (login + shell, smp1+smp4); R12 fails only uname (hw.machine EINVAL). Queued A2h: DT model/compatible + expert machine name + SMP console serialization.
A3e DONE 18:24: R11 PASS (login + shell, smp1+smp4); R12 fails only uname (hw.machine EINVAL). A2h running: DT model/compatible + expert machine name + SMP console serialization (may overlap X2 on pexpert serial — watch).
X2 DONE 18:33: PL011/ECAM from DT, verified R1-R9 smp1/4 (cycles 307/311); remaining: loader fabricates DT instead of passing firmware FDT/ACPI, start.s early PL011, GIC HVF workarounds (Docs/X2.md) -> successor after A2h (same files). A8 queued: ROADMAP forward-step gates E2/E3/X4 on arm64.
18:36: queued+started A9 (macbuild Kernel stage RELEASE_ARM64_T7000 green: iig gen + IMG4_ENVIRONMENT_PPL; then rerun Libraries/BSD stages) and A1g (kcgen strict rc=1 export gap). Running now: A2h, A8, A9, A1g, BULKTEST. After A2h: queue X3 (X2 remainder: firmware FDT/ACPI passthrough, start.s early PL011, GIC HVF workarounds).
A1g DONE 18:41 (verified): no export gap; kcgen.py alias `name:target` parse bug fixed, strict rc=0, test_kcgen 8/8, kc byte-identical. Queued A10: E1-smp-login + D3-ncpu arm64, notifyd soak, 5d6c00eaff re-apply decision. X3 (loader FDT/ACPI passthrough, start.s, GIC) waits for A2h (A2h owns loader).
19:18 MILESTONE: A8 + A10 DONE (verified in test-results, cycle316): E1-smp-login, D3-smp, D3-ncpu, E2-disknodes, E3-kpi, E3-kextstat, X4-ccgate all PASS on arm64 = ROADMAP forward steps 2-5. Proposed a gate-scripts-only milestone commit to user (A2h/A9 kernel edits still in flight, X2 kernel edits mixed into A2h files -> hold). Queued A11 (D9a-D11 arm64: CF/launchctl/notifyd/syslogd/XPC) and A12 (D12 Foundation + D14 /dev/fb GOP on arm64). Force-add *.host.txt (gitignored).
19:25 USER GOAL: no commits until a bare-minimum desktop shows in guest (desktop + button + menu with a command line). Steer fleet to that: D14 fb -> D16 WindowServer/AppKit draw -> desktop shell w/ button + menu launching a terminal. Commit everything when it shows.
Queued A13 (minimal desktop lane: shell app + terminal + QMP screenshot/input gate); preamble.txt got NORTH STAR desktop line.
A13 running; user: no own terminal, port GNUstep Terminal.app (patched running/A13.txt + progress/A13.md).
A2h DONE 19:35 (verified): first FULL ladder R1-R12 PASS smp1+smp4 (cycle315), uname arm64 correct, console serialized. Queued X3 (loader ACPI/FDT->DT, early UART from handoff, GIC Aff routing w/ HVF quirk). PROTO hello test request filed to BULKTEST (results fleet/test-results/PROTO.md).
20:36 models switched to savant#max + deepseek#max (Go); all 6 lanes resumed same sessions.
20:40 A12 (savant) ended early w/o round-2 result: requeued (same session). Build PASS: Foundation+CG+d14 tools staged arm64; D14 needs loader GOP fill (boot_args.Video) -> asked X3 via progress/X3.md (verify X3 picks it up). ramfb breaks EDK2 ExitBootServices; use virtio-gpu-pci.
20:45 A9 DONE: macbuild Kernel stage RELEASE_ARM64_T7000 GREEN (cycle317); Libraries/BSD now blocked only by A13's virtioinput.c (told A13). Round-4 rerun request filed by A9.
20:50 A14 queued on deepseek pool: WindowServer draws on arm64 (D13/D16), handoff to A13.
21:57 A13 done (savant): fb desktop shell SysApps/RavynDesktop/ravyndesk.c + virtioinput.c + A13 gate built; it WROTE ITS OWN terminal (against user decision) -> asked user; requeued A13 on deepseek for gate. Loader crash fixed by X3 cycle323; EBS map-key diff handed to X3.
22:3x USER DECISION: terminal = libvterm inside A13's /dev/fb desktop (ravyndesk) for the first commit milestone; GNUstep Terminal.app on WindowServer later (A14). Passed to A13 (prompt + progress).
22:4x USER: full macOS binary compat + Apple-exact WindowServer. preamble BINARY COMPATIBILITY line; A14 retargeted (Apple WS/SkyLight/IOHID, host-SDK Cocoa app gate); A13 -> AppKit desktop + GNUstep Terminal (fb/libvterm diagnostic only); A15 queued on deepseek (compat audit tools/compat + host-built binary gate + dyld/libSystem gaps).
22:5x Coordinator applied loader EBS fix (gMirrorConOut=0 before final GetMemoryMap). preamble: COORDINATION BUDGET rule (small cross-lane fixes allowed, note in owner progress).

SUPERSEDED 2026-12-11 23:00: live state is eden-os/Docs/fleet/STATE.md (COORD maintains it).

2026-12-13 17:25: H1 isolation LIVE: wt/<LANE> worktrees (branch lane/<LANE> from HEAD, APFS clone of shared tree incl. dirty files; wt/{fleet,build,coord} symlinks; wt/<L>/out -> eden-os/out), build/sysroot-<L>, build/out/arm64-obj-<L>. Lanes B11 B14 C29 F14 F15 F16 K5 W7 W8 requeued with LANE_WORKTREE=1; X15 + NEON (user's other model) worktrees ready. req-run.sh warm-VM path (out/warmvm-req, coord/warmlock, `warm: no` opt-out) untested until a tester runs it. COORD on deepseek-v4.1-flash (fleet/models-coord.txt). Snapshot commit to integration/arm64 was blocked; no commits.
2026-12-13 17:32: user: lanes on agy Gemini 4 Hydrogen High for 6h (until 23:30 IST) instead of free models. Engine fleet/lane-agy.sh (lane.sh execs it when LANE_ENGINE=agy; env LANE_AGY_UNTIL epoch, LANE_AGY_MODEL; conv id in logs/<L>.log.agy-cid; falls back to opencode on quota). agy print mode needs --mode auto + "never ask" prompt (--dangerously-skip-permissions is blocked). COORD stays deepseek-v4.1-flash.
