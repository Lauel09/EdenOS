Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)). Sources: public write-ups [W1][W2] read for facts only (no code copied); host observation on macOS 26.0 (25A354) arm64 with `file`, `xxd`, `plutil -p` and the host property-list parser over 15433 `.loctable` files. Contains no Apple code or translation data.

# `.loctable` localization table — facts-only container spec

## Method and evidence

- [W1] bapaero, *Your iPhone fears stamp collectors*, DEV Community,
  <https://dev.to/bapaero/your-iphone-fears-stamp-collectors-1hgk> (read
  2026-11-27). States that `.loctable` files are binary plists holding every
  language at once as `{"fr": {...}, "de": {...}, "ja": {...}}`.
- [W2] ronyfadel, *lochness README*, <https://raw.githubusercontent.com/ronyfadel/lochness/main/README.md> (MIT-licensed third-party write-up, read 2026-11-27). States that the tool reads `.loctable`, `.strings` and `.stringsdict` files and flattens plural and device variants into a variant path such as `count/one`; its code was not copied.
- [H1] 15433 distinct `.loctable` paths found by walking `/Applications`
  (0), `/System` (15429), `/Library` (1) and `/usr` (3) without following
  symbolic links on 2026-11-27; `find /System` reports a larger number
  because some system directories are reachable through more than one path.
- [H2] `file` identifies a sample as "Apple binary property list"; `xxd`
  shows `bplist00`; `plutil -p` prints the dictionary tree. Raw counts and
  scripts are under `/Users/ariya/Documents/ravyn-os-test/re/R4/loctable/`,
  outside the repository. No translation strings are reproduced in this spec.
- No reverse engineering of a closed Apple binary and no REA/Ghidra was used.

Evidence key: **[W]** public write-up, **[H]** host file/tool observation.

## 1. Container

Every one of the 15433 files begins with the eight ASCII bytes `bplist00`
(bytes `62 70 6c 69 73 74 30 30`), with version bytes `00` [H1][H2]. No XML
property list or other magic was observed. Every file parses successfully as
a property list and every root object is a dictionary [H1]. File sizes range
from 85 to 22,649,408 bytes [H1]. This is a plain binary plist with a
`.loctable` extension, not a bespoke container [W1][H1].

## 2. Root dictionary

The root dictionary maps language keys to per-language dictionaries and
always contains an additional key `LocProvenance` [H1][W1]:

- `LocProvenance` is present in 15433/15433 files and is itself a dictionary
  mapping language keys (and the key `none`) to integers [H1]. Its integer
  values across all files are 1 (526017 entries), 3 (43520), 2 (20587) and
  0 (1626); its key `none` occurs in all 15433 files [H1].
- All 591750 other root values are dictionaries, one per language key
  [H1][W1]. Within those language dictionaries, 30439937 values are strings
  and 745734 are dictionaries [H1]. Those nested dictionaries use
  `.stringsdict`-style keys such as `NSStringLocalizedFormatKey`, `value`,
  `NSStringDeviceSpecificRuleType`, `format_key`, `format`, `messageFormat`
  and `accessories` [H1][W2].
- Root dictionary size (including `LocProvenance`) in files: 41 entries in
  6746 files, 42 in 4242, 40 in 3092, 2 in 1084, 43 in 180, 121 in 10,
  83 in 2, 160 in 2, 81 in 4 and smaller values down to 2 entries [H1].

Language-key forms observed at the root [H1]:

- Bare codes such as `en`, `fr`, `de`, `ja`, `zh_CN`, `zh_HK`, `pt_PT`,
  `es_419`, `es_US`, `yue_CN` [H1].
- Full language names in a minority of files: `English` in 236 files and
  `Spanish`, `Dutch`, `French`, `Italian`, `German` and `Japanese` in 124
  files each [H1].
- Device/platform-suffixed forms: `fr~ipad`, `es~iphone`,
  `hi~applewatch`, `en~appletv`, `en-macos`, `de-iphoneos` and similar,
  with 12, 10, 6 or 4 files per variant [H1].
- `Base` in 2 files [H1].
- Most frequent root keys (files containing): `LocProvenance` 15433,
  `en_GB` 14319, `en_AU` 14315, `fr_CA` 14313, `ko` and `he` 14305 each,
  `cs`, `id`, `fi`, `tr`, `ru`, `hu`, `es_419`, `el`, `sv`, `da`, `pl`,
  `ms`, `sk`, `vi`, `uk`, `hr` 14293 each, `ca` and `th` 14291 each,
  `pt_BR` 10241, `en` 9765, `es_US` 6470 and `pt` 4060 [H1].

The most frequent per-language string keys (occurrences across all language
dictionaries) are `CFBundleName` 71810, `NSHumanReadableCopyright` 70396,
`CFBundleDisplayName` 56014, `OK` 28166, `Cancel` 24940, `AMName` 19632 and
`AMDSummary` 19392 [H1]. [W2] notes that Apple's bare `pt` is Brazilian
Portuguese and that codes such as `zh_CN` and `no` are normalized by its
tool; that is a tool convention, not a container rule [W2].

## 3. INFO_NEEDED

- `INFO_NEEDED: meaning of the LocProvenance integer values 0, 1, 2 and 3 and of its 'none' key (sources tried: [W1][W2] describe the file as a locale dictionary only; host plutil dumps and a 591750-entry value census show the numbers but no semantics; §4 adds a 7,072-file correlation census that still does not name the values)`
- `INFO_NEEDED: selection rule for full-language-name keys (English, Spanish, ...), the 'Base' key and the ~ipad / ~iphone / ~applewatch / ~appletv / -macos / -iphoneos suffixes (sources tried: [W1][W2] mention variant flattening but not how a reader chooses among these keys)`

## 4. s12 (E0) leg 2 — provenance correlation census (negative)

Clean-room note: evidence **H4** = `re/R2/loctable-prov{,2,3}.txt` (raw,
outside the repository), a host plist census of **7,072** `.loctable` files
under `/System/Library`, `/System/Applications` and `/Applications` on macOS
26.0 (25A354). No disassembly, no Apple file committed.

| Provenance value | Entries | Has a matching locale dictionary | Strings identical to `en` |
|---:|---:|---|---:|
| 0 | 58 | 0 / 58 | — |
| 1 | 41,964 | 41,915 / 41,964 | 58,514 / 440,972 (13.3%) |
| 2 | 3,101 | 2,008 / 3,101 | 870 / 6,835 (12.7%) |
| 3 | 1,336 | 1,336 / 1,336 | 22,664 / 120,187 (18.9%) |

The `none` key overwhelmingly carries value 2 (6,394 files), sometimes 0
(607) and rarely 1 (71); value 3 never occurs for `none`. Value 0 only ever
appears for `none`. No ordinary locale code is tied to a single provenance
value (e.g. `en` has 1 in 3,812 files, 3 in 423 and 2 in 77). The bundle's
`CFBundleDevelopmentRegion` does not separate the values either: files whose
`en` entry is 1, 2 or 3 all commonest carry `en` or `English` there.

These correlations do not name what 0/1/2/3 mean, so the item stays
`INFO_NEEDED` (sources now additionally tried: a 7,072-file census,
dictionary-presence and string-identity correlations, and development-region
comparison). No meaning was guessed.
