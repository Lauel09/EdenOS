---
name: xnu-12377-move
description: User decided 2026-12-13 to move guest kernel from xnu-6153 to Apple OSS xnu-12377.121.6 with an auto-update design; paid DeepSeek limited to F5/B8/H3
metadata:
  type: project
---
2026-12-13: user chose to move from in-tree xnu-6153 (10.15 era) to xnu-12377.121.6 (latest Apple OSS; host 26.3.1 = 12377.91.3), built so new XNU releases patch in automatically: pristine import + per-feature patch stack, platform code in Eden kexts/pexpert, generated interfaces, tools/xnu/update.sh pipeline. Lane K1 queued (feasibility; corecrypto question first; live 6153 kernel untouched until 12377 passes R1-R9).
Same day: paid DeepSeek 4.1 Flash allowed ONLY for the three hard-blocker lanes F5, B8, H3, one session each (fleet/models-ds3.txt); everything else stays on free models ([[fleet-models]]).
**Why:** old kernel caps macOS binary compat ([[macos-binary-compat]]).
**How to apply:** don't give paid models to other lanes without asking; K1 successor = first 12377 boot on QEMU virt.
