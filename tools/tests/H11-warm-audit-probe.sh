#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
OUT="$ROOT/out/H11/probe"
rm -rf "$OUT"
mkdir -p "$OUT/root/bin" "$OUT/root/usr/bin" "$OUT/root/usr/local/bin"
magic() { printf '\317\372\355\376' > "$1"; }
magic "$OUT/root/bin/sh"
magic "$OUT/root/usr/bin/osprobe"
magic "$OUT/root/usr/local/bin/laneprobe"
printf '#!/bin/sh\n' > "$OUT/root/usr/local/bin/laneprobe.sh"

awk '/^[[:space:]]*audit_roots=\$\(python3 - "\$ROOT_STAGE" <<.PY.[[:space:]]*$/{f=1;next} f&&/^PY$/{exit} f' \
    "$ROOT/tools/xnu-boot.sh" > "$OUT/audit_roots.py"
[ -s "$OUT/audit_roots.py" ] || { echo "H11-warm-audit: FAIL no audit_roots heredoc in tools/xnu-boot.sh"; exit 1; }

fail=0
base() { python3 "$OUT/audit_roots.py" "$OUT/root"; }
got=$(base)
printf '%s\n' "$got" | grep -qx '/usr/local/bin/laneprobe' || { echo "H11-warm-audit: FAIL laneprobe not audited by default"; fail=1; }
printf '%s\n' "$got" | grep -qx '/usr/bin/osprobe' || { echo "H11-warm-audit: FAIL osprobe not audited by default"; fail=1; }
printf '%s\n' "$got" | grep -qx '/usr/local/bin/laneprobe.sh' && { echo "H11-warm-audit: FAIL non-Mach-O audited"; fail=1; }

got=$(export XNU_BOOT_AUDIT_SKIP=usr/local/bin; base)
printf '%s\n' "$got" | grep -qx '/usr/local/bin/laneprobe' && { echo "H11-warm-audit: FAIL laneprobe audited despite XNU_BOOT_AUDIT_SKIP"; fail=1; }
printf '%s\n' "$got" | grep -qx '/usr/bin/osprobe' || { echo "H11-warm-audit: FAIL skip dropped usr/bin"; fail=1; }
printf '%s\n' "$got" | grep -qx '/bin/sh' || { echo "H11-warm-audit: FAIL skip dropped bin"; fail=1; }

grep -qx 'export XNU_BOOT_AUDIT_SKIP="usr/local/bin"' "$ROOT/tools/warmvm/boot.sh" || \
    { echo "H11-warm-audit: FAIL warmvm/boot.sh does not set XNU_BOOT_AUDIT_SKIP"; fail=1; }

[ "$fail" = 0 ] || { echo "H11-warm-audit: FAIL"; exit 1; }
echo "H11-warm-audit: PASS"
