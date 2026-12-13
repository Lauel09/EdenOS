# Moving the fleet to another Mac

1. `git clone -b fork/darwin-dev https://github.com/Lauel09/EdenOS.git eden/eden-os`
2. `eden-os/tools/fleet/install.sh` (creates ../fleet runtime, ../coord); install opencode, qemu, agy.
3. Lane WIP: branches `wip/<LANE>` = worktree snapshots (parent = lane base). Recreate a lane worktree:
   `git worktree add ../wt/<L> -b lane/<L> wip/<L>`, then requeue its prompt (Docs/fleet/STATE.md).
4. Not in git (rebuild): ../build (sysroots, objdirs), ../out (images), ../coord/good.txt baseline.
5. Runtime state (prompts, progress, reports, tests): branch `fleet-runtime`, see tools/fleet/runtime-push.sh header.
6. Snapshot again: `tools/fleet/wip-push.sh [LANE...]`, `tools/fleet/runtime-push.sh`.
