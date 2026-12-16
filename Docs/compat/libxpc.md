# libxpc - rolling breadth notes (CANON Phase 1)

- Latest: C253, libxpc breadth 30 (2026-12-16). Probe
  tools/tests/C253-probe.c = C244 probe + 13 groups (334 cases); golden
  tools/tests/C253-probe.host.txt from two identical host runs; host
  differential against the Eden dylib PASS 390 lines identical.
- New C253 groups pinned: format-string dictionary grammar
  (xpc_create_with_format / xpc_create_reply_with_format: bare values,
  %value/%string/%int64/%lld, nesting, duplicate keys keep the last,
  trailing text ignored, trap matrix incl. the NULL-format crash, reply
  local/wire); mach send disposition COPY_SEND mints a right, MOVE_SEND
  takes ownership (one right dropped on release); send-once second
  extract traps; array copy mach send out-of-range traps; readonly shmem
  maps read-only (write faults, page-rounded length); basic-description
  needles; all four inspect_* descriptions NULL; apply_f ignores the
  applier's bool (visits all, returns false); data inline max 0;
  connection bundle id NULL, xpc_is_xpcservice false; transaction exit
  clean exits 0.
- Fixes (host-pinned, this lane): xpc_create_with_format implements the
  dictionary grammar (was a vasprintf string); %value is not released
  after being set (the caller keeps its reference; created values are
  released); unknown % conversions and a NULL format match the host
  (trap / crash); xpc_mach_send_create_with_disposition honours
  COPY_SEND vs MOVE_SEND; xpc_mach_send_once_extract_right traps on a
  second extract; xpc_array_copy_mach_send traps out of range;
  xpc_array_set_mach_send accepts XPC_ARRAY_APPEND;
  xpc_shmem_create_readonly maps VM_PROT_READ.
- Probe note: the C207 endpoint-dead-listener line now prints the union
  of CONNECTION_INVALID/CONNECTION_INTERRUPTED (the two race with the
  dead listener's teardown), so only "one of the dead-connection
  errors" is pinned. Probe change, not an OS change.
- Deliberately not pinned (C244): mutation during xpc_array_apply /
  xpc_dictionary_apply (host asserts, Eden permits);
  xpc_array_create(NULL, n>0) and xpc_dictionary_create with NULL
  keys/values (host crashes; Eden tolerates or crashes differently);
  NULL key to dictionary get/set and NULL connection to
  xpc_connection_copy_entitlement_value (host crashes; not a contract
  worth matching); xpc_copy_description full text (embeds addresses and
  internal layout; needle checks only).
- Guest note: the kernel prints `[EDEN-FATAL] signal=... addr=...` to a
  trapping child's stderr, sometimes mid-line; C253-guest-run.sh (same
  logic as C240/C244's) strips the marker anywhere and rejoins the line.
- Earlier per-lane detail: Docs/compat/C231.md, C237.md (predecessors
  C148..C221 are named there).

