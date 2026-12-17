<!-- SPDX-License-Identifier: MPL-2.0 -->
# ndp - rolling subsystem compat notes

Tool: BSD/usr.sbin/ndp. macOS host is the reference.

## Pinned so far (host-probed)

- B118: error matrix: no arguments, -d/-s/-i/-f without operands
  (usage, rc 1), -Z illegal option, no-entry text for 2001:db8::1,
  unknown host name (rc 0 on the host). Probe:
  tools/tests/B118-nbr-probe.sh, golden B118-nbr-golden.txt (two
  identical host runs).

- B119: -I/-i forms (default-interface line, linkmtu/curhlim/
  basereachable/reachable/retrans and Flags normalized), -f files
  (/nonexistent error, /dev/null rc 0), -s/-d operand errors (usage,
  invalid Ethernet address, getaddrinfo failure; the post-lookup kernel
  outcome is normalized to one line because the host routing socket
  returns a route for a nonexistent neighbor while the guest kernel
  returns ESRCH - kernel-side difference, documented), lo0 prefix entry
  from -p. Probe: tools/tests/B119-ndp-probe.sh, golden
  B119-ndp-golden.txt (two identical host runs).

- B121: remaining missing-argument / no-mode paths: -A -W -t -x -l,
  -a -A, and an unknown interface. Destructive modes (-c, -H, -P, -z)
  are not run. Probe: tools/tests/B121-nbr-probe.sh, golden
  B121-nbr-golden.txt (two identical host runs).

- B124: -d/-f/-W with a second operand print usage (the host requires
  exactly one); the guest probe runs as root, so only the usage path is
  pinned, never a real delete. Probe: tools/tests/B124-netcli-probe.sh
  ndp, golden B124-ndp-golden.txt (two identical host runs).

## Related

- B95: -a/-l table shapes.
