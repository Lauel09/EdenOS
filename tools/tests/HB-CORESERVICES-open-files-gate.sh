#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-CORESERVICES-open-files-gate.sh -- EdenOS regression gate for LaunchServices
# open-documents delivery: cold app, running app, back-to-back opens during
# startup, web URL with explicit app, app without a handler, handler thread,
# returned delivery error, recents on success/failure and >1024 files.
set -eu

. "$(dirname -- "$0")/lib/gate-common.sh"
gate_init "CORESERVICES-open-files" "$@"

APP_SRC="$GATE_ROOT/tools/tests/unittests/coreservices/open_files_test_app.m"
PROBE_SRC="$GATE_ROOT/tools/tests/unittests/coreservices/open_files_launch_probe.m"
[ -f "$APP_SRC" ] && [ -f "$PROBE_SRC" ] || gate_die "Missing open-files test sources"

if [ "$GATE_HOST_ONLY" -eq 1 ]; then
    echo "PASS [host-only] EdenOS-internal Apple event delivery assertions skipped on macOS"
    exit 0
fi
[ "$GATE_ARCHES" = "arm64" ] || gate_die "Guest VM boots are restricted to --arch arm64 only"

OUTDIR="$GATE_OUT/arm64"
mkdir -p "$OUTDIR"
HOST_SDK=$(xcrun --sdk macosx --show-sdk-path)
gate_info "[arm64] Building open-files app and probe with the macOS SDK"
xcrun clang -arch arm64 -mmacosx-version-min=11.0 -isysroot "$HOST_SDK" \
    -O2 -fobjc-exceptions -framework Cocoa -framework CoreServices \
    "$APP_SRC" -o "$OUTDIR/OpenFilesTest"
xcrun clang -arch arm64 -mmacosx-version-min=11.0 -isysroot "$HOST_SDK" \
    -O2 -fobjc-exceptions -framework CoreFoundation -framework CoreServices \
    "$PROBE_SRC" -o "$OUTDIR/open-files-probe"
chmod 755 "$OUTDIR/OpenFilesTest" "$OUTDIR/open-files-probe"
gate_verify_bin "arm64" "$OUTDIR/open-files-probe" >/dev/null

cat > "$OUTDIR/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>OpenFilesTest</string>
<key>CFBundleIdentifier</key><string>org.edenos.openfilestest.app</string>
<key>CFBundleName</key><string>OpenFilesTest</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleDocumentTypes</key><array><dict>
<key>CFBundleTypeName</key><string>Plain Text</string>
<key>CFBundleTypeRole</key><string>Editor</string>
<key>LSHandlerRank</key><string>Owner</string>
<key>CFBundleTypeExtensions</key><array><string>txt</string></array>
<key>LSItemContentTypes</key><array><string>public.plain-text</string><string>public.text</string></array>
</dict></array>
</dict></plist>
PLIST

gate_info "[arm64] Building desktop image with the test app"
gate_vm_image "$OUTDIR/img" \
    "$OUTDIR/open-files-probe:/usr/local/bin/open-files-probe" \
    "$OUTDIR/OpenFilesTest:/Applications/OpenFilesTest.app/Contents/MacOS/OpenFilesTest" \
    "$OUTDIR/Info.plist:/Applications/OpenFilesTest.app/Contents/Info.plist"

/usr/bin/python3 - "$GATE_ROOT/tools/tests/lib" "$OUTDIR" <<'PYEOF'
import os, re, sys, time
sys.path.insert(0, sys.argv[1])
from eden_vm import EdenVM

out_dir = sys.argv[2]
app = "/Applications/OpenFilesTest.app"
probe = "/usr/local/bin/open-files-probe"

with EdenVM(f"{out_dir}/img", out_dir) as vm:
    vm.run("rm -rf /tmp/ofhome /tmp/ofdata /tmp/open-files-test.log && mkdir -p /tmp/ofhome /tmp/ofdata && "
           "for n in a b c fail1 fail2; do printf '%s\\n' $n >/tmp/ofdata/$n.txt; done")

    def log_text():
        return vm.read("/tmp/open-files-test.log")

    def clear_log():
        vm.run(": > /tmp/open-files-test.log")

    def probe_run(args, env=""):
        cmd = (f"HOME=/tmp/ofhome OPEN_FILES_TEST_LOG=/tmp/open-files-test.log {env} "
               f"{probe} {args}")
        rc, text = vm.run(cmd, 25)
        m = re.search(r"OPEN_STATUS=(-?\d+) MS=(\d+)", text)
        st = int(m.group(1)) if m else None
        ms = int(m.group(2)) if m else None
        return rc, st, ms, text

    def parse_log():
        launches = []
        events = []
        for line in log_text().splitlines():
            m = re.match(r"LAUNCH pid=(\d+) mode=(\w+)", line)
            if m:
                launches.append((int(m.group(1)), m.group(2)))
            m = re.match(r"EVENT pid=(\d+) main=(\d+) count=(\d+)\s*(.*)", line)
            if m:
                events.append({"pid": int(m.group(1)), "main": m.group(2),
                               "count": int(m.group(3)), "detail": m.group(4) or ""})
        return launches, events

    # 1. Cold app: one odoc event with all three files, handler on main thread.
    clear_log()
    _, st, ms, text = probe_run("/tmp/ofdata/a.txt /tmp/ofdata/b.txt /tmp/ofdata/c.txt")
    vm.check("cold_open_success", st == 0 and ms is not None and ms < 2000,
             f"st={st} ms={ms} {text}")
    vm.wait_until(lambda: "EVENT" in log_text(), 8)
    launches, events = parse_log()
    cold_pid = launches[0][0] if launches else 0
    vm.check("cold_single_launch", len(launches) == 1 and launches[0][1] == "normal",
             str(log_text()))
    vm.check("cold_one_event_three_files",
             len(events) == 1 and events[0]["count"] == 3 and
             all(p in events[0]["detail"] for p in
                 ("/tmp/ofdata/a.txt", "/tmp/ofdata/b.txt", "/tmp/ofdata/c.txt")),
             str(events))
    vm.check("cold_same_pid", bool(events) and events[0]["pid"] == cold_pid and cold_pid > 0,
             f"pid={cold_pid} events={events}")
    vm.check("cold_handler_main_thread", bool(events) and events[0]["main"] == "1",
             str(events))
    recent = vm.read("/tmp/ofhome/Library/Preferences/org.edenos.RecentItems.list")
    vm.check("success_recorded_recents",
             "/private/tmp/ofdata/a.txt" in recent and app in recent, recent)

    # 2. Running app: same process receives a second event.
    clear_log()
    _, st, ms, text = probe_run("/tmp/ofdata/c.txt")
    vm.check("running_open_success", st == 0 and ms is not None and ms < 2000,
             f"st={st} ms={ms} {text}")
    vm.wait_until(lambda: "EVENT" in log_text(), 5)
    launches, events = parse_log()
    vm.check("running_single_process", len(launches) == 0 and len(events) == 1 and
             events[0]["pid"] == cold_pid, str(log_text()))
    vm.check("running_event_one_file", bool(events) and events[0]["count"] == 1 and
             "/tmp/ofdata/c.txt" in events[0]["detail"] and events[0]["main"] == "1",
             str(events))

    # 2b. Opening a web URL with an explicit app reaches application:openURLs: unchanged.
    clear_log()
    _, st, ms, text = probe_run(f"--app {app} https://example.com/open-files")
    vm.check("explicit_app_url_success", st == 0, f"st={st} ms={ms} {text}")
    vm.wait_until(lambda: "https://example.com/open-files" in log_text(), 5)
    _, events = parse_log()
    vm.check("explicit_app_url_unchanged",
             bool(events) and events[0]["count"] == 1 and
             "https://example.com/open-files" in events[0]["detail"] and
             "/https" not in events[0]["detail"] and "file:" not in events[0]["detail"],
             str(events))

    # 3. More than 1024 files are delivered in full (no silent truncation).
    vm.run("i=0; while [ $i -lt 1025 ]; do : > /tmp/ofdata/m$i.txt; i=$((i+1)); done", 25)
    clear_log()
    _, st, ms, text = probe_run("/tmp/ofdata/m*.txt")
    vm.check("many_files_status_zero", st == 0, f"st={st} {text}")
    vm.wait_until(lambda: any(e["count"] == 1025 for e in parse_log()[1]), 8)
    _, events = parse_log()
    vm.check("many_files_not_truncated",
             bool(events) and events[0]["count"] == 1025 and
             "first=/tmp/ofdata/m0.txt" in events[0]["detail"] and
             "last=/tmp/ofdata/m999.txt" in events[0]["detail"],
             str(events))

    vm.run(f"kill -9 {cold_pid} 2>/dev/null || true")
    vm.wait_until(lambda: vm.run(f"kill -0 {cold_pid}")[0] != 0, 5)

    # 4. Two opens back to back while the app is still starting: one process
    # receives both files (the second waits briefly for the port to register).
    clear_log()
    cmd = (f"HOME=/tmp/ofhome OPEN_FILES_TEST_LOG=/tmp/open-files-test.log {probe} /tmp/ofdata/a.txt; "
           f"HOME=/tmp/ofhome OPEN_FILES_TEST_LOG=/tmp/open-files-test.log {probe} /tmp/ofdata/b.txt")
    rc, text = vm.run(cmd, 25)
    sts = [int(x) for x in re.findall(r"OPEN_STATUS=(-?\d+)", text)]
    vm.check("back_to_back_statuses_zero", rc == 0 and sts == [0, 0], f"sts={sts} {text}")
    vm.wait_until(lambda: all(p in log_text() for p in ("/tmp/ofdata/a.txt", "/tmp/ofdata/b.txt")),
                  8)
    launches, events = parse_log()
    back_pid = launches[0][0] if launches else 0
    detail = "|".join(e["detail"] for e in events)
    vm.check("back_to_back_single_process",
             len(launches) == 1 and launches[0][1] == "normal" and back_pid > 0,
             str(log_text()))
    vm.check("back_to_back_both_files_delivered",
             bool(events) and all(e["pid"] == back_pid and e["main"] == "1" for e in events) and
             "/tmp/ofdata/a.txt" in detail and "/tmp/ofdata/b.txt" in detail,
             str(log_text()))
    if back_pid > 1:
        vm.run(f"kill -9 {back_pid} 2>/dev/null || true")
        vm.wait_until(lambda: vm.run(f"kill -0 {back_pid}")[0] != 0, 5)

    # 5. App without a handler: cold launch queues without blocking and delivers nothing.
    clear_log()
    _, st, ms, text = probe_run("/tmp/ofdata/a.txt", "OPEN_FILES_TEST_MODE=nohandler")
    vm.check("no_handler_cold_fast", st == 0 and ms is not None and ms < 2000,
             f"st={st} ms={ms} {text}")
    vm.wait_until(lambda: "LAUNCH" in log_text(), 5)
    launches, events = parse_log()
    nohandler_pid = launches[0][0] if launches else 0
    time.sleep(2.2)
    _, events = parse_log()
    vm.check("no_handler_cold_no_event", bool(launches) and not events and nohandler_pid > 0,
             str(log_text()))

    # 6. Running app without a handler: delivery fails immediately.
    clear_log()
    _, st, ms, text = probe_run("/tmp/ofdata/fail1.txt", "OPEN_FILES_TEST_MODE=nohandler")
    vm.check("no_handler_running_error", st is not None and st != 0 and ms is not None and ms < 500,
             f"st={st} ms={ms} {text}")
    _, st2, ms2, text2 = probe_run(f"--app {app} /tmp/ofdata/fail2.txt")
    vm.check("no_handler_explicit_app_error",
             st2 is not None and st2 != 0 and ms2 is not None and ms2 < 500,
             f"st={st2} ms={ms2} {text2}")
    time.sleep(0.3)
    _, events = parse_log()
    vm.check("no_handler_running_no_event", not events, str(events))
    recent = vm.read("/tmp/ofhome/Library/Preferences/org.edenos.RecentItems.list")
    vm.check("failed_delivery_not_in_recents",
             "ofdata/fail1.txt" not in recent and "ofdata/fail2.txt" not in recent, recent)
    vm.run(f"kill -9 {nohandler_pid} 2>/dev/null || true")
    vm.wait_until(lambda: vm.run(f"kill -0 {nohandler_pid}")[0] != 0, 5)

    # 7. Handler installed on a background thread still runs on the main thread.
    clear_log()
    _, st, ms, text = probe_run("/tmp/ofdata/a.txt", "OPEN_FILES_TEST_MODE=bg")
    vm.check("bg_install_open_success", st == 0, f"st={st} {text}")
    vm.wait_until(lambda: "EVENT" in log_text(), 8)
    launches, events = parse_log()
    bg_pid = launches[0][0] if launches else 0
    vm.check("handler_runs_on_main_thread",
             bool(events) and events[0]["main"] == "1" and events[0]["count"] == 1 and
             "/tmp/ofdata/a.txt" in events[0]["detail"], str(log_text()))
    vm.run(f"kill -9 {bg_pid} 2>/dev/null || true")
    sys.exit(vm.finish())
PYEOF
gate_info "HB-CORESERVICES-open-files-PASS"
