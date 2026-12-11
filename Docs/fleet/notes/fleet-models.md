---
name: fleet-models
description: Fleet model pool — subq-savant #max first, deepseek-v4.1-flash #max second, via OpenCode Go (ember-only retired)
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
