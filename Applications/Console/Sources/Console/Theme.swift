// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

extension NSColor {
    convenience init(hex: UInt32, alpha: CGFloat = 1.0) {
        let r = CGFloat((hex >> 16) & 0xFF) / 255.0
        let g = CGFloat((hex >> 8) & 0xFF) / 255.0
        let b = CGFloat(hex & 0xFF) / 255.0
        self.init(srgbRed: r, green: g, blue: b, alpha: alpha)
    }

    /// Resolves a (possibly dynamic) colour for a concrete appearance, e.g. before turning it
    /// into a CGColor for a layer.
    func resolved(for appearance: NSAppearance) -> NSColor {
        var result = self
        appearance.performAsCurrentDrawingAppearance {
            result = self.usingColorSpace(.sRGB) ?? self
        }
        return result
    }
}

/// Console palette and fonts. Every colour is dynamic: the app follows the system appearance
/// (light Aqua or Dark Aqua) and switches live when macOS does.
enum Theme {
    // MARK: Dynamic colour helper

    static func dynamic(light: UInt32, dark: UInt32) -> NSColor {
        NSColor(name: nil) { appearance in
            let isDark = appearance.bestMatch(from: [.aqua, .darkAqua]) == .darkAqua
            return NSColor(hex: isDark ? dark : light)
        }
    }

    static var isDarkDrawing: Bool {
        NSAppearance.currentDrawing().bestMatch(from: [.aqua, .darkAqua]) == .darkAqua
    }

    // Window chrome
    static let toolbarTop = dynamic(light: 0xF7F7F7, dark: 0x2B2B2D)
    static let toolbarBottom = dynamic(light: 0xF0F0F0, dark: 0x252527)
    static let filterBar = dynamic(light: 0xE3E3E3, dark: 0x212123)
    static let filterBarTopLine = dynamic(light: 0xC9C9C9, dark: 0x3A3A3C)
    static let filterBarBottomLine = dynamic(light: 0xA6A6A6, dark: 0x121212)
    static let filterSegmentSelected = dynamic(light: 0xB9B9B9, dark: 0x4A4A4D)
    static let segmentSelectedText = dynamic(light: 0x161616, dark: 0xFFFFFF)
    static let segmentText = dynamic(light: 0x2B2B2B, dark: 0xC4C4C6)
    static let toolbarLabel = dynamic(light: 0x4C4C4C, dark: 0xC8C8CA)
    static let toolbarIcon = dynamic(light: 0x555555, dark: 0xC8C8CA)
    static let titleText = dynamic(light: 0x1A1A1A, dark: 0xE8E8EA)
    static let disabledControl = dynamic(light: 0xA9A9A9, dark: 0x656567)

    // Sidebar
    static let sidebarBackground = dynamic(light: 0xECECEC, dark: 0x28282A)
    static let sidebarSelection = dynamic(light: 0xC8C8C8, dark: 0x3F3F43)
    static let sidebarGroupText = dynamic(light: 0x6A6A6A, dark: 0x9C9C9E)
    static let sidebarText = dynamic(light: 0x1C1C1C, dark: 0xE6E6E8)
    static let sidebarIcon = dynamic(light: 0x2B2B2B, dark: 0xD8D8DA)
    static let divider = dynamic(light: 0xBDBDBD, dark: 0x3A3A3C)

    // Content
    static let contentBackground = dynamic(light: 0xFFFFFF, dark: 0x1E1E1E)
    static let text = dynamic(light: 0x1E1E1E, dark: 0xE6E6E6)
    static let secondaryText = dynamic(light: 0x6A6A6A, dark: 0xA5A5A7)
    static let metaText = dynamic(light: 0x303030, dark: 0xC6C6C8)
    static let cellSecondaryText = dynamic(light: 0x2A2A2A, dark: 0xC4C4C6)
    static let headerTop = dynamic(light: 0xF7F7F7, dark: 0x2A2A2C)
    static let headerBottom = dynamic(light: 0xE7E7E7, dark: 0x252527)
    static let headerSeparator = dynamic(light: 0xC4C4C4, dark: 0x111111)
    static let headerColumnSeparator = dynamic(light: 0xCFCFCF, dark: 0x3A3A3C)
    static let headerText = dynamic(light: 0x333333, dark: 0xC6C6C8)
    static let rowSelection = dynamic(light: 0xD4D4D4, dark: 0x3E3E42)
    static let placeholderText = dynamic(light: 0x7C7C7C, dark: 0x8E8E93)
    static let subtleText = dynamic(light: 0x8A8A8A, dark: 0x8E8E93)
    static let link = dynamic(light: 0x0A64C8, dark: 0x4AA3FF)
    static let controlTint = dynamic(light: 0x474747, dark: 0xC8C8CA)
    static let splitRule = dynamic(light: 0xC8C8C8, dark: 0x111111)

    // Log level colours
    static let errorRed = dynamic(light: 0xD8332A, dark: 0xFF453A)
    static let faultYellow = dynamic(light: 0xE5A50A, dark: 0xFFD60A)
    static let infoBlue = dynamic(light: 0x2D7FF0, dark: 0x4AA3FF)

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

/// Top-left origin view so layout code reads naturally. Also centralises live appearance updates:
/// when macOS switches between light and dark, custom-drawn views redraw and layer colours refresh.
class FlippedView: NSView {
    override var isFlipped: Bool { true }

    /// Called after the effective appearance changed so layer-backed colours can be re-applied.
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
    init(color: NSColor = Theme.divider) {
        self.color = color
        super.init(frame: .zero)
        wantsLayer = true
        translatesAutoresizingMaskIntoConstraints = false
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
    var cornerRadius: CGFloat = 5 { didSet { needsDisplay = true } }
    override var isFlipped: Bool { true }
    override func draw(_ dirtyRect: NSRect) {
        guard fillColor.alphaComponent > 0 else { return }
        fillColor.setFill()
        NSBezierPath(roundedRect: bounds, xRadius: cornerRadius, yRadius: cornerRadius).fill()
    }
}
