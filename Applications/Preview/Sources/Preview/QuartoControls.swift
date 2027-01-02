// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

func quartoStained(_ image: NSImage, _ color: NSColor) -> NSImage {
    let copy = (image.copy() as? NSImage) ?? image
    copy.lockFocus()
    color.set()
    NSRect(origin: .zero, size: copy.size).fill(using: .sourceAtop)
    copy.unlockFocus()
    copy.isTemplate = false
    return copy
}

extension NSBezierPath {
    static func quartoPillPath(_ rect: NSRect, radius: CGFloat) -> NSBezierPath {
        NSBezierPath(roundedRect: rect, xRadius: radius, yRadius: radius)
    }
}

func quartoRampPaint(in path: NSBezierPath, top: NSColor, bottom: NSColor, bounds: NSRect) {
    guard let gradient = NSGradient(starting: top, ending: bottom) else { return }
    let clipped = NSGraphicsContext.current
    clipped?.saveGraphicsState()
    path.addClip()
    // Explicit coordinates keep the direction correct in flipped and unflipped views.
    gradient.draw(from: NSPoint(x: bounds.midX, y: bounds.minY),
                  to: NSPoint(x: bounds.midX, y: bounds.maxY), options: [])
    clipped?.restoreGraphicsState()
}

/// A classic rounded toolbar button with a light bevelled gradient.
class QuartoRibbonButton: NSButton {
    var isActive = false { didSet { needsDisplay = true } }
    var showsChevron = false { didSet { invalidateIntrinsicContentSize(); needsDisplay = true } }
    var buttonWidth: CGFloat? { didSet { invalidateIntrinsicContentSize() } }
    var glyphSize: CGFloat = 14
    var isPressed = false

    convenience init(sigil: QuartoSigil, toolTip: String, width: CGFloat? = nil, target: AnyObject?, action: Selector?) {
        self.init(frame: .zero)
        let image = quartoGlyph(sigil, pointSize: glyphSize, weight: .medium)
        self.image = image
        self.title = ""
        self.imagePosition = .imageOnly
        self.imageScaling = .scaleNone
        self.isBordered = false
        self.focusRingType = .none
        self.target = target
        self.action = action
        self.toolTip = toolTip
        self.setAccessibilityLabel(toolTip)
        self.buttonWidth = width
        if width != nil { showsChevron = true }
        translatesAutoresizingMaskIntoConstraints = false
    }

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        isBordered = false
        focusRingType = .none
        setButtonType(.momentaryChange)
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override var intrinsicContentSize: NSSize {
        NSSize(width: buttonWidth ?? (showsChevron ? 42 : 32), height: 26)
    }

    override func highlight(_ flag: Bool) {
        isPressed = flag
        needsDisplay = true
    }

    override func draw(_ dirtyRect: NSRect) {
        let enabled = isEnabled
        if QuartoPalette.isModern {
            // Modern (Golden Gate): borderless glyph buttons; active/pressed
            // states use a rounded accent or tinted capsule.
            let pillRect = bounds.insetBy(dx: 1, dy: 1)
            let pill = NSBezierPath.quartoPillPath(pillRect, radius: min(7, pillRect.height / 2))
            if isActive && enabled {
                quartoRampPaint(in: pill, top: QuartoPalette.buttonActiveTop, bottom: QuartoPalette.buttonActiveBottom, bounds: pillRect)
            } else if isPressed && enabled {
                QuartoPalette.buttonPressedTop.setFill()
                pill.fill()
            }
            let glyphColor: NSColor = (isActive && enabled) ? .white : (enabled ? QuartoPalette.buttonGlyph : QuartoPalette.buttonGlyphDisabled)
            drawGlyph(glyphColor: glyphColor)
            return
        }
        let rect = bounds.insetBy(dx: 0.5, dy: 0.5)
        let path = NSBezierPath.quartoPillPath(rect, radius: 5)
        if isActive && enabled {
            quartoRampPaint(in: path, top: QuartoPalette.buttonActiveTop, bottom: QuartoPalette.buttonActiveBottom, bounds: rect)
        } else if isPressed && enabled {
            quartoRampPaint(in: path, top: QuartoPalette.buttonPressedTop, bottom: QuartoPalette.buttonPressedBottom, bounds: rect)
        } else {
            quartoRampPaint(in: path, top: QuartoPalette.buttonTop, bottom: QuartoPalette.buttonBottom, bounds: rect)
        }
        (isActive && enabled ? QuartoPalette.buttonActiveBorder : QuartoPalette.buttonBorder).setStroke()
        path.lineWidth = 1
        path.stroke()

        let glyphColor: NSColor = (isActive && enabled) ? .white : (enabled ? QuartoPalette.buttonGlyph : QuartoPalette.buttonGlyphDisabled)
        drawGlyph(glyphColor: glyphColor)
    }

    private func drawGlyph(glyphColor: NSColor) {
        if let image {
            let tinted = quartoStained(image, glyphColor)
            let size = image.size
            let imageRect = NSRect(x: (showsChevron ? bounds.width - 24 - size.width : bounds.midX - size.width / 2),
                                   y: bounds.midY - size.height / 2,
                                   width: size.width, height: size.height)
            tinted.draw(in: imageRect, from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
        }
        if showsChevron {
            let chevron = quartoGlyph(.chevronDown, pointSize: 7.5, weight: .bold)
            let tinted = quartoStained(chevron, glyphColor)
            let size = chevron.size
            tinted.draw(in: NSRect(x: bounds.width - 16, y: bounds.midY - size.height / 2 + 0.5, width: size.width, height: size.height),
                        from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
        }
    }

    override func accessibilityRole() -> NSAccessibility.Role? { .button }
}

/// A light bevelled push button with a text title ("Done", "Add", etc.).
final class QuartoBeadTextButton: NSButton {
    var fontSize: CGFloat = 11.5
    var isPressed = false
    /// Draw with the accent-filled modern button style (e.g. the primary Done button).
    var isAccent = false { didSet { needsDisplay = true } }

    convenience init(title: String, target: AnyObject?, action: Selector?, width: CGFloat? = nil) {
        self.init(frame: .zero)
        self.title = title
        self.font = NSFont.systemFont(ofSize: fontSize, weight: .medium)
        self.isBordered = false
        self.focusRingType = .none
        self.target = target
        self.action = action
        self.setButtonType(.momentaryChange)
        translatesAutoresizingMaskIntoConstraints = false
        setAccessibilityLabel(title)
        if let width {
            widthAnchor.constraint(equalToConstant: width).isActive = true
        }
    }

    override func highlight(_ flag: Bool) {
        isPressed = flag
        needsDisplay = true
    }

    override func draw(_ dirtyRect: NSRect) {
        let rect = bounds.insetBy(dx: 0.5, dy: 0.5)
        if QuartoPalette.isModern {
            let path = NSBezierPath.quartoPillPath(rect, radius: min(8, rect.height / 2))
            let accent = isAccent && isEnabled
            if accent {
                quartoRampPaint(in: path, top: QuartoPalette.buttonActiveTop, bottom: QuartoPalette.buttonActiveBottom, bounds: rect)
            } else {
                quartoRampPaint(in: path, top: QuartoPalette.buttonTop, bottom: QuartoPalette.buttonBottom, bounds: rect)
                QuartoPalette.buttonBorder.withAlphaComponent(0.8).setStroke()
                path.lineWidth = 0.75
                path.stroke()
            }
            if isPressed {
                NSColor(calibratedWhite: 0, alpha: 0.10).setFill()
                path.fill()
            }
            let textColor: NSColor = accent ? .white : (isEnabled ? QuartoPalette.primaryText : QuartoPalette.buttonGlyphDisabled)
            let attrs: [NSAttributedString.Key: Any] = [
                .font: NSFont.systemFont(ofSize: fontSize, weight: .semibold),
                .foregroundColor: textColor,
            ]
            let size = (title as NSString).size(withAttributes: attrs)
            (title as NSString).draw(at: NSPoint(x: bounds.midX - size.width / 2, y: bounds.midY - size.height / 2 - 0.5), withAttributes: attrs)
            return
        }
        let path = NSBezierPath.quartoPillPath(rect, radius: 5)
        if isPressed {
            quartoRampPaint(in: path, top: QuartoPalette.buttonPressedTop, bottom: QuartoPalette.buttonPressedBottom, bounds: rect)
        } else {
            quartoRampPaint(in: path, top: QuartoPalette.buttonTop, bottom: QuartoPalette.buttonBottom, bounds: rect)
        }
        (isEnabled ? QuartoPalette.buttonBorder : QuartoPalette.buttonBorderSoft).setStroke()
        path.lineWidth = 1
        path.stroke()
        let attrs: [NSAttributedString.Key: Any] = [
            .font: font ?? NSFont.systemFont(ofSize: fontSize, weight: .medium),
            .foregroundColor: isEnabled ? QuartoPalette.primaryText : QuartoPalette.buttonGlyphDisabled,
        ]
        let size = (title as NSString).size(withAttributes: attrs)
        (title as NSString).draw(at: NSPoint(x: bounds.midX - size.width / 2, y: bounds.midY - size.height / 2 - 0.5), withAttributes: attrs)
    }
}

/// A toolbar button that opens a menu beneath itself.
class QuartoRibbonMenuButton: QuartoRibbonButton {
    var menuProvider: ((NSView) -> NSMenu)?

    override func mouseDown(with event: NSEvent) {
        guard let menu = menuProvider?(self) else { return }
        isPressed = true
        needsDisplay = true
        menu.popUp(positioning: nil, at: NSPoint(x: 0, y: bounds.height + 3), in: self)
        isPressed = false
        needsDisplay = true
    }

    override func accessibilityRole() -> NSAccessibility.Role? { .menuButton }
}

/// A two-part button (primary action on the left, menu chevron on the right).
final class QuartoForkButton: NSControl {
    var primaryImage: NSImage? { didSet { needsDisplay = true } }
    var isActive = false { didSet { needsDisplay = true } }
    var onPrimary: (() -> Void)?
    var onMenu: ((NSView) -> NSMenu?)?
    private var pressedPart: Int = 0 // 0 none, 1 primary, 2 menu

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = false
        focusRingType = .none
        setAccessibilityRole(.button)
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override var intrinsicContentSize: NSSize { NSSize(width: 62, height: 26) }
    override var acceptsFirstResponder: Bool { true }

    override func draw(_ dirtyRect: NSRect) {
        let rect = bounds.insetBy(dx: 0.5, dy: 0.5)
        let modern = QuartoPalette.isModern
        let path = NSBezierPath.quartoPillPath(rect, radius: modern ? 8 : 5)
        if modern {
            if isActive && isEnabled {
                QuartoPalette.buttonActiveTop.setFill()
                path.fill()
            } else if pressedPart != 0 {
                QuartoPalette.accent.withAlphaComponent(0.16).setFill()
                path.fill()
            }
        } else {
            if isActive && isEnabled {
                quartoRampPaint(in: path, top: QuartoPalette.buttonActiveTop, bottom: QuartoPalette.buttonActiveBottom, bounds: rect)
            } else if pressedPart != 0 {
                quartoRampPaint(in: path, top: QuartoPalette.buttonPressedTop, bottom: QuartoPalette.buttonPressedBottom, bounds: rect)
            } else {
                quartoRampPaint(in: path, top: QuartoPalette.buttonTop, bottom: QuartoPalette.buttonBottom, bounds: rect)
            }
            (isActive && isEnabled ? QuartoPalette.buttonActiveBorder : QuartoPalette.buttonBorder).setStroke()
            path.lineWidth = 1
            path.stroke()
        }

        let glyphColor: NSColor = (isActive && isEnabled) ? (modern ? QuartoPalette.accent : .white) : (isEnabled ? QuartoPalette.buttonGlyph : QuartoPalette.buttonGlyphDisabled)
        let dividerX = bounds.width - 21
        if isEnabled && !modern {
            (isActive ? NSColor.white.withAlphaComponent(0.35) : QuartoPalette.buttonBorderSoft).setStroke()
            let divider = NSBezierPath()
            divider.move(to: NSPoint(x: dividerX, y: 4))
            divider.line(to: NSPoint(x: dividerX, y: bounds.height - 4))
            divider.lineWidth = 1
            divider.stroke()
        }
        if let primaryImage {
            let tinted = quartoStained(primaryImage, glyphColor)
            let size = primaryImage.size
            tinted.draw(in: NSRect(x: (dividerX - size.width) / 2, y: bounds.midY - size.height / 2, width: size.width, height: size.height),
                        from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
        }
        let chevron = quartoStained(quartoGlyph(.chevronDown, pointSize: 7.5, weight: .bold), glyphColor)
        chevron.draw(in: NSRect(x: dividerX + (bounds.width - dividerX - chevron.size.width) / 2,
                                y: bounds.midY - chevron.size.height / 2 + 0.5,
                                width: chevron.size.width, height: chevron.size.height),
                     from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
    }

    override func mouseDown(with event: NSEvent) {
        guard isEnabled else { return }
        let point = convert(event.locationInWindow, from: nil)
        let dividerX = bounds.width - 21
        if point.x >= dividerX {
            pressedPart = 2
            needsDisplay = true
            if let menu = onMenu?(self) {
                menu.popUp(positioning: nil, at: NSPoint(x: bounds.width - 18, y: bounds.height + 3), in: self)
            }
            pressedPart = 0
            needsDisplay = true
        } else {
            pressedPart = 1
            needsDisplay = true
            // Let the pressed state show for a beat before firing.
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.09) { [weak self] in
                guard let self else { return }
                self.pressedPart = 0
                self.needsDisplay = true
                self.onPrimary?()
            }
        }
    }
}

/// A classic segmented control. `style == .selection` draws the selected segment
/// as a dark inset pill (as used by the search sort control); `.momentary` draws
/// ordinary joined toolbar buttons (as used by the zoom control).
final class QuartoPillSelector: NSControl {
    enum Style { case momentary, selection }

    struct Segment {
        var image: NSImage?
        var title: String?
        var toolTip: String
        var accessibilityLabel: String
    }

    let style: Style
    let segments: [Segment]
    var selectedIndex: Int = 0 { didSet { needsDisplay = true } }
    var allowsEmptySelection = false
    var segmentWidth: CGFloat = 30
    var textFont = NSFont.systemFont(ofSize: 11, weight: .semibold)
    private var pressedIndex: Int? { didSet { needsDisplay = true } }

    init(style: Style, segments: [Segment], target: AnyObject?, action: Selector?) {
        self.style = style
        self.segments = segments
        super.init(frame: .zero)
        self.target = target
        self.action = action
        translatesAutoresizingMaskIntoConstraints = false
        focusRingType = .none
        setAccessibilityRole(.radioGroup)
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override var intrinsicContentSize: NSSize {
        let width: CGFloat
        if segments.contains(where: { $0.title != nil }) {
            width = segments.reduce(0) { $0 + ($1.title != nil ? max(64, ($1.title! as NSString).size(withAttributes: [.font: textFont]).width + 22) : segmentWidth) }
        } else {
            width = segmentWidth * CGFloat(segments.count)
        }
        return NSSize(width: width, height: 26)
    }

    override func layout() {
        super.layout()
        // Recompute frames so hit testing matches drawing even before the first draw.
    }

    private func widths() -> [CGFloat] {
        let total = bounds.width
        if segments.contains(where: { $0.title != nil }) {
            let naturals = segments.map { seg -> CGFloat in
                if let title = seg.title {
                    return max(64, (title as NSString).size(withAttributes: [.font: textFont]).width + 22)
                }
                return segmentWidth
            }
            let sum = naturals.reduce(0, +)
            if sum <= 0 { return naturals }
            return naturals.map { $0 * total / sum }
        }
        let w = total / CGFloat(max(1, segments.count))
        return Array(repeating: w, count: segments.count)
    }

    override func draw(_ dirtyRect: NSRect) {
        if QuartoPalette.isModern {
            drawModern()
            return
        }
        let rect = bounds.insetBy(dx: 0.5, dy: 0.5)
        let outer = NSBezierPath.quartoPillPath(rect, radius: style == .momentary ? 5 : 5)
        if style == .selection {
            QuartoPalette.segmentedTrack.setFill()
            outer.fill()
            QuartoPalette.buttonBorderSoft.setStroke()
            outer.lineWidth = 1
            outer.stroke()
        } else {
            quartoRampPaint(in: outer, top: QuartoPalette.buttonTop, bottom: QuartoPalette.buttonBottom, bounds: rect)
            QuartoPalette.buttonBorder.setStroke()
            outer.lineWidth = 1
            outer.stroke()
        }

        let widths = widths()
        var x = 0.0
        for (index, segment) in segments.enumerated() {
            let width = widths[index]
            let segRect = NSRect(x: x, y: 0, width: width, height: bounds.height)
            let selected = index == selectedIndex || index == pressedIndex
            if style == .selection, index == selectedIndex {
                let pillRect = segRect.insetBy(dx: 2, dy: 2.5)
                let pill = NSBezierPath.quartoPillPath(pillRect, radius: 4)
                quartoRampPaint(in: pill, top: QuartoPalette.segmentedSelectedTop, bottom: QuartoPalette.segmentedSelectedBottom, bounds: pillRect)
            } else if style == .momentary, index == pressedIndex {
                let pillRect = segRect.insetBy(dx: 2, dy: 2)
                let pill = NSBezierPath.quartoPillPath(pillRect, radius: 3.5)
                QuartoPalette.buttonPressedTop.withAlphaComponent(0.85).setFill()
                pill.fill()
            }

            let glyphColor: NSColor
            if style == .selection {
                glyphColor = index == selectedIndex ? .white : QuartoPalette.primaryText
            } else {
                glyphColor = isEnabled ? QuartoPalette.buttonGlyph : QuartoPalette.buttonGlyphDisabled
            }

            if let image = segment.image {
                let tinted = quartoStained(image, glyphColor)
                let size = image.size
                tinted.draw(in: NSRect(x: segRect.midX - size.width / 2, y: segRect.midY - size.height / 2,
                                       width: size.width, height: size.height),
                            from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
            } else if let title = segment.title {
                let attrs: [NSAttributedString.Key: Any] = [.font: textFont, .foregroundColor: glyphColor]
                let textSize = (title as NSString).size(withAttributes: attrs)
                (title as NSString).draw(at: NSPoint(x: segRect.midX - textSize.width / 2,
                                                     y: segRect.midY - textSize.height / 2 - 0.5),
                                         withAttributes: attrs)
            }

            if style == .momentary, index < segments.count - 1 {
                let divX = segRect.maxX
                NSColor(calibratedWhite: 0.62, alpha: 0.9).setStroke()
                let line = NSBezierPath()
                line.move(to: NSPoint(x: divX, y: 3.5))
                line.line(to: NSPoint(x: divX, y: bounds.height - 3.5))
                line.lineWidth = 1
                line.stroke()
                NSColor(calibratedWhite: 1.0, alpha: 0.65).setStroke()
                let highlight = NSBezierPath()
                highlight.move(to: NSPoint(x: divX + 1, y: 4.0))
                highlight.line(to: NSPoint(x: divX + 1, y: bounds.height - 4.0))
                highlight.lineWidth = 1
                highlight.stroke()
            }
            if selected, style == .momentary, index == pressedIndex, isEnabled {
                // Pressed segment redraws the glyph with a touch more contrast.
                if let image = segment.image {
                    let tinted = quartoStained(image, QuartoPalette.buttonGlyph)
                    let size = image.size
                    tinted.draw(in: NSRect(x: segRect.midX - size.width / 2, y: segRect.midY - size.height / 2,
                                           width: size.width, height: size.height),
                                from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
                }
            }
            x += width
        }
    }

    /// Modern (Golden Gate) segmented control: a capsule track with an
    /// accent-tinted pill for the selected segment.
    private func drawModern() {
        let rect = bounds.insetBy(dx: 0.5, dy: 0.5)
        let radius = min(rect.height / 2, 11)
        let outer = NSBezierPath.quartoPillPath(rect, radius: radius)
        if style == .selection {
            QuartoPalette.segmentedTrack.setFill()
            outer.fill()
            QuartoPalette.separator.withAlphaComponent(0.7).setStroke()
            outer.lineWidth = 0.75
            outer.stroke()
        } else {
            QuartoPalette.buttonTop.setFill()
            outer.fill()
            QuartoPalette.buttonBorder.withAlphaComponent(0.7).setStroke()
            outer.lineWidth = 0.75
            outer.stroke()
        }
        let widths = widths()
        var x = 0.0
        for (index, segment) in segments.enumerated() {
            let width = widths[index]
            let segRect = NSRect(x: x, y: 0, width: width, height: bounds.height)
            if style == .selection, index == selectedIndex {
                let pillRect = segRect.insetBy(dx: 2, dy: 2)
                let pill = NSBezierPath.quartoPillPath(pillRect, radius: max(4, pillRect.height / 2))
                let accent = QuartoPalette.accent
                let alpha: CGFloat = QuartoPalette.isDark ? 0.34 : 0.18
                accent.withAlphaComponent(alpha).setFill()
                pill.fill()
                accent.withAlphaComponent(0.35).setStroke()
                pill.lineWidth = 0.75
                pill.stroke()
            } else if index == pressedIndex || (style == .momentary && index == pressedIndex) {
                let pillRect = segRect.insetBy(dx: 2, dy: 2)
                let pill = NSBezierPath.quartoPillPath(pillRect, radius: max(4, pillRect.height / 2))
                QuartoPalette.accent.withAlphaComponent(0.20).setFill()
                pill.fill()
            }
            let glyphColor: NSColor
            if style == .selection {
                glyphColor = index == selectedIndex ? QuartoPalette.accent : QuartoPalette.secondaryText
            } else {
                glyphColor = isEnabled ? QuartoPalette.buttonGlyph : QuartoPalette.buttonGlyphDisabled
            }
            if let image = segment.image {
                let tinted = quartoStained(image, glyphColor)
                let size = image.size
                tinted.draw(in: NSRect(x: segRect.midX - size.width / 2, y: segRect.midY - size.height / 2,
                                       width: size.width, height: size.height),
                            from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
            } else if let title = segment.title {
                let attrs: [NSAttributedString.Key: Any] = [.font: textFont, .foregroundColor: glyphColor]
                let textSize = (title as NSString).size(withAttributes: attrs)
                (title as NSString).draw(at: NSPoint(x: segRect.midX - textSize.width / 2,
                                                     y: segRect.midY - textSize.height / 2 - 0.5),
                                         withAttributes: attrs)
            }
            x += width
        }
    }

    override func mouseDown(with event: NSEvent) {
        guard isEnabled else { return }
        let point = convert(event.locationInWindow, from: nil)
        let widths = widths()
        func index(at point: NSPoint) -> Int? {
            var x = 0.0
            for (i, w) in widths.enumerated() {
                if point.x >= x && point.x < x + w { return i }
                x += w
            }
            return nil
        }
        guard let initial = index(at: point) else { return }
        pressedIndex = initial
        var finalIndex = initial
        while let next = window?.nextEvent(matching: [.leftMouseDragged, .leftMouseUp]) {
            let location = convert(next.locationInWindow, from: nil)
            finalIndex = index(at: location) ?? initial
            if next.type == .leftMouseUp { break }
            pressedIndex = finalIndex
        }
        pressedIndex = nil
        guard finalIndex == initial else { return }
        if style == .momentary {
            performClick(withIndex: finalIndex)
        } else {
            if selectedIndex == finalIndex && allowsEmptySelection {
                selectedIndex = -1
            } else {
                selectedIndex = finalIndex
            }
            performClick(withIndex: finalIndex)
        }
    }

    private func performClick(withIndex index: Int) {
        guard let action else { return }
        let previousTag = tag
        tag = index
        sendAction(action, to: target)
        tag = previousTag
    }

    override func accessibilityChildren() -> [Any]? {
        segments.enumerated().map { index, segment in
            let element = NSAccessibilityElement()
            element.setAccessibilityParent(self)
            element.setAccessibilityRole(.radioButton)
            element.setAccessibilityLabel(segment.accessibilityLabel)
            element.setAccessibilityValue(index == selectedIndex ? 1 : 0)
            return element
        }
    }
}

/// The classically rendered titlebar and toolbar.
final class QuartoRibbonBar: QuartoUprightView {
    var displayTitle: String = "" { didSet { quartoLayHeadline() } }
    var displaySubtitle: String = "" { didSet { quartoLayHeadline() } }
    var documentIcon: NSImage? { didSet { titleIcon.image = documentIcon } }
    var quartoRibbonStowed = false { didSet { quartoFoldRibbon() } }
    var isHighlightActive = false { didSet { highlightButton.isActive = isHighlightActive } }
    var isInspectorActive = false { didSet { inspectorButton.isActive = isInspectorActive } }
    var canShare = true { didSet { shareButton.isEnabled = canShare } }
    var chromeHeightConstraint: NSLayoutConstraint!
    var toolbarHeightConstraint: NSLayoutConstraint!

    var onViewMenu: ((NSView) -> NSMenu?)?
    var onZoomOut: (() -> Void)?
    var onActualSize: (() -> Void)?
    var onZoomIn: (() -> Void)?
    var onHighlightPrimary: (() -> Void)?
    var onHighlightMenu: ((NSView) -> NSMenu?)?
    var onRotate: (() -> Void)?
    var onInspector: (() -> Void)?
    var onShare: ((NSView) -> Void)?
    var onSearchTextChanged: ((String) -> Void)?
    var onSearchSubmit: ((String) -> Void)?
    var onTitleDoubleClick: (() -> Void)?

    let titleContainer = QuartoUprightView()
    let titleIcon = NSImageView()
    let titleLabel = NSTextField(labelWithString: "")
    let viewButton = QuartoRibbonMenuButton(frame: .zero)
    lazy var zoomControl = QuartoPillSelector(style: .momentary, segments: [
        .init(image: quartoGlyph(.zoomOut, pointSize: 14, weight: .regular), title: nil,
              toolTip: "Scale document down", accessibilityLabel: "Zoom Out"),
        .init(image: quartoGlyph(.zoomActual, pointSize: 14, weight: .regular), title: nil,
              toolTip: "Display at actual size", accessibilityLabel: "Actual Size"),
        .init(image: quartoGlyph(.zoomIn, pointSize: 14, weight: .regular), title: nil,
              toolTip: "Scale document up", accessibilityLabel: "Zoom In"),
    ], target: self, action: #selector(zoomSegmentClicked(_:)))
    lazy var highlightButton: QuartoForkButton = {
        let button = QuartoForkButton(frame: .zero)
        button.primaryImage = quartoGlyph(.markerTip, pointSize: 14, weight: .medium)
        button.toolTip = "Highlights and Notes"
        button.setAccessibilityLabel("Highlights and Notes")
        button.onPrimary = { [weak self] in self?.onHighlightPrimary?() }
        button.onMenu = { [weak self] sender in self?.onHighlightMenu?(sender) }
        return button
    }()
    lazy var rotateButton: QuartoRibbonButton = {
        let button = QuartoRibbonButton(sigil: .rotateBack, toolTip: "Rotate Left", target: self, action: #selector(rotateClicked))
        return button
    }()
    lazy var inspectorButton: QuartoRibbonButton = {
        let button = QuartoRibbonButton(sigil: .infoRing, toolTip: "Show the Inspector", target: self, action: #selector(inspectorClicked))
        return button
    }()
    lazy var shareButton: QuartoRibbonButton = {
        let button = QuartoRibbonButton(sigil: .shareOut, toolTip: "Share", target: self, action: #selector(shareClicked))
        return button
    }()
    let searchField = NSSearchField()
    private let effectView = NSVisualEffectView()
    private var toolbarViews: [NSView] { [viewButton, zoomControl, highlightButton, rotateButton, inspectorButton, shareButton, searchField] }
    private var isSearchUpdating = false

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = false
        wantsLayer = true
        setup()
        quartoRestyle()
    }

    /// Resolves the chrome for the active Harmony theme. Classic keeps the
    /// brushed-metal two-row chrome; Modern uses a translucent glass surface
    /// with borderless toolbar controls.
    func quartoRestyle() {
        let modern = QuartoPalette.isModern
        effectView.isHidden = !(modern && QuartoPalette.usesBlur)
        titleLabel.textColor = QuartoPalette.titleText
        titleIcon.contentTintColor = QuartoPalette.titleText
        titleLabel.font = NSFont.systemFont(ofSize: 13, weight: modern ? .semibold : .semibold)
        viewButton.appearance = modern ? nil : NSAppearance(named: .aqua)
        searchField.appearance = modern ? nil : NSAppearance(named: .aqua)
        quartoFoldRibbon()
        needsLayout = true
        needsDisplay = true
        subviews.forEach { $0.needsDisplay = true }
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    private func setup() {
        effectView.translatesAutoresizingMaskIntoConstraints = true
        effectView.material = .headerView
        effectView.blendingMode = .withinWindow
        effectView.state = .active
        effectView.isHidden = true
        addSubview(effectView)

        titleContainer.translatesAutoresizingMaskIntoConstraints = true
        titleContainer.wantsLayer = true
        addSubview(titleContainer)

        titleIcon.imageScaling = .scaleProportionallyUpOrDown
        titleIcon.translatesAutoresizingMaskIntoConstraints = false
        titleContainer.addSubview(titleIcon)
        titleLabel.font = NSFont.systemFont(ofSize: 13, weight: .semibold)
        titleLabel.textColor = QuartoPalette.titleText
        titleLabel.alignment = .center
        titleLabel.lineBreakMode = .byTruncatingMiddle
        titleLabel.translatesAutoresizingMaskIntoConstraints = false
        titleContainer.addSubview(titleLabel)
        NSLayoutConstraint.activate([
            titleIcon.leadingAnchor.constraint(equalTo: titleContainer.leadingAnchor, constant: 4),
            titleIcon.centerYAnchor.constraint(equalTo: titleContainer.centerYAnchor),
            titleIcon.widthAnchor.constraint(equalToConstant: 16),
            titleIcon.heightAnchor.constraint(equalToConstant: 16),
            titleLabel.leadingAnchor.constraint(equalTo: titleIcon.trailingAnchor, constant: 5),
            titleLabel.trailingAnchor.constraint(equalTo: titleContainer.trailingAnchor, constant: -4),
            titleLabel.centerYAnchor.constraint(equalTo: titleContainer.centerYAnchor),
            titleLabel.heightAnchor.constraint(equalToConstant: 18),
        ])
        titleContainer.setAccessibilityRole(.staticText)
        titleContainer.setAccessibilityLabel("Title")

        viewButton.image = quartoGlyph(.railToggle, pointSize: 15, weight: .regular)
        viewButton.title = ""
        viewButton.imagePosition = .imageOnly
        viewButton.showsChevron = true
        viewButton.buttonWidth = 44
        viewButton.appearance = NSAppearance(named: .aqua)
        viewButton.menuProvider = { [weak self] sender in self?.onViewMenu?(sender) ?? NSMenu() }
        viewButton.toolTip = "Choose sidebar display"
        viewButton.setAccessibilityLabel("View")
        addSubview(viewButton)
        addSubview(zoomControl)
        addSubview(highlightButton)
        addSubview(rotateButton)
        addSubview(inspectorButton)
        addSubview(shareButton)

        searchField.translatesAutoresizingMaskIntoConstraints = false
        searchField.placeholderString = "Search"
        searchField.sendsSearchStringImmediately = true
        searchField.sendsWholeSearchString = false
        searchField.target = self
        searchField.action = #selector(searchFieldAction(_:))
        searchField.delegate = self
        searchField.controlSize = .regular
        searchField.font = NSFont.systemFont(ofSize: 12)
        searchField.focusRingType = .exterior
        searchField.setAccessibilityLabel("Search documents and file names for text")
        searchField.toolTip = "Search documents and file names for text"
        addSubview(searchField)

        // Clicking the title bar background allows dragging; double click zooms.
        setAccessibilityRole(.toolbar)
    }

    func setSearchText(_ text: String) {
        if searchField.stringValue != text {
            isSearchUpdating = true
            searchField.stringValue = text
            isSearchUpdating = false
        }
    }

    func focusSearchField() {
        window?.makeFirstResponder(searchField)
        searchField.currentEditor()?.selectAll(nil)
    }

    private func quartoLayHeadline() {
        let icon = documentIcon ?? quartoGlyph(.plainPage, pointSize: 16, weight: .regular)
        titleIcon.image = icon
        titleIcon.isHidden = icon == nil
        titleLabel.stringValue = displayTitle
        titleContainer.setAccessibilityLabel(displayTitle)
        setAccessibilityLabel(displayTitle)
        needsLayout = true
    }

    private func quartoFoldRibbon() {
        toolbarViews.forEach { $0.isHidden = quartoRibbonStowed }
        toolbarHeightConstraint?.constant = quartoRibbonStowed ? 0 : QuartoPalette.toolbarHeight
        chromeHeightConstraint?.constant = quartoRibbonStowed ? QuartoPalette.titlebarHeight : QuartoPalette.chromeHeight
    }

    override func layout() {
        super.layout()
        effectView.frame = bounds
        let w = bounds.width
        let titleH = QuartoPalette.titlebarHeight
        let toolbarY = titleH
        let toolbarH = quartoRibbonStowed ? 0 : QuartoPalette.toolbarHeight
        let controlY = toolbarY + (toolbarH - 26) / 2

        // Centered title in the titlebar.
        let maxTitleWidth = max(120, w - 2 * 150)
        let textWidth = ceil((displayTitle as NSString).size(withAttributes: [.font: titleLabel.font!]).width)
        let containerWidth = min(maxTitleWidth, textWidth + 46)
        titleContainer.frame = NSRect(x: (w - containerWidth) / 2, y: 0, width: containerWidth, height: titleH)

        guard !quartoRibbonStowed else { return }
        viewButton.frame = NSRect(x: 14, y: controlY, width: 44, height: 26)
        zoomControl.frame = NSRect(x: viewButton.frame.maxX + 8, y: controlY, width: 90, height: 26)

        let searchWidth: CGFloat = min(300, max(150, w * 0.25))
        searchField.frame = NSRect(x: w - 14 - searchWidth, y: controlY + 1, width: searchWidth, height: 24)
        var rightX = searchField.frame.minX - 8
        shareButton.isHidden = quartoRibbonStowed
        inspectorButton.isHidden = quartoRibbonStowed
        rotateButton.isHidden = quartoRibbonStowed
        highlightButton.isHidden = quartoRibbonStowed
        shareButton.frame = NSRect(x: rightX - 32, y: controlY, width: 32, height: 26); rightX -= 38
        inspectorButton.frame = NSRect(x: rightX - 32, y: controlY, width: 32, height: 26); rightX -= 38
        rotateButton.frame = NSRect(x: rightX - 32, y: controlY, width: 32, height: 26); rightX -= 40
        highlightButton.frame = NSRect(x: rightX - 62, y: controlY, width: 62, height: 26)
    }

    // MARK: Drawing

    override func draw(_ dirtyRect: NSRect) {
        let w = bounds.width
        let h = bounds.height
        let full = NSRect(x: 0, y: 0, width: w, height: h)

        if QuartoPalette.isModern {
            if QuartoPalette.usesBlur {
                // Translucent warm-stone tint over the header material.
                QuartoPalette.chromeTop.withAlphaComponent(QuartoPalette.isDark ? 0.42 : 0.58).setFill()
                full.fill()
            } else if let gradient = NSGradient(starting: QuartoPalette.chromeTop, ending: QuartoPalette.chromeBottom) {
                gradient.draw(in: full, angle: -90)
            }
            QuartoPalette.chromeHairline.withAlphaComponent(0.85).setFill()
            NSRect(x: 0, y: h - 1, width: w, height: 1).fill()
            return
        }

        // The continuous brushed-metal gradient.
        if let gradient = NSGradient(colorsAndLocations:
            (QuartoPalette.chromeTop, 0.0),
            (QuartoPalette.chromeUpper, 0.28),
            (QuartoPalette.chromeMid, 0.72),
            (QuartoPalette.chromeBottom, 1.0)) {
            gradient.draw(in: full, angle: -90)
        }

        // Very fine horizontal brushing, visible only as a soft texture.
        NSGraphicsContext.current?.saveGraphicsState()
        NSBezierPath(rect: full).addClip()
        var y: CGFloat = 0
        while y < h {
            NSColor(calibratedWhite: 1, alpha: 0.026).setFill()
            NSRect(x: 0, y: y, width: w, height: 1).fill()
            NSColor(calibratedWhite: 0, alpha: 0.018).setFill()
            NSRect(x: 0, y: y + 1, width: w, height: 1).fill()
            y += 2
        }
        NSGraphicsContext.current?.restoreGraphicsState()

        // Light top highlight and the separation between titlebar and toolbar.
        NSColor(calibratedWhite: 1, alpha: 0.72).setFill()
        NSRect(x: 0, y: 0, width: w, height: 1).fill()
        if quartoRibbonStowed {
            QuartoPalette.chromeHairline.setFill()
            NSRect(x: 0, y: h - 1, width: w, height: 1).fill()
            return
        }
        QuartoPalette.chromeTitleDivider.setFill()
        NSRect(x: 0, y: QuartoPalette.titlebarHeight - 1, width: w, height: 1).fill()
        NSColor(calibratedWhite: 1, alpha: 0.38).setFill()
        NSRect(x: 0, y: QuartoPalette.titlebarHeight, width: w, height: 1).fill()

        // Bottom hairline of the toolbar.
        NSColor(calibratedWhite: 0.35, alpha: 0.55).setFill()
        NSRect(x: 0, y: h - 1.5, width: w, height: 1.5).fill()
    }

    // MARK: Events and actions

    override var mouseDownCanMoveWindow: Bool { true }

    override func mouseDown(with event: NSEvent) {
        if event.clickCount == 2 {
            onTitleDoubleClick?()
        } else {
            window?.performDrag(with: event)
        }
    }

    @objc private func zoomSegmentClicked(_ sender: QuartoPillSelector) {
        switch sender.tag {
        case 0: onZoomOut?()
        case 1: onActualSize?()
        default: onZoomIn?()
        }
    }

    @objc private func rotateClicked() { onRotate?() }
    @objc private func inspectorClicked() { onInspector?() }
    @objc private func shareClicked() { onShare?(shareButton) }
    @objc private func searchFieldAction(_ sender: NSSearchField) {
        if isSearchUpdating { return }
        if sender.stringValue.isEmpty {
            onSearchTextChanged?("")
        } else {
            onSearchSubmit?(sender.stringValue)
        }
    }
}

extension QuartoRibbonBar: NSSearchFieldDelegate {
    func controlTextDidChange(_ obj: Notification) {
        guard let field = obj.object as? NSSearchField, field === searchField else { return }
        onSearchTextChanged?(field.stringValue)
    }
}

/// The search options strip shown under the toolbar while a search is active.
final class QuartoLookupStrip: QuartoUprightView {
    var onSortChanged: ((Int) -> Void)?
    var onPrevious: (() -> Void)?
    var onNext: (() -> Void)?
    var onDone: (() -> Void)?

    let sortLabel = NSTextField(labelWithString: "Sort by:")
    lazy var sortControl = QuartoPillSelector(style: .selection, segments: [
        .init(image: nil, title: "Search Rank", toolTip: "Sort by search rank", accessibilityLabel: "Search Rank"),
        .init(image: nil, title: "Page Order", toolTip: "Sort by page order", accessibilityLabel: "Page Order"),
    ], target: self, action: #selector(sortChanged(_:)))
    let foundLabel = NSTextField(labelWithString: "Found on 0 pages")
    lazy var prevButton = QuartoRibbonButton(sigil: .chevronLeft, toolTip: "Previous result page", width: 26, target: self, action: #selector(prevClicked))
    lazy var nextButton = QuartoRibbonButton(sigil: .chevronRight, toolTip: "Next result page", width: 26, target: self, action: #selector(nextClicked))
    lazy var doneButton = QuartoBeadTextButton(title: "Done", target: self, action: #selector(doneClicked), width: 54)
    private let effectView = NSVisualEffectView()

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = true
        effectView.translatesAutoresizingMaskIntoConstraints = true
        effectView.material = .headerView
        effectView.blendingMode = .withinWindow
        effectView.state = .active
        effectView.autoresizingMask = [.width, .height]
        effectView.frame = bounds
        addSubview(effectView)
        sortLabel.translatesAutoresizingMaskIntoConstraints = false
        addSubview(sortLabel)
        sortControl.segmentWidth = 72
        sortControl.selectedIndex = 0
        addSubview(sortControl)
        foundLabel.alignment = .right
        foundLabel.translatesAutoresizingMaskIntoConstraints = false
        addSubview(foundLabel)
        addSubview(prevButton)
        addSubview(nextButton)
        addSubview(doneButton)
        doneButton.isAccent = true
        quartoRestyle()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    func quartoRestyle() {
        let modern = QuartoPalette.isModern
        effectView.isHidden = !(modern && QuartoPalette.usesBlur)
        sortLabel.font = NSFont.systemFont(ofSize: modern ? 12 : 11, weight: modern ? .semibold : .bold)
        sortLabel.textColor = QuartoPalette.primaryText
        sortControl.textFont = NSFont.systemFont(ofSize: modern ? 11.5 : 11, weight: modern ? .medium : .semibold)
        foundLabel.font = NSFont.systemFont(ofSize: modern ? 12 : 11, weight: modern ? .medium : .semibold)
        foundLabel.textColor = QuartoPalette.primaryText
        needsLayout = true
        needsDisplay = true
        subviews.forEach { $0.needsDisplay = true }
    }

    func update(foundPages: Int, currentPageResult: Int, sortIndex: Int) {
        foundLabel.stringValue = foundPages == 1 ? "Found on 1 page" : "Found on \(foundPages) pages"
        sortControl.selectedIndex = sortIndex
        prevButton.isEnabled = foundPages > 0 && currentPageResult > 0
        nextButton.isEnabled = foundPages > 0 && currentPageResult < foundPages - 1
    }

    override func layout() {
        super.layout()
        effectView.frame = bounds
        let midY = bounds.midY
        let labelWidth = ceil((sortLabel.stringValue as NSString).size(withAttributes: [.font: sortLabel.font!]).width)
        sortLabel.frame = NSRect(x: 14, y: midY - 8, width: labelWidth + 2, height: 16)
        sortControl.frame = NSRect(x: sortLabel.frame.maxX + 8, y: midY - 12, width: 150, height: 24)

        doneButton.sizeToFit()
        let doneWidth: CGFloat = 54
        doneButton.frame = NSRect(x: bounds.width - 12 - doneWidth, y: midY - 12, width: doneWidth, height: 24)
        nextButton.frame = NSRect(x: doneButton.frame.minX - 6 - 26, y: midY - 13, width: 26, height: 26)
        prevButton.frame = NSRect(x: nextButton.frame.minX - 3 - 26, y: midY - 13, width: 26, height: 26)
        let foundWidth = ceil((foundLabel.stringValue as NSString).size(withAttributes: [.font: foundLabel.font!]).width) + 4
        foundLabel.frame = NSRect(x: prevButton.frame.minX - 12 - foundWidth, y: midY - 8, width: foundWidth, height: 16)
    }

    override func draw(_ dirtyRect: NSRect) {
        let full = bounds
        if QuartoPalette.isModern {
            if !QuartoPalette.usesBlur {
                QuartoPalette.optionsBottom.setFill()
                full.fill()
            }
            QuartoPalette.optionsSeparator.setFill()
            NSRect(x: 0, y: bounds.height - 1, width: bounds.width, height: 1).fill()
            return
        }
        if let gradient = NSGradient(starting: QuartoPalette.optionsTop, ending: QuartoPalette.optionsBottom) {
            gradient.draw(in: full, angle: -90)
        }
        NSColor(calibratedWhite: 1, alpha: 0.6).setFill()
        NSRect(x: 0, y: 0, width: bounds.width, height: 1).fill()
        QuartoPalette.optionsSeparator.setFill()
        NSRect(x: 0, y: bounds.height - 1, width: bounds.width, height: 1).fill()
    }

    @objc private func sortChanged(_ sender: QuartoPillSelector) { onSortChanged?(sender.tag) }
    @objc private func prevClicked() { onPrevious?() }
    @objc private func nextClicked() { onNext?() }
    @objc private func doneClicked() { onDone?() }
}
