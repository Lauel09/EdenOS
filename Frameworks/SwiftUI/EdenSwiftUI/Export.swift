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

// MARK: - Internal SwiftUI ViewModifier ABI Types

@frozen
public struct _FrameLayout: ViewModifier {
    public let width: CGFloat?
    public let height: CGFloat?
    public let alignment: Alignment

    public init(width: CGFloat? = nil, height: CGFloat? = nil, alignment: Alignment = .center) {
        self.width = width
        self.height = height
        self.alignment = alignment
    }

    public func body(content: Content) -> some View {
        content.frame(width: width, height: height, alignment: alignment)
    }
}

@frozen
public struct _PaddingLayout: ViewModifier {
    public var edges: Edge.Set
    public var insets: EdgeInsets?

    public init(edges: Edge.Set = .all, insets: EdgeInsets?) {
        self.edges = edges
        self.insets = insets
    }

    public func body(content: Content) -> some View {
        if let insets {
            content.padding(insets)
        } else {
            content.padding(edges, nil)
        }
    }
}

@frozen
public struct _ClipEffect<ClipShape: Shape>: ViewModifier {
    public var shape: ClipShape
    public var antialiased: Bool

    public init(shape: ClipShape, antialiased: Bool = true) {
        self.shape = shape
        self.antialiased = antialiased
    }

    public func body(content: Content) -> some View {
        content.clipShape(shape)
    }
}

@frozen
public struct _OverlayModifier<Overlay: View>: ViewModifier {
    public var overlay: Overlay
    public var alignment: Alignment

    public init(overlay: Overlay, alignment: Alignment = .center) {
        self.overlay = overlay
        self.alignment = alignment
    }

    public func body(content: Content) -> some View {
        content.overlay(alignment: alignment) { overlay }
    }
}

@frozen
public struct _BackgroundModifier<Background: View>: ViewModifier {
    public var background: Background
    public var alignment: Alignment

    public init(background: Background, alignment: Alignment = .center) {
        self.background = background
        self.alignment = alignment
    }

    public func body(content: Content) -> some View {
        content.background(alignment: alignment) { background }
    }
}

@frozen
public struct _BackgroundStyleModifier<Style: ShapeStyle>: ViewModifier {
    public var style: Style

    public init(style: Style) {
        self.style = style
    }

    public func body(content: Content) -> some View {
        if let color = style as? Color {
            content.background(color)
        } else {
            content
        }
    }
}

@frozen
public struct _EnvironmentKeyWritingModifier<Value>: ViewModifier {
    public var keyPath: WritableKeyPath<EnvironmentValues, Value>
    public var value: Value

    public init(keyPath: WritableKeyPath<EnvironmentValues, Value>, value: Value) {
        self.keyPath = keyPath
        self.value = value
    }

    public func body(content: Content) -> some View {
        content.environment(keyPath, value)
    }
}

// MARK: - SwiftUI-Module EnvironmentValues Extensions

public struct SymbolColorRenderingMode: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static let flat = SymbolColorRenderingMode(rawValue: 0)
    public static let gradient = SymbolColorRenderingMode(rawValue: 1)
}

private struct SymbolColorRenderingModeKey: EnvironmentKey {
    static let defaultValue: SymbolColorRenderingMode? = nil
}

extension EnvironmentValues {
    public var symbolColorRenderingMode: SymbolColorRenderingMode? {
        get { self[SymbolColorRenderingModeKey.self] }
        set { self[SymbolColorRenderingModeKey.self] = newValue }
    }
}
