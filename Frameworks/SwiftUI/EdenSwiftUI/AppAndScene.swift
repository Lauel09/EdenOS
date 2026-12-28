// SPDX-License-Identifier: MPL-2.0
// AppAndScene.swift — SwiftUI Scene, WindowGroup, and App.main() AppKit bootstrap.

import Foundation
import CoreGraphics
import AppKit
import SwiftUICore

public struct _SceneInputs {
    public init() {}
}

public struct _SceneOutputs {
    public init() {}
}

public protocol Scene {
    associatedtype Body: Scene
    @SceneBuilder var body: Self.Body { get }
    nonisolated static func _makeScene(scene: _GraphValue<Self>, inputs: _SceneInputs) -> _SceneOutputs
}

extension Scene {
    nonisolated public static func _makeScene(scene: _GraphValue<Self>, inputs: _SceneInputs) -> _SceneOutputs {
        _ = scene
        _ = inputs
        return _SceneOutputs()
    }
}

extension Never: Scene {
    public typealias Body = Never
    public var body: Never { fatalError() }
}

public protocol _SceneInstaller {
    func _installWindows() -> [NSWindow]
}

/// Coordinates scene window opening across Window, Settings, MenuBarExtra and
/// OpenWindowAction without requiring a full SwiftUI scene graph runtime.
final class EdenSceneCoordinator {
    static let shared = EdenSceneCoordinator()

    private var windowOpeners: [String: (AnyHashable?) -> Void] = [:]
    private var valueOpeners: [ObjectIdentifier: (AnyHashable) -> Void] = [:]
    private var settingsOpener: (() -> Void)?
    private var retainedObjects: [AnyObject] = []

    func registerWindow(id: String, open: @escaping () -> Void) {
        windowOpeners[id] = { _ in open() }
    }

    func registerWindow(id: String, openValue: @escaping (AnyHashable?) -> Void) {
        windowOpeners[id] = openValue
    }

    func registerValueWindow<D: Hashable>(for type: D.Type, open: @escaping (D) -> Void) {
        valueOpeners[ObjectIdentifier(type)] = { any in
            if let value = any.base as? D {
                open(value)
            }
        }
    }

    func registerValueOpener(typeID: ObjectIdentifier, open: @escaping (AnyHashable) -> Void) {
        valueOpeners[typeID] = open
    }

    func openWindow(id: String) {
        openWindow(id: id, value: nil)
    }

    func openWindow(id: String, value: AnyHashable?) {
        windowOpeners[id]?(value)
    }

    func openWindow<D: Hashable>(value: D) {
        valueOpeners[ObjectIdentifier(D.self)]?(AnyHashable(value))
    }

    func registerSettings(open: @escaping () -> Void) {
        settingsOpener = open
    }

    func openSettings() {
        settingsOpener?()
    }

    func retain(_ object: AnyObject) {
        retainedObjects.append(object)
    }
}

private final class EdenWindowValueBox<D: Hashable> {
    var value: D?
    var onChange: (() -> Void)?

    var binding: Binding<D?> {
        Binding(
            get: { [weak self] in self?.value },
            set: { [weak self] newValue in
                self?.value = newValue
                self?.onChange?()
            }
        )
    }
}

public struct WindowGroup<Content: View>: Scene, _SceneInstaller {
    public typealias Body = Never
    public let title: String
    public let id: String
    public let defaultSize: CGSize
    private let _content: () -> Content
    private let _valueSetter: ((AnyHashable?) -> Void)?
    private let _valueOnChange: (((() -> Void)?) -> Void)?
    private let _valueType: ObjectIdentifier?

    public var content: () -> Content { _content }

    public init(_ title: String = "EdenOS", defaultSize: CGSize = CGSize(width: 680, height: 480), @ViewBuilder content: @escaping () -> Content) {
        self.title = title
        self.id = "main"
        self.defaultSize = defaultSize
        self._content = content
        self._valueSetter = nil
        self._valueOnChange = nil
        self._valueType = nil
    }

    public init(_ title: String = "EdenOS", id: String, defaultSize: CGSize = CGSize(width: 680, height: 480), @ViewBuilder content: @escaping () -> Content) {
        self.title = title
        self.id = id
        self.defaultSize = defaultSize
        self._content = content
        self._valueSetter = nil
        self._valueOnChange = nil
        self._valueType = nil
    }

    public init<D: Hashable>(
        _ title: String = "EdenOS",
        id: String = "main",
        for valueType: D.Type,
        defaultSize: CGSize = CGSize(width: 680, height: 480),
        @ViewBuilder content: @escaping (Binding<D?>) -> Content
    ) {
        let box = EdenWindowValueBox<D>()
        self.title = title
        self.id = id
        self.defaultSize = defaultSize
        self._content = { content(box.binding) }
        self._valueSetter = { any in
            if let any {
                if let value = any.base as? D {
                    box.value = value
                }
            } else {
                box.value = nil
            }
        }
        self._valueOnChange = { handler in
            box.onChange = handler
        }
        self._valueType = ObjectIdentifier(D.self)
    }

    public init(@ViewBuilder content: @escaping () -> Content) {
        self.init("EdenOS", defaultSize: CGSize(width: 680, height: 480), content: content)
    }

    public var body: Never { fatalError() }

    public func _installWindows() -> [NSWindow] {
        HarmonyBridge.bootstrap()
        let contentBuilder = _content
        let controller = NSHostingController(rootView: contentBuilder())
        controller.loadView()

        let style: NSWindow.StyleMask = [.titled, .closable, .miniaturizable, .resizable]
        let rect = NSRect(x: 160, y: 120, width: defaultSize.width, height: defaultSize.height)
        let window = NSWindow(contentRect: rect, styleMask: style, backing: .buffered, defer: false)
        window.title = title
        window.contentViewController = controller
        window.contentView = controller.hostingView
        controller.hostingView.frame = NSRect(origin: .zero, size: defaultSize)
        controller.hostingView.layoutSubtreeIfNeeded()
        window.isReleasedWhenClosed = false
        window.center()

        let rebuild: () -> Void = { [weak controller] in
            guard let controller else { return }
            controller.rootView = contentBuilder()
            controller.hostingView.flushGraphNow()
        }
        if let onChange = _valueOnChange {
            onChange { [weak controller] in
                guard let controller else { return }
                controller.rootView = contentBuilder()
                controller.hostingView.flushGraphNow()
            }
        }
        let valueSetter = _valueSetter
        let groupID = id
        EdenSceneCoordinator.shared.registerWindow(id: groupID) { value in
            if let value {
                valueSetter?(value)
            }
            rebuild()
            window.makeKeyAndOrderFront(nil)
            NSApp.activate(ignoringOtherApps: true)
        }
        if let valueType = _valueType {
            registerValueOpener(typeID: valueType, valueSetter: valueSetter, rebuild: rebuild, window: window)
        }
        window.makeKeyAndOrderFront(nil)
        return [window]
    }

    private func registerValueOpener(
        typeID: ObjectIdentifier,
        valueSetter: ((AnyHashable?) -> Void)?,
        rebuild: @escaping () -> Void,
        window: NSWindow
    ) {
        EdenSceneCoordinator.shared.registerValueOpener(typeID: typeID) { value in
            valueSetter?(value)
            rebuild()
            window.makeKeyAndOrderFront(nil)
            NSApp.activate(ignoringOtherApps: true)
        }
    }
}

public protocol App {
    associatedtype Body: Scene
    @SceneBuilder var body: Self.Body { get }
    init()
}

@resultBuilder
public struct SceneBuilder {
    @_alwaysEmitIntoClient
    public static func buildExpression<Content: Scene>(_ content: Content) -> Content {
        content
    }

    @available(*, unavailable, message: "Provide at least one scene")
    public static func buildBlock() -> some Scene {
        fatalError()
    }

    public static func buildBlock<Content: Scene>(_ content: Content) -> Content {
        content
    }

    @_disfavoredOverload
    @_alwaysEmitIntoClient
    public static func buildBlock<each Content: Scene>(_ content: repeat each Content) -> some Scene {
        _TupleScene((repeat each content))
    }
}

private final class EdenSwiftUIAppDelegate: NSObject, NSApplicationDelegate {
    private let installer: () -> [NSWindow]
    private var windows: [NSWindow] = []

    init(installer: @escaping () -> [NSWindow]) {
        self.installer = installer
        super.init()
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        _ = notification
        windows = installer()
        NSApp.activate(ignoringOtherApps: true)
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        _ = sender
        return true
    }
}

extension App {
    public static func main() {
        HarmonyBridge.bootstrap()
        let appInstance = Self()
        let scene = appInstance.body

        let nsApp = NSApplication.shared
        nsApp.setActivationPolicy(.regular)

        let delegate = EdenSwiftUIAppDelegate {
            if let installer = scene as? _SceneInstaller {
                return installer._installWindows()
            }
            return []
        }
        nsApp.delegate = delegate
        withExtendedLifetime(delegate) {
            nsApp.run()
        }
    }
}
