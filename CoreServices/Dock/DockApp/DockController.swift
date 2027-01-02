/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockController.swift -- orchestration layer between DockCore and the
 * Objective-C services.
 *
 * Responsibilities:
 *   - own the tile lists (pinned apps, persistent others, recents, running /
 *     minimized window tiles, separators, Trash) and persist the plist;
 *   - merge event-driven running state, batches, Harmony theme and lock
 *     shield notifications into tile state;
 *   - drive one DockBar (renderer + layout input + animation state) per
 *     display: events only mutate state and wake the CADisplayLink; each
 *     vblank steps the animations, runs the pure layout engine once and
 *     commits the whole layer tree in one CATransaction.
 *
 * Pointer / menu / drag handling lives in DockInteraction.swift; the
 * conversion from DockLayoutResult to DockRenderFrame lives in
 * DockRenderFrameBuilder.swift.
 */

import Foundation
import CoreGraphics
import QuartzCore
import AppKit

// MARK: - Special tile identifiers

/// Deterministic identifiers above the range used by persisted GUIDs
/// (DockPlistCodec.makeGUID never returns values >= 0xC000_0000).
enum DockSpecialID {
    static let separatorRecents: UInt32 = 0xFFFF_FFF1
    static let separatorOthers: UInt32 = 0xFFFF_FFF2
    static let trash: UInt32 = 0xFFFF_FFF3
    static let separatorTrash: UInt32 = 0xFFFF_FFF4

    static let transientAppPrefix: UInt32 = 0xE000_0000
    static let recentAppPrefix: UInt32 = 0xC000_0000
    static let minimizedWindowPrefix: UInt32 = 0xD000_0000
    static let hashMask: UInt32 = 0x0FFF_FFFF
}

// MARK: - Expanded stack state

struct OpenStackState {
    let tileID: UInt32
    var viewAs: StackView
    var entries: [StackEntry]
    var hasMore: Bool
    var hoveredEntry: Int?
    var closing: Bool = false
}

// MARK: - Per-display bar

final class DockBar {
    let display: DockDisplayDescriptor
    let renderer: DockRenderService

    var animations = DockBarAnimations()
    var visibility = DockVisibilityState()

    // Pointer / input state (display-local logical points, top-left origin).
    var pointerPt: CGPoint? = nil
    var smoothedWavePoint: CGPoint? = nil
    var pointerDirty = false
    var pointerInBar = false
    var hoveredTileID: UInt32? = nil
    var mouseIsDown = false
    var pressedTileID: UInt32? = nil
    var pressStart: CGPoint = .zero
    var pressStartTime: Double = 0
    var isDragging = false
    var dragTileID: UInt32? = nil
    var dragPoint: CGPoint = .zero
    var dropGapIndex: Int? = nil
    var stackPressedEntry: Int? = nil
    var menuOpen = false
    var activeMenuRect: CGRect? = nil
    var rtl = false

    // Shared hover label (one per display).
    var labelTileID: UInt32? = nil
    var labelText: String = ""
    var labelSize: CGSize = .zero

    // Expanded fan / grid stack.
    var stack: OpenStackState? = nil

    // Last applied state.
    var lastLayout: DockLayoutResult? = nil
    var lastReservedPx: CGRect? = nil
    var hiddenForFullscreen = false
    var treeVisible = true

    // Auto-hide scheduling.
    var pendingHide: DispatchWorkItem? = nil
    var lastEngaged = true

    init(display: DockDisplayDescriptor, renderer: DockRenderService) {
        self.display = display
        self.renderer = renderer
        self.visibility.displayIsMain = display.isMain
    }

    func cancelPendingHide() {
        pendingHide?.cancel()
        pendingHide = nil
    }
}

// MARK: - Controller

final class DockController: NSObject, NSApplicationDelegate {

    let store = DockPlistStore()
    let workspace = DockWorkspaceService.shared()
    let harmony = DockHarmonyService.shared()
    let menuService = DockMenuService.shared()
    let inputService = DockInputService()
    let ipc = DockIPCServer()
    let clock = DockFrameClock()

    var prefs = DockPreferences()
    var theme = ThemeSnapshot()
    var bars: [DockBar] = []
    var started = false

    // Persisted tiles.
    var pinnedApps: [Tile] = []
    var othersPersistent: [Tile] = []
    var recentAppPaths: [String] = []

    // Derived ordered flow (persisted + runtime tiles + separators + Trash).
    var orderedTiles: [Tile] = []
    var tileByID: [UInt32: Tile] = [:]

    // Runtime state.
    var runningApps: [DockAppInfo] = []
    var minimizedWindowsByTile: [UInt32: WindowRef] = [:]
    var trashCount = 0
    var trashNonEmpty = false

    // Async stack scan serialisation (stale completions are dropped).
    var stackRequestSerial: UInt64 = 0

    // Pending menu context.
    var pendingMenuTileID: UInt32? = nil
    var pendingMenuStackTileID: UInt32? = nil
    var pendingMenuStackEntries: [StackEntry]? = nil
    var pendingStackEntryPath: String? = nil

    // Misc caches.
    private var lastRunningPaths = Set<String>()
    private var displayNameCache: [String: String] = [:]
    private var frameGeneration: UInt64 = 0
    private var shieldLocked = false
    private var needsFrame = false
    private var lastWakeTime: Double = 0
    /// Immutable snapshot published to the badge IPC thread; rebuilt on the
    /// main thread after every applied frame so QUERY never touches live state.
    private var ipcSnapshot = DockIPCSnapshot()

    // MARK: NSApplicationDelegate

    func applicationDidFinishLaunching(_ notification: Notification) {
        start()
    }

    func applicationWillTerminate(_ notification: Notification) {
        stop()
    }

    // MARK: Lifecycle

    func start() {
        guard !started else { return }
        started = true

        loadState()
        startThemeObservation()

        workspace.onChange = { [weak self] in self?.handleWorkspaceChanged() }
        workspace.onShieldStateChanged = { [weak self] locked in self?.handleShieldChanged(locked: locked) }
        shieldLocked = workspace.isScreenLocked() || DockHost.isShieldActive()

        clock.onFrame = { [weak self] now, dt in self?.handleFrame(now: now, dt: dt) }

        buildBars()

        // Badge IPC (com.apple.dock.server).
        ipc.onBadgesChanged = { [weak self] dict in self?.handleBadgesChanged(dict) }
        ipcSnapshot = makeIPCSnapshot()
        ipc.snapshotProvider = { [weak self] in
            guard let self = self else { return DockIPCSnapshot() }
            return self.ipcSnapshot
        }
        _ = ipc.start()
        badges = ipc.allBadges()

        // Input: events only mutate state and wake the display link.
        inputService.handler = { [weak self] event in self?.handleInput(event) }
        inputService.start()

        // Event-driven running-app snapshot.
        workspace.start()
        refreshRunningApps(initial: true)
        refreshTrashState()
        rebuildTiles()
        refreshFullscreenState()

        for bar in bars {
            bar.visibility.setScreenLocked(shieldLocked)
            refreshPointer(bar, now: clockNow())
            updateAutoHide(bar, now: clockNow())
        }
        wake()
    }

    func stop() {
        guard started else { return }
        started = false
        clock.onFrame = nil
        clock.pause()
        for bar in bars {
            bar.cancelPendingHide()
            bar.renderer.onIconReady = nil
            bar.renderer.onLabelReady = nil
            bar.renderer.onGeometryChanged = nil
            bar.renderer.stop()
        }
        bars.removeAll()
        inputService.stop()
        inputService.handler = nil
        ipc.stop()
        ipc.onBadgesChanged = nil
        ipc.snapshotProvider = nil
        workspace.stop()
        workspace.onChange = nil
        workspace.onShieldStateChanged = nil
        harmony.stopObserving()
    }

    private func loadState() {
        store.loadIntoMemory()
        prefs = store.loadPreferences()
        let loaded = store.loadTiles()
        pinnedApps = loaded.apps
        othersPersistent = loaded.others
        recentAppPaths = loaded.recents.compactMap { $0.filePath }
        if pinnedApps.isEmpty && othersPersistent.isEmpty {
            let seed = DockSeed.makeDefaultTiles()
            pinnedApps = seed.apps
            othersPersistent = seed.others
            save()
        }
        _ = prefs.modCount
    }

    private func startThemeObservation() {
        let cTheme = harmony.currentTheme()
        theme = ThemeSnapshot(cTheme: cTheme, generation: harmony.themeGeneration())
        _ = harmony.startObserving { [weak self] in self?.handleThemeChanged() }
        let latest = harmony.currentTheme()
        theme = ThemeSnapshot(cTheme: latest, generation: harmony.themeGeneration())
    }

    private func buildBars() {
        let displays = DockHost.displays()
        for display in displays {
            let sizePx = DockSize(width: display.pixelWidth, height: display.pixelHeight)
            let renderer = DockRenderService(displayID: display.displayID, sizePx: sizePx,
                                             backingScale: display.scale)
            renderer.onIconReady = { [weak self] in self?.wake() }
            renderer.onLabelReady = { [weak self] in self?.handleLabelReady() }
            renderer.onGeometryChanged = { [weak self] in self?.handleGeometryChanged() }
            var cTheme = harmony.currentTheme()
            renderer.setThemeSnapshot(&cTheme)
            guard renderer.start() else {
                continue
            }
            let bar = DockBar(display: display, renderer: renderer)
            bar.visibility.displayIsMain = display.isMain
            bar.visibility.setScreenLocked(shieldLocked)
            bars.append(bar)
        }
    }

    // MARK: Frame loop

    private func handleFrame(now: Double, dt: Double) {
        guard started else { return }
        var active = false
        for bar in bars {
            if bar.pointerDirty {
                bar.pointerDirty = false
                if bar.isDragging, let pt = bar.pointerPt {
                    updateDrag(bar, pt: pt)
                } else {
                    refreshPointer(bar, now: now)
                }
            }
            if bar.animations.step(now: now, dt: dt) { active = true }
            // Smoothly glide the magnification wave center toward the live pointer
            // while inside the bar; hold the last position while ramping down on exit.
            if bar.pointerInBar, !bar.isDragging, let target = bar.pointerPt {
                if theme.reduceMotion || bar.smoothedWavePoint == nil ||
                   bar.animations.magnification.value < 0.01 {
                    bar.smoothedWavePoint = target
                } else if var cur = bar.smoothedWavePoint {
                    let dx = target.x - cur.x
                    let dy = target.y - cur.y
                    if dx * dx + dy * dy <= 0.0225 { // <= 0.15 pt
                        bar.smoothedWavePoint = target
                    } else {
                        let stepDt = max(dt, 1.0 / 240.0)
                        let alpha = CGFloat(1.0 - exp(-stepDt / 0.022))
                        cur.x += dx * alpha
                        cur.y += dy * alpha
                        bar.smoothedWavePoint = cur
                        active = true
                    }
                }
            } else if bar.animations.magnification.value <= 0.0005 {
                bar.smoothedWavePoint = nil
            }
            cleanupAfterStep(bar, now: now)
        }
        if active || needsFrame {
            needsFrame = false
            for bar in bars {
                applyFrame(bar, now: now)
            }
        }
        if !active && !needsFrame && (now - lastWakeTime) >= 0.12 {
            clock.pause()
        }
    }

    private func cleanupAfterStep(_ bar: DockBar, now: Double) {
        // Shared label: drop the text only after it faded out completely.
        if bar.labelTileID != nil, bar.hoveredTileID == nil,
           !bar.animations.labelBlend.active, bar.animations.labelBlend.value <= 0.001 {
            bar.labelTileID = nil
            bar.labelText = ""
            bar.labelSize = .zero
        }
        // Closing stack: release its entries once the reveal reached zero.
        if let stack = bar.stack, stack.closing,
           !bar.animations.stackReveal.active || bar.animations.stackReveal.value <= 0.001 {
            bar.stack = nil
            bar.stackPressedEntry = nil
            bar.animations.stackReveal.snap(to: 0)
        }
    }

    func wake() {
        needsFrame = true
        lastWakeTime = clockNow()
        clock.wake()
    }

    func clockNow() -> Double {
        DockFrameClock.now()
    }

    /// Step the animations, run layout once and commit the tree.
    func applyFrame(_ bar: DockBar, now: Double) {
        let input = makeInput(for: bar, now: now)
        let layout = DockLayoutEngine.layout(input)
        bar.lastLayout = layout

        // Reserve screen space only when the rounded pixel rect changed.
        let scale = CGFloat(max(1.0, bar.display.scale))
        var reservedPx = CGRect.zero
        if !layout.reservedRect.isEmpty {
            reservedPx = CGRect(x: (layout.reservedRect.minX * scale).rounded(.down),
                                y: (layout.reservedRect.minY * scale).rounded(.down),
                                width: (layout.reservedRect.width * scale).rounded(.up),
                                height: (layout.reservedRect.height * scale).rounded(.up))
        }
        if bar.lastReservedPx == nil || bar.lastReservedPx! != reservedPx {
            bar.lastReservedPx = reservedPx
            bar.renderer.setReservedRectPx(
                DockRect(x: Double(reservedPx.origin.x), y: Double(reservedPx.origin.y),
                         width: Double(reservedPx.size.width), height: Double(reservedPx.size.height)),
                orientation: prefs.orientation.rawValue)
        }

        let shown = isBarVisible(bar)
        if bar.treeVisible != shown {
            bar.treeVisible = shown
            bar.renderer.setTreeVisible(shown)
        }

        commitFrame(bar, layout: layout, shown: shown, scale: scale)
        if bar === mainBar {
            ipcSnapshot = makeIPCSnapshot()
        }
    }

    func isBarVisible(_ bar: DockBar) -> Bool {
        !bar.hiddenForFullscreen && bar.animations.autoHide.value > 0.0005 && !shieldLocked
    }

    /// Build the renderer input for this bar from current state.
    func makeInput(for bar: DockBar, now: Double) -> DockLayoutInput {
        var input = DockLayoutInput()
        input.displaySize = CGSize(width: bar.display.widthPt(), height: bar.display.heightPt())
        input.orientation = prefs.orientation
        input.preferences = prefs
        input.theme = theme
        input.rtl = bar.rtl
        input.menubarHeight = CGFloat(bar.display.menuBarHeightPx / max(1.0, bar.display.scale))
        input.tiles = orderedTiles
        input.magnificationFactor = CGFloat(bar.animations.magnification.value)
        if !bar.isDragging, bar.stack == nil, let wp = bar.smoothedWavePoint {
            input.pointer = wp
        } else {
            input.pointer = bar.pointerPt
        }
        input.pointerInBar = bar.pointerInBar
        input.autoHideReveal = CGFloat(bar.animations.autoHide.value)
        input.hiddenForFullscreen = bar.hiddenForFullscreen
        input.pressScales = bar.animations.pressScaleMap()
        input.bounceOffsets = bar.animations.bounceOffsets(at: now)
        if bar.labelTileID != nil, !bar.labelText.isEmpty,
           bar.labelSize.width > 1, bar.labelSize.height > 1,
           bar.animations.labelBlend.value > 0.0005 {
            input.labelText = bar.labelText
            input.labelSize = bar.labelSize
            input.labelOpacity = CGFloat(bar.animations.labelBlend.value)
            input.labelAnchorTileID = bar.labelTileID
        }
        input.isDragging = bar.isDragging
        input.draggedTileID = bar.dragTileID
        input.draggingPoint = bar.dragPoint
        input.dropGapIndex = bar.dropGapIndex
        if let stack = bar.stack {
            input.stack = StackLayoutRequest(tileID: stack.tileID, viewAs: stack.viewAs,
                                             entries: stack.entries,
                                             reveal: CGFloat(bar.animations.stackReveal.value),
                                             hoveredEntry: stack.hoveredEntry)
        }
        return input
    }

    func nextGeneration() -> UInt64 {
        frameGeneration &+= 1
        return frameGeneration
    }

    // MARK: Tiles

    static func stableHash(_ string: String) -> UInt32 {
        var h: UInt32 = 2_166_136_261
        for b in string.utf8 {
            h ^= UInt32(b)
            h = h &* 16_777_619
        }
        return h
    }

    func transientAppID(path: String) -> UInt32 {
        DockSpecialID.transientAppPrefix | (Self.stableHash(path) & DockSpecialID.hashMask)
    }

    func recentAppID(path: String) -> UInt32 {
        DockSpecialID.recentAppPrefix | (Self.stableHash(path) & DockSpecialID.hashMask)
    }

    func minimizedWindowID(wid: UInt32) -> UInt32 {
        DockSpecialID.minimizedWindowPrefix | (wid & DockSpecialID.hashMask)
    }

    private func separatorTile(id: UInt32, section: TileSection, title: String = "") -> Tile {
        var t = Tile(id: id, kind: .separator, section: section, title: title)
        t.isPersistent = false
        return t
    }

    func appDisplayName(forPath path: String) -> String {
        if let cached = displayNameCache[path] { return cached }
        var name = ""
        let url = URL(fileURLWithPath: path)
        if let info = NSDictionary(contentsOf: url.appendingPathComponent("Contents/Info.plist")) as? [String: Any] {
            if let n = info["CFBundleDisplayName"] as? String, !n.isEmpty { name = n }
            else if let n = info["CFBundleName"] as? String, !n.isEmpty { name = n }
        }
        if name.isEmpty { name = url.deletingPathExtension().lastPathComponent }
        displayNameCache[path] = name
        return name
    }

    private func badge(for tile: Tile) -> String? {
        guard tile.kind == .application || tile.kind == .file else { return nil }
        if let b = ipc.badge(forBundleIdentifier: tile.bundleIdentifier, name: tile.title), !b.isEmpty {
            return b
        }
        if let bid = tile.bundleIdentifier, !bid.isEmpty,
           let b = ipc.badge(forBundleIdentifier: bid, name: nil), !b.isEmpty {
            return b
        }
        return nil
    }

    private func windowRefs(_ app: DockAppInfo) -> [WindowRef] {
        var out: [WindowRef] = []
        for w in app.windows {
            out.append(WindowRef(wid: w.wid, title: w.title, minimized: w.minimized,
                                 focused: w.focused, pid: app.pid))
        }
        return out
    }

    func runningState(forTile tile: Tile) -> RunningState? {
        guard tile.isAppLike else { return nil }
        var pids: [Int32] = []
        var wins: [WindowRef] = []
        var focused = false
        let tilePath = tile.filePath
        let tileBundle = tile.bundleIdentifier ?? ""
        let tileName = tile.title.lowercased()
        for app in runningApps {
            var matches = false
            if let p = tilePath, !p.isEmpty, !app.bundlePath.isEmpty {
                if p == app.bundlePath { matches = true }
                else if (p as NSString).resolvingSymlinksInPath == (app.bundlePath as NSString).resolvingSymlinksInPath {
                    matches = true
                }
            }
            if !matches, !tileBundle.isEmpty, !app.bundleIdentifier.isEmpty,
               app.bundleIdentifier == tileBundle {
                matches = true
            }
            if !matches, tile.kind == .application, tileBundle.isEmpty,
               app.name.lowercased() == tileName {
                matches = true
            }
            if matches {
                pids.append(app.pid)
                wins.append(contentsOf: windowRefs(app))
                if app.focused { focused = true }
            }
        }
        guard !pids.isEmpty else { return nil }
        return RunningState(pids: pids, windows: wins, focused: focused)
    }

    func appInfo(forTile tile: Tile) -> DockAppInfo? {
        let tileBundle = tile.bundleIdentifier ?? ""
        let tilePath = tile.filePath
        for app in runningApps {
            if let p = tilePath, !p.isEmpty, p == app.bundlePath { return app }
            if !tileBundle.isEmpty, app.bundleIdentifier == tileBundle { return app }
            if tile.kind == .application, tileBundle.isEmpty, tilePath == nil,
               app.name.lowercased() == tile.title.lowercased() { return app }
        }
        return nil
    }

    func refreshTrashState() {
        trashCount = Int(DockFileService.trashItemCount())
        trashNonEmpty = trashCount > 0
    }

    /// Rebuild `orderedTiles` from persisted lists + runtime state.
    func rebuildTiles() {
        var apps: [Tile] = []
        var matchedPids = Set<Int32>()
        var seenPaths = Set<String>()

        for var t in pinnedApps {
            t.running = runningState(forTile: t)
            if let rs = t.running {
                for p in rs.pids { matchedPids.insert(p) }
            }
            t.badge = badge(for: t)
            t.isPersistent = true
            t.isRecentApp = false
            t.section = .applications
            if let p = t.filePath { seenPaths.insert(p) }
            apps.append(t)
        }

        // Running applications that are not pinned: transient tiles.
        for app in runningApps {
            if matchedPids.contains(app.pid) { continue }
            if !app.bundlePath.isEmpty && seenPaths.contains(app.bundlePath) { continue }
            let key = app.bundlePath.isEmpty ? app.bundleIdentifier : app.bundlePath
            var t = Tile(id: transientAppID(path: key), kind: .application, section: .applications,
                         title: app.name,
                         url: app.bundlePath.isEmpty ? nil : URL(fileURLWithPath: app.bundlePath),
                         bundleIdentifier: app.bundleIdentifier)
            t.isPersistent = false
            t.running = RunningState(pids: [app.pid], windows: windowRefs(app), focused: app.focused)
            t.badge = badge(for: t)
            if !app.bundlePath.isEmpty { seenPaths.insert(app.bundlePath) }
            apps.append(t)
        }

        // Recent applications (MRU, excluding pinned and currently running).
        var recentsTiles: [Tile] = []
        if prefs.showRecents, prefs.showRecentCount > 0 {
            let limit = prefs.showRecentCount
            let runningPaths = Set(runningApps.map { $0.bundlePath })
            var seenRecent = Set<String>()
            for path in recentAppPaths {
                if recentsTiles.count >= limit { break }
                if seenPaths.contains(path) || runningPaths.contains(path) { continue }
                if !seenRecent.insert(path).inserted { continue }
                if !FileManager.default.fileExists(atPath: path) { continue }
                var t = Tile(id: recentAppID(path: path), kind: .application, section: .recents,
                             title: appDisplayName(forPath: path), url: URL(fileURLWithPath: path))
                t.isRecentApp = true
                t.fileType = DockPlistCodec.fileTypeRecentApp
                recentsTiles.append(t)
            }
        }

        // Minimized windows (newest app first), then persistent others.
        var windowTiles: [Tile] = []
        var windowMap: [UInt32: WindowRef] = [:]
        for app in runningApps {
            for w in app.windows where w.minimized {
                let id = minimizedWindowID(wid: w.wid)
                if windowMap[id] != nil { continue }
                var t = Tile(id: id, kind: .minimizedWindow, section: .others,
                             title: w.title.isEmpty ? app.name : w.title,
                             url: app.bundlePath.isEmpty ? nil : URL(fileURLWithPath: app.bundlePath),
                             bundleIdentifier: app.bundleIdentifier)
                t.isPersistent = false
                windowTiles.append(t)
                windowMap[id] = WindowRef(wid: w.wid, title: w.title, minimized: true,
                                          focused: false, pid: app.pid)
            }
        }
        minimizedWindowsByTile = windowMap

        var othersTiles: [Tile] = []
        for var t in othersPersistent {
            t.badge = badge(for: t)
            t.isPersistent = true
            t.section = .others
            othersTiles.append(t)
        }

        var trash = Tile(id: DockSpecialID.trash, kind: .trash, section: .special, title: "Trash",
                         url: URL(fileURLWithPath: DockFileService.trashDirectoryPath()))
        trash.isPersistent = false
        trash.trashIsFull = trashNonEmpty
        trash.badge = nil

        var ordered: [Tile] = apps
        if !recentsTiles.isEmpty {
            ordered.append(separatorTile(id: DockSpecialID.separatorRecents, section: .recents))
            ordered.append(contentsOf: recentsTiles)
        }
        let rightSide = windowTiles + othersTiles
        if !rightSide.isEmpty {
            ordered.append(separatorTile(id: DockSpecialID.separatorOthers, section: .others))
            ordered.append(contentsOf: rightSide)
        }
        ordered.append(separatorTile(id: DockSpecialID.separatorTrash, section: .special))
        ordered.append(trash)

        orderedTiles = ordered
        var map: [UInt32: Tile] = [:]
        for t in ordered { map[t.id] = t }
        tileByID = map
        prepareLabelsForTiles()
    }

    // MARK: Persistence

    func recentTilesForSave() -> [Tile] {
        var out: [Tile] = []
        for path in recentAppPaths {
            var t = Tile(id: recentAppID(path: path), kind: .application, section: .recents,
                         title: appDisplayName(forPath: path), url: URL(fileURLWithPath: path))
            t.isRecentApp = true
            t.fileType = DockPlistCodec.fileTypeRecentApp
            out.append(t)
        }
        return out
    }

    func save() {
        _ = store.save(preferences: prefs, apps: pinnedApps, others: othersPersistent,
                       recents: recentTilesForSave())
    }

    // MARK: Event-driven state refreshes

    func handleThemeChanged() {
        guard started else { return }
        let old = theme
        var cTheme = harmony.currentTheme()
        let new = ThemeSnapshot(cTheme: cTheme, generation: harmony.themeGeneration())
        theme = new
        if old.family != new.family || old.dark != new.dark || old.accent != new.accent ||
            old.classic != new.classic || old.highContrast != new.highContrast {
            // Icon art (Harmony family, procedural fallback colours) is keyed
            // by theme family only, so any art-affecting change drops the cache.
            DockHost.invalidateIconTextures()
        }
        let now = clockNow()
        for bar in bars {
            bar.renderer.setThemeSnapshot(&cTheme)
            if !bar.labelText.isEmpty {
                bar.labelSize = .zero
            }
            applyFrame(bar, now: now)
        }
        prepareLabelsForTiles()
        wake()
    }

    func handleGeometryChanged() {
        guard started else { return }
        // Display geometry / scale changed: rebuild the per-display bars so
        // the fixed windows match the new display size, then re-apply state.
        let oldBars = bars
        bars = []
        for bar in oldBars {
            bar.cancelPendingHide()
            bar.renderer.onIconReady = nil
            bar.renderer.onLabelReady = nil
            bar.renderer.onGeometryChanged = nil
            bar.renderer.stop()
        }
        buildBars()
        prepareLabelsForTiles()
        for bar in bars {
            bar.visibility.setScreenLocked(shieldLocked)
            refreshPointer(bar, now: clockNow())
            updateAutoHide(bar, now: clockNow())
        }
        wake()
    }

    func handleShieldChanged(locked: Bool) {
        shieldLocked = locked
        for bar in bars {
            bar.visibility.setScreenLocked(locked)
            updateAutoHide(bar, now: clockNow())
        }
        wake()
    }

    func handleWorkspaceChanged() {
        guard started else { return }
        refreshRunningApps(initial: false)
        refreshFullscreenState()
        rebuildTiles()
        let now = clockNow()
        for bar in bars {
            refreshPointer(bar, now: now)
            updateAutoHide(bar, now: now)
        }
        wake()
    }

    func refreshRunningApps(initial: Bool) {
        let apps = workspace.runningApps()
        runningApps = apps

        var changed = false
        var runningPaths = Set<String>()
        for app in apps where !app.bundlePath.isEmpty { runningPaths.insert(app.bundlePath) }

        if let front = apps.first(where: { $0.focused && !$0.bundlePath.isEmpty }) {
            if recentAppPaths.first != front.bundlePath {
                recentAppPaths.removeAll { $0 == front.bundlePath }
                recentAppPaths.insert(front.bundlePath, at: 0)
                changed = true
            }
        }
        if !initial {
            // Apps that just appeared in the running list go to the front.
            for app in apps where !app.bundlePath.isEmpty {
                if !lastRunningPaths.contains(app.bundlePath) {
                    if recentAppPaths.first != app.bundlePath {
                        recentAppPaths.removeAll { $0 == app.bundlePath }
                        recentAppPaths.insert(app.bundlePath, at: 0)
                        changed = true
                    }
                }
            }
        }
        lastRunningPaths = runningPaths

        let before = recentAppPaths.count
        recentAppPaths.removeAll { !FileManager.default.fileExists(atPath: $0) }
        if recentAppPaths.count != before { changed = true }
        if recentAppPaths.count > 12 {
            recentAppPaths = Array(recentAppPaths.prefix(12))
            changed = true
        }
        if changed { save() }
    }

    /// Full-screen heuristic: the focused normal-level window covers the
    /// whole display (EdenOS has no Spaces / Mission Control query yet).
    func refreshFullscreenState() {
        guard !bars.isEmpty else { return }
        let myPid = Int32(ProcessInfo.processInfo.processIdentifier)
        let windows = workspace.allWindows()
        for bar in bars {
            let d = bar.display
            var full = false
            for w in windows {
                if w.pid == myPid { continue }
                if !w.onscreen || w.minimized || !w.titled { continue }
                if w.level > 0 { continue }
                let coversX = w.x <= d.originXPx + 1.0 && (w.x + w.width) >= d.originXPx + d.pixelWidth - 1.0
                let coversY = w.y <= d.originYPx + 1.0 && (w.y + w.height) >= d.originYPx + d.pixelHeight - 1.0
                if coversX && coversY && w.focused {
                    full = true
                    break
                }
            }
            bar.visibility.setUIModeFullscreen(full)
            bar.visibility.displayIsMain = d.isMain
            if !full {
                bar.visibility.setShowOverride(DockVisibilityPolicy.overridePointerEdge, false)
            }
        }
    }

    var badges: [String: String] = [:]

    func handleBadgesChanged(_ badges: [String: String]) {
        self.badges = badges
        rebuildTiles()
        wake()
    }

    // MARK: Labels

    /// Schedule background preparation of label sizes and surfaces for all
    /// current tiles (and any active hovered label).
    func prepareLabelsForTiles() {
        var titles: [String] = []
        var seen = Set<String>()
        for tile in orderedTiles where tile.kind.isIconTile {
            let t = tile.displayTitle
            if !t.isEmpty && seen.insert(t).inserted {
                titles.append(t)
            }
        }
        for bar in bars where !bar.labelText.isEmpty {
            if seen.insert(bar.labelText).inserted {
                titles.append(bar.labelText)
            }
        }
        guard !titles.isEmpty else { return }
        for bar in bars {
            bar.renderer.prepareLabels(forTitles: titles)
        }
    }

    /// Invoked on the main queue when a background-prepared label becomes
    /// available; updates any hovered bar waiting on that label without
    /// blocking input.
    func handleLabelReady() {
        guard started else { return }
        var needsWake = false
        for bar in bars {
            guard bar.labelTileID != nil, !bar.labelText.isEmpty else { continue }
            var sz = DockSize(width: 0, height: 0)
            if bar.renderer.cachedLabelSizePt(&sz, forTitle: bar.labelText) {
                let next = CGSize(width: CGFloat(sz.width), height: CGFloat(sz.height))
                if abs(bar.labelSize.width - next.width) > 0.5 ||
                   abs(bar.labelSize.height - next.height) > 0.5 {
                    bar.labelSize = next
                }
                needsWake = true
            }
        }
        if needsWake {
            wake()
        }
    }

    // MARK: IPC snapshot

    func makeIPCSnapshot() -> DockIPCSnapshot {
        let snap = DockIPCSnapshot()
        guard let bar = bars.first else {
            snap.tiles = []
            return snap
        }
        let layout = bar.lastLayout
        let scale = max(1.0, bar.display.scale)
        if let r = layout?.reservedRect {
            snap.dockX = Int32((r.minX * scale).rounded())
            snap.dockY = Int32((r.minY * scale).rounded())
            snap.dockW = Int32((r.width * scale).rounded())
            snap.dockH = Int32((r.height * scale).rounded())
        }
        var out: [DockIPCTileSnapshot] = []
        if let layout = layout {
            for tl in layout.tiles {
                if out.count >= 16 { break }
                guard let tile = tileByID[tl.id] else { continue }
                let item = DockIPCTileSnapshot()
                item.name = tile.title
                item.badge = tile.badge ?? ""
                item.centerXPx = Int32((tl.center.x * scale).rounded())
                item.centerYPx = Int32((tl.center.y * scale).rounded())
                item.running = tile.isRunning ? 1 : 0
                item.minimized = (tile.kind == .minimizedWindow) ? 1 : 0
                out.append(item)
            }
        }
        snap.tiles = out
        return snap
    }
}

// MARK: - C string helper

/// Copy a Swift string into a fixed-size C char tuple field of an imported
/// C struct, NUL-terminated and truncated to the field size.
@inline(__always)
func setCString<T>(_ field: inout T, _ string: String) {
    withUnsafeMutableBytes(of: &field) { raw in
        let count = raw.count
        guard count > 0 else { return }
        for i in 0..<count { raw[i] = 0 }
        let bytes = Array(string.utf8)
        let n = min(bytes.count, count - 1)
        for i in 0..<n { raw[i] = bytes[i] }
    }
}
