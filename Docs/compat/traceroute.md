<!-- SPDX-License-Identifier: MPL-2.0 -->
# traceroute - rolling subsystem compat notes

Tool: BSD/usr.sbin/traceroute. macOS host is the reference.

## Pinned so far (host-probed)

- B95/B101: base matrix and loopback parity edges; see Docs/compat/B101.md.
- B120: option letters the macOS traceroute does not accept (-H -J -k
  -l -L -N -O -c -C): "Version 1.4a12+Darwin" + full usage on stderr,
  rc 1. Probe: tools/tests/B120-traceroute-probe.sh, golden
  B120-traceroute-golden.txt (two identical host runs).

## Known gaps (documented, not gated)

- Options that need network answers (hops, timeouts) are not pinned.
