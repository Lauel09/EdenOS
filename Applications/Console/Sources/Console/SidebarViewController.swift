// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

final class SidebarNode: NSObject {
    let title: String
    let iconName: String?
    let kind: SourceKind?
    let isGroup: Bool
    var children: [SidebarNode] = []

    init(title: String, iconName: String? = nil, kind: SourceKind? = nil, isGroup: Bool = false) {
        self.title = title
        self.iconName = iconName
        self.kind = kind
        self.isGroup = isGroup
        super.init()
    }
}

private final class SidebarRootView: FlippedView {
    override func draw(_ dirtyRect: NSRect) {
        Theme.sidebarBackground.setFill()
        bounds.fill()
    }
}

final class SidebarGroupCell: NSTableCellView {
    let label = NSTextField(labelWithString: "")
    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        label.font = Theme.font(12, weight: .semibold)
        label.textColor = Theme.sidebarGroupText
        label.isEditable = false
        label.isSelectable = false
        label.drawsBackground = false
        label.isBordered = false
        label.lineBreakMode = .byTruncatingTail
        label.maximumNumberOfLines = 1
        label.cell?.usesSingleLineMode = true
        label.cell?.isScrollable = false
        label.cell?.truncatesLastVisibleLine = true
        label.translatesAutoresizingMaskIntoConstraints = false
        label.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
        label.setContentHuggingPriority(.defaultLow, for: .horizontal)
        addSubview(label)
        NSLayoutConstraint.activate([
            label.leadingAnchor.constraint(equalTo: leadingAnchor, constant: 14),
            label.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -8),
            label.bottomAnchor.constraint(equalTo: bottomAnchor, constant: -4)
        ])
    }
    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }
    override var isFlipped: Bool { true }
}

final class SidebarItemCell: NSTableCellView {
    let iconView = NSImageView()
    let label = NSTextField(labelWithString: "")

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        iconView.imageScaling = .scaleProportionallyUpOrDown
        iconView.translatesAutoresizingMaskIntoConstraints = false
        addSubview(iconView)

        label.font = Theme.font(13.5, weight: .regular)
        label.textColor = Theme.sidebarText
        label.isEditable = false
        label.isSelectable = false
        label.drawsBackground = false
        label.isBordered = false
        label.lineBreakMode = .byTruncatingTail
        label.maximumNumberOfLines = 1
        label.cell?.usesSingleLineMode = true
        label.cell?.isScrollable = false
        label.cell?.truncatesLastVisibleLine = true
        label.translatesAutoresizingMaskIntoConstraints = false
        label.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
        label.setContentHuggingPriority(.defaultLow, for: .horizontal)
        addSubview(label)

        NSLayoutConstraint.activate([
            iconView.leadingAnchor.constraint(equalTo: leadingAnchor, constant: 14),
            iconView.centerYAnchor.constraint(equalTo: centerYAnchor),
            iconView.widthAnchor.constraint(equalToConstant: 18),
            iconView.heightAnchor.constraint(equalToConstant: 18),
            label.leadingAnchor.constraint(equalTo: iconView.trailingAnchor, constant: 8),
            label.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -8),
            label.centerYAnchor.constraint(equalTo: centerYAnchor, constant: -0.5)
        ])
    }
    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    func configure(title: String, iconName: String) {
        label.stringValue = title
        iconView.image = Icons.template(iconName)
        iconView.contentTintColor = Theme.sidebarIcon
        toolTip = title
    }
}

final class SidebarRowView: NSTableRowView {
    var selectable = true

    override func viewDidChangeEffectiveAppearance() {
        super.viewDidChangeEffectiveAppearance()
        needsDisplay = true
    }

    override func drawSelection(in dirtyRect: NSRect) {
        guard selectable else { return }
        let inset = bounds.insetBy(dx: 6, dy: 1)
        let rad = min(Theme.controlCornerRadius, inset.height * 0.45)
        Theme.sidebarSelection.setFill()
        NSBezierPath(roundedRect: inset, xRadius: rad, yRadius: rad).fill()
    }

    override func drawBackground(in dirtyRect: NSRect) {
        // Repaint the sidebar background so a deselected row does not keep stale highlight pixels.
        Theme.sidebarBackground.setFill()
        bounds.fill()
    }

    override func drawSeparator(in dirtyRect: NSRect) {}

    override var isEmphasized: Bool {
        get { false }
        set {}
    }
}

/// NSOutlineView that also reports clicks on the already-selected row, so choosing
/// "This Mac" again can leave an opened archive and return to the live device.
final class SidebarOutlineView: NSOutlineView {
    var onSelectedRowClicked: (() -> Void)?

    override func mouseDown(with event: NSEvent) {
        let pt = convert(event.locationInWindow, from: nil)
        let clickedRow = row(at: pt)
        let wasSelected = clickedRow >= 0 && clickedRow == selectedRow
        super.mouseDown(with: event)
        if wasSelected { onSelectedRowClicked?() }
    }
}

final class SidebarViewController: NSViewController, NSOutlineViewDataSource, NSOutlineViewDelegate {
    var onSelect: ((SourceKind, String) -> Void)?

    private let outlineView = SidebarOutlineView()
    private let scrollView = NSScrollView()
    private var sections: [SidebarNode] = []
    private var isProgrammaticSelection = false
    private var didInitialSelection = false

    override func loadView() {
        let root = SidebarRootView(frame: NSRect(x: 0, y: 0, width: 160, height: 500))
        root.autoresizingMask = [.width, .height]
        view = root
        root.onAppearanceChange = { [weak self] in
            guard let self = self else { return }
            self.scrollView.backgroundColor = Theme.sidebarBackground
            self.outlineView.backgroundColor = Theme.sidebarBackground
            self.outlineView.reloadData()
        }

        scrollView.translatesAutoresizingMaskIntoConstraints = false
        scrollView.hasVerticalScroller = true
        scrollView.autohidesScrollers = false
        scrollView.scrollerStyle = .legacy
        scrollView.drawsBackground = true
        scrollView.backgroundColor = Theme.sidebarBackground
        scrollView.borderType = .noBorder
        scrollView.automaticallyAdjustsContentInsets = false
        scrollView.contentInsets = NSEdgeInsets(top: 4, left: 0, bottom: 0, right: 0)
        root.addSubview(scrollView)
        NSLayoutConstraint.activate([
            scrollView.leadingAnchor.constraint(equalTo: root.leadingAnchor),
            scrollView.trailingAnchor.constraint(equalTo: root.trailingAnchor),
            scrollView.topAnchor.constraint(equalTo: root.topAnchor),
            scrollView.bottomAnchor.constraint(equalTo: root.bottomAnchor)
        ])

        let column = NSTableColumn(identifier: NSUserInterfaceItemIdentifier("name"))
        column.resizingMask = .autoresizingMask
        column.width = 172
        outlineView.addTableColumn(column)
        outlineView.outlineTableColumn = column
        outlineView.headerView = nil
        outlineView.backgroundColor = Theme.sidebarBackground
        outlineView.intercellSpacing = .zero
        outlineView.selectionHighlightStyle = .regular
        outlineView.style = .plain
        outlineView.floatsGroupRows = false
        outlineView.indentationPerLevel = 0
        outlineView.indentationMarkerFollowsCell = false
        outlineView.rowHeight = 28
        outlineView.autoresizingMask = [.width]
        outlineView.columnAutoresizingStyle = .lastColumnOnlyAutoresizingStyle
        outlineView.dataSource = self
        outlineView.delegate = self
        outlineView.translatesAutoresizingMaskIntoConstraints = true
        outlineView.onSelectedRowClicked = { [weak self] in
            self?.notifySelection()
        }

        scrollView.documentView = outlineView
        buildTree()
        outlineView.reloadData()
        for section in sections { outlineView.expandItem(section) }
        outlineView.sizeLastColumnToFit()
    }

    func updateColumnWidth(_ width: CGFloat) {
        let w = max(100, width)
        outlineView.outlineTableColumn?.width = w
        var f = outlineView.frame
        f.size.width = w
        outlineView.frame = f
        let rows = outlineView.numberOfRows
        for r in 0..<rows {
            if let rowView = outlineView.rowView(atRow: r, makeIfNecessary: false) {
                var rf = rowView.frame
                rf.size.width = w
                rowView.frame = rf
                if let cell = rowView.view(atColumn: 0) as? NSView {
                    var cf = cell.frame
                    cf.size.width = w
                    cell.frame = cf
                    cell.layoutSubtreeIfNeeded()
                }
            }
        }
        outlineView.tile()
        outlineView.needsDisplay = true
    }

    override func viewDidLayout() {
        super.viewDidLayout()
        // Keep the single column filling the sidebar width.
        if let column = outlineView.tableColumns.first {
            let target = max(120, view.bounds.width)
            if abs(column.width - target) > 0.5 {
                column.width = target
            }
        }
        if !didInitialSelection && view.bounds.width > 0 {
            didInitialSelection = true
            select(kind: .device, notify: false)
        }
    }

    private func buildTree() {
        let hostName = Host.current().localizedName ?? ProcessInfo.processInfo.hostName
        let devices = SidebarNode(title: "Devices", isGroup: true)
        let deviceItem = SidebarNode(title: hostName, iconName: "laptop", kind: .device)
        devices.children = [deviceItem]

        let reports = SidebarNode(title: "Reports", isGroup: true)
        let reportItems: [SidebarNode] = [
            SidebarNode(title: "Crash Reports", iconName: "crash", kind: .reports(.crashes)),
            SidebarNode(title: "Spin Reports", iconName: "spin", kind: .reports(.spins)),
            SidebarNode(title: "Log Reports", iconName: "log-report", kind: .reports(.logReports)),
            SidebarNode(title: "Diagnostic Reports", iconName: "diagnostic", kind: .reports(.diagnostics)),
            SidebarNode(title: "Mac Analytics Data", iconName: "analytics", kind: .reports(.analytics)),
            SidebarNode(title: "system.log", iconName: "file", kind: .systemLog)
        ]
        reports.children = reportItems
        sections = [devices, reports]
    }

    func select(kind: SourceKind, notify: Bool = true) {
        guard let node = findNode(kind: kind) else { return }
        let row = outlineView.row(forItem: node)
        guard row >= 0 else { return }
        isProgrammaticSelection = true
        outlineView.selectRowIndexes(IndexSet(integer: row), byExtendingSelection: false)
        outlineView.scrollRowToVisible(row)
        isProgrammaticSelection = false
        if notify, let k = node.kind { onSelect?(k, node.title) }
    }

    private func findNode(kind: SourceKind) -> SidebarNode? {
        for section in sections {
            for child in section.children where child.kind == kind { return child }
        }
        return nil
    }

    // MARK: NSOutlineViewDataSource

    func outlineView(_ outlineView: NSOutlineView, numberOfChildrenOfItem item: Any?) -> Int {
        guard let node = item as? SidebarNode else { return sections.count }
        return node.children.count
    }

    func outlineView(_ outlineView: NSOutlineView, child index: Int, ofItem item: Any?) -> Any {
        guard let node = item as? SidebarNode else { return sections[index] }
        return node.children[index]
    }

    func outlineView(_ outlineView: NSOutlineView, isItemExpandable item: Any) -> Bool {
        guard let node = item as? SidebarNode else { return false }
        return node.isGroup && !node.children.isEmpty
    }

    // MARK: NSOutlineViewDelegate

    func outlineView(_ outlineView: NSOutlineView, isGroupItem item: Any) -> Bool {
        (item as? SidebarNode)?.isGroup ?? false
    }

    func outlineView(_ outlineView: NSOutlineView, shouldSelectItem item: Any) -> Bool {
        guard let node = item as? SidebarNode else { return false }
        return !node.isGroup
    }

    func outlineView(_ outlineView: NSOutlineView, heightOfRowByItem item: Any) -> CGFloat {
        guard let node = item as? SidebarNode else { return 28 }
        if node.isGroup {
            return node.title == "Devices" ? 30 : 40
        }
        return 28
    }

    func outlineView(_ outlineView: NSOutlineView, rowViewForItem item: Any) -> NSTableRowView? {
        let row = SidebarRowView()
        row.selectable = !((item as? SidebarNode)?.isGroup ?? false)
        return row
    }

    func outlineView(_ outlineView: NSOutlineView, viewFor tableColumn: NSTableColumn?, item: Any) -> NSView? {
        guard let node = item as? SidebarNode else { return nil }
        if node.isGroup {
            let id = NSUserInterfaceItemIdentifier("groupCell")
            let cell = (outlineView.makeView(withIdentifier: id, owner: self) as? SidebarGroupCell) ?? {
                let c = SidebarGroupCell()
                c.identifier = id
                return c
            }()
            cell.label.stringValue = node.title
            return cell
        } else {
            let id = NSUserInterfaceItemIdentifier("itemCell")
            let cell = (outlineView.makeView(withIdentifier: id, owner: self) as? SidebarItemCell) ?? {
                let c = SidebarItemCell()
                c.identifier = id
                return c
            }()
            cell.configure(title: node.title, iconName: node.iconName ?? "file")
            return cell
        }
    }

    func outlineViewSelectionDidChange(_ notification: Notification) {
        guard !isProgrammaticSelection else { return }
        notifySelection()
    }

    private func notifySelection() {
        guard !isProgrammaticSelection else { return }
        let row = outlineView.selectedRow
        guard row >= 0, let node = outlineView.item(atRow: row) as? SidebarNode, let kind = node.kind else { return }
        onSelect?(kind, node.title)
    }
}
