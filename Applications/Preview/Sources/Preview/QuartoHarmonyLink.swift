// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import Darwin

extension Notification.Name {
    /// Posted on the main queue whenever Harmony's theme, accent, appearance,
    /// contrast or blur preferences change.
    static let quartoHarmonyRebuildNote = Notification.Name("org.edenos.preview.harmonyThemeDidChange")
}

/// Live bridge to HarmonyShell / CoreUI theming.
///
/// HarmonyShell stores the selected theme in the `org.edenos.Harmony`
/// preference domain (`ThemeId`, or `ThemeFamily`, plus `AccentColor`,
/// `IncreaseContrast`, `ReduceMotion`, `EnableBackdropBlur` / `GlassStyle`)
/// and announces changes with the notifyd topic
/// `org.edenos.harmony.themeChanged`. This bridge reads those preferences,
/// loads semantic colours from `CoreUI`'s `HarmonyTheme.car` through the
/// `CUIHarmonyThemeCopyColorForId` symbol when it is available (EdenOS), and
/// falls back to Harmony's documented Modern token values otherwise (for
/// example when running on the macOS host). When CoreUI is unavailable the
/// bridge can also be driven with the `EDEN_PREVIEW_THEME` environment
/// variable ("classic" or "modern") for testing.
final class QuartoHarmonyLink {
    static let shared = QuartoHarmonyLink()
    static let changedTopic = "org.edenos.harmony.themeChanged"
    static let harmonyDomain = "org.edenos.Harmony" as CFString

    private typealias ResolveIdFn = @convention(c) (UnsafePointer<CChar>?, UnsafeMutablePointer<CChar>, Int) -> Bool
    private typealias CopyColorFn = @convention(c) (UnsafePointer<CChar>?, Int32, Int32, UnsafePointer<CChar>, UnsafeMutablePointer<Double>?, UnsafeMutablePointer<Double>?, UnsafeMutablePointer<Double>?, UnsafeMutablePointer<Double>?) -> Bool
    private typealias DefaultBlurFn = @convention(c) (UnsafePointer<CChar>?) -> Bool
    private typealias NotifyRegisterDispatchFn = @convention(c) (UnsafePointer<CChar>, UnsafeMutablePointer<Int32>, DispatchQueue, @escaping @convention(block) (Int32) -> Void) -> UInt32
    private typealias NotifyCancelFn = @convention(c) (Int32) -> UInt32

    private var coreUIHandle: UnsafeMutableRawPointer?
    private var resolveIdFn: ResolveIdFn?
    private var copyColorFn: CopyColorFn?
    private var defaultBlurFn: DefaultBlurFn?
    private var notifyToken: Int32 = -1
    private var observing = false
    private var distributedObservers: [NSObjectProtocol] = []

    // MARK: Resolved preferences

    private(set) var themeId: String = "modern"
    private(set) var isClassic: Bool = false
    private(set) var isDark: Bool = false
    private(set) var highContrast: Bool = false
    private(set) var accentIndex: Int32 = 0
    private(set) var reduceMotion: Bool = false
    private(set) var usesBackdropBlur: Bool = true
    private(set) var revision: Int = 0

    // MARK: Resolved Modern colours (Harmony tokens or documented fallbacks)

    private(set) var windowBackground = NSColor(srgbRed: 0.965, green: 0.961, blue: 0.945, alpha: 1)      // #F6F5F1
    private(set) var underPageBackground = NSColor(srgbRed: 0.925, green: 0.918, blue: 0.894, alpha: 1)  // #ECEAE4
    private(set) var controlBackground = NSColor.white
    private(set) var titlebarBackground = NSColor(srgbRed: 0.965, green: 0.961, blue: 0.945, alpha: 1)
    private(set) var titlebarBottom = NSColor(srgbRed: 0.922, green: 0.914, blue: 0.886, alpha: 1)        // #EBE9E2
    private(set) var sidebarBackground = NSColor(srgbRed: 0.937, green: 0.929, blue: 0.906, alpha: 1)    // #EFEDE7
    private(set) var label = NSColor(srgbRed: 0.102, green: 0.114, blue: 0.106, alpha: 1)                  // #1A1D1B
    private(set) var secondaryLabel = NSColor(srgbRed: 0.361, green: 0.388, blue: 0.373, alpha: 1)        // #5C635F
    private(set) var tertiaryLabel = NSColor(srgbRed: 0.494, green: 0.522, blue: 0.506, alpha: 1)         // #7E8581
    private(set) var separator = NSColor(srgbRed: 0.824, green: 0.812, blue: 0.780, alpha: 1)             // #D2CFC7
    private(set) var accent = NSColor(srgbRed: 0.059, green: 0.463, blue: 0.431, alpha: 1)                // #0F766E
    private(set) var selectedContentBackground = NSColor(srgbRed: 0.059, green: 0.463, blue: 0.431, alpha: 0.16)
    private(set) var unemphasizedSelectedContentBackground = NSColor(srgbRed: 0.839, green: 0.827, blue: 0.796, alpha: 1)
    private(set) var link = NSColor(srgbRed: 0.059, green: 0.463, blue: 0.431, alpha: 1)
    private(set) var controlButtonTop = NSColor.white
    private(set) var controlButtonBottom = NSColor(srgbRed: 0.918, green: 0.910, blue: 0.882, alpha: 1)
    private(set) var controlButtonBorder = NSColor(srgbRed: 0.784, green: 0.773, blue: 0.737, alpha: 1)
    private(set) var controlButtonAccentTop = NSColor(srgbRed: 0.075, green: 0.52, blue: 0.48, alpha: 1)
    private(set) var controlButtonAccentBottom = NSColor(srgbRed: 0.049, green: 0.41, blue: 0.38, alpha: 1)
    private(set) var controlButtonAccentBorder = NSColor(srgbRed: 0.039, green: 0.33, blue: 0.31, alpha: 1)
    private(set) var systemRed = NSColor(srgbRed: 0.847, green: 0.20, blue: 0.165, alpha: 1)
    private(set) var systemOrange = NSColor(srgbRed: 0.851, green: 0.467, blue: 0.024, alpha: 1)
    private(set) var systemGreen = NSColor(srgbRed: 0.082, green: 0.502, blue: 0.239, alpha: 1)
    private(set) var systemBlue = NSColor(srgbRed: 0.059, green: 0.463, blue: 0.431, alpha: 1)
    private(set) var menuSelection = NSColor(srgbRed: 0.059, green: 0.463, blue: 0.431, alpha: 0.16)

    private init() {
        loadCoreUISymbols()
        reload(post: false)
    }

    // MARK: Symbols

    private func loadCoreUISymbols() {
        let paths = [
            "/System/Library/PrivateFrameworks/CoreUI.framework/CoreUI",
            "/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI"
        ]
        for path in paths {
            if let handle = dlopen(path, RTLD_LAZY | RTLD_LOCAL) {
                coreUIHandle = handle
                if let sym = dlsym(handle, "CUIHarmonyThemeResolveId") {
                    resolveIdFn = unsafeBitCast(sym, to: ResolveIdFn.self)
                }
                if let sym = dlsym(handle, "CUIHarmonyThemeCopyColorForId") {
                    copyColorFn = unsafeBitCast(sym, to: CopyColorFn.self)
                }
                if let sym = dlsym(handle, "CUIHarmonyThemeDefaultBackdropBlurForId") {
                    defaultBlurFn = unsafeBitCast(sym, to: DefaultBlurFn.self)
                }
                break
            }
        }
    }

    // MARK: Observation

    /// Subscribes to HarmonyShell's notifyd topic and the system appearance
    /// notifications. Calls `post: false` first so observers see current state.
    func startObserving() {
        guard !observing else { return }
        observing = true
        reload(post: false)

        let rtldDefault = UnsafeMutableRawPointer(bitPattern: -2)
        if let regSym = dlsym(rtldDefault, "notify_register_dispatch") {
            let regFn = unsafeBitCast(regSym, to: NotifyRegisterDispatchFn.self)
            var token: Int32 = -1
            let status = Self.changedTopic.withCString { topic in
                regFn(topic, &token, DispatchQueue.main) { [weak self] _ in
                    self?.reload(post: true)
                }
            }
            if status == 0 { notifyToken = token }
        }

        // Distributed notifications are a second path used by some Harmony
        // components and by the macOS host for interface-style changes.
        let center = DistributedNotificationCenter.default()
        for name in ["org.edenos.harmony.themeChanged", "AppleInterfaceThemeChangedNotification"] {
            let observer = center.addObserver(forName: Notification.Name(name), object: nil, queue: .main) { [weak self] _ in
                self?.reload(post: true)
            }
            distributedObservers.append(observer)
        }
    }

    /// Unsubscribes; used by tests and when tearing down.
    func stopObserving() {
        guard observing else { return }
        observing = false
        if notifyToken >= 0 {
            let rtldDefault = UnsafeMutableRawPointer(bitPattern: -2)
            if let cancelSym = dlsym(rtldDefault, "notify_cancel") {
                let cancelFn = unsafeBitCast(cancelSym, to: NotifyCancelFn.self)
                _ = cancelFn(notifyToken)
            }
            notifyToken = -1
        }
        distributedObservers.forEach { DistributedNotificationCenter.default().removeObserver($0) }
        distributedObservers.removeAll()
    }

    deinit {
        stopObserving()
    }

    // MARK: Preferences

    private func appearanceEnum() -> Int32 {
        if highContrast { return isDark ? 3 : 2 }
        return isDark ? 1 : 0
    }

    private func readPreferences() {
        CFPreferencesAppSynchronize(Self.harmonyDomain)
        CFPreferencesAppSynchronize(kCFPreferencesAnyApplication)

        // Dark mode applies to the Modern theme only; Classic always stays light.
        // EDEN_THEME_MODE ("dark"/"light") overrides the system setting for testing.
        var dark = false
        if let env = ProcessInfo.processInfo.environment["EDEN_THEME_MODE"], !env.isEmpty {
            dark = env.caseInsensitiveCompare("dark") == .orderedSame
        } else if let style = CFPreferencesCopyAppValue("AppleInterfaceStyle" as CFString, kCFPreferencesAnyApplication) as? String {
            dark = style.caseInsensitiveCompare("Dark") == .orderedSame
        }
        isDark = dark

        var requestedId: String?
        if let envTheme = ProcessInfo.processInfo.environment["EDEN_PREVIEW_THEME"], !envTheme.isEmpty {
            requestedId = envTheme
        } else if let idVal = CFPreferencesCopyAppValue("ThemeId" as CFString, Self.harmonyDomain) as? String, !idVal.isEmpty {
            requestedId = idVal
        } else if let fam = CFPreferencesCopyAppValue("ThemeFamily" as CFString, Self.harmonyDomain) {
            if let num = fam as? NSNumber {
                requestedId = num.intValue == 1 ? "classic" : "modern"
            } else if let str = fam as? String, !str.isEmpty {
                requestedId = str.lowercased()
            }
        }
        let rawId = requestedId ?? "modern"

        if let resolveFn = resolveIdFn {
            var buffer = [CChar](repeating: 0, count: 64)
            _ = rawId.withCString { cstr in resolveFn(cstr, &buffer, buffer.count) }
            let resolved = String(cString: buffer)
            themeId = resolved.isEmpty ? "modern" : resolved
        } else {
            themeId = rawId.lowercased() == "classic" ? "classic" : "modern"
        }
        isClassic = themeId.caseInsensitiveCompare("classic") == .orderedSame

        if let accNum = CFPreferencesCopyAppValue("AccentColor" as CFString, Self.harmonyDomain) as? NSNumber {
            let value = accNum.int32Value
            accentIndex = (value >= 0 && value <= 5) ? value : 0
        } else {
            accentIndex = 0
        }
        if let hc = CFPreferencesCopyAppValue("IncreaseContrast" as CFString, Self.harmonyDomain) as? NSNumber {
            highContrast = hc.boolValue
        } else {
            highContrast = false
        }
        if let rm = CFPreferencesCopyAppValue("ReduceMotion" as CFString, Self.harmonyDomain) as? NSNumber {
            reduceMotion = rm.boolValue
        } else {
            reduceMotion = false
        }

        // Backdrop blur is an opt-in preference for Harmony Modern; Classic
        // never blurs.
        if isClassic {
            usesBackdropBlur = false
        } else {
            var blur = true
            if let defaultFn = defaultBlurFn, let tid = themeId.cString(using: .utf8) {
                blur = tid.withUnsafeBufferPointer { defaultFn($0.baseAddress!) }
            }
            if let glass = CFPreferencesCopyAppValue("GlassStyle" as CFString, Self.harmonyDomain) as? NSNumber {
                blur = glass.intValue > 0
            } else if let enabled = CFPreferencesCopyAppValue("EnableBackdropBlur" as CFString, Self.harmonyDomain) as? NSNumber {
                blur = enabled.boolValue
            }
            usesBackdropBlur = blur
        }
    }

    // MARK: Token loading

    private func loadColor(_ token: String, fallback: () -> NSColor) -> NSColor {
        guard let fn = copyColorFn else { return fallback() }
        var r = 0.0, g = 0.0, b = 0.0, a = 1.0
        let appearance = appearanceEnum()
        var ok = false
        if let tid = themeId.cString(using: .utf8), let tok = token.cString(using: .utf8) {
            ok = tid.withUnsafeBufferPointer { tbuf in
                tok.withUnsafeBufferPointer { kbuf in
                    fn(tbuf.baseAddress!, appearance, accentIndex, kbuf.baseAddress!, &r, &g, &b, &a)
                }
            }
        }
        guard ok else { return fallback() }
        return NSColor(srgbRed: CGFloat(r), green: CGFloat(g), blue: CGFloat(b), alpha: CGFloat(a))
    }

    private func accentFallback(dark: Bool) -> NSColor {
        switch accentIndex {
        case 1: return NSColor(quartoHex: dark ? 0x65A30D : 0x4D7C0F)
        case 2: return NSColor(quartoHex: dark ? 0xD97706 : 0xB45309)
        case 3: return NSColor(quartoHex: dark ? 0xEA580C : 0xC2410C)
        case 4: return NSColor(quartoHex: dark ? 0x6366F1 : 0x4338CA)
        case 5: return NSColor(quartoHex: dark ? 0x64748B : 0x475569)
        default: return NSColor(quartoHex: dark ? 0x34B391 : 0x0F766E)
        }
    }

    // MARK: Reload

    func reload(post: Bool = true) {
        readPreferences()

        let dark = isDark
        let acc = accentFallback(dark: dark)
        let winBg = dark ? NSColor(quartoHex: 0x181C1B) : NSColor(quartoHex: 0xF6F5F1)
        let underBg = dark ? NSColor(quartoHex: 0x141716) : NSColor(quartoHex: 0xECEAE4)
        let ctrlBg = dark ? NSColor(quartoHex: 0x1C211F) : NSColor(quartoHex: 0xFFFFFF)
        let tbTop = dark ? NSColor(quartoHex: 0x222725) : NSColor(quartoHex: 0xF6F5F1)
        let tbBottom = dark ? NSColor(quartoHex: 0x1B1F1E) : NSColor(quartoHex: 0xEBE9E2)
        let sideBg = dark ? NSColor(quartoHex: 0x1D2220) : NSColor(quartoHex: 0xEFEDE7)
        let lbl = dark ? NSColor(quartoHex: 0xE8ECEA) : NSColor(quartoHex: 0x1A1D1B)
        let secLbl = dark ? NSColor(quartoHex: 0x9CA6A1) : NSColor(quartoHex: 0x5C635F)
        let terLbl = dark ? NSColor(quartoHex: 0x7A847F) : NSColor(quartoHex: 0x7E8581)
        let sep = dark ? NSColor(quartoHex: 0x323936) : NSColor(quartoHex: 0xD2CFC7)
        let selBg = acc.withAlphaComponent(dark ? 0.34 : 0.18)
        let unselBg = dark ? NSColor(quartoHex: 0x2D3331) : NSColor(quartoHex: 0xD6D3CB)
        let btnTop = dark ? NSColor(quartoHex: 0x2B312F) : NSColor(quartoHex: 0xFFFFFF)
        let btnBottom = dark ? NSColor(quartoHex: 0x222725) : NSColor(quartoHex: 0xEAE8E1)
        let btnBorder = dark ? NSColor(quartoHex: 0x3D4542) : NSColor(quartoHex: 0xC8C5BC)
        let accentTop = acc.blended(withFraction: 0.10, of: .white) ?? acc
        let accentBottom = acc.blended(withFraction: 0.12, of: .black) ?? acc
        let accentBorder = acc.blended(withFraction: 0.22, of: .black) ?? acc

        windowBackground = loadColor("windowBackgroundColor") { winBg }
        underPageBackground = loadColor("underPageBackgroundColor") { underBg }
        controlBackground = loadColor("controlBackgroundColor") { ctrlBg }
        titlebarBackground = loadColor("titlebarBackgroundColor") { tbTop }
        titlebarBottom = loadColor("titlebarBottomColor") { tbBottom }
        sidebarBackground = loadColor("sidebarBackgroundColor") { sideBg }
        label = loadColor("labelColor") { lbl }
        secondaryLabel = loadColor("secondaryLabelColor") { secLbl }
        tertiaryLabel = loadColor("tertiaryLabelColor") { terLbl }
        separator = loadColor("separatorColor") { sep }
        accent = loadColor("controlAccentColor") { acc }
        selectedContentBackground = loadColor("selectedContentBackgroundColor") { selBg }
        unemphasizedSelectedContentBackground = loadColor("unemphasizedSelectedContentBackgroundColor") { unselBg }
        link = loadColor("linkColor") { acc }
        controlButtonTop = loadColor("controlButtonTopColor") { btnTop }
        controlButtonBottom = loadColor("controlButtonBottomColor") { btnBottom }
        controlButtonBorder = loadColor("controlButtonBorderColor") { btnBorder }
        controlButtonAccentTop = accentTop
        controlButtonAccentBottom = accentBottom
        controlButtonAccentBorder = accentBorder
        systemRed = loadColor("systemRedColor") { dark ? NSColor(quartoHex: 0xFF5A52) : NSColor(quartoHex: 0xD8332A) }
        systemOrange = loadColor("systemOrangeColor") { dark ? NSColor(quartoHex: 0xF59E0B) : NSColor(quartoHex: 0xD97706) }
        systemGreen = loadColor("systemGreenColor") { dark ? NSColor(quartoHex: 0x34D399) : NSColor(quartoHex: 0x15803D) }
        systemBlue = loadColor("systemBlueColor") { acc }
        menuSelection = loadColor("selectedContentBackgroundColor") { selBg }

        revision += 1
        applyApplicationAppearance()
        if post {
            DispatchQueue.main.async {
                NotificationCenter.default.post(name: .quartoHarmonyRebuildNote, object: self)
            }
        }
    }

    /// Applies the application-wide appearance: Classic forces light Aqua,
    /// Modern follows the Harmony light/dark appearance.
    func applyApplicationAppearance() {
        let name: NSAppearance.Name = isClassic ? .aqua : (isDark ? .darkAqua : .aqua)
        if let app = NSApp, app.appearance?.name != name {
            app.appearance = NSAppearance(named: name)
        }
    }

    var windowAppearance: NSAppearance? {
        NSAppearance(named: isClassic ? .aqua : (isDark ? .darkAqua : .aqua))
    }
}

extension NSColor {
    convenience init(quartoHex hex: UInt32, alpha: CGFloat = 1) {
        self.init(srgbRed: CGFloat((hex >> 16) & 0xFF) / 255,
                  green: CGFloat((hex >> 8) & 0xFF) / 255,
                  blue: CGFloat(hex & 0xFF) / 255,
                  alpha: alpha)
    }

    func blended(withFraction fraction: CGFloat, of other: NSColor) -> NSColor? {
        guard let a = usingColorSpace(.sRGB), let b = other.usingColorSpace(.sRGB) else { return nil }
        let t = min(max(fraction, 0), 1)
        return NSColor(srgbRed: a.redComponent + (b.redComponent - a.redComponent) * t,
                       green: a.greenComponent + (b.greenComponent - a.greenComponent) * t,
                       blue: a.blueComponent + (b.blueComponent - a.blueComponent) * t,
                       alpha: a.alphaComponent + (b.alphaComponent - a.alphaComponent) * t)
    }
}
