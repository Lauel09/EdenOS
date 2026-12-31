/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockLayout.swift -- pure layout math for one Dock bar.
 *
 * Inputs: display size, orientation, preferences, theme metrics, the ordered
 * tile list, the animated magnification / auto-hide factors, pointer, bounce
 * and press state and an optional expanded stack.  Output: final frames in
 * display-local logical points (top-left origin, y down) for the shelf, every
 * tile, running indicators, badges, separators, the shared label and stacks.
 *
 * The solver is axis-generic: bottom, left and right docks run the same
 * flow solver on a primary axis and mirror the cross axis at the end.  All
 * flow math is done in logical (LTR) order and the primary axis is mirrored
 * for right-to-left writing direction, which keeps separators and spacers in
 * their logical positions.  No I/O, no AppKit, no globals: safe to unit test
 * on any platform.
 *
 * Geometry follows the Harmony Dock look:
 *   - icons rest on a baseline inset from the screen-edge side of the shelf,
 *     leaving room for running dots near the inner edge;
 *   - magnification is a raised-cosine bell over a radius around the pointer,
 *     applied to the icon quad only;
 *   - the magnified flow stays anchored under the pointer while the shelf
 *     grows around it;
 *   - auto-hide translates the shelf and contents outward by the distance
 *     needed to clear the screen.
 */

import Foundation
import CoreGraphics

// MARK: - Constants

public enum DockLayoutConstants {
    /// Minimum gap kept between the shelf and the display edges along the bar.
    public static let sideMargin: CGFloat = 12
    /// Gap between two icon tiles.
    public static let tileGap: CGFloat = 10
    /// Gap between a separator tile and its neighbours.
    public static let separatorGap: CGFloat = 6
    /// Hairline thickness of a separator tile.
    public static let separatorThickness: CGFloat = 1.5
    /// Longest side of a separator hairline.
    public static let separatorLength: CGFloat = 28
    /// Shelf padding before the first and after the last item.
    public static let endPad: CGFloat = 16
    /// Menubar clearance for side docks.
    public static let verticalMargin: CGFloat = 8
    /// Never shrink icons below this when a large tile list must fit.
    public static let minimumTileSize: CGFloat = 24
    /// Shelf cross-axis padding around the base icon size (top + bottom).
    public static let shelfCrossPadding: CGFloat = 12
    /// Distance from the screen-edge side of the shelf to the icon baseline.
    public static let defaultBaselineInset: CGFloat = 12
    /// Gap between an icon top and the hover label above it.
    public static let labelGap: CGFloat = 8
    /// Edge strip thickness that reveals an auto-hidden Dock / full-screen Dock.
    public static let revealHotEdge: CGFloat = 4
    /// Hot edge strip thickness while auto-hide is armed.
    public static let autoHideHotEdge: CGFloat = 6
    /// Natural stack item size (logical points).
    public static let stackItemSize: CGFloat = 48
    /// Grid stack cell pitch.
    public static let stackCellPitch: CGFloat = 64
    /// Grid stack panel padding.
    public static let stackPanelPad: CGFloat = 14
    /// Maximum rows visible in a grid stack slice (overflow scrolling is not
    /// implemented; the controller notes the truncated count).
    public static let stackMaxRows: Int = 4
    /// Maximum columns in a grid stack.
    public static let stackMaxColumns: Int = 5
}

// MARK: - Metrics

public struct DockLayoutMetrics: Equatable {
    public var tileSize: CGFloat
    public var largeSize: CGFloat
    public var boost: CGFloat
    public var magRadius: CGFloat
    public var thickness: CGFloat
    public var baselineInset: CGFloat
    public var edgeMargin: CGFloat
    public var outerPad: CGFloat
    public var cornerRadius: CGFloat
    public var tileGap: CGFloat
    public var separatorGap: CGFloat
    public var separatorThickness: CGFloat
    public var endPad: CGFloat
    public var sideMargin: CGFloat

    public var magnificationEnabled: Bool { boost > 0.0001 && magRadius > 0 }
}

// MARK: - Input / output value types

public struct StackLayoutRequest {
    public var tileID: UInt32
    public var viewAs: StackView
    public var entries: [StackEntry]
    public var reveal: CGFloat
    public var hoveredEntry: Int?

    public init(tileID: UInt32, viewAs: StackView, entries: [StackEntry], reveal: CGFloat = 1,
                hoveredEntry: Int? = nil) {
        self.tileID = tileID
        self.viewAs = viewAs
        self.entries = entries
        self.reveal = reveal
        self.hoveredEntry = hoveredEntry
    }
}

public struct DockLayoutInput {
    public var displaySize: CGSize = .zero
    public var orientation: DockOrientation = .bottom
    public var preferences = DockPreferences()
    public var theme = ThemeSnapshot()
    public var rtl: Bool = false
    public var menubarHeight: CGFloat = 30
    public var tiles: [Tile] = []

    /// Animated hover magnification ramp, 0 (rest) ... 1 (fully magnified).
    public var magnificationFactor: CGFloat = 0
    /// Pointer in display-local logical points (top-left origin), when over the bar.
    public var pointer: CGPoint? = nil
    /// True while the pointer is inside the bar's tracking region.
    public var pointerInBar: Bool = false

    /// Animated auto-hide reveal: 1 shown ... 0 fully hidden off-screen.
    public var autoHideReveal: CGFloat = 1
    /// True when the Dock is hidden by the full-screen visibility policy.
    public var hiddenForFullscreen: Bool = false

    /// Press-down spring scale per tile (e.g. 0.94 while held).
    public var pressScales: [UInt32: CGFloat] = [:]
    /// Upward launch-bounce offset per tile, logical points (0 = grounded).
    public var bounceOffsets: [UInt32: CGFloat] = [:]

    /// Hover label text + measured cartouche size (logical points) and blend.
    public var labelText: String? = nil
    public var labelSize: CGSize = .zero
    public var labelOpacity: CGFloat = 1
    /// Tile the label stays attached to while fading out after the pointer left.
    public var labelAnchorTileID: UInt32? = nil

    /// Internal reorder drag state.
    public var isDragging: Bool = false
    public var draggedTileID: UInt32? = nil
    public var draggingPoint: CGPoint? = nil
    /// Logical index in `tiles` (0...tiles.count) before which the gap is shown.
    public var dropGapIndex: Int? = nil

    /// Expanded fan/grid stack (nil when collapsed or when a list uses NSMenu).
    public var stack: StackLayoutRequest? = nil

    public init() {}
}

public struct TileLayout {
    public var id: UInt32
    public var index: Int
    public var kind: TileKind
    /// Current icon centre (magnification, bounce, press anchor and auto-hide applied).
    public var center: CGPoint
    /// Resting centre without magnification (auto-hide applied). Used for
    /// label anchoring, drop-gap resolution and tests.
    public var restCenter: CGPoint
    /// Current icon edge length in points.
    public var drawSize: CGFloat
    /// drawSize / tileSize (>= 1 while magnified).
    public var scale: CGFloat
    /// Extra press scale applied by the renderer on top of drawSize.
    public var pressScale: CGFloat
    public var opacity: CGFloat
    public var isHovered: Bool

    public var indicatorRect: CGRect?
    public var indicatorOpacity: CGFloat
    public var indicatorActive: Bool

    public var badgeCenter: CGPoint?
    public var badgeHeight: CGFloat
    public var badgeOpacity: CGFloat

    public var progressRect: CGRect?
    public var progress: Double
    public var progressOpacity: CGFloat

    public var bounceOffset: CGFloat
}

public struct SeparatorLayout {
    public var index: Int
    public var rect: CGRect
    public var opacity: CGFloat
    /// 0 = vertical hairline (bottom dock), 1 = horizontal hairline (side dock).
    public var isHorizontal: Bool
}

public struct LabelLayout {
    public var text: String
    public var rect: CGRect
    public var opacity: CGFloat
}

public struct StackItemLayout {
    public var entryIndex: Int
    public var center: CGPoint
    public var drawSize: CGFloat
    public var opacity: CGFloat
}

public struct StackLayoutResult {
    public var panelRect: CGRect
    public var cornerRadius: CGFloat
    public var opacity: CGFloat
    public var itemSize: CGFloat
    public var items: [StackItemLayout]
}

public struct DockLayoutResult {
    public var displaySize: CGSize
    public var orientation: DockOrientation
    public var metrics: DockLayoutMetrics

    /// Shelf (pill) quad in display-local points, auto-hide translation applied.
    public var shelfRect: CGRect
    public var shelfCornerRadius: CGFloat
    public var shelfOpacity: CGFloat

    /// Pointer tracking region: shelf + magnification headroom + screen edge.
    public var barRect: CGRect
    /// Screen space to reserve through SLSSetDockRectWithOrientation
    /// (display-local points), `.zero` when nothing should be reserved.
    public var reservedRect: CGRect

    /// Icon tiles only, in logical order (RTL mirroring applied to geometry).
    public var tiles: [TileLayout]
    public var separators: [SeparatorLayout]
    public var label: LabelLayout?
    public var stack: StackLayoutResult?
    public var dragGhost: TileLayout?

    /// Total auto-hide translation that was applied (points along the cross axis).
    public var hideOffset: CGFloat
    public var hoveredIndex: Int?
    public var hoveredID: UInt32?
    /// Index of the gap slot inside the logical flow (for tests / drag insertion).
    public var gapSlotIndex: Int?

    /// True when the pointer point falls inside the pointer tracking region
    /// (or the reveal hot edge when auto-hidden / full-screen hidden).
    public func containsBarPointer(_ point: CGPoint) -> Bool {
        barRect.contains(point)
    }

    /// Hit-tests icon tiles against the current (magnified) quads.
    public func tileID(at point: CGPoint) -> UInt32? {
        var best: TileLayout?
        var bestDistance = CGFloat.greatestFiniteMagnitude
        for t in tiles where t.opacity > 0.05 {
            let half = t.drawSize * 0.5 + 2
            let dx = abs(point.x - t.center.x)
            let dy = abs(point.y - t.center.y)
            if dx <= half && dy <= half {
                let d = dx * dx + dy * dy
                if d < bestDistance {
                    bestDistance = d
                    best = t
                }
            }
        }
        return best?.id
    }

    /// Hit-tests expanded stack items; returns the entry index of the item.
    public func stackEntry(at point: CGPoint) -> Int? {
        guard let stack = stack else { return nil }
        for item in stack.items where item.opacity > 0.05 {
            let half = item.drawSize * 0.5 + 2
            if abs(point.x - item.center.x) <= half && abs(point.y - item.center.y) <= half {
                return item.entryIndex
            }
        }
        return nil
    }

    public func tileLayout(forID id: UInt32) -> TileLayout? {
        tiles.first { $0.id == id }
    }
}

// MARK: - Engine

public enum DockLayoutEngine {

    // MARK: Metrics

    public static func metrics(for input: DockLayoutInput, tileSizeOverride: CGFloat? = nil) -> DockLayoutMetrics {
        let prefs = input.preferences
        let theme = input.theme
        var tileSize = CGFloat(min(max(prefs.tileSize, 16), 128))
        if let override = tileSizeOverride { tileSize = max(DockLayoutConstants.minimumTileSize, override) }
        tileSize = tileSize.rounded(.down)

        let largePref = CGFloat(min(max(prefs.largeSize, Double(tileSize)), 256))
        let largeSize = max(tileSize, largePref)
        let boost: CGFloat
        if prefs.magnification && largeSize > tileSize {
            boost = min((largeSize - tileSize) / tileSize, 1.5)
        } else {
            boost = 0
        }
        // Raised-cosine bell radius: wide enough that 3-4 neighbouring icons
        // rise and fall together like a continuous wave with no dip in gaps.
        let magRadius = boost > 0 ? max(tileSize * 2.8, 128 * (largeSize / 128)) : 0

        let extraCross = CGFloat(max(0, theme.pillExtraCross))
        let thickness = tileSize + DockLayoutConstants.shelfCrossPadding + extraCross
        let baselineInset = min(max(6, CGFloat(theme.baselineInset)),
                                max(6, thickness / 2 - 4))
        let edgeMargin = max(0, CGFloat(theme.edgeMargin))
        let outerPad = max(0, CGFloat(theme.outerPad))
        let cornerRadius = min(max(4, CGFloat(theme.cornerRadius)), thickness / 2)

        return DockLayoutMetrics(tileSize: tileSize, largeSize: largeSize, boost: boost,
                                 magRadius: magRadius, thickness: thickness,
                                 baselineInset: baselineInset, edgeMargin: edgeMargin,
                                 outerPad: outerPad, cornerRadius: cornerRadius,
                                 tileGap: DockLayoutConstants.tileGap,
                                 separatorGap: DockLayoutConstants.separatorGap,
                                 separatorThickness: DockLayoutConstants.separatorThickness,
                                 endPad: DockLayoutConstants.endPad,
                                 sideMargin: DockLayoutConstants.sideMargin)
    }

    // MARK: Flow slot model

    private enum SlotKind: Equatable { case icon, separator, spacer, gap }

    private struct Slot {
        var kind: SlotKind
        var tileIndex: Int
        var restWidth: CGFloat
        var isIcon: Bool { kind == .icon }
        var isSeparator: Bool { kind == .separator }
        var isGap: Bool { kind == .gap }
    }

    private static func buildSlots(tiles: [Tile], tileSize: CGFloat, input: DockLayoutInput) -> [Slot] {
        var slots: [Slot] = []
        let dragging = input.isDragging && input.draggedTileID != nil
        let draggedID = input.draggedTileID
        let gapIndex = input.dropGapIndex
        var gapInserted = false

        for (index, tile) in tiles.enumerated() {
            if dragging, let d = draggedID, tile.id == d { continue }
            if dragging, let g = gapIndex, g == index {
                slots.append(Slot(kind: .gap, tileIndex: index, restWidth: tileSize))
                gapInserted = true
            }
            switch tile.kind {
            case .separator:
                slots.append(Slot(kind: .separator, tileIndex: index, restWidth: 0))
            case .spacer, .flexSpacer, .smallSpacer:
                slots.append(Slot(kind: .spacer, tileIndex: index, restWidth: CGFloat(tile.spacerWidth)))
            default:
                if tile.kind.isIconTile {
                    slots.append(Slot(kind: .icon, tileIndex: index, restWidth: tileSize))
                }
            }
        }
        if dragging, gapIndex != nil, !gapInserted {
            slots.append(Slot(kind: .gap, tileIndex: tiles.count, restWidth: tileSize))
        }
        return slots
    }

    private static func leadingGaps(slots: [Slot], metrics m: DockLayoutMetrics) -> [CGFloat] {
        var gaps = [CGFloat](repeating: 0, count: slots.count)
        for i in slots.indices where i > 0 {
            gaps[i] = (slots[i].isSeparator || slots[i - 1].isSeparator) ? m.separatorGap : m.tileGap
        }
        return gaps
    }

    // MARK: Layout

    public static func layout(_ input: DockLayoutInput) -> DockLayoutResult {
        let display = input.displaySize
        let W = max(display.width, 1)
        let H = max(display.height, 1)
        let orientation = input.orientation
        let vertical = orientation.isVertical
        let axisOrigin: CGFloat = vertical ? max(0, input.menubarHeight) : 0
        let axisSpace: CGFloat = max(1, vertical ? (H - axisOrigin) : W)

        // 1. Metrics, shrinking the tile size only when the list cannot fit.
        var m = metrics(for: input)
        var slots = buildSlots(tiles: input.tiles, tileSize: m.tileSize, input: input)
        var gaps = leadingGaps(slots: slots, metrics: m)
        var restFlowWidth: CGFloat = 0
        for i in slots.indices { restFlowWidth += gaps[i] + slots[i].restWidth }
        let availableAxis = max(1, axisSpace - 2 * m.sideMargin - 2 * m.endPad)
        let iconCount = slots.filter { $0.isIcon }.count
        if restFlowWidth > availableAxis && iconCount > 0 {
            let fixed = restFlowWidth - CGFloat(iconCount) * m.tileSize
            let fitted = ((availableAxis - fixed) / CGFloat(iconCount)).rounded(.down)
            let target = max(DockLayoutConstants.minimumTileSize, fitted)
            if target < m.tileSize {
                m = metrics(for: input, tileSizeOverride: target)
                slots = buildSlots(tiles: input.tiles, tileSize: m.tileSize, input: input)
                gaps = leadingGaps(slots: slots, metrics: m)
                restFlowWidth = 0
                for i in slots.indices { restFlowWidth += gaps[i] + slots[i].restWidth }
            }
        }

        // 2. Rest centres (used for hover selection, magnification and anchoring).
        var restCenters = [CGFloat](repeating: 0, count: slots.count)
        var cursor: CGFloat = 0
        for i in slots.indices {
            restCenters[i] = cursor + gaps[i] + slots[i].restWidth / 2
            cursor += gaps[i] + slots[i].restWidth
        }
        let restShelfLen = min(axisSpace, restFlowWidth + 2 * m.endPad)
        var restShelfStart = (axisSpace - restShelfLen) / 2
        restShelfStart = min(max(restShelfStart, m.sideMargin),
                             max(m.sideMargin, axisSpace - m.sideMargin - restShelfLen))
        let restFlowStart = restShelfStart + m.endPad

        // 3. Hovered tile: nearest icon slot to the pointer along the axis.
        let pointerAxis: CGFloat? = input.pointer.map { vertical ? ($0.y - axisOrigin) : $0.x }
        var hoveredSlot: Int? = nil
        var hoveredTileIndex: Int? = nil
        if input.pointerInBar, !input.isDragging, input.stack == nil, let pa = pointerAxis {
            var best = -1
            var bestDistance = CGFloat.greatestFiniteMagnitude
            let magnet = m.tileSize * 0.5 + m.tileGap
            for i in slots.indices where slots[i].isIcon {
                let d = abs(pa - (restFlowStart + restCenters[i]))
                if d <= magnet && d < bestDistance {
                    bestDistance = d
                    best = i
                }
            }
            if best >= 0 {
                hoveredSlot = best
                hoveredTileIndex = slots[best].tileIndex
            }
        }

        // 4. Magnification scales (raised-cosine bell around the pointer).
        // Driven smoothly by magFactor (even while ramping down on exit) so
        // magnification never drops abruptly in a single frame.
        let magFactor = min(max(input.magnificationFactor, 0), 1)
        var effBoost: CGFloat = 0
        if m.magnificationEnabled, !input.isDragging, magFactor > 0.0001, let _ = pointerAxis {
            effBoost = m.boost * magFactor
        }
        var widths = [CGFloat](repeating: 0, count: slots.count)
        for i in slots.indices {
            if slots[i].isIcon {
                var scale: CGFloat = 1
                if effBoost > 0.0001, let pa = pointerAxis {
                    let d = abs(pa - (restFlowStart + restCenters[i]))
                    if d < m.magRadius {
                        let w = 0.5 * (1 + cos(CGFloat.pi * d / m.magRadius))
                        scale = 1 + effBoost * w
                    }
                }
                widths[i] = m.tileSize * scale
            } else {
                widths[i] = slots[i].restWidth
            }
        }

        // 5. Current flow (magnified widths, gaps unchanged).
        var currentCenters = [CGFloat](repeating: 0, count: slots.count)
        var flowCursor: CGFloat = 0
        for i in slots.indices {
            currentCenters[i] = flowCursor + gaps[i] + widths[i] / 2
            flowCursor += gaps[i] + widths[i]
        }
        let currentFlowWidth = flowCursor
        let currentShelfLen = min(axisSpace, currentFlowWidth + 2 * m.endPad)

        // 6. Shelf start: centred at rest, anchored smoothly under the pointer
        // via a continuous piecewise-linear rest->magnified mapping M(u) across
        // all icons, gaps, separators, and clamped ends (zero jumps anywhere).
        var shelfLen = currentShelfLen
        var shelfStart = (axisSpace - shelfLen) / 2
        shelfStart = min(max(shelfStart, m.sideMargin),
                         max(m.sideMargin, axisSpace - m.sideMargin - shelfLen))
        var flowStart = shelfStart + m.endPad
        if effBoost > 0.0001, let pa = pointerAxis, restFlowWidth > 0.5 {
            let u = pa - restFlowStart
            let mapped: CGFloat
            if u <= 0 {
                mapped = u
            } else if u >= restFlowWidth {
                mapped = currentFlowWidth + (u - restFlowWidth)
            } else {
                var restCur: CGFloat = 0
                var curCur: CGFloat = 0
                var mVal: CGFloat = currentFlowWidth
                for i in slots.indices {
                    let g = gaps[i]
                    if u <= restCur + g {
                        mVal = curCur + (u - restCur)
                        break
                    }
                    restCur += g
                    curCur += g
                    let rw = slots[i].restWidth
                    let cw = widths[i]
                    if u <= restCur + rw {
                        let frac = rw > 0.0001 ? (u - restCur) / rw : 0
                        mVal = curCur + frac * cw
                        break
                    }
                    restCur += rw
                    curCur += cw
                }
                mapped = mVal
            }
            let anchoredFlowStart = pa - mapped
            let minFlowStart = m.sideMargin + m.endPad
            let maxFlowStart = max(minFlowStart, axisSpace - m.sideMargin - shelfLen + m.endPad)
            let clamped = min(max(anchoredFlowStart, minFlowStart), maxFlowStart)
            flowStart = flowStart + magFactor * (clamped - flowStart)
            shelfStart = flowStart - m.endPad
        }
        shelfLen = min(shelfLen, axisSpace)

        // 7. Cross-axis placement (before auto-hide translation).
        let shelfCrossOrigin: CGFloat
        let shelfCrossCenter: CGFloat
        switch orientation {
        case .bottom:
            shelfCrossOrigin = H - m.outerPad - m.thickness
            shelfCrossCenter = shelfCrossOrigin + m.thickness / 2
        case .left:
            shelfCrossOrigin = m.outerPad
            shelfCrossCenter = shelfCrossOrigin + m.thickness / 2
        case .right:
            shelfCrossOrigin = W - m.outerPad - m.thickness
            shelfCrossCenter = shelfCrossOrigin + m.thickness / 2
        }

        // 8. Auto-hide translation: slide shelf + contents off the screen edge.
        let reveal = min(max(input.autoHideReveal, 0), 1)
        let magLift = max(0, m.largeSize - m.tileSize)
        let hideDistance: CGFloat = (m.thickness + m.edgeMargin + magLift + 8) * (1 - reveal)
        let hideTranslation: CGPoint
        switch orientation {
        case .bottom: hideTranslation = CGPoint(x: 0, y: hideDistance)
        case .left: hideTranslation = CGPoint(x: -hideDistance, y: 0)
        case .right: hideTranslation = CGPoint(x: hideDistance, y: 0)
        }

        func mapPoint(axis: CGFloat, cross: CGFloat) -> CGPoint {
            switch orientation {
            case .bottom:
                return CGPoint(x: axis, y: cross)
            case .left, .right:
                return CGPoint(x: cross, y: axisOrigin + axis)
            }
        }

        let rawShelfRect: CGRect
        switch orientation {
        case .bottom:
            rawShelfRect = CGRect(x: shelfStart, y: shelfCrossOrigin, width: shelfLen, height: m.thickness)
        case .left, .right:
            rawShelfRect = CGRect(x: shelfCrossOrigin, y: axisOrigin + shelfStart, width: m.thickness, height: shelfLen)
        }
        let shelfRect = rawShelfRect.offsetBy(dx: hideTranslation.x, dy: hideTranslation.y)

        // 9. Tiles, separators, spacers.
        var tileLayouts: [TileLayout] = []
        var separators: [SeparatorLayout] = []
        var gapSlotIndex: Int? = nil
        var hoveredID: UInt32? = nil
        var hoveredLayoutIndex: Int? = nil

        let shelfScreenEdgeX: CGFloat = (orientation == .left) ? rawShelfRect.minX : rawShelfRect.maxX
        let shelfScreenEdgeY: CGFloat = rawShelfRect.maxY
        let indicatorInset = max(4.5, m.baselineInset * 0.42)

        for i in slots.indices {
            let slot = slots[i]
            let axisCenter = flowStart + currentCenters[i]
            let restAxisCenter = restFlowStart + restCenters[i]

            if slot.isGap {
                gapSlotIndex = i
                continue
            }
            if slot.isSeparator {
                let length = min(DockLayoutConstants.separatorLength, m.thickness * 0.46)
                let thick = m.separatorThickness
                let rect: CGRect
                if vertical {
                    rect = CGRect(x: shelfCrossCenter - length / 2, y: axisOrigin + axisCenter - thick / 2,
                                  width: length, height: thick)
                } else {
                    rect = CGRect(x: axisCenter - thick / 2, y: shelfCrossCenter - length / 2,
                                  width: thick, height: length)
                }
                separators.append(SeparatorLayout(index: slot.tileIndex,
                                                  rect: rect.offsetBy(dx: hideTranslation.x, dy: hideTranslation.y),
                                                  opacity: 1, isHorizontal: vertical))
                continue
            }
            if slot.kind == .spacer { continue }

            let tile = input.tiles[slot.tileIndex]
            let drawSize = widths[i]
            let bounce = max(0, input.bounceOffsets[tile.id] ?? 0)
            let pressScale = min(max(input.pressScales[tile.id] ?? 1, 0.8), 1.1)

            // Icon centre: rest on the baseline on the screen-edge side of
            // the shelf; magnified icons grow toward the display interior.
            let crossCenter: CGFloat
            switch orientation {
            case .bottom:
                crossCenter = shelfScreenEdgeY - m.baselineInset - drawSize / 2
            case .left:
                crossCenter = shelfScreenEdgeX + m.baselineInset + drawSize / 2
            case .right:
                crossCenter = shelfScreenEdgeX - m.baselineInset - drawSize / 2
            }
            var center = mapPoint(axis: axisCenter, cross: crossCenter)
            // Bounce moves the tile toward the screen interior.
            switch orientation {
            case .bottom: center.y -= bounce
            case .left: center.x += bounce
            case .right: center.x -= bounce
            }
            center.x += hideTranslation.x
            center.y += hideTranslation.y

            // Resting centre: rest axis position, base size, no magnification
            // or bounce, with auto-hide translation.
            let restCross: CGFloat
            switch orientation {
            case .bottom:
                restCross = shelfScreenEdgeY - m.baselineInset - m.tileSize / 2
            case .left:
                restCross = shelfScreenEdgeX + m.baselineInset + m.tileSize / 2
            case .right:
                restCross = shelfScreenEdgeX - m.baselineInset - m.tileSize / 2
            }
            var restCenter = mapPoint(axis: restAxisCenter, cross: restCross)
            restCenter.x += hideTranslation.x
            restCenter.y += hideTranslation.y

            // Running indicator dot (DOCKIndicatorLayer), only for apps.
            var indicatorRect: CGRect? = nil
            var indicatorOpacity: CGFloat = 0
            let showIndicator = tile.showsIndicator && input.preferences.showProcessIndicators
            let active = tile.isFrontmost
            if showIndicator {
                let dot = max(3.5, (m.tileSize * 0.09).rounded())
                let d = active ? dot + 0.8 : dot
                let c: CGPoint
                switch orientation {
                case .bottom:
                    c = CGPoint(x: center.x, y: shelfScreenEdgeY - indicatorInset + hideTranslation.y)
                case .left:
                    c = CGPoint(x: shelfScreenEdgeX + indicatorInset + hideTranslation.x, y: center.y)
                case .right:
                    c = CGPoint(x: shelfScreenEdgeX - indicatorInset + hideTranslation.x, y: center.y)
                }
                indicatorRect = CGRect(x: c.x - d / 2, y: c.y - d / 2, width: d, height: d)
                indicatorOpacity = 1
            }

            // Badge centre + height; the renderer derives badge width from its texture.
            var badgeCenter: CGPoint? = nil
            var badgeHeight: CGFloat = 0
            var badgeOpacity: CGFloat = 0
            if let badge = tile.badge, !badge.isEmpty, tile.kind == .application {
                badgeHeight = max(15, (m.tileSize * 0.36).rounded())
                badgeCenter = CGPoint(x: center.x + 0.355 * drawSize, y: center.y - 0.355 * drawSize)
                badgeOpacity = 1
            }

            // Progress bar overlays the lower edge of the icon.
            var progressRect: CGRect? = nil
            var progressValue = -1.0
            var progressOpacity: CGFloat = 0
            if let p = tile.progress, p >= 0 {
                let pw = drawSize * 0.68
                let ph = max(2.5, m.tileSize * 0.06)
                progressRect = CGRect(x: center.x - pw / 2,
                                      y: center.y + drawSize / 2 - ph - 2.5,
                                      width: pw, height: ph)
                progressValue = min(max(p, 0), 1)
                progressOpacity = 1
            }

            let isHovered = (hoveredTileIndex == slot.tileIndex)
            let layout = TileLayout(id: tile.id, index: slot.tileIndex, kind: tile.kind,
                                    center: center, restCenter: restCenter,
                                    drawSize: drawSize, scale: drawSize / m.tileSize,
                                    pressScale: pressScale, opacity: 1, isHovered: isHovered,
                                    indicatorRect: indicatorRect,
                                    indicatorOpacity: indicatorOpacity,
                                    indicatorActive: active,
                                    badgeCenter: badgeCenter, badgeHeight: badgeHeight,
                                    badgeOpacity: badgeOpacity,
                                    progressRect: progressRect, progress: progressValue,
                                    progressOpacity: progressOpacity, bounceOffset: bounce)
            if isHovered {
                hoveredID = tile.id
                hoveredLayoutIndex = tileLayouts.count
            }
            tileLayouts.append(layout)
        }

        // 10. RTL: mirror the primary axis geometry and flip hovered index.
        var result = DockLayoutResult(displaySize: display, orientation: orientation, metrics: m,
                                      shelfRect: shelfRect, shelfCornerRadius: m.cornerRadius,
                                      shelfOpacity: 1,
                                      barRect: .zero, reservedRect: .zero,
                                      tiles: tileLayouts, separators: separators,
                                      label: nil, stack: nil, dragGhost: nil,
                                      hideOffset: hideDistance,
                                      hoveredIndex: hoveredTileIndex, hoveredID: hoveredID,
                                      gapSlotIndex: gapSlotIndex)
        if input.rtl {
            let axisMin = axisOrigin
            let axisMax = axisOrigin + axisSpace
            func mirrorAxis(_ value: CGFloat) -> CGFloat { axisMin + axisMax - value }
            result.shelfRect.origin.x = mirrorAxis(result.shelfRect.maxX)
            if vertical {
                for i in result.tiles.indices {
                    result.tiles[i].center.y = mirrorAxis(result.tiles[i].center.y)
                    result.tiles[i].restCenter.y = mirrorAxis(result.tiles[i].restCenter.y)
                    if var r = result.tiles[i].indicatorRect {
                        r.origin.y = mirrorAxis(r.maxY)
                        result.tiles[i].indicatorRect = r
                    }
                    if var r = result.tiles[i].progressRect {
                        r.origin.y = mirrorAxis(r.maxY)
                        result.tiles[i].progressRect = r
                    }
                    if let c = result.tiles[i].badgeCenter {
                        result.tiles[i].badgeCenter = CGPoint(x: c.x, y: mirrorAxis(c.y))
                    }
                }
                for i in result.separators.indices {
                    let r = result.separators[i].rect
                    result.separators[i].rect.origin.y = mirrorAxis(r.maxY)
                }
            } else {
                for i in result.tiles.indices {
                    result.tiles[i].center.x = mirrorAxis(result.tiles[i].center.x)
                    result.tiles[i].restCenter.x = mirrorAxis(result.tiles[i].restCenter.x)
                    if var r = result.tiles[i].indicatorRect {
                        r.origin.x = mirrorAxis(r.maxX)
                        result.tiles[i].indicatorRect = r
                    }
                    if var r = result.tiles[i].progressRect {
                        r.origin.x = mirrorAxis(r.maxX)
                        result.tiles[i].progressRect = r
                    }
                    if let c = result.tiles[i].badgeCenter {
                        result.tiles[i].badgeCenter = CGPoint(x: mirrorAxis(c.x), y: c.y)
                    }
                }
                for i in result.separators.indices {
                    let r = result.separators[i].rect
                    result.separators[i].rect.origin.x = mirrorAxis(r.maxX)
                }
            }
            if hoveredSlot != nil, let oldIdx = hoveredLayoutIndex {
                // With a reversed flow, tile at flow slot k sits at layout index (count-1-k).
                let mirrored = result.tiles.count - 1 - oldIdx
                if mirrored >= 0 && mirrored < result.tiles.count {
                    result.hoveredIndex = result.tiles[mirrored].index
                    result.hoveredID = result.tiles[mirrored].id
                    hoveredLayoutIndex = mirrored
                }
            }
        }

        // 11. Pointer tracking region (barRect) and reserved space.
        let barRect: CGRect
        let autoHideArmed = input.preferences.autoHide && !input.hiddenForFullscreen
        let hiddenStrip = autoHideArmed && reveal < 0.5
        if input.hiddenForFullscreen || hiddenStrip {
            let edge = input.hiddenForFullscreen ? DockLayoutConstants.revealHotEdge
                                                 : DockLayoutConstants.autoHideHotEdge + m.edgeMargin * 0.5
            let span = max(result.shelfRect.width, result.shelfRect.height) + 24
            switch orientation {
            case .bottom:
                let cx = rawShelfRect.midX
                let sx = max(0, cx - span / 2)
                barRect = CGRect(x: sx, y: H - edge, width: min(W - sx, span), height: edge)
            case .left:
                let cy = axisOrigin + rawShelfRect.midY
                let sy = max(axisOrigin, cy - span / 2)
                barRect = CGRect(x: 0, y: sy, width: edge, height: min(H - sy, span))
            case .right:
                let cy = axisOrigin + rawShelfRect.midY
                let sy = max(axisOrigin, cy - span / 2)
                barRect = CGRect(x: W - edge, y: sy, width: edge, height: min(H - sy, span))
            }
        } else {
            let headroom = magLift * magFactor + 6
            switch orientation {
            case .bottom:
                let top = max(0, result.shelfRect.minY - headroom)
                barRect = CGRect(x: 0, y: top, width: W, height: H - top)
            case .left:
                let right = min(W, result.shelfRect.maxX + headroom)
                barRect = CGRect(x: 0, y: 0, width: right, height: H)
            case .right:
                let left = max(0, result.shelfRect.minX - headroom)
                barRect = CGRect(x: left, y: 0, width: W - left, height: H)
            }
        }
        result.barRect = barRect

        var reserved = CGRect.zero
        let effectivelyHidden = input.hiddenForFullscreen || (input.preferences.autoHide && reveal < 0.5)
        if !effectivelyHidden && result.shelfRect.width > 0 && result.shelfRect.height > 0 {
            switch orientation {
            case .bottom:
                let top = max(0, min(H, result.shelfRect.minY))
                reserved = CGRect(x: result.shelfRect.minX, y: top, width: result.shelfRect.width, height: H - top)
            case .left:
                let right = max(0, min(W, result.shelfRect.maxX))
                reserved = CGRect(x: 0, y: result.shelfRect.minY, width: right, height: result.shelfRect.height)
            case .right:
                let left = max(0, min(W, result.shelfRect.minX))
                reserved = CGRect(x: left, y: result.shelfRect.minY, width: W - left, height: result.shelfRect.height)
            }
        }
        result.reservedRect = reserved

        // 12. Shared hover label (one cartouche per bar).  While fading out
        // after the pointer left, the label stays anchored to the tile it
        // last belonged to (labelAnchorTileID) instead of disappearing.
        var labelTileIndex: Int? = hoveredLayoutIndex
        if labelTileIndex == nil, let anchorID = input.labelAnchorTileID {
            labelTileIndex = result.tiles.firstIndex(where: { $0.id == anchorID })
        }
        if let text = input.labelText, !text.isEmpty, input.labelSize.width > 0,
           let hov = labelTileIndex {
            let hCenter = result.tiles[hov].center
            let anchorSize = result.tiles[hov].drawSize
            let lw = input.labelSize.width
            let lh = input.labelSize.height
            var origin = CGPoint.zero
            switch orientation {
            case .bottom:
                origin.x = hCenter.x - lw / 2
                origin.x = min(max(origin.x, 4), max(4, W - 4 - lw))
                origin.y = hCenter.y - anchorSize / 2 - DockLayoutConstants.labelGap - lh
                if origin.y < 2 { origin.y = 2 }
                if origin.y + lh > H - 2 { origin.y = H - 2 - lh }
            case .left:
                origin.x = result.shelfRect.maxX + DockLayoutConstants.labelGap
                origin.x = min(origin.x, max(4, W - 4 - lw))
                origin.y = hCenter.y - lh / 2
                origin.y = min(max(origin.y, axisOrigin + 2), max(axisOrigin + 2, H - 2 - lh))
            case .right:
                origin.x = result.shelfRect.minX - DockLayoutConstants.labelGap - lw
                origin.x = max(4, origin.x)
                origin.y = hCenter.y - lh / 2
                origin.y = min(max(origin.y, axisOrigin + 2), max(axisOrigin + 2, H - 2 - lh))
            }
            result.label = LabelLayout(text: text, rect: CGRect(x: origin.x, y: origin.y, width: lw, height: lh),
                                       opacity: min(max(input.labelOpacity, 0), 1))
        }

        // 13. Internal drag ghost (the dragged tile floats with the pointer).
        if input.isDragging, let draggableID = input.draggedTileID,
           let point = input.draggingPoint,
           let originalIndex = input.tiles.firstIndex(where: { $0.id == draggableID }) {
            let gs = m.tileSize * 1.06
            result.dragGhost = TileLayout(id: draggableID, index: originalIndex,
                                          kind: input.tiles[originalIndex].kind,
                                          center: point, restCenter: point, drawSize: gs,
                                          scale: 1.06, pressScale: 1, opacity: 0.92,
                                          isHovered: false, indicatorRect: nil,
                                          indicatorOpacity: 0, indicatorActive: false,
                                          badgeCenter: nil, badgeHeight: 0, badgeOpacity: 0,
                                          progressRect: nil, progress: -1, progressOpacity: 0,
                                          bounceOffset: 0)
        }

        // 14. Expanded fan / grid stack.
        if let request = input.stack, !input.isDragging,
           let anchor = result.tiles.first(where: { $0.id == request.tileID })?.restCenter {
            result.stack = layoutStack(request: request, anchor: anchor, shelfRect: result.shelfRect,
                                       display: display, orientation: orientation, menuBar: axisOrigin,
                                       metrics: m, theme: input.theme)
        }

        return result
    }

    // MARK: Stack layout

    private static func layoutStack(request: StackLayoutRequest, anchor: CGPoint, shelfRect: CGRect,
                                    display: CGSize, orientation: DockOrientation, menuBar: CGFloat,
                                    metrics m: DockLayoutMetrics, theme: ThemeSnapshot) -> StackLayoutResult {
        let W = display.width
        let H = display.height
        let reveal = min(max(request.reveal, 0), 1)
        let entries = request.entries
        let n = entries.count
        let itemSize = DockLayoutConstants.stackItemSize
        let pitch = DockLayoutConstants.stackCellPitch
        let pad = DockLayoutConstants.stackPanelPad
        let panelRadius = min(max(CGFloat(theme.stackCornerRadius), 6), 24)
        let topLimit = menuBar + 4
        let edge: CGFloat = 8

        guard n > 0 else {
            return StackLayoutResult(panelRect: .zero, cornerRadius: panelRadius, opacity: reveal,
                                     itemSize: itemSize, items: [])
        }

        var items: [StackItemLayout] = []
        var panel: CGRect

        if request.viewAs == .fan {
            let spanDeg: CGFloat = min(118, 26 + CGFloat(n) * 12)
            let half = spanDeg * 0.5 * CGFloat.pi / 180
            let radius: CGFloat
            switch orientation {
            case .bottom:
                radius = min(max(m.largeSize * 1.25, 150), max(160, W * 0.36))
            case .left, .right:
                radius = min(max(m.largeSize * 1.25, 150), max(160, H * 0.32))
            }
            let pivot: CGPoint
            switch orientation {
            case .bottom:
                pivot = CGPoint(x: anchor.x, y: shelfRect.minY - 6)
            case .left:
                pivot = CGPoint(x: shelfRect.maxX + 6, y: anchor.y)
            case .right:
                pivot = CGPoint(x: shelfRect.minX - 6, y: anchor.y)
            }
            let baseAngle: CGFloat
            switch orientation {
            case .bottom: baseAngle = CGFloat.pi / 2      // straight up
            case .left: baseAngle = 0                     // toward +x
            case .right: baseAngle = CGFloat.pi           // toward -x
            }
            for (i, entry) in entries.enumerated() {
                let t: CGFloat = n > 1 ? CGFloat(i) / CGFloat(n - 1) : 0.5
                let angle = baseAngle + (t - 0.5) * 2 * half
                var p = CGPoint(x: pivot.x + radius * cos(angle), y: pivot.y + radius * sin(angle) * (orientation == .bottom ? -1 : 1))
                p.x = min(max(p.x, itemSize * 0.5 + edge), max(itemSize * 0.5 + edge, W - itemSize * 0.5 - edge))
                p.y = min(max(p.y, topLimit + itemSize * 0.5), max(topLimit + itemSize * 0.5, H - itemSize * 0.5 - edge))
                let hovered = request.hoveredEntry == entry.index
                let size = hovered ? itemSize * 1.1 : itemSize
                items.append(StackItemLayout(entryIndex: entry.index, center: p, drawSize: size, opacity: reveal))
            }
            // Panel is the padded bounding box of all item quads.
            var bx0 = CGFloat.greatestFiniteMagnitude, by0 = CGFloat.greatestFiniteMagnitude
            var bx1 = -CGFloat.greatestFiniteMagnitude, by1 = -CGFloat.greatestFiniteMagnitude
            for it in items {
                let half = it.drawSize * 0.5 + 12
                bx0 = min(bx0, it.center.x - half)
                by0 = min(by0, it.center.y - half)
                bx1 = max(bx1, it.center.x + half)
                by1 = max(by1, it.center.y + half)
            }
            panel = CGRect(x: bx0, y: by0, width: max(0, bx1 - bx0), height: max(0, by1 - by0))
            panel.origin.x = max(edge, min(panel.origin.x, max(edge, W - edge - panel.width)))
            panel.origin.y = max(topLimit, min(panel.origin.y, max(topLimit, H - edge - panel.height)))
        } else {
            // Grid: row-major, up to stackMaxColumns columns and stackMaxRows rows.
            let cols: Int
            let maxRows: Int
            if orientation == .bottom {
                let fitCols = Int(((W - 2 * edge - 2 * pad) / pitch).rounded(.down))
                cols = max(1, min(min(n, DockLayoutConstants.stackMaxColumns), max(1, fitCols)))
                maxRows = DockLayoutConstants.stackMaxRows
            } else {
                cols = max(1, min(n, 4))
                let fitRows = Int(((H - topLimit - 2 * edge - 2 * pad) / pitch).rounded(.down))
                maxRows = max(1, min(DockLayoutConstants.stackMaxRows, fitRows))
            }
            let capacity = cols * maxRows
            let visible = min(n, capacity)
            let rows = Int(ceil(Double(visible) / Double(cols)))
            let panelW = CGFloat(cols) * pitch + 2 * pad
            let panelH = CGFloat(rows) * pitch + 2 * pad
            var px: CGFloat
            var py: CGFloat
            switch orientation {
            case .bottom:
                px = anchor.x - panelW / 2
                px = max(edge, min(px, max(edge, W - edge - panelW)))
                py = shelfRect.minY - 10 - panelH
                if py < topLimit { py = topLimit }
            case .left:
                px = shelfRect.maxX + 10
                px = min(px, max(edge, W - edge - panelW))
                py = anchor.y - panelH / 2
                py = max(topLimit, min(py, max(topLimit, H - edge - panelH)))
            case .right:
                px = shelfRect.minX - 10 - panelW
                px = max(edge, px)
                py = anchor.y - panelH / 2
                py = max(topLimit, min(py, max(topLimit, H - edge - panelH)))
            }
            panel = CGRect(x: px, y: py, width: panelW, height: panelH)
            for i in 0..<visible {
                let entry = entries[i]
                let col = i % cols
                let row = i / cols
                let cx = panel.minX + pad + CGFloat(col) * pitch + pitch / 2
                let cy = panel.minY + pad + CGFloat(row) * pitch + pitch / 2
                let hovered = request.hoveredEntry == entry.index
                let size = hovered ? itemSize * 1.1 : itemSize
                items.append(StackItemLayout(entryIndex: entry.index, center: CGPoint(x: cx, y: cy),
                                             drawSize: size, opacity: reveal))
            }
        }

        return StackLayoutResult(panelRect: panel, cornerRadius: panelRadius, opacity: reveal,
                                 itemSize: itemSize, items: items)
    }
}
