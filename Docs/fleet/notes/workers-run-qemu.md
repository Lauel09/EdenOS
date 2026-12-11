---
name: workers-run-qemu
description: eden-os — Opus never runs QEMU/boots/gates itself; workers do, Opus only reviews with minimal tokens
metadata:
  type: feedback
---

Opus must not run QEMU, boot gates (reallogin.sh, bootcheck, xnu-boot) or heavy builds itself. Delegate every run/test to opencode hy4-flash-free workers; Opus only writes lane prompts and reviews results (diffs, verdict.json, logs) as cheaply as possible.

**Why:** user (2026-12-10): "you will not be the one who run and test QEMU. Models will do that, you will just review. Minimal token consumption."

**How to apply:** keep own tool calls few and output small (tail/grep, not full logs); serialize boots by giving only one worker the boot slot at a time. See [[eden-worker-workflow]].
