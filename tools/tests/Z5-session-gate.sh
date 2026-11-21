#!/bin/sh
# Z5 item 2 gate: per-user LaunchAgent session (gui/<uid> equivalent).
# The agent must be registered in the user's per-user launchd domain and its
# program must run there, not in the system launchd domain.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 2
OUT=${1:-out/Z5-session}
# Install the edited loader into this worktree's private sysroot.  The merger
# build installs it via BSD/libexec/getty/Makefile.  Make the target writable
# first: a prior gate run leaves it 0555.
chmod u+w "$ROOT/../build/sysroot/usr/libexec/ravyn-loadagents" 2>/dev/null || true
cp BSD/libexec/ravyn-loadagents "$ROOT/../build/sysroot/usr/libexec/ravyn-loadagents"
chmod 0555 "$ROOT/../build/sysroot/usr/libexec/ravyn-loadagents"

sh "$HERE/Z5-boot.sh" "$OUT" --serial-expect 'login: ' \
    --test-job "$HERE/Z5-agentsetup.plist" \
    --serial-input "$HERE/Z5-session.serial.txt" \
    --stop-on 'Z5END-42' > "$OUT-run.log" 2>&1 || {
        echo "Z5-session: boot failed (see $OUT-run.log)" >&2; exit 1; }

python3 - "$OUT/serial.log" <<'PY'
import re, sys
s = open(sys.argv[1], encoding="utf-8", errors="replace").read()
s = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)
lines = [l.strip() for l in s.splitlines()]
start = next((i for i,l in enumerate(lines) if l.startswith("Z5BEG-")), None)
stop  = next((i for i,l in enumerate(lines) if l.startswith("Z5END-")), None)
if start is None or stop is None:
    print("Z5-session: markers missing (start=%s stop=%s)" % (start, stop))
    sys.exit(1)
seg = lines[start:stop+1]
def val(p):
    return next((l[len(p):] for l in seg if l.startswith(p)), None)
# Proof of the per-user domain: the loader recorded the domain, the agent's
# plist carries LimitLoadToSessionType=Background, `asuser 0 launchctl list`
# finds the job, and the system-domain list does not.
state_bg   = any(l == "Background" for l in seg)
limit_bg   = any("LimitLoadToSessionType" in l and "Background" in l for l in seg)
agent_ok   = any("Z5AGENTDOMAINOK" in l for l in seg)
agent_uid  = any(l == "0" for l in seg)
user_rc    = val("Z5-USERLIST-RC=")
sys_rc     = val("Z5-SYSLIST-RC=")
agent_seen_user = any("org.ravyn.z5agent" in l for l in seg)

print("loader recorded domain      :", state_bg, "|", "PASS" if state_bg else "FAIL")
print("agent LimitLoadToSessionType: Background:", limit_bg,
      "|", "PASS" if limit_bg else "FAIL")
print("agent ran (marker)          :", agent_ok, "uid=0:", agent_uid,
      "|", "PASS" if (agent_ok and agent_uid) else "FAIL")
print("agent in per-user domain    : rc=%s seen=%s | %s" %
      (user_rc, agent_seen_user, "PASS" if user_rc == "0" and agent_seen_user else "FAIL"))
print("agent NOT in system domain  : rc=%s | %s" %
      (sys_rc, "PASS" if sys_rc not in (None, "0") else "INFO (system domain also sees it)"))
ok = (state_bg and limit_bg and agent_ok and agent_uid
      and user_rc == "0" and agent_seen_user and sys_rc not in (None, "0"))
print("Z5-SESSION-GATE:", "PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
PY
