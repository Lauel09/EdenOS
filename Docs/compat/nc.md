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
- B116: families, UDP, Unix sockets, ranges, CRLF, -z/-l, bind address.
  - `-z -l` (any transport): `nc: cannot use -z and -l`, rc 1.
  - `-4` forces AF_INET, `-6` AF_INET6 with AI_V4MAPPED (so `-6` to a
    v4 listener succeeds); last of -4/-6 wins; `-4 ::1` is a
    getaddrinfo error.
  - `-n` adds AI_NUMERICHOST: `-n localhost` is a getaddrinfo error,
    while service names still resolve for `-l`.
  - `-u`: SOCK_DGRAM; `-u -z` always reports success (`[udp/*]`) even
    with no listener; ranges print one line per port.
  - port ranges `lo-hi`: scan ascending, one message per port, rc 0 if
    any port succeeded; a reversed range scans nothing (rc 1, silent);
    bad syntax or endpoint outside 1..65535 is `port range not valid`.
  - success field is `[<proto>/<service>]` from getservbyport, `*` if
    unknown (e.g. `[tcp/tw-auth-key]` for 27999).
  - `-U`: Unix stream socket, `-U -l <path>` binds it (an existing
    path is "nc: Address already in use"), connect failures are silent.
  - `-c`: on each stdin write chunk whose last byte is LF, that LF is
    sent as CRLF (chunk size 4096, matching the host).
  - plain `-l` is v4 wildcard; `-l <addr> <port>` binds that address
    (v6 address works without -6). An AF_UNSPEC wildcard lands on `::`,
    which is v6-only on ravynOS (FreeBSD default) and refuses v4
    clients, while the host accepts them: nc forces AF_INET when no
    listen address is given.
  - Probe: tools/tests/B116-nc-probe.sh, golden B116-nc-golden.txt.

- B124: -p source port is resolved like the host (getaddrinfo service
  lookup: numeric 0..65535 or a service name; anything else is
  `nc: getaddrinfo: nodename nor servname provided, or not known`),
  `-p` with `-l` is `cannot use -p and -l`, `-k` without `-l` is
  `must use -l with -k`. Probe: tools/tests/B124-netcli-probe.sh nc,
  golden B124-nc-golden.txt (two identical host runs).
- B125: -d (do not read stdin) is accepted and turns the stdin side of
  the pump off; usage lists d. Probe: tools/tests/B125-netcli-probe.sh
  nc, golden B125-nc-golden.txt (two identical host runs).

## Probe design

- `gen` writes the host golden; `check` re-runs it and diffs. Every
  message, rc, stdout/stderr split is pinned; listener readiness polls
  discard their own output so timing never enters the golden. Listener
  data tests wait for the received bytes, not for the server process to
  exit (a busy guest can delay the copy past a process-exit check).

## Known gaps (documented, not gated)

- Usage text lists only the implemented subset; the host prints its
  full Apple option set, and the usage error paths/messages differ.
- Proxy (-x), -t, -o/-O hexdump, -K and the --apple-* socket options
  are not implemented. -X is validated but starts no proxy: without -x
  the host also connects directly.
- UDP data transfer and -U -z are not gated (both ends block without a
  peer reply); -p source-port edge cases are not gated.
- B123: -i/-w/-b/-X/-s are implemented and host-pinned. -i/-w parse
  with strtol and reject trailing junk or a negative int (the host's
  "interval/timeout cannot be negative" for both); -b validates with
  if_nametoindex ("bad interface name") and applies IP_BOUND_IF /
  IPV6_BOUND_IF; -X accepts only 4, 5 and connect ("unsupported proxy
  protocol"); -s resolves per target family with AI_ADDRCONFIG, binds
  silently on failure and is refused with -l ("cannot use -s and -l").
  Probe: tools/tests/B123-nc-probe.sh, golden B123-nc-golden.txt (two
  identical host runs, under 1s). The -i pump delay and -w connect/idle
  timeout are implemented but not golden-pinned (timing only).
