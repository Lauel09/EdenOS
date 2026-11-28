# `xpc_event_publisher_*` SPIs (sprint 10, D7-5)

Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: SDK `MacOSX15.5.sdk` and `MacOSX26.0.sdk` `usr/lib/system/libxpc.tbd`
(the 16 names only; no declarations in `usr/include/xpc/*` or `usr/include/os/*`);
Apple open-source repositories (no `libxpc` repository; the in-tree `xpc/*.h` and
`xpc_internal.h` have no event-publisher declarations); host `dyld_info -exports`
of `/usr/lib/system/libxpc.dylib`; host `dlsym` probes
`re/probes/D0-pub1.m` … `D0-pub3.m`; REA Ghidra 12.2 `inspect_native_api` on the
extracted `libxpc.dylib` (SHA-256
`d3faeb0100171467522912b01f4eb278023fd50616f11ad45233c95762ecfdae`). Contains no
Apple code, assembly or decompiler text.

Evidence: **E** = export/tbd listing, **R** = REA argument/return register
observation, **P** = host probe (dlsym call or Objective-C runtime inspection).

## 1. Object types

- All 16 names are exported by the host `libxpc.dylib` and listed in both SDK
  `.tbd` files (**E**).
- The object returned by `xpc_event_publisher_create` is an Objective-C object
  of class **`OS_xpc_event_publisher`** (class name obtained from
  `object_getClass` on the returned pointer; the class symbol is exported by
  libxpc) (**P, E**). No public C type declaration was found, so
  `xpc_event_publisher_t` should be treated as an opaque pointer.
- The event objects passed to `set_event`/`copy_event` are XPC objects
  (`xpc_object_t`); a dictionary created with `xpc_dictionary_create` was
  accepted by `set_event` (**P**).
- `INFO_NEEDED: Objective-C class of the subscription object and of the "event"
  value used by copy_event (sources tried: SDK headers, tbd, in-tree Apple OSS,
  host probes — create_subscription crashed for every argument shape tried).`

## 2. Signatures and returns

Widths and register classes come from REA; observed values come from the host
probes. "Block" means a pointer to an Objective-C block.

| Symbol | Arguments | Return | Evidence |
|---|---|---|---|
| `xpc_event_publisher_create` | `const char *name`, `dispatch_object_t queue` — 2 | publisher object (non-NULL for name `com.ravyn.d0.test` with a serial dispatch queue) | R, P |
| `xpc_event_publisher_activate` | publisher — 1 | void; returned normally on the host | R, P |
| `xpc_event_publisher_set_event` | publisher, event object, 64-bit value, `int`, `uint64_t *out` — 5 | 8-byte value: 1 for `(pub, dictionary, 0, 0, out)`; out buffer unchanged | R, P |
| `xpc_event_publisher_copy_event` | publisher, 64-bit value, `int` — 3 | pointer; NULL for a dictionary event and for a string `"event"` as argument 2 | R, P |
| `xpc_event_publisher_set_handler` | publisher, block — 2 | void | R, P |
| `xpc_event_publisher_set_error_handler` | publisher, block — 2 | void | R |
| `xpc_event_publisher_set_throttling` | publisher, `uint32_t` — 2 | void | R |
| `xpc_event_publisher_set_subscriber_keepalive` | publisher — 1 | void | R |
| `xpc_event_publisher_set_initial_load_completed_handler_4remoted` | publisher, block — 2 | void | R |
| `xpc_event_publisher_get_subscriber_asid` | publisher, 64-bit value — 2 | 64-bit register value: `0xffffffff` for argument 2 = 0 and 1 | R, P |
| `xpc_event_publisher_fire` | REA rendered 0 parameters; host calls with and without a publisher both trapped (see §3) | void per REA | R, P |
| `xpc_event_publisher_fire_barrier` | 3 × 64-bit — 3 | void | R, P |
| `xpc_event_publisher_fire_noboost` | REA rendered 0 parameters | void per REA | R |
| `xpc_event_publisher_fire_with_reply` | REA rendered 0 parameters | void per REA | R |
| `xpc_event_publisher_fire_with_reply_sync` | REA rendered 0 parameters | 8-byte register value | R |
| `xpc_event_publisher_create_subscription` | 5 × 64-bit, `int`, `long *out` — 6 | 8-byte register value | R, P |

`xpc_event_publisher_fire_barrier(publisher, 0, 0)` returned normally on an
activated publisher (**P**).

## 3. Observable call outcomes (host)

Each line is a separate observed check, run in a forked child unless noted
(**P**):

| Call | Outcome |
|---|---|
| `create("com.ravyn.d0.test", serial_queue)` | non-NULL, class `OS_xpc_event_publisher` |
| `activate(publisher)` | returns normally |
| `set_event(publisher, dictionary, 0, 0, out)` | returns 1; `out` unchanged |
| `set_event(publisher, dictionary, 1, 1, out)` | SIGSEGV |
| `copy_event(publisher, dictionary, 0)` and `copy_event(publisher, "event", 0)` | NULL |
| `get_subscriber_asid(publisher, 0 or 1)` | `0xffffffff` |
| `create_subscription(publisher, 0, 0, 0, 0 or 1, out)` | SIGSEGV |
| `fire()` or `fire(publisher)` on a publisher that was **not** activated | SIGTRAP |
| `fire(publisher)` on an **activated** publisher with a handler set | did not return within 300 s (the probe was terminated); no handler invocation was observed |
| `fire_barrier(publisher, 0, 0)` on an activated publisher | returns normally |

`errno` was 0 after the calls that returned, except where noted; no stable
error-code mapping was established.

## 4. Facts not settled

- `INFO_NEEDED: block signatures (argument count and widths) for the three handler setters (sources tried: SDK headers, tbd, in-tree Apple OSS, REA of the setter and internal block-invoke functions — the latter take only the block pointer; host probes with 0/1/2/3-parameter blocks were not invoked before fire blocked).`
- `INFO_NEEDED: meanings and valid values of arguments 3–5 of set_event and of the six arguments of create_subscription (sources tried: SDK headers, tbd, Apple OSS, host probes — 0/1 values trapped or left the out buffer unchanged).`
- `INFO_NEEDED: argument count for fire, fire_noboost, fire_with_reply and fire_with_reply_sync (sources tried: REA rendered zero parameters, host fire calls with a non-activated publisher trap and with an activated publisher block; no clean call completed). §6 (s12 E0 leg 2) adds REA register-use observations that narrow these counts.`
- `INFO_NEEDED: success/failure return values of create/activate for invalid inputs (sources tried: host probes with valid inputs only; no failure shape was found that returned cleanly). §7 (s12 E0 leg 2) narrows this: NULL pointers trap, an empty name succeeds.`

## 5. REA notes

REA supplied argument counts and register classes for all 16 exports. It
rendered zero parameters for four `fire*` functions, which conflicts with the
host observation that a publisher argument affects behaviour; those cases are
left as `INFO_NEEDED` rather than guessing. No other REA/host disagreement was
observed for the functions that completed cleanly.

## 6. s12 (E0) leg 2 — register use of the `fire*` entries

Clean-room note: this section adds REA instruction-level register-use facts
for the four entries whose default signatures rendered zero parameters.
Evidence: **R2** = REA Ghidra 12.2 `analyze_function` summaries and
`inspect_analysis_view` native-assembly pages on the extracted `libxpc.dylib`
(SHA-256 `d3faeb0100171467522912b01f4eb278023fd50616f11ad45233c95762ecfdae`);
raw material stays outside the repository. Only register use is reported: no
pseudocode, translated disassembly or control-flow description.

| Entry (address) | Registers touched before the call to `0x1801c9ba8` (`__xpc_event_publisher_fire_impl`) | What this settles |
|---|---|---|
| `xpc_event_publisher_fire` (`0x1801c9b9c`) | `x3` is overwritten with a string address; the three-instruction body then tail-branches to the impl. Caller `x0`–`x2` are neither read nor rewritten. | The recovered zero-parameter model is a default, not evidence of zero arguments; an implicit forwarding of `x0`–`x2` cannot be excluded. |
| `xpc_event_publisher_fire_noboost` (`0x1801c9d88`) | Same three-instruction form with a different string address in `x3`; tail-branches to the same impl. | Same caveat; no explicit argument is read. |
| `xpc_event_publisher_fire_with_reply` (`0x1801c9e20`) | Caller `x4` and `x3` are stored to the stack, `x3` is then set to the stack pointer, and the impl is called. | At least the first five argument registers (`x0`–`x4`) participate; `x3`/`x4` are consumed. |
| `xpc_event_publisher_fire_with_reply_sync` (`0x1801c9ea0`) | A stack structure is built, `x3` is set to the stack pointer, the impl is called; afterwards caller `w0` is tested (`cbnz w0`) and a value is returned in `x0`. | At least `x0` participates; the recovered zero-parameter model is contradicted for this entry. |

These are register-use observations, not a claim about the semantic names or
types of the arguments. Host calls still could not complete cleanly (§3), so
the meanings and exact argument counts stay `INFO_NEEDED`. No other libxpc
fact changed.

## 7. s12 (E0) leg 2 — create/activate with invalid inputs

Clean-room note: **P2** = host probe `re/probes/E0-xpc1.m`, output
`re/E0-xpc1.host.txt` (outside the repository), one case per fresh process,
calling the exported `xpc_event_publisher_create` and `activate` through
`dlsym`. No disassembly or private API.

| Inputs to `create` | Outcome (P2) |
|---|---|
| `name = NULL`, valid serial queue | process terminated (SIGSEGV, exit 139) |
| `name = ""`, valid serial queue | non-NULL publisher; `activate` returned normally |
| `name = "com.ravyn.e0.test"`, `queue = NULL` | SIGSEGV (exit 139) |
| invalid (non-NULL, unmapped) name pointer, valid queue | SIGSEGV (exit 139) |
| valid name and valid serial queue | non-NULL publisher; `activate` returned normally |

**Settled as observed:** an empty name is accepted and does not prevent
activation; NULL or unmapped pointers in the two argument positions trap
instead of returning an error value. No non-NULL failure return was observed,
so a defined error-code mapping stays `INFO_NEEDED` (sources now additionally
tried: four invalid-input cases in fresh processes).

### 8. `create_subscription` argument shapes (negative)

**P3** = host probe `re/probes/E0-xpc2.m`, output `re/E0-xpc2.host.txt`
(outside the repository), five one-case-per-process calls on an activated
publisher using the exported `xpc_dictionary_create` / `xpc_string_create`
objects for the second argument: dictionary, string, NULL out-pointer, and
two variant integer fields. Every case terminated with SIGSEGV (exit 139);
none returned a subscription object or an out value. The Objective-C class of
the subscription object and the meanings of arguments 2–6 therefore stay
`INFO_NEEDED` (sources now additionally tried: five object-valued argument
shapes in fresh processes). No class name or argument meaning was guessed.
