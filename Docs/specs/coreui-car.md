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
| 7 | Appearance | [H1] |
| 8 | Dimension1 | [H1] |
| 9 | Dimension2 | [H1] |
| 10 | State | [H1] |
| 11 | Layer | [H1] |
| 12 | Scale | [H1] |
| 13 | Localization | [H1] |
| 14 | PresentationState | [H1] |
| 17 | Identifier | [H1] |
| 18 | PreviousValue | [H1] |
| 19 | PreviousState | [H1] |
| 24 | DisplayGamut | [H1] |

For IDs 1, 2, 7–12, 14, 17–19 and 24 the host pairing agrees with the 2018
table in [W1]. [W2]'s table is shifted by one for several of these IDs and is
therefore not used here. ID 13 is `Localization` on the host; [W1] calls it
"Unknown13" and [W2] calls it Idiom, so the host observation wins. Attribute
IDs observed as token values but not host-named: 0, 5, 6, 15, 16, 20–23,
25–28; see `INFO_NEEDED` §5. [W2] reports that its binary validates IDs below
24 for older compatibility, but no host catalogue here was found with an ID
outside the table above [H2].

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

INFO_NEEDED: names/meanings of rendition attribute IDs 0, 5, 6, 15, 16, 20, 21, 22, 23, 25, 26, 27 and 28 (sources tried: [H1] host KEYFORMAT/`assetutil` pairing never used these IDs; [W1] and [W2] disagree on the IDs for Idiom, Subtype, memory class, graphics class, deployment target and the localization/glyph entries).
