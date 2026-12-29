#!/usr/bin/env swift
// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// Generates an original ConsoleCatalina app icon (.icns) from vector drawing code.
// Usage: swift Tools/make_appicon.swift Resources/AppIcon.icns

import AppKit
import Foundation

let args = CommandLine.arguments
let outPath = args.count >= 2 ? args[1] : "Resources/AppIcon.icns"
let outURL = URL(fileURLWithPath: outPath)
let fm = FileManager.default
let iconset = fm.temporaryDirectory.appendingPathComponent("AppIcon-\(UUID().uuidString).iconset")
try fm.createDirectory(at: iconset, withIntermediateDirectories: true)

func color(_ hex: UInt32, _ alpha: CGFloat = 1) -> NSColor {
    NSColor(srgbRed: CGFloat((hex >> 16) & 0xFF) / 255,
            green: CGFloat((hex >> 8) & 0xFF) / 255,
            blue: CGFloat(hex & 0xFF) / 255,
            alpha: alpha)
}

let S: CGFloat = 1024

func roundRect(_ r: NSRect, _ radius: CGFloat) -> NSBezierPath {
    NSBezierPath(roundedRect: r, xRadius: radius, yRadius: radius)
}

func drawIcon() {
    // macOS-style rounded tile
    let tileRect = NSRect(x: 84, y: 84, width: S - 168, height: S - 168)
    let tile = roundRect(tileRect, 186)

    // Drop shadow
    NSGraphicsContext.saveGraphicsState()
    let shadow = NSShadow()
    shadow.shadowBlurRadius = 26
    shadow.shadowOffset = NSSize(width: 0, height: -14)
    shadow.shadowColor = NSColor(white: 0, alpha: 0.30)
    shadow.set()
    color(0x2864C8).setFill()
    tile.fill()
    NSGraphicsContext.restoreGraphicsState()

    // Blue gradient face
    NSGraphicsContext.saveGraphicsState()
    tile.addClip()
    let gradient = NSGradient(colors: [color(0x4AA3FF), color(0x2468D8), color(0x143E9C)])!
    gradient.draw(in: tileRect, angle: -90)
    // Soft top gloss
    let gloss = NSGradient(colors: [NSColor(white: 1, alpha: 0.22), NSColor(white: 1, alpha: 0.0)])!
    gloss.draw(in: NSRect(x: tileRect.minX, y: tileRect.midY, width: tileRect.width, height: tileRect.height / 2), angle: -90)
    NSGraphicsContext.restoreGraphicsState()

    // Inner "console" card
    let cardRect = tileRect.insetBy(dx: 142, dy: 156)
    let card = roundRect(cardRect, 52)

    NSGraphicsContext.saveGraphicsState()
    let cardShadow = NSShadow()
    cardShadow.shadowBlurRadius = 22
    cardShadow.shadowOffset = NSSize(width: 0, height: -10)
    cardShadow.shadowColor = NSColor(white: 0, alpha: 0.22)
    cardShadow.set()
    color(0xF7F9FC).setFill()
    card.fill()
    NSGraphicsContext.restoreGraphicsState()

    NSGraphicsContext.saveGraphicsState()
    card.addClip()

    // Title bar
    let barHeight: CGFloat = 92
    let barRect = NSRect(x: cardRect.minX, y: cardRect.maxY - barHeight, width: cardRect.width, height: barHeight)
    color(0x1F5BC4).setFill()
    barRect.fill()

    // Traffic-light dots
    let dotY = barRect.midY
    let dotRadius: CGFloat = 16
    let dotColors: [NSColor] = [color(0xFF6B62), color(0xFFC44D), color(0x45D06A)]
    for (i, dotColor) in dotColors.enumerated() {
        let cx = cardRect.minX + 56 + CGFloat(i) * 48
        dotColor.setFill()
        NSBezierPath(ovalIn: NSRect(x: cx - dotRadius, y: dotY - dotRadius, width: dotRadius * 2, height: dotRadius * 2)).fill()
    }

    // Prompt + log rows inside the card
    let left = cardRect.minX + 64
    let right = cardRect.maxX - 64
    var y = cardRect.maxY - barHeight - 86

    // Prompt: >_
    let promptFont = NSFont.monospacedSystemFont(ofSize: 78, weight: .bold)
    let promptAttrs: [NSAttributedString.Key: Any] = [.font: promptFont, .foregroundColor: color(0x1C64D8)]
    (">_" as NSString).draw(at: NSPoint(x: left, y: y - 62), withAttributes: promptAttrs)

    // Cursor block
    let cursor = roundRect(NSRect(x: left + 152, y: y - 10, width: 34, height: 62), 6)
    color(0x2F86F5, 0.85).setFill()
    cursor.fill()

    y -= 148

    // Log lines as rounded bars, varying widths and accent colours
    struct Row { let width: CGFloat; let color: UInt32; let indent: CGFloat }
    let rows: [Row] = [
        Row(width: 0.88, color: 0x5A6B86, indent: 0),
        Row(width: 0.64, color: 0x3D9B88, indent: 36),
        Row(width: 0.78, color: 0x5A6B86, indent: 0),
        Row(width: 0.52, color: 0x3D9B88, indent: 36),
        Row(width: 0.70, color: 0x5A6B86, indent: 0),
        Row(width: 0.44, color: 0xE0A02B, indent: 36)
    ]
    for row in rows {
        let barW = (right - left) * row.width
        let bar = roundRect(NSRect(x: left + row.indent, y: y, width: barW, height: 34), 17)
        color(row.color).setFill()
        bar.fill()
        y -= 66
    }

    NSGraphicsContext.restoreGraphicsState()

    // Subtle outer rim
    color(0xFFFFFF, 0.20).setStroke()
    let rim = roundRect(tileRect.insetBy(dx: 3, dy: 3), 183)
    rim.lineWidth = 6
    rim.stroke()
}

let sizes: [(String, Int)] = [
    ("icon_16x16", 16), ("icon_16x16@2x", 32),
    ("icon_32x32", 32), ("icon_32x32@2x", 64),
    ("icon_128x128", 128), ("icon_128x128@2x", 256),
    ("icon_256x256", 256), ("icon_256x256@2x", 512),
    ("icon_512x512", 512), ("icon_512x512@2x", 1024)
]

for (name, px) in sizes {
    guard let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: px, pixelsHigh: px,
                                     bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true,
                                     isPlanar: false, colorSpaceName: .deviceRGB,
                                     bytesPerRow: 0, bitsPerPixel: 0) else { continue }
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
    if let ctx = NSGraphicsContext.current?.cgContext {
        ctx.scaleBy(x: CGFloat(px) / S, y: CGFloat(px) / S)
        drawIcon()
    }
    NSGraphicsContext.restoreGraphicsState()
    guard let png = rep.representation(using: .png, properties: [:]) else { continue }
    try png.write(to: iconset.appendingPathComponent("\(name).png"))
}

// Convert the iconset to .icns via iconutil.
let proc = Process()
proc.executableURL = URL(fileURLWithPath: "/usr/bin/iconutil")
proc.arguments = ["-c", "icns", iconset.path, "-o", outURL.path]
try proc.run()
proc.waitUntilExit()
try? fm.removeItem(at: iconset)
if proc.terminationStatus != 0 {
    fputs("iconutil failed with status \(proc.terminationStatus)\n", stderr)
    exit(1)
}
print("Wrote \(outURL.path)")
