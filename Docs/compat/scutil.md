<!-- SPDX-License-Identifier: MPL-2.0 -->
# scutil - rolling subsystem compat notes

Tool: BSD/usr.sbin/configd/scutil.tproj. macOS host is the reference.

## Pinned so far (host-probed)

- B118: local option/usage errors of the HOST scutil: -h and -Z
  invalid option, --help full usage, --get/--set without an argument,
  --get NoSuchKey (usage, rc 64). Probe: tools/tests/B118-scutil-probe.sh,
  golden B118-scutil-golden.txt (two identical host runs).
- B120: host matrix beyond B118: --error 0/1/abc/missing, --set
  NoSuchPrefXYZ value, --get with a missing preference file, --allow-new-
  interfaces (value masked), --nc help, -r 127.0.0.1 (and the pair form),
  --dns/--proxy/--nwi with addresses, interface names and numbers masked
  (label skeleton only), interactive help and the in-memory d.*
  dictionary commands, and read-only dynamic-store error replies (show/
  get/notify/n.add/n.remove/add/remove/set with too few arguments, a
  bogus key, an empty list pattern). Nothing changes machine state.
  Probe: tools/tests/B120-scutil-probe.sh, golden
  B120-scutil-golden.txt (two identical host runs). Not gated, same
  reason as below.

## Known gaps (documented, not gated)

- The shipped /usr/sbin/scutil is the ravynOS-original SysApps/scutil
  (scutil.c), not the Apple scutil.tproj: it supports only --dns,
  --get/--set ComputerName|HostName|LocalHostName, --show and --list,
  prints its own shorter usage and exits 1 where the host exits 64.
  The B118 host matrix FAILs against it (BULKTEST r2), so it is not
  gated against the host.
- B121 gates what the shipped scutil does implement: no-argument usage,
  missing arguments for --get/--set/--show, bogus preferences, and
  --dns in both shipped shapes (a DNS configuration or "No DNS
  configuration available"). Probe: tools/tests/B121-scutil-probe.sh
  (property gate, no host twin; validated against the same scutil
  binary the image carries, sha cd97bb01). --list/--show output is not
  gated: it depends on whether configd is reachable.
- Dynamic-store values are machine state and are not pinned: --get
  HostName, the values inside --dns/--proxy/--nwi, and -r targets
  other than loopback.
- B123: re-checked; the host scutil still rejects --list/--show
  (`unrecognized option`, rc 64), so these shipped-tool extensions stay
  unpinnable and the guest answer still depends on configd.
- B122: --list/--show are shipped-tool extensions, not host options:
  the host scutil answers `unrecognized option` plus its full usage for
  both. On the host the shipped scutil --list prints `scutil: could not
  reach com.apple.SystemConfiguration.configd (...)` and --show demands
  an argument, so the configd paths cannot be host-pinned; the guest
  answer depends on whether configd runs there.
- B124: DNS/config display stays host-only: the shipped scutil is not
  the Apple tool, so --dns/--show/--get shapes can only be
  property-gated (B121) and --dns values depend on configd.
