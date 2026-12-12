#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
H2OUT="$ROOT/out/H2"
RUN="$ROOT/tools/warmvm/run"
TRANSPORT=${WARMVM_GATE_TRANSPORT:-${1:-serial}}
VMSTATE=${WARMVM_STATE:-$H2OUT/warmvm}
if [ "$TRANSPORT" != virtio ]; then
    WARMVM_TRANSPORT_ORDER=serial
    export WARMVM_TRANSPORT_ORDER
else
    WARMVM_STATE="$ROOT/out/H3/warmvm"
    VMSTATE="$WARMVM_STATE"
    export WARMVM_STATE
fi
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
KCBIN="$SR/System/Library/Extensions/RavynVirtIOConsole.kext/Contents/MacOS/RavynVirtIOConsole"
WANT=$( { cat "$ROOT/tools/warmvm/agent/warmvm-agent.c" "$ROOT/tools/warmvm/agent/com.ravyn.warmvm.agent.plist" "$ROOT/tools/warmvm/boot.sh"
          shasum -a 256 "$KCBIN" 2>/dev/null
          shasum -a 256 "$SR/System/Library/Kernels/kernel" "$SR/System/Library/Kernels/kernelcache" 2>/dev/null; } | shasum -a 256 | cut -c1-16)
HAVE=$(cat "$VMSTATE/image/.h2stamp" 2>/dev/null || echo none)
if [ "$WANT" != "$HAVE" ]; then
    echo "gate: (re)building warmvm image stamp want=$WANT have=$HAVE"
    python3 -I "$RUN" stop || true
    sh "$ROOT/tools/warmvm/boot.sh"
    printf '%s' "$WANT" > "$VMSTATE/image/.h2stamp"
else
    echo "gate: warmvm image fresh (stamp $HAVE)"
fi
python3 -I "$RUN" boot
if [ "$TRANSPORT" = virtio ]; then
    grep -a "RavynVirtIOConsole" "$VMSTATE/serial.log" | tail -10 || true
    grep -a "WARMVM-AGENT-READY" "$VMSTATE/serial.log" | tail -3 || true
    python3 -I "$RUN" status | grep -q "transport=virtio" || {
        echo "WARMVM-GATE FAIL: transport is not virtio: $(python3 -I "$RUN" status)"
        exit 1
    }
    echo "gate: transport=virtio active"
    mkdir -p "$H2OUT/probes"
    python3 -I - "$RUN" "$H2OUT/probes" <<'PY'
import hashlib, os, subprocess, sys, time
run, outdir = sys.argv[1], sys.argv[2]
big = os.path.join(outdir, "big16.bin")
back = os.path.join(outdir, "big16.back")
if not os.path.exists(big):
    with open(big, "wb") as f:
        f.write(os.urandom(16 * 1024 * 1024))
want = hashlib.sha256(open(big, "rb").read()).hexdigest()
t0 = time.monotonic()
p = subprocess.run(["python3", "-I", run, "put", big, "/private/tmp/.warmvm/big16.bin"],
                   capture_output=True, timeout=600)
put_dt = time.monotonic() - t0
put_ok = p.returncode == 0 and put_dt < 5.0
print("cold 16 MiB put %.3fs %s" % (put_dt, "PASS" if put_ok else "FAIL rc=%d %r" % (p.returncode, p.stderr[-200:])))
try:
    os.unlink(back)
except OSError:
    pass
t0 = time.monotonic()
p = subprocess.run(["python3", "-I", run, "get", "/private/tmp/.warmvm/big16.bin", back],
                   capture_output=True, timeout=600)
get_dt = time.monotonic() - t0
got = hashlib.sha256(open(back, "rb").read()).hexdigest() if os.path.exists(back) else ""
get_ok = p.returncode == 0 and got == want
print("16 MiB get %.3fs %s" % (get_dt, "PASS" if get_ok else "FAIL rc=%d sha=%s err=%r" % (p.returncode, got[:16], p.stderr[-800:])))
print("16 MiB round trip sha:", "PASS" if got == want else "FAIL", want[:16])
sys.exit(0 if put_ok and get_ok else 1)
PY
fi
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
echo "WARMVM-GATE PASS: transport=$TRANSPORT host hello + fresh libwarmtest.dylib via DYLD_LIBRARY_PATH, 20 warm runs <2s, pid stable $HAVEPID"
