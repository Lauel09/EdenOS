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

- B119: -x, hostname without -a, -f files (/nonexistent, /dev/null),
  -a bogus, -s/-d operand errors (missing/invalid Ethernet address,
  unknown host), -d of a loopback/nonexistent entry, -i bogus -a, -l
  without -a. Probe: tools/tests/B119-arp-probe.sh, golden
  B119-arp-golden.txt (two identical host runs).

- B121: remaining no-table option shapes: -i without a host, -S and -x
  alone, the lo0 listing headers with -l and -x (empty table on lo0).
  Probe: tools/tests/B121-nbr-probe.sh, golden B121-nbr-golden.txt
  (two identical host runs).

- B124: -a with a hostname is usage, and -i lo0 -n 127.0.0.1 prints
  the no-entry text. Probe: tools/tests/B124-netcli-probe.sh arp,
  golden B124-arp-golden.txt (two identical host runs).

- B125: -n 127.0.0.1 and -x -n 127.0.0.1 no-entry text, -i lo0 -x -l
  usage, -i bogus -n 127.0.0.1 = `interface bogus does not exist`.
  Probe: tools/tests/B125-netcli-probe.sh arp, golden
  B125-arp-golden.txt (two identical host runs).

## Related

- B95: -a/-l/-x live table shapes.
