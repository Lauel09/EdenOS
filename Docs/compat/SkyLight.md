# SkyLight compat (CANON Phase 4C, arm64)

- Client framework `Frameworks/SkyLight/SkyLight.c`; server `CoreServices/SkyLightServer`.
- Bootstrap: the client looks up `com.apple.CARenderServer` first (`Docs/specs/skylight-bootstrap.md`; host trace line 4), falling back to `com.apple.windowserver.active`. The server checks in the WindowServer plist names except `com.apple.iohideventsystem` (hidd owns it).
- 40202 connect: 108-byte request carrying the client event ports as MOVE_SEND descriptors; 40302 reply is 120 bytes: RetCode 2, two MOVE_SEND port descriptors (per-connection server ports), inline 0,1,ticket,0xa9,0,0x25, then the 36-char UUID + NUL at byte 76 (`Docs/specs/skylight-mig.md`).
- One reply port per connection carries the 40202/40254/40273 exchanges. The main connection sends 40254 then 40273 once after the first 40202; reply words are pinned {0,1,0,0x10} and {0,1,0,0x4000,0x4000,0x8000}.
- `SLSConnectionHasValidPort`: host returns 0 for its own connection id and for 0 (`Docs/specs/skylight-abi-audit.md` 6.2); the implementation returns false for known connection ids and for names that are not live ports.
- Probe `tools/tests/W9-conn-probe.c`, expectations `W9-conn-probe.expect.txt` (spec-pinned: this agent shell has no GUI launchd bootstrap, so the host side cannot be re-run), build `W9-build.sh`, gate `W9-gate.sh`.
- Gate: PASS. Req W9 r1 (warm, `fleet/test-results/W9.md`, 2026-12-17 11:51): probe `W9-DONE fail=0`; `W9-gate.sh` = PASS, 22/22 checks match the expect file (`out/arm64-bulktest/req-W9/serial.log`). Framework ad281e5ee6b5ee and probe 7f8f44d1d939 promoted to `../build/sysroot-arm64` under buildlock.
- Warm-guest note: all 10 WindowServer bootstrap names resolve there; on the host 3 (`CoreDisplay.master`, `backboard.hid-services.xpc`, `SpatialConnect.host`) return 1102 until check-in. Informational only, no W9CHK depends on it.
- r1 before the pass (BULKTEST2 11:43, BULKTEST3 11:45) died before the probe: launchctl crashed on `Security.framework ... file too short`, a transient mid-promotion baseline state (the 11:59 ladder PASS settled it); not the W9 artifacts.
