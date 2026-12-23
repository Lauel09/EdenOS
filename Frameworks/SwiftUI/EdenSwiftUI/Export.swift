// SPDX-License-Identifier: MPL-2.0
// Export.swift — Canonical SwiftUI module re-exports, Tier-1 protocols
// (ViewModifier, NSViewRepresentable, ButtonRole), and AppKit Color bridges.

@_exported import SwiftUICore
@_exported import Combine
@_exported import Observation
@_exported import CoreGraphics
import AppKit

// MARK: - AppKit Color Bridge

extension Color {
    public init(nsColor: NSColor) {
        if let rgb = nsColor.usingColorSpace(.sRGB) ?? nsColor.usingColorSpace(.deviceRGB) {
            self.init(
                red: Double(rgb.redComponent),
                green: Double(rgb.greenComponent),
                blue: Double(rgb.blueComponent),
                opacity: Double(rgb.alphaComponent)
            )
        } else {
            self.init(red: 0.5, green: 0.5, blue: 0.5, opacity: 1.0)
        }
    }

    public init(_ color: NSColor) {
        self.init(nsColor: color)
    }
}

public func nsColorFromResolved(_ rgba: ResolvedRGBA) -> NSColor {
    NSColor(srgbRed: rgba.red, green: rgba.green, blue: rgba.blue, alpha: rgba.alpha)
}

// MARK: - ButtonRole & Role-Aware Button Initializer (Tier-1 ABI)

public struct ButtonRole: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static let destructive = ButtonRole(rawValue: 1)
    public static let cancel = ButtonRole(rawValue: 2)
}

extension Button {
    public init(role: ButtonRole?, action: @escaping () -> Void, @ViewBuilder label: () -> Label) {
        _ = role
        self.init(action: action, label: label)
    }
}

// MARK: - ViewModifier Protocol & ModifiedContent (Tier-1 ABI)

public struct _ViewModifier_Content<Modifier: ViewModifier>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    fileprivate let _builder: (EnvironmentValues) -> LayoutNode

    fileprivate init(_builder: @escaping (EnvironmentValues) -> LayoutNode) {
        self._builder = _builder
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        _builder(environment)
    }
}

public protocol ViewModifier {
    associatedtype Body: View
    typealias Content = _ViewModifier_Content<Self>
    @ViewBuilder func body(content: Self.Content) -> Self.Body
}

public struct ModifiedContent<Content, Modifier> {
    public var content: Content
    public var modifier: Modifier

    public init(content: Content, modifier: Modifier) {
        self.content = content
        self.modifier = modifier
    }
}

extension ModifiedContent: View, _LayoutNodeConvertible where Content: View, Modifier: ViewModifier {
    public typealias Body = Never
    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let wrapped = _ViewModifier_Content<Modifier> { env in
            resolveViewToLayoutNode(content, environment: env)
        }
        return resolveViewToLayoutNode(modifier.body(content: wrapped), environment: environment)
    }
}

extension View {
    public func modifier<T: ViewModifier>(_ modifier: T) -> ModifiedContent<Self, T> {
        ModifiedContent(content: self, modifier: modifier)
    }
}

// MARK: - NSViewRepresentable (Tier-1 AppKit Interop ABI)

public struct NSViewRepresentableContext<Representable: NSViewRepresentable> {
    public let coordinator: Representable.Coordinator
    public let environment: EnvironmentValues

    public init(coordinator: Representable.Coordinator, environment: EnvironmentValues) {
        self.coordinator = coordinator
        self.environment = environment
    }
}

public protocol NSViewRepresentable: View where Body == Never {
    associatedtype NSViewType: NSView
    associatedtype Coordinator = Void
    typealias Context = NSViewRepresentableContext<Self>

    func makeNSView(context: Context) -> NSViewType
    func updateNSView(_ nsView: NSViewType, context: Context)
    static func dismantleNSView(_ nsView: NSViewType, coordinator: Coordinator)
    func makeCoordinator() -> Coordinator
}

extension NSViewRepresentable {
    public var body: Never { fatalError("NSViewRepresentable.body should never be called") }

    public static func dismantleNSView(_ nsView: NSViewType, coordinator: Coordinator) {
        _ = nsView
        _ = coordinator
    }
}

extension NSViewRepresentable where Coordinator == Void {
    public func makeCoordinator() -> Void { () }
}
