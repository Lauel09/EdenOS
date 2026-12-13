---
name: xnu-12377-move
description: Kernel moving from xnu-6153 to xnu-12377.121.6 via pristine import + patch stack; no KDK
metadata:
  type: project
---
2026-12-13: target kernel xnu-12377.121.6 (pristine import + per-feature patch stack under tools/xnu, platform code in Eden kexts/pexpert, tools/xnu/update.sh). Live kernel stays 6153 until 12377 passes R1-R9. User will not install a KDK: KDK-private features stay configured out or get minimal Eden-written code. K5 is the bring-up lane (R11: zone_array panic next).
**Why:** the old kernel caps macOS binary compatibility ([[macos-binary-compat]]).
**How to apply:** no Apple binaries or private headers; paid models only for lanes the user names.
