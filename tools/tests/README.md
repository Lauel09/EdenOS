# EdenOS Tests (`tools/tests/`)

## Standards (Strictly Enforced by `pre-commit`)
1. **Use `lib/gate-common.sh`:** Source `tools/tests/lib/gate-common.sh` in every new gate script instead of duplicating QEMU/lock/toolchain boilerplate.
2. **Organize new tests by subsystem:** Place new gates and probes under:
   - `tools/tests/kernel/`
   - `tools/tests/libsystem/`
   - `tools/tests/foundation/`
   - `tools/tests/coregraphics/`
   - `tools/tests/appkit/`
   - `tools/tests/swiftui/`
   - `tools/tests/desktop/`
3. **Differential host-macOS oracle:** Emit `CHECK <key>: <val>` lines (and `FREEDOM <key>: <reason>` for intentional no-lockdown deltas) and compare via `tools/tests/diff-oracle.sh`.
4. **Register permanently:** Add every landed gate/regression to `tools/tests/regress-manifest.txt` and run `sh tools/tests/eden-regress.sh --tier <tier1|tier2> --arch both`.
5. **Zero scratch logs in git:** Never write `.txt`, `.log`, `.qmp`, or `.png` outputs into `tools/tests/` — write all runtime outputs to `/tmp/eden-gate-*`.
