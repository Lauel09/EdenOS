# EdenOS API Tests (`tools/tests/apitests/`)

**STRICT RULE (matches LiberNT's Windows-11-clean `apitests/` policy):**

1. **100% macOS-clean:** Every test placed in `tools/tests/apitests/` MUST compile and pass identically against Apple's host macOS SDK (`/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk`) and host macOS runtime.
2. **NEVER add EdenOS-only behavior here:** Do not put Harmony-specific UI tokens, Eden-internal helpers, or intentional no-lockdown `FREEDOM` overrides in `apitests/`. Those belong strictly in `tools/tests/unittests/`.
3. **Compile-time ABI probes (`apitests/abi/`):** Verified against Apple's `MacOSX.sdk` and both EdenOS target SDKs (`arm64` + `amd64`) via `sh tools/tests/abi-check.sh --arch both`.
4. **Runtime behavioral parity tests (`apitests/<subsystem>/`):** Emit `CHECK <key>: <val>` lines and compare host macOS vs EdenOS `arm64`/`amd64` per-check via `sh tools/tests/diff-oracle.sh`.
5. **If host macOS fails a check too, the test expectation is the bug** — never bend EdenOS to pass a wrong test.
