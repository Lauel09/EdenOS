# Spec request: CFPreferences client SPI

Status: REQUEST (facts-only). No implementation in F58; nothing guessed.

Known facts:
- Host CoreFoundation exports the CFPreferences/CFPrefs/CFPD surface (client SPI used by cfprefsd clients); the staged EdenOS CoreFoundation exports the public CFPreferences API (all 16 `CFPreferences*` symbols) but is missing 45 `_CFPreferences*`/`_CFPrefs*`/`_CFPD*`/`_CFXPreferences*`/`__CFXPreferences*` C symbols.
- No SDK header (public or private) in the ravynOS SDK declares those 45 symbols; the only declarations are for the public API in CFPreferences.h.
- cfprefsd exists in the guest and its daemon protocol is documented in Docs/specs/cfprefsd.md; that spec covers the daemon side, not the client SPI.
- ObjC classes `CFPD*`/`CFPrefs*` (e.g. CFPrefsPlistSource, CFPDSource) are also exported by host CF and absent here.

Needed from a clean-room RE session:
- For each symbol: exact signature (arguments, return type, ownership), and observable semantics (cache lookup order, container URL resolution, daemon XPC message shapes, error results).
- Which symbols real macOS CLI binaries import directly (priority order), and which are only used internally by CF/Foundation.
- Enough facts to reimplement the client side against the existing cfprefsd protocol without copying Apple code.

Evidence: host `CoreFoundation.tbd` symbol list vs `nm -gU` of the staged CoreFoundation (out/F58/hostmissing.syms, out/F58/prefs.missing).
