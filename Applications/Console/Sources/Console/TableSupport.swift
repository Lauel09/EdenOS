// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

/// Catalina-style table header cell with a subtle vertical gradient, bottom rule
/// and thin column separators.
final class CatalinaHeaderCell: NSTableHeaderCell {
    override func draw(withFrame cellFrame: NSRect, in controlView: NSView) {
        drawInterior(withFrame: cellFrame, in: controlView)
    }

    override func drawInterior(withFrame cellFrame: NSRect, in controlView: NSView) {
        if let gradient = NSGradient(colors: [Theme.headerTop, Theme.headerBottom]) {
            gradient.draw(in: cellFrame, angle: 270)
        }
        // Bottom rule
        Theme.headerSeparator.setFill()
        NSRect(x: cellFrame.minX, y: cellFrame.maxY - 1, width: cellFrame.width, height: 1).fill()
        // Right-hand column separator
        Theme.headerColumnSeparator.setFill()
        NSRect(x: cellFrame.maxX - 1, y: cellFrame.minY + 5, width: 1, height: max(0, cellFrame.height - 10)).fill()

        let attrs: [NSAttributedString.Key: Any] = [
            .font: Theme.font(12.5, weight: .regular),
            .foregroundColor: Theme.headerText
        ]
        let title = stringValue as NSString
        let size = title.size(withAttributes: attrs)
        let rect = NSRect(x: cellFrame.minX + 7,
                          y: cellFrame.midY - size.height / 2 - 0.5,
                          width: max(0, cellFrame.width - 12),
                          height: size.height)
        title.draw(in: rect, withAttributes: attrs)
    }
}

/// White rows; selected rows use Catalina's neutral gray rather than blue.
final class CatalinaTableRowView: NSTableRowView {
    override func viewDidChangeEffectiveAppearance() {
        super.viewDidChangeEffectiveAppearance()
        needsDisplay = true
    }

    override func drawBackground(in dirtyRect: NSRect) {
        Theme.contentBackground.setFill()
        bounds.fill()
    }

    override func drawSelection(in dirtyRect: NSRect) {
        Theme.rowSelection.setFill()
        bounds.fill()
    }

    override func drawSeparator(in dirtyRect: NSRect) {}

    override var isEmphasized: Bool {
        get { false }
        set {}
    }
}

/// Single-line text cell with configurable font and leading inset.
final class TextCellView: NSTableCellView {
    let label = NSTextField(labelWithString: "")
    private var leadingConstraint: NSLayoutConstraint!
    private var trailingConstraint: NSLayoutConstraint!

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        label.lineBreakMode = .byTruncatingTail
        label.maximumNumberOfLines = 1
        label.cell?.usesSingleLineMode = true
        label.cell?.wraps = false
        label.cell?.isScrollable = false
        label.cell?.truncatesLastVisibleLine = true
        label.isSelectable = false
        label.isEditable = false
        label.drawsBackground = false
        label.isBordered = false
        label.translatesAutoresizingMaskIntoConstraints = false
        label.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
        label.setContentHuggingPriority(.defaultLow, for: .horizontal)
        addSubview(label)
        leadingConstraint = label.leadingAnchor.constraint(equalTo: leadingAnchor, constant: 6)
        trailingConstraint = label.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -4)
        NSLayoutConstraint.activate([
            leadingConstraint,
            trailingConstraint,
            label.centerYAnchor.constraint(equalTo: centerYAnchor, constant: -0.5)
        ])
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    func configure(text: String, font: NSFont, color: NSColor = Theme.text, leading: CGFloat = 6, trailing: CGFloat = 4) {
        label.stringValue = text
        label.font = font
        label.textColor = color
        leadingConstraint.constant = leading
        trailingConstraint.constant = -trailing
    }
}

/// Type column: shows error/fault marks for messages, or a disclosure chevron for activities.
final class TypeCellView: NSTableCellView {
    private let iconView = NSImageView()
    private let disclosureButton = NSButton()
    private var onDisclosure: (() -> Void)?

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)

        iconView.imageScaling = .scaleProportionallyUpOrDown
        iconView.translatesAutoresizingMaskIntoConstraints = false
        addSubview(iconView)

        disclosureButton.isBordered = false
        disclosureButton.imagePosition = .imageOnly
        disclosureButton.imageScaling = .scaleProportionallyDown
        disclosureButton.title = ""
        disclosureButton.focusRingType = .none
        disclosureButton.target = self
        disclosureButton.action = #selector(disclosurePressed)
        disclosureButton.translatesAutoresizingMaskIntoConstraints = false
        addSubview(disclosureButton)

        NSLayoutConstraint.activate([
            iconView.centerXAnchor.constraint(equalTo: centerXAnchor),
            iconView.centerYAnchor.constraint(equalTo: centerYAnchor),
            iconView.widthAnchor.constraint(equalToConstant: 15),
            iconView.heightAnchor.constraint(equalToConstant: 15),
            disclosureButton.centerXAnchor.constraint(equalTo: centerXAnchor),
            disclosureButton.centerYAnchor.constraint(equalTo: centerYAnchor),
            disclosureButton.widthAnchor.constraint(equalToConstant: 20),
            disclosureButton.heightAnchor.constraint(equalToConstant: 20)
        ])
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    func configure(level: LogLevel) {
        onDisclosure = nil
        disclosureButton.isHidden = true
        iconView.isHidden = false
        switch level {
        case .error:
            iconView.image = Icons.template("error-fill")
            iconView.contentTintColor = Theme.errorRed
            iconView.isHidden = false
        case .fault:
            iconView.image = Icons.template("fault-fill")
            iconView.contentTintColor = Theme.faultYellow
            iconView.isHidden = false
        case .default, .info, .debug:
            iconView.image = nil
            iconView.isHidden = true
        }
        toolTip = nil
    }

    func configureDisclosure(expanded: Bool, action: @escaping () -> Void) {
        iconView.image = nil
        iconView.isHidden = true
        disclosureButton.isHidden = false
        disclosureButton.image = Icons.template(expanded ? "chevron-down" : "chevron-right")
        disclosureButton.contentTintColor = Theme.controlTint
        disclosureButton.toolTip = expanded ? "Collapse activity" : "Expand activity"
        disclosureButton.setAccessibilityLabel(expanded ? "Collapse activity" : "Expand activity")
        onDisclosure = action
    }

    func configureBlank() {
        onDisclosure = nil
        disclosureButton.isHidden = true
        iconView.image = nil
        iconView.isHidden = true
    }

    @objc private func disclosurePressed() {
        onDisclosure?()
    }
}

extension NSTableView {
    /// Creates and configures the four standard Catalina columns.
    func installCatalinaColumns(_ columns: [(id: String, title: String, width: CGFloat)]) {
        for spec in columns {
            let column = NSTableColumn(identifier: NSUserInterfaceItemIdentifier(spec.id))
            column.title = spec.title
            column.width = spec.width
            column.minWidth = 24
            column.resizingMask = [.userResizingMask, .autoresizingMask]
            column.headerCell = CatalinaHeaderCell(textCell: spec.title)
            column.headerCell.font = Theme.font(12.5, weight: .regular)
            addTableColumn(column)
        }
    }
}
