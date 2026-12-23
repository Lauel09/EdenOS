#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-P2-LIVE-63-cfprefsd-leak-gate.sh
# Verification gate for P2-LIVE-63 (cfprefsd / libxpc idle & soak memory leak):
#   - Host macOS reference + cfprefsd store/bplist + libxpc wire ASan soak
#   - Live arm64 HVF guest soak against cfprefsd (>= 2400 XPC/CFPreferences
#     requests across 4 domains + 50 peer connect/cancel cycles + 10 s settle)
#   - Asserts bounded cfprefsd RSS delta (< 2 MB), bounded Mach ports, 0 crashes
#
# Usage:
#   sh tools/tests/HB-P2-LIVE-63-cfprefsd-leak-gate.sh --host-only
#   sh tools/tests/HB-P2-LIVE-63-cfprefsd-leak-gate.sh --arch arm64

set -eu

run_guest_gate() {
    PROBE="${PROBE:-/usr/local/bin/HB-P2-LIVE-63-cfprefsd-probe}"
    OUT="/tmp/hb-p2-live-63.out"
    ERR="/tmp/hb-p2-live-63.err"

    if [ ! -x "$PROBE" ]; then
        echo "HB-P2-LIVE-63-FAIL reason=missing_probe path=$PROBE"
        exit 1
    fi

    RC=0
    "$PROBE" >"$OUT" 2>"$ERR" || RC=$?
    cat "$OUT"
    if [ -s "$ERR" ]; then
        echo "--- PROBE STDERR ---"
        cat "$ERR"
    fi

    CRASHES=0
    if [ -d /Library/Logs/DiagnosticReports ]; then
        CRASHES=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cE 'cfprefsd|HB-P2-LIVE-63|\.crash$|\.ips$' || true)
    fi

    if [ "$RC" -ne 0 ] || ! grep -q "^FAILS=0$" "$OUT" || ! grep -q "^HB-P2-LIVE-63-PROBE-DONE$" "$OUT"; then
        echo "HB-P2-LIVE-63-FAIL reason=probe_failed rc=$RC crashes=$CRASHES"
        exit 1
    fi
    if [ "$CRASHES" -ne 0 ]; then
        echo "HB-P2-LIVE-63-FAIL reason=reportcrash_corpses crashes=$CRASHES"
        exit 1
    fi

    echo "HB-P2-LIVE-63-PASS fails=0 crashes=0"
    exit 0
}

for arg in "$@"; do
    if [ "$arg" = "--guest" ]; then
        run_guest_gate
    fi
done

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/lib/gate-common.sh"

GATE_OUT_DEFAULT="/tmp/eden-gate-P2-LIVE-63"
GATE_OUT="${GATE_OUT:-$GATE_OUT_DEFAULT}"
gate_init "P2-LIVE-63" "$@"

UNIT_SRC="$GATE_ROOT/tools/tests/unittests/cfprefsd/p2_live63_cfprefsd_leak_test.c"
[ -f "$UNIT_SRC" ] || gate_die "Missing unit test source: $UNIT_SRC"

# 1. Host macOS reference + cfprefsd store/bplist + libxpc wire ASan soak
gate_info "Running host macOS reference + cfprefsd/libxpc unit soak (plain -O2)"
HOST_BIN="$GATE_OUT/p2_live63_unit_host"
clang -O2 -Wall -Wextra -framework CoreFoundation "$UNIT_SRC" -o "$HOST_BIN"
"$HOST_BIN" | tee "$GATE_OUT/host-unit.out"
grep -q "^P2_LIVE_63_UNIT_RESULT FAILS=0$" "$GATE_OUT/host-unit.out" || \
    gate_die "Host plain unit soak failed"

gate_info "Running host ASan/UBSan soak via verify-code.sh --asan"
sh "$GATE_ROOT/tools/fleet/verify-code.sh" --asan "$UNIT_SRC" | tee "$GATE_OUT/host-asan.out"
grep -q "^P2_LIVE_63_UNIT_RESULT FAILS=0$" "$GATE_OUT/host-asan.out" || \
    gate_die "Host ASan unit soak failed"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "Host-only pass complete"
    exit 0
fi

# Never boot an amd64 VM from this gate (arm64 HVF only)
for _a in $GATE_ARCHES; do
    if [ "$_a" != "arm64" ]; then
        gate_die "Unsupported VM arch '$_a': P2-LIVE-63 live gate runs on --arch arm64 (HVF) only"
    fi
done

find_qemu() {
    _bin="$1"
    if command -v "$_bin" >/dev/null 2>&1; then
        command -v "$_bin"
        return 0
    fi
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/bin"} /usr/local/bin /usr/bin; do
        if [ -x "$_dir/$_bin" ]; then
            echo "$_dir/$_bin"
            return 0
        fi
    done
    gate_die "QEMU binary not found: $_bin"
}

find_edk2() {
    _fd="$1"
    _brew_prefix=""
    if command -v brew >/dev/null 2>&1; then
        _brew_prefix=$(brew --prefix 2>/dev/null || true)
    fi
    for _dir in ${_brew_prefix:+"$_brew_prefix/share/qemu"} /usr/local/share/qemu /usr/share/qemu; do
        if [ -f "$_dir/$_fd" ]; then
            echo "$_dir/$_fd"
            return 0
        fi
    done
    gate_die "EDK2 firmware not found: $_fd"
}

emit_guest_probe_src() {
    _dst="$1"
    cat > "$_dst" <<'EOF'
/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <errno.h>
#include <mach/mach.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <unistd.h>
#include <xpc/xpc.h>

#define STORM_ITERS 2400
#define PEER_CHURN_ITERS 50
#define SETTLE_SECS 10
#define MAX_RSS_DELTA_KB 2048
#define MAX_PORT_DELTA 8

static pid_t
find_cfprefsd_pid(void)
{
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 };
    size_t sz = 0;
    if (sysctl(mib, 4, NULL, &sz, NULL, 0) != 0 || sz == 0)
        return -1;
    struct kinfo_proc *procs = malloc(sz);
    if (!procs)
        return -1;
    if (sysctl(mib, 4, procs, &sz, NULL, 0) != 0) {
        free(procs);
        return -1;
    }
    size_t count = sz / sizeof(struct kinfo_proc);
    pid_t found = -1;
    for (size_t i = 0; i < count; i++) {
        if (strcmp(procs[i].kp_proc.p_comm, "cfprefsd") == 0) {
            found = procs[i].kp_proc.p_pid;
            break;
        }
    }
    free(procs);
    return found;
}

static int
sample_task_stats(mach_port_t task, int64_t *rss_kb, int64_t *ports,
    int64_t *n_recv, int64_t *n_send, int64_t *n_dead)
{
    struct mach_task_basic_info info;
    memset(&info, 0, sizeof(info));
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(task, MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) != KERN_SUCCESS)
        return -1;
    *rss_kb = (int64_t)(info.resident_size / 1024u);
    if (n_recv) *n_recv = 0;
    if (n_send) *n_send = 0;
    if (n_dead) *n_dead = 0;

    mach_port_name_array_t names = NULL;
    mach_msg_type_number_t nnames = 0;
    mach_port_type_array_t types = NULL;
    mach_msg_type_number_t ntypes = 0;
    if (mach_port_names(task, &names, &nnames, &types, &ntypes) == KERN_SUCCESS) {
        *ports = (int64_t)nnames;
        for (mach_msg_type_number_t i = 0; i < ntypes; i++) {
            if (n_recv && (types[i] & MACH_PORT_TYPE_RECEIVE)) (*n_recv)++;
            if (n_send && (types[i] & MACH_PORT_TYPE_SEND)) (*n_send)++;
            if (n_dead && (types[i] & MACH_PORT_TYPE_DEAD_NAME)) (*n_dead)++;
        }
        if (names)
            vm_deallocate(mach_task_self(), (vm_address_t)names, nnames * sizeof(*names));
        if (types)
            vm_deallocate(mach_task_self(), (vm_address_t)types, ntypes * sizeof(*types));
    } else {
        *ports = -1;
    }
    return 0;
}

static int
sample_pid_stats(pid_t pid, int64_t *rss_kb, int64_t *ports,
    int64_t *n_recv, int64_t *n_send, int64_t *n_dead)
{
    mach_port_t tport = MACH_PORT_NULL;
    kern_return_t kr = task_for_pid(mach_task_self(), pid, &tport);
    if (kr == KERN_SUCCESS && tport != MACH_PORT_NULL) {
        int rc = sample_task_stats(tport, rss_kb, ports, n_recv, n_send, n_dead);
        mach_port_deallocate(mach_task_self(), tport);
        if (rc == 0)
            return 0;
    }
    /* Fallback to ps for RSS if task_for_pid is restricted */
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "ps -o rss= -p %d", (int)pid);
    FILE *fp = popen(cmd, "r");
    if (!fp)
        return -1;
    long kb = -1;
    if (fscanf(fp, "%ld", &kb) != 1)
        kb = -1;
    pclose(fp);
    if (kb < 0)
        return -1;
    *rss_kb = (int64_t)kb;
    *ports = -1;
    return 0;
}

static xpc_connection_t
open_cfprefsd(void)
{
    xpc_connection_t conn = xpc_connection_create_mach_service(
        "com.apple.cfprefsd.daemon", NULL, 0);
    if (!conn)
        return NULL;
    xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) {
        (void)ev;
    });
    xpc_connection_resume(conn);
    return conn;
}

static int
send_cfprefs_req(xpc_connection_t conn, int64_t op, const char *domain, const char *key)
{
    xpc_object_t req = xpc_dictionary_create(NULL, NULL, 0);
    xpc_dictionary_set_int64(req, "CFPreferencesOperation", op);
    xpc_dictionary_set_string(req, "CFPreferencesDomain", domain);
    xpc_dictionary_set_bool(req, "CFPreferencesAnyUser", false);
    xpc_dictionary_set_bool(req, "CFPreferencesCurrentHost", false);
    if (key)
        xpc_dictionary_set_string(req, "CFPreferencesKey", key);

    xpc_object_t reply = xpc_connection_send_message_with_reply_sync(conn, req);
    xpc_release(req);
    if (!reply)
        return -1;
    xpc_type_t rt = xpc_get_type(reply);
    int rc = 0;
    if (rt != XPC_TYPE_DICTIONARY) {
        rc = -2;
    } else {
        int64_t err = xpc_dictionary_get_int64(reply, "CFPreferencesError");
        if (err != 0)
            rc = (int)err;
    }
    xpc_release(reply);
    return rc;
}

int
main(void)
{
    int fails = 0;
    const char *domains[4] = {
        "com.edenos.pulse",
        "com.edenos.dock",
        "com.edenos.finder",
        "org.edenos.p2live63.soak",
    };

    /* Seed domains via CFPreferences and wake cfprefsd */
    for (int d = 0; d < 4; d++) {
        CFStringRef dom = CFStringCreateWithCString(NULL, domains[d], kCFStringEncodingUTF8);
        CFStringRef k = CFSTR("p2_live63_seed");
        CFStringRef v = CFSTR("seeded");
        CFPreferencesSetAppValue(k, v, dom);
        CFPreferencesAppSynchronize(dom);
        CFTypeRef got = CFPreferencesCopyAppValue(k, dom);
        if (got)
            CFRelease(got);
        CFRelease(dom);
    }

    xpc_connection_t conn = open_cfprefsd();
    if (!conn) {
        fprintf(stderr, "FAIL: open_cfprefsd returned NULL\n");
        printf("FAILS=1\nHB-P2-LIVE-63-PROBE-DONE\n");
        return 1;
    }

    /* Warmup 100 requests so cfprefsd caches & one-time arenas settle */
    int warm_errs = 0;
    for (int i = 0; i < 100; i++) {
        const char *dom = domains[i & 3];
        if (send_cfprefs_req(conn, 1, dom, NULL) != 0)
            warm_errs++;
        if (send_cfprefs_req(conn, 5, dom, "p2_live63_seed") != 0)
            warm_errs++;
    }
    sleep(1);

    pid_t pid0 = find_cfprefsd_pid();
    int64_t srv_rss0 = -1, srv_ports0 = -1, r0 = 0, s0 = 0, d0 = 0;
    int64_t cli_rss0 = -1, cli_ports0 = -1;
    if (pid0 <= 0 || sample_pid_stats(pid0, &srv_rss0, &srv_ports0, &r0, &s0, &d0) != 0) {
        fprintf(stderr, "FAIL: could not sample cfprefsd before storm (pid=%d)\n", (int)pid0);
        xpc_connection_cancel(conn);
        xpc_release(conn);
        printf("FAILS=1\nHB-P2-LIVE-63-PROBE-DONE\n");
        return 1;
    }
    sample_task_stats(mach_task_self(), &cli_rss0, &cli_ports0, NULL, NULL, NULL);

    printf("BASELINE cfprefsd_pid=%d srv_rss_kb=%lld srv_ports=%lld (recv=%lld send=%lld dead=%lld) cli_rss_kb=%lld cli_ports=%lld warm_errs=%d\n",
        (int)pid0, (long long)srv_rss0, (long long)srv_ports0,
        (long long)r0, (long long)s0, (long long)d0,
        (long long)cli_rss0, (long long)cli_ports0, warm_errs);
    fflush(stdout);

    /* Sustained high-rate storm: >= 2400 XPC requests across 4 domains + CFPreferences writes */
    int storm_errs = 0;
    for (int i = 0; i < STORM_ITERS; i++) {
        const char *dom = domains[i & 3];
        int op = (i % 4 == 0) ? 1 : ((i % 4 == 1) ? 5 : ((i % 4 == 2) ? 4 : 3));
        const char *key = (op == 5) ? "p2_live63_seed" : NULL;
        if (send_cfprefs_req(conn, op, dom, key) != 0)
            storm_errs++;

        if ((i % 40) == 0) {
            char vbuf[64];
            snprintf(vbuf, sizeof(vbuf), "iter-%d", i);
            CFStringRef cdom = CFStringCreateWithCString(NULL, dom, kCFStringEncodingUTF8);
            CFStringRef cval = CFStringCreateWithCString(NULL, vbuf, kCFStringEncodingUTF8);
            CFPreferencesSetAppValue(CFSTR("p2_live63_seq"), cval, cdom);
            CFPreferencesAppSynchronize(cdom);
            CFTypeRef got = CFPreferencesCopyAppValue(CFSTR("p2_live63_seq"), cdom);
            if (got)
                CFRelease(got);
            CFRelease(cval);
            CFRelease(cdom);
        }
    }

    /* Peer connect/request/cancel churn to verify Mach port teardown */
    int churn_errs = 0;
    for (int i = 0; i < PEER_CHURN_ITERS; i++) {
        xpc_connection_t tmp = open_cfprefsd();
        if (!tmp) {
            churn_errs++;
            continue;
        }
        if (send_cfprefs_req(tmp, 1, domains[i & 3], NULL) != 0)
            churn_errs++;
        xpc_connection_cancel(tmp);
        xpc_release(tmp);
    }

    /* Idle settle */
    sleep(SETTLE_SECS);

    pid_t pid1 = find_cfprefsd_pid();
    int64_t srv_rss1 = -1, srv_ports1 = -1, r1 = 0, s1 = 0, d1 = 0;
    int64_t cli_rss1 = -1, cli_ports1 = -1;
    if (pid1 <= 0 || sample_pid_stats(pid1, &srv_rss1, &srv_ports1, &r1, &s1, &d1) != 0) {
        fprintf(stderr, "FAIL: could not sample cfprefsd after storm (pid=%d)\n", (int)pid1);
        fails++;
    }
    sample_task_stats(mach_task_self(), &cli_rss1, &cli_ports1, NULL, NULL, NULL);

    int64_t srv_rss_delta = (srv_rss1 >= 0 && srv_rss0 >= 0) ? (srv_rss1 - srv_rss0) : -1;
    int64_t srv_port_delta = (srv_ports1 >= 0 && srv_ports0 >= 0) ? (srv_ports1 - srv_ports0) : 0;
    int64_t cli_rss_delta = (cli_rss1 >= 0 && cli_rss0 >= 0) ? (cli_rss1 - cli_rss0) : -1;
    int64_t cli_port_delta = (cli_ports1 >= 0 && cli_ports0 >= 0) ? (cli_ports1 - cli_ports0) : 0;

    printf("POST_SOAK cfprefsd_pid=%d srv_rss_kb=%lld srv_ports=%lld (recv=%lld send=%lld dead=%lld) srv_rss_delta_kb=%lld srv_port_delta=%lld cli_rss_delta_kb=%lld cli_port_delta=%lld storm_errs=%d churn_errs=%d\n",
        (int)pid1, (long long)srv_rss1, (long long)srv_ports1,
        (long long)r1, (long long)s1, (long long)d1,
        (long long)srv_rss_delta, (long long)srv_port_delta,
        (long long)cli_rss_delta, (long long)cli_port_delta,
        storm_errs, churn_errs);

    if (pid1 != pid0) {
        fprintf(stderr, "FAIL: cfprefsd PID changed (%d -> %d)\n", (int)pid0, (int)pid1);
        fails++;
    }
    if (warm_errs != 0 || storm_errs != 0 || churn_errs != 0) {
        fprintf(stderr, "FAIL: XPC errors detected (warm=%d storm=%d churn=%d)\n",
            warm_errs, storm_errs, churn_errs);
        fails++;
    }
    if (srv_rss_delta < 0 || srv_rss_delta > MAX_RSS_DELTA_KB) {
        fprintf(stderr, "FAIL: cfprefsd RSS delta %lld KB exceeded %d KB\n",
            (long long)srv_rss_delta, MAX_RSS_DELTA_KB);
        fails++;
    }
    if (srv_ports0 >= 0 && srv_ports1 >= 0 && srv_port_delta > MAX_PORT_DELTA) {
        fprintf(stderr, "FAIL: cfprefsd Mach port delta %lld exceeded %d\n",
            (long long)srv_port_delta, MAX_PORT_DELTA);
        fails++;
    }
    if (cli_rss_delta > MAX_RSS_DELTA_KB) {
        fprintf(stderr, "FAIL: client RSS delta %lld KB exceeded %d KB\n",
            (long long)cli_rss_delta, MAX_RSS_DELTA_KB);
        fails++;
    }
    if (cli_port_delta > MAX_PORT_DELTA) {
        fprintf(stderr, "FAIL: client Mach port delta %lld exceeded %d\n",
            (long long)cli_port_delta, MAX_PORT_DELTA);
        fails++;
    }

    xpc_connection_cancel(conn);
    xpc_release(conn);

    printf("FAILS=%d\n", fails);
    printf("HB-P2-LIVE-63-PROBE-DONE\n");
    return fails == 0 ? 0 : 1;
}
EOF
}

run_qemu_probe() {
    _arch="$1"
    _esp="$2"
    _hfs="$3"
    _outdir="$4"
    _timeout="$5"
    _serial="$_outdir/serial.log"
    _clean="$_outdir/serial.clean.log"
    _qerr="$_outdir/qemu.stderr"

    _qemu=$(find_qemu qemu-system-aarch64)
    _bios=$(find_edk2 edk2-aarch64-code.fd)

    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" "$_serial" "$_clean" "$_qerr" "$_timeout" <<'PY'
import os, re, select, subprocess, sys, time

arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, timeout_s = sys.argv[1:10]
timeout = float(timeout_s)

cmd = [
    qemu,
    "-M", "virt,gic-version=3,highmem=on",
    "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
    "-bios", bios,
    "-drive", f"if=none,id=esp,format=raw,file={esp}",
    "-device", "virtio-blk-device,drive=esp",
    "-device", "ahci,id=ahci0",
    "-drive", f"if=none,id=root,format=raw,file={hfs}",
    "-device", "ide-hd,drive=root,bus=ahci0.0",
    "-device", "virtio-rng-device",
    "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot",
    "-serial", "stdio",
]

guest_cmds = [
    "sh /usr/local/bin/HB-P2-LIVE-63-cfprefsd-leak-gate.sh --guest",
    "echo P2_LIVE63_END_RC=$?",
]

errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw = bytearray()
logged_in = False
sent_cmds = False
login_pos = 0
start = time.monotonic()
done = False
end_re = re.compile(r"P2_LIVE63_END_RC=(\d+)")

try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if not logged_in and ("login:" in text[-500:]):
                logged_in = True
                login_pos = len(text)
                proc.stdin.write(b"root\n")
                proc.stdin.flush()
                time.sleep(0.5)
            elif logged_in and not sent_cmds and ("root@localhost" in text[login_pos:] or "~ #" in text[login_pos:] or "~#" in text[login_pos:]):
                sent_cmds = True
                time.sleep(0.8)
                for c in guest_cmds:
                    proc.stdin.write((c + "\n").encode("utf-8"))
                    proc.stdin.flush()
                    time.sleep(0.3)
            if sent_cmds and end_re.search(text):
                time.sleep(0.3)
                done = True
                break
        if proc.poll() is not None:
            break
finally:
    try:
        proc.terminate()
        proc.wait(timeout=5)
    except Exception:
        try:
            proc.kill()
        except Exception:
            pass
    errf.close()

with open(serial_path, "wb") as f:
    f.write(raw)

clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f:
    f.write(clean)

for line in clean.splitlines():
    if line.startswith(("BASELINE ", "POST_SOAK ", "FAILS=", "HB-P2-LIVE-63-", "FAIL:")):
        print(f"  [{arch}] {line}")

elapsed = time.monotonic() - start
if not done:
    print(f"HB-P2-LIVE-63-GATE-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)
if "HB-P2-LIVE-63-PASS" not in clean or "P2_LIVE63_END_RC=0" not in clean:
    print(f"HB-P2-LIVE-63-GATE-FAIL [{arch}] reason=runtime_failure elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(1)

print(f"HB-P2-LIVE-63-QEMU-PASS [{arch}] elapsed={elapsed:.1f}s log={clean_path}")
PY
}

run_arch() {
    _arch="$1"
    gate_arch_vars "$_arch"

    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir"
    _probe_src="$_outdir/p2_live63_guest_probe.c"
    _probe_bin="$_outdir/HB-P2-LIVE-63-cfprefsd-probe"
    _host_sdk=$(xcrun --show-sdk-path)

    gate_info "[$_arch] Verifying libxpc.dylib and cfprefsd binary hygiene"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/usr/lib/system/libxpc.dylib"
    gate_verify_bin "$_arch" "$EDEN_SYSROOT/usr/libexec/cfprefsd"

    gate_info "[$_arch] Compiling guest cfprefsd soak probe"
    emit_guest_probe_src "$_probe_src"
    xcrun clang -arch "$_arch" -mmacosx-version-min=15.0 -isysroot "$_host_sdk" \
        -O2 -fblocks -framework CoreFoundation \
        "$_probe_src" -o "$_probe_bin"
    gate_verify_bin "$_arch" "$_probe_bin"

    gate_info "[$_arch] Staging probe & guest runner (fresh dylibs without stale dyld cache)"
    gate_acquire_lock
    _stage="$_outdir/stage-root"
    rm -rf "$_stage"
    cp -cR "$EDEN_SYSROOT" "$_stage" 2>/dev/null || cp -R "$EDEN_SYSROOT" "$_stage"
    rm -rf "$_stage/System/Library/dyld/dyld_shared_cache_"* \
           "$_stage/var/db/dyld/dyld_shared_cache_"*
    mkdir -p "$_stage/usr/local/bin"
    cp -f "$_probe_bin" "$_stage/usr/local/bin/HB-P2-LIVE-63-cfprefsd-probe"
    cp -f "$SCRIPT_DIR/HB-P2-LIVE-63-cfprefsd-leak-gate.sh" "$_stage/usr/local/bin/HB-P2-LIVE-63-cfprefsd-leak-gate.sh"
    chmod +x \
        "$_stage/usr/local/bin/HB-P2-LIVE-63-cfprefsd-probe" \
        "$_stage/usr/local/bin/HB-P2-LIVE-63-cfprefsd-leak-gate.sh"

    gate_info "[$_arch] Building cold boot image"
    sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_arch" --format real \
        --root "$_stage" --boot-args "serial=3" \
        -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
    rm -rf "$_stage"
    gate_release_lock

    gate_info "[$_arch] Booting QEMU HVF and running live cfprefsd soak probe"
    run_qemu_probe "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" "$_outdir" 180
    gate_assert_serial_clean "$_outdir/serial.clean.log"
}

for _a in $GATE_ARCHES; do
    run_arch "$_a"
done

gate_info "ALL PASS (arches=$GATE_ARCHES)"
