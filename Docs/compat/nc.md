<!-- SPDX-License-Identifier: MPL-2.0 -->
# nc - rolling subsystem compat notes

Tool: BSD/usr.bin/nc/nc.c (BSD-2-Clause clean-room). macOS host is the reference.

## Pinned so far (host-probed)

- B115: connect reporting, listen verbosity, -k, name/port diagnostics.
  - `-z` or `-v` on a successful connect: `Connection to <host> port
    <port> [tcp/*] succeeded!` on stderr; plain connect prints nothing.
  - connect failure is silent with rc 1; `-v` adds `nc: connectx to
    <host> port <port> (tcp) failed: <errno text>`.
  - `-l -v` prints nothing (no listening banner); `-l -k` keeps
    accepting connections.
  - connect port must be numeric 1..65535 or `nc: port range not
    valid`; listen port is passed to getaddrinfo (service names work,
    `0` binds an ephemeral port).
  - bad address or listen service: `nc: getaddrinfo: nodename nor
    servname provided, or not known`.
  - Probe: tools/tests/B115-nc-probe.sh, golden B115-nc-golden.txt
    (two identical host runs).

## Probe design

- `gen` writes the host golden; `check` re-runs it and diffs. Every
  message, rc, stdout/stderr split is pinned; the listener readiness
  poll discards its own output so timing never enters the golden.

## Known gaps (documented, not gated)

- Usage text lists only the implemented subset (`-klvz -p`); the host
  prints its full Apple option set.
- IPv4 TCP only (no -4/-6/-u/-U, no proxy, no bind interface options).
- Port ranges (`80-90`) and `-z` combined with `-l` are not handled.
