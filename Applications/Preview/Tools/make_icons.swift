#!/usr/bin/env swift
// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027
// Generates the original Preview "Quarto" sigil set as portable template PDFs.
// All geometry is hand-authored for this project (no Apple artwork, no SF Symbols).
// The icons are MPL-2.0 and can be reused on any platform; rerun this script
// after changing a drawing:
//   swift Tools/make_icons.swift Resources/Icons [contact-sheet.png]

import AppKit
import CoreGraphics
import Foundation

let args = CommandLine.arguments
guard args.count >= 2 else { fputs("usage: make_icons.swift <out-dir> [sheet.png]\n", stderr); exit(1) }
let outDir = URL(fileURLWithPath: args[1], isDirectory: true)
try? FileManager.default.createDirectory(at: outDir, withIntermediateDirectories: true)

let S: CGFloat = 24

func p(_ x: CGFloat, _ y: CGFloat) -> NSPoint { NSPoint(x: x, y: y) }
func circle(_ cx: CGFloat, _ cy: CGFloat, _ r: CGFloat) -> NSBezierPath {
    NSBezierPath(ovalIn: CGRect(x: cx - r, y: cy - r, width: r * 2, height: r * 2))
}
func rrect(_ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ h: CGFloat, _ r: CGFloat) -> NSBezierPath {
    NSBezierPath(roundedRect: CGRect(x: x, y: y, width: w, height: h), xRadius: r, yRadius: r)
}
func poly(_ pts: [(CGFloat, CGFloat)], close: Bool = true) -> NSBezierPath {
    let path = NSBezierPath()
    guard let first = pts.first else { return path }
    path.move(to: p(first.0, first.1))
    for pt in pts.dropFirst() { path.line(to: p(pt.0, pt.1)) }
    if close { path.close() }
    return path
}
func stroke(_ path: NSBezierPath, _ width: CGFloat = 1.7) {
    path.lineWidth = width
    path.lineCapStyle = .round
    path.lineJoinStyle = .round
    NSColor.black.setStroke()
    path.stroke()
}
func fill(_ path: NSBezierPath) {
    NSColor.black.setFill()
    path.fill()
}
func fillEvenOdd(_ path: NSBezierPath) {
    path.windingRule = .evenOdd
    NSColor.black.setFill()
    path.fill()
}
func dashed(_ path: NSBezierPath, _ width: CGFloat, _ pattern: [CGFloat]) {
    path.lineWidth = width
    path.lineCapStyle = .round
    path.lineJoinStyle = .round
    path.setLineDash(pattern, count: pattern.count, phase: 0)
    NSColor.black.setStroke()
    path.stroke()
}
func sampledArc(_ cx: CGFloat, _ cy: CGFloat, _ r: CGFloat, _ start: CGFloat, _ end: CGFloat, steps: Int = 56) -> NSBezierPath {
    let path = NSBezierPath()
    for i in 0...steps {
        let t = start + (end - start) * CGFloat(i) / CGFloat(steps)
        let rad = t * .pi / 180
        let pt = p(cx + r * cos(rad), cy + r * sin(rad))
        if i == 0 { path.move(to: pt) } else { path.line(to: pt) }
    }
    return path
}

// MARK: - Original sigils (24×24 design box, y-down)

func drawIcon(_ name: String) {
    switch name {
    case "zoom-out", "zoom-in", "zoom-actual":
        stroke(circle(10.2, 10.2, 6.4), 1.8)
        stroke(poly([(15.0, 15.0), (20.4, 20.4)], close: false), 2.1)
        if name == "zoom-out" {
            stroke(poly([(7.2, 10.2), (13.2, 10.2)], close: false), 1.8)
        } else if name == "zoom-in" {
            stroke(poly([(7.2, 10.2), (13.2, 10.2)], close: false), 1.8)
            stroke(poly([(10.2, 7.2), (10.2, 13.2)], close: false), 1.8)
        } else {
            stroke(poly([(10.2, 6.8), (10.2, 13.6)], close: false), 1.8)
            stroke(poly([(10.2, 6.8), (8.5, 8.2)], close: false), 1.6)
        }

    case "chevron-down":
        stroke(poly([(6.8, 9.4), (12, 14.6), (17.2, 9.4)], close: false), 2.2)
    case "chevron-left":
        stroke(poly([(14.2, 6.4), (8.8, 12), (14.2, 17.6)], close: false), 2.2)
    case "chevron-right":
        stroke(poly([(9.8, 6.4), (15.2, 12), (9.8, 17.6)], close: false), 2.2)

    case "rail-toggle":
        stroke(rrect(3.2, 4.6, 17.6, 14.8, 2.6), 1.7)
        stroke(poly([(8.8, 4.6), (8.8, 19.4)], close: false), 1.5)

    case "rotate-back":
        let cx: CGFloat = 12, cy: CGFloat = 12, r: CGFloat = 7.0
        let start: CGFloat = 50, end: CGFloat = 318
        stroke(sampledArc(cx, cy, r, start, end), 1.8)
        let er = end * .pi / 180
        let ex = cx + r * cos(er), ey = cy + r * sin(er)
        let tx = -sin(er), ty = cos(er)
        let nx = -ty, ny = tx
        stroke(poly([(ex - tx * 3.0 + nx * 2.1, ey - ty * 3.0 + ny * 2.1), (ex, ey),
                     (ex - tx * 3.0 - nx * 2.1, ey - ty * 3.0 - ny * 2.1)], close: false), 1.8)

    case "info-ring":
        stroke(circle(12, 12, 8.2), 1.7)
        fill(circle(12, 7.7, 1.15))
        stroke(poly([(12, 11.0), (12, 16.6)], close: false), 1.9)

    case "share-out":
        stroke(poly([(8.2, 10.5), (5.5, 10.5), (5.5, 19.5), (18.5, 19.5), (18.5, 10.5), (15.8, 10.5)], close: false), 1.7)
        stroke(poly([(12, 15.2), (12, 4.2)], close: false), 1.9)
        stroke(poly([(8.8, 7.4), (12, 4.2), (15.2, 7.4)], close: false), 1.9)

    case "marker-tip":
        stroke(poly([(9.2, 14.4), (17.4, 6.2)], close: false), 4.0)
        stroke(poly([(5.2, 18.4), (9.2, 14.4)], close: false), 1.9)
        stroke(poly([(4.6, 21.0), (19.4, 21.0)], close: false), 2.2)

    case "page-lines":
        stroke(rrect(5.5, 3.0, 13.0, 18.0, 2.4), 1.7)
        stroke(poly([(8.8, 12.2), (15.2, 12.2)], close: false), 1.5)
        stroke(poly([(8.8, 15.4), (15.2, 15.4)], close: false), 1.5)
        stroke(poly([(8.8, 18.4), (13.2, 18.4)], close: false), 1.5)

    case "plain-page":
        stroke(poly([(5.5, 3.0), (14.0, 3.0), (18.5, 7.5), (18.5, 21.0), (5.5, 21.0)]), 1.7)
        stroke(poly([(14.0, 3.0), (14.0, 7.5), (18.5, 7.5)], close: false), 1.5)
        stroke(poly([(8.5, 12.2), (15.4, 12.2)], close: false), 1.5)
        stroke(poly([(8.5, 15.6), (14.4, 15.6)], close: false), 1.5)

    case "page-search":
        stroke(rrect(4.0, 3.0, 12.4, 18.0, 2.3), 1.7)
        stroke(poly([(7.0, 12.0), (12.6, 12.0)], close: false), 1.4)
        stroke(poly([(7.0, 15.2), (11.2, 15.2)], close: false), 1.4)
        stroke(circle(15.6, 14.4, 3.4), 1.8)
        stroke(poly([(18.2, 17.0), (21.0, 19.8)], close: false), 2.0)

    case "tag-label":
        stroke(poly([(3.5, 10.5), (10.5, 3.5), (20.5, 3.5), (20.5, 13.5), (13.5, 20.5)]), 1.7)
        fill(circle(16.4, 7.6, 1.35))

    case "bin":
        stroke(poly([(4.8, 7.2), (19.2, 7.2)], close: false), 1.8)
        stroke(poly([(9.4, 7.2), (9.8, 4.6), (14.2, 4.6), (14.6, 7.2)], close: false), 1.6)
        stroke(poly([(6.6, 7.2), (7.8, 20.0), (16.2, 20.0), (17.4, 7.2)], close: false), 1.8)
        stroke(poly([(10.2, 10.4), (10.4, 16.8)], close: false), 1.5)
        stroke(poly([(12.0, 10.4), (12.0, 16.8)], close: false), 1.5)
        stroke(poly([(13.8, 10.4), (13.6, 16.8)], close: false), 1.5)

    case "quill":
        let path = NSBezierPath()
        path.move(to: p(4.2, 13.8))
        path.curve(to: p(9.5, 8.6), controlPoint1: p(6.5, 18.6), controlPoint2: p(7.8, 5.4))
        path.curve(to: p(14.5, 12.5), controlPoint1: p(11.2, 11.4), controlPoint2: p(12.6, 17.0))
        path.curve(to: p(19.8, 10.2), controlPoint1: p(16.4, 8.0), controlPoint2: p(18.0, 10.6))
        stroke(path, 1.9)

    case "plus":
        stroke(poly([(12, 5.2), (12, 18.8)], close: false), 2.2)
        stroke(poly([(5.2, 12), (18.8, 12)], close: false), 2.2)

    case "shape-pair":
        stroke(rrect(3.8, 8.2, 12.2, 12.2, 2.2), 1.7)
        stroke(circle(15.2, 9.0, 5.8), 1.7)

    case "line-stack":
        stroke(poly([(4.5, 7.2), (19.5, 7.2)], close: false), 1.9)
        stroke(poly([(4.5, 12.0), (19.5, 12.0)], close: false), 1.9)
        stroke(poly([(4.5, 16.8), (19.5, 16.8)], close: false), 1.9)

    case "sketch-nib":
        stroke(poly([(4.2, 19.8), (6.2, 13.6), (10.4, 17.8)]), 1.7)
        stroke(poly([(7.8, 15.2), (18.0, 5.0)], close: false), 3.8)
        stroke(poly([(17.2, 5.8), (19.2, 7.8)], close: false), 1.6)

    case "sketch-badge":
        stroke(circle(12, 12, 8.4), 1.7)
        stroke(poly([(8.2, 15.8), (15.8, 8.2)], close: false), 2.5)
        stroke(poly([(6.4, 17.6), (8.2, 15.8)], close: false), 1.7)

    case "cursor-bar":
        stroke(poly([(8.2, 5.6), (15.8, 5.6)], close: false), 1.9)
        stroke(poly([(8.2, 18.4), (15.8, 18.4)], close: false), 1.9)
        stroke(poly([(12, 5.6), (12, 18.4)], close: false), 1.9)

    case "marquee":
        dashed(rrect(4.0, 5.2, 16.0, 13.6, 2.4), 1.8, [3.0, 2.6])

    case "marquee-auto":
        dashed(rrect(3.6, 5.8, 13.4, 12.0, 2.2), 1.7, [2.8, 2.4])
        let ring = circle(17.4, 17.4, 3.6)
        ring.append(circle(17.4, 17.4, 2.2))
        fillEvenOdd(ring)
        fill(circle(17.4, 17.4, 1.1))

    case "glyph-box":
        stroke(rrect(3.8, 4.6, 16.4, 14.8, 2.4), 1.7)
        stroke(poly([(8.4, 10.0), (15.6, 10.0)], close: false), 1.9)
        stroke(poly([(12.0, 10.0), (12.0, 16.2)], close: false), 1.9)

    case "note-slip":
        stroke(poly([(5.0, 3.8), (15.2, 3.8), (19.2, 7.8), (19.2, 20.2), (5.0, 20.2)]), 1.7)
        stroke(poly([(15.2, 3.8), (15.2, 7.8), (19.2, 7.8)], close: false), 1.5)
        stroke(poly([(8.4, 12.2), (15.6, 12.2)], close: false), 1.5)
        stroke(poly([(8.4, 15.4), (13.8, 15.4)], close: false), 1.5)

    case "crop-frame":
        stroke(poly([(6.4, 3.2), (6.4, 17.6), (20.8, 17.6)], close: false), 1.9)
        stroke(poly([(3.2, 6.4), (17.6, 6.4), (17.6, 20.8)], close: false), 1.9)

    case "shape-square":
        stroke(rrect(5.0, 5.0, 14.0, 14.0, 2.0), 1.8)
    case "shape-circle":
        stroke(circle(12, 12, 7.2), 1.8)
    case "shape-line":
        stroke(poly([(5.0, 19.0), (19.0, 5.0)], close: false), 1.9)
    case "shape-arrow":
        stroke(poly([(6.0, 18.0), (18.0, 6.0)], close: false), 1.9)
        stroke(poly([(11.2, 6.0), (18.0, 6.0), (18.0, 12.8)], close: false), 1.9)

    case "ribbon":
        stroke(poly([(7.0, 19.8), (7.0, 4.0), (17.0, 4.0), (17.0, 19.8), (12.0, 15.6)]), 1.8)
    case "ribbon-fill":
        fill(poly([(7.0, 19.8), (7.0, 4.0), (17.0, 4.0), (17.0, 19.8), (12.0, 15.6)]))

    case "underline-word":
        let u = NSBezierPath()
        u.move(to: p(8.0, 5.2))
        u.line(to: p(8.0, 12.0))
        u.curve(to: p(16.0, 12.0), controlPoint1: p(8.0, 18.4), controlPoint2: p(16.0, 18.4))
        u.line(to: p(16.0, 5.2))
        stroke(u, 1.8)
        stroke(poly([(5.2, 20.4), (18.8, 20.4)], close: false), 1.6)

    case "strike-word":
        stroke(poly([(6.0, 7.6), (18.0, 7.6)], close: false), 1.3)
        stroke(poly([(6.0, 16.4), (18.0, 16.4)], close: false), 1.3)
        stroke(poly([(3.2, 12.0), (20.8, 12.0)], close: false), 2.1)

    case "textbox-letter":
        stroke(rrect(3.8, 6.4, 16.4, 11.2, 2.2), 1.7)
        stroke(poly([(8.4, 10.8), (15.6, 10.8)], close: false), 1.8)
        stroke(poly([(12.0, 10.8), (12.0, 15.2)], close: false), 1.8)

    case "tree-list":
        fill(circle(4.8, 7.0, 1.25))
        fill(circle(4.8, 12.0, 1.25))
        stroke(poly([(8.8, 7.0), (19.2, 7.0)], close: false), 1.7)
        stroke(poly([(8.8, 12.0), (19.2, 12.0)], close: false), 1.7)
        fill(circle(8.0, 17.0, 1.15))
        stroke(poly([(12.0, 17.0), (19.2, 17.0)], close: false), 1.7)

    default:
        fputs("unknown icon \(name)\n", stderr)
    }
}

let iconNames = [
    "zoom-out", "zoom-actual", "zoom-in", "chevron-down", "chevron-left", "chevron-right",
    "rail-toggle", "rotate-back", "info-ring", "share-out", "marker-tip", "page-lines",
    "plain-page", "page-search", "tag-label", "bin", "quill", "plus", "shape-pair",
    "line-stack", "sketch-nib", "sketch-badge", "cursor-bar", "marquee", "marquee-auto",
    "glyph-box", "note-slip", "crop-frame", "shape-square", "shape-circle", "shape-line",
    "shape-arrow", "ribbon", "ribbon-fill", "underline-word", "strike-word",
    "textbox-letter", "tree-list"
]

for name in iconNames {
    let url = outDir.appendingPathComponent("\(name).pdf")
    var box = CGRect(x: 0, y: 0, width: S, height: S)
    guard let consumer = CGDataConsumer(url: url as CFURL),
          let ctx = CGContext(consumer: consumer, mediaBox: &box, nil) else {
        fputs("failed to create context for \(name)\n", stderr); exit(1)
    }
    ctx.beginPDFPage(nil)
    ctx.saveGState()
    ctx.translateBy(x: 0, y: S)
    ctx.scaleBy(x: 1, y: -1)
    let ns = NSGraphicsContext(cgContext: ctx, flipped: false)
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = ns
    drawIcon(name)
    NSGraphicsContext.restoreGraphicsState()
    ctx.restoreGState()
    ctx.endPDFPage()
    ctx.closePDF()
}

if args.count >= 3 {
    let cols = 7
    let cell: CGFloat = 76
    let rows = Int(ceil(Double(iconNames.count) / Double(cols)))
    let sheetSize = NSSize(width: CGFloat(cols) * cell, height: CGFloat(rows) * cell + 8)
    let sheet = NSImage(size: sheetSize, flipped: true, drawingHandler: { rect in
        NSColor(white: 0.94, alpha: 1).setFill()
        rect.fill()
        for (i, name) in iconNames.enumerated() {
            let col = i % cols, row = i / cols
            let x = CGFloat(col) * cell, y = CGFloat(row) * cell + 6
            if let img = NSImage(contentsOf: outDir.appendingPathComponent("\(name).pdf")) {
                img.size = NSSize(width: 34, height: 34)
                img.isTemplate = true
                let r = NSRect(x: x + 20, y: y + 4, width: 34, height: 34)
                NSColor.black.set()
                img.draw(in: r, from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
            }
            let label = NSAttributedString(string: name, attributes: [
                .font: NSFont.systemFont(ofSize: 7.5), .foregroundColor: NSColor.black
            ])
            label.draw(at: NSPoint(x: x + 3, y: y + 46))
        }
        return true
    })
    if let tiff = sheet.tiffRepresentation, let rep = NSBitmapImageRep(data: tiff),
       let png = rep.representation(using: .png, properties: [:]) {
        try? png.write(to: URL(fileURLWithPath: args[2]))
    }
}

print("Generated \(iconNames.count) sigils in \(outDir.path)")
