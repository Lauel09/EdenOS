#!/bin/sh
# B7 curl differential probe: prints one stable line per check.
# Host reference: tools/tests/B7-curl-probe.host.txt (generated on macOS
# with the B7-built curl + libcurl).  In the guest, --check compares the
# output with the installed reference and prints B7-PROBE-OK or the diff.
# Usage: B7-curl-probe.sh [--check]
set -u
LC_ALL=C
LANG=C
export LC_ALL LANG
CURL=${CURL:-curl}
HTTPD=${B7_HTTPD:-/usr/local/bin/B7-httpd}
HOSTREF=${B7_HOSTREF:-/usr/local/share/B7/curl-probe.host.txt}

# Host reference generation: point the probe at the B7-built libcurl
# without needing DYLD_* to survive a restricted /bin/sh launch.
if [ -n "${B7_HOST_DYLD_LIB:-}" ]; then
    DYLD_LIBRARY_PATH=$B7_HOST_DYLD_LIB
    export DYLD_LIBRARY_PATH
fi

W=${TMPDIR:-/tmp}/b7c.$$
rm -rf "$W"
mkdir -p "$W" || exit 1
trap 'rm -rf "$W"; [ -n "${SRV:-}" ] && kill "$SRV" 2>/dev/null' EXIT INT TERM

printf 'hello ravyn\n' > "$W/hello.txt"
printf 'nul\000byte\n' > "$W/nul.bin"
printf '0123456789abcdef' > "$W/16.txt"

sum() {
    printf '%s/%s' "$(md5 -q "$1" 2>/dev/null)" "$(wc -c < "$1" | tr -d ' ')"
}

compare() {
    awk 'NR==FNR { a[NR]=$0; n=NR; next }
         { if (FNR in a) { if ($0 != a[FNR]) print "CHANGED " FNR ": " a[FNR] " => " $0 }
           else print "EXTRA " $0; seen[FNR]=1 }
         END { for (i=1;i<=n;i++) if (!(i in seen)) print "MISSING " i ": " a[i] }' "$1" "$2"
}

run() {
    printf 'version.1 %s\n' "$($CURL --version 2>&1 | sed -n 1p | sed 's|zlib/[0-9.]*|zlib/V|')"
    printf 'version.features %s\n' "$($CURL --version 2>&1 | grep '^Features:' | sed 's/^Features: //;s/ /\n/g' | sort | tr '\n' ' ')"
    printf 'version.protocols %s\n' "$($CURL --version 2>&1 | grep '^Protocols:' | sed 's/^Protocols: //;s/ /\n/g' | sort | tr '\n' ' ')"
    for f in hello.txt nul.bin 16.txt; do
        out=$($CURL -sS -o "$W/get.$f" -w 'code=%{http_code} size=%{size_download}' "file://$W/$f" 2>&1)
        printf 'file.%s %s rc=%s sum=%s\n' "$f" "$out" "$?" "$(sum "$W/get.$f")"
    done
    $CURL -sS -o /dev/null "file://$W/absent" > "$W/miss.out" 2>&1
    printf 'file.missing rc=%s msg=%s\n' "$?" \
        "$(sed -e "s|$W|DIR|g" "$W/miss.out" | head -1)"
    if [ -n "${CURL2:-}" ] && [ -x "$CURL2" ]; then
        for f in hello.txt 16.txt; do
            a=$($CURL -s "file://$W/$f" 2>/dev/null | md5)
            b=$($CURL2 -s "file://$W/$f" 2>/dev/null | md5)
            [ "$a" = "$b" ] && r=agree || r=DIFF
            printf 'apple.%s %s\n' "$f" "$r"
        done
        $CURL2 -s -o /dev/null "file://$W/absent" 2>/dev/null
        printf 'apple.missing rc=%s\n' "$?"
    else
        printf 'apple SKIP no-curl2\n'
    fi
    if [ -n "$HTTPD" ] && [ -x "$HTTPD" ]; then
        PORT=$(( 20000 + ($$ % 10000) ))
        "$HTTPD" "$PORT" > "$W/httpd.log" 2>&1 &
        SRV=$!
        i=0
        while [ $i -lt 50 ]; do
            $CURL -s -o "$W/http.out" "http://127.0.0.1:$PORT/" && break
            i=$((i + 1))
            sleep 1
        done
        printf 'http.loopback body=%s\n' "$(cat "$W/http.out" 2>/dev/null)"
        printf 'http.loopback.code %s\n' "$($CURL -s -o /dev/null -w '%{http_code}' "http://127.0.0.1:$PORT/")"
        kill "$SRV" 2>/dev/null; SRV=
    else
        printf 'http.loopback SKIP no-httpd\n'
    fi
}

if [ "${1:-}" = --check ]; then
    run > "$W/now.txt" 2>&1
    if [ ! -f "$HOSTREF" ]; then
        echo "B7-PROBE-DIFF no host reference at $HOSTREF"
        cat "$W/now.txt"
        exit 1
    fi
    compare "$HOSTREF" "$W/now.txt" > "$W/diff.txt" 2>&1
    if [ -s "$W/diff.txt" ]; then
        echo B7-PROBE-DIFF
        cat "$W/diff.txt"
        exit 1
    fi
    echo B7-PROBE-OK
else
    run
fi
