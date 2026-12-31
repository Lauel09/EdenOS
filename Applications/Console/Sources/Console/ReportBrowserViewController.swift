// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

/// Clean monospace preview for a crash / spin / diagnostic / log report.
/// Like macOS Console there is no title/meta header: the pane is just the report text
/// (crash reports get the translated report first, log files their raw lines).
final class ReportPreviewView: FlippedView {
    private let bodyScroll = NSScrollView()
    private let bodyTextView = NSTextView()
    private let emptyLabel = NSTextField(labelWithString: "No selection")
    private var currentFile: ReportFile?
    private var sizeObserver: NSObjectProtocol?

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = false
        wantsLayer = true
        setLayerBackground(Theme.contentBackground)
        onAppearanceChange = { [weak self] in self?.applyThemeColors() }
        setup()
        showEmpty()
        applyTextSize()
        sizeObserver = NotificationCenter.default.addObserver(forName: ReportTextSize.didChange,
                                                              object: nil, queue: .main) { [weak self] _ in
            self?.applyTextSize()
        }
    }

    deinit {
        if let sizeObserver = sizeObserver { NotificationCenter.default.removeObserver(sizeObserver) }
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    private func applyThemeColors() {
        setLayerBackground(Theme.contentBackground)
        bodyScroll.backgroundColor = Theme.contentBackground
        bodyTextView.textColor = Theme.text
        bodyTextView.needsDisplay = true
    }

    private func applyTextSize() {
        bodyTextView.font = Theme.mono(ReportTextSize.size)
    }

    private func setup() {
        bodyScroll.translatesAutoresizingMaskIntoConstraints = false
        bodyScroll.hasVerticalScroller = true
        bodyScroll.autohidesScrollers = false
        bodyScroll.scrollerStyle = .legacy
        bodyScroll.drawsBackground = true
        bodyScroll.backgroundColor = Theme.contentBackground
        bodyScroll.borderType = .noBorder
        bodyScroll.automaticallyAdjustsContentInsets = false
        addSubview(bodyScroll)

        bodyTextView.isEditable = false
        bodyTextView.isSelectable = true
        bodyTextView.isRichText = false
        bodyTextView.drawsBackground = false
        bodyTextView.font = Theme.mono(ReportTextSize.size)
        bodyTextView.textColor = Theme.text
        bodyTextView.textContainerInset = NSSize(width: 0, height: 2)
        bodyTextView.textContainer?.lineFragmentPadding = 0
        bodyTextView.isVerticallyResizable = true
        bodyTextView.isHorizontallyResizable = false
        bodyTextView.autoresizingMask = [.width]
        bodyTextView.minSize = .zero
        bodyTextView.maxSize = NSSize(width: CGFloat.greatestFiniteMagnitude, height: CGFloat.greatestFiniteMagnitude)
        bodyTextView.textContainer?.containerSize = NSSize(width: 100, height: CGFloat.greatestFiniteMagnitude)
        bodyTextView.textContainer?.widthTracksTextView = true
        bodyScroll.documentView = bodyTextView

        emptyLabel.font = Theme.font(13)
        emptyLabel.textColor = Theme.subtleText
        emptyLabel.alignment = .center
        emptyLabel.translatesAutoresizingMaskIntoConstraints = false
        addSubview(emptyLabel)

        NSLayoutConstraint.activate([
            bodyScroll.topAnchor.constraint(equalTo: topAnchor, constant: 12),
            bodyScroll.leadingAnchor.constraint(equalTo: leadingAnchor, constant: 20),
            bodyScroll.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -20),
            bodyScroll.bottomAnchor.constraint(equalTo: bottomAnchor, constant: -10),

            emptyLabel.centerXAnchor.constraint(equalTo: centerXAnchor),
            emptyLabel.centerYAnchor.constraint(equalTo: centerYAnchor)
        ])
    }

    func configure(file: ReportFile) {
        currentFile = file
        emptyLabel.isHidden = true
        bodyScroll.isHidden = false
        bodyTextView.string = ReportScanner.preview(for: file)
        bodyTextView.scrollToBeginningOfDocument(nil)
    }

    func showEmpty() {
        currentFile = nil
        emptyLabel.isHidden = false
        bodyScroll.isHidden = true
        bodyTextView.string = ""
    }
}

/// Report collection browser used for Crash/Spin/Log/Diagnostic/Analytics sources.
final class ReportBrowserViewController: NSViewController, NSTableViewDataSource, NSTableViewDelegate {
    var onFilesChange: ((Int) -> Void)?
    var onOpenReport: ((ReportFile) -> Void)?

    private var source: ReportSource = .crashes
    private var files: [ReportFile] = []
    private var displayed: [ReportFile] = []
    private var searchTerms: [String] = []
    private var infoPaneVisible = true
    private var externalFile: ReportFile?
    private var lastError: String?

    private let rootView = FlippedView()
    private let placeholderView = PlaceholderView()
    private let tableScroll = NSScrollView()
    private let tableView = NSTableView()
    private let previewView = ReportPreviewView()
    private var splitView: ResizableSplitView!
    private var suppressSelection = false

    override func loadView() {
        rootView.wantsLayer = true
        rootView.translatesAutoresizingMaskIntoConstraints = false
        view = rootView
        rootView.onAppearanceChange = { [weak self] in self?.applyThemeColors() }

        setupTable()
        splitView = ResizableSplitView(topView: tableScroll, bottomView: previewView,
                                       defaultBottomHeight: 220, bottomMinHeight: 140)
        rootView.addSubview(splitView)
        rootView.addSubview(placeholderView)

        NSLayoutConstraint.activate([
            splitView.leadingAnchor.constraint(equalTo: rootView.leadingAnchor),
            splitView.trailingAnchor.constraint(equalTo: rootView.trailingAnchor),
            splitView.topAnchor.constraint(equalTo: rootView.topAnchor),
            splitView.bottomAnchor.constraint(equalTo: rootView.bottomAnchor),

            placeholderView.leadingAnchor.constraint(equalTo: rootView.leadingAnchor),
            placeholderView.trailingAnchor.constraint(equalTo: rootView.trailingAnchor),
            placeholderView.topAnchor.constraint(equalTo: rootView.topAnchor),
            placeholderView.bottomAnchor.constraint(equalTo: rootView.bottomAnchor)
        ])
        applyThemeColors()
        applyInfoPaneVisibility()
        updatePlaceholder()
    }

    private func applyThemeColors() {
        rootView.setLayerBackground(Theme.contentBackground)
        tableScroll.backgroundColor = Theme.contentBackground
        tableView.backgroundColor = Theme.contentBackground
        tableView.headerView?.needsDisplay = true
        tableView.needsDisplay = true
        let visibleRows = tableView.rows(in: tableScroll.contentView.bounds)
        if visibleRows.location != NSNotFound && visibleRows.length > 0 && tableView.numberOfColumns > 0 {
            let rowIndexes = IndexSet(integersIn: visibleRows.location..<(visibleRows.location + visibleRows.length))
            let colIndexes = IndexSet(integersIn: 0..<tableView.numberOfColumns)
            tableView.reloadData(forRowIndexes: rowIndexes, columnIndexes: colIndexes)
        }
        tableView.enumerateAvailableRowViews { rowView, _ in
            rowView.needsDisplay = true
        }
    }

    private func setupTable() {
        tableScroll.translatesAutoresizingMaskIntoConstraints = false
        tableScroll.hasVerticalScroller = true
        tableScroll.autohidesScrollers = false
        tableScroll.scrollerStyle = .legacy
        tableScroll.drawsBackground = true
        tableScroll.backgroundColor = Theme.contentBackground
        tableScroll.borderType = .noBorder
        tableScroll.automaticallyAdjustsContentInsets = false

        tableView.frame = NSRect(x: 0, y: 0, width: 720, height: 120)
        tableView.autoresizingMask = [.width]
        tableView.style = .plain
        tableView.rowHeight = 22
        tableView.intercellSpacing = .zero
        tableView.usesAlternatingRowBackgroundColors = false
        tableView.gridStyleMask = []
        tableView.backgroundColor = Theme.contentBackground
        tableView.selectionHighlightStyle = .regular
        tableView.allowsMultipleSelection = false
        tableView.allowsColumnReordering = false
        tableView.allowsColumnSelection = false
        tableView.columnAutoresizingStyle = .lastColumnOnlyAutoresizingStyle
        tableView.usesAutomaticRowHeights = false
        tableView.installCatalinaColumns([
            ("name", "Name", 360),
            ("kind", "Kind", 150),
            ("size", "Size", 86),
            ("modified", "Modified", 180)
        ])
        let header = NSTableHeaderView(frame: NSRect(x: 0, y: 0, width: 720, height: 24))
        tableView.headerView = header
        tableView.dataSource = self
        tableView.delegate = self
        tableView.target = self
        tableView.doubleAction = #selector(openSelectedReport)
        tableScroll.documentView = tableView
    }

    override func viewDidLayout() {
        super.viewDidLayout()
        let width = tableScroll.contentSize.width
        if width > 0 && abs(tableView.frame.width - width) > 0.5 {
            var frame = tableView.frame
            frame.size.width = width
            tableView.frame = frame
        }
    }

    // MARK: Public API

    func setSource(_ newSource: ReportSource, externalFile: ReportFile? = nil) {
        source = newSource
        self.externalFile = externalFile
        reload()
    }

    func openExternalFile(url: URL) {
        externalFile = ReportScanner.makeReportFile(url: url)
        reload()
    }

    func reload() {
        lastError = nil
        if let external = externalFile {
            files = [external]
        } else {
            files = ReportScanner.files(for: source)
        }
        applyFilterChange(selectFirst: true)
        onFilesChange?(displayed.count)
    }

    func setSearchText(_ text: String) {
        let terms = text.lowercased().split(whereSeparator: { $0.isWhitespace }).map(String.init)
        if terms == searchTerms { return }
        searchTerms = terms
        applyFilterChange(selectFirst: false)
        onFilesChange?(displayed.count)
    }

    func setInfoPaneVisible(_ visible: Bool) {
        infoPaneVisible = visible
        applyInfoPaneVisibility()
    }

    func shareItems() -> [Any] {
        if tableView.selectedRow >= 0 && tableView.selectedRow < displayed.count {
            return [displayed[tableView.selectedRow].url]
        }
        if let first = displayed.first { return [first.url] }
        return []
    }

    // MARK: Filtering / placeholder

    private func matches(_ f: ReportFile) -> Bool {
        guard !searchTerms.isEmpty else { return true }
        let hay = "\(f.name)\n\(f.displayName)\n\(f.kind)".lowercased()
        for t in searchTerms where !hay.contains(t) { return false }
        return true
    }

    private func applyFilterChange(selectFirst: Bool) {
        displayed = files.filter(matches)
        suppressSelection = true
        tableView.deselectAll(nil)
        tableView.reloadData()
        suppressSelection = false
        previewView.showEmpty()
        updatePlaceholder()
        if selectFirst, !displayed.isEmpty {
            tableView.selectRowIndexes(IndexSet(integer: 0), byExtendingSelection: false)
            tableView.scrollRowToVisible(0)
        }
    }

    private var currentRowCount: Int { displayed.count }

    private func applyInfoPaneVisibility() {
        guard isViewLoaded else { return }
        splitView.setBottomVisible(infoPaneVisible)
    }

    private func updatePlaceholder() {
        guard isViewLoaded else { return }
        if currentRowCount > 0 {
            placeholderView.isHidden = true
            splitView.isHidden = false
            tableScroll.isHidden = false
            applyInfoPaneVisibility()
            return
        }
        placeholderView.isHidden = false
        splitView.isHidden = true
        tableScroll.isHidden = true
        let title: String
        let subtitle: String
        if let err = lastError, !err.isEmpty {
            title = "No Reports"
            subtitle = err
        } else if !files.isEmpty {
            title = "No Reports"
            subtitle = "No reports match the current search."
        } else if externalFile != nil {
            title = "No Report Selected"
            subtitle = "Choose a report file in the sidebar or use File > Open…."
        } else {
            title = "No Reports"
            switch source {
            case .crashes: subtitle = "No crash reports were found."
            case .spins: subtitle = "No spin or hang reports were found."
            case .logReports: subtitle = "No log reports were found."
            case .diagnostics: subtitle = "No diagnostic reports were found."
            case .analytics: subtitle = "No analytics reports were found."
            }
        }
        placeholderView.configure(title: title, subtitle: subtitle, showButton: false)
    }

    // MARK: NSTableViewDataSource / Delegate

    func numberOfRows(in tableView: NSTableView) -> Int {
        displayed.count
    }

    func tableView(_ tableView: NSTableView, rowViewForRow row: Int) -> NSTableRowView? {
        CatalinaTableRowView()
    }

    private func textCell(_ tableView: NSTableView) -> TextCellView {
        let id = NSUserInterfaceItemIdentifier("textCell")
        if let reused = tableView.makeView(withIdentifier: id, owner: self) as? TextCellView { return reused }
        let cell = TextCellView()
        cell.identifier = id
        return cell
    }

    func tableView(_ tableView: NSTableView, viewFor tableColumn: NSTableColumn?, row: Int) -> NSView? {
        guard let columnID = tableColumn?.identifier.rawValue, row >= 0, row < displayed.count else { return nil }
        let f = displayed[row]
        let cell = textCell(tableView)
        switch columnID {
        case "name":
            cell.configure(text: f.displayName, font: Theme.font(12), color: Theme.text)
            cell.toolTip = f.url.path
        case "kind":
            cell.configure(text: f.kind, font: Theme.font(12), color: Theme.cellSecondaryText)
            cell.toolTip = nil
        case "size":
            cell.configure(text: f.sizeText, font: Theme.mono(11.5), color: Theme.cellSecondaryText)
            cell.toolTip = nil
        case "modified":
            cell.configure(text: f.modifiedText, font: Theme.font(12), color: Theme.cellSecondaryText)
            cell.toolTip = nil
        default:
            break
        }
        return cell
    }

    @objc private func openSelectedReport() {
        let row = tableView.clickedRow >= 0 ? tableView.clickedRow : tableView.selectedRow
        guard row >= 0, row < displayed.count else { return }
        onOpenReport?(displayed[row])
    }

    func tableViewSelectionDidChange(_ notification: Notification) {
        guard !suppressSelection else { return }
        let row = tableView.selectedRow
        if row >= 0 && row < displayed.count {
            previewView.configure(file: displayed[row])
        } else {
            previewView.showEmpty()
        }
    }
}
