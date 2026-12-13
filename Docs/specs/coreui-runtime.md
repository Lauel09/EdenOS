# CoreUI Runtime Engine (`PrivateFrameworks/CoreUI/`)

Clean-room C11 implementation of macOS's `BOMStore` container, `LZFSE`/`LZVN` decompressor, `CELM`/`Deepmap2` (`dmp2` + `KCBC`) bitmap decoder, and `Assets.car` rendition catalog engine.

Format and interoperability references:
- `Docs/specs/coreui-car.md`
- `Docs/specs/coreui-deepmap2.md`

## Modules

| File | Responsibility |
| --- | --- |
| `bom.h`, `bom.c` | Big-endian `BOMStore` container parser, block index, variables table, and cycle-safe B+ tree walker. |
| `lzfse.h`, `lzfse.c` | Clean-room Apple `LZVN` and `LZFSE` (`bvx-`, `bvxn`, `bvx1`, `bvx2`, `bvx$`) FSE/tANS decompressor. |
| `deepmap2.h`, `deepmap2.c` | `CELM` (`MLEC`) dispatcher (`uncompressed`, `zlib`, `lzvn`, `lzfse`, `deepmap2`) and `dmp2` / `KCBC` decoder (methods 1 Raw, 2 Default predictive + YCoCg-R, 3 Lossless, 4 Palette). |
| `car.h`, `car.c` | `CARHEADER`, `EXTENDED_METADATA`, `KEYFORMAT`, `APPEARANCEKEYS`, `FACETKEYS`, `RENDITIONS` (`CSI`/`ISTC` + TLVs), `cui_catalog_lookup`, `1003`→`1004` packed-atlas resolution, and `COLR`/`RAWD`/`ARGG`/`SISM` decoders. |

## Verification

Host differential test suite: `tools/tests/coreui/coreui_diff_test.c`.
- Cross-checks `lzfse.c` against host `/usr/lib/libcompression.dylib` (`COMPRESSION_LZFSE` and `COMPRESSION_LZVN`).
- Cross-checks real macOS `Assets.car` catalogs (`GameControllerMacSettings.appex`, `Dock.app`, `ControlCenter.app`, `KeyboardSetupAssistant.app`, `SystemAppearance.bundle`) for metadata, lookup scoring, pixel decoding, named colors, vectors, multisize sets, and internal-link atlases.
- Verified with `-Wall -Wextra -Werror`, `-fsanitize=address,undefined`, and dual-arch (`arm64` + `x86_64`) compilation.
