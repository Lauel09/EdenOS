<!-- SPDX-License-Identifier: MPL-2.0 -->
# F156 CoreText shaping 7

Rolling CoreText doc; F149/F154 slices and known diffs are in Docs/compat/F149.md and F154.md and are not repeated here.

## Slices (CANON Phase 3, headless frameworks)

- Probe harness (tools/tests/F156-probe, extends F154): `dumpRuns` prints runs/glyphs and, with slice, a subrange read with sentinels so untouched buffer entries are visible; `dumpTruncSet` runs every truncation type (end/start/middle) at 30/50/70% width with and without the caller's token; `dumpJustifySet` covers factor 0.5, 2.0, squish (width < line), 0.9 squish, 0.0 and -1.0, width == line and width + 0.1; mark-sequence truncation on Inter "A◌́Q◌̧V"; ligature-run slicing on "office"; mixed-font segments (Tahoma 17/18) for Arabic and Hebrew at two split points.
- New synthetic cases (mkfont.py): GPOS extension (type 9) wrapping Context2, Chain2 and MarkBase; GSUB extension (type 7) wrapping Multiple, Context2 and Ligature; GSUB Context1 and Chain1 rules with two nested lookup records.

## Probe (tools/tests/F156-probe)

- Nothing encodes expected values: two identical host runs are the golden (F156-ctprobe.host.txt), the gate compares probe output to it; `F156-gate --check-host` forces host mode.
- Host gate: F156-GATE PASS checks=598 mode=host (out/F156/host-gate-r10.log).
- Guest gate: BULKTEST r6 PASS 2026-12-16 12:04, probe 1/1 matched (../fleet/test-results/F156.md), same 598 checks, CoreText 420b3a72.
- CTRunGetAdvances subrange: every entry but the last is the public delta; the last spans to the origin of the next non-attached glyph, or the run end (host probe out/F156/slice-diag2.m). The run keeps per-glyph mark flags to implement it.

## Not implemented / known differences

- AAT morx shaping (Farisi-class fonts): Farisi.ttf carries morx/kern/just/feat/prop and no GSUB/GPOS, so its shaping needs an AAT state-machine engine (morx chain contexts and metamorphosis subtable types) that does not exist here; the font is also Apple-licensed host-only, so a golden built from it would not be reproducible across hosts. Not implemented; real AAT fonts will differ.
- Variable-font fvar/HVAR/opsz advances: not applied automatically from point size yet (O2Font exposes variations, KTFont does not set opsz), so SF-class variable fonts will differ until probed.
- Astral-plane joining: KTFont maps each UTF-16 unit separately, so a surrogate pair is two glyphs in the guest and one on the host; joining-table extension is blocked on that mapping. Not probed.
- Bidi levels are not exposed by the public CoreText API (CTRun only reports kCTRunStatusRightToLeft); the deprecated kCTTypesetterOptionDisableBidiProcessing is the only public bidi control.
- Indic pre-base matra reordering (Gurmukhi U+0A3F and friends): host moves the matra before its consonant and reports CTRunStatus NonMonotonic (2); the guest keeps logical order. Not probed (case removed like the AAT fonts) until KTShaping grows Indic reordering.
- Mark attachment inside Inter "A◌́Q◌̧V": fixed. The fallback centres a mark on the base's post-GPOS advance (host: Q 3.4739 public, cedilla 8.9524 at x=14.6218) and truncated runs keep each glyph's x offset from the pen.
- Foundation's NSString rangeOfComposedCharacterSequenceAtIndex:/rangeOfComposedCharacterSequencesForRange: are unimplemented stubs (NSUnimplementedMethod, returns 0,0); CTLine truncation cuts with its own Grapheme_Extend test instead.

## Arch

- Arch-neutral C/ObjC only; x86_64 paths untouched by construction.
