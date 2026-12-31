// Prints every CGWindow owned by Dock, including off-screen ones.
// Build: swiftc -O dock_windows.swift -o /tmp/dock_windows && /tmp/dock_windows
// No special entitlement was needed on macOS 26.3.1 for owner/layer/bounds.
// Window *names* of other apps may be hidden unless Screen Recording is allowed.
import Foundation
import CoreGraphics

guard let list = CGWindowListCopyWindowInfo([.optionAll], kCGNullWindowID) as? [[String: Any]] else {
    exit(1)
}

for w in list {
    guard (w[kCGWindowOwnerName as String] as? String) == "Dock" else { continue }
    let id = w[kCGWindowNumber as String] as? Int ?? 0
    let pid = w[kCGWindowOwnerPID as String] as? Int ?? 0
    let layer = w[kCGWindowLayer as String] as? Int ?? 0
    let alpha = w[kCGWindowAlpha as String] as? Double ?? 0
    let onscreen = (w[kCGWindowIsOnscreen as String] as? Int ?? 0) != 0
    let store = w[kCGWindowStoreType as String] as? Int ?? 0
    let sharing = w[kCGWindowSharingState as String] as? Int ?? 0
    let memory = w[kCGWindowMemoryUsage as String] as? Int ?? 0
    let b = w[kCGWindowBounds as String] as? [String: Any] ?? [:]
    let x = b["X"] as? Double ?? 0
    let y = b["Y"] as? Double ?? 0
    let width = b["Width"] as? Double ?? 0
    let height = b["Height"] as? Double ?? 0
    let name = w[kCGWindowName as String] as? String ?? ""
    print("id=\(id) pid=\(pid) layer=\(layer) alpha=\(alpha) onscreen=\(onscreen) store=\(store) sharing=\(sharing) memory=\(memory) bounds=\(Int(x)),\(Int(y)) \(Int(width))x\(Int(height)) name=\(name)")
}
