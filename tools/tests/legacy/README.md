# Legacy Phase Tests (`tools/tests/legacy/`)

Archived historical phase scripts, probes, and serial logs (`A0..G*`, `W*`, `F100..F135`) that have zero references from active regression manifests, fleet scripts, or `HB-*` gates.

- **Do not add new tests here.**
- Place strictly macOS-clean ABI & behavioral parity tests in `tools/tests/apitests/`.
- Place EdenOS-only unit tests (Harmony, SkyLight, Freedom/privacy, kernel internals) in `tools/tests/unittests/`.
- Register active gates in `tools/tests/regress-manifest.txt`.
