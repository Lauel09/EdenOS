<!-- SPDX-License-Identifier: MPL-2.0 -->
# ifconfig - rolling subsystem compat notes

Tool: BSD/usr.sbin/ifconfig. macOS host is the reference.

## Pinned so far (host-probed)

- B119: parse and error paths: -Z illegal option (bare and after lo0),
  unknown interface, unknown keyword, bad inet address, -a/-l with a
  bogus address family. Display shapes are B105/B107. Probe:
  tools/tests/B119-ifconfig-probe.sh, golden B119-ifconfig-golden.txt
  (two identical host runs); no interface state is changed.

## Related

- B105/B107: listing detail and -C/-L/-X modifiers.
