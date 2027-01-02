// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2027

import AppKit
import PDFKit

final class QuartoFactRow: QuartoUprightView {
    init(row: QuartoFactLine) {
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = false
        let label = quartoEtchedLabel(row.label, font: NSFont.systemFont(ofSize: 12.5, weight: .medium), color: QuartoPalette.primaryText)
        let value = NSTextField(wrappingLabelWithString: row.value)
        value.font = NSFont.systemFont(ofSize: 12.5, weight: .regular)
        value.textColor = QuartoPalette.inspectorValue
        value.alignment = .right
        value.maximumNumberOfLines = 4
        value.lineBreakMode = .byWordWrapping
        value.isSelectable = row.selectable
        value.isEditable = false
        value.isBordered = false
        value.drawsBackground = false
        value.translatesAutoresizingMaskIntoConstraints = false
        value.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
        label.setContentCompressionResistancePriority(.required, for: .horizontal)
        label.setContentHuggingPriority(.required, for: .horizontal)
        addSubview(label)
        addSubview(value)
        NSLayoutConstraint.activate([
            heightAnchor.constraint(greaterThanOrEqualToConstant: 32),
            label.leadingAnchor.constraint(equalTo: leadingAnchor, constant: 12),
            label.topAnchor.constraint(equalTo: topAnchor, constant: 8),
            label.widthAnchor.constraint(lessThanOrEqualTo: widthAnchor, multiplier: 0.46),
            value.leadingAnchor.constraint(greaterThanOrEqualTo: label.trailingAnchor, constant: 8),
            value.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -12),
            value.topAnchor.constraint(equalTo: topAnchor, constant: 8),
            value.bottomAnchor.constraint(equalTo: bottomAnchor, constant: -8),
        ])
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }
}

final class QuartoFactCard: QuartoUprightView {
    init(rows: [QuartoFactLine]) {
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = false
        wantsLayer = true
        layer?.backgroundColor = QuartoPalette.inspectorCard.cgColor
        layer?.cornerRadius = 9
        var views: [NSView] = []
        for (index, row) in rows.enumerated() {
            if index > 0 {
                let separator = QuartoUprightView()
                separator.translatesAutoresizingMaskIntoConstraints = false
                separator.wantsLayer = true
                separator.layer?.backgroundColor = QuartoPalette.hairline.withAlphaComponent(0.35).cgColor
                views.append(separator)
            }
            views.append(QuartoFactRow(row: row))
        }
        let stack = NSStackView(views: views)
        stack.orientation = .vertical
        stack.spacing = 0
        stack.alignment = .leading
        stack.translatesAutoresizingMaskIntoConstraints = false
        addSubview(stack)
        NSLayoutConstraint.activate([
            stack.leadingAnchor.constraint(equalTo: leadingAnchor),
            stack.trailingAnchor.constraint(equalTo: trailingAnchor),
            stack.topAnchor.constraint(equalTo: topAnchor),
            stack.bottomAnchor.constraint(equalTo: bottomAnchor),
        ])
        for view in views {
            view.widthAnchor.constraint(equalTo: stack.widthAnchor).isActive = true
            if view is QuartoFactRow {
                // row height is driven by its internal constraints
                _ = view.heightAnchor.constraint(greaterThanOrEqualToConstant: 30)
            } else {
                view.heightAnchor.constraint(equalToConstant: 1).isActive = true
            }
        }
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }
}

/// List used by the inspector's Annotations tab.
final class QuartoMarkList: QuartoUprightView {
    struct Entry {
        let annotation: PDFAnnotation
        let page: PDFPage
        let title: String
        let detail: String
        let quartoLeafIndex: Int
    }

    var onSelect: ((PDFAnnotation, PDFPage) -> Void)?
    var onDelete: ((PDFAnnotation, PDFPage) -> Void)?
    private var entries: [Entry] = []

    init(entries: [Entry]) {
        self.entries = entries
        super.init(frame: .zero)
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override func draw(_ dirtyRect: NSRect) {
        super.draw(dirtyRect)
        guard !entries.isEmpty else {
            let icon = quartoStained(quartoGlyph(.sketchBadge, pointSize: 34, weight: .light), QuartoPalette.tertiaryText.withAlphaComponent(0.55))
            icon.draw(in: NSRect(x: (bounds.width - icon.size.width) / 2, y: 60, width: icon.size.width, height: icon.size.height),
                      from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
            let attrs: [NSAttributedString.Key: Any] = [.font: NSFont.systemFont(ofSize: 12, weight: .medium), .foregroundColor: QuartoPalette.secondaryText]
            let message = "No Annotations" as NSString
            let size = message.size(withAttributes: attrs)
            message.draw(at: NSPoint(x: bounds.midX - size.width / 2, y: 104), withAttributes: attrs)
            return
        }
        let rowHeight: CGFloat = 46
        for (index, entry) in entries.enumerated() {
            let y = 8 + CGFloat(index) * rowHeight
            let rect = NSRect(x: 12, y: y, width: bounds.width - 24, height: rowHeight - 4)
            QuartoPalette.inspectorCard.setFill()
            NSBezierPath.quartoPillPath(rect, radius: 8).fill()
            let titleAttrs: [NSAttributedString.Key: Any] = [.font: NSFont.systemFont(ofSize: 12, weight: .semibold), .foregroundColor: QuartoPalette.primaryText]
            (entry.title as NSString).draw(at: NSPoint(x: rect.minX + 10, y: rect.minY + 7), withAttributes: titleAttrs)
            let detailAttrs: [NSAttributedString.Key: Any] = [.font: NSFont.systemFont(ofSize: 10.5), .foregroundColor: QuartoPalette.secondaryText]
            let detail = "Page \(entry.quartoLeafIndex + 1)" + (entry.detail.isEmpty ? "" : " – \(entry.detail)")
            (detail as NSString).draw(in: NSRect(x: rect.minX + 10, y: rect.minY + 22, width: rect.width - 44, height: 15), withAttributes: detailAttrs)
            let trash = quartoStained(quartoGlyph(.bin, pointSize: 12, weight: .regular), QuartoPalette.secondaryText)
            trash.draw(in: NSRect(x: rect.maxX - 25, y: rect.midY - trash.size.height / 2, width: trash.size.width, height: trash.size.height),
                       from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
        }
    }

    override func mouseDown(with event: NSEvent) {
        let point = convert(event.locationInWindow, from: nil)
        let rowHeight: CGFloat = 46
        let index = Int((point.y - 8) / rowHeight)
        guard entries.indices.contains(index) else { return }
        let entry = entries[index]
        let rect = NSRect(x: 12, y: 8 + CGFloat(index) * rowHeight, width: bounds.width - 24, height: rowHeight - 4)
        if point.x > rect.maxX - 36 {
            onDelete?(entry.annotation, entry.page)
        } else {
            onSelect?(entry.annotation, entry.page)
        }
    }
}

/// The floating inspector on the right side of the window.
final class QuartoLedgerPane: NSView {
    weak var document: QuartoManuscript?
    var onSelectAnnotation: ((PDFAnnotation, PDFPage) -> Void)?
    var onDeleteAnnotation: ((PDFAnnotation, PDFPage) -> Void)?

    private let panelHost = QuartoUprightView()
    private let blurView = NSVisualEffectView()
    private lazy var tabControl = QuartoPillSelector(style: .selection, segments: [
        .init(image: quartoGlyph(.pageLines, pointSize: 13, weight: .medium), title: nil, toolTip: "Document Info", accessibilityLabel: "Document Info"),
        .init(image: quartoGlyph(.infoRing, pointSize: 13, weight: .medium), title: nil, toolTip: "Metadata", accessibilityLabel: "Metadata"),
        .init(image: quartoGlyph(.tagLabel, pointSize: 13, weight: .medium), title: nil, toolTip: "Keywords", accessibilityLabel: "Keywords"),
        .init(image: quartoGlyph(.sketchBadge, pointSize: 13, weight: .medium), title: nil, toolTip: "Annotations", accessibilityLabel: "Annotations"),
    ], target: nil, action: nil)
    private let scrollView = NSScrollView()
    private let documentView = QuartoUprightView()
    private(set) var quartoChosenTab: QuartoLedgerTab = .info
    private var quartoInspectorLeaf = 0
    private var contentView: NSView?

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = true
        wantsLayer = true
        layer?.shadowColor = NSColor.black.cgColor
        layer?.shadowOpacity = 0.28
        layer?.shadowRadius = 10
        layer?.shadowOffset = CGSize(width: -1, height: -2)

        panelHost.translatesAutoresizingMaskIntoConstraints = false
        panelHost.wantsLayer = true
        panelHost.layer?.masksToBounds = true
        panelHost.layer?.cornerRadius = 12
        panelHost.layer?.borderWidth = 1
        addSubview(panelHost)
        panelHost.quartoPinEdges(to: self)

        blurView.translatesAutoresizingMaskIntoConstraints = false
        blurView.material = .popover
        blurView.blendingMode = .withinWindow
        blurView.state = .active
        panelHost.addSubview(blurView)
        blurView.quartoPinEdges(to: panelHost)

        tabControl.target = self
        tabControl.action = #selector(tabChanged(_:))
        tabControl.selectedIndex = 0
        tabControl.segmentWidth = 56
        tabControl.setAccessibilityLabel("Inspector sections")
        panelHost.addSubview(tabControl)

        scrollView.translatesAutoresizingMaskIntoConstraints = false
        scrollView.drawsBackground = false
        scrollView.borderType = .noBorder
        panelHost.addSubview(scrollView)
        documentView.translatesAutoresizingMaskIntoConstraints = false
        scrollView.documentView = documentView
        NSLayoutConstraint.activate([
            tabControl.topAnchor.constraint(equalTo: panelHost.topAnchor, constant: 10),
            tabControl.leadingAnchor.constraint(equalTo: panelHost.leadingAnchor, constant: 12),
            tabControl.trailingAnchor.constraint(equalTo: panelHost.trailingAnchor, constant: -12),
            tabControl.heightAnchor.constraint(equalToConstant: 26),
            scrollView.topAnchor.constraint(equalTo: tabControl.bottomAnchor, constant: 6),
            scrollView.leadingAnchor.constraint(equalTo: panelHost.leadingAnchor),
            scrollView.trailingAnchor.constraint(equalTo: panelHost.trailingAnchor),
            scrollView.bottomAnchor.constraint(equalTo: panelHost.bottomAnchor),
            documentView.leadingAnchor.constraint(equalTo: scrollView.contentView.leadingAnchor),
            documentView.trailingAnchor.constraint(equalTo: scrollView.contentView.trailingAnchor),
            documentView.topAnchor.constraint(equalTo: scrollView.contentView.topAnchor),
            documentView.widthAnchor.constraint(equalTo: scrollView.contentView.widthAnchor),
        ])
        setAccessibilityRole(.group)
        setAccessibilityLabel("Inspector")
        quartoRestyle()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    /// Resolves the floating inspector card for the active theme: Classic is
    /// the grey-beveled panel; Modern is a quartoPillPath glass card (or solid card
    /// when Harmony's backdrop blur is turned off).
    func quartoRestyle() {
        let modern = QuartoPalette.isModern
        let blur = modern && QuartoPalette.usesBlur
        blurView.isHidden = modern && !blur
        blurView.appearance = modern ? nil : NSAppearance(named: .aqua)
        panelHost.layer?.cornerRadius = modern ? 14 : 12
        panelHost.layer?.borderWidth = modern ? 0.75 : 1
        let border = modern ? QuartoPalette.separator.withAlphaComponent(0.9) : NSColor(calibratedWhite: 0.55, alpha: 0.8)
        panelHost.layer?.borderColor = border.cgColor
        if !modern {
            panelHost.layer?.backgroundColor = NSColor.clear.cgColor
        } else if blur {
            panelHost.layer?.backgroundColor = NSColor.clear.cgColor
        } else {
            let solid = QuartoPalette.isDark ? NSColor(quartoHex: 0x1D2220) : NSColor(quartoHex: 0xF4F2EC)
            panelHost.layer?.backgroundColor = solid.cgColor
        }
        layer?.shadowOpacity = modern ? 0.20 : 0.28
        layer?.shadowRadius = modern ? 18 : 10
        layer?.shadowOffset = modern ? CGSize(width: 0, height: -4) : CGSize(width: -1, height: -2)
        scrollView.hasVerticalScroller = modern
        scrollView.autohidesScrollers = true
        scrollView.scrollerStyle = modern ? .overlay : .legacy
        scrollView.scrollerKnobStyle = modern ? .default : .dark
        tabControl.needsDisplay = true
        tabControl.subviews.forEach { $0.needsDisplay = true }
        reload()
    }

    func configure(document: QuartoManuscript) {
        self.document = document
        tabControl.selectedIndex = quartoChosenTab.rawValue
        reload()
    }

    func setPageIndex(_ index: Int) {
        guard index != quartoInspectorLeaf else { return }
        quartoInspectorLeaf = index
        if quartoChosenTab == .info { reload() }
    }

    func setTab(_ tab: QuartoLedgerTab) {
        quartoChosenTab = tab
        tabControl.selectedIndex = tab.rawValue
        reload()
    }

    @objc private func tabChanged(_ sender: QuartoPillSelector) {
        quartoChosenTab = QuartoLedgerTab(rawValue: sender.tag) ?? .info
        reload()
    }

    func reload() {
        contentView?.removeFromSuperview()
        contentView = nil
        for sub in documentView.subviews { sub.removeFromSuperview() }
        guard let document else { return }

        switch quartoChosenTab {
        case .info:
            let sections = QuartoLedgerFacts.infoSections(document: document, quartoLeafIndex: quartoInspectorLeaf)
            installSections(sections, emptyMessage: "No Information")
        case .metadata:
            let sections = QuartoLedgerFacts.metadataSections(document: document)
            if sections.isEmpty {
                installPlaceholder("No Metadata Available")
            } else {
                installSections(sections, emptyMessage: "No Metadata Available")
            }
        case .keywords:
            let rows = QuartoLedgerFacts.keywordRows(document: document)
            if rows.isEmpty {
                installPlaceholder("No Keywords")
            } else {
                installSections([QuartoFactGroup(rows: rows)], emptyMessage: "No Keywords")
            }
        case .annotations:
            installAnnotations()
        }
    }

    private func installSections(_ sections: [QuartoFactGroup], emptyMessage: String) {
        guard !sections.isEmpty else { installPlaceholder(emptyMessage); return }
        let stack = NSStackView()
        stack.orientation = .vertical
        stack.spacing = 10
        stack.alignment = .leading
        stack.translatesAutoresizingMaskIntoConstraints = false
        for section in sections {
            let group = QuartoFactCard(rows: section.rows)
            stack.addArrangedSubview(group)
            group.widthAnchor.constraint(equalTo: stack.widthAnchor).isActive = true
        }
        let wrapper = QuartoUprightView()
        wrapper.translatesAutoresizingMaskIntoConstraints = false
        wrapper.addSubview(stack)
        documentView.addSubview(wrapper)
        NSLayoutConstraint.activate([
            wrapper.leadingAnchor.constraint(equalTo: documentView.leadingAnchor),
            wrapper.trailingAnchor.constraint(equalTo: documentView.trailingAnchor),
            wrapper.topAnchor.constraint(equalTo: documentView.topAnchor),
            wrapper.bottomAnchor.constraint(equalTo: documentView.bottomAnchor),
            stack.leadingAnchor.constraint(equalTo: wrapper.leadingAnchor, constant: 12),
            stack.trailingAnchor.constraint(equalTo: wrapper.trailingAnchor, constant: -12),
            stack.topAnchor.constraint(equalTo: wrapper.topAnchor, constant: 8),
            stack.bottomAnchor.constraint(equalTo: wrapper.bottomAnchor, constant: -12),
        ])
        contentView = wrapper
    }

    private func installPlaceholder(_ message: String) {
        let wrapper = QuartoUprightView()
        wrapper.translatesAutoresizingMaskIntoConstraints = false
        wrapper.heightAnchor.constraint(equalToConstant: 180).isActive = true
        let icon = quartoStained(quartoGlyph(.pageSearch, pointSize: 32, weight: .light), QuartoPalette.tertiaryText.withAlphaComponent(0.55))
        let iconView = NSImageView(image: icon)
        iconView.translatesAutoresizingMaskIntoConstraints = false
        let label = quartoEtchedLabel(message, font: NSFont.systemFont(ofSize: 12, weight: .medium), color: QuartoPalette.secondaryText, alignment: .center)
        wrapper.addSubview(iconView)
        wrapper.addSubview(label)
        NSLayoutConstraint.activate([
            iconView.centerXAnchor.constraint(equalTo: wrapper.centerXAnchor),
            iconView.topAnchor.constraint(equalTo: wrapper.topAnchor, constant: 48),
            iconView.widthAnchor.constraint(equalToConstant: 36),
            iconView.heightAnchor.constraint(equalToConstant: 36),
            label.topAnchor.constraint(equalTo: iconView.bottomAnchor, constant: 10),
            label.leadingAnchor.constraint(equalTo: wrapper.leadingAnchor, constant: 10),
            label.trailingAnchor.constraint(equalTo: wrapper.trailingAnchor, constant: -10),
        ])
        documentView.addSubview(wrapper)
        NSLayoutConstraint.activate([
            wrapper.leadingAnchor.constraint(equalTo: documentView.leadingAnchor),
            wrapper.trailingAnchor.constraint(equalTo: documentView.trailingAnchor),
            wrapper.topAnchor.constraint(equalTo: documentView.topAnchor),
            wrapper.bottomAnchor.constraint(equalTo: documentView.bottomAnchor),
        ])
        contentView = wrapper
    }

    private func installAnnotations() {
        guard let pdf = document?.pdfDocument else {
            installPlaceholder("No Annotations")
            return
        }
        var entries: [QuartoMarkList.Entry] = []
        for quartoLeafIndex in 0..<pdf.pageCount {
            guard let page = pdf.page(at: quartoLeafIndex) else { continue }
            for annotation in page.annotations {
                let type = annotation.quartoBareKind
                switch type {
                case "Link", "Widget", "Popup":
                    continue
                case "Highlight":
                    entries.append(.init(annotation: annotation, page: page, title: "Highlight", detail: annotation.contents ?? "", quartoLeafIndex: quartoLeafIndex))
                case "Underline":
                    entries.append(.init(annotation: annotation, page: page, title: "Underline", detail: annotation.contents ?? "", quartoLeafIndex: quartoLeafIndex))
                case "StrikeOut":
                    entries.append(.init(annotation: annotation, page: page, title: "Strike Through", detail: annotation.contents ?? "", quartoLeafIndex: quartoLeafIndex))
                case "Text":
                    entries.append(.init(annotation: annotation, page: page, title: "Note", detail: annotation.contents ?? "", quartoLeafIndex: quartoLeafIndex))
                case "FreeText":
                    entries.append(.init(annotation: annotation, page: page, title: annotation.contents ?? "Text", detail: "", quartoLeafIndex: quartoLeafIndex))
                case "Ink":
                    entries.append(.init(annotation: annotation, page: page, title: "Sketch", detail: "", quartoLeafIndex: quartoLeafIndex))
                case "Square":
                    entries.append(.init(annotation: annotation, page: page, title: "Rectangle", detail: "", quartoLeafIndex: quartoLeafIndex))
                case "Circle":
                    entries.append(.init(annotation: annotation, page: page, title: "Oval", detail: "", quartoLeafIndex: quartoLeafIndex))
                case "Line":
                    entries.append(.init(annotation: annotation, page: page, title: "Line", detail: "", quartoLeafIndex: quartoLeafIndex))
                default:
                    entries.append(.init(annotation: annotation, page: page, title: type.isEmpty ? "Annotation" : type, detail: annotation.contents ?? "", quartoLeafIndex: quartoLeafIndex))
                }
            }
        }
        let list = QuartoMarkList(entries: entries)
        list.translatesAutoresizingMaskIntoConstraints = false
        list.onSelect = { [weak self] annotation, page in self?.onSelectAnnotation?(annotation, page) }
        list.onDelete = { [weak self] annotation, page in self?.onDeleteAnnotation?(annotation, page) }
        documentView.addSubview(list)
        NSLayoutConstraint.activate([
            list.leadingAnchor.constraint(equalTo: documentView.leadingAnchor),
            list.trailingAnchor.constraint(equalTo: documentView.trailingAnchor),
            list.topAnchor.constraint(equalTo: documentView.topAnchor),
            list.bottomAnchor.constraint(equalTo: documentView.bottomAnchor),
            list.heightAnchor.constraint(greaterThanOrEqualToConstant: max(180, 8 + CGFloat(entries.count) * 46 + 12)),
        ])
        contentView = list
    }
}
