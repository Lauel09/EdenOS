# UIFoundation `NIBArchive` Codec (`PrivateFrameworks/UIFoundation/`)

Clean-room C11 **encoder, decoder, bundle selector, and object-graph validator** for Apple's compiled `NIBArchive` format (`Docs/specs/nib-archive.md`).

- **Decoder**: Strict table-boundary verification (`objects` → `keys` → `values` → `classes` → optional `LNE\0` trailer), full VInt32 bounds checking, all 11 coder value types (`0..10`), fallback class arrays, and full referential validation (`nib_archive_validate`).
- **Bundle selector (`nib_select_component_path`)**: Implements exact macOS AppKit `.nib` directory resolution (highest accepted `keyedobjects-{150000..101300}.nib`, then `keyedobjects.nib`, or flat `.nib`).
- **Encoder (`nib_writer_t`)**: `UINibEncoder`-compatible 1:1 serializer with automatic key deduplication, Apple integer narrowing (`0..127`→`int8`, `128..32767`→`int16`, `32768..INT32_MAX`→`int32`, negative/64-bit→`int64`), fallback class chains, and optional `LNE\0` trailer.

Host-differential test suite: `tools/tests/nibarchive/nibarchive_diff_test.c`.
