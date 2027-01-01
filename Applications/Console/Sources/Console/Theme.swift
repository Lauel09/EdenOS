// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit
import Darwin

extension NSColor {
    convenience init(hex: UInt32, alpha: CGFloat = 1.0) {
        let r = CGFloat((hex >> 16) & 0xFF) / 255.0
        let g = CGFloat((hex >> 8) & 0xFF) / 255.0
        let b = CGFloat(hex & 0xFF) / 255.0
        self.init(srgbRed: r, green: g, blue: b, alpha: alpha)
    }

    func resolved(for appearance: NSAppearance) -> NSColor {
        var result = self
        appearance.performAsCurrentDrawingAppearance {
            result = self.usingColorSpace(.sRGB) ?? self
        }
        return result
    }

    func blended(with other: NSColor, fraction: CGFloat) -> NSColor {
        let a = self.usingColorSpace(.sRGB) ?? self
        let b = other.usingColorSpace(.sRGB) ?? other
        let t = min(max(fraction, 0), 1)
        return NSColor(
            srgbRed: a.redComponent + (b.redComponent - a.redComponent) * t,
            green: a.greenComponent + (b.greenComponent - a.greenComponent) * t,
            blue: a.blueComponent + (b.blueComponent - a.blueComponent) * t,
            alpha: a.alphaComponent + (b.alphaComponent - a.alphaComponent) * t
        )
    }
}

/// Live bridge to HarmonyShellUI / CoreUI theme tokens, metrics, and user preferences.
final class HarmonyThemeBridge {
    static let shared = HarmonyThemeBridge()
    static let didChangeNotification = Notification.Name("org.edenos.console.harmonyThemeDidChange")

    private typealias ResolveIdFn = @convention(c) (UnsafePointer<CChar>?, UnsafeMutablePointer<CChar>, Int) -> Bool
    private typealias CopyColorFn = @convention(c) (UnsafePointer<CChar>?, Int32, Int32, UnsafePointer<CChar>, UnsafeMutablePointer<Double>?, UnsafeMutablePointer<Double>?, UnsafeMutablePointer<Double>?, UnsafeMutablePointer<Double>?) -> Bool
    private typealias GetMetricFn = @convention(c) (UnsafePointer<CChar>?, UnsafePointer<CChar>, UnsafeMutablePointer<Double>) -> Bool
    private typealias GetStyleFn = @convention(c) (UnsafePointer<CChar>?, UnsafePointer<CChar>, UnsafeMutablePointer<CChar>, Int) -> Bool

    private typealias NotifyRegisterDispatchFn = @convention(c) (UnsafePointer<CChar>, UnsafeMutablePointer<Int32>, DispatchQueue, @escaping @convention(block) (Int32) -> Void) -> UInt32
    private typealias NotifyCancelFn = @convention(c) (Int32) -> UInt32

    private var coreUIHandle: UnsafeMutableRawPointer?
    private var resolveIdFn: ResolveIdFn?
    private var copyColorFn: CopyColorFn?
    private var getMetricFn: GetMetricFn?
    private var getStyleFn: GetStyleFn?
    private var notifyToken: Int32 = -1
    private var appearanceNotifyToken: Int32 = -1
    private var distributedThemeObserver: NSObjectProtocol?
    private var observing = false

    private(set) var themeId: String = "modern"
    private(set) var isDark: Bool = false
    private(set) var highContrast: Bool = false
    private(set) var accentIndex: Int32 = 0
    private(set) var reduceMotion: Bool = false
    private(set) var isClassic: Bool = false

    // Resolved metrics
    private(set) var controlCornerRadius: CGFloat = 6.0
    private(set) var cardCornerRadius: CGFloat = 8.0
    private(set) var borderWidth: CGFloat = 1.0
    private(set) var bevelStrength: CGFloat = 0.0
    private(set) var titlebarFontSize: CGFloat = 13.5
    private(set) var bodyFontSize: CGFloat = 13.0
    private(set) var captionFontSize: CGFloat = 11.5

    // Resolved semantic colors
    private(set) var windowBackground = NSColor(hex: 0xF6F5F1)
    private(set) var underPageBackground = NSColor(hex: 0xECEAE4)
    private(set) var controlBackground = NSColor(hex: 0xFFFFFF)
    private(set) var titlebarBackground = NSColor(hex: 0xF6F5F1)
    private(set) var titlebarBottom = NSColor(hex: 0xEBE9E2)
    private(set) var sidebarBackground = NSColor(hex: 0xEFEDE7)
    private(set) var label = NSColor(hex: 0x1A1D1B)
    private(set) var secondaryLabel = NSColor(hex: 0x5C635F)
    private(set) var tertiaryLabel = NSColor(hex: 0x7E8581)
    private(set) var separator = NSColor(hex: 0xD2CFC7)
    private(set) var accent = NSColor(hex: 0x0F766E)
    private(set) var selectedContentBackground = NSColor(hex: 0x0F766E, alpha: 0.16)
    private(set) var unemphasizedSelectedContentBackground = NSColor(hex: 0xD6D3CB)
    private(set) var link = NSColor(hex: 0x0F766E)
    private(set) var controlButtonTop = NSColor(hex: 0xFFFFFF)
    private(set) var controlButtonBottom = NSColor(hex: 0xEAE8E1)
    private(set) var controlButtonBorder = NSColor(hex: 0xC8C5BC)
    private(set) var systemRed = NSColor(hex: 0xD8332A)
    private(set) var systemOrange = NSColor(hex: 0xD97706)
    private(set) var systemGreen = NSColor(hex: 0x15803D)
    private(set) var systemBlue = NSColor(hex: 0x0F766E)

    private init() {
        loadCoreUISymbols()
        reload(notify: false)
    }

    private func loadCoreUISymbols() {
        let paths = [
            "/System/Library/PrivateFrameworks/CoreUI.framework/CoreUI",
            "/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI"
        ]
        for path in paths {
            if let h = dlopen(path, RTLD_LAZY | RTLD_LOCAL) {
                coreUIHandle = h
                if let sym = dlsym(h, "CUIHarmonyThemeResolveId") {
                    resolveIdFn = unsafeBitCast(sym, to: ResolveIdFn.self)
                }
                if let sym = dlsym(h, "CUIHarmonyThemeCopyColorForId") {
                    copyColorFn = unsafeBitCast(sym, to: CopyColorFn.self)
                }
                if let sym = dlsym(h, "CUIHarmonyThemeGetMetricForId") {
                    getMetricFn = unsafeBitCast(sym, to: GetMetricFn.self)
                }
                if let sym = dlsym(h, "CUIHarmonyThemeGetStyleForId") {
                    getStyleFn = unsafeBitCast(sym, to: GetStyleFn.self)
                }
                break
            }
        }
    }

    func startObserving() {
        guard !observing else { return }
        observing = true
        reload(notify: false)
        syncAppAppearance()

        let rtldDefault = UnsafeMutableRawPointer(bitPattern: -2)
        if let regSym = dlsym(rtldDefault, "notify_register_dispatch") {
            let regFn = unsafeBitCast(regSym, to: NotifyRegisterDispatchFn.self)
            var tok: Int32 = -1
            let status = "org.edenos.harmony.themeChanged".withCString { topic in
                regFn(topic, &tok, DispatchQueue.main) { [weak self] _ in
                    self?.reload(notify: true)
                }
            }
            if status == 0 {
                notifyToken = tok
            }
            var appTok: Int32 = -1
            let appStatus = "com.apple.Appearance.themeChanged".withCString { topic in
                regFn(topic, &appTok, DispatchQueue.main) { [weak self] _ in
                    self?.reload(notify: true)
                }
            }
            if appStatus == 0 {
                appearanceNotifyToken = appTok
            }
        }

        distributedThemeObserver = DistributedNotificationCenter.default().addObserver(
            forName: Notification.Name("AppleInterfaceThemeChangedNotification"),
            object: nil,
            queue: .main
        ) { [weak self] _ in
            self?.reload(notify: true)
        }
    }

    deinit {
        if let obs = distributedThemeObserver {
            DistributedNotificationCenter.default().removeObserver(obs)
        }
        let rtldDefault = UnsafeMutableRawPointer(bitPattern: -2)
        if let cancelSym = dlsym(rtldDefault, "notify_cancel") {
            let cancelFn = unsafeBitCast(cancelSym, to: NotifyCancelFn.self)
            if notifyToken >= 0 {
                _ = cancelFn(notifyToken)
            }
            if appearanceNotifyToken >= 0 {
                _ = cancelFn(appearanceNotifyToken)
            }
        }
    }

    private func appearanceEnum() -> Int32 {
        if highContrast {
            return isDark ? 3 : 2
        }
        return isDark ? 1 : 0
    }

    private func readPreferences() {
        let harmonyDomain = "org.edenos.Harmony" as CFString
        CFPreferencesAppSynchronize(harmonyDomain)
        CFPreferencesAppSynchronize(kCFPreferencesAnyApplication)

        var dark = false
        if let style = CFPreferencesCopyAppValue("AppleInterfaceStyle" as CFString, kCFPreferencesAnyApplication) as? String {
            dark = style.caseInsensitiveCompare("Dark") == .orderedSame
        } else if let env = ProcessInfo.processInfo.environment["EDEN_THEME_MODE"] {
            dark = env.caseInsensitiveCompare("dark") == .orderedSame
        } else if let app = NSApp?.effectiveAppearance {
            dark = app.bestMatch(from: [.aqua, .darkAqua]) == .darkAqua
        }
        isDark = dark

        var reqId = "modern"
        if let idVal = CFPreferencesCopyAppValue("ThemeId" as CFString, harmonyDomain) as? String, !idVal.isEmpty {
            reqId = idVal
        } else if let famNum = CFPreferencesCopyAppValue("ThemeFamily" as CFString, harmonyDomain) as? NSNumber {
            reqId = famNum.intValue == 1 ? "classic" : "modern"
        } else if let famStr = CFPreferencesCopyAppValue("ThemeFamily" as CFString, harmonyDomain) as? String, !famStr.isEmpty {
            reqId = famStr.lowercased()
        }

        if let resolveFn = resolveIdFn {
            var buf = [CChar](repeating: 0, count: 64)
            _ = reqId.withCString { cstr in
                resolveFn(cstr, &buf, buf.count)
            }
            let resolved = String(cString: buf)
            themeId = resolved.isEmpty ? "modern" : resolved
        } else {
            themeId = reqId.lowercased()
        }

        if let accNum = CFPreferencesCopyAppValue("AccentColor" as CFString, harmonyDomain) as? NSNumber {
            let v = accNum.int32Value
            accentIndex = (v >= 0 && v <= 5) ? v : 0
        } else {
            accentIndex = 0
        }

        if let hc = CFPreferencesCopyAppValue("IncreaseContrast" as CFString, harmonyDomain) as? NSNumber {
            highContrast = hc.boolValue
        } else {
            highContrast = false
        }

        if let rm = CFPreferencesCopyAppValue("ReduceMotion" as CFString, harmonyDomain) as? NSNumber {
            reduceMotion = rm.boolValue
        } else {
            reduceMotion = false
        }

        isClassic = themeId.caseInsensitiveCompare("classic") == .orderedSame
    }

    private func loadColor(_ token: String, fallback: NSColor) -> NSColor {
        guard let fn = copyColorFn else { return fallback }
        var r = 0.0, g = 0.0, b = 0.0, a = 1.0
        let app = appearanceEnum()
        let ok = themeId.withCString { tid in
            token.withCString { tok in
                fn(tid, app, accentIndex, tok, &r, &g, &b, &a)
            }
        }
        guard ok else { return fallback }
        return NSColor(srgbRed: CGFloat(r), green: CGFloat(g), blue: CGFloat(b), alpha: CGFloat(a))
    }

    private func loadMetric(_ name: String, fallback: CGFloat) -> CGFloat {
        guard let fn = getMetricFn else { return fallback }
        var v = 0.0
        let ok = themeId.withCString { tid in
            name.withCString { m in
                fn(tid, m, &v)
            }
        }
        guard ok, v.isFinite else { return fallback }
        return CGFloat(v)
    }

    private func fallbackAccent() -> NSColor {
        switch accentIndex {
        case 1: return NSColor(hex: isDark ? 0x65A30D : 0x4D7C0F) // Sage
        case 2: return NSColor(hex: isDark ? 0xD97706 : 0xB45309) // Amber
        case 3: return NSColor(hex: isDark ? 0xEA580C : 0xC2410C) // Terracotta
        case 4: return NSColor(hex: isDark ? 0x6366F1 : 0x4338CA) // Indigo
        case 5: return NSColor(hex: isDark ? 0x64748B : 0x475569) // Graphite
        default: return NSColor(hex: isDark ? 0x34B391 : 0x0F766E) // Teal/Jade
        }
    }

    func reload(notify: Bool) {
        readPreferences()

        let accFb = fallbackAccent()
        let winBgFb = isDark ? NSColor(hex: 0x181C1B) : NSColor(hex: 0xF6F5F1)
        let underBgFb = isDark ? NSColor(hex: 0x141716) : NSColor(hex: 0xECEAE4)
        let ctrlBgFb = isDark ? NSColor(hex: 0x1C211F) : NSColor(hex: 0xFFFFFF)
        let tbTopFb = isDark ? NSColor(hex: 0x222725) : NSColor(hex: 0xF6F5F1)
        let tbBotFb = isDark ? NSColor(hex: 0x1B1F1E) : NSColor(hex: 0xEBE9E2)
        let sideFb = isDark ? NSColor(hex: 0x1D2220) : NSColor(hex: 0xEFEDE7)
        let lblFb = isDark ? NSColor(hex: 0xE8ECEA) : NSColor(hex: 0x1A1D1B)
        let secLblFb = isDark ? NSColor(hex: 0x9CA6A1) : NSColor(hex: 0x5C635F)
        let terLblFb = isDark ? NSColor(hex: 0x7A847F) : NSColor(hex: 0x7E8581)
        let sepFb = isDark ? NSColor(hex: 0x323936) : NSColor(hex: 0xD2CFC7)
        let selFb = accFb.withAlphaComponent(isDark ? 0.34 : 0.20)
        let unselFb = isDark ? NSColor(hex: 0x2D3331) : NSColor(hex: 0xDDDAD2)

        windowBackground = loadColor("windowBackgroundColor", fallback: winBgFb)
        underPageBackground = loadColor("underPageBackgroundColor", fallback: underBgFb)
        controlBackground = loadColor("controlBackgroundColor", fallback: ctrlBgFb)
        titlebarBackground = loadColor("titlebarBackgroundColor", fallback: tbTopFb)
        titlebarBottom = loadColor("titlebarBottomColor", fallback: tbBotFb)
        sidebarBackground = loadColor("sidebarBackgroundColor", fallback: sideFb)
        label = loadColor("labelColor", fallback: lblFb)
        secondaryLabel = loadColor("secondaryLabelColor", fallback: secLblFb)
        tertiaryLabel = loadColor("tertiaryLabelColor", fallback: terLblFb)
        separator = loadColor("separatorColor", fallback: sepFb)
        accent = loadColor("controlAccentColor", fallback: accFb)
        selectedContentBackground = loadColor("selectedContentBackgroundColor", fallback: selFb)
        unemphasizedSelectedContentBackground = loadColor("unemphasizedSelectedContentBackgroundColor", fallback: unselFb)
        link = loadColor("linkColor", fallback: accFb)
        controlButtonTop = loadColor("controlButtonTopColor", fallback: ctrlBgFb)
        controlButtonBottom = loadColor("controlButtonBottomColor", fallback: tbBotFb)
        controlButtonBorder = loadColor("controlButtonBorderColor", fallback: sepFb)
        systemRed = loadColor("systemRedColor", fallback: isDark ? NSColor(hex: 0xFF5A52) : NSColor(hex: 0xD8332A))
        systemOrange = loadColor("systemOrangeColor", fallback: isDark ? NSColor(hex: 0xF59E0B) : NSColor(hex: 0xD97706))
        systemGreen = loadColor("systemGreenColor", fallback: NSColor(hex: isDark ? 0x34D399 : 0x15803D))
        systemBlue = loadColor("systemBlueColor", fallback: accFb)

        controlCornerRadius = max(2.0, loadMetric("controlCornerRadius", fallback: isClassic ? 4.0 : 6.0))
        cardCornerRadius = max(4.0, loadMetric("cardCornerRadius", fallback: isClassic ? 6.0 : 8.0))
        borderWidth = max(0.5, loadMetric("borderWidth", fallback: 1.0))
        bevelStrength = loadMetric("bevelStrength", fallback: isClassic ? 0.35 : 0.0)
        titlebarFontSize = max(11.0, loadMetric("titlebarFontSize", fallback: 13.5))
        bodyFontSize = max(11.0, loadMetric("bodyFontSize", fallback: 13.0))
        captionFontSize = max(10.0, loadMetric("captionFontSize", fallback: 11.5))

        if notify {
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

/// Console palette and typography backed by live HarmonyShellUI / CoreUI tokens.
enum Theme {
    private static var h: HarmonyThemeBridge { HarmonyThemeBridge.shared }

    private static func live(_ getter: @escaping (HarmonyThemeBridge) -> NSColor) -> NSColor {
        NSColor(name: nil) { _ in getter(HarmonyThemeBridge.shared) }
    }

    static var isDarkDrawing: Bool { h.isDark }
    static var isClassic: Bool { h.isClassic }
    static var controlCornerRadius: CGFloat { h.controlCornerRadius }
    static var bevelStrength: CGFloat { h.bevelStrength }
    static var borderWidth: CGFloat { h.borderWidth }

    // Window chrome
    static let toolbarTop = live { $0.titlebarBackground }
    static let toolbarBottom = live { $0.titlebarBottom }
    static let filterBar = live { $0.underPageBackground }
    static let filterBarTopLine = live { $0.separator }
    static let filterBarBottomLine = live { $0.separator }
    static let filterSegmentSelected = live { $0.accent.withAlphaComponent($0.isDark ? 0.32 : 0.18) }
    static let segmentSelectedText = live { $0.isDark ? $0.label : $0.accent }
    static let segmentText = live { $0.secondaryLabel }
    static let toolbarLabel = live { $0.secondaryLabel }
    static let toolbarIcon = live { $0.secondaryLabel }
    static let titleText = live { $0.label }
    static let disabledControl = live { $0.tertiaryLabel }
    static let accent = live { $0.accent }
    static let controlButtonTop = live { $0.controlButtonTop }
    static let controlButtonBottom = live { $0.controlButtonBottom }
    static let controlButtonBorder = live { $0.controlButtonBorder }

    // Sidebar
    static let sidebarBackground = live { $0.sidebarBackground }
    static let sidebarSelection = live { $0.accent.withAlphaComponent($0.isDark ? 0.30 : 0.18) }
    static let sidebarGroupText = live { $0.tertiaryLabel }
    static let sidebarText = live { $0.label }
    static let sidebarIcon = live { $0.secondaryLabel }
    static let divider = live { $0.separator }

    // Content
    static let contentBackground = live { $0.controlBackground }
    static let underPageBackground = live { $0.underPageBackground }
    static let text = live { $0.label }
    static let secondaryText = live { $0.secondaryLabel }
    static let metaText = live { $0.secondaryLabel }
    static let cellSecondaryText = live { $0.secondaryLabel }
    static let headerTop = live { $0.titlebarBackground }
    static let headerBottom = live { $0.titlebarBottom }
    static let headerSeparator = live { $0.separator }
    static let headerColumnSeparator = live { $0.separator.withAlphaComponent(0.75) }
    static let headerText = live { $0.secondaryLabel }
    static let rowSelection = live { $0.unemphasizedSelectedContentBackground }
    static let placeholderText = live { $0.secondaryLabel }
    static let subtleText = live { $0.tertiaryLabel }
    static let link = live { $0.link }
    static let controlTint = live { $0.secondaryLabel }
    static let splitRule = live { $0.separator }

    // Log level colours
    static let errorRed = live { $0.systemRed }
    static let faultYellow = live { $0.systemOrange }
    static let infoBlue = live { $0.systemBlue }

    static func font(_ size: CGFloat, weight: NSFont.Weight = .regular) -> NSFont {
        NSFont.systemFont(ofSize: size, weight: weight)
    }

    static func mono(_ size: CGFloat, weight: NSFont.Weight = .regular) -> NSFont {
        NSFont.monospacedSystemFont(ofSize: size, weight: weight)
    }

    static func monoDigits(_ size: CGFloat, weight: NSFont.Weight = .regular) -> NSFont {
        NSFont.monospacedDigitSystemFont(ofSize: size, weight: weight)
    }
}

/// Top-left origin view that also refreshes automatically on appearance or Harmony theme changes.
class FlippedView: NSView {
    private var themeObserver: NSObjectProtocol?

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        installThemeObserver()
    }

    required init?(coder: NSCoder) {
        super.init(coder: coder)
        installThemeObserver()
    }

    deinit {
        if let obs = themeObserver {
            NotificationCenter.default.removeObserver(obs)
        }
    }

    private func installThemeObserver() {
        themeObserver = NotificationCenter.default.addObserver(
            forName: HarmonyThemeBridge.didChangeNotification,
            object: nil,
            queue: .main
        ) { [weak self] _ in
            self?.needsDisplay = true
            self?.onAppearanceChange?()
        }
    }

    override var isFlipped: Bool { true }

    /// Called after the effective appearance or Harmony theme changed.
    var onAppearanceChange: (() -> Void)?

    override func viewDidChangeEffectiveAppearance() {
        super.viewDidChangeEffectiveAppearance()
        needsDisplay = true
        onAppearanceChange?()
    }

    /// Assigns a dynamic theme colour to the layer background, resolved for this view's appearance.
    func setLayerBackground(_ color: NSColor) {
        wantsLayer = true
        layer?.backgroundColor = color.resolved(for: effectiveAppearance).cgColor
    }
}

/// A crisp 1px (or 1pt) horizontal/vertical rule.
final class RuleView: NSView {
    var color: NSColor
    private var themeObserver: NSObjectProtocol?

    init(color: NSColor = Theme.divider) {
        self.color = color
        super.init(frame: .zero)
        wantsLayer = true
        translatesAutoresizingMaskIntoConstraints = false
        themeObserver = NotificationCenter.default.addObserver(
            forName: HarmonyThemeBridge.didChangeNotification,
            object: nil,
            queue: .main
        ) { [weak self] _ in
            self?.needsDisplay = true
        }
    }

    deinit {
        if let obs = themeObserver { NotificationCenter.default.removeObserver(obs) }
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override func viewDidChangeEffectiveAppearance() {
        super.viewDidChangeEffectiveAppearance()
        needsDisplay = true
    }

    override func draw(_ dirtyRect: NSRect) {
        color.setFill()
        bounds.fill()
    }
}

/// Simple rounded background used by the filter segmented control and pressed toolbar buttons.
final class RoundedBackgroundView: NSView {
    var fillColor: NSColor = .clear { didSet { needsDisplay = true } }
    var cornerRadius: CGFloat = Theme.controlCornerRadius { didSet { needsDisplay = true } }
    override var isFlipped: Bool { true }
    override func draw(_ dirtyRect: NSRect) {
        guard fillColor.alphaComponent > 0 else { return }
        fillColor.setFill()
        NSBezierPath(roundedRect: bounds, xRadius: cornerRadius, yRadius: cornerRadius).fill()
    }
}
