// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

/// Draggable separator between the log table and the detail/preview pane.
/// Drag vertically to resize; double-click to expand the detail pane or restore it.
final class DetailDividerView: FlippedView {
    var onDragBegan: (() -> Void)?
    var onDrag: ((CGFloat) -> Void)?
    var onDragEnded: (() -> Void)?
    var onDoubleClick: (() -> Void)?

    private var startMouseY: CGFloat = 0

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = false
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override func draw(_ dirtyRect: NSRect) {
        Theme.contentBackground.setFill()
        bounds.fill()
        // Thin rule at the top edge of the divider zone.
        Theme.splitRule.setFill()
        NSRect(x: 0, y: 0, width: bounds.width, height: 1).fill()
    }

    override func resetCursorRects() {
        addCursorRect(bounds, cursor: .resizeUpDown)
    }

    override func mouseDown(with event: NSEvent) {
        if event.clickCount == 2 {
            onDoubleClick?()
            return
        }
        NSCursor.resizeUpDown.set()
        startMouseY = event.locationInWindow.y
        onDragBegan?()
    }

    override func mouseDragged(with event: NSEvent) {
        NSCursor.resizeUpDown.set()
        var latest = event
        while let next = window?.nextEvent(matching: .leftMouseDragged, until: .distantPast, inMode: .eventTracking, dequeue: true) {
            latest = next
        }
        onDrag?(latest.locationInWindow.y - startMouseY)
    }

    override func mouseUp(with event: NSEvent) {
        onDragEnded?()
    }
}

/// A vertical split with a fixed top view (table) and a user-resizable bottom view (detail pane).
final class ResizableSplitView: FlippedView {
    let topView: NSView
    let bottomView: NSView
    private let divider = DetailDividerView()

    private let topMinHeight: CGFloat
    private let bottomMinHeight: CGFloat
    private var bottomHeight: NSLayoutConstraint!
    private var topToDivider: NSLayoutConstraint!
    private var topToBottom: NSLayoutConstraint!
    private var dividerHeight: NSLayoutConstraint!
    private var dividerToBottom: NSLayoutConstraint!

    private(set) var isBottomVisible = true
    private var savedHeight: CGFloat
    private var dragStartHeight: CGFloat = 0
    private var didDrag = false
    private var isExpanded = false

    init(topView: NSView, bottomView: NSView, defaultBottomHeight: CGFloat = 200,
         bottomMinHeight: CGFloat = 110, topMinHeight: CGFloat = 72) {
        self.topView = topView
        self.bottomView = bottomView
        self.savedHeight = defaultBottomHeight
        self.bottomMinHeight = bottomMinHeight
        self.topMinHeight = topMinHeight
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = false
        topView.translatesAutoresizingMaskIntoConstraints = false
        bottomView.translatesAutoresizingMaskIntoConstraints = false

        addSubview(topView)
        addSubview(divider)
        addSubview(bottomView)

        topToDivider = topView.bottomAnchor.constraint(equalTo: divider.topAnchor)
        topToBottom = topView.bottomAnchor.constraint(equalTo: bottomAnchor)
        dividerHeight = divider.heightAnchor.constraint(equalToConstant: 7)
        dividerToBottom = divider.bottomAnchor.constraint(equalTo: bottomView.topAnchor)
        bottomHeight = bottomView.heightAnchor.constraint(equalToConstant: defaultBottomHeight)
        // High but not required: if the window becomes very short, the top table keeps its
        // minimum height and the bottom pane gives way instead of breaking constraints.
        bottomHeight.priority = NSLayoutConstraint.Priority(750)

        NSLayoutConstraint.activate([
            topView.leadingAnchor.constraint(equalTo: leadingAnchor),
            topView.trailingAnchor.constraint(equalTo: trailingAnchor),
            topView.topAnchor.constraint(equalTo: topAnchor),
            topView.heightAnchor.constraint(greaterThanOrEqualToConstant: topMinHeight),

            divider.leadingAnchor.constraint(equalTo: leadingAnchor),
            divider.trailingAnchor.constraint(equalTo: trailingAnchor),

            bottomView.leadingAnchor.constraint(equalTo: leadingAnchor),
            bottomView.trailingAnchor.constraint(equalTo: trailingAnchor),
            bottomView.bottomAnchor.constraint(equalTo: bottomAnchor),
            bottomView.heightAnchor.constraint(greaterThanOrEqualToConstant: bottomMinHeight),
            bottomHeight
        ])

        divider.onDragBegan = { [weak self] in
            guard let self = self else { return }
            self.dragStartHeight = self.bottomHeight.constant
            self.didDrag = false
        }
        divider.onDrag = { [weak self] dy in
            guard let self = self else { return }
            // Only a real drag leaves the expanded/collapsed state, and only a real drag
            // updates savedHeight. A plain click (the first click of a double-click) must leave
            // both untouched so the second click can restore the pre-expand height.
            guard abs(dy) > 0.5 else { return }
            let nextH = round(self.clamped(self.dragStartHeight + dy))
            guard abs(nextH - self.bottomHeight.constant) >= 1 else { return }
            self.isExpanded = false
            self.didDrag = true
            self.bottomHeight.constant = nextH
            self.layoutSubtreeIfNeeded()
        }
        divider.onDragEnded = { [weak self] in
            guard let self = self else { return }
            if self.didDrag {
                self.savedHeight = self.bottomHeight.constant
                self.didDrag = false
            }
        }
        divider.onDoubleClick = { [weak self] in self?.toggleExpanded() }

        // Start visible (setBottomVisible expects to transition from hidden).
        isBottomVisible = false
        setBottomVisible(true)
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    private var dividerThickness: CGFloat { 7 }

    /// Clamp against the current bounds only once the split view has a real height.
    /// Before the first layout pass bounds.height is zero; clamping then would
    /// permanently shrink the pane to its minimum height.
    private func clamped(_ height: CGFloat) -> CGFloat {
        let minTotal = bottomMinHeight + topMinHeight + dividerThickness
        guard bounds.height >= minTotal else { return max(bottomMinHeight, height) }
        let maxH = bounds.height - topMinHeight - dividerThickness
        return min(max(bottomMinHeight, height), max(bottomMinHeight, maxH))
    }

    func setBottomVisible(_ visible: Bool) {
        guard visible != isBottomVisible else { return }
        if visible {
            isBottomVisible = true
            topToBottom.isActive = false
            topToDivider.isActive = true
            dividerHeight.isActive = true
            dividerToBottom.isActive = true
            divider.isHidden = false
            bottomView.isHidden = false
            isExpanded = false
            bottomHeight.constant = clamped(savedHeight)
            needsLayout = true
        } else {
            savedHeight = bottomHeight.constant
            isBottomVisible = false
            topToDivider.isActive = false
            dividerHeight.isActive = false
            dividerToBottom.isActive = false
            topToBottom.isActive = true
            divider.isHidden = true
            bottomView.isHidden = true
        }
    }

    private func toggleExpanded() {
        guard isBottomVisible, bounds.height > 0 else { return }
        if isExpanded {
            isExpanded = false
            bottomHeight.constant = clamped(savedHeight)
        } else {
            savedHeight = bottomHeight.constant
            isExpanded = true
            let maxH = max(bottomMinHeight, bounds.height - topMinHeight)
            bottomHeight.constant = clamped(maxH * 0.78)
        }
        layoutSubtreeIfNeeded()
    }
}
