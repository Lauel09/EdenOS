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
