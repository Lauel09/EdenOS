---
name: leave-running-lanes-alone
description: Never kill browse MCP or other child processes of running fleet lanes; let them run
metadata:
  type: feedback
---

Do not stop browse MCP servers (or other helper processes) under running fleet lanes, even when they predate the oc-xdg no-browse config. Let them run; they disappear when the lane ends, and new lanes start without browse via fleet.sh's XDG_CONFIG_HOME.

**Why:** user, 2026-12-10: "NO let them run remember from now on" after I tried to kill 8 browse servers under lanes A3/A2c/A6/BULKTEST.

**How to apply:** when asked about browse/heat, report and explain; don't propose killing lane children. Related: [[eden-worker-workflow]], [[stay-in-lane]].
