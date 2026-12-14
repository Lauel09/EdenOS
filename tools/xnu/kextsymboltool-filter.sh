#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# kextsymboltool wrapper: drop export names the kernel does not define.
#
# The symbolset kexts (System.kext/PlugIns/*.kext) are generated from Apple's
# static exports files, which list symbols from builds with a full iig
# implementation generator and APPLE_KEXT_VTABLE_PADDING=1.  This kernel has
# neither (padding 0 matches the in-tree kexts; the iig stub writes no kernel
# implementations), so some exports exist in no TU and kextsymboltool aborts
# with "exported name not in import list".
#
# Keep an export only if it is in the import list (the linked kernel's
# external symbols) or is a wildcard (the tool expands those itself).  A
# dropped name cannot be imported by a kext: it is not in the kernel at all.
# Dropped names go to $KEXT_SYMBOLSET_DROP_LOG when set; one summary line per
# export file goes to stderr.
#
# KEXT_SYMBOLTOOL_REAL must name the built kextsymboltool binary.
set -eu
: "${KEXT_SYMBOLTOOL_REAL:?set KEXT_SYMBOLTOOL_REAL to the kextsymboltool binary}"

TMP=$(mktemp -d "${TMPDIR:-/private/tmp}/kextsymfilter.XXXXXX")
trap 'rm -rf "$TMP"' EXIT INT TERM

: > "$TMP/imports"
prev=
for a in "$@"; do
    if [ "$prev" = "-import" ]; then
        cat "$a" >> "$TMP/imports"
    fi
    prev=$a
done
sort -u "$TMP/imports" -o "$TMP/imports"
if [ ! -s "$TMP/imports" ]; then
    # No import list (e.g. -sect mode): nothing to filter against.
    exec "$KEXT_SYMBOLTOOL_REAL" "$@"
fi

: > "$TMP/args"
n=0
prev=
for a in "$@"; do
    case "$prev" in
        -export)
            f="$TMP/export.$n"
            n=$((n + 1))
            awk -v drop="${KEXT_SYMBOLSET_DROP_LOG:-}" -v src="$a" '
                FILENAME == ARGV[1] { keep[$1] = 1; next }
                /^[[:space:]]*$/ || /^#/ { print; next }
                {
                    s = $1
                    if (index(s, ":") > 0) {
                        s = substr(s, index(s, ":") + 1)
                        if (s == "")
                            s = $2
                    } else if ($2 == ":")
                        s = $3
                    if (s ~ /\*$/) {
                        p = substr(s, 1, length(s) - 1)
                        for (k in keep) {
                            if (index(k, p) == 1) { print; next }
                        }
                        dropped++
                        if (drop != "") print s >> drop
                        next
                    }
                    if (s in keep) { print; next }
                    dropped++
                    if (drop != "") print s >> drop
                }
                END {
                    if (dropped)
                        printf "kextsymboltool-filter: %s: dropped %d exports not in the kernel\n", \
                            src, dropped > "/dev/stderr"
                }
            ' "$TMP/imports" "$a" > "$f"
            printf '%s\0' -export "$f" >> "$TMP/args"
            ;;
        -import|-arch|-output)
            printf '%s\0' "$prev" "$a" >> "$TMP/args"
            ;;
        *)
            case "$a" in
                -export|-import|-arch|-output) ;;
                *) printf '%s\0' "$a" >> "$TMP/args" ;;
            esac
            ;;
    esac
    prev=$a
done

xargs -0 "$KEXT_SYMBOLTOOL_REAL" < "$TMP/args"
