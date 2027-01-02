#!/usr/bin/env swift
// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027
// Generates an original Preview app icon (.icns) from vector drawing code.
// The artwork is a simple framed landscape with a magnifying lens; it does not
// derive from any Apple icon or resource.
// Usage: swift Tools/make_appicon.swift <output.icns>

import AppKit
import Foundation

let args = CommandLine.arguments
let outPath = args.count >= 2 ? args[1] : "AppIcon.icns"
let outURL = URL(fileURLWithPath: outPath)
let fm = FileManager.default
try? fm.createDirectory(at: outURL.deletingLastPathComponent(), withIntermediateDirectories: true)
let iconset = fm.temporaryDirectory.appendingPathComponent("PreviewIcon-\(UUID().uuidString).iconset")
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
    let tileRect = NSRect(x: 84, y: 84, width: S - 168, height: S - 168)
    let tile = roundRect(tileRect, 190)

    // Drop shadow under the tile.
    NSGraphicsContext.saveGraphicsState()
    let shadow = NSShadow()
    shadow.shadowBlurRadius = 28
    shadow.shadowOffset = NSSize(width: 0, height: -14)
    shadow.shadowColor = NSColor(white: 0, alpha: 0.30)
    shadow.set()
    color(0x8B939C).setFill()
    tile.fill()
    NSGraphicsContext.restoreGraphicsState()

    // Light brushed-metal tile face.
    NSGraphicsContext.saveGraphicsState()
    tile.addClip()
    NSGradient(colors: [color(0xF4F6F8), color(0xD5DAE0), color(0xAAB2BC)])?.draw(in: tileRect, angle: -90)
    var y = tileRect.minY
    while y < tileRect.maxY {
        NSColor(white: 1, alpha: 0.05).setFill()
        NSRect(x: tileRect.minX, y: y, width: tileRect.width, height: 2).fill()
        y += 4
    }
    NSGraphicsContext.restoreGraphicsState()
    color(0x7D8792).setStroke()
    tile.lineWidth = 6
    tile.stroke()

    // Photo card with a white border.
    let cardRect = tileRect.insetBy(dx: 126, dy: 150)
    let card = roundRect(cardRect, 46)
    NSGraphicsContext.saveGraphicsState()
    let cardShadow = NSShadow()
    cardShadow.shadowBlurRadius = 24
    cardShadow.shadowOffset = NSSize(width: 0, height: -10)
    cardShadow.shadowColor = NSColor(white: 0, alpha: 0.30)
    cardShadow.set()
    color(0xFFFFFF).setFill()
    card.fill()
    NSGraphicsContext.restoreGraphicsState()

    let photoRect = cardRect.insetBy(dx: 34, dy: 34)
    let photo = roundRect(photoRect, 24)
    NSGraphicsContext.saveGraphicsState()
    photo.addClip()

    // Sky.
    NSGradient(colors: [color(0x3C7FD6), color(0x7FB8F2), color(0xF3D6A8)])?.draw(in: photoRect, angle: -90)

    // Sun.
    color(0xFFE08A).setFill()
    let sun = NSRect(x: photoRect.maxX - 220, y: photoRect.maxY - 230, width: 118, height: 118)
    NSBezierPath(ovalIn: sun).fill()

    // Distant mountains.
    let back = NSBezierPath()
    back.move(to: NSPoint(x: photoRect.minX, y: photoRect.minY + 250))
    back.line(to: NSPoint(x: photoRect.minX + 170, y: photoRect.minY + 440))
    back.line(to: NSPoint(x: photoRect.minX + 300, y: photoRect.minY + 330))
    back.line(to: NSPoint(x: photoRect.minX + 470, y: photoRect.minY + 520))
    back.line(to: NSPoint(x: photoRect.maxX, y: photoRect.minY + 300))
    back.line(to: NSPoint(x: photoRect.maxX, y: photoRect.minY))
    back.line(to: NSPoint(x: photoRect.minX, y: photoRect.minY))
    back.close()
    color(0x5A78A8).setFill()
    back.fill()

    // Near hills.
    let front = NSBezierPath()
    front.move(to: NSPoint(x: photoRect.minX, y: photoRect.minY + 170))
    front.curve(to: NSPoint(x: photoRect.midX - 20, y: photoRect.minY + 300),
                controlPoint1: NSPoint(x: photoRect.minX + 130, y: photoRect.minY + 320),
                controlPoint2: NSPoint(x: photoRect.midX - 160, y: photoRect.minY + 330))
    front.curve(to: NSPoint(x: photoRect.maxX, y: photoRect.minY + 210),
                controlPoint1: NSPoint(x: photoRect.midX + 120, y: photoRect.minY + 260),
                controlPoint2: NSPoint(x: photoRect.maxX - 100, y: photoRect.minY + 280))
    front.line(to: NSPoint(x: photoRect.maxX, y: photoRect.minY))
    front.line(to: NSPoint(x: photoRect.minX, y: photoRect.minY))
    front.close()
    NSGradient(colors: [color(0x2F7F63), color(0x1D5646)])?.draw(in: front, angle: -90)

    // Lake.
    let lake = NSBezierPath()
    lake.move(to: NSPoint(x: photoRect.minX, y: photoRect.minY + 88))
    lake.curve(to: NSPoint(x: photoRect.maxX, y: photoRect.minY + 96),
               controlPoint1: NSPoint(x: photoRect.midX - 110, y: photoRect.minY + 130),
               controlPoint2: NSPoint(x: photoRect.midX + 130, y: photoRect.minY + 56))
    lake.line(to: NSPoint(x: photoRect.maxX, y: photoRect.minY))
    lake.line(to: NSPoint(x: photoRect.minX, y: photoRect.minY))
    lake.close()
    NSGradient(colors: [color(0x4C9AD8), color(0x255C9C)])?.draw(in: lake, angle: -90)

    // A couple of soft reflection lines on the water.
    color(0xFFFFFF, 0.35).setStroke()
    for (i, width) in [150.0, 96.0, 60.0].enumerated() {
        let line = NSBezierPath()
        let lx = photoRect.midX - CGFloat(width) / 2
        let ly = photoRect.minY + 62 - CGFloat(i) * 18
        line.move(to: NSPoint(x: lx, y: ly))
        line.line(to: NSPoint(x: lx + CGFloat(width), y: ly))
        line.lineWidth = 6
        line.lineCapStyle = .round
        line.stroke()
    }

    NSGraphicsContext.restoreGraphicsState()

    // Magnifying lens overlapping the lower-right corner of the photo.
    let lensCenter = NSPoint(x: cardRect.maxX - 96, y: cardRect.minY + 128)
    let lensRadius: CGFloat = 112
    let lensRect = NSRect(x: lensCenter.x - lensRadius, y: lensCenter.y - lensRadius, width: lensRadius * 2, height: lensRadius * 2)
    let handle = NSBezierPath()
    handle.move(to: NSPoint(x: lensCenter.x + lensRadius * 0.68, y: lensCenter.y - lensRadius * 0.68))
    handle.line(to: NSPoint(x: lensCenter.x + lensRadius * 1.62, y: lensCenter.y - lensRadius * 1.62))
    handle.lineWidth = 48
    handle.lineCapStyle = .round
    color(0x4E5864).setStroke()
    handle.stroke()

    NSGraphicsContext.saveGraphicsState()
    let lensShadow = NSShadow()
    lensShadow.shadowBlurRadius = 26
    lensShadow.shadowOffset = NSSize(width: 0, height: -10)
    lensShadow.shadowColor = NSColor(white: 0, alpha: 0.35)
    lensShadow.set()
    NSColor(white: 1, alpha: 0.86).setFill()
    NSBezierPath(ovalIn: lensRect).fill()
    NSGraphicsContext.restoreGraphicsState()

    NSGraphicsContext.saveGraphicsState()
    NSBezierPath(ovalIn: lensRect).addClip()
    NSGradient(colors: [color(0x9FD0FF, 0.75), color(0x4C8EDB, 0.55), color(0xFFFFFF, 0.85)])?.draw(in: lensRect, angle: -90)
    // Lens glare.
    let glare = NSBezierPath(ovalIn: NSRect(x: lensRect.minX + 40, y: lensRect.midY + 14, width: 76, height: 46))
    NSColor(white: 1, alpha: 0.55).setFill()
    glare.fill()
    NSGraphicsContext.restoreGraphicsState()

    color(0x48525E).setStroke()
    let rim = NSBezierPath(ovalIn: lensRect.insetBy(dx: 7, dy: 7))
    rim.lineWidth = 22
    rim.stroke()
    color(0xDFE5EB).setStroke()
    let rimHighlight = NSBezierPath(ovalIn: lensRect.insetBy(dx: 15, dy: 15))
    rimHighlight.lineWidth = 5
    rimHighlight.stroke()
}

func writePNG(_ rep: NSBitmapImageRep, to url: URL) throws {
    guard let data = rep.representation(using: .png, properties: [:]) else { return }
    try data.write(to: url)
}

let canvas = NSImage(size: NSSize(width: S, height: S))
canvas.lockFocus()
drawIcon()
canvas.unlockFocus()
guard let tiff = canvas.tiffRepresentation, let rep = NSBitmapImageRep(data: tiff) else {
    fputs("Could not rasterise icon\n", stderr)
    exit(1)
}

let sizes: [(String, Int)] = [
    ("icon_16x16", 16), ("icon_16x16@2x", 32),
    ("icon_32x32", 32), ("icon_32x32@2x", 64),
    ("icon_128x128", 128), ("icon_128x128@2x", 256),
    ("icon_256x256", 256), ("icon_256x256@2x", 512),
    ("icon_512x512", 512), ("icon_512x512@2x", 1024),
]
for (name, px) in sizes {
    let target = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: px, pixelsHigh: px, bitsPerSample: 8,
                                  samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB,
                                  bytesPerRow: 0, bitsPerPixel: 0)!
    target.size = NSSize(width: px, height: px)
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: target)
    NSGraphicsContext.current?.imageInterpolation = .high
    canvas.draw(in: NSRect(x: 0, y: 0, width: px, height: px), from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: false, hints: nil)
    NSGraphicsContext.restoreGraphicsState()
    try writePNG(target, to: iconset.appendingPathComponent("\(name).png"))
}

let iconutil = Process()
iconutil.executableURL = URL(fileURLWithPath: "/usr/bin/iconutil")
iconutil.arguments = ["-c", "icns", iconset.path, "-o", outURL.path]
try iconutil.run()
iconutil.waitUntilExit()
try? fm.removeItem(at: iconset)
if iconutil.terminationStatus != 0 {
    fputs("iconutil failed\n", stderr)
    exit(iconutil.terminationStatus)
}
print("Wrote \(outPath)")
