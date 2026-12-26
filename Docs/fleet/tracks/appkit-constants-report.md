# AppKit constants parity report (APP-SHARED-APPKIT-1 slice 7)

- Host values dumped with `tools/tests/apitests/appkit/appkit_constants_dump.m` against host AppKit: **1447** names.
- Pre-slice AppKit dylib exported symbols examined: **3708**.
- Missing from our AppKit exports: **788**, now generated into `Frameworks/AppKit/AppKitConstants.m` from the host values.
- Already exported by our AppKit: **659** (runtime value comparison against the host dump still pending).
- Full evidence: `../build/evidence/appkit-constants/{names,values,missing}.tsv`, `ours-symbols.txt`.

Tools: `appkit_constants.py` (SDK header scan), `appkit_constants_dump.m` (host/runtime dump), `gen_appkit_constants.py` (generator, skips existing symbols). Guest parity probe: `appkit_constants_probe.m` via `HB-APPKIT-1-constants-gate.sh` (host + arm64 live + amd64 build).
