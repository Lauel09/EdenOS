// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// AppABICluster18.swift — SwiftUI 14+ APIs: TextEditor, styles,
// Settings/Window/MenuBarExtra scenes, SettingsLink, OpenWindowAction,
// EnvironmentObject, and view/scene modifiers.

import SwiftUICore
import Combine
import Foundation
import CoreGraphics
import AppKit

// MARK: - ObservableObject environmentStore (SwiftUI SPI)

private struct _EdenEnvironmentObjectKey<ObjectType: ObservableObject>: EnvironmentKey, Hashable {
    static var defaultValue: ObjectType? { nil }
}

extension ObservableObject {
    public static var environmentStore: WritableKeyPath<EnvironmentValues, Self?> {
        return \EnvironmentValues[_EdenEnvironmentObjectKey<Self>()]
    }
}

extension View {
    public func environmentObject<T: ObservableObject>(_ object: T) -> some View {
        environment(T.environmentStore, object)
    }
}

// MARK: - TextEditor

public struct TextEditor: View, _LayoutNodeConvertible {
    public typealias Body = Never
    private let _text: Binding<String>

    public init(text: Binding<String>) {
        self._text = text
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let binding = _text
        let control = TextInputControl(
            text: binding.wrappedValue,
            isEditable: true,
            isMultiline: true,
            onTextChange: { binding.wrappedValue = $0 }
        )
        return .textInput(
            control,
            font: environment.font ?? .body,
            color: environment.foregroundColor ?? .primary,
            background: nil
        )
    }
}

// MARK: - EnvironmentObject

@frozen
@propertyWrapper
public struct EnvironmentObject<ObjectType: ObservableObject> {
    @frozen
    @dynamicMemberLookup
    public struct Wrapper {
        internal let root: ObjectType

        internal init(root: ObjectType) {
            self.root = root
        }

        public subscript<Subject>(dynamicMember keyPath: ReferenceWritableKeyPath<ObjectType, Subject>) -> Binding<Subject> {
            return Binding(
                get: { self.root[keyPath: keyPath] },
                set: { self.root[keyPath: keyPath] = $0 }
            )
        }
    }

    @usableFromInline
    nonisolated(unsafe) internal var _store: ObjectType?
    @usableFromInline
    internal var _seed: Int = 0

    public init() {
        self._store = nil
        self._seed = 0
    }

    public var wrappedValue: ObjectType {
        get {
            guard let store = _store else { error() }
            return store
        }
    }

    public var projectedValue: Wrapper {
        get { Wrapper(root: wrappedValue) }
    }

    @usableFromInline
    internal func error() -> Never {
        fatalError("EnvironmentObject has no injected object")
    }
}

extension EnvironmentObject: _EdenEnvironmentProperty {
    public static func _edenInjectEnvironment(environment: EnvironmentValues, into storage: UnsafeMutableRawPointer) {
        guard let value = environment[keyPath: ObjectType.environmentStore] else { return }
        storage.assumingMemoryBound(to: ObjectType?.self).pointee = value
    }
}

extension EnvironmentObject: _EdenEnvironmentObjectProperty {
    public static func _edenInjectEnvironmentObject(
        environment: EnvironmentValues,
        host: AnyViewGraphHost,
        key: String,
        into storage: UnsafeMutableRawPointer
    ) {
        let wrapper = storage.assumingMemoryBound(to: EnvironmentObject<ObjectType>.self)
        let object = environment[keyPath: ObjectType.environmentStore]
        wrapper.pointee._store = object
        host.registerEnvironmentObject(key: key, object: object) { notify in
            guard let object else { return AnyCancellable({}) }
            return object.objectWillChange.sink { _ in notify() }
        }
    }
}

// MARK: - OpenWindowAction & EnvironmentValues.openWindow

public struct OpenWindowAction {
    public init() {}

    public func callAsFunction(id: String) {
        EdenSceneCoordinator.shared.openWindow(id: id)
    }

    public func callAsFunction<D: Hashable>(id: String, value: D) {
        EdenSceneCoordinator.shared.openWindow(id: id, value: value)
    }

    public func callAsFunction<D: Hashable>(value: D) {
        EdenSceneCoordinator.shared.openWindow(value: value)
    }
}

private struct OpenWindowActionKey: EnvironmentKey {
    static let defaultValue = OpenWindowAction()
}

extension EnvironmentValues {
    public var openWindow: OpenWindowAction {
        return self[OpenWindowActionKey.self]
    }
}

// MARK: - ButtonRole / KeyEquivalent additions

extension KeyEquivalent: ExpressibleByExtendedGraphemeClusterLiteral {
    public typealias ExtendedGraphemeClusterLiteralType = Character

    public init(extendedGraphemeClusterLiteral value: Character) {
        self.init(value)
    }
}

// MARK: - Styles

public struct InsetListStyle: ListStyle {
    public init() {}
}

public struct BorderlessButtonMenuStyle: MenuStyle {
    public init() {}

    public func makeBody(configuration: Configuration) -> some View {
        _EdenMenuStyleBody(configuration: configuration, kind: .borderless)
    }
}

public struct RoundedBorderTextFieldStyle: TextFieldStyle {
    public init() {}

    public func _body(configuration: TextField<_Label>) -> some View {
        _ModifiedView(content: configuration) { content, environment in
            let node = resolveViewToLayoutNode(content, environment: environment)
            let padded = LayoutNode.padding(
                EdgeInsets(top: 4, leading: 6, bottom: 4, trailing: 6),
                node
            )
            let border = LayoutNode.shape(
                .roundedRectangle(cornerRadius: 5),
                fill: Color(storage: .semantic(.windowBackground, opacity: 1.0)),
                stroke: Color(storage: .semantic(.border, opacity: 1.0)),
                lineWidth: 1
            )
            return .background(background: border, child: padded)
        }
    }
}

// MARK: - Scenes (Settings, Window, MenuBarExtra, _TupleScene, SettingsLink)

public struct SettingsLink<Label: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    private let _label: Label

    public init(@ViewBuilder label: () -> Label) {
        self._label = label()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let labelNode = resolveViewToLayoutNode(_label, environment: environment)
        return .button(
            label: labelNode,
            style: .plain,
            action: { EdenSceneCoordinator.shared.openSettings() },
            identifier: nil
        )
    }
}

public struct Settings<Content: View>: Scene, _SceneInstaller {
    public typealias Body = Never
    private let _content: Content

    public init(@ViewBuilder content: () -> Content) {
        self._content = content()
    }

    public var body: Never { fatalError() }

    public func _installWindows() -> [NSWindow] {
        let controller = NSHostingController(rootView: _content)
        controller.loadView()
        let style: NSWindow.StyleMask = [.titled, .closable, .miniaturizable]
        let rect = NSRect(x: 0, y: 0, width: 560, height: 420)
        let window = NSWindow(contentRect: rect, styleMask: style, backing: .buffered, defer: false)
        window.title = "Settings"
        window.isReleasedWhenClosed = false
        window.contentViewController = controller
        window.contentView = controller.hostingView
        controller.hostingView.frame = NSRect(origin: .zero, size: rect.size)
        controller.hostingView.layoutSubtreeIfNeeded()
        window.center()
        EdenSceneCoordinator.shared.registerSettings {
            window.makeKeyAndOrderFront(nil)
            NSApp.activate(ignoringOtherApps: true)
        }
        EdenSceneCoordinator.shared.retain(window)
        return []
    }
}

public struct Window<Content: View>: Scene, _SceneInstaller {
    public typealias Body = Never
    private let _id: String
    private let _title: String
    private let _content: Content

    public init(
        _ titleKey: LocalizedStringKey,
        id: String,
        @ViewBuilder content: () -> Content
    ) {
        self._id = id
        self._title = titleKey.resolvedString
        self._content = content()
    }

    public init(
        _ title: String,
        id: String,
        @ViewBuilder content: () -> Content
    ) {
        self._id = id
        self._title = title
        self._content = content()
    }

    public var body: Never { fatalError() }

    public func _installWindows() -> [NSWindow] {
        let controller = NSHostingController(rootView: _content)
        controller.loadView()
        let style: NSWindow.StyleMask = [.titled, .closable, .miniaturizable, .resizable]
        let rect = NSRect(x: 140, y: 120, width: 960, height: 640)
        let window = NSWindow(contentRect: rect, styleMask: style, backing: .buffered, defer: false)
        window.title = _title
        window.isReleasedWhenClosed = false
        window.contentViewController = controller
        window.contentView = controller.hostingView
        controller.hostingView.frame = NSRect(origin: .zero, size: rect.size)
        controller.hostingView.layoutSubtreeIfNeeded()
        window.center()
        window.makeKeyAndOrderFront(nil)
        let id = _id
        EdenSceneCoordinator.shared.registerWindow(id: id) {
            window.makeKeyAndOrderFront(nil)
            NSApp.activate(ignoringOtherApps: true)
        }
        return [window]
    }
}

final class EdenPassthroughView: NSView {
    override func hitTest(_ point: NSPoint) -> NSView? {
        return nil
    }
}

final class EdenMenuBarExtraController: NSObject {
    weak var panel: NSPanel?
    weak var statusItem: NSStatusItem?

    @objc func toggle(_ sender: Any?) {
        guard let panel, let statusItem, let button = statusItem.button else { return }
        if panel.isVisible {
            panel.orderOut(nil)
            return
        }
        let buttonRect = button.convert(button.bounds, to: nil)
        if let window = button.window {
            let screenRect = window.convertToScreen(buttonRect)
            let panelSize = panel.frame.size
            var origin = CGPoint(x: screenRect.maxX - panelSize.width, y: screenRect.minY - panelSize.height - 4)
            if let screen = window.screen?.visibleFrame {
                origin.x = max(screen.minX + 4, min(origin.x, screen.maxX - panelSize.width - 4))
                if origin.y < screen.minY + 4 {
                    origin.y = screenRect.maxY + 4
                }
            }
            panel.setFrameOrigin(origin)
        }
        panel.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
    }
}

public struct MenuBarExtra<Label: View, Content: View>: Scene, _SceneInstaller {
    public typealias Body = Never
    private let _label: Label
    private let _content: Content
    private let _isInserted: Binding<Bool>?

    public init(
        @ViewBuilder content: () -> Content,
        @ViewBuilder label: () -> Label
    ) {
        self._label = label()
        self._content = content()
        self._isInserted = nil
    }

    public init(
        isInserted: Binding<Bool>,
        @ViewBuilder content: () -> Content,
        @ViewBuilder label: () -> Label
    ) {
        self._label = label()
        self._content = content()
        self._isInserted = isInserted
    }

    public var body: Never { fatalError() }

    public func _installWindows() -> [NSWindow] {
        let contentController = NSHostingController(rootView: _content)
        contentController.loadView()
        let panel = NSPanel(
            contentRect: NSRect(x: 0, y: 0, width: 360, height: 300),
            styleMask: [.titled, .closable, .nonactivatingPanel, .fullSizeContentView],
            backing: .buffered,
            defer: false
        )
        panel.titleVisibility = .hidden
        panel.titlebarAppearsTransparent = true
        panel.isFloatingPanel = true
        panel.hidesOnDeactivate = true
        panel.level = .statusBar
        panel.isReleasedWhenClosed = false
        panel.contentViewController = contentController
        panel.contentView = contentController.hostingView
        let contentSize = panel.contentRect(forFrameRect: panel.frame).size
        contentController.hostingView.frame = NSRect(origin: .zero, size: contentSize)
        contentController.hostingView.layoutSubtreeIfNeeded()

        let item = NSStatusBar.system.statusItem(withLength: NSStatusItem.variableLength)
        item.isVisible = _isInserted?.wrappedValue ?? true
        if let button = item.button {
            let labelView = NSHostingView(rootView: _label)
            labelView.frame = NSRect(x: 0, y: 0, width: 30, height: 22)
            labelView.layoutSubtreeIfNeeded()
            labelView.flushGraphNow()
            let fit = labelView.fittingSize
            let labelSize = NSSize(
                width: max(18, fit.width > 0 ? fit.width : 18),
                height: max(18, fit.height > 0 ? fit.height : 18)
            )
            labelView.frame.size = labelSize
            let container = EdenPassthroughView(frame: NSRect(origin: .zero, size: labelSize))
            container.addSubview(labelView)
            let buttonSize = button.bounds.size
            container.frame.origin = NSPoint(
                x: max(0, (buttonSize.width - labelSize.width) * 0.5),
                y: max(0, (buttonSize.height - labelSize.height) * 0.5)
            )
            container.autoresizingMask = [.minXMargin, .maxXMargin]
            button.image = nil
            button.title = ""
            button.addSubview(container)
        }

        let target = EdenMenuBarExtraController()
        target.panel = panel
        target.statusItem = item
        item.button?.target = target
        item.button?.action = #selector(EdenMenuBarExtraController.toggle(_:))
        EdenSceneCoordinator.shared.retain(target)
        EdenSceneCoordinator.shared.retain(panel)
        return []
    }
}

public struct _TupleScene<T>: Scene, _SceneInstaller {
    public typealias Body = Never
    @usableFromInline var value: T

    public init(_ value: T) {
        self.value = value
    }

    public var body: Never { fatalError() }

    public func _installWindows() -> [NSWindow] {
        if let installer = value as? _SceneInstaller {
            return installer._installWindows()
        }
        var windows: [NSWindow] = []
        for child in Mirror(reflecting: value).children {
            if let installer = child.value as? _SceneInstaller {
                windows.append(contentsOf: installer._installWindows())
            }
        }
        return windows
    }
}

// MARK: - NSApplicationDelegateAdaptor

@propertyWrapper
public struct NSApplicationDelegateAdaptor<Delegate: NSObject & NSApplicationDelegate> {
    private let _delegateType: Delegate.Type
    private let _box = Box()

    private final class Box {
        var delegate: AnyObject?
    }

    public init(_ delegateType: Delegate.Type) {
        self._delegateType = delegateType
    }

    public var wrappedValue: Delegate {
        if let existing = _box.delegate as? Delegate {
            return existing
        }
        let created = _delegateType.init()
        _box.delegate = created
        return created
    }

    public var projectedValue: Binding<Delegate> {
        let box = _box
        return Binding(
            get: { self.wrappedValue },
            set: { box.delegate = $0 }
        )
    }
}

// MARK: - View / Scene modifiers

extension Font {
    public static func system(
        _ style: Font.TextStyle,
        design: Font.Design?,
        weight: Font.Weight? = nil
    ) -> Font {
        switch style {
        case .largeTitle: return Font(size: 26, weight: weight ?? .bold, design: design ?? .default)
        case .title: return Font(size: 22, weight: weight ?? .semibold, design: design ?? .default)
        case .title2: return Font(size: 18, weight: weight ?? .semibold, design: design ?? .default)
        case .title3: return Font(size: 16, weight: weight ?? .medium, design: design ?? .default)
        case .headline: return Font(size: 14, weight: weight ?? .semibold, design: design ?? .default)
        case .subheadline: return Font(size: 13, weight: weight ?? .regular, design: design ?? .default)
        case .body: return Font(size: 13.5, weight: weight ?? .regular, design: design ?? .default)
        case .callout: return Font(size: 12.5, weight: weight ?? .regular, design: design ?? .default)
        case .footnote: return Font(size: 11.5, weight: weight ?? .regular, design: design ?? .default)
        case .caption: return Font(size: 11, weight: weight ?? .medium, design: design ?? .default)
        case .caption2: return Font(size: 10, weight: weight ?? .regular, design: design ?? .default)
        @unknown default: return Font(size: 13, weight: weight ?? .regular, design: design ?? .default)
        }
    }
}

extension Button where Label == Text {
    public init<S: StringProtocol>(
        _ title: S,
        role: ButtonRole?,
        action: @escaping () -> Void
    ) {
        self.init(role: role, action: action, label: { Text(String(title)) })
    }
}

extension TextField where Label == Text {
    public init<S: StringProtocol>(
        _ title: S,
        text: Binding<String>,
        onEditingChanged: @escaping (Bool) -> Void,
        onCommit: @escaping () -> Void
    ) {
        self.init(
            text: text,
            prompt: nil,
            label: { Text(String(title)) },
            onEditingChanged: onEditingChanged,
            onCommit: onCommit
        )
    }
}

extension View {
    public func keyboardShortcut(
        _ key: KeyEquivalent,
        modifiers: EventModifiers = .command
    ) -> some View {
        _ModifiedView(content: self) { content, env in
            let node = resolveViewToLayoutNode(content, environment: env)
            return .keyboardShortcut(key: key.character, modifiersRaw: modifiers.rawValue, node)
        }
    }

    public func confirmationDialog<S: StringProtocol, A: View, M: View>(
        _ title: S,
        isPresented: Binding<Bool>,
        titleVisibility: Visibility = .automatic,
        @ViewBuilder actions: () -> A,
        @ViewBuilder message: () -> M
    ) -> some View {
        _ = titleVisibility
        let titleString = String(title)
        let actionView = actions()
        let messageView = message()
        return _ModifiedView(content: self) { content, env in
            let contentNode = resolveViewToLayoutNode(content, environment: env)
            guard isPresented.wrappedValue else { return contentNode }
            return _edenPresentDialogNode(
                contentNode: contentNode,
                title: titleString,
                isPresented: isPresented,
                actionNode: resolveViewToLayoutNode(actionView, environment: env),
                messageNode: resolveViewToLayoutNode(messageView, environment: env)
            )
        }
    }

    public func tabItem<V: View>(
        @ViewBuilder _ label: () -> V
    ) -> some View {
        let labelView = label()
        return _ModifiedView(content: self) { content, env in
            .tabItem(
                label: resolveViewToLayoutNode(labelView, environment: env),
                resolveViewToLayoutNode(content, environment: env)
            )
        }
    }
}

public struct _DefaultSizeScene<Content: Scene>: Scene, _SceneInstaller {
    public typealias Body = Never
    private let _content: Content
    private let _width: CGFloat?
    private let _height: CGFloat?
    private let _alignment: Alignment

    public init(content: Content, width: CGFloat?, height: CGFloat?) {
        self._content = content
        self._width = width
        self._height = height
        self._alignment = .center
    }

    public init(content: Content, width: CGFloat?, height: CGFloat?, alignment: Alignment) {
        self._content = content
        self._width = width
        self._height = height
        self._alignment = alignment
    }

    public var body: Never { fatalError() }

    public func _installWindows() -> [NSWindow] {
        let windows = (self._content as? _SceneInstaller)?._installWindows() ?? []
        guard _width != nil || _height != nil else { return windows }
        let horizontal = _alignment.horizontal.fraction
        let vertical = _alignment.vertical.fraction
        for window in windows {
            let oldFrame = window.frame
            var size = window.contentRect(forFrameRect: oldFrame).size
            if let width = _width { size.width = width }
            if let height = _height { size.height = height }
            window.setContentSize(size)
            let newFrame = window.frame
            let dw = newFrame.size.width - oldFrame.size.width
            let dh = newFrame.size.height - oldFrame.size.height
            let origin = NSPoint(
                x: oldFrame.origin.x - dw * horizontal,
                y: oldFrame.origin.y - dh * (1.0 - vertical)
            )
            window.setFrameOrigin(origin)
        }
        return windows
    }
}

extension Scene {
    public func defaultSize(width: CGFloat, height: CGFloat) -> some Scene {
        _DefaultSizeScene(content: self, width: width, height: height)
    }

    public func defaultSize(_ size: CGSize) -> some Scene {
        _DefaultSizeScene(content: self, width: size.width, height: size.height)
    }

    public func defaultSize(width: CGFloat, height: CGFloat, alignment: Alignment) -> some Scene {
        _DefaultSizeScene(content: self, width: width, height: height, alignment: alignment)
    }
}

extension _ConditionalContent where TrueContent: View, FalseContent: View {
    @_silgen_name("$s7SwiftUI19_ConditionalContentVA2A4ViewRzAaDR_rlE7storageACyxq_GAC7StorageOyxq__G_tcfC")
    public init(edenStorage storage: Storage) {
        self.init(storage: storage)
    }
}
