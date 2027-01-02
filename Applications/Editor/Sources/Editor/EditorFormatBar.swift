// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

protocol EditorFormatBarDelegate: AnyObject {
    func formatBar(_ bar: EditorFormatBar, didSelectParagraphStyle preset: EditorFormatBar.StylePreset)
    func formatBar(_ bar: EditorFormatBar, didSelectFontFamily family: String)
    func formatBar(_ bar: EditorFormatBar, didSelectTypeface typeface: EditorFormatBar.Typeface)
    func formatBar(_ bar: EditorFormatBar, didSelectFontSize size: CGFloat)
    func formatBarDidToggleBold(_ bar: EditorFormatBar)
    func formatBarDidToggleItalic(_ bar: EditorFormatBar)
    func formatBarDidToggleUnderline(_ bar: EditorFormatBar)
    func formatBarDidToggleStrikethrough(_ bar: EditorFormatBar)
    func formatBar(_ bar: EditorFormatBar, didSelectTextColor color: NSColor)
    func formatBar(_ bar: EditorFormatBar, didSelectHighlightColor color: NSColor?)
    func formatBar(_ bar: EditorFormatBar, didSelectAlignment alignment: NSTextAlignment)
    func formatBar(_ bar: EditorFormatBar, didSelectLineSpacing multiple: CGFloat)
    func formatBar(_ bar: EditorFormatBar, didSelectListStyle listStyle: EditorFormatBar.ListStyle)
}

/// Theme-aware formatting toolbar for Editor.
///
/// Renders Harmony Modern (dark/light flat rounded controls in modern order)
/// and Harmony Classic (OS X 10.9 Mavericks metallic bevelled controls in
/// Mavericks order).
final class EditorFormatBar: NSView {
    enum StylePreset: String, CaseIterable {
        case defaultStyle = "Default"
        case title = "Title"
        case heading = "Heading"
        case subheading = "Subheading"
        case body = "Body"
        case monospace = "Monospace"
    }

    enum Typeface: String, CaseIterable {
        case regular = "Regular"
        case bold = "Bold"
        case italic = "Italic"
        case boldItalic = "Bold Italic"
    }

    enum ListStyle: String, CaseIterable {
        case none = "None"
        case bullet = "•  Bullet"
        case hyphen = "-  Hyphen"
        case numbered = "1. Numbered"
    }

    static let fontFamilies: [String] = [
        "Helvetica",
        "Arial",
        "Times New Roman",
        "Georgia",
        "Courier New",
        "Menlo",
        "System"
    ]

    static let fontSizes: [CGFloat] = [9, 10, 11, 12, 13, 14, 16, 18, 24, 36, 48, 64]
    static let lineSpacings: [CGFloat] = [0.8, 1.0, 1.15, 1.5, 2.0]

    weak var delegate: EditorFormatBarDelegate?

    var currentFontFamily: String = "Helvetica"
    var currentTypeface: Typeface = .regular
    var currentFontSize: CGFloat = 14
    var isBold: Bool = false
    var isItalic: Bool = false
    var isUnderline: Bool = false
    var isStrikethrough: Bool = false
    var currentTextColor: NSColor = .textColor
    var currentHighlightColor: NSColor? = nil
    var currentAlignment: NSTextAlignment = .left
    var currentLineSpacing: CGFloat = 1.0

    private enum HitItem {
        case stylePopup
        case fontFamilyPopup
        case typefacePopup
        case fontSizePopup
        case bold
        case italic
        case underline
        case strikethrough
        case textColor
        case highlightColor
        case align(NSTextAlignment)
        case listsPopup
        case lineSpacingPopup
    }

    private struct ControlRect {
        let item: HitItem
        let rect: NSRect
    }

    private var controlRects: [ControlRect] = []
    private var hoveredIndex: Int? = nil

    var preferredHeight: CGFloat {
        HarmonyTheme.shared.isClassic ? 32 : 36
    }

    override var isFlipped: Bool { true }

    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }

    func sync(from textView: NSTextView) {
        let attrs: [NSAttributedString.Key: Any]
        let sel = textView.selectedRange()
        if sel.length > 0, let storage = textView.textStorage, sel.location < storage.length {
            attrs = storage.attributes(at: sel.location, effectiveRange: nil)
        } else {
            attrs = textView.typingAttributes
        }

        var newFontFamily = currentFontFamily
        var newFontSize = currentFontSize
        var newBold = isBold
        var newItalic = isItalic
        var newTypeface = currentTypeface
        if let font = attrs[.font] as? NSFont {
            newFontFamily = font.familyName ?? "Helvetica"
            newFontSize = font.pointSize
            let traits = NSFontManager.shared.traits(of: font)
            newBold = traits.contains(.boldFontMask)
            newItalic = traits.contains(.italicFontMask)
            if newBold && newItalic {
                newTypeface = .boldItalic
            } else if newBold {
                newTypeface = .bold
            } else if newItalic {
                newTypeface = .italic
            } else {
                newTypeface = .regular
            }
        }

        let newUnderline = ((attrs[.underlineStyle] as? Int) ?? 0) != 0
        let newStrikethrough = ((attrs[.strikethroughStyle] as? Int) ?? 0) != 0

        let newTextColor: NSColor
        if let fg = attrs[.foregroundColor] as? NSColor {
            newTextColor = fg
        } else {
            let theme = HarmonyTheme.shared
            newTextColor = theme.isDark ? NSColor(hex: 0xECECEC) : .black
        }
        let newHighlightColor = attrs[.backgroundColor] as? NSColor

        let newAlignment: NSTextAlignment
        let newLineSpacing: CGFloat
        if let para = attrs[.paragraphStyle] as? NSParagraphStyle {
            newAlignment = para.alignment
            newLineSpacing = para.lineHeightMultiple > 0.01 ? para.lineHeightMultiple : 1.0
        } else {
            newAlignment = .left
            newLineSpacing = 1.0
        }

        let highlightChanged: Bool
        switch (currentHighlightColor, newHighlightColor) {
        case (nil, nil):
            highlightChanged = false
        case let (a?, b?):
            highlightChanged = !a.isEqual(b)
        default:
            highlightChanged = true
        }

        let changed =
            newFontFamily != currentFontFamily ||
            abs(newFontSize - currentFontSize) > 0.01 ||
            newBold != isBold ||
            newItalic != isItalic ||
            newTypeface != currentTypeface ||
            newUnderline != isUnderline ||
            newStrikethrough != isStrikethrough ||
            !newTextColor.isEqual(currentTextColor) ||
            highlightChanged ||
            newAlignment != currentAlignment ||
            abs(newLineSpacing - currentLineSpacing) > 0.01

        guard changed else { return }

        currentFontFamily = newFontFamily
        currentFontSize = newFontSize
        isBold = newBold
        isItalic = newItalic
        currentTypeface = newTypeface
        isUnderline = newUnderline
        isStrikethrough = newStrikethrough
        currentTextColor = newTextColor
        currentHighlightColor = newHighlightColor
        currentAlignment = newAlignment
        currentLineSpacing = newLineSpacing
        needsDisplay = true
    }

    // MARK: Layout computation

    private func computeLayout() -> [ControlRect] {
        let classic = HarmonyTheme.shared.isClassic
        let h: CGFloat = classic ? 22 : 24
        let y: CGFloat = floor((bounds.height - h) * 0.5)
        var x: CGFloat = 8
        let gap: CGFloat = classic ? 6 : 7
        var rects: [ControlRect] = []

        if classic {
            // Mavericks order:
            // [¶ ▾] [Helvetica ↕] [Regular ↕] [12 ▾] [Fg][Bg] [B|I|U] [L|C|J|R] [1.0 ↕] [Lists ▾]
            rects.append(ControlRect(item: .stylePopup, rect: NSRect(x: x, y: y, width: 38, height: h)))
            x += 38 + gap

            rects.append(ControlRect(item: .fontFamilyPopup, rect: NSRect(x: x, y: y, width: 112, height: h)))
            x += 112 + gap

            rects.append(ControlRect(item: .typefacePopup, rect: NSRect(x: x, y: y, width: 90, height: h)))
            x += 90 + gap

            rects.append(ControlRect(item: .fontSizePopup, rect: NSRect(x: x, y: y, width: 52, height: h)))
            x += 52 + gap

            rects.append(ControlRect(item: .textColor, rect: NSRect(x: x, y: y, width: 26, height: h)))
            x += 26 + 3
            rects.append(ControlRect(item: .highlightColor, rect: NSRect(x: x, y: y, width: 26, height: h)))
            x += 26 + gap

            let biuW: CGFloat = 24
            rects.append(ControlRect(item: .bold, rect: NSRect(x: x, y: y, width: biuW, height: h)))
            rects.append(ControlRect(item: .italic, rect: NSRect(x: x + biuW, y: y, width: biuW, height: h)))
            rects.append(ControlRect(item: .underline, rect: NSRect(x: x + biuW * 2, y: y, width: biuW, height: h)))
            x += biuW * 3 + gap

            let alW: CGFloat = 24
            let alignments: [NSTextAlignment] = [.left, .center, .justified, .right]
            for (idx, al) in alignments.enumerated() {
                rects.append(ControlRect(item: .align(al), rect: NSRect(x: x + CGFloat(idx) * alW, y: y, width: alW, height: h)))
            }
            x += alW * 4 + gap

            rects.append(ControlRect(item: .lineSpacingPopup, rect: NSRect(x: x, y: y, width: 54, height: h)))
            x += 54 + gap

            rects.append(ControlRect(item: .listsPopup, rect: NSRect(x: x, y: y, width: 42, height: h)))
        } else {
            // Harmony Modern order:
            // [¶ ⌄] [B|I|U|S] [Fg][Bg] [Helvetica ↕] [Regular ↕] [14 ⌄] [L|C|R|J] [Lists ⌄] [1.0 ↕]
            rects.append(ControlRect(item: .stylePopup, rect: NSRect(x: x, y: y, width: 40, height: h)))
            x += 40 + gap

            let segW: CGFloat = 23
            rects.append(ControlRect(item: .bold, rect: NSRect(x: x, y: y, width: segW, height: h)))
            rects.append(ControlRect(item: .italic, rect: NSRect(x: x + segW, y: y, width: segW, height: h)))
            rects.append(ControlRect(item: .underline, rect: NSRect(x: x + segW * 2, y: y, width: segW, height: h)))
            rects.append(ControlRect(item: .strikethrough, rect: NSRect(x: x + segW * 3, y: y, width: segW, height: h)))
            x += segW * 4 + gap

            rects.append(ControlRect(item: .textColor, rect: NSRect(x: x, y: y, width: 24, height: h)))
            x += 24 + 4
            rects.append(ControlRect(item: .highlightColor, rect: NSRect(x: x, y: y, width: 24, height: h)))
            x += 24 + gap

            rects.append(ControlRect(item: .fontFamilyPopup, rect: NSRect(x: x, y: y, width: 102, height: h)))
            x += 102 + gap

            rects.append(ControlRect(item: .typefacePopup, rect: NSRect(x: x, y: y, width: 86, height: h)))
            x += 86 + gap

            rects.append(ControlRect(item: .fontSizePopup, rect: NSRect(x: x, y: y, width: 52, height: h)))
            x += 52 + gap

            let alW: CGFloat = 25
            let alignments: [NSTextAlignment] = [.left, .center, .right, .justified]
            for (idx, al) in alignments.enumerated() {
                rects.append(ControlRect(item: .align(al), rect: NSRect(x: x + CGFloat(idx) * alW, y: y, width: alW, height: h)))
            }
            x += alW * 4 + gap

            rects.append(ControlRect(item: .listsPopup, rect: NSRect(x: x, y: y, width: 44, height: h)))
            x += 44 + gap

            rects.append(ControlRect(item: .lineSpacingPopup, rect: NSRect(x: x, y: y, width: 54, height: h)))
        }

        return rects
    }

    // MARK: Drawing

    override func draw(_ dirtyRect: NSRect) {
        let theme = HarmonyTheme.shared
        let classic = theme.isClassic
        let dark = theme.isDark

        // Bar background
        if classic {
            let top = dark ? NSColor(hex: 0x6E6E6E) : NSColor(hex: 0xE2E2E2)
            let bot = dark ? NSColor(hex: 0x505050) : NSColor(hex: 0xB8B8B8)
            let grad = NSGradient(starting: top, ending: bot)
            grad?.draw(in: bounds, angle: 90)
            (dark ? NSColor(hex: 0x9A9A9A) : NSColor(hex: 0xF5F5F5)).setFill()
            NSRect(x: 0, y: 0, width: bounds.width, height: 1).fill()
            (dark ? NSColor(hex: 0x333333) : NSColor(hex: 0x787878)).setFill()
            NSRect(x: 0, y: bounds.height - 1, width: bounds.width, height: 1).fill()
        } else {
            let bg = dark ? NSColor(hex: 0x26282A) : NSColor(hex: 0xF0EFEA)
            bg.setFill()
            bounds.fill()
            let sep = dark ? NSColor(hex: 0x121314) : NSColor(hex: 0xD2CFC7)
            sep.setFill()
            NSRect(x: 0, y: bounds.height - 1, width: bounds.width, height: 1).fill()
        }

        controlRects = computeLayout()
        drawSegmentedGroups(classic: classic, dark: dark)

        for entry in controlRects {
            switch entry.item {
            case .stylePopup:
                drawStylePopupButton(in: entry.rect, classic: classic, dark: dark)
            case .fontFamilyPopup:
                drawPopupButton(in: entry.rect, title: currentFontFamily, doubleChevron: true, truncate: true, classic: classic, dark: dark)
            case .typefacePopup:
                drawPopupButton(in: entry.rect, title: currentTypeface.rawValue, doubleChevron: true, truncate: true, classic: classic, dark: dark)
            case .fontSizePopup:
                let sizeLabel = currentFontSize.truncatingRemainder(dividingBy: 1) == 0
                    ? "\(Int(currentFontSize))"
                    : String(format: "%.1f", currentFontSize)
                drawPopupButton(in: entry.rect, title: sizeLabel, doubleChevron: false, truncate: false, classic: classic, dark: dark)
            case .textColor:
                drawColorWell(in: entry.rect, color: currentTextColor, isHighlight: false, classic: classic, dark: dark)
            case .highlightColor:
                drawColorWell(in: entry.rect, color: currentHighlightColor, isHighlight: true, classic: classic, dark: dark)
            case .bold:
                drawStyleSegment(in: entry.rect, label: "B", active: isBold,
                                 font: NSFont.boldSystemFont(ofSize: 12.5), underline: false, strike: false,
                                 classic: classic, dark: dark)
            case .italic:
                let italicFont = NSFontManager.shared.convert(NSFont.systemFont(ofSize: 12.5), toHaveTrait: .italicFontMask)
                drawStyleSegment(in: entry.rect, label: "I", active: isItalic,
                                 font: italicFont, underline: false, strike: false,
                                 classic: classic, dark: dark)
            case .underline:
                drawStyleSegment(in: entry.rect, label: "U", active: isUnderline,
                                 font: NSFont.systemFont(ofSize: 12.5), underline: true, strike: false,
                                 classic: classic, dark: dark)
            case .strikethrough:
                drawStyleSegment(in: entry.rect, label: "S", active: isStrikethrough,
                                 font: NSFont.systemFont(ofSize: 12.5), underline: false, strike: true,
                                 classic: classic, dark: dark)
            case .align(let alignment):
                drawAlignSegment(in: entry.rect, alignment: alignment, active: currentAlignment == alignment,
                                 classic: classic, dark: dark)
            case .listsPopup:
                drawListsPopup(in: entry.rect, classic: classic, dark: dark)
            case .lineSpacingPopup:
                let label = String(format: "%.1f", currentLineSpacing)
                drawPopupButton(in: entry.rect, title: label, doubleChevron: true, truncate: false, classic: classic, dark: dark)
            }
        }
    }

    private func drawSegmentedGroups(classic: Bool, dark: Bool) {
        // Draw shared pill containers behind B/I/U/(S) and Alignment segments.
        let styleRects = controlRects.filter {
            switch $0.item {
            case .bold, .italic, .underline, .strikethrough: return true
            default: return false
            }
        }.map(\.rect)
        if let first = styleRects.first, let last = styleRects.last {
            let group = first.union(last)
            drawControlPill(in: group, active: false, classic: classic, dark: dark)
            drawSegmentDividers(for: styleRects, classic: classic, dark: dark)
        }

        let alignRects = controlRects.filter {
            if case .align = $0.item { return true }
            return false
        }.map(\.rect)
        if let first = alignRects.first, let last = alignRects.last {
            let group = first.union(last)
            drawControlPill(in: group, active: false, classic: classic, dark: dark)
            drawSegmentDividers(for: alignRects, classic: classic, dark: dark)
        }
    }

    private func drawSegmentDividers(for rects: [NSRect], classic: Bool, dark: Bool) {
        let divColor = classic
            ? (dark ? NSColor(hex: 0x444444) : NSColor(hex: 0x969696))
            : (dark ? NSColor(hex: 0x4A4D50) : NSColor(hex: 0xD0CFCB))
        divColor.setFill()
        for i in 1..<rects.count {
            let x = rects[i].minX
            NSRect(x: x, y: rects[i].minY + 3, width: 1, height: rects[i].height - 6).fill()
        }
    }

    private func drawControlPill(in rect: NSRect, active: Bool, classic: Bool, dark: Bool) {
        let radius: CGFloat = classic ? 3.5 : 5.0
        let path = NSBezierPath(roundedRect: rect.insetBy(dx: 0.5, dy: 0.5), xRadius: radius, yRadius: radius)
        if classic {
            let top: NSColor
            let bot: NSColor
            if dark {
                top = active ? NSColor(hex: 0x484848) : NSColor(hex: 0x868686)
                bot = active ? NSColor(hex: 0x5A5A5A) : NSColor(hex: 0x626262)
            } else {
                top = active ? NSColor(hex: 0x989898) : NSColor(hex: 0xF2F2F2)
                bot = active ? NSColor(hex: 0xB4B4B4) : NSColor(hex: 0xCFCFCF)
            }
            let grad = NSGradient(starting: top, ending: bot)
            grad?.draw(in: path, angle: 90)
            if !active {
                let sheen = dark
                    ? NSColor(hex: 0xB4B4B4).withAlphaComponent(0.65)
                    : NSColor.white.withAlphaComponent(0.80)
                sheen.setFill()
                NSRect(x: rect.minX + 3, y: rect.minY + 1, width: max(0, rect.width - 6), height: 1).fill()
            }
            (dark ? NSColor(hex: 0x383838) : NSColor(hex: 0x7A7A7A)).setStroke()
            path.lineWidth = 1.0
            path.stroke()
        } else {
            let fill: NSColor
            if active {
                fill = HarmonyTheme.shared.accent
            } else {
                fill = dark ? NSColor(hex: 0x383A3D) : NSColor(hex: 0xFFFFFF)
            }
            fill.setFill()
            path.fill()
            let stroke = dark ? NSColor(hex: 0x4A4D50) : NSColor(hex: 0xCECDC8)
            stroke.setStroke()
            path.lineWidth = 0.75
            path.stroke()
        }
    }

    private func drawStylePopupButton(in rect: NSRect, classic: Bool, dark: Bool) {
        drawControlPill(in: rect, active: false, classic: classic, dark: dark)
        let fg = dark ? NSColor(hex: 0xF2F2F2) : (classic ? NSColor(hex: 0x1D1D1D) : NSColor(hex: 0x1E201F))
        // Crisp vector pilcrow (¶) so it never truncates to ".." in any font or scale.
        let cx = rect.minX + 11.5
        let topY = rect.midY - 5.2
        let botY = rect.midY + 5.2
        fg.setFill()
        fg.setStroke()
        // Two parallel vertical stems
        NSRect(x: cx, y: topY, width: 1.4, height: botY - topY).fill()
        NSRect(x: cx + 3.0, y: topY, width: 1.4, height: botY - topY).fill()
        // Top cap connecting stems
        NSRect(x: cx - 1.0, y: topY, width: 6.2, height: 1.3).fill()
        // Left semicircular bowl
        let bowl = NSBezierPath()
        bowl.move(to: NSPoint(x: cx + 0.4, y: topY))
        bowl.line(to: NSPoint(x: cx - 1.4, y: topY))
        bowl.curve(to: NSPoint(x: cx - 1.4, y: topY + 5.6),
                   controlPoint1: NSPoint(x: cx - 5.0, y: topY),
                   controlPoint2: NSPoint(x: cx - 5.0, y: topY + 5.6))
        bowl.line(to: NSPoint(x: cx + 0.4, y: topY + 5.6))
        bowl.close()
        bowl.fill()

        let chevronX = rect.maxX - 9.5
        drawChevron(at: NSPoint(x: chevronX, y: rect.midY), double: false, color: fg.withAlphaComponent(0.8))
    }

    private func drawPopupButton(in rect: NSRect, title: String, doubleChevron: Bool, truncate: Bool, classic: Bool, dark: Bool) {
        drawControlPill(in: rect, active: false, classic: classic, dark: dark)
        let textColor = dark ? NSColor(hex: 0xF2F2F2) : (classic ? NSColor(hex: 0x1D1D1D) : NSColor(hex: 0x1E201F))
        let font = NSFont.systemFont(ofSize: classic ? 11.5 : 12.0)
        let chevronSpace: CGFloat = 15
        let leftPad: CGFloat = truncate ? 6 : 5
        let textRect = NSRect(x: rect.minX + leftPad, y: rect.minY + floor((rect.height - 15) * 0.5),
                              width: max(4, rect.width - chevronSpace - leftPad), height: 15)
        let para = NSMutableParagraphStyle()
        para.lineBreakMode = truncate ? .byTruncatingTail : .byClipping
        let attrs: [NSAttributedString.Key: Any] = [
            .font: font,
            .foregroundColor: textColor,
            .paragraphStyle: para
        ]
        if truncate {
            (title as NSString).draw(in: textRect, withAttributes: attrs)
        } else {
            let sz = (title as NSString).size(withAttributes: attrs)
            let drawY = rect.minY + floor((rect.height - sz.height) * 0.5)
            (title as NSString).draw(at: NSPoint(x: rect.minX + leftPad, y: drawY), withAttributes: attrs)
        }

        let chevronX = rect.maxX - 10
        let chevronY = rect.midY
        drawChevron(at: NSPoint(x: chevronX, y: chevronY), double: doubleChevron, color: textColor.withAlphaComponent(0.8))
    }

    private func drawChevron(at center: NSPoint, double: Bool, color: NSColor) {
        color.setStroke()
        let path = NSBezierPath()
        path.lineWidth = 1.25
        path.lineCapStyle = .round
        path.lineJoinStyle = .round
        if double {
            // Up chevron
            path.move(to: NSPoint(x: center.x - 2.5, y: center.y - 1.5))
            path.line(to: NSPoint(x: center.x, y: center.y - 4.0))
            path.line(to: NSPoint(x: center.x + 2.5, y: center.y - 1.5))
            // Down chevron
            path.move(to: NSPoint(x: center.x - 2.5, y: center.y + 1.5))
            path.line(to: NSPoint(x: center.x, y: center.y + 4.0))
            path.line(to: NSPoint(x: center.x + 2.5, y: center.y + 1.5))
        } else {
            path.move(to: NSPoint(x: center.x - 2.8, y: center.y - 1.2))
            path.line(to: NSPoint(x: center.x, y: center.y + 2.0))
            path.line(to: NSPoint(x: center.x + 2.8, y: center.y - 1.2))
        }
        path.stroke()
    }

    private func drawColorWell(in rect: NSRect, color: NSColor?, isHighlight: Bool, classic: Bool, dark: Bool) {
        let radius: CGFloat = classic ? 3.0 : 5.0
        let outer = NSBezierPath(roundedRect: rect.insetBy(dx: 0.5, dy: 0.5), xRadius: radius, yRadius: radius)
        if classic {
            (dark ? NSColor(hex: 0x707070) : NSColor(hex: 0xECECEC)).setFill()
            outer.fill()
            (dark ? NSColor(hex: 0x404040) : NSColor(hex: 0x8C8C8C)).setStroke()
            outer.lineWidth = 1.0
            outer.stroke()
        } else {
            (dark ? NSColor(hex: 0x2F3134) : NSColor(hex: 0xFFFFFF)).setFill()
            outer.fill()
            (dark ? NSColor(hex: 0x4E5155) : NSColor(hex: 0xCCCCCC)).setStroke()
            outer.lineWidth = 0.8
            outer.stroke()
        }

        let inset = rect.insetBy(dx: classic ? 3 : 2, dy: classic ? 3 : 2)
        if let swatch = color {
            let inner = NSBezierPath(roundedRect: inset, xRadius: max(1.5, radius - 1.5), yRadius: max(1.5, radius - 1.5))
            swatch.setFill()
            inner.fill()
        }

        if isHighlight {
            // Draw "a" / "A" and red slash when no highlight color is set.
            let label = classic ? "a" : "A"
            let fg = (color != nil) ? NSColor.black : (dark ? NSColor(hex: 0xF2F2F2) : (classic ? NSColor(hex: 0x222222) : NSColor(hex: 0x333333)))
            let attrs: [NSAttributedString.Key: Any] = [
                .font: NSFont.boldSystemFont(ofSize: classic ? 11.5 : 11.0),
                .foregroundColor: fg
            ]
            let sz = (label as NSString).size(withAttributes: attrs)
            (label as NSString).draw(at: NSPoint(x: rect.midX - sz.width * 0.5, y: rect.midY - sz.height * 0.5 - 0.5), withAttributes: attrs)

            if color == nil {
                NSColor(hex: 0xD93838).setStroke()
                let slash = NSBezierPath()
                slash.lineWidth = 1.4
                slash.move(to: NSPoint(x: inset.minX + 1, y: inset.maxY - 1))
                slash.line(to: NSPoint(x: inset.maxX - 1, y: inset.minY + 1))
                slash.stroke()
            }
        }
    }

    private func drawStyleSegment(in rect: NSRect, label: String, active: Bool,
                                  font: NSFont, underline: Bool, strike: Bool,
                                  classic: Bool, dark: Bool) {
        if active {
            let inset = rect.insetBy(dx: 1, dy: 1)
            let path = NSBezierPath(roundedRect: inset, xRadius: classic ? 2.5 : 4.0, yRadius: classic ? 2.5 : 4.0)
            if classic {
                (dark ? NSColor(hex: 0x4A4A4A) : NSColor(hex: 0xB8B8B8)).setFill()
            } else {
                HarmonyTheme.shared.accent.setFill()
            }
            path.fill()
        }

        let fg: NSColor
        if active && !classic {
            fg = .white
        } else {
            fg = dark ? NSColor(hex: 0xF2F2F2) : (classic ? NSColor(hex: 0x222222) : NSColor(hex: 0x1E201F))
        }
        var attrs: [NSAttributedString.Key: Any] = [
            .font: font,
            .foregroundColor: fg
        ]
        if underline {
            attrs[.underlineStyle] = NSUnderlineStyle.single.rawValue
        }
        if strike {
            attrs[.strikethroughStyle] = NSUnderlineStyle.single.rawValue
        }
        let sz = (label as NSString).size(withAttributes: attrs)
        (label as NSString).draw(at: NSPoint(x: rect.midX - sz.width * 0.5, y: rect.midY - sz.height * 0.5), withAttributes: attrs)
    }

    private func drawAlignSegment(in rect: NSRect, alignment: NSTextAlignment, active: Bool, classic: Bool, dark: Bool) {
        if active {
            let inset = rect.insetBy(dx: 1, dy: 1)
            let path = NSBezierPath(roundedRect: inset, xRadius: classic ? 2.5 : 4.0, yRadius: classic ? 2.5 : 4.0)
            if classic {
                (dark ? NSColor(hex: 0x4A4A4A) : NSColor(hex: 0xB8B8B8)).setFill()
            } else {
                HarmonyTheme.shared.accent.setFill()
            }
            path.fill()
        }

        let lineColor: NSColor
        if active && !classic {
            lineColor = .white
        } else {
            lineColor = dark ? NSColor(hex: 0xECECEC) : (classic ? NSColor(hex: 0x2A2A2A) : NSColor(hex: 0x262827))
        }
        lineColor.setFill()

        let iconW: CGFloat = 13
        let startX = floor(rect.midX - iconW * 0.5)
        let startY = floor(rect.midY - 5.5)
        let widths: [CGFloat]
        switch alignment {
        case .left:      widths = [13, 9, 13, 7]
        case .center:    widths = [13, 9, 13, 7]
        case .right:     widths = [13, 9, 13, 7]
        case .justified: widths = [13, 13, 13, 13]
        default:         widths = [13, 9, 13, 7]
        }

        for (i, w) in widths.enumerated() {
            let x: CGFloat
            switch alignment {
            case .center:
                x = startX + floor((iconW - w) * 0.5)
            case .right:
                x = startX + (iconW - w)
            default:
                x = startX
            }
            NSRect(x: x, y: startY + CGFloat(i) * 3.0, width: w, height: 1.3).fill()
        }
    }

    private func drawListsPopup(in rect: NSRect, classic: Bool, dark: Bool) {
        drawControlPill(in: rect, active: false, classic: classic, dark: dark)
        let fg = dark ? NSColor(hex: 0xF2F2F2) : (classic ? NSColor(hex: 0x2A2A2A) : NSColor(hex: 0x242625))
        fg.setFill()
        let x = rect.minX + 8
        let y = floor(rect.midY - 5)
        for i in 0..<3 {
            let rowY = y + CGFloat(i) * 4.0
            NSRect(x: x, y: rowY, width: 2.0, height: 2.0).fill()
            NSRect(x: x + 4.0, y: rowY + 0.3, width: 9.0, height: 1.3).fill()
        }
        drawChevron(at: NSPoint(x: rect.maxX - 10, y: rect.midY), double: false, color: fg.withAlphaComponent(0.75))
    }

    // MARK: Mouse interaction

    override func mouseDown(with event: NSEvent) {
        let pt = convert(event.locationInWindow, from: nil)
        guard let hit = controlRects.first(where: { $0.rect.contains(pt) }) else { return }

        switch hit.item {
        case .stylePopup:
            showStyleMenu(from: hit.rect)
        case .fontFamilyPopup:
            showFontFamilyMenu(from: hit.rect)
        case .typefacePopup:
            showTypefaceMenu(from: hit.rect)
        case .fontSizePopup:
            showFontSizeMenu(from: hit.rect)
        case .bold:
            delegate?.formatBarDidToggleBold(self)
        case .italic:
            delegate?.formatBarDidToggleItalic(self)
        case .underline:
            delegate?.formatBarDidToggleUnderline(self)
        case .strikethrough:
            delegate?.formatBarDidToggleStrikethrough(self)
        case .textColor:
            showColorMenu(from: hit.rect, isHighlight: false)
        case .highlightColor:
            showColorMenu(from: hit.rect, isHighlight: true)
        case .align(let alignment):
            delegate?.formatBar(self, didSelectAlignment: alignment)
        case .listsPopup:
            showListsMenu(from: hit.rect)
        case .lineSpacingPopup:
            showLineSpacingMenu(from: hit.rect)
        }
    }

    private func showStyleMenu(from rect: NSRect) {
        let menu = NSMenu(title: "Styles")
        for preset in StylePreset.allCases {
            let item = NSMenuItem(title: preset.rawValue, action: #selector(pickStylePreset(_:)), keyEquivalent: "")
            item.target = self
            item.representedObject = preset.rawValue
            menu.addItem(item)
        }
        menu.popUp(positioning: nil, at: NSPoint(x: rect.minX, y: rect.maxY + 2), in: self)
    }

    private func showFontFamilyMenu(from rect: NSRect) {
        let menu = NSMenu(title: "Font Family")
        for family in Self.fontFamilies {
            let item = NSMenuItem(title: family, action: #selector(pickFontFamily(_:)), keyEquivalent: "")
            item.target = self
            item.representedObject = family
            item.state = (family.caseInsensitiveCompare(currentFontFamily) == .orderedSame) ? .on : .off
            menu.addItem(item)
        }
        menu.popUp(positioning: nil, at: NSPoint(x: rect.minX, y: rect.maxY + 2), in: self)
    }

    private func showTypefaceMenu(from rect: NSRect) {
        let menu = NSMenu(title: "Typeface")
        for face in Typeface.allCases {
            let item = NSMenuItem(title: face.rawValue, action: #selector(pickTypeface(_:)), keyEquivalent: "")
            item.target = self
            item.representedObject = face.rawValue
            item.state = (face == currentTypeface) ? .on : .off
            menu.addItem(item)
        }
        menu.popUp(positioning: nil, at: NSPoint(x: rect.minX, y: rect.maxY + 2), in: self)
    }

    private func showFontSizeMenu(from rect: NSRect) {
        let menu = NSMenu(title: "Font Size")
        for size in Self.fontSizes {
            let item = NSMenuItem(title: "\(Int(size))", action: #selector(pickFontSize(_:)), keyEquivalent: "")
            item.target = self
            item.representedObject = NSNumber(value: Double(size))
            item.state = (abs(size - currentFontSize) < 0.5) ? .on : .off
            menu.addItem(item)
        }
        menu.popUp(positioning: nil, at: NSPoint(x: rect.minX, y: rect.maxY + 2), in: self)
    }

    private func showColorMenu(from rect: NSRect, isHighlight: Bool) {
        let menu = NSMenu(title: isHighlight ? "Highlight" : "Text Color")
        if isHighlight {
            let none = NSMenuItem(title: "None", action: #selector(pickHighlightColor(_:)), keyEquivalent: "")
            none.target = self
            none.representedObject = nil
            none.state = (currentHighlightColor == nil) ? .on : .off
            menu.addItem(none)
            menu.addItem(.separator())
        }

        let palette: [(String, NSColor)] = isHighlight ? [
            ("Yellow", NSColor(hex: 0xFFF3A1)),
            ("Green", NSColor(hex: 0xC6F6D5)),
            ("Blue", NSColor(hex: 0xBEE3F8)),
            ("Pink", NSColor(hex: 0xFED7E2)),
            ("Orange", NSColor(hex: 0xFEEBC8))
        ] : [
            ("Default", (HarmonyTheme.shared.isDark && !HarmonyTheme.shared.isClassic) ? NSColor(hex: 0xE8ECEA) : .black),
            ("Black", .black),
            ("White", .white),
            ("Gray", NSColor(hex: 0x6E7370)),
            ("Red", NSColor(hex: 0xC94A4A)),
            ("Green", NSColor(hex: 0x1F7A63)),
            ("Blue", NSColor(hex: 0x4A6FA5)),
            ("Amber", NSColor(hex: 0xC88A2E))
        ]

        let action = isHighlight ? #selector(pickHighlightColor(_:)) : #selector(pickTextColor(_:))
        for (name, color) in palette {
            let item = NSMenuItem(title: name, action: action, keyEquivalent: "")
            item.target = self
            item.representedObject = color
            menu.addItem(item)
        }
        menu.popUp(positioning: nil, at: NSPoint(x: rect.minX, y: rect.maxY + 2), in: self)
    }

    private func showListsMenu(from rect: NSRect) {
        let menu = NSMenu(title: "Lists")
        for style in ListStyle.allCases {
            let item = NSMenuItem(title: style.rawValue, action: #selector(pickListStyle(_:)), keyEquivalent: "")
            item.target = self
            item.representedObject = style.rawValue
            menu.addItem(item)
        }
        menu.popUp(positioning: nil, at: NSPoint(x: rect.minX, y: rect.maxY + 2), in: self)
    }

    private func showLineSpacingMenu(from rect: NSRect) {
        let menu = NSMenu(title: "Line Spacing")
        for spacing in Self.lineSpacings {
            let item = NSMenuItem(title: String(format: "%.2g", spacing), action: #selector(pickLineSpacing(_:)), keyEquivalent: "")
            item.target = self
            item.representedObject = NSNumber(value: Double(spacing))
            item.state = (abs(spacing - currentLineSpacing) < 0.05) ? .on : .off
            menu.addItem(item)
        }
        menu.popUp(positioning: nil, at: NSPoint(x: rect.minX, y: rect.maxY + 2), in: self)
    }

    @objc private func pickStylePreset(_ sender: NSMenuItem) {
        guard let raw = sender.representedObject as? String, let preset = StylePreset(rawValue: raw) else { return }
        delegate?.formatBar(self, didSelectParagraphStyle: preset)
    }

    @objc private func pickFontFamily(_ sender: NSMenuItem) {
        guard let family = sender.representedObject as? String else { return }
        delegate?.formatBar(self, didSelectFontFamily: family)
    }

    @objc private func pickTypeface(_ sender: NSMenuItem) {
        guard let raw = sender.representedObject as? String, let face = Typeface(rawValue: raw) else { return }
        delegate?.formatBar(self, didSelectTypeface: face)
    }

    @objc private func pickFontSize(_ sender: NSMenuItem) {
        guard let num = sender.representedObject as? NSNumber else { return }
        delegate?.formatBar(self, didSelectFontSize: CGFloat(num.doubleValue))
    }

    @objc private func pickTextColor(_ sender: NSMenuItem) {
        guard let color = sender.representedObject as? NSColor else { return }
        delegate?.formatBar(self, didSelectTextColor: color)
    }

    @objc private func pickHighlightColor(_ sender: NSMenuItem) {
        let color = sender.representedObject as? NSColor
        delegate?.formatBar(self, didSelectHighlightColor: color)
    }

    @objc private func pickListStyle(_ sender: NSMenuItem) {
        guard let raw = sender.representedObject as? String, let style = ListStyle(rawValue: raw) else { return }
        delegate?.formatBar(self, didSelectListStyle: style)
    }

    @objc private func pickLineSpacing(_ sender: NSMenuItem) {
        guard let num = sender.representedObject as? NSNumber else { return }
        delegate?.formatBar(self, didSelectLineSpacing: CGFloat(num.doubleValue))
    }
}
