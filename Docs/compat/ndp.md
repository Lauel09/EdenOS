<!-- SPDX-License-Identifier: MPL-2.0 -->
# ndp - rolling subsystem compat notes

Tool: BSD/usr.sbin/ndp. macOS host is the reference.

## Pinned so far (host-probed)

- B118: error matrix: no arguments, -d/-s/-i/-f without operands
  (usage, rc 1), -Z illegal option, no-entry text for 2001:db8::1,
  unknown host name (rc 0 on the host). Probe:
  tools/tests/B118-nbr-probe.sh, golden B118-nbr-golden.txt (two
  identical host runs).

## Related

- B95: -a/-l table shapes.
