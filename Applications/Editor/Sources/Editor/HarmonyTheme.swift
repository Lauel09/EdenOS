// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import Darwin

extension NSColor {
    convenience init(hex: UInt32, alpha: CGFloat = 1.0) {
        let r = CGFloat((hex >> 16) & 0xFF) / 255.0
        let g = CGFloat((hex >> 8) & 0xFF) / 255.0
        let b = CGFloat(hex & 0xFF) / 255.0
        self.init(srgbRed: r, green: g, blue: b, alpha: alpha)
    }
}

/// Live bridge to Harmony's theme tokens.
///
/// Reads the `org.edenos.Harmony` preference domain (`ThemeId`,
/// `ThemeFamily`, `AccentColor`, `IncreaseContrast`) and loads semantic
/// colours from CoreUI's `HarmonyTheme.car` when the symbols are present.
/// On a host without EdenOS CoreUI the documented Modern token values are
/// used. `EDEN_EDITOR_THEME` (`classic`/`modern`) and `EDEN_THEME_MODE`
/// (`light`/`dark`) drive the fallbacks for host testing.
final class HarmonyTheme {
    static let shared = HarmonyTheme()
    static let didChangeNotification = Notification.Name("org.edenos.editor.harmonyThemeDidChange")
    static let changedTopic = "org.edenos.harmony.themeChanged"
    static let harmonyDomain = "org.edenos.Harmony" as CFString

    private typealias ResolveIdFn = @convention(c) (UnsafePointer<CChar>?, UnsafeMutablePointer<CChar>, Int) -> Bool
    private typealias CopyColorFn = @convention(c) (UnsafePointer<CChar>?, Int32, Int32, UnsafePointer<CChar>, UnsafeMutablePointer<Double>?, UnsafeMutablePointer<Double>?, UnsafeMutablePointer<Double>?, UnsafeMutablePointer<Double>?) -> Bool
    private typealias NotifyRegisterDispatchFn = @convention(c) (UnsafePointer<CChar>, UnsafeMutablePointer<Int32>, DispatchQueue, @escaping @convention(block) (Int32) -> Void) -> UInt32
    private typealias NotifyCancelFn = @convention(c) (Int32) -> UInt32

    private var resolveIdFn: ResolveIdFn?
    private var copyColorFn: CopyColorFn?
    private var notifyToken: Int32 = -1
    private var observing = false
    private var distributedObservers: [NSObjectProtocol] = []

    private(set) var themeId = "modern"
    private(set) var isClassic = false
    private(set) var isDark = false
    private(set) var highContrast = false
    private(set) var accentIndex: Int32 = 0

    private(set) var windowBackground = NSColor(hex: 0xF6F5F1)
    private(set) var editorBackground = NSColor(hex: 0xFFFFFF)
    private(set) var text = NSColor(hex: 0x1A1D1B)
    private(set) var secondaryText = NSColor(hex: 0x5C635F)
    private(set) var separator = NSColor(hex: 0xD2CFC7)
    private(set) var accent = NSColor(hex: 0x1F7A63)
    private(set) var selection = NSColor(hex: 0x1F7A63, alpha: 0.22)

    private init() {
        loadCoreUISymbols()
        reload(post: false)
    }

    private func loadCoreUISymbols() {
        let paths = [
            "/System/Library/PrivateFrameworks/CoreUI.framework/CoreUI",
            "/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI"
        ]
        for path in paths {
            guard let handle = dlopen(path, RTLD_LAZY | RTLD_LOCAL) else { continue }
            if let sym = dlsym(handle, "CUIHarmonyThemeResolveId") {
                resolveIdFn = unsafeBitCast(sym, to: ResolveIdFn.self)
            }
            if let sym = dlsym(handle, "CUIHarmonyThemeCopyColorForId") {
                copyColorFn = unsafeBitCast(sym, to: CopyColorFn.self)
            }
            break
        }
    }

    func startObserving() {
        guard !observing else { return }
        observing = true
        reload(post: false)
        syncAppAppearance()

        let rtldDefault = UnsafeMutableRawPointer(bitPattern: -2)
        if let regSym = dlsym(rtldDefault, "notify_register_dispatch") {
            let register = unsafeBitCast(regSym, to: NotifyRegisterDispatchFn.self)
            var token: Int32 = -1
            let status = Self.changedTopic.withCString { topic in
                register(topic, &token, DispatchQueue.main) { [weak self] _ in
                    self?.reload(post: true)
                }
            }
            if status == 0 { notifyToken = token }
        }

        let center = DistributedNotificationCenter.default()
        let names = ["AppleInterfaceThemeChangedNotification", "AppleColorPreferencesChangedNotification"]
        for name in names {
            let observer = center.addObserver(forName: Notification.Name(name), object: nil, queue: .main) { [weak self] _ in
                self?.reload(post: true)
            }
            distributedObservers.append(observer)
        }
    }

    deinit {
        if notifyToken >= 0 {
            let rtldDefault = UnsafeMutableRawPointer(bitPattern: -2)
            if let cancelSym = dlsym(rtldDefault, "notify_cancel") {
                _ = unsafeBitCast(cancelSym, to: NotifyCancelFn.self)(notifyToken)
            }
        }
    }

    private func appearanceEnum() -> Int32 {
        if highContrast { return isDark ? 3 : 2 }
        return isDark ? 1 : 0
    }

    private func readPreferences() {
        CFPreferencesAppSynchronize(Self.harmonyDomain)
        CFPreferencesAppSynchronize(kCFPreferencesAnyApplication)

        var dark = false
        if let style = CFPreferencesCopyAppValue("AppleInterfaceStyle" as CFString, kCFPreferencesAnyApplication) as? String {
            dark = style.caseInsensitiveCompare("Dark") == .orderedSame
        }
        if let env = ProcessInfo.processInfo.environment["EDEN_THEME_MODE"], !env.isEmpty {
            dark = env.caseInsensitiveCompare("dark") == .orderedSame
        }
        isDark = dark

        var requested = "modern"
        if let id = CFPreferencesCopyAppValue("ThemeId" as CFString, Self.harmonyDomain) as? String, !id.isEmpty {
            requested = id
        } else if let family = CFPreferencesCopyAppValue("ThemeFamily" as CFString, Self.harmonyDomain) as? NSNumber {
            requested = family.intValue == 1 ? "classic" : "modern"
        } else if let family = CFPreferencesCopyAppValue("ThemeFamily" as CFString, Self.harmonyDomain) as? String, !family.isEmpty {
            requested = family
        }
        if let env = ProcessInfo.processInfo.environment["EDEN_EDITOR_THEME"], !env.isEmpty {
            requested = env
        }

        if let resolve = resolveIdFn {
            var buffer = [CChar](repeating: 0, count: 64)
            _ = requested.withCString { resolve($0, &buffer, buffer.count) }
            let resolved = String(cString: buffer)
            themeId = resolved.isEmpty ? "modern" : resolved
        } else {
            themeId = requested.lowercased()
        }
        isClassic = themeId.caseInsensitiveCompare("classic") == .orderedSame

        if let accent = CFPreferencesCopyAppValue("AccentColor" as CFString, Self.harmonyDomain) as? NSNumber {
            let value = accent.int32Value
            accentIndex = (value >= 0 && value <= 5) ? value : 0
        } else {
            accentIndex = 0
        }
        if let contrast = CFPreferencesCopyAppValue("IncreaseContrast" as CFString, Self.harmonyDomain) as? NSNumber {
            highContrast = contrast.boolValue
        } else {
            highContrast = false
        }
    }

    private func loadColor(_ token: String, fallback: @autoclosure () -> NSColor) -> NSColor {
        guard let copy = copyColorFn else { return fallback() }
        var r = 0.0, g = 0.0, b = 0.0, a = 1.0
        let ok = themeId.withCString { id in
            token.withCString { name in
                copy(id, appearanceEnum(), accentIndex, name, &r, &g, &b, &a)
            }
        }
        guard ok else { return fallback() }
        return NSColor(srgbRed: CGFloat(r), green: CGFloat(g), blue: CGFloat(b), alpha: CGFloat(a))
    }

    private func fallbackAccent() -> NSColor {
        switch accentIndex {
        case 1: return NSColor(hex: isDark ? 0x65A30D : 0x4D7C0F)
        case 2: return NSColor(hex: isDark ? 0xD97706 : 0xB45309)
        case 3: return NSColor(hex: isDark ? 0xF97316 : 0xC2410C)
        case 4: return NSColor(hex: isDark ? 0x818CF8 : 0x4338CA)
        case 5: return NSColor(hex: isDark ? 0x94A3B8 : 0x475569)
        default: return NSColor(hex: isDark ? 0x34B391 : 0x1F7A63)
        }
    }

    func reload(post: Bool) {
        readPreferences()

        let accentFallback = fallbackAccent()
        windowBackground = loadColor("windowBackgroundColor", fallback: isDark ? NSColor(hex: 0x141716) : NSColor(hex: 0xF6F5F1))
        editorBackground = loadColor("textBackgroundColor", fallback: isDark ? NSColor(hex: 0x141716) : NSColor(hex: 0xFFFFFF))
        text = loadColor("labelColor", fallback: isDark ? NSColor(hex: 0xE8ECEA) : NSColor(hex: 0x1A1D1B))
        secondaryText = loadColor("secondaryLabelColor", fallback: isDark ? NSColor(hex: 0x9CA6A1) : NSColor(hex: 0x5C635F))
        separator = loadColor("separatorColor", fallback: isDark ? NSColor(hex: 0x323936) : NSColor(hex: 0xD2CFC7))
        accent = loadColor("controlAccentColor", fallback: accentFallback)
        selection = loadColor("selectedContentBackgroundColor", fallback: accentFallback.withAlphaComponent(isDark ? 0.34 : 0.20))

        if post {
            syncAppAppearance()
            NotificationCenter.default.post(name: Self.didChangeNotification, object: self)
        }
    }

    func syncAppAppearance() {
        let name: NSAppearance.Name = isDark ? .darkAqua : .aqua
        if let app = NSApp, app.appearance?.name != name {
            app.appearance = NSAppearance(named: name)
        }
    }
}
