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
- B114: reachability table `-i -R`/`-i -x` and link status `-S`.
  `-x` implies `-R` (Apple main.c dispatch). Rows come from sysctl
  `net.link.generic.system.llreach_info.<ifindex>` (the host's
  net/if_llreach.h is private; the layout is
  Kernel/xnu/bsd/net/if_llreach.h `struct if_llreach_info`, and the
  host sysctl(8) cannot resolve the name although netstat can query it).
  Columns: proto 0x%-4x, lladdr %-17s, netif %14.14s, expire %-9.9s
  (`permanent` for 0, `expired` past, else compact d/h/m/s), refs %4d,
  probes %4d only when nonzero. `-x` adds RSSI/LQM/NPM, printing `none`
  in the probes column when probes is 0 and `unknown` for
  IFNET_RSSI_UNKNOWN / LQM / NPM thresholds from private net/if.h.
  `-R -I bogus` is `interface name is not valid: bogus`, rc 1.
  `-S` prints `\n<if>: HH:MM:SS \ninterface state:` with lqm/rrc/
  availability from SIOCGIFINTERFACESTATE (`if_interface_state` from
  private net/if.h/if_var.h); `-S -I bogus` is `Invalid interface name`,
  rc 0. Probe: tools/tests/B114-netstat-probe.sh, golden
  B114-netstat-golden.txt (26 lines, two identical host runs); the
  cross-built netstat matches the host netstat for every section.
- B117: `-a`/`-b` listing matrix and option errors. `-T` is illegal
  (usage, rc 1); `-w` without an argument; `-f bogus` = `bogus:
  unknown address family`, `-p bogus` = `bogus: unknown or
  uninstrumented protocol` (rc 1). Column headers are pinned for
  `-an`, `-abn`, `-an -f inet6`, `-an -f unix`; the Multipath section
  only exists when multipath sockets do (optional, never required).
  Probe: tools/tests/B117-netstat-probe.sh, golden
  B117-netstat-golden.txt (two identical host runs).
  `-b` adds rxbytes/txbytes to the socket listings from per-class
  xsockstat_n data_stats; the plain listing path does not read
  xsockstat_n yet, so `-b` socket counters are SKIPped, like `-B`
  rows (private bpf_d).
- B118: `-b` Internet socket counters are now read from the pcblist_n
  records: `inet_sockpr` takes the `inet_sockpr_v` listing whenever
  `-b` is set, and each row appends the summed
  `xsockstat_n.xst_tc_stats[].rxbytes/txbytes` after `(state)`. The
  pcblist_n read retries on ENOMEM (same pattern as the other
  sysctl readers here). The UNIX listing keeps the -b gap
  (unp_pcblist64 has no xsockstat) and `-B` rows keep the bpf_d gap.
  `-I bogus` prints the interface header only (rc 0); `-m` and
  `-I lo0 -n` are pinned line-for-line with counter digits collapsed.
  Probes: tools/tests/B118-netstat-probe.sh,
  B118-netstat2-probe.sh, goldens B118-netstat{,-2}-golden.txt.

- B119: -Z usage, -p/-f bogus with -s, -R -I lo0, -S -I lo0 (clock
  and kernel lqm/availability normalized), -w missing argument. Probe:
  tools/tests/B119-netstat-probe.sh, golden B119-netstat-golden.txt
  (two identical host runs).

- B120: -i -b -n -I lo0 (all digits collapsed to N and column padding
  collapsed: field order and address text pinned, counters and their
  widths free - widths depend on live traffic, so the host's are wider
  than a fresh guest's), -q lo0, -M, -I lo0 -w (missing argument).
  Probe: tools/tests/B120-netstat-probe.sh, golden
  B120-netstat-golden.txt (two identical host runs). Socket listings
  and live tables are not pinned.

- B121: remaining option corners that need no live table: -S and -q
  without an interface, -q with an unknown interface, -w abc -I lo0 -n
  (digits collapsed), and the -A Flowhash header only. Probe:
  tools/tests/B121-netstat-probe.sh, golden B121-netstat-golden.txt
  (two identical host runs).
- Fix (B121, host-pinned in BSD/usr.sbin/netstat/netstat.c): -q -I
  <unknown interface> prints "Invalid interface name" like the host
  (if_nametoindex check) instead of "Queue statistics are not
  available".

- B124: missing-argument classes: -f/-p/-I/-w (getopt text + usage),
  illegal -T/-M, and -q without an interface. Probe:
  tools/tests/B124-netcli-probe.sh netstat, golden
  B124-netstat-golden.txt (two identical host runs).

- B125: -N is an illegal option (getopt text + usage). Probe:
  tools/tests/B125-netcli-probe.sh netstat, golden
  B125-netstat-golden.txt (two identical host runs).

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
- `-B` (bpf device stats): the host prints a 18-column bpf_d table
  (Device Netif Flags Recv RDrop RMatch ... Written WDrop Command);
  the public net/bpf.h only exposes BIOCGSTATS (bs_recv, bs_drop), and
  as non-root the host shows the header only. Not implemented.
- B123: re-checked. As a user the host's `-B` prints only the 18-column
  bpf_d header (rc 0) and `-b -f unix` lists the live UNIX table; the
  guest probe runs as root, so `-B` would show bpf device rows there and
  neither shape is host-pinnable. `-B` stays unimplemented.
- `-q` queue stats: the host uses SIOCGIFQUEUESTATS with private
  struct if_qstatsreq/if_ifclassq_stats and prints FQ_CODEL internals
  (our kernel implements the ioctl, the SDK does not export the
  structs); this netstat prints the host's "not available" line for
  every interface. `-c queue` (classq index for -q) is not in the
  getopt set.
- `-S` ntstat block: the wifi/cellular status lines come from the
  NET_STAT_CONTROL_NAME kernel control client (private ntstat.h), not
  in the SDK; only the interface state lines are printed.

## Guest status

- B112: BULKTEST warm run PASS (B112-NETSTAT-GATE PASS 1/1,
  fleet/test-results/B112.md); artifacts promoted into
  ../build/sysroot-arm64.
- B114: BULKTEST warm runs PASS twice (B114-NETSTAT-GATE PASS 1/1,
  fleet/test-results/B114.md, testers BULKTEST2 and BULKTEST); the
  guest's llreach sysctl, SIOCGIFINTERFACESTATE and error texts match
  the pinned shapes; artifacts promoted into ../build/sysroot-arm64.

Portability: sysctl data and printf only; no arch/QEMU constants;
x86_64 paths untouched.
