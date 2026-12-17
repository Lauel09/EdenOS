# libxpc - rolling breadth notes (CANON Phase 1)

- C332 (libxpc breadth 41): probe tools/tests/C332-probe.c = C320 corpus
  + 5 groups x 7 (mainq, listener, evtpub, replyq, desc), 423 cases, 35
  new lines; golden C332-probe.host.txt from two identical host runs;
  host-diff against the Eden dylib PASS 994 lines identical known=21.
- New C332 groups pinned: main-queue semantics (target-queue delivery of
  connection messages, reply handlers, peer connection events, ordering,
  the send barrier running on the target queue, cancel error, retarget);
  listener lifecycle (endpoint before/after activate compares equal,
  double activate and activate after cancel trap on the host, session
  exchange send/reply, incoming-session handler override, endpoint after
  cancel, cross-listener compare); event-publisher SPI (create with
  NULL/empty name, activate, set/copy event, subscriber asid, fire
  barrier, invalid-input traps) - stubbed in Eden; reply queues
  (per-reply-queue delivery, sync+async, nested reply,
  get_connection/get_remote_connection on a reply, expects-reply flag
  per send, reverse reply, double reply); descriptions (pointer, mach
  receive right, session pre/post activate, error objects, mixed
  dictionary, short/clean, string cache).
- Fixes (host-pinned, this lane): xpc_connection.c
  xpc_connection_send_barrier runs the barrier on the connection's target
  queue after the send queue drains it (was the send queue); xpc_misc.c
  xpc_copy_description prints the host detail for pointers, mach receive
  rights and string caches.
- Known: the event publisher SPI is entirely stubbed in Eden
  (EDEN_UNIMPL_LOG, returns 0), so evtpub 1/3/5/7 diverge from the host by
  design; the host traps on create(NULL) and on set_event with an invalid
  flag. Known-line set 21 = the C320 17 + these 4 evtpub lines.
- Gate: ../fleet/test-requests/C332.md (warm) PASS r1
  (../fleet/test-results/C332.md): C332-DIFF pass=994 known=21; libxpc
  5a4d98d0 + probe/golden/runner promoted to build/sysroot-arm64 under
  coord/buildlock.
- Earlier: C314, libxpc breadth 39 (2026-12-17). Probe
  tools/tests/C314-probe.c = C308 probe + 11 groups, 409 cases (91 C314
  lines); golden tools/tests/C314-probe.host.txt from two identical host
  runs; host-diff PASS 895 lines identical known=17; guest gate req-run
  r1 PASS warm 776 known=17 (../fleet/test-results/C314.md); libxpc fix
  (tq-order 7): a cancel drops queued non-error messages, error events
  still deliver; libxpc 28bf9d5c promoted to build/sysroot-arm64 under
  coord/buildlock.
- New C314 groups pinned: connection peer lookups (pid/euid/egid/name/
  asid/audit token/invalidation reason, dead-connection getters); target
  queue and event-handler ordering under cancel/resume; low/high water
  marks and send/receive limits (1 and 8 MiB data, 5000 entries, fds,
  inline edges); scalar wire serialization (int64/uint64 min-max, double
  bit patterns incl. -0/NaN/Inf, bool, date, uuid, data edges); the
  xpc_copy/xpc_equal identity matrix over all types; plist XML and binary
  roundtrips (NaN/Inf, int overflow, bad data, CDATA, fd/shmem/endpoint,
  cache); pipe and message edges (xpc_pipe_routine_reply, mach-send
  receivers); activity (state, criteria copy/set, percentage, defer,
  completion, unregister); xpc_strerror 0..200; receive-with-reply
  edges; xpc_bundle/xpc_service/xpc_session corners.
- Known-line set 17: C308's 12 plus C314 bundle-service 2/3 (lookup
  code), bundle-service 4 (host SIGSEGV on a NULL mach name) and
  copy-equal 1b (primitives: the host interns, Eden allocates).
- Earlier: C308, libxpc breadth 38 (2026-12-17). Probe
  tools/tests/C308-probe.c = C302 probe + 10 groups, 398 cases; golden
  tools/tests/C308-probe.host.txt from two identical host runs; host-diff
  PASS 776 case lines identical known=12; guest gate req-run PASS warm 776
  known=12 (../fleet/test-results/C308.md; r1 first FAIL on a racy
  audit-token read, fixed in the probe). No libxpc fix this round: the
  dylib is the same source as C302's promoted 4047fad7.
- New C308 groups pinned: RTLD_DEFAULT public (172 names) and SPI (34)
  symbol sets (the only export difference is Eden's extra
  xpc_mach_send_extract_right); dictionary mutation (overwrite under
  another type, null object value, embedded-NUL key, fd object ownership);
  array mutation (set_value at 0/3 on an empty array traps on the host;
  append/set/null/pointer; per-getter trap matrix); data/shmem ownership (a
  mapping survives the shmem object's release and stays writable;
  dispatch_data ownership; xpc_data_get_bytes offset/len edges); connection
  state after cancel (resume traps on the host, suspend/activate/
  set-target-queue/set-event-handler/endpoint-create do not; send and a
  sync reply give CONNECTION_INVALID; getters zero); reply ordering (5
  pipelined replies in order, nested reply, a pending reply becomes
  CONNECTION_INVALID on cancel); endpoint array/dictionary wire round trip
  (compare 0, equal); embedded-NUL format/string/key corners; audit token
  and entitlement queries after a handshake; error descriptions (copy is
  equal-hash but not equal).
- Known-line set 12: the 10 still-differing C302-era known lines (the
  launchd-context lookup code, the C282/C290/C297 unsafe-input trap
  families, the C302 sentinel-hash, wire-strnul, send-err2 and copy-sent
  corners) plus the C308 export-set line and the host's
  resume-after-cancel trap.
- Earlier: C302, libxpc breadth 37 (2026-12-17). Probe
  tools/tests/C302-probe.c = C297 probe + 9 groups, 388 cases, 776 lines;
  golden tools/tests/C302-probe.host.txt from two identical host runs;
  host-diff PASS 776 case lines identical known=11; guest gate req-run
  PASS warm 776 known=11 (../fleet/test-results/C302.md); libxpc 4047fad7
  promoted to build/sysroot-arm64 under coord/buildlock.
- Guest note: C302-guest-run.sh compares the probe's stdout only, like
  the host golden; r1 merged stderr and the kernel [EDEN-FATAL] text
  interleaved with the probe lines.
- New C302 groups pinned: type sentinels (xpc_copy identity for
  null/bool/int64/uint64/double/date/uuid, NULL for endpoint/fd/shmem, the
  host's SIGSEGV/SIGABRT/SIGTRAP set for data/string/array/dict/error/
  connection, xpc_hash of a sentinel faults, string length on a type);
  embedded-NUL string over the wire; connection audit token,
  invalidation reason and entitlement lookup before/after cancel; send
  after cancel; reply/cancel handler ordering; shmem fd ownership;
  endpoint round trip.
- Fix (host-pinned, this lane): xpc_type.c xpc_copy returns a type
  sentinel unchanged (it was read as a struct xpc_object and returned
  NULL) and NULL for the endpoint/fd/shmem sentinels.
- Known-line set 11: as C297 (6) plus the C302 sentinel-hash, wire-strnul,
  send-err2 signal and copy-sent trap families.
- Earlier: C297, libxpc breadth 36 (2026-12-17). Probe
  tools/tests/C297-probe.c = C290 probe + 6 groups, 379 cases, 776 lines;
  golden tools/tests/C297-probe.host.txt from two identical host runs;
  host-diff PASS 776 case lines identical known=6; guest gate req-run r1
  PASS warm 776 known=6 (../fleet/test-results/C297.md); libxpc 24ecde82
  promoted to build/sysroot-arm64 under coord/buildlock.
- New C297 groups pinned: the conversion matrix (a bool/int64/uint64/
  double/date/uuid value through every typed getter, incl. nan and
  signed/unsigned edges); string getters with an embedded NUL keep the
  full formatted length (xpc_string_create_with_format and
  _and_arguments, and a dictionary value); data/shmem fd ownership
  survives the source object's release (same inode, OWN disposition);
  dictionary duplicate key keeps the last, self-insert into an array and
  a dictionary; a connection's target queue changed before and after
  resume; session cancel handler set twice, after cancel and NULL in a
  child.
- Fix (host-pinned, this lane): xpc_type.c
  xpc_string_create_with_format[_and_arguments] use the vasprintf return
  length instead of strlen (the host keeps 3/2/5 for embedded-NUL
  formats, Eden kept 1/0/1).
- Known-line set 6: 1 launchd-context lookup code (C201 rich-err), the 3
  C282 unsafe-input trap families, the C290 mut2 trap family and C297
  sess-cancel2 (the host asserts on setting a session cancel handler
  after cancel, Eden accepts it).
- Earlier: C290, libxpc breadth 35 (2026-12-17). Probe
  tools/tests/C290-probe.c = C282 probe + 8 groups, 373 cases, 795 lines;
  golden tools/tests/C290-probe.host.txt from two identical host runs;
  host-diff PASS 759 case lines identical known=5; guest gate req-run r1
  PASS warm 759 known=5 (../fleet/test-results/C290.md); libxpc 9f28d6f9
  promoted to build/sysroot-arm64 under coord/buildlock.
- New C290 groups pinned: a dictionary wire matrix over a connection
  (bool/int64/uint64/double/date/uuid/data/string/null/array/dict/fd/mach
  send/shmem/endpoint survive with count, fd dup, shmem length, mach-send
  type); large-object handling (1 MiB string/data/dict value/shmem, a
  2000-element array, a 501-key dictionary, 64 fd dup/release cycles);
  description text for the remaining kinds (bool, int64, uint64, double,
  date, uuid, data, string incl. cache/length, null, array, dict, nested,
  error, fd, shmem, endpoint) and an activity; error text (xpc_strerror
  0..5, 9, 12, 22, 32, 61, 100..105, 166..170, 200, 255, 256, 500, 1000,
  4097, 65535 and error descriptions 0..2); plist-more3 (XML doctype,
  duplicate keys, entities, whitespace root, self-closing data,
  true-content, empty key, deep nesting, declaration after comment;
  binary plist real8/date/negative int/data/root bools/array/dict-int/uid/
  null/str/int2/int4/offset2/bad ref/top out-of-bounds/fill-before); the
  activity lifecycle (register, unregister, re-register: 3 check-ins,
  identifier, queue label, defer, completion status, set_state 6 and
  negative, set criteria, description); message ordering on one
  connection (barrier semaphore, deterministic a,b,m,c) and
  mutation-during-apply (same-key set, remove, apply_f append, set-next,
  set-far).
- Fixes (host-pinned, this lane): xpc_misc.c xpc_copy_description prints
  `<activity: ADDR>: <identifier>` for XPC_TYPE_ACTIVITY; c3_impl.c
  xpc_array_apply_f snapshots the count at entry (an appending applier no
  longer loops) and still returns false (the host ignores the applier's
  bool).
- Known-line set unchanged at 5: 1 launchd-context lookup code (C201
  rich-err), the 3 C282 unsafe-input trap families and the C290 mut2
  trap family (the host asserts on mutation during apply, Eden returns an
  error or succeeds).
- Earlier: C282, libxpc breadth 34 (2026-12-17). Probe
  tools/tests/C282-probe.c = C274 probe + 9 groups, 365 cases; golden
  tools/tests/C282-probe.host.txt from two identical host runs; host-diff
  695 lines identical except the three trap-family lines in "Not pinned";
  guest gate req-run r1 PASS warm 695 known=5 (../fleet/test-results/C282.md;
  known = the 3 trap-family lines + the 2 launchd-context lookup-error-code
  lines); libxpc f8dad70a promoted to build/sysroot-arm64 under
  coord/buildlock.
- New C282 groups pinned: serialization rejects zero/0xff/xpc!-header/short
  text/NULL+len without touching the error out-param; a dictionary
  roundtrip over a connection carries fd/shmem/mach send/endpoint, a
  non-UTF-8 key and an empty array; plist XML edges and binary plist
  uid/set/fill/dup-ref/bad-ref/zero-refs/ext-str/real32/int16 payloads;
  activity CHECK_IN corners (criteria NULL, set_state CONTINUE/DONE/
  CONTINUE); copy of bool/null keeps equality and copy of a mach recv
  value returns the same object; description text for 16 kinds and 4
  connection variants (name, listener, pid/euid/egid/asid); shmem length/
  map page rounding; fd dup edges.
- Fixes (host-pinned, this lane): xpc_misc.c xpc_copy_description prints
  the host detail for mach send rights ({ name, right = send, urefs }),
  connections ({ name, listener, pid, euid, egid, asid }), shmem (N bytes
  (P pages)) and endpoints (<endpoint>); xpc_array.c xpc_array_apply
  snapshots the count at entry (an appending applier looped forever; the
  host asserts on any mutation).
- Not pinned (C282): NULL args to xpc_pipe_create/xpc_pipe_routine/
  xpc_pipe_routine_reply/xpc_connection_send_message/set_event_handler and
  mutation during apply trap (SIGTRAP/SIGSEGV) on the host but return an
  error or succeed in Eden; xpc_shmem_create traps on an unaligned region
  on the host (Eden accepts); a never-activated connection traps on
  release on the host.
- Earlier: C274, libxpc breadth 33 (2026-12-17). Probe
  tools/tests/C274-probe.c = C269 probe + 6 groups (type-globals,
  error-globals, const-keys, dup-matrix, activity-edges, conn-activate),
  354 cases; golden tools/tests/C274-probe.host.txt from two identical host
  runs; host-diff PASS 657 lines identical; libxpc f97d3a52.
- New C274 groups pinned: public xpc_type_* globals (names and identity with
  created objects); XPC_ERROR_CONNECTION_INVALID/INTERRUPTED/
  TERMINATION_IMMINENT (count 1, XPCErrorDescription string, xpc_copy gives
  a not-equal but equal-hash dictionary, cross-equality 0, immortal after
  release); XPC_ERROR_KEY_DESCRIPTION "XPCErrorDescription" and
  XPC_EVENT_KEY_NAME "XPCEventName" are data; duplication matrix
  (xpc_copy shares primitives/mach_send/endpoint, copies array/dict/fd/
  shmem, NULL for connection; a copy hashes equal to the original);
  activity edges (XPC_TYPE_ACTIVITY identity, CHECK_IN criteria NULL,
  set_state 99 and DONE both 0, unregister twice); connection activation
  (activate twice, activate after cancel, suspend+activate+resume, cancel
  twice + getters).
- Fix (host-pinned, this lane): xpc_globals.c defines __xpc_event_key_name
  as the data "XPCEventName" (was a function stub in c3_stubs.c; the host
  exports data, so reading XPC_EVENT_KEY_NAME as a string crashed).
- Not pinned (C274): xpc_copy_domain, xpc_user_sessions_*,
  xpc_get_service_name_from_pid, xpc_copy_event/set_event_state have no
  header in the SDK (INFO_NEEDED: exact prototypes); xpc_activity_should_be_
  data_budgeted traps on the host for a CHECK_IN activity; releasing a
  never-activated connection traps on the host; _xpc_data_set_value with a
  longer buffer corrupts the host heap and xpc_string_create_no_copy objects
  abort on release there; SPI type globals are not exported at runtime by
  the host (their names cannot be host-pinned); xpc_main and
  xpc_debugger_api_misuse_info (not exported by the host SDK).
- Earlier: C269, libxpc breadth 32 (2026-12-17). Probe
  tools/tests/C269-probe.c = C260 probe + 6 groups (strerror, entitlements,
  pipe-ports, endpoint-client, plist-more, ser-invalid); golden
  tools/tests/C269-probe.host.txt from two identical host runs; host
  differential against the Eden dylib PASS 615 lines identical; guest gate
  req-run PASS 615 known=2 (../fleet/test-results/C269.md; both known lines
  are the launchd-context lookup-error-code excuse, C207 conn-getters and
  session-create-invalid); libxpc bd205c8b promoted to build/sysroot-arm64
  under coord/buildlock after the PASS.
- New C269 groups pinned: xpc_strerror launchd table 107..164 (107
  "Malformed bundle", 141 "Reentrancy avoided", 164 "Unknown error") with
  the strerror fallback elsewhere; xpc_copy_entitlement_for_token NULL for
  a zero token and an unsigned peer token, xpc_copy_entitlements_for_pid
  NULL for self/-1/unknown pid; xpc_pipe_create_from_port NULL for a
  receive-only or dead port name (MACH_PORT_NULL and a send right still
  yield a pipe), xpc_pipe_routine_reply(dict) EPIPE; an endpoint made from
  a client peer is non-NULL, copies equal and round-trips over the wire to
  a connection with pid 0 and no name; plist XML edges (hex integer -> 0,
  int64 clamp on overflow, nan/inf reals, bad date -> nil, unpadded/spaced
  base64, key without value -> nil, string whitespace kept, last root
  wins, entity edges; printed under the inherited C260 prefix);
  xpc_create_from_serialization rejects garbage, empty, NULL and short
  text without touching the error out-param.
- Fixes (host-pinned, this lane): xpc_misc.c xpc_strerror implements the
  launchd error table for 107..164; xpc_copy_entitlement_for_token returns
  NULL (was always bool true); xpc_pipe.c xpc_pipe_create_from_port checks
  the port right (send right or MACH_PORT_NULL).
- Not pinned (C269): xpc_pipe_routine with a NULL pipe/msg,
  xpc_pipe_routine_reply(NULL) and xpc_pipe_create(NULL) trap on the host
  (Eden returns EINVAL/EPIPE/NULL); endpoint compare between a client and
  its listener (host 0, Eden 1: the endpoints wrap different ports);
  xpc_call_wakeup and xpc_debugger_api_misuse_info are not exported by the
  host SDK/dylib.
- Earlier: C260, libxpc breadth 31 (2026-12-17). Probe
  tools/tests/C260-probe.c = C253 probe + 8 groups (plist-xml,
  plist-types, plist-binary, plist-cache, string-cache, endpoint-4sim,
  pipe-edges, obj-edges); golden from two identical host runs; host
  differential PASS 524 lines identical; guest gate PASS 524 known=1
  (BULKTEST2 and BULKTEST3, warm baseline), libxpc.dylib 69dddd91
  promoted to build/sysroot-arm64.
- C260 groups: plist XML parser edges (DOCTYPE stops at the
  first '>', processing instructions only in the prolog, CDATA refused
  in <key>, attributes refused on scalar tags but accepted on
  plist/array/dict, >2 base64 pad chars yield empty data); plist value
  types (integer real bool date data string uid array dict null);
  binary plist round-trips and refs; plist cache reuse; string-cache
  semantics (get_name returns the cached name for any index);
  xpc_endpoint_create_mach_port_4sim (traps on MACH_PORT_NULL, wraps
  the port without taking ownership); pipe edges (mach_msg failure
  returns EIO and leaves out params untouched); object edges
  (copy/set/get on XPC_TYPE_ERROR and global objects).
- Fixes (host-pinned, this lane): xpc_plist.c XML parser edges above;
  c3_impl.c string cache keeps its name; xpc_endpoint_create_mach_port_4sim
  implemented (stub removed from c3_stubs.c); xpc_pipe.c mach_msg failure
  returns EIO without touching out params.
- Earlier: C253, libxpc breadth 30 (2026-12-16). Probe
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
- C320 (libxpc breadth 40): probe tools/tests/C320-probe.c = C314 corpus
  + 9 groups x 7 (apply/copy_matching, copy_description, serialization
  round trips fd/shmem/endpoint/uint64 edges, send barriers, activate/
  suspend/cancel order, activity criteria, event stream, pipe, error/
  strerror), 418 cases, golden C320-probe.host.txt, host run identical
  twice.
- Fix (host-pinned): _XPC_EXPECTS_REPLY is set per send inside the send
  block, so two sends of one message object each get their own reply
  port (host: both replies arrive; before: the second was lost).
- Probe notes: dictionary descriptions compare with sibling entries
  sorted (hash order is unspecified); the suspended-connection barrier
  and cancel cases are timing-dependent on the host, so the probe pins
  barrier-on-canceled-connection and cancel-from-error-handler instead;
  the activity child registers/unregisters its own activity (using the
  parent's activity object after fork crashes the host intermittently);
  C199 dq-two holds its clients until both messages arrive; tq-order 7
  prints only w and dicts>0 (the error count/kind after cancel races).
- Known divergences for the new cases: the host traps on double pipe
  invalidation, a NULL pipe name and sync send after cancel; Eden
  returns an error or survives.
- Open finding (not fixed): a client released right after its send can
  lose the first deferred message on Eden (~1/15); the host delivers
  20/20. The peer is torn down by the client's dead-name before the
  listener handler resumes it, dropping its deferred events.
- Earlier per-lane detail: Docs/compat/C231.md, C237.md (predecessors
  C148..C221 are named there).

