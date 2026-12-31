// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

/// Round, borderless icon button used in separate report windows (Reveal in Finder / Reload).
/// Like the buttons in Console's report window titlebar: a small circle with a centred glyph
/// that shows a soft fill on hover or press.
final class ReportToolbarButton: NSButton {
    private var hovered = false
    private var trackingArea: NSTrackingArea?

    init(icon: String, tooltip: String, target: AnyObject?, action: Selector, glyphSide: CGFloat = 17) {
        super.init(frame: .zero)
        isBordered = false
        bezelStyle = .regularSquare
        focusRingType = .none
        title = ""
        image = Icons.resizedTemplate(icon, side: glyphSide)
        imageScaling = .scaleNone
        imagePosition = .imageOnly
        contentTintColor = Theme.controlTint
        toolTip = tooltip
        setAccessibilityLabel(tooltip)
        self.target = target
        self.action = action
        translatesAutoresizingMaskIntoConstraints = true
        wantsLayer = true
        layer?.cornerRadius = 12
        layer?.masksToBounds = true
        setButtonType(.momentaryChange)
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override var isFlipped: Bool { true }

    override func updateTrackingAreas() {
        super.updateTrackingAreas()
        if let existing = trackingArea { removeTrackingArea(existing) }
        let area = NSTrackingArea(rect: bounds,
                                  options: [.mouseEnteredAndExited, .activeInKeyWindow, .inVisibleRect],
                                  owner: self, userInfo: nil)
        addTrackingArea(area)
        trackingArea = area
    }

    override func mouseEntered(with event: NSEvent) {
        hovered = true
        needsDisplay = true
    }

    override func mouseExited(with event: NSEvent) {
        hovered = false
        needsDisplay = true
    }

    override func viewDidChangeEffectiveAppearance() {
        super.viewDidChangeEffectiveAppearance()
        contentTintColor = Theme.controlTint
        needsDisplay = true
    }

    override func draw(_ dirtyRect: NSRect) {
        let isDark = effectiveAppearance.bestMatch(from: [.aqua, .darkAqua]) == .darkAqua
        if hovered || isHighlighted {
            let alpha: CGFloat = isHighlighted ? 0.20 : 0.12
            let fill = isDark ? NSColor(white: 1.0, alpha: alpha) : NSColor(white: 0.0, alpha: alpha)
            fill.setFill()
            NSBezierPath(ovalIn: bounds.insetBy(dx: 0.5, dy: 0.5)).fill()
        }
        super.draw(dirtyRect)
    }
}

/// Container placed in the window's titlebar (right side) holding the round report buttons.
/// Sizing and vertical centring are handled here so the buttons sit in the titlebar itself,
/// not in a strip below it — matching Console's report windows.
private final class ReportTitlebarButtonsView: NSView {
    let buttons: [NSButton]
    private let side: CGFloat = 24
    private let gap: CGFloat = 4
    private let trailingInset: CGFloat = 10

    init(buttons: [NSButton]) {
        self.buttons = buttons
        super.init(frame: .zero)
        autoresizingMask = [.width, .height]
        for button in buttons.reversed() {
            addSubview(button)
        }
        let width = trailingInset * 2 + CGFloat(buttons.count) * side + CGFloat(max(0, buttons.count - 1)) * gap
        frame = NSRect(x: 0, y: 0, width: width, height: 28)
        setFrameSize(NSSize(width: width, height: 28))
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override var isFlipped: Bool { true }
    override var intrinsicContentSize: NSSize {
        let width = trailingInset * 2 + CGFloat(buttons.count) * side + CGFloat(max(0, buttons.count - 1)) * gap
        return NSSize(width: width, height: 28)
    }

    override func layout() {
        super.layout()
        // Right-aligned row of round buttons, vertically centred in the titlebar.
        var x = bounds.width - trailingInset - side
        let y = (bounds.height - side) / 2
        for button in buttons {
            button.frame = NSRect(x: x, y: y, width: side, height: side)
            x -= side + gap
        }
    }
}

/// A separate report viewer window opened by double-clicking a report row.
/// Like Console: no content header, the report fills the window in the system monospaced font,
/// the window title shows the file name and the two round buttons (Reload, Reveal in Finder)
/// live in the titlebar on the right. The window is sized from the report's text: wide content
/// gets a wide window, short content a small pop-up.
final class ReportWindowController: NSWindowController, NSWindowDelegate {
    var onClose: (() -> Void)?
    let file: ReportFile

    private let rootView = FlippedView()
    private let previewView = ReportPreviewView()
    private let revealButton = ReportToolbarButton(icon: "reveal", tooltip: "Reveal in Atlas", target: nil, action: #selector(ReportWindowController.revealInFinder(_:)))
    private let reloadButton = ReportToolbarButton(icon: "reload", tooltip: "Reload", target: nil, action: #selector(ReportWindowController.reloadReport(_:)))

    init(file: ReportFile, relativeTo parent: NSWindow?) {
        self.file = file
        let screen = parent?.screen ?? NSScreen.main ?? NSScreen.screens.first
        let visible = screen?.visibleFrame ?? NSRect(x: 0, y: 0, width: 1440, height: 900)
        let text = ReportScanner.preview(for: file)
        let size = ReportWindowController.preferredSize(for: text, visible: visible)

        let window = NSWindow(contentRect: NSRect(origin: .zero, size: size),
                              styleMask: [.titled, .closable, .miniaturizable, .resizable],
                              backing: .buffered,
                              defer: false)
        window.title = file.name
        window.backgroundColor = Theme.contentBackground
        window.minSize = NSSize(width: 360, height: 180)
        window.isReleasedWhenClosed = false
        super.init(window: window)
        window.delegate = self

        rootView.wantsLayer = true
        rootView.setLayerBackground(Theme.contentBackground)
        rootView.onAppearanceChange = { [weak self] in
            guard let self = self else { return }
            self.rootView.setLayerBackground(Theme.contentBackground)
            self.window?.backgroundColor = Theme.contentBackground.resolved(for: self.rootView.effectiveAppearance)
            self.revealButton.contentTintColor = Theme.controlTint
            self.reloadButton.contentTintColor = Theme.controlTint
            self.revealButton.needsDisplay = true
            self.reloadButton.needsDisplay = true
        }
        window.contentView = rootView

        previewView.translatesAutoresizingMaskIntoConstraints = false
        rootView.addSubview(previewView)
        NSLayoutConstraint.activate([
            previewView.leadingAnchor.constraint(equalTo: rootView.leadingAnchor),
            previewView.trailingAnchor.constraint(equalTo: rootView.trailingAnchor),
            previewView.topAnchor.constraint(equalTo: rootView.topAnchor),
            previewView.bottomAnchor.constraint(equalTo: rootView.bottomAnchor)
        ])

        // Round buttons live in the unified titlebar on the right, like Console's report window.
        revealButton.target = self
        reloadButton.target = self
        let buttonsView = ReportTitlebarButtonsView(buttons: [revealButton, reloadButton])
        let accessory = NSTitlebarAccessoryViewController()
        accessory.view = buttonsView
        accessory.layoutAttribute = .right
        window.addTitlebarAccessoryViewController(accessory)

        previewView.configure(file: file)
        applyThemeToWindow()

        var origin = NSPoint(x: visible.midX - size.width / 2, y: visible.midY - size.height / 2)
        if let parent = parent {
            origin = NSPoint(x: parent.frame.midX - size.width / 2 + 24,
                             y: parent.frame.midY - size.height / 2 - 24)
        }
        origin.x = max(visible.minX + 10, min(origin.x, visible.maxX - size.width - 10))
        origin.y = max(visible.minY + 10, min(origin.y, visible.maxY - size.height - 10))
        window.setFrame(NSRect(origin: origin, size: size), display: false)
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    private func applyThemeToWindow() {
        window?.backgroundColor = Theme.contentBackground.resolved(for: rootView.effectiveAppearance)
    }

    /// Window size derived from the report text: long lines and many lines get a bigger window,
    /// short reports get a compact pop-up. Clamped so it never exceeds the visible screen area.
    static func preferredSize(for text: String, visible: NSRect) -> NSSize {
        let font = Theme.mono(ReportTextSize.size)
        let charWidth = ("0" as NSString).size(withAttributes: [.font: font]).width
        let lineHeight = ceil(font.ascender - font.descender + font.leading) + 2

        var longest = 0
        var lineCount = 0
        for line in text.split(separator: "\n", omittingEmptySubsequences: false) {
            longest = max(longest, line.count)
            lineCount += 1
            if lineCount > 4000 { break }
        }
        if longest == 0 { lineCount = max(1, lineCount) }

        let horizontalChrome: CGFloat = 20 + 20 + 18      // text insets + scroller allowance
        let cappedChars = min(longest, 150)
        let desiredWidth = ceil(horizontalChrome + CGFloat(cappedChars) * charWidth)
        let maxWidth = min(1120, max(360, visible.width - 100))
        let width = min(max(380, desiredWidth), maxWidth)

        let verticalChrome: CGFloat = 12 + 10 + 16        // preview insets (the buttons are in the titlebar)
        let visibleLines = min(lineCount, 64)
        let desiredHeight = ceil(verticalChrome + CGFloat(visibleLines) * lineHeight)
        let maxHeight = min(780, max(180, visible.height - 100))
        let height = min(max(180, desiredHeight), maxHeight)
        return NSSize(width: width, height: height)
    }

    @objc private func revealInFinder(_ sender: Any?) {
        NSWorkspace.shared.activateFileViewerSelecting([file.url])
    }

    @objc private func reloadReport(_ sender: Any?) {
        previewView.configure(file: file)
    }

    func windowWillClose(_ notification: Notification) {
        onClose?()
    }
}
