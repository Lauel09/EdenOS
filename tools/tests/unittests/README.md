# EdenOS Unit Tests (`tools/tests/unittests/`)

Place tests for **EdenOS-specific internals, Harmony UI metrics/themes, and Freedom/opt-in-privacy guarantees** here (never in `tools/tests/apitests/`):

- `tools/tests/unittests/harmony/` — `include/eden/HarmonyMetrics.h`, `include/eden/EdenDiag.h`, Harmony Modern/Classic tokens, multi-resolution scaling invariants.
- `tools/tests/unittests/freedom/` — intentional macOS no-lockdown deltas (Gatekeeper/TCC/SIP/AMFI allow-owner behavior) and opt-in-by-default privacy checks (AI/telemetry/cloud/blur OFF by default).
- `tools/tests/unittests/<subsystem>/` — internal kernel, compositor, driver, and framework unit tests that do not apply to stock macOS.

Host-runnable C/C++ unit tests must pass cleanly under AddressSanitizer + UndefinedBehaviorSanitizer:

```sh
sh tools/fleet/verify-code.sh --asan tools/tests/unittests/<path/to/test.c> -- -Iinclude -std=c11
```
