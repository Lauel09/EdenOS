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
- B112: listen queues `-L`/`-aL` and 64-bit interface bytes `-i -b`/`-w`.
  The host prints internet listen queues only: the UNIX listing is
  suppressed even with `-aL -f unix`, and `-L` rows carry the local
  address only (no foreign column). `if_msghdr2.ifm_data` byte counters
  are 32-bit limited in the kernel; the host prints the IFMIB
  `if_data64` counters (IFDATA_GENERAL for -i, IFMIB_IFALLDATA for -w).
  Probe: tools/tests/B112-netstat-probe.sh, golden
  B112-netstat-golden.txt (22 lines, two identical host runs).

## Probe modes (B109, B112)

- `gen`: normalized host output (builds the golden).
- `exact`: diff against golden; host-side only (build script validates
  the cross-built binary against the host binary on the host).
- `check` (default): guest-safe; per protocol the header must match,
  rc 0, and every line must be an ordered subsequence of the host
  golden. Counter values and line presence depend on live traffic, so
  they are not pinned; order and wording are.
- B112 `-ibI` rows compare the raw line length (column widths, 104)
  plus digit-collapsed tokens: right-justified counters of different
  magnitude (host GB counters vs a fresh guest's small ones) shift the
  padding even when every field is in its column.

## Known gaps (documented, not gated)

- tcp lines for RACK recovery, AccECN SYN/ACE-field and FIN_WAIT
  timeout counters: the fields are in the host SDK tcpstat but not in
  the ravynOS SDK tcp_var.h, so netstat cannot print them.
- Exact guest/counter parity is not a goal of the `-s` sections; the
  kernel-side counter sets differ per machine and XNU version.
- `-B` (bpf device stats) is not in the getopt set: the host prints the
  header (no attached bpf devices) and ravynOS answers illegal option.
- `-R`/`-x` (link-layer reachability) and `-S` (interface link status)
  are accepted but ignored: they print the `-i` table. The reachability
  sysctl exists in the kernel but net/if_llreach.h is not in the SDK;
  -S needs private LQM ioctls.
- `-c queue` (classq index for -q) is not in the getopt set.

## Guest status

- B112: BULKTEST warm run PASS (B112-NETSTAT-GATE PASS 1/1,
  fleet/test-results/B112.md); artifacts promoted into
  ../build/sysroot-arm64.

Portability: sysctl data and printf only; no arch/QEMU constants;
x86_64 paths untouched.
