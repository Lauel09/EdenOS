// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import PDFKit

enum QuartoRailMode: Int, CaseIterable {
    case thumbnails = 0
    case outline
    case annotations
    case bookmarks
    case contactSheet
    case search

    var title: String {
        switch self {
        case .thumbnails: return "Thumbnails"
        case .outline: return "Table of Contents"
        case .annotations: return "Highlights and Notes"
        case .bookmarks: return "Bookmarks"
        case .contactSheet: return "Contact Sheet"
        case .search: return "Search Results"
        }
    }
}

/// Generates and caches page thumbnails for the sidebar and search results.
final class QuartoLeafVault {
    let document: QuartoManuscript
    private var cache: [Int: NSImage] = [:]
    private var inFlight: Set<Int> = []
    private var waiting: [Int: [(NSImage?) -> Void]] = [:]

    init(document: QuartoManuscript) {
        self.document = document
    }

    var imageThumbnail: NSImage? {
        guard let asset = document.quartoRasterAsset else { return nil }
        let source = NSImage(cgImage: asset.image, size: NSSize(width: asset.image.width, height: asset.image.height))
        return QuartoLeafVault.resized(source, maxSize: NSSize(width: 360, height: 480))
    }

    func invalidate() {
        cache.removeAll()
        inFlight.removeAll()
        waiting.removeAll()
    }

    static func resized(_ image: NSImage, maxSize: NSSize) -> NSImage {
        let size = image.size
        guard size.width > 0, size.height > 0 else { return image }
        let scale = min(maxSize.width / size.width, maxSize.height / size.height)
        let target = NSSize(width: max(1, floor(size.width * scale)), height: max(1, floor(size.height * scale)))
        let result = NSImage(size: target)
        result.lockFocus()
        NSGraphicsContext.current?.imageInterpolation = .high
        image.draw(in: NSRect(origin: .zero, size: target), from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
        result.unlockFocus()
        return result
    }

    func cached(_ quartoLeafIndex: Int) -> NSImage? { cache[quartoLeafIndex] }

    func request(_ quartoLeafIndex: Int, completion: @escaping (NSImage?) -> Void) {
        if let cached = cache[quartoLeafIndex] { completion(cached); return }
        if inFlight.contains(quartoLeafIndex) {
            waiting[quartoLeafIndex, default: []].append(completion)
            return
        }
        guard let pdf = document.pdfDocument, let page = pdf.page(at: quartoLeafIndex) else { completion(nil); return }
        inFlight.insert(quartoLeafIndex)
        waiting[quartoLeafIndex, default: []].append(completion)
        let target = NSSize(width: 360, height: 480)
        DispatchQueue.global(qos: .userInitiated).async {
            let image = page.thumbnail(of: target, for: .mediaBox)
            DispatchQueue.main.async { [weak self] in
                guard let self else { return }
                self.cache[quartoLeafIndex] = image
                self.inFlight.remove(quartoLeafIndex)
                let callbacks = self.waiting.removeValue(forKey: quartoLeafIndex) ?? []
                callbacks.forEach { $0(image) }
            }
        }
    }
}

/// A small quartoPillPath glossy button used for the sidebar's add-page "+" control.
final class QuartoBeadButton: NSButton {
    var menuProvider: ((NSView) -> NSMenu?)?
    private var pressed = false

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = false
        isBordered = false
        focusRingType = .none
        setButtonType(.momentaryChange)
        toolTip = "Add pages"
        setAccessibilityLabel("Add pages")
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override var intrinsicContentSize: NSSize { NSSize(width: 28, height: 28) }

    override func highlight(_ flag: Bool) { pressed = flag; needsDisplay = true }

    override func draw(_ dirtyRect: NSRect) {
        if QuartoPalette.isModern {
            let rect = bounds.insetBy(dx: 2, dy: 2)
            let path = NSBezierPath(ovalIn: rect)
            let fill = QuartoPalette.isDark ? NSColor(calibratedWhite: 1, alpha: pressed ? 0.18 : 0.10)
                                    : NSColor(calibratedWhite: 1, alpha: pressed ? 0.90 : 0.65)
            fill.setFill()
            path.fill()
            QuartoPalette.separator.withAlphaComponent(0.8).setStroke()
            path.lineWidth = 0.75
            path.stroke()
            let plus = quartoStained(quartoGlyph(.plus, pointSize: 12, weight: .semibold),
                                   pressed ? QuartoPalette.accent : QuartoPalette.secondaryText)
            plus.draw(in: NSRect(x: bounds.midX - plus.size.width / 2, y: bounds.midY - plus.size.height / 2,
                                 width: plus.size.width, height: plus.size.height),
                      from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
            return
        }
        let rect = bounds.insetBy(dx: 1, dy: 1)
        let path = NSBezierPath(ovalIn: rect)
        NSGraphicsContext.current?.saveGraphicsState()
        let shadow = NSShadow()
        shadow.shadowColor = NSColor.black.withAlphaComponent(0.35)
        shadow.shadowBlurRadius = 2
        shadow.shadowOffset = NSSize(width: 0, height: -1)
        shadow.set()
        NSColor(calibratedWhite: 0.94, alpha: 1).setFill()
        path.fill()
        NSGraphicsContext.current?.restoreGraphicsState()
        let gradient = NSGradient(starting: pressed ? QuartoPalette.buttonPressedTop : NSColor(calibratedWhite: 0.99, alpha: 1),
                                  ending: pressed ? QuartoPalette.buttonPressedBottom : NSColor(calibratedWhite: 0.82, alpha: 1))
        gradient?.draw(in: path, angle: -90)
        NSColor(calibratedWhite: 0.48, alpha: 1).setStroke()
        path.lineWidth = 1
        path.stroke()
        let plus = quartoStained(quartoGlyph(.plus, pointSize: 13, weight: .semibold), QuartoPalette.buttonGlyph)
        plus.draw(in: NSRect(x: bounds.midX - plus.size.width / 2, y: bounds.midY - plus.size.height / 2,
                             width: plus.size.width, height: plus.size.height),
                  from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
    }

    override func mouseDown(with event: NSEvent) {
        guard let menu = menuProvider?(self) else { return }
        pressed = true
        needsDisplay = true
        menu.popUp(positioning: nil, at: NSPoint(x: 0, y: -4), in: self)
        pressed = false
        needsDisplay = true
    }
}

// MARK: - Header

final class QuartoRailCaption: QuartoUprightView {
    let iconView = NSImageView()
    let titleLabel = NSTextField(labelWithString: "")
    let detailLabel = NSTextField(labelWithString: "")

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = true
        titleLabel.font = NSFont.systemFont(ofSize: 11, weight: .semibold)
        titleLabel.textColor = QuartoPalette.primaryText
        titleLabel.lineBreakMode = .byTruncatingMiddle
        titleLabel.translatesAutoresizingMaskIntoConstraints = true
        addSubview(titleLabel)
        detailLabel.font = NSFont.systemFont(ofSize: 10.5, weight: .regular)
        detailLabel.textColor = QuartoPalette.secondaryText
        detailLabel.alignment = .right
        detailLabel.translatesAutoresizingMaskIntoConstraints = true
        addSubview(detailLabel)
        iconView.imageScaling = .scaleProportionallyUpOrDown
        iconView.translatesAutoresizingMaskIntoConstraints = true
        addSubview(iconView)
        quartoRestyle()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    func quartoRestyle() {
        if QuartoPalette.isModern {
            titleLabel.font = NSFont.systemFont(ofSize: 13, weight: .semibold)
            detailLabel.font = NSFont.systemFont(ofSize: 11, weight: .regular)
        } else {
            titleLabel.font = NSFont.systemFont(ofSize: 11, weight: .semibold)
            detailLabel.font = NSFont.systemFont(ofSize: 10.5, weight: .regular)
        }
        titleLabel.textColor = QuartoPalette.primaryText
        detailLabel.textColor = QuartoPalette.secondaryText
        iconView.contentTintColor = QuartoPalette.secondaryText
        needsLayout = true
        needsDisplay = true
    }

    override func layout() {
        super.layout()
        iconView.isHidden = iconView.image == nil
        let detailText = detailLabel.stringValue as NSString
        let detailWidth = ceil(detailText.size(withAttributes: [.font: detailLabel.font ?? NSFont.systemFont(ofSize: 11)]).width)
        let detailVisible = min(max(0, detailWidth), bounds.width * 0.48)
        let detailX = bounds.width - 10 - detailVisible
        if QuartoPalette.isModern {
            let iconSide: CGFloat = 16
            let titleX: CGFloat
            if iconView.image != nil {
                iconView.frame = NSRect(x: 12, y: (bounds.height - iconSide) / 2 + 1, width: iconSide, height: iconSide)
                titleX = 34
            } else {
                titleX = 14
            }
            titleLabel.frame = NSRect(x: titleX, y: (bounds.height - 17) / 2 + 1, width: max(40, detailX - 8 - titleX), height: 17)
            detailLabel.frame = NSRect(x: detailX, y: (bounds.height - 16) / 2 + 1, width: detailVisible, height: 16)
            return
        }
        let titleX: CGFloat
        if iconView.image != nil {
            iconView.frame = NSRect(x: 8, y: (bounds.height - 14) / 2, width: 14, height: 14)
            titleX = 26
        } else {
            titleX = 10
        }
        titleLabel.frame = NSRect(x: titleX, y: (bounds.height - 15) / 2, width: max(40, detailX - 6 - titleX), height: 15)
        detailLabel.frame = NSRect(x: detailX, y: (bounds.height - 15) / 2, width: detailVisible, height: 15)
    }

    override func draw(_ dirtyRect: NSRect) {
        if QuartoPalette.isModern {
            QuartoPalette.sidebarRowSeparator.setFill()
            NSRect(x: 0, y: bounds.height - 1, width: bounds.width, height: 1).fill()
            return
        }
        if let gradient = NSGradient(starting: QuartoPalette.sidebarHeaderTop, ending: QuartoPalette.sidebarHeaderBottom) {
            gradient.draw(in: bounds, angle: -90)
        }
        NSColor(calibratedWhite: 1, alpha: 0.5).setFill()
        NSRect(x: 0, y: 0, width: bounds.width, height: 1).fill()
        QuartoPalette.sidebarRowSeparator.setFill()
        NSRect(x: 0, y: bounds.height - 1, width: bounds.width, height: 1).fill()
    }
}

// MARK: - Thumbnail views

final class QuartoLeafCard: QuartoUprightView {
    let quartoLeafIndex: Int
    var image: NSImage? { didSet { needsDisplay = true } }
    var isSelected = false { didSet { needsDisplay = true } }
    var isHovered = false { didSet { needsDisplay = true } }
    var onClick: ((Int) -> Void)?
    private var trackingArea: NSTrackingArea?

    init(quartoLeafIndex: Int) {
        self.quartoLeafIndex = quartoLeafIndex
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = true
        setAccessibilityRole(.button)
        setAccessibilityLabel("Page \(quartoLeafIndex + 1)")
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override func updateTrackingAreas() {
        super.updateTrackingAreas()
        if let trackingArea { removeTrackingArea(trackingArea) }
        let area = NSTrackingArea(rect: bounds, options: [.mouseEnteredAndExited, .activeInKeyWindow, .inVisibleRect], owner: self, userInfo: nil)
        addTrackingArea(area)
        trackingArea = area
    }

    override func mouseEntered(with event: NSEvent) { isHovered = true }
    override func mouseExited(with event: NSEvent) { isHovered = false }
    override func mouseDown(with event: NSEvent) { onClick?(quartoLeafIndex) }

    override func draw(_ dirtyRect: NSRect) {
        let cardRect = bounds.insetBy(dx: 0.5, dy: 0.5)
        let modern = QuartoPalette.isModern
        if modern {
            let insetRect = bounds.insetBy(dx: 6, dy: 3)
            let radius: CGFloat = 10
            if isSelected {
                let path = NSBezierPath.quartoPillPath(insetRect, radius: radius)
                QuartoPalette.selectionGradientTop.setFill()
                path.fill()
            } else if isHovered {
                QuartoPalette.hairline.withAlphaComponent(0.18).setFill()
                NSBezierPath.quartoPillPath(insetRect, radius: radius).fill()
            }
        } else if isSelected {
            let path = NSBezierPath.quartoPillPath(cardRect, radius: 11)
            quartoRampPaint(in: path, top: QuartoPalette.selectionGradientTop, bottom: QuartoPalette.selectionGradientBottom, bounds: cardRect)
            NSColor(calibratedRed: 0.15, green: 0.32, blue: 0.72, alpha: 0.9).setStroke()
            path.lineWidth = 1
            path.stroke()
        } else if isHovered {
            NSColor(calibratedWhite: 0.0, alpha: 0.06).setFill()
            NSBezierPath.quartoPillPath(cardRect, radius: 11).fill()
        }

        let imageBox = NSRect(x: (bounds.width - 174) / 2, y: 12, width: 174, height: 230)
        let labelRect = NSRect(x: 12, y: bounds.height - 30, width: bounds.width - 24, height: 18)

        if let image {
            let size = image.size
            let scale = min(imageBox.width / max(1, size.width), imageBox.height / max(1, size.height))
            let drawSize = NSSize(width: floor(size.width * scale), height: floor(size.height * scale))
            let rect = NSRect(x: imageBox.midX - drawSize.width / 2, y: imageBox.midY - drawSize.height / 2,
                              width: drawSize.width, height: drawSize.height)
            NSGraphicsContext.current?.saveGraphicsState()
            let shadow = NSShadow()
            shadow.shadowColor = NSColor.black.withAlphaComponent(isSelected ? 0.35 : 0.28)
            shadow.shadowBlurRadius = 4
            shadow.shadowOffset = NSSize(width: 0, height: -1.5)
            shadow.set()
            NSColor.white.setFill()
            NSBezierPath(roundedRect: rect, xRadius: 1, yRadius: 1).fill()
            NSGraphicsContext.current?.restoreGraphicsState()
            NSGraphicsContext.current?.imageInterpolation = .high
            image.draw(in: rect, from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
            NSColor(calibratedWhite: 0.35, alpha: 0.55).setStroke()
            NSBezierPath(rect: rect.insetBy(dx: 0.5, dy: 0.5)).stroke()
        }

        let label = "\(quartoLeafIndex + 1)"
        let font = NSFont.systemFont(ofSize: modern ? 12 : 11, weight: modern ? (isSelected ? .semibold : .regular) : (isSelected ? .bold : .medium))
        let color: NSColor
        if modern {
            color = isSelected ? QuartoPalette.accent : QuartoPalette.secondaryText
        } else {
            color = isSelected ? NSColor.white : QuartoPalette.secondaryText
        }
        let attrs: [NSAttributedString.Key: Any] = [.font: font, .foregroundColor: color]
        let size = (label as NSString).size(withAttributes: attrs)
        (label as NSString).draw(at: NSPoint(x: labelRect.midX - size.width / 2, y: labelRect.midY - size.height / 2), withAttributes: attrs)
    }
}

final class QuartoLeafDeck: QuartoUprightView {
    let scrollView = NSScrollView()
    let overlay = QuartoVintageScrollLayer(frame: .zero)
    let documentView = QuartoUprightView()
    private(set) var cards: [QuartoLeafCard] = []
    var onSelectPage: ((Int) -> Void)?
    private let store: QuartoLeafVault
    private let pageCount: Int
    private let hasAddButton: Bool
    private let horizontalInset: CGFloat = 20
    private let cardHeight: CGFloat = 280
    private let spacing: CGFloat = 8

    init(store: QuartoLeafVault, isPDF: Bool) {
        self.store = store
        self.pageCount = isPDF ? (store.document.pdfDocument?.pageCount ?? 0) : 1
        self.hasAddButton = isPDF
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = true
        scrollView.translatesAutoresizingMaskIntoConstraints = true
        scrollView.backgroundColor = QuartoPalette.sidebarSolidBackground
        scrollView.borderType = .noBorder
        addSubview(scrollView)
        scrollView.documentView = documentView
        overlay.frame = bounds
        overlay.autoresizingMask = [.width, .height]
        addSubview(overlay)
        overlay.attach(to: scrollView)
        quartoRestyle()

        for index in 0..<pageCount {
            let card = QuartoLeafCard(quartoLeafIndex: index)
            card.onClick = { [weak self] page in
                self?.quartoHighlightLeaf(page)
                self?.onSelectPage?(page)
            }
            documentView.addSubview(card)
            cards.append(card)
            if let pdf = store.document.pdfDocument {
                let page = pdf.page(at: index)
                card.setAccessibilityLabel("Page \(index + 1)\(page?.label.map { " – \($0)" } ?? "")")
                if let cached = store.cached(index) {
                    card.image = cached
                } else {
                    let weakCard = card
                    store.request(index) { image in
                        if weakCard.quartoLeafIndex == index { weakCard.image = image }
                    }
                }
            } else {
                card.image = store.imageThumbnail
            }
        }
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    deinit {
        NotificationCenter.default.removeObserver(self)
    }

    @objc private func boundsDidChange(_ note: Notification) { needsLayout = true }

    func quartoRestyle() {
        let classic = QuartoPalette.isClassic
        scrollView.drawsBackground = classic
        scrollView.backgroundColor = QuartoPalette.sidebarSolidBackground
        scrollView.hasVerticalScroller = !classic
        scrollView.scrollerStyle = classic ? .legacy : .overlay
        scrollView.autohidesScrollers = true
        overlay.isHidden = !classic
        cards.forEach { $0.needsDisplay = true }
        needsLayout = true
        needsDisplay = true
    }

    override func layout() {
        super.layout()
        scrollView.frame = bounds
        let topInset: CGFloat = 8
        let bottomInset: CGFloat = hasAddButton ? 46 : 16
        let contentHeight = topInset + CGFloat(cards.count) * (cardHeight + spacing) + bottomInset
        let width = max(bounds.width, 200)
        documentView.frame = NSRect(x: 0, y: 0, width: width, height: max(contentHeight, bounds.height))
        documentView.needsLayout = true
        quartoDealLeafCards()
        overlay.frame = bounds
        overlay.refresh()
    }

    private func quartoDealLeafCards() {
        let width = documentView.bounds.width
        let cardWidth = min(214, width - 2 * horizontalInset)
        let topInset: CGFloat = 8
        for (index, card) in cards.enumerated() {
            card.frame = NSRect(x: (width - cardWidth) / 2, y: topInset + CGFloat(index) * (cardHeight + spacing),
                                width: cardWidth, height: cardHeight)
        }
    }

    func quartoHighlightLeaf(_ index: Int) {
        for card in cards {
            card.isSelected = card.quartoLeafIndex == index
        }
        if index >= 0, index < cards.count {
            layoutSubtreeIfNeeded()
            scrollCardToVisible(cards[index].frame.insetBy(dx: 0, dy: -8))
        }
    }

    private func scrollCardToVisible(_ rect: NSRect) {
        guard let clip = scrollView.contentView as NSClipView? else { return }
        let visible = clip.bounds
        if rect.minY < visible.minY {
            clip.scroll(to: NSPoint(x: 0, y: max(0, rect.minY)))
            scrollView.reflectScrolledClipView(clip)
            needsLayout = true
        } else if rect.maxY > visible.maxY {
            let target = min(max(0, rect.maxY - visible.height), max(0, documentView.frame.height - visible.height))
            clip.scroll(to: NSPoint(x: 0, y: target))
            scrollView.reflectScrolledClipView(clip)
            needsLayout = true
        }
    }
}

// MARK: - Search results

final class QuartoLookupRow: QuartoUprightView {
    let quartoLeafIndex: Int
    let matchCount: Int
    let snippet: QuartoExcerpt
    var isSelected = false { didSet { quartoRefreshLook() } }
    var onClick: (() -> Void)?
    var thumbnail: NSImage? { didSet { needsDisplay = true } }
    private let pageLabel = NSTextField(labelWithString: "")
    private let matchLabel = NSTextField(labelWithString: "")
    private let snippetLabel = NSTextField(wrappingLabelWithString: "")

    init(quartoLeafIndex: Int, matchCount: Int, snippet: QuartoExcerpt) {
        self.quartoLeafIndex = quartoLeafIndex
        self.matchCount = matchCount
        self.snippet = snippet
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = true
        pageLabel.translatesAutoresizingMaskIntoConstraints = true
        addSubview(pageLabel)
        matchLabel.alignment = .right
        matchLabel.translatesAutoresizingMaskIntoConstraints = true
        addSubview(matchLabel)
        snippetLabel.translatesAutoresizingMaskIntoConstraints = true
        snippetLabel.maximumNumberOfLines = 3
        snippetLabel.lineBreakMode = .byWordWrapping
        snippetLabel.cell?.wraps = true
        snippetLabel.cell?.isScrollable = false
        addSubview(snippetLabel)
        pageLabel.stringValue = "Page \(quartoLeafIndex + 1)"
        matchLabel.stringValue = matchCount == 1 ? "1 match" : "\(matchCount) matches"
        setAccessibilityRole(.button)
        setAccessibilityLabel("Page \(quartoLeafIndex + 1), \(matchCount) matches")
        quartoRefreshLook()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    func quartoRefreshLook() {
        let modern = QuartoPalette.isModern
        let primary: NSColor
        let secondary: NSColor
        if modern {
            pageLabel.font = NSFont.systemFont(ofSize: 12, weight: .semibold)
            matchLabel.font = NSFont.systemFont(ofSize: 11, weight: .regular)
            primary = QuartoPalette.primaryText
            secondary = QuartoPalette.secondaryText
            pageLabel.textColor = isSelected ? QuartoPalette.accent : primary
        } else {
            pageLabel.font = NSFont.systemFont(ofSize: 11, weight: .bold)
            matchLabel.font = NSFont.systemFont(ofSize: 10, weight: .regular)
            primary = isSelected ? NSColor.white : QuartoPalette.primaryText
            secondary = isSelected ? QuartoPalette.selectedSecondaryText : QuartoPalette.secondaryText
            pageLabel.textColor = primary
        }
        matchLabel.textColor = secondary
        let size: CGFloat = modern ? 12 : 10.5
        let baseFont = NSFont.systemFont(ofSize: size, weight: .regular)
        let boldFont = NSFont.systemFont(ofSize: size, weight: modern ? .semibold : .bold)
        snippetLabel.attributedStringValue = snippet.attributedString(baseFont: baseFont, boldFont: boldFont,
                                                                      color: secondary,
                                                                      boldColor: primary)
        needsDisplay = true
    }

    func quartoRestyle() {
        quartoRefreshLook()
    }

    override func layout() {
        super.layout()
        let thumbRect = NSRect(x: QuartoPalette.isModern ? 14 : 10, y: 8, width: 42, height: 56)
        let extra: CGFloat = QuartoPalette.isModern ? 4 : 0
        pageLabel.frame = NSRect(x: thumbRect.maxX + 9, y: 7, width: bounds.width - thumbRect.maxX - 9 - 74 - extra, height: 16)
        matchLabel.frame = NSRect(x: bounds.width - 70, y: 8, width: 58, height: 15)
        let snippetWidth = max(40, bounds.width - thumbRect.maxX - 9 - 12 - extra)
        snippetLabel.preferredMaxLayoutWidth = snippetWidth
        snippetLabel.frame = NSRect(x: thumbRect.maxX + 9, y: 24, width: snippetWidth, height: 40)
    }

    override func draw(_ dirtyRect: NSRect) {
        let modern = QuartoPalette.isModern
        if modern {
            if isSelected {
                let pill = NSBezierPath.quartoPillPath(bounds.insetBy(dx: 6, dy: 4), radius: 9)
                QuartoPalette.selectionGradientTop.setFill()
                pill.fill()
            }
        } else if isSelected {
            if let gradient = NSGradient(starting: QuartoPalette.selectionGradientTop, ending: QuartoPalette.selectionGradientBottom) {
                gradient.draw(in: bounds, angle: -90)
            }
        } else {
            NSColor(calibratedWhite: 0.90, alpha: 1).setFill()
            bounds.fill()
        }
        // Thumbnail
        let thumbRect = NSRect(x: modern ? 14 : 10, y: 8, width: 42, height: 56)
        NSColor.white.setFill()
        NSBezierPath(rect: thumbRect).fill()
        if let thumbnail {
            NSGraphicsContext.current?.imageInterpolation = .high
            thumbnail.draw(in: thumbRect.insetBy(dx: 1, dy: 1), from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
        }
        (modern ? QuartoPalette.hairline.withAlphaComponent(0.55) : NSColor(calibratedWhite: 0.42, alpha: 0.7)).setStroke()
        NSBezierPath(rect: thumbRect.insetBy(dx: 0.5, dy: 0.5)).stroke()
        if modern {
            QuartoPalette.sidebarRowSeparator.setFill()
            NSRect(x: 68, y: bounds.height - 1, width: max(0, bounds.width - 76), height: 1).fill()
        } else {
            // Separator
            QuartoPalette.sidebarRowSeparator.setFill()
            NSRect(x: 0, y: bounds.height - 1, width: bounds.width, height: 1).fill()
            NSColor(calibratedWhite: 1, alpha: isSelected ? 0.15 : 0.5).setFill()
            NSRect(x: 0, y: 0, width: bounds.width, height: 1).fill()
        }
    }

    override func mouseDown(with event: NSEvent) { onClick?() }
}

final class QuartoLookupDeck: QuartoUprightView {
    let scrollView = NSScrollView()
    let overlay = QuartoVintageScrollLayer(frame: .zero)
    let documentView = QuartoUprightView()
    var onSelectRow: ((Int) -> Void)?
    private var rows: [QuartoLookupRow] = []
    private let store: QuartoLeafVault
    private var resultCount = 0
    private var emptyStateLabel: NSTextField?

    init(store: QuartoLeafVault) {
        self.store = store
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = true
        scrollView.translatesAutoresizingMaskIntoConstraints = true
        scrollView.backgroundColor = QuartoPalette.sidebarSolidBackground
        scrollView.borderType = .noBorder
        addSubview(scrollView)
        scrollView.documentView = documentView
        overlay.frame = bounds
        overlay.autoresizingMask = [.width, .height]
        addSubview(overlay)
        overlay.attach(to: scrollView)
        quartoRestyle()
    }

    func quartoRestyle() {
        let classic = QuartoPalette.isClassic
        scrollView.drawsBackground = classic
        scrollView.backgroundColor = QuartoPalette.sidebarSolidBackground
        scrollView.hasVerticalScroller = !classic
        scrollView.scrollerStyle = classic ? .legacy : .overlay
        scrollView.autohidesScrollers = true
        overlay.isHidden = !classic
        rows.forEach { $0.quartoRestyle() }
        needsLayout = true
        needsDisplay = true
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    func update(results: [QuartoLookupHit], selectedRow: Int, emptyMessage: String) {
        rows.forEach { $0.removeFromSuperview() }
        rows.removeAll()
        emptyStateLabel?.removeFromSuperview()
        emptyStateLabel = nil
        resultCount = results.count
        if results.isEmpty {
            let label = quartoEtchedLabel(emptyMessage, font: NSFont.systemFont(ofSize: 12, weight: QuartoPalette.isModern ? .regular : .medium), color: QuartoPalette.secondaryText, alignment: .center)
            label.translatesAutoresizingMaskIntoConstraints = true
            label.frame = NSRect(x: 16, y: 36, width: max(100, bounds.width - 32), height: 20)
            label.autoresizingMask = [.width]
            documentView.addSubview(label)
            emptyStateLabel = label
        }
        for (index, result) in results.enumerated() {
            let row = QuartoLookupRow(quartoLeafIndex: result.quartoLeafIndex, matchCount: result.matchCount, snippet: result.snippet)
            row.isSelected = index == selectedRow
            row.onClick = { [weak self] in self?.onSelectRow?(index) }
            documentView.addSubview(row)
            rows.append(row)
            let weakRow = row
            store.request(result.quartoLeafIndex) { image in
                weakRow.thumbnail = image
            }
        }
        needsLayout = true
    }

    func quartoPickLookupRow(_ index: Int) {
        for (i, row) in rows.enumerated() { row.isSelected = i == index }
    }

    override func layout() {
        super.layout()
        scrollView.frame = bounds
        let width = max(bounds.width, 200)
        let rowHeight: CGFloat = 74
        let contentHeight = max(bounds.height, CGFloat(rows.count) * rowHeight + 8)
        documentView.frame = NSRect(x: 0, y: 0, width: width, height: contentHeight)
        for (index, row) in rows.enumerated() {
            row.frame = NSRect(x: 0, y: CGFloat(index) * rowHeight, width: width, height: rowHeight)
        }
        overlay.frame = bounds
        overlay.refresh()
    }
}

// MARK: - Outline, annotations and bookmarks

private final class QuartoTreeKnot: NSObject {
    let title: String
    let quartoLeafIndex: Int?
    let children: [QuartoTreeKnot]
    init(title: String, quartoLeafIndex: Int?, children: [QuartoTreeKnot]) {
        self.title = title
        self.quartoLeafIndex = quartoLeafIndex
        self.children = children
    }
}

final class QuartoTreeDeck: NSView, NSOutlineViewDataSource, NSOutlineViewDelegate {
    let scrollView = NSScrollView()
    let outlineView = NSOutlineView()
    var onSelectPage: ((Int) -> Void)?
    private var roots: [QuartoTreeKnot] = []

    init(document: PDFDocument) {
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = false
        let column = NSTableColumn(identifier: NSUserInterfaceItemIdentifier("outline"))
        column.title = "Outline"
        outlineView.addTableColumn(column)
        outlineView.outlineTableColumn = column
        outlineView.headerView = nil
        outlineView.rowHeight = 22
        outlineView.indentationPerLevel = 14
        outlineView.selectionHighlightStyle = .regular
        outlineView.dataSource = self
        outlineView.delegate = self
        outlineView.autoresizesOutlineColumn = true
        scrollView.translatesAutoresizingMaskIntoConstraints = false
        scrollView.documentView = outlineView
        scrollView.borderType = .noBorder
        addSubview(scrollView)
        if let root = document.outlineRoot {
            roots = QuartoTreeDeck.nodes(from: root, document: document)
        }
        outlineView.reloadData()
        outlineView.expandItem(nil, expandChildren: true)
        quartoRestyle()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    func quartoRestyle() {
        let modern = QuartoPalette.isModern
        outlineView.backgroundColor = QuartoPalette.sidebarBackground
        outlineView.style = modern ? .sourceList : .plain
        outlineView.rowHeight = modern ? 26 : 22
        if #available(macOS 12.0, *) {
            outlineView.intercellSpacing = NSSize(width: 0, height: modern ? 2 : 3)
        }
        scrollView.drawsBackground = !modern
        scrollView.backgroundColor = QuartoPalette.sidebarSolidBackground
        scrollView.hasVerticalScroller = modern
        scrollView.autohidesScrollers = true
        scrollView.scrollerStyle = modern ? .overlay : .legacy
        outlineView.reloadData()
        outlineView.expandItem(nil, expandChildren: true)
        needsLayout = true
    }

    override func layout() { super.layout(); scrollView.frame = bounds }

    private static func nodes(from outline: PDFOutline, document: PDFDocument) -> [QuartoTreeKnot] {
        var result: [QuartoTreeKnot] = []
        for index in 0..<outline.numberOfChildren {
            guard let child = outline.child(at: index) else { continue }
            var quartoLeafIndex: Int? = nil
            if let page = child.destination?.page {
                let idx = document.index(for: page)
                if idx != NSNotFound { quartoLeafIndex = idx }
            }
            let title = (child.label ?? "").trimmingCharacters(in: .whitespacesAndNewlines)
            let children = nodes(from: child, document: document)
            if !title.isEmpty || !children.isEmpty {
                result.append(QuartoTreeKnot(title: title.isEmpty ? "Untitled" : title, quartoLeafIndex: quartoLeafIndex, children: children))
            }
        }
        return result
    }

    func outlineView(_ outlineView: NSOutlineView, numberOfChildrenOfItem item: Any?) -> Int {
        (item as? QuartoTreeKnot)?.children.count ?? roots.count
    }

    func outlineView(_ outlineView: NSOutlineView, child index: Int, ofItem item: Any?) -> Any {
        (item as? QuartoTreeKnot)?.children[index] ?? roots[index]
    }

    func outlineView(_ outlineView: NSOutlineView, isItemExpandable item: Any) -> Bool {
        !((item as? QuartoTreeKnot)?.children.isEmpty ?? true)
    }

    func outlineView(_ outlineView: NSOutlineView, viewFor tableColumn: NSTableColumn?, item: Any) -> NSView? {
        guard let node = item as? QuartoTreeKnot else { return nil }
        let identifier = NSUserInterfaceItemIdentifier("outlineCell")
        let cell: NSTableCellView
        if let reused = outlineView.makeView(withIdentifier: identifier, owner: self) as? NSTableCellView {
            cell = reused
        } else {
            cell = NSTableCellView()
            cell.identifier = identifier
            let field = NSTextField(labelWithString: "")
            field.font = NSFont.systemFont(ofSize: 12)
            field.textColor = QuartoPalette.primaryText
            field.lineBreakMode = .byTruncatingTail
            field.translatesAutoresizingMaskIntoConstraints = false
            cell.addSubview(field)
            cell.textField = field
            NSLayoutConstraint.activate([
                field.leadingAnchor.constraint(equalTo: cell.leadingAnchor, constant: 2),
                field.trailingAnchor.constraint(equalTo: cell.trailingAnchor, constant: -4),
                field.centerYAnchor.constraint(equalTo: cell.centerYAnchor),
            ])
        }
        cell.textField?.stringValue = node.title
        cell.textField?.textColor = QuartoPalette.primaryText
        return cell
    }

    func outlineViewSelectionDidChange(_ notification: Notification) {
        let row = outlineView.selectedRow
        guard row >= 0, let node = outlineView.item(atRow: row) as? QuartoTreeKnot, let page = node.quartoLeafIndex else { return }
        onSelectPage?(page)
    }
}

final class QuartoLedgerDeck: QuartoUprightView {
    struct Row {
        let title: String
        let subtitle: String
        let sigil: QuartoSigil
        let quartoLeafIndex: Int?
        let annotation: PDFAnnotation?
        let page: PDFPage?
    }

    let scrollView = NSScrollView()
    let overlay = QuartoVintageScrollLayer(frame: .zero)
    let documentView = QuartoUprightView()
    var onSelectRow: ((Row) -> Void)?
    var onDeleteRow: ((Row) -> Void)?
    private var rows: [Row] = []
    private var rowViews: [QuartoLedgerRow] = []
    private var emptyIcon: NSImageView?
    private var emptyLabel: NSTextField?
    private let emptyMessage: String
    private let emptySigil: QuartoSigil
    private var selectedRowIndex: Int?
    private let rowHeight: CGFloat = 42

    init(emptyMessage: String, emptySigil: QuartoSigil) {
        self.emptyMessage = emptyMessage
        self.emptySigil = emptySigil
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = true
        scrollView.translatesAutoresizingMaskIntoConstraints = true
        scrollView.backgroundColor = QuartoPalette.sidebarSolidBackground
        scrollView.borderType = .noBorder
        addSubview(scrollView)
        scrollView.documentView = documentView
        overlay.frame = bounds
        overlay.autoresizingMask = [.width, .height]
        addSubview(overlay)
        overlay.attach(to: scrollView)
        quartoRestyle()
    }

    func quartoRestyle() {
        let classic = QuartoPalette.isClassic
        scrollView.drawsBackground = classic
        scrollView.backgroundColor = QuartoPalette.sidebarSolidBackground
        scrollView.hasVerticalScroller = !classic
        scrollView.scrollerStyle = classic ? .legacy : .overlay
        scrollView.autohidesScrollers = true
        overlay.isHidden = !classic
        rowViews.forEach { $0.quartoRestyle() }
        needsLayout = true
        needsDisplay = true
    }

    /// Selects the first row belonging to `page`, if any (used for bookmarks).
    func select(page: Int?) {
        guard let page else { selectedRowIndex = nil; updateSelection(); return }
        selectedRowIndex = rows.firstIndex { $0.quartoLeafIndex == page }
        updateSelection()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    func quartoFillLedger(_ newRows: [Row]) {
        rows = newRows
        rowViews.forEach { $0.removeFromSuperview() }
        rowViews.removeAll()
        emptyLabel?.removeFromSuperview()
        emptyIcon?.removeFromSuperview()
        emptyLabel = nil
        emptyIcon = nil
        if newRows.isEmpty {
            let icon = NSImageView(image: quartoStained(quartoGlyph(emptySigil, pointSize: 34, weight: .light), QuartoPalette.tertiaryText.withAlphaComponent(0.65)))
            icon.imageScaling = .scaleProportionallyUpOrDown
            icon.translatesAutoresizingMaskIntoConstraints = true
            let label = quartoEtchedLabel(emptyMessage, font: NSFont.systemFont(ofSize: 12, weight: .medium), color: QuartoPalette.secondaryText, alignment: .center)
            label.translatesAutoresizingMaskIntoConstraints = true
            documentView.addSubview(icon)
            documentView.addSubview(label)
            emptyIcon = icon
            emptyLabel = label
        } else {
            for (index, row) in newRows.enumerated() {
                let view = QuartoLedgerRow()
                view.title = row.title
                view.subtitle = row.subtitle
                view.sigil = row.sigil
                view.onClick = { [weak self] in
                    guard let self else { return }
                    self.selectedRowIndex = index
                    self.updateSelection()
                    self.onSelectRow?(row)
                }
                view.onDelete = { [weak self] in self?.onDeleteRow?(row) }
                documentView.addSubview(view)
                rowViews.append(view)
            }
        }
        needsLayout = true
        updateSelection()
    }

    private func updateSelection() {
        for (index, view) in rowViews.enumerated() {
            view.isSelected = index == selectedRowIndex
        }
    }

    override func layout() {
        super.layout()
        let width = max(bounds.width, 200)
        documentView.frame = NSRect(x: 0, y: 0, width: width, height: max(bounds.height, CGFloat(rowViews.count) * rowHeight + 8))
        scrollView.frame = bounds
        for (index, view) in rowViews.enumerated() {
            view.frame = NSRect(x: 0, y: CGFloat(index) * rowHeight, width: width, height: rowHeight)
        }
        if let icon = emptyIcon, let label = emptyLabel {
            icon.frame = NSRect(x: (width - 40) / 2, y: 48, width: 40, height: 40)
            label.frame = NSRect(x: 12, y: 96, width: width - 24, height: 18)
        }
        overlay.frame = bounds
        overlay.refresh()
    }
}

final class QuartoLedgerRow: QuartoUprightView {
    var title = "" { didSet { setNeedsDisplay(bounds) } }
    var subtitle = ""
    var sigil: QuartoSigil = .ribbon
    var isSelected = false { didSet { needsDisplay = true } }
    var onClick: (() -> Void)?
    var onDelete: (() -> Void)?

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = true
        setAccessibilityRole(.button)
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    func quartoRestyle() { needsDisplay = true }

    override func draw(_ dirtyRect: NSRect) {
        if QuartoPalette.isModern {
            if isSelected {
                let pill = NSBezierPath.quartoPillPath(bounds.insetBy(dx: 6, dy: 3), radius: 8)
                QuartoPalette.selectionGradientTop.setFill()
                pill.fill()
            }
            let icon = quartoStained(quartoGlyph(sigil, pointSize: 15, weight: .regular), isSelected ? QuartoPalette.accent : QuartoPalette.secondaryText)
            icon.draw(in: NSRect(x: 14, y: bounds.midY - icon.size.height / 2, width: icon.size.width, height: icon.size.height),
                      from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
            let titleAttrs: [NSAttributedString.Key: Any] = [
                .font: NSFont.systemFont(ofSize: 13, weight: isSelected ? .semibold : .regular),
                .foregroundColor: QuartoPalette.primaryText,
            ]
            (title as NSString).draw(in: NSRect(x: 40, y: 5, width: bounds.width - 50, height: 17), withAttributes: titleAttrs)
            let subAttrs: [NSAttributedString.Key: Any] = [
                .font: NSFont.systemFont(ofSize: 11, weight: .regular),
                .foregroundColor: QuartoPalette.secondaryText,
            ]
            (subtitle as NSString).draw(in: NSRect(x: 40, y: 22, width: bounds.width - 50, height: 15), withAttributes: subAttrs)
            QuartoPalette.sidebarRowSeparator.setFill()
            NSRect(x: 40, y: bounds.height - 1, width: max(0, bounds.width - 48), height: 1).fill()
            return
        }
        if isSelected {
            if let gradient = NSGradient(starting: QuartoPalette.selectionGradientTop, ending: QuartoPalette.selectionGradientBottom) {
                gradient.draw(in: bounds, angle: -90)
            }
        }
        let icon = quartoStained(quartoGlyph(sigil, pointSize: 15, weight: .regular), isSelected ? .white : QuartoPalette.secondaryText)
        icon.draw(in: NSRect(x: 12, y: bounds.midY - icon.size.height / 2, width: icon.size.width, height: icon.size.height),
                  from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
        let titleAttrs: [NSAttributedString.Key: Any] = [
            .font: NSFont.systemFont(ofSize: 12, weight: .medium),
            .foregroundColor: isSelected ? NSColor.white : QuartoPalette.primaryText,
        ]
        (title as NSString).draw(in: NSRect(x: 38, y: 6, width: bounds.width - 48, height: 16), withAttributes: titleAttrs)
        let subAttrs: [NSAttributedString.Key: Any] = [
            .font: NSFont.systemFont(ofSize: 10.5),
            .foregroundColor: isSelected ? QuartoPalette.selectedSecondaryText : QuartoPalette.secondaryText,
        ]
        (subtitle as NSString).draw(in: NSRect(x: 38, y: 22, width: bounds.width - 48, height: 14), withAttributes: subAttrs)
        QuartoPalette.sidebarRowSeparator.setFill()
        NSRect(x: 0, y: bounds.height - 1, width: bounds.width, height: 1).fill()
    }

    override func mouseDown(with event: NSEvent) {
        if event.modifierFlags.contains(.control) || event.type == .rightMouseDown {
            let menu = NSMenu()
            let item = NSMenuItem(title: "Delete", action: #selector(deleteClicked), keyEquivalent: "")
            item.target = self
            menu.addItem(item)
            NSMenu.popUpContextMenu(menu, with: event, for: self)
        } else {
            onClick?()
        }
    }

    override func menu(for event: NSEvent) -> NSMenu? {
        let menu = NSMenu()
        let item = NSMenuItem(title: "Delete", action: #selector(deleteClicked), keyEquivalent: "")
        item.target = self
        menu.addItem(item)
        return menu
    }

    @objc private func deleteClicked() { onDelete?() }
}

// MARK: - Contact sheet

final class QuartoMosaicDeck: QuartoUprightView {
    let scrollView = NSScrollView()
    let documentView = QuartoUprightView()
    var onOpenPage: ((Int) -> Void)?
    private let store: QuartoLeafVault
    private let pageCount: Int
    private var cells: [QuartoLeafCard] = []

    init(store: QuartoLeafVault) {
        self.store = store
        self.pageCount = store.document.pdfDocument?.pageCount ?? 1
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = false
        scrollView.translatesAutoresizingMaskIntoConstraints = false
        scrollView.borderType = .noBorder
        addSubview(scrollView)
        scrollView.documentView = documentView
        for index in 0..<pageCount {
            let card = QuartoLeafCard(quartoLeafIndex: index)
            card.onClick = { [weak self] page in self?.onOpenPage?(page) }
            documentView.addSubview(card)
            cells.append(card)
            if let pdf = store.document.pdfDocument {
                let weakCard = card
                store.request(index) { image in if weakCard.quartoLeafIndex == index { weakCard.image = image } }
                _ = pdf
            } else {
                card.image = store.imageThumbnail
            }
        }
        quartoRestyle()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    func quartoRestyle() {
        let modern = QuartoPalette.isModern
        scrollView.drawsBackground = true
        scrollView.backgroundColor = QuartoPalette.canvas
        scrollView.hasVerticalScroller = true
        scrollView.autohidesScrollers = true
        scrollView.scrollerStyle = modern ? .overlay : .legacy
        cells.forEach { $0.needsDisplay = true }
        needsDisplay = true
    }

    override func layout() {
        super.layout()
        scrollView.frame = bounds
        let width = max(bounds.width, 300)
        let cardWidth: CGFloat = 220
        let cardHeight: CGFloat = 300
        let gap: CGFloat = 18
        let columns = max(1, Int((width - gap) / (cardWidth + gap)))
        let rows = Int(ceil(Double(cells.count) / Double(columns)))
        let contentHeight = max(bounds.height, gap + CGFloat(rows) * (cardHeight + gap))
        documentView.frame = NSRect(x: 0, y: 0, width: width, height: contentHeight)
        let totalWidth = CGFloat(columns) * cardWidth + CGFloat(columns - 1) * gap
        let startX = (width - totalWidth) / 2
        for (index, cell) in cells.enumerated() {
            let row = index / columns
            let col = index % columns
            cell.frame = NSRect(x: startX + CGFloat(col) * (cardWidth + gap), y: gap + CGFloat(row) * (cardHeight + gap) + 8,
                                width: cardWidth, height: 286)
        }
    }
}

// MARK: - Sidebar container

final class QuartoMarginRail: QuartoUprightView {
    let headerView = QuartoRailCaption()
    let contentContainer = QuartoUprightView()
    let addButton = QuartoBeadButton()
    private var thumbnailList: QuartoLeafDeck?
    private var outlineContent: QuartoTreeDeck?
    private var annotationsContent: QuartoLedgerDeck?
    private var bookmarksContent: QuartoLedgerDeck?
    private var contactSheet: QuartoMosaicDeck?
    private var searchContent: QuartoLookupDeck?
    private var placeholder: QuartoHollowNotice?

    let document: QuartoManuscript
    let store: QuartoLeafVault
    private(set) var mode: QuartoRailMode = .thumbnails
    private(set) var quartoLookupIndex: [QuartoLookupHit] = []
    private var quartoLookupSelected: Int = -1
    private(set) var bookmarks: [Int] = []
    private var searchEnabled = false

    var onSelectPage: ((Int) -> Void)?
    var onAddPage: ((NSView) -> NSMenu?)?
    var onSelectSearchRow: ((Int) -> Void)?
    var onSelectAnnotation: ((PDFAnnotation, PDFPage) -> Void)?
    var onDeleteAnnotation: ((PDFAnnotation, PDFPage) -> Void)?
    var onToggleBookmark: ((Int) -> Void)?
    private let sidebarEffect = NSVisualEffectView()

    init(document: QuartoManuscript) {
        self.document = document
        self.store = QuartoLeafVault(document: document)
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = true
        wantsLayer = true
        layer?.backgroundColor = QuartoPalette.sidebarSolidBackground.cgColor

        sidebarEffect.translatesAutoresizingMaskIntoConstraints = true
        sidebarEffect.material = .sidebar
        sidebarEffect.blendingMode = .withinWindow
        sidebarEffect.state = .active
        sidebarEffect.isHidden = true
        addSubview(sidebarEffect)

        headerView.translatesAutoresizingMaskIntoConstraints = true
        contentContainer.translatesAutoresizingMaskIntoConstraints = true
        addSubview(headerView)
        addSubview(contentContainer)
        addSubview(addButton)

        headerView.iconView.image = quartoGlyph(.plainPage, pointSize: 14, weight: .regular)
        headerView.iconView.contentTintColor = QuartoPalette.secondaryText
        headerView.titleLabel.stringValue = document.displayNameWithoutExtension
        quartoRefreshRailCaption()

        addButton.menuProvider = { [weak self] sender in self?.onAddPage?(sender) ?? NSMenu() }
        addButton.isHidden = true

        show(mode: .thumbnails)
        quartoRestyle()
    }

    /// Resolves the sidebar surface for the active theme: Classic uses the
    /// solid light panel; Modern uses a translucent sidebar material when
    /// Harmony's backdrop blur is enabled, or the warm solid surface if not.
    func quartoRestyle() {
        let modernBlur = QuartoPalette.usesBlur
        sidebarEffect.isHidden = !modernBlur
        sidebarEffect.frame = bounds
        layer?.backgroundColor = (modernBlur ? NSColor.clear : QuartoPalette.sidebarSolidBackground).cgColor
        headerView.quartoRestyle()
        thumbnailList?.quartoRestyle()
        searchContent?.quartoRestyle()
        annotationsContent?.quartoRestyle()
        bookmarksContent?.quartoRestyle()
        outlineContent?.quartoRestyle()
        contactSheet?.quartoRestyle()
        needsLayout = true
        needsDisplay = true
        subviews.forEach { $0.needsDisplay = true }
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override func layout() {
        super.layout()
        let width = bounds.width
        let height = bounds.height
        sidebarEffect.frame = bounds
        headerView.frame = NSRect(x: 0, y: 0, width: width, height: 24)
        contentContainer.frame = NSRect(x: 0, y: 24, width: width, height: max(0, height - 24))
        addButton.frame = NSRect(x: 8, y: height - 36, width: 28, height: 28)
    }

    override func draw(_ dirtyRect: NSRect) {
        if !QuartoPalette.usesBlur {
            QuartoPalette.sidebarBackground.setFill()
            bounds.fill()
        }
        QuartoPalette.sidebarSeparator.setFill()
        NSRect(x: bounds.width - 1, y: 0, width: 1, height: bounds.height).fill()
    }

    private func quartoSetRailCaption(_ text: String) {
        guard headerView.detailLabel.stringValue != text else { return }
        headerView.detailLabel.stringValue = text
        headerView.needsLayout = true
    }

    private func quartoRefreshRailCaption() {
        if document.isPDF {
            quartoSetRailCaption("\(document.pdfDocument?.pageCount ?? 0) pages")
        } else if let asset = document.quartoRasterAsset {
            quartoSetRailCaption("\(asset.pixelWidth) × \(asset.pixelHeight)")
        } else {
            quartoSetRailCaption("")
        }
    }

    func quartoManuscriptChanged() {
        quartoRefreshRailCaption()
        store.invalidate()
        switch mode {
        case .annotations:
            quartoReloadMarks()
        case .outline:
            reloadCurrentMode()
        case .thumbnails, .contactSheet:
            let current = mode
            show(mode: current)
        case .bookmarks:
            quartoReloadRibbons()
        case .search:
            // Search results are refreshed by the window controller.
            break
        }
    }

    private func clearContent() {
        contentContainer.subviews.forEach { $0.removeFromSuperview() }
    }

    private func install(_ view: NSView) {
        contentContainer.addSubview(view)
        view.translatesAutoresizingMaskIntoConstraints = true
        view.frame = contentContainer.bounds
        view.autoresizingMask = [.width, .height]
    }

    private func setAddButtonVisible(_ visible: Bool) {
        addButton.isHidden = !visible
        addButton.menuProvider = { [weak self] sender in self?.onAddPage?(sender) ?? NSMenu() }
    }

    func show(mode: QuartoRailMode) {
        self.mode = mode
        clearContent()
        addButton.isHidden = true

        switch mode {
        case .thumbnails:
            let list = QuartoLeafDeck(store: store, isPDF: document.isPDF)
            list.onSelectPage = { [weak self] page in self?.onSelectPage?(page) }
            thumbnailList = list
            install(list)
            setAddButtonVisible(document.isPDF)
        case .contactSheet:
            let sheet = QuartoMosaicDeck(store: store)
            sheet.onOpenPage = { [weak self] page in
                self?.show(mode: .thumbnails)
                self?.onSelectPage?(page)
            }
            contactSheet = sheet
            install(sheet)
        case .outline:
            if let pdf = document.pdfDocument, pdf.outlineRoot != nil {
                let outline = QuartoTreeDeck(document: pdf)
                outline.onSelectPage = { [weak self] page in self?.onSelectPage?(page) }
                outlineContent = outline
                install(outline)
            } else {
                installPlaceholder(sigil: .treeList, message: "No Table of Contents")
            }
        case .annotations:
            let content = QuartoLedgerDeck(emptyMessage: "No Highlights or Notes", emptySigil: .markerTip)
            content.onSelectRow = { [weak self] row in
                if let annotation = row.annotation, let page = row.page { self?.onSelectAnnotation?(annotation, page) }
            }
            content.onDeleteRow = { [weak self] row in
                if let annotation = row.annotation, let page = row.page { self?.onDeleteAnnotation?(annotation, page) }
            }
            annotationsContent = content
            install(content)
            quartoReloadMarks()
        case .bookmarks:
            let content = QuartoLedgerDeck(emptyMessage: "No Bookmarks", emptySigil: .ribbon)
            content.onSelectRow = { [weak self] row in if let page = row.quartoLeafIndex { self?.onSelectPage?(page) } }
            content.onDeleteRow = { [weak self] row in if let page = row.quartoLeafIndex { self?.onToggleBookmark?(page) } }
            bookmarksContent = content
            install(content)
            quartoReloadRibbons()
        case .search:
            let content = QuartoLookupDeck(store: store)
            content.onSelectRow = { [weak self] index in self?.onSelectSearchRow?(index) }
            searchContent = content
            install(content)
        }
        quartoRestyle()
        needsLayout = true
    }

    private func installPlaceholder(sigil: QuartoSigil, message: String) {
        let view = QuartoHollowNotice(sigil: sigil, message: message)
        placeholder = view
        install(view)
    }

    private func reloadCurrentMode() {
        let current = mode
        show(mode: current)
    }

    // MARK: Search presentation

    func quartoStartLookup(results: [QuartoLookupHit], selectedRow: Int, totalMatches: Int, sortIndex: Int, query: String) {
        if mode != .search {
            show(mode: .search)
        }
        quartoLookupIndex = results
        quartoLookupSelected = selectedRow
        quartoRefreshRailCaption()
        quartoSetRailCaption(results.isEmpty ? "" : "\(totalMatches) matches")
        searchContent?.update(results: results, selectedRow: selectedRow,
                              emptyMessage: query.isEmpty ? "Type to search" : "No Results")
        needsLayout = true
    }

    func quartoSyncLookupSelection(row: Int, sortIndex: Int, totalPages: Int) {
        quartoLookupSelected = row
        searchContent?.quartoPickLookupRow(row)
    }

    func quartoEndLookup() {
        quartoLookupIndex = []
        quartoLookupSelected = -1
        searchContent = nil
        quartoRefreshRailCaption()
    }

    // MARK: Annotations and bookmarks

    func quartoReloadMarks() {
        guard let content = annotationsContent, let pdf = document.pdfDocument else { return }
        var rows: [QuartoLedgerDeck.Row] = []
        for quartoLeafIndex in 0..<pdf.pageCount {
            guard let page = pdf.page(at: quartoLeafIndex) else { continue }
            for annotation in page.annotations {
                let type = annotation.quartoBareKind
                if type.isEmpty || type == "Link" || type == "Widget" || type == "Popup" { continue }
                let title: String
                let sigil: QuartoSigil
                switch type {
                case "Highlight": title = "Highlight"; sigil = .markerTip
                case "Underline": title = "Underline"; sigil = .underlineWord
                case "StrikeOut": title = "Strike Through"; sigil = .strikeWord
                case "FreeText": title = annotation.contents ?? "Text"; sigil = .textboxLetter
                case "Text": title = annotation.contents?.isEmpty == false ? annotation.contents! : "Note"; sigil = .noteSlip
                case "Ink": title = "Sketch"; sigil = .sketchNib
                case "Square": title = "Rectangle"; sigil = .shapeSquare
                case "Circle": title = "Oval"; sigil = .shapeCircle
                case "Line": title = "Line"; sigil = .shapeLine
                default: title = type; sigil = .quill
                }
                let subtitle = "Page \(quartoLeafIndex + 1)" + (annotation.contents?.isEmpty == false && title != annotation.contents ? " – \(annotation.contents!)" : "")
                rows.append(.init(title: title, subtitle: subtitle, sigil: sigil, quartoLeafIndex: quartoLeafIndex,
                                  annotation: annotation, page: page))
            }
        }
        content.quartoFillLedger(rows)
    }

    func quartoReloadRibbons() {
        guard let content = bookmarksContent else { return }
        let rows = bookmarks.map { page in
            QuartoLedgerDeck.Row(title: "Page \(page + 1)", subtitle: "Bookmark", sigil: .ribbonFill,
                                          quartoLeafIndex: page, annotation: nil, page: nil)
        }
        content.quartoFillLedger(rows)
    }

    func quartoStickRibbon(page: Int) {
        if bookmarks.contains(page) { return }
        bookmarks.append(page)
        bookmarks.sort()
        quartoReloadRibbons()
    }

    func quartoPullRibbon(page: Int) {
        bookmarks.removeAll { $0 == page }
        quartoReloadRibbons()
    }

    /// Updates the highlighted row in whichever sidebar mode is showing, without scrolling.
    func quartoMarkLeaf(_ index: Int) {
        switch mode {
        case .thumbnails: thumbnailList?.quartoHighlightLeaf(index)
        case .annotations: break
        case .bookmarks: bookmarksContent?.select(page: index)
        case .contactSheet, .outline, .search: break
        }
    }

    func quartoHighlightLeaf(_ index: Int) {
        switch mode {
        case .thumbnails: thumbnailList?.quartoHighlightLeaf(index)
        case .annotations: break
        case .bookmarks: bookmarksContent?.select(page: index)
        case .contactSheet: break
        case .outline, .search: break
        }
    }
}

/// Empty-state panel: a large subdued icon above a short explanation.
final class QuartoHollowNotice: QuartoUprightView {
    let sigil: QuartoSigil
    let message: String

    init(sigil: QuartoSigil, message: String) {
        self.sigil = sigil
        self.message = message
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = false
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override func draw(_ dirtyRect: NSRect) {
        QuartoPalette.sidebarBackground.setFill()
        bounds.fill()
        let icon = quartoStained(quartoGlyph(sigil, pointSize: 36, weight: .light), QuartoPalette.tertiaryText.withAlphaComponent(0.6))
        let iconRect = NSRect(x: (bounds.width - icon.size.width) / 2, y: bounds.height * 0.32, width: icon.size.width, height: icon.size.height)
        icon.draw(in: iconRect, from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
        let attrs: [NSAttributedString.Key: Any] = [
            .font: NSFont.systemFont(ofSize: 12, weight: .medium),
            .foregroundColor: QuartoPalette.secondaryText,
        ]
        let size = (message as NSString).size(withAttributes: attrs)
        (message as NSString).draw(at: NSPoint(x: bounds.midX - size.width / 2, y: iconRect.maxY + 10), withAttributes: attrs)
    }
}
