Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)). Sources: the public MIT-licensed `carfile-go` format document and its `codec/deepmap2` decoder (read as a third-party technique, **no code copied**), the public write-up `dbg.re/posts/car-file-format/` for the CELM wrapper, and byte inspection of Apple-owned host `.car` files (`assetutil` 969.00, macOS 26.0 25A354). No reverse engineering of an Apple binary was used or needed: CoreUI's image is in the dyld shared cache, which is not readable as a file on this host, and the facts below were available publicly. Contains no Apple code, assembly or translated source.

# Deepmap2 CELM payload (compression ID 11) — facts-only spec

Request D2-1: byte layout of a deepmap2 payload and the transform that yields the decoded pixels for the ARGB and GA8 formats, so a guest can reproduce host pixels.

## 1. Where the payload sits

- [H] A bitmap rendition's value is a CSI record: a fixed prefix, `bitmapCount` bitmap lengths, TLV records and then the payload (see `coreui-car.md` §3). The payload begins at CSI offset `180 + 4*bitmapCount + tlvLength`.
- [H] The payload starts with a CELM wrapper: `uint32` tag (on little-endian CAR data the bytes `MLEC`, i.e. the value `0x43454c4d`), `uint32` flags/version, `uint32` compression ID `11`, `uint32` data length, then the encoded bytes. All wrapper words are little-endian on the host files examined.
- [H] Host check: the four `accentDot` renditions in `GameControllerMacSettings.appex` have CSI format `GA8 `, CSI 16×16 / 32×32, scale 100/200, payload bytes `MLEC, version 0, compression 11, length N`, followed immediately by the `dmp2` container below.

## 2. `dmp2` container

Offsets are relative to the first byte **after** the 16-byte CELM wrapper. All multi-byte fields are little-endian.

| Offset | Size | Field | Evidence |
|---:|---:|---|---|
| 0 | 4 | container version; observed `1` | public decoder, host files [H] |
| 4 | 4 | outer encoding; observed `2` | public decoder, host files [H] |
| 8 | 8 | declared byte length of the inner blob (excluding these 16 bytes) | public decoder, host files [H] |
| 16 | 4 | ASCII magic `dmp2` | public decoder, host files [H] |
| 20 | 1 | encoding method: `1` raw, `2` default, `3` lossless, `4` palette | public decoder |
| 21 | 1 | blob version; observed `1` | public decoder, host files [H] |
| 22 | 1 | observed `10` (`0x0a`) on the `accentDot` renditions; meaning not established | host files [H] |
| 23 | 1 | numeric pixel-format code (§3) | public decoder, host files [H] |
| 24 | 2 | image width | public decoder, host files [H] |
| 26 | 2 | image height | public decoder, host files [H] |
| 28 | 4 | first method descriptor / first compressed-segment length | public decoder, host files [H] |
| 32 | … | method payload | public decoder |

Host check: every `accentDot` rendition had container version 1, outer encoding 2, magic `dmp2`, method **3 (lossless)**, blob version 1, byte 22 = 10, pixel-format code **2**, and width/height matching its CSI header (16 or 32). The declared length equalled the bytes following offset 8 (140, 350, 94 and 183 bytes respectively).

## 3. Pixel-format codes (distinct from CSI fourccs)

| Code | Components | Bytes per component | Meaning |
|---:|---:|---:|---|
| 1 | 1 | 1 | single channel |
| 2 | 2 | 1 | gray + alpha |
| 3 | 3 | 1 | three channels |
| 4 | 4 | 1 | blue, green, red, alpha (8-bit BGRA) |
| 20 | 4 | 2 | four 16-bit wide components |

Codes 1, 2, 3, 4 and 20 are the only ones the public decoder handles. For `accentDot` the code is 2, matching the CSI `GA8 ` format.

## 4. Methods

- **Raw (1):** bytes from offset 28 to the declared end are the tightly packed pixels; their count must equal width × height × bytes-per-pixel.
- **Default (2):** the 32-bit word at offset 28 is the byte length of the first compressed segment. Segments are concatenated: each is decoded, then if bytes remain the next 4 bytes give the next segment's compressed length. A decoded segment is laid out as: an alpha plane of `width × height` bytes when the layout has alpha; one predictor byte per row; a high-byte residual plane; then a low/sign-byte residual plane (residual components = components minus alpha). The number of rows in a segment is derived from the decoded length, so segments can carry different row counts. Each residual sample is reconstructed from two bytes as `encoded = low | (high << 8)`, then a signed magnitude: the value is `encoded >> 1`, negated when bit 0 of `encoded` is set. Each row is then un-predicted using its predictor byte: 0 = none; 1 = first three components from the previous row and subsequent components from the previous row when its first component differs from the upper-left value more than the left neighbour's first component does, otherwise from the left neighbour; 2 = previous pixel in the row; 3 = same column of the previous row; 4 = previous row with a rounded average of the left and upper values. Residual triples are converted to colour by the YCoCg-R inverse: with `t = Y − Cg/2`, green = `t + Cg`, blue = `t − Co/2`, red = `blue + Co`. For wide (16-bit) output, sample values 0…511 map to a 16-bit component as `(sample × 10000 + 256) / 512`, clamped to 10000, and 8-bit alpha maps to `(alpha × 10000 + 127) / 255`.
- **Lossless (3):** the word at offset 28 is the first segment's compressed length. Each segment is an LZFSE stream (magic `bvx2`, `bvx-`, `bvxn` or `bvx1`) or a raw LZVN stream when no LZFSE magic is present. Decoded segments concatenate row-wise into tightly packed pixels; the resulting row count is derived from the total decoded length and becomes the effective height. The `bvx*` formats are Apple's open `libcompression` codecs.
- **Palette (4):** the descriptor at offset 28 holds the palette entry count in its low 16 bits and the number of palettised components in its high 16 bits. The palette follows at offset 32, each entry occupying the full pixel stride; a `uint32` at the end of the palette gives the length of an encoded index stream. That stream (LZFSE or LZVN) decodes to one plane per non-palettised component followed by one byte of palette index per pixel. Each output pixel takes its palettised components from the indexed palette entry and its remaining components from the planes.
- **KCBC chunks:** when the bytes after the CELM wrapper begin with ASCII `KCBC`, the payload is a sequence of chunks. Each chunk has a 20-byte header: magic `KCBC`, 8 reserved bytes, `uint32` row count at offset 12 and `uint32` compressed length at offset 16, followed by that many bytes of a nested `dmp2` container. Chunk images must agree in width and component layout; their pixels are concatenated top to bottom and the row counts summed.

## 5. Evidence limits and scope

- The method codes, pixel-format codes, field widths and transforms above come from a **third-party open-source decoder that was studied as a technique**, not copied. An implementation must be written independently from these facts; the Go source is not a permitted source of code.
- Byte 22 and the outer-encoding value 2 have no established meaning beyond the observed values; they are recorded as facts, not as semantics.
- Only method 3 with pixel-format code 2 was confirmed on the four host `accentDot` renditions. Other methods and pixel codes are published as the public implementation's facts, not as host-observed results.
- This spec describes the payload only. Which rendition a given `NSImage` request selects is settled in `coreui-car.md` §4 and is unchanged.
