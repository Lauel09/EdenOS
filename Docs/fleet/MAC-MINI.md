# Moving the fleet to another Mac
1. `git clone -b fork/darwin-dev https://github.com/Lauel09/EdenOS.git eden/eden-os`
2. `sh eden-os/tools/fleet/install.sh` (creates ../fleet runtime and ../coord); install opencode, qemu, and agy if used; `opencode auth login`.
3. Resume set: `git -C eden-os fetch origin fleet-runtime && git -C eden-os archive origin/fleet-runtime | tar -x -C fleet` (queue/, progress/, test-requests/ for unfinished lanes).
4. Not in git (rebuild): ../build (sysroots, objdirs), ../out (images), ../coord/good.txt baseline.
5. Then follow STATE.md "First on the new machine" and start `cd fleet && nohup ./fleet.sh > fleet.nohup.log 2>&1 &`.
