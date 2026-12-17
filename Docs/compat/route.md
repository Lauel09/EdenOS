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


## Known gaps (documented, not gated)

- `route monitor` (blocks on the routing socket) and `route flush`
  (alters the table) are not pinned; destructive or live commands stay
  out of the probes.
