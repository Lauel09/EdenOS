// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

/// Owns the main window and coordinates the header, sidebar and three content modes.
final class MainWindowController: NSWindowController, NSWindowDelegate, NSMenuItemValidation {
    private let contentVC = MainContentViewController()
    private let deviceLogVC = LogViewController(mode: .device)
    private let systemLogVC = LogViewController(mode: .systemLog)
    private let reportVC = ReportBrowserViewController()

    private var currentSource: SourceKind = .device
    private var infoPaneVisible = true
    private var activitiesEnabled = false
    private var filter: MessageFilter = .all
    private var includeInfo = true
    private var includeDebug = false
    private var searchText = ""
    private var sharingPicker: NSSharingServicePicker?
    private var reportWindows: [ReportWindowController] = []
    private var didStartInitialStreaming = false
    private var hasShownContent = false
    private let numberFormatter: NumberFormatter = {
        let f = NumberFormatter()
        f.numberStyle = .decimal
        f.locale = Locale(identifier: "en_US_POSIX")
        f.usesGroupingSeparator = true
        f.groupingSeparator = ","
        f.groupingSize = 3
        return f
    }()

    private var header: CatalinaHeaderView { contentVC.headerView }
    private var isLogSource: Bool { currentSource == .device }
    private var isReportsSource: Bool {
        if case .reports = currentSource { return true }
        return false
    }

    // MARK: - Init

    init() {
        let screen = NSScreen.main ?? NSScreen.screens.first
        let visible = screen?.visibleFrame ?? NSRect(x: 0, y: 0, width: 1440, height: 900)
        let targetWidth = min(1000, visible.width - 40)
        let targetHeight = min(640, visible.height - 40)

        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: targetWidth, height: targetHeight),
                              styleMask: [.titled, .closable, .miniaturizable, .resizable, .fullSizeContentView],
                              backing: .buffered,
                              defer: false)
        window.titleVisibility = .hidden
        window.titlebarAppearsTransparent = true
        window.isMovableByWindowBackground = false
        window.backgroundColor = Theme.toolbarTop
        window.minSize = NSSize(width: min(900, targetWidth), height: min(540, targetHeight))
        // No window.maxSize here: full screen needs the window to grow to the full display
        // (including the strip under the menu bar and the area behind the Dock). Capping it to
        // the visible frame left dark bands at the top and bottom in full screen. Windowed zoom
        // is already constrained to the visible frame by AppKit.
        window.collectionBehavior = [.fullScreenPrimary]
        window.title = "Console"

        super.init(window: window)
        window.delegate = self
        window.contentViewController = contentVC
        contentVC.loadViewIfNeeded()
        window.initialFirstResponder = deviceLogVC.focusTarget
        // Deliberately no frame autosave: start with a predictable, centered size.
        let frame = NSRect(x: visible.midX - targetWidth / 2,
                           y: visible.midY - targetHeight / 2,
                           width: targetWidth,
                           height: targetHeight)
        window.setFrame(frame, display: false)
        wire()
        show(source: .device)
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    private func wire() {
        contentVC.onSourceSelected = { [weak self] kind, _ in
            self?.show(source: kind)
        }

        header.onNow = { [weak self] in self?.toggleNow(nil) }
        header.onActivities = { [weak self] in self?.toggleActivities(nil) }
        header.onClear = { [weak self] in self?.clearMessages(nil) }
        header.onReload = { [weak self] in self?.reloadSource(nil) }
        header.onInfo = { [weak self] in self?.toggleInfoPane(nil) }
        header.onShare = { [weak self] in self?.share(nil) }
        header.onSidebarToggle = { [weak self] in self?.toggleSidebar(nil) }
        header.onFilterChange = { [weak self] f in self?.applyFilter(f) }
        header.onSearchChange = { [weak self] text in
            guard let self = self else { return }
            self.searchText = text
            self.applySearchToCurrent()
        }

        deviceLogVC.onCountChange = { [weak self] _ in self?.updateTitle() }
        deviceLogVC.onNowStateChange = { [weak self] _ in
            self?.updateHeaderForCurrentSource()
            self?.updateTitle()
        }
        systemLogVC.onCountChange = { [weak self] _ in self?.updateTitle() }

        reportVC.onOpenReport = { [weak self] file in
            self?.openReportWindow(for: file)
        }
    }

    /// Opens the selected report in its own monospaced console window.
    func openReportWindow(for file: ReportFile) {
        let controller = ReportWindowController(file: file, relativeTo: window)
        reportWindows.append(controller)
        controller.onClose = { [weak self, weak controller] in
            guard let self = self else { return }
            if let controller = controller {
                self.reportWindows.removeAll { $0 === controller }
            }
        }
        controller.showWindow(nil)
        controller.window?.makeKeyAndOrderFront(nil)
    }

    func focusInitialResponder() {
        if currentSource == .device {
            window?.makeFirstResponder(deviceLogVC.focusTarget)
        } else {
            window?.makeFirstResponder(nil)
        }
    }

    func startInitialStreaming() {
        guard !didStartInitialStreaming else { return }
        didStartInitialStreaming = true
        if currentSource == .device {
            deviceLogVC.setNow(true)
        }
    }

    // MARK: - Source switching

    private func show(source: SourceKind) {
        let previous = currentSource
        if previous == source && hasShownContent {
            if source == .device && deviceLogVC.isArchiveMode {
                // Choosing the Mac again leaves an archive and returns to the live source.
                deviceLogVC.exitArchiveMode()
            } else if case .reports(let rs) = source {
                // Re-selecting a report source leaves any externally opened file.
                reportVC.setSource(rs)
                reportVC.setInfoPaneVisible(infoPaneVisible)
                reportVC.setSearchText(searchText)
            }
            applyStateToCurrent()
            updateHeaderForCurrentSource()
            updateTitle()
            return
        }

        if previous == .device && source != .device {
            deviceLogVC.setVisible(false)
        }

        currentSource = source
        hasShownContent = true
        switch source {
        case .device:
            if deviceLogVC.isArchiveMode { deviceLogVC.exitArchiveMode() }
            contentVC.setContent(deviceLogVC)
            deviceLogVC.setInfoPaneVisible(infoPaneVisible)
            deviceLogVC.setFilter(filter)
            deviceLogVC.setSearchText(searchText)
            deviceLogVC.setActivitiesEnabled(activitiesEnabled)
            deviceLogVC.setVisible(true)
        case .systemLog:
            contentVC.setContent(systemLogVC)
            systemLogVC.setInfoPaneVisible(infoPaneVisible)
            systemLogVC.setFilter(filter)
            systemLogVC.setSearchText(searchText)
            systemLogVC.setActivitiesEnabled(activitiesEnabled)
            systemLogVC.reloadIfNeeded()
        case .reports(let reportSource):
            contentVC.setContent(reportVC)
            reportVC.setSource(reportSource)
            reportVC.setInfoPaneVisible(infoPaneVisible)
            reportVC.setSearchText(searchText)
        }
        updateHeaderForCurrentSource()
        updateTitle()
    }

    private func applyStateToCurrent() {
        switch currentSource {
        case .device:
            deviceLogVC.setInfoPaneVisible(infoPaneVisible)
            deviceLogVC.setFilter(filter)
            deviceLogVC.setSearchText(searchText)
            deviceLogVC.setActivitiesEnabled(activitiesEnabled)
        case .systemLog:
            systemLogVC.setInfoPaneVisible(infoPaneVisible)
            systemLogVC.setFilter(filter)
            systemLogVC.setSearchText(searchText)
            systemLogVC.setActivitiesEnabled(activitiesEnabled)
        case .reports:
            reportVC.setInfoPaneVisible(infoPaneVisible)
            reportVC.setSearchText(searchText)
        }
    }

    private func applySearchToCurrent() {
        switch currentSource {
        case .device: deviceLogVC.setSearchText(searchText)
        case .systemLog: systemLogVC.setSearchText(searchText)
        case .reports: reportVC.setSearchText(searchText)
        }
    }

    private func applyFilter(_ newFilter: MessageFilter) {
        filter = newFilter
        switch currentSource {
        case .device: deviceLogVC.setFilter(newFilter)
        case .systemLog: systemLogVC.setFilter(newFilter)
        case .reports: break
        }
    }

    // MARK: - Header / title state

    private func updateHeaderForCurrentSource() {
        let device = currentSource == .device
        let reports = isReportsSource
        header.setNowActive(device && deviceLogVC.nowActive)
        header.setActivitiesActive(device && activitiesEnabled)
        header.setInfoActive(infoPaneVisible && (device || reports))
        // system.log is a plain text view in Console: only Reload stays usable.
        header.setEnabledStates(now: device && deviceLogVC.canStream,
                                activities: device,
                                clear: device,
                                reload: true,
                                info: device || reports,
                                share: device || reports,
                                filter: device)
        if header.filterControl.selectedIndex != filter.rawValue {
            header.filterControl.selectedIndex = filter.rawValue
        }
        header.setSearchText(searchText)
    }

    private func updateTitle() {
        // Only the live device log shows a message count; reports and system.log just say "Console".
        guard currentSource == .device else {
            setTitle("Console")
            return
        }
        let count = deviceLogVC.titleCount
        let number = numberFormatter.string(from: NSNumber(value: count)) ?? "\(count)"
        let noun = count == 1 ? "message" : "messages"
        setTitle("Console (\(number) \(noun))")
    }

    private func setTitle(_ title: String) {
        window?.title = title
        header.setTitle(title)
    }

    // MARK: - Toolbar / menu actions

    @objc func toggleNow(_ sender: Any?) {
        guard currentSource == .device, deviceLogVC.canStream else { return }
        deviceLogVC.toggleNow()
        updateHeaderForCurrentSource()
    }

    @objc func toggleActivities(_ sender: Any?) {
        guard isLogSource else { return }
        activitiesEnabled.toggle()
        switch currentSource {
        case .device: deviceLogVC.setActivitiesEnabled(activitiesEnabled)
        case .systemLog: systemLogVC.setActivitiesEnabled(activitiesEnabled)
        case .reports: break
        }
        updateHeaderForCurrentSource()
    }

    @objc func clearMessages(_ sender: Any?) {
        guard isLogSource else { return }
        switch currentSource {
        case .device: deviceLogVC.clear()
        case .systemLog: systemLogVC.clear()
        case .reports: break
        }
    }

    @objc func reloadSource(_ sender: Any?) {
        switch currentSource {
        case .device: deviceLogVC.reload()
        case .systemLog: systemLogVC.reload()
        case .reports: reportVC.reload()
        }
        updateHeaderForCurrentSource()
    }

    @objc func toggleInfoPane(_ sender: Any?) {
        guard currentSource != .systemLog else { return }
        infoPaneVisible.toggle()
        deviceLogVC.setInfoPaneVisible(infoPaneVisible)
        reportVC.setInfoPaneVisible(infoPaneVisible)
        updateHeaderForCurrentSource()
    }

    @objc func toggleSidebar(_ sender: Any?) {
        contentVC.toggleSidebar()
    }

    @objc func toggleIncludeInfo(_ sender: Any?) {
        includeInfo.toggle()
        deviceLogVC.setIncludeInfo(includeInfo)
        header.setNowActive(deviceLogVC.nowActive)
    }

    @objc func toggleIncludeDebug(_ sender: Any?) {
        includeDebug.toggle()
        deviceLogVC.setIncludeDebug(includeDebug)
        header.setNowActive(deviceLogVC.nowActive)
    }

    // MARK: - Report / log window text size (Cmd +, Cmd -, Cmd 0)

    @objc func increaseReportTextSize(_ sender: Any?) {
        ReportTextSize.bigger()
    }

    @objc func decreaseReportTextSize(_ sender: Any?) {
        ReportTextSize.smaller()
    }

    @objc func resetReportTextSize(_ sender: Any?) {
        ReportTextSize.reset()
    }

    @objc func share(_ sender: Any?) {
        let items: [Any]
        switch currentSource {
        case .device: items = deviceLogVC.shareItems()
        case .systemLog: items = []
        case .reports: items = reportVC.shareItems()
        }
        guard !items.isEmpty else {
            NSSound.beep()
            return
        }
        let picker = NSSharingServicePicker(items: items)
        sharingPicker = picker
        picker.show(relativeTo: header.shareButton.bounds, of: header.shareButton, preferredEdge: .maxY)
    }

    @objc func focusSearch(_ sender: Any?) {
        header.focusSearch()
    }

    @objc func openDocument(_ sender: Any?) {
        guard let window = window else { return }
        let panel = NSOpenPanel()
        panel.canChooseFiles = true
        panel.canChooseDirectories = true
        panel.allowsMultipleSelection = false
        panel.canCreateDirectories = false
        panel.prompt = "Open"
        panel.message = "Choose a .logarchive, log file, or report to open."
        panel.beginSheetModal(for: window) { [weak self] response in
            guard let self = self, response == .OK, let url = panel.url else { return }
            if url.pathExtension.lowercased() == "logarchive" {
                self.contentVC.selectSidebarSource(.device, notify: false)
                self.show(source: .device)
                self.deviceLogVC.loadArchive(url: url)
                self.updateHeaderForCurrentSource()
            } else {
                self.contentVC.selectSidebarSource(.reports(.logReports), notify: false)
                self.show(source: .reports(.logReports))
                self.reportVC.openExternalFile(url: url)
                self.updateHeaderForCurrentSource()
            }
        }
    }

    @objc func showHelp(_ sender: Any?) {
        if let url = URL(string: "https://support.apple.com/guide/console/welcome/mac") {
            NSWorkspace.shared.open(url)
        }
    }

    // MARK: - Menu validation

    func validateMenuItem(_ menuItem: NSMenuItem) -> Bool {
        switch menuItem.action {
        case #selector(toggleNow(_:)):
            menuItem.state = (currentSource == .device && deviceLogVC.nowActive) ? .on : .off
            return currentSource == .device && deviceLogVC.canStream
        case #selector(toggleActivities(_:)):
            menuItem.state = (isLogSource && activitiesEnabled) ? .on : .off
            return isLogSource
        case #selector(toggleInfoPane(_:)):
            menuItem.state = (infoPaneVisible && currentSource != .systemLog) ? .on : .off
            return currentSource != .systemLog
        case #selector(toggleSidebar(_:)):
            menuItem.state = contentVC.isSidebarCollapsed ? .off : .on
            return true
        case #selector(toggleIncludeInfo(_:)):
            menuItem.state = includeInfo ? .on : .off
            return true
        case #selector(toggleIncludeDebug(_:)):
            menuItem.state = includeDebug ? .on : .off
            return true
        case #selector(clearMessages(_:)):
            return isLogSource
        default:
            return true
        }
    }

    // MARK: - Lifecycle

    func stopAll() {
        deviceLogVC.stop()
        systemLogVC.stop()
    }

    func windowWillClose(_ notification: Notification) {
        stopAll()
    }
}
