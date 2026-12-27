// SPDX-License-Identifier: MPL-2.0
// NSHostingView.swift — AppKit NSHostingView & NSHostingController bridged to
// AttributeGraph, CADisplayLink, NSView+LayoutHosting, and EdenOS Harmony.

import Foundation
import CoreGraphics
import QuartzCore
import AppKit
import SwiftUICore

public struct HostingGraphStats: Equatable, Sendable {
    public let bodyEvaluations: Int
    public let layoutEvaluations: Int
    public let dirtyMutations: Int
}

open class NSHostingView<Content: View>: NSView {
    public let viewGraphHost: ViewGraphHost<Content>
    private let renderer = DisplayListRenderer()
    private var latestDisplayList = DisplayList()
    private var displayLink: CADisplayLink?
    private var displayLinkDirty = false
    private var backdropEffectView: NSVisualEffectView?
    private var cachedIntrinsicSize = NSSize.zero
    private var appearanceObserver: NSObjectProtocol?
    private var distributedObserver: NSObjectProtocol?

    open var sizingOptions: NSHostingSizingOptions = .standardBounds
    open var safeAreaRegions: SafeAreaRegions = .all

    public var rootView: Content {
        get { viewGraphHost.rootView }
        set {
            viewGraphHost.setRootView(newValue)
            scheduleGraphFlush()
        }
    }

    public var attributeGraphStats: HostingGraphStats {
        HostingGraphStats(
            bodyEvaluations: viewGraphHost.attributeGraphBodyEvaluations,
            layoutEvaluations: viewGraphHost.attributeGraphLayoutEvaluations,
            dirtyMutations: viewGraphHost.dirtyMutationCount
        )
    }

    public required init(rootView: Content) {
        HarmonyBridge.bootstrap()
        var initialEnv = EnvironmentValues()
        initialEnv.colorScheme = HarmonyBridge.colorScheme(for: nil)
        initialEnv.harmonyBackdropBlurEnabled = HarmonyBridge.isBackdropBlurEnabled()
        initialEnv.displayScale = 2.0

        self.viewGraphHost = ViewGraphHost(rootView: rootView, environment: initialEnv)
        super.init(frame: .zero)

        self.wantsLayer = true
        self.viewGraphHost.onGraphDirty = { [weak self] in
            self?.scheduleGraphFlush()
        }

        // Observe EdenOS Harmony theme changes (Light <-> Dark, accent, blur opt-in)
        let themeChangedNames: [Notification.Name] = [
            Notification.Name("AppleInterfaceThemeChangedNotification"),
            Notification.Name("org.edenos.harmony.themeChanged")
        ]
        appearanceObserver = NotificationCenter.default.addObserver(
            forName: themeChangedNames[1],
            object: nil,
            queue: .main
        ) { [weak self] _ in
            self?.refreshAppearanceFromSystem()
        }
        distributedObserver = DistributedNotificationCenter.default().addObserver(
            forName: themeChangedNames[0],
            object: nil,
            queue: .main
        ) { [weak self] _ in
            self?.refreshAppearanceFromSystem()
        }

        syncCachedSize()
    }

    public init?(coder: NSCoder, rootView: Content) {
        _ = coder
        HarmonyBridge.bootstrap()
        var initialEnv = EnvironmentValues()
        initialEnv.colorScheme = HarmonyBridge.colorScheme(for: nil)
        initialEnv.harmonyBackdropBlurEnabled = HarmonyBridge.isBackdropBlurEnabled()
        initialEnv.displayScale = 2.0
        self.viewGraphHost = ViewGraphHost(rootView: rootView, environment: initialEnv)
        super.init(frame: .zero)
        self.wantsLayer = true
        syncCachedSize()
    }

    @available(*, unavailable)
    public required init?(coder: NSCoder) {
        fatalError("init(coder:) has not been implemented")
    }

    deinit {
        stopDisplayLink()
        if let appearanceObserver {
            NotificationCenter.default.removeObserver(appearanceObserver)
        }
        if let distributedObserver {
            DistributedNotificationCenter.default().removeObserver(distributedObserver)
        }
    }

    open override var isFlipped: Bool { true }

    open override var intrinsicContentSize: NSSize {
        return cachedIntrinsicSize
    }

    open override var fittingSize: NSSize {
        let s = viewGraphHost.sizeThatFits(.unspecified)
        return NSSize(width: ceil(s.width), height: ceil(s.height))
    }

    open override func setFrameSize(_ newSize: NSSize) {
        super.setFrameSize(newSize)
        needsLayout = true
        needsDisplay = true
    }

    open override func viewDidMoveToWindow() {
        super.viewDidMoveToWindow()
        if window != nil {
            refreshAppearanceFromSystem()
            startDisplayLinkIfNeeded()
            needsLayout = true
            needsDisplay = true
        } else {
            stopDisplayLink()
        }
    }

    open override func viewDidChangeEffectiveAppearance() {
        super.viewDidChangeEffectiveAppearance()
        refreshAppearanceFromSystem()
    }

    public func refreshAppearanceFromSystem() {
        let sel = NSSelectorFromString("_refreshSystemAppearance")
        if NSAppearance.responds(to: sel) {
            _ = NSAppearance.perform(sel)
        }
        var env = viewGraphHost.environment
        let eff = self.effectiveAppearance
        env.colorScheme = HarmonyBridge.colorScheme(for: eff)
        env.harmonyBackdropBlurEnabled = HarmonyBridge.isBackdropBlurEnabled()
        env.displayScale = window?.backingScaleFactor ?? 2.0
        if let layer = self.layer {
            layer.contentsScale = env.displayScale
        }
        syncBackdropEffectView(blurEnabled: env.harmonyBackdropBlurEnabled)
        viewGraphHost.setEnvironment(env)
        flushGraphNow()
    }

    private func syncBackdropEffectView(blurEnabled: Bool) {
        if blurEnabled {
            if backdropEffectView == nil {
                let vev = NSVisualEffectView(frame: bounds)
                vev.material = .windowBackground
                vev.blendingMode = .behindWindow
                vev.state = .active
                addSubview(vev, positioned: .below, relativeTo: nil)
                backdropEffectView = vev
            }
            backdropEffectView?.frame = bounds
        } else if let vev = backdropEffectView {
            vev.removeFromSuperview()
            backdropEffectView = nil
        }
    }

    private func startDisplayLinkIfNeeded() {
        guard displayLink == nil else { return }
        let link = self.displayLink(target: self, selector: #selector(_onDisplayLinkTick(_:)))
        link.preferredFrameRateRange = CAFrameRateRange(minimum: 30, maximum: 60, preferred: 60)
        link.add(to: RunLoop.main, forMode: .common)
        self.displayLink = link
    }

    private func stopDisplayLink() {
        displayLink?.invalidate()
        displayLink = nil
    }

    @objc private func _onDisplayLinkTick(_ link: CADisplayLink) {
        guard displayLinkDirty else { return }
        displayLinkDirty = false
        flushGraphNow()
    }

    private var isExecutingAction = false

    private func scheduleGraphFlush() {
        displayLinkDirty = true
        needsLayout = true
        needsDisplay = true
        if displayLink == nil && !isExecutingAction {
            if Thread.isMainThread {
                flushGraphNow()
            } else {
                DispatchQueue.main.async { [weak self] in
                    self?.flushGraphNow()
                }
            }
        }
    }

    private func syncCachedSize() {
        let ideal = viewGraphHost.sizeThatFits(.unspecified)
        let next = NSSize(width: ceil(ideal.width), height: ceil(ideal.height))
        if next != cachedIntrinsicSize {
            cachedIntrinsicSize = next
            invalidateIntrinsicContentSize()
        }
    }

    public func flushGraphNow() {
        syncCachedSize()
        let renderSize = bounds.size.width > 0 && bounds.size.height > 0 ? bounds.size : cachedIntrinsicSize
        latestDisplayList = viewGraphHost.renderDisplayList(in: renderSize)
        needsDisplay = true
    }

    open override func layout() {
        super.layout()
        backdropEffectView?.frame = bounds
        flushGraphNow()
    }

    open override func draw(_ dirtyRect: NSRect) {
        _ = dirtyRect
        if latestDisplayList.items.isEmpty && bounds.size.width > 0 && bounds.size.height > 0 {
            latestDisplayList = viewGraphHost.renderDisplayList(in: bounds.size)
        }
        guard let ctx = NSGraphicsContext.current?.cgContext else { return }
        renderer.render(
            latestDisplayList,
            into: ctx,
            pressedIdentifier: nil,
            displayScale: viewGraphHost.environment.displayScale
        )
    }

    open override func mouseDown(with event: NSEvent) {
        let pt = convert(event.locationInWindow, from: nil)
        if let target = latestDisplayList.hitTestAction(at: pt) {
            isExecutingAction = true
            target.action()
            isExecutingAction = false
            flushGraphNow()
            return
        }
        super.mouseDown(with: event)
    }

    /// Programmatically trigger a SwiftUI Button by its `.accessibilityIdentifier(...)`
    /// (also used by automated functional verification gates).
    @discardableResult
    public func performButtonAction(identifier: String) -> Bool {
        if latestDisplayList.items.isEmpty {
            flushGraphNow()
        }
        guard let target = latestDisplayList.findAction(identifier: identifier) else {
            return false
        }
        isExecutingAction = true
        target.action()
        isExecutingAction = false
        flushGraphNow()
        return true
    }

    /// Returns all currently rendered Text strings in the DisplayList.
    public func renderedTexts() -> [String] {
        latestDisplayList.items.compactMap { item in
            if case .text(let str, _, _, _, _, _) = item.primitive {
                return str
            }
            return nil
        }
    }
}

// MARK: - NSHostingController

open class NSHostingController<Content: View>: NSViewController {
    public let hostingView: NSHostingView<Content>

    open var sizingOptions: NSHostingSizingOptions {
        get { hostingView.sizingOptions }
        set { hostingView.sizingOptions = newValue }
    }

    open var safeAreaRegions: SafeAreaRegions {
        get { hostingView.safeAreaRegions }
        set { hostingView.safeAreaRegions = newValue }
    }

    public var rootView: Content {
        get { hostingView.rootView }
        set { hostingView.rootView = newValue }
    }

    public init(rootView: Content) {
        self.hostingView = NSHostingView(rootView: rootView)
        super.init(nibName: nil, bundle: nil)
    }

    public init?(coder: NSCoder, rootView: Content) {
        _ = coder
        self.hostingView = NSHostingView(rootView: rootView)
        super.init(nibName: nil, bundle: nil)
    }

    @available(*, unavailable)
    public required init?(coder: NSCoder) {
        fatalError("init(coder:) has not been implemented")
    }

    open override func loadView() {
        self.view = hostingView
        let fit = hostingView.fittingSize
        if fit.width > 0 && fit.height > 0 {
            self.preferredContentSize = fit
        }
    }

    open override func viewWillLayout() {
        super.viewWillLayout()
        hostingView.needsLayout = true
    }

    open override func viewDidLayout() {
        super.viewDidLayout()
        let fit = hostingView.fittingSize
        if fit.width > 0 && fit.height > 0 {
            self.preferredContentSize = fit
        }
    }
}
