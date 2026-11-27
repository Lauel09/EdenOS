# NIBArchive compiled-nib format — facts-only specification

Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)). Sources:
the Mothers Ruin Software write-up *Archaeology — UIKit NIB Archives*
(<https://www.mothersruin.com/software/Archaeology/reverse/uinib.html>), a third-party
format write-up that was read but whose code was not copied; host compiled `.nib` files on
macOS 26.0 (25A354), Apple Silicon arm64, under `/System/Library/CoreServices/Finder.app`,
`/System/Applications`, `/System/Library/Frameworks`, `/System/Library/PrivateFrameworks`
and `/Applications`, read with `xxd` and a byte-walking host tool kept outside the repo;
archives generated on the host with Apple's private `UINibEncoder` for known input values;
host decoding observed with Apple's `UINibDecoder` and the public `NSNib` API. Contains no
Apple code.

Method: black-box observation of host files and of Apple's own encoder/decoder; no
disassembly and no reverse-engineering tool was used for this item. Evidence key: **W** =
third-party public write-up; **H** = host file byte observation; **G** = host-generated
archive with known inputs; **D** = host decoder/`NSNib` probe;
`INFO_NEEDED` = fact not settled by any source used.

## 1. Container

### 1.1 Magic and fixed header

The archive begins with the ten ASCII bytes `NIBArchive` (hexadecimal
`4e 49 42 41 72 63 68 69 76 65`). Immediately after them are ten 32-bit unsigned
little-endian fields, for a 50-byte fixed header. The fields, in order, are:

| Bytes from start | Field | Width / endian | Meaning | Evidence |
|---|---|---|---|---|
| 0–9 | magic | 10 ASCII bytes | `NIBArchive` | W, H |
| 10–13 | formatVersion | uint32 LE | observed value 1 in every archive examined | W, H |
| 14–17 | coderVersion | uint32 LE | observed 10 on system nibs, 9 in eight third-party nibs | W, H |
| 18–21 | objectCount | uint32 LE | number of entries in the objects table | W, H |
| 22–25 | objectOffset | uint32 LE | byte offset of objects table; observed 50 in every archive examined | W, H |
| 26–29 | keyStringCount | uint32 LE | number of entries in the key-name table | W, H |
| 30–33 | keyStringOffset | uint32 LE | byte offset of key-name table | W, H |
| 34–37 | coderValueCount | uint32 LE | number of entries in the coder-value table | W, H |
| 38–41 | coderValueOffset | uint32 LE | byte offset of coder-value table | W, H |
| 42–45 | classNameCount | uint32 LE | number of entries in the class-name table | W, H |
| 46–49 | classNameOffset | uint32 LE | byte offset of class-name table | W, H |

All offsets are byte offsets from the first byte of the archive. The four tables appear
in the file in the order objects, key names, coder values, class names, with no padding
between them: the end of each table equals the next table's offset, and the end of the
class-name table equals the file length (or the file length minus a four-byte trailer,
section 1.7). A byte-walk over 4,614 host NIBArchive files produced no mismatch between
computed table ends and the recorded offsets (H).

### 1.2 VInt32 variable-sized integer

Integers stored in the variable-size form use seven data bits per byte. Bytes appear in
little-endian order of significance; the byte holding the most significant data bits has
bit 7 set, and every earlier byte has bit 7 clear. Values 0–127 therefore occupy one byte
(`0x80`–`0xff`); 128 is the two-byte sequence `00 81`; 16,459 was observed as a three-byte
sequence. Observed widths in host files are one, two and three bytes. The write-up states
that the encoding can occupy up to five bytes for a 32-bit value; no four- or five-byte
instance was observed on this host (W, H).

This encoding is used for the three object fields, the key-name length, the key reference
of every coder value, the length of a bytes payload, and both lengths in a class-name
entry. It is **not** used for the header fields, for fallback-class indices, or for the
payload of a reference value; those are fixed-width 32-bit little-endian (W, H, G).

### 1.3 Objects table

Each entry consists of three VInt32 values in order: (1) an index into the class-name
table, giving the object's class; (2) the index of the first coder value belonging to the
object; (3) the number of coder values belonging to the object. Entries may have a count
of zero. The object at index 0 is the archive root (W, H, G, D). In a generated archive
whose only top-level encodings were scalar values, the root was an `NSObject` entry holding
all of those values, and each encoded object occupied a following entry (G).

### 1.4 Key-name table

Each entry consists of a VInt32 byte count followed by exactly that many bytes of the
key name. The name is not NUL-terminated in this table (W, H).

### 1.5 Coder-value table

Each entry begins with a VInt32 key reference (an index into the key-name table) followed
by a single type-code byte. All eleven codes below were observed in host files. Widths,
signedness and payload interpretation were pinned by generating an archive with known
input values and reading its bytes back (W, H, G).

| Code | Name | Payload | Evidence |
|---|---|---|---|
| 0 | int8 | 1 byte, signed two's complement | W, G |
| 1 | int16 | 2 bytes LE, signed | W, G |
| 2 | int32 | 4 bytes LE, signed | W, G |
| 3 | int64 | 8 bytes LE, signed | W, G |
| 4 | false | none | W, G |
| 5 | true | none | W, G |
| 6 | float | 4 bytes LE IEEE-754 | W, G |
| 7 | double | 8 bytes LE IEEE-754 | W, G |
| 8 | bytes | VInt32 byte count, then that many bytes | W, H, G |
| 9 | nil | none | W, G |
| 10 | reference | 4-byte LE unsigned index into the objects table | W, H, G |

The writer chose the narrowest signed type that fits a non-negative integer: 0–127 used
code 0, 128 and 32,767 used code 1, 32,768 and 2,147,483,647 used code 2, and negative
values and values beyond 32 bits used code 3 (for example −1 was eight `ff` bytes).
Boolean YES used code 5 and NO code 4. An encoded object used code 10, while a nil object
used code 9; a string was a separate object holding its UTF-8 text under the key
`NS.bytes` as a code-8 value (G).

The write-up shows a 32-bit key field in two of its auxiliary C structures. Host files
with more than 127 keys contain coder values whose key reference is a two-byte VInt32
(for example key index 144), so the key reference is a VInt32 for every type code, not a
fixed 32-bit field (H).

### 1.6 Class-name table

Each entry consists of a VInt32 byte count that includes a terminating NUL, a VInt32 count
of fallback classes, that many fixed 4-byte little-endian indices into this same table,
and then the name bytes including the terminating NUL (W, H, G). A generated object whose
class returned three fallbacks produced the entry name `FallbackThing` (14 bytes including
NUL) with fallback indices 0, 2 and 3, each stored as four bytes; those indices referred to
the names `NSObject`, `NSString` and `NSNumber` in the table (G). Host archives under
`/System/Applications/Books.app` show `UIColor` and `UIFont` entries carrying one fallback
each (H).

### 1.7 Trailer, versions and decoder boundary

- 41 host archives end with the four bytes `4c 4e 45 00` (ASCII `LNE` followed by a NUL
  byte). Every one of those archives uses the root-key schema of section 3.3; 46 further
  archives with that schema have no trailer, and no archive with the section 3.2 schema
  has one (H).
  INFO_NEEDED: meaning of the `LNE` trailer and the condition under which a writer emits
  it (sources tried: public write-up, byte observation of both trailer and non-trailer
  archives, host decode of both).
- Eight archives in third-party bundles have `coderVersion` 9; they parse with the same
  table layout and decode through `UINibDecoder` to the same `NSIBObjectData` root as
  version-10 archives.
  INFO_NEEDED: behavioural difference, if any, between coderVersion 9 and 10 (sources
  tried: byte-walk comparison and host decode of both).
- No archive with `formatVersion` other than 1 was observed.
  INFO_NEEDED: meaning of any other formatVersion (sources tried: 4,614 host archives and
  the public write-up).
- `NSKeyedUnarchiver` refuses a NIBArchive with `NSCocoaErrorDomain` code 4864,
  "incomprehensible archive", reporting the leading `4e 49 42 41 72 63 68 69` bytes.
  Loading requires `NSNib` or `UINibDecoder` (D).

## 2. Bundle forms and file selection by AppKit

A compiled nib appears either as a **flat file** `Name.nib` or as a **directory**
`Name.nib` containing one or more component files (H, D).

Observed component names inside nib directories are `keyedobjects.nib`,
`keyedobjects-101300.nib`, `keyedobjects-101500.nib` and `keyedobjects-110000.nib`;
storyboard `.nib` directories instead contain `objects.xib` (H). Component files use
either the NIBArchive container of section 1 (`keyedobjects-101300.nib`,
`keyedobjects-101500.nib`, `keyedobjects-110000.nib` observed) or a binary property list
beginning `bplist00` (`keyedobjects.nib` observed) (H).

Host probes loaded nibs with the public `NSNib` API while breakpoints on `open` and
`openat` recorded the paths actually opened (probe `nibprobe.m`, `lldbopens.txt`). The
observations were:

- A flat NIBArchive `Application.nib` was opened directly as
  `…/Base.lproj/Application.nib` and instantiated two top-level objects (D).
- With a nib directory containing `keyedobjects-101500.nib` and
  `keyedobjects-110000.nib`, the host opened `keyedobjects-110000.nib`. With only one of
  the two present, it opened that one (D).
- With `keyedobjects.nib` (bplist) and `keyedobjects-101300.nib` (NIBArchive), the host
  opened `keyedobjects-101300.nib`. With only `keyedobjects.nib`, it opened that file (D).
- Controlled directories holding a copy of the same valid archive under different names
  showed that the tags `101300`, `101500`, `110000`, `120000`, `130000`, `140000` and
  `150000` were accepted, and that the highest accepted tag present was opened. The tags
  `100000`, `101000`, `101400`, `101600`, `110100`, `160000` through `270000` and `999999`
  were not opened when `101500` was also present; with such a tag alone, no component
  file was opened. An unversioned `keyedobjects.nib` was used only when no accepted tag
  was present (D).
- A directory containing only `runtime.nib` produced no open of any component file;
  `runtime.nib` was ignored when a `keyedobjects-*` file was present (D).

INFO_NEEDED: the complete set of accepted version tags and the rule that maps a tag to an
OS release (sources tried: controlled host probes with 20 candidate tags). The accepted set
above is what this host actually selected from; it is not a claim about other hosts.

---

Independent interoperability research. Not affiliated with or endorsed by Apple. macOS
is a trademark of Apple Inc. Host: macOS 26.0 (25A354), Apple Silicon arm64. Method:
black-box file and API observation. License: CC BY-SA 4.0.
