<!-- SPDX-License-Identifier: MPL-2.0 -->
# traceroute6 - rolling subsystem compat notes

Tool: BSD/usr.sbin/traceroute6/traceroute6.c (MPL-2.0 clean-room).
macOS host is the reference.

## Pinned so far (host-probed)

- B122: option/argument error surface, 37 cases, every one exits before
  the raw probe socket (no packet sent, each well under a second): no
  arguments (usage); illegal -Z; -A missing its argument; -m 0/256/abc;
  -f 256/abc and -f 10 -m 5 (max smaller than first); -q 0/abc; -w
  0/abc; -p 0/70000/abc; -i 70000/abc; -t 256/abc; -s bogus; -g bogus,
  -g 127.0.0.1 (v4 literal rejected) and -g ::1 (inet6_rth_add
  failure); an inet target 127.0.0.1; datalen abc and 70000; an extra
  argument (usage); no-host usage after -n -l -E -d -v -T -U -N -I.
  Probe: tools/tests/B122-traceroute6-probe.sh, golden
  B122-traceroute6-golden.txt (two identical host runs).
- Fixes (B122, host-pinned in traceroute6.c):
  - -s <bad source> prints its getaddrinfo message on stdout, like the
    host (was stderr).
  - the -g resolution sets AI_ADDRCONFIG: the host rejects -g
    127.0.0.1 as an unknown host while -g localhost and -g
    ::ffff:127.0.0.1 reach inet6_rth_add, which is exactly what that
    flag produces for AF_INET6.

## Known gaps (documented, not gated)

- The loopback trace output shape is not pinned: the host traceroute6
  is setuid root, so an unprivileged built binary cannot open the raw
  ICMPv6 socket the trace needs.
- -s with a valid source and the -T/-U/-N probe shapes are not pinned
  for the same setuid reason.

## Guest status

- B122: BULKTEST warm run r1 PASS (B122-TRACEROUTE6-GATE PASS,
  fleet/test-results/B122.md); artifacts promoted into
  ../build/sysroot-arm64.
