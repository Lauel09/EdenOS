#!/bin/bash
# D2 step 1 gate: kernel exports and KPI bundle versions vs Apple's XNU 10.15.6.
#
# Compares our Kernel/xnu/config/*.exports (generic + x86_64) against the
# reference Apple open-source xnu tag xnu-6153.141.1 (Kernel version 19.6.0)
# for every KPI bundle.  Reports, per bundle, the symbols Apple exports that
# ours does not, and any KPI version mismatch.  PASS only when both counts
# are zero for $ARCH (D2_ARCH, default x86_64; lane A8 added arm64).
# Wildcard specs (e.g. __ZN5IOCPU*) are honoured: ours
# may either carry the same wildcard or spell out every matching kernel
# symbol explicitly; the latter is checked against the built kernel when one
# is available.  Host-side only: no bootslot needed.
#
# Reference source: Apple xnu-6153.141.1, config/*.exports and
# config/System.kext/PlugIns/*.kext/Info.plist (APSL).  Clone with:
#   git clone --depth 1 --branch xnu-6153.141.1 \
#       https://github.com/apple-oss-distributions/xnu.git \
#       $RT/research/xnu-10.15.6
# Override the clone location with XNU_REF=/path/to/xnu-10.15.6.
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
OURS=${D2_EXPORTS_DIR:-$ROOT/Kernel/xnu/config}
# The build clone lives next to this tree in both the main checkout
# ($RT/ravynos -> $RT/build) and a worktree ($RT/wt/<ID>/ravynos ->
# $RT/wt/<ID>/build).  D2_BUILD overrides it.
BUILD=${D2_BUILD:-$ROOT/../build}

fail() { echo "D2-kpi-exports: FAIL $*"; exit 1; }

[ -d "$REF/config" ] || fail "no Apple reference at $REF/config (set XNU_REF)"
[ -d "$OURS" ] || fail "no $OURS"

# bundle-id -> exports-file base name
BUNDLES=(
  "com.apple.kpi.bsd:BSDKernel"
  "com.apple.kpi.iokit:IOKit"
  "com.apple.kpi.libkern:Libkern"
  "com.apple.kpi.mach:Mach"
  "com.apple.kpi.unsupported:Unsupported"
  "com.apple.kpi.private:Private"
)

# Optional built kernel, used only to verify wildcard expansions.
# Lane A8: ARCH=arm64 also probes the arm64 kernel object's release binary
# (out/arm64-xnu/RELEASE_ARM64_BCM2837, tools/tests/A1-arm64-kernel.sh).
KERN=""
for c in "$BUILD$ROOT/Kernel/xnu/RELEASE_X86_64/kernel" \
         "$RT/build$ROOT/Kernel/xnu/RELEASE_X86_64/kernel"; do
  [ -f "$c" ] && { KERN=$c; break; }
done
if [ "$ARCH" = arm64 ]; then
  KERN=""
  for c in "$ROOT/out/arm64-xnu/RELEASE_ARM64_BCM2837/kernel.release.bcm2837"; do
    [ -f "$c" ] && { KERN=$c; break; }
  done
fi

# Normalise an exports file into a stream of specs: one per symbol name,
# aliases contribute both sides, comments/blanks dropped, wildcards kept.
specs() {
  sed -e 's/[[:space:]]*#.*$//' -e 's/^[[:space:]]*//' -e 's/[[:space:]]*$//' |
  awk 'NF' |
  awk -F: '{ if (NF==2) { print $1; print $2 } else { print $1 } }' |
  sed -e 's/^[[:space:]]*//' -e 's/[[:space:]]*$//' |
  sort -u
}

tmp=$(mktemp -d "${TMPDIR:-/tmp}/D2kpi.XXXXXX") || fail "mktemp"
trap 'rm -rf "$tmp"' EXIT

total_missing=0
total_ver=0
for entry in "${BUNDLES[@]}"; do
  bid=${entry%%:*}
  base=${entry#*:}
  af="$REF/config/$base.exports"
  ax="$REF/config/$base.$ARCH.exports"
  of="$OURS/$base.exports"
  ox="$OURS/$base.$ARCH.exports"
  for f in "$af" "$ax" "$of" "$ox"; do
    [ -f "$f" ] || fail "missing exports file $f"
  done

  cat "$af" "$ax" | specs > "$tmp/apple"
  cat "$of" "$ox" | specs > "$tmp/ours"
  : > "$tmp/missing"

  # Literal Apple specs must be literally offered by ours.
  while IFS= read -r s; do
    case "$s" in *'*'*) continue;; esac
    grep -qxF "$s" "$tmp/ours" || echo "$s" >> "$tmp/missing"
  done < "$tmp/apple"

  # Wildcard Apple specs: covered by an identical/our-superset wildcard, or
  # (with a built kernel) by explicit symbols covering every kernel match.
  while IFS= read -r pat; do
    case "$pat" in *'*'*) ;; *) continue;; esac
    # Identical wildcard present?
    grep -qxF "$pat" "$tmp/ours" && continue
    # A wildcard of ours that subsumes the Apple pattern?
    covered=0
    while IFS= read -r op; do
      case "$op" in
        *'*'*)
          pre=${op%\*}
          case "$pat" in "$pre"*) covered=1; break;; esac
          ;;
      esac
    done < "$tmp/ours"
    [ "$covered" -eq 1 ] && continue
    # Otherwise every kernel symbol matching the Apple pattern must be
    # offered (explicitly or by one of our wildcards).
    if [ -n "$KERN" ]; then
      re="^$(printf '%s' "$pat" | sed -e 's/[\/&]/\\&/g' -e 's/\*/.*/g')$"
      nm -gU "$KERN" 2>/dev/null | awk '{print $NF}' | grep -E "$re" |
      while IFS= read -r sym; do
        if ! grep -qxF "$sym" "$tmp/ours"; then
          ok=0
          while IFS= read -r op2; do
            case "$op2" in
              *'*'*)
                cre="^$(printf '%s' "$op2" | sed -e 's/[\/&]/\\&/g' -e 's/\*/.*/g')$"
                echo "$sym" | grep -qE "$cre" && { ok=1; break; }
                ;;
            esac
          done < "$tmp/ours"
          [ "$ok" -eq 0 ] && echo "$sym" >> "$tmp/missing"
        fi
      done
    else
      echo "$pat (wildcard; no built kernel to verify expansion)" >> "$tmp/missing"
    fi
  done < "$tmp/apple"

  n=$(sort -u "$tmp/missing" | grep -c .)
  total_missing=$((total_missing + n))
  printf 'D2-kpi-exports: %-24s apple_specs=%-5s our_specs=%-5s missing=%s\n' \
    "$bid" "$(wc -l < "$tmp/apple" | tr -d ' ')" "$(wc -l < "$tmp/ours" | tr -d ' ')" "$n"
  [ "$n" -gt 0 ] && sort -u "$tmp/missing" | grep . | sed 's/^/    /'
done

# Version checks: kernel master version and the KPI bundle plists.
# MasterVersion is the Darwin identity (uname -r); the Apple reference is the
# XNU import. Either value is accepted, the host's own is preferred (C11).
av=$(head -1 "$REF/config/MasterVersion" | tr -d '[:space:]')
ov=$(head -1 "$OURS/MasterVersion" | tr -d '[:space:]')
hv=$(sysctl -n kern.osrelease 2>/dev/null || true)
if [ "$av" = "$ov" ]; then
  echo "D2-kpi-exports: version Kernel=$ov (Apple $(basename "$REF") = $av)"
elif [ -n "$hv" ] && [ "$hv" = "$ov" ]; then
  echo "D2-kpi-exports: version Kernel=$ov (Darwin identity = host $hv; Apple import $(basename "$REF") = $av; Docs/compat/C11.md)"
else
  echo "D2-kpi-exports: version MISMATCH ours=$ov Apple=$av host=$hv"
  total_ver=$((total_ver + 1))
fi

for entry in "${BUNDLES[@]}"; do
  bid=${entry%%:*}; base=${entry#*:}
  ap="$REF/config/System.kext/PlugIns/$base.kext/Info.plist"
  op="$OURS/System.kext/PlugIns/$base.kext/Info.plist"
  [ -f "$ap" ] && [ -f "$op" ] || continue
  for key in CFBundleIdentifier CFBundleVersion; do
    a=$(awk -v k="$key" '$0 ~ "<key>" k "</key>" {getline; gsub(/.*<string>|<\/string>.*/, ""); print; exit}' "$ap")
    o=$(awk -v k="$key" '$0 ~ "<key>" k "</key>" {getline; gsub(/.*<string>|<\/string>.*/, ""); print; exit}' "$op")
    if [ "$a" != "$o" ]; then
      echo "D2-kpi-exports: version MISMATCH $bid $key ours=$o Apple=$a"
      total_ver=$((total_ver + 1))
    fi
  done
done

echo "D2-kpi-exports: TOTAL missing=$total_missing version_mismatch=$total_ver arch=$ARCH"
[ "$total_missing" -eq 0 ] && [ "$total_ver" -eq 0 ] || \
  fail "missing=$total_missing version_mismatch=$total_ver"
echo "D2-kpi-exports: PASS"
