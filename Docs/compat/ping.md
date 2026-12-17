<!-- SPDX-License-Identifier: MPL-2.0 -->
# ping/ping6 - rolling subsystem compat notes

Tool: BSD/sbin/ping (ping.c, ping6.c). macOS host is the reference.

## Pinned so far (host-probed)

- B118: getopt/usage matrix. ping: no host (rc 64), invalid option,
  missing -c/-s/-t/-i/-W arguments, IPv6 literal ::1 (Unknown host),
  -s 70000 (packet size too large: 70000 > 65507), -h with an address
  (invalid increment size). ping6: no host (rc 1), invalid option,
  missing -s argument, IPv4 literal (getaddrinfo message), -B lo0
  (usage). Probe: tools/tests/B118-ping-probe.sh, golden
  B118-ping-golden.txt (two identical host runs).
- Guest fix (BULKTEST r2): the -h sweep-increment handler reused the -s
  text ("invalid packet size"); BSD/sbin/ping/ping.c now prints
  "invalid increment size: `%s'" like the host.

- B119: loopback output shapes with timings normalized: ping -c 1,
  -q, -s 0/1, -c 0/-1, -o, -A, -t 5, -W 1; ping6 -c 1, -q, -c 0,
  -s 0/65507. Probe: tools/tests/B119-ping-probe.sh, golden
  B119-ping-golden.txt (two identical host runs).
- Fixes (B119, host-pinned in BSD/sbin/ping/ping6.c): the send-failure
  line uses getprogname() ("ping6: wrote ...", was hardcoded "ping:"),
  and no-reply exit is 2 (was EX_OSERR 71), like the host.

- B120: output/option shapes beyond B118/B119, timings and the audible
  bell normalized: ping -n, -v, -p ff, -S, -i 0.5, -D, -M 1, -k, -G,
  -g 0.0.0.0, -T 1, -I lo0, -b, -s 65507; ping6 -n, -p ff, -S, -I lo0,
  -i 0.5, -r, -R, -Q 1, -T 1, -s 65508. Probe: tools/tests/B120-ping-probe.sh,
  golden B120-ping-golden.txt (two identical host runs).
- Fix (B120, host-pinned in BSD/sbin/ping/ping.c): -D set F_HDRINCL, so
  the unprivileged ICMP datagram socket got a hand-built IP header and
  sendto failed EINVAL. Under __APPLE__ -D now only sets df and the
  socket gets IP_DONTFRAG (28 via a local fallback like traceroute.c;
  ENOPROTOOPT and EINVAL tolerated = the K5 guest gap). The FreeBSD
  path keeps F_HDRINCL. ping6 -r/-R now map to F_AUDIBLE/F_MISSED as the
  host does.
- Guest r1 (BULKTEST3, fleet/test-results/B120.md): -D matches. One
  case is kernel-side and not pinned: `ping -s 65507 -c 1 127.0.0.1`
  is rejected by the host (sendto Message too long, rc 2) but delivered
  by the guest loopback (rc 0). ping6 -s 65508 stays pinned.

- B121: remaining flag shapes and value errors, timings and the audible
  bell normalized: ping -A -a -C -d -L -m 1 -P abc -R -r -t 1 -z 1 and the
  parse errors of -i -W -t -s -p -M -Q -T -c -G -g -h -z -m -k -K -b;
  ping6 -a -b -C -d -k 1 -K 1 -o -z 1 -e 1 -O -u -y 1 -Y 1 -t 1 and the
  parse errors of -i -s -p -c -h -k -K -W. Probe:
  tools/tests/B121-ping-probe.sh, golden B121-ping-golden.txt (two
  identical host runs).
- Fixes (B121, host-pinned in BSD/sbin/ping):
  - ping.c: -P is accepted and ignored (no policy interface); -R sets no
    IP options and reserves no option space on the unprivileged datagram
    socket (the host prints no RR); -z uses setsockopt(IP_TOS) instead of
    IP_HDRINCL (sendto was EINVAL); the sweep max/min message and its >=
    bound match the host.
  - ping6.c: -m is Apple's no-argument min-MTU flag (was a NULL strtol
    segfault); -k/-K are traffic class / net service type (were FreeBSD
    node-address flags / unknown); -a is the node-address addrtype (was
    audible); -h hoplimit, -g gateway, -C cellular flag and -P policy
    are accepted; -z prints tclass=N; the gateway error drops the cap_
    prefix.
- Not pinned (B121): ping6 -m and -l, because the guest probe runs as
  root while the host golden is a user run, so their privilege messages
  differ by design.
- B122: ping6 -m/-l stay unpinned for that same privilege split; the
  host has no sudo for a root golden.
- B123: re-checked, still host-blocked. As a user ping6 -l prints
  "Must be superuser to preload" and -m fails with
  "setsockopt(IPV6_RECVPATHMTU): Operation not permitted"; the guest
  probe is root. The guest image has no su/sudo and the host has no
  working sudo, so no root golden and no unprivileged guest run exist.

- B124: ping6 -P is rejected (invalid option + usage, like the host),
  -K with an invalid service type warns the host's exact (typo'd)
  `ping6: setsockopt(SO_NET_SERVICE_TYPE: Invalid argument` and still
  pings (exit 0), and -z bad/out-of-range values print
  `illegal TOS value -- <v>`. Probe: tools/tests/B124-netcli-probe.sh
  ping6, golden B124-ping6-golden.txt (two identical host runs).

- B125: address literal forms (`127.1`, `0x7f.0.0.1`), `-S` source echo,
  `-I`/`-T` on a unicast destination (rejected), `-h` without `-G` (sweep
  max required), sweep sizes `-G 1` and `-G 8 -h 4`, `-G 1 -g 1` (max
  must exceed min), `-g` parse error and `-s 0 -p 0102` (pattern line
  with no round-trip line); ping6 `-h 1` (success shapes) and `-N 1`
  (nodename error). Timings normalized. Probe:
  tools/tests/B125-netcli-probe.sh ping/ping6, goldens
  B125-{ping,ping6}-golden.txt (two identical host runs).

## Related

- B99: loopback edge cases (-c/-t/-i/-W minimums, exit codes,
  resolution failures); B91: base matrix.
