# D5 host-built binary suite

Every binary here is built on the **host** with Apple's SDK and clang:

```
xcrun clang -arch x86_64 -isysroot "$(xcrun --show-sdk-path)" \
    -mmacos-version-min=10.15 ...
```

The ravyn SDK is never used. The binaries are copied into the guest
**unchanged** at test time (`stage.sh` → `<build>/sysroot/usr/local/bin`);
their bytes are never committed. `host/<name>.txt` holds the host reference
output, committed beside the sources.

## Scripts

| script | purpose |
|---|---|
| `build.sh` | compile 40 probes (one `-DCASE_*` per binary), record host output |
| `determinism.sh` | run each probe 3× on the host; refuse drifting expectations |
| `stage.sh` | copy all binaries plus 24 host `/usr/bin` tools into the sysroot |
| `run.sh` | one foreground boot under a shared bootslot; diff guest vs host **per probe, per line**; strict verdict |
| `../D5-milestone-gate.sh` | lane gate: ≥25 matching binaries, ≥5 from host `/usr/bin`, A7 export gate PASS; prints every FAIL verbatim |
| `../D5-regfloor.sh` | leg 2 regression floor: slot-aware drawshot + wsdrawshot + multi-user login boots |

`run.sh` deliberately fails while ravyn gaps exist; the milestone gate applies
the lane's ≥25 threshold and never hides the failing lines. The remaining gaps
are recorded in `Docs/handoff/D5.md` as cross-lane requests.

## Probe tags

`d5_*` output lines are `D5P:<tag>:<line>`; the stripped tag is used for the
per-probe diff. AppKit output matches but its window pixels do not — a known
WindowServer compositor gap. Foundation's JSON reader and NSData base64 are
stubs; the corresponding probes fail by design until those lanes fix them.
