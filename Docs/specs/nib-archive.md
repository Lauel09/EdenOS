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
  R3 s10 refinement over 4,993 archives (H, recorded in full in
  `Docs/specs/nib-appkit-keys.md` §4.1): all 41 trailer-bearing archives carry
  `IBUINibLNEVersionKey` (int8 1) in the root object and the seven `UINib*` root keys;
  all 4,904 archives with the section 3.2 `IB.objectdata` schema have no trailer; 48
  further archives carry all seven `UINib*` root keys without `IBUINibLNEVersionKey`
  and have no trailer. The observed emission condition is therefore exact in this
  corpus: the trailer accompanies the LNE root schema only when
  `IBUINibLNEVersionKey` is present.
  INFO_NEEDED: meaning of the `LNE` trailer bytes themselves and the writer rule on
  other hosts or OS releases (sources tried: public write-up, byte observation of both
  trailer and non-trailer archives over 4,993 files, root-key correlation, host decode).
- Eight archives in third-party bundles have `coderVersion` 9; they parse with the same
  table layout and decode through `UINibDecoder` to the same `NSIBObjectData` root as
  version-10 archives.
  R3 s10 refinement over 4,993 archives (H, recorded in full in
  `Docs/specs/nib-appkit-keys.md` §4.2): the eight version-9 files are six Sparkle
  framework nibs under `/Applications/Transmission.app` and two under
  `/Applications/Utilities/LogiMgr Uninstaller.app`. All have the section 3.2 root
  schema and no trailer, and every key they use also occurs in at least one
  version-10 archive except `NSPlaceholderImage`, which was seen only in version 9.
  INFO_NEEDED: behavioural difference, if any, between coderVersion 9 and 10 (sources
  tried: byte-walk comparison over 4,993 archives, root-key and per-key presence
  comparison, host decode of both).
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
  `100000`, `101000`, `101100`, `101200`, `101400`, `101600`, `101700`, `102000`,
  `105000`, `109000`, `110100`, `111000`, `115000`, `125000`, `135000`, `145000`,
  `155000`, `160000` through `270000` and `999999` were not opened when `101500` was
  also present; with such a tag alone, no component file was opened. An unversioned
  `keyedobjects.nib` was used only when no accepted tag was present. When several
  accepted tags were present, `stat`/`access`/`open` probes targeted only the highest
  accepted tag, so selection happens before those calls (D).
- A directory containing only `runtime.nib` produced no open of any component file;
  `runtime.nib` was ignored when a `keyedobjects-*` file was present (D).
- A `keyedobjects.nib` beginning `bplist00` is a different container: `plutil -p` shows an
  `NSKeyedArchiver` archive with `$archiver` and an `$objects` array whose references are
  UIDs. Its objects use the same `NSRoot`, `NSObjectsKeys`, `NSObjectsValues`,
  `NSConnections` and `NSClassName` key names as the AppKit-style NIBArchive root, but it
  is not a NIBArchive and is out of scope here (H).

R3 s10 addition (H, recorded in full in `Docs/specs/nib-appkit-keys.md` §4.3): real host
bundles contain 120 `keyedobjects-101300.nib` files, 83 `keyedobjects-110000.nib`, five
`keyedobjects-101500.nib` and one `keyedobjects-101400.nib`; directory tag sets are
`101300`+`110000` in 64 directories, `101300` alone in 55, `110000` alone in 13,
`101500`+`110000` in five and `101300`+`101400`+`110000` in one. This is consistent with
the highest-accepted-tag rule above.
INFO_NEEDED: the complete set of accepted version tags and the rule that maps a tag to an
OS release (sources tried: controlled host probes with 39 candidate tags and the 209
real tagged files counted by R3). The accepted set above is what this host actually
selected from; it is not a claim about other hosts.

## 3. Keyed-decoding semantics observed on the host

### 3.1 Decoder boundary and the root object

`UINibDecoder`, initialized with the raw archive bytes, exposes the usual keyed `NSCoder`
getters (`decodeObjectForKey:`, `decodeIntForKey:`, `decodeInt64ForKey:`,
`decodeFloatForKey:`, `decodeDoubleForKey:`, `decodeBoolForKey:`,
`containsValueForKey:`). `NSKeyedUnarchiver` does not read this container (section 1.7).
The entry at object index 0 is the root and is the decoder's starting object (W, D).

In the AppKit-style archives examined, the root object's class is `NSObject` and its
values use the keys `IB.objectdata` (a reference to an `NSIBObjectData` object) and
`IB.systemFontUpdateVersion` (an int8 value of 1 in the samples). Asking the root decoder
for `IB.objectdata` returned an `NSIBObjectData` instance; asking it for `NSRoot` returned
no value, even though `NSRoot` is present as a key on the `NSIBObjectData` object itself
(H, D).

### 3.2 AppKit-style object and value mapping

The `NSIBObjectData` object observed in `Application.nib` carried these keys, all holding
reference values: `NSRoot` (pointing back to the root object), `NSVisibleWindows`,
`NSConnections`, `NSObjectsKeys`, `NSObjectsValues`, `NSOidsKeys`, `NSOidsValues` and
`NSAccessibilityConnectors`. The `NSConnections` reference pointed to an array whose
elements were `NSNibOutletConnector` objects; those objects carried `NSSource`,
`NSDestination` and `NSLabel` references plus a `NSChildControllerCreationSelectorName`
nil value. `NSNibControlConnector` is the other connection class that occurs frequently
(section 4) (H).

Common leaf-class mappings observed in the raw tables: `NSString` holds its UTF-8 text as
a code-8 `NS.bytes` value; `NSNumber` holds an integer under `NS.intval`; `IBClassReference`
holds `IBClassName`, `IBModuleName` and `IBModuleProvider` values, the latter two nil in
the sample; `NSCustomObject` holds `IBClassReference` and `NSClassName` references (H).

Foundation collections are represented inline rather than by `NS.objects`/`NS.keys`
pairs. An `NSArray`, `NSMutableArray`, `NSMutableSet` or `NSDictionary` object begins with
a `NSInlinedValue` true value followed by zero or more `UINibEncoderEmptyKey` reference
values; in a dictionary those references alternate key, value, key, value. A generated
archive confirmed this: an array of two strings produced two `UINibEncoderEmptyKey`
references, and a one-entry dictionary produced two such references (W, G, H).

Decoder getters convert across stored numeric types: a float value was returned as 1.5 by
both the float and double getters, a double value of −2.25 was returned by both, and a
64-bit value of 4,294,967,296 was truncated to 0 by the 32-bit int getter but returned
correctly by the 64-bit getter. `containsValueForKey:` answered true for a present value
whose stored type was nil or a scalar. `decodeObjectForKey:` returned nil for scalar,
bytes and nil values, and returned the materialized object (string, number, array,
dictionary) for a reference value (D).

When the class named by an object is unavailable, AppKit's nib loader logs an "Unknown
class" message naming the class and the nib path; in one sample it added "using 'NSObject'
instead". In a generated archive whose class was unknown to the host process and whose
class-name table listed three fallback classes in a specific order, the decoder attempted
to instantiate the first listed fallback (the failure surfaced as `NSObject initWithCoder:`
unrecognized), so fallback entries are consulted in table order (D).

### 3.3 LNE-style root schema

A second root schema occurs in archives with the `LNE` trailer of section 1.7, for example
`/Applications/WhatsApp.app/Contents/Resources/WATabBarController.nib`. Its root object is
also `NSObject`, but its keys are `UINibTopLevelObjectsKey`, `UINibObjectsKey`,
`UINibConnectionsKey`, `UINibVisibleWindowsKey`,
`UINibAccessibilityConfigurationsKey`, `UINibTraitStorageListsKey`,
`UINibKeyValuePairsKey` and `IBUINibLNEVersionKey`; the last held the int8 value 1.
Objects in such archives include classes `UIProxyObject`, `UIClassSwapper`, `NSString`
and `NSArray`, with keys such as `UIProxiedObjectIdentifier`, `UIClassName`,
`UIOriginalClassName`, `UIBounds`, `UICenter` and `NSInlinedValue` (H). A plain
Foundation/AppKit host process could not instantiate `UIProxyObject` from such an archive
(the decoder reported that the class was not found), which is consistent with these
archives targeting UIKit (D).

INFO_NEEDED: the exact semantics of the `UINib*` root keys and the rule that selects the
LNE root schema instead of the `IB.objectdata` schema (sources tried: raw-table comparison
of both schemas, trailer correlation over 4,614 archives, host decoder and NSNib probes).

INFO_NEEDED: keys beginning `IBDocument.` were mentioned in the request as possible
`NSKeyedArchiver`-like nib keys, but no such key appeared in the key tables of the host
NIBArchive files examined (sources tried: key tables of 4,614 NIBArchive files and a
`plutil` dump of a bplist `keyedobjects.nib`). The mapping published above uses only keys
that were actually observed.

## 4. Frequency snapshot: host `MainMenu.nib` archives

Counts below are the number of archives containing the name, over 480 NIBArchive files
named `MainMenu.nib` or contained in a `MainMenu.nib` directory under `/System`,
`/Applications` or `/Library` on this host (H). A class name can appear more than once in
one archive's class table only if it has distinct fallback lists, so counts are per-archive
occurrences in the table, not per object.

| Class name | Archives |
|---|---:|
| NSObject | 480 |
| NSString | 480 |
| NSNumber | 480 |
| NSIBObjectData | 479 |
| NSCustomObject | 479 |
| NSMutableSet | 479 |
| NSMutableArray | 479 |
| NSArray | 479 |
| IBClassReference | 447 |
| NSNibOutletConnector | 429 |
| NSNibControlConnector | 425 |
| NSMenuItem | 423 |
| NSCustomResource | 423 |
| NSValue | 423 |
| NSMenu | 423 |
| NSLocalizableString | 314 |
| NSClassSwapper | 188 |
| NSWindowTemplate | 159 |
| NSView | 157 |
| NSColor | 143 |

| Key name | Archives |
|---|---:|
| UINibEncoderEmptyKey | 479 |
| NSRoot | 479 |
| NSOidsValues | 479 |
| IB.systemFontUpdateVersion | 479 |
| NSObjectsValues | 479 |
| NS.intval | 479 |
| NSAccessibilityOidsKeys | 479 |
| IB.objectdata | 479 |
| NSObjectsKeys | 479 |
| NSAccessibilityConnectors | 479 |
| NSAccessibilityOidsValues | 479 |
| NSInlinedValue | 479 |
| NSVisibleWindows | 479 |
| NSOidsKeys | 479 |
| NS.bytes | 479 |
| NSConnections | 479 |
| NSClassName | 479 |
| NSLabel | 471 |
| NSSource | 471 |
| IBClassName | 447 |

---

Independent interoperability research. Not affiliated with or endorsed by Apple. macOS
is a trademark of Apple Inc. Host: macOS 26.0 (25A354), Apple Silicon arm64. Method:
black-box file and API observation. License: CC BY-SA 4.0.

---

## 5. s11 (D0) additions — file selection and version tags

Clean-room note: this section is the sprint-11 RE lane's addition, made because
D1's nib file-selection step needs the exact accepted version-tag set. It uses
only host files and the public `NSNib` API with an `open` breakpoint; no
disassembly was used. Scripts and outputs are outside the repository under
`/Users/ariya/Documents/ravyn-os-test/re/R3/s11-nib*.py` and `re/probes/D0-nib-*`.
Evidence: **H5** = byte scan of every host `.nib` file; **P5** = controlled
`NSNib` probe with copied host archives and an `open` breakpoint.

### 5.1 Accepted `keyedobjects-<tag>` set (extends §2)

[P5] A directory holding only `keyedobjects-<tag>.nib` (a copy of a valid host
NIBArchive) was accepted by `NSNib initWithNibNamed:bundle:` for exactly these
eight tags: **101300, 101400, 101500, 110000, 120000, 130000, 140000,
150000**. All 29 other candidates from the earlier probe set (100000, 101000,
101100, 101200, 101600, 101700, 102000, 105000, 109000, 110100, 111000,
115000, 125000, 135000, 145000, 155000, 160000–270000 and 999999) were
rejected. The earlier §2 list omitted 101400 because it was only tested
alongside 101500; on its own it is accepted, which explains the one real
`keyedobjects-101400.nib` reported in sprint 10.

[P5] With all eight accepted tags present, an `open` breakpoint recorded
`…/Test.nib/keyedobjects-150000.nib` as the file opened: the highest accepted
tag present is chosen, as §2 states.

[H5] Across **6,638** NIBArchive files under `/System/Library`,
`/System/Applications`, `/Applications` and `/Library`, the only tags present
in real bundles were `101300` (242 files), `101500` (12) and `110000` (142).
No real file uses the other five accepted tags. This is a count of this
host's installed files, not a claim about other hosts.

### 5.2 Versions, trailer and schemas over 6,638 archives

[H5] `formatVersion` is 1 in all 6,638 archives; no other value was observed.
`coderVersion` is 10 in 6,502 and 9 in 136. The `LNE\0` trailer occurs in 64
archives, all with a `UINib*`-style root schema and none with `IB.objectdata`;
6,574 have no trailer and 6,488 have `IB.objectdata`.

[H5] The 136 version-9 archives are not confined to the eight files noted in
§1.7: 121 are under `/Library/Application Support` (for example Logitech
Options' `FBLoginViewController.nib`), 12 under `/Applications/Transmission.app`
and three under `/Applications/Utilities` (LogiMgr Uninstaller). They still
parse with the §1 layout; a behavioural difference between coderVersion 9 and
10 remains `INFO_NEEDED`.

[H5] No key beginning `IBDocument.` appears in the key tables of any of the
6,638 archives. The earlier `INFO_NEEDED` about such keys is now a negative
result for this host; it does not establish that another producer cannot emit
them.

### 5.3 Still open

`INFO_NEEDED`: meaning of the `LNE\0` trailer bytes and the writer rule on
other OS releases; any behavioural difference between coderVersion 9 and 10;
the rule that selects the `UINib*` root schema; meaning of `formatVersion`
values other than 1. Sources tried are unchanged, plus the wider byte scan
above. No value was guessed.

---

## 6. s12 (E0) additions — wider host scan and build-metadata correlation

Clean-room note: this section is the sprint-12 RE lane's addition to the three
`INFO_NEEDED` items above. It uses only host `.nib` files and their bundles'
`Info.plist` metadata; the byte walker is
`/Users/ariya/Documents/ravyn-os-test/re/E0-nibscan.py` and its full output is
`re/E0-nibscan.json` (raw material outside the repository). No disassembly or
closed-binary RE was used for these results. Evidence: **H6** = byte scan of
host archives, **M6** = `Info.plist` metadata of the bundle containing each
archive.

### 6.1 Corpus

[H6] 7,679 candidate `.nib`/`.storyboardc` paths were examined under
`/System/Library`, `/System/Applications`, `/System/Cryptexes`, `/Applications`,
`/Library`, `/usr`, `/opt` and `/Volumes`; **6,135** began with `NIBArchive`.
This is a differently-rooted, de-duplicated corpus from the 6,638 files of §5,
so the counts below are not directly comparable with those earlier numbers.
[H6] `formatVersion` was 1 in all 6,135; `coderVersion` was 10 in 6,007 and 9
in 128; the `LNE\0` trailer occurred in 45 files; 6,032 files used the
`IB.objectdata` root schema and 103 the `UINib*` schema.

### 6.2 Tag → OS: negative result

[H6, M6] Tagged files in this corpus are `101300` (122 files), `110000` (72) and
`101500` (6); no real file uses the other five tags that `NSNib` accepts (§5.1).
Cross-tabulating each tagged archive with the `DTSDKName` recorded in its
enclosing bundle gives:

| Tag | `DTSDKName` values observed (file counts) |
|---|---|
| `101300` | macosx10.12 (37), 12.0 (5), 12.1 (30), 12.3 (15), 13.3 (2), 14.2 (2), 15.1 (4), 15.5 (2), 26.2 (1), 26.5 (24) |
| `110000` | macosx10.12 (24), 12.0 (1), 12.1 (27), 12.3 (5), 14.2 (2), 15.1 (8), 15.5 (2), 26.0.internal (1), 26.2 (1), 26.5 (1) |
| `101500` | macosx15.1 (5), 26.0.internal (1) |

[M6] `LSMinimumSystemVersion`/`MinimumOSVersion` overlap just as widely: for
`101300` the values include 10.9 (5), 10.12 (10), 10.13 (104 across two
spellings) and 11.0 (2); for `110000` they include 10.9 (1), 10.12 (1), 10.13
(64), 10.15 (5) and 26.0 (1).

**Settled as far as host files allow:** the `keyedobjects-<tag>` number does
**not** encode the build SDK or the minimum OS of the containing bundle: the
same tag occurs across SDKs 10.12–26.5 and across different minimum-OS values,
and the same bundle can carry two tags (for example TeXShop.app carries both
`101300` and `110000`). The tags are producer-selected format versions, not OS
release markers. `INFO_NEEDED` remains the producer's rule for choosing a tag
(sources tried: §5 acceptance probe, this SDK/min-OS cross-tabulation and the
209 tagged files in the two scans); no mapping was invented.

### 6.3 coderVersion 9 narrowed

[H6, M6] All 128 version-9 archives occur in bundles whose `DTSDKName` is
`macosx12.0` (6 files) or `macosx12.1` (122); version-10 archives span SDKs
10.12 through 27.0. By path, the version-9 files belong to Sparkle framework
copies under `/Applications/Transmission.app` (12 files) and Logitech
`Options`/`LogiMgr Uninstaller` bundles (the remainder). All have the
`IB.objectdata` root schema and no `LNE\0` trailer.
**Settled as far as host files allow:** coderVersion 9 is associated with
bundles built with the macOS 12.0/12.1 SDK in this corpus, not with a distinct
container layout (§1.7 already showed identical table layout and decode).
`INFO_NEEDED` remains any behavioural difference in the decoder (sources
tried: byte-walk comparison, key/schema comparison, host `UINibDecoder`
decode, this SDK correlation). No difference was observed and none was guessed.

### 6.4 `LNE\0` trailer narrowed

[H6, M6] All 45 trailer-bearing archives have the `UINib*` root schema and none
has `IB.objectdata`. Where the enclosing bundle records a `DTSDKName`, all 20
such archives record `macosx27.0`; the other 25 have no discoverable bundle
metadata. No trailer-bearing archive in this corpus records an SDK older than
27.0; the 6,090 non-trailer archives include SDKs from 10.12 through 27.0.
**Settled as far as host files allow:** in this corpus the trailer is emitted
with the newer `UINib*` schema and SDK 27.0 builds; it is not a general
`IB.objectdata` feature. `INFO_NEEDED` remains the meaning of the four bytes
and the emission rule on other OS releases (sources tried: §1.7 correlation,
this SDK correlation and host decode). `LNE` is not expanded here: no source
used gives the expansion.

### 6.5 Decoder probes that mutate the trailer and coderVersion bytes

Clean-room note: the host probe `re/probes/E0-nibbytes.m` copies a host nib,
changes one byte field, and asks Apple's `UINibDecoder` only for
`containsValueForKey:` and `decodeIntForKey:` (no object materialization, which
needs UIKit classes absent on this host). Full output is in
`re/E0-nibbytes.host.txt`; raw material stays outside the repository. Evidence:
**P6** = host decoder observation.

- [P6] LNE archive `WACheckmarkTableViewCell.nib` (4,475 bytes, suffix
  `4c 4e 45 00`, coderVersion 10): the unmodified copy and three mutated copies
  (first trailer byte XOR 1, suffix removed, all four suffix bytes zeroed) all
  answered `has=1` for `UINibTopLevelObjectsKey`, `UINibObjectsKey`,
  `UINibConnectionsKey` and `IBUINibLNEVersionKey`, with `int=1` for the last;
  `UINibEncoderEmptyKey` answered `has=0` in all four. **Settled:** the four
  trailing bytes are not consulted by `UINibDecoder`'s key access on this host;
  their meaning is still `INFO_NEEDED` (sources tried: byte corruption,
  truncation and zeroing plus `UINibDecoder` key queries).
- [P6] Version-9 archive `SUStatus.nib/keyedobjects-101300.nib` (10,682 bytes,
  coderVersion 9) and the same copy with the coderVersion byte changed to 10
  gave identical answers: `IB.objectdata has=1`, and `NSRoot`, `NSObjectsKeys`,
  `NSInlinedValue`, `UINibEncoderEmptyKey` all `has=0`. A version-10 archive
  (24,137 bytes) and the same copy patched to coderVersion 9 likewise gave
  identical answers. **Settled:** no difference in `UINibDecoder` key access was
  observed from changing the coderVersion field between 9 and 10; any other
  behavioural difference is still `INFO_NEEDED` (sources tried: both patch
  directions and host decode).
- [P12] A distinct host path, full `NSNib` load through
  `-[NSNib initWithNibData:bundle:]` and `instantiateWithOwner:topLevelObjects:`
  (`re/probes/E0-nibver.m`, output `re/E0-nibver.host.txt`, outside the
  repository), gives the same negative result. A coderVersion 9 archive
  (`SUUpdateAlert.nib/keyedobjects-101300.nib`) loaded with 3 top-level
  objects (NSApplication, NSWindow, NSUserDefaultsController) both as-is and
  with byte 14 patched from 9 to 10; a coderVersion 10 archive (Language
  Chooser `MainMenu.nib/keyedobjects-110000.nib`) loaded with 12 top-level
  objects both as-is and patched to 9. In every pair the object counts and
  class multisets matched; only the top-level ordering varied between runs,
  which is already known not to be stable (D1 handoff). **Settled:** no
  observable difference in full nib instantiation from the coderVersion field
  between 9 and 10 on this host; any other behavioural difference stays
  `INFO_NEEDED` (sources now additionally tried: public NSNib load in both
  patch directions on two archives).
- [P13] The same full-`NSNib` route was tried on an LNE-trailer nib
  (`WACheckmarkTableViewCell.nib`, 4,475 bytes, tail `4c 4e 45 00`) with the
  trailer intact, removed, zeroed and with its first byte flipped
  (`re/probes/E0-niblne.m`, output `re/E0-niblne.host.txt`, outside the
  repository). All four variants returned `instantiate=NO`, zero top-level
  objects: AppKit's `NSNib` cannot instantiate this `UINib*` root-schema nib
  on this host, so the trailer's writer meaning stays `INFO_NEEDED` (sources
  now additionally tried: full NSNib load with four trailer mutations).
