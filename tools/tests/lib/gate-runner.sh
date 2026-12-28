#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# gate-runner.sh -- Shared differential parity gate runner for EdenOS.
# Driven by tools/tests/lib/gate-runner-tests.list (<id> | <source> | <frameworks> | <timeout>).
# Runs all listed (or selected) tests in ONE QEMU boot per arch, captures per-test CHECK lines,
# continues on failure so one failing test never hides others, and prints a PASS/FAIL summary.
#
# Usage:
#   sh tools/tests/lib/gate-runner.sh [--arch arm64|amd64|both] [--host-only] [--list <file>] [--out <dir>] [test-id ...]

set -eu

run_guest_suite() {
    _overall_rc=0
    for _gid in "$@"; do
        _gid_upper=$(printf '%s' "$_gid" | tr '[:lower:]' '[:upper:]')
        _probe="/usr/local/bin/HB-RUNNER-${_gid}-probe"
        _out="/tmp/hb-runner-${_gid}.out"
        _err="/tmp/hb-runner-${_gid}.err"
        echo "===RUNNER_BEGIN ${_gid}==="
        if [ ! -x "$_probe" ]; then
            echo "${_gid_upper}-FAIL reason=missing_probe path=${_probe}"
            echo "===RUNNER_END ${_gid} RC=1==="
            _overall_rc=1
            continue
        fi
        _rc=0
        "$_probe" >"$_out" 2>"$_err" || _rc=$?
        cat "$_out"
        if [ -s "$_err" ]; then
            echo "--- PROBE STDERR (tail) ---"
            tail -n 80 "$_err" || true
        fi
        _crashes=0
        if [ -d /Library/Logs/DiagnosticReports ]; then
            _crashes=$(ls /Library/Logs/DiagnosticReports 2>/dev/null | grep -cF "HB-RUNNER-${_gid}-probe" || true)
        fi
        if [ "$_rc" -ne 0 ] || ! grep -q "^FAILS=0$" "$_out" || ! grep -q "^${_gid_upper}-PROBE-DONE$" "$_out"; then
            echo "${_gid_upper}-FAIL reason=probe_failed rc=${_rc} crashes=${_crashes}"
            echo "===RUNNER_END ${_gid} RC=1==="
            _overall_rc=1
        elif [ "$_crashes" -ne 0 ]; then
            echo "${_gid_upper}-FAIL reason=reportcrash_corpses crashes=${_crashes}"
            echo "===RUNNER_END ${_gid} RC=1==="
            _overall_rc=1
        else
            echo "${_gid_upper}-PASS fails=0 rc=0 crashes=0"
            echo "===RUNNER_END ${_gid} RC=0==="
        fi
    done
    exit "$_overall_rc"
}

if [ "$#" -ge 1 ] && [ "$1" = "--guest" ]; then
    shift
    run_guest_suite "$@"
fi

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SCRIPT_DIR/gate-common.sh"

RUNNER_ARCH="arm64"
RUNNER_HOST_ONLY=0
RUNNER_LIST=""
RUNNER_OUT=""
RUNNER_IDS=""

while [ "$#" -gt 0 ]; do
    case "$1" in
        --arch) [ "$#" -ge 2 ] || gate_die "--arch requires arm64|amd64|both"; RUNNER_ARCH="$2"; shift 2 ;;
        --arch=*) RUNNER_ARCH="${1#--arch=}"; shift ;;
        --host-only) RUNNER_HOST_ONLY=1; shift ;;
        --list) [ "$#" -ge 2 ] || gate_die "--list requires a file path"; RUNNER_LIST="$2"; shift 2 ;;
        --out) [ "$#" -ge 2 ] || gate_die "--out requires a directory path"; RUNNER_OUT="$2"; shift 2 ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both] [--host-only] [--list <file>] [--out <dir>] [test-id ...]"
            exit 0 ;;
        -*) gate_die "Unknown option: $1" ;;
        *) RUNNER_IDS="${RUNNER_IDS:+$RUNNER_IDS }$1"; shift ;;
    esac
done

[ -n "$RUNNER_OUT" ] && GATE_OUT="$RUNNER_OUT"
if [ "$RUNNER_HOST_ONLY" = "1" ]; then
    gate_init "GATE-RUNNER" --arch "$RUNNER_ARCH" --host-only
else
    gate_init "GATE-RUNNER" --arch "$RUNNER_ARCH"
fi

RUNNER_LIST="${RUNNER_LIST:-$GATE_ROOT/tools/tests/lib/gate-runner-tests.list}"
[ -f "$RUNNER_LIST" ] || gate_die "Test list not found: $RUNNER_LIST"
HOST_SDK=$(xcrun --show-sdk-path)

find_in_prefix() {
    _sub="$1"; _name="$2"; _test="$3"
    if [ "$_test" = "-x" ] && command -v "$_name" >/dev/null 2>&1; then
        command -v "$_name"; return 0
    fi
    _bp=""
    command -v brew >/dev/null 2>&1 && _bp=$(brew --prefix 2>/dev/null || true)
    for _dir in ${_bp:+"$_bp/$_sub"} "/usr/local/$_sub" "/usr/$_sub"; do
        if [ "$_test" "$_dir/$_name" ]; then
            echo "$_dir/$_name"; return 0
        fi
    done
    gate_die "Required asset not found: $_name"
}

trim() { printf '%s' "$1" | sed 's/^[[:space:]]*//; s/[[:space:]]*$//'; }

fw_flags_for() {
    _res=""
    for _fw in $1; do _res="$_res -framework $_fw"; done
    printf '%s' "$_res"
}

lang_flags_for() {
    case "$1" in
        *.m|*.mm)
            if grep -qE '__weak|@property[^;]*[[, ]weak[ ,)]' "$1" 2>/dev/null; then
                printf '%s' "-fobjc-exceptions -fobjc-arc"
            else
                printf '%s' "-fobjc-exceptions"
            fi
            ;;
    esac
}

SELECTED_TSV="$GATE_OUT/selected.tsv"
: > "$SELECTED_TSV"
while IFS= read -r _raw || [ -n "$_raw" ]; do
    _line=$(trim "$_raw")
    case "$_line" in ""|\#*) continue ;; esac
    _id=$(trim "$(printf '%s' "$_line" | cut -d'|' -f1)")
    _src=$(trim "$(printf '%s' "$_line" | cut -d'|' -f2)")
    _fws=$(trim "$(printf '%s' "$_line" | cut -d'|' -f3)")
    _tmo=$(trim "$(printf '%s' "$_line" | cut -d'|' -f4)")
    [ -n "$_id" ] && [ -n "$_src" ] || gate_die "Malformed line in $RUNNER_LIST: $_raw"
    _tmo="${_tmo:-240}"
    if [ -n "$RUNNER_IDS" ]; then
        _match=0
        for _w in $RUNNER_IDS; do [ "$_w" = "$_id" ] && _match=1 && break; done
        [ "$_match" -eq 1 ] || continue
    fi
    printf '%s\t%s\t%s\t%s\n' "$_id" "$_src" "$_fws" "$_tmo" >> "$SELECTED_TSV"
done < "$RUNNER_LIST"

for _w in $RUNNER_IDS; do
    awk -F'\t' -v w="$_w" '$1 == w {found=1} END {exit !found}' "$SELECTED_TSV" || \
        gate_die "Unknown test id '$_w' (not in $RUNNER_LIST)"
done
TOTAL_TESTS=$(wc -l < "$SELECTED_TSV" | tr -d ' ')
[ "$TOTAL_TESTS" -gt 0 ] || gate_die "No tests selected from $RUNNER_LIST"

# Phase 1: Host macOS differential oracle (continue-on-fail)
HOST_DIR="$GATE_OUT/host"
mkdir -p "$HOST_DIR"
while IFS='	' read -r _id _src _fws _tmo; do
    _id_upper=$(printf '%s' "$_id" | tr '[:lower:]' '[:upper:]')
    _src_abs="$GATE_ROOT/$_src"
    _hbin="$HOST_DIR/${_id}_probe"
    _hout="$HOST_DIR/${_id}.out"
    _herr="$HOST_DIR/${_id}.err"
    _hstat="$HOST_DIR/${_id}.status"
    if [ ! -f "$_src_abs" ]; then
        echo "FAIL missing_source:$_src_abs" > "$_hstat"; continue
    fi
    _fwf=$(fw_flags_for "$_fws")
    _lf=$(lang_flags_for "$_src_abs")
    gate_info "[host] Building $_id"
    _brc=0
    # shellcheck disable=SC2086
    xcrun clang -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations \
        -Wno-unguarded-availability-new $_lf -isysroot "$HOST_SDK" \
        $_fwf "$_src_abs" -o "$_hbin" >"$HOST_DIR/${_id}.build.log" 2>&1 || _brc=$?
    if [ "$_brc" -ne 0 ]; then
        cat "$HOST_DIR/${_id}.build.log" >&2
        echo "FAIL host_build_rc=$_brc" > "$_hstat"; continue
    fi
    gate_info "[host] Running $_id"
    _hrc=0
    "$_hbin" >"$_hout" 2>"$_herr" || _hrc=$?
    cat "$_hout"
    if [ -s "$_herr" ]; then echo "--- HOST STDERR ($_id) ---"; cat "$_herr"; fi
    if [ "$_hrc" -ne 0 ] || ! grep -q "^FAILS=0$" "$_hout" || ! grep -q "^${_id_upper}-PROBE-DONE$" "$_hout"; then
        echo "FAIL host_run_rc=$_hrc" > "$_hstat"
    else
        echo "PASS" > "$_hstat"
    fi
done < "$SELECTED_TSV"

if [ "$GATE_HOST_ONLY" = "1" ]; then
    gate_info "SUMMARY (host-only)"
    _passed=0; _failed=0
    while IFS='	' read -r _id _src _fws _tmo; do
        _st=$(cat "$HOST_DIR/${_id}.status")
        if [ "$_st" = "PASS" ]; then
            _passed=$((_passed + 1)); printf '  PASS  %s\n' "$_id"
        else
            _failed=$((_failed + 1)); printf '  FAIL  %s (%s)\n' "$_id" "$_st"
        fi
    done < "$SELECTED_TSV"
    gate_info "TOTAL=$TOTAL_TESTS PASSED=$_passed FAILED=$_failed"
    [ "$_failed" -eq 0 ] || exit 1
    exit 0
fi

# Phase 2: Single-boot QEMU driver
run_qemu_suite() {
    _arch="$1"; _esp="$2"; _hfs="$3"; _outdir="$4"; _timeout="$5"; shift 5
    if [ "$_arch" = "arm64" ]; then
        _qemu=$(find_in_prefix bin qemu-system-aarch64 -x)
        _bios=$(find_in_prefix share/qemu edk2-aarch64-code.fd -f)
    else
        _qemu=$(find_in_prefix bin qemu-system-x86_64 -x)
        _bios=$(find_in_prefix share/qemu edk2-x86_64-code.fd -f)
    fi
    /usr/bin/python3 - "$_arch" "$_qemu" "$_bios" "$_esp" "$_hfs" \
        "$_outdir/serial.log" "$_outdir/serial.clean.log" "$_outdir/qemu.stderr" "$_outdir" "$_timeout" "$@" <<'PY'
import os, re, select, subprocess, sys, time
arch, qemu, bios, esp, hfs, serial_path, clean_path, qerr_path, outdir, timeout_s = sys.argv[1:11]
test_ids, timeout = sys.argv[11:], float(timeout_s)
if arch == "arm64":
    cmd = [qemu, "-M", "virt,gic-version=3,highmem=on", "-accel", "hvf", "-cpu", "host", "-m", "2G", "-smp", "2",
           "-bios", bios, "-drive", f"if=none,id=esp,format=raw,file={esp}", "-device", "virtio-blk-device,drive=esp",
           "-device", "ahci,id=ahci0", "-drive", f"if=none,id=root,format=raw,file={hfs}",
           "-device", "ide-hd,drive=root,bus=ahci0.0", "-device", "virtio-rng-device",
           "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-serial", "stdio"]
else:
    cmd = [qemu, "-M", "q35", "-cpu", "Penryn", "-m", "2G", "-accel", "tcg", "-device", "virtio-rng-pci",
           "-drive", f"file={esp},format=raw,file.locking=off", "-drive", f"file={hfs},format=raw,file.locking=off",
           "-drive", f"if=pflash,format=raw,readonly=on,file={bios}",
           "-snapshot", "-display", "none", "-monitor", "none", "-no-reboot", "-no-shutdown", "-serial", "stdio"]
guest_cmds = [f"sh /usr/local/bin/gate-runner.sh --guest {' '.join(test_ids)}", "echo GATE_RUNNER_END_RC=$?"]
errf = open(qerr_path, "wb")
proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf)
raw, logged_in, sent_cmds, login_pos, start, done = bytearray(), False, False, 0, time.monotonic(), False
end_re = re.compile(r"GATE_RUNNER_END_RC=(\d+)")
try:
    while time.monotonic() - start < timeout:
        r, _, _ = select.select([proc.stdout], [], [], 0.25)
        if r:
            chunk = os.read(proc.stdout.fileno(), 8192)
            if not chunk:
                break
            raw.extend(chunk)
            text = raw.decode("utf-8", "ignore")
            if not logged_in and "login:" in text[-500:]:
                logged_in, login_pos = True, len(text)
                proc.stdin.write(b"root\n"); proc.stdin.flush(); time.sleep(0.5)
            elif logged_in and not sent_cmds and any(p in text[login_pos:] for p in ("root@localhost", "~ #", "~#")):
                sent_cmds = True; time.sleep(0.8)
                for c in guest_cmds:
                    proc.stdin.write((c + "\n").encode("utf-8")); proc.stdin.flush(); time.sleep(0.3)
            if sent_cmds and end_re.search(text):
                time.sleep(0.3); done = True; break
        if proc.poll() is not None:
            break
finally:
    try: proc.terminate(); proc.wait(timeout=5)
    except Exception:
        try: proc.kill()
        except Exception: pass
    errf.close()
with open(serial_path, "wb") as f: f.write(raw)
clean = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw.decode("utf-8", "ignore")).replace("\r", "")
with open(clean_path, "w") as f: f.write(clean)
elapsed, lines = time.monotonic() - start, clean.splitlines()
for tid in test_ids:
    tid_upper = tid.upper()
    begin_m, end_p = f"===RUNNER_BEGIN {tid}===", f"===RUNNER_END {tid} RC="
    in_blk, blk_rc, probe_lines = False, None, []
    for line in lines:
        s = line.strip()
        if s == begin_m:
            in_blk, probe_lines = True, []; continue
        if in_blk and s.startswith(end_p):
            m = re.match(r"===RUNNER_END\s+\S+\s+RC=(\d+)===", s)
            blk_rc = int(m.group(1)) if m else 1
            in_blk = False; continue
        if in_blk and line.startswith(("CHECK ", "CHECKS=", "FAILS=", f"{tid_upper}-")):
            probe_lines.append(line)
    with open(os.path.join(outdir, f"{tid}.eden.out"), "w") as f:
        f.write("\n".join(probe_lines) + ("\n" if probe_lines else ""))
    for pl in probe_lines: print(f"  [{arch}][{tid}] {pl}")
    if not done and blk_rc is None: st = f"FAIL guest_timeout elapsed={elapsed:.1f}s"
    elif blk_rc == 0 and f"{tid_upper}-PASS" in "\n".join(probe_lines): st = "PASS"
    else: st = f"FAIL guest_rc={blk_rc}"
    with open(os.path.join(outdir, f"{tid}.guest_status"), "w") as f: f.write(st + "\n")
if not done:
    print(f"GATE-RUNNER-QEMU-FAIL [{arch}] reason=timeout elapsed={elapsed:.1f}s log={clean_path}", file=sys.stderr)
    sys.exit(2)
print(f"GATE-RUNNER-QEMU-DONE [{arch}] tests={len(test_ids)} elapsed={elapsed:.1f}s log={clean_path}")
PY
}

# Phase 3: Per-arch build, single image, single boot, per-test comparison
OVERALL_FAILED=0
run_arch_suite() {
    _arch="$1"
    gate_arch_vars "$_arch"
    _outdir="$GATE_OUT/$_arch"
    mkdir -p "$_outdir/probes"

    _verified_fws=""
    while IFS='	' read -r _id _src _fws _tmo; do
        for _fw in $_fws; do
            case " $_verified_fws " in *" $_fw "*) continue ;; esac
            _verified_fws="$_verified_fws $_fw"
            for _cand in \
                "$EDEN_SYSROOT/System/Library/Frameworks/${_fw}.framework/Versions/C/${_fw}" \
                "$EDEN_SYSROOT/System/Library/Frameworks/${_fw}.framework/Versions/A/${_fw}" \
                "$EDEN_SYSROOT/System/Library/Frameworks/${_fw}.framework/${_fw}"; do
                if [ -f "$_cand" ]; then
                    gate_info "[$_arch] Verifying ${_fw}.framework binary hygiene"
                    gate_verify_bin "$_arch" "$_cand"
                    break
                fi
            done
        done
    done < "$SELECTED_TSV"

    _slice_arch="arm64"; _cc_extra=""
    if [ "$_arch" = "amd64" ]; then
        _slice_arch="x86_64"; _cc_extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    _staged_ids=""; _total_timeout=0; _staged_count=0
    while IFS='	' read -r _id _src _fws _tmo; do
        _src_abs="$GATE_ROOT/$_src"
        _probe_bin="$_outdir/probes/HB-RUNNER-${_id}-probe"
        _gbuild_stat="$_outdir/${_id}.gbuild_status"
        if [ ! -f "$_src_abs" ]; then echo "FAIL missing_source" > "$_gbuild_stat"; continue; fi
        _fwf=$(fw_flags_for "$_fws"); _lf=$(lang_flags_for "$_src_abs")
        gate_info "[$_arch] Cross-compiling $_id"
        _crc=0
        # shellcheck disable=SC2086
        xcrun clang -arch "$_slice_arch" -mmacosx-version-min=15.0 -isysroot "$HOST_SDK" \
            -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations -Wno-unguarded-availability-new \
            $_lf $_cc_extra $_fwf "$_src_abs" -o "$_probe_bin" >"$_outdir/${_id}.cross.log" 2>&1 || _crc=$?
        if [ "$_crc" -ne 0 ]; then
            cat "$_outdir/${_id}.cross.log" >&2; echo "FAIL guest_build_rc=$_crc" > "$_gbuild_stat"; continue
        fi
        _vrc=0
        sh "$GATE_ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_probe_bin" >"$_outdir/${_id}.verify.log" 2>&1 || _vrc=$?
        if [ "$_vrc" -ne 0 ]; then
            cat "$_outdir/${_id}.verify.log" >&2; echo "FAIL verify_bin_rc=$_vrc" > "$_gbuild_stat"; continue
        fi
        echo "PASS" > "$_gbuild_stat"
        _staged_ids="${_staged_ids:+$_staged_ids }$_id"
        _staged_count=$((_staged_count + 1))
        [ "$_tmo" -gt "$_total_timeout" ] && _total_timeout="$_tmo"
    done < "$SELECTED_TSV"

    [ "$_staged_count" -gt 1 ] && _total_timeout=$((_total_timeout + 60 * (_staged_count - 1)))
    [ "$_arch" = "amd64" ] && [ "$_total_timeout" -lt 360 ] && _total_timeout=360

    _qemu_rc=0; _serial_clean_rc=0
    if [ -n "$_staged_ids" ]; then
        gate_info "[$_arch] Staging $_staged_count probe(s) into $EDEN_SYSROOT"
        gate_acquire_lock
        mkdir -p "$EDEN_SYSROOT/usr/local/bin"
        for _id in $_staged_ids; do
            cp -f "$_outdir/probes/HB-RUNNER-${_id}-probe" "$EDEN_SYSROOT/usr/local/bin/HB-RUNNER-${_id}-probe"
            chmod +x "$EDEN_SYSROOT/usr/local/bin/HB-RUNNER-${_id}-probe"
        done
        cp -f "$SCRIPT_DIR/gate-runner.sh" "$EDEN_SYSROOT/usr/local/bin/gate-runner.sh"
        chmod +x "$EDEN_SYSROOT/usr/local/bin/gate-runner.sh"
        _mkarch="$_arch"; [ "$_arch" = "amd64" ] && _mkarch="x86_64"
        gate_info "[$_arch] Building single cold boot image for $_staged_count test(s)"
        if [ "$_arch" = "arm64" ]; then
            _free_mb=64
            case " $_staged_ids " in
                *" NET-https-bodystream "*) _free_mb=320 ;;
            esac
            sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
                --root "$EDEN_SYSROOT" --boot-args "serial=3" --hfs-free-mb "$_free_mb" \
                -o "$_outdir/gate.img" --verify > "$_outdir/mkimage.log" 2>&1
        else
            sh "$GATE_ROOT/tools/mkimage.sh" --arch "$_mkarch" --format real \
                --root "$EDEN_SYSROOT" -o "$_outdir/gate.img" > "$_outdir/mkimage.log" 2>&1
        fi
        gate_release_lock

        gate_info "[$_arch] Booting ONE QEMU VM for: $_staged_ids"
        # shellcheck disable=SC2086
        run_qemu_suite "$_arch" "$_outdir/gate.esp.img" "$_outdir/gate.hfs.img" \
            "$_outdir" "$_total_timeout" $_staged_ids || _qemu_rc=$?

        if [ -f "$_outdir/serial.clean.log" ]; then
            if grep -E -q 'panic\(|Kernel Panic|Debugger called|SIGSEGV|EXC_BAD_ACCESS|EXC_BAD_INSTRUCTION|EXC_CRASH|EDEN_ASSERT_FAIL|(^|[^[:alnum:]_])corpse([^[:alnum:]_]|$)' "$_outdir/serial.clean.log"; then
                echo "=== FATAL MARKERS IN $_outdir/serial.clean.log ===" >&2
                grep -E -n 'panic\(|Kernel Panic|Debugger called|SIGSEGV|EXC_BAD_ACCESS|EXC_BAD_INSTRUCTION|EXC_CRASH|EDEN_ASSERT_FAIL|(^|[^[:alnum:]_])corpse([^[:alnum:]_]|$)' "$_outdir/serial.clean.log" | head -n 20 >&2
                _serial_clean_rc=1
            fi
        else
            _serial_clean_rc=1
        fi
    fi

    gate_info "SUMMARY (arch=$_arch)"
    _arch_passed=0; _arch_failed=0
    while IFS='	' read -r _id _src _fws _tmo; do
        _hst=$(cat "$HOST_DIR/${_id}.status" 2>/dev/null || echo "FAIL missing_host_status")
        _gbst=$(cat "$_outdir/${_id}.gbuild_status" 2>/dev/null || echo "FAIL missing_gbuild_status")
        _gst=$(cat "$_outdir/${_id}.guest_status" 2>/dev/null || echo "FAIL missing_guest_status")
        _reason=""
        [ "$_hst" != "PASS" ] && _reason="${_reason:+$_reason; }host:$_hst"
        if [ "$_gbst" != "PASS" ]; then
            _reason="${_reason:+$_reason; }gbuild:$_gbst"
        elif [ "$_gst" != "PASS" ]; then
            _reason="${_reason:+$_reason; }guest:$_gst"
        elif [ "$_hst" = "PASS" ]; then
            _drc=0
            sh "$GATE_ROOT/tools/tests/diff-oracle.sh" compare \
                "$HOST_DIR/${_id}.out" "$_outdir/${_id}.eden.out" "${_id}-${_arch}" || _drc=$?
            [ "$_drc" -ne 0 ] && _reason="${_reason:+$_reason; }diff_oracle_rc=$_drc"
        fi
        if [ -z "$_reason" ] && [ "$_serial_clean_rc" -eq 0 ] && [ "$_qemu_rc" -eq 0 ]; then
            _arch_passed=$((_arch_passed + 1)); printf '  PASS  %s\n' "$_id"
        else
            [ "$_serial_clean_rc" -ne 0 ] && _reason="${_reason:+$_reason; }serial_crash_marker"
            [ "$_qemu_rc" -ne 0 ] && [ "$_gst" = "PASS" ] && _reason="${_reason:+$_reason; }qemu_rc=$_qemu_rc"
            _arch_failed=$((_arch_failed + 1)); OVERALL_FAILED=$((OVERALL_FAILED + 1))
            printf '  FAIL  %s (%s)\n' "$_id" "$_reason"
        fi
    done < "$SELECTED_TSV"
    gate_info "ARCH=$_arch TOTAL=$TOTAL_TESTS PASSED=$_arch_passed FAILED=$_arch_failed"
}

for _a in $GATE_ARCHES; do run_arch_suite "$_a"; done
[ "$OVERALL_FAILED" -eq 0 ] || gate_die "One or more tests failed (failed=$OVERALL_FAILED, arches=$GATE_ARCHES)"
gate_info "ALL PASS (arches=$GATE_ARCHES)"
