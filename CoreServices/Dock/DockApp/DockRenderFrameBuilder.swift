/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockRenderFrameBuilder.swift -- DockLayoutResult (logical points) to
 * DockRenderFrame (display-local backing pixels) conversion and commit.
 *
 * The renderer owns the CALayer tree; this file only describes the frame.
 * All arrays are kept alive on this stack frame while -commitRenderFrame: is
 * running, so the C pointers in DockRenderFrame stay valid for the whole call.
 */

import Foundation
import CoreGraphics

extension DockController {

    /// Largest logical icon size the tile textures are rasterized for.
    var iconMaxPointSize: Double {
        prefs.magnification ? max(prefs.largeSize, prefs.tileSize) : prefs.tileSize
    }

    func commitFrame(_ bar: DockBar, layout: DockLayoutResult, shown: Bool, scale: CGFloat) {
        var frame = DockRenderFrame()
        frame.generation = nextGeneration()

        // ---- Shelf ----
        frame.bar.shelfX = Double(layout.shelfRect.origin.x * scale)
        frame.bar.shelfY = Double(layout.shelfRect.origin.y * scale)
        frame.bar.shelfW = Double(layout.shelfRect.width * scale)
        frame.bar.shelfH = Double(layout.shelfRect.height * scale)
        frame.bar.shelfOpacity = shown ? Double(min(max(layout.shelfOpacity, 0), 1)) : 0
        frame.bar.cornerRadius = Double(layout.shelfCornerRadius * scale)
        frame.bar.orientation = prefs.orientation.rawValue
        frame.bar.visible = shown ? 1 : 0

        var tiles: [DockRenderTile] = []
        var separators: [DockRenderSeparator] = []
        var stackItems: [DockRenderStackItem] = []

        if shown {
            tiles.reserveCapacity(layout.tiles.count)
            for tl in layout.tiles {
                guard let tile = tileByID[tl.id] else { continue }
                var rt = DockRenderTile()
                rt.tileID = tl.id
                rt.kind = tl.kind.rawValue
                var flags: UInt32 = 0
                let hasBadge = !(tile.badge ?? "").isEmpty && tl.badgeOpacity > 0.01
                if hasBadge { flags |= UInt32(DOCK_RENDER_TILE_HAS_BADGE) }
                if bar.isDragging && bar.dragTileID == tl.id {
                    flags |= UInt32(DOCK_RENDER_TILE_DRAGGING)
                }
                if bar.pressedTileID == tl.id && !bar.isDragging {
                    flags |= UInt32(DOCK_RENDER_TILE_PRESSED)
                }
                rt.flags = flags
                rt.centerX = Double(tl.center.x * scale)
                rt.centerY = Double(tl.center.y * scale)
                rt.drawSize = Double(tl.drawSize * scale)
                rt.opacity = Double(min(max(tl.opacity, 0), 1))
                rt.pressScale = Double(tl.pressScale)

                if let r = tl.indicatorRect {
                    rt.indicatorOpacity = Double(tl.indicatorOpacity)
                    rt.indicatorCenterX = Double(r.midX * scale)
                    rt.indicatorCenterY = Double(r.midY * scale)
                    rt.indicatorDiameter = Double(r.width * scale)
                    rt.indicatorActive = tl.indicatorActive ? 1 : 0
                }
                if hasBadge, let c = tl.badgeCenter, let badgeText = tile.badge {
                    rt.badgeOpacity = Double(tl.badgeOpacity)
                    rt.badgeCenterX = Double(c.x * scale)
                    rt.badgeCenterY = Double(c.y * scale)
                    rt.badgeHeight = Double(tl.badgeHeight * scale)
                    setCString(&rt.badgeText, badgeText)
                }
                rt.progress = -1
                if let pr = tl.progressRect, tl.progressOpacity > 0.01 {
                    rt.progress = tl.progress
                    rt.progressOpacity = Double(tl.progressOpacity)
                    rt.progressCenterX = Double(pr.midX * scale)
                    rt.progressCenterY = Double(pr.midY * scale)
                    rt.progressWidth = Double(pr.width * scale)
                    rt.progressHeight = Double(pr.height * scale)
                }

                let spec = tile.iconSpec(family: theme.family, maxPointSize: iconMaxPointSize)
                rt.iconSource = spec.source
                rt.iconFamily = spec.family
                rt.iconFlags = spec.flags
                rt.iconPointSize = spec.pointSize
                setCString(&rt.iconPath, spec.path)
                setCString(&rt.iconHarmonyId, spec.harmonyId)
                setCString(&rt.iconBundleID, spec.bundleID)
                tiles.append(rt)
            }

            for sl in layout.separators {
                var rs = DockRenderSeparator()
                rs.centerX = Double(sl.rect.midX * scale)
                rs.centerY = Double(sl.rect.midY * scale)
                rs.width = Double(sl.rect.width * scale)
                rs.height = Double(sl.rect.height * scale)
                rs.opacity = Double(min(max(sl.opacity, 0), 1))
                rs.orientation = prefs.orientation.rawValue
                separators.append(rs)
            }

            if let stackLayout = layout.stack, let openStack = bar.stack {
                let stackPointSize = Double(DockLayoutConstants.stackItemSize) * 1.25
                for it in stackLayout.items {
                    guard let entry = openStack.entries.first(where: { $0.index == it.entryIndex }) else {
                        continue
                    }
                    var ri = DockRenderStackItem()
                    ri.entryIndex = UInt32(max(0, it.entryIndex))
                    ri.centerX = Double(it.center.x * scale)
                    ri.centerY = Double(it.center.y * scale)
                    ri.drawSize = Double(it.drawSize * scale)
                    ri.opacity = Double(min(max(it.opacity, 0), 1))
                    ri.iconSource = entry.isApplication ? Int32(DOCK_ICON_SOURCE_APPLICATION)
                        : (entry.isDirectory ? Int32(DOCK_ICON_SOURCE_FOLDER) : Int32(DOCK_ICON_SOURCE_FILE))
                    ri.iconFamily = theme.family
                    ri.iconFlags = 0
                    ri.iconPointSize = stackPointSize
                    ri.labelOpacity = 0
                    setCString(&ri.iconPath, entry.path)
                    let hid = entry.isApplication
                        ? HarmonyIconIdentifier.identifier(title: entry.name, bundleIdentifier: nil, path: entry.path)
                        : ""
                    setCString(&ri.iconHarmonyId, hid)
                    setCString(&ri.iconBundleID, "")
                    stackItems.append(ri)
                }
            }
        }

        // ---- Shared hover label ----
        if shown, let lbl = layout.label, lbl.opacity > 0.001 {
            frame.label.visible = 1
            frame.label.centerX = Double(lbl.rect.midX * scale)
            frame.label.centerY = Double(lbl.rect.midY * scale)
            frame.label.width = Double(lbl.rect.width * scale)
            frame.label.height = Double(lbl.rect.height * scale)
            frame.label.opacity = Double(min(max(lbl.opacity, 0), 1))
            setCString(&frame.label.text, lbl.text)
        } else {
            frame.label.visible = 0
        }

        // ---- Expanded stack ----
        if shown, let openStack = bar.stack, let sl = layout.stack, sl.opacity > 0.001 {
            frame.stack.visible = 1
            frame.stack.viewAs = Int32(openStack.viewAs.rawValue)
            frame.stack.panelX = Double(sl.panelRect.origin.x * scale)
            frame.stack.panelY = Double(sl.panelRect.origin.y * scale)
            frame.stack.panelW = Double(sl.panelRect.width * scale)
            frame.stack.panelH = Double(sl.panelRect.height * scale)
            frame.stack.panelOpacity = Double(min(max(sl.opacity, 0), 1))
            frame.stack.cornerRadius = Double(sl.cornerRadius * scale)
            frame.stack.orientation = prefs.orientation.rawValue
            frame.stack.itemCount = UInt32(stackItems.count)
        } else {
            frame.stack.visible = 0
            frame.stack.itemCount = 0
        }

        tiles.withUnsafeBufferPointer { tileBuf in
            separators.withUnsafeBufferPointer { sepBuf in
                stackItems.withUnsafeBufferPointer { itemBuf in
                    frame.tileCount = UInt32(tiles.count)
                    frame.tiles = tileBuf.baseAddress
                    frame.separatorCount = UInt32(separators.count)
                    frame.separators = sepBuf.baseAddress
                    if frame.stack.visible != 0 {
                        frame.stack.items = itemBuf.baseAddress
                    } else {
                        frame.stack.items = nil
                    }
                    bar.renderer.commit(&frame)
                }
            }
        }
    }
}
