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
  gated until the Apple-faithful scutil is what ships.
- Dynamic-store values are machine state and are not pinned: --get
  HostName, the values inside --dns/--proxy/--nwi, and -r targets
  other than loopback.
