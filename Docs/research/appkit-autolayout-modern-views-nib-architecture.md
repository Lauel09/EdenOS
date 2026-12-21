# Modern AppKit Layout & UI Architecture: Cassowary Auto Layout (`CoreAutoLayout`), View-Based `NSTableView`/`NSOutlineView`, Compositional `NSCollectionView`, `.nib`/`.storyboardc` Loading, and Modern `NSSplitViewController`/`NSToolbar`/`NSDraggingSession`

**Track:** EdenOS Research Track #47 (Slot #6 — Research-Only)  
**Date:** 2026-12-21  
**Target Architectures:** `arm64` (HVF) + `amd64` (`x86_64` baseline SSE2, zero AVX/AVX2/FMA leaks)  
**Status:** Architecture & Upstream Evaluation Memo (Ready for Director Review & Roadmap Promotion)

---

## Executive Summary

Unmodified macOS 11–15 GUI applications rely on five tightly coupled AppKit pillars that go far beyond Cocotron's 2006–2009 legacy foundation: (1) an incremental Cassowary linear constraint solver (`CoreAutoLayout` / `NSISEngine`) driving a persistent per-window/subtree 3-pass layout cycle, (2) view-based `NSTableView`/`NSOutlineView` and compositional `NSCollectionView` with `NSDiffableDataSourceSnapshot` animated batch updates, (3) full `NIBArchive` + `.storyboardc` scene/segue/constraint decoding, and (4) modern shell & interaction controls (`NSSplitViewController`, unified `NSToolbar`, arrowed/detachable `NSPopover`, `NSDraggingSession` with `NSFilePromiseProvider`/`Receiver`).

Our `file:line` audit of `/Users/ariya/eden-os/EdenOS` reveals that EdenOS already has strong clean-room foundations (`PrivateFrameworks/CoreAutoLayout`, `Frameworks/AppKit/NSView+AutoLayout.{h,m}`, `Frameworks/AppKit/nib.subproj/{D1NibArchiveCore.h,NSNibArchiveDecoder.m}`, `PrivateFrameworks/UIFoundation/nibarchive.{h,c}`, `Frameworks/AppKit/NSStoryboard.{h,m}`, `Frameworks/AppKit/NSDraggingManager.{h,m}`, and `Frameworks/Foundation/NSOrderedCollectionDifference.{h,m}`), **but critical architectural gaps block modern macOS binaries**:

1. **Auto Layout Solver Thrashing & Missing Primitives:** `NSView+AutoLayout.m:337-430` allocates and destroys a brand-new `NSISEngine` on every single `layout` call, solves only 1 level of direct subviews (breaking all cross-hierarchy constraints), ignores RTL (`CoreAutoLayout.m:811-819`), stubs `fittingSize` (`NSView+AutoLayout.m:483-490`), and lacks `NSLayoutGuide` and `NSGridView`. `NSStackView.m:134-207` bypasses Cassowary entirely with an imperative frame loop.
2. **Legacy-Only Data Views:** `NSTableView` (`1,971` LOC) and `NSOutlineView` (`787` LOC) are 100% `NSCell`-based (`NSTableCellView`, `NSTableRowView`, `makeViewWithIdentifier:owner:`, `usesAutomaticRowHeights`, and `NSTableViewDiffableDataSource` are completely absent). `NSCollectionView` (`123` LOC) is a 2009 macOS 10.5 stub with zero `NSCollectionViewLayout`, `NSCollectionViewFlowLayout`, or `NSCollectionViewCompositionalLayout`.
3. **Dual NIBArchive Decoders & Partial Storyboard Segues:** `NSNib.m:140-145` maintains two separate `NIBArchive` decoders (`UINibDecoder` in `UIFoundation` and `NSNibArchiveDecoder` in `AppKit`), `NSNibArchiveDecoder.m:146-149` drops float/double/bool `NSNumber` payloads and double-inits objects (`L207-212`), and `NSStoryboard.m:236-295` handles only `windowController -> contentViewController` relationship segues (missing `show`/`modal`/`sheet`/`popover`/`custom` segues and `NSWindowControllerIdentifiersToNibNames`).
4. **Missing Modern Shell Controllers & Chrome:** `NSSplitViewController` and `NSSplitViewItem` do not exist; `NSWindow` lacks `toolbarStyle` (`Unified`/`UnifiedCompact`), `titlebarAppearsTransparent`, and `NSWindowStyleMaskFullSizeContentView`; `NSToolbar` lacks `NSTrackingSeparatorToolbarItem` and `NSSearchToolbarItem`; `NSPopover` lacks transient outside-click dismissal, arrow geometry, and detach-to-window; `NSOpenPanel`/`NSSavePanel` lack `allowedContentTypes` (`UTType`).

### Headline Upstream Picks (100% Permissive, Zero GPL/LGPL, Dual-Arch Safe)
- **Cassowary Solver (`CoreAutoLayout`):** Adopt **`starwing/amoeba`** (MIT, pure Clean C89/C99 single-header `amoeba.h`, compiled with `AM_USE_DOUBLE`), replacing the hand-rolled 1,191-line `PrivateFrameworks/CoreAutoLayout/cassowary.c`. Pure C avoids `libc++` ABI coupling in a low-level PrivateFramework re-exported by both `Foundation` and `AppKit`, adds per-edit suggest caching (`~4.0 µs` for 9 live-resize edits) and zero-allocation warm updates, and compiles identically on `arm64` and `amd64` baseline SSE2. (`nucleic/kiwi` BSD-3-Clause C++11 is evaluated as the runner-up.)
- **Diffing Engine (`NSDiffableDataSourceSnapshot`):** Build directly on EdenOS's existing `Frameworks/Foundation/NSOrderedCollectionDifference.{h,m}` plus a clean-room C/ObjC **Paul Heckel O(N) diffing algorithm** (following Apache-2.0 `ra1028/DifferenceKit` / Swift stdlib `CollectionDifference` staged-changeset semantics) for O(N) section+item updates with move inference and zero external runtime dependencies.
- **NIBArchive / Storyboard:** Unify on a single shared pure-C `NIBArchive` core (`nibarchive.{h,c}` / `D1NibArchiveCore.h`) grounded in EdenOS's existing clean-room `Docs/specs/nib-archive.md` and `Docs/specs/nib-appkit-keys.md`, with zero GPL/LGPL dependencies.

---

## 1. Current EdenOS AppKit Audit (`file:line` Inventory)

All citations below are verified directly against `/Users/ariya/eden-os/EdenOS` and compared against the host macOS SDK (`/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/System/Library/Frameworks/AppKit.framework/Headers/` and `CoreAutoLayout.tbd`).

### 1.1 Auto Layout (`CoreAutoLayout`, `NSView+AutoLayout`, `NSStackView`, `NSView`)

| Component / File | LOC | Current Capabilities (`file:line`) | Gaps & Cocotron-Era Limitations |
|---|---:|---|---|
| `PrivateFrameworks/CoreAutoLayout/cassowary.{h,c}` | 1,297 | Hand-rolled C11 lexicographic simplex solver (`cassowary.c:1-1191`): external/slack/dummy vars, Bland's rule, `CAS_MAX_PIVOTS 10000` (`L17`), edit vars, stays, atomic rollback on infeasibility. | Custom solver duplicates battle-tested upstream Cassowary; lacks per-edit row-index suggest cache; linear row scans on large constraint sets during 60 Hz live resize. |
| `PrivateFrameworks/CoreAutoLayout/CoreAutoLayout.{h,m}` | 1,803 | Re-exported by `AppKit/Makefile:637` and `Foundation/Makefile:420-422`. Implements `NSISVariable` (`L41`), `NSISLinearExpression` (`L68`), `NSISEngine` (`L201`), `NSLayoutAnchor` / `XAxis` / `YAxis` / `Dimension` (`L561-701`), `NSLayoutConstraint` (`L871`) with `initWithCoder:` (`L935-962`) & VFL parser (`L1083-1289`), `NSContentSizeLayoutConstraint` (`L1290`). | **RTL bug:** `add_attribute_to_expr` (`L811-819`) hardcodes `Leading -> Left` and `Trailing -> Right`. **Baseline bug:** `FirstBaseline -> Top`, `LastBaseline -> Bottom` (`L820-828`). **Missing SDK ABI classes (`CoreAutoLayout.tbd`):** `NSIBPrototypingLayoutConstraint`, `NSLayoutPoint`, `NSLayoutRect`, `_NSDistanceLayoutDimension`, `NSLayoutConstraintExplainer`. |
| `Frameworks/AppKit/NSView+AutoLayout.{h,m}` | 546 | Associated-object `_NSViewAutoLayoutState` (`L13-53`), `translatesAutoresizingMaskIntoConstraints` (`L66-76`), `addConstraint:`/`removeConstraint:` (`L83-108`), anchor getters (`L165-200`), `intrinsicContentSize` (`L204-220`), CH/CR priorities (`L227-247`), `updateConstraintsIfNeeded` (`L291-314`), `layout`/`layoutSubtreeIfNeeded` (`L431-481`). Wired from `NSWindow.m:2138` (`[_backgroundView layoutSubtreeIfNeeded]`). | **Critical:** `_edenSolveAutoLayout` (`L337-430`) allocates a fresh `NSISEngine` (`L345`) per `layout` pass, solves **only** `self` + direct `subviews`, and releases it (`L429`). Cross-hierarchy constraints (grandchild-to-ancestor, sibling-of-parent) **fail silently**. `translatesAutoresizingMaskIntoConstraints == YES` hard-pins `frame` (`L357-364`) instead of synthesizing autoresizing-mask constraints. `fittingSize` (`L483-490`) does not solve with `NSLayoutPriorityFittingSizeCompression` (`50.0f`). Missing `updateConstraintsForSubtreeIfNeeded`, `alignmentRectInsets`, `firstBaselineOffsetFromTop`, `lastBaselineOffsetFromBottom`, `userInterfaceLayoutDirection`. |
| `Frameworks/AppKit/NSView+LayoutHosting.{h,m}` | ~90 | SwiftUI `NSHostingView` bridge: swizzles `layoutSubtreeIfNeeded` (`L28-32`) to dispatch `NSViewController` `viewWillLayout`/`viewDidLayout` (`L36-48`) and adds `displayLinkWithTarget:selector:` (`L50-53`). | Owned by SwiftUI track (`P8-SUI-*`). Must remain strictly compatible and untouched by Auto Layout WPs. |
| `Frameworks/AppKit/NSView.{h,m}` | 3,018 | Layer-backing (`wantsLayer`, `CALayer`), `frame`/`bounds`, legacy `autoresizingMask`, `effectiveAppearance`. Zero native Auto Layout ivars/methods inside `NSView.m` itself (all in `NSView+AutoLayout.m`). | Missing `NSLayoutGuide` storage (`layoutGuides`, `addLayoutGuide:`, `removeLayoutGuide:`, `safeAreaLayoutGuide`, `layoutMarginsGuide`) and `NSView` `initWithCoder:` decoding of `NSViewConstraints` / `NSViewTranslatesAutoresizingMaskIntoConstraints`. |
| `Frameworks/AppKit/NSStackView.{h,m}` | 275 | Stores `_arrangedSubviews`, `_orientation`, `_alignment`, `_distribution`, `_spacing`, `_edgeInsets` (`NSStackView.h:35-42`). | `_edenHasAutoLayoutWork` returns `NO` (`NSStackView.m:134`). `layout` (`L140-207`) runs an imperative frame loop that ignores `NSStackViewGravity` (`L89-97`), `FillProportionally`/`EqualSpacing`/`EqualCentering`, `detachesHiddenViews`, `customSpacingAfterView:`, `huggingPriorityForOrientation:`, and `visibilityPriorityForView:`. |
| `NSLayoutGuide`, `NSGridView` | 0 | **MISSING** (`Frameworks/AppKit/NSLayoutGuide.{h,m}` and `NSGridView.{h,m}` do not exist). | Blocks `NSWindow.contentLayoutGuide`, `NSView.safeAreaLayoutGuide`, SwiftUI/Settings grid layouts, and macOS 10.12+ binaries linking `NSGridView`/`NSGridRow`/`NSGridColumn`/`NSGridCell`. |

### 1.2 Data Views (`NSTableView`, `NSOutlineView`, `NSTableColumn`, `NSCollectionView`)

| Component / File | LOC | Current Capabilities (`file:line`) | Gaps & Cocotron-Era Limitations |
|---|---:|---|---|
| `Frameworks/AppKit/NSTableView.{h,m}` | 2,232 | Cocotron `NSCell`-based table: `_tableColumns`, `float *_rowHeights` (`NSTableView.h:84-85`, `NSTableView.m:355-380, 1036-1048`), `tableView:heightOfRow:` (`NSTableView.h:249`), `NSTableViewStyle` enum (`NSTableView.h:58-65`), basic selection, drag-drop (`NSTableView.m:1843-1905`), KVO bindings (`L43-76`). | **100% legacy cell-based.** Missing `NSTableCellView`, `NSTableRowView`, `registerNib:forIdentifier:`, `makeViewWithIdentifier:owner:`, `viewAtColumn:row:makeIfNecessary:`, `rowViewAtRow:makeIfNecessary:`, `tableView:viewForTableColumn:row:`, `tableView:rowViewForRow:`, `usesAutomaticRowHeights`, `floatsGroupRows`, `isGroupRow:`, `beginUpdates`/`endUpdates` (`insertRowsAtIndexes:withAnimation:`, `removeRowsAtIndexes:withAnimation:`, `moveRowAtIndex:toIndex:`), and `NSTableViewDiffableDataSource`. Legacy `int`/`float` signatures in `NSTableView.h:242-249` violate 64-bit `NSInteger`/`CGFloat` ABI on `arm64`/`amd64` when overridden by modern binaries. |
| `Frameworks/AppKit/NSOutlineView.{h,m}` | 904 | Cocotron `NSCell`-based tree over `NSTableView`: `NSMapTable` row/item/parent/level/expansion maps (`NSOutlineView.h:28-33`), `expandItem:`/`collapseItem:` (`NSOutlineView.m:338-398`), `NSButtonCell *_markerCell` disclosure triangle (`NSOutlineView.h:36`). | **100% legacy cell-based.** Missing view-based `outlineView:viewForTableColumn:item:`, `outlineView:rowViewForItem:`, `outlineView:isGroupItem:`, `indentationMarkerFollowsCell` view-based indentation, `strong` item retention option, and animated `insertItemsAtIndexes:inParent:withAnimation:` / `removeItemsAtIndexes:inParent:withAnimation:`. |
| `Frameworks/AppKit/NSTableColumn.{h,m}` | 343 | Column identifier, width/min/max, resizingMask, `headerCell`, `dataCell`, `sortDescriptorPrototype`. | Missing `NSUserInterfaceItemIdentifier` typedef alignment, `isHidden`/`setHidden:` visibility updates with view-based column layout. |
| `Frameworks/AppKit/NSCollectionView/{NSCollectionView,NSCollectionViewItem}.{h,m}` | 240 | 2009 macOS 10.5 stub: `_content`, `_itemPrototype`, `_minItemSize`, `_maxItemSize`, `_selectionIndexes` (`NSCollectionView.h:11-22`). `initWithCoder:` is an empty stub (`NSCollectionView.m:14-24`). | **Zero modern 10.11+ architecture.** Missing `NSCollectionViewDataSource`, `NSCollectionViewDelegate`, `NSCollectionViewLayout`, `NSCollectionViewLayoutAttributes`, `NSCollectionViewLayoutInvalidationContext`, `NSCollectionViewFlowLayout`, `NSCollectionViewCompositionalLayout` (and `NSCollectionLayoutSection`/`Group`/`Item`/`Size`/`BoundarySupplementaryItem`), `registerClass:forItemWithIdentifier:`, `registerNib:forItemWithIdentifier:`, `makeItemWithIdentifier:forIndexPath:`, supplementary view reuse, marquee selection, and `NSCollectionViewDiffableDataSource`. |
| `Frameworks/Foundation/NSOrderedCollectionDifference.{h,m}` + `NSArray.m:877-945` | ~300 | Clean-room `NSOrderedCollectionDifference`, `NSOrderedCollectionChange`, `-[NSArray differenceFromArray:withOptions:usingEquivalenceTest:]`, `-[NSMutableArray applyDifference:]`. | Present and reusable! Missing AppKit's `NSDiffableDataSourceSnapshot`, `NSTableViewDiffableDataSource`, and `NSCollectionViewDiffableDataSource`. |

### 1.3 Compiled UI Archives (`.nib` / `NIBArchive` & `.storyboardc`)

| Component / File | LOC | Current Capabilities (`file:line`) | Gaps & Limitations |
|---|---:|---|---|
| `Frameworks/AppKit/nib.subproj/D1NibArchiveCore.h` + `NSNibArchiveDecoder.{h,m}` | ~700 | Clean-room C `NIBArchive` v1 parser (`D1NibArchiveCore.h:84-213`): 50-byte header, VInt32, 4 tables (objects/keys/values/classes), 11 value types (`0..10`), `LNE\0` trailer (`L107`), FNV-1a host-vs-guest parity digest (`L310-329`). `NSNibArchiveDecoder.m` decodes strings, arrays, sets, dicts, `NSClassSwapper` (`L181-190`), class fallbacks (`L192-203`), rect/point/size strings (`L278-307`). | **Duplicate decoder:** `NSNib.m:140-145` invokes `PrivateFrameworks/UIFoundation`'s `UINibDecoder` (`nibarchive.c`) first and keeps `NSNibArchiveDecoder` as a divergent fallback. **Bugs in `NSNibArchiveDecoder.m`:** (1) `NSNumber` decoding (`L146-149`) only reads `NS.intval`, silently zeroing `NS.dblval`/`NS.fltval`/`NS.boolval`; (2) `L207-212` calls `[[class alloc] init]` before releasing and calling `[[class alloc] initWithCoder:self]`, causing double-init side effects; (3) no `NSSecureCoding` (`decodeObjectOfClass:forKey:`, `decodeObjectOfClasses:forKey:`); (4) no `NSData`/`NSDate`/`NSURL`/`NSUUID` specialized NIBArchive decoding. |
| `PrivateFrameworks/UIFoundation/{nibarchive.h,nibarchive.c,UIFoundation.m}` | ~1,760 | `UINibDecoder` (`UIFoundation.m:98-630`) backed by `nibarchive.c` (29 KB). Primary decoder in `NSNib.m:140-142`. | Lives in `UIFoundation.m` alongside duplicate TextKit classes (owned by Track #45 `P8-TEXT-1`). Must share one unified `nibarchive` C core rather than drifting from `D1NibArchiveCore.h`. |
| `Frameworks/AppKit/nib.subproj/{NSNib,NSNibLoading,NSIBObjectData,NSNib*Connector}.{h,m}` | ~1,500 | `NSNib.m:128-205` dispatches `UINibDecoder` -> `NSNibArchiveDecoder` -> `NSKeyedUnarchiver`, decodes `IB.objectdata`, wires connections (`L155`), sets `mainMenu` (`L156-165`), retains top-level objects (`L170`), calls `awakeFromNib` (`L186-187`), orders `visibleWindows` front (`L197`). | Missing: (1) post-decode activation of archived `NSLayoutConstraint` graphs (`NSViewConstraints`) before `awakeFromNib`; (2) complete `NSNibBindingConnector` KVO value-transformer & controller wiring; (3) `NSNibOutletConnector` weak-property / Swift-mangled ivar fallback; (4) `NSNib` `initWithNibData:bundle:` (macOS 10.8+ API used by `NSTableView registerNib:`). |
| `Frameworks/AppKit/NSStoryboard.{h,m}` | 371 | Locates `.storyboardc` (including `Base.lproj` fallback, `L165-185`), reads `Info.plist` (`L200`), instantiates main menu (`L220-231`), `instantiateInitialController` (`L233-237`), `instantiateControllerWithIdentifier:` (`L239-310`), wires `NSStoryboardRelationshipSegueTemplate` for `windowController -> contentViewController` (`L279-294`). | Missing: (1) `NSWindowControllerIdentifiersToNibNames` lookup (only reads `NSViewControllerIdentifiersToNibNames` at `L242`); (2) `NSStoryboardSegue` presentation modes (`show`, `modal`, `sheet`, `popover`, `custom` — `NSStoryboardSegue -perform` at `L142-154` only handles `contentViewController` and `showWindow:`); (3) `NSSplitViewController` / `NSTabViewController` child-item relationship segues; (4) `NSSeguePerforming` (`performSegueWithIdentifier:sender:`, `prepareForSegue:sender:`, `shouldPerformSegueWithIdentifier:sender:`); (5) macOS 10.15+ `instantiateControllerWithIdentifier:creator:` block API. |

### 1.4 Modern Shell Controls, Drag-and-Drop & Panels

| Component / File | LOC | Current Capabilities (`file:line`) | Gaps & Limitations |
|---|---:|---|---|
| `Frameworks/AppKit/NSSplitView.{h,m}` | 673 | Cocotron splitter: vertical/horizontal, `dividerStyle` (`Thick`/`Thin`/`PaneSplitter`), `adjustSubviews` (`L208`), mouse divider dragging (`L334-371`), legacy dimple TIFFs (`AppKit/Makefile:606-607`). | Missing `arrangedSubviews`, `arrangesAllSubviews`, Auto Layout `holdingPriorityForSubviewAtIndex:`, Harmony hairline divider color (`separatorColor`), and **completely missing `NSSplitViewController` + `NSSplitViewItem`** (`Sidebar`, `ContentList`, `Inspector`, `NSSplitViewItemUnspecifiedDimension`, animated collapse, `allowsFullHeightLayout`). |
| `Frameworks/AppKit/NSToolbar.subproj/*` | ~2,100 | `NSToolbar`, `NSToolbarItem`, `NSToolbarItemGroup`, `NSToolbarView`, customization palette. `NSToolbarView.m:251-268` already consumes Harmony tokens (`CUIHarmonyThemeCopyColor` for `titlebarBackgroundColor`/`separatorColor` and `CUIHarmonyThemeGetMetric` for `borderWidth`). | `NSWindow.{h,m}` lacks `toolbarStyle` (`NSWindowToolbarStyleAutomatic/Expanded/Preference/Unified/UnifiedCompact`), `titlebarAppearsTransparent`, `titleVisibility`, and `NSWindowStyleMaskFullSizeContentView` (verified in `MacOSX.sdk` `NSWindow.h:243-312`). Missing `NSTrackingSeparatorToolbarItem`, `NSSearchToolbarItem`, `NSMenuToolbarItem`, `NSToolbarItem.navigational`, and `centeredItemIdentifiers`. |
| `Frameworks/AppKit/NSPopover.{h,m}` | 416 | Clean-room MPL-2.0 popover with borderless `_popoverWindow` (`L256-284`), `_EdenPopoverContainerView` (`L36-64`), `NSAppearance` propagation (`L183-197`), `showRelativeToRect:ofView:preferredEdge:` (`L208-291`). | Missing: (1) `Transient`/`Semitransient` outside-click local+global event monitor dismissal; (2) triangular arrow chrome anchored to `positioningRect` with automatic screen-edge flipping; (3) detach-to-window drag (`popoverShouldDetach:`, `detachableWindowForPopover:`); (4) Harmony `NSVisualEffectView` (`NSVisualEffectMaterialPopover`) backing (blur opt-in / OFF by default). |
| `Frameworks/AppKit/NSDraggingManager.{h,m}` + `NSDragging.h` | 990 | Strong clean-room foundation! Implements `NSDraggingImageComponent` (`L52`), `NSDraggingItem`, `NSDraggingSession` (`L34-41`), `NSFilePromiseProvider`, `NSFilePromiseReceiver` (`L44-45`) wired to `NSPasteboard` and `SLS` session IDs. Zero TCC/sandbox blocks. | Missing: (1) `NSView -beginDraggingSessionWithItems:event:source:` wiring; (2) `NSDraggingFormation` multi-item flocking animations; (3) `NSFilePromiseProvider` async background `NSOperationQueue` delivery; (4) `NSSpringLoadingDestination` hover-to-open; (5) Harmony Retina drag-badge pill (item count indicator). |
| `Frameworks/AppKit/{NSOpenPanel,NSSavePanel}.{h,m}` | 575 | Clean `NSDisplay` delegation, `URL`/`URLs`, `directoryURL`, `allowedFileTypes`, `canChooseFiles`/`Directories`, `allowsMultipleSelection`, `beginSheetModalForWindow:completionHandler:` (`NSSavePanel.m:271`). **Zero TCC/sandbox obstruction.** | Missing macOS 11+ `allowedContentTypes` (`NSArray<UTType *> *`), `accessoryViewDisclosed`, `showsTagField`, and Harmony `NSVisualEffectView` sidebar chrome in the backing panel UI. |
| `Frameworks/AppKit/{NSViewController,NSWindowController}.{h,m}` | 564 | `NSViewController`: `initWithNibName:bundle:`, `view`/`loadView`/`viewDidLoad`, `storyboard`, `viewWillAppear`/`DidAppear`/`WillDisappear`/`DidDisappear`. `NSWindowController`: `window`, `contentViewController`, `storyboard`, `loadWindow`, `showWindow:`. (`NSViewController+Hosting.{h,m}` adds `preferredContentSize`, `viewWillLayout`/`viewDidLayout`, child VC containment.) | `NSViewController` missing `presentViewController:asPopoverRelativeToRect:ofView:preferredEdge:behavior:`, `presentViewControllerAsSheet:`, `presentViewControllerAsModalWindow:`, `dismissViewController:`, and `NSSeguePerforming`. |

---

## 2. Apple / macOS First-Principles Mechanics

To run unmodified macOS 11–15 binaries without source changes, EdenOS must match AppKit's exact runtime invariants, pass ordering, and ABI contracts.

### 2.1 Cassowary Auto Layout (`CoreAutoLayout` / `NSISEngine`)

1. **Incremental Simplex & Lexicographic Priorities (`1..1000`):**
   - Every layout item (`NSView` or `NSLayoutGuide`) owns 4 unrestricted simplex variables in its owning window/root `NSISEngine`: `minX`, `minY`, `width`, `height` (with `width >= 0`, `height >= 0` non-negativity).
   - `NSLayoutPriority` spans `(0, 1000]`: `1000.0` (`Required`) constraints use artificial variables in Phase-I simplex and trigger unsatisfiability logging + deterministic conflict reporting (`mutuallyExclusiveConstraints`) without corrupting the tableau if infeasible. Priorities `< 1000.0` (`750` DefaultHigh, `510` DragThatCanResizeWindow, `500` WindowSizeStayPut, `490` DragThatCannotResizeWindow, `250` DefaultLow, `50` FittingSizeCompression) introduce non-negative error variables `(e+, e-)` weighted into the objective function.
   - **Persistent Window/Root Engine + Edit Variables:** On macOS, the `NSWindow` (or an unattached root `NSView`) owns **one persistent `NSISEngine`** for the entire Auto Layout subtree. During live window resize, AppKit registers the window's content `width` and `height` variables as **edit variables** (`addEditVariable:priority:`) and calls `suggestValue:forEditVariable:` on each 60 Hz resize frame — triggering O(k) dual-simplex pivots rather than rebuilding the tableau from scratch.
   - **Stay Constraints:** Unconstrained variables receive weak stay constraints so dragging one pane or resizing a window does not cause unrelated sibling views to jump erratically.

2. **The 3-Pass `NSView` Layout Cycle:**
   - **Pass 1 — Update Constraints (Bottom-Up):** `NSWindow` invokes `updateConstraintsForSubtreeIfNeeded` before layout. Leaves run `updateConstraints` before their superviews so parent containers can react to child constraint additions/removals. Calling `setNeedsUpdateConstraints:YES` dirties the pass.
   - **Pass 2 — Layout (Top-Down):** `NSWindow` runs `layoutSubtreeIfNeeded`. The root `NSISEngine` solves once (`optimize`), and each view's `layout` applies solved frames from the engine (`minX`, `minY`, `width`, `height` converted to AppKit bottom-up or flipped top-down coordinates, pixel-aligned to `1.0 / backingScaleFactor` — `0.5pt` on `2x` Retina) before recursing to subviews. Note: `NSView+LayoutHosting.m` swizzles `layoutSubtreeIfNeeded` to fire `NSViewController` `viewWillLayout`/`viewDidLayout` — preserving this hook ensures SwiftUI `NSHostingView` coexists seamlessly.
   - **Pass 3 — Display:** Dirty views redraw via `displayIfNeeded` / `CATransaction` commit.

3. **Translates Autoresizing Mask, CH/CR, RTL, Baselines, Guides & Grids:**
   - **`translatesAutoresizingMaskIntoConstraints`:** When `YES` on a view participating in an Auto Layout subtree, AppKit synthesizes `NSAutoresizingMaskLayoutConstraint` instances from `frame` and `autoresizingMask` (at `Required` or `WindowSizeStayPut` priority depending on whether the view is the root), rather than blindly freezing the frame at `init` time.
   - **Content Hugging (CH) & Compression Resistance (CR):** For any view with `intrinsicContentSize` (`width != NSViewNoIntrinsicMetric` or `height != NSViewNoIntrinsicMetric`), AppKit installs two inequalities per axis:
     - Hugging: `size <= intrinsic` at `contentHuggingPriorityForOrientation:` (default `250`)
     - Compression Resistance: `size >= intrinsic` at `contentCompressionResistancePriorityForOrientation:` (default `750`)
   - **RTL Resolution:** `NSLayoutAttributeLeading` resolves to `minX` when `userInterfaceLayoutDirection == NSUserInterfaceLayoutDirectionLeftToRight`, and to `minX + width` (`Right`) when `RightToLeft` (with constant sign negated for leading/trailing deltas).
   - **Baselines:** `NSLayoutAttributeFirstBaseline` = `top + firstBaselineOffsetFromTop`; `NSLayoutAttributeLastBaseline` = `bottom - lastBaselineOffsetFromBottom` (using `CTFontGetAscent`/`CTFontGetDescent` on `NSTextField`/`NSButton` cells).
   - **`NSLayoutGuide`:** Virtual layout item participating in `NSISEngine` with its own 4 variables (`minX`, `minY`, `width`, `height`), `owningView`, `frame` (computed from solved variables), and full anchor set — zero `CALayer` or hit-test overhead.
   - **`NSStackView` & `NSGridView`:** `NSStackView` generates real Cassowary constraints across its 3 gravity areas (`Leading`/`Top`, `Center`, `Trailing`/`Bottom`), respecting `distribution`, `alignment`, `spacing`, `customSpacingAfterView:`, `detachesHiddenViews`, and `visibilityPriority`. `NSGridView` manages a 2D matrix of `NSGridRow`/`NSGridColumn`/`NSGridCell` objects (supporting `mergeCellsInHorizontalRange:verticalRange:` and `xPlacement`/`yPlacement`) compiled into row/column guide constraints in the same `NSISEngine`.
   - **macOS 11–15 ABI Symbols (`CoreAutoLayout.tbd` + `AppKit.tbd`):** `NSISEngine`, `NSISVariable`, `NSISLinearExpression`, `NSLayoutConstraint`, `NSContentSizeLayoutConstraint`, `NSIBPrototypingLayoutConstraint`, `NSLayoutAnchor`, `NSLayoutXAxisAnchor`, `NSLayoutYAxisAnchor`, `NSLayoutDimension`, `NSLayoutGuide`, `NSStackView`, `NSGridView`, `NSGridRow`, `NSGridColumn`, `NSGridCell`, `_NSDictionaryOfVariableBindings`, `NSLayoutErrorDomain`, `NSISEpsilon`.

### 2.2 Modern View-Based `NSTableView` / `NSOutlineView` & `NSCollectionView`

1. **Dual-Mode `NSTableView` / `NSOutlineView` Dispatch:**
   - A table operates in **view-based mode** whenever its delegate implements `tableView:viewForTableColumn:row:` (or `outlineView:viewForTableColumn:item:`), and falls back seamlessly to **legacy cell-based mode** otherwise (preserving 100% compatibility with older Cocotron/AppKit apps).
   - **Hierarchy & Pool Recycling:** Each visible row is an `NSTableRowView` (drawing selection highlight, alternating background, group-row material, separator inset) containing one `NSView` (typically `NSTableCellView` with `textField`, `imageView`, `objectValue`, `backgroundStyle`) per visible column.
   - `registerNib:forIdentifier:` stores an `NSNib` per `NSUserInterfaceItemIdentifier`. `makeViewWithIdentifier:owner:` pops a recycled view from an identifier-keyed reuse queue (calling `prepareForReuse`), or instantiates the registered nib (or an IB-archived prototype view inside the column's nib) if the queue is empty.
   - **Variable & Automatic Row Heights:** Prefix-sum Fenwick/segment array (or cached row-origin table) maps `y -> row` in O(log N) instead of O(N) linear scan (`NSTableView.m:373, 418`). When `usesAutomaticRowHeights == YES`, each visible row's `NSTableRowView` solves its Auto Layout constraints against the column widths (`fittingSize.height`), updates the row height cache, and adjusts scroll content size without scroll-jump.
   - **Floating Group Rows & Batch Updates:** Rows where `tableView:isGroupRow:` returns `YES` span full table width and pin to `visibleRect.origin.y` when `floatsGroupRows == YES`. `beginUpdates` / `endUpdates` coalesce `insertRowsAtIndexes:withAnimation:`, `removeRowsAtIndexes:withAnimation:`, and `moveRowAtIndex:toIndex:` into a single `NSAnimationContext` transaction.

2. **`NSDiffableDataSourceSnapshot` & Diffable Data Sources:**
   - `NSDiffableDataSourceSnapshot<SectionIdentifierType, ItemIdentifierType>` stores ordered unique sections and per-section unique item identifiers (enforcing uniqueness via hash tables).
   - `applySnapshot:animatingDifferences:` diffs the old and new snapshots using **Paul Heckel's O(N) algorithm** (with unique-item table + forward/backward pass for minimal deletes, inserts, moves, and reloads), then drives `NSTableView` (`beginUpdates`/`endUpdates`) or `NSCollectionView` (`performBatchUpdates:completionHandler:`).

3. **Modern 10.11+ `NSCollectionView` & Compositional Layout:**
   - **Architecture:** `NSCollectionView` delegates geometry to an `NSCollectionViewLayout` subclass: `invalidateLayoutWithContext:` -> `prepareLayout` -> `collectionViewContentSize` -> `layoutAttributesForElementsInRect:` (visible-rect culling via spatial index/buckets) -> `layoutAttributesForItemAtIndexPath:` / `layoutAttributesForSupplementaryElementOfKind:atIndexPath:`.
   - **`NSCollectionViewFlowLayout`:** Line-wrapping horizontal/vertical flow with `itemSize`, `estimatedItemSize` (self-sizing via `preferredLayoutAttributesFittingAttributes:`), `minimumInteritemSpacing`, `minimumLineSpacing`, `sectionInset`, and `sectionHeadersPinToVisibleBounds`.
   - **`NSCollectionViewCompositionalLayout` (macOS 10.15+):** Declarative hierarchy of `NSCollectionLayoutSize` (`fractionalWidth`, `fractionalHeight`, `absolute`, `estimated`) -> `NSCollectionLayoutItem` -> `NSCollectionLayoutGroup` (horizontal/vertical/custom nested groups) -> `NSCollectionLayoutSection` (with `orthogonalScrollingBehavior` embedding nested horizontal `NSScrollView` strips, `boundarySupplementaryItems`, `decorationItems`, and `visibleItemsInvalidationHandler`).
   - **Reuse & Selection:** Per-identifier reuse queues for `NSCollectionViewItem` (`NSViewController` subclass) and supplementary `NSView`s; rubber-band marquee selection (`mouseDragged:`) with Shift/Cmd modifiers and `NSIndexPath` selection sets.

### 2.3 Compiled `.nib` (`NIBArchive`) & `.storyboardc` Pipeline

1. **Binary `NIBArchive` Format (Verified in `Docs/specs/nib-archive.md`):**
   - 50-byte fixed header: 10-byte magic `"NIBArchive"`, `formatVersion` (1), `coderVersion` (9 or 10), followed by `(count, offset)` uint32 LE pairs for 4 contiguous tables: **Objects** (`3 × VInt32`: `classIndex`, `firstValue`, `valueCount`), **Keys** (`VInt32 len + UTF-8 bytes`), **Values** (`VInt32 keyRef + uint8 type [0..10] + payload`), and **Classes** (`VInt32 nameLen + VInt32 fallbackCount + uint32[fallbackCount] + NUL-terminated name`), optional 4-byte `"LNE\0"` trailer.
   - Typed values: `0=int8`, `1=int16`, `2=int32`, `3=int64`, `4=false`, `5=true`, `6=float32`, `7=float64`, `8=VInt32-prefixed bytes`, `9=nil`, `10=uint32 object ref`.
   - Geometry (`NSRect`/`NSPoint`/`NSSize`) is encoded either as type-8 inline byte blobs (`0x06`/`0x07` prefix in `UINibEncoder`) or type-10 `NSString` references (`"{{x, y}, {w, h}}"`). `NSNumber` can carry `NS.intval`, `NS.dblval`, `NS.fltval`, or `NS.boolval`.
2. **`NSIBObjectData` Graph & Wiring Order:**
   1. Decode object graph (`IB.objectdata`) via unified `NIBArchive` decoder (or `NSKeyedUnarchiver` for legacy bplist nibs). Substitute `NSClassSwapper` at allocation time **before** `initWithCoder:` (single allocation, zero double-init).
   2. Resolve `NSView` archived `NSViewConstraints` (`NSLayoutConstraint` array) and activate them on the owning view/window engine.
   3. Wire connectors in strict macOS order: `NSNibOutletConnector` (setter -> ivar -> KVC, supporting Swift-mangled properties), `NSNibControlConnector` (target/action), `NSNibBindingConnector` (KVO bindings + value transformers), `NSNibHelpConnector`, `NSNibAXRelationshipConnector`.
   4. Retain top-level objects, set `NSApp.mainMenu` if present, send `awakeFromNib` to all decoded objects (and File's Owner), then order `visibleWindows` front.
3. **`.storyboardc` Bundle & `NSStoryboardSegue`:**
   - `Info.plist` keys: `NSStoryboardDesignatedEntryPointIdentifier`, `NSStoryboardMainMenu`, `NSViewControllerIdentifiersToNibNames`, `NSWindowControllerIdentifiersToNibNames`, `NSStoryboardRelationships`.
   - Segue templates decoded from scene nibs: `NSStoryboardRelationshipSegueTemplate` (wires `NSWindowController.contentViewController`, `NSSplitViewController` split items, `NSTabViewController` tab items), `NSStoryboardShowSegueTemplate`, `NSStoryboardModalSegueTemplate`, `NSStoryboardSheetSegueTemplate`, `NSStoryboardPopoverSegueTemplate`, `NSStoryboardCustomSegueTemplate`.
   - `NSSeguePerforming`: check `shouldPerformSegueWithIdentifier:sender:`, instantiate destination controller, call `prepareForSegue:sender:`, execute `[segue perform]`.

### 2.4 Modern Shell Controls & Drag-and-Drop

- **`NSSplitViewController` + `NSSplitViewItem`:** Manages an `NSSplitView` backed by child `NSViewController`s. Each `NSSplitViewItem` carries a `behavior` (`Default`, `Sidebar`, `ContentList`, `Inspector`), `minimumThickness`/`maximumThickness`/`preferredThicknessFraction` (default `NSSplitViewItemUnspecifiedDimension = -1.0`), `canCollapse`, `collapsed` (animated via `NSAnimationContext` / `animator`), `holdingPriority`, and `allowsFullHeightLayout` (sidebar/inspector extends behind the unified titlebar when `NSWindowStyleMaskFullSizeContentView` is set). Sidebar items automatically wrap or style with `NSVisualEffectMaterialSidebar` (respecting EdenOS's opt-in backdrop blur policy).
- **`NSToolbar` Unified Titlebar + Modern Items:** `NSWindow.toolbarStyle` (`Unified` = 52pt combined titlebar+toolbar; `UnifiedCompact` = 38pt; `Expanded` = title above toolbar; `Preference` = centered icon+label). `NSTrackingSeparatorToolbarItem` tracks a specific `NSSplitView` divider index so the toolbar seamlessly splits between sidebar chrome and content chrome. `NSSearchToolbarItem` expands/collapses an `NSSearchField` on click. All chrome consumes Harmony semantic tokens (`CUIHarmonyThemeCopyColor` / `NSAppearance`).
- **`NSPopover`:** Anchors to `positioningRect` of `positioningView` at `preferredEdge`, automatically flipping to the opposite edge if clipped by `NSScreen.visibleFrame`. Draws a 12pt rounded-corner card with an 8pt directional arrow, Harmony `NSVisualEffectMaterialPopover` surface (flat translucent tint by default; compositor blur opt-in), and installs a local+global `NSEvent` monitor for `Transient`/`Semitransient` outside-click dismissal. Supports drag-to-detach via `popoverShouldDetach:` / `detachableWindowForPopover:`.
- **`NSDraggingSession` & `NSFilePromiseProvider`/`Receiver`:** `NSView -beginDraggingSessionWithItems:event:source:` creates an `NSDraggingSession` backed by `NSPasteboard` and `SkyLight` drag-window tracking, supports `NSDraggingFormation` multi-item flocking and a Retina count badge, and delivers `NSFilePromiseProvider` payloads asynchronously on a background `NSOperationQueue` directly to the destination URL with **zero TCC or sandbox obstruction** (strictly honoring EdenOS's FREEDOM policy).

---

## 3. Upstream Open-Source Evaluation (Permissive Only — Dual-Arch `arm64` + `amd64`)

### 3.1 Cassowary Linear Constraint Solvers

| Candidate | Repo & Version / Activity | License | Language & Build Footprint | Technical Fit & Dual-Arch (`arm64` + `amd64` SSE2) | Verdict |
|---|---|---|---|---|---|
| **`starwing/amoeba`** | `https://github.com/starwing/amoeba` (active; commit `9b1aacd`, Dec 2026; CI with ASan/UBSan + fuzzing) | **MIT** | Pure Clean C89/C99 single-header (`amoeba.h`, ~1,600 LOC). Zero dependencies, zero C++ STL/RTTI/exceptions. ~35–45 KB compiled `.o`. | Incremental dual-simplex with `AM_USE_DOUBLE` (IEEE-754 `double`, 100% deterministic across `arm64` & `amd64` baseline SSE2). Features **per-edit suggest row cache** (`4.0 µs` for 9 live-resize edits on 272-box/1104-constraint UI scene), `am_error()` residual reporting, custom allocator hook, and `am_dump()`/`am_load()` state snapshots. Ideal for `PrivateFrameworks/CoreAutoLayout` (re-exported by `Foundation` and `AppKit`) with zero `libc++` coupling. | **PRIMARY PICK** (vendor `amoeba.h` in `Libraries/amoeba/` or `PrivateFrameworks/CoreAutoLayout/vendor/amoeba.h` with `_PROVENANCE`, wrap behind `CoreAutoLayout` `NSISEngine`). |
| **`nucleic/kiwi`** | `https://github.com/nucleic/kiwi` (v1.5.1, active; commit `898d5cf`, Oct 2026) | **BSD-3-Clause** | C++11 header-only (`kiwi/*.h`, ~2,200 LOC). Requires `libc++` (`std::vector`, `std::map`, exceptions). ~90–120 KB compiled `.o`. | Mature, widely deployed (Python `kiwisolver` / Matplotlib), recent dual-simplex stay optimizations. However, pulls C++ exceptions and `libc++` into `CoreAutoLayout.framework` (which `Foundation` re-exports) and lacks `amoeba`'s per-edit suggest cache. | **RUNNER-UP** (acceptable fallback if C++11 wrapper is ever preferred; not needed given `amoeba`). |
| **`Nocte-/rhea`** | `https://github.com/Nocte-/rhea` (last major updates ~8+ years ago) | **MIT** | C++11 multi-file library. | Modernized original Cassowary C++ port; unmaintained, slower than both `kiwi` and `amoeba`. | **REJECT** (stale). |
| **Yoga (`facebook/yoga`) / Taffy** | `facebook/yoga` (MIT, C++) / `DioxusLabs/taffy` (MIT, Rust) | MIT | C++ / Rust Flexbox + CSS Grid engines. | **Architecturally incompatible with `NSLayoutConstraint`.** Flexbox/Grid is strictly tree-hierarchical and cannot solve arbitrary linear inequalities (`a.leading >= b.trailing + 8`), cross-hierarchy constraints, or `1..1000` priority tradeoffs. | **REJECT** (wrong mathematical model for Auto Layout). |
| **Original Cassowary C++ / `cassowary-0.60`** | Badros & Borning reference C++ | **LGPL-2.1** | Legacy C++ | **EXPLICITLY REJECTED** — LGPL violates EdenOS's Zero-GPL/LGPL policy. | **BANNED (LGPL)** |

**Integration Boundary for `starwing/amoeba`:**
- Vendor single-header `amoeba.h` (pinned to verified commit hash, MIT license recorded in `Libraries/_PROVENANCE`) at `Libraries/amoeba/amoeba.h`.
- Compile inside `PrivateFrameworks/CoreAutoLayout` with `#define AM_USE_DOUBLE` and `#define AM_IMPLEMENTATION` in a single C translation unit (`PrivateFrameworks/CoreAutoLayout/cal_amoeba_bridge.c`), replacing the hand-rolled 1,191-line `cassowary.c` while keeping `NSISEngine`'s Objective-C ABI unchanged.
- Wrap `am_Solver` with a thin priority-mapping layer (`NSLayoutPriority` `1..999` -> continuous `amoeba` strength `(0, AM_STRONG*1000]`, `1000.0` -> `AM_REQUIRED`), atomic unsatisfiability detection (`AM_UNSATISFIED`/`AM_UNBOUND` returns `NO` + populates `mutuallyExclusiveConstraints` without mutating solved variable bindings), and edit-variable registration for `NSWindow` live resize.

### 3.2 Diffing & Collection Layout Algorithms

| Candidate | Repo & License | Language | Evaluation & Integration Fit | Verdict |
|---|---|---|---|---|
| **Paul Heckel O(N) Diffing (Algorithm + `ra1028/DifferenceKit` Apache-2.0 reference)** | `https://github.com/ra1028/DifferenceKit` (**Apache-2.0**) & Swift stdlib `CollectionDifference` (**Apache-2.0**) | Swift / Clean-room C/ObjC | Heckel's 1978 O(N) algorithm (hash-indexed unique-item matching + forward/backward pass + staged changesets) handles 10,000-row table/collection snapshots in `< 1 ms` with move inference, outperforming O(ND) Myers on large reorders. Clean-room 250-line C/ObjC implementation inside `AppKit` pairs directly with EdenOS's existing `Frameworks/Foundation/NSOrderedCollectionDifference.{h,m}` with zero external library bloat. | **PRIMARY PICK** (zero-dependency C/ObjC Heckel O(N) engine backing `NSDiffableDataSourceSnapshot`). |
| **`IGListKit` (`Instagram/IGListKit`)** | MIT (ObjC++ / iOS-centric) | ObjC++ | Implements Heckel diffing for `UICollectionView`, but heavily coupled to UIKit/iOS types and ObjC++ build flags. | **REFERENCE ONLY** (algorithmic reference; do not vendor UIKit code). |
| **GNU `diffutils` / LGPL diff libs** | **GPL-3.0 / LGPL** | C | **EXPLICITLY REJECTED** — GPL/LGPL banned. | **BANNED (GPL/LGPL)** |

**Compositional Layout (`NSCollectionViewCompositionalLayout`):**
- Pure geometry calculation over `NSCollectionLayoutSize`/`Item`/`Group`/`Section` structs (~800–1,200 LOC clean-room ObjC) directly over `AppKit`/`CoreAnimation` (`NSScrollView` for orthogonal sections + spatial bucket index for O(log N) `layoutAttributesForElementsInRect:`). No external library needed.

### 3.3 NIBArchive / Storyboard Reference Implementations

- **Primary Source of Truth:** EdenOS's own clean-room specs (`Docs/specs/nib-archive.md` and `Docs/specs/nib-appkit-keys.md`) plus host-vs-guest black-box parity testing (`tools/tests/D1-nibdump.c`).
- **Permissive Community Format References:** `tokenbleed/nibkit` (MIT/permissive format docs) and Mothers Ruin *Archaeology — UIKit NIB Archives* (public format write-up already cited in `Docs/specs/nib-archive.md:4-6`).
- **Explicitly Rejected:** GNUstep `libgnustep-gui` NIB/Gorm loaders (**LGPL-2.1+**) — **strictly banned**; do not inspect or copy any GNUstep code.
- **Unification Decision:** Consolidate `Frameworks/AppKit/nib.subproj/D1NibArchiveCore.h` and `PrivateFrameworks/UIFoundation/nibarchive.{h,c}` onto one shared, bounds-checked pure-C `NIBArchive` parser so `UINibDecoder` and `NSNibArchiveDecoder` can never diverge.

---

## 4. Proposed Phased Implementation Plan (4 Strictly Disjoint Work Packages)

All four work packages are designed for **parallel fleet execution** with **zero file overlap** with each other and **zero overlap** with in-flight tracks:
- **SwiftUI (`P8-SUI-*`):** Owns `NSView+LayoutHosting.{h,m}`, `NSViewController+Hosting.{h,m}` — untouched.
- **TextKit (`P8-TEXT-*`):** Owns `NSTextView.subproj/*`, `NSAttributedString*`, `PrivateFrameworks/UIFoundation/UIFoundation.{h,m}` text classes — untouched.
- **CoreAnimation (`P8-CA-*`):** Owns `Frameworks/QuartzCore/*` — untouched.
- **PDFKit (`P8-IMG-*`):** Owns `Frameworks/PDFKit/*` — untouched.

To avoid `Frameworks/AppKit/Makefile` merge conflicts across parallel slots, each WP registers its new `.m`/`.h` files via a dedicated makefile fragment (`Frameworks/AppKit/mk/p8-appkit-{1..4}.mk`) included by `Frameworks/AppKit/Makefile` (or landed sequentially in the final integration commit).

### WP1: `P8-APPKIT-1` — Persistent `amoeba`-Backed Cassowary Auto Layout, `NSLayoutGuide`, `NSStackView`, `NSGridView`
- **Owned Files:**
  - `Libraries/amoeba/amoeba.h` (+ `Libraries/_PROVENANCE` entry)
  - `PrivateFrameworks/CoreAutoLayout/{CoreAutoLayout.h,CoreAutoLayout.m,cal_amoeba_bridge.c,Makefile,CMakeLists.txt}` (retires `cassowary.{h,c}`)
  - `Frameworks/AppKit/NSView+AutoLayout.{h,m}`
  - `Frameworks/AppKit/NSLayoutGuide.{h,m}` (new)
  - `Frameworks/AppKit/NSStackView.{h,m}`
  - `Frameworks/AppKit/NSGridView.{h,m}` (new — includes `NSGridRow`, `NSGridColumn`, `NSGridCell`)
  - `tools/tests/HB-P8-appkit-autolayout-gate.{sh,m}`
- **Scope:**
  - Replace hand-rolled `cassowary.c` with `starwing/amoeba` (`AM_USE_DOUBLE`).
  - Move from ephemeral per-view `NSISEngine` (`NSView+AutoLayout.m:345`) to a **persistent per-window / per-root `NSISEngine`** solving cross-hierarchy constraints, using edit variables + stays for 60 Hz live resize.
  - Implement true 3-pass cycle (`updateConstraintsForSubtreeIfNeeded` -> `layoutSubtreeIfNeeded` -> `displayIfNeeded`), `NSAutoresizingMaskLayoutConstraint` synthesis, `fittingSize` via `NSLayoutPriorityFittingSizeCompression`, RTL `Leading`/`Trailing` resolution, real `firstBaseline`/`lastBaseline` offsets, `NSLayoutGuide` (`safeAreaLayoutGuide`, `contentLayoutGuide`), Cassowary-backed `NSStackView` (all 3 gravity areas + all 5 distributions + `detachesHiddenViews`), and `NSGridView`.
- **Dependencies:** None (unblocks `P8-APPKIT-2`, `P8-APPKIT-3`, `P8-APPKIT-4` for Auto Layout sizing, though all 4 can compile in parallel against the existing `CoreAutoLayout.h` ABI).
- **Verification Gate (`arm64` + `amd64`):**
  - Host-vs-guest numerical parity probe (50+ constraint graphs: inequalities, CH/CR, RTL, cross-hierarchy, `NSLayoutGuide`, `NSStackView`, `NSGridView`, infeasible conflict rollback) verifying `< 1e-4` pt error vs macOS `CoreAutoLayout`.
  - Live-resize benchmark (`200+` constraints, 60 resize steps) verifying `< 1 ms/frame` on `arm64` HVF and zero AVX/SSE3+ instructions on `amd64` TCG.

### WP2: `P8-APPKIT-2` — View-Based `NSTableView`/`NSOutlineView`, Compositional `NSCollectionView`, and `NSDiffableDataSourceSnapshot`
- **Owned Files:**
  - `Frameworks/AppKit/NSTableView.{h,m}`, `Frameworks/AppKit/NSOutlineView.{h,m}`, `Frameworks/AppKit/NSTableColumn.{h,m}`
  - `Frameworks/AppKit/NSTableCellView.{h,m}` (new), `Frameworks/AppKit/NSTableRowView.{h,m}` (new)
  - `Frameworks/AppKit/NSCollectionView/{NSCollectionView,NSCollectionViewItem,NSCollectionViewLayout,NSCollectionViewFlowLayout,NSCollectionViewCompositionalLayout}.{h,m}`
  - `Frameworks/AppKit/NSDiffableDataSource.{h,m}` (new — `NSDiffableDataSourceSnapshot`, `NSTableViewDiffableDataSource`, `NSCollectionViewDiffableDataSource`, Heckel O(N) engine)
  - `tools/tests/HB-P8-appkit-dataviews-gate.{sh,m}`
- **Scope:**
  - Dual-mode `NSTableView`/`NSOutlineView` (view-based `NSTableRowView`/`NSTableCellView` pool recycling + legacy `NSCell` fallback), 64-bit `NSInteger`/`CGFloat` delegate ABI fixes, O(log N) row-origin Fenwick/prefix cache, `usesAutomaticRowHeights`, `floatsGroupRows`, `beginUpdates`/`endUpdates` animations.
  - Full 10.11+/10.15+ `NSCollectionView` + `NSCollectionViewFlowLayout` + `NSCollectionViewCompositionalLayout` (sections/groups/items, orthogonal scrolling, supplementary views, marquee selection).
  - `NSDiffableDataSourceSnapshot` + `NSTableViewDiffableDataSource` + `NSCollectionViewDiffableDataSource`.
  - Harmony styling: semantic `NSColor` (`controlBackgroundColor`, `alternatingContentBackgroundColors`, `selectedContentBackgroundColor`, `separatorColor`) in both Harmony Modern & Classic, Light & Dark mode, `2x` Retina.
- **Dependencies:** Soft dependency on `P8-APPKIT-1` for `usesAutomaticRowHeights` (`fittingSize`).
- **Verification Gate (`arm64` + `amd64`):**
  - Headless unit/parity tests: 10,000-row view recycling (bounded live subview count `<= visibleRows + 4`), Heckel O(N) diffing stress test (inserts/deletes/moves/reloads `< 2 ms`), Flow + Compositional + Orthogonal layout geometry checks.
  - QEMU `2x` Retina Light + Dark QMP PNG visual critique (`>= 2` passes) of a showcase window containing a view-based `NSOutlineView` sidebar, a multi-column variable-height `NSTableView`, and a compositional `NSCollectionView` grid.

### WP3: `P8-APPKIT-3` — Unified `NIBArchive` Decoder, Full `.storyboardc` Segues & Auto Layout Constraint Instantiation
- **Owned Files:**
  - `Frameworks/AppKit/nib.subproj/{D1NibArchiveCore.h,NSNibArchiveDecoder.{h,m},NSNib.{h,m},NSNibLoading.{h,m},NSIBObjectData.{h,m},NSNibOutletConnector.{h,m},NSNibBindingConnector.{h,m},NSNibControlConnector.{h,m}}`
  - `Frameworks/AppKit/NSStoryboard.{h,m}`
  - `Frameworks/AppKit/NSViewController+Storyboard.{h,m}` (new — `NSSeguePerforming`, modal/sheet/popover presentation methods without touching `NSViewController+Hosting.{h,m}`)
  - `tools/tests/HB-P8-appkit-nib-storyboard-gate.{sh,m}`
- **Scope:**
  - Fix `NSNibArchiveDecoder.m` (`NSNumber` double/float/bool payloads, eliminate double-init on `NSClassSwapper`/custom classes, add `NSSecureCoding` `decodeObjectOfClass:forKey:` & `NSData`/`NSURL`/`NSDate` decoding) and share the unified bounds-checked C parser with `nibarchive.h`.
  - Add `NSNib -initWithNibData:bundle:`, post-decode `NSLayoutConstraint` activation (`NSViewConstraints`), and full `NSNibBindingConnector` KVO wiring.
  - Complete `NSStoryboard`: `NSWindowControllerIdentifiersToNibNames`, all segue types (`show`, `modal`, `sheet`, `popover`, `custom`, `splitView`/`tabView` relationship segues), `prepareForSegue:sender:`, `shouldPerformSegueWithIdentifier:sender:`, and `instantiateControllerWithIdentifier:creator:`.
- **Dependencies:** Soft dependency on `P8-APPKIT-1` for decoded `NSLayoutConstraint` solving and `P8-APPKIT-4` for `NSSplitViewController` relationship segues.
- **Verification Gate (`arm64` + `amd64`):**
  - Host-vs-guest `D1-nibdump` FNV-1a parity across real Xcode-compiled `.nib` and `.storyboardc` fixtures (including Auto Layout constraints, `NSTableCellView` prototype nibs, and multi-scene segues).
  - In-guest boot test instantiating a compiled multi-scene `.storyboardc` (MainMenu + WindowController + SplitViewController + sheet/popover segues) with zero leaked/missing outlets or broken constraints.

### WP4: `P8-APPKIT-4` — `NSSplitViewController`, Unified `NSToolbar`, Arrowed `NSPopover`, `NSDraggingSession` & Modern `NSOpenPanel`/`NSSavePanel`
- **Owned Files:**
  - `Frameworks/AppKit/NSSplitView.{h,m}`
  - `Frameworks/AppKit/NSSplitViewController.{h,m}` (new), `Frameworks/AppKit/NSSplitViewItem.{h,m}` (new)
  - `Frameworks/AppKit/NSToolbar.subproj/{NSToolbar.{h,m},NSToolbarItem.{h,m},NSToolbarView.{h,m},NSTrackingSeparatorToolbarItem.{h,m},NSSearchToolbarItem.{h,m}}`
  - `Frameworks/AppKit/NSWindow+ToolbarStyle.{h,m}` (new — `toolbarStyle`, `titlebarAppearsTransparent`, `titleVisibility`, `NSWindowStyleMaskFullSizeContentView` without colliding with core `NSWindow.m`)
  - `Frameworks/AppKit/NSPopover.{h,m}`
  - `Frameworks/AppKit/NSDraggingManager.{h,m}`, `Frameworks/AppKit/NSView+Dragging.{h,m}` (new)
  - `Frameworks/AppKit/NSOpenPanel.{h,m}`, `Frameworks/AppKit/NSSavePanel.{h,m}`
  - `tools/tests/HB-P8-appkit-shell-controls-gate.{sh,m}`
- **Scope:**
  - Implement `NSSplitViewController` + `NSSplitViewItem` (`Sidebar`/`ContentList`/`Inspector`, `NSSplitViewItemUnspecifiedDimension`, animated collapse, `allowsFullHeightLayout`, Harmony hairline dividers).
  - Implement `NSWindowToolbarStyle` (`Unified`/`UnifiedCompact`/`Expanded`/`Preference`), `NSTrackingSeparatorToolbarItem`, `NSSearchToolbarItem`, and Harmony Modern/Classic titlebar-toolbar integration.
  - Upgrade `NSPopover` with directional arrow geometry, screen-edge flipping, transient/semitransient outside-click dismissal, detach-to-window drag, and Harmony `NSVisualEffectMaterialPopover` (blur strictly opt-in / OFF by default).
  - Wire `NSView -beginDraggingSessionWithItems:event:source:`, multi-item formation + Retina count badge, async `NSFilePromiseProvider` delivery (zero TCC/sandbox blocks).
  - Add `allowedContentTypes` (`UTType`) to `NSOpenPanel`/`NSSavePanel` (zero TCC/sandbox blocks, Harmony sidebar styling).
- **Dependencies:** Soft dependency on `P8-APPKIT-1` for split-view/toolbar Auto Layout.
- **Verification Gate (`arm64` + `amd64`):**
  - Functional tests: sidebar collapse/expand, tracking separator alignment on divider drag, popover outside-click & detach, drag-and-drop file promise delivery to `/tmp` with zero TCC prompts, `NSOpenPanel` `allowedContentTypes` filtering.
  - QEMU `2x` Retina Light + Dark QMP PNG visual critique (`>= 2` passes against `/Users/ariya/eden-os/desktop-mockup.jpeg` and modern macOS standards) covering Harmony Modern + Classic, unified titlebar/toolbar, sidebar split view, and arrowed popover chrome.

---

## 5. Harmony Design System, Privacy & Freedom Alignment

1. **Harmony Modern (Default) & Harmony Classic (Opt-In):** Every new surface (`NSTableRowView`, `NSSplitView` hairline dividers, `NSToolbarView` unified titlebar, `NSPopover` container, drag count badge) must query `NSAppearance` (`effectiveAppearance`) + `CUIHarmonyThemeCopyColor`/`CUIHarmonyThemeGetMetric` semantic tokens — zero hardcoded RGB or opaque per-app hacks.
2. **Opt-In Heavy Visual Effects:** `NSVisualEffectView` surfaces (`Sidebar`, `Popover`, `HeaderView`) render crisp translucent Harmony tinted fills at 60 Hz by default; full-window compositor Gaussian backdrop blur remains strictly **opt-in / OFF by default** to keep CPU/RAM overhead low on both `arm64` HVF and `amd64` TCG.
3. **Freedom & Zero Lockdown:** `NSOpenPanel`, `NSSavePanel`, and `NSFilePromiseProvider`/`NSFilePromiseReceiver` operate with standard UNIX user/group/filesystem permissions and **zero** macOS TCC prompts, powerbox sandboxing, or security-scoped bookmark restrictions. Zero remote nib/asset fetching, zero telemetry.

---

## 6. Explicit "Do NOT Build / Defer" List

To prevent scope creep and maintain strict focus on macOS 11–15 binary compatibility:
- **Do NOT build** Interface Builder authoring/compilation tools (`ibtool` / `.xib` XML-to-binary compiler); EdenOS only loads compiled `.nib` and `.storyboardc` artifacts at runtime.
- **Do NOT build** legacy `NSMatrix`/`NSBrowser` modernization or `NSCell`-era animations beyond preserving existing Cocotron compatibility.
- **Do NOT build** `NSTouchBar` (deprecated hardware-only Apple silicon/T2 strip; keep stubbed/no-op).
- **Do NOT build** `NSCollectionViewTransitionLayout` interactive pinch-to-transition or `NSPopoverTouchBarItem`.
- **Do NOT build** macOS Powerbox out-of-process `NSOpenPanel`/`NSSavePanel` XPC sandboxing (violates FREEDOM policy; in-process panels with normal UNIX permissions are cleaner and faster).
- **Do NOT duplicate** `UIFoundation` TextKit classes or touch `NSView+LayoutHosting.{h,m}` / `NSViewController+Hosting.{h,m}` (owned by Tracks #45 and `P8-SUI-*`).
