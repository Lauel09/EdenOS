// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

/// One Catalina-style toolbar button: a large icon above a 12pt caption.
final class CatalinaToolbarButton: NSButton {
    private let iconView = NSImageView()
    private let captionLabel = NSTextField(labelWithString: "")
    private let baseIcon: String
    private let activeIcon: String?
    private var isActiveState = false

    var isControlEnabled = true {
        didSet { refresh() }
    }

    init(caption: String, icon: String, activeIcon: String? = nil) {
        self.baseIcon = icon
        self.activeIcon = activeIcon
        super.init(frame: .zero)
        isBordered = false
        title = ""
        image = nil
        imagePosition = .noImage
        bezelStyle = .regularSquare
        focusRingType = .none
        translatesAutoresizingMaskIntoConstraints = false
        wantsLayer = true
        layer?.cornerRadius = Theme.controlCornerRadius
        layer?.masksToBounds = true

        iconView.imageScaling = .scaleProportionallyUpOrDown
        iconView.translatesAutoresizingMaskIntoConstraints = true
        iconView.autoresizingMask = []
        addSubview(iconView)

        captionLabel.stringValue = caption
        captionLabel.font = Theme.font(12, weight: .regular)
        captionLabel.alignment = .center
        captionLabel.isEditable = false
        captionLabel.isSelectable = false
        captionLabel.drawsBackground = false
        captionLabel.isBordered = false
        captionLabel.lineBreakMode = .byTruncatingTail
        captionLabel.cell?.usesSingleLineMode = true
        captionLabel.translatesAutoresizingMaskIntoConstraints = true
        addSubview(captionLabel)

        toolTip = caption
        setAccessibilityRole(.button)
        setAccessibilityLabel(caption)
        refresh()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override var isFlipped: Bool { true }

    override func layout() {
        super.layout()
        let side: CGFloat = 26
        iconView.frame = NSRect(x: (bounds.width - side) / 2, y: 4, width: side, height: side)
        captionLabel.frame = NSRect(x: -4, y: 32, width: bounds.width + 8, height: 15)
    }

    func setActive(_ active: Bool) {
        isActiveState = active
        refresh()
    }

    private func refresh() {
        let name = (isActiveState ? activeIcon : nil) ?? baseIcon
        iconView.image = Icons.template(name)
        iconView.contentTintColor = !isControlEnabled ? Theme.disabledControl : (isActiveState ? Theme.accent : Theme.toolbarIcon)
        captionLabel.textColor = !isControlEnabled ? Theme.disabledControl : (isActiveState ? Theme.accent : Theme.toolbarLabel)
        layer?.cornerRadius = Theme.controlCornerRadius
        setAccessibilityEnabled(isControlEnabled)
        needsDisplay = true
    }

    func refreshTheme() {
        refresh()
    }

    override func accessibilityPerformPress() -> Bool {
        guard isControlEnabled else { return false }
        sendAction(action, to: target)
        return true
    }
}

/// Catalina-style text segmented control ("All Messages" | "Errors and Faults").
final class CatalinaSegmentedControl: NSControl {
    private let items: [String]
    private let labelFont = Theme.font(12.5, weight: .medium)
    private var itemSizes: [NSSize] = []
    private var itemRects: [NSRect] = []

    var selectedIndex: Int = 0 {
        didSet { needsDisplay = true }
    }
    var isControlEnabled = true {
        didSet { needsDisplay = true }
    }

    init(items: [String]) {
        self.items = items
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = true
        for item in items {
            let sz = (item as NSString).size(withAttributes: [.font: labelFont])
            itemSizes.append(NSSize(width: ceil(sz.width) + 24, height: 24))
        }
        setAccessibilityRole(.tabGroup)
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override var isFlipped: Bool { true }
    override var intrinsicContentSize: NSSize {
        NSSize(width: itemSizes.reduce(0) { $0 + $1.width }, height: 24)
    }

    override func layout() {
        super.layout()
        var x: CGFloat = 0
        itemRects = itemSizes.map { sz in
            let r = NSRect(x: x, y: 0, width: sz.width, height: 24)
            x += sz.width
            return r
        }
    }

    override func draw(_ dirtyRect: NSRect) {
        guard !itemRects.isEmpty else { return }
        let alpha: CGFloat = isControlEnabled ? 1.0 : 0.45
        // Selected pill styled with Harmony accent + corner radius
        if selectedIndex >= 0 && selectedIndex < itemRects.count {
            let r = itemRects[selectedIndex]
            let rad = min(Theme.controlCornerRadius, r.height * 0.45)
            let path = NSBezierPath(roundedRect: r.insetBy(dx: 0.5, dy: 0.5), xRadius: rad, yRadius: rad)
            Theme.filterSegmentSelected.withAlphaComponent(alpha).setFill()
            path.fill()
            if Theme.bevelStrength > 0.05 {
                Theme.controlButtonBorder.withAlphaComponent(0.55 * alpha).setStroke()
                path.lineWidth = Theme.borderWidth
                path.stroke()
            }
        }
        for (i, item) in items.enumerated() {
            let selected = i == selectedIndex
            let color = (selected ? Theme.segmentSelectedText : Theme.segmentText).withAlphaComponent(alpha)
            let attrs: [NSAttributedString.Key: Any] = [.font: labelFont, .foregroundColor: color]
            let sz = (item as NSString).size(withAttributes: attrs)
            let r = itemRects[i]
            let pt = NSPoint(x: r.midX - sz.width / 2, y: r.midY - sz.height / 2 - 0.5)
            (item as NSString).draw(at: pt, withAttributes: attrs)
        }
    }

    override func mouseDown(with event: NSEvent) {
        guard isControlEnabled else { return }
        let pt = convert(event.locationInWindow, from: nil)
        guard let idx = itemRects.firstIndex(where: { $0.contains(pt) }) else { return }
        if idx != selectedIndex {
            selectedIndex = idx
            sendAction(action, to: target)
        }
    }
}

/// Custom-drawn Catalina title bar + toolbar + filter bar.
/// Drawn inside the content view so the appearance is independent of the host
/// macOS version's toolbar styling.
final class CatalinaHeaderView: FlippedView {
    static let titleHeight: CGFloat = 28
    static let toolbarHeight: CGFloat = 54
    static let filterHeight: CGFloat = 32
    static let totalHeight: CGFloat = 114

    let titleLabel = NSTextField(labelWithString: "Console")
    let nowButton = CatalinaToolbarButton(caption: "Now", icon: "now", activeIcon: "now-fill")
    let activitiesButton = CatalinaToolbarButton(caption: "Activities", icon: "activities")
    let clearButton = CatalinaToolbarButton(caption: "Clear", icon: "clear")
    let reloadButton = CatalinaToolbarButton(caption: "Reload", icon: "reload")
    let infoButton = CatalinaToolbarButton(caption: "Info", icon: "info", activeIcon: "info-fill")
    let shareButton = CatalinaToolbarButton(caption: "Share", icon: "share")
    let searchField = NSSearchField(frame: .zero)
    let sidebarToggleButton = NSButton(frame: .zero)
    let filterControl = CatalinaSegmentedControl(items: ["All Messages", "Errors and Faults"])

    var onNow: (() -> Void)?
    var onActivities: (() -> Void)?
    var onClear: (() -> Void)?
    var onReload: (() -> Void)?
    var onInfo: (() -> Void)?
    var onShare: (() -> Void)?
    var onSidebarToggle: (() -> Void)?
    var onFilterChange: ((MessageFilter) -> Void)?
    var onSearchChange: ((String) -> Void)?

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = false
        autoresizingMask = [.width]
        setup()
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    private func setup() {
        // Title
        titleLabel.font = Theme.font(13.5, weight: .semibold)
        titleLabel.textColor = Theme.titleText
        titleLabel.alignment = .center
        titleLabel.isEditable = false
        titleLabel.isSelectable = false
        titleLabel.drawsBackground = false
        titleLabel.isBordered = false
        titleLabel.lineBreakMode = .byTruncatingTail
        titleLabel.cell?.usesSingleLineMode = true
        titleLabel.translatesAutoresizingMaskIntoConstraints = true
        addSubview(titleLabel)

        for button in [nowButton, activitiesButton, clearButton, reloadButton, infoButton, shareButton] {
            addSubview(button)
        }
        nowButton.target = self; nowButton.action = #selector(nowPressed)
        activitiesButton.target = self; activitiesButton.action = #selector(activitiesPressed)
        clearButton.target = self; clearButton.action = #selector(clearPressed)
        reloadButton.target = self; reloadButton.action = #selector(reloadPressed)
        infoButton.target = self; infoButton.action = #selector(infoPressed)
        shareButton.target = self; shareButton.action = #selector(sharePressed)

        // Search field
        searchField.placeholderString = "Search"
        searchField.font = Theme.font(13)
        searchField.controlSize = .large
        searchField.sendsSearchStringImmediately = true
        searchField.sendsWholeSearchString = false
        searchField.target = self
        searchField.action = #selector(searchAction(_:))
        searchField.translatesAutoresizingMaskIntoConstraints = true
        addSubview(searchField)

        // Sidebar toggle
        sidebarToggleButton.isBordered = false
        sidebarToggleButton.image = Icons.template("sidebar-toggle")
        sidebarToggleButton.imageScaling = .scaleProportionallyUpOrDown
        sidebarToggleButton.imagePosition = .imageOnly
        sidebarToggleButton.title = ""
        sidebarToggleButton.focusRingType = .none
        sidebarToggleButton.contentTintColor = Theme.controlTint
        sidebarToggleButton.toolTip = "Show or hide the sidebar"
        sidebarToggleButton.target = self
        sidebarToggleButton.action = #selector(sidebarPressed)
        sidebarToggleButton.translatesAutoresizingMaskIntoConstraints = true
        addSubview(sidebarToggleButton)

        // Filter segmented control
        filterControl.target = self
        filterControl.action = #selector(filterAction)
        addSubview(filterControl)

        onAppearanceChange = { [weak self] in
            self?.refreshTheme()
        }
    }

    private func refreshTheme() {
        titleLabel.textColor = Theme.titleText
        sidebarToggleButton.contentTintColor = Theme.controlTint
        for button in [nowButton, activitiesButton, clearButton, reloadButton, infoButton, shareButton] {
            button.refreshTheme()
        }
        filterControl.needsDisplay = true
        needsDisplay = true
    }

    // MARK: Public state

    func setTitle(_ title: String) {
        titleLabel.stringValue = title
        setAccessibilityLabel(title)
    }

    func setNowActive(_ active: Bool) { nowButton.setActive(active) }
    func setActivitiesActive(_ active: Bool) { activitiesButton.setActive(active) }
    func setInfoActive(_ active: Bool) { infoButton.setActive(active) }

    func setEnabledStates(now: Bool, activities: Bool, clear: Bool, reload: Bool, info: Bool, share: Bool, filter: Bool) {
        nowButton.isControlEnabled = now
        activitiesButton.isControlEnabled = activities
        clearButton.isControlEnabled = clear
        reloadButton.isControlEnabled = reload
        infoButton.isControlEnabled = info
        shareButton.isControlEnabled = share
        filterControl.isControlEnabled = filter
    }

    func setSearchText(_ text: String) {
        if searchField.stringValue != text { searchField.stringValue = text }
    }

    // MARK: Drawing

    override func draw(_ dirtyRect: NSRect) {
        let w = bounds.width
        let toolbarRect = NSRect(x: 0, y: 0, width: w, height: 82)
        if let gradient = NSGradient(colors: [Theme.toolbarTop, Theme.toolbarBottom]) {
            gradient.draw(in: toolbarRect, angle: 270)
        }
        if Theme.bevelStrength > 0.05 {
            NSColor(white: Theme.isDarkDrawing ? 1.0 : 1.0, alpha: Theme.isDarkDrawing ? 0.08 : 0.45).setFill()
            NSRect(x: 0, y: 0, width: w, height: 1).fill()
        }
        Theme.filterBar.setFill()
        NSRect(x: 0, y: 82, width: w, height: Self.filterHeight).fill()
        Theme.filterBarTopLine.setFill()
        NSRect(x: 0, y: 82, width: w, height: 1).fill()
        Theme.filterBarBottomLine.setFill()
        NSRect(x: 0, y: Self.totalHeight - 1, width: w, height: 1).fill()
    }

    override func layout() {
        super.layout()
        let w = bounds.width
        titleLabel.frame = NSRect(x: 84, y: 4, width: max(100, w - 168), height: 18)

        let rowY: CGFloat = 29
        let h: CGFloat = 48
        nowButton.frame = NSRect(x: 4, y: rowY, width: 50, height: h)
        activitiesButton.frame = NSRect(x: 54, y: rowY, width: 62, height: h)
        clearButton.frame = NSRect(x: 142, y: rowY, width: 48, height: h)
        reloadButton.frame = NSRect(x: 190, y: rowY, width: 54, height: h)
        infoButton.frame = NSRect(x: 278, y: rowY, width: 46, height: h)
        shareButton.frame = NSRect(x: 324, y: rowY, width: 52, height: h)

        let searchX: CGFloat = 424
        searchField.frame = NSRect(x: searchX, y: 39, width: max(180, w - searchX - 10), height: 30)

        sidebarToggleButton.frame = NSRect(x: 12, y: 82 + 3, width: 26, height: 26)
        let segW = filterControl.intrinsicContentSize.width
        filterControl.frame = NSRect(x: 62, y: 82 + 4, width: segW, height: 24)
    }

    // MARK: Actions

    @objc private func nowPressed() { onNow?() }
    @objc private func activitiesPressed() { onActivities?() }
    @objc private func clearPressed() { onClear?() }
    @objc private func reloadPressed() { onReload?() }
    @objc private func infoPressed() { onInfo?() }
    @objc private func sharePressed() { onShare?() }
    @objc private func sidebarPressed() { onSidebarToggle?() }
    @objc private func filterAction() {
        onFilterChange?(MessageFilter(rawValue: filterControl.selectedIndex) ?? .all)
    }
    @objc private func searchAction(_ sender: NSSearchField) {
        onSearchChange?(sender.stringValue)
    }

    func focusSearch() {
        window?.makeFirstResponder(searchField)
    }

    // MARK: Window dragging / title zoom

    override func mouseDown(with event: NSEvent) {
        let pt = convert(event.locationInWindow, from: nil)
        if event.clickCount == 2 && pt.y < Self.titleHeight {
            window?.performZoom(nil)
        } else {
            window?.performDrag(with: event)
        }
    }
}
