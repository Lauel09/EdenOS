# EdenOS Tests (`tools/tests/`)

## Standards (Strictly Enforced by `pre-commit`)
1. **Strict `apitests/` vs `unittests/` separation (LiberNT standard):**
   - `tools/tests/apitests/` — **Strictly macOS-clean** ABI & behavioral parity tests. Every test here MUST compile and pass identically against Apple's host `MacOSX.sdk` / macOS runtime. Never add EdenOS-only behavior here.
   - `tools/tests/unittests/` — **EdenOS-only** internals, Harmony UI metrics/themes (`HarmonyMetrics.h`, `EdenDiag.h`), and intentional `FREEDOM` no-lockdown / opt-in-privacy tests.
2. **Compile-time ABI verification (`abi-check.sh`):** Verify Darwin/Mach/BSD/Framework struct sizes, offsets, and constants directly against Apple's host `MacOSX.sdk` for both `arm64` and `amd64`:
   ```sh
   sh tools/tests/abi-check.sh --arch both
   ```
3. **Use `lib/gate-common.sh`:** Source `tools/tests/lib/gate-common.sh` in every new gate script instead of duplicating QEMU/lock/toolchain boilerplate. Desktop VM tests use its `gate_vm_image` and `lib/eden_vm.py`.
4. **Differential host-macOS oracle:** Emit `CHECK <key>: <val>` lines (and `FREEDOM <key>: <reason>` for intentional no-lockdown deltas) and compare via `tools/tests/diff-oracle.sh`.
5. **Register permanently:** Add every landed gate/regression to `tools/tests/regress-manifest.txt` and run `sh tools/tests/eden-regress.sh --tier <tier0|tier1|tier2> --arch both`.
6. **Zero scratch logs in git:** Never write `.txt`, `.log`, `.qmp`, or `.png` outputs into `tools/tests/` — write all runtime outputs to `/tmp/eden-gate-*`.
7. **Legacy archive (`tools/tests/legacy/`):** Historical phase probes (`A0..G*`, `W*`, `F100..F135`) with zero active references live in `tools/tests/legacy/`. Do not add new tests there.
