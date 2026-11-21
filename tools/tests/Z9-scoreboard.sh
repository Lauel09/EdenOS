#!/bin/sh
# Z9-scoreboard.sh -- print the FULL M5 scoreboard (items 1-4 plus the two
# sprint-5 tools) from the per-item status files written by the gates, with a
# changes-since-sprint-4 column. No boot: it only reads already-produced
# results, so it is safe to run repeatedly after each gate.
#
#   tools/tests/Z9-scoreboard.sh [--cli DIR] [--app DIR] [--tools DIR]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 1

latest() {
    ls -d $1 2>/dev/null | awk -F- '{n=$NF+0; if(n>m){m=n;d=$0}} END{print d}'
}
CLI=$(latest 'out/Y9-m5-cli-*')
APP=$(latest 'out/Y9-m5-app-*')
TOOLS=$(latest 'out/Z9-tools-*')
while [ "$#" -gt 0 ]; do
    case $1 in
        --cli)   CLI=$2; shift 2 ;;
        --app)   APP=$2; shift 2 ;;
        --tools) TOOLS=$2; shift 2 ;;
        *) echo "Z9-scoreboard: unknown arg $1" >&2; exit 2 ;;
    esac
done

res() { grep -F "$2 " "$1/$3" 2>/dev/null | awk 'NR==1{print $2}'; }
r1=$(res "$CLI" M5-1 .y9-cli-status);   r1=${r1:-FAIL}
r2=$(res "$CLI" M5-2 .y9-cli-status);   r2=${r2:-FAIL}
r3=$(res "$APP" M5-3 .y9-app-status);   r3=${r3:-BLOCKED}
r4=$(res "$CLI" M5-4 .y9-cli-status);   r4=${r4:-FAIL}
r6=$(res "$TOOLS" M5-6 .z9-tools-status); r6=${r6:-FAIL}
r7=$(res "$TOOLS" M5-7 .z9-tools-status); r7=${r7:-FAIL}
r8=$(res "$TOOLS" M5-8 .z9-tools-status); r8=${r8:-FAIL}
base="$HERE/Y9-s4-baseline.txt"
was() { t=${1%% *}; grep -F "$t " "$base" 2>/dev/null | awk 'NR==1{print $2}'; }

echo "==============================================================================="
printf '%-22s %-9s %-16s %s\n' TEST RESULT "OUT DIR" "CHANGE SINCE SPRINT 4"
echo "==============================================================================="
row() {
    tag=$1; now=$2; dir=$3; old=$(was "$tag"); old=${old:-NEW}
    if [ "$old" = "$now" ]; then chg="unchanged ($now)"; else chg="$old -> $now"; fi
    printf '%-22s %-9s %-16s %s\n' "$tag" "$now" "$dir" "$chg"
}
row "M5-1 plain C CLI"      "$r1" "$CLI"
row "M5-2 CoreFoundation"   "$r2" "$CLI"
row "M5-3 AppKit .app"      "$r3" "$APP"
row "M5-4 lua 5.4.6"        "$r4" "$CLI"
row "M5-6 sqlite3 3.46.0"   "$r6" "$TOOLS"
row "M5-7 jq 1.7.1"         "$r7" "$TOOLS"
row "M5-8 bc 1.07.1"        "$r8" "$TOOLS"
echo "==============================================================================="
