#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
H2OUT="$ROOT/out/H2"
RUN="$ROOT/tools/warmvm/run"
trap 'python3 -I "$RUN" stop >/dev/null 2>&1 || true' EXIT INT TERM
mkdir -p "$H2OUT/probes"
clang -arch arm64 -mmacosx-version-min=11.0 -dynamiclib \
    -install_name /usr/local/lib/libwarmtest.dylib \
    -o "$H2OUT/probes/libwarmtest.dylib" "$ROOT/tools/warmvm/probes/warmtest.c"
clang -arch arm64 -mmacosx-version-min=11.0 \
    -o "$H2OUT/probes/hello" "$ROOT/tools/warmvm/probes/hello.c" \
    -L"$H2OUT/probes" -lwarmtest
echo "gate: probes built"
otool -L "$H2OUT/probes/hello" | sed -n '1,4p'
SR=${WARMVM_SYSROOT:-$ROOT/../build/sysroot-arm64}
WANT=$( { cat "$ROOT/tools/warmvm/agent/warmvm-agent.c" "$ROOT/tools/warmvm/agent/com.ravyn.warmvm.agent.plist" "$ROOT/tools/warmvm/boot.sh"
          shasum -a 256 "$SR/System/Library/Kernels/kernel" "$SR/System/Library/Kernels/kernelcache" 2>/dev/null; } | shasum -a 256 | cut -c1-16)
HAVE=$(cat "$H2OUT/warmvm/image/.h2stamp" 2>/dev/null || echo none)
if [ "$WANT" != "$HAVE" ]; then
    echo "gate: (re)building warmvm image stamp want=$WANT have=$HAVE"
    python3 -I "$RUN" stop || true
    sh "$ROOT/tools/warmvm/boot.sh"
    printf '%s' "$WANT" > "$H2OUT/warmvm/image/.h2stamp"
else
    echo "gate: warmvm image fresh (stamp $HAVE)"
fi
python3 -I "$RUN" boot
python3 -I "$RUN" put "$H2OUT/probes/libwarmtest.dylib" /private/tmp/.warmvm/rootfs/usr/local/lib/libwarmtest.dylib
HAVEPID=$(python3 -I "$RUN" status | sed -n 's/.*pid=\([0-9]*\).*/\1/p')
python3 -I - "$RUN" "$HAVEPID" "$H2OUT/probes/hello" <<'PY'
import subprocess, sys, time
run, pid0, hello = sys.argv[1], sys.argv[2], sys.argv[3]
fails = 0
slowest = 0.0
t0 = time.monotonic()
p = subprocess.run(["python3", "-I", run, "--dyld-library-path=/private/tmp/.warmvm/rootfs/usr/local/lib",
                    hello, "warm"], capture_output=True, timeout=180)
print("warm-up (cold, includes first payload transfer): %.3fs rc=%d" % (time.monotonic() - t0, p.returncode))
for i in range(20):
    t0 = time.monotonic()
    p = subprocess.run(["python3", "-I", run, "--dyld-library-path=/private/tmp/.warmvm/rootfs/usr/local/lib",
                        hello, "warm"], capture_output=True, timeout=180)
    dt = time.monotonic() - t0
    slowest = max(slowest, dt)
    ok = p.returncode == 0 and b"HELLO-OK" in p.stdout and b"warmtest=42" in p.stdout and b" warm\n" in p.stdout
    print("run %02d %.3fs %s rc=%d out=%r" % (i + 1, dt, "PASS" if ok and dt < 2.0 else "FAIL", p.returncode, p.stdout[:80]))
    if not ok or dt >= 2.0:
        fails += 1
        print("  stderr tail:", p.stderr[-400:])
p = subprocess.run(["python3", "-I", run, hello, "warm"], capture_output=True, timeout=180)
neg_ok = p.returncode != 0
print("without-dyld-path must fail to load libwarmtest:", "PASS" if neg_ok else "FAIL rc=0 out=%r" % p.stdout[:120])
if not neg_ok:
    fails += 1
p = subprocess.run(["python3", "-I", run, "guest:/bin/echo", "guest-ok"], capture_output=True, timeout=180)
print("guest-path echo:", "PASS" if p.returncode == 0 and p.stdout.strip() == b"guest-ok" else "FAIL rc=%d out=%r err=%r" % (p.returncode, p.stdout, p.stderr[-300:]))
if not (p.returncode == 0 and p.stdout.strip() == b"guest-ok"):
    fails += 1
print("slowest warm run: %.3fs" % slowest)
sys.exit(1 if fails else 0)
PY
AFTERPID=$(python3 -I "$RUN" status | sed -n 's/.*pid=\([0-9]*\).*/\1/p')
if [ "$HAVEPID" != "$AFTERPID" ] || [ -z "$HAVEPID" ]; then
    echo "WARMVM-GATE FAIL: VM restarted during runs (pid $HAVEPID -> $AFTERPID)"
    exit 1
fi
echo "WARMVM-GATE PASS: host hello + fresh libwarmtest.dylib via DYLD_LIBRARY_PATH, 20 warm runs <2s, pid stable $HAVEPID"
