<!-- SPDX-License-Identifier: MPL-2.0 -->
# host - rolling subsystem compat notes

Tool: BSD/usr.bin/host/host.c (MPL-2.0 reimplementation of BIND host
9.10.6 on top of the system resolver). macOS host is the reference.

## Pinned so far (host-probed)

- B117: no-argument usage text and rc 1, `-V` = `host 9.10.6`,
  `-t BOGUS` / `-c BOGUS` = `host: invalid type:` / `invalid class:`
  rc 2 (also with `-v`), getopt diagnostics for missing `-t -W -R -m
  -N` arguments and illegal `-Y`, each followed by the full usage.
  Probe: tools/tests/B117-host-probe.sh, golden
  B117-host-golden.txt (two identical host runs).
- B120: the empty hostname (`host: '' is not a legal name (unexpected
  end of input)`), an empty label (`'a..b'`, `'.a'` = `... (empty
  label)`), rc 1, and the no-hostname usage path after each remaining
  option letter (-v -a -r -C -d -i -l -s -T -w -W 0 -R 0 -N 0 -c IN and
  -t A -c IN). Probe: tools/tests/B120-host-probe.sh, golden
  B120-host-golden.txt (two identical host runs).
- Fixes (B120, host-pinned in BSD/usr.bin/host/host.c): -C and -l now
  defer their "not implemented" error until after the hostname/usage
  checks (the host prints usage when no name is given), and malformed
  names are rejected before any query with the host's messages.

- B121: remaining no-query paths: -4 and -6 without a name, an empty
  -t type and -c class, negative -m/-N/-W/-R values, and an illegal -x.
  Probe: tools/tests/B121-host-probe.sh, golden B121-host-golden.txt
  (two identical host runs).

- B124: numeric type/class range errors (-t 12345/-t 65536/-t -1,
  -c 12345) and -V with an extra operand (prints the version, ignores
  it). Probe: tools/tests/B124-netcli-probe.sh host, golden
  B124-host-golden.txt (two identical host runs).

- B125: boundary type/class 0 (`-t 0`, `-c 0` = invalid type/class
  messages). Probe: tools/tests/B125-netcli-probe.sh host, golden
  B125-host-golden.txt (two identical host runs).

## Known gaps (documented, not gated)

- dig(1) is not shipped; only host(1) is.
- Real lookups are not pinned: this host session resolves even
  `localhost` to NXDOMAIN, so name answers depend on the machine.
