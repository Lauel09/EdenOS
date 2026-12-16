# libxpc - rolling breadth notes (CANON Phase 1)

- Latest: C240, libxpc breadth 28 (2026-12-16). Probe
  tools/tests/C240-probe.c = C237 probe + 34 C240 groups (303 cases);
  golden tools/tests/C240-probe.host.txt from two identical host runs;
  host differential against the Eden dylib PASS 336/336 lines; warm
  guest BULKTEST PASS (336 lines, 3 known lookup-code lines) and
  promoted.
- Guest note: the kernel prints `[EDEN-FATAL] signal=... addr=...` to a
  trapping child's stderr, sometimes mid-line; C240-guest-run.sh strips
  the marker anywhere and rejoins the line.
- New C240 groups pinned: data/uuid/date edge args (NULL/0 create, get
  bytes edges, dispatch_data, uuid equal/hash/copy, date extremes, date
  from current); serializer round-trip (empty/long/odd keys, 64 KiB
  string, typed wire preservation, INT64_MIN/UINT64_MAX/date -1/0.1/
  data NULs, invalid UTF-8, wrong-type getters, empty containers, uuid
  zero); error globals; reply on a non-reply; peer connection getters;
  cancel reason; array set/append NULL; bool normalization; primitive
  copy identity; apply/typed-getter out-of-range and wrong-type trap
  matrix (signals pinned).
- Fixes (host-pinned, this lane): xpc_array_get_value traps for
  index >= count (Apple assert; all typed array getters route through
  it); xpc_array_apply traps for NULL/non-array;
  xpc_dictionary_apply traps for NULL/non-dictionary (was a segfault)
  and accepts error objects like Apple.
- Deliberately not pinned: xpc_data_create(NULL, n>0) host segfaults
  while Eden returns len n with a NULL bytes pointer;
  xpc_dictionary_set_string(key, NULL) host segfaults while Eden
  removes the key; xpc_pipe_create_from_port(MACH_PORT_NULL) type name
  is "pipe" on the host but Eden's pipe is a dictionary object;
  serializer depth rejection (host truncates past ~512 containers).
- Earlier per-lane detail: Docs/compat/C231.md, C237.md (predecessors
  C148..C221 are named there).
