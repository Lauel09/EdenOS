// SPDX-License-Identifier: MPL-2.0
// AppAndScene.swift — SwiftUI Scene, WindowGroup, and App.main() AppKit bootstrap.

import Foundation
import CoreGraphics
import AppKit
import SwiftUICore

public protocol Scene {
    associatedtype Body: Scene
    var body: Self.Body { get }
}

extension Never: Scene {
    public typealias Body = Never
    public var body: Never { fatalError() }
}

public protocol _SceneInstaller {
    func _installWindows() -> [NSWindow]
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
        window.center()
        window.makeKeyAndOrderFront(nil)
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
    public static func buildBlock<S: Scene>(_ scene: S) -> S { scene }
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
