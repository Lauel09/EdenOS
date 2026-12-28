<!-- SPDX-License-Identifier: MPL-2.0 -->
# CoreText shaping survey (rolling)

Rolling CoreText doc: F149/F154/F156 slices and known diffs are in Docs/compat/F149.md, F154.md and F156.md and are not repeated here.

## Slices (CANON Phase 3, headless frameworks)

- Probe harness (tools/tests/F158-probe, extends F156): `dumpRuns` with an attribute dump; break edges (spaces, leading/trailing space, LF, CR, CRLF, LS, PS, NBSP, hyphenation, long word, combining marks, Tahoma Arabic) over four widths and three start indices plus a fit-at-prefix check; attribute cases (kern changes, font change, baseline offset, ligature on/off, empty, language, run delegate); font descriptor cases (file URL descriptors, copy with size, matching descriptor, attribute round-trip); per-font metrics (advances, bbox/vertical bbox/optical bounds, vertical translations, glyph names, variation axes); truncation (end/start/middle at 7 widths with no/ellipsis/dots tokens, plus one- and two-glyph middles); tab stops (default, right/left/center stops, custom interval, offsets).

## Probe (tools/tests/F158-probe)

- Nothing encodes expected values: two identical host runs are the golden (F158-ctprobe.host.txt), the gate compares probe output to it; `F158-gate --check-host` forces host mode.
- Host gate: F158-GATE PASS checks=647 mode=host (out/F158/host-gate15.log).
- Guest gate: BULKTEST r1 PASS 2026-12-16 19:57, probe 1/1 matched (../fleet/test-results/F158.md), same 647 checks, CoreText 88cffbbb.
- Fixed from guest rounds: a mandatory break (LF, VT, FF, CR, NEL, LS, PS) gets the space glyph and a zero advance; a suggested break never falls inside a grapheme cluster (base+marks); runs split at every attribute change (kern, baseline offset, delegate) and CTRunGetAttributes carries every attribute in effect at the run start with the resolved font.
- Fixed round 5: truncated runs report the host string ranges (first glyph index to the next run's first index, last run to the string end); vertical bounding boxes, advances and translations use the OS/2 typo metrics and half the hmtx advance; optical bounds are the layout box (advance x ascent..descent); a zero kern on the following character disables the pair.
- Fixed round 6: CTTypesetterCreateLine(range) keeps full-string context for Arabic joining at range edges (0,1 of "بسم الله" is 4.7563, not the isolated 13.7212); a no-token truncated line's string range is n minus the prefix's trimmed trailing spaces (0,10 for "Hello World" at widths 46-61), token lines stay n; implicit tab stops continue from the last explicit stop plus the interval, and a style with stops but no interval leaves the next stop at the last stop.
- Fixed round 7: a width too small for the first cluster still takes it and keeps the trailing spaces/break characters ("ab  cd" from 1 suggests 3 at width 0, "   abc" 3, "a\n\nb" 3); the range line sets its context before shaping and Arabic joining looks past the range, so prefixes use the neighbours' forms (0,2 of "بسم الله" is 22.7939).
- Fixed round 8: the fit width measures the prefix as a range line too, so suggest-break at a prefix's own width returns its end (brkfit arabic k=2 at/above = 2).
- Earlier: CTRunGetAdvances subrange: every entry but the last is the public delta; the last spans to the origin of the next non-attached glyph, or the run end. The run keeps per-glyph mark flags to implement it.

## Not implemented / known differences

- F162 survey round (tools/tests/F162-probe, 1452 host checks, host gate PASS in out/F162/host-gate3.log; guest diff in EdenOS/out/arm64-bulktest2/req-F162/serial.log) pins these families and they still differ between host and guest:
- Default ignorables: the host drops ZWSP/WJ/SHY/LRM/LRE/PDF/RLM/BOM from the glyph stream (or leaves zero-advance runs), consumes ZWJ/VS16 into shaping and splits runs at some; Eden keeps an .notdef or zero-advance glyph with its own advance (ign-* lines, e.g. ign-zwsp host glyphs=2 guest 3).
- Vertical forms stay horizontal in Eden (vert-*, host status=4 with negative y positions; already listed above).
- Variable fonts: the host applies the opsz axis from point size (ps InterVariable-Thin, advA 10.1104 at 17 pt), Eden does not (InterVariable, 11.7290).
- Font descriptor matching: host CTFontDescriptorCreateMatchingFontDescriptors yields 9 URLs, 2 symbols, 2 variation axes and a localized family; Eden yields 1 URL, 0 symbols, 1 axis and family Inter (desc2-* lines).
- Thai line breaking: the host uses dictionary word breaks, Eden breaks per character (brk thai lines).
- RTL run order: the host emits visual-order runs for RTL lines, Eden logical order; it shows in carets/index-for-pos/bounds-arabic, fitline-off and trunc2-arabic.
- Truncation keeps the host's per-run splits (trunc2-multi-1/-2 runs=3 vs 2 merged).
- CTFramesetter: the host returns a 0x0 frame for a 1e9 width and one line where Eden lays out two (frame size/lines/visible-string).
- Foundation string gaps still gate the diag case: class names differ (__NSCFString vs NSCFString) and NSMutableString_unicodePtr lacks _fastCStringContents:/_fastCharacterContents: (EXC diag-ms-* lines).
- Fixed from BULKTEST r3/r4/r6: a cluster suggestion past the end returns -(startIndex+1) only at width <= 0; the forced first cluster keeps a following break but not NEL and no spaces after a break; a break after trailing spaces is kept; CTLineGetPenOffsetForFlush clamps to 0; ZWNJ extends a cluster; optical bounds win over glyph path bounds; a rotated font matrix scales the ascent by its d component (copy-attrs asc 25.5047).
- Warm test caveat: a swapped CoreText framework is not reloaded by the persistent warm guest, so framework artifacts need `warm: no` (round 8 cold run, BULKTEST3 22:22, was the first to show the ascent fix).

- Font fallback cases are not pinned: CJK text, U+3000 and emoji resolve through the host's system fonts, which the guest image does not carry, so a golden built from them pins font availability, not CoreText behavior.
- Default-ignorable glyphs (ZWSP): the host drops the glyph from the run; Eden keeps a zero-advance entry.
- Vertical forms (kCTVerticalFormsAttributeName): the host lays the run out vertically (rotated advances, negative y positions, kCTRunStatusNonMonotonic); Eden ignores the attribute and lays out horizontally.
- AAT morx shaping (Farisi-class fonts): Farisi.ttf carries morx/kern/just/feat/prop and no GSUB/GPOS, so its shaping needs an AAT state-machine engine that does not exist here; the font is also Apple-licensed host-only, so a golden built from it would not be reproducible across hosts. Not implemented; real AAT fonts will differ.
- Variable-font fvar/HVAR/opsz advances: not applied automatically from point size yet (O2Font exposes variations, KTFont does not set opsz), so SF-class variable fonts will differ until probed.
- Astral-plane joining: KTFont maps each UTF-16 unit separately, so a surrogate pair is two glyphs in the guest and one on the host; joining-table extension is blocked on that mapping. Not probed.
- Bidi levels are not exposed by the public CoreText API (CTRun only reports kCTRunStatusRightToLeft); the deprecated kCTTypesetterOptionDisableBidiProcessing is the only public bidi control.
- Indic pre-base matra reordering (Gurmukhi U+0A3F and friends): host moves the matra before its consonant and reports CTRunStatus NonMonotonic (2); the guest keeps logical order. Not probed (case removed like the AAT fonts) until KTShaping grows Indic reordering.
- Mark attachment inside Inter "A◌́Q◌̧V": fixed. The fallback centres a mark on the base's post-GPOS advance (host: Q 3.4739 public, cedilla 8.9524 at x=14.6218) and truncated runs keep each glyph's x offset from the pen.
- Foundation's NSString rangeOfComposedCharacterSequenceAtIndex:/rangeOfComposedCharacterSequencesForRange: are unimplemented stubs (NSUnimplementedMethod, returns 0,0); CTLine truncation and CTTypesetter cluster breaks use the local `_EdenStringClusterExtends` test instead.

## Arch

- Arch-neutral C/ObjC only; x86_64 paths untouched by construction.

## Fonts (F171)

- Staged flat into /System/Library/Fonts by SystemLibrary/Fonts/Makefile; CoreText scans that directory non-recursively (the old Fonts/TTF subdir was invisible to it), Onyx2D scans both.
- Families, Regular/Bold/Italic/BoldItalic: Inter 4.000 (UI/Sans, tree asset), JetBrains Mono 2.304 (Monospace), Liberation Serif and Liberation Mono 2.1.5; all SIL OFL 1.1.
- Sources: Inter already in the tree; JetBrains Mono from jbm.zip sha256 6f6376c6ed2960ea8a963cd7387ec9d76e3f629125bc33d1fdcd7eb7012f7bbf; Liberation from Debian fonts-liberation2 2.1.5-1 (lib2.deb sha256 35ffaa54f117e633e89a5da89af235a073b34dbe582726fbf6989568f7fd9bda).
- Alias map (CTFontManager canonicalFamilyName, O2Font_freetype O2FontFamilyAlias): .AppleSystemUIFont/.SFNS/.SFUI/SF Pro/San Francisco/Lucida Grande/Geneva/system UI font methods -> Inter Variable; Menlo/Monaco -> DejaVu Sans Mono; SF Mono/Andale Mono/.AppleSystemUIFontMonospaced -> JetBrains Mono; Times/Georgia -> Liberation Serif; Courier -> Liberation Mono; Helvetica/Helvetica Neue/Arial -> Nimbus Sans (Onyx2D).
- Issue #173: all NSFont system font methods return Inter (monospacedDigitSystemFontOfSize:weight: is cached per size/weight); KTFont supplies NSFont's -set/-setInContext: so CTFont fallback fonts in apps such as Hex Fiend do not abort; Onyx2D uses per-smoothing-level coverage LUTs and macOS 26.0 baseline snapping, `ceil(fy - 0.001 px)`, to match text rasterization.
- CTFontCreateUIFontForLanguage no longer raises: host-probed table (type 0 Helvetica, 1 Menlo, 14 .Keyboard mapped to Inter as a substitute, the rest the UI font, bold for 3/5/7/15/18/20) resolves through the alias map.
- Probe tools/tests/F171/fontprobe.m; host golden out/F171/fontprobe.host.txt (40 checks, 0 fail).
