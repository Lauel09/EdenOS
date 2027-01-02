// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

protocol EditorRulerBarDelegate: AnyObject {
    func rulerBar(_ bar: EditorRulerBar, didChangeFirstLineIndent firstLine: CGFloat, headIndent: CGFloat)
    func rulerBar(_ bar: EditorRulerBar, didChangeTabStops locations: [CGFloat])
}

/// Interactive horizontal ruler bar matching Harmony Modern and Harmony Classic (Mavericks).
///
/// - Modern mode: dark/light theme-reactive bar with 2-unit labeled major ticks,
///   crisp tab-stop markers (`▸`), first-line/head indent marker at left, and
///   right-margin marker at right.
/// - Classic (Mavericks) mode: light metallic strip with 1-inch (72pt) labeled
///   ticks (`0 1 2 3 4 5 6 7`), 1/8-inch subticks, dark grey `▸` tab stops,
///   and crisp 1px borders.
final class EditorRulerBar: NSView {
    weak var delegate: EditorRulerBarDelegate?

    var originOffset: CGFloat = 14
    var firstLineIndent: CGFloat = 0
    var headIndent: CGFloat = 0
    var tabStops: [CGFloat] = stride(from: 28.0, through: 448.0, by: 28.0).map { CGFloat($0) }

    private var draggingIndent = false

    var preferredHeight: CGFloat {
        HarmonyTheme.shared.isClassic ? 26 : 28
    }

    override var isFlipped: Bool { true }

    func sync(from textView: NSTextView) {
        let newOriginOffset = textView.textContainerOrigin.x + (textView.textContainer?.lineFragmentPadding ?? 5)
        let attrs: [NSAttributedString.Key: Any]
        let sel = textView.selectedRange()
        if sel.length > 0, let storage = textView.textStorage, sel.location < storage.length {
            attrs = storage.attributes(at: sel.location, effectiveRange: nil)
        } else {
            attrs = textView.typingAttributes
        }
        var newFirstLineIndent = firstLineIndent
        var newHeadIndent = headIndent
        var newTabStops = tabStops
        if let para = attrs[.paragraphStyle] as? NSParagraphStyle {
            newFirstLineIndent = para.firstLineHeadIndent
            newHeadIndent = para.headIndent
            if !para.tabStops.isEmpty {
                newTabStops = para.tabStops.map(\.location)
            }
        }
        let changed =
            abs(newOriginOffset - originOffset) > 0.01 ||
            abs(newFirstLineIndent - firstLineIndent) > 0.01 ||
            abs(newHeadIndent - headIndent) > 0.01 ||
            newTabStops != tabStops
        guard changed else { return }

        originOffset = newOriginOffset
        firstLineIndent = newFirstLineIndent
        headIndent = newHeadIndent
        tabStops = newTabStops
        needsDisplay = true
    }

    override func draw(_ dirtyRect: NSRect) {
        let theme = HarmonyTheme.shared
        let classic = theme.isClassic
        let dark = theme.isDark

        // Background
        if classic {
            let top = dark ? NSColor(hex: 0x626262) : NSColor(hex: 0xEFEFEF)
            let bot = dark ? NSColor(hex: 0x4E4E4E) : NSColor(hex: 0xDFDFDF)
            let grad = NSGradient(starting: top, ending: bot)
            grad?.draw(in: bounds, angle: 90)
            (dark ? NSColor(hex: 0x7E7E7E) : NSColor(hex: 0xF9F9F9)).setFill()
            NSRect(x: 0, y: 0, width: bounds.width, height: 1).fill()
            (dark ? NSColor(hex: 0x333333) : NSColor(hex: 0x8C8C8C)).setFill()
            NSRect(x: 0, y: bounds.height - 1, width: bounds.width, height: 1).fill()
        } else {
            let bg = dark ? NSColor(hex: 0x1E2022) : NSColor(hex: 0xF4F3EE)
            bg.setFill()
            bounds.fill()
            let border = dark ? NSColor(hex: 0x35383B) : NSColor(hex: 0xD2CFC7)
            border.setFill()
            NSRect(x: 0, y: bounds.height - 1, width: bounds.width, height: 1).fill()
        }

        // Rail divider separating marker track (top) from tick scale (bottom)
        let railY: CGFloat = classic ? 12.5 : 13.5
        let tickColor = classic
            ? (dark ? NSColor(hex: 0xDADADA) : NSColor(hex: 0x3A3A3A))
            : (dark ? NSColor(hex: 0x9FA4A8) : NSColor(hex: 0x555856))
        let labelColor = classic
            ? (dark ? NSColor(hex: 0xEEEEEE) : NSColor(hex: 0x2A2A2A))
            : (dark ? NSColor(hex: 0xC8CCCF) : NSColor(hex: 0x3D403E))
        let markerColor = classic
            ? (dark ? NSColor(hex: 0xE6E6E6) : NSColor(hex: 0x3A3A3A))
            : (dark ? NSColor(hex: 0xD2D5D8) : NSColor(hex: 0x4A4D4B))

        tickColor.withAlphaComponent(0.55).setFill()
        NSRect(x: 0, y: railY, width: bounds.width, height: 1).fill()

        // Tick scale
        let labelFont = NSFont.systemFont(ofSize: 9.0)
        let labelAttrs: [NSAttributedString.Key: Any] = [
            .font: labelFont,
            .foregroundColor: labelColor
        ]

        if classic {
            // Mavericks inch ruler: 72 pt per inch, 8 subdivisions (9 pt each)
            let ptPerInch: CGFloat = 72.0
            let step: CGFloat = ptPerInch / 8.0
            let maxSteps = Int(ceil((bounds.width - originOffset) / step))
            for i in 0...maxSteps {
                let x = floor(originOffset + CGFloat(i) * step) + 0.5
                if x > bounds.width - 4 { break }
                let tickH: CGFloat
                if i % 8 == 0 {
                    tickH = 10.0
                } else if i % 4 == 0 {
                    tickH = 6.5
                } else if i % 2 == 0 {
                    tickH = 4.5
                } else {
                    tickH = 2.8
                }
                tickColor.setFill()
                NSRect(x: x, y: railY + 1, width: 1, height: tickH).fill()
                if i % 8 == 0 {
                    let inchNum = i / 8
                    ("\(inchNum)" as NSString).draw(at: NSPoint(x: x + 3, y: railY + 2), withAttributes: labelAttrs)
                }
            }
        } else {
            // Harmony Modern ruler: numbered 0, 2, 4, 6, 8... every ~56pt (28pt per unit)
            let ptPerUnit: CGFloat = 28.0
            let step: CGFloat = ptPerUnit / 2.0
            let maxSteps = Int(ceil((bounds.width - originOffset) / step))
            for i in 0...maxSteps {
                let x = floor(originOffset + CGFloat(i) * step) + 0.5
                if x > bounds.width - 4 { break }
                let tickH: CGFloat
                if i % 4 == 0 {
                    tickH = 10.0
                } else if i % 2 == 0 {
                    tickH = 5.5
                } else {
                    tickH = 3.0
                }
                tickColor.setFill()
                NSRect(x: x, y: railY + 1, width: 1, height: tickH).fill()
                if i % 4 == 0 {
                    let num = (i / 2)
                    ("\(num)" as NSString).draw(at: NSPoint(x: x + 3, y: railY + 2.5), withAttributes: labelAttrs)
                }
            }
        }

        // Tab stop markers (▸)
        markerColor.setFill()
        for loc in tabStops {
            let x = originOffset + loc
            if x < originOffset + 12 || x > bounds.width - 18 { continue }
            let tri = NSBezierPath()
            tri.move(to: NSPoint(x: x, y: 3.5))
            tri.line(to: NSPoint(x: x + 5.0, y: 7.5))
            tri.line(to: NSPoint(x: x, y: 11.5))
            tri.close()
            tri.fill()
        }

        // Left first-line indent bar + downward triangle
        let leftX = originOffset + firstLineIndent
        NSRect(x: leftX - 4.5, y: 3.0, width: 9.0, height: 2.0).fill()
        let leftTri = NSBezierPath()
        leftTri.move(to: NSPoint(x: leftX - 4.0, y: 6.5))
        leftTri.line(to: NSPoint(x: leftX + 4.0, y: 6.5))
        leftTri.line(to: NSPoint(x: leftX, y: 11.5))
        leftTri.close()
        leftTri.fill()

        // Right margin downward triangle
        let rightX = bounds.width - 16.0
        let rightTri = NSBezierPath()
        rightTri.move(to: NSPoint(x: rightX - 4.0, y: 6.5))
        rightTri.line(to: NSPoint(x: rightX + 4.0, y: 6.5))
        rightTri.line(to: NSPoint(x: rightX, y: 11.5))
        rightTri.close()
        rightTri.fill()
    }

    // MARK: Mouse interaction

    override func mouseDown(with event: NSEvent) {
        let pt = convert(event.locationInWindow, from: nil)
        let leftX = originOffset + firstLineIndent
        if abs(pt.x - leftX) <= 8 {
            draggingIndent = true
            return
        }
        // Toggle/add a tab stop at clicked location
        let relX = max(14, pt.x - originOffset)
        let snapped = (relX / 14.0).rounded() * 14.0
        if let existingIdx = tabStops.firstIndex(where: { abs($0 - snapped) < 8 }) {
            tabStops.remove(at: existingIdx)
        } else {
            tabStops.append(snapped)
            tabStops.sort()
        }
        needsDisplay = true
        delegate?.rulerBar(self, didChangeTabStops: tabStops)
    }

    override func mouseDragged(with event: NSEvent) {
        guard draggingIndent else { return }
        let pt = convert(event.locationInWindow, from: nil)
        let relX = max(0, min(bounds.width - originOffset - 40, pt.x - originOffset))
        let snapped = (relX / 7.0).rounded() * 7.0
        firstLineIndent = snapped
        headIndent = snapped
        needsDisplay = true
        delegate?.rulerBar(self, didChangeFirstLineIndent: firstLineIndent, headIndent: headIndent)
    }

    override func mouseUp(with event: NSEvent) {
        draggingIndent = false
    }
}
