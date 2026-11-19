# W4: symaudit lazy-undefined triage (139 occurrences / 96 unique symbols)

Baseline: `python3 -I tools/symaudit.py SYSROOT <boot roots>` over the cloned
sysroot: 108 images, 0 load-time unresolved, **139 lazy-undefined** (weak 0),
plus one intentional missing library (`libp2missing`, crashp2dyld gate).
96 unique symbol names. Classification per W4.md backlog item 2:

## (a) Truly missing — implement

| Symbol(s) | Apple owner (SDK .tbd) | Status |
|---|---|---|
| `_cc_clear`, `_ccdigest_init`, `_ccdigest_update`, `_ccsha1_di`, `_ccsha256_di`, `_ccsha384_di` | `libcorecrypto` (re-exported by `libSystem.B`) | **FIXED** this batch: real SHA-1/256/384 in `Libraries/Libsystem/corecrypto_stubs.c`, exported by `libSystem.B.dylib`. Gate: symaudit -6, SHA vectors match. |
| `_CC_SHA256_Init`, `_CC_SHA256_Update`, `_CC_SHA256_Final` | `libcommonCrypto` (re-exported by `libSystem.B`) | Deferred: ravyn has Apple's CommonCrypto source (`Libraries/Libsystem/CommonCrypto`) but `SUBDIR` excludes it (`#CommonCrypto`) because CommonDigest.c needs the full corecrypto dispatch/oid machinery. Now that the cc_* digest API is available, this is unblocked but needs the CommonCrypto dylib build enabled and validated in a follow-up batch. |
| 33 × IOKit HID / IOCFPlugin (`_IOHIDEvent*`, `_IOHIDServiceClient*`, `_IOCreatePlugInInterfaceForService`, `_IODestroyPlugInInterface`, private `__IOHID*`) | `IOKit.framework` | Deferred: requires the full IOHID family (event/system/connection/service objects, property semantics). Out of scope for this sprint; no guest binary currently calls these paths (lazy only). Not a wrong-library problem. |
| `__CFXPCCreateCFObjectFromXPCObject`, `__CFXPCCreateXPCMessageWithCFObject`, `__CFXPCCreateXPCObjectFromCFObject`, `___CFRunLoopSetOptionsReason` | `CoreFoundation.framework` (private SPIs) | Deferred: private CF/XPC bridge SPI; correct semantics need CF's XPC machinery. |
| `_xpc_dictionary_get_remote_connection` | `libxpc.dylib` (`libSystem.B` re-export) | Deferred: private XPC SPI. |

## (b) Present but exported from the wrong library

**None.** Every missing symbol is either implemented in its Apple library, in
the right library but absent, or an allowed/non-Apple name below. abidiff's
`elsewhere` column covers the separate question of duplicate exports.

## (c) Ravyn binary using a non-Apple / allowed name

| Symbol(s) | Reason |
|---|---|
| 49 × `_CGL*`, `_gl*` | GL/CGL — allowed undefined by name per W4.md context. Apple places them in `OpenGL.framework` / `libGL.dylib`; ravyn's OpenGL.framework is a near-empty stub and the guest GL paths are not exercised. |
| `_CGSOrderedWindowNumbers` | Allowed by name per W4.md. No Apple .tbd exports it (private/removed API) — ravyn's AppKit uses a non-Apple API; left as-is per backlog. |
| `_p2_missing_dylib_symbol` | Intentional: the `crashp2dyld` gate links a library that deliberately does not exist. |

## Gate evidence

- abidiff baseline: `Docs/handoff/W4-abidiff.md`.
- cc_* batch: host SHA vectors (abc: SHA1 `a9993e36…`, SHA256 `ba7816bf…`,
  SHA384 `cb00753f…`) and multi-block vectors all match Python `hashlib`.
