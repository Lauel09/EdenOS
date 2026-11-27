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
