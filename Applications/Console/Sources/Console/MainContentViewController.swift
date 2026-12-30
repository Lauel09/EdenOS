// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
import AppKit

/// Hosts the custom Catalina header, the source sidebar and the active content view.
final class MainContentViewController: NSViewController {
    let headerView = CatalinaHeaderView()
    let sidebarVC = SidebarViewController()
    var onSourceSelected: ((SourceKind, String) -> Void)?

    private let rootView = FlippedView()
    private let sidebarWrapper = FlippedView()
    private let dividerView = RuleView(color: Theme.divider)
    private let contentContainer = FlippedView()
    private var sidebarWidth: NSLayoutConstraint!
    private var dividerWidth: NSLayoutConstraint!
    private var headerHeight: NSLayoutConstraint!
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
        rootView.addSubview(dividerView)
        rootView.addSubview(contentContainer)

        sidebarWidth = sidebarWrapper.widthAnchor.constraint(equalToConstant: 172)
        dividerWidth = dividerView.widthAnchor.constraint(equalToConstant: 1)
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

            dividerView.leadingAnchor.constraint(equalTo: sidebarWrapper.trailingAnchor),
            dividerView.topAnchor.constraint(equalTo: headerView.bottomAnchor),
            dividerView.bottomAnchor.constraint(equalTo: rootView.bottomAnchor),
            dividerWidth,

            contentContainer.leadingAnchor.constraint(equalTo: dividerView.trailingAnchor),
            contentContainer.trailingAnchor.constraint(equalTo: rootView.trailingAnchor),
            contentContainer.topAnchor.constraint(equalTo: headerView.bottomAnchor),
            contentContainer.bottomAnchor.constraint(equalTo: rootView.bottomAnchor)
        ])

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

        rootView.onAppearanceChange = { [weak self] in self?.applyThemeColors() }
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
        let targetWidth: CGFloat = isSidebarCollapsed ? 0 : 172
        let targetDivider: CGFloat = isSidebarCollapsed ? 0 : 1
        NSAnimationContext.runAnimationGroup({ context in
            context.duration = 0.18
            context.allowsImplicitAnimation = true
            sidebarWidth.constant = targetWidth
            dividerWidth.constant = targetDivider
            view.layoutSubtreeIfNeeded()
        })
    }
}
