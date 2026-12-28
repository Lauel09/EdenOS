// SPDX-License-Identifier: MPL-2.0
// DisplayListRenderer.swift — Renders SwiftUICore DisplayList primitives via
// Onyx2D (CGContext), CoreText, and CoreUI/Phosphor MIT symbols at 2x Retina.

import Foundation
import CoreGraphics
import CoreText
import AppKit
import SwiftUICore
import EdenOpenSwiftUISPI

public final class DisplayListRenderer {
    public init() {}

    private static func makePath(kind: ClipShapeKind, in rect: CGRect) -> CGPath? {
        guard rect.origin.x.isFinite, rect.origin.y.isFinite,
              rect.size.width.isFinite, rect.size.height.isFinite,
              rect.size.width > 0.25, rect.size.height > 0.25 else {
            return nil
        }
        switch kind {
        case .rectangle:
            return CGPath(rect: rect, transform: nil)
        case .roundedRectangle(let radius):
            let maxR = min(rect.width, rect.height) * 0.49
            let r = min(max(0, radius), maxR)
            if r < 0.5 {
                return CGPath(rect: rect, transform: nil)
            }
            return CGPath(roundedRect: rect, cornerWidth: r, cornerHeight: r, transform: nil)
        case .circle:
            let side = min(rect.width, rect.height)
            let ellipseRect = CGRect(
                x: rect.midX - side * 0.5,
                y: rect.midY - side * 0.5,
                width: side,
                height: side
            )
            return CGPath(ellipseIn: ellipseRect, transform: nil)
        case .capsule:
            let r = min(rect.width, rect.height) * 0.49
            if r < 0.5 {
                return CGPath(rect: rect, transform: nil)
            }
            return CGPath(roundedRect: rect, cornerWidth: r, cornerHeight: r, transform: nil)
        @unknown default:
            return CGPath(rect: rect, transform: nil)
        }
    }

    private static func cgColor(_ c: ResolvedRGBA) -> CGColor {
        CGColor(red: c.red, green: c.green, blue: c.blue, alpha: c.alpha)
    }

    public func render(_ displayList: DisplayList, into ctx: CGContext, pressedIdentifier: String?, displayScale: CGFloat = 2.0) {
        let scale = max(1.0, displayScale.isFinite ? displayScale : 2.0)
        ctx.saveGState()
        ctx.setShouldAntialias(true)
        ctx.setAllowsAntialiasing(true)
        ctx.setShouldSmoothFonts(true)
        ctx.setAllowsFontSmoothing(true)

        for item in displayList.items {
            let rect = item.frame
            switch item.primitive {
            case .colorFill(let rgba):
                guard rect.width > 0, rect.height > 0 else { continue }
                ctx.setFillColor(Self.cgColor(rgba))
                ctx.fill(rect)

            case .shape(let kind, let fill, let stroke, let lineWidth):
                if let fill, let path = Self.makePath(kind: kind, in: rect) {
                    ctx.saveGState()
                    ctx.addPath(path)
                    ctx.setFillColor(Self.cgColor(fill))
                    eden_cg_fill_path(ctx)
                    ctx.restoreGState()
                }
                if let stroke, lineWidth > 0 {
                    let inset = lineWidth * 0.5
                    if let strokePath = Self.makePath(kind: kind, in: rect.insetBy(dx: inset, dy: inset)) {
                        ctx.saveGState()
                        ctx.addPath(strokePath)
                        ctx.setStrokeColor(Self.cgColor(stroke))
                        ctx.setLineWidth(lineWidth)
                        ctx.strokePath()
                        ctx.restoreGState()
                    }
                }

            case .material(let mat, let cornerRadius, let colorScheme, let blurEnabled):
                let isDark = (colorScheme == .dark)
                let fillRGBA: ResolvedRGBA
                let borderRGBA: ResolvedRGBA
                switch mat.kind {
                case .ultraThin, .thin:
                    fillRGBA = isDark
                        ? ResolvedRGBA(red: 0.110, green: 0.133, blue: 0.125, alpha: blurEnabled ? 0.74 : 0.98)
                        : ResolvedRGBA(red: 0.992, green: 0.988, blue: 0.978, alpha: blurEnabled ? 0.76 : 0.98)
                    borderRGBA = isDark
                        ? ResolvedRGBA(red: 0.215, green: 0.262, blue: 0.246, alpha: 0.96)
                        : ResolvedRGBA(red: 0.855, green: 0.843, blue: 0.808, alpha: 0.96)
                case .regular, .bar:
                    fillRGBA = isDark
                        ? ResolvedRGBA(red: 0.125, green: 0.149, blue: 0.141, alpha: blurEnabled ? 0.78 : 0.99)
                        : ResolvedRGBA(red: 0.996, green: 0.994, blue: 0.988, alpha: blurEnabled ? 0.82 : 0.99)
                    borderRGBA = isDark
                        ? ResolvedRGBA(red: 0.235, green: 0.285, blue: 0.268, alpha: 1.0)
                        : ResolvedRGBA(red: 0.835, green: 0.824, blue: 0.788, alpha: 1.0)
                case .thick, .ultraThick:
                    fillRGBA = isDark
                        ? ResolvedRGBA(red: 0.102, green: 0.122, blue: 0.114, alpha: 1.0)
                        : ResolvedRGBA(red: 1.000, green: 0.998, blue: 0.994, alpha: 1.0)
                    borderRGBA = isDark
                        ? ResolvedRGBA(red: 0.245, green: 0.295, blue: 0.278, alpha: 1.0)
                        : ResolvedRGBA(red: 0.820, green: 0.808, blue: 0.773, alpha: 1.0)
                @unknown default:
                    fillRGBA = isDark
                        ? ResolvedRGBA(red: 0.125, green: 0.149, blue: 0.141, alpha: 0.99)
                        : ResolvedRGBA(red: 0.996, green: 0.994, blue: 0.988, alpha: 0.99)
                    borderRGBA = isDark
                        ? ResolvedRGBA(red: 0.235, green: 0.285, blue: 0.268, alpha: 1.0)
                        : ResolvedRGBA(red: 0.835, green: 0.824, blue: 0.788, alpha: 1.0)
                }

                let kind: ClipShapeKind = cornerRadius > 0 ? .roundedRectangle(cornerRadius: cornerRadius) : .rectangle
                if let fillPath = Self.makePath(kind: kind, in: rect) {
                    ctx.saveGState()
                    ctx.addPath(fillPath)
                    ctx.setFillColor(Self.cgColor(fillRGBA))
                    eden_cg_fill_path(ctx)
                    if let strokePath = Self.makePath(kind: kind, in: rect.insetBy(dx: 0.5, dy: 0.5)) {
                        ctx.addPath(strokePath)
                        ctx.setStrokeColor(Self.cgColor(borderRGBA))
                        ctx.setLineWidth(1.0)
                        ctx.strokePath()
                    }
                    ctx.restoreGState()
                }

            case .divider(let rgba):
                guard rect.width > 0 else { continue }
                ctx.setFillColor(Self.cgColor(rgba))
                ctx.fill(CGRect(x: rect.minX, y: floor(rect.minY) + 0.5, width: rect.width, height: 1.0))

            case .buttonChrome(let style, let colorScheme, let accent, let fill, let border, _):
                let isDark = (colorScheme == .dark)
                let radius: CGFloat = 8.0
                guard let path = Self.makePath(kind: .roundedRectangle(cornerRadius: radius), in: rect) else { continue }
                ctx.saveGState()
                if style == .borderedProminent || style == .automatic {
                    // Use WCAG-AA (>=4.7:1) deep Harmony Emerald in Dark mode so white button labels stay crisp
                    let prominentFill = isDark
                        ? ResolvedRGBA(red: 0.114, green: 0.514, blue: 0.400, alpha: 1.0)
                        : accent
                    ctx.addPath(path)
                    ctx.setFillColor(Self.cgColor(prominentFill))
                    eden_cg_fill_path(ctx)
                    let highlightColor = isDark
                        ? ResolvedRGBA(red: 0.30, green: 0.78, blue: 0.64, alpha: 0.38)
                        : ResolvedRGBA(red: 1, green: 1, blue: 1, alpha: 0.22)
                    if let strokePath = Self.makePath(kind: .roundedRectangle(cornerRadius: radius), in: rect.insetBy(dx: 0.5, dy: 0.5)) {
                        ctx.addPath(strokePath)
                        ctx.setStrokeColor(Self.cgColor(highlightColor))
                        ctx.setLineWidth(1.0)
                        ctx.strokePath()
                    }
                } else {
                    ctx.addPath(path)
                    ctx.setFillColor(Self.cgColor(fill))
                    eden_cg_fill_path(ctx)
                    if let strokePath = Self.makePath(kind: .roundedRectangle(cornerRadius: radius), in: rect.insetBy(dx: 0.5, dy: 0.5)) {
                        ctx.addPath(strokePath)
                        ctx.setStrokeColor(Self.cgColor(border))
                        ctx.setLineWidth(1.0)
                        ctx.strokePath()
                    }
                }
                ctx.restoreGState()

            case .text(let string, let font, let color, let alignment, let lineLimit, let truncationMode):
                drawText(
                    string,
                    font: font,
                    color: color,
                    alignment: alignment,
                    lineLimit: lineLimit,
                    truncationMode: truncationMode,
                    in: rect,
                    ctx: ctx,
                    displayScale: scale
                )

            case .textInput:
                break

            case .symbolImage(let name, let pointSize, let color):
                drawSymbol(name: name, pointSize: pointSize, color: color, in: rect, ctx: ctx)

            case .nsImage(let object):
                guard let image = object as? NSImage, rect.width > 0.5, rect.height > 0.5 else { continue }
                let imageSize = image.size
                guard imageSize.width > 0.5, imageSize.height > 0.5 else { continue }
                let scale = min(rect.width / imageSize.width, rect.height / imageSize.height)
                let drawWidth = imageSize.width * scale
                let drawHeight = imageSize.height * scale
                let target = CGRect(
                    x: rect.midX - drawWidth * 0.5,
                    y: rect.midY - drawHeight * 0.5,
                    width: drawWidth,
                    height: drawHeight
                )
                ctx.saveGState()
                ctx.translateBy(x: 0, y: target.minY + target.maxY)
                ctx.scaleBy(x: 1.0, y: -1.0)
                image.draw(in: target, from: .zero, operation: .sourceOver, fraction: 1.0)
                ctx.restoreGState()

            case .pushClip(let kind, let clipRect):
                ctx.saveGState()
                if let path = Self.makePath(kind: kind, in: clipRect) {
                    ctx.addPath(path)
                    eden_cg_clip(ctx)
                }

            case .popClip:
                ctx.restoreGState()

            case .pushShadow(let color, let radius, let offset):
                ctx.saveGState()
                ctx.setShadow(offset: offset, blur: radius, color: Self.cgColor(color))

            case .popShadow:
                ctx.restoreGState()

            case .pushOpacity(let alpha):
                ctx.saveGState()
                ctx.setAlpha(alpha)

            case .popOpacity:
                ctx.restoreGState()

            @unknown default:
                break
            }
        }
        ctx.restoreGState()
        _ = pressedIdentifier
    }

    private func drawText(
        _ string: String,
        font: Font,
        color: ResolvedRGBA,
        alignment: TextAlignment,
        lineLimit: Int?,
        truncationMode: Text.TruncationMode,
        in rect: CGRect,
        ctx: CGContext,
        displayScale: CGFloat
    ) {
        guard !string.isEmpty else { return }
        let layout = TextLineBreaker.layout(
            string,
            font: font,
            maxWidth: rect.width.isFinite && rect.width > 0 ? rect.width : nil,
            lineLimit: lineLimit,
            truncationMode: truncationMode
        )
        guard !layout.lines.isEmpty else { return }
        let nsFont = HarmonyBridge.nsFont(for: font)
        let metricRun = HarmonyBridge.shapeText("Ag", nsFont: nsFont, pointSize: font.size)
        let blockHeight = CGFloat(layout.lines.count) * layout.lineHeight
        let blockTop = rect.minY + max(0, (rect.height - blockHeight) * 0.5)
        for (index, line) in layout.lines.enumerated() {
            guard !line.isEmpty else { continue }
            let run = HarmonyBridge.shapeText(line, nsFont: nsFont, pointSize: font.size)
            guard let cgFontPtr = run.cgFontPtr, !run.glyphs.isEmpty else { continue }
            let lineOriginY = blockTop + CGFloat(index) * layout.lineHeight

            let drawX: CGFloat
            switch alignment {
            case .leading:
                drawX = rect.minX
            case .center:
                drawX = rect.minX + max(0, (rect.width - run.totalWidth) * 0.5)
            case .trailing:
                drawX = rect.maxX - run.totalWidth
            @unknown default:
                drawX = rect.minX
            }
            let baselineY = lineOriginY + metricRun.ascender
            let snappedX = floor(drawX * displayScale) / displayScale
            let snappedY = floor(baselineY * displayScale) / displayScale

            run.glyphs.withUnsafeBufferPointer { glyphBuf in
                run.advances.withUnsafeBufferPointer { advBuf in
                    eden_cg_draw_glyphs(
                        ctx,
                        cgFontPtr,
                        run.pointSize,
                        color.red,
                        color.green,
                        color.blue,
                        color.alpha,
                        snappedX,
                        snappedY,
                        1,
                        glyphBuf.baseAddress!,
                        advBuf.baseAddress!,
                        run.glyphs.count
                    )
                }
            }
        }
    }

    private func drawSymbol(name: String, pointSize: CGFloat, color: ResolvedRGBA, in rect: CGRect, ctx: CGContext) {
        let side = min(rect.width, rect.height)
        guard side > 0.5 else { return }
        let targetRect = CGRect(
            x: rect.midX - side * 0.5,
            y: rect.midY - side * 0.5,
            width: side,
            height: side
        )

        if let nsImg = HarmonyBridge.systemSymbolImage(name: name, pointSize: pointSize, color: color) {
            ctx.saveGState()
            // NSHostingView is flipped (origin top-left); flip locally so CoreUI/CGContextDrawImage renders upright
            ctx.translateBy(x: 0, y: targetRect.minY + targetRect.maxY)
            ctx.scaleBy(x: 1.0, y: -1.0)
            nsImg.draw(in: targetRect, from: .zero, operation: .sourceOver, fraction: 1.0)
            ctx.restoreGState()
            return
        }

        // Clean geometric vector fallback if a custom symbol name is not in CoreUI catalog
        ctx.saveGState()
        let inset = targetRect.insetBy(dx: side * 0.15, dy: side * 0.15)
        let path = CGPath(ellipseIn: inset, transform: nil)
        ctx.addPath(path)
        ctx.setStrokeColor(Self.cgColor(color))
        ctx.setLineWidth(1.75)
        ctx.strokePath()
        ctx.restoreGState()
    }
}
