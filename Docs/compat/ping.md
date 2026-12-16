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

## Related

- B99: loopback edge cases (-c/-t/-i/-W minimums, exit codes,
  resolution failures); B91: base matrix.
