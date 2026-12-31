// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

/// Draggable vertical divider for resizing the sidebar column.
private final class SidebarDividerView: NSView {
    var onDragStart: (() -> Void)?
    var onDragDelta: ((CGFloat) -> Void)?
    private var dragStartX: CGFloat = 0

    override init(frame frameRect: NSRect) {
        super.init(frame: frameRect)
        translatesAutoresizingMaskIntoConstraints = false
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

    override var isFlipped: Bool { true }

    override func draw(_ dirtyRect: NSRect) {
        Theme.divider.setFill()
        NSRect(x: floor(bounds.midX), y: bounds.minY, width: 1, height: bounds.height).fill()
    }

    override func resetCursorRects() {
        addCursorRect(bounds, cursor: .resizeLeftRight)
    }

    override func mouseDown(with event: NSEvent) {
        NSCursor.resizeLeftRight.set()
        dragStartX = event.locationInWindow.x
        onDragStart?()
    }

    override func mouseDragged(with event: NSEvent) {
        NSCursor.resizeLeftRight.set()
        var latest = event
        while let next = window?.nextEvent(matching: .leftMouseDragged, until: .distantPast, inMode: .eventTracking, dequeue: true) {
            latest = next
        }
        onDragDelta?(latest.locationInWindow.x - dragStartX)
    }
}

/// Hosts the custom Catalina header, the source sidebar and the active content view.
final class MainContentViewController: NSViewController {
    let headerView = CatalinaHeaderView()
    let sidebarVC = SidebarViewController()
    var onSourceSelected: ((SourceKind, String) -> Void)?

    private let rootView = FlippedView()
    private let sidebarWrapper = FlippedView()
    private let dividerView = SidebarDividerView()
    private let contentContainer = FlippedView()
    private var sidebarWidth: NSLayoutConstraint!
    private var dividerWidth: NSLayoutConstraint!
    private var headerHeight: NSLayoutConstraint!
    private var savedSidebarWidth: CGFloat = 172
    private var dragInitialWidth: CGFloat = 172
    private var currentChild: NSViewController?
    private(set) var isSidebarCollapsed = false

    override func loadView() {
        rootView.wantsLayer = true
        view = rootView

        sidebarWrapper.wantsLayer = true
        sidebarWrapper.translatesAutoresizingMaskIntoConstraints = false

        contentContainer.wantsLayer = true
        contentContainer.translatesAutoresizingMaskIntoConstraints = false

        rootView.addSubview(headerView)
        rootView.addSubview(sidebarWrapper)
        rootView.addSubview(contentContainer)
        rootView.addSubview(dividerView)

        sidebarWidth = sidebarWrapper.widthAnchor.constraint(equalToConstant: savedSidebarWidth)
        dividerWidth = dividerView.widthAnchor.constraint(equalToConstant: 7)
        headerHeight = headerView.heightAnchor.constraint(equalToConstant: CatalinaHeaderView.totalHeight)

        NSLayoutConstraint.activate([
            headerView.leadingAnchor.constraint(equalTo: rootView.leadingAnchor),
            headerView.trailingAnchor.constraint(equalTo: rootView.trailingAnchor),
            headerView.topAnchor.constraint(equalTo: rootView.topAnchor),
            headerHeight,

            sidebarWrapper.leadingAnchor.constraint(equalTo: rootView.leadingAnchor),
            sidebarWrapper.topAnchor.constraint(equalTo: headerView.bottomAnchor),
            sidebarWrapper.bottomAnchor.constraint(equalTo: rootView.bottomAnchor),
            sidebarWidth,

            contentContainer.leadingAnchor.constraint(equalTo: sidebarWrapper.trailingAnchor, constant: 1),
            contentContainer.trailingAnchor.constraint(equalTo: rootView.trailingAnchor),
            contentContainer.topAnchor.constraint(equalTo: headerView.bottomAnchor),
            contentContainer.bottomAnchor.constraint(equalTo: rootView.bottomAnchor),

            dividerView.centerXAnchor.constraint(equalTo: sidebarWrapper.trailingAnchor, constant: 0.5),
            dividerView.topAnchor.constraint(equalTo: headerView.bottomAnchor),
            dividerView.bottomAnchor.constraint(equalTo: rootView.bottomAnchor),
            dividerWidth
        ])

        dividerView.onDragStart = { [weak self] in
            guard let self = self, !self.isSidebarCollapsed else { return }
            self.dragInitialWidth = self.sidebarWidth.constant
        }
        dividerView.onDragDelta = { [weak self] delta in
            guard let self = self, !self.isSidebarCollapsed else { return }
            let maxWidth = max(240, self.rootView.bounds.width * 0.45)
            let clamped = round(min(max(self.dragInitialWidth + delta, 120), maxWidth))
            guard abs(clamped - self.sidebarWidth.constant) >= 1 else { return }
            self.savedSidebarWidth = clamped
            self.sidebarWidth.constant = clamped
            self.sidebarVC.updateColumnWidth(clamped)
            self.view.layoutSubtreeIfNeeded()
        }

        // Embed the sidebar view controller.
        addChild(sidebarVC)
        sidebarVC.loadViewIfNeeded()
        let sidebarView = sidebarVC.view
        sidebarView.translatesAutoresizingMaskIntoConstraints = false
        sidebarWrapper.addSubview(sidebarView)
        NSLayoutConstraint.activate([
            sidebarView.leadingAnchor.constraint(equalTo: sidebarWrapper.leadingAnchor),
            sidebarView.trailingAnchor.constraint(equalTo: sidebarWrapper.trailingAnchor),
            sidebarView.topAnchor.constraint(equalTo: sidebarWrapper.topAnchor),
            sidebarView.bottomAnchor.constraint(equalTo: sidebarWrapper.bottomAnchor)
        ])

        sidebarVC.onSelect = { [weak self] kind, title in
            self?.onSourceSelected?(kind, title)
        }

        rootView.onAppearanceChange = { [weak self] in
            self?.applyThemeColors()
            self?.dividerView.needsDisplay = true
        }
        applyThemeColors()
    }

    /// Re-applies the colours that live in CALayers (dynamic NSColors resolve at assignment time).
    private func applyThemeColors() {
        rootView.setLayerBackground(Theme.contentBackground)
        sidebarWrapper.setLayerBackground(Theme.sidebarBackground)
        contentContainer.setLayerBackground(Theme.contentBackground)
        view.window?.backgroundColor = Theme.toolbarTop.resolved(for: rootView.effectiveAppearance)
    }

    func setContent(_ viewController: NSViewController) {
        if currentChild === viewController { return }
        if let old = currentChild {
            old.view.removeFromSuperview()
            old.removeFromParent()
        }
        currentChild = viewController
        addChild(viewController)
        let childView = viewController.view
        childView.translatesAutoresizingMaskIntoConstraints = false
        contentContainer.addSubview(childView)
        NSLayoutConstraint.activate([
            childView.leadingAnchor.constraint(equalTo: contentContainer.leadingAnchor),
            childView.trailingAnchor.constraint(equalTo: contentContainer.trailingAnchor),
            childView.topAnchor.constraint(equalTo: contentContainer.topAnchor),
            childView.bottomAnchor.constraint(equalTo: contentContainer.bottomAnchor)
        ])
        view.layoutSubtreeIfNeeded()
    }

    func selectSidebarSource(_ kind: SourceKind, notify: Bool = true) {
        sidebarVC.select(kind: kind, notify: notify)
    }

    func toggleSidebar() {
        isSidebarCollapsed.toggle()
        let targetWidth: CGFloat = isSidebarCollapsed ? 0 : savedSidebarWidth
        dividerView.isHidden = isSidebarCollapsed
        NSAnimationContext.runAnimationGroup({ context in
            context.duration = 0.18
            context.allowsImplicitAnimation = true
            sidebarWidth.constant = targetWidth
            dividerWidth.constant = isSidebarCollapsed ? 0 : 7
            view.layoutSubtreeIfNeeded()
        })
    }
}
