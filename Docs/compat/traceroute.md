<!-- SPDX-License-Identifier: MPL-2.0 -->
# traceroute - rolling subsystem compat notes

Tool: BSD/usr.sbin/traceroute. macOS host is the reference.

## Pinned so far (host-probed)

- B95/B101: base matrix and loopback parity edges; see Docs/compat/B101.md.
- B120: option letters the macOS traceroute does not accept (-H -J -k
  -l -L -N -O -c -C): "Version 1.4a12+Darwin" + full usage on stderr,
  rc 1. Probe: tools/tests/B120-traceroute-probe.sh, golden
  B120-traceroute-golden.txt (two identical host runs).

- B121: numeric-value and address error paths plus the no-host usage
  paths: -m 0/abc, -q 0/abc, -w 0/abc, -p 0/70000, -f 0/abc/65,
  -i bogus, -s bogus, -t abc, -P bogus/tcp, and -n/-A/-a without a host.
  Probe: tools/tests/B121-traceroute-probe.sh, golden
  B121-traceroute-golden.txt (two identical host runs).

- B125: -z abc, -Q abc, -M bogus, -a with a packet length argument
  (bad value for packet length), -g abc (unknown host), -P 999
  (proto number must be <= 255) and -t 999 (tos must be <= 255) are
  value errors. Probe: tools/tests/B125-netcli-probe.sh traceroute,
  golden B125-traceroute-golden.txt (two identical host runs).

## Known gaps (documented, not gated)

- Options that need network answers (hops, timeouts) are not pinned.
- B121: loopback output shape is not pinned: the host traceroute is
  setuid root, so an unprivileged built binary cannot reproduce it.
- B123: re-checked, still setuid-only; nothing new to pin without root.
