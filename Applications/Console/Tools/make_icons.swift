#!/usr/bin/env swift
// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// Generates the original ConsoleCatalina icon set as template PDFs.
// All geometry here is hand-authored for this project (no Apple artwork, no SF Symbols).
// Usage: swift Tools/make_icons.swift <output-dir> [contact-sheet.png]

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
func stroke(_ path: NSBezierPath, _ width: CGFloat = 1.6) {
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
func rotated(_ path: NSBezierPath, degrees: CGFloat, around c: CGPoint = CGPoint(x: 12, y: 12)) -> NSBezierPath {
    var t = AffineTransform(translationByX: c.x, byY: c.y)
    t.rotate(byDegrees: degrees)
    let out = path.copy() as! NSBezierPath
    out.transform(using: t)
    return out
}
func arc(_ cx: CGFloat, _ cy: CGFloat, _ r: CGFloat, _ start: CGFloat, _ end: CGFloat, clockwise: Bool = false) -> NSBezierPath {
    let path = NSBezierPath()
    path.appendArc(withCenter: p(cx, cy), radius: r, startAngle: start, endAngle: end, clockwise: clockwise)
    return path
}

// MARK: - Individual icons (24x24 design box)

func drawIcon(_ name: String) {
    switch name {
    case "now":
        stroke(circle(12, 12, 9.0), 1.6)
        fill(poly([(9.5, 7.6), (16.6, 12), (9.5, 16.4)]))

    case "now-fill":
        let path = circle(12, 12, 10.0)
        path.append(poly([(9.4, 6.9), (18.0, 12), (9.4, 17.1)]))
        fillEvenOdd(path)

    case "activities":
        let c1 = NSBezierPath()
        c1.move(to: p(7.4, 16.8))
        c1.curve(to: p(17.2, 6.8), controlPoint1: p(9.3, 10.0), controlPoint2: p(12.6, 7.6))
        stroke(c1, 1.6)
        let c2 = NSBezierPath()
        c2.move(to: p(11.2, 10.8))
        c2.curve(to: p(17.6, 16.8), controlPoint1: p(13.2, 11.2), controlPoint2: p(15.6, 13.2))
        stroke(c2, 1.6)
        fill(circle(6.2, 17.8, 1.85))
        fill(circle(18.2, 6.2, 1.85))
        fill(circle(17.8, 17.6, 1.85))

    case "clear":
        // Eraser: rounded block rotated -45 degrees with a divider line.
        let body = rrect(-7.2, -3.6, 14.4, 7.2, 1.8)
        stroke(rotated(body, degrees: -45), 1.7)
        let divider = poly([(1.4, -3.6), (1.4, 3.6)], close: false)
        stroke(rotated(divider, degrees: -45), 1.5)
        // two little eraser crumbs
        fill(circle(6.0, 20.4, 0.95))
        fill(circle(9.4, 21.0, 0.7))

    case "reload":
        // Circular arrow drawn with sampled points in y-down space.
        // Sweep clockwise (visually) from the right side around to the upper right.
        let cx: CGFloat = 12, cy: CGFloat = 12, r: CGFloat = 7.6
        let start: CGFloat = 42, end: CGFloat = 325
        let arcPath = NSBezierPath()
        let steps = 56
        for i in 0...steps {
            let t = start + (end - start) * CGFloat(i) / CGFloat(steps)
            let rad = t * .pi / 180
            let pt = p(cx + r * cos(rad), cy + r * sin(rad))
            if i == 0 { arcPath.move(to: pt) } else { arcPath.line(to: pt) }
        }
        stroke(arcPath, 1.7)
        // Arrowhead at the end of the sweep (upper right), pointing down-right.
        let er = end * .pi / 180
        let e = CGPoint(x: cx + r * cos(er), y: cy + r * sin(er))
        let tx = -sin(er), ty = cos(er)
        let nx = -ty, ny = tx
        let w1 = p(e.x - tx * 2.8 + nx * 2.0, e.y - ty * 2.8 + ny * 2.0)
        let w2 = p(e.x - tx * 2.8 - nx * 2.0, e.y - ty * 2.8 - ny * 2.0)
        let head = NSBezierPath()
        head.move(to: w1); head.line(to: p(e.x, e.y)); head.line(to: w2)
        stroke(head, 1.7)

    case "reveal":
        // Circle with an arrow pointing up-right ("Reveal in Finder").
        stroke(circle(12, 12, 9.0), 1.6)
        stroke(poly([(8.2, 15.8), (15.6, 8.4)], close: false), 1.7)
        stroke(poly([(10.0, 8.4), (15.6, 8.4), (15.6, 14.0)], close: false), 1.7)

    case "info":
        stroke(circle(12, 12, 9.0), 1.6)
        fill(circle(12, 7.6, 1.05))
        let stem = rrect(11.05, 10.2, 1.9, 7.1, 0.9)
        fill(stem)

    case "info-fill":
        let path = circle(12, 12, 10.0)
        path.append(circle(12, 7.2, 1.45))
        path.append(rrect(10.8, 10.1, 2.4, 7.5, 1.2))
        fillEvenOdd(path)

    case "share":
        let tray = poly([(8.2, 9.6), (5.0, 9.6), (5.0, 20.4), (19.0, 20.4), (19.0, 9.6), (15.8, 9.6)], close: false)
        stroke(tray, 1.6)
        let shaft = poly([(12, 15.6), (12, 3.6)], close: false)
        stroke(shaft, 1.7)
        let head = poly([(8.0, 7.4), (12, 3.4), (16.0, 7.4)], close: false)
        stroke(head, 1.7)

    case "laptop":
        let screen = rrect(4.2, 5.2, 15.6, 10.4, 1.5)
        stroke(screen, 1.6)
        let base = poly([(2.4, 18.4), (21.6, 18.4)], close: false)
        stroke(base, 1.9)

    case "crash":
        let tri = poly([(12, 3.9), (21.4, 19.8), (2.6, 19.8)])
        stroke(tri, 1.7)
        stroke(poly([(12, 9.0), (12, 14.3)], close: false), 1.8)
        fill(circle(12, 17.2, 1.05))

    case "spin":
        // Four-blade pinwheel; petal is authored around the local origin.
        let petal = NSBezierPath()
        petal.move(to: p(0, 0))
        petal.curve(to: p(0, -9.2), controlPoint1: p(-2.7, -2.7), controlPoint2: p(-3.1, -7.2))
        petal.curve(to: p(0, 0), controlPoint1: p(3.1, -8.3), controlPoint2: p(3.1, -3.0))
        petal.close()
        for deg in stride(from: 0.0, to: 360.0, by: 90.0) {
            stroke(rotated(petal, degrees: deg), 1.6)
        }
        fill(circle(12, 12, 1.35))

    case "log-report":
        let page = poly([(6.0, 3.6), (13.4, 3.6), (18.4, 8.6), (18.4, 20.4), (6.0, 20.4)])
        stroke(page, 1.6)
        stroke(poly([(13.4, 3.6), (13.4, 8.6), (18.4, 8.6)], close: false), 1.5)
        for y in [12.2, 15.2, 18.0] {
            stroke(poly([(8.8, y), (15.6, y)], close: false), 1.4)
        }

    case "file":
        let page = poly([(6.2, 3.4), (13.6, 3.4), (18.2, 8.0), (18.2, 20.6), (6.2, 20.6)])
        stroke(page, 1.6)
        stroke(poly([(13.6, 3.4), (13.6, 8.0), (18.2, 8.0)], close: false), 1.5)

    case "diagnostic":
        // Crossed screwdriver and wrench, original geometry.
        // Screwdriver: handle from lower-left, shaft to upper-right.
        stroke(poly([(4.8, 19.2), (8.0, 16.0)], close: false), 4.4)
        stroke(poly([(8.9, 15.1), (17.6, 6.4)], close: false), 1.8)
        stroke(poly([(16.8, 5.4), (18.8, 7.4)], close: false), 2.2)
        // Wrench: shaft from lower-right to upper-left with ring head.
        stroke(poly([(19.0, 19.0), (9.8, 9.8)], close: false), 2.4)
        let ring = circle(7.6, 7.6, 3.3)
        stroke(ring, 2.0)
        // notch in the ring (erase with even-odd fill would be complex; draw two short prongs)
        stroke(poly([(5.4, 5.4), (4.4, 4.4)], close: false), 2.0)

    case "analytics":
        let bars: [(CGFloat, CGFloat)] = [(5.2, 5.2), (9.3, 9.6), (13.4, 6.9), (17.5, 12.2)]
        for (x, h) in bars {
            fill(rrect(x, 19.8 - h, 2.5, h, 0.9))
        }

    case "sidebar-toggle":
        stroke(rrect(3.4, 4.6, 17.2, 14.8, 2.2), 1.5)
        stroke(poly([(9.2, 4.8), (9.2, 19.2)], close: false), 1.4)
        fill(circle(6.4, 8.2, 0.75))
        fill(circle(6.4, 11.0, 0.75))
        fill(circle(6.4, 13.8, 0.75))

    case "error-fill":
        let path = circle(12, 12, 9.6)
        path.append(poly([(7.8, 6.0), (12, 10.2), (16.2, 6.0), (18.0, 7.8), (13.8, 12),
                          (18.0, 16.2), (16.2, 18.0), (12, 13.8), (7.8, 18.0), (6.0, 16.2),
                          (10.2, 12), (6.0, 7.8)]))
        fillEvenOdd(path)

    case "fault-fill":
        let path = poly([(12, 2.8), (22.4, 20.6), (1.6, 20.6)])
        path.append(poly([(11.05, 8.4), (12.95, 8.4), (12.6, 15.0), (11.4, 15.0)]))
        path.append(circle(12, 17.7, 1.2))
        fillEvenOdd(path)

    case "chevron-right":
        stroke(poly([(9.4, 5.8), (15.6, 12.0), (9.4, 18.2)], close: false), 2.0)

    case "chevron-down":
        stroke(poly([(5.8, 9.4), (12.0, 15.6), (18.2, 9.4)], close: false), 2.0)

    default:
        fputs("unknown icon \(name)\n", stderr)
    }
}

let iconNames = [
    "now", "now-fill", "activities", "clear", "reload", "reveal", "info", "info-fill", "share",
    "laptop", "crash", "spin", "log-report", "diagnostic", "analytics", "file",
    "sidebar-toggle", "error-fill", "fault-fill", "chevron-right", "chevron-down"
]

for name in iconNames {
    let url = outDir.appendingPathComponent("\(name).pdf")
    var box = CGRect(x: 0, y: 0, width: S, height: S)
    guard let consumer = CGDataConsumer(url: url as CFURL),
          let ctx = CGContext(consumer: consumer, mediaBox: &box, nil) else {
        fputs("failed to create context for \(name)\n", stderr); exit(1)
    }
    ctx.beginPDFPage(nil)
    // Draw in our top-left (y-down) 24x24 design space, but write the PDF with the
    // standard bottom-left origin so the icons are upright when loaded as NSImage.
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

// Optional contact sheet for visual inspection.
if args.count >= 3 {
    let cols = 6
    let cell: CGFloat = 64
    let rows = Int(ceil(Double(iconNames.count) / Double(cols)))
    let sheetSize = NSSize(width: CGFloat(cols) * cell, height: CGFloat(rows) * cell)
    let sheet = NSImage(size: sheetSize, flipped: true, drawingHandler: { rect in
        NSColor(white: 0.93, alpha: 1).setFill()
        rect.fill()
        for (i, name) in iconNames.enumerated() {
            let col = i % cols, row = i / cols
            let x = CGFloat(col) * cell, y = CGFloat(row) * cell
            if let img = NSImage(contentsOf: outDir.appendingPathComponent("\(name).pdf")) {
                img.isTemplate = true
                let r = NSRect(x: x + 16, y: y + 10, width: 32, height: 32)
                NSColor.black.set()
                img.draw(in: r, from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
            }
            let label = NSAttributedString(string: name, attributes: [
                .font: NSFont.systemFont(ofSize: 8), .foregroundColor: NSColor.black
            ])
            label.draw(at: NSPoint(x: x + 3, y: y + 47))
        }
        return true
    })
    if let tiff = sheet.tiffRepresentation, let rep = NSBitmapImageRep(data: tiff),
       let png = rep.representation(using: .png, properties: [:]) {
        try? png.write(to: URL(fileURLWithPath: args[2]))
    }
}

print("Generated \(iconNames.count) icons in \(outDir.path)")
