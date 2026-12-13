---
name: fleet-models
description: Fleet model pool — trial: Go Ember first, nemotron, Go savant, beam, iceman (all free); no paid DeepSeek; maybe split from 12-13
metadata:
  type: feedback
---

Since 2026-12-11 20:36 fleet/models.txt = `opencode-go/subq-savant-1.4-free#max` then `opencode-go/deepseek-v4.1-flash#max`. User has OpenCode Go now; said "Run them all on Subq savant with high or max thinking ... try using Deepseek v4.1 flash too". `#variant` sets thinking level; opencode rejects unknown variants ("Variant unavailable"), #max verified working for both. Old ember-only list in fleet/models.txt.ember.

**Why:** muse-ember hit the free usage limit (all lanes stalled 19:43-20:36); earlier (2026-12-10) the user preferred ember and called savant unreliable, so watch savant's instruction-following in lane reviews.

**How to apply:** to wake lanes sleeping on cooldown after a pool change, kill the `sleep` children of lane.sh processes. Watch lane logs for 'usage limit' too, not only fleet.log. Related: [[eden-worker-workflow]].

User 2026-12-11 20:50: "You can spawn deepseek to do bigger flow of work." lane.sh now honours LANE_MODELS_FILE (per-lane pool); fleet/models-deepseek.txt = deepseek#max then savant#max. Put `LANE_MODELS_FILE=/Users/solus/Documents/eden/fleet/models-deepseek.txt` in queue/<LANE>.env for big/long lanes, and when requeuing a savant lane that quit early.
Context resets every ~15-25 min per lane at 160k (27 resets 20:36-22:50). Future queue envs: LANE_CTX_MAX=300000 (overflow errors are caught by lane.sh and reset anyway).

User 2026-12-11 23:4x: "deepseek is known to be reliable and fast" -> models.txt now deepseek#max first, savant#max fallback (same as models-deepseek.txt).

User 2026-12-11 23:5x: "dont use deepseek max just high, savant max is fine" -> pools = deepseek-v4.1-flash#high first, subq-savant#max fallback; deepseek#max retired via 30-day cooldown file.

User 2026-12-12 00:5x: Go deepseek used 3% of monthly in <4h -> pools (models.txt AND models-deepseek.txt) = free only: nemotron-3.5-super-vl-free, deepseek-v4.1-flash-free, subq-savant-1.4-free, muse-ember-1.1-free, hy4-flash-free, mimo-v2.6-flash-free, nemotron-3.5-lightning-free (all opencode/ provider, no #variant). Avoid opencode-go/ paid models unless the user asks. Old pool in fleet/parked/models.txt.go-deepseek.

User 2026-12-12 01:0x: free tier hits a workspace-wide 'Free usage limit reached' within minutes at 8 lanes (all free models cool together). Decision: keep 8 lanes (no lane cut), free models first, LAST fallback opencode-go/deepseek-v4.1-flash at DEFAULT thinking (no #max/#high, no Go savant#max). Never accept hour-long stalls.

User 2026-12-12 01:1x: opencode-go/subq-savant-1.4-free never hits limits (only opencode/ free-tier savant does) -> it is FIRST in pool at #max; then free models; Go deepseek default-thinking last. Check real QEMU with `ps -Ao comm | grep qemu`, not pgrep -f (lane prompts contain 'qemu-system').

User 2026-12-12 01:2x TRIAL: pool = nemotron-super free (big limits), then unlimited Go models savant#max, ember, beam-contributor, iceman-contributor-free; NO paid DeepSeek. Unlimited ones are weaker in quality. User may switch from 2026-12-13 to my proposal: desktop lanes A13/A14/A16/A17 on Go deepseek default thinking via LANE_MODELS_FILE, rest on unlimited.

2026-12-12 02:14: user: Go Ember (opencode-go/muse-ember-1.1-free) is free+unlimited -> FIRST in pool, then nemotron free, Go savant#max, beam, iceman. Measured: Go savant#max 21s/step, 8s TTFT (slow); Go deepseek#max 12.8s/step.

GHOST USAGE 2026-12-12 02:1x-02:52: lane runs I killed mid-step got marked suspended in ~/.local/share/opencode/opencode.db (session_v2.time_suspended, resume_attempts); the OpenCode background service (`opencode-cli serve --service`, started 02:11) auto-resumed them with their STORED model (Go deepseek#max) in parallel with the lanes (~1.5k paid steps). Stopped when the 02:52 fleet restart killed the service. 18 eden-lane sessions still flagged suspended. Avoid killing lane runs mid-step; check for deepseek steps in the DB after any restart.
Also: backup at ~/.local/share/opencode/opencode.db.bak-20261212 (delete after 2026-12-14 if fleet fine).
