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

    private var windowOpeners: [String: () -> Void] = [:]
    private var settingsOpener: (() -> Void)?
    private var retainedObjects: [AnyObject] = []

    func registerWindow(id: String, open: @escaping () -> Void) {
        windowOpeners[id] = open
    }

    func openWindow(id: String) {
        windowOpeners[id]?()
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

public struct WindowGroup<Content: View>: Scene, _SceneInstaller {
    public typealias Body = Never
    public let title: String
    public let defaultSize: CGSize
    public let content: () -> Content

    public init(_ title: String = "EdenOS", defaultSize: CGSize = CGSize(width: 680, height: 480), @ViewBuilder content: @escaping () -> Content) {
        self.title = title
        self.defaultSize = defaultSize
        self.content = content
    }

    public init(@ViewBuilder content: @escaping () -> Content) {
        self.init("EdenOS", defaultSize: CGSize(width: 680, height: 480), content: content)
    }

    public var body: Never { fatalError() }

    public func _installWindows() -> [NSWindow] {
        HarmonyBridge.bootstrap()
        let rootView = content()
        let controller = NSHostingController(rootView: rootView)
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
        window.makeKeyAndOrderFront(nil)
        EdenSceneCoordinator.shared.registerWindow(id: "main") {
            window.makeKeyAndOrderFront(nil)
            NSApp.activate(ignoringOtherApps: true)
        }
        return [window]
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
