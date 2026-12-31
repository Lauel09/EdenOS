// Prints the on-screen window stack from front to back (CGWindowList order).
// Build: swiftc -O screen_stack.swift -o /tmp/screen_stack && /tmp/screen_stack
// Useful for seeing where Dock's bar (layer 20) and wallpaper window sit
// relative to the menu bar (24), app windows (0), Finder desktop icons, etc.
import Foundation
import CoreGraphics

guard let list = CGWindowListCopyWindowInfo([.optionOnScreenOnly], kCGNullWindowID) as? [[String: Any]] else {
    exit(1)
}

for w in list {
    let owner = w[kCGWindowOwnerName as String] as? String ?? "?"
    let layer = w[kCGWindowLayer as String] as? Int ?? 0
    let b = w[kCGWindowBounds as String] as? [String: Any] ?? [:]
    let name = w[kCGWindowName as String] as? String ?? ""
    let x = Int(b["X"] as? Double ?? 0)
    let y = Int(b["Y"] as? Double ?? 0)
    let width = Int(b["Width"] as? Double ?? 0)
    let height = Int(b["Height"] as? Double ?? 0)
    let padded = owner.padding(toLength: 24, withPad: " ", startingAt: 0)
    print("\(padded) layer=\(String(format: "%-12d", layer)) \(String(format: "%4d,%-4d", x, y)) \(String(format: "%4dx%-4d", width, height))  \(name)")
}
