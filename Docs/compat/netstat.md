<!-- SPDX-License-Identifier: MPL-2.0 -->
# netstat - rolling subsystem compat notes

Tool: BSD/usr.sbin/netstat/netstat.c (MPL-2.0). macOS host is the reference.

## Pinned so far (host-probed)

- B95: `-rs`/`-rss` routing stats, `-g`/`-gn`/`-g -s` multicast table.
- B98: `-i -s` interface stats, route(8) interplay.
- B103: socket listings `-v` (`-anv`, `-av -p`, unix), pcblist_n fallbacks.
- B109: `-s -p tcp|udp|ip|icmp|igmp|ip6|icmp6` per-protocol stats:
  icmp Output/Input histogram headers, full ip6 and icmp6 sections,
  igmp sections; line set/order/wording equals the host after
  normalizing counters. Probe: tools/tests/B109-netstat-probe.sh,
  golden B109-netstat-golden.txt (448 lines, two identical host runs).

## Probe modes (B109)

- `gen`: normalized host output (builds the golden).
- `exact`: diff against golden; host-side only (build script validates
  the cross-built binary against the host binary on the host).
- `check` (default): guest-safe; per protocol the header must match,
  rc 0, and every line must be an ordered subsequence of the host
  golden. Counter values and line presence depend on live traffic, so
  they are not pinned; order and wording are.

## Known gaps (documented, not gated)

- tcp lines for RACK recovery, AccECN SYN/ACE-field and FIN_WAIT
  timeout counters: the fields are in the host SDK tcpstat but not in
  the ravynOS SDK tcp_var.h, so netstat cannot print them.
- Exact guest/counter parity is not a goal of the `-s` sections; the
  kernel-side counter sets differ per machine and XNU version.

## Guest status

- Pending BULKTEST run of the B109 request (see fleet/test-results/B109.md).

Portability: sysctl data and printf only; no arch/QEMU constants;
x86_64 paths untouched.
