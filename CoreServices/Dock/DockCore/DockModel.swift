/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockModel.swift -- DockCore tile model.
 *
 * A Tile is persistent data (GUID, kind, section, URL, bundle id, folder
 * options) plus runtime state derived from events (running processes, windows,
 * badge, progress, Trash fullness).  Nothing in this file performs I/O.
 */

import Foundation
import CoreGraphics

// MARK: - Kind / section / options

public enum TileKind: Int32, CaseIterable {
    case application = 0
    case folder = 1
    case file = 2
    case url = 3
    case minimizedWindow = 4
    case trash = 5
    case separator = 6
    case spacer = 7
    case flexSpacer = 8
    case smallSpacer = 9
    case unknown = 10

    /// True for tiles that occupy a narrow, non-icon slot.
    public var isSeparatorLike: Bool {
        self == .separator
    }

    public var isSpacerLike: Bool {
        self == .spacer || self == .flexSpacer || self == .smallSpacer
    }

    /// True for tiles that draw an icon texture and can be hovered/clicked.
    public var isIconTile: Bool {
        switch self {
        case .application, .folder, .file, .url, .minimizedWindow, .trash:
            return true
        default:
            return false
        }
    }

    public var isFolderTile: Bool {
        self == .folder
    }

    /// Tiles that can be picked up and reordered between sections.
    public var isDraggable: Bool {
        switch self {
        case .application, .folder, .file, .url:
            return true
        default:
            return false
        }
    }

    /// Tiles that belong to the persistent-others array in the plist.
    public var livesInPersistentOthers: Bool {
        switch self {
        case .folder, .file, .url, .spacer, .flexSpacer, .smallSpacer:
            return true
        default:
            return false
        }
    }
}

public enum TileSection: Int, CaseIterable {
    case applications = 0
    case recents = 1
    case others = 2
    case special = 3
}

public enum DockOrientation: Int32, CaseIterable {
    case bottom = 0
    case left = 1
    case right = 2

    public var isVertical: Bool { self != .bottom }

    public init(rawValue value: Int) {
        switch value {
        case 1: self = .left
        case 2: self = .right
        default: self = .bottom
        }
    }

    public var plistValue: String {
        switch self {
        case .bottom: return "bottom"
        case .left: return "left"
        case .right: return "right"
        }
    }

    public init(plistValue: String) {
        switch plistValue.lowercased() {
        case "left": self = .left
        case "right": self = .right
        default: self = .bottom
        }
    }
}

/// Folder stack view values for the plist `showas` key.
public enum StackView: UInt8, CaseIterable {
    case automatic = 0
    case fan = 1
    case grid = 2
    case list = 3
}

/// `displayas` values.
public enum StackDisplay: Int, CaseIterable {
    case stack = 0
    case folder = 1
}

/// `arrangement` values: 1 name, 2 date added, 3 date modified, 4 date created, 5 kind.
public enum StackArrangement: Int, CaseIterable {
    case name = 1
    case dateAdded = 2
    case dateModified = 3
    case dateCreated = 4
    case kind = 5

    public var scannerValue: Int { rawValue }
}

public struct StackOptions: Equatable {
    public var viewAs: StackView = .automatic
    public var displayAs: StackDisplay = .stack
    public var arrangement: StackArrangement = .name
    public var preferredItemSize: Int = -1

    public init() {}

    public init(viewAs: StackView, displayAs: StackDisplay, arrangement: StackArrangement,
                preferredItemSize: Int) {
        self.viewAs = viewAs
        self.displayAs = displayAs
        self.arrangement = arrangement
        self.preferredItemSize = preferredItemSize
    }
}

// MARK: - Runtime state

/// A live window owned by an application.  Comes from DockWorkspaceService's
/// event-driven window-list snapshot.
public struct WindowRef: Equatable {
    public var wid: UInt32
    public var title: String
    public var minimized: Bool
    public var focused: Bool
    public var pid: Int32

    public init(wid: UInt32, title: String, minimized: Bool, focused: Bool, pid: Int32) {
        self.wid = wid
        self.title = title
        self.minimized = minimized
        self.focused = focused
        self.pid = pid
    }
}

/// Running-process overlay merged into a tile: live processes, their windows
/// and focus state.
public struct RunningState: Equatable {
    public var pids: [Int32] = []
    public var windows: [WindowRef] = []
    public var focused: Bool = false

    public init(pids: [Int32] = [], windows: [WindowRef] = [], focused: Bool = false) {
        self.pids = pids
        self.windows = windows
        self.focused = focused
    }

    public var primaryPid: Int32? { pids.first }
    public var hasVisibleWindow: Bool { windows.contains { !$0.minimized } }
    public var minimizedWindows: [WindowRef] { windows.filter { $0.minimized } }
}

// MARK: - Tile

/// One entry of the ordered Dock tile list.
public struct Tile: Identifiable, Equatable {
    /// 32-bit Dock GUID (tile GUID in com.apple.dock.plist).
    public var id: UInt32
    public var kind: TileKind
    public var section: TileSection

    // Identity / label
    public var title: String
    public var url: URL?
    public var bundleIdentifier: String?
    /// Dock `file-type` hint (41 for apps, 2 for directories, 1 for recent apps).
    public var fileType: Int?
    public var isStatic: Bool = true
    public var isBeta: Bool = false
    public var hasDockExtra: Bool = false

    // Folder / stack options
    public var stack: StackOptions = StackOptions()

    // Persistence origin
    public var isPersistent: Bool = false
    public var isRecentApp: Bool = false

    // Runtime state (never persisted)
    public var running: RunningState?
    public var badge: String?
    public var progress: Double?
    public var trashIsFull: Bool = false
    /// Insertion gap shown while dragging another tile over this position.
    public var isDropGap: Bool = false

    public init(id: UInt32, kind: TileKind, section: TileSection, title: String,
                url: URL? = nil, bundleIdentifier: String? = nil) {
        self.id = id
        self.kind = kind
        self.section = section
        self.title = title
        self.url = url
        self.bundleIdentifier = bundleIdentifier
    }

    // MARK: Derived state used by layout, menus and renderer input

    /// File tiles with a bundle id can act as their own running process
    /// (DOCKFileTile -actingAsProcess:), so they show the running dot too.
    public var isAppLike: Bool {
        kind == .application || (kind == .file && bundleIdentifier != nil)
    }

    public var isRunning: Bool {
        isAppLike && running != nil
    }

    public var isFrontmost: Bool {
        isAppLike && (running?.focused ?? false)
    }

    public var showsIndicator: Bool {
        isRunning
    }

    public var displayTitle: String {
        let trimmed = title.trimmingCharacters(in: .whitespacesAndNewlines)
        return trimmed.isEmpty ? "Untitled" : trimmed
    }

    /// Relative sizes of spacer tiles at rest (DOCKSpacerTile updateSpacerUnits).
    public var spacerWidth: Double {
        switch kind {
        case .smallSpacer: return 8
        case .spacer, .flexSpacer: return 32
        default: return 0
        }
    }

    /// Path of the item on disk, if any.
    public var filePath: String? {
        guard let url = url, url.isFileURL else { return nil }
        return url.path
    }

    /// Maps the tile to a first-party Harmony icon identifier.  First-party
    /// apps have original Harmony artwork in CoreUI (CUICopyHarmonyAppIcon);
    /// everything else is resolved through LaunchServices/NSWorkspace.
    public var harmonyIconIdentifier: String {
        HarmonyIconIdentifier.identifier(title: title, bundleIdentifier: bundleIdentifier,
                                         path: filePath)
    }
}

/// Shared name/bundle/path → Harmony artwork identifier matching.  Used for
/// tiles and for folder-stack entries (which have no Tile).
public enum HarmonyIconIdentifier {
    public static func identifier(title: String, bundleIdentifier: String?, path: String? = nil) -> String {
        let n = title.lowercased()
        let b = (bundleIdentifier ?? "").lowercased()
        let p = (path ?? "").lowercased()
        if n.contains("atlas") || n.contains("filer") || n.contains("finder") ||
            p.contains("/atlas.app") || p.contains("/finder.app") || b.contains("finder") {
            return "atlas"
        }
        if n.contains("settings") || n.contains("preferences") || p.contains("system settings") ||
            b.contains("preferences") || b.contains("systemsettings") {
            return "settings"
        }
        if n.contains("alacritty") || n.contains("terminal") ||
            p.contains("alacritty") || p.contains("terminal") || b.contains("terminal") {
            return "terminal"
        }
        if n.contains("console") || p.contains("console") || b.contains("console") {
            return "console"
        }
        if n.contains("beacon") || n.contains("browser") || p.contains("beacon") {
            return "beacon"
        }
        if n.contains("pulse") || n.contains("monitor") || n.contains("activity") || p.contains("pulse") {
            return "pulse"
        }
        if n.contains("disk utility") || n.contains("disk-utility") || p.contains("disk utility") {
            return "disk-utility"
        }
        if n.contains("system information") || b.contains("systeminformation") ||
            p.contains("system information") {
            return "system-information"
        }
        if n.contains("installer") || p.contains("installer.app") {
            return "installer"
        }
        if n == "eden" || n == "edenos" || b == "org.edenos.eden" {
            return "eden-leaf"
        }
        return ""
    }
}

// MARK: - Icon request description (Swift side)

/// Describes the texture a tile needs.  Converted to DockRenderTile's
/// icon* fields (and IconRequest for cache-key purposes) at the render boundary.
public struct IconSpec: Equatable {
    public var source: Int32
    public var family: Int32
    public var flags: Int32
    public var pointSize: Double
    public var path: String
    public var harmonyId: String
    public var bundleID: String

    public init(source: Int32 = 0, family: Int32 = 0, flags: Int32 = 0, pointSize: Double = 128,
                path: String = "", harmonyId: String = "", bundleID: String = "") {
        self.source = source
        self.family = family
        self.flags = flags
        self.pointSize = pointSize
        self.path = path
        self.harmonyId = harmonyId
        self.bundleID = bundleID
    }
}

extension Tile {
    /// Icon source constant matching DOCK_ICON_SOURCE_* in DockTypes.h.
    public var iconSource: Int32 {
        switch kind {
        case .application: return Int32(DOCK_ICON_SOURCE_APPLICATION)
        case .folder: return Int32(DOCK_ICON_SOURCE_FOLDER)
        case .file: return Int32(DOCK_ICON_SOURCE_FILE)
        case .url: return Int32(DOCK_ICON_SOURCE_URL)
        case .trash: return Int32(DOCK_ICON_SOURCE_TRASH)
        case .minimizedWindow: return Int32(DOCK_ICON_SOURCE_MINIMIZED_WINDOW)
        default: return Int32(DOCK_ICON_SOURCE_GENERIC)
        }
    }

    public func iconSpec(family: Int32, maxPointSize: Double) -> IconSpec {
        var flags: Int32 = 0
        if kind == .trash && trashIsFull {
            flags |= Int32(DOCK_ICON_FLAG_TRASH_FULL)
        }
        var path = filePath ?? ""
        if path.count >= Int(DOCK_MAX_PATH_CHARS) {
            path = String(path.prefix(Int(DOCK_MAX_PATH_CHARS) - 1))
        }
        let harmony = (kind == .application || kind == .file) ? harmonyIconIdentifier : ""
        return IconSpec(source: iconSource, family: family, flags: flags, pointSize: maxPointSize,
                        path: path, harmonyId: harmony, bundleID: bundleIdentifier ?? "")
    }
}

// MARK: - Menu model (shared by DockCore and DockMenuService)

public struct MenuEntry: Equatable {
    public var title: String
    public var command: Int
    public var isSeparator: Bool
    public var isChecked: Bool
    public var isEnabled: Bool
    public var keyEquivalent: String
    public var submenu: [MenuEntry]

    public init(title: String, command: Int, isSeparator: Bool = false, isChecked: Bool = false,
                isEnabled: Bool = true, keyEquivalent: String = "", submenu: [MenuEntry] = []) {
        self.title = title
        self.command = command
        self.isSeparator = isSeparator
        self.isChecked = isChecked
        self.isEnabled = isEnabled
        self.keyEquivalent = keyEquivalent
        self.submenu = submenu
    }

    public static let separator = MenuEntry(title: "", command: 0, isSeparator: true)
}

/// Stack scanner output (DockStackEntry bridged into Swift value form).
public struct StackEntry: Equatable {
    public var index: Int
    public var name: String
    public var path: String
    public var isDirectory: Bool
    public var isApplication: Bool

    public init(index: Int, name: String, path: String, isDirectory: Bool, isApplication: Bool) {
        self.index = index
        self.name = name
        self.path = path
        self.isDirectory = isDirectory
        self.isApplication = isApplication
    }
}

// MARK: - Theme tokens (Swift mirror of DockTheme)

public struct ThemeSnapshot: Equatable {
    public var valid: Bool = false
    public var dark: Bool = false
    public var classic: Bool = false
    public var backdropBlur: Bool = false
    public var reduceMotion: Bool = false
    public var highContrast: Bool = false
    public var family: Int32 = 0
    public var accent: Int32 = 0
    public var themeId: String = ""
    public var generation: UInt64 = 0

    // Metrics in points (DockThemeMetrics).
    public var cornerRadius: Double = 21
    public var tooltipCornerRadius: Double = 8
    public var stackCornerRadius: Double = 12
    public var edgeMargin: Double = 6
    public var outerPad: Double = 4
    public var pillExtraCross: Double = 6
    public var baselineInset: Double = 12
    public var borderWidth: Double = 1
    public var spacingUnit: Double = 8
    public var captionFontSize: Double = 11
    public var bodyFontSize: Double = 13

    public init() {}

    public init(cTheme t: DockTheme, generation: UInt64) {
        valid = t.valid != 0
        dark = t.dark != 0
        classic = t.classic != 0
        backdropBlur = t.backdropBlur != 0
        reduceMotion = t.reduceMotion != 0
        highContrast = t.highContrast != 0
        family = t.family
        accent = t.accent
        themeId = Self.cString(fromTuple: t.themeId)
        self.generation = generation
        cornerRadius = t.dockCornerRadius > 0 ? t.dockCornerRadius : 21
        tooltipCornerRadius = t.tooltipCornerRadius > 0 ? t.tooltipCornerRadius : 8
        stackCornerRadius = t.stackCornerRadius > 0 ? t.stackCornerRadius : 12
        edgeMargin = t.edgeMargin >= 0 ? t.edgeMargin : 6
        outerPad = t.outerPad >= 0 ? t.outerPad : 4
        pillExtraCross = t.pillExtraCross >= 0 ? t.pillExtraCross : 6
        baselineInset = t.baselineInset > 0 ? t.baselineInset : 12
        borderWidth = t.borderWidth > 0 ? t.borderWidth : 1
        spacingUnit = t.spacingUnit > 0 ? t.spacingUnit : 8
        captionFontSize = t.captionFontSize > 0 ? t.captionFontSize : 11
        bodyFontSize = t.bodyFontSize > 0 ? t.bodyFontSize : 13
    }

    /// Swift imports a C `char name[64]` struct field as a tuple of Int8.
    /// Read it as raw bytes up to the first NUL.
    static func cString<T>(fromTuple tuple: T) -> String {
        var copy = tuple
        return withUnsafeBytes(of: &copy) { raw -> String in
            let bytes = raw.bindMemory(to: UInt8.self)
            let slice = bytes.prefix { $0 != 0 }
            return String(decoding: slice, as: UTF8.self)
        }
    }
}
