#!/bin/bash
# D2 step 2 gate: every built Apple-derived kext's undefined symbols must
# resolve against the kernel's exports (and the other built kexts), and its
# OSBundleLibraries versions are reported against Apple's XNU 10.15.6 KPI
# versions.  Host-side only: no bootslot needed.
#
# Resolution set = global symbols of the built kernel + exports of the KPI
# symbol sets + exports of every built kext in the private build tree
# (including plug-in kexts such as hfs_encodings that are not installed).
# Apple-derived kexts are identified by the APSL/Apple OSReference licence
# header in their source; Ravyn* kexts are excluded.
#
# Apple facts: Apple: xnu-6153.141.1/config/MasterVersion and
# config/System.kext/PlugIns/*.kext/Info.plist (APSL).  No Catalina kext
# binaries exist on this host (macOS 26), and the separate Apple OSS kext
# repos publish no 10.15-tagged release, so per-kext 10.15 Info.plist
# version values are recorded as INFO_NEEDED rather than guessed.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
REF=${XNU_REF:-}
if [ -z "$REF" ]; then
  for c in "$ROOT/../research/xnu-10.15.6" "$RT/research/xnu-10.15.6" \
           "$ROOT/../../research/xnu-10.15.6"; do
    [ -d "$c/config" ] && { REF=$c; break; }
  done
  REF=${REF:-$ROOT/../research/xnu-10.15.6}
fi
ARCH=${D2_ARCH:-x86_64}
# Work from the tree's own build clone: main checkout and any wt/<ID>/ravynos
# both put it next to the source tree.  D2_BUILD overrides it.
BUILD=${D2_BUILD:-$ROOT/../build}
SYS="$BUILD/sysroot"
KOBJ="$BUILD$ROOT/Kernel/xnu/RELEASE_X86_64"
KERN="$KOBJ/kernel"
# Lane A8: D2_ARCH=arm64 audits the arm64 sysroot + arm64 kernel object
# (out/arm64-xnu/RELEASE_ARM64_BCM2837, same source as A1-arm64-kernel.sh).
if [ "$ARCH" = arm64 ]; then
  SYS="$BUILD/sysroot-arm64"
  KOBJ=${D2_ARM64_KOBJ:-$ROOT/out/arm64-xnu/RELEASE_ARM64_BCM2837}
  KERN="$KOBJ/kernel.release.bcm2837"
fi

fail() { echo "D2-kpi-kexts: FAIL $*"; exit 1; }
[ -d "$SYS/System/Library/Extensions" ] || fail "no built kexts in $SYS"
[ -f "$KERN" ] || fail "no built kernel at $KERN"

tmp=$(mktemp -d "${TMPDIR:-/tmp}/D2kexts.XXXXXX") || fail "mktemp"
trap 'rm -rf "$tmp"' EXIT

# --- available symbols -----------------------------------------------------
nm -gU "$KERN" 2>/dev/null | awk '{print $NF}' | sort -u > "$tmp/avail"
for s in "$KOBJ"/*.symbolset; do
  [ -f "$s" ] && nm -gU "$s" 2>/dev/null | awk '{print $NF}'
done | sort -u >> "$tmp/avail"
# All built kext Mach-O files, installed or not (objdir copies included).
find "$BUILD$ROOT/Kernel/Extensions" \
     "$SYS/System/Library/Extensions" -type f -path '*.kext/Contents/MacOS/*' 2>/dev/null |
while IFS= read -r k; do nm -gU "$k" 2>/dev/null | awk '{print $NF}'; done |
sort -u >> "$tmp/avail"
sort -u "$tmp/avail" -o "$tmp/avail"

apple_kver=$(head -1 "$REF/config/MasterVersion" | tr -d '[:space:]')
our_kver=$(head -1 "$ROOT/Kernel/xnu/config/MasterVersion" | tr -d '[:space:]')
echo "D2-kpi-kexts: ref=xnu-6153.141.1 apple_kernel=$apple_kver our_kernel=$our_kver arch=$ARCH"

# --- per-kext report -------------------------------------------------------
total_unresolved=0
kext_count=0
: > "$tmp/report"
: > "$tmp/unsat"
for k in "$SYS"/System/Library/Extensions/*.kext/Contents/MacOS/*; do
  [ -f "$k" ] || continue
  kb=${k%/Contents/MacOS/*}
  name=$(basename "$kb")
  name=${name%.kext}
  case "$name" in Ravyn*) continue;; esac
  # Apple-derived only: source tree carries an APSL header for this kext.
  src=$(find "$ROOT/Kernel/Extensions" -maxdepth 4 -name "$name" -type d 2>/dev/null | head -1)
  [ -z "$src" ] && continue
  if ! grep -rq 'APPLE_OSREFERENCE_LICENSE_HEADER_START\|Apple Public Source License' "$src" 2>/dev/null; then
    continue
  fi

  kext_count=$((kext_count + 1))
  nm -u "$k" 2>/dev/null | awk '{print $NF}' | sort -u > "$tmp/u"
  comm -23 "$tmp/u" "$tmp/avail" > "$tmp/miss"
  n=$(wc -l < "$tmp/miss" | tr -d ' ')
  total_unresolved=$((total_unresolved + n))

  # OSBundleLibraries versions (minimum requirements) from the built plist.
  plist="$kb/Contents/Info.plist"
  libs=""
  if [ -f "$plist" ]; then
    # plutil (system) + /usr/bin/python3 json: no third-party pyexpat needed.
    libs=$(plutil -extract OSBundleLibraries json -o - "$plist" 2>/dev/null |
      /usr/bin/python3 -c 'import json,sys
try:
    d = json.load(sys.stdin)
    print(";".join("%s=%s" % (k, v) for k, v in sorted(d.items())))
except Exception:
    print("unreadable")')
  fi
  printf 'D2-kpi-kexts: %-26s undefined=%-4s unresolved=%-3s libs=%s\n' \
    "$name" "$(wc -l < "$tmp/u" | tr -d ' ')" "$n" "${libs:-none}"
  [ "$n" -gt 0 ] && sed 's/^/    unresolved: /' "$tmp/miss"

  # Every declared KPI requirement must be satisfied by our kernel version.
  if [ "${libs:-none}" != "none" ]; then
    echo "$libs" | tr ';' '\n' | while IFS='=' read -r bid req; do
      case "$bid" in
        com.apple.kpi.*)
          awk -v req="$req" -v have="$our_kver" 'BEGIN {
            split(req, a, /[\.\/-]/); split(have, b, /[\.\/-]/)
            for (i = 1; i <= 3; i++) {
              gsub(/[^0-9]/, "", a[i]); gsub(/[^0-9]/, "", b[i])
              a[i] = (a[i] == "" ? 0 : a[i] + 0); b[i] = (b[i] == "" ? 0 : b[i] + 0)
              if (b[i] > a[i]) exit 0
              if (b[i] < a[i]) exit 1
            }
            exit 0
          }' || echo "$name $bid req=$req > have=$our_kver" >> "$tmp/unsat"
          ;;
      esac
    done
  fi
  printf '%s|%s|%s\n' "$name" "$n" "$libs" >> "$tmp/report"
done

unsat=$(grep -c . "$tmp/unsat")
if [ "$unsat" -gt 0 ]; then
  echo "D2-kpi-kexts: kpi_requirements_unsatisfied=$unsat"
  sed 's/^/    /' "$tmp/unsat"
else
  echo "D2-kpi-kexts: kpi_requirements_unsatisfied=0 (kernel $our_kver satisfies all declared KPI minimums)"
fi
echo "D2-kpi-kexts: apple_derived_kexts=$kext_count total_unresolved=$total_unresolved"

# --- version comparison ----------------------------------------------------
# Apple's 10.15 System.kext plug-ins declare the kernel version as their
# CFBundleVersion; compare those (available in the xnu tag) with ours.
vdiff=0
for base in BSDKernel IOKit Libkern Mach MACFramework Private Unsupported Kasan; do
  ap="$REF/config/System.kext/PlugIns/$base.kext/Info.plist"
  op="$ROOT/Kernel/xnu/config/System.kext/PlugIns/$base.kext/Info.plist"
  [ -f "$ap" ] && [ -f "$op" ] || continue
  av=$(awk '/<key>CFBundleVersion<\/key>/{getline;gsub(/.*<string>|<\/string>.*/,"");print;exit}' "$ap")
  ov=$(awk '/<key>CFBundleVersion<\/key>/{getline;gsub(/.*<string>|<\/string>.*/,"");print;exit}' "$op")
  if [ "$av" != "$ov" ]; then
    echo "D2-kpi-kexts: version MISMATCH $base ours=$ov apple=$av"
    vdiff=$((vdiff + 1))
  fi
done
echo "D2-kpi-kexts: kpi_bundle_version_mismatches=$vdiff (Apple KPI = $apple_kver)"
# Per-kext OSBundleLibraries values from Apple's 10.15 kext-source plists
# are not published in the xnu-6153.141.1 tag; see INFO_NEEDED in handoff.
echo "D2-kpi-kexts: per-kext 10.15 OSBundleLibraries source unavailable (INFO_NEEDED, no guess)"

[ "$total_unresolved" -eq 0 ] && [ "$vdiff" -eq 0 ] && [ "$unsat" -eq 0 ] || \
  fail "unresolved=$total_unresolved version_mismatch=$vdiff kpi_unsatisfied=$unsat"
echo "D2-kpi-kexts: PASS"
