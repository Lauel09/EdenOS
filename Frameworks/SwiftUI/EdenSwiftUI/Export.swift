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

// MARK: - Representable SPI Supporting Types

public struct _PlatformViewRepresentableLayoutOptions: OptionSet, Equatable, Hashable {
    public let rawValue: Int
    public init(rawValue: Int) { self.rawValue = rawValue }
}

public enum _IdentifiedViewTree {
    case empty
    case array([_IdentifiedViewTree])
}

public struct _LayoutTraits: Equatable, Sendable {
    public init() {}
}

public struct _ProposedSize: Equatable, Hashable, Sendable {
    public var width: CGFloat?
    public var height: CGFloat?

    public init(width: CGFloat? = nil, height: CGFloat? = nil) {
        self.width = width
        self.height = height
    }
}

// MARK: - NSViewRepresentable (Tier-1 AppKit Interop ABI)

public struct NSViewRepresentableContext<Representable: NSViewRepresentable> {
    public let coordinator: Representable.Coordinator
    public var transaction: Transaction
    public let environment: EnvironmentValues

    public init(
        coordinator: Representable.Coordinator,
        environment: EnvironmentValues,
        transaction: Transaction = Transaction()
    ) {
        self.coordinator = coordinator
        self.environment = environment
        self.transaction = transaction
    }
}

public protocol NSViewRepresentable: View where Body == Never {
    associatedtype NSViewType: NSView
    associatedtype Coordinator = Void
    typealias Context = NSViewRepresentableContext<Self>
    typealias LayoutOptions = _PlatformViewRepresentableLayoutOptions

    func makeNSView(context: Context) -> NSViewType
    func updateNSView(_ nsView: NSViewType, context: Context)
    static func dismantleNSView(_ nsView: NSViewType, coordinator: Coordinator)
    func makeCoordinator() -> Coordinator
    func _identifiedViewTree(in nsView: NSViewType) -> _IdentifiedViewTree
    func sizeThatFits(_ proposal: ProposedViewSize, nsView: NSViewType, context: Context) -> CGSize?
    func _overrideSizeThatFits(_ size: inout CGSize, in proposedSize: _ProposedSize, nsView: NSViewType)
    func _overrideLayoutTraits(_ layoutTraits: inout _LayoutTraits, for nsView: NSViewType)
    static func _modifyBridgedViewInputs(_ inputs: inout _ViewInputs)
    static var _invalidatesSizeOnConstraintChanges: Bool { get }
    static func _layoutOptions(_ provider: NSViewType) -> LayoutOptions
}

extension NSViewRepresentable {
    public var body: Never { fatalError("NSViewRepresentable.body should never be called") }

    public static func dismantleNSView(_ nsView: NSViewType, coordinator: Coordinator) {
        _ = nsView
        _ = coordinator
    }

    public static func _makeView(view: _GraphValue<Self>, inputs: _ViewInputs) -> _ViewOutputs {
        _ = view
        _ = inputs
        return _ViewOutputs()
    }

    public static func _makeViewList(view: _GraphValue<Self>, inputs: _ViewListInputs) -> _ViewListOutputs {
        _ = view
        _ = inputs
        return _ViewListOutputs()
    }

    public func _identifiedViewTree(in nsView: NSViewType) -> _IdentifiedViewTree {
        _ = nsView
        return .empty
    }

    public func sizeThatFits(_ proposal: ProposedViewSize, nsView: NSViewType, context: Context) -> CGSize? {
        _ = proposal
        _ = nsView
        _ = context
        return nil
    }

    public func _overrideSizeThatFits(_ size: inout CGSize, in proposedSize: _ProposedSize, nsView: NSViewType) {
        _ = size
        _ = proposedSize
        _ = nsView
    }

    public func _overrideLayoutTraits(_ layoutTraits: inout _LayoutTraits, for nsView: NSViewType) {
        _ = layoutTraits
        _ = nsView
    }

    public static func _modifyBridgedViewInputs(_ inputs: inout _ViewInputs) {
        _ = inputs
    }

    public static var _invalidatesSizeOnConstraintChanges: Bool {
        true
    }

    public static func _layoutOptions(_ provider: NSViewType) -> LayoutOptions {
        _ = provider
        return []
    }
}

extension NSViewRepresentable where Coordinator == Void {
    public func makeCoordinator() -> Void { () }
}

// MARK: - NSViewControllerRepresentable (Tier-1 AppKit Interop ABI)

public struct NSViewControllerRepresentableContext<Representable: NSViewControllerRepresentable> {
    public let coordinator: Representable.Coordinator
    public var transaction: Transaction
    public let environment: EnvironmentValues

    public init(
        coordinator: Representable.Coordinator,
        environment: EnvironmentValues,
        transaction: Transaction = Transaction()
    ) {
        self.coordinator = coordinator
        self.environment = environment
        self.transaction = transaction
    }
}

public protocol NSViewControllerRepresentable: View where Body == Never {
    associatedtype NSViewControllerType: NSViewController
    associatedtype Coordinator = Void
    typealias Context = NSViewControllerRepresentableContext<Self>
    typealias LayoutOptions = _PlatformViewRepresentableLayoutOptions

    func makeNSViewController(context: Context) -> NSViewControllerType
    func updateNSViewController(_ nsViewController: NSViewControllerType, context: Context)
    static func dismantleNSViewController(_ nsViewController: NSViewControllerType, coordinator: Coordinator)
    func makeCoordinator() -> Coordinator
    func _identifiedViewTree(in nsViewController: NSViewControllerType) -> _IdentifiedViewTree
    func sizeThatFits(_ proposal: ProposedViewSize, nsViewController: NSViewControllerType, context: Context) -> CGSize?
    static var _invalidatesSizeOnConstraintChanges: Bool { get }
    static func _layoutOptions(_ provider: NSViewControllerType) -> LayoutOptions
}

extension NSViewControllerRepresentable {
    public var body: Never { fatalError("NSViewControllerRepresentable.body should never be called") }

    public static func dismantleNSViewController(_ nsViewController: NSViewControllerType, coordinator: Coordinator) {
        _ = nsViewController
        _ = coordinator
    }

    public static func _makeView(view: _GraphValue<Self>, inputs: _ViewInputs) -> _ViewOutputs {
        _ = view
        _ = inputs
        return _ViewOutputs()
    }

    public static func _makeViewList(view: _GraphValue<Self>, inputs: _ViewListInputs) -> _ViewListOutputs {
        _ = view
        _ = inputs
        return _ViewListOutputs()
    }

    public func _identifiedViewTree(in nsViewController: NSViewControllerType) -> _IdentifiedViewTree {
        _ = nsViewController
        return .empty
    }

    public func sizeThatFits(_ proposal: ProposedViewSize, nsViewController: NSViewControllerType, context: Context) -> CGSize? {
        _ = proposal
        _ = nsViewController
        _ = context
        return nil
    }

    public static var _invalidatesSizeOnConstraintChanges: Bool {
        true
    }

    public static func _layoutOptions(_ provider: NSViewControllerType) -> LayoutOptions {
        _ = provider
        return []
    }
}

extension NSViewControllerRepresentable where Coordinator == Void {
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

// MARK: - @AppStorage (UserDefaults-Backed Property Wrapper)

@available(macOS 11.0, *)
@propertyWrapper
public struct AppStorage<Value> {
    private let getter: () -> Value
    private let setter: (Value) -> Void

    private init(getter: @escaping () -> Value, setter: @escaping (Value) -> Void) {
        self.getter = getter
        self.setter = setter
    }

    public var wrappedValue: Value {
        get { getter() }
        nonmutating set { setter(newValue) }
    }

    public var projectedValue: Binding<Value> {
        let g = getter
        let s = setter
        return Binding<Value>(get: g, set: s)
    }

    public init(wrappedValue: Value, _ key: String, store: UserDefaults? = nil) where Value == Bool {
        let defaults = store ?? .standard
        self.init(
            getter: {
                guard defaults.object(forKey: key) != nil else { return wrappedValue }
                return defaults.bool(forKey: key)
            },
            setter: { defaults.set($0, forKey: key) }
        )
    }

    public init(wrappedValue: Value, _ key: String, store: UserDefaults? = nil) where Value == Int {
        let defaults = store ?? .standard
        self.init(
            getter: {
                guard defaults.object(forKey: key) != nil else { return wrappedValue }
                return defaults.integer(forKey: key)
            },
            setter: { defaults.set($0, forKey: key) }
        )
    }

    public init(wrappedValue: Value, _ key: String, store: UserDefaults? = nil) where Value == Double {
        let defaults = store ?? .standard
        self.init(
            getter: {
                guard defaults.object(forKey: key) != nil else { return wrappedValue }
                return defaults.double(forKey: key)
            },
            setter: { defaults.set($0, forKey: key) }
        )
    }

    public init(wrappedValue: Value, _ key: String, store: UserDefaults? = nil) where Value == String {
        let defaults = store ?? .standard
        self.init(
            getter: { defaults.string(forKey: key) ?? wrappedValue },
            setter: { defaults.set($0, forKey: key) }
        )
    }

    public init(wrappedValue: Value, _ key: String, store: UserDefaults? = nil) where Value: RawRepresentable, Value.RawValue == Int {
        let defaults = store ?? .standard
        self.init(
            getter: {
                guard defaults.object(forKey: key) != nil else { return wrappedValue }
                return Value(rawValue: defaults.integer(forKey: key)) ?? wrappedValue
            },
            setter: { defaults.set($0.rawValue, forKey: key) }
        )
    }

    public init(wrappedValue: Value, _ key: String, store: UserDefaults? = nil) where Value: RawRepresentable, Value.RawValue == String {
        let defaults = store ?? .standard
        self.init(
            getter: {
                guard let raw = defaults.string(forKey: key) else { return wrappedValue }
                return Value(rawValue: raw) ?? wrappedValue
            },
            setter: { defaults.set($0.rawValue, forKey: key) }
        )
    }
}

@available(macOS 11.0, *)
extension AppStorage where Value: ExpressibleByNilLiteral {
    public init(_ key: String, store: UserDefaults? = nil) where Value == Bool? {
        let defaults = store ?? .standard
        self.init(
            getter: {
                guard defaults.object(forKey: key) != nil else { return nil }
                return defaults.bool(forKey: key)
            },
            setter: { newValue in
                if let newValue {
                    defaults.set(newValue, forKey: key)
                } else {
                    defaults.removeObject(forKey: key)
                }
            }
        )
    }

    public init(_ key: String, store: UserDefaults? = nil) where Value == Int? {
        let defaults = store ?? .standard
        self.init(
            getter: {
                guard defaults.object(forKey: key) != nil else { return nil }
                return defaults.integer(forKey: key)
            },
            setter: { newValue in
                if let newValue {
                    defaults.set(newValue, forKey: key)
                } else {
                    defaults.removeObject(forKey: key)
                }
            }
        )
    }

    public init(_ key: String, store: UserDefaults? = nil) where Value == Double? {
        let defaults = store ?? .standard
        self.init(
            getter: {
                guard defaults.object(forKey: key) != nil else { return nil }
                return defaults.double(forKey: key)
            },
            setter: { newValue in
                if let newValue {
                    defaults.set(newValue, forKey: key)
                } else {
                    defaults.removeObject(forKey: key)
                }
            }
        )
    }

    public init(_ key: String, store: UserDefaults? = nil) where Value == String? {
        let defaults = store ?? .standard
        self.init(
            getter: { defaults.string(forKey: key) },
            setter: { newValue in
                if let newValue {
                    defaults.set(newValue, forKey: key)
                } else {
                    defaults.removeObject(forKey: key)
                }
            }
        )
    }

    public init(_ key: String, store: UserDefaults? = nil) where Value == Data? {
        let defaults = store ?? .standard
        self.init(
            getter: { defaults.data(forKey: key) },
            setter: { newValue in
                if let newValue {
                    defaults.set(newValue, forKey: key)
                } else {
                    defaults.removeObject(forKey: key)
                }
            }
        )
    }
}

// MARK: - @FocusState & FocusState.Binding

@available(macOS 12.0, *)
@propertyWrapper
public struct FocusState<Value> where Value: Hashable {
    @propertyWrapper
    public struct Binding {
        private let _binding: SwiftUICore.Binding<Value>

        internal init(_binding: SwiftUICore.Binding<Value>) {
            self._binding = _binding
        }

        public var wrappedValue: Value {
            get { _binding.wrappedValue }
            nonmutating set { _binding.wrappedValue = newValue }
        }

        public var projectedValue: FocusState<Value>.Binding {
            self
        }
    }

    private let box: StateBox<Value>

    public init() where Value == Bool {
        self.box = StateBox(initialValue: false, host: nil)
    }

    public init<T>() where Value == T?, T: Hashable {
        self.box = StateBox(initialValue: nil, host: nil)
    }

    public var wrappedValue: Value {
        get { box.value }
        nonmutating set { box.value = newValue }
    }

    public var projectedValue: FocusState<Value>.Binding {
        let b = box
        return FocusState<Value>.Binding(
            _binding: SwiftUICore.Binding<Value>(
                get: { b.value },
                set: { b.value = $0 }
            )
        )
    }
}
