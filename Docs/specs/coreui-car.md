Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)). Sources: public write-ups [W1][W2][W3][W4]; host observation of Apple-owned `.car` files on macOS 26.0 (25A354) with Apple's `assetutil -I` (version 969.00) and byte-level inspection [H1][H2]. Contains no Apple code.

# CoreUI asset catalog (`Assets.car`) — facts-only format spec

## Method and scope

`Assets.car` is a compiled asset catalog read at run time by the private
CoreUI.framework. The file is a BOMStore container whose named blocks and
B+ trees hold CoreUI records. This spec records **only** facts established by
the sources below; fields that the sources dispute are called out explicitly.

- Host: macOS 26.0 (25A354), Apple silicon, `assetutil` 969.00. Raw notes,
  survey data and inspection scripts are outside the repository under
  `/Users/ariya/Documents/ravyn-os-test/re/R2/` and are not part of this spec.
- [H1] 44 host catalogs were read byte-by-byte and cross-checked per rendition
  against `assetutil -I` JSON (names, pixel sizes, scale, compression, encoding,
  colorspace, asset type). No discrepancies were found in the fields compared.
- [H2] A further byte-level scan of 495 host catalogs (all `.car` files under
  5 MB found under `/System/Library`, `/Library` and `/Applications`) covered
  30,978 CSI rendition records. `assetutil` was not run on all 495.
- Attempted source that failed: compiling a catalog from our own PNGs with
  `/usr/bin/actool` is not possible on this host. It is a shim that reports
  `tool 'actool' requires Xcode, but active developer directory '/Library/Developer/CommandLineTools' is a command line tools instance`;
  no Xcode.app is installed. All catalogs inspected are therefore Apple- or
  third-party-supplied host files, not files we compiled. This is recorded as
  an evidence limitation, not as an inference about the format.
- No reverse engineering of a closed Apple binary was needed for this spec.
  REA/Ghidra was not used. Where [W2] quotes a disassembler, only its published
  *results* (offsets, constants, names) are used, and every such fact used by
  this spec was independently confirmed on host files or by `assetutil`.

Evidence key:

- [W1] Timac, *Reverse engineering the .car file format (compiled Asset Catalogs)*, 2018-10-18, <https://blog.timac.org/2018/1018-reverse-engineering-the-car-file-format/>. Describes macOS Mojave / iOS 12 files.
- [W2] ordinal0, *A Deep Dive into Apple's .car File Format*, 2026-01-25, <https://dbg.re/posts/car-file-format/>. Based on macOS 26.2 files.
- [W3] `carfile-go`, *Assets.car format model*, <https://github.com/devcxm/carfile-go/blob/main/docs/assets-car-format.md> (MIT-licensed third-party format write-up; no code from it was copied).
- [W4] Crush Format Reference, *Apple Bill of Materials (BOM)*, <https://kalink0.github.io/crush-forensics/formats/bom/>, reviewed 2026-10-05.
- [H1], [H2]: host observation as described above.
- [H3] 62 further host catalogs chosen because their KEYFORMAT used attribute
  IDs not present in [H1], each cross-checked with `assetutil -I`.
- [H4] host lookup probe: a minimal app bundle containing a copy of
  `/System/Library/ExtensionKit/Extensions/GameControllerMacSettings.appex/Contents/Resources/Assets.car`,
  an Objective-C program calling `NSImage imageNamed:@"accentDot"` under
  `NSAppearanceNameAqua` and `NSAppearanceNameDarkAqua`, and explicit
  `NSImageHintCTM` scales of 1 and 2. Probe source and output are outside the
  repository under `/Users/ariya/Documents/ravyn-os-test/re/R2/`.

## 1. BOMStore container

A `.car` file begins with the 8-byte ASCII magic `BOMStore` ([W1][W2][W3][W4],
confirmed in all 495 host files [H2]). `file(1)` on macOS identifies these files
as "Mac OS X bill of materials (BOM) file" [H1]. All container fields in this
section are **big-endian**, including on the Apple-silicon host [W2][W3][H1].

### 1.1 Header (32 bytes)

| Offset | Size | Field | Evidence |
| ---: | ---: | --- | --- |
| 0 | 8 | ASCII `BOMStore` | [W2][W3][W4]; [H1] all files |
| 8 | 4 | version; value `1` in all host files | [W2][W3]; [H1] 44/44, [H2] 495/495 |
| 12 | 4 | number of blocks used in the file | [W2][W3]; [H1] values 14–132 in small catalogs, larger in big ones |
| 16 | 4 | byte offset of the block index | [W2][W3]; [H1] |
| 20 | 4 | byte length of the block index | [W2][W3]; [H1] |
| 24 | 4 | byte offset of the variables table | [W2][W3]; [H1] |
| 28 | 4 | byte length of the variables table | [W2][W3]; [H1] |

The declared block count at offset 12 is **not** the entry count of the block
index: in 43 of the 44 surveyed catalogs the index held 256 entries while the
declared count was between 14 and 132; the two largest surveyed catalogs had
declared counts 465 and 853 with 472 and 856 index entries respectively. Unused
index entries are `{0, 0}` [H1]. Index entry 0 is always `{0, 0}` [W3][H1].
The capacity rule that produces 256 / 472 / 856 is not established by these
facts: see `INFO_NEEDED` in §5.

### 1.2 Block index

The block index starts at the header's `indexOffset`. Its first big-endian
`uint32` is the number of entries, followed by that many 8-byte entries, each
a pair of big-endian `uint32` values: **block offset**, **block length**. Block
IDs used elsewhere in the file are indexes into this array ([W3]; [H1],
verified by reading every named block and tree node through this table in 495
files). A block with offset/length `0xffffffff` is an unused sentinel and is
not readable ([W3]; no such entry was needed by the host files inspected).

### 1.3 Variables table

The variables table starts at `varsOffset`. Its first big-endian `uint32` is
the entry count. Each entry is: big-endian `uint32` block ID, one byte giving
the name length, then that many ASCII name bytes ([W3]; [H1], 44 catalogs).
The name maps to a block ID in the block index. [W1] names the same block
names obtained through the private Bom.framework API.

Names observed on host files [H1][H2]: `CARHEADER`, `KEYFORMAT`,
`RENDITIONS`, `FACETKEYS`, `BITMAPKEYS` (all 495 files),
`EXTENDED_METADATA` (44/44 surveyed), `APPEARANCEKEYS` (230/495), plus
`CARGLOBALS`, `KEYFORMATWORKAROUND`, `EXTERNAL_KEYS`, `COLORS`, `FONTS`,
`FONTSIZES`, `GLYPHS`, `BEZELS`, `ELEMENT_INFO`, `PART_INFO`,
`LOCALIZATIONKEYS` reported as possible by [W1] but not required to locate the
CAR blocks. A variable name whose block begins `tree` denotes a tree header;
the remaining named blocks hold raw data [W1][W2][W3][H1].

### 1.4 B+ tree header and nodes

A tree header block starts with ASCII `tree` ([W2][W3]; [H1] all host files).
All header fields are big-endian:

| Offset | Size | Field | Evidence |
| ---: | ---: | --- | --- |
| 0 | 4 | ASCII `tree` | [W2][W3][H1] |
| 4 | 4 | version; `1` in all host files | [W2][W3][H1] |
| 8 | 4 | root node block ID | [W2][W3][H1] |
| 12 | 4 | node size in bytes (observed 4096 or 1024) | [W3][H1] |
| 16 | 4 | number of key/value entries in the tree | [W3][H1] (equalled enumerated entry count for all 88 `RENDITIONS`/`FACETKEYS` trees checked) |
| 20 | 1 | flags byte | [W3][H1] |

A node block has a big-endian header: `uint16` leaf flag (`1` leaf, `0`
branch), `uint16` entry count, `uint32` forward node ID, `uint32` backward node
ID; then `entry count` pairs of big-endian `uint32` values ordered
**value block ID first, key block ID second** ([W3]; [H1], verified by reading
keys and values for 30,978 renditions and all matching facet records). Leaf
nodes are chained by the forward ID; a branch node's value IDs are child node
IDs ([W2][W3]; [H1]).

Flags byte observed: `0` for every `RENDITIONS`, `FACETKEYS` and
`APPEARANCEKEYS` tree, and `1` for every `BITMAPKEYS` tree ([H2], 495 files).
The meaning of bit `1` is not established here; [W3] describes a different bit
(`flags & 4`) as "inline keys". See `INFO_NEEDED` §5.

INFO_NEEDED: rule that determines the number of entries in the block index from the header's declared block count (sources tried: [W2][W3] give the entry array but not the allocation rule; [H1] 44 catalogs with counts 14/16/…/132 mapped to 256 entries and 465/853 mapped to 472/856).

## 2. CAR blocks, keys and trees

The CAR payload of a host catalog is **little-endian**: its block magic is the
on-disk byte sequence `RATC` (and KEYFORMAT's is `tmfk`). [W3] states that
`RATC` marks little-endian CAR data normalised to `CTAR`, and that
`tmfk` is the byte-reversed form of `kfmt`. All 495 host catalogs had `RATC`
and a KEYFORMAT beginning `tmfk` [H2]. The BOM container around it stays
big-endian (§1). All numeric fields below are little-endian unless stated.

### 2.1 `CARHEADER` — 436 bytes

| Offset | Size | Field | Evidence |
| ---: | ---: | --- | --- |
| 0 | 4 | tag `RATC` on disk (`CTAR` after normalisation) | [W1][W2][W3]; [H2] 495/495 |
| 4 | 4 | CoreUI version | [W1][H1] (equalled `CoreUIVersion` in 44/44 catalogs) |
| 8 | 4 | storage version | [W1][H1] (17 in the 44 surveyed host catalogs; 15 in [W1]'s older example; 17 in [W2]'s example) |
| 12 | 4 | storage timestamp, Unix seconds | [W1]; zero in all 44 surveyed host files [H1] |
| 16 | 4 | rendition count | [W1][H1] (equalled the enumerated `RENDITIONS` entry count in 44/44) |
| 20 | 128 | NUL-terminated main version string | [W1][W3][H1] (matched `assetutil` `MainVersion` in 44/44) |
| 148 | 256 | NUL-terminated asset storage version string | [W1][W3][H1] (matched `assetutil` `AssetStorageVersion` in 44/44) |
| 404 | 16 | UUID bytes | [W1][W3] |
| 420 | 4 | associated checksum | [W1][W3] |
| 424 | 4 | schema version | [W1][H1] (matched `assetutil` in 44/44) |
| 428 | 4 | colour-space ID | [W1][W3] |
| 432 | 4 | key semantics | [W1][W3] |

The `Timestamp` printed by `assetutil -I` is the **file's modification time**,
not the field at offset 12: it equalled `stat -f %m` in every one of 44 host
catalogs, while offset 12 was always zero [H1]. Other CARHEADER fields matched
their `assetutil` counterparts; no mismatches were seen [H1].

### 2.2 `EXTENDED_METADATA` — 1028 bytes

| Offset | Size | Field | Evidence |
| ---: | ---: | --- | --- |
| 0 | 4 | tag `META` | [W1][W3]; [H1] |
| 4 | 256 | thinning arguments (NUL-terminated) | [W1][W3] |
| 260 | 256 | deployment platform version | [W1][W3]; [H1] matched `PlatformVersion` 44/44 |
| 516 | 256 | deployment platform | [W1][W3]; [H1] matched `Platform` 44/44 |
| 772 | 256 | authoring tool | [W1][W3]; [H1] matched `Authoring Tool` 44/44 |

### 2.3 `KEYFORMAT` and rendition keys

`KEYFORMAT` is an array: a 12-byte prefix followed by one little-endian
`uint32` attribute ID per token ([W1][W3]; [H1]).

| Offset | Size | Field | Evidence |
| ---: | ---: | --- | --- |
| 0 | 4 | tag `tmfk` on disk (`kfmt` after normalisation) | [W3]; [H2] 495/495 |
| 4 | 4 | format version (zero in surveyed host files) | [W1][H1] |
| 8 | 4 | number of tokens (`maximumRenditionKeyTokenCount`) | [W1][W3][H1] |
| 12 | 4 × count | attribute IDs, in key order | [W1][W3][H1] |

A **rendition key** is `count` consecutive little-endian `uint16` values, one
per KEYFORMAT token, in exactly that order ([W1][W3][H1]). Observed token
counts in host catalogs range from 4 to 20; 8 and 9 are the most common [H2].

The numeric attribute IDs below were established by pairing each KEYFORMAT
token with the corresponding name in `assetutil -I`'s `Key Format` array for
44 host catalogs. The pairing was unambiguous: no ID mapped to two names and
no name mapped to two IDs [H1]. The `kCRTheme` prefix and trailing `Name` were
removed from the `assetutil` strings for the table.

| ID | Name from `assetutil` | Evidence |
| ---: | --- | --- |
| 1 | Element | [H1] |
| 2 | Part | [H1] |
| 3 | Size | [H1] |
| 4 | Direction | [H1] |
| 6 | Value | [H3] |
| 7 | Appearance | [H1] |
| 8 | Dimension1 | [H1] |
| 9 | Dimension2 | [H1] |
| 10 | State | [H1] |
| 11 | Layer | [H1] |
| 12 | Scale | [H1] |
| 13 | Localization | [H1] |
| 14 | PresentationState | [H1] |
| 15 | Idiom | [H3] |
| 16 | Subtype | [H3] |
| 17 | Identifier | [H1] |
| 18 | PreviousValue | [H1] |
| 19 | PreviousState | [H1] |
| 24 | DisplayGamut | [H1] |
| 25 | DeploymentTarget | [H3] |
| 26 | GlyphWeight | [H3] |
| 27 | GlyphSize | [H3] |

[H3] A second host pass over all 524 catalogs found KEYFORMAT tokens with IDs
6, 15, 16 and 25–27; `assetutil -I` on those 62 catalogs paired each ID with a
single `Key Format` name. IDs 0, 5, 20, 21, 22, 23 and 28 were never used as
tokens by any of the 524 catalogs.

For all IDs in the table except 13 and 26–27 the host pairing agrees with the
2018 table in [W1]. [W2]'s table is shifted by one for several of these IDs
and is therefore not used here. ID 13 is `Localization` on the host; [W1]
calls it "Unknown13" and [W2] calls it Idiom, so the host observation wins.
[W2] reports that its binary validates IDs below 24 for older compatibility,
yet host catalogs use IDs 24–27 [H3].

Scale token values: a rendition key's token for attribute 12 holds the integer
scale factor (`1`, `2`, `3`); `assetutil` reports `Scale` 1/2/3 for matching
renditions [W1][H1]. Appearance token values are the IDs from the
`APPEARANCEKEYS` tree below: 66 of 68 simple name-matched host checks agreed;
the two exceptions were duplicate packed-image names that the simple join
could not distinguish [H1]. Identifier token 17 joined a rendition key to a
`FACETKEYS` record in 557 host checks; 35 further renditions had no facet
record (icons, gradients and packed images) [H1].

### 2.4 `APPEARANCEKEYS` tree

Key: UTF-8 appearance name. Value: one little-endian `uint16` ID ([W1][W3];
[H1]). Host-observed pairs [H1]: `NSAppearanceNameSystem` → 0,
`NSAppearanceNameDarkAqua` → 1, `NSAppearanceNameAccessibilitySystem` → 3
([W1] only), `NSAppearanceNameAccessibilityDarkAqua` → 6,
`NSAppearanceNameAqua` → 8, `NSAppearanceNameAccessibilityAqua` → 9,
`ISAppearanceTintable` → 10. The tree is absent from 265 of the 495 scanned
catalogs [H2].

### 2.5 `FACETKEYS` tree

Key: a NUL-terminated UTF-8 facet (asset) name. Value: a
`renditionkeytoken` record ([W1][W2][W3]; [H1]):

| Offset | Size | Field | Evidence |
| ---: | ---: | --- | --- |
| 0 | 2 | cursor hot-spot X, `uint16` | [W1][W2][W3][H1] |
| 2 | 2 | cursor hot-spot Y, `uint16` | [W1][W2][W3][H1] |
| 4 | 2 | number of attributes, `uint16` | [W1][W2][W3][H1] |
| 6 | 4 × count | attribute pairs (`uint16` type, `uint16` value) | [W1][W2][W3][H1] |

In every host record examined the two hot-spot fields were zero [H1][H2].
Attribute types use the same IDs as KEYFORMAT (§2.3) [W1][H1]. Attribute 17 is
the identifier that joins the facet to rendition keys [W3][H1].

### 2.6 `RENDITIONS` tree

Key: a rendition key as in §2.3. Value: a CSI record as in §3 ([W1][W3][H1]).
Both trees are present in all 495 scanned catalogs; `BITMAPKEYS` is also
present in all of them but was not needed to locate renditions [H2].

INFO_NEEDED: names/meanings of rendition attribute IDs 0, 5, 20, 21, 22, 23 and 28 (sources tried: [H1][H3] no host catalog among all 524 used any of these IDs as a KEYFORMAT token; [W1] and [W2] disagree on the names for the size-class, memory-class and graphics-class IDs and on ID 5).

## 3. Rendition records and payloads

### 3.1 CSI header

A `RENDITIONS` value is a **180-byte fixed prefix**, then `bitmapCount`
little-endian `uint32` bitmap lengths, then `tlvLength` bytes of TLV records,
then the payload ([W3]; [H1][H2]). The 184-byte CSI header in [W1] and [W2] is
this layout with `bitmapCount == 1`; all 30,978 host records had
`bitmapCount == 1` [H2]. The on-disk tag bytes are `ISTC`; read as a
little-endian `uint32` this is `CTSI` ([W1][W3]; [H2], 30,978/30,978).

All fields below are little-endian:

| Offset | Size | Field | Evidence |
| ---: | ---: | --- | --- |
| 0 | 4 | tag `CTSI` (on disk `ISTC`) | [W1][W3][H2] |
| 4 | 4 | version; `1` in all 30,978 host records | [W1][H2] |
| 8 | 4 | rendition flags | [W1][W3][H2] |
| 12 | 4 | pixel width | [W1][W3][H1] |
| 16 | 4 | pixel height | [W1][W3][H1] |
| 20 | 4 | scale factor in hundredths (`200` = 2x) | [W1][H1] |
| 24 | 4 | pixel-format fourcc | [W1][W2][W3][H1] |
| 28 | 4 | colour-space value | [W1][W3][H2] |
| 32 | 4 | modification time (zero in all 44 surveyed host records) | [W1][H1] |
| 36 | 2 | layout / rendition class ID | [W1][W2][W3][H1] |
| 38 | 2 | reserved; zero in all 30,978 host records | [W1][W2][W3][H2] |
| 40 | 128 | NUL-terminated rendition (source-file) name | [W1][W3][H1] |
| 168 | 4 | total TLV byte length | [W1][W3][H1] |
| 172 | 4 | bitmap-length count | [W3][H1][H2] |
| 176 | 4 | reserved; zero in all 30,978 host records | [W1][W2][W3][H2] |
| 180 | 4 × count | bitmap lengths (payload byte counts) | [W3][H2] |

Host cross-checks, restricted to renditions whose source name occurred once in
their catalog so that the join was unambiguous: width matched `assetutil`
`PixelWidth` in 184/184, height matched `PixelHeight` in 184/184, name matched
`RenditionName` in 188/188 [H1]. Scale matched `Scale` in 184/188; the four
exceptions were SVG vector renditions with CSI scale factor 0 and `assetutil`
`Scale` 1 [H1]. Ambiguous duplicate names (notably packed assets) were
excluded because a source name alone does not identify one rendition [H1].
The first bitmap length equalled the payload byte count in every catalog
checked [H1][H2]. `assetutil`'s `SizeOnDisk` is the whole BOM block (CSI
header + TLVs + payload), not the bitmap-length field [H1].

Flag bit positions from [W1][W3]: bit 0 header-flagged FPO, bit 1 excluded from
contrast filter, bit 2 vector based, bit 3 opaque, bits 4–7 bitmap-encoding
nibble, bit 8 opt out of thinning, bit 9 flippable, bit 10 tintable, bit 11
preserve vector representation. Host flag values seen include 0, 4, 12, 16,
20, 64, 68, 76, 84, 268 and 276 [H1]. `assetutil`'s `Opaque` field did **not**
match bit 3 consistently (341 comparisons: 288 agreed, 53 did not), so the
semantic mapping of bit 3 is not established here; see `INFO_NEEDED` §5.

### 3.2 Pixel formats

Pixel-format values are fourccs read as little-endian `uint32`s. The on-disk
byte sequences and host counts are ([H2], 30,978 records; `assetutil`
`Encoding` cross-check from [H1]):

| On-disk bytes | Normalised fourcc | Host count | `assetutil` `Encoding` | Evidence |
| --- | --- | ---: | --- | --- |
| `BGRA` | `ARGB` | 10211 | `ARGB` | [W1][W3][H1][H2] |
| ` 8AG` | `GA8 ` | 11627 | `Gray` | [W1][W3][H1][H2] |
| `WBGR` | `RGBW` | 265 | `ARGB` | [W3][H1][H2] |
| `61AG` | `GA16` | 23 | not reported | [W1][W3][H2] |
| `ATAD` | `DATA` | 844 | not reported (data/vector assets) | [W1][W3][H2] |
| ` FDP` | `PDF ` | 1555 | not reported (vector assets) | [H2] |
| ` GVS` | `SVG ` | 2323 | not reported (vector assets) | [H2] |
| four zero bytes | none | 4130 | absent (colours, links, textures) | [H2] |

[W1] also lists `JPEG` and `HEIF` as possible values; neither was seen in the
495-catalog scan [H2]. Colour-space values at CSI offset 28 observed on host
files: 0 (8846), 1 (10191), 2 (11627), 3 (24), 4 (265), 6 (23), 8 (1), 15 (1)
[H2]. `assetutil` reports `srgb` for `ARGB` with value 1 and `gray gamma 22`
for `GA8 ` with value 2; [W1]'s numeric colour-space table disagrees with the
host, so the full ID-to-name mapping is left open in §5.

### 3.3 TLV records

TLV records begin immediately after the bitmap-length array and occupy
exactly `tlvLength` bytes ([W1][W3][H1]). Each record is a little-endian
`uint32` type, a little-endian `uint32` value length, then that many value
bytes ([W1][W2][W3][H1]). Types observed in host catalogs [H2], with names
where the write-ups agree:

| Type (hex / decimal) | Name | Evidence |
| --- | --- | --- |
| `0x3e9` / 1001 | Slices | [W1][W2][W3][H2] |
| `0x3eb` / 1003 | Metrics | [W1][W2][W3][H2] |
| `0x3ec` / 1004 | Blend mode and opacity | [W1][W3][H2] (8-byte value in host files) |
| `0x3ed` / 1005 | UTI | [W1][W3][H2] |
| `0x3ee` / 1006 | EXIF orientation | [W1][W2][W3][H2] (4-byte value in host files) |
| `0x3ef` / 1007 | reserved/unknown | [W2][W3][H2] (4-byte value) |
| `0x3f2` / 1010 | internal link | [W2][W3][H2] |
| `0x3f4` / 1012 | layer information | [W2][W3][H2] |
| `0x3fc` / 1020 | layer effects | [W2][H2] |
| `0x3fd` / 1021 | layer specular | [W2][H2] |
| `0x3f6`, `0x3fa`, `0x3fb`, `0x3fe` | observed, meaning not established | [H2]; see §5 |

Internal-link renditions (layout 1003) have a zero-length bitmap and a type
`0x3f2` TLV; they carry no payload of their own [W2][W3][H1][H2].

### 3.4 Payload tags

The bytes after the TLV section start with a fourcc. On little-endian CAR
data its byte order is reversed relative to the normalised name
(`DWAR` → `RAWD`, `MLEC` → `CELM`, `RLOC` → `COLR`) [W3][H1][H2].

**`RAWD`** — raw data or raw pixel data: `uint32` tag, `uint32` version,
`uint32` data length, then that many bytes ([W1][W2][W3]). Version 0 means the
bytes are stored directly; version 1 was observed with the compressed stream
beginning `bvxn` [H1]. Host uses include SVG and PDF sources and original data
assets [H1][H2].

**`CELM`** — bitmap: `uint32` tag, `uint32` version, `uint32` compression ID,
`uint32` data length, then encoded bytes ([W1][W3][H2]). The compression ID and
the name printed by Apple's `assetutil -I` were cross-checked on host files
[H1]:

| ID | `assetutil` name | Evidence |
| ---: | --- | --- |
| 0 | `uncompressed` | [H1] (`Monterey.appex` texture mip levels) |
| 1 | `rle` | [H1] |
| 2 | `zip` | [H1] |
| 4 | `lzfse` | [H1] |
| 8 | `palette-img` | [H1] |
| 10 | `deepmap-lzfse` | [H1] |
| 11 | `deepmap2` | [H1] |
| 12 | `dxtc` | [H1] |

IDs 3 (`lzvn`), 5 (`jpeg-lzfse`), 6 (`blurred`), 7 (`astc`) and 9 (`hevc`) are
listed by [W1][W2][W3] but were **not** seen in the 495-catalog scan [H2].
Host LZFSE payloads were observed both directly and inside `KCBC` chunks whose
header is a 4-byte `KCBC` magic, 8 reserved bytes, a `uint32` chunk row count
and a `uint32` compressed size [W2][H2].

A PNG added to an asset catalog is therefore **not** stored as the original
PNG file: host PNG-sourced renditions keep the source filename in the CSI name
field (e.g. `ArrowHead.png`) and the image dimensions and scale in the CSI
header, while the payload is a `CELM` bitmap with one of the compressions above
[H1][H2]. [W3] states that original PNG compression and ancillary metadata are
not present in the CAR. This could not be re-verified with a PNG compiled here
because `actool` needs a full Xcode installation (§ Method).

**`COLR`** — named colour: `uint32` tag, `uint32` version, `uint32`
colour-space value, `uint32` component count, then `count` 64-bit floating
point components ([W1][W3]). Two components are gray and alpha; four are red,
green, blue and alpha [W3]. For renditions whose name was unique in their
catalog, the decoded double values matched `assetutil`'s `Color components` in
111/111 checks [H1].

**`ARGG`** — named gradient: tag, stop count, gradient type, a reserved word,
then start/end coordinates as four `float32` values, followed by stops
containing a `float32` location, a `uint32` name length and a NUL-terminated
colour name ([W3][H2]). `assetutil` reports the corresponding `Gradient Type`,
`Gradient Stops` and `Gradient Colors` [H2].

**`SISM`** — observed with layout 1010 (multisize image set) [H2].
**`RTXT`** — observed with layout 1007, for which `assetutil` prints
`Texture Rendition` with nested texture/mip-level records [H2]. An empty
payload is used by internal-link renditions (§3.3). The byte layouts of
`SISM` and `RTXT` are not established here; see §5.

### 3.5 Layout IDs

Layout IDs from CSI offset 36. Names are from [W1][W3] unless a host
`assetutil` observation is cited; counts are from the 495-catalog scan [H2].

| Layout | Name | Host count | Evidence |
| ---: | --- | ---: | --- |
| 9 | Vector | 2591 | [W1][W3][H1][H2] |
| 12 | one-part scale | 3371 | [W1][W3][H1][H2] |
| 30 | nine-part tile | 1 | [W1][W3][H2] |
| 31 | nine-part scale | 32 | [W1][W3][H2] |
| 1000 | Data | 70 | [W1][W3][H2] |
| 1003 | internal reference | 16310 | [W1][W3][H1][H2] |
| 1004 | packed image | 2390 | [W1][W3][H1][H2] |
| 1007 | texture | 2 | [W1][W3][H2] |
| 1008 | texture image | 20 | [W1][W3][H2] |
| 1009 | colour | 3707 | [W1][W3][H1][H2] |
| 1010 | multisize image set | 208 | [W3][H2] |
| 1017 | observed with RAWD vector data; name not established | 1287 | [W3][H2] |
| 1019 | icon image stack | 204 | [W3][H1][H2] |
| 1020 | icon group | 570 | [W3][H1][H2] |
| 1021 | named gradient | 215 | [W3][H2] |

INFO_NEEDED: exact ID-to-name mapping for CSI colour-space values 0, 3, 4, 6, 8 and 15 (sources tried: [H1] host `assetutil` correlation only fixes 1 → sRGB and 2 → gray gamma 22 for the pixel formats present; [W1]'s table disagrees with the host; [W3] lists a different table for COLR payloads).

INFO_NEEDED: meaning of CSI flag bit 3 and of the bits reported as bitmap encoding (sources tried: [W1][W3] give positions; [H1] `assetutil` `Opaque` disagreed with bit 3 in 53 of 341 comparisons).

INFO_NEEDED: semantics of TLV types `0x3f6`, `0x3fa`, `0x3fb` and `0x3fe`, and byte layouts of `SISM` and `RTXT` payloads (sources tried: [W1][W2][W3] do not name these; [H2] host records show their tags, lengths and layout associations only).

## 4. Host lookup probe (1x/2x, light/dark)

Catalog used: the `Assets.car` in
`/System/Library/ExtensionKit/Extensions/GameControllerMacSettings.appex`.
Its KEYFORMAT tokens are `[7, 1, 2, 17, 10, 14, 12, 19, 18]`; its
`APPEARANCEKEYS` tree maps ID 0 to `NSAppearanceNameSystem` and ID 1 to
`NSAppearanceNameDarkAqua` [H2][H4]. Facet `accentDot` has exactly four
renditions [H2][H4]:

| Source name in CSI | Pixel size | CSI scale factor | Appearance token |
| --- | --- | ---: | ---: |
| `LightDot.png` | 16 × 16 | 100 | 0 |
| `LightDot@2x.png` | 32 × 32 | 200 | 0 |
| `DarkDot.png` | 16 × 16 | 100 | 1 |
| `DarkDot@2x.png` | 32 × 32 | 200 | 1 |

`[NSImage imageNamed:@"accentDot"]` returned a 16 × 16 point image backed by
an `NSImageCatalogRepProvider` over a `CUICatalog`, with 8 representations
[H4]. The returned `NSImage.size` stayed 16 × 16 points at both scales.

Scale selection [H4]: with an explicit identity `NSImageHintCTM`, the best
representation and the produced `CGImage` were 16 × 16; with a 2x `CTM` they
were 32 × 32. With no hints, on a display whose backing scale factor was 2,
both were 32 × 32.

Appearance selection [H4]: within a `performAsCurrentDrawingAppearance:`
block, the 32 × 32 `CGImage` hash was `95F564D3D2652EAF` under
`NSAppearanceNameAqua` and `82C136CA10835DFB` under
`NSAppearanceNameDarkAqua`; at scale 1 the hashes were
`2C5D5F6E3B9AE0E9` and `A1E0EACE7AFE9DE3`. The two appearances therefore
selected different pixel data. The Aqua image had 6 opaque pixels darker than
128 (minimum grey 123); the DarkAqua image had none (minimum grey 216), which
is consistent with the catalog's `LightDot*` and `DarkDot*` source names
respectively [H2][H4].

INFO_NEEDED: whether `NSAppearanceNameSystem` (appearance ID 0 in this
catalog) selects the same rendition as `NSAppearanceNameAqua` (sources tried:
[H4] set Aqua and DarkAqua only; [H1][H3] establish the name-to-ID mapping but
not the runtime equivalence).

## 5. Consolidated open facts

- INFO_NEEDED: rule deriving the block-index entry count from the header's
  declared block count (sources tried: [W2][W3]; [H1] 44 catalogs).
- INFO_NEEDED: names of rendition attribute IDs 0, 5, 20, 21, 22, 23 and 28
  (sources tried: [H1][H3] all 524 host catalogs; [W1] and [W2] disagree).
- INFO_NEEDED: CSI colour-space ID-to-name mapping for IDs 0, 3, 4, 6, 8 and
  15 (sources tried: [H1] host `assetutil` correlation; [W1] and [W3] tables).
- INFO_NEEDED: semantics of CSI flag bit 3 and the bitmap-encoding nibble
  (sources tried: [W1][W3] bit positions; [H1] `assetutil` `Opaque` disagreed
  with bit 3 in 53/341 comparisons).
- INFO_NEEDED: TLV types `0x3f6`, `0x3fa`, `0x3fb`, `0x3fe` and `SISM`/`RTXT`
  payload layouts (sources tried: [W1][W2][W3]; [H2] tag observations).
- INFO_NEEDED: behaviour when CSI `bitmapCount` exceeds 1 (sources tried:
  [W3] defines the array; [H2] all 30,978 host records had count 1).
- INFO_NEEDED: byte-for-byte result of compiling our own PNG through
  `actool` (sources tried: host `/usr/bin/actool` requires full Xcode; only
  Command Line Tools are installed). The documented PNG-to-CELM facts above
  come from Apple- and third-party-supplied host catalogs instead.

---

## 6. s11 (D0) additions — gaps settled from 590 host catalogs

Clean-room note: this section is the sprint-11 RE lane's addition. It uses only
host files and Apple's `assetutil`; no closed-binary reverse engineering was
used. A second sweep covered **all 590** `.car` files under `/System/Library`,
`/Library` and `/Applications` on macOS 26.0 (25A354) and **437,036** CSI
rendition records; scripts and JSON are outside the repository under
`/Users/ariya/Documents/ravyn-os-test/re/R2/s11-*.py`. Evidence tags continue
[H1]–[H4]; [H5] is this sweep, [H6] the unique `(RenditionName, Scale)` join
between CSI records and `assetutil -I` output.

### 6.1 Block-index allocation rule (settles §1.1 INFO_NEEDED)

[H5] All 272 distinct pairs of declared block count and index-entry count
across the 590 catalogs satisfy **entries = max(256, 8 × ceil((declared + 1) /
8))**. Observed pairs include 7/14/16/…/252 → 256, 263 → 264, 264 → 272,
465 → 472, 853 → 856, 3886 → 3888, 66462 → 66464 and 373146 → 373152. The
index holds at least 256 slots and otherwise rounds the declared count *plus
one* up to a multiple of 8. This replaces the open rule in §1.1 / §5.

### 6.2 KEYFORMAT IDs 0, 5, 20–23, 28 (not settled)

[H5] The 590 KEYFORMAT tables use only attribute IDs 1, 2, 3, 4, 6, 7, 8, 9,
10, 11, 12, 13, 14, 15, 16, 17, 18, 19 and 24–27. None of 0, 5, 20, 21, 22,
23 or 28 appears. No SDK header or OSS caller names them, and the closed CoreUI
binary was not available for REA in this leg (its source image is in the dyld
shared cache, which is not mounted as a readable file on this host).

[H7] The public MIT-licensed `carfile-go` implementation publishes a name for
every ID 0–28. For the seven IDs unused by any host catalog it gives: 0 "Theme
Look", 5 "Placeholder", 20 "Horizontal Size Class", 21 "Vertical Size Class",
22 "Memory Level Class", 23 "Graphics Feature Set Class", 28 "Performance
Class". These are **third-party names, not Apple-confirmed facts**: no host
catalog exercises them and no Apple source was available, so they are recorded
as the best public answer with that limitation. The same table agrees with the
host pairing of §2.3 for IDs 1–25, but assigns 26 "Localization" and 27
"Graphics Fall Back" where the host `assetutil` pairing in §2.3 gave 26
"GlyphWeight" and 27 "GlyphSize"; the host observation wins for those two.

### 6.3 CSI colour-space IDs (settles six of the seven open IDs)

[H6] Correlating CSI offset 28 with `assetutil`'s `Colorspace` on unique
`(RenditionName, Scale)` keys:

| CSI value | `assetutil` `Colorspace` | Supporting observation | Evidence |
| ---: | --- | --- | --- |
| 0 | unspecified / inherited | 1134 "generic" icon/data assets; other matches report `gray gamma 22`, `srgb`, or none (HEIF/JPEG); not a single colour space | [H6] |
| 1 | `srgb` | 90,090 ARGB and 37,426 Gray matches | [H6] |
| 2 | `gray gamma 22` | 181,465 Gray matches (plus 3 ARGB) | [H6] |
| 3 | `p3` | 30 P3 vector renditions across 10 catalogs | [H5][H6] |
| 4 | `extended srgb` | 312 P3 / ARGB-16 matches | [H6] |
| 6 | `extended gray` | 18 P3 / GRAY-16 matches | [H6] |
| 8 | not determined | one rendition (`AppIcon`, layout 1010), no unambiguous `assetutil` match | [H5] |
| 15 | not determined | one rendition (`TouchBarBezel`, layout 1009), no unambiguous `assetutil` match | [H5] |

IDs 0, 1, 2, 3, 4 and 6 are settled as above; 8 and 15 remain `INFO_NEEDED`.

### 6.4 `bitmapCount`, flag bit 3 and the encoding nibble

[H5] Every one of the 437,036 CSI records has `bitmapCount == 1`; behaviour
above 1 is still unobserved and therefore not determinable from host files.

[H6] Over unique renditions, flag bit 3 paired with `assetutil` `Opaque` as
(bit, Opaque): (0, false) 360,587; (0, true) 4,944; (1, false) 4,676;
(1, true) 5. Both values of `Opaque` occur for both bit values, so bit 3 is
**not** the opaque flag; its meaning remains `INFO_NEEDED`.

[H6] The bits 4–7 nibble pairs with observed encoding/compression as nibble 0
→ `Gray`/`deepmap2` (243,293) or `Gray`/`lzfse` (45,713); nibble 1 →
`ARGB`/`deepmap2` (77,569) or `Gray`/`deepmap2` (22,863); nibble 4 →
`Gray`/`deepmap2` (13,312); nibble 5 → `ARGB`/`deepmap2` (2,192). The nibble
is correlated with, but not a one-to-one encoding of, either field; the exact
semantics remain `INFO_NEEDED`.

### 6.5 TLV type and payload tag frequencies, and newly observed layouts

[H5] TLV type counts over 437,036 records: `0x3e9` 360,395; `0x3eb` 343,296;
`0x3ec` 437,036; `0x3ed` 1,186; `0x3ee` 437,036; `0x3ef` 23,638; `0x3f2`
336,643; `0x3f4` 1,134; `0x3f6` 2; `0x3f8` 1,628; `0x3fa` 61,926; `0x3fb`
61,926; `0x3fc` 1,134; `0x3fd` 1,134; `0x3fe` 45. Payload tags: empty
336,643; `DWAR` 67,719; `MLEC` 23,638; `RLOC` 4,538; `XFTC` 3,743; `SISM`
310; `ARGG` 308; `DARG` 135; `RTXT` 2. Layout IDs 6 and 7 occur (135 and
3,743 records), accompanying `DARG` and `XFTC` respectively; §3.5 lists
neither.

[H5] Byte-level facts for the TLV types that §3.3 left open:

- `0x3f6`: two records (layout 1007), 12-byte value holding three little-endian
  `uint32` values `0, 2, 1`; semantics not established.
- `0x3f8`: 1,628 records (layout 1003), 125-byte values beginning with five
  `uint32` words and a NUL-terminated `kCUI…` name; semantics not established.
- `0x3fa`: 61,926 records (layout 1017), 40-byte values beginning with `uint32`
  3 and 17 followed by eight IEEE-754 `float32` values; consistent with a
  transform/matrix but the meaning is not established.
- `0x3fb`: 61,926 records (layout 1017), 12-byte values holding three `uint32`
  values, observed as `1, 0, 0`; semantics not established.
- `0x3fe`: 45 records (layouts 1019/1020), value 20 or 68 bytes, leading
  `uint32` 1 or 5 and the remaining words zero; semantics not established.

### 6.6 Payload layouts observed on host files

- [H5][H6] **`SISM`** (310 records, layout 1010): `uint32` tag `0x4D534953`,
  `uint32` version `1`, `uint32` image count N, then N triples of little-endian
  `uint32`: image width, image height and a level index starting at 1. Observed
  triples include `(16,16,1), (32,32,2), (64,64,3), (128,128,4)` and catalogs
  with N from 5 to 7, ending at 512 or 1024 pixels.
- [H5] **`ARGG`** (308 records, layout 1021): version 2, stop count 1,
  gradient type 0, a reserved word, four `float32` coordinates (observed
  start `0.5, 0` and end `0, 1`), then each stop as a `float32` location, a
  `uint32` name byte length including NUL and a NUL-terminated colour name
  (observed `AppIcon_Assets/Color-4`, `-5`).
- [H5] **`DARG`** (135 records, layout 6): tag `0x44524147`, version 0,
  `uint32` payload length, then nested fourcc-tagged blocks including `Lnr `
  and `COLR`/`DLOC`; observed total lengths 288, 368 and 512 bytes.
- [H5] **`XFTC`** (3,743 records, layout 7): tag `0x43544658`, version 0,
  two zero `uint32`s, a `uint32` count (observed 3), three `uint32` offsets
  (observed 40, 56, 72), then nested tagged records including a `Color` block
  and `cpOS`/`fade` records.
- [H5] **`RTXT`** (2 records, layout 1007): tag `0x54585452`, version 0,
  `uint32` data length 115, then a nested record beginning `1, 1, 1` and a
  two-byte token `01 00 0a 00`. The nested layout is not established.

### 6.7 Remaining s11 gaps

`INFO_NEEDED`: rendition attribute IDs 0, 5, 20–23, 28; colour-space IDs 8
and 15; flag bit 3 and nibble semantics; `bitmapCount > 1`; TLV semantics for
`0x3f6`, `0x3f8`, `0x3fa`, `0x3fb`, `0x3fe`; nested `DARG`/`XFTC`/`RTXT`
layouts; the actool result (still requires Xcode). Sources tried are recorded
per item above. No value was guessed to close a gap.

### 6.8 CoreUI theme enums read from exported globals (host dlsym)

[H7] Three exported CoreUI data globals were read in a host process with
`dlsym` (names without the Mach-O leading underscore). Each is an array of
`(uint32 ID, C string name, C string short name)` triples; no disassembly was
used. Probe source and output are outside the repository under
`re/probes/D0-cui-globals2.c`.

- `gThemeDisplayGamuts`: `0` → `kCoreThemeDisplayGamutSRGB` / `sRGB`; `1` →
  `kCoreThemeDisplayGamutP3` / `P3`.
- `gThemeCompressionTypes`: `0` → `kCoreThemeCompressionTypeDefault` /
  `Default - Automatic`; `1` → `None`; `2` → `Lossless`; `3` → `Lossy`;
  `4` → `GPU - Best`; `5` → `GPU - Smallest`; `6` → `Blurred`; `7` →
  `Compact`.
- `gThemeTexturePixelFormats`: `0` → `invalid`; `1` → `A8 Unorm`; `10` →
  `R8 Unorm`; `11` → `R8 Unorm sRGB`; `12` → `R8 Snorm`; `20` → `R16 Unorm`;
  `25` → `R16 Float`; `30`/`31` → `RG8 Unorm`/`RG8 Unorm sRGB`; `55` →
  `R32 Float`; `70`/`71` → `RGBA8 Unorm`/`RGBA8 Unorm sRGB`; `80`/`81` →
  `BGRA8 Unorm`/`BGRA8 Unorm sRGB`.

These are CoreUI's **authoring-time** theme enums. They are not the on-disk
CELM compression IDs of §3.4 nor the CSI colour-space IDs of §6.3 and must not
be substituted for them. The attribute names for the unused rendition-key IDs
in §6.2 were not found in any exported CoreUI global or SDK header.

---

## 7. s12 (E0) additions — more exported CoreUI tables and out-of-tree catalogs

Clean-room note: this section is the sprint-12 RE lane's addition. It uses only
`dlsym` reads of exported CoreUI data symbols in a host process and a byte
scan of one catalog outside the s11 roots; no disassembly or closed-binary RE
was used. Probe source `re/probes/E0-cui-globals.m`, output
`re/E0-cui-globals.host.txt`, catalog scan `re/E0-car-extra.py` and its JSON
are raw material under `$RT/re/`. Evidence: **H8** = exported global read,
**H9** = catalog byte scan.

### 7.1 Apple-named enum vocabulary from more exported globals

[H8] Each table below was read as the same `(uint64 ID, char *name, char
*shortName)` triple array used in §6.8. The names are Apple's own strings at
those exported addresses on macOS 26.0 (25A354); they are authoring-time
vocabulary, not on-disk IDs. The probe terminated while calling
`CUISystemThemeRenditionKeyFormat()`; no result from that call is published.

| Global | Apple names observed (ID → name / short name) |
|---|---|
| `gThemeGraphicsFeatureSetClasses` | 0 `kCoreThemeFeatureSetOpenGLES2` / `GLES2,0`; 1 `kCoreThemeFeatureSetMetalGPUFamily1` / `APPLE1`; 2–10 `APPLE2`, `APPLE3v1`, `APPLE3`, `APPLE4`, `APPLE5`, `APPLE6`, `APPLE7`, `APPLE8`, `APPLE9`; 11 `APPLE10` |
| `gThemeGraphicsFeatureSetClasses_Legacy` | 0 `kCoreThemeFeatureSetOpenGLES2_Legacy` / `GLES2,0`; 1–7 `MTL1,2`…`MTL6,1` |
| `gThemeMemoryPerformanceClasses` | 0 `kCoreThemeMemoryClassLow` / `512MB`; 1 `1GB`; 2 `2GB`; 3 `4GB`; 4 `3GB`; 6 `6GB`; 8 `8GB`; 12 `12GB`; 16 `16GB`; 15 `1.5GB` |
| `gThemeIdioms` | 0 `kCoreThemeIdiomUniversal` / `universal`; 1 `phone`; 2 `pad`; 3 `tv`; 4 `car`; 5 `watch`; 6 `marketing`; 7 `mac`; 8 `vision` |
| `gThemeSizes` | 0 `kCoreThemeSizeRegular`; 1 `Small`; 2 `Mini`; 3 `Large` |
| `gThemeStates` | 0 `Normal`; 1 `Rollover`; 2 `Pressed`; 3 `obsolete_kCoreThemeStateInactive`; 4 `Disabled`; 5 `DeeplyPressed` |
| `gThemeDirections` | 0 `Horizontal`; 1 `Vertical`; 2 `PointingUp`; 3 `PointingDown`; 4 `PointingLeft`; 5 `PointingRight` |
| `gThemeDrawingLayers` | 0 `Base Layer`; 1 `Highlight`; 2 `Mask`; 3 `Pulse`; 4 `Hit Mask`; 5 `Pattern Overlay`; 6 `Outline`; 7 `Interior` |
| `gThemePresentationStates` | 0 `kCoreThemePresentationStateActive` / `0 - Active`; 1 `Inactive`; 2 `ActiveMain` / `2 - Main` |
| `gThemeParts` | 0 `Basic - Basic Part`; 1 `Titlebar Controls`; 2 `Show Hide Button`; 3–6 `Box` Primary/Secondary/Metal/Well; 7 `Menu Glyphs`; 8 `Scroller - Corner`; 9 `Scroller - Slot`; 10 `Thumb`; 11 `No Arrow`; 12 `Single Arrow`; 13/14 `Double Arrow Min/Max End`; 15 `SplitView - Divider`; 16–22 Tab View parts; 160 `SplitView - Grabber` |
| `gThemeTemplateRenderingModes` | 0 `none`; 1 `template`; 2 `automatic` |
| `gThemeDynamicDisplayModes` | 0 `fixed`; 1 `1080pSDR`; 2 `4kHDR` |
| `gThemeDeploymentTargets` | 0 `any`; 1 `2016`; 2 `2017`; 3 `2018`; 4 `2018 plus`; 5 `2019`; 6 `2020`; 7 `2021`; 8 `2022`; 9 `2023`; 10 `2023 plus`; 11 `2024`; 12 `2025` |
| `gRenditionTypes` | 0 `One Part`; 1 `Three Part Horizontal`; 2 `Three Part Vertical`; 3 `Nine Part`; 4 `Twelve Part`; 5 `Many Part`; 6 `Gradient`; 7 `Effect Definition`; 8 `Animation`; 9 `Vector`; 1000 `Raw Data`; 1001 `External Link`; 1002 `Layer Stack`; 1004 `Packed`; 1005 `NamedContents`; 1006 `Thinning Placeholder`; 1007 `Texture`; 1008 `Texture Image`; 1009 `Color`; 1010 `Multisize Image Set`; 1011 `Model I/O Asset`; 1012 `Model I/O Mesh`; 1013 `Recognition Group`; 1014 `Recognition Object` |
| `gRenditionSubtypes` | 10 `One Part Fixed Size`; 11 `One Part Tiled`; 12 `One Part Scaled`; 20/21/22 `Three Part Horizontal Tile/Scale/Uniform`; 23/24/25 `Three Part Vertical Tile/Scale/Uniform`; 30 `Nine Part Tile`; 31 `Nine Part Scale`; 32/33 Nine Part uniform/scale combinations; 34 `Nine Part Edges Only`; 40 `Many Part Layout Unknown`; 50 `Animation Filmstrip` |

[H8] `gThemeElements` was present but its table began with a zero triple, so
this read found no entries in it; that is an unresolved read, not evidence
that the table is empty.

### 7.2 What this does and does not settle

[H8] The Apple strings above confirm the *vocabulary* behind several §6.2
third-party names: feature-set classes (`gThemeGraphicsFeatureSetClasses`),
memory classes (`gThemeMemoryPerformanceClasses`) and size classes
(`gThemeSizes`). **Not settled:** the link from a specific rendition-key
attribute ID (0, 5, 20–23, 28) to one of these tables. The exported globals do
not publish an attribute-ID-to-table map, and no host catalog exercises those
IDs (§6.2). The third-party names in §6.2 therefore remain third-party; these
Apple strings are recorded as the confirmed enum vocabulary, not as a mapping.
`INFO_NEEDED` is unchanged for those IDs (sources now additionally tried:
20 exported CoreUI tables via `dlsym`).

[H8] `gRenditionTypes` gives Apple names for the layout IDs used in §6.5/§6.6:
1007 `Texture`, 1009 `Color`, 1010 `Multisize Image Set`. It has no entry for
layouts 6, 7, 1017, 1019, 1020 or 1021, which therefore remain unnamed by this
source. This does not change the TLV semantics open items.

[H9] A catalog outside the s11 roots, `/Volumes/Steam/Steam.app/Contents/
Resources/Assets.car`, was byte-scanned: 13 CSI records, all with
`bitmapCount == 1`, colour-space ID 0 (12 records) or 1 (one record), layouts
1009, 1019, 1020, 1021 and 12, and no TLV type outside those already counted
in §6.5. It adds no new example for colour-space IDs 8/15 or for
`bitmapCount > 1`; those items remain `INFO_NEEDED` exactly as in §6.7.

## 8. s12 (E0) leg 2 — full-disk catalog census (negative result)

Clean-room note: a `find / -name Assets.car` census found **1,656** catalogs
on this host, including **14** under `/Users/ariya/Library` that were outside
all roots scanned in s10/s11 and the s12 leg-1 scan. Evidence: **H10** =
byte scan `re/E0-car-users.py` / `re/E0-car-users.json` (raw, outside the
repository) over those 14 catalogs (Steam, Zoom Clips, Roblox Studio), which
parsed **5,486** CSI records. No disassembly, no Apple file committed.

| Field | Observed values (H10) |
|---|---|
| colour-space ID | 0 (758), 1 (2568), 2 (2157), 4 (3) |
| `bitmapCount` | **1 only** (5,486 records) |
| layouts | 9, 12, 1000, 1003, 1004, 1009, 1010, 1017, 1019, 1020, 1021 |
| TLV types | `0x3e9`, `0x3eb`, `0x3ec`, `0x3ed`, `0x3ee`, `0x3ef`, `0x3f2`, `0x3f4`, `0x3fa`, `0x3fb`, `0x3fc`, `0x3fd`, `0x3fe` |

This adds no example of colour-space **8** or **15**, of `bitmapCount > 1`,
or of a TLV type outside those already counted in §6.5. Those items stay
`INFO_NEEDED` (sources now additionally tried: a full-disk census and 14
user-library catalogs / 5,486 further CSI records). No value is guessed. The
attribute-ID-to-table mapping in §7.2 is likewise unchanged: none of the
open IDs 0, 5, 20–23, 28 appears in these catalogs.
