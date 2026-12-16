<!-- SPDX-License-Identifier: MPL-2.0 -->
# arp - rolling subsystem compat notes

Tool: BSD/usr.sbin/arp. macOS host is the reference.

## Pinned so far (host-probed)

- B118: error matrix: no arguments and -s/-d/-f without operands
  (usage, rc 1), -Z illegal option, -i without an argument, -l without
  -a, empty lo0 table (-n -a -i lo0), no-entry texts (-i lo0
  127.0.0.1 and 192.0.2.1), unknown host. Probe:
  tools/tests/B118-nbr-probe.sh, golden B118-nbr-golden.txt (two
  identical host runs).

## Related

- B95: -a/-l/-x live table shapes.
