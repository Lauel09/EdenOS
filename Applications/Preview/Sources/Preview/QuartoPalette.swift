// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

/// Resolved visual tokens for the active Harmony theme.
///
/// When HarmonyShell (or `org.edenos.Harmony` preferences) selects **Classic**,
/// every token resolves to the app's original classic Preview chrome and
/// palette. For **Modern** (the default Harmony theme, and any non-classic
/// theme id), tokens come from Harmony's semantic colours and metric values,
/// and the window uses native Golden Gate AppKit chrome instead of the
/// custom-drawn classic titlebar.
enum QuartoPalette {
    private static var bridge: QuartoHarmonyLink { QuartoHarmonyLink.shared }

    /// Classic custom-drawn chrome; anything else is treated as Modern.
    static var isClassic: Bool { bridge.isClassic }
    static var isModern: Bool { !bridge.isClassic }
    static var isDark: Bool { bridge.isDark }
    static var accentColor: NSColor { bridge.accent }
    static var windowAppearance: NSAppearance? { bridge.windowAppearance }
    static var usesBackdropBlur: Bool { bridge.usesBackdropBlur }

    /// Liquid Glass views (`NSGlassEffectView`) exist on macOS 26 and later,
    /// and only Harmony Modern uses them when backdrop blur is enabled.
    static var usesLiquidGlass: Bool {
        guard isModern, bridge.usesBackdropBlur else { return false }
        if #available(macOS 26.0, *) { return true }
        return false
    }
    static var usesBlur: Bool { isModern && bridge.usesBackdropBlur }

    // MARK: Classic chrome metrics (Modern uses native AppKit metrics)

    static var titlebarHeight: CGFloat { 28 }
    static var toolbarHeight: CGFloat { 38 }
    static var chromeHeight: CGFloat { titlebarHeight + toolbarHeight }
    static var searchBarHeight: CGFloat { isClassic ? 32 : 36 }
    static var sidebarWidth: CGFloat { isClassic ? 258 : 248 }
    static var inspectorWidth: CGFloat { isClassic ? 280 : 300 }
    static var inspectorInset: CGFloat { isClassic ? 12 : 10 }
    static var markupBarHeight: CGFloat { isClassic ? 38 : 54 }
    static let minimumWindowSize = NSSize(width: 640, height: 420)

    // MARK: Classic palette (used unchanged for the Classic theme)

    private static let classicChromeTop = NSColor(calibratedWhite: 0.955, alpha: 1)
    private static let classicChromeUpper = NSColor(calibratedWhite: 0.915, alpha: 1)
    private static let classicChromeMid = NSColor(calibratedWhite: 0.865, alpha: 1)
    private static let classicChromeBottom = NSColor(calibratedWhite: 0.785, alpha: 1)
    private static let classicChromeHairline = NSColor(calibratedWhite: 0.54, alpha: 1)
    private static let classicChromeTitleDivider = NSColor(calibratedWhite: 0.72, alpha: 0.55)
    private static let classicButtonTop = NSColor(calibratedWhite: 0.992, alpha: 1)
    private static let classicButtonUpper = NSColor(calibratedWhite: 0.955, alpha: 1)
    private static let classicButtonBottom = NSColor(calibratedWhite: 0.855, alpha: 1)
    private static let classicButtonPressedTop = NSColor(calibratedWhite: 0.76, alpha: 1)
    private static let classicButtonPressedBottom = NSColor(calibratedWhite: 0.84, alpha: 1)
    private static let classicButtonBorder = NSColor(calibratedWhite: 0.58, alpha: 1)
    private static let classicButtonBorderSoft = NSColor(calibratedWhite: 0.68, alpha: 1)
    private static let classicButtonGlyph = NSColor(calibratedWhite: 0.24, alpha: 1)
    private static let classicButtonGlyphDisabled = NSColor(calibratedWhite: 0.56, alpha: 1)
    private static let classicButtonActiveTop = NSColor(calibratedRed: 0.45, green: 0.66, blue: 0.95, alpha: 1)
    private static let classicButtonActiveBottom = NSColor(calibratedRed: 0.25, green: 0.48, blue: 0.88, alpha: 1)
    private static let classicButtonActiveBorder = NSColor(calibratedRed: 0.18, green: 0.36, blue: 0.70, alpha: 1)
    private static let classicAccent = NSColor(calibratedRed: 0.20, green: 0.45, blue: 0.88, alpha: 1)
    private static let classicCanvas = NSColor(calibratedWhite: 0.45, alpha: 1)
    private static let classicCanvasLight = NSColor(calibratedWhite: 0.52, alpha: 1)
    private static let classicSidebarBackground = NSColor(calibratedWhite: 0.895, alpha: 1)
    private static let classicSidebarHeaderTop = NSColor(calibratedWhite: 0.85, alpha: 1)
    private static let classicSidebarHeaderBottom = NSColor(calibratedWhite: 0.78, alpha: 1)
    private static let classicSidebarSeparator = NSColor(calibratedWhite: 0.61, alpha: 1)
    private static let classicSidebarRowSeparator = NSColor(calibratedWhite: 0.74, alpha: 1)
    private static let classicOptionsTop = NSColor(calibratedWhite: 0.925, alpha: 1)
    private static let classicOptionsBottom = NSColor(calibratedWhite: 0.855, alpha: 1)
    private static let classicOptionsSeparator = NSColor(calibratedWhite: 0.60, alpha: 1)
    private static let classicSegmentedTrack = NSColor(calibratedWhite: 0.79, alpha: 1)
    private static let classicSegmentedSelectedTop = NSColor(calibratedWhite: 0.52, alpha: 1)
    private static let classicSegmentedSelectedBottom = NSColor(calibratedWhite: 0.43, alpha: 1)
    private static let classicSelectionTop = NSColor(calibratedRed: 0.37, green: 0.62, blue: 0.95, alpha: 1)
    private static let classicSelectionBottom = NSColor(calibratedRed: 0.19, green: 0.43, blue: 0.86, alpha: 1)
    private static let classicTitleText = NSColor(calibratedWhite: 0.12, alpha: 1)
    private static let classicPrimaryText = NSColor(calibratedWhite: 0.16, alpha: 1)
    private static let classicSecondaryText = NSColor(calibratedWhite: 0.38, alpha: 1)
    private static let classicTertiaryText = NSColor(calibratedWhite: 0.50, alpha: 1)
    private static let classicSelectedText = NSColor.white
    private static let classicSelectedSecondaryText = NSColor(calibratedWhite: 0.92, alpha: 1)
    private static let classicInspectorCard = NSColor(calibratedWhite: 0.0, alpha: 0.055)
    private static let classicInspectorValue = NSColor(calibratedWhite: 0.38, alpha: 1)
    private static let classicHairline = NSColor(calibratedWhite: 0.65, alpha: 1)
    private static let classicHighlightYellow = NSColor(calibratedRed: 1.0, green: 0.86, blue: 0.16, alpha: 1)

    // MARK: Chrome and controls (resolved per theme)

    static var chromeTop: NSColor { isClassic ? classicChromeTop : bridge.titlebarBackground }
    static var chromeUpper: NSColor { isClassic ? classicChromeUpper : bridge.titlebarBackground }
    static var chromeMid: NSColor { isClassic ? classicChromeMid : bridge.titlebarBottom }
    static var chromeBottom: NSColor { isClassic ? classicChromeBottom : bridge.titlebarBottom }
    static var chromeHairline: NSColor { isClassic ? classicChromeHairline : bridge.separator }
    static var chromeTitleDivider: NSColor { isClassic ? classicChromeTitleDivider : bridge.separator.withAlphaComponent(0.6) }

    static var buttonTop: NSColor { isClassic ? classicButtonTop : bridge.controlButtonTop }
    static var buttonUpper: NSColor { isClassic ? classicButtonUpper : bridge.controlButtonTop }
    static var buttonBottom: NSColor { isClassic ? classicButtonBottom : bridge.controlButtonBottom }
    static var buttonPressedTop: NSColor { isClassic ? classicButtonPressedTop : bridge.accent.withAlphaComponent(0.24) }
    static var buttonPressedBottom: NSColor { isClassic ? classicButtonPressedBottom : bridge.accent.withAlphaComponent(0.18) }
    static var buttonBorder: NSColor { isClassic ? classicButtonBorder : bridge.controlButtonBorder }
    static var buttonBorderSoft: NSColor { isClassic ? classicButtonBorderSoft : bridge.separator.withAlphaComponent(0.6) }
    static var buttonGlyph: NSColor { isClassic ? classicButtonGlyph : bridge.label }
    static var buttonGlyphDisabled: NSColor { isClassic ? classicButtonGlyphDisabled : bridge.tertiaryLabel.withAlphaComponent(0.7) }
    static var buttonActiveTop: NSColor { isClassic ? classicButtonActiveTop : bridge.controlButtonAccentTop }
    static var buttonActiveBottom: NSColor { isClassic ? classicButtonActiveBottom : bridge.controlButtonAccentBottom }
    static var buttonActiveBorder: NSColor { isClassic ? classicButtonActiveBorder : bridge.controlButtonAccentBorder }

    static var accent: NSColor { isClassic ? classicAccent : bridge.accent }
    static var accentSoft: NSColor { accent.withAlphaComponent(0.35) }

    // MARK: Surfaces

    static var canvas: NSColor { isClassic ? classicCanvas : bridge.underPageBackground }
    static var canvasLight: NSColor { isClassic ? classicCanvasLight : bridge.underPageBackground }
    static var sidebarBackground: NSColor {
        if isClassic { return classicSidebarBackground }
        return usesBlur ? .clear : bridge.sidebarBackground
    }
    static var sidebarSolidBackground: NSColor { isClassic ? classicSidebarBackground : bridge.sidebarBackground }
    static var sidebarHeaderTop: NSColor { isClassic ? classicSidebarHeaderTop : .clear }
    static var sidebarHeaderBottom: NSColor { isClassic ? classicSidebarHeaderBottom : .clear }
    static var sidebarSeparator: NSColor { isClassic ? classicSidebarSeparator : bridge.separator.withAlphaComponent(0.7) }
    static var sidebarRowSeparator: NSColor { isClassic ? classicSidebarRowSeparator : bridge.separator.withAlphaComponent(0.45) }
    static var optionsTop: NSColor { isClassic ? classicOptionsTop : bridge.titlebarBackground }
    static var optionsBottom: NSColor { isClassic ? classicOptionsBottom : bridge.titlebarBottom }
    static var optionsSeparator: NSColor { isClassic ? classicOptionsSeparator : bridge.separator.withAlphaComponent(0.7) }
    static var segmentedTrack: NSColor { isClassic ? classicSegmentedTrack : bridge.unemphasizedSelectedContentBackground }
    static var segmentedSelectedTop: NSColor { isClassic ? classicSegmentedSelectedTop : bridge.accent.withAlphaComponent(0.22) }
    static var segmentedSelectedBottom: NSColor { isClassic ? classicSegmentedSelectedBottom : bridge.accent.withAlphaComponent(0.22) }

    static var selectionGradientTop: NSColor {
        isClassic ? classicSelectionTop : bridge.selectedContentBackground
    }
    static var selectionGradientBottom: NSColor {
        isClassic ? classicSelectionBottom : bridge.selectedContentBackground
    }

    static var titleText: NSColor { isClassic ? classicTitleText : bridge.label }
    static var primaryText: NSColor { isClassic ? classicPrimaryText : bridge.label }
    static var secondaryText: NSColor { isClassic ? classicSecondaryText : bridge.secondaryLabel }
    static var tertiaryText: NSColor { isClassic ? classicTertiaryText : bridge.tertiaryLabel }
    static var selectedText: NSColor { isClassic ? classicSelectedText : bridge.label }
    static var selectedSecondaryText: NSColor { isClassic ? classicSelectedSecondaryText : bridge.secondaryLabel }

    static var inspectorCard: NSColor {
        isClassic ? classicInspectorCard : (bridge.isDark ? NSColor(calibratedWhite: 1, alpha: 0.08) : NSColor(calibratedWhite: 1, alpha: 0.50))
    }
    static var inspectorValue: NSColor { isClassic ? classicInspectorValue : bridge.secondaryLabel }
    static var hairline: NSColor { isClassic ? classicHairline : bridge.separator }
    static var separator: NSColor { isClassic ? classicHairline : bridge.separator }

    static var highlightYellow: NSColor { classicHighlightYellow }

    static var annotationPalette: [(String, NSColor)] {
        if isClassic {
            return [
                ("Red", NSColor(calibratedRed: 0.93, green: 0.25, blue: 0.22, alpha: 1)),
                ("Orange", NSColor(calibratedRed: 0.98, green: 0.56, blue: 0.14, alpha: 1)),
                ("Yellow", NSColor(calibratedRed: 1.0, green: 0.82, blue: 0.16, alpha: 1)),
                ("Green", NSColor(calibratedRed: 0.26, green: 0.72, blue: 0.34, alpha: 1)),
                ("Blue", NSColor(calibratedRed: 0.17, green: 0.48, blue: 0.95, alpha: 1)),
                ("Purple", NSColor(calibratedRed: 0.62, green: 0.37, blue: 0.92, alpha: 1)),
                ("Black", NSColor(calibratedWhite: 0.10, alpha: 1)),
                ("White", NSColor(calibratedWhite: 0.96, alpha: 1)),
            ]
        }
        return [
            ("Red", bridge.systemRed),
            ("Orange", bridge.systemOrange),
            ("Yellow", NSColor(quartoHex: 0xFFCC00)),
            ("Green", bridge.systemGreen),
            ("Blue", NSColor(quartoHex: bridge.isDark ? 0x4A9BFF : 0x0A7AFF)),
            ("Purple", NSColor(quartoHex: bridge.isDark ? 0xC48CFF : 0x9B51E0)),
            ("Black", bridge.isDark ? NSColor(calibratedWhite: 0.90, alpha: 1) : NSColor(calibratedWhite: 0.10, alpha: 1)),
            ("White", bridge.isDark ? NSColor(calibratedWhite: 0.10, alpha: 1) : NSColor(calibratedWhite: 0.96, alpha: 1)),
        ]
    }

    static var markerPalette: [(String, NSColor)] {
        let colors: [(String, UInt32)] = [
            ("Yellow", 0xFFE14D), ("Green", 0x7CE36D), ("Blue", 0x6BC1FF), ("Pink", 0xFF77C8), ("Purple", 0xC38BFF),
        ]
        if isClassic {
            return [
                ("Yellow", NSColor(calibratedRed: 1.0, green: 0.90, blue: 0.25, alpha: 1)),
                ("Green", NSColor(calibratedRed: 0.55, green: 0.93, blue: 0.48, alpha: 1)),
                ("Blue", NSColor(calibratedRed: 0.48, green: 0.76, blue: 1.0, alpha: 1)),
                ("Pink", NSColor(calibratedRed: 1.0, green: 0.47, blue: 0.76, alpha: 1)),
                ("Purple", NSColor(calibratedRed: 0.74, green: 0.55, blue: 1.0, alpha: 1)),
            ]
        }
        return colors.map { ($0.0, NSColor(quartoHex: $0.1)) }
    }
}

func quartoEtchedLabel(_ text: String, font: NSFont, color: NSColor, alignment: NSTextAlignment = .left) -> NSTextField {
    let field = NSTextField(labelWithString: text)
    field.font = font
    field.textColor = color
    field.alignment = alignment
    field.lineBreakMode = .byTruncatingTail
    field.maximumNumberOfLines = 1
    field.translatesAutoresizingMaskIntoConstraints = false
    field.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
    field.setContentHuggingPriority(.defaultHigh, for: .horizontal)
    return field
}

func quartoPushButton(image: NSImage?, title: String = "", target: AnyObject?, action: Selector?) -> NSButton {
    let button = NSButton(title: title, image: image ?? NSImage(), target: target, action: action)
    button.isBordered = false
    button.imagePosition = image == nil ? .noImage : (title.isEmpty ? .imageOnly : .imageLeading)
    button.imageScaling = .scaleProportionallyDown
    button.translatesAutoresizingMaskIntoConstraints = false
    return button
}

extension NSLayoutConstraint {
    @discardableResult
    func activate() -> NSLayoutConstraint {
        isActive = true
        return self
    }
}

extension NSView {
    func quartoPinEdges(to other: NSView, insets: NSEdgeInsets = NSEdgeInsets()) {
        translatesAutoresizingMaskIntoConstraints = false
        NSLayoutConstraint.activate([
            leadingAnchor.constraint(equalTo: other.leadingAnchor, constant: insets.left),
            trailingAnchor.constraint(equalTo: other.trailingAnchor, constant: -insets.right),
            topAnchor.constraint(equalTo: other.topAnchor, constant: insets.top),
            bottomAnchor.constraint(equalTo: other.bottomAnchor, constant: -insets.bottom),
        ])
    }

    func quartoFillBackdrop(_ color: NSColor) {
        wantsLayer = true
        layer?.backgroundColor = color.cgColor
    }
}

/// An NSView whose coordinate system starts at the top-left, used for scroll view documents.
class QuartoUprightView: NSView {
    override var isFlipped: Bool { true }
}
