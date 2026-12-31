/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockPreferences.swift -- com.apple.dock.plist schema and tile codec.
 *
 * Key names, tile entry layout and folder option value domains follow the
 * com.apple.dock plist schema.  Unknown top-level keys and unknown per-tile
 * keys (bookmarks, modification dates, ...) are preserved across saves so the
 * file stays compatible with existing preferences.
 */

import Foundation
import CoreGraphics

// MARK: - Immutable / managed preferences

public struct ImmutableFlags: Equatable {
    public var size: Bool = false
    public var magnify: Bool = false
    public var autoHide: Bool = false
    public var position: Bool = false
    public var mineffect: Bool = false
    public var contents: Bool = false
    public var staticOnly: Bool = false
    public var minInPlace: Bool = false
    public var minimizeToApplication: Bool = false

    public init() {}
}

// MARK: - Preferences

public struct DockPreferences: Equatable {
    public var orientation: DockOrientation = .bottom
    public var tileSize: Double = 48
    public var largeSize: Double = 66
    public var magnification: Bool = true
    public var autoHide: Bool = false
    public var autoHideDelay: Double = 0.5
    public var autoHideTimeModifier: Double = 1.0
    public var minimizeEffect: String = "genie"
    public var minimizeToApplication: Bool = false
    public var launchAnim: Bool = true
    public var noBouncing: Bool = false
    public var slowMotionAllowed: Bool = true
    public var showProcessIndicators: Bool = true
    public var showRecents: Bool = true
    public var showRecentCount: Int = 3
    public var trashFull: Bool = false
    public var modCount: Int = 0
    public var region: String = ""
    public var locale: String = ""

    /// wvous-{tl,tr,bl,br}-corner (preserved for schema compatibility).
    public var hotCornerActions: [Int] = [0, 0, 0, 0]

    public var immutable = ImmutableFlags()

    public static let minimumTileSize: Double = 16
    public static let maximumTileSize: Double = 128
    public static let maximumLargeSize: Double = 256
    public static let maximumRecentCount: Int = 20

    public init() {}

    /// Clamp values into the domains accepted by the Dock and enforce the
    /// managed-preference locks read at launch (size-immutable etc.).
    public mutating func clamp() {
        if tileSize < Self.minimumTileSize { tileSize = Self.minimumTileSize }
        if tileSize > Self.maximumTileSize { tileSize = Self.maximumTileSize }
        if largeSize < tileSize { largeSize = tileSize }
        if largeSize > Self.maximumLargeSize { largeSize = Self.maximumLargeSize }
        if largeSize < tileSize { tileSize = largeSize }
        if !autoHideDelay.isFinite || autoHideDelay < 0 { autoHideDelay = 0 }
        if autoHideDelay > 10 { autoHideDelay = 10 }
        if !autoHideTimeModifier.isFinite || autoHideTimeModifier < 0.1 { autoHideTimeModifier = 0.1 }
        if autoHideTimeModifier > 5 { autoHideTimeModifier = 5 }
        if showRecentCount < 0 { showRecentCount = 0 }
        if showRecentCount > Self.maximumRecentCount { showRecentCount = Self.maximumRecentCount }
        if minimizeEffect != "scale" && minimizeEffect != "genie" { minimizeEffect = "genie" }
        hotCornerActions = hotCornerActions.map { min(max($0, 0), 13) }
    }

    /// Applies launch-time locks: the managed value wins over the user value.
    public mutating func applyImmutable(_ locked: DockPreferences, flags: ImmutableFlags) {
        immutable = flags
        if flags.size { tileSize = locked.tileSize; largeSize = max(locked.largeSize, locked.tileSize) }
        if flags.magnify { magnification = locked.magnification }
        if flags.autoHide { autoHide = locked.autoHide }
        if flags.position { orientation = locked.orientation }
        if flags.mineffect { minimizeEffect = locked.minimizeEffect }
        if flags.minimizeToApplication { minimizeToApplication = locked.minimizeToApplication }
        clamp()
    }
}

// MARK: - Plist codec helpers

public enum DockPlistCodec {
    public static let fileTypeApp = 41
    public static let fileTypeDirectory = 2
    public static let fileTypeRecentApp = 1
    public static let fileURLType = 15
    public static let fileURLPrefix = "file://"

    public static func bool(_ any: Any?) -> Bool? {
        if let n = any as? NSNumber { return n.boolValue }
        if let b = any as? Bool { return b }
        return nil
    }

    public static func int(_ any: Any?) -> Int? {
        if let n = any as? NSNumber { return n.intValue }
        if let s = any as? String { return Int(s) }
        return nil
    }

    public static func double(_ any: Any?) -> Double? {
        if let n = any as? NSNumber { return n.doubleValue }
        if let s = any as? String { return Double(s) }
        return nil
    }

    public static func string(_ any: Any?) -> String? {
        if let s = any as? String { return s }
        if let n = any as? NSNumber { return n.stringValue }
        return nil
    }

    /// Decodes a `_CFURLString` (file URL or absolute path) into a URL.
    public static func decodeURL(_ raw: String?) -> URL? {
        guard let raw = raw, !raw.isEmpty else { return nil }
        if raw.hasPrefix("file://") {
            if let url = URL(string: raw) { return url }
            if let decoded = raw.removingPercentEncoding, let url = URL(string: decoded) { return url }
            return nil
        }
        if raw.hasPrefix("/") {
            return URL(fileURLWithPath: raw)
        }
        if raw.hasPrefix("~") {
            return URL(fileURLWithPath: (raw as NSString).expandingTildeInPath)
        }
        return URL(string: raw)
    }

    /// `file://` string written to `_CFURLString`.
    public static func encodeURLString(_ url: URL) -> String {
        if url.isFileURL {
            return fileURLPrefix + url.path
        }
        return url.absoluteString
    }

    public static func isAppBundleURL(_ url: URL?) -> Bool {
        guard let url = url else { return false }
        return url.pathExtension.lowercased() == "app"
    }

    public static func tileTypeString(for kind: TileKind) -> String {
        switch kind {
        case .application, .file, .unknown: return "file-tile"
        case .folder: return "directory-tile"
        case .url: return "url-tile"
        case .spacer: return "spacer-tile"
        case .flexSpacer: return "flex-spacer-tile"
        case .smallSpacer: return "small-spacer-tile"
        case .minimizedWindow: return "window-tile"
        case .trash: return "trash-tile"
        case .separator: return "separator-tile"
        }
    }

    public static func kind(fromTileType type: String?, url: URL?, bundleIdentifier: String?,
                            section: TileSection) -> TileKind {
        switch (type ?? "").lowercased() {
        case "directory-tile", "smartfolder-tile":
            return .folder
        case "url-tile":
            return .url
        case "spacer-tile":
            return .spacer
        case "flex-spacer-tile":
            return .flexSpacer
        case "small-spacer-tile":
            return .smallSpacer
        case "bezel-tile", "dockling-tile", "screensharing-tile":
            return .folder
        case "file-tile":
            if isAppBundleURL(url) || (bundleIdentifier?.isEmpty == false) {
                return .application
            }
            // macOS tags recent apps with file-type 1 in the plist.
            if section == .recents { return .application }
            return .file
        default:
            if isAppBundleURL(url) { return .application }
            return .application
        }
    }

    /// Dock GUIDs are sequential small integers; values >= 0xC000_0000 are
    /// reserved for runtime-only tiles (transient apps, recents, minimized
    /// windows) and the special separator/Trash IDs in DockSpecialID.
    public static func makeGUID(avoiding used: Set<UInt32>) -> UInt32 {
        var candidate: UInt32 = 1
        while used.contains(candidate) || candidate >= 0xC000_0000 { candidate &+= 1 }
        return candidate
    }
}

// MARK: - Plist store

public final class DockPlistStore {
    public let preferencesURL: URL
    public let defaultPlistURL: URL?

    private var topLevel: NSMutableDictionary = NSMutableDictionary()
    /// Raw tile entries keyed by GUID, preserving keys this model does not edit.
    private var rawEntries: [UInt32: [String: Any]] = [:]

    public init(preferencesURL: URL? = nil, defaultPlistURL: URL? = nil) {
        if let url = preferencesURL {
            self.preferencesURL = url
        } else {
            let home = NSHomeDirectory()
            self.preferencesURL = URL(fileURLWithPath: home)
                .appendingPathComponent("Library/Preferences/com.apple.dock.plist")
        }
        if let d = defaultPlistURL {
            self.defaultPlistURL = d
        } else {
            let bundle = Bundle.main
            if let resource = bundle.resourcePath {
                self.defaultPlistURL = URL(fileURLWithPath: resource).appendingPathComponent("default.plist")
            } else {
                self.defaultPlistURL = nil
            }
        }
    }

    // MARK: Loading

    /// Reads the plist.  If `version` is not 1 and a default.plist resource is
    /// available, the seed's persistent-apps/persistent-others are used.
    public func loadIntoMemory() {
        topLevel = NSMutableDictionary()
        rawEntries = [:]
        if let dict = NSDictionary(contentsOf: preferencesURL) as? [String: Any] {
            topLevel.addEntries(from: dict)
        }
        let version = DockPlistCodec.int(topLevel["version"]) ?? 0
        if version != DOCK_SCHEMA_VERSION, let seedURL = defaultPlistURL,
           let seed = NSDictionary(contentsOf: seedURL) as? [String: Any] {
            topLevel["version"] = NSNumber(value: DOCK_SCHEMA_VERSION)
            for key in ["persistent-apps", "persistent-others", "recent-apps"] {
                if let value = seed[key] {
                    topLevel[key] = value
                }
            }
        }
        for key in ["persistent-apps", "persistent-others", "recent-apps"] {
            if let entries = topLevel[key] as? [Any] {
                for entry in entries {
                    guard let e = entry as? [String: Any],
                          let guid = DockPlistCodec.int(e["GUID"]) else { continue }
                    rawEntries[UInt32(truncatingIfNeeded: guid)] = e
                }
            }
        }
    }

    public func loadPreferences() -> DockPreferences {
        var p = DockPreferences()
        if let s = topLevel["orientation"] as? String {
            p.orientation = DockOrientation(plistValue: s)
        }
        if let v = DockPlistCodec.double(topLevel["tilesize"]) { p.tileSize = v }
        if let v = DockPlistCodec.double(topLevel["largesize"]) { p.largeSize = v }
        if let v = DockPlistCodec.bool(topLevel["magnification"]) { p.magnification = v }
        if let v = DockPlistCodec.bool(topLevel["autohide"]) { p.autoHide = v }
        if let v = DockPlistCodec.double(topLevel["autohide-delay"]) { p.autoHideDelay = v }
        if let v = DockPlistCodec.double(topLevel["autohide-time-modifier"]) { p.autoHideTimeModifier = v }
        if let v = topLevel["mineffect"] as? String { p.minimizeEffect = v.lowercased() }
        if let v = DockPlistCodec.bool(topLevel["minimize-to-application"]) { p.minimizeToApplication = v }
        if let v = DockPlistCodec.bool(topLevel["launchanim"]) { p.launchAnim = v }
        if let v = DockPlistCodec.bool(topLevel["no-bouncing"]) { p.noBouncing = v }
        if let v = DockPlistCodec.bool(topLevel["slow-motion-allowed"]) { p.slowMotionAllowed = v }
        if let v = DockPlistCodec.bool(topLevel["show-process-indicators"]) { p.showProcessIndicators = v }
        if let v = DockPlistCodec.bool(topLevel["show-recents"]) { p.showRecents = v }
        if let v = DockPlistCodec.int(topLevel["show-recent-count"]) { p.showRecentCount = v }
        if let v = DockPlistCodec.bool(topLevel["trash-full"]) { p.trashFull = v }
        if let v = DockPlistCodec.int(topLevel["mod-count"]) { p.modCount = v }
        if let v = topLevel["region"] as? String { p.region = v }
        if let v = topLevel["loc"] as? String { p.locale = v }

        let corners = ["tl", "tr", "bl", "br"]
        for (i, c) in corners.enumerated() {
            if let v = DockPlistCodec.int(topLevel["wvous-\(c)-corner"]) {
                p.hotCornerActions[i] = v
            }
        }

        // Managed preferences (main_immutable_preferences).
        var flags = ImmutableFlags()
        func locked(_ key: String) -> Bool { DockPlistCodec.bool(topLevel[key]) ?? false }
        flags.size = locked("size-immutable")
        flags.magnify = locked("magnify-immutable")
        flags.autoHide = locked("autohide-immutable")
        flags.position = locked("position-immutable")
        flags.mineffect = locked("mineffect-immutable")
        flags.contents = locked("contents-immutable")
        flags.staticOnly = locked("static-only")
        flags.minInPlace = locked("min-in-place-immutable")
        flags.minimizeToApplication = locked("minimize-to-application-immutable")
        p.immutable = flags
        p.clamp()
        return p
    }

    /// Parses persistent-apps / persistent-others / recent-apps into tiles.
    /// Entries without a readable URL are skipped unless they are spacers.
    public func loadTiles() -> (apps: [Tile], others: [Tile], recents: [Tile]) {
        func parse(_ key: String, section: TileSection, persistent: Bool) -> [Tile] {
            guard let entries = topLevel[key] as? [Any] else { return [] }
            var out: [Tile] = []
            for (index, raw) in entries.enumerated() {
                guard let entry = raw as? [String: Any] else { continue }
                let guid = UInt32(truncatingIfNeeded: DockPlistCodec.int(entry["GUID"]) ?? 0)
                let data = entry["tile-data"] as? [String: Any] ?? [:]
                let fd = data["file-data"] as? [String: Any] ?? [:]
                let rawURL = fd["_CFURLString"] as? String
                let homeRelative = data["home directory relative"] as? String
                var url = DockPlistCodec.decodeURL(rawURL)
                if url == nil, let rel = homeRelative {
                    url = DockPlistCodec.decodeURL(rel)
                }
                let tileType = entry["tile-type"] as? String
                let bundle = data["bundle-identifier"] as? String
                let kind = DockPlistCodec.kind(fromTileType: tileType, url: url,
                                               bundleIdentifier: bundle, section: section)
                let spacer = kind.isSpacerLike || kind == .separator
                if url == nil && !spacer { continue }
                if section == .applications, kind == .application, let u = url, u.isFileURL {
                    let fm = FileManager.default
                    var resolvedPath = u.path
                    if !fm.fileExists(atPath: resolvedPath) {
                        let terminalPaths = [
                            "/System/Applications/Utilities/Terminal.app",
                            "/Applications/Alacritty.app",
                            "/Applications/Terminal.app",
                        ]
                        if terminalPaths.contains(resolvedPath),
                           let fallback = terminalPaths.first(where: { fm.fileExists(atPath: $0) }) {
                            resolvedPath = fallback
                            url = URL(fileURLWithPath: fallback)
                        } else {
                            continue
                        }
                    }
                }
                var label = (data["file-label"] as? String) ?? ""
                if label.isEmpty {
                    if let u = url {
                        label = u.deletingPathExtension().lastPathComponent
                    } else {
                        label = kind == .flexSpacer ? "Flexible Space" : "Space"
                    }
                }
                var tile = Tile(id: guid == 0 ? DockPlistCodec.makeGUID(avoiding: Set(out.map { $0.id })) : guid,
                                kind: kind, section: section, title: label, url: url,
                                bundleIdentifier: bundle)
                tile.fileType = DockPlistCodec.int(data["file-type"])
                tile.isStatic = true
                tile.isBeta = DockPlistCodec.bool(data["is-beta"]) ?? false
                tile.hasDockExtra = (DockPlistCodec.int(data["dock-extra"]) ?? 0) != 0
                tile.isPersistent = persistent
                tile.isRecentApp = section == .recents
                // Folder tile option value domains:
                let showAs = DockPlistCodec.int(data["showas"]) ?? 0
                tile.stack.viewAs = StackView(rawValue: UInt8(clamping: showAs > 3 ? 0 : showAs)) ?? .automatic
                let displayAs = DockPlistCodec.int(data["displayas"]) ?? 0
                tile.stack.displayAs = displayAs > 1 ? .stack : (StackDisplay(rawValue: displayAs) ?? .stack)
                let arrangement = DockPlistCodec.int(data["arrangement"]) ?? 1
                tile.stack.arrangement = StackArrangement(rawValue: (arrangement < 1 || arrangement > 5) ? 1 : arrangement) ?? .name
                tile.stack.preferredItemSize = DockPlistCodec.int(data["preferreditemsize"]) ?? -1
                // Recent apps carry file-type 1 and are shown as applications.
                if section == .recents {
                    tile.kind = .application
                    if tile.bundleIdentifier == nil { tile.bundleIdentifier = nil }
                }
                _ = index
                out.append(tile)
            }
            return out
        }
        return (parse("persistent-apps", section: .applications, persistent: true),
                parse("persistent-others", section: .others, persistent: true),
                parse("recent-apps", section: .recents, persistent: false))
    }

    // MARK: Saving

    private func encodedEntry(for tile: Tile, includeRecents: Bool = false) -> [String: Any] {
        var entry = rawEntries[tile.id] ?? [:]
        entry["GUID"] = NSNumber(value: tile.id)
        entry["tile-type"] = DockPlistCodec.tileTypeString(for: tile.kind)
        var data = entry["tile-data"] as? [String: Any] ?? [:]

        data["file-label"] = tile.title
        if let url = tile.url {
            var fd = data["file-data"] as? [String: Any] ?? [:]
            fd["_CFURLString"] = DockPlistCodec.encodeURLString(url)
            fd["_CFURLStringType"] = NSNumber(value: DockPlistCodec.fileURLType)
            data["file-data"] = fd
        }
        if let bundle = tile.bundleIdentifier, !bundle.isEmpty {
            data["bundle-identifier"] = bundle
        }
        switch tile.kind {
        case .application:
            data["file-type"] = NSNumber(value: tile.isRecentApp ? DockPlistCodec.fileTypeRecentApp : DockPlistCodec.fileTypeApp)
        case .folder:
            data["file-type"] = NSNumber(value: DockPlistCodec.fileTypeDirectory)
        default:
            if let ft = tile.fileType { data["file-type"] = NSNumber(value: ft) }
        }
        data["dock-extra"] = NSNumber(value: tile.hasDockExtra ? 1 : 0)
        data["is-beta"] = NSNumber(value: tile.isBeta)
        if tile.kind == .folder || tile.kind == .file || tile.kind == .url {
            data["showas"] = NSNumber(value: tile.stack.viewAs.rawValue)
            data["displayas"] = NSNumber(value: tile.stack.displayAs.rawValue)
            data["arrangement"] = NSNumber(value: tile.stack.arrangement.rawValue)
            data["preferreditemsize"] = NSNumber(value: tile.stack.preferredItemSize)
        }
        if includeRecents {
            data["file-type"] = NSNumber(value: DockPlistCodec.fileTypeRecentApp)
        }
        entry["tile-data"] = data
        rawEntries[tile.id] = entry
        return entry
    }

    /// Persists preferences + the three ordered tile arrays.  Unknown keys in
    /// the top-level dictionary and in untouched tile entries survive.
    public func save(preferences: DockPreferences, apps: [Tile], others: [Tile],
                     recents: [Tile]) -> Bool {
        topLevel["version"] = NSNumber(value: DOCK_SCHEMA_VERSION)
        topLevel["orientation"] = preferences.orientation.plistValue
        topLevel["tilesize"] = NSNumber(value: preferences.tileSize)
        topLevel["largesize"] = NSNumber(value: preferences.largeSize)
        topLevel["magnification"] = NSNumber(value: preferences.magnification)
        topLevel["autohide"] = NSNumber(value: preferences.autoHide)
        topLevel["autohide-delay"] = NSNumber(value: preferences.autoHideDelay)
        topLevel["autohide-time-modifier"] = NSNumber(value: preferences.autoHideTimeModifier)
        topLevel["mineffect"] = preferences.minimizeEffect
        topLevel["minimize-to-application"] = NSNumber(value: preferences.minimizeToApplication)
        topLevel["launchanim"] = NSNumber(value: preferences.launchAnim)
        topLevel["no-bouncing"] = NSNumber(value: preferences.noBouncing)
        topLevel["slow-motion-allowed"] = NSNumber(value: preferences.slowMotionAllowed)
        topLevel["show-process-indicators"] = NSNumber(value: preferences.showProcessIndicators)
        topLevel["show-recents"] = NSNumber(value: preferences.showRecents)
        topLevel["show-recent-count"] = NSNumber(value: preferences.showRecentCount)
        topLevel["trash-full"] = NSNumber(value: preferences.trashFull)
        topLevel["mod-count"] = NSNumber(value: preferences.modCount)
        if !preferences.region.isEmpty { topLevel["region"] = preferences.region }
        if !preferences.locale.isEmpty { topLevel["loc"] = preferences.locale }

        let corners = ["tl", "tr", "bl", "br"]
        for (i, c) in corners.enumerated() where i < preferences.hotCornerActions.count {
            topLevel["wvous-\(c)-corner"] = NSNumber(value: preferences.hotCornerActions[i])
        }

        let appEntries = apps.filter { $0.isPersistent }.map { encodedEntry(for: $0) }
        let otherEntries = others.filter { $0.isPersistent }.map { encodedEntry(for: $0) }
        let recentEntries = recents.map { encodedEntry(for: $0, includeRecents: true) }
        topLevel["persistent-apps"] = appEntries
        topLevel["persistent-others"] = otherEntries
        topLevel["recent-apps"] = recentEntries

        let dir = preferencesURL.deletingLastPathComponent()
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return (topLevel as NSDictionary).write(to: preferencesURL, atomically: true)
    }
}

// MARK: - First-run seed

public enum DockSeed {
    /// Fallback layout when neither the user plist nor default.plist exists.
    /// Mirrors the EdenOS default dock (Atlas, Settings, Terminal apps,
    /// Applications + Downloads folders, Trash is implicit).
    public static func makeDefaultTiles() -> (apps: [Tile], others: [Tile]) {
        var apps: [Tile] = []
        let candidates: [(String, String)] = [
            ("/System/Library/CoreServices/Atlas.app", "Atlas"),
            ("/System/Applications/System Settings.app", "System Settings"),
            ("/System/Library/CoreServices/System Settings.app", "System Settings"),
            ("/System/Applications/Utilities/Terminal.app", "Terminal"),
            ("/Applications/Alacritty.app", "Alacritty"),
            ("/Applications/Terminal.app", "Terminal"),
        ]
        var used = Set<UInt32>()
        for (path, name) in candidates {
            guard FileManager.default.fileExists(atPath: path) else { continue }
            let url = URL(fileURLWithPath: path)
            let info = NSDictionary(contentsOf: url.appendingPathComponent("Contents/Info.plist")) as? [String: Any]
            let bundleID = info?["CFBundleIdentifier"] as? String
            if apps.contains(where: { $0.url?.path == path }) { continue }
            let guid = DockPlistCodec.makeGUID(avoiding: used)
            used.insert(guid)
            var tile = Tile(id: guid, kind: .application, section: .applications, title: name,
                            url: url, bundleIdentifier: bundleID)
            tile.isPersistent = true
            tile.fileType = DockPlistCodec.fileTypeApp
            apps.append(tile)
        }
        if apps.count > 8 { apps = Array(apps.prefix(8)) }

        var others: [Tile] = []
        let home = NSHomeDirectory()
        let folderCandidates: [(String, String)] = [
            ("/Applications", "Applications"),
            (home + "/Downloads", "Downloads"),
        ]
        for (path, name) in folderCandidates where FileManager.default.fileExists(atPath: path) {
            let guid = DockPlistCodec.makeGUID(avoiding: used)
            used.insert(guid)
            var tile = Tile(id: guid, kind: .folder, section: .others, title: name,
                            url: URL(fileURLWithPath: path))
            tile.isPersistent = true
            tile.fileType = DockPlistCodec.fileTypeDirectory
            tile.stack = StackOptions(viewAs: .fan, displayAs: .stack, arrangement: .dateAdded,
                                      preferredItemSize: -1)
            others.append(tile)
        }
        return (apps, others)
    }
}
