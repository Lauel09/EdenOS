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

private var edenMenuHandlersAssociationKey: UInt8 = 0

open class NSHostingView<Content: View>: NSView {
    public let viewGraphHost: ViewGraphHost<Content>
    private let renderer = DisplayListRenderer()
    private var latestDisplayList = DisplayList()
    private var displayLink: CADisplayLink?
    private var displayLinkDirty = false
    private var backdropEffectView: NSVisualEffectView?
    private var textInputViews: [EdenTextInputView] = []
    private var dialogOverlay: EdenDialogOverlayView?
    private var dialogSignature: String?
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
            viewGraphHost.viewDidDisappear()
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
    private var isFlushingGraph = false

    private func scheduleGraphFlush() {
        displayLinkDirty = true
        needsLayout = true
        needsDisplay = true
        if displayLink == nil && !isExecutingAction {
            if Thread.isMainThread {
                if isFlushingGraph {
                    DispatchQueue.main.async { [weak self] in
                        self?.flushGraphNow()
                    }
                } else {
                    flushGraphNow()
                }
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
        guard !isFlushingGraph else { return }
        isFlushingGraph = true
        defer { isFlushingGraph = false }
        syncCachedSize()
        let renderSize = bounds.size.width > 0 && bounds.size.height > 0 ? bounds.size : cachedIntrinsicSize
        latestDisplayList = viewGraphHost.renderDisplayList(in: renderSize)
        syncTextInputs()
        syncDialogOverlay()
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
            syncTextInputs()
            syncDialogOverlay()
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
        if dialogOverlay != nil {
            return
        }
        let pt = convert(event.locationInWindow, from: nil)
        if latestDisplayList.items.isEmpty {
            flushGraphNow()
        }
        if let menu = latestDisplayList.findMenu(at: pt) {
            if let primary = menu.primaryAction {
                runAction(primary)
            } else if let nsMenu = makeMenuItems(menu.items) {
                _ = nsMenu.popUp(positioning: nil, at: pt, in: self)
                flushGraphNow()
            }
            return
        }
        if let context = latestDisplayList.findContextMenu(at: pt),
           event.clickCount >= 2,
           let primary = context.primaryAction {
            runAction(primary)
            return
        }
        if let target = latestDisplayList.hitTestAction(at: pt) {
            runAction(target.action)
            return
        }
        super.mouseDown(with: event)
    }

    private func runAction(_ action: () -> Void) {
        isExecutingAction = true
        action()
        isExecutingAction = false
        flushGraphNow()
    }

    open override func keyDown(with event: NSEvent) {
        if handleKeyboardShortcut(event) { return }
        super.keyDown(with: event)
    }

    open override func performKeyEquivalent(with event: NSEvent) -> Bool {
        if handleKeyboardShortcut(event) { return true }
        return super.performKeyEquivalent(with: event)
    }

    private func handleKeyboardShortcut(_ event: NSEvent) -> Bool {
        if latestDisplayList.items.isEmpty {
            flushGraphNow()
        }
        guard let key = Self.shortcutCharacter(for: event),
              let shortcut = latestDisplayList.findKeyboardShortcut(
                  key: key,
                  modifiersRaw: Self.shortcutModifiers(for: event.modifierFlags)
              ) else {
            return false
        }
        runAction(shortcut.action)
        return true
    }

    private static func shortcutModifiers(for flags: NSEvent.ModifierFlags) -> Int {
        var raw = 0
        if flags.contains(.capsLock) { raw |= EventModifiers.capsLock.rawValue }
        if flags.contains(.shift) { raw |= EventModifiers.shift.rawValue }
        if flags.contains(.control) { raw |= EventModifiers.control.rawValue }
        if flags.contains(.option) { raw |= EventModifiers.option.rawValue }
        if flags.contains(.command) { raw |= EventModifiers.command.rawValue }
        if flags.contains(.numericPad) { raw |= EventModifiers.numericPad.rawValue }
        if flags.contains(.function) { raw |= EventModifiers.function.rawValue }
        return raw
    }

    private static func shortcutCharacter(for event: NSEvent) -> Character? {
        let candidates = [
            event.charactersIgnoringModifiers,
            event.characters
        ]
        for text in candidates {
            guard let text, let first = text.first else { continue }
            if first.isLetter {
                return Character(first.lowercased())
            }
            return first
        }
        return nil
    }

    open override func menu(for event: NSEvent) -> NSMenu? {
        if latestDisplayList.items.isEmpty {
            flushGraphNow()
        }
        let pt = convert(event.locationInWindow, from: nil)
        if let target = latestDisplayList.findContextMenu(at: pt),
           let menu = makeMenuItems(target.items) {
            return menu
        }
        return super.menu(for: event)
    }

    /// Builds the AppKit NSMenu backing a Menu control or context menu at `point`.
    public func buildMenu(at point: CGPoint, contextMenu: Bool = false) -> NSMenu? {
        if latestDisplayList.items.isEmpty {
            flushGraphNow()
        }
        if contextMenu {
            guard let target = latestDisplayList.findContextMenu(at: point) else { return nil }
            return makeMenuItems(target.items)
        }
        guard let target = latestDisplayList.findMenu(at: point) else { return nil }
        return makeMenuItems(target.items)
    }

    private func makeMenuItems(_ items: [MenuItemModel]) -> NSMenu? {
        var handlers: [EdenMenuActionTarget] = []
        let menu = buildMenuItems(items, handlers: &handlers)
        if !handlers.isEmpty {
            objc_setAssociatedObject(
                menu,
                &edenMenuHandlersAssociationKey,
                handlers as NSArray,
                .OBJC_ASSOCIATION_RETAIN_NONATOMIC
            )
        }
        return menu
    }

    private func buildMenuItems(
        _ items: [MenuItemModel],
        handlers: inout [EdenMenuActionTarget]
    ) -> NSMenu {
        let menu = NSMenu(title: "")
        for item in items {
            if item.isSeparator {
                menu.addItem(NSMenuItem.separator())
                continue
            }
            if let submenu = item.submenu {
                let parent = NSMenuItem(title: item.title, action: nil, keyEquivalent: "")
                parent.submenu = makeMenuItems(submenu) ?? NSMenu(title: item.title)
                menu.addItem(parent)
                continue
            }
            guard let action = item.action else {
                let disabled = NSMenuItem(title: item.title, action: nil, keyEquivalent: "")
                disabled.isEnabled = false
                menu.addItem(disabled)
                continue
            }
            let handler = EdenMenuActionTarget { [weak self] in
                guard let self else { action(); return }
                self.runAction(action)
            }
            handlers.append(handler)
            let menuItem = NSMenuItem(
                title: item.title,
                action: #selector(EdenMenuActionTarget.invoke(_:)),
                keyEquivalent: ""
            )
            menuItem.target = handler
            menu.addItem(menuItem)
        }
        return menu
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
            if case .textInput(let control, _, _, _) = item.primitive {
                return control.text
            }
            return nil
        }
    }

    /// Text views backing TextEditor/TextField controls, in display-list order.
    public var textInputTextViews: [NSTextView] {
        textInputViews
    }

    private func syncTextInputs() {
        let inputs: [(TextInputControl, Font, ResolvedRGBA, ResolvedRGBA?, CGRect)] = latestDisplayList.items.compactMap { item in
            guard case .textInput(let control, let font, let color, let background) = item.primitive else { return nil }
            return (control, font, color, background, item.frame)
        }
        while textInputViews.count > inputs.count {
            let view = textInputViews.removeLast()
            view.removeFromSuperview()
            view.onTextChange = nil
            view.onBeginEditing = nil
            view.onEndEditing = nil
            view.onCommit = nil
        }
        while textInputViews.count < inputs.count {
            let view = EdenTextInputView(frame: .zero)
            view.isEditable = true
            view.isSelectable = true
            view.allowsUndo = true
            view.isRichText = false
            view.usesFontPanel = false
            view.isVerticallyResizable = true
            view.isHorizontallyResizable = false
            view.textContainerInset = NSSize(width: 4, height: 4)
            view.isHidden = false
            addSubview(view)
            textInputViews.append(view)
        }
        for (index, input) in inputs.enumerated() {
            let (control, font, color, background, frame) = input
            let view = textInputViews[index]
            view.frame = frame
            view.isMultiline = control.isMultiline
            view.isEditable = control.isEditable
            view.isSelectable = true
            view.allowsUndo = true
            view.drawsBackground = background != nil
            if let background {
                view.backgroundColor = NSColor(
                    calibratedRed: background.red,
                    green: background.green,
                    blue: background.blue,
                    alpha: background.alpha
                )
            }
            view.textColor = NSColor(
                calibratedRed: color.red,
                green: color.green,
                blue: color.blue,
                alpha: color.alpha
            )
            view.font = HarmonyBridge.nsFont(for: font)
            view.setExternalText(control.text)
            if view.textContainer != nil {
                view.textContainer?.widthTracksTextView = true
                view.textContainer?.containerSize = NSSize(
                    width: max(0, frame.width),
                    height: control.isMultiline ? CGFloat.greatestFiniteMagnitude : max(frame.height, 1)
                )
                view.textContainer?.lineFragmentPadding = 0
            }
            view.onTextChange = { [weak self] text in
                control.text = text
                control.onTextChange(text)
                self?.viewGraphHost.markStateDirty()
            }
            view.onBeginEditing = {
                control.onEditingChanged?(true)
            }
            view.onEndEditing = {
                control.onEditingChanged?(false)
            }
            view.onCommit = {
                control.onCommit?()
            }
            view.needsDisplay = true
        }
    }
    private func syncDialogOverlay() {
        guard let dialog = latestDisplayList.dialogs.last else {
            if let overlay = dialogOverlay {
                overlay.removeFromSuperview()
                dialogOverlay = nil
                dialogSignature = nil
            }
            return
        }
        let signature = dialog.title + "\u{1F}" + dialog.message + "\u{1F}" + dialog.actions.map { $0.title }.joined(separator: "\u{1E}")
        if dialogOverlay == nil || dialogSignature != signature {
            dialogOverlay?.removeFromSuperview()
            let overlay = EdenDialogOverlayView(dialog: dialog) { [weak self] in
                self?.viewGraphHost.markStateDirty()
                self?.flushGraphNow()
            }
            addSubview(overlay)
            dialogOverlay = overlay
            dialogSignature = signature
        }
        if let overlay = dialogOverlay {
            overlay.frame = bounds
            overlay.autoresizingMask = [.width, .height]
            overlay.needsLayout = true
            overlay.needsDisplay = true
        }
    }

}

final class EdenTextUndoManager: UndoManager {
    private struct Entry {
        let undo: () -> Void
        let redo: () -> Void
    }
    private var undoEntries: [Entry] = []
    private var redoEntries: [Entry] = []

    override var canUndo: Bool { !undoEntries.isEmpty }
    override var canRedo: Bool { !redoEntries.isEmpty }

    func record(undo: @escaping () -> Void, redo: @escaping () -> Void) {
        undoEntries.append(Entry(undo: undo, redo: redo))
        redoEntries.removeAll()
    }

    override func undo() {
        guard let entry = undoEntries.popLast() else {
            super.undo()
            return
        }
        entry.undo()
        redoEntries.append(entry)
    }

    override func redo() {
        guard let entry = redoEntries.popLast() else {
            super.redo()
            return
        }
        entry.redo()
        undoEntries.append(entry)
    }

    override func removeAllActions() {
        undoEntries.removeAll()
        redoEntries.removeAll()
    }

    override func registerUndo(withTarget target: Any, selector: Selector, object anObject: Any?) {
        super.registerUndo(withTarget: target, selector: selector, object: anObject)
    }

}

final class EdenTextInputView: NSTextView {
    var isMultiline: Bool = true
    var onTextChange: ((String) -> Void)?
    var onBeginEditing: (() -> Void)?
    var onEndEditing: (() -> Void)?
    var onCommit: (() -> Void)?
    private let swiftUITextUndoManager = EdenTextUndoManager()
    private var lastKnownText = ""

    override var undoManager: UndoManager? {
        swiftUITextUndoManager
    }

    func setExternalText(_ text: String) {
        if string != text {
            lastKnownText = text
            string = text
        } else if lastKnownText.isEmpty && !text.isEmpty {
            lastKnownText = text
        } else {
            lastKnownText = text
        }
    }

    private func applyHistoryText(_ text: String) {
        let range = selectedRange
        let before = string
        if before == text { return }
        lastKnownText = text
        string = text
        onTextChange?(text)
        let length = (text as NSString).length
        let limited = NSRange(
            location: min(range.location, length),
            length: min(range.length, max(0, length - min(range.location, length)))
        )
        setSelectedRange(limited)
    }

    override func becomeFirstResponder() -> Bool {
        let ok = super.becomeFirstResponder()
        if ok {
            onBeginEditing?()
        }
        return ok
    }

    override func resignFirstResponder() -> Bool {
        let ok = super.resignFirstResponder()
        if ok {
            onEndEditing?()
        }
        return ok
    }

    override func didChangeText() {
        super.didChangeText()
        let newText = string
        let oldText = lastKnownText
        if newText != oldText {
            lastKnownText = newText
            swiftUITextUndoManager.record(
                undo: { [weak self] in self?.applyHistoryText(oldText) },
                redo: { [weak self] in self?.applyHistoryText(newText) }
            )
        }
        onTextChange?(newText)
    }

    @objc func undo(_ sender: Any?) {
        _ = sender
        swiftUITextUndoManager.undo()
    }

    @objc func redo(_ sender: Any?) {
        _ = sender
        swiftUITextUndoManager.redo()
    }

    override func insertNewline(_ sender: Any?) {
        if isMultiline {
            super.insertNewline(sender)
        } else {
            onCommit?()
            if let window {
                window.makeFirstResponder(nil)
            } else {
                _ = resignFirstResponder()
            }
        }
    }
}

final class EdenMenuActionTarget: NSObject {
    private let action: () -> Void

    init(_ action: @escaping () -> Void) {
        self.action = action
    }

    @objc func invoke(_ sender: Any?) {
        _ = sender
        action()
    }
}

final class EdenClosureButton: NSButton {
    var onClick: (() -> Void)? {
        didSet {
            if onClick != nil {
                target = self
                action = #selector(invokeOnClick(_:))
            } else {
                target = nil
                action = nil
            }
        }
    }

    @objc private func invokeOnClick(_ sender: Any?) {
        _ = sender
        onClick?()
    }
}

final class EdenDialogOverlayView: NSView {
    private let dialog: DialogModel
    private let onFlush: () -> Void
    private let titleLabel = NSTextField(frame: .zero)
    private let messageLabel = NSTextField(frame: .zero)
    private var buttons: [EdenClosureButton] = []

    init(dialog: DialogModel, onFlush: @escaping () -> Void) {
        self.dialog = dialog
        self.onFlush = onFlush
        super.init(frame: .zero)
        wantsLayer = true
        configureLabel(titleLabel, text: dialog.title, bold: true)
        configureLabel(messageLabel, text: dialog.message, bold: false)
        addSubview(titleLabel)
        addSubview(messageLabel)
        for (index, action) in dialog.actions.enumerated() {
            let button = EdenClosureButton(frame: .zero)
            button.title = action.title
            button.bezelStyle = .rounded
            button.onClick = { [weak self] in
                action.action()
                self?.onFlush()
            }
            button.tag = index
            addSubview(button)
            buttons.append(button)
        }
    }

    required init?(coder: NSCoder) {
        fatalError("init(coder:) has not been implemented")
    }

    override var isFlipped: Bool { true }

    private func configureLabel(_ label: NSTextField, text: String, bold: Bool) {
        label.isEditable = false
        label.isSelectable = false
        label.isBordered = false
        label.drawsBackground = false
        label.stringValue = text
        label.font = NSFont.systemFont(ofSize: bold ? 14 : 12, weight: bold ? .semibold : .regular)
    }

    override func mouseDown(with event: NSEvent) {
        super.mouseDown(with: event)
    }

    override func draw(_ dirtyRect: NSRect) {
        _ = dirtyRect
        guard let ctx = NSGraphicsContext.current?.cgContext else { return }
        ctx.setFillColor(CGColor(red: 0, green: 0, blue: 0, alpha: 0.25))
        ctx.fill(bounds)
        let panelWidth = min(340, max(240, bounds.width - 40))
        let buttonRowHeight: CGFloat = buttons.isEmpty ? 0 : 44
        let panelHeight = min(max(140, 86 + buttonRowHeight), max(120, bounds.height - 40))
        let panel = CGRect(
            x: bounds.midX - panelWidth * 0.5,
            y: bounds.midY - panelHeight * 0.5,
            width: panelWidth,
            height: panelHeight
        )
        ctx.setFillColor(CGColor(red: 0.98, green: 0.98, blue: 0.99, alpha: 1.0))
        ctx.fill(panel)
    }

    override func layout() {
        super.layout()
        let panelWidth = min(340, max(240, bounds.width - 40))
        let buttonRowHeight: CGFloat = buttons.isEmpty ? 0 : 44
        let panelHeight = min(max(140, 86 + buttonRowHeight), max(120, bounds.height - 40))
        let panel = CGRect(
            x: bounds.midX - panelWidth * 0.5,
            y: bounds.midY - panelHeight * 0.5,
            width: panelWidth,
            height: panelHeight
        )
        titleLabel.frame = CGRect(x: panel.minX + 20, y: panel.minY + 18, width: panel.width - 40, height: 22)
        messageLabel.frame = CGRect(x: panel.minX + 20, y: panel.minY + 44, width: panel.width - 40, height: max(20, panel.height - 44 - buttonRowHeight))
        let buttonWidth: CGFloat = 92
        let spacing: CGFloat = 8
        let totalWidth = CGFloat(buttons.count) * buttonWidth + CGFloat(max(0, buttons.count - 1)) * spacing
        var cursorX = panel.midX - totalWidth * 0.5
        let buttonY = panel.maxY - buttonRowHeight + 8
        for button in buttons {
            button.frame = CGRect(x: cursorX, y: buttonY, width: buttonWidth, height: 28)
            cursorX += buttonWidth + spacing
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
