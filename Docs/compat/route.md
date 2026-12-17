<!-- SPDX-License-Identifier: MPL-2.0 -->
# route - rolling subsystem compat notes

Tool: BSD/sbin/route. macOS host is the reference.

## Pinned so far (host-probed)

- B118: route get/error matrix. Probe: tools/tests/B118-route-probe.sh.
- B119: -n get 127.0.0.1, -inet 127.0.0.1, ::1 and -prefixlen 33
  127.0.0.1. The kernel metrics line (pipe sizes, rtt, mtu, expire) is
  machine state and normalized; route/destination/interface/flags lines
  are pinned. Probe: tools/tests/B119-route-probe.sh, golden
  B119-route-golden.txt (two identical host runs).
- B120: read-only get paths and keyword errors: -n get localhost,
  -n get -inet6 ::1, -n get -ifscope lo0 127.0.0.1, an extra argument,
  no arguments, -prefixlen abc / -1 / 129, -n show -inet, -n. Kernel
  metrics normalized. Probe: tools/tests/B120-route-probe.sh, golden
  B120-route-golden.txt (two identical host runs). Nothing here alters
  the routing table.
- B121: remaining read-only corners: no command (usage), a bad -t
  keyword, show with an address family, an extra address family on get,
  a no-address get, a bad -ifscope, and the -q/-d/-v get shapes (kernel
  metrics block and -v routing-socket report normalized). Probe:
  tools/tests/B121-route-probe.sh, golden B121-route-golden.txt (two
  identical host runs). Nothing here alters the routing table.
- B122: monitor shapes. Argument errors are text-pinned (`monitor foo`
  = `route: unsuported parameter "oo"`, `monitor -inet`, `-n monitor
  -inet6` = the same with the full parameter, all rc 64). A bare `route
  monitor` never exits, so it is pinned structurally: still blocked on
  the routing socket with empty output after 1s, then killed. Probe:
  tools/tests/B122-route-probe.sh, golden B122-route-golden.txt (two
  identical host runs). Nothing here alters the routing table.

- B124: monitor argument errors in the family probe (monitor -inet foo,
  monitor foo bar, -q monitor foo). Probe:
  tools/tests/B124-netcli-probe.sh route, golden B124-route-golden.txt
  (two identical host runs). Nothing here alters the routing table.

- B125: `get` with no arguments (routing socket Invalid argument, rc
  0), -Z illegal option, and `-n show -f bogus` (bad keyword + usage).
  Probe: tools/tests/B125-netcli-probe.sh route, golden
  B125-route-golden.txt (two identical host runs). Nothing here alters
  the routing table.

## Known gaps (documented, not gated)

- `route flush` alters the table, so it stays out of the probes. The
  monitor output after a routing-table change is not pinned for the
  same reason (producing one would alter the table).

## Guest status

- B122: BULKTEST warm run r1 PASS (B122-ROUTE-GATE PASS,
  fleet/test-results/B122.md); artifacts promoted into
  ../build/sysroot-arm64.
