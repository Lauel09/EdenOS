// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

/// Log table + detail pane + placeholder for either the live device log or system.log.
final class LogViewController: NSViewController, NSTableViewDataSource, NSTableViewDelegate, LogStreamerDelegate {
    enum Mode {
        case device
        case systemLog
    }

    let mode: Mode
    private let streamer = LogStreamer()

    // Callbacks to the window controller
    var onCountChange: ((Int) -> Void)?
    var onNowStateChange: ((Bool) -> Void)?

    // Data
    private(set) var messages: [LogMessage] = []
    /// Monotonic count of messages received since the last clear/reload (title count).
    private(set) var totalSeen = 0
    private var displayed: [LogMessage] = []
    private var selectedMessage: LogMessage?
    private var searchTerms: [String] = []
    private var activeFilter: MessageFilter = .all
    private var hasAutoSelected = false
    private var stickyBottom = true

    // Options
    private(set) var nowActive = false
    private var isVisible = true
    private(set) var isArchiveMode = false
    private var archiveURL: URL?
    private var infoPaneVisible = true
    private var includeInfo = true
    private var includeDebug = false
    private var activitiesEnabled = false
    private var lastLoadError: String?
    private var didLoadSystemLog = false
    private let maxMessages = 30_000

    // Activities
    private enum ActivityRow {
        case group(Int)
        case message(Int)
    }
    private struct ActivityGroup {
        let id: UInt64
        var messageIndices: [Int]
        var expanded: Bool
    }
    private var activityNames: [UInt64: String] = [:]
    private var groups: [ActivityGroup] = []
    private var activityRows: [ActivityRow] = []
    private var activityRebuildScheduled = false

    // Views
    private let rootView = FlippedView()
    private let placeholderView = PlaceholderView()
    private let tableScroll = NSScrollView()
    private let tableView = NSTableView()
    private let detailView = MessageDetailView()
    private var splitView: ResizableSplitView!
    private var suppressSelection = false
    private var incomingBuffer: [LogMessage] = []
    private var incomingFlushScheduled = false

    // system.log is shown as the raw log file in a monospace text view, like macOS Console.
    private let systemLogScroll = NSScrollView()
    private let systemLogTextView = NSTextView()
    private var systemLogText = ""
    private var textSizeObserver: NSObjectProtocol?

    init(mode: Mode) {
        self.mode = mode
        super.init(nibName: nil, bundle: nil)
        streamer.delegate = self
        if mode == .systemLog {
            activeFilter = .all
        }
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    var isLogSource: Bool { true }
    var canStream: Bool { mode == .device && !isArchiveMode }
    var focusTarget: NSView { tableView }
    var titleCount: Int { mode == .systemLog ? messages.count : totalSeen }

    // MARK: - View setup

    override func loadView() {
        rootView.wantsLayer = true
        rootView.translatesAutoresizingMaskIntoConstraints = false
        view = rootView
        rootView.onAppearanceChange = { [weak self] in self?.applyThemeColors() }

        if mode == .systemLog {
            // Matching macOS Console: system.log is the raw file rendered verbatim in a
            // selectable monospace text view (no table, no detail pane).
            setupSystemLogView()
            rootView.addSubview(systemLogScroll)
            rootView.addSubview(placeholderView)
            NSLayoutConstraint.activate([
                systemLogScroll.leadingAnchor.constraint(equalTo: rootView.leadingAnchor),
                systemLogScroll.trailingAnchor.constraint(equalTo: rootView.trailingAnchor),
                systemLogScroll.topAnchor.constraint(equalTo: rootView.topAnchor),
                systemLogScroll.bottomAnchor.constraint(equalTo: rootView.bottomAnchor),

                placeholderView.leadingAnchor.constraint(equalTo: rootView.leadingAnchor),
                placeholderView.trailingAnchor.constraint(equalTo: rootView.trailingAnchor),
                placeholderView.topAnchor.constraint(equalTo: rootView.topAnchor),
                placeholderView.bottomAnchor.constraint(equalTo: rootView.bottomAnchor)
            ])
            textSizeObserver = NotificationCenter.default.addObserver(forName: ReportTextSize.didChange,
                                                                      object: nil, queue: .main) { [weak self] _ in
                self?.systemLogTextView.font = Theme.mono(ReportTextSize.size)
            }
            applyThemeColors()
            updatePlaceholder()
            return
        }

        setupTable()
        splitView = ResizableSplitView(topView: tableScroll, bottomView: detailView,
                                       defaultBottomHeight: 200, bottomMinHeight: 136)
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

        placeholderView.onStart = { [weak self] in self?.setNow(true) }
        applyThemeColors()
        applyInfoPaneVisibility()
        updatePlaceholder()
    }

    deinit {
        if let observer = textSizeObserver { NotificationCenter.default.removeObserver(observer) }
    }

    /// Layer colours are resolved when assigned, so re-apply them whenever the system theme changes.
    private func applyThemeColors() {
        rootView.setLayerBackground(Theme.contentBackground)
        if mode == .systemLog {
            systemLogScroll.backgroundColor = Theme.contentBackground
            systemLogTextView.textColor = Theme.text
            systemLogTextView.needsDisplay = true
            return
        }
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

    private func setupSystemLogView() {
        systemLogScroll.translatesAutoresizingMaskIntoConstraints = false
        systemLogScroll.hasVerticalScroller = true
        systemLogScroll.autohidesScrollers = false
        systemLogScroll.scrollerStyle = .legacy
        systemLogScroll.drawsBackground = true
        systemLogScroll.backgroundColor = Theme.contentBackground
        systemLogScroll.borderType = .noBorder
        systemLogScroll.automaticallyAdjustsContentInsets = false

        systemLogTextView.isEditable = false
        systemLogTextView.isSelectable = true
        systemLogTextView.isRichText = false
        systemLogTextView.drawsBackground = false
        systemLogTextView.textColor = Theme.text
        systemLogTextView.font = Theme.mono(ReportTextSize.size)
        systemLogTextView.textContainerInset = NSSize(width: 20, height: 8)
        systemLogTextView.textContainer?.lineFragmentPadding = 0
        systemLogTextView.isVerticallyResizable = true
        systemLogTextView.isHorizontallyResizable = false
        systemLogTextView.autoresizingMask = [.width]
        systemLogTextView.minSize = .zero
        systemLogTextView.maxSize = NSSize(width: CGFloat.greatestFiniteMagnitude, height: CGFloat.greatestFiniteMagnitude)
        systemLogTextView.textContainer?.containerSize = NSSize(width: 100, height: CGFloat.greatestFiniteMagnitude)
        systemLogTextView.textContainer?.widthTracksTextView = true
        systemLogScroll.documentView = systemLogTextView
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
        tableView.focusRingType = .none
        tableView.installCatalinaColumns([
            ("type", "Type", 44),
            ("time", "Time", 178),
            ("process", "Process", 100),
            ("message", "Message", 420)
        ])
        let header = NSTableHeaderView(frame: NSRect(x: 0, y: 0, width: 720, height: 24))
        tableView.headerView = header
        tableView.dataSource = self
        tableView.delegate = self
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

    private var currentRowCount: Int {
        activitiesEnabled ? activityRows.count : displayed.count
    }

    private func applyInfoPaneVisibility() {
        guard isViewLoaded, mode == .device else { return }
        splitView.setBottomVisible(infoPaneVisible)
    }

    private func updatePlaceholder() {
        guard isViewLoaded else { return }
        if mode == .systemLog {
            let hasText = !systemLogText.isEmpty
            placeholderView.isHidden = hasText
            systemLogScroll.isHidden = !hasText
            if !hasText {
                let message = (lastLoadError?.isEmpty == false) ? lastLoadError! : "No system log messages were found."
                placeholderView.configure(title: "No Messages", subtitle: message, showButton: false)
            }
            return
        }
        let rows = currentRowCount
        if rows > 0 {
            placeholderView.isHidden = true
            splitView.isHidden = false
            tableScroll.isHidden = false
            applyInfoPaneVisibility()
            return
        }
        placeholderView.isHidden = false
        splitView.isHidden = true
        tableScroll.isHidden = true

        if let err = lastLoadError, !err.isEmpty {
            placeholderView.configure(title: "No Messages",
                                      subtitle: err,
                                      showButton: mode == .device && !nowActive && !isArchiveMode)
        } else if activitiesEnabled && !messages.isEmpty {
            placeholderView.configure(title: "No Activities",
                                      subtitle: "No activities match the current search or filter.",
                                      showButton: false)
        } else if !messages.isEmpty {
            placeholderView.configure(title: "No Messages",
                                      subtitle: "No messages match the current search or filter.",
                                      showButton: false)
        } else if mode == .device {
            placeholderView.configure(title: "No Messages",
                                      subtitle: "Streaming log messages will impact system performance.",
                                      showButton: !nowActive && !isArchiveMode)
        } else {
            placeholderView.configure(title: "No Messages",
                                      subtitle: "No system log messages were found.",
                                      showButton: false)
        }
    }

    // MARK: - Public controls

    func setVisible(_ visible: Bool) {
        isVisible = visible
        guard mode == .device else { return }
        guard isViewLoaded else { return }
        if visible {
            if nowActive && !isArchiveMode && !streamer.isStreaming && !streamer.isLoading {
                streamer.includeInfo = includeInfo
                streamer.includeDebug = includeDebug
                streamer.tracksActivities = activitiesEnabled
                if let error = streamer.startStreaming() {
                    lastLoadError = error
                    nowActive = false
                    onNowStateChange?(false)
                }
            }
        } else {
            if streamer.isStreaming { streamer.stopStreaming() }
        }
        updatePlaceholder()
    }

    func setNow(_ on: Bool) {
        guard mode == .device, !isArchiveMode else {
            onNowStateChange?(nowActive)
            return
        }
        if nowActive == on {
            onNowStateChange?(nowActive)
            return
        }
        nowActive = on
        if on {
            lastLoadError = nil
            if isVisible {
                streamer.includeInfo = includeInfo
                streamer.includeDebug = includeDebug
                streamer.tracksActivities = activitiesEnabled
                if let error = streamer.startStreaming() {
                    lastLoadError = error
                    nowActive = false
                    updatePlaceholder()
                    onNowStateChange?(false)
                    return
                }
            }
        } else {
            streamer.stopStreaming()
        }
        updatePlaceholder()
        onNowStateChange?(nowActive)
    }

    func toggleNow() {
        setNow(!nowActive)
    }

    func setIncludeInfo(_ on: Bool) {
        includeInfo = on
        restartStreamingIfNeeded()
    }

    func setIncludeDebug(_ on: Bool) {
        includeDebug = on
        restartStreamingIfNeeded()
    }

    private func restartStreamingIfNeeded() {
        guard mode == .device, nowActive, isVisible, !isArchiveMode else { return }
        streamer.includeInfo = includeInfo
        streamer.includeDebug = includeDebug
        streamer.tracksActivities = activitiesEnabled
        _ = streamer.startStreaming()
    }

    func setInfoPaneVisible(_ visible: Bool) {
        infoPaneVisible = visible
        applyInfoPaneVisibility()
    }

    func setActivitiesEnabled(_ enabled: Bool) {
        guard activitiesEnabled != enabled else { return }
        activitiesEnabled = enabled
        if mode == .device { streamer.setActivityTracking(enabled) }
        hasAutoSelected = false
        suppressSelection = true
        tableView.deselectAll(nil)
        suppressSelection = false
        detailView.showEmpty()
        if enabled {
            rebuildActivityData()
        } else {
            rebuildDisplayed()
        }
        tableView.reloadData()
        updatePlaceholder()
        if !displayed.isEmpty && !activitiesEnabled { /* selection remains cleared */ }
    }

    func setSearchText(_ text: String) {
        let terms = text.lowercased().split(whereSeparator: { $0.isWhitespace }).map(String.init)
        if terms == searchTerms { return }
        searchTerms = terms
        applyFilterChange()
    }

    func setFilter(_ filter: MessageFilter) {
        guard activeFilter != filter else { return }
        activeFilter = filter
        applyFilterChange()
    }

    private func applyFilterChange() {
        hasAutoSelected = false
        suppressSelection = true
        tableView.deselectAll(nil)
        suppressSelection = false
        detailView.showEmpty()
        if activitiesEnabled { rebuildActivityData() } else { rebuildDisplayed() }
        tableView.reloadData()
        updatePlaceholder()
    }

    func clear() {
        incomingBuffer.removeAll()
        totalSeen = 0
        messages.removeAll()
        displayed.removeAll()
        groups.removeAll()
        activityRows.removeAll()
        lastLoadError = nil
        hasAutoSelected = false
        stickyBottom = true
        suppressSelection = true
        tableView.deselectAll(nil)
        tableView.reloadData()
        suppressSelection = false
        detailView.showEmpty()
        updatePlaceholder()
        onCountChange?(0)
    }

    func reload() {
        if mode == .systemLog {
            loadSystemLog()
            return
        }
        if let archive = archiveURL {
            loadArchive(url: archive)
            return
        }
        // Device log: reload the last minute, then resume streaming if Now is still active.
        lastLoadError = nil
        isArchiveMode = false
        archiveURL = nil
        incomingBuffer.removeAll()
        totalSeen = 0
        if streamer.isStreaming { streamer.stopStreaming() }
        messages.removeAll()
        displayed.removeAll()
        groups.removeAll()
        activityRows.removeAll()
        hasAutoSelected = false
        stickyBottom = true
        suppressSelection = true
        tableView.deselectAll(nil)
        tableView.reloadData()
        suppressSelection = false
        detailView.showEmpty()
        updatePlaceholder()
        onCountChange?(0)

        streamer.includeInfo = includeInfo
        streamer.includeDebug = includeDebug
        streamer.loadRecent(seconds: 60) { [weak self] error in
            guard let self = self else { return }
            if let error = error {
                self.lastLoadError = error
                self.updatePlaceholder()
            }
            if self.nowActive && self.isVisible && !self.isArchiveMode {
                self.streamer.includeInfo = self.includeInfo
                self.streamer.includeDebug = self.includeDebug
                self.streamer.tracksActivities = self.activitiesEnabled
                if let streamError = self.streamer.startStreaming() {
                    self.lastLoadError = streamError
                    self.nowActive = false
                    self.onNowStateChange?(false)
                }
            }
            self.updatePlaceholder()
        }
    }

    func reloadIfNeeded() {
        guard mode == .systemLog else { return }
        if !didLoadSystemLog { loadSystemLog() }
    }

    /// Leave a loaded .logarchive and return to the live device source.
    func exitArchiveMode() {
        guard mode == .device, isArchiveMode else { return }
        archiveURL = nil
        isArchiveMode = false
        if nowActive {
            nowActive = false
            onNowStateChange?(false)
        }
        streamer.stopStreaming()
        incomingBuffer.removeAll()
        totalSeen = 0
        messages.removeAll()
        displayed.removeAll()
        groups.removeAll()
        activityRows.removeAll()
        lastLoadError = nil
        hasAutoSelected = false
        stickyBottom = true
        suppressSelection = true
        tableView.deselectAll(nil)
        tableView.reloadData()
        suppressSelection = false
        detailView.showEmpty()
        updatePlaceholder()
        onCountChange?(0)
    }

    func loadArchive(url: URL) {
        guard mode == .device else { return }
        if nowActive {
            nowActive = false
            onNowStateChange?(false)
        }
        streamer.stopStreaming()
        archiveURL = url
        isArchiveMode = true
        incomingBuffer.removeAll()
        lastLoadError = nil
        totalSeen = 0
        messages.removeAll()
        displayed.removeAll()
        groups.removeAll()
        activityRows.removeAll()
        hasAutoSelected = false
        stickyBottom = true
        suppressSelection = true
        tableView.deselectAll(nil)
        tableView.reloadData()
        suppressSelection = false
        detailView.showEmpty()
        updatePlaceholder()
        onCountChange?(0)

        streamer.loadArchive(url: url) { [weak self] error in
            guard let self = self else { return }
            if let error = error {
                self.lastLoadError = error
                self.updatePlaceholder()
            }
        }
    }

    func stop() {
        nowActive = false
        streamer.stopAll()
    }

    // MARK: - System log

    private func loadSystemLog() {
        didLoadSystemLog = true
        lastLoadError = nil
        let url = URL(fileURLWithPath: "/var/log/system.log")
        var text: String?
        do {
            text = try String(contentsOf: url, encoding: .utf8)
        } catch {
            if let latin = try? String(contentsOf: url, encoding: .isoLatin1) {
                text = latin
            } else {
                lastLoadError = "Unable to read /var/log/system.log."
            }
        }
        systemLogText = text ?? ""
        messages = []
        displayed = []
        groups = []
        activityRows = []
        totalSeen = systemLogText.isEmpty ? 0 : systemLogText.split(separator: "\n", omittingEmptySubsequences: true).count
        systemLogTextView.string = systemLogText
        systemLogTextView.font = Theme.mono(ReportTextSize.size)
        systemLogTextView.textColor = Theme.text
        updatePlaceholder()
        let top = NSPoint(x: 0, y: 0)
        DispatchQueue.main.async { [weak self] in
            guard let self = self else { return }
            self.systemLogScroll.contentView.scroll(to: top)
            self.systemLogScroll.reflectScrolledClipView(self.systemLogScroll.contentView)
        }
        onCountChange?(0)
    }

    private func reloadTableAfterBulkChange() {
        suppressSelection = true
        tableView.deselectAll(nil)
        tableView.reloadData()
        suppressSelection = false
        detailView.showEmpty()
        updatePlaceholder()
        onCountChange?(titleCount)
    }

    // MARK: - Filtering

    private func matches(_ m: LogMessage) -> Bool {
        if activeFilter == .errorsAndFaults && !m.isErrorOrFault { return false }
        if searchTerms.isEmpty { return true }
        for t in searchTerms where !m.searchHaystack.contains(t) { return false }
        return true
    }

    private func rebuildDisplayed() {
        displayed = messages.filter(matches)
    }

    // MARK: - Appending

    private func appendMessages(_ newMessages: [LogMessage]) {
        guard !newMessages.isEmpty else { return }
        let oldRowCount = currentRowCount
        let wasAtBottom = isScrolledToBottom(rowCount: oldRowCount)
        messages.append(contentsOf: newMessages)
        totalSeen += newMessages.count

        if messages.count > maxMessages {
            trimOldMessages()
            return
        }

        if activitiesEnabled {
            onCountChange?(titleCount)
            if oldRowCount == 0 { updatePlaceholder() }
            scheduleActivityRebuild()
            return
        }

        let matching = newMessages.filter(matches)
        if !matching.isEmpty {
            let oldCount = displayed.count
            displayed.append(contentsOf: matching)
            // A coalesced reload keeps the data source and table in lock-step and avoids
            // per-insert bookkeeping piling up over long debug-level streams.
            suppressSelection = true
            tableView.reloadData()
            suppressSelection = false
            updatePlaceholder()
            if oldCount == 0 {
                if !hasAutoSelected {
                    hasAutoSelected = true
                    selectDisplayedRow(displayed.count - 1)
                }
                tableView.scrollRowToVisible(displayed.count - 1)
            } else if wasAtBottom && stickyBottom {
                tableView.scrollRowToVisible(displayed.count - 1)
            }
        } else if oldRowCount == 0 {
            updatePlaceholder()
        }
        onCountChange?(titleCount)
    }

    private func trimOldMessages() {
        let rowsBefore = currentRowCount
        let wasAtBottom = isScrolledToBottom(rowCount: rowsBefore)
        let selectedID: UUID? = {
            let row = tableView.selectedRow
            if activitiesEnabled {
                if row >= 0 && row < activityRows.count, case .message(let mi) = activityRows[row], mi < messages.count {
                    return messages[mi].id
                }
            } else if row >= 0 && row < displayed.count {
                return displayed[row].id
            }
            return nil
        }()
        let oldClipY = tableScroll.contentView.bounds.origin.y
        let drop = messages.count - maxMessages + 10_000
        let dropped = min(drop, messages.count)
        messages.removeFirst(dropped)
        hasAutoSelected = false

        suppressSelection = true
        tableView.deselectAll(nil)
        if activitiesEnabled {
            rebuildActivityData()
        } else {
            rebuildDisplayed()
        }
        tableView.reloadData()
        suppressSelection = false
        updatePlaceholder()

        if activitiesEnabled {
            if wasAtBottom, let last = activityRows.indices.last {
                tableView.scrollRowToVisible(last)
            }
        } else if wasAtBottom {
            if !displayed.isEmpty {
                hasAutoSelected = true
                selectDisplayedRow(displayed.count - 1)
            }
        } else if let id = selectedID, let idx = displayed.firstIndex(where: { $0.id == id }) {
            selectDisplayedRow(idx)
            let targetY = max(0, oldClipY - CGFloat(dropped) * tableView.rowHeight)
            tableScroll.contentView.scroll(to: NSPoint(x: 0, y: targetY))
            tableScroll.reflectScrolledClipView(tableScroll.contentView)
        }
        onCountChange?(titleCount)
    }

    private func isScrolledToBottom(rowCount: Int) -> Bool {
        guard rowCount > 0 else { return stickyBottom }
        let clip = tableScroll.contentView
        let lastRect = tableView.rect(ofRow: rowCount - 1)
        return clip.bounds.maxY >= lastRect.maxY - 16
    }

    private func selectDisplayedRow(_ index: Int) {
        guard index >= 0 && index < displayed.count else { return }
        tableView.selectRowIndexes(IndexSet(integer: index), byExtendingSelection: false)
        tableView.scrollRowToVisible(index)
    }

    // MARK: - Activities

    private func rebuildActivityData() {
        var expandedByID: [UInt64: Bool] = [:]
        for g in groups { expandedByID[g.id] = g.expanded }
        var newGroups: [ActivityGroup] = []
        var indexByID: [UInt64: Int] = [:]
        for (i, m) in messages.enumerated() {
            guard m.activityID != 0, matches(m) else { continue }
            if let gi = indexByID[m.activityID] {
                newGroups[gi].messageIndices.append(i)
            } else {
                indexByID[m.activityID] = newGroups.count
                newGroups.append(ActivityGroup(id: m.activityID,
                                               messageIndices: [i],
                                               expanded: expandedByID[m.activityID] ?? true))
            }
        }
        groups = newGroups
        rebuildActivityRows()
    }

    private func rebuildActivityRows() {
        var rows: [ActivityRow] = []
        for (gi, g) in groups.enumerated() {
            rows.append(.group(gi))
            if g.expanded {
                for mi in g.messageIndices { rows.append(.message(mi)) }
            }
        }
        activityRows = rows
    }

    private func scheduleActivityRebuild() {
        guard !activityRebuildScheduled else { return }
        activityRebuildScheduled = true
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.25) { [weak self] in
            guard let self = self else { return }
            self.activityRebuildScheduled = false
            guard self.activitiesEnabled else { return }
            let selectedGroupID = self.selectedGroupID()
            let wasAtBottom = self.isScrolledToBottom(rowCount: self.currentRowCount)
            self.rebuildActivityData()
            self.tableView.reloadData()
            if let id = selectedGroupID, let gi = self.groups.firstIndex(where: { $0.id == id }) {
                if let row = self.activityRows.firstIndex(where: { if case .group(let g) = $0 { return g == gi } else { return false } }) {
                    self.tableView.selectRowIndexes(IndexSet(integer: row), byExtendingSelection: false)
                    self.detailView.configure(activity: self.summary(for: self.groups[gi]))
                }
            } else if self.tableView.selectedRow >= 0 {
                self.suppressSelection = true
                self.tableView.deselectAll(nil)
                self.suppressSelection = false
                self.detailView.showEmpty()
            }
            if wasAtBottom, let last = self.activityRows.indices.last {
                self.tableView.scrollRowToVisible(last)
            }
            self.updatePlaceholder()
        }
    }

    private func selectedGroupID() -> UInt64? {
        let row = tableView.selectedRow
        guard row >= 0, row < activityRows.count else { return nil }
        if case .group(let gi) = activityRows[row], gi < groups.count { return groups[gi].id }
        return nil
    }

    private func toggleGroup(_ gi: Int) {
        guard gi >= 0 && gi < groups.count else { return }
        groups[gi].expanded.toggle()
        let id = groups[gi].id
        rebuildActivityRows()
        let oldSuppress = suppressSelection
        suppressSelection = true
        tableView.reloadData()
        suppressSelection = oldSuppress
        if let row = activityRows.firstIndex(where: { if case .group(let g) = $0 { return g == gi } else { return false } }) {
            tableView.selectRowIndexes(IndexSet(integer: row), byExtendingSelection: false)
            detailView.configure(activity: summary(for: groups[gi]))
            tableView.scrollRowToVisible(row)
        }
        _ = id
    }

    private func summary(for g: ActivityGroup) -> ActivitySummary {
        let first = g.messageIndices.first.flatMap { $0 < messages.count ? messages[$0] : nil }
        let last = g.messageIndices.last.flatMap { $0 < messages.count ? messages[$0] : nil }
        let name = activityNames[g.id] ?? "Activity \(g.id)"
        return ActivitySummary(id: g.id,
                               name: name,
                               count: g.messageIndices.count,
                               process: first?.process ?? "",
                               firstTimeText: first?.timeText ?? "",
                               lastTimeText: last?.timeText ?? "",
                               lastTimestampText: last?.fullTimestampText ?? "")
    }

    // MARK: - Sharing

    func shareItems() -> [Any] {
        let row = tableView.selectedRow
        if activitiesEnabled {
            if row >= 0 && row < activityRows.count {
                switch activityRows[row] {
                case .group(let gi):
                    let s = summary(for: groups[gi])
                    return ["Activity: \(s.name)\nActivity ID: \(s.id)\nProcess: \(s.process)\nMessages: \(s.count)\nFirst: \(s.firstTimeText)\nLast: \(s.lastTimeText)"]
                case .message(let mi):
                    if mi < messages.count { return [formatMessage(messages[mi])] }
                }
            }
        } else if row >= 0 && row < displayed.count {
            return [formatMessage(displayed[row])]
        }
        let fallback = displayed.prefix(200).map(formatMessage)
        return fallback.isEmpty ? [] : [fallback.joined(separator: "\n\n")]
    }

    private func formatMessage(_ m: LogMessage) -> String {
        let subsystem = m.subsystem.isEmpty ? "" : "[\(m.subsystem)] "
        let category = m.category.isEmpty ? "" : "[\(m.category)] "
        return "\(m.fullTimestampText) \(m.process)[\(m.pid)] \(subsystem)\(category)\(m.message)"
    }

    // MARK: - LogStreamerDelegate

    func logStreamer(_ streamer: LogStreamer, didReceive messages: [LogMessage]) {
        incomingBuffer.append(contentsOf: messages)
        scheduleIncomingFlush()
    }

    /// Coalesce streamed batches to at most ~12 table updates per second so a
    /// chatty debug-level stream cannot starve the main run loop.
    private func scheduleIncomingFlush() {
        guard !incomingFlushScheduled else { return }
        incomingFlushScheduled = true
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.25) { [weak self] in
            guard let self = self else { return }
            self.incomingFlushScheduled = false
            let batch = self.incomingBuffer
            self.incomingBuffer.removeAll(keepingCapacity: true)
            if !batch.isEmpty { self.appendMessages(batch) }
        }
    }

    func logStreamer(_ streamer: LogStreamer, didUpdateActivityNames names: [UInt64: String]) {
        for (k, v) in names {
            if activityNames.count < 10_000 || activityNames[k] != nil { activityNames[k] = v }
        }
        if activitiesEnabled { scheduleActivityRebuild() }
    }

    func logStreamer(_ streamer: LogStreamer, didFailWithMessage message: String) {
        lastLoadError = message
        updatePlaceholder()
    }

    func logStreamer(_ streamer: LogStreamer, didStopUnexpectedly message: String) {
        if nowActive {
            nowActive = false
            onNowStateChange?(false)
        }
        if messages.isEmpty { lastLoadError = message }
        updatePlaceholder()
    }

    // MARK: - NSTableViewDataSource

    func numberOfRows(in tableView: NSTableView) -> Int {
        currentRowCount
    }

    // MARK: - NSTableViewDelegate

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

    private func typeCell(_ tableView: NSTableView) -> TypeCellView {
        let id = NSUserInterfaceItemIdentifier("typeCell")
        if let reused = tableView.makeView(withIdentifier: id, owner: self) as? TypeCellView { return reused }
        let cell = TypeCellView()
        cell.identifier = id
        return cell
    }

    func tableView(_ tableView: NSTableView, viewFor tableColumn: NSTableColumn?, row: Int) -> NSView? {
        guard let columnID = tableColumn?.identifier.rawValue else { return nil }

        if activitiesEnabled {
            guard row >= 0 && row < activityRows.count else { return nil }
            switch activityRows[row] {
            case .group(let gi):
                guard gi < groups.count else { return nil }
                let g = groups[gi]
                let first = g.messageIndices.first.flatMap { $0 < messages.count ? messages[$0] : nil }
                switch columnID {
                case "type":
                    let cell = typeCell(tableView)
                    let id = g.id
                    cell.configureDisclosure(expanded: g.expanded) { [weak self] in
                        guard let self = self, let idx = self.groups.firstIndex(where: { $0.id == id }) else { return }
                        self.toggleGroup(idx)
                    }
                    return cell
                case "time":
                    let cell = textCell(tableView)
                    cell.configure(text: first?.timeText ?? "", font: Theme.mono(11.5), color: Theme.cellSecondaryText)
                    return cell
                case "process":
                    let cell = textCell(tableView)
                    cell.configure(text: first?.process ?? "", font: Theme.mono(11.5), color: Theme.cellSecondaryText)
                    return cell
                case "message":
                    let cell = textCell(tableView)
                    let name = activityNames[g.id] ?? "Activity \(g.id)"
                    let suffix = "  (\(g.messageIndices.count) \(g.messageIndices.count == 1 ? "message" : "messages"))"
                    let attr = NSMutableAttributedString(string: name, attributes: [
                        .font: Theme.mono(11.5, weight: .semibold), .foregroundColor: Theme.text
                    ])
                    attr.append(NSAttributedString(string: suffix, attributes: [
                        .font: Theme.mono(11.5, weight: .regular), .foregroundColor: Theme.secondaryText
                    ]))
                    cell.label.attributedStringValue = attr
                    return cell
                default:
                    return nil
                }

            case .message(let mi):
                guard mi >= 0 && mi < messages.count else { return nil }
                let m = messages[mi]
                switch columnID {
                case "type":
                    let cell = typeCell(tableView)
                    cell.configure(level: m.level)
                    return cell
                case "time":
                    let cell = textCell(tableView)
                    cell.configure(text: m.timeText, font: Theme.mono(11.5), color: Theme.cellSecondaryText, leading: 6)
                    return cell
                case "process":
                    let cell = textCell(tableView)
                    cell.configure(text: m.process, font: Theme.mono(11.5), color: Theme.cellSecondaryText, leading: 6)
                    return cell
                case "message":
                    let cell = textCell(tableView)
                    cell.configure(text: m.message.replacingOccurrences(of: "\n", with: " ⏎ "), font: Theme.mono(11.5), color: Theme.text, leading: 20)
                    return cell
                default:
                    return nil
                }
            }
        }

        guard row >= 0 && row < displayed.count else { return nil }
        let m = displayed[row]
        switch columnID {
        case "type":
            let cell = typeCell(tableView)
            cell.configure(level: m.level)
            return cell
        case "time":
            let cell = textCell(tableView)
            cell.configure(text: m.timeText, font: Theme.mono(11.5), color: Theme.cellSecondaryText)
            return cell
        case "process":
            let cell = textCell(tableView)
            cell.configure(text: m.process, font: Theme.mono(11.5), color: Theme.cellSecondaryText)
            return cell
        case "message":
            let cell = textCell(tableView)
            cell.configure(text: m.message.replacingOccurrences(of: "\n", with: " ⏎ "), font: Theme.mono(11.5), color: Theme.text)
            return cell
        default:
            return nil
        }
    }

    func tableViewSelectionDidChange(_ notification: Notification) {
        guard !suppressSelection else { return }
        let row = tableView.selectedRow
        if activitiesEnabled {
            guard row >= 0 && row < activityRows.count else {
                detailView.showEmpty()
                return
            }
            switch activityRows[row] {
            case .group(let gi):
                guard gi < groups.count else { return }
                detailView.configure(activity: summary(for: groups[gi]))
            case .message(let mi):
                guard mi < messages.count else { return }
                detailView.configure(message: messages[mi])
            }
        } else {
            guard row >= 0 && row < displayed.count else {
                detailView.showEmpty()
                return
            }
            detailView.configure(message: displayed[row])
        }
    }
}
