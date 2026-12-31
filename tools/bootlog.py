#!/usr/bin/env python3
"""Classify a guest serial.log into one uniform, layered report.

The guest speaks in many voices (EDK2, our loader, XNU, IOKit, launchd, dyld,
getty, the shell).  This tool turns the raw serial stream into the same line
format the host scripts use (tools/lib/log.sh):

    L0123 ERROR kernel    panic(cpu 0 caller 0x...): ...

then prints a milestone table (which layer did the boot reach?) and one verdict
line.  It reads only the log, so it works on any past run:

    python3 -I tools/bootlog.py out/mu-7/serial.log
    python3 -I tools/bootlog.py out/mu-7            # directory: uses serial.log
    python3 -I tools/bootlog.py --all  out/mu-7     # every line, classified
    python3 -I tools/bootlog.py --goal login out/mu-7
    python3 -I tools/bootlog.py --json out/mu-7     # JSON lines + verdict object
    python3 -I tools/bootlog.py --self-test         # synthetic + saved-run checks

Lines in the wire format of Docs/Logging.md,  "[layer] LEVEL: message",  are
parsed first and their layer and level override every heuristic below; only
untagged lines (raw XNU/IOKit/EDK2 text) are guessed at.

Exit status: 0 = BOOT OK or DEGRADED, 1 = BOOT FAILED, 2 = usage error.
"""
import argparse
import json
import os
import re
import sys

ANSI = re.compile(r"\x1b\[[0-9;=?]*[A-Za-z]")

# The uniform wire format (Docs/Logging.md).  A tagged line always wins.
TAG = re.compile(
    r"^\[(host|firmware|loader|kernel|launchd|daemon|getty|shell|app)\] "
    r"(DEBUG|INFO|NOTE|WARN|ERROR|FATAL): ?(.*)$")

# (layer, regex) -- first match wins, so list the specific layers first.
LAYERS = [
    ("firmware", re.compile(r"^(BdsDxe|UEFI|EFI stub|Boot\d{4}|\[Bds\])|^Shell>|^BootOrder")),
    ("loader", re.compile(r"^(loader:|(?:EdenOS|ravynOS) UEFI loader|BOOTAA64|(?:EDENOS|RAVYNOS)-LOADER-OK64|(?:EDENOS|RAVYNOS)-KERNEL-LOAD64)")),
    ("launchd", re.compile(r"com\.apple\.launchd|launchd(\[\d+\])?[: ]|^Job |^\s*Executing fsck")),
    ("dyld", re.compile(r"dyld[: \[]|Library not loaded|Symbol not found")),
    ("getty", re.compile(r"^(login:|Password:|Darwin/\S+ |getty[: \[]|login[: \[])")),
    ("shell", re.compile(r"^(# |[\w.-]+@[\w.-]+ \S+ [#%] ?)")),
    ("daemon", re.compile(r"syslogd|notifyd|WindowServer|libinput|configd|xpc|XPC")),
    ("kernel", re.compile(
        r"^(kernel_bootstrap|bsd_init|bsd_do_post|load_init_program|Physical memory|"
        r"IOKit|IO[A-Z]\w+|hfs:|devfs|vm_|zone |PCI |Found type|Probing type|iterate |"
        r"\[ACPI|ACPI|Boot cpu|kernel tracing|Got boot device|BSD root|ifnet_|panic|"
        r"Panic|Debugger|EDENOS|RAVYNOS|WARNING: |Kext|kext|Darwin Kernel|mach_|Copyright|"
        r"Timeouts adjusted|\s+(Lock|TLB)Time|Marking const|Failed to open swap|"
        r"Error unserializing|OSUnserialize|AppleACPI|display\[)")),
    ("daemon", re.compile(r"propertyListFromData|\d{4}-\d\d-\d\d \d\d:\d\d:\d\d")),
]

# Severity rules, checked in order.  FATAL ends the boot's credibility.
SEVERITY = [
    ("FATAL", re.compile(
        r"^panic\b|\bpanic\(|Debugger called|Triple fault|Job \S+ crashed|"
        r"Fatal trap|double fault|Kernel trap|dyld: .*(not loaded|Symbol not found)|"
        r"Library not loaded|init died|launchd.*(exited|died)", re.I)),
    ("ERROR", re.compile(
        r"assertion failed|\berror\b|\bfailed\b|\bfailure\b|Bad file descriptor|"
        r"cannot |can't |unable to |Parse error|ENOTTY|Permission denied|"
        r"No such file|not found", re.I)),
    ("WARN", re.compile(r"\bwarning\b|deprecated|mounted read-only|timed out|NearLowDisk", re.I)),
]

# Ordered milestones: (key, human label, regex).  Reaching one means its layer
# produced the evidence we trust; missing the *next* one names where it stalled.
MILESTONES = [
    ("firmware", "firmware started", re.compile(r"BdsDxe|UEFI QEMU|Boot0001")),
    ("loader", "loader ran", re.compile(r"(?:EdenOS|ravynOS) UEFI loader|^loader: found|^found \S+ \(\d+ bytes at |BOOTAA64|(?:EDENOS|RAVYNOS)-LOADER-OK64")),
    ("kernel", "kernel up", re.compile(r"kernel_bootstrap|Physical memory|Darwin Kernel")),
    ("bsd", "BSD init", re.compile(r"bsd_init|bsd_do_post")),
    ("launchd", "launchd running", re.compile(r"launchd\[1\] has started up|load_init_program: attempting to load /sbin/launchd")),
    ("login", "login prompt", re.compile(r"(^|\n)login:( |$)")),
    ("shell", "shell prompt", re.compile(r"(^|\n)(#( |$)|[\w.-]+@[\w.-]+ \S+ [#%]( |$))")),
]

NEXT_AFTER = {
    "firmware": "loader (EFI loader never printed; check the ESP loader: EFI/BOOT/BOOTAA64.EFI on arm64, EFI/BOOT/BOOTX64.EFI on x86_64)",
    "loader": "kernel (kernel never started; check handoff / kernel image)",
    "kernel": "bsd (kernel stalled before bsd_init; check kext load, IOKit matching)",
    "bsd": "launchd (root mounted? check BSD root / fsck / load_init_program)",
    "launchd": "login (launchd up but getty/shell never prompted; check com.apple.getty)",
    "login": "shell (login never gave a shell; check /etc/master.passwd, login(1))",
}

# A4: phase epochs emitted by xnu-boot.sh into host.log.  Same order as the
# --phase-table the boot script prints, so the two renderings agree.
PHASES = (
    "SETUP-BEGIN", "BOOTLOADER-DONE", "AUDIT-DONE", "STAGE-DONE",
    "IMAGE-BUILD-DONE", "IMAGE-DONE", "QEMU-START", "FW-FIRST-OUTPUT",
    "KERNEL-ROOT", "LAUNCHD-UP", "LOGIN-PROMPT", "SERIAL-EXPECT-MATCHED",
    "QEMU-END",
)


def print_phase_table(run_dir):
    """Render the xnu-boot.sh phase table from a saved run's host.log."""
    host = os.path.join(run_dir, "host.log")
    if not os.path.isfile(host):
        print("bootlog --phases: no host.log in %s" % run_dir, file=sys.stderr)
        return 2
    with open(host, "r", encoding="utf-8", errors="replace") as fh:
        text = fh.read()
    rows = []
    for name in PHASES:
        m = re.search(r"\b" + re.escape(name) + r" epoch=(\d+)", text)
        rows.append((name, int(m.group(1)) if m else None))
    if not any(ep is not None for _, ep in rows):
        print("bootlog --phases: no phase epochs in %s" % host, file=sys.stderr)
        return 2
    qemu = next((ep for n, ep in rows if n == "QEMU-START" and ep), None)
    print("%-24s %-12s %7s %7s" % ("phase", "epoch", "d-prev", "d-qemu"))
    prev = None
    for name, ep in rows:
        if ep is None:
            print("%-24s %-12s %7s %7s" % (name, "-", "-", "-"))
            continue
        dp = "-" if prev is None else ep - prev
        dq = "-" if qemu is None else ep - qemu
        print("%-24s %-12s %7s %7s" % (name, ep, dp, dq))
        prev = ep
    return 0

COLORS = {
    "FATAL": "\033[1;31m", "ERROR": "\033[31m", "WARN": "\033[33m",
    "NOTE": "\033[32m", "INFO": "\033[36m", "DEBUG": "\033[2m",
}
RESET = "\033[0m"


def parse_tag(text):
    """Return (layer, level, message) for a tagged line, else None."""
    m = TAG.match(text)
    return m.groups() if m else None


def classify(text, prev_layer="other"):
    tag = parse_tag(text)
    if tag:
        return tag[0], tag[1]
    layer = "other"
    for name, rx in LAYERS:
        if rx.search(text):
            layer = name
            break
    else:
        # Indented continuation lines belong to the line above them.
        if text[:1] in (" ", "\t") and prev_layer != "shell":
            layer = prev_layer
    sev = "INFO"
    for name, rx in SEVERITY:
        if rx.search(text):
            sev = name
            break
    return layer, sev


def paint(s, sev, color):
    return f"{COLORS.get(sev, '')}{s}{RESET}" if color else s


def analyze(raw, goal="any", expectations_met=False):
    """Classify raw serial text; return rows, counts, milestones and verdict.

    expectations_met means the caller stopped the run on purpose, so a missing
    login/shell milestone is a deliberate stop rather than a stall.
    """
    clean = ANSI.sub("", raw).replace("\r", "")
    lines = clean.split("\n")

    reached = {}
    rows = []          # (lineno, sev, layer, text, count)
    for i, line in enumerate(lines, 1):
        text = "".join(ch for ch in line if ch == "\t" or " " <= ch <= "~").rstrip()
        if not text.strip():
            continue
        tag = parse_tag(text)
        layer, sev = classify(text, rows[-1][2] if rows else "other")
        body = tag[2] if tag else text
        for key, _, rx in MILESTONES:
            if key not in reached and rx.search(body if key not in ("login", "shell") else "\n" + body):
                reached[key] = i
        # Tagged milestones: our own getty/shell report their prompts.
        if tag and tag[0] == "getty" and "login" not in reached and re.search(r"login prompt", tag[2], re.I):
            reached["login"] = i
        if tag and tag[0] == "shell" and "shell" not in reached and re.search(r"prompt|started|ready", tag[2], re.I):
            reached["shell"] = i
        if rows and rows[-1][1:4] == (sev, layer, text):
            rows[-1] = rows[-1][:4] + (rows[-1][4] + 1,)
        else:
            rows.append((i, sev, layer, text, 1))

    counts = {"FATAL": 0, "ERROR": 0, "WARN": 0}
    for _, sev, _, _, n in rows:
        if sev in counts:
            counts[sev] += n

    goal_keys = {"any": ("login", "shell"), "login": ("login",), "shell": ("shell",)}[goal]
    goal_reached = any(k in reached for k in goal_keys)

    if counts["FATAL"]:
        first = next(r for r in rows if r[1] == "FATAL")
        verdict, status = f"BOOT FAILED at {first[2]}: {first[3][:90]} (L{first[0]:04d})", 1
    elif not goal_reached:
        last = max(reached, key=lambda k: reached[k]) if reached else None
        if expectations_met:
            verdict, status = (
                f"BOOT STOPPED: expectations met; last milestone reached: "
                f"{last or 'nothing'} (run stopped before login/shell; not a stall)",
                1,
            )
        else:
            nxt = NEXT_AFTER.get(last, "firmware (no output at all; is QEMU/UEFI firmware OK?)")
            verdict, status = f"BOOT FAILED: stalled after {last or 'nothing'}; never reached {nxt}", 1
    elif counts["ERROR"]:
        verdict, status = (f"BOOT DEGRADED: reached {max(reached, key=lambda k: reached[k])} "
                           f"with {counts['ERROR']} error line(s), {counts['WARN']} warning(s)"), 0
    else:
        verdict, status = (f"BOOT OK: reached {max(reached, key=lambda k: reached[k])} "
                           f"({counts['WARN']} warning(s))"), 0
    return {"rows": rows, "counts": counts, "reached": reached, "verdict": verdict,
            "status": status, "nlines": len(lines)}


def self_test():
    """Check verdicts on synthetic logs and, when present, saved runs in out/."""
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    ok_log = ("[loader] INFO: found kernel (1 bytes at 0x1)\n"
              "Physical memory: 2048 MB\nbsd_init: done\n"
              "launchd[1] has started up.\n[getty] NOTE: login prompt on /dev/console\n"
              "login: \n")
    bad_log = ok_log.replace("login: \n", "") + "[kernel] FATAL: boom\n"
    stall_log = "EdenOS UEFI loader\nkernel_bootstrap\n"
    arm64_ok_log = ("[loader] INFO: BOOTAA64 entry; PL011 at 0x0000000009000000\n"
                    "[loader] INFO: EDENOS-LOADER-OK64\n"
                    "version = Darwin Kernel Version 19.6.0: Thu Dec 10 16:57:34 IST 2026; "
                    "solus:xnu/RELEASE_ARM64\n"
                    "Physical memory: 2048 MB\nbsd_init: done\n"
                    "launchd[1] has started up.\n[getty] NOTE: login prompt on /dev/console\n"
                    "login: \n")
    arm64_stall_log = ("[loader] INFO: BOOTAA64 entry; PL011 at 0x0000000009000000\n"
                       "[loader] INFO: EDENOS-LOADER-OK64\n")
    # (name, text, expected prefix, expected status)
    cases = [
        ("synthetic ok", ok_log, "BOOT OK", 0),
        ("synthetic tagged FATAL", bad_log, "BOOT FAILED at kernel", 1),
        ("synthetic stall", stall_log, "BOOT FAILED: stalled after kernel", 1),
        ("synthetic empty", "", "BOOT FAILED", 1),
        ("synthetic arm64 ok", arm64_ok_log, "BOOT OK", 0),
        ("synthetic arm64 stall after loader", arm64_stall_log,
         "BOOT FAILED: stalled after loader", 1),
    ]
    for name, rel, prefix, st in (
            ("saved good run out/mu-7", "out/mu-7/serial.log", "BOOT ", 0),
            ("saved failed run out/d15-hang", "out/d15-hang/serial.log", "BOOT FAILED", 1)):
        path = os.path.join(root, rel)
        if os.path.exists(path):
            with open(path, "rb") as f:
                cases.append((name, f.read().decode("utf-8", "replace"), prefix, st))
        else:
            print(f"SKIP {name}: {rel} not present")
    bad = 0
    for name, text, prefix, st in cases:
        res = analyze(text)
        good = res["verdict"].startswith(prefix) and res["status"] == st
        if prefix == "BOOT " and st == 0:    # saved good run: OK or DEGRADED
            good = res["verdict"].startswith(("BOOT OK", "BOOT DEGRADED")) and res["status"] == 0
        print(f"{'PASS' if good else 'FAIL'} {name}: {res['verdict'][:80]}")
        bad += not good
    print("self-test: " + ("all passed" if not bad else f"{bad} FAILED"))
    return 1 if bad else 0


def main():
    if "--self-test" in sys.argv[1:]:
        return self_test()
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("path", help="serial.log, or a run directory containing it")
    ap.add_argument("--all", action="store_true", help="print every classified line")
    ap.add_argument("--goal", choices=("any", "login", "shell"), default="any",
                    help="milestone that counts as success (default: login or shell)")
    ap.add_argument("--max", type=int, default=40, help="max WARN+ lines shown (default 40)")
    ap.add_argument("--no-color", action="store_true")
    ap.add_argument("--json", action="store_true",
                    help="emit JSON lines (one per classified line) and a final verdict object")
    ap.add_argument("--quiet", action="store_true", help="print only the verdict line")
    ap.add_argument("--expectations-met", action="store_true",
                    help="caller stopped the run after its own expectations matched, so "
                         "a missing login/shell is a stop, not a stall")
    ap.add_argument("--phases", action="store_true",
                    help="print the xnu-boot.sh phase table from a saved run's host.log")
    args = ap.parse_args()

    if args.phases:
        run_dir = (args.path if os.path.isdir(args.path)
                   else os.path.dirname(os.path.abspath(args.path)))
        return print_phase_table(run_dir)

    path = args.path
    if os.path.isdir(path):
        path = os.path.join(path, "serial.log")
    try:
        with open(path, "rb") as f:
            raw = f.read().decode("utf-8", "replace")
    except OSError as e:
        print(f"bootlog: cannot read {path}: {e}", file=sys.stderr)
        return 2

    color = sys.stdout.isatty() and not args.no_color and not os.environ.get("NO_COLOR")
    res = analyze(raw, args.goal, args.expectations_met)
    rows, counts, reached = res["rows"], res["counts"], res["reached"]

    if args.json:
        for lineno, sev, layer, text, n in rows:
            print(json.dumps({"type": "line", "line": lineno, "level": sev,
                              "layer": layer, "tagged": parse_tag(text) is not None,
                              "count": n, "text": text}))
        print(json.dumps({"type": "verdict", "verdict": res["verdict"],
                          "status": res["status"], "path": path,
                          "lines": res["nlines"], "counts": counts,
                          "reached": reached, "goal": args.goal}))
        return res["status"]

    if not args.quiet:
        print(f"== boot log: {path} ({res['nlines']} lines)")
        shown = 0
        for lineno, sev, layer, text, n in rows:
            if not args.all and sev not in counts:
                continue
            if not args.all and shown >= args.max:
                continue
            shown += 1
            tail = f"  (x{n})" if n > 1 else ""
            msg = text if len(text) <= 150 else text[:147] + "..."
            print(paint(f"L{lineno:04d} {sev:<5} {layer:<9} {msg}{tail}", sev, color))
        warned = sum(1 for r in rows if r[1] in counts)
        if not args.all and warned > args.max:
            print(f"... {warned - args.max} more WARN+ lines (use --all or --max N)")
        print("== milestones")
        for key, label, _ in MILESTONES:
            at = reached.get(key)
            mark = f"reached at L{at:04d}" if at else "NOT reached"
            print(f"   {'ok ' if at else '-- '}{label:<18} {mark}")

    status = res["status"]
    sev = "FATAL" if status else ("ERROR" if counts["ERROR"] else "NOTE")
    print(paint(res["verdict"], sev, color))
    return status


if __name__ == "__main__":
    sys.exit(main())
