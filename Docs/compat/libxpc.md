# libxpc - rolling breadth notes (CANON Phase 1)

- Latest: C244, libxpc breadth 29 (2026-12-16). Probe
  tools/tests/C244-probe.c = C240 probe + 18 groups (321 cases); golden
  tools/tests/C244-probe.host.txt from two identical host runs; host
  differential against the Eden dylib PASS 367 lines.
- Round 2 (C244b) groups pinned: pointer family (array append/replace,
  dictionary slot, copy identity, hash/equal, getter traps), fd dup edges
  and traps, expects-reply/connection wire round-trip, data bytes
  ptr+length edges, clean/short description needles, string/uuid getters,
  dictionary overwrite of one key 100 times.
- New C244 groups pinned: array/dictionary set trap matrices; collection
  create edges (duplicate/empty keys, NULL element); dictionary
  getter matrix; hash/equal/copy relation matrix; wire echo metadata
  (received object equals/copies/hashes like the local original); XML
  plist parse and invalid forms; type-name matrix for every object kind
  incl. mach send/receive; mach send right get/copy; date absolute
  conversions; connection entitlement getters.
- Fixes (host-pinned, this lane): xpc_dictionary_set_value traps on a
  non-dictionary (Apple assert; was a segfault); xpc_date_create_absolute
  and xpc_date_get_value_absolute use the Unix epoch (978307200 s offset)
  like the host; xpc_array_set_pointer creates a pointer object and goes
  through xpc_array_set_value (XPC_ARRAY_APPEND appends; the old in-place
  slot mutation no-oped then trapped in the getter).
- Deliberately not pinned (C244): mutation during xpc_array_apply /
  xpc_dictionary_apply (host asserts, Eden permits);
  xpc_array_create(NULL, n>0) and xpc_dictionary_create with NULL
  keys/values (host crashes; Eden tolerates or crashes differently);
  NULL key to dictionary get/set and NULL connection to
  xpc_connection_copy_entitlement_value (host crashes; not a contract
  worth matching); xpc_copy_description full text (embeds addresses and
  internal layout; needle checks only).
- Guest note: the kernel prints `[EDEN-FATAL] signal=... addr=...` to a
  trapping child's stderr, sometimes mid-line; C244-guest-run.sh (same
  logic as C240's) strips the marker anywhere and rejoins the line.
- Earlier per-lane detail: Docs/compat/C231.md, C237.md (predecessors
  C148..C221 are named there).
