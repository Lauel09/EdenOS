// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit

private func quartoGlyphFromText(_ text: String, font: NSFont, color: NSColor = .black) -> NSImage {
    let attrs: [NSAttributedString.Key: Any] = [.font: font, .foregroundColor: color]
    let size = (text as NSString).size(withAttributes: attrs)
    let image = NSImage(size: NSSize(width: ceil(size.width) + 2, height: ceil(size.height)))
    image.lockFocus()
    (text as NSString).draw(at: NSPoint(x: 1, y: 0), withAttributes: attrs)
    image.unlockFocus()
    image.isTemplate = true
    return image
}

/// A compact colour/marker well with a chevron, drawn in the classic toolbar style.
final class QuartoPigmentWell: QuartoRibbonMenuButton {
    enum Kind { case color, marker }
    var swatchKind: Kind = .color { didSet { needsDisplay = true } }
    var swatchColor: NSColor = .systemRed { didSet { needsDisplay = true } }

    override var intrinsicContentSize: NSSize { NSSize(width: 46, height: 26) }

    override func draw(_ dirtyRect: NSRect) {
        let rect = bounds.insetBy(dx: 0.5, dy: 0.5)
        if QuartoPalette.isModern {
            let pillRect = bounds.insetBy(dx: 1, dy: 1)
            let pill = NSBezierPath.quartoPillPath(pillRect, radius: min(7, pillRect.height / 2))
            if isActive && isEnabled {
                quartoRampPaint(in: pill, top: QuartoPalette.buttonActiveTop, bottom: QuartoPalette.buttonActiveBottom, bounds: pillRect)
            } else if isPressed && isEnabled {
                QuartoPalette.buttonPressedTop.setFill()
                pill.fill()
            }
            let well = NSRect(x: 7, y: (bounds.height - 18) / 2, width: 22, height: 18)
            let wellPath = NSBezierPath.quartoPillPath(well, radius: 4)
            (QuartoPalette.isDark ? NSColor(calibratedWhite: 0.28, alpha: 1) : NSColor(calibratedWhite: 0.97, alpha: 1)).setFill()
            wellPath.fill()
            if swatchKind == .color {
                let chip = NSBezierPath.quartoPillPath(well.insetBy(dx: 3.5, dy: 3.5), radius: 2.5)
                swatchColor.setFill()
                chip.fill()
            } else {
                let stroke = NSBezierPath()
                stroke.move(to: NSPoint(x: well.minX + 4, y: well.maxY - 4))
                stroke.line(to: NSPoint(x: well.maxX - 4, y: well.minY + 4))
                stroke.lineWidth = 4
                stroke.lineCapStyle = .round
                swatchColor.setStroke()
                stroke.stroke()
            }
            QuartoPalette.separator.setStroke()
            wellPath.lineWidth = 0.75
            wellPath.stroke()
            let chevronColor = isActive ? NSColor.white : QuartoPalette.buttonGlyph
            let chevron = quartoStained(quartoGlyph(.chevronDown, pointSize: 7.5, weight: .bold), chevronColor)
            chevron.draw(in: NSRect(x: bounds.width - 14, y: bounds.midY - chevron.size.height / 2 + 0.5,
                                    width: chevron.size.width, height: chevron.size.height),
                         from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
            return
        }
        let path = NSBezierPath.quartoPillPath(rect, radius: 5)
        if isActive {
            quartoRampPaint(in: path, top: QuartoPalette.buttonActiveTop, bottom: QuartoPalette.buttonActiveBottom, bounds: rect)
        } else {
            quartoRampPaint(in: path, top: QuartoPalette.buttonTop, bottom: QuartoPalette.buttonBottom, bounds: rect)
        }
        (isActive ? QuartoPalette.buttonActiveBorder : QuartoPalette.buttonBorder).setStroke()
        path.lineWidth = 1
        path.stroke()

        let wellRect = NSRect(x: 7, y: 5, width: 22, height: 16)
        switch swatchKind {
        case .color:
            let well = NSBezierPath.quartoPillPath(wellRect, radius: 3.5)
            NSColor.white.setFill()
            well.fill()
            let chip = NSBezierPath.quartoPillPath(wellRect.insetBy(dx: 3.5, dy: 3.5), radius: 2)
            swatchColor.setFill()
            chip.fill()
            NSColor(calibratedWhite: 0.35, alpha: 0.75).setStroke()
            well.lineWidth = 1
            well.stroke()
        case .marker:
            let well = NSBezierPath.quartoPillPath(wellRect, radius: 3.5)
            NSColor.white.setFill()
            well.fill()
            NSColor(calibratedWhite: 0.35, alpha: 0.75).setStroke()
            well.lineWidth = 1
            well.stroke()
            let stroke = NSBezierPath()
            stroke.move(to: NSPoint(x: wellRect.minX + 4, y: wellRect.maxY - 4))
            stroke.line(to: NSPoint(x: wellRect.maxX - 4, y: wellRect.minY + 4))
            stroke.lineWidth = 4
            stroke.lineCapStyle = .round
            swatchColor.setStroke()
            stroke.stroke()
        }
        let chevron = quartoStained(quartoGlyph(.chevronDown, pointSize: 7.5, weight: .bold), QuartoPalette.buttonGlyph)
        chevron.draw(in: NSRect(x: bounds.width - 14, y: bounds.midY - chevron.size.height / 2 + 0.5,
                                width: chevron.size.width, height: chevron.size.height),
                     from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
    }
}

/// The secondary toolbar with the annotation tools, shown beneath the main
/// toolbar while markup mode is active.
final class QuartoInkShelf: QuartoUprightView {
    var onToolSelected: ((QuartoInkTool) -> Void)?
    var onShapesMenu: ((NSView) -> NSMenu?)?
    var onSignatureMenu: ((NSView) -> NSMenu?)?
    var onLineStyleMenu: ((NSView) -> NSMenu?)?
    var onColorMenu: ((NSView) -> NSMenu?)?
    var onMarkerMenu: ((NSView) -> NSMenu?)?
    var onTextStyleMenu: ((NSView) -> NSMenu?)?
    var onCrop: (() -> Void)?

    private lazy var textSelectButton = toolButton(sigil: .cursorBar, tooltip: "Text Selection", action: #selector(textSelectClicked))
    private lazy var rectSelectButton = toolButton(sigil: .marquee, tooltip: "Rectangular Selection", action: #selector(rectSelectClicked))
    private lazy var smartSelectButton = toolButton(sigil: .marqueeAuto, tooltip: "Automatic Selection", action: #selector(smartSelectClicked))
    private lazy var sketchButton = toolButton(sigil: .sketchNib, tooltip: "Sketch", action: #selector(sketchClicked))
    private lazy var shapesButton: QuartoRibbonMenuButton = {
        let button = QuartoRibbonMenuButton(frame: .zero)
        button.image = quartoGlyph(.shapePair, pointSize: 14, weight: .regular)
        button.title = ""
        button.imagePosition = .imageOnly
        button.showsChevron = true
        button.buttonWidth = 48
        button.toolTip = "Shapes"
        button.setAccessibilityLabel("Shapes")
        button.menuProvider = { [weak self] sender in self?.onShapesMenu?(sender) ?? NSMenu() }
        return button
    }()
    private lazy var textButton = toolButton(sigil: .glyphBox, tooltip: "Text", action: #selector(textClicked))
    private lazy var signatureButton: QuartoRibbonMenuButton = {
        let button = QuartoRibbonMenuButton(frame: .zero)
        button.image = quartoGlyph(.quill, pointSize: 15, weight: .regular)
        button.title = ""
        button.imagePosition = .imageOnly
        button.showsChevron = true
        button.buttonWidth = 48
        button.toolTip = "Signature"
        button.setAccessibilityLabel("Signature")
        button.menuProvider = { [weak self] sender in self?.onSignatureMenu?(sender) ?? NSMenu() }
        return button
    }()
    private lazy var noteButton = toolButton(sigil: .noteSlip, tooltip: "Note", action: #selector(noteClicked))
    private lazy var lineStyleButton: QuartoRibbonMenuButton = {
        let button = QuartoRibbonMenuButton(frame: .zero)
        button.image = quartoGlyph(.lineStack, pointSize: 14, weight: .regular)
        button.title = ""
        button.imagePosition = .imageOnly
        button.showsChevron = true
        button.buttonWidth = 46
        button.toolTip = "Line Style"
        button.setAccessibilityLabel("Line Style")
        button.menuProvider = { [weak self] sender in self?.onLineStyleMenu?(sender) ?? NSMenu() }
        return button
    }()
    private lazy var colorButton: QuartoPigmentWell = {
        let button = QuartoPigmentWell(frame: .zero)
        button.swatchKind = .color
        button.toolTip = "Color"
        button.setAccessibilityLabel("Color")
        button.menuProvider = { [weak self] sender in self?.onColorMenu?(sender) ?? NSMenu() }
        return button
    }()
    private lazy var markerButton: QuartoPigmentWell = {
        let button = QuartoPigmentWell(frame: .zero)
        button.swatchKind = .marker
        button.toolTip = "Highlight Color"
        button.setAccessibilityLabel("Highlight Color")
        button.menuProvider = { [weak self] sender in self?.onMarkerMenu?(sender) ?? NSMenu() }
        return button
    }()
    private lazy var textStyleButton: QuartoRibbonMenuButton = {
        let button = QuartoRibbonMenuButton(frame: .zero)
        button.image = quartoGlyphFromText("Aa", font: NSFont.systemFont(ofSize: 14, weight: .medium))
        button.title = ""
        button.imagePosition = .imageOnly
        button.showsChevron = true
        button.buttonWidth = 46
        button.toolTip = "Text Style"
        button.setAccessibilityLabel("Text Style")
        button.menuProvider = { [weak self] sender in self?.onTextStyleMenu?(sender) ?? NSMenu() }
        return button
    }()
    private lazy var cropButton = toolButton(sigil: .cropFrame, tooltip: "Crop", action: #selector(cropClicked))

    private var toolButtons: [QuartoInkTool: QuartoRibbonButton] {
        [.textSelection: textSelectButton, .rectSelection: rectSelectButton, .automaticSelection: smartSelectButton,
         .sketch: sketchButton, .text: textButton, .note: noteButton]
    }
    private var isImageDocument = false
    private var hasSelection = false
    private let effectBackground = NSVisualEffectView()
    private var glassBackground: NSView?
    private var pillFrame: NSRect = .zero

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = true
        wantsLayer = true
        effectBackground.material = .popover
        effectBackground.blendingMode = .withinWindow
        effectBackground.state = .active
        effectBackground.wantsLayer = true
        effectBackground.isHidden = true
        addSubview(effectBackground)
        if #available(macOS 26.0, *) {
            let glass = NSGlassEffectView()
            glass.style = .regular
            glass.cornerRadius = 21
            glass.isHidden = true
            glassBackground = glass
            addSubview(glass)
        }
        [textSelectButton, rectSelectButton, smartSelectButton, sketchButton, shapesButton, textButton,
         signatureButton, noteButton, lineStyleButton, colorButton, markerButton, textStyleButton, cropButton].forEach { addSubview($0) }
        update(quartoActiveInk: .textSelection, quartoMarkerPigment: QuartoPalette.markerPalette[0].1,
               quartoInkPigment: QuartoPalette.annotationPalette[0].1, lineWidth: 2,
               quartoInkFlavor: QuartoInkFlavor(fontSize: 18, isBold: false, isItalic: false),
               isImage: false, hasSelection: false)
        quartoRestyle()
    }

    func quartoRestyle() {
        let modern = QuartoPalette.isModern
        let glass = modern && QuartoPalette.usesLiquidGlass
        glassBackground?.isHidden = !glass
        effectBackground.isHidden = !(modern && QuartoPalette.usesBlur && !glass)
        if let glassView = glassBackground {
            glassView.layer?.cornerRadius = 21
        }
        effectBackground.layer?.cornerRadius = 21
        effectBackground.layer?.masksToBounds = true
        needsLayout = true
        needsDisplay = true
        subviews.forEach { $0.needsDisplay = true }
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    private func toolButton(sigil: QuartoSigil, tooltip: String, action: Selector) -> QuartoRibbonButton {
        let button = QuartoRibbonButton(sigil: sigil, toolTip: tooltip, target: self, action: action)
        button.glyphSize = 14
        return button
    }

    func update(quartoActiveInk: QuartoInkTool, quartoMarkerPigment: NSColor, quartoInkPigment: NSColor, lineWidth: CGFloat,
                quartoInkFlavor: QuartoInkFlavor, isImage: Bool, hasSelection: Bool) {
        self.isImageDocument = isImage
        self.hasSelection = hasSelection
        for (tool, button) in toolButtons {
            button.isActive = quartoActiveInk == tool || (tool == .rectSelection && quartoActiveInk == .redact)
            button.isEnabled = isImage ? (tool != .textSelection) : true
        }
        sketchButton.isEnabled = !isImage
        if quartoActiveInk == .automaticSelection && isImage {
            smartSelectButton.isActive = true
        }
        let shapeTools: [QuartoInkTool] = [.rectangle, .oval, .line, .arrow, .polygon, .star, .speechBubble, .mask]
        shapesButton.isActive = shapeTools.contains(quartoActiveInk)
        signatureButton.isActive = quartoActiveInk == .signature
        markerButton.swatchColor = quartoMarkerPigment
        colorButton.swatchColor = quartoInkPigment
        cropButton.isEnabled = isImage && hasSelection
        needsLayout = true
    }

    private var separatorXs: [CGFloat] = []

    override func layout() {
        super.layout()
        let modern = QuartoPalette.isModern
        let y = (bounds.height - 26) / 2
        let groups: [[NSView]] = [
            [textSelectButton, rectSelectButton, smartSelectButton, sketchButton],
            [shapesButton, textButton, signatureButton, noteButton],
            [lineStyleButton, colorButton, markerButton, textStyleButton, cropButton],
        ]
        let baseGap: CGFloat = modern ? 2 : 5
        let baseSep: CGFloat = modern ? 12 : 13
        let baseWidths: [[CGFloat]] = groups.map { group in
            group.map { view in
                let base = (view as? QuartoRibbonButton)?.intrinsicContentSize.width ?? 40
                return modern ? min(base, 44) : base
            }
        }
        let flatTotal = baseWidths.flatMap { $0 }.reduce(0, +)
            + CGFloat(groups.reduce(0) { $0 + max(0, $1.count - 1) }) * baseGap
            + CGFloat(groups.count - 1) * baseSep * 2
        let horizontalInset: CGFloat = modern ? 34 : 20
        let available = max(140, bounds.width - horizontalInset)
        let scale = min(1, available / max(1, flatTotal))
        let gap = max(2, baseGap * scale)
        let sep = max(5, baseSep * scale)
        var widths: [[CGFloat]] = baseWidths.map { row in row.map { max(22, $0 * scale) } }
        var total = widths.flatMap { $0 }.reduce(0, +)
            + CGFloat(groups.reduce(0) { $0 + max(0, $1.count - 1) }) * gap
            + CGFloat(groups.count - 1) * sep * 2
        if total > available {
            let trim = available / total
            widths = widths.map { $0.map { max(20, $0 * trim) } }
            total = widths.flatMap { $0 }.reduce(0, +)
                + CGFloat(groups.reduce(0) { $0 + max(0, $1.count - 1) }) * gap
                + CGFloat(groups.count - 1) * sep * 2
        }
        var x = max(10, (bounds.width - total) / 2)
        separatorXs = []
        for (groupIndex, group) in groups.enumerated() {
            for (i, view) in group.enumerated() {
                let width = widths[groupIndex][i]
                view.frame = NSRect(x: x, y: y, width: width, height: 26)
                x += width + gap
            }
            x -= gap
            if groupIndex < groups.count - 1 {
                separatorXs.append(x + sep)
                x += sep * 2
            }
        }
        if modern {
            // A floating glass bar (Liquid Glass capsule) inset from the edges.
            let pillH: CGFloat = min(42, bounds.height - 8)
            let pillW = min(bounds.width - 12, total + 28)
            pillFrame = NSRect(x: (bounds.width - pillW) / 2, y: (bounds.height - pillH) / 2, width: pillW, height: pillH)
            glassBackground?.frame = pillFrame
            effectBackground.frame = pillFrame
        } else {
            pillFrame = .zero
            glassBackground?.frame = .zero
            effectBackground.frame = .zero
        }
    }

    override func draw(_ dirtyRect: NSRect) {
        if QuartoPalette.isModern {
            if !QuartoPalette.usesBlur {
                let pill = NSBezierPath.quartoPillPath(pillFrame, radius: min(21, pillFrame.height / 2))
                QuartoPalette.optionsTop.withAlphaComponent(0.95).setFill()
                pill.fill()
                QuartoPalette.optionsSeparator.setStroke()
                pill.lineWidth = 0.75
                pill.stroke()
            }
            return
        }
        if let gradient = NSGradient(colorsAndLocations: (QuartoPalette.optionsTop, 0), (QuartoPalette.optionsBottom, 1)) {
            gradient.draw(in: bounds, angle: -90)
        }
        NSColor(calibratedWhite: 1, alpha: 0.55).setFill()
        NSRect(x: 0, y: 0, width: bounds.width, height: 1).fill()
        // Group separators, positioned by the layout pass.
        for sepX in separatorXs {
            NSColor(calibratedWhite: 0.52, alpha: 0.6).setFill()
            NSRect(x: sepX, y: 8, width: 1, height: bounds.height - 16).fill()
            NSColor(calibratedWhite: 1, alpha: 0.7).setFill()
            NSRect(x: sepX + 1, y: 8, width: 1, height: bounds.height - 16).fill()
        }
        QuartoPalette.optionsSeparator.setFill()
        NSRect(x: 0, y: bounds.height - 1, width: bounds.width, height: 1).fill()
    }

    @objc private func textSelectClicked() { onToolSelected?(.textSelection) }
    @objc private func rectSelectClicked() { onToolSelected?(.rectSelection) }
    @objc private func smartSelectClicked() { onToolSelected?(.automaticSelection) }
    @objc private func sketchClicked() { onToolSelected?(.sketch) }
    @objc private func textClicked() { onToolSelected?(.text) }
    @objc private func noteClicked() { onToolSelected?(.note) }
    @objc private func cropClicked() { onCrop?() }
}
