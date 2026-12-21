---
name: rename-to-edenos
description: Remaining ravynOS names must eventually become EdenOS; spelling picked per context
metadata:
  type: project
---
User, 2026-12-21: remaining ravynOS names (SDK such as ravynOS-arm64.sdk, components) are to be renamed eventually to EdenOS, edenOS or eden-os, whichever suits the context. Not urgent; do it as its own change, not mixed into build fixes.

**Why:** finish the rename started on 2026-12-17.

**How to apply:** suggested, not yet ruled by the user: `EdenOS` for SDK, platform and display names; `eden-os` for repo and URL; `eden_`/`EDEN_` for code identifiers. Keep a fallback for old build trees, as `tools/build/bootstrap-toolchain.sh` does for the toolchain.
