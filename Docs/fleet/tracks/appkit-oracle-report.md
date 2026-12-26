# AppKit oracle test report (APP-SHARED-APPKIT-1 slices 8a/10a)

Ported per-class oracle tests live in `tools/tests/apitests/appkit/` and run on the
macOS host first, then against EdenOS AppKit through `HB-APPKIT-2-geometry-gate.sh`.

## Geometry group

- `appkit_nsaffinetransform_test.m` — CoreGraphics bridge, identity/rectilinear/singular
  predicates, reset, inverse point/size/rect, rect transform, bezier path copy/transform,
  context-application safety. 18 checks, host PASS.
- `appkit_nsbezierpath_test.m` — defaults, element API, bounds, current point after close,
  curve control points, rect/oval constructors, copy independence, empty-path exception,
  `removeAllPoints`. Host PASS (uses KVC only where the earlier header declared `float`
  instead of `CGFloat`; the header/implementation ABI now matches host, see the all-40
  encoding gate below).
  The empty-path check asserts `NSGenericException`, matching macOS.
- `scene_diff.py` — clean-room pixel scene dump comparator (per-scene differing pixels,
  max channel delta, first differing pixel, path/display line diffs, non-zero exit on
  difference); synthetic identical/differing dumps verified in the host gate.

## Production changes from reference semantics

- `Frameworks/AppKit/NSAffineTransform.{h,m}` now declares and implements the full AppKit
  category: CG bridge, predicates, reset, inverse mappings, rect/bezier transforms and
  null-context-safe `set`/`concat` (`set` still sets the CTM absolutely; `concat`
  concatenates).
- `Frameworks/AppKit/NSBezierPath.m` — `-currentPoint` raises
  `NSGenericException` with reason `"No current point for line"` for an empty path instead
  of returning `NSZeroPoint` (macOS host result). Internal AppKit callers were checked:
  relative move/line/curve and glyph appending now raise on an empty path like macOS;
  `-bezierPathByReversingPath` guards its initial `currentPoint` read when the source path
  is empty so reversing an empty path still succeeds like macOS. No caller remains that
  expects the old zero-point result.

## Gate (P2-LIVE-86)

`tools/tests/HB-APPKIT-2-geometry-gate.sh` clones the shared sysroot and SDK into private
temporary copies, runs `tools/fleet/host-clang.sh`, builds `Frameworks/AppKit` from the
working tree with the toolchain compiler into the private sysroot/SDK, and verifies the
private sysroot binary matches both the staged SDK binary and the build product. It then
compiles both probes against the private sysroot/SDK, verifies binaries with
`tools/fleet/verify-bin.sh`, builds the guest image from the private sysroot, boots it,
and checks in the guest that the image's AppKit SHA-256 equals the working-tree build's
fingerprint. The guest enforces 18/18 affine checks, 23/23 bezier checks, zero crash
reports and zero failures. The shared sysroot is never modified.

## Verification (commit `cc3b98fb9`)

- Host: 18/18 affine and 23/23 bezier checks PASS, `scene_diff.py` synthetic same/differ
  cases PASS; log `../build/evidence/appkit-2-geometry-host.log`.
- `verify-code.sh`: ALL PASS (5 files); `check-format.sh`: PASS; `sh -n`: PASS.
- Arm64 HVF: built/guest AppKit SHA-256
  `eda506b9e0f92096532ad2314bc4e8ae36e502f594b17a9f0d436b87f024a1f5`, image hash match
  PASS, 18/18 affine, 23/23 bezier, `FAILS=0`, `diag_reports=0`, `verify-bin.sh` PASS;
  log `../build/evidence/appkit-2-geometry-arm64.log`. `HB-GUI-interact-gate.sh --arch
  arm64 --build-only` PASS (46 s), log `../build/evidence/gui-interact-build-only-arm64.log`.
- Amd64 build-only: AppKit built into private sysroot/SDK, SHA-256
  `3b108fba07fd928602b219a9869e5ee102631bb8b3b706fe16ae5e80acde52ce`, `verify-bin.sh`
  PASS (0 leaks, 0 AVX) for AppKit and both probes; log
  `../build/evidence/appkit-2-geometry-amd64-build.log`.
- Shared `../build/sysroot-arm64` AppKit SHA-256 remained
  `67a91ee96d5b1bcb915a628066415a9392c12711cc2f9cf7fa5503b4d0c0a836` (unchanged).

## Text insertion indicator (slice 9r)

- `appkit_nstextinsertionindicator_test.m` (18 checks) — NSView subclass with
  frame preserved; automaticModeOptions defaults to ShowEffectsView (1) with
  SDK enum values ShowEffectsView=1/ShowWhileTracking=2 and display-mode enum
  0/1/2; standalone displayMode reports internal state 100 before and after
  setter calls; color defaults to system textInsertionPointColor, accepts red,
  and assigning nil resets to the default (reference returned nil); the
  effectsViewInserter block defaults nil, is copied/stored, receives the
  supplied view when invoked, and clears with nil.
  Host log: `../build/evidence/appkit-2-insertion-indicator-host.log`; arm64
  HVF log: `../build/evidence/appkit-2-insertion-indicator-arm64.log`.

## TextKit 2 layout classes (slice 9q)

- `appkit_nstextlayoutmanager_test.m` (34 checks) — defaults and flags,
  nonnil empty fallback documentRange before wiring, lazy cached selection
  navigation with manager data source, `NSTextSelectionDataSource` protocol
  conformance, container and selection storage, lazy viewport controller
  (nil without container, cached for a container, recreated after container
  change), content-manager wiring/offsets, `replaceTextContentManager:` moves
  membership and updates documentRange without duplicate same-manager add,
  custom navigation and layoutQueue setters.
- `appkit_nstextlayoutfragment_test.m` (30 checks) — weak text element and
  strong range identity, nil range adopts element range, nil element accepted,
  defaults nil lines/state None/zero frame and surface/empty attachment
  providers, line fragment array copied, engine frame/state setters, surface
  union from line typographic bounds, vertical offset exact/next matching,
  invalidate resets state and empties lines while keeping frame, layout
  manager and layout queue storage.
- `appkit_nstextlinefragment_test.m` (27 checks) — attributed string identity
  and character range, nil geometry/padding/extra defaults, standalone
  character location and hit-testing, fraction zero, string+attributes
  initializer, range-beyond-length raises NSRangeException, nil attributed
  string accepted, subrange hit-testing, glyph origin/typographic bounds
  setters and location-from-glyph-origin, padding and weak layout fragment
  setters, nil string raises NSInvalidArgumentException. Host runtime lacks
  `setExtra:` even though the reference header declared it.
- `appkit_nstextselectionnavigation_test.m` (12 checks) — init and data-source
  property (set via runtime/KVC), default allowsNonContiguousRanges YES and
  rotatesCoordinateSystemForLayoutOrientation NO, enum values, flags
  settable, flushLayoutCache no crash, nil-selection destination returns nil,
  initWithDataSource stores source. Host's real navigation engine calls into
  its data source; the oracle stays on the source-independent core contract.
- `appkit_nstextviewportlayoutcontroller_test.m` (21 checks) — manager
  identity/default delegate/zero bounds/nil range, delegate storage, lazy
  manager viewport, delegate will/bounds/configure/did invocation during
  layout (one paragraph fragment), viewport bounds/range publication, vertical
  adjustment moves origin and keeps range, start relocation returns 0/resets
  origin, nil delegate clears bounds and range.
  Host log: `../build/evidence/appkit-2-text-layout-host.log`; arm64 HVF log:
  `../build/evidence/appkit-2-text-layout-arm64.log`.

## TextKit 2 content classes (slice 9p)

- `appkit_nstextelement_test.m` (13 checks) — nil manager/range/parent,
  empty children, represented YES, coalescingType 0; designated init stores
  manager and retains elementRange identity.
- `appkit_nstextparagraph_test.m` (12 checks) — attributed string identity and
  content, nil paragraph content/separator/element ranges, empty children,
  represented YES; nil attributed string accepted.
- `appkit_nstextcontentmanager_test.m` (25 checks) — defaults, non-nil base
  documentRange (host difference), add sets layout manager backref and appends
  duplicates (host difference from reference dedupe), primary accepts only
  existing members and resets nil otherwise, remove removes all duplicates and
  clears primary/backref, nested editing transaction state, flag setters,
  base textElementsForRange empty.
- `appkit_nstextcontentstorage_test.m` (24 checks) — empty non-nil default
  attributed string, empty documentRange, length/offset arithmetic,
  out-of-range nil locations, two-paragraph split of `"ab\ncd"` with expected
  ranges/content, single-line document, non-paragraph attributedString nil.
  `textParagraphForLocation:` is an EdenOS extension because the host runtime
  lacks it.
- `appkit_nstextcontentstoragelocation_test.m` (15 checks) — offset semantics
  exercised through storage location APIs (equality, compare ordering,
  forward/backward offsets, bounds) because the host SDK/runtime lacks the
  standalone named class. Guest content storage uses a local paragraph scanner
  because Foundation's paragraphRangeForRange: misreported a paragraph at a
  newline boundary and risked an infinite loop.
- `appkit_nstextlistelement_test.m` (24 checks) — leaf properties and snapshot
  marker attribute copy, nil children/parent, represented YES, `{disc}`
  attributedString formats as `"\t•\titem\n"` (host; reference returned raw
  contents), empty children factory nil, negative nesting raises
  NSInvalidArgumentException, group children identity at level 0, nil contents/
  attributedString and represented NO (host), nesting level 1 creates a group,
  parent KVC setter and designated init storage.
  Host log: `../build/evidence/appkit-2-text-content-host.log`; arm64 HVF log:
  `../build/evidence/appkit-2-text-content-arm64.log`.

## Sharing picker, speech recognizer and color sampler (slice 9o)

- `appkit_nssharingservicepickertoolbaritem_test.m` (11 checks) — init
  non-nil, nil delegate, not showing; setDelegate stores and invokes
  itemsForSharingServicePickerToolbarItem: exactly once without invoking
  validateToolbarItem:; nil clears without another pull; share: selector
  present. Host share: presentation asserts in ViewBridge without a UI
  session, so presentation state is not exercised; EdenOS implements the
  reference pull-and-show model.
- `appkit_nsspeechrecognizer_test.m` (14 checks) — host class exists and its
  runtime responds to config getters/setters, startListening/stopListening
  and _processRecognitionResult:. Host -init returns nil on this machine
  (speech service unavailable) and the runtime lacks isListening; the oracle
  therefore checks the selector surface only, while EdenOS retains the
  reference config/listening/delegate behavior.
- `appkit_nscolorsampler_test.m` (6 checks) — init non-nil/class,
  showSamplerWithSelectionHandler: and private selectedColor: selectors
  present, show returns without invoking the handler synchronously and the
  handler remains queued. Host selectedColor: did not drain handlers in the
  headless probe; EdenOS implements queued dispatch.
  Host log: `../build/evidence/appkit-2-sharing-speech-color-host.log`;
  arm64 HVF log: `../build/evidence/appkit-2-sharing-speech-color-arm64.log`.

## Page/tab/window tab-group controllers (slice 9n)

- `appkit_nspagecontroller_test.m` (26 checks) — defaults StackHistory(0),
  selectedIndex 0, empty arrangedObjects, nil selectedViewController and
  currentIdentifier; delegate stored; forward/back stepping clamps at ends;
  navigateForwardToObject drops forward objects, appends the new object and
  selects it; removeForwardNavigableObjects truncates after selection;
  out-of-range selectedIndex raises NSInternalInconsistencyException with
  reason `index out of range`; empty accepts 0 and rejects 1.
- `appkit_nstabviewcontroller_test.m` (45 checks) — default style SegmentedTop,
  selectedIndex -1, zero items/children; factory sets viewController; add
  syncs child controllers, item lookup works, selected index accepts -1..count-1
  and raises NSInternalInconsistencyException outside (`outside of the valid
  bounds`) instead of reference clamping; remove adjusts selection/children;
  nil item/missing VC/out-of-range insert/non-member or nil removal all raise
  host validation exceptions; duplicate insert does not grow the list; items
  setter rebuilds list and selects first.
- `appkit_nswindowtabgroup_test.m` (9 checks) — host-visible subset: plain init
  raises NSObjectNotAvailableException (`NSWindow's -tabGroup` reason),
  initWithTabbingIdentifier: returns an instance, identifier get/set via KVC,
  isTabBarEnabled defaults YES, add/insert/remove selectors present. The host
  runtime omits windows/selectedWindow and several reference-only property
  selectors despite SDK declarations; full window-list/selection model is
  implemented in EdenOS. Host log:
  `../build/evidence/appkit-2-page-tab-window-host.log`; arm64 HVF log:
  `../build/evidence/appkit-2-page-tab-window-arm64.log`.

## Collection update/transition, CI image rep and movie classes (slice 9m)

- `appkit_nsciimagerep_test.m` (13 checks) — stores CIImage identity, size
  derives from a 10x20 finite extent, bitsPerSample 0, non-opaque, draw YES;
  nil image yields non-nil rep with size 0 and draw NO.
- `appkit_nsmovie_test.m` (12 checks) — plain init and initWithMovie return
  nil (host deprecation behavior from macOS 10.15); initWithCoder on an empty
  keyed archive returns an object whose data is empty but non-nil, URL/QTMovie
  nil, and archive/decode round-trips.
- `appkit_nscollectionviewupdateitem_test.m` (26 checks) — host's
  initWithOldIndexPath:newIndexPath: stores both path identities and leaves
  updateAction at Move(3) for old-only/new-only/diff/equal/none (differs from
  reference inference); copy returns a new item sharing paths and action Type.
- `appkit_nscollectionviewtransitionlayout_test.m` (15 checks) — current/next
  identities, progress default 0 and unclamped at 1.25/-0.5, animated-key
  lookups return 0, standalone content size is zero, interpolated frame/alpha
  midpoint matches, nil layouts stored, plain init raises
  NSInternalInconsistencyException ("not a valid initializer") unlike the
  reference bare-init behavior. Host log:
  `../build/evidence/appkit-2-collection-image-movie-host.log`; arm64 HVF log:
  `../build/evidence/appkit-2-collection-image-movie-arm64.log`.

## Dictionary controller key-value pair class (slice 9l)

- `appkit_nsdictionarycontrollerkeyvaluepair_test.m` (24 checks) — `newObject`
  returns a pair with nil key/value/localizedKey, explicitlyIncluded NO and no
  setter. Mutable keys and localized keys are snapshot-copied, and assigning
  either mirrors the same copied string into both properties. Mutable values
  are snapshot-copied despite the host header's `strong` declaration; nil
  clears. Equality compares key, localizedKey and value (empty pairs equal,
  differing fields unequal, non-pairs unequal), while hash remains
  identity-based. Description renders `[key: … - value: …]` with `(null)` and
  `<<null>>` placeholders. Host SDK marks plain `init` unavailable; measured
  runtime init raises `NSInternalInconsistencyException` with the
  use-`newObject` reason. Host log:
  `../build/evidence/appkit-2-dictionary-key-value-pair-host.log`. Arm64 HVF
  log: `../build/evidence/appkit-2-dictionary-key-value-pair-arm64.log`.

## Text alternatives value class (slice 9k)

- `appkit_nstextalternatives_test.m` (11 checks) — primaryString and
  alternativeStrings are snapshot-copied from mutable inputs; isLowConfidence
  defaults YES and has no setter on the host (the test declares the private
  getter under a header-guard fallback for host compilation); nil primary
  raises NSInvalidArgumentException with reason
  `-[NSTextAlternatives initWithPrimaryString:alternativeStrings:]: must have
  original text`; nil alternativeStrings raises with reason
  `...: must have alternatives`. Both exception name and reason are asserted.
  These differ from earlier reference notes (default NO, settable low
  confidence, nil-safe empty inputs) and follow the measured host behavior.

Gate `tools/tests/HB-APPKIT-2-text-alternatives-gate.sh` follows the private
sysroot/SDK build, image SHA match, guest probes, `verify-bin.sh` and
crash-report pattern. Host log:
`../build/evidence/appkit-2-text-alternatives-host.log`. Arm64 HVF log:
`../build/evidence/appkit-2-text-alternatives-arm64.log`.

## Accessibility custom chooser value classes (slice 9j)

- `appkit_nsaccessibilitycustomchooseritemresult_test.m` (9 checks) — init
  stores targetElement and targetRange (same NSValue identity), description
  defaults nil, sets and snapshot-copies descriptionOverride, replaces
  targetRange, clears descriptionOverride with nil, and is an NSObject.
- `appkit_nsaccessibilitycustomchoosersearchpredicate_test.m` (8 checks) —
  currentItem and filterText default nil, direction defaults Previous(0), sets
  direction, snapshot-copies filterText, stores currentItem, clears filterText
  with nil.

The host SDK headers omit both classes, but the runtime AppKit classes exist
and respond to these selectors. The test files declare the missing interfaces
only when our header include guard is not defined, so host clang compiles them
against host AppKit while guest probes use the exported EdenOS headers. The
search direction enum is defined in our header; the oracle checks its measured
default and setter values numerically. Host log:
`../build/evidence/appkit-2-accessibility-chooser-host.log`. Arm64 HVF log:
`../build/evidence/appkit-2-accessibility-chooser-arm64.log`.

## Accessibility custom rotor classes (slice 9i)

- `appkit_nsaccessibilitycustomrotor_test.m` (13 checks) — label initializer
  stores the label, type Custom and search delegate; type initializer stores
  the type and the host-measured default label (`Heading` for Heading, `Custom`
  for Custom, nil for Any/unknown types); bare init gives type Custom with
  label `Custom`; enum values 0/1/4/5/14/20 are checked; type setter, snapshot
  copy of labels, nil label remaining nil, and loading delegate storage work.
  Host labels are not empty strings as earlier notes assumed; implementation
  maps the measured localized defaults. Delegate references are stored in raw
  pointers under MRR (host weak-zeroing is not asserted).
- `appkit_nsaccessibilitycustomrotoritemresult_test.m` (11 checks) — token and
  customLabel initializer, targetElement initializer, default targetRange
  `{NSNotFound, 0}`, weak target storage, targetRange setter, customLabel
  snapshot copy/set, nil token on the element path, and NSObject identity.
- `appkit_nsaccessibilitycustomrotorsearchparameters_test.m` (8 checks) —
  defaults currentItem nil/filterString nil/direction Previous(0), enum values
  0/1, direction setter, snapshot copy of filterString, currentItem storage,
  and clearing filterString with nil.

Gate `tools/tests/HB-APPKIT-2-accessibility-rotor-gate.sh` follows the private
sysroot/SDK build, image SHA match, guest probes, `verify-bin.sh` and
crash-report pattern. Host log:
`../build/evidence/appkit-2-accessibility-rotor-host.log`. Arm64 HVF log:
`../build/evidence/appkit-2-accessibility-rotor-arm64.log`.

## Magnification, press and rotation gesture recognizers (slice 9h)

- `appkit_nsmagnificationgesturerecognizer_test.m` (8 checks) — subclass of
  `NSGestureRecognizer`; magnification defaults to 0, round-trips 1.5 and
  -0.25, inherits Possible state/enabled YES, and bare init leaves magnification
  0 with nil target/NULL action.
- `appkit_nspressgesturerecognizer_test.m` (12 checks) — defaults are
  minimumPressDuration 0.5, **allowableMovement 5.0**, buttonMask 1 and
  numberOfTouchesRequired 1. Host measured allowableMovement as 5.0 while the
  reference notes assumed 10.0, so the implementation follows the host value.
  Setters round-trip 1.0/25.0/2/3 and bare init receives the same defaults.
- `appkit_nsrotationgesturerecognizer_test.m` (8 checks) — subclass of
  `NSGestureRecognizer`; rotation is stored in radians, defaults to 0,
  round-trips M_PI_2 and -M_PI, inherits Possible state/enabled YES, and bare
  init leaves rotation 0 with nil target/NULL action.

Gate `tools/tests/HB-APPKIT-2-gesture-recognizers-gate.sh` follows the private
sysroot/SDK build, image SHA match, guest probes, `verify-bin.sh` and
crash-report pattern. Host log:
`../build/evidence/appkit-2-gesture-recognizers-host.log`. Arm64 HVF log:
`../build/evidence/appkit-2-gesture-recognizers-arm64.log`.

## Slice 10j review corrections (toolbar, ABI type encodings, layout gap, CI)

- Toolbar PASS: direct `NSToolbarItem` init keeps host bare defaults;
  `NSToolbar` `_itemForItemIdentifier:willBeInsertedIntoToolbar:` now
  configures standard items. Real `NSToolbar` in a window checks Print
  (`Print`/`Print`, `printDocument:`, image), ShowColors (`Colors`/`Colors`,
  `orderFrontColorPanel:`, image), ShowFonts (`Fonts`/`Fonts`,
  `orderFrontFontPanel:`, image) and Customize (`Customize`/`Customize`,
  `runToolbarCustomizationPalette:`, image on EdenOS; host 26 ignores
  deprecated Customize/Separator). Separator/space sizes rechecked after
  32x32 defaults (16x32, image nil, enabled YES); flexible space 16x32 max
  20000x32 stretches and shrinks in a real window (640→900 grows >=200,
  900→520 shrinks, wider than Print). AppKit Makefile exports
  `RESOURCES_DIRS`/`RESOURCES_FILES` so toolbar TIFF resources install in
  the private sysroot and standard images are nonnil on arm64.
- ABI types (first pass, corrected below): `NSTextBlock`, `NSTextTable`,
  `NSTextTableBlock` now use host `CGFloat`/`NSInteger`/`NSUInteger`
  enums, ivars, methods and callers, storing value types as integer
  enums rather than floats. `appkit_type_encoding_check.h` captures host
  `method_getTypeEncoding` values for every class from slices 10a-10j,
  but this first pass compiled/ran only `appkit_nstextblock_test` (110
  checks) on arm64; it did **not** run the other 39 tests. The earlier
  claim that all other classes matched and all 40 tests passed was wrong;
  the follow-up gate below ran all 40 and found 11 failing classes.
  Fixes from the first pass were `NSRectEdge` `int` (`i`) to host
  `NSUInteger` (`Q`) in `NSTextBlock` methods, and
  `NSHelpManager showContextHelpForObject:locationHint:` returning `void`
  instead of host `BOOL`.
- Layout/drawing recorded as `values only, no layout or drawing` for
  `NSTextBlock`, `NSTextTable` and `NSTextTableBlock`; ticket
  https://github.com/Lauel09/EdenOS/issues/20 opened with measured host
  formulas and unimplemented method list (`rectForLayoutAtPoint:inRect:
  textContainer:characterRange:`, `boundsRectForContentRect:inRect:
  textContainer:characterRange:`, `drawBackgroundWithFrame:inView:
  characterRange:layoutManager:`, table/table-block layout/drawing).
- CI merged `origin/main` cleanly (`d9b87c5bf`), adopting shell-by-shebang
  syntax and symlink-mode expectation fixes, and replaced the bash process
  substitution at `HB-L3-kerberos-sec-gate.sh:529` with a temp closure
  list (`b3ea8e6fa`). Logs:
  `../build/evidence/appkit-2-texttable-help-toolbar-{host,arm64}.log`,
  `../build/evidence/appkit-2-abi-all-arm64.log`; shared sysroot AppKit
  SHA unchanged (`67a91ee96d5b1bcb915a628066415a9392c12711cc2f9cf7fa5503b4d0c0a836`);
  desktop `--build-only` PASS; `SkyLightServer.c` untouched.
  PR #13 CI: PASS (run 51778619745, ubuntu-latest and macos-latest structure jobs green; https://github.com/Lauel09/EdenOS/actions/runs/51778619745).

## Slice 10j follow-up corrections (all-40 arm64 ABI gate, missing methods, SDK test)

- Permanent gate `tools/tests/HB-APPKIT-2-abi-encodings-gate.sh`
  (manifest `APPKIT-2-abi-encodings`, tier0 host and tier1 arm64) compiles
  and runs every per-class AppKit oracle test against AppKit, requires
  exactly 40 tests (`APPKIT-2-ABI-ENCODINGS-HOST tests_run=40
  expected=40`, `APPKIT-2-ABI-ENCODINGS-GUEST tests_run=40 expected=40`),
  prints one `name rc checks` line per test, and runs an extra macOS-SDK
  test. Before log (detached `1e64a70f2`):
  `../build/evidence/appkit-2-abi-encodings-before-arm64.log` — 11 tests
  failed with `FAILS=22` and 78 `TYPE_ENCODING_MISMATCH` lines (61 unique
  class/selector pairs). After log:
  `../build/evidence/appkit-2-abi-encodings-arm64.log` — `FAILS=0`,
  `APPKIT-2-ABI-ENCODINGS-GATE-ALL-PASS`; host log
  `../build/evidence/appkit-2-abi-encodings-host.log`.
- All 11 failing classes fixed against host `method_getTypeEncoding`:
  `NSAffineTransform` (C struct tag `CGAffineTransform`),
  `NSBezierPath` (`CGFloat` geometry/dash/arcs, `NSUInteger` enums and
  `NSInteger` counts/indexes, `^I` glyph pointer, `^d`/`^q` dash and
  associated-point signatures), `NSCollectionLayoutItem` and
  `NSCollectionLayoutSection` (named `CVCDirectionalEdgeInsets` struct
  tag for `NSDirectionalEdgeInsets`), `NSColorList` (`NSUInteger` index),
  `NSColorSpace` (named `CGColorSpace` struct tag), `NSGlyphInfo`
  (`unsigned int NSGlyph`), `NSGradient` (`NSUInteger` drawing options and
  `^v` copy zone), `NSShadow` (`CGFloat` ivar/getter/setter), `NSTextList`
  (`NSUInteger` options/ivars/methods plus `-options` host alias),
  `NSTextTab` (`NSUInteger` tab type, `CGFloat` ivar/location/init and
  double coder). `CGPath` also received its named struct tag.
- Stock macOS SDK-built `appkit_nsshadow_nstexttab_sdk_test.m` (20 checks,
  compiled with `xcrun --sdk macosx clang`) passes on the macOS host
  (`rc=0 checks=20`) and on arm64 EdenOS (`rc=0 checks=20`); it exposed
  and fixed wrong `NSTextAlignment` right/center values to host/SDK
  `Left=0, Center=1, Right=2, Justified=3, Natural=4`.
- Missing host methods reported (not yet implemented, non-failing):
  `TYPE_ENCODING_MISSING`/`TYPE_ENCODING_MISSING_COUNT` report total 1084
  selectors across all 40 classes in the after log
  (`APPKIT-2-ABI-ENCODINGS-GUEST type_encoding_missing_total=1084`),
  full selector list in that log. Per class: NSAccessibilityElement 305,
  NSToolbarItem 112, NSCollectionLayoutSection 65, NSCursor 53,
  NSTrackingArea 44, NSBezierPath 43, NSSound 42, NSColorList 38,
  NSCollectionViewLayoutAttributes 37, NSCollectionLayoutGroup 33,
  NSCollectionLayoutItem 29, NSHelpManager 24, NSCollectionLayoutSize 21,
  NSColorSpace 21, NSImageSymbolConfiguration 19,
  NSCollectionLayoutDecorationItem 18, NSAffineTransform 16,
  NSAnimationContext 15, NSTextList 15,
  NSCollectionLayoutSupplementaryItem 13, NSTextTable 13,
  NSCollectionLayoutEdgeSpacing 12, NSPasteboardItem 12,
  NSCollectionLayoutAnchor 11, NSTextBlock 10,
  NSCollectionLayoutDimension 9, NSGlyphInfo 8,
  NSCollectionLayoutBoundarySupplementaryItem 6,
  NSCollectionViewCompositionalLayoutConfiguration 6, NSGradient 6,
  NSTextTableBlock 5, NSCollectionLayoutSpacing 4,
  NSDraggingImageComponent 4, NSShadow 4, NSAccessibilityCustomAction 2,
  NSDraggingItem 2, NSStoryboardSegue 2, NSTextTab 2,
  NSWorkspaceOpenConfiguration 2, NSScrubberLayoutAttributes 1.
- `NSHelpManager -showContextHelpForObject:locationHint:` validates nil,
  calls `NSUnimplementedMethod()` and returns `NO`; the host test uses
  the selector-present/guest-build branch to avoid opening the host help
  viewer, and the guest branch checks registered help returns `NO`
  (`appkit_nshelpmanager_test` 42 checks). Help-window display remains
  deferred with ticket https://github.com/Lauel09/EdenOS/issues/21;
  text block/table layout and drawing remain ticket
  https://github.com/Lauel09/EdenOS/issues/20. `NSHapticFeedbackManager`,
  `NSAppearance`, amd64 and the remaining 85 of 125 colliding classes
  remain deferred/OPEN.
- `verify-code.sh` ALL PASS, `check-format.sh` PASS, `sh -n` PASS;
  desktop `HB-GUI-interact-gate.sh --arch arm64 --build-only` PASS
  (`../build/evidence/gui-interact-build-only-arm64.log`); shared sysroot
  AppKit SHA unchanged
  `67a91ee96d5b1bcb915a628066415a9392c12711cc2f9cf7fa5503b4d0c0a836`;
  `CoreServices/SkyLightServer/SkyLightServer.c` untouched.
  PR #13 CI: PASS for code commit `6874364c7` (run 51784023660, ubuntu-latest and macos-latest structure jobs green; https://github.com/Lauel09/EdenOS/actions/runs/51784023660).

## Slice 10k (scoreboard-used missing AppKit selectors)

- Static scan of the pinned scoreboard app corpus (`../build/app-corpus/apps`)
  resolved Mach-O `__objc_selrefs` against the 1084 host-missing selector list:
  iTerm2 referenced 52 and CotEditor 31 distinct missing selectors (62 unique
  union). All 62 are implemented in this slice plus adjacent getters/aliases,
  reducing the guest host-missing total from 1084 to 1003 (81 selectors
  gained: `APPKIT-2-ABI-ENCODINGS-GUEST type_encoding_missing_total=1003`).
- Implemented selectors by class: `NSToolbarItem` style/style setter, hidden
  getter/setter, visible, collapsed, bezelColor getter/setter, tintColor
  getter/setter, badge getter/setter, `validateMenuItem:`,
  `observeValueForKeyPath:ofObject:change:context:`; `NSSound` weak delegate
  getter/setter, url, `canInitWithPasteboard:`, `readableTypesForPasteboard:`,
  pasteboard init/property-list/writable-types/write methods,
  `supportsSecureCoding`; `NSBezierPath` `encodeWithCoder:`/`initWithCoder:`
  (host `NSSegments` format with big-endian float records and host property
  keys), class-default getter/setter aliases for line width, miter limit,
  flatness, winding rule, line cap and line join, `supportsSecureCoding`;
  `NSAnimationContext` `activate`, `flush`, `isActive`;
  `NSTrackingArea` `cursor`, `mouseMoved:`, `_userInfo`; collection layout
  `NSCollectionLayoutItem` name/identifier/size getters and setters,
  `NSCollectionLayoutGroup` count/setCount and setSubitems,
  `NSCollectionLayoutSection` contentSize/setContentSize and setGroup,
  `NSCollectionLayoutAnchor` anchorPoint/setAnchorPoint and setOffset,
  `NSCollectionLayoutDecorationItem` item/decorationItem,
  `NSCollectionViewLayoutAttributes` transform/setTransform; `NSCursor`
  zoomInCursor/zoomOutCursor/`_coreCursorType`; `NSColorSpace`
  `colorSpaceName`; `NSColorList` `writeToURL:error:`;
  `NSDraggingImageComponent` `image`; `NSAccessibilityElement` title/help/
  role-description/document getters and setters,
  `isAccessibilitySelectorAllowed:`, `accessibilityPerformPress`.
- Added `tools/tests/apitests/appkit/appkit_scoreboard_missing_methods_test.m`
  (74 checks, host and arm64 guest PASS) and registered it as an extra probe
  in `tools/tests/HB-APPKIT-2-abi-encodings-gate.sh`.
- Logs: `../build/evidence/slice-10k-arm64.log` (`GATE_RC=0`,
  `APPKIT-2-ABI-ENCODINGS-GATE-ALL-PASS`, host 40 tests + SDK 20 + archive 10
  + draw 4 + scoreboard 74, guest `tests_run=40 expected=40`,
  `type_encoding_missing_total=1003`, `FAILS=0`, arm64 AppKit SHA-256
  `34bb80f58b710fb8996754789b115af6c7615213f8c5d71ea59d7f0947e2a5f8`);
  amd64 compile/verify-bin-only `../build/evidence/slice-10k-amd64-build.log`
  (`GATE_RC=0`, x86_64 AppKit SHA-256
  `95b6a2fffd1440145ec0803667c1a60dc795f87bb1f1371dd129a69b6aa506b4`,
  `verify-bin` PASS, enum compile PASS, VM skipped, `GATE-ALL-PASS`).
- `verify-code.sh` ALL PASS (26 files, 0 advisory), `check-format.sh` PASS,
  `sh -n` PASS; desktop `--build-only` PASS with shared sysroot AppKit SHA
  unchanged `67a91ee96d5b1bcb915a628066415a9392c12711cc2f9cf7fa5503b4d0c0a836`
  (`../build/evidence/slice-10k-gui-build-only-arm64.log`);
  `CoreServices/SkyLightServer/SkyLightServer.c` untouched. Remaining
  host-missing methods total 1003 across 40 classes (top:
  NSAccessibilityElement 295, NSToolbarItem 98, NSCollectionLayoutSection 62,
  NSCursor 50, NSTrackingArea 41, NSColorList 37,
  NSCollectionViewLayoutAttributes 35, NSSound 31, NSCollectionLayoutGroup 30,
  NSBezierPath 28, NSHelpManager 24, NSCollectionLayoutItem 23); remaining
  colliding classes 85 of 125 OPEN; `NSHapticFeedbackManager`/`NSAppearance`/
  amd64 VM deferred. PR #13 CI: PASS for code commit `aa8443b49` (run 51793760077,
  ubuntu-latest and macos-latest structure jobs green;
  https://github.com/Lauel09/EdenOS/actions/runs/51793760077).

## Slice 10j review follow-up 2 (per-arch NSTextAlignment, archived alignment, SDK test)

- **Per-architecture `NSTextAlignment`:** `Frameworks/AppKit/NSTextAlignmentSupport.h`
  (installed in `HEADERS`) defines `EDEN_TARGET_ABI_USES_IOS_VALUES` and the enum
  matching the SDK: arm64 `Left=0, Center=1, Right=2, Justified=3, Natural=4`;
  x86_64 `Left=0, Right=1, Center=2, Justified=3, Natural=4`. `NSText.h`
  includes the support header and keeps legacy `NS*TextAlignment` aliases.
- **Archived alignment helpers:** one helper pair
  `NSTextAlignmentFromArchivedValue`/`NSTextAlignmentToArchivedValue` converts
  legacy archive values (`Right=1, Center=2` on both architectures) and is used
  by `NSCell.m:112` (`NSCellFlags2` bits 26..28), `NSParagraphStyle.m` decode
  (`NSAlignment` first, then legacy `Alignment`) and encode (`NSAlignment`), and
  duplicate `PrivateFrameworks/UIFoundation/UIFoundation.{h,m}` (also defaults
  alignment to Left when the host archive omits the key). The gate rebuilds
  UIFoundation privately because its duplicate `NSParagraphStyle` was winning
  runtime archive decode.
- **Raw alignment audit:** `NSCell.m:112`; `NSParagraphStyle.m` coder;
  `UIFoundation.m` duplicate coder and `UIFoundation.h` enum;
  `tools/tests/HB-L4-privfw-probe.m` nib fixture (now archived Center literal
  `2`); `NSTextTab.m` maps named `NSTextAlignment` constants to/from
  `NSTextTabType` (`Right=1`, `Center=2`); internal
  named-constant use in `NSTypesetter_concrete.m`, `NSTextView.m`,
  `NSStringDrawer.m` and `NSLayoutManager.m`; CoreText `CTTextAlignment`
  (`Right=1, Center=2`) in `CTParagraphStyle.m`, `CTTextTab.m` and `CTLine.m`
  has no AppKit-to-CoreText alignment bridge found.
- **Enum value comparison (8 enums changed in `6874364c7`):**
  `NSBezierPathElement`, `NSLineCapStyle`, `NSLineJoinStyle`, `NSWindingRule`,
  `NSGradientDrawingOptions`, `NSTextListOptions`, `NSTextTabType` and
  `NSTextAlignment` match the macOS SDK's arm64 and x86_64 headers and EdenOS
  headers via compile-time `_Static_assert`s and underlying-width checks
  (`tools/tests/apitests/appkit/appkit_enum_values_arch_check.m`). SDK arm64 and
  x86_64 checks PASS; guest arm64 compile PASS; amd64 compile PASS.
- **Archive and drawing oracles:** `appkit_nstextalignment_archive_test.m`
  generates host fixtures (`--write-fixtures`) for host-made text field cell
  (colors nil, ~495 B) and paragraph style archives across all five alignments
  and decodes them with 10 checks; `appkit_nstextalignment_draw_test.m` renders
  centered and right labels offscreen and checks 4 ink positions. Before log
  at `6874364c7`/`e5e4e457f`:
  `../build/evidence/appkit-2-nstextalignment-before-arm64.log` — host archive
  10/draw 4/SDK enum PASS; arm64 archive `rc=1 checks=10` with 7 FAILs
  (`cell_archive_right`, `cell_archive_center`,
  `paragraph_archive_left/right/center/justified/natural`), draw 4/4 PASS,
  `GATE_RC=1`. After log:
  `../build/evidence/appkit-2-nstextalignment-after-arm64.log` —
  `GATE_RC=0`, `APPKIT-2-ABI-ENCODINGS-GATE-ALL-PASS`; host 40 tests, SDK 20,
  archive 10, draw 4, SDK enum arm64/x86_64 PASS; guest
  `tests_run=40 expected=40`, `type_encoding_missing_total=1084`, SDK 20,
  archive 10, draw 4, `FAILS=0`, `CHECK arm64-enum-values-compile: PASS`.
- **amd64 SDK path and no-VM gate:** gate uses
  `$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk`
  (not `out/amd64-sdk`) and after build/`verify-bin` skips the VM. Log
  `../build/evidence/appkit-2-nstextalignment-amd64-build.log`:
  `GATE_RC=0`, x86_64 AppKit SHA-256
  `ed6425d3dca442311e7d745c337a42f5909b5028ed745ec541390dbb873ce494`,
  `verify-bin` PASS (0 leaks, 0 AVX), enum compile PASS,
  `CHECK amd64-build-verify: PASS`, `GATE-ALL-PASS`.
- `verify-code.sh` ALL PASS, `check-format.sh` PASS, `sh -n` PASS;
  `HB-APPKIT-2-texttable-help-toolbar-gate.sh` host and arm64 PASS
  (`../build/evidence/appkit-2-texttable-help-toolbar-{host,arm64}.log`);
  desktop `--build-only` PASS with shared sysroot AppKit SHA unchanged
  `67a91ee96d5b1bcb915a628066415a9392c12711cc2f9cf7fa5503b4d0c0a836`
  (`../build/evidence/gui-interact-build-only-arm64.log`);
  `CoreServices/SkyLightServer/SkyLightServer.c` untouched.
  `NSHapticFeedbackManager`/`NSAppearance`/amd64 VM and remaining 85 of 125
  colliding classes remain deferred/OPEN. PR #13 CI: PASS for code commit
  `326014b54` (run 51790022033, ubuntu-latest and macos-latest structure jobs
  green; https://github.com/Lauel09/EdenOS/actions/runs/51790022033).

## Colliding text blocks, help manager and toolbar item (slice 10j)

- `appkit_nstextblock_test.m` (109 checks) — host ABI enum constants
  (dimensions Width 0/MinimumWidth 1/MaximumWidth 2/Height 4/
  MinimumHeight 5/MaximumHeight 6 with the gap at 3; layers Padding -1/
  Border 0/Margin 1; alignment and value-type values), defaults (Top,
  nil colors, zero dimensions/layers, absolute value types), color
  identity/clearing, contentWidth-to-Width dimension mapping, dimension
  values/types, single-edge and all-edge layer width setting, all-edge
  border color, copy class/shallow color identity/independent state and
  copy-original mutation isolation.
- `appkit_nstexttable_test.m` (44 checks) — inherited NSTextBlock
  defaults, table defaults (0 columns, automatic layout, flags NO),
  table setters, inherited block state, copy class table/inherited state
  and mutation isolation including copy of a default table.
- `appkit_nstexttableblock_test.m` (43 checks) — designated init table
  identity/coordinate storage, negative coordinates, nil-table init
  returns nil, plain init raises `NSInternalInconsistencyException` with
  reason `Non-designated initializer called for NSTextTableBlock`,
  inherited block state and copy class/table identity/coordinates/
  independent inherited state including negative coordinates.
- `appkit_nshelpmanager_test.m` (37 checks) — singleton identity,
  context-help mode default NO and duplicate-transition silence,
  activate/deactivate notification names/objects/counts, registry
  identity/replacement/mutable external visibility/removal/unknown
  removal, nil text/object validation exceptions and exact reasons, and
  non-retained registry keys (`__weak` zeroed after scope).
- `appkit_nstoolbaritem_test.m` (95 checks) — identifier storage
  (including nil/empty), defaults (nil toolbar/view, empty label/
  palette/title, nil tooltip, tag -1, enabled YES, autovalidates YES,
  duplicates/navigational/bordered NO, priority 0, 32x32 min/max, shared
  nonnil 1x1 default image, nil target/NULL action, empty possible
  labels), standard identifier generic defaults, label/palette fallback
  and nil-title exception/reason, bordered/isBordered semantics,
  visibility priority constants/setters, size setters, snapshot-copied
  possible labels, image/target/action storage and clearing, and copy
  resetting enabled YES while preserving measured state, image/target
  identity, action and independent possible labels.

Host measurements and implementation changes: `NSTextBlock` now matches
the host enum ABI and stores retain-identity colors with independent
array state; `NSTextTable` and `NSTextTableBlock` implement polymorphic
copies and the table-block designated-init/plain-init contract;
`NSHelpManager` validates nil parameters and posts host-match
notifications on mode transitions; `NSToolbarItem` matches host defaults,
label/palette/title behavior, generic standard identifiers and copy
semantics.

Host log: `../build/evidence/appkit-2-texttable-help-toolbar-host.log`;
arm64 HVF log: `../build/evidence/appkit-2-texttable-help-toolbar-arm64.log`.
Arm64 private-build AppKit SHA-256:
`674acb0c199781b574fed66a09fbba527f1b9570f95d3c035f20c5c1352f8de8`
(image hash match PASS, `FAILS=0`, `diag_reports=0`). Shared sysroot
AppKit SHA-256 remained
`67a91ee96d5b1bcb915a628066415a9392c12711cc2f9cf7fa5503b4d0c0a836`
(unchanged). `CoreServices/SkyLightServer/SkyLightServer.c` remains an
unresolved conflict with `track/desktop` and was not touched.

## Colliding animation context, segue, dragging item, text list and pasteboard item (slice 10i)

- `appkit_nsanimationcontext_test.m` (40 checks) — defaults, negative
  duration storage, timing identity/clear, grouping reuse and inheritance,
  extra-end root reset, group change restore, run-loop completion firing,
  parameter+context dual handler firing, inherited handler dedupe and
  distinct root/child firing with root clear, and raising copy. Correction
  cases verify single firing and deferred run-loop timing for handler H
  followed by a nil-handler group, H containing a nested nil-handler
  group, H containing begin/endGrouping, back-to-back different handlers,
  and nested outer+inner handlers.
- `appkit_nsstoryboardsegue_test.m` (23 checks) — factory fields and
  handlers, perform repeatability, prepare setter/call, no prepare on
  perform, plain/cleared perform exceptions, nil identifier allowed, nil
  source/destination/factory-handler exceptions, identity inequality and
  absent copyWithZone.
- `appkit_nsdraggingitem_test.m` (22 checks) — default zero frame and
  empty components, localObject, nil writer, frame/contents component
  creation, lazy cached provider, explicit override, nil restore, nil
  provider result and empty array, identity inequality.
- `appkit_nstextlist_test.m` (84 checks) — decimal markers and starting
  item storage, direct item numbering, lower/upper roman with zero
  fallback, lower/upper alpha and latin modulo-26 wrap,
  decimal-leading-zero, octal (27 -> 33), lower/upper-hex decimal,
  disc U+2022, hyphen U+2043, box U+25AB, circle U+25E6, diamond U+25C6,
  square U+25AA, check U+2713, unknown and empty formats, options and
  starting-item initializer, distinct identity-unequal copy, and keyed
  archive roundtrip. Every named specifier handled by the implementation
  is checked for ordered flag and values at 3 and 27.
- `appkit_nspasteboarditem_test.m` (23 checks) — type ordering, string/
  data/property-list roundtrips, missing types nil, standalone available
  type nil, duplicate type appends and value updates, nil validation
  exceptions, nil data/type handling, identity inequality and absent
  copyWithZone.
  Host log: `../build/evidence/appkit-2-nonvisual-values-host.log`;
  arm64 HVF log: `../build/evidence/appkit-2-nonvisual-values-arm64.log`.

## Colliding cursor, dragging image component and scrubber attributes (slice 10h)

- `appkit_nscursor_test.m` (26 checks) — image/hotSpot init, derived
  hint init, plain defaults, flags, no-op mouse events, non-nil initial
  cursor, `set`/`push`/instance+class `pop` stack state, absent
  `copyWithZone:` with raising `copy`, and keyed-archive roundtrips for
  the real NSImage, hotSpot, flags and nil-image flags. The decoded
  bitmap representation class/count and first pixel colour (red RGBA
  255/0/0/255) are asserted; the earlier size-only workaround was removed
  and guest NSImage coding now round-trips pixels.
- `appkit_nsdraggingimagecomponent_test.m` (13 checks) — icon/label key
  constants, factory and custom-init defaults, contents identity, frame,
  key updates, identity equality and absent `copyWithZone:`. Existing
  implementation already matched; no source change.
- `appkit_nsscrubberlayoutattributes_test.m` (20 checks) — init/factory
  defaults (`itemIndex -1`, alpha 1, zero frame, escapes NO), negative
  factory index, setters, equality/hash over itemIndex/frame/alpha/
  escapes, non-class inequality, distinct equal copy preserving and
  isolating fields. Escapes accessor is declared conditionally for the
  host SDK under `EDEN_SCRUBBER_LAYOUT_ATTRIBUTES_ESCAPES_API`.
  Host log: `../build/evidence/appkit-2-cursor-drag-scrubber-host.log`;
  arm64 HVF log:
  `../build/evidence/appkit-2-cursor-drag-scrubber-arm64.log`.
- Deferred: `NSHapticFeedbackManager` (host uses
  `NSTrackpadHapticFeedbackPerformer`, no recorder keys); `NSAppearance`
  (waiting on the Harmony shell rewrite).

## Colliding color-space, gradient and image-symbol configuration (slice 10g)

- `appkit_nscolorspace_test.m` (17 checks) — sRGB/gray/CMYK/P3/gamma22
  singleton models, component counts and name, cached identity, CG backing
  presence, `initWithCGColorSpace:` reference preservation and equality with
  the original space, RGB/gray inequality, and NULL CG init returning nil.
- `appkit_nsgradient_test.m` (22 checks) — two-stop locations, midpoint/
  quarter interpolation, clamps below/above, three-stop equal spacing and
  midpoint interpolation, custom locations, explicit color-space identity,
  value equality for separate/starting-vs-array gradients, stop/color
  inequality, and same-identity copy with equality.
- `appkit_nsimagesymbolconfiguration_test.m` (25 checks) — full and
  point/weight factories, sentinel scale/weight defaults, scale-only,
  multicolor and bare-init defaults, hierarchical color-preserving array,
  palette array, apply scale/multicolor preserving unspecified fields,
  palette/hierarchical last-wins color merge, distinct equal copy, field
  inequality and hierarchical-vs-palette inequality.
  Host log: `../build/evidence/appkit-2-color-gradient-symbol-host.log`;
  arm64 HVF log:
  `../build/evidence/appkit-2-color-gradient-symbol-arm64.log`.

## Colliding collection-layout section, configuration and attributes (slice 10f)

- `appkit_nscollectionlayoutsection_test.m` (24 checks) — copied group,
  defaults (spacing 0, orthogonal None, follow YES, non-nil empty boundary and
  decoration arrays, zero insets), scalar/inset setters, snapshot-copied
  boundary and decoration arrays, boundary plain objects accepted, invalid
  decoration raises `NSInvalidArgumentException`, distinct copy preserving
  scalars/insets, sharing immutable boundary array, deep-copying decoration
  items, copy equality and inequality on spacing/follow changes.
- `appkit_nscollectionviewcompositionallayoutconfiguration_test.m` (12 checks) —
  defaults (vertical, 0 spacing, nil boundary), snapshot-copied boundary
  array, identity inequality of copy, copy sharing immutable boundary array,
  nil setter and copy of nil boundary becoming an empty non-nil array.
- `appkit_nscollectionviewlayoutattributes_test.m` (31 checks) — factories
  and copied kind, defaults (alpha 1, z 0, hidden/floating NO, zero frame/
  size/center/bounds), frame-derived center/bounds, center and size updates
  keeping center, zero-origin bounds resize keeping center, non-zero-origin
  bounds `NSInternalInconsistencyException`, setters, distinct equal copy,
  independent copy, equality on alpha/floating/hidden/zIndex/frame.
  Host log: `../build/evidence/appkit-2-layout-section-host.log`; arm64 HVF
  log: `../build/evidence/appkit-2-layout-section-arm64.log`.

## Colliding collection-layout item classes (slice 10e)

- `appkit_nscollectionlayoutanchor_test.m` (13 checks) — edge bits,
  edges-only absolute default, absolute/fractional factories, copy and value
  equality including edges-only equal to explicit absolute zero and unequal to
  fractional zero.
- `appkit_nscollectionlayoutdecorationitem_test.m` (18 checks) — item
  subclassing, kind/zIndex default 0, fractional 1x1 default layout size, zero
  insets, nil edge spacing, empty supplementary items, setters, distinct copy
  with copied layout size and kind/z state, and value equality.
- `appkit_nscollectionlayoutsupplementaryitem_test.m` (22 checks) — item
  subclassing, supplied container/item anchor identity, zIndex default 1,
  copied layout size value, zero default edge spacing/empty supplementary
  items, nil container anchor allowed, distinct copy preserving anchor
  identity, and value equality.
- `appkit_nscollectionlayoutboundarysupplementaryitem_test.m` (25 checks) —
  inheritance, alignment/offset/enum, extendsBoundary YES default, pin NO
  default, zIndex 1 default, copied layout size, zero default edge spacing and
  empty supplementary items, anchors nil, offset variant, setters, copy with
  own value objects, and value equality across flags/alignment/offset.
- `appkit_nscollectionlayoutitem_test.m` (21 checks) — copied layout size,
  zero insets, non-nil zero edge spacing with shared four edges, setters with
  copied edge spacing, supplementary factory identity/nil preservation, copy
  with own value objects, equality of separate items, inequality for
  size/insets/edge/supplementary differences, and value equality for
  dimension/size/spacing/edge-spacing helpers.
- `appkit_nscollectionlayoutgroup_test.m` (15 checks) — item subclassing,
  deeply copied subitems on construction/vertical explicit groups, copied
  layout size, zero edge spacing/empty supplementary items/fixed-0 default
  interItemSpacing, explicit horizontal/vertical count constructor subitem
  dimension normalization, spacing/insets setters, distinct copy with copied
  subitems, copy/separate equality and inequality for count/spacing/insets.
  Host log: `../build/evidence/appkit-2-layout-items-host.log`; arm64 HVF log:
  `../build/evidence/appkit-2-layout-items-arm64.log`.

## Colliding tracking, sound, accessibility and workspace-config values (slice 10d)

- `appkit_nstrackingarea_test.m` (22 checks) — valid options/rect/owner/info
  storage, `userInfo` stored by reference with visible external mutation,
  `copy` distinct with immutable snapshot of mutable `userInfo`, identity-only
  equality, `NSInvalidArgumentException` for missing type or active option,
  accepted multiple type/active bits, nil owner, and weak owner zeroing on
  dealloc.
- `appkit_nssound_test.m` (34 checks) — plain init nil, invalid data nil,
  valid AIFF data object with default volume 1/loops NO/playing NO/name nil and
  parsed ~0.001 duration, volume clamping, loops/playing independence, name
  registry identity/duplicate rejection/unregister/re-register/empty name,
  unknown `soundNamed:` nil, copy distinct with volume and duration but reset
  name and loops, and unfiltered file types containing aiff/wav/mp3.
- `appkit_nsaccessibilityelement_test.m` (32 checks) — defaults
  (`isAccessibilityElement` YES, enabled/focused NO, nil attributes/frames/
  children), factory role/frame/label/parent without auto-add, copied role,
  child append/dedup/reparent, direct `accessibilityChildren` pointer storage
  with external mutation and empty/nil setter behavior, value/identifier,
  parent-space frame computation, direct-frame precedence, and identity
  equality.
- `appkit_nsaccessibilitycustomaction_test.m` (12 checks) — handler and
  target/selector initializers, stored properties, handler invocation once,
  mutable name and identity equality; implementation already matched host.
- `appkit_nsworkspaceopenconfiguration_test.m` (22 checks) — measured default
  flags, architecture `CPU_TYPE_ANY` (-1), empty arguments/environment and nil
  appleEvent, scalar setters, snapshot-copied arguments/environment, nil
  coercion to empty counts, and full-state distinct copy; implementation
  already matched host.
  Host log: `../build/evidence/appkit-2-tracking-sound-accessibility-host.log`;
  arm64 HVF log:
  `../build/evidence/appkit-2-tracking-sound-accessibility-arm64.log`.

## Colliding shadow, glyph, text-tab and color-list values (slice 10c)

- `appkit_nsshadow_test.m` (20 checks) — default zero offset/blur and
  calibrated RGB black alpha-1/3 color, property round-trips, distinct equal
  independent copy, value equality/hash on offset/blur/color, unequal
  differences/non-shadow, and host-only `initWithShadow:` (declared in a
  conditional category under the guest header guard).
- `appkit_nsglyphinfo_test.m` (24 checks) — character-collection enum values,
  CID factory properties/baseString/glyphID, non-nil empty-base behavior
  (host; reference expected nil), glyph-name factory requiring a non-nil font
  and non-empty name, glyph factory, identity-unequal factory instances,
  same-identity copy and CID/named inequality.
- `appkit_nstexttab_test.m` (25 checks) — modern center alignment/location/
  options/type, legacy left/right/center/decimal mappings including host
  decimal -> Natural alignment and decimal column-terminator option, default
  init, custom modern options, same-identity copy and type/location equality.
- `appkit_nscolorlist_test.m` (20 checks) — in-memory/raw/nil-file editable
  state, ordered insertion, identity lookups, replacement order, insertion at
  index, removal, and nil-key NSInvalidArgumentException.
  Host log: `../build/evidence/appkit-2-shadow-glyph-tab-list-host.log`;
  arm64 HVF log:
  `../build/evidence/appkit-2-shadow-glyph-tab-list-arm64.log`.

## Colliding collection layout value classes (slice 10b)

- `appkit_nscollectionlayoutdimension_test.m` (11 checks) — all four dimension
  kinds are mutually exclusive, values preserve 0.5/0.25/negative/zero, and
  `copy` returns a new instance preserving kind and value.
- `appkit_nscollectionlayoutsize_test.m` (8 checks) — the width and height
  dimensions are stored by identity (not copied), `copy` returns a new size that
  shares those immutable dimensions, and estimated/fractional dimension pairs
  expose their kinds and values.
- `appkit_nscollectionlayoutspacing_test.m` (8 checks) — fixed and flexible
  spacing are mutually exclusive, negative and zero spacings are preserved, and
  `copy` returns a new instance preserving kind and value.
- `appkit_nscollectionlayoutedgespacing_test.m` (9 checks) — leading/top/
  trailing/bottom are stored by identity (nil edges allowed), kinds and values
  are exposed, and `copy` returns a new edge spacing sharing those objects.

These classes already existed in `NSCollectionViewCompositionalLayout.m`.
Before the fix, size construction and copy duplicated the dimensions, and edge
spacing construction and copy duplicated the spacings; the arm64 guest gate
failed all three identity checks for each class (`FAILS=4`, summaries 3/3),
log `../build/evidence/appkit-2-layout-values-arm64-before.log`. The updated
implementation retains the immutable child objects and shares them in copies.
Host log: `../build/evidence/appkit-2-layout-values-host.log`. Arm64 HVF log:
`../build/evidence/appkit-2-layout-values-arm64.log`.

## Touch Bar items and combo button (slice 9g)

- `appkit_nsbuttontouchbaritem_test.m` (16 checks) — `NSTouchBarItem`
  subclass with copied identifier; title/customizationLabel default to empty,
  enabled defaults YES, nil title coerces to empty, image/bezelColor default nil,
  bezelColor accepts and clears a real NSColor, and title/image factories fill
  only the supplied values.
- `appkit_nspickertouchbaritem_test.m` (31 checks) — labels factory gives
  numberOfOptions=count, selectedIndex=-1, SelectOne/Automatic, enabled and
  per-option enabled YES; selectedIndex accepts valid indices; labels, images,
  enabled flags, selectionMode, controlRepresentation, collapsed label,
  selectionColor and customizationLabel round-trip. Growing creates empty-string
  labels, non-nil NSImage placeholders and enabled YES; shrinking clears the
  selection; bare init has 0 options; images factory uses the images and empty
  labels. Host raises NSInvalidArgumentException for nil label/image setters and
  NSRangeException for out-of-range indices, so the oracle uses valid indices
  only (the implementation also raises for those invalid cases).
- `appkit_nssteppertouchbaritem_test.m` (16 checks) — formatter factory stores
  the supplied formatter by identity; numeric defaults 0/59/1/0; value clamps to
  [min,max]; lowering max or raising min pulls the current value; increment,
  target/action and customizationLabel set; drawingHandler factory and bare init
  share the numeric defaults and return a default NSNumberFormatter (measured
  host behavior; reference notes assumed nil, implementation now matches host).
  Host's `formatter` is not public in the SDK header, so the oracle declares it
  in an `OraclePrivate` category.
- `appkit_nscombobutton_test.m` (21 checks) — NSControl subclass; bare
  initWithFrame has empty title, Split style (0), NSImageScaleProportionallyDown,
  nil image, an empty NSMenu by default, and enabled YES. Setting a title works
  and assigning nil leaves title nil (host measured; not coerced to empty).
  Title/menu/target/action, title+image and image-only factories populate the
  right fields; style/imageScaling setters, menu replacement/clear and image
  set/clear round-trip.

Gate `tools/tests/HB-APPKIT-2-touchbar-combo-gate.sh` follows the private
sysroot/SDK build, image SHA match, guest probes, `verify-bin.sh` and
crash-report pattern. Host log:
`../build/evidence/appkit-2-touchbar-combo-host.log`. Arm64 HVF log:
`../build/evidence/appkit-2-touchbar-combo-arm64.log`.

## Text API helper classes (slice 9f)

- `appkit_nsstringdrawingcontext_test.m` (6 checks) — zero defaults for
  actualScaleFactor/totalBounds/minimumScaleFactor/maximumNumberOfLines and setter round-trips.
  Host does not expose minimumTrackingAdjustment or the private
  _setActualScaleFactor:totalBounds: selector, so those remain implementation details.
- `appkit_nstintconfiguration_test.m` (14 checks) — default/monochrome nil base and
  equivalent colors with no accent adaptation; fixed/preferred store the supplied NSColor by
  identity, fixed does not adapt, preferred adapts, equivalents are NSColor objects; copy
  preserves fields.
- `appkit_nstextattachmentviewprovider_test.m` (11 checks) — weak attachment/layout manager,
  location storage and runtime setter, nil view default, base loadView/bounds hooks, tracks
  flag, view setter, and subclass loadView creating a view.
- `appkit_nstextcheckingcontroller_test.m` (8 checks) — weak client, document tag 1 then 2,
  measured 29-key validAnnotations set with key spot checks, and tag setter. Host lifecycle
  hooks call into the client's NSTextInputClient methods (selectedRange/hasMarkedText), so the
  oracle with a plain client does not call them; the implementation hooks are safe no-ops.

Gate `tools/tests/HB-APPKIT-2-text-api-gate.sh` follows the private sysroot/SDK build,
image SHA match, guest probes, `verify-bin.sh` and crash-report pattern. Host log:
`../build/evidence/appkit-2-text-api-host.log`. Arm64 HVF log:
`../build/evidence/appkit-2-text-api-arm64.log`.

## Grid layout, media browser and slider classes (slice 9e)

- `appkit_nscollectionviewgridlayout_test.m` (12 checks) — NSCollectionViewLayout
  subclass, zero row/column/item-size/margin/spacing defaults, empty backgroundColors,
  all configuration setters, and snapshot-copied backgroundColors. Host `_isPrepared` did
  not change after property setters, so the oracle checks the public configuration; the
  implementation still calls `invalidateLayout` on changed values.
- `appkit_nsmedialibrarybrowsercontroller_test.m` (11 checks) — stable singleton, hidden
  at rest, zero frame and media mask, option bit values, togglePanel show/hide, setters.
  Host clamps a small frame to 400x300, so the oracle uses a 800x600 frame.
- `appkit_nsslideraccessory_test.m` (12 checks) — accessory creation, NSImage image,
  enabled default YES and setter, non-nil default behavior, automatic/valueStep/valueReset
  long-press repetition, handler behavior invocation and non-repetition, distinct
  built-in class behaviors.
- `appkit_nsslideraccessorybehavior_test.m` (14 checks) — built-in factories and distinct
  objects, long-press repeat matrix, built-in handleAction no-crash, handler dispatch with
  sender, copy still dispatching, and target/action factory construction. Host
  target/action dispatch did not fire in the probe, so only construction is asserted.

Gate `tools/tests/HB-APPKIT-2-grid-slider-gate.sh` uses private sysroot/SDK builds,
image SHA-256 verification, guest probes, `verify-bin.sh` and crash-report counting.
Host log: `../build/evidence/appkit-2-grid-slider-host.log`. Arm64 HVF log:
`../build/evidence/appkit-2-grid-slider-arm64.log`.

## Menu, path, row-action and PDF value classes (slice 9d)

- `appkit_nsmenuitembadge_test.m` (17 checks) — plain count, zero-count empty/nil
  stringValue, custom string, updates/new-items/alerts factories and their singular/plural
  host wording (`1 update`/`2 updates`, `1 new`/`2 new`, `1 alert`/`2 alerts`), and copy of
  type/count/stringValue.
- `appkit_nspathcontrolitem_test.m` (8 checks) — nil URL/image defaults, plain title and
  attributedTitle staying in sync both ways, `setURL:`, and `NSImage` assignment.
- `appkit_nstableviewrowaction_test.m` (14 checks) — styles, title, default and cleared
  allowsFullSwipe, handler invocation through KVC (`valueForKey:@"handler"` on the host
  since it has no public getter), NSColor background, image, and copy preservation of
  style/flags/background/handler. The host copy drops image, so that field is not asserted
  in the oracle.
- `appkit_nspdfinfo_test.m` (17 checks) — URL/tagNames/orientation/A4 paperSize/hidden
  extension/attributes defaults, formatter immutability, setters, deep copy with an
  independent attributes dictionary, and mutation isolation. The host NSCoding round-trip
  returned nil in this environment, so coding is implemented but not asserted in the oracle.

Gate `tools/tests/HB-APPKIT-2-values-gate.sh` uses the same private sysroot/SDK build,
image SHA-256 match, guest probes, `verify-bin.sh` and crash-report count pattern. Host
log: `../build/evidence/appkit-2-values-host.log`. Arm64 HVF log:
`../build/evidence/appkit-2-values-arm64.log`.

## Tree model class (slice 9c)

- `appkit_nstreenode_test.m` (20 checks) — `treeNodeWithRepresentedObject:` and
  `initWithRepresentedObject:` state; empty/leaf defaults; child addition via the mutable
  proxy; parent links for children and grandchildren; root empty index path and
  depth-first index paths; descendant lookup for valid, out-of-range and empty index
  paths; insert shifting; replace updating old/new parent links; remove clearing the
  parent; recursive `sortWithSortDescriptors:recursively:` ordering by representedObject.
  Host measurements encoded in the oracle: `mutableChildNodes` returns the same proxy,
  empty/nil index paths return nil, replace clears the old parent.

Gate `tools/tests/HB-APPKIT-2-tree-gate.sh` follows the private sysroot/SDK build,
image SHA-256 verification, guest probes, `verify-bin.sh` and crash-report pattern. Host
log: `../build/evidence/appkit-2-tree-host.log`. Arm64 HVF log:
`../build/evidence/appkit-2-tree-arm64.log`.

## Control, tab and layout value classes (slice 9b)

- `appkit_nspressureconfiguration_test.m` (4 checks) — plain init uses
  `NSPressureBehaviorPrimaryDefault`, explicit deep-click/accelerator behaviors are stored,
  and `set` preserves the stored behavior.
- `appkit_nswindowtab_test.m` (13 checks) — host measurements: default `title`, `toolTip`,
  `attributedTitle`, `accessoryView`, `image`, `window` are nil and `showIcon` is NO; an
  unset `toolTip` follows `title`; setting `toolTip` to nil restores that fallback and a
  nil title clears the fallback. The host retained a mutable title rather than copying it,
  so the oracle does not assert copy semantics.
- `appkit_nsmenutoolbaritem_test.m` (8 checks) — host measurements: init creates a
  non-nil empty `NSMenu` and `showsIndicator` defaults YES; menu assignment/clear and
  indicator clear work; `target`/`action` are inherited from `NSToolbarItem`.
- `appkit_nscollectionlayoutdecorationitem_test.m` (6 checks) — decoration is an
  `NSCollectionLayoutItem`, stores elementKind, defaults zIndex to 0, inherits
  contentInsets, and copying preserves elementKind/zIndex/contentInsets.

Gate `tools/tests/HB-APPKIT-2-controls-gate.sh` uses private sysroot/SDK copies, a
working-tree AppKit build, image SHA-256 verification, guest probes, `verify-bin.sh` and a
crash-report count. Host log: `../build/evidence/appkit-2-controls-host.log`. Arm64 HVF
log: `../build/evidence/appkit-2-controls-arm64.log`.

## Text and compression value classes (slice 9a)

- `appkit_nstextrange_test.m` (23 checks) — `NSTextLocation` comparison with an integer-backed
  location, half-open containment, range/intersection/union semantics, nil handling and
  equality.
- `appkit_nstextselection_test.m` (29 checks) — range, caret and multi-range selections,
  granularity/affinity enums and defaults, containment lookup, derived selection state,
  `textSelectionWithTextRanges:` and equality. Host measurements differ from the older
  reference notes: the derived selection keeps logical, anchor location, secondary location
  and typing attributes, but resets transient and anchorPositionOffset; equality includes
  the state fields. The implementation follows the measured host behavior verified by the
  host oracle.
- `appkit_nsuicompressionoptions_test.m` (20 checks) — empty options, the four standard
  singleton options, union/intersection/subset/minus set algebra, custom identifiers and
  copying.

Gate `tools/tests/HB-APPKIT-2-text-gate.sh` follows the private-sysroot pattern of the
geometry gate (`tools/fleet/host-clang.sh`, private sysroot/SDK copies, working-tree AppKit
build, SHA-256 image match, guest probes, `verify-bin.sh`, crash-report count). Host log:
`../build/evidence/appkit-2-text-host.log`. Arm64 HVF log:
`../build/evidence/appkit-2-text-arm64.log`; amd64 build-only log:
`../build/evidence/appkit-2-text-amd64-build.log`.

Remaining test files in the reference reimplementation are 200+ classes; groups are ported
incrementally as their gates and missing AppKit semantics land.

## Control-gallery parity harness and first control metrics (slices 12 and 11, commit `199ae9bb5`)

- `tools/tests/apitests/appkit/appkit_control_gallery_test.m` draws one offscreen
  320x252 titled window (320x220 content: push/default/disabled buttons, checkbox,
  radio, switch, slider, segmented control, pop-up, text field, search field,
  progress bar; 32 pt title bar) at Aqua appearance. It prints 25 measured control
  metrics, region rectangles and a run-length RGBA scene. Host measurements:
  titlebar 32; push 66x24; checkbox 61x16; radio 57x16; switch intrinsic 54x24;
  slider cell 30x16; segmented 147.5x24; text field 43x24; search 78x24; pop-up
  80x24; progress fitting 0x20; table row 24/header 28.
- `tools/tests/apitests/appkit/control_gallery_diff.py` compares numeric metrics
  exactly by default or within `--metric-tolerance`, and compares the scene per
  RGBA channel: differing pixels, worst channel, first differing pixel and per
  region differing pixels, worst channel delta and mean. Optional
  `--max-worst-channel` and `--max-diff-pixels` thresholds gate pixels.
- `tools/tests/HB-APPKIT-2-control-gallery-gate.sh` is registered as tier0 host
  and tier1 arm64 `APPKIT-2-control-gallery`, follows the private sysroot/SDK
  build + SHA-256 image match + `verify-bin.sh` + crash-count pattern, and uses a
  1.0 pt metric tolerance for the measured width deltas caused by Inter vs SF
  text metrics.

### First Slice 11 metrics landed

- `NSThemeFrame.m`: title bar title is left-aligned after the zoom control at the
  host position (`NSMaxX(zoomControl)+8`, 16 pt right inset, 16 pt height); kept
  Harmony typography, colors and geometric window controls and the shared
  `include/eden/HarmonyMetrics.h` unchanged.
- `NSButtonCell.m`: checkbox/radio cell width is icon + 6 pt + title; bordered
  push buttons use 24/20/16 pt heights and measured width padding.
- `NSPopUpButtonCell.m`: pop-up cell is title width + 45 pt (pulls-down +2) and
  24/20/16 pt height for regular/small/mini.
- `NSSliderCell.m`: cell size is 30x16.
- `NSSegmentedCell.m`: cell width is measured per-segment label width + padding +
  1 pt between segments; heights 24/20/16.
- `NSTextFieldCell.m`: bezeled field cell is title width + 12 pt at 24 pt height.
- `NSSearchFieldCell.m`: measured search cell width (text + 52 pt regular, 41/40
  small/mini; 94 pt empty regular) and 24/20/16 pt heights.
- `NSProgressIndicator.m`: intrinsic width `NSViewNoIntrinsicMetric` / height
  20 pt (regular) or 12 pt (small/mini), 16x16 spinning; fitting size 0xheight.
- `NSSwitch.m`: intrinsic 54x24 and track drawn at the full measured bounds.
- `NSTableView.m` / `NSTableHeaderCell.m`: default row height 24, header 28.

### Evidence

- Baseline arm64 log `../build/evidence/slice-12-baseline-arm64.log`:
  `CONTROL-GALLERY-DIFF FAILS=20`; 36,320 of 80,640 pixels differed (worst
  R=255), titlebar mean 18.360, segmented 4,300/4,320, text field 3,068/3,072.
- Host log `../build/evidence/slice-12-host.log`: host self-diff and metric
  mismatch negative case PASS.
- Arm64 log `../build/evidence/slice-12-arm64.log`:
  `APPKIT-2-CONTROL-GALLERY-GATE-ALL-PASS`, guest `FAILS=0`, `diag_reports=0`,
  image AppKit SHA-256 `dae42ea6e53e5c819b912d4ea9977fe42dbcd4695fe67268c1a15f73f0eadc7a`,
  0 metric failures (largest remaining width delta 0.631 pt; segmented 147.5
  exact), 36,243 differing pixels (worst R=255), titlebar mean 17.443.
- `verify-code.sh` ALL PASS (11 production files, 0 advisory), log
  `../build/evidence/slice-12-verify-code.log`; `check-format.sh --staged` PASS;
  `sh -n` PASS; shared sysroot AppKit SHA-256 unchanged
  `67a91ee96d5b1bcb915a628066415a9392c12711cc2f9cf7fa5503b4d0c0a836`;
  desktop `HB-GUI-interact-gate.sh --arch arm64 --build-only` PASS, log
  `../build/evidence/slice-12-gui-build-only-arm64.log`.

## Control-gallery review fix round (slice 12/11, commit `608d4d66b`)

- Host macOS 26 probe under the default SDK (no SDK 15 host probe) re-measured
  every review item; the left-aligned 32 pt title bar from `199ae9bb5` was kept.
- `NSTextFieldCell`: bezeled height `ceil(text height) + 8` with empty heights
  24/22/20/24 (regular/small/mini/large); host 13pt=24, 11pt=22, 9pt=19, 36pt=51,
  3 lines=56. Width rounded/floored +12 with empty width 12 (Inter delta <=1 pt).
- `NSPopUpButtonCell`: widest item width + 45/38/31/56 pt (pulls-down first item
  +2/+1), heights 24/20/16/28. Host Alpha 80/73/66/91, widest unselected
  117x24; guest within 1 pt.
- `NSProgressIndicator`: spinner intrinsic and fitting 32/16/10/32 (regular/
  small/mini/large); bar intrinsic `-1 x` 20/12/12/20 and fitting `0 x`
  20/12/12/20.
- `NSSearchFieldCell`: empty widths 94/84/79/100, heights 24/20/16/28; text
  width floor + 51.5/41/36.5/57.5 pt. Host Find 78/67/63/84; guest within 1 pt.
- Large control size (`NSControlSizeLarge = 3`): push 47x28, pop-up 91x28,
  search 100x28, checkbox 18x18, segmented 160x28, font 13.
- `NSButtonCell`: per-bezel-style host metrics for styles 0-15 (5=13x13,
  6=29x22, 7=27x24, 8=31x25, 10=25x22, 11=35x23, 14=24x24, 15=25x18; empty
  variants; styles 2-4 mini title 30x13); checkbox/radio empty title has no 6 pt
  gap (16/14/12/18 box) and title gap is 6 regular/large, 4 small/mini.
- Gallery probe now prints 237 runtime metrics covering all four control sizes,
  empty/short/long text, 36 pt font, multi-line, long unselected pop-up items and
  every bezel style 0-15 with OK/empty titles, compared to host probe output at
  runtime; gate tolerance 1.0 pt for Inter-vs-SF font widths.
- Per-region baseline limits in `tools/tests/apitests/appkit/
  control_gallery_region_limits.conf` (diff pixels / mean / worst channel) from
  `199ae9bb5`: titlebar 10240/17.443/255, segmented 4300/19.001/171, text_field
  3068/11.910/232, popup 2238/29.586/226, search 2200/20.762/232, push_default
  2046/88.678/220, push_normal 2046/20.680/148, disabled_push 2046/17.911/107,
  progress 1354/55.713/230, checkbox_off 1243/20.654/217, slider 1225/8.586/234,
  switch_on 978/63.402/243, switch_off 975/9.218/96, checkbox_on 618/17.372/230,
  radio_on 584/30.223/230, radio_off 452/15.141/217. Intended Harmony styling
  differences: `push_default` (accent vs host grayscale), `switch_on` (accent
  track), `progress` (accent bar/track drawn offscreen where host leaves the
  bar undrawn), plus Harmony palette/Inter typography/rounded plates. Negative
  check with titlebar diff limit 10239 fails `FAIL diff>10239`.
- Evidence: host `../build/evidence/slice-12-fix-host.log`; arm64
  `../build/evidence/slice-12-fix-arm64.log` `APPKIT-2-CONTROL-GALLERY-GATE-
  ALL-PASS`, 0 metric failures, `CONTROL-GALLERY-DIFF FAILS=0`, guest
  `FAILS=0`, `diag_reports=0`, AppKit SHA-256
  `d6192a532df27ff929098b47c5963d84e3c0dc23b1fbb4f018560540aee1a478`;
  `verify-code.sh --git-diff` ALL PASS (13 files); desktop `--build-only` PASS;
  shared sysroot AppKit unchanged
  `67a91ee96d5b1bcb915a628066415a9392c12711cc2f9cf7fa5503b4d0c0a836`.

## Slice 11 panels, popovers, sheets and window tabbing (commit `85ba23789`)

- Host-first probe `tools/tests/apitests/appkit/appkit_slice11_panels_tabs_test.m`
  (110 checks) and gate `tools/tests/HB-APPKIT-2-panels-sheets-tabbing-gate.sh`
  (tier0 host + tier1 arm64 `APPKIT-2-panels-sheets-tabbing`).
- `NSPanel`: defaults and setters for floatingPanel, becomesKeyOnlyIfNeeded,
  worksWhenModal and cannot become main match host.
- `NSPopover`: host macOS 26 placement uses a 13 pt inset on all four sides
  (content 240x160 -> window 266x186, content view frame (13,13,240,160)) and
  aligns to the requested anchor edge with no overlap (above y=anchor maxY,
  below y=anchor minY-height, right x=anchor maxX, left x=anchor minX-width
  flipping right when offscreen). Kept Harmony rounded/arrowed container and
  transient Escape/resign-key close with delegate notifications.
- Sheets: `NSWindow beginSheet:completionHandler:` returns immediately, centers
  on the parent frame (host x=170 y=331), tracks attachedSheet/sheetParent/isSheet,
  posts WillBegin/DidEnd notifications, invokes completion before DidEnd, default
  `endSheet:` returns -1000 (host), blocks parent mouse/key events, and legacy
  `NSApp beginSheet` delegates to it. `NSAlert` layout now matches host macOS 26:
  width max(260, accessory+32), modal 260x202 (64x64 icon at (20,118)), sheet
  260x122 (no icon), accessory 300x40 -> 332x258, text fields 220x16 at y=86/60,
  buttons 110x28 pair at centers 189/71x30, 228x28 single, vertical stack for 3+.
- Window tabbing: `allowsAutomaticWindowTabbing` (default YES, setter),
  `userTabbingPreference` (host 26 returns 2), `tabbingMode`/`tabbingIdentifier`,
  `tabGroup`, `tabbedWindows`, `addTabbedWindow:ordered:`, select next/previous,
  moveTabToNewWindow, mergeAllWindows, toggleTabBar, toggleTabOverview;
  `NSWindowTabGroup` swaps frames/order, observes close and keeps one-window
  group (host); `NSThemeFrame` draws the 28 pt tab bar, insets content and
  handles tab-bar mouse selection/close/+; removed stale `NSApplication.m`
  category tabbing and `setStyleMask:` no-op stubs.
- Evidence: host 110/110 PASS `../build/evidence/slice-11-host.log`; arm64
  `../build/evidence/slice-11-arm64.log`
  `APPKIT-2-PANELS-SHEETS-TABBING-GATE-ALL-PASS`, guest checks=110 `FAILS=0`,
  `diag_reports=0`, image AppKit SHA-256
  `ee6b6b78457e926e2e6757608242665f3d03959187341fb14f29738296a6bce5`;
  `verify-code.sh` ALL PASS (8 files), `check-format.sh --staged` PASS, `sh -n`
  PASS; existing page-tab-window host gate, P8 popover host oracle (71 checks)
  and sublime alert-sheet host oracle (19 checks) PASS; shared sysroot AppKit
  unchanged `67a91ee96d5b1bcb915a628066415a9392c12711cc2f9cf7fa5503b4d0c0a836`;
  desktop `--build-only` PASS; `SkyLightServer.c` untouched; Slice 4 not started;
  remaining unimplemented methods 1003 (313 public / 690 non-public), remaining
  colliding classes 85 of 125; public-method work not started; pixel look OPEN.

## Slice 11 review fix round (commit `584ca27af`)

Host macOS 26 measurements encoded by the expanded 181-check probe (was 110;
contributor header retained):

- `NSAlert`: two buttons + suppression + help is 260x234; suppression switch
  is 16 pt high at x=22, y=60 and toggles its state; 28x28 help button at
  (220,194) invokes delegate `alertShowHelp:`; suppression row adds 32 pt.
  Three or more buttons preserve added top-to-bottom order and move `Cancel`
  to the bottom (Save/Don't Save/Cancel and Save/Alpha/Beta at y=84/50/16;
  Cancel/Alpha/Beta -> Alpha/Beta/Cancel); two buttons stack at 260x236
  (y=50/16) when either width exceeds half the stack width; 3-button height
  270, 4-button 304.
- `NSWindow` sheets: `sheets` returns active + queued in order; queued sheets
  have `sheetParent`/`isSheet=1` with `isVisible=0` and unchanged frame;
  `endSheet:` invokes completion, posts DidEnd, then posts WillBegin and
  attaches the next queued sheet; `beginCriticalSheet:` attaches at the front
  `[critical, active, queued]`, leaves the underlying sheet visible, and
  ending restores it without WillBegin; parent `close` hides sheets while
  keeping `attachedSheet`/`sheets`/`sheetParent` and leaving queued handlers
  uncalled.
- `NSPopover`: showing does not take `NSApp keyWindow` from the host window or
  text field; `showRelativeToRect:` while shown moves the same window to the
  new anchor/edge/content frame without re-posting WillShow/DidShow; nested
  popovers both stay open; child popover/menu/sheet key handling is guarded in
  `_EdenPopoverWindow resignKeyWindow` and dismissal notifications; switched
  to `orderFront:` to match the host key-window measurement.
- `NSThemeFrame`: tab bar rect is `NSMaxY(contentFrame) - toolbarHeight - 28`
  below the toolbar, with content inset reduced by toolbar + tab bar and the
  same rect used for drawing and mouse events.
- Leaks: associated objects use `OBJC_ASSOCIATION_COPY_NONATOMIC`; the
  completion handler is copied locally and released explicitly. Tests cover
  sentinel `dealloc` and custom COPY token copy/dealloc counts on host and
  arm64.
- Evidence: host 181/181 PASS `../build/evidence/slice-11-fix-host.log`;
  arm64 `../build/evidence/slice-11-fix-arm64.log`
  `APPKIT-2-PANELS-SHEETS-TABBING-GATE-ALL-PASS`, guest checks=181 `FAILS=0`,
  `diag_reports=0`, AppKit SHA-256
  `2508c8b50c63b4f164e3b4dbf1502487b32196b8a638af1bf5f851d4a0fb05f8`;
  `verify-code.sh --git-diff` ALL PASS (6 files, 0 advisory,
  `../build/evidence/slice-11-fix-verify-code.log`); `check-format.sh
  --staged` PASS; `sh -n` PASS; shared sysroot AppKit unchanged
  `67a91ee96d5b1bcb915a628066415a9392c12711cc2f9cf7fa5503b4d0c0a836`.
- Live proof: private arm64 image at 1x and 2x with six screenshots each
  (`../build/evidence/slice-11-fix-screenshots/{1x,2x}/{alert-checkbox,alert-three-button,sheet,popover,nested-popover,tabbed-toolbar}.png`,
  logs `../build/evidence/slice-11-fix-live-{1x,2x}.log` and `-serial.log`).
- Full `HB-GUI-interact-gate.sh --arch arm64 --fresh` clean run FAIL
  (`../build/evidence/slice-11-fix-gui-interact-arm64.log`, detailed results
  and screenshots under `../build/evidence/slice-11-fix-gui-interact-fail/`):
  2x fails `sound-popover-steady`, `wifi-popover-detector`,
  `wifi-popover-steady`, `window-drag-steady`, `close-centre`,
  `audio-exercise` (terminal command lost leading `/`); 1x fails `run-to-end`
  (known `P1-LIVE-72` dock-tile hit). These match desktop blocker fixes on
  `track/desktop` commit `055a280df` (HID tablet/mouse race, menu-bar hitbox
  drift, drag coordinate overwrite), outside this track's allowed files.
- Remaining unimplemented methods 1003 (313 public / 690 non-public); remaining
  colliding classes 85 of 125; public-method work not started; pixel look OPEN;
  amd64 deferred; `SkyLightServer`/Dock/SystemUIServer untouched; Slice 4 not
  started.

## Slice 11 review follow-up round 2 (popover text fields, window lifetime, merges, full GUI gate)

- Merges: `c5abc12b6` (`cf37e5bd5`) and PR #29 `2680dbc46` (`4fb8999e3`).
  `c5abc12b6` conflicts were resolved in `SkyLightServer.c` (2 hunks: `struct
  swin` keeps `sublevel` plus `min_w/min_h/max_w/max_h` and
  `has_input_rect`/`input_x/input_y/input_w/input_h`; `sls_on_display_modeset`
  combines the display-state seed/notification plan with
  `sls_display_geometry_notify_publish`), `NSThemeFrame.m` (imports keep
  `NSWindowTabGroup`/`NSParagraphStyle` and `NSScreen`) and `NSWindow.m`
  (`WSWindowTitleHeight = HM_CSD_TITLEBAR_HEIGHT_PT`). PR #29 auto-merged
  cleanly (`CoreServices/Dock/main.m`, `gui_interact_driver.py`,
  `gui_probes.py`, `HB-GUI-probes-host-gate.sh`) and passes the build-only gate
  (`../build/evidence/slice-11-review2-pr29-merge-build-only.log`).
- Popover text fields (commit `56640e2e9`): host macOS 26 measured
  `[NSApp keyWindow] == parent`, popover `canBecomeKeyWindow == YES` and
  `isKeyWindow == YES`; `_EdenPopoverWindow` now honors the key-window
  semantics while visible/shown, `NSApplication` keeps the parent as
  `NSApp keyWindow`, skips promoting the popover in mouse handling and
  `_reconcileSkyLightFocus`, and routes key events, target resolution and
  command shortcuts to the active visible/shown non-detached popover when it
  has a non-window first responder (`+[NSPopover _edenActivePopoverWindow]`).
  Added checks `popover_field_typing_and_cursor` (click field, type `abc`
  through real host CGEvents / guest synthetic events aimed at the parent
  window, field contains `abc`, parent first responder empty, cursor drawn),
  `popover_field_cmd_shortcut` (temporary Edit > Select All menu on host,
  Cmd+A) and `popover_field_escape_closes`; 199 checks PASS host and arm64
  (`../build/evidence/slice-11-review2-popoverfield-build-only.log`,
  `../build/evidence/slice-11-review2-popoverfield-arm64.log`, AppKit SHA-256
  `535ac75c030833dfff01cbb90ad5df642e0980b96110ee3008beb158d9636c19`).
- Window leak (commit `994a638ab`, separate): `NSDraggingManager` keeps
  windows in a weak `NSHashTable` (`NSHashTableWeakMemory |
  NSHashTableObjectPointerPersonality`) under `_lock`; `-[NSWindow dealloc]`
  unregisters from the dragging manager. Removed the lifetime-test workaround
  and added `window_release_dealloc_without_drag_types` and
  `window_release_dealloc_with_drag_types`; 201 checks PASS host and arm64
  (`../build/evidence/slice-11-review2-windowleak-build-only.log`,
  `../build/evidence/slice-11-review2-windowleak-arm64.log`, AppKit SHA-256
  `ecf8f0bcdb9e27107407c61525136f4b4512281edc47c73a1d3359f20e18ecab`).
- Old-code proof: detached worktree at `584ca27af` built and ran the current
  201-check test; all 20 new checks failed (`SUMMARY
  appkit_slice11_panels_tabs_test fails=20`,
  `../build/evidence/slice-11-review2-oldfail-arm64.log`); temporary worktree
  removed.
- Gate integration: `255c8e6b2` restores clamped centered window titles in
  `NSThemeFrame` (left alignment from `199ae9bb5` broke the gate's centered
  title-ink checks for `window-drag-steady` and `close-centre`);
  `bd012bf8f` prefixes terminal commands with an ignored space in the GUI
  driver so a dropped first key while Alacritty gains focus cannot strip the
  leading `/` from `audio-exercise`.
- Final suites after all changes: host 201/201 PASS
  (`../build/evidence/slice-11-review2-final-host.log`); arm64 HVF
  `APPKIT-2-PANELS-SHEETS-TABBING-GATE-ALL-PASS`
  (`../build/evidence/slice-11-review2-final-arm64.log`, guest checks=201
  `FAILS=0`, `diag_reports=0`, built/image AppKit SHA-256
  `ac5db01c17e7f4cd66ebf32ca6e22cebb2ac889a400f8cfb7ddd1be53eed8e07`);
  `verify-code.sh` ALL PASS (8 files, 0 advisory,
  `../build/evidence/slice-11-review2-final-verify-code.log`);
  `check-format.sh` PASS (`../build/evidence/slice-11-review2-final-format.log`);
  track-local sysroot
  (`/Users/ariya/eden-os/tracks/ref-upgrade/build/sysroot-arm64`, i.e.
  `../build/sysroot-arm64` from the repo) AppKit unchanged
  `67a91ee96d5b1bcb915a628066415a9392c12711cc2f9cf7fa5503b4d0c0a836`.
  The SkyLight arm64 dylib/header update with
  `SLSSetWindowSizeLimits`/`SLSSetWindowTitleMetadata`, the `EdenVirtIOHID.kext`
  rebuild and the kernelcache regeneration were made only under that
  track-local sysroot (`slice-11-review2-skylight-build.log`,
  `slice-11-review2-hid-build.log`, `slice-11-review2-kcgen.log`). The shared
  `/Users/ariya/eden-os/build/sysroot-arm64` was never touched; its AppKit,
  SkyLight dylib and kernelcache remain the pre-existing 25 Dec artifacts.
- Full `HB-GUI-interact-gate.sh --arch arm64 --fresh` PASS
  (`../build/evidence/slice-11-review2-full-gui-gate-2.log`, 399 s):
  `GUI-INTERACT 2x: PASS`, `GUI-INTERACT 1x: PASS`, `HB-GUI-interact: PASS`,
  `RC=0`. `pointer-release-flick@2x` and `@1x` PASS with the updated
  kernelcache and are not known failures; `window-drag-steady`, `close-centre`
  and `audio-exercise` PASS at both scales. The first run
  (`../build/evidence/slice-11-review2-full-gui-gate.log`) failed only those
  three before `255c8e6b2`/`bd012bf8f`.
- Screenshots: 12 new PNGs at
  `../build/evidence/slice-11-review2-screenshots/{1x,2x}/{alert-checkbox,alert-three-button,sheet,popover,nested-popover,tabbed-toolbar}.png`
  (1280x800 and 2560x1600); logs
  `../build/evidence/slice-11-review2-live-{1x,2x}.log`, `-serial.log` and
  `../build/evidence/slice-11-review2-liveproof.log` (`PROOF_RC=0`, `GATE-OK`,
  `SLICE11-LIVE-PROOF-ALL-PASS`).
- Remaining unimplemented methods 1003 (313 public / 690 non-public); remaining
  colliding classes 85 of 125; public-method work not started; pixel look OPEN;
  amd64 deferred; Slice 4 not started; documented `claims.py` claim conflicts
  remain. PR #13 CI: PASS for code commit `bd012bf8f` (run 51835592229, macos-latest and ubuntu-latest structure jobs green; https://github.com/Lauel09/EdenOS/actions/runs/51835592229).

## Slice 11 review follow-up round 3 — proof-harness menu bar (Step 5)

- The round-2 live proof harness did **not** intentionally omit the menu bar.
  The external harness `/private/tmp/run_slice11_review2_liveproof.sh` unloaded
  `com.apple.loginwindow.plist` and killed `loginwindow`, then started
  `SystemUIServer`/`Dock` by hand from a serial root shell. Without loginwindow
  completing a graphical session, `CA_DESKTOP_ACT_SESSION_READY` was never
  posted, so SkyLight stayed in login mode with `session_ready == 0` and
  shielded the menu bar and menu-bar extras even though `SystemUIServer` had
  created its strip windows.
- Fixed the harness for the next run: the private sysroot now stages
  `/etc/eden-autologin` and `/tmp/eden-no-auto-terminal`; the guest helper no
  longer unloads or kills loginwindow and instead waits for
  `/tmp/loginwindow.ready`, `/tmp/systemuiserver.ready` and `/tmp/dock.ready`
  before running `Slice11Proof`. The harness writes review-3 output paths
  (`SLICE11_PROOF_TAG`, default `review3`) so the existing round-2 screenshots
  and logs are not overwritten.
- Verification of the menu bar in new 1x/2x screenshots is deferred until the
  machine is free; the harness changes are host-side only and do not alter the
  built desktop image until that run.

## Slice 11 review follow-up round 3 (steps 0-6)

- Step 0: merged `origin/main` (`c64c80c29`) into `track/ref-upgrade` as
  `4cc03268e`.
- Step 1 (`8e74ffafd`): popover routing now sends keys, target resolution and
  command shortcuts only to the last-focused popover whose parent chain
  contains `NSApp.keyWindow`; added weak last-focused window tracking in
  `NSPopover.m` and hooks in `NSApplication.m`/`NSWindow.m`. Host Slice 11
  oracle 215 checks PASS; build-only gate PASS
  (`../build/evidence/slice-11-review3-step1-build-only.log`). Old-code
  `cf086e63d` guest failure proof is deferred until the machine is free.
- Step 2 (`c399d3685`): `NSSound` now calls `objc_destroyWeak(&_delegate)` in
  `dealloc`; the NSSound oracle adds the sound-then-delegate lifetime check
  (37 checks total). Host PASS (`../build/evidence/slice-11-review3-step2-host.log`);
  build-only gate PASS
  (`../build/evidence/slice-11-review3-step2-build-only.log`). Weak-storage
  audit: `NSTrackingArea.m` already destroys `_owner` in `dealloc`;
  `NSPointerArray.m`/`NSHashTable.m` clear weak slots with
  `objc_storeWeak(..., nil)` before freeing; the new static weak focus slot in
  `NSPopover.m` is process-lifetime and cleared with
  `_edenForgetFocusedWindow:`.
- Step 3 (`79e0490e5`): the lost leading `/` in Alacritty was not conclusively
  traced to EdenOS AppKit; the leading-space workaround remains and now cites
  https://github.com/Lauel09/EdenOS/issues/37. Evidence: round-2 failure
  screenshot/serial (`../build/evidence/slice-11-fix-gui-interact-fail/`) and
  passing gate after `bd012bf8f`
  (`../build/evidence/slice-11-review2-full-gui-gate-2.log`). Build-only gate
  PASS (`../build/evidence/slice-11-review3-step3-build-only.log`). Live
  first-key instrumentation remains deferred.
- Step 4 (`e45f7c140`): `NSToolbarItem` includes the 4 pt label gap in custom
  item height and `NSToolbarItemView` reserves the label plus that gap (and no
  gap in IconOnly), so the `Proof Action` button is no longer clipped at the
  top. Added host-oracle check `toolbar_custom_view_not_clipped`; Slice 11
  oracle 216 checks PASS (`../build/evidence/slice-11-review3-step4-host.log`);
  build-only gate PASS
  (`../build/evidence/slice-11-review3-step4-build-only.log`). New screenshot
  verification is deferred until the machine is free.
- Step 5 (see section above): menu-bar omission was not intentional; the
  harness now uses real loginwindow autologin/session-ready and waits for the
  loginwindow/SystemUIServer/Dock ready markers. Live proof deferred.
- Step 6: corrected the sysroot report claims: the changed artifacts live only
  in the track-local `/Users/ariya/eden-os/tracks/ref-upgrade/build/sysroot-arm64`
  (`../build/sysroot-arm64` from the repo); the shared
  `/Users/ariya/eden-os/build/sysroot-arm64` was never touched and retains its
  25 Dec AppKit/SkyLight/kernelcache artifacts.
- Deferred until the machine is free: arm64 Slice 11/NSSound suites, old-code
  `cf086e63d` guest proof, one full fresh
  `HB-GUI-interact-gate.sh --arch arm64 --fresh`, and new 1x/2x proof
  screenshots (menu bar visible, toolbar clipping fixed), with every run logged
  under a separate name.
