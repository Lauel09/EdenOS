# Responsibility SPIs (sprint 10)

Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: macOS 26.0 (25A354) SDK `MacOSX.sdk` headers and `.tbd` files (no public
header declares these SPIs); export listing of host `/usr/lib/system/libquarantine.dylib`
(`dyld_info -exports`); Apple open-source caller
`Frameworks/Security/OSX/sec/SharedWebCredential/swcagent.m` (5-argument call);
host `dlsym` probes `re/probes/D0-resp1.c` … `D0-resp5.c` (outputs observed on the
host, per check); REA Ghidra 12.2 analysis of the extracted `libquarantine.dylib`
(SHA-256 `58b4dc07a0e303208ab8b27daa1903b12c559a83c0480a33e89cbd491f6cc02a`).
Contains no Apple code, assembly, decompiler text or internal control flow.

Evidence: **H** = SDK/public header or Apple open-source caller, **P** = host probe,
**R** = REA signature/register/field-offset observation, **E** = export listing.

## 1. Binary and exports

The responsibility entry points are exported by `/usr/lib/system/libquarantine.dylib`,
not by a public SDK header. Host `dyld_info -exports` lists, among others,
`responsibility_get_responsible_for_pid`, `responsibility_get_pid_responsible_for_pid`,
`responsibility_get_uniqueid_responsible_for_pid`,
`responsibility_get_attribution_for_audittoken`,
`responsibility_get_responsible_audit_token_for_audit_token`,
`responsibility_identity_release` and the `responsibility_identity_get_*` accessors
(**E**). SDK header search found no declaration of any of them (**H**).

## 2. Signatures and returns

Argument types below are the widths/register classes established by the probes and
REA; pointer pointee names are descriptive, not claimed Apple type names.

| Symbol | Arguments (in order) | Return | Evidence |
|---|---|---|---|
| `responsibility_get_responsible_for_pid` | `int pid`, `uint32_t *out_responsible_pid`, `uint64_t *out_uniqueid`, `size_t *in_out_path_len`, `char *out_path` — 5 arguments | 0 on success, -1 on failure (observed in the 32-bit return register; REA renders 8-byte register storage) | H (5-arg Apple OSS caller), P, R |
| `responsibility_get_pid_responsible_for_pid` | `int pid` — 1 argument; the second-register value is not written by the function | `int`/32-bit: responsible PID on success, -1 on failure | P, R |
| `responsibility_get_uniqueid_responsible_for_pid` | `int pid` — 1 argument | 64-bit unique ID on success (equal to the PID 898/29676 in the probes), -1 on failure | P, R |
| `responsibility_get_attribution_for_audittoken` | `audit_token_t *in_token` (32 bytes), `int option` — 2 arguments; only `option == 0` succeeded | pointer to attribution data on success; NULL on failure | P, R |
| `responsibility_get_responsible_audit_token_for_audit_token` | `audit_token_t *in_token`, `audit_token_t *out_responsible_token` — 2 arguments; writes all 32 bytes | 0 on success, -1 on failure | P (REA rendered only 1 parameter; see §5) |
| `responsibility_identity_release` | `void *identity` — 1 argument | no observable value (NULL argument returns harmlessly) | P, R |

`responsibility_get_responsible_for_pid` writes the responsible PID as a 32-bit
word through argument 2, an 8-byte value whose low 32 bits are that PID through
argument 3, the path length (68 bytes for
`/System/Applications/Utilities/Terminal.app/Contents/MacOS/Terminal`) through
argument 4, and the NUL-terminated path through argument 5 (**P**). With a zero
length input the call returns -1 with `errno` 34 (ERANGE) (**P**).

## 3. Error values for an unentitled caller

All values below were observed on the host from a process with no responsibility
entitlement (**P**):

| Call | Result |
|---|---|
| `responsibility_get_responsible_for_pid(1, …)` (foreign system process) | -1, `errno` = 1 (EPERM); output buffers unchanged |
| `responsibility_get_responsible_for_pid(-1, …)` | -1, `errno` = 3 (ESRCH) |
| `responsibility_get_pid_responsible_for_pid(1)` | -1, `errno` = 1 (EPERM) |
| `responsibility_get_uniqueid_responsible_for_pid(1)` | -1, `errno` = 1 (EPERM) |
| `responsibility_get_responsible_audit_token_for_audit_token(zero_token, out)` | -1, `errno` = 1 (EPERM) |
| `responsibility_get_attribution_for_audittoken(valid_self_token, 1..3)` | NULL, `errno` = 22 (EINVAL); `option == 0` succeeds |
| `responsibility_get_responsible_audit_token_for_audit_token(self_token, out_in_wrong_register)` | -1, `errno` = 14 (EFAULT) |

A valid self audit token was obtained from the kernel audit trailer of a Mach
message sent to a self-owned port; the token's PID word (index 5) matched the
host PID. With that token, `responsibility_get_responsible_audit_token_for_audit_token`
wrote a 32-byte token whose PID word was the *responsible* process PID (898) (**P**).

## 4. `responsibility_identity_t` object layout

Offsets are byte offsets from the object pointer. Every row was established twice:
from the field read by the corresponding accessor in REA and from a host probe
that passed a synthetic 128-byte object whose word at offset *k* held the value
`0x1000+k` and compared each returned value with that marker (**R, P**).

| Offset | Width | Accessor / meaning | Evidence |
|---|---|---|---|
| `0x10` | 8 | `responsibility_identity_get_binary_path` → pointer | R, P |
| `0x18` | 8 | `responsibility_identity_get_hosted_path` → pointer | R, P |
| `0x20` | 8 | `responsibility_identity_get_hosted_team_id` → pointer | R, P |
| `0x28` | 8 | `responsibility_identity_get_binary_signing_id` → pointer | R, P |
| `0x30` | 8 | `responsibility_identity_get_binary_team_id` → pointer | R, P |
| `0x38` | 8 | `responsibility_identity_get_binary_entitlement_data` return → pointer | R, P |
| `0x40` | 8 | `responsibility_identity_get_persistent_identifier`; returned only when the accessor's `int` argument is 0, otherwise 0 | R, P |
| `0x48` | 8 | `responsibility_identity_get_binary_offset` | R, P |
| `0x50` | 8 | entitlement-data length, written through the second argument of `responsibility_identity_get_binary_entitlement_data` when it is non-NULL | R, P |
| `0x58` | 8 | `responsibility_identity_get_csflags` | R, P |
| `0x68` | 4 | `responsibility_identity_get_binary_is_platform` returns bit 0 | R, P |
| `0x74` | 4 | `responsibility_identity_get_platform` | R, P |
| `0x78` | 4 | `responsibility_identity_get_sdk` | R, P |
| `0x7c` | 1 | byte flag tested by `responsibility_identity_open_binary_fd`; when bit 0 is clear the accessor returns an observed errno of 45 (ENOTSUP) | R |

`responsibility_identity_get_user_uuid` is a stub: it performs no field access
and returns the object pointer it was given (**R, P**). The accessors that return
pointers at `0x10`–`0x30` do not copy data; a caller that keeps the result must
keep the identity object alive (**R**). No allocation entry point or total object
size was observed from an unentitled caller.

The pointer returned by `responsibility_get_attribution_for_audittoken(token, 0)`
was **not** a `responsibility_identity_t`: 128 readable bytes at that address were
all zero and every identity accessor returned zero on it (**P**). It is not an
identity object and must not be passed to `responsibility_identity_release`
(that call trapped in the host probe) (**P**).

## 5. Facts not settled

- `INFO_NEEDED: total allocation size of a responsibility_identity_t object (sources tried: SDK headers and tbd, Apple OSS callers, host probes D0-resp1..5, REA accessor field reads — no allocator call observed from an unentitled process).`
- `INFO_NEEDED: meaning of the non-zero values of the option argument of responsibility_get_attribution_for_audittoken (sources tried: SDK headers, Apple OSS callers, host probe D0-resp3 — only 0 succeeds, 1..3 give EINVAL).`
- `INFO_NEEDED: names/meanings of identity fields at 0x00, 0x08, 0x60 and 0x70 (sources tried: SDK headers, Apple OSS callers, REA accessor reads — accessed only by internal code, not by any public accessor).`

## 6. REA notes

REA rendered `_responsibility_get_responsible_audit_token_for_audit_token` as
having one pointer parameter and no return, while the host probe proves a second
out-pointer argument and a 0/-1 integer return; the two-argument form is published
above. REA rendered the identity getters' `int` and pointer fields as untyped
`uint`/`undefined8` with low confidence; the widths and offsets agree with the
host synthetic-object probe, so those facts are published. REA resolved the
five-argument kernel-boundary wrapper `___qtn_syscall_responsibility_get2` whose
argument classes match the Apple OSS caller and the host probe exactly.
