#!/usr/bin/env swift
// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027
// Generates an original Editor app icon (.icns) from vector drawing code.
// The artwork is an Eden-sage tile holding a sheet of paper and a leaf-shaped
// pen nib. It does not derive from any Apple icon or resource.
// Usage: swift Tools/make_appicon.swift <output.icns>

import AppKit
import Foundation

let args = CommandLine.arguments
let outPath = args.count >= 2 ? args[1] : "AppIcon.icns"
let outURL = URL(fileURLWithPath: outPath)
let fm = FileManager.default
try? fm.createDirectory(at: outURL.deletingLastPathComponent(), withIntermediateDirectories: true)
let iconset = fm.temporaryDirectory.appendingPathComponent("EditorIcon-\(UUID().uuidString).iconset")
try fm.createDirectory(at: iconset, withIntermediateDirectories: true)

func color(_ hex: UInt32, _ alpha: CGFloat = 1) -> NSColor {
    NSColor(srgbRed: CGFloat((hex >> 16) & 0xFF) / 255,
            green: CGFloat((hex >> 8) & 0xFF) / 255,
            blue: CGFloat(hex & 0xFF) / 255,
            alpha: alpha)
}

let S: CGFloat = 1024

func roundRect(_ rect: NSRect, _ radius: CGFloat) -> NSBezierPath {
    NSBezierPath(roundedRect: rect, xRadius: radius, yRadius: radius)
}

func drawIcon() {
    let tileRect = NSRect(x: 84, y: 84, width: S - 168, height: S - 168)
    let tile = roundRect(tileRect, 190)

    // Soft drop shadow.
    NSGraphicsContext.saveGraphicsState()
    let shadow = NSShadow()
    shadow.shadowBlurRadius = 30
    shadow.shadowOffset = NSSize(width: 0, height: -14)
    shadow.shadowColor = NSColor(white: 0, alpha: 0.28)
    shadow.set()
    color(0x1F7A63).setFill()
    tile.fill()
    NSGraphicsContext.restoreGraphicsState()

    // Eden sage tile face.
    NSGraphicsContext.saveGraphicsState()
    tile.addClip()
    NSGradient(colors: [color(0x2E9E82), color(0x1F7A63), color(0x16594A)])?.draw(in: tileRect, angle: -90)
    // A soft top highlight band.
    NSGradient(colors: [NSColor(white: 1, alpha: 0.18), NSColor(white: 1, alpha: 0.0)])?.draw(
        in: NSRect(x: tileRect.minX, y: tileRect.midY, width: tileRect.width, height: tileRect.height / 2),
        angle: -90)
    NSGraphicsContext.restoreGraphicsState()
    color(0x155445).setStroke()
    tile.lineWidth = 5
    tile.stroke()

    // Paper sheet.
    let paperRect = NSRect(x: 268, y: 214, width: 400, height: 540)
    let paper = roundRect(paperRect, 38)
    NSGraphicsContext.saveGraphicsState()
    let paperShadow = NSShadow()
    paperShadow.shadowBlurRadius = 26
    paperShadow.shadowOffset = NSSize(width: 6, height: -12)
    paperShadow.shadowColor = NSColor(white: 0, alpha: 0.30)
    paperShadow.set()
    color(0xF6F5F1).setFill()
    paper.fill()
    NSGraphicsContext.restoreGraphicsState()
    color(0xE4E1D8).setStroke()
    paper.lineWidth = 4
    paper.stroke()

    // Header rule and text lines on the sheet.
    color(0x1F7A63).setFill()
    roundRect(NSRect(x: 314, y: 652, width: 210, height: 26), 13).fill()
    color(0x8B918C).setFill()
    for (index, width) in [300, 268, 300, 190].enumerated() {
        let y = 586 - CGFloat(index) * 52
        roundRect(NSRect(x: 314, y: y, width: CGFloat(width), height: 14), 7).fill()
    }

    // Amber leaf-shaped pen nib leaning across the lower-right corner.
    let tip = NSPoint(x: 566, y: 286)
    let nib = NSBezierPath()
    nib.move(to: tip)
    nib.curve(to: NSPoint(x: 792, y: 694), controlPoint1: NSPoint(x: 700, y: 330), controlPoint2: NSPoint(x: 760, y: 520))
    nib.curve(to: NSPoint(x: 470, y: 470), controlPoint1: NSPoint(x: 742, y: 604), controlPoint2: NSPoint(x: 610, y: 560))
    nib.close()

    NSGraphicsContext.saveGraphicsState()
    let nibShadow = NSShadow()
    nibShadow.shadowBlurRadius = 20
    nibShadow.shadowOffset = NSSize(width: 4, height: -8)
    nibShadow.shadowColor = NSColor(white: 0, alpha: 0.28)
    nibShadow.set()
    color(0xC88A2E).setFill()
    nib.fill()
    NSGraphicsContext.restoreGraphicsState()

    // Two veins on the leaf nib.
    color(0xF2C67A).setStroke()
    let vein = NSBezierPath()
    vein.move(to: tip)
    vein.curve(to: NSPoint(x: 734, y: 628), controlPoint1: NSPoint(x: 616, y: 388), controlPoint2: NSPoint(x: 698, y: 508))
    vein.lineWidth = 12
    vein.lineCapStyle = .round
    vein.stroke()
    let branch = NSBezierPath()
    branch.move(to: NSPoint(x: 628, y: 472))
    branch.line(to: NSPoint(x: 566, y: 486))
    branch.lineWidth = 9
    branch.lineCapStyle = .round
    branch.stroke()

    // Small ink dot at the nib tip.
    color(0x141716).setFill()
    NSBezierPath(ovalIn: NSRect(x: tip.x - 17, y: tip.y - 17, width: 34, height: 34)).fill()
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
