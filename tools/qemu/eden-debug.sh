#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# eden-debug.sh -- Live LLDB/GDB kernel attach & .ips crash dump summary helper.
#
# Philosophy (LiberNT-grade live debugging):
#   A bug seen once (race, panic, SIGSEGV) is real. Don't tear down the harness
#   and guess via blind reruns — inspect the paused VM live via LLDB or parse
#   the symbolicated .ips crash report directly.
#
# Usage:
#   sh tools/qemu/eden-debug.sh attach [--arch arm64|amd64] [--port 1234] [--kernel PATH]
#   sh tools/qemu/eden-debug.sh ips <path-to.ips>
#   sh tools/qemu/eden-debug.sh print-gdb-flags [--port 1234] [--wait]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
REPO=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$REPO/../build" 2>/dev/null && pwd -P || printf '%s' "$REPO/../build")

usage() {
    cat <<'EOF'
Usage:
  sh tools/qemu/eden-debug.sh attach [--arch arm64|amd64] [--port 1234 | --socket PATH]
                                   [--kernel PATH] [--kexts DIR] [--batch [--all-cpus]]
  sh tools/qemu/eden-debug.sh ips <crash.ips>
  sh tools/qemu/eden-debug.sh print-gdb-flags [--port 1234] [--wait]

Subcommands:
  attach           Attach host lldb to a running QEMU gdbstub (-gdb tcp::PORT)
                   and optionally dump registers + backtrace in --batch mode.
                   --socket takes a gdbstub on a unix socket (no port to collide on),
                   --kexts symbolicates kernel extensions, --all-cpus backtraces each CPU.
  ips              Parse and print a concise crash summary (exception, faulting
                   address, crashing thread frames) from an EdenOS .ips JSON v2 file.
  print-gdb-flags  Print the exact QEMU extra flags for enabling live debugging.
EOF
}

[ $# -ge 1 ] || { usage >&2; exit 2; }
CMD="$1"
shift

case "$CMD" in
    -h|--help)
        usage
        exit 0
        ;;
    print-gdb-flags)
        PORT=1234
        WAIT=0
        while [ $# -gt 0 ]; do
            case "$1" in
                --port) PORT="$2"; shift 2 ;;
                --wait) WAIT=1; shift ;;
                *) echo "eden-debug: unknown option '$1'" >&2; exit 2 ;;
            esac
        done
        if [ "$WAIT" -eq 1 ]; then
            printf '%s\n' "-gdb tcp::${PORT} -S"
        else
            printf '%s\n' "-gdb tcp::${PORT}"
        fi
        ;;
    attach)
        ARCH="arm64"
        PORT=1234
        KERNEL=""
        BATCH=0
        SOCKET=""
        KEXTS=""
        ALL=0
        while [ $# -gt 0 ]; do
            case "$1" in
                --arch)   ARCH="$2"; shift 2 ;;
                --port)   PORT="$2"; shift 2 ;;
                --kernel) KERNEL="$2"; shift 2 ;;
                --batch)  BATCH=1; shift ;;
                --socket) SOCKET="$2"; shift 2 ;;
                --kexts)  KEXTS="$2"; shift 2 ;;
                --all-cpus) ALL=1; shift ;;
                *) echo "eden-debug: unknown option '$1'" >&2; exit 2 ;;
            esac
        done
        if [ -z "$KERNEL" ]; then
            case "$ARCH" in
                arm64) KERNEL="$BUILD/sysroot-arm64/System/Library/Kernels/kernel" ;;
                amd64) KERNEL="$BUILD/sysroot-amd64/System/Library/Kernels/kernel" ;;
                *) echo "eden-debug: --arch must be arm64 or amd64" >&2; exit 2 ;;
            esac
        fi
        command -v lldb >/dev/null 2>&1 || { echo "eden-debug: lldb not found" >&2; exit 2; }
        SYM_ARG=""
        [ -f "$KERNEL" ] && SYM_ARG="$KERNEL"
        CONNECT="gdb-remote 127.0.0.1:${PORT}"
        [ -z "$SOCKET" ] || CONNECT="process connect --plugin gdb-remote unix-connect://${SOCKET}"
        BT="bt 25"
        [ "$ALL" -eq 0 ] || BT="thread backtrace all"
        set --
        [ -z "$KEXTS" ] ||
            set -- -O "settings set platform.plugin.darwin-kernel.kext-directories \"$KEXTS\""
        [ -z "$SYM_ARG" ] || set -- "$@" --file "$SYM_ARG"
        if [ "$BATCH" -eq 1 ]; then
            lldb --batch "$@" -o "$CONNECT" -o "register read" -o "$BT" -o "detach"
        else
            exec lldb "$@" -o "$CONNECT"
        fi
        ;;
    ips)
        [ $# -ge 1 ] || { echo "eden-debug: ips requires <crash.ips>" >&2; exit 2; }
        IPS_FILE="$1"
        [ -f "$IPS_FILE" ] || { echo "eden-debug: file not found: $IPS_FILE" >&2; exit 2; }
        /usr/bin/python3 - "$IPS_FILE" <<'PY'
import json, sys

path = sys.argv[1]
raw = open(path, errors="replace").read().strip()
lines = raw.splitlines()
header = {}
body = {}
try:
    if len(lines) >= 2 and lines[0].startswith("{"):
        header = json.loads(lines[0])
        body = json.loads("\n".join(lines[1:]))
    else:
        body = json.loads(raw)
except Exception as e:
    print(f"Failed to parse .ips JSON ({e}); raw head:")
    print(raw[:1200])
    sys.exit(1)

proc = body.get("procName") or header.get("app_name") or "?"
pid = body.get("pid") or "?"
exc = body.get("exception") or {}
term = body.get("termination") or {}
fault_idx = body.get("faultingThread", 0)
print(f"Process:   {proc} (pid={pid})")
print(f"Exception: {exc.get('type','?')} / {exc.get('signal','?')} subtype={exc.get('subtype','?')}")
if term:
    print(f"Termination: {term}")
threads = body.get("threads") or []
if isinstance(threads, list) and 0 <= fault_idx < len(threads):
    t = threads[fault_idx]
    frames = t.get("frames") or []
    print(f"Faulting Thread #{fault_idx} ({len(frames)} frames):")
    for i, fr in enumerate(frames[:20]):
        sym = fr.get("symbol") or f"img#{fr.get('imageIndex','?')}+0x{fr.get('imageOffset',0):x}"
        print(f"  #{i:02d} {sym}")
PY
        ;;
    *)
        echo "eden-debug: unknown command '$CMD'" >&2
        usage >&2
        exit 2
        ;;
esac
