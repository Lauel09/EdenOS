<!-- SPDX-License-Identifier: MPL-2.0 -->
# ifconfig - rolling subsystem compat notes

Tool: BSD/usr.sbin/ifconfig. macOS host is the reference.

## Pinned so far (host-probed)

- B119: parse and error paths: -Z illegal option (bare and after lo0),
  unknown interface, unknown keyword, bad inet address, -a/-l with a
  bogus address family. Display shapes are B105/B107. Probe:
  tools/tests/B119-ifconfig-probe.sh, golden B119-ifconfig-golden.txt
  (two identical host runs); no interface state is changed.
- B120: option/usage errors: -h (bare and after lo0), --help, -n lo0,
  -g bogus, -a -g bogus. Probe: tools/tests/B120-ifconfig-probe.sh,
  golden B120-ifconfig-golden.txt (two identical host runs); no
  interface state is changed.

- B121: display/flag shapes and the -d/-u corners: -X (bare, bogus
  pattern), -d/-u with lo0, -m lo0, -d -u, -u -d, -l -d -u, -a -d -u,
  lo0 -m, lo0 -v. Probe: tools/tests/B121-ifconfig-probe.sh, golden
  B121-ifconfig-golden.txt (two identical host runs); no interface state
  is changed.
- Fix (B121, host-pinned in BSD/usr.sbin/ifconfig/ifconfig.c): -u/-d
  with a named interface now apply selected() to that interface (it
  printed the interface regardless of up/down state).

- B124: lo0 display shapes `lo0 inet|inet6|link|ether` (flags, mtu,
  options, inet/inet6 and nd6 lines). Probe:
  tools/tests/B124-netcli-probe.sh ifconfig, golden
  B124-ifconfig-golden.txt (two identical host runs); B121's guest run
  showed the lo0 fields match the host.

- B125: `-m lo0` (the capabilities line; the lo0 fields are B124's).
  Probe: tools/tests/B125-netcli-probe.sh ifconfig, golden
  B125-ifconfig-golden.txt (two identical host runs).

## Known gaps (documented, not gated)

- B125: this ifconfig is a subset with no keyword table. An
  unimplemented keyword prints `ifconfig: <kw>: bad value` where the
  host prints keyword-specific errors (e.g. `'vlan' requires argument`,
  `'tunnel' requires 2 arguments`), so those host shapes are not
  pinned.

## Related

- B105/B107: listing detail and -C/-L/-X modifiers.
