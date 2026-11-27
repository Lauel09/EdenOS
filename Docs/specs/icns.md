Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)). Sources: public write-ups [W1][W2][W3], read for facts only (no code copied); host observation on macOS 26.0 (25A354) arm64 with `xxd`, `file`, `plutil` and Apple's `iconutil`, over 2557 host `.icns` files and files generated from PNGs created for this study; SDK header search (no `.icns` element definitions found). Contains no Apple code.

# `.icns` icon container — facts-only format spec

## Method and evidence

- [W1] Wikipedia, *Apple Icon Image format*, <https://en.wikipedia.org/wiki/Apple_Icon_Image_format> (revision read 2026-11-27; contains a table of element type codes and a compression description; no code was copied).
- [W2] relikd, *Compatibility of macOS icon files / ICNS wiki*, <https://github.com/relikd/icns-analysis#wiki> (MIT-licensed write-up, read for facts; no code copied). Its author also wrote much of [W1].
- [W3] old-file-viewer, *Apple icon file format (.icns)*, <https://old-file-viewer.bobpritchett.com/docs/icns-format> (byte-layout write-up, read 2026-11-27; no code copied).
- [H1] 2557 `.icns` paths under `/Applications`, `/System/Applications`, `/System/Library`, `/Library` and `/usr` were read byte-by-byte with a local parser; 1587 are distinct by SHA-256. Raw data and parser are under `/Users/ariya/Documents/ravyn-os-test/re/R4/icns/`, outside the repository.
- [H2] `xxd` of host files, including
  `/System/Applications/Calculator.app/Contents/Resources/AppIcon.icns`
  (first 16 bytes `69 63 6e 73 00 00 b0 60 69 63 31 33 00 00 7a 0d`).
- [H3] `iconutil -c icns` was run on an `.iconset` of ten PNGs generated for
  this study (solid colours, written directly as PNG chunks, no Apple
  artwork), and on a two-PNG subset; `iconutil -c iconset` round-tripped the
  result. Outputs and payload extractions are under `re/R4/icns/gen/`.
- [S] The installed SDK headers (`/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/` and siblings) declare no `.icns` element type codes; hence the third-party write-ups and host bytes were used for those facts.
- No reverse engineering of a closed Apple binary and no REA/Ghidra was used.

Evidence key: **[W]** public write-up, **[H]** host file/tool observation,
**[G]** host-generated file with known inputs.

## 1. Container

The file starts with the four ASCII bytes `icns` (`69 63 6e 73`), followed by
a 32-bit **big-endian** length of the whole file [W1][W2][W3][H2]. Each
element is a four-byte type code followed by a 32-bit **big-endian** length
that includes the eight-byte element header plus its payload; the payload
begins at byte 8 of the element [W1][W2][W3][H1][H2].

Of the 2557 paths, 2531 begin with `icns` and 2530 have a declared length
equal to the on-disk size; 26 are not ICNS at all (24 PNG files beginning
`89 50 4e 47` and two Windows ICO files beginning `00 00 01 00` that carry
an `.icns` extension). One otherwise-valid file
(`/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks/ATS.framework/Versions/A/Resources/notification.icns`)
declares 244657 bytes but occupies 244658, leaving one trailing byte [H1].

The same element walk was applied to all 2557 files; type-code counts below
include the 26 mislabeled files only insofar as they contribute no elements
[H1].

## 2. Payload kinds observed

Payload kind was determined from the payload's own leading bytes, not from
the element type code [H1]:

| Kind | Leading bytes | Where observed |
|---|---|---|
| PNG | `89 50 4e 47 0d 0a 1a 0a` | `ic07`–`ic14`, `icsB`, `sb24`, `SB24` [H1][G] |
| JPEG 2000 (JP2 box) | `00 00 00 0c 6a 50 20 20 0d 0a 87 0a` | `ic07`–`ic10`, `ic12`–`ic14` [H1] |
| JPEG 2000 (raw codestream) | `ff 4f` | counted with JP2 above [H1] |
| ARGB, run-length packed | ASCII `ARGB` (`41 52 47 42`) | `ic04`, `ic05`, `icsb` [H1][G] |
| 24-bit RGB, run-length packed planes | no magic; plane data | `is32`, `il32`, `ih32`, `it32` [W1][W2][H1] |
| 8-bit mask | no magic; one byte per pixel | `s8mk`, `l8mk`, `h8mk`, `t8mk` [W2][H1] |
| 1-bit image + mask | no magic | `ICON`, `ICN#`, `icm#`, `ics#`, `ich#` [W1][H1] |
| 4-/8-bit palette image | no magic; fixed-size table | `icm4`, `icm8`, `ics4`, `ics8`, `icl4`, `icl8`, `ich4`, `ich8` [W1][H1] |
| Binary plist | `62 70 6c 69 73 74 30 30` (`bplist00`) | `info` [H1][G] |
| Nested elements (no `icns` file header) | begins with another element's type code | `slct`, `sbtp`, `fdd92fa8`, `f6f08146`, `f937daf1` [H1] |
| Table of contents | type code `TOC ` (`54 4f 43 20`) | 390 files [H1] |
| 4-byte metadata | four bytes | `icnV`, `name` [H1] |

For every PNG payload in the host corpus whose type code has a documented
pixel size, the PNG IHDR width and height equal that size: `ic07` 1781/1781,
`ic08` 1659/1659, `ic09` 1620/1620, `ic10` 1504/1504, `ic11` 1786/1786,
`ic12` 1906/1906, `ic13` 1690/1690, `ic14` 1504/1504, `icsB` 88/88,
`sb24` 59/59 and `SB24` 58/58 [W1][W2][H1].

## 3. Element type codes seen in host files

Counts are across all 2557 paths; "files" counts a type at most once per
file. Element length includes its eight-byte header. Pixel sizes are from
[W1][W2] and, for PNG payloads, confirmed by [H1] as above.

| Type | Pixels | Elements | Files | Payload kind (elements) | Element length (bytes) |
|---|---|---:|---:|---|---|
| `ic12` | 64×64 | 1911 | 1911 | PNG 1906, JPEG2000 5 | 241..17116 |
| `ic11` | 32×32 | 1791 | 1791 | PNG 1786, JPEG2000 5 | 186..6123 |
| `ic07` | 128×128 | 1786 | 1786 | PNG 1781, JPEG2000 5 | 456..55757 |
| `ic08` | 256×256 | 1747 | 1747 | PNG 1659, JPEG2000 88 | 1314..196537 |
| `ic09` | 512×512 | 1724 | 1724 | PNG 1620, JPEG2000 104 | 4058..696525 |
| `ic13` | 256×256 | 1695 | 1695 | PNG 1690, JPEG2000 5 | 1314..196537 |
| `ic04` | 16×16 | 1594 | 1594 | ARGB (RLE) 1594 | 28..1017 |
| `info` | — | 1524 | 1524 | binary plist 1524 | 267..453 |
| `ic05` | 32×32 | 1521 | 1521 | ARGB (RLE) 1521 | 76..3614 |
| `ic10` | 1024×1024 | 1514 | 1514 | PNG 1504, JPEG2000 10 | 10043..1358118 |
| `ic14` | 512×512 | 1509 | 1509 | PNG 1504, JPEG2000 5 | 4058..696525 |
| `il32` | 32×32 | 787 | 787 | RGB (RLE planes) 787 | 56..4104 |
| `l8mk` | 32×32 | 774 | 774 | 8-bit mask 774 | 1032 (fixed) |
| `is32` | 16×16 | 584 | 584 | RGB (RLE planes) 584 | 20..1032 |
| `s8mk` | 16×16 | 571 | 571 | 8-bit mask 571 | 264 (fixed) |
| `TOC ` | — | 390 | 390 | table of contents 390 | 24..112 |
| `it32` | 128×128 | 322 | 322 | RGB (RLE planes) 322 | 3423..65544 |
| `t8mk` | 128×128 | 322 | 322 | 8-bit mask 322 | 16392 (fixed) |
| `ics#` | 16×16 | 165 | 165 | 1-bit mask 165 | 72 (fixed) |
| `ICN#` | 32×32 | 164 | 164 | 1-bit mask 164 | 264 (fixed) |
| `ics8` | 16×16 | 103 | 103 | 8-bit palette image 103 | 264 (fixed) |
| `icl8` | 32×32 | 102 | 102 | 8-bit palette image 102 | 1032 (fixed) |
| `icsB` | 36×36 | 88 | 88 | PNG 88 | 329..1690 |
| `icsb` | 18×18 | 88 | 88 | ARGB (RLE) 88 | 86..842 |
| `ih32` | 48×48 | 88 | 88 | RGB (RLE planes) 88 | 608..6273 |
| `icnV` | — | 83 | 83 | 4-byte metadata 83 | 12 (fixed) |
| `ics4` | 16×16 | 79 | 79 | 4-bit palette image 79 | 136 (fixed) |
| `icl4` | 32×32 | 78 | 78 | 4-bit palette image 78 | 520 (fixed) |
| `h8mk` | 48×48 | 73 | 73 | 8-bit mask 73 | 2312 (fixed) |
| `sb24` | 24×24 | 59 | 59 | PNG 59 | 274..1030 |
| `SB24` | 48×48 | 58 | 58 | PNG 58 | 431..2412 |
| `ich#` | 48×48 | 57 | 57 | 1-bit mask 57 | 584 (fixed) |
| `slct` | — | 43 | 43 | nested elements 43 | 2369..12133 |
| `name` | — | 42 | 42 | 4-byte metadata 42 | 12 (fixed) |
| `ich8` | 48×48 | 40 | 40 | 8-bit palette image 40 | 2312 (fixed) |
| `fdd92fa8` | — | 28 | 28 | nested elements 28 | 81803..1667414 |
| `ich4` | 48×48 | 24 | 24 | 4-bit palette image 24 | 1160 (fixed) |
| `sbtp` | — | 8 | 8 | nested elements 8 | 2875..11391 |
| `icp4` | 16×16 | 2 | 2 | RGB-family, no PNG/JP2/ARGB magic 2 | 602..737 |
| `icp5` | 32×32 | 2 | 2 | RGB-family, no PNG/JP2/ARGB magic 2 | 2013..2368 |
| `f6f08146` | — | 1 | 1 | nested elements 1 | 91845 |
| `f937daf1` | — | 1 | 1 | nested elements 1 | 101691 |

The fixed 8-bit mask payload sizes are 256 (`s8mk`), 1024 (`l8mk`), 2304
(`h8mk`) and 16384 (`t8mk`) bytes; the fixed 1-bit mask payload sizes are 64
(`ics#`), 256 (`ICN#`) and 576 (`ich#`) bytes. These equal the element length
minus eight in every observed case [H1][W2]. `fdd92fa8` is the raw four-byte
type `fd d9 2f a8`, documented as a nested "dark mode" icon suite whose
payload is a sequence of elements without the `icns` file header
[W1][W2]; its observed payload begins with `ic12` [H1]. `slct` and `sbtp`
are likewise nested suites [W1][W2]. The four-byte type codes `f6f08146`
and `f937daf1` were seen once each; their payloads begin with `ic09` and
`info` respectively [H1].

`ic04`/`ic05`/`icsb` always carried ARGB payloads and `is32`/`il32`/`ih32`/
`it32` always carried RLE RGB payloads in this corpus; conversely
`ic07`–`ic14` were overwhelmingly PNG with a minority of JPEG 2000 [H1].

## 4. RLE and metadata facts from a known-input file

`iconutil -c icns` on a full ten-PNG `.iconset` produced a 37222-byte file
whose declared length equals its size, containing, in order: `ic12` (64×64
PNG), `ic07` (128×128 PNG), `ic13` (256×256 PNG), `ic08` (256×256 PNG),
`ic04` (ARGB), `ic14` (512×512 PNG), `ic09` (512×512 PNG), `ic05` (ARGB),
`ic10` (1024×1024 PNG), `ic11` (32×32 PNG) and `info` (binary plist) [G].
The 16×16 and 32×32 source PNGs were re-encoded as ARGB RLE elements
`ic04` and `ic05`, while the 16×16@2x and 32×32@2x PNGs remained PNG in
`ic11` and `ic12` [G]. No `TOC ` element was emitted by `iconutil` in either
generated file [G]. A two-PNG iconset (16×16 and 16×16@2x) produced only
`info`, `ic04` and `ic11` [G].

The 16×16 source was solid RGBA(210,40,40,255). Its `ic04` payload was
20 bytes: `41 52 47 42 ff ff fb ff ff d2 fb d2 ff 28 fb 28 ff 28 fb 28`
[W1][W2][G]. After the literal `ARGB` header, the four planes appear in
alpha, red, green, blue order; each plane uses `ff` to repeat the next byte
130 times and `fb` to repeat it 126 times, giving 256 values per plane for
a 16×16 icon [W1][W2][G]. The public write-ups also describe literal runs:
a control byte below 0x80 introduces that many plus one literal bytes, and
a control byte at or above 0x80 introduces one byte repeated
control−0x80+3 times; the repeat case is confirmed by [G], the literal case
by [W1][W2] only [W1][W2][G]. The same input produced `ic05` for the 32×32
solid PNG, with a 68-byte ARGB payload [G].

The generated `info` payload is a binary plist whose `plutil -p` dump shows
an `NSKeyedArchiver` dictionary with keys `name` = `icon` and
`assetcatalog-reference` = an empty dictionary [G]. In host files, `name`
carries the four bytes `icon` (in one example) and `icnV` carries the four
big-endian bytes `bf 80 00 00`, the float −1.0 [H1]; [W2] says `icnV` is a
big-endian float equal to the Icon Composer bundle version.

## 5. INFO_NEEDED

- `INFO_NEEDED: meaning of the nested-element type codes f6f08146 and f937daf1 (sources tried: [W1][W2][W3] list no such codes; host bytes show only that their payloads start with ic09 and info elements)`
- `INFO_NEEDED: exact encoding variant used by the two host icp4/icp5 elements whose payload lacks PNG, JPEG 2000 and ARGB magic (sources tried: [W1][W2][W3] document RGB/RLE variants, but none of the three signatures was present and the payloads were not decoded here)`
- `INFO_NEEDED: the one-byte discrepancy in notification.icns (declared length one less than file size; sources tried: [W1][W2] require the declared length to equal the file size, host xxd shows the extra trailing byte; no source explains it)`
