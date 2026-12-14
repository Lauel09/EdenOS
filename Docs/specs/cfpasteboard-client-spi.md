# Spec request: CFPasteboard client SPI

Status: REQUEST (facts-only). No implementation in F58; nothing guessed.

Known facts:
- Host CoreFoundation exports 51 `_CFPasteboard*` C symbols; the staged EdenOS CoreFoundation exports none of them.
- No SDK header (public or private) in the ravynOS SDK declares them; there is no public documentation.
- The pboard daemon protocol is documented from behavior in Docs/specs/pboard.md (Mach service com.apple.pasteboard.1, generation/change counts, item/flavor model, promise resolution, UTI translation). That covers the daemon, not the client SPI.
- Foundation's NSPasteboard exists in the guest; which transport it uses is separate from this SPI.

Needed from a clean-room RE session:
- For each `_CFPasteboard*` symbol: exact signature (arguments, return type, ownership) and observable semantics (pasteboard creation/sync, item and flavor enumeration, data/promise callbacks, generation handling, error results).
- Which symbols real macOS CLI binaries import directly.
- Mapping of the client SPI onto the documented pboard daemon protocol, so a reimplementation can interoperate without copying Apple code.

Evidence: host `CoreFoundation.tbd` symbol list vs `nm -gU` of the staged CoreFoundation (out/F58/hostmissing.syms).
