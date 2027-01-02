/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockInteraction.swift -- pointer, click, drag-reorder, stack and menu
 * handling for the DockController.
 *
 * Everything here is event-driven: handlers only mutate DockBar state and
 * call wake().  Layout is re-run for hit testing through the same pure
 * DockLayoutEngine; nothing is drawn from this file.
 */

import Foundation
import CoreGraphics

extension DockController {

    // MARK: Input entry point

    func handleInput(_ event: DockInputEvent) {
        guard started, !bars.isEmpty else { return }
        let now = DockFrameClock.now()
        let kind = event.kind
        let located = locatePoint(xPx: event.xPx, yPx: event.yPx)

        if located == nil {
            if kind == Int32(DOCK_INPUT_POINTER_MOVE) {
                for bar in bars where bar.pointerPt != nil {
                    bar.pointerPt = nil
                    if !bar.isDragging { bar.pointerDirty = true }
                }
                wake()
            } else if kind == Int32(DOCK_INPUT_KEY_DOWN), event.keyCode == UInt32(DOCK_KEY_ESCAPE) {
                handleEscape(now: now)
            }
            return
        }
        guard let (bar, pt) = located else { return }

        for other in bars where other !== bar && other.pointerPt != nil {
            other.pointerPt = nil
            if !other.isDragging { other.pointerDirty = true }
        }

        switch kind {
        case Int32(DOCK_INPUT_POINTER_MOVE):
            if bar.menuOpen { bar.pointerPt = pt; return }
            bar.pointerPt = pt
            pointerMoved(bar, pt: pt, now: now)
        case Int32(DOCK_INPUT_LEFT_DOWN):
            leftDown(bar, pt: pt, now: now, rightClick: false, controlDown: event.controlDown)
        case Int32(DOCK_INPUT_RIGHT_DOWN):
            leftDown(bar, pt: pt, now: now, rightClick: true, controlDown: event.controlDown)
        case Int32(DOCK_INPUT_LEFT_UP), Int32(DOCK_INPUT_RIGHT_UP), Int32(DOCK_INPUT_OTHER_UP):
            if bar.menuOpen { return }
            leftUp(bar, pt: pt, now: now)
        case Int32(DOCK_INPUT_KEY_DOWN):
            if !bar.menuOpen, event.keyCode == UInt32(DOCK_KEY_ESCAPE) {
                handleEscape(now: now)
            }
        default:
            break
        }
    }

    func locatePoint(xPx: Double, yPx: Double) -> (DockBar, CGPoint)? {
        for bar in bars {
            let d = bar.display
            if xPx >= d.originXPx && xPx < d.originXPx + d.pixelWidth &&
                yPx >= d.originYPx && yPx < d.originYPx + d.pixelHeight {
                let s = max(1.0, d.scale)
                return (bar, CGPoint(x: (xPx - d.originXPx) / s, y: (yPx - d.originYPx) / s))
            }
        }
        return nil
    }

    var mainBar: DockBar? {
        bars.first(where: { $0.display.isMain }) ?? bars.first
    }

    func handleEscape(now: Double) {
        for bar in bars {
            if let stack = bar.stack, !stack.closing {
                closeStack(bar, now: now)
            }
            if bar.isDragging {
                cancelDrag(bar, now: now)
            }
            if bar.pressedTileID != nil {
                bar.pressedTileID = nil
                bar.animations.setPressed(tileID: nil, now: now)
            }
        }
        wake()
    }

    // MARK: Pointer state evaluation

    /// Recompute pointer-in-bar, hovered tile / stack item, label, and the
    /// animation targets that depend on the pointer.  Never draws.
    func refreshPointer(_ bar: DockBar, now: Double) {
        guard let pt = bar.pointerPt else {
            bar.pointerInBar = false
            bar.hoveredTileID = nil
            updateHover(bar, tileID: nil, now: now)
            updateStackHover(bar, entry: nil)
            updateAutoHide(bar, now: now)
            updateMagnificationTarget(bar, now: now)
            updateStackTarget(bar, now: now)
            return
        }

        // 1. Full-screen policy: hidden bars keep a thin edge strip.  When the
        //    pointer enters that strip, raise the edge-reveal override.
        let d0 = bar.visibility.evaluate()
        if d0.hiddenForFullscreen && !d0.showsDock && bar.animations.autoHide.value < 0.5 {
            var hiddenInput = makeInput(for: bar, now: now)
            hiddenInput.hiddenForFullscreen = true
            hiddenInput.pointerInBar = false
            hiddenInput.autoHideReveal = 0
            let stripLayout = DockLayoutEngine.layout(hiddenInput)
            if stripLayout.barRect.contains(pt) {
                bar.visibility.setShowOverride(DockVisibilityPolicy.overridePointerEdge, true)
            }
        }

        let d1 = bar.visibility.evaluate()
        bar.hiddenForFullscreen = !d1.showsDock && d1.hiddenForFullscreen
        let input = makeInput(for: bar, now: now)
        var layout = DockLayoutEngine.layout(input)

        // 2. Edge override drops once the bar is fully revealed and the
        //    pointer has left the bar's tracking region.
        if bar.visibility.showOverrideFlags.contains(DockVisibilityPolicy.overridePointerEdge),
           bar.animations.autoHide.value >= 0.999, !layout.barRect.contains(pt) {
            bar.visibility.setShowOverride(DockVisibilityPolicy.overridePointerEdge, false)
            let d2 = bar.visibility.evaluate()
            bar.hiddenForFullscreen = !d2.showsDock && d2.hiddenForFullscreen
            layout = DockLayoutEngine.layout(makeInput(for: bar, now: now))
        }
        bar.lastLayout = layout
        bar.pointerInBar = layout.barRect.contains(pt)

        if bar.isDragging {
            bar.hoveredTileID = nil
            updateHover(bar, tileID: nil, now: now)
        } else if let stack = bar.stack, !stack.closing {
            // Hovering inside an expanded stack highlights its items.
            let entry = layout.stackEntry(at: pt) ?? stackHoverEntry(stack: stack, layout: layout, at: pt)
            updateStackHover(bar, entry: entry)
            bar.hoveredTileID = nil
            updateHover(bar, tileID: nil, now: now)
        } else {
            var effective: UInt32? = nil
            if bar.pointerInBar, let hit = layout.tileID(at: pt), let tile = tileByID[hit],
               tile.kind.isIconTile {
                effective = hit
            }
            bar.hoveredTileID = effective
            updateHover(bar, tileID: effective, now: now)
        }

        updateAutoHide(bar, now: now)
        updateMagnificationTarget(bar, now: now)
        updateStackTarget(bar, now: now)
    }

    /// While the pointer is inside the stack panel padding (not on an item),
    /// keep the previously hovered entry stable.
    private func stackHoverEntry(stack: OpenStackState, layout: DockLayoutResult, at pt: CGPoint) -> Int? {
        guard let sl = layout.stack, sl.panelRect.insetBy(dx: -6, dy: -6).contains(pt) else {
            return nil
        }
        return stack.hoveredEntry
    }

    func updateStackHover(_ bar: DockBar, entry: Int?) {
        guard var stack = bar.stack, !stack.closing else { return }
        if stack.hoveredEntry != entry {
            stack.hoveredEntry = entry
            bar.stack = stack
            wake()
        }
    }

    func updateHover(_ bar: DockBar, tileID: UInt32?, now: Double) {
        if let id = tileID, let tile = tileByID[id], tile.kind.isIconTile {
            let title = tile.displayTitle
            if bar.labelTileID != id || bar.labelText != title {
                bar.labelTileID = id
                bar.labelText = title
                var sz = DockSize(width: 0, height: 0)
                if bar.renderer.cachedLabelSizePt(&sz, forTitle: title) {
                    bar.labelSize = CGSize(width: CGFloat(sz.width), height: CGFloat(sz.height))
                } else {
                    bar.labelSize = .zero
                }
            } else if bar.labelSize.width <= 1 || bar.labelSize.height <= 1 {
                var sz = DockSize(width: 0, height: 0)
                if bar.renderer.cachedLabelSizePt(&sz, forTitle: title) {
                    bar.labelSize = CGSize(width: CGFloat(sz.width), height: CGFloat(sz.height))
                }
            }
            if bar.animations.labelBlend.target != 1 || !bar.animations.labelBlend.active {
                bar.animations.labelBlend.animate(to: 1, now: now, duration: theme.reduceMotion ? 0 : 0.14,
                                                 easing: .easeOutCubic)
            }
        } else {
            if bar.animations.labelBlend.target != 0 || bar.animations.labelBlend.active {
                bar.animations.labelBlend.animate(to: 0, now: now, duration: theme.reduceMotion ? 0 : 0.18,
                                                 easing: .easeOutCubic)
            }
        }
    }

    func updateMagnificationTarget(_ bar: DockBar, now: Double) {
        let engaged = bar.pointerInBar && bar.stack == nil && !bar.isDragging && prefs.magnification
        let want: Double = engaged ? 1 : 0
        let current = bar.animations.magnification
        if abs(current.target - want) < 0.0001 && (current.active || abs(current.value - want) < 0.0001) {
            return
        }
        let duration: Double
        if theme.reduceMotion {
            duration = 0
        } else {
            duration = want > 0.5 ? 0.16 : 0.22
        }
        bar.animations.magnification.animate(to: want, now: now, duration: duration, easing: .easeOutCubic)
        wake()
    }

    func updateStackTarget(_ bar: DockBar, now: Double) {
        let want: Double = (bar.stack != nil && !(bar.stack?.closing ?? true)) ? 1 : 0
        let current = bar.animations.stackReveal
        if abs(current.target - want) < 0.0001 && (current.active || abs(current.value - want) < 0.0001) {
            return
        }
        let duration = theme.reduceMotion ? 0 : (want > 0.5 ? 0.16 : 0.12)
        bar.animations.stackReveal.animate(to: want, now: now, duration: duration,
                                          easing: want > 0.5 ? .easeOutCubic : .easeIn)
        wake()
    }

    // MARK: Auto-hide

    func animatedHideTravel() -> Double {
        let m = DockLayoutEngine.metrics(for: makeInput(for: mainBar ?? bars[0], now: clockNow()))
        let magLift = max(0, Double(m.largeSize - m.tileSize))
        return Double(m.thickness) + Double(m.edgeMargin) + magLift + 8
    }

    func updateAutoHide(_ bar: DockBar, now: Double) {
        let decision = bar.visibility.evaluate()
        let visible = decision.showsDock
        let override = bar.visibility.showOverrideFlags.contains(DockVisibilityPolicy.overridePointerEdge)
        let engaged = bar.pointerInBar || bar.stack != nil || bar.isDragging || bar.menuOpen || override
        let autoHide = prefs.autoHide || decision.hiddenForFullscreen
        let want: Double = (visible && (!autoHide || engaged)) ? 1 : 0

        if want > 0.5 {
            bar.cancelPendingHide()
            animHide(bar, to: 1, now: now)
            return
        }
        // Hide requested.
        if bar.animations.autoHide.target < 0.5 &&
            (bar.animations.autoHide.active || bar.animations.autoHide.value <= 0.001) {
            return
        }
        let immediate = !visible || decision.hiddenForFullscreen
        let delay = immediate ? 0.0 : max(0.0, prefs.autoHideDelay)
        if delay <= 0.001 {
            bar.cancelPendingHide()
            animHide(bar, to: 0, now: now)
            return
        }
        if bar.pendingHide != nil { return }
        let work = DispatchWorkItem { [weak self, weak bar] in
            guard let self = self, let bar = bar else { return }
            bar.pendingHide = nil
            guard self.started, self.bars.contains(where: { $0 === bar }) else { return }
            let now2 = DockFrameClock.now()
            let d = bar.visibility.evaluate()
            let ov = bar.visibility.showOverrideFlags.contains(DockVisibilityPolicy.overridePointerEdge)
            let stillEngaged = bar.pointerInBar || bar.stack != nil || bar.isDragging || bar.menuOpen || ov
            if d.showsDock && stillEngaged { return }
            self.animHide(bar, to: 0, now: now2)
            self.wake()
        }
        bar.pendingHide = work
        DispatchQueue.main.asyncAfter(deadline: .now() + delay, execute: work)
    }

    private func animHide(_ bar: DockBar, to value: Double, now: Double) {
        let current = bar.animations.autoHide
        if abs(current.target - value) < 0.0001 && (current.active || abs(current.value - value) < 0.0001) {
            return
        }
        let travel = animatedHideTravel()
        let modifier = max(0.1, prefs.autoHideTimeModifier)
        let duration: Double
        if theme.reduceMotion {
            duration = 0
        } else if value > 0.5 {
            duration = DockAutoHideTiming.showDuration(travel: travel, modifier: modifier)
        } else {
            duration = DockAutoHideTiming.hideDuration(travel: travel, modifier: modifier)
        }
        bar.animations.autoHide.animate(to: value, now: now, duration: duration, easing: .easeOutCubic)
        wake()
    }

    // MARK: Pointer move / drag

    func pointerMoved(_ bar: DockBar, pt: CGPoint, now: Double) {
        if bar.mouseIsDown, let pressed = bar.pressedTileID, !bar.isDragging {
            let dx = pt.x - bar.pressStart.x
            let dy = pt.y - bar.pressStart.y
            if dx * dx + dy * dy >= 64, let tile = tileByID[pressed], tile.kind.isDraggable {
                beginDrag(bar, tileID: pressed, pt: pt, now: now)
            }
        }
        bar.pointerDirty = true
        wake()
    }

    func beginDrag(_ bar: DockBar, tileID: UInt32, pt: CGPoint, now: Double) {
        bar.isDragging = true
        bar.dragTileID = tileID
        bar.dragPoint = pt
        bar.dropGapIndex = nil
        bar.pressedTileID = nil
        bar.hoveredTileID = nil
        bar.animations.setPressed(tileID: nil, now: now)
        bar.animations.labelBlend.animate(to: 0, now: now, duration: theme.reduceMotion ? 0 : 0.10)
        bar.animations.magnification.animate(to: 0, now: now, duration: theme.reduceMotion ? 0 : 0.12)
        if let stack = bar.stack, !stack.closing {
            closeStack(bar, now: now)
        }
        updateDrag(bar, pt: pt)
    }

    func updateDrag(_ bar: DockBar, pt: CGPoint) {
        guard let dragged = bar.dragTileID, let draggedTile = tileByID[dragged] else { return }
        let W = bar.display.widthPt()
        let H = bar.display.heightPt()
        let vertical = prefs.orientation.isVertical
        // Clamp the ghost inside the display.
        var clamped = pt
        clamped.x = min(max(pt.x, 8), max(8, W - 8))
        clamped.y = min(max(pt.y, 8), max(8, H - 8))
        bar.dragPoint = clamped

        let now = clockNow()
        let previousGap = bar.dropGapIndex
        let axis = Double(vertical ? clamped.y : clamped.x)

        // Probe layout WITH the current gap so the gap position is stable.
        let probe = DockLayoutEngine.layout(makeInput(for: bar, now: now))
        let probeTiles = probe.tiles
        func axisCenter(_ t: TileLayout) -> Double { Double(vertical ? t.center.y : t.center.x) }

        // 1. Still inside the active gap quad?  Keep it.
        if let gap = previousGap, let slot = gapSlotRect(probe, gapIndex: gap) {
            let lo = Double(vertical ? slot.minY : slot.minX)
            let hi = Double(vertical ? slot.maxY : slot.maxX)
            if axis >= lo - 3 && axis <= hi + 3 {
                return
            }
        }

        // 2. Insertion index: before the first remaining tile whose centre is
        //    beyond the pointer, else at the end.
        var insertion = orderedTiles.count
        for t in probeTiles {
            if axis < axisCenter(t) {
                insertion = t.index
                break
            }
        }
        if let current = orderedTiles.firstIndex(where: { $0.id == dragged }) {
            if insertion == current || insertion == current + 1 {
                insertion = -1
            }
        }
        _ = draggedTile
        bar.dropGapIndex = insertion >= 0 ? insertion : nil
        wake()
    }

    /// Screen rect the drop gap occupies in the probe layout (nil when absent).
    private func gapSlotRect(_ layout: DockLayoutResult, gapIndex: Int) -> CGRect? {
        guard let gapSlot = layout.gapSlotIndex else { return nil }
        _ = gapSlot
        // Tiles are laid out in order; the gap sits before the first tile
        // whose full-list index is >= gapIndex (or after the last tile).
        let ordered = layout.tiles.sorted { $0.index < $1.index }
        var prev: TileLayout? = nil
        var next: TileLayout? = nil
        for t in ordered {
            if t.index >= gapIndex {
                next = t
                break
            }
            prev = t
        }
        if prev == nil && next == nil { return nil }
        switch prefs.orientation {
        case .bottom:
            let lo = prev.map { $0.center.x + $0.drawSize * 0.5 } ?? (next!.center.x - next!.drawSize * 0.5 - DockLayoutConstants.tileGap - layout.metrics.tileSize)
            let hi = next.map { $0.center.x - $0.drawSize * 0.5 } ?? (prev!.center.x + prev!.drawSize * 0.5 + DockLayoutConstants.tileGap + layout.metrics.tileSize)
            return CGRect(x: min(lo, hi), y: layout.shelfRect.minY, width: abs(hi - lo), height: layout.shelfRect.height)
        default:
            let lo = prev.map { $0.center.y + $0.drawSize * 0.5 } ?? (next!.center.y - next!.drawSize * 0.5 - DockLayoutConstants.tileGap - layout.metrics.tileSize)
            let hi = next.map { $0.center.y - $0.drawSize * 0.5 } ?? (prev!.center.y + prev!.drawSize * 0.5 + DockLayoutConstants.tileGap + layout.metrics.tileSize)
            return CGRect(x: layout.shelfRect.minX, y: min(lo, hi), width: layout.shelfRect.width, height: abs(hi - lo))
        }
    }

    func cancelDrag(_ bar: DockBar, now: Double) {
        bar.isDragging = false
        bar.dragTileID = nil
        bar.dropGapIndex = nil
        bar.dragPoint = .zero
        refreshPointer(bar, now: now)
    }

    func finishDrag(_ bar: DockBar, pt: CGPoint, now: Double) {
        let dragged = bar.dragTileID
        let gap = bar.dropGapIndex
        bar.isDragging = false
        bar.dragTileID = nil
        bar.dropGapIndex = nil
        bar.dragPoint = .zero
        guard let id = dragged else { wake(); return }

        // Dropping onto the Trash removes the item from the Dock.
        let probe = DockLayoutEngine.layout(makeInput(for: bar, now: now))
        if let trashLayout = probe.tiles.first(where: { $0.id == DockSpecialID.trash }) {
            let half = trashLayout.drawSize * 0.5 + 6
            if abs(pt.x - trashLayout.center.x) <= half && abs(pt.y - trashLayout.center.y) <= half {
                removeTileFromDock(id: id)
                refreshPointer(bar, now: now)
                wake()
                return
            }
        }
        if let gap = gap, let tile = tileByID[id], tile.kind.isDraggable {
            if moveTile(id: id, toBeforeFullIndex: gap) {
                save()
                rebuildTiles()
            }
        }
        refreshPointer(bar, now: now)
        wake()
    }

    /// Reorders a pinned app or an "others" tile.  `gapIndex` is an index in
    /// the full ordered tile list (before which the tile is inserted).
    @discardableResult
    func moveTile(id: UInt32, toBeforeFullIndex gapIndex: Int) -> Bool {
        let prefixIDs = orderedTiles.prefix(min(gapIndex, orderedTiles.count)).map { $0.id }
        if let cur = pinnedApps.firstIndex(where: { $0.id == id }) {
            let pinnedBefore = prefixIDs.filter { pid in pinnedApps.contains(where: { $0.id == pid && $0.id != id }) }
            var target = 0
            if let last = pinnedBefore.last, let idx = pinnedApps.firstIndex(where: { $0.id == last }) {
                target = idx + 1
            }
            let moved = pinnedApps.remove(at: cur)
            if target > pinnedApps.count { target = pinnedApps.count }
            if target == cur { pinnedApps.insert(moved, at: cur); return false }
            pinnedApps.insert(moved, at: target)
            return true
        }
        if let cur = othersPersistent.firstIndex(where: { $0.id == id }) {
            let othersBefore = prefixIDs.filter { oid in othersPersistent.contains(where: { $0.id == oid && $0.id != id }) }
            var target = 0
            if let last = othersBefore.last, let idx = othersPersistent.firstIndex(where: { $0.id == last }) {
                target = idx + 1
            }
            let moved = othersPersistent.remove(at: cur)
            if target > othersPersistent.count { target = othersPersistent.count }
            if target == cur { othersPersistent.insert(moved, at: cur); return false }
            othersPersistent.insert(moved, at: target)
            return true
        }
        return false
    }

    // MARK: Button down / up

    func leftDown(_ bar: DockBar, pt: CGPoint, now: Double, rightClick: Bool, controlDown: Bool) {
        bar.pointerPt = pt
        if bar.menuOpen {
            if let menuRect = bar.activeMenuRect, !menuRect.insetBy(dx: -8, dy: -8).contains(pt) {
                menuService.cancelActiveMenu()
            }
            return
        }
        refreshPointer(bar, now: now)
        guard let layout = bar.lastLayout else { return }

        if rightClick || controlDown {
            if !rightClick {
                // Ctrl+left-click on a tile acts as a secondary click.
            }
            handleContextMenu(bar, at: pt, layout: layout, now: now)
            return
        }

        bar.mouseIsDown = true
        bar.pressStart = pt
        bar.pressStartTime = now

        // 1. Expanded stack captures the click.
        if let stack = bar.stack, !stack.closing {
            let entry = layout.stackEntry(at: pt) ?? stackHoverEntry(stack: stack, layout: layout, at: pt)
            if let entry = entry, layout.stackEntry(at: pt) != nil {
                bar.stackPressedEntry = entry
                updateStackHover(bar, entry: entry)
                return
            }
            if let hit = layout.tileID(at: pt), hit == stack.tileID {
                bar.pressedTileID = hit
                bar.animations.setPressed(tileID: hit, now: now)
                wake()
                return
            }
            // Click anywhere else dismisses the stack.
            bar.stackPressedEntry = nil
            closeStack(bar, now: now)
            wake()
            return
        }

        // 2. Icon tile.
        if let hit = layout.tileID(at: pt), let tile = tileByID[hit], tile.kind.isIconTile {
            bar.pressedTileID = hit
            bar.animations.setPressed(tileID: hit, now: now)
            wake()
            return
        }

        // 3. Shelf / empty area: nothing.
        bar.pressedTileID = nil
    }

    func leftUp(_ bar: DockBar, pt: CGPoint, now: Double) {
        bar.pointerPt = pt
        bar.mouseIsDown = false
        if bar.isDragging {
            finishDrag(bar, pt: pt, now: now)
            return
        }
        if let entry = bar.stackPressedEntry {
            bar.stackPressedEntry = nil
            if let stack = bar.stack, !stack.closing {
                refreshPointer(bar, now: now)
                if let hit = bar.lastLayout?.stackEntry(at: pt), hit == entry,
                   let se = stack.entries.first(where: { $0.index == entry }) {
                    workspace.openPath(se.path, completion: nil)
                    closeStack(bar, now: now)
                }
            }
            wake()
            return
        }
        if let pressed = bar.pressedTileID {
            bar.pressedTileID = nil
            bar.animations.setPressed(tileID: nil, now: now)
            refreshPointer(bar, now: now)
            if let hit = bar.lastLayout?.tileID(at: pt), hit == pressed, let tile = tileByID[pressed] {
                handleTileClick(bar, tile: tile, at: pt, now: now)
            }
            wake()
            return
        }
        bar.animations.setPressed(tileID: nil, now: now)
        refreshPointer(bar, now: now)
        wake()
    }

    // MARK: Tile clicks

    func handleTileClick(_ bar: DockBar, tile: Tile, at pt: CGPoint, now: Double) {
        switch tile.kind {
        case .trash:
            openTrash()
        case .minimizedWindow:
            if let w = minimizedWindowsByTile[tile.id] {
                let _ = workspace.activateWindow(w.wid, title: w.title.isEmpty ? nil : w.title)
            } else if let p = tile.filePath {
                workspace.openPath(p, completion: nil)
            }
        case .folder:
            toggleFolderStack(bar, tile: tile, now: now)
        case .url:
            openTile(tile)
        case .file:
            if tile.isAppLike {
                // Application bundle stored in the others section.
                if tile.isRunning || tile.isFrontmost {
                    clickApplication(bar, tile: tile, now: now)
                } else {
                    openTile(tile)
                }
            } else {
                openTile(tile)
            }
        case .application:
            clickApplication(bar, tile: tile, now: now)
        default:
            break
        }
    }

    func openTile(_ tile: Tile) {
        guard let url = tile.url else { return }
        if url.isFileURL {
            workspace.openPath(url.path, completion: nil)
        } else {
            workspace.openURLString(url.absoluteString, completion: nil)
        }
    }

    func openTrash() {
        let path = DockFileService.trashDirectoryPath()
        workspace.openPath(path, completion: nil)
    }

    func clickApplication(_ bar: DockBar, tile: Tile, now: Double) {
        if let rs = tile.running {
            // Prefer a visible window, then a minimized one, then reopen.
            if let w = rs.windows.first(where: { !$0.minimized }) {
                if workspace.activateWindow(w.wid, title: w.title) { return }
            }
            if let w = rs.windows.first(where: { $0.minimized }) {
                if workspace.activateWindow(w.wid, title: w.title) { return }
            }
            if let app = appInfo(forTile: tile) {
                workspace.reopenApp(app)
            } else if let p = tile.filePath {
                workspace.openPath(p, completion: nil)
            }
            return
        }
        guard let path = tile.filePath else { return }
        if prefs.launchAnim && !prefs.noBouncing && !theme.reduceMotion {
            bar.animations.startBounce(tileID: tile.id, now: now, height: 26)
            wake()
        }
        workspace.launchApplication(atPath: path) { _ in }
    }

    // MARK: Folder stacks

    func toggleFolderStack(_ bar: DockBar, tile: Tile, now: Double) {
        if let stack = bar.stack, stack.tileID == tile.id, !stack.closing {
            closeStack(bar, now: now)
            wake()
            return
        }
        if let stack = bar.stack, !stack.closing {
            closeStack(bar, now: now)
        }
        guard let path = tile.filePath else { return }
        stackRequestSerial &+= 1
        let serial = stackRequestSerial
        let arrangement = Int(tile.stack.arrangement.scannerValue)
        DockStackScanner.scanFolder(atPath: path, arrangement: arrangement, maxItems: 200) { [weak self] entries, hasMore in
            guard let self = self, self.started, self.stackRequestSerial == serial else { return }
            let now2 = DockFrameClock.now()
            guard let liveBar = self.bars.first(where: { $0 === bar }) ?? self.mainBar else { return }
            var swiftEntries: [StackEntry] = []
            swiftEntries.reserveCapacity(entries.count)
            for (idx, e) in entries.enumerated() {
                swiftEntries.append(StackEntry(index: idx, name: e.name, path: e.path,
                                               isDirectory: e.isDirectory, isApplication: e.isApplication))
            }
            if swiftEntries.isEmpty {
                self.workspace.openPath(path, completion: nil)
                return
            }
            let resolved = DockMenuBuilder.resolveStackView(tile.stack, itemCount: swiftEntries.count)
            if resolved == .list {
                let items = DockMenuBuilder.stackListMenu(entries: swiftEntries, hasMore: hasMore)
                let size = self.estimatedMenuSize(items)
                let layout = liveBar.lastLayout ?? DockLayoutEngine.layout(self.makeInput(for: liveBar, now: now2))
                let origin = self.menuOrigin(bar: liveBar, layout: layout, at: liveBar.pointerPt ?? .zero,
                                             tileID: tile.id, menuSize: size)
                self.presentMenu(liveBar, entries: items, at: origin, tileID: tile.id,
                                 stackTileID: tile.id, stackEntries: swiftEntries, stackEntryPath: nil)
                return
            }
            // Re-resolve the tile from the current tile table (stack opts could
            // have changed while scrolled).
            let currentTile = self.tileByID[tile.id] ?? tile
            let view: StackView = (currentTile.stack.displayAs == .folder && resolved == .automatic) ? .fan : resolved
            let stack = OpenStackState(tileID: tile.id, viewAs: view, entries: swiftEntries,
                                       hasMore: hasMore, hoveredEntry: nil, closing: false)
            liveBar.stack = stack
            liveBar.animations.stackReveal.snap(to: 0)
            liveBar.animations.stackReveal.animate(to: 1, now: now2,
                                                   duration: self.theme.reduceMotion ? 0 : 0.16,
                                                   easing: .easeOutCubic)
            liveBar.animations.labelBlend.animate(to: 0, now: now2, duration: self.theme.reduceMotion ? 0 : 0.10)
            liveBar.hoveredTileID = nil
            self.refreshPointer(liveBar, now: now2)
            self.updateAutoHide(liveBar, now: now2)
            self.wake()
        }
    }

    func closeStack(_ bar: DockBar, now: Double) {
        guard var stack = bar.stack, !stack.closing else { return }
        stack.closing = true
        stack.hoveredEntry = nil
        bar.stack = stack
        bar.stackPressedEntry = nil
        bar.animations.stackReveal.animate(to: 0, now: now, duration: theme.reduceMotion ? 0 : 0.12,
                                          easing: .easeIn)
        wake()
    }

    // MARK: Context menus

    func estimatedMenuSize(_ entries: [MenuEntry]) -> CGSize {
        var width: CGFloat = 190
        var rows = 0
        for e in entries {
            rows += 1
            let titleWidth = CGFloat(e.title.count) * 7.2 + (e.isChecked ? 22 : 0) + (e.submenu.isEmpty ? 0 : 18) + 44
            width = max(width, titleWidth)
        }
        width = min(max(width, 170), 420)
        let height = CGFloat(rows) * 24 + 12
        return CGSize(width: width.rounded(.up), height: height.rounded(.up))
    }

    func menuOrigin(bar: DockBar, layout: DockLayoutResult, at pt: CGPoint, tileID: UInt32?,
                    menuSize: CGSize) -> CGPoint {
        let W = bar.display.widthPt()
        let H = bar.display.heightPt()
        let margin: CGFloat = 6
        var x: CGFloat
        var y: CGFloat
        let anchor = tileID.flatMap { id in layout.tiles.first(where: { $0.id == id }) }
        switch prefs.orientation {
        case .bottom:
            if let t = anchor {
                x = t.center.x - menuSize.width / 2
                y = t.center.y - t.drawSize / 2 - menuSize.height - 8
            } else {
                x = pt.x - 12
                y = layout.shelfRect.minY - menuSize.height - 6
            }
        case .left:
            if let t = anchor {
                x = layout.shelfRect.maxX + 8
                y = t.center.y - menuSize.height / 2
            } else {
                x = layout.shelfRect.maxX + 8
                y = pt.y
            }
        default:
            if let t = anchor {
                x = t.center.x - t.drawSize / 2 - 8 - menuSize.width
                y = t.center.y - menuSize.height / 2
            } else {
                x = layout.shelfRect.minX - 8 - menuSize.width
                y = pt.y
            }
        }
        x = min(max(x, margin), max(margin, W - margin - menuSize.width))
        y = min(max(y, margin), max(margin, H - margin - menuSize.height))
        return CGPoint(x: x.rounded(.down), y: y.rounded(.down))
    }

    func handleContextMenu(_ bar: DockBar, at pt: CGPoint, layout: DockLayoutResult, now: Double) {
        var entries: [MenuEntry] = []
        var tileID: UInt32? = nil
        var entryPath: String? = nil

        if let stack = bar.stack, !stack.closing, let entryIdx = layout.stackEntry(at: pt),
           let se = stack.entries.first(where: { $0.index == entryIdx }) {
            tileID = stack.tileID
            entryPath = se.path
            entries = [
                MenuEntry(title: "Open", command: Int(DOCK_CMD_OPEN)),
                .separator,
                MenuEntry(title: "Show in Atlas", command: DockMenuCommands.stackOpenInFileManager),
            ]
        } else if let hit = layout.tileID(at: pt), let tile = tileByID[hit],
                  tile.kind.isIconTile {
            tileID = hit
            let ctx = DockMenuContext(preferences: prefs, trashIsNonEmpty: trashNonEmpty)
            entries = DockMenuBuilder.tileMenu(for: tile, context: ctx)
        } else if bar.treeVisible && !bar.hiddenForFullscreen && layout.shelfOpacity > 0.01 &&
                  layout.shelfRect.contains(pt) {
            let ctx = DockMenuContext(preferences: prefs, trashIsNonEmpty: trashNonEmpty)
            entries = DockMenuBuilder.dockMenu(context: ctx)
        } else {
            return
        }
        guard !entries.isEmpty else { return }
        let size = estimatedMenuSize(entries)
        let origin = menuOrigin(bar: bar, layout: layout, at: pt, tileID: tileID, menuSize: size)
        bar.activeMenuRect = CGRect(origin: origin, size: size)
        presentMenu(bar, entries: entries, at: origin, tileID: tileID, stackTileID: nil,
                    stackEntries: nil, stackEntryPath: entryPath)
    }

    func convertMenu(_ entries: [MenuEntry]) -> [DockMenuEntry] {
        var out: [DockMenuEntry] = []
        for e in entries {
            let item = DockMenuEntry()
            item.title = e.title
            item.command = e.command
            item.isSeparator = e.isSeparator
            item.isChecked = e.isChecked
            item.isEnabled = e.isEnabled
            item.keyEquivalent = e.keyEquivalent
            if !e.submenu.isEmpty {
                item.submenu = convertMenu(e.submenu)
            }
            out.append(item)
        }
        return out
    }

    func presentMenu(_ bar: DockBar, entries: [MenuEntry], at topLeft: CGPoint, tileID: UInt32?,
                     stackTileID: UInt32?, stackEntries: [StackEntry]?, stackEntryPath: String?) {
        let objs = convertMenu(entries)
        /* Pass top-down logical screen points; DockMenuService converts once
         * to AppKit bottom-up coordinates (avoiding double-flip). */
        let point = DockPoint(x: Double(topLeft.x), y: Double(topLeft.y))
        bar.menuOpen = true
        pendingMenuTileID = tileID
        pendingMenuStackTileID = stackTileID
        pendingMenuStackEntries = stackEntries
        pendingStackEntryPath = stackEntryPath
        menuService.popUpEntries(objs, atScreenTopLeft: point) { [weak self] command in
            guard let self = self else { return }
            bar.menuOpen = false
            bar.activeMenuRect = nil
            let tid = self.pendingMenuTileID
            let stid = self.pendingMenuStackTileID
            let sentries = self.pendingMenuStackEntries
            let spath = self.pendingStackEntryPath
            self.pendingMenuTileID = nil
            self.pendingMenuStackTileID = nil
            self.pendingMenuStackEntries = nil
            self.pendingStackEntryPath = nil
            if command >= 0 {
                self.handleMenuCommand(command, tileID: tid, stackTileID: stid,
                                       stackEntries: sentries, stackEntryPath: spath)
            }
            let now = DockFrameClock.now()
            if self.bars.contains(where: { $0 === bar }) {
                self.refreshPointer(bar, now: now)
                self.updateAutoHide(bar, now: now)
            }
            self.wake()
        }
    }

    // MARK: Menu commands

    func handleMenuCommand(_ command: Int, tileID: UInt32?, stackTileID: UInt32?,
                           stackEntries: [StackEntry]?, stackEntryPath: String?) {
        let now = DockFrameClock.now()
        let tile = tileID.flatMap { tileByID[$0] }

        switch command {
        case Int(DOCK_CMD_OPEN):
            if let p = stackEntryPath, !p.isEmpty {
                workspace.openPath(p, completion: nil)
            } else if let t = tile {
                if t.kind == .folder {
                    openTile(t)
                } else if t.kind == .application || (t.kind == .file && t.isAppLike) {
                    if let bar = mainBar { clickApplication(bar, tile: t, now: now) }
                } else {
                    openTile(t)
                }
            }
        case Int(DOCK_CMD_EMPTY_TRASH):
            DockFileService.emptyTrash { [weak self] _ in
                guard let self = self else { return }
                self.refreshTrashState()
                self.rebuildTiles()
                self.wake()
            }
        case Int(DOCK_CMD_KEEP_IN_DOCK):
            if let t = tile { keepInDock(t) }
        case Int(DOCK_CMD_REMOVE_FROM_DOCK):
            if let t = tile { removeTileFromDock(id: t.id) }
        case Int(DOCK_CMD_QUIT):
            if let t = tile, let app = appInfo(forTile: t) {
                workspace.terminateApp(app, force: false)
            }
        case Int(DOCK_CMD_FORCE_QUIT):
            if let t = tile, let app = appInfo(forTile: t) {
                workspace.terminateApp(app, force: true)
            }
        case Int(DOCK_CMD_SHOW_IN_FINDER):
            if let p = tile?.filePath {
                _ = workspace.revealPath(inFileManager: p)
            }
        case Int(DOCK_CMD_HIDE):
            if let t = tile, let app = appInfo(forTile: t) {
                _ = workspace.setHidden(true, forApp: app)
            }
        case Int(DOCK_CMD_OPEN_MINIMIZED):
            if let t = tile, t.kind == .minimizedWindow, let w = minimizedWindowsByTile[t.id] {
                _ = workspace.activateWindow(w.wid, title: w.title.isEmpty ? nil : w.title)
            }
        case Int(DOCK_CMD_SHOW_ALL_WINDOWS):
            if let t = tile, let bar = mainBar { clickApplication(bar, tile: t, now: now) }
        case Int(DOCK_CMD_DOCK_AUTOHIDE):
            prefs.autoHide.toggle()
            save()
            preferencesChanged()
        case Int(DOCK_CMD_DOCK_MAGNIFY):
            prefs.magnification.toggle()
            save()
            preferencesChanged()
        case Int(DOCK_CMD_DOCK_POSITION_LEFT):
            prefs.orientation = .left
            save()
            preferencesChanged()
        case Int(DOCK_CMD_DOCK_POSITION_BOTTOM):
            prefs.orientation = .bottom
            save()
            preferencesChanged()
        case Int(DOCK_CMD_DOCK_POSITION_RIGHT):
            prefs.orientation = .right
            save()
            preferencesChanged()
        case Int(DOCK_CMD_DOCK_SHOW_RECENTS):
            prefs.showRecents.toggle()
            save()
            rebuildTiles()
            preferencesChanged()
        case Int(DOCK_CMD_DOCK_PREFERENCES):
            for p in ["/System/Applications/System Settings.app",
                      "/System/Library/CoreServices/System Settings.app",
                      "/System/Library/CoreServices/Settings.app"] {
                if FileManager.default.fileExists(atPath: p) {
                    workspace.openPath(p, completion: nil)
                    break
                }
            }
        case DockMenuCommands.stackOpenInFileManager:
            if let p = stackEntryPath, !p.isEmpty {
                workspace.openPath((p as NSString).deletingLastPathComponent, completion: nil)
            } else if let t = tile ?? stackTileID.flatMap({ tileByID[$0] }), let p = t.filePath {
                workspace.openPath((p as NSString).deletingLastPathComponent, completion: nil)
            }
        default:
            let base = Int(DOCK_CMD_STACK_ITEM_BASE)
            if command >= base, command < base + 1000 {
                let idx = command - base
                if let entries = stackEntries, idx >= 0, idx < entries.count {
                    workspace.openPath(entries[idx].path, completion: nil)
                }
                return
            }
            // Folder view / display-as / sort commands (3001..3006, 6001..6004,
            // 7001, 7002).  The folder is the right-clicked stack tile, or the
            // tile whose expanded stack is open.
            let folderID = stackTileID ?? tileID
            if let fid = folderID, let idx = othersPersistent.firstIndex(where: { $0.id == fid }),
               DockMenuBuilder.applyFolderCommand(command, to: &othersPersistent[idx].stack) {
                save()
                rebuildTiles()
                if let bar = mainBar, let stack = bar.stack, stack.tileID == fid, !stack.closing {
                    closeStack(bar, now: now)
                }
                wake()
            }
        }
    }

    func preferencesChanged() {
        let now = clockNow()
        for bar in bars {
            refreshPointer(bar, now: now)
            updateAutoHide(bar, now: now)
        }
        wake()
    }

    // MARK: Dock membership

    func keepInDock(_ tile: Tile) {
        guard let path = tile.filePath else { return }
        var used = Set(pinnedApps.map { $0.id })
        used.formUnion(othersPersistent.map { $0.id })
        if tile.kind == .application || (tile.kind == .file && tile.isAppLike) {
            if pinnedApps.contains(where: { $0.filePath == path }) { return }
            var t = tile
            t.id = DockPlistCodec.makeGUID(avoiding: used)
            t.kind = .application
            t.section = .applications
            t.isPersistent = true
            t.isRecentApp = false
            t.running = nil
            t.badge = nil
            t.fileType = DockPlistCodec.fileTypeApp
            pinnedApps.append(t)
        } else {
            if othersPersistent.contains(where: { $0.filePath == path }) { return }
            var t = tile
            t.id = DockPlistCodec.makeGUID(avoiding: used)
            t.section = .others
            t.isPersistent = true
            t.isRecentApp = false
            t.running = nil
            t.badge = nil
            othersPersistent.append(t)
        }
        save()
        rebuildTiles()
        wake()
    }

    func removeTileFromDock(id: UInt32) {
        if let i = pinnedApps.firstIndex(where: { $0.id == id }) {
            pinnedApps.remove(at: i)
            save()
            rebuildTiles()
            wake()
        } else if let i = othersPersistent.firstIndex(where: { $0.id == id }) {
            othersPersistent.remove(at: i)
            save()
            rebuildTiles()
            wake()
        }
    }
}
