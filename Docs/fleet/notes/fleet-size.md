---
name: fleet-size
description: User 2026-12-12: always run 10 work lanes + 2 bulk testers (+COORD) => fleet/max 13; Mac caffeinated indefinitely
metadata:
  type: feedback
---
User: "Keep 10 models and 2 bulk testers" + "always running". fleet/max = 13 (fleet.sh counts COORD + BULKTEST + BULKTEST2 as lanes). Mirrored in eden-os/Docs/fleet/notes/fleet-size.md so COORD fills slots. Caffeinate -ims runs with no timeout.

**How to apply:** keep max 13 unless heat forces down (then tell user); see [[fleet-automated]].
