/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit tests for CoreServices/Dock/DockCore (Swift).
 */

import Foundation
import CoreGraphics

private var gChecks = 0
private var gFails = 0

private func check(_ cond: Bool, _ msg: String) {
    gChecks += 1
    if !cond {
        gFails += 1
        fputs("FAIL: \(msg)\n", stderr)
    }
}

private func makeTile(id: UInt32, kind: TileKind = .application, section: TileSection = .applications,
                      title: String, bundleID: String? = nil, path: String? = nil,
                      running: Bool = false) -> Tile {
    var t = Tile(id: id, kind: kind, section: section, title: title)
    t.bundleIdentifier = bundleID
    if let path = path {
        t.url = URL(fileURLWithPath: path)
    }
    if running {
        t.running = RunningState(pids: [1234], windows: [], focused: true)
    }
    return t
}

private func testPreferencesAndCodec() {
    var prefs = DockPreferences()
    prefs.tileSize = 4
    prefs.largeSize = 999
    prefs.autoHideDelay = -5
    prefs.autoHideTimeModifier = 99
    prefs.clamp()
    check(prefs.tileSize == DockPreferences.minimumTileSize, "clamp min tileSize")
    check(prefs.largeSize == DockPreferences.maximumLargeSize, "clamp max largeSize")
    check(prefs.autoHideDelay == 0, "clamp min autoHideDelay")
    check(prefs.autoHideTimeModifier == 5, "clamp max autoHideTimeModifier")

    check(DockOrientation(plistValue: "left") == .left, "orientation left")
    check(DockOrientation(plistValue: "RIGHT") == .right, "orientation right")
    check(DockOrientation(plistValue: "bogus") == .bottom, "orientation fallback bottom")

    let url = DockPlistCodec.decodeURL("file:///Applications/Finder.app/")
    check(url?.path == "/Applications/Finder.app", "decodeURL file URL")
    check(DockPlistCodec.isAppBundleURL(url), "isAppBundleURL true")
    check(DockPlistCodec.tileTypeString(for: .folder) == "directory-tile", "folder tile-type")

    let defaults = DockSeed.makeDefaultTiles()
    check(!defaults.apps.isEmpty, "seed default apps non-empty")
}

private func testLayoutBottomLeftRightAndMagnification() {
    let tiles = [
        makeTile(id: 1, title: "Finder", bundleID: "com.apple.finder", path: "/System/Library/CoreServices/Finder.app", running: true),
        makeTile(id: 2, title: "Terminal", bundleID: "org.edenos.Terminal", path: "/Applications/Terminal.app", running: false),
        makeTile(id: 3, kind: .separator, section: .others, title: ""),
        makeTile(id: 4, kind: .folder, section: .others, title: "Downloads", path: "/Users/test/Downloads"),
        makeTile(id: 5, kind: .trash, section: .special, title: "Trash"),
    ]

    var input = DockLayoutInput()
    input.displaySize = CGSize(width: 1440, height: 900)
    input.orientation = .bottom
    input.preferences.tileSize = 48
    input.preferences.largeSize = 96
    input.preferences.magnification = true
    input.tiles = tiles

    let rest = DockLayoutEngine.layout(input)
    check(rest.tiles.count == 4, "rest layout has 4 icon tiles")
    check(rest.separators.count == 1, "rest layout has 1 separator")
    check(rest.shelfRect.width > 0 && rest.shelfRect.height > 0, "rest shelf non-empty")
    check(rest.reservedRect.height > 0, "bottom dock reserves bottom strip")
    check(abs(rest.shelfRect.midX - 720) < 1.0, "bottom dock centered horizontally")

    // Hit-test parity on every resting icon tile
    for t in rest.tiles {
        check(rest.tileID(at: t.center) == t.id, "rest hit-test matches tile \(t.id)")
    }

    // Hover magnification over tile 2 grows shelf & tile 2 drawSize
    let t2Rest = rest.tileLayout(forID: 2)!
    input.pointer = t2Rest.center
    input.pointerInBar = true
    input.magnificationFactor = 1.0
    let mag = DockLayoutEngine.layout(input)
    let t2Mag = mag.tileLayout(forID: 2)!
    check(t2Mag.drawSize > t2Rest.drawSize + 10, "magnified tile grows significantly")
    check(mag.shelfRect.width > rest.shelfRect.width, "shelf expands under magnification")
    check(mag.tileID(at: t2Mag.center) == 2, "magnified hit-test matches hovered tile")

    // Auto-hide at reveal == 0 moves shelf off-screen and clears reservedRect
    input.preferences.autoHide = true
    input.autoHideReveal = 0
    input.magnificationFactor = 0
    input.pointer = nil
    input.pointerInBar = false
    let hidden = DockLayoutEngine.layout(input)
    check(hidden.reservedRect == .zero, "auto-hidden dock reserves no space")
    check(hidden.shelfRect.minY >= input.displaySize.height - 1, "auto-hidden bottom shelf translated off-screen")

    // Left and right orientations
    input.preferences.autoHide = false
    input.autoHideReveal = 1
    input.orientation = .left
    let left = DockLayoutEngine.layout(input)
    check(left.shelfRect.minX < 20 && left.reservedRect.width > 0, "left dock positioned on left edge")
    check(left.separators.first?.isHorizontal == true, "left dock separator is horizontal")

    input.orientation = .right
    let right = DockLayoutEngine.layout(input)
    check(right.shelfRect.maxX > input.displaySize.width - 20 && right.reservedRect.width > 0, "right dock positioned on right edge")
}

private func testAnimationsSettle() {
    var v = AnimatedValue(0)
    check(v.isSettled, "initial AnimatedValue settled")
    v.animate(to: 1.0, now: 10.0, duration: 0.25, easing: .easeOutCubic)
    check(!v.isSettled, "animating AnimatedValue active")
    let mid = v.step(to: 10.125)
    check(mid && v.value > 0 && v.value < 1, "AnimatedValue advances smoothly")
    let end = v.step(to: 10.30)
    check(!end && v.isSettled && abs(v.value - 1.0) < 1e-9, "AnimatedValue settles cleanly")

    var spring = SpringValue(1.0)
    spring.target = 0.92
    var stillRunning = true
    var t = 0.0
    for _ in 0..<240 {
        t += 1.0 / 60.0
        stillRunning = spring.step(dt: 1.0 / 60.0)
        if !stillRunning { break }
    }
    check(!stillRunning && abs(spring.value - 0.92) < 0.005, "SpringValue settles to target")
}

private func testVisibilityPolicy() {
    var v = VisibilityInput()
    check(DockVisibilityPolicy.evaluate(v).showsDock, "default visible")

    v.suppressesDockForSpace = true
    let fs = DockVisibilityPolicy.evaluate(v)
    check(!fs.showsDock && fs.hiddenForFullscreen && fs.edgeRevealAvailable, "fullscreen hides dock with edge reveal")

    v.showOverrideFlags.insert(DockVisibilityPolicy.overridePointerEdge)
    check(DockVisibilityPolicy.evaluate(v).showsDock, "pointer-edge override reveals dock in fullscreen")

    v.screenLocked = true
    let locked = DockVisibilityPolicy.evaluate(v)
    check(!locked.showsDock && !locked.edgeRevealAvailable, "screen lock overrides show flags")
}

private func testMenuBuilder() {
    let ctx = DockMenuContext(preferences: DockPreferences(), trashIsNonEmpty: true)
    let runningApp = makeTile(id: 1, title: "Terminal", bundleID: "org.edenos.Terminal",
                              path: "/Applications/Terminal.app", running: true)
    let appMenu = DockMenuBuilder.tileMenu(for: runningApp, context: ctx)
    check(appMenu.contains(where: { $0.command == Int(DOCK_CMD_QUIT) }), "running app menu has Quit")
    check(appMenu.contains(where: { $0.command == Int(DOCK_CMD_HIDE) }), "running app menu has Hide")

    let trash = makeTile(id: 5, kind: .trash, section: .special, title: "Trash")
    let trashMenu = DockMenuBuilder.tileMenu(for: trash, context: ctx)
    check(trashMenu.contains(where: { $0.command == Int(DOCK_CMD_EMPTY_TRASH) && $0.isEnabled }),
          "non-empty trash menu enables Empty Trash")

    func menuContains(_ entries: [MenuEntry], command: Int) -> Bool {
        for e in entries {
            if e.command == command { return true }
            if menuContains(e.submenu, command: command) { return true }
        }
        return false
    }

    let folder = makeTile(id: 4, kind: .folder, section: .others, title: "Downloads", path: "/Users/test/Downloads")
    let folderMenu = DockMenuBuilder.tileMenu(for: folder, context: ctx)
    check(menuContains(folderMenu, command: Int(DOCK_CMD_VIEW_FAN)), "folder menu has Fan view")
    check(menuContains(folderMenu, command: Int(DOCK_CMD_ARRANGE_NAME)), "folder menu has Sort by Name")
}

@main
enum DockCoreSwiftTest {
    static func main() {
        testPreferencesAndCodec()
        testLayoutBottomLeftRightAndMagnification()
        testAnimationsSettle()
        testVisibilityPolicy()
        testMenuBuilder()

        print("dock_core_swift_test: \(gChecks) checks / \(gFails) failures")
        exit(gFails == 0 ? 0 : 1)
    }
}
