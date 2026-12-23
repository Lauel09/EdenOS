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
    static func _makeView(
        modifier: _GraphValue<Self>,
        inputs: _ViewInputs,
        body: @escaping (_Graph, _ViewInputs) -> _ViewOutputs
    ) -> _ViewOutputs
    static func _makeViewList(
        modifier: _GraphValue<Self>,
        inputs: _ViewListInputs,
        body: @escaping (_Graph, _ViewListInputs) -> _ViewListOutputs
    ) -> _ViewListOutputs
    static func _viewListCount(
        inputs: _ViewListCountInputs,
        body: (_ViewListCountInputs) -> Int?
    ) -> Int?
}

extension ViewModifier {
    public static func _makeView(
        modifier: _GraphValue<Self>,
        inputs: _ViewInputs,
        body: @escaping (_Graph, _ViewInputs) -> _ViewOutputs
    ) -> _ViewOutputs {
        _ = modifier
        return body(_Graph(), inputs)
    }

    public static func _makeViewList(
        modifier: _GraphValue<Self>,
        inputs: _ViewListInputs,
        body: @escaping (_Graph, _ViewListInputs) -> _ViewListOutputs
    ) -> _ViewListOutputs {
        _ = modifier
        return body(_Graph(), inputs)
    }

    public static func _viewListCount(
        inputs: _ViewListCountInputs,
        body: (_ViewListCountInputs) -> Int?
    ) -> Int? {
        body(inputs)
    }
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

@frozen
public struct _EnvironmentKeyTransformModifier<Value>: ViewModifier {
    public var keyPath: WritableKeyPath<EnvironmentValues, Value>
    public var transform: (inout Value) -> Void

    public init(
        keyPath: WritableKeyPath<EnvironmentValues, Value>,
        transform: @escaping (inout Value) -> Void
    ) {
        self.keyPath = keyPath
        self.transform = transform
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _ScaleEffect: ViewModifier, Equatable {
    public var scale: CGSize
    public var anchor: UnitPoint

    public init(scale: CGSize, anchor: UnitPoint = .center) {
        self.scale = scale
        self.anchor = anchor
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _OpacityEffect: ViewModifier, Equatable {
    public var opacity: Double

    public init(opacity: Double) {
        self.opacity = opacity
    }

    public func body(content: Content) -> some View {
        content.opacity(opacity)
    }
}

@frozen
public struct _RotationEffect: ViewModifier, Equatable {
    public var angle: Angle
    public var anchor: UnitPoint

    public init(angle: Angle, anchor: UnitPoint = .center) {
        self.angle = angle
        self.anchor = anchor
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _FixedSizeLayout: ViewModifier {
    public var horizontal: Bool
    public var vertical: Bool

    public init(horizontal: Bool = true, vertical: Bool = true) {
        self.horizontal = horizontal
        self.vertical = vertical
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _FlexFrameLayout: ViewModifier {
    public var minWidth: CGFloat?
    public var idealWidth: CGFloat?
    public var maxWidth: CGFloat?
    public var minHeight: CGFloat?
    public var idealHeight: CGFloat?
    public var maxHeight: CGFloat?
    public var alignment: Alignment

    public init(
        minWidth: CGFloat? = nil,
        idealWidth: CGFloat? = nil,
        maxWidth: CGFloat? = nil,
        minHeight: CGFloat? = nil,
        idealHeight: CGFloat? = nil,
        maxHeight: CGFloat? = nil,
        alignment: Alignment = .center
    ) {
        self.minWidth = minWidth
        self.idealWidth = idealWidth
        self.maxWidth = maxWidth
        self.minHeight = minHeight
        self.idealHeight = idealHeight
        self.maxHeight = maxHeight
        self.alignment = alignment
    }

    public func body(content: Content) -> some View {
        content.frame(
            minWidth: minWidth,
            idealWidth: idealWidth,
            maxWidth: maxWidth,
            minHeight: minHeight,
            idealHeight: idealHeight,
            maxHeight: maxHeight,
            alignment: alignment
        )
    }
}

@frozen
public struct _SaturationEffect: ViewModifier, Equatable {
    public var amount: Double

    public init(amount: Double) {
        self.amount = amount
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _AspectRatioLayout: ViewModifier {
    public var aspectRatio: CGFloat?
    public var contentMode: ContentMode

    public init(aspectRatio: CGFloat? = nil, contentMode: ContentMode) {
        self.aspectRatio = aspectRatio
        self.contentMode = contentMode
    }

    public func body(content: Content) -> some View {
        content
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

// MARK: - DisclosureGroup, DisclosureGroupStyle & DisclosureGroupStyleConfiguration

public struct DisclosureGroupStyleConfiguration {
    public struct Label: View, _LayoutNodeConvertible {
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

    public struct Content: View, _LayoutNodeConvertible {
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

    private let _label: Label
    private let _content: Content

    public var label: Label { _label }
    public var content: Content { _content }
    @Binding public var isExpanded: Bool

    internal init(label: Label, content: Content, isExpanded: Binding<Bool>) {
        self._label = label
        self._content = content
        self._isExpanded = isExpanded
    }
}

public protocol DisclosureGroupStyle {
    associatedtype Body: View
    @ViewBuilder func makeBody(configuration: Self.Configuration) -> Self.Body
    typealias Configuration = DisclosureGroupStyleConfiguration
}

public struct AutomaticDisclosureGroupStyle: DisclosureGroupStyle {
    public init() {}

    public func makeBody(configuration: Configuration) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            configuration.label
            if configuration.isExpanded {
                configuration.content
            }
        }
    }
}

extension DisclosureGroupStyle where Self == AutomaticDisclosureGroupStyle {
    public static var automatic: AutomaticDisclosureGroupStyle {
        AutomaticDisclosureGroupStyle()
    }
}

private struct _AnyDisclosureGroupStyleKey: EnvironmentKey {
    static let defaultValue: (DisclosureGroupStyleConfiguration, EnvironmentValues) -> LayoutNode = { config, env in
        resolveViewToLayoutNode(AutomaticDisclosureGroupStyle().makeBody(configuration: config), environment: env)
    }
}

extension EnvironmentValues {
    fileprivate var _disclosureGroupStyleRenderer: (DisclosureGroupStyleConfiguration, EnvironmentValues) -> LayoutNode {
        get { self[_AnyDisclosureGroupStyleKey.self] }
        set { self[_AnyDisclosureGroupStyleKey.self] = newValue }
    }
}

public struct DisclosureGroup<Label: View, Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    private let _label: Label
    private let _content: () -> Content
    private let _isExpanded: Binding<Bool>

    public init(
        isExpanded: Binding<Bool>,
        @ViewBuilder content: @escaping () -> Content,
        @ViewBuilder label: () -> Label
    ) {
        self._isExpanded = isExpanded
        self._content = content
        self._label = label()
    }

    public init(
        @ViewBuilder content: @escaping () -> Content,
        @ViewBuilder label: () -> Label
    ) {
        let box = StateBox(initialValue: false, host: nil)
        self._isExpanded = Binding<Bool>(get: { box.value }, set: { box.value = $0 })
        self._content = content
        self._label = label()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let lbl = _label
        let cnt = _content
        let config = DisclosureGroupStyleConfiguration(
            label: DisclosureGroupStyleConfiguration.Label { env in
                resolveViewToLayoutNode(lbl, environment: env)
            },
            content: DisclosureGroupStyleConfiguration.Content { env in
                resolveViewToLayoutNode(cnt(), environment: env)
            },
            isExpanded: _isExpanded
        )
        return environment._disclosureGroupStyleRenderer(config, environment)
    }
}

extension DisclosureGroup where Label == Text {
    public init<S: StringProtocol>(
        _ label: S,
        @ViewBuilder content: @escaping () -> Content
    ) {
        self.init(content: content, label: { Text(String(label)) })
    }

    public init<S: StringProtocol>(
        _ label: S,
        isExpanded: Binding<Bool>,
        @ViewBuilder content: @escaping () -> Content
    ) {
        self.init(isExpanded: isExpanded, content: content, label: { Text(String(label)) })
    }

    public init(
        _ titleKey: LocalizedStringKey,
        @ViewBuilder content: @escaping () -> Content
    ) {
        self.init(content: content, label: { Text(titleKey) })
    }

    public init(
        _ titleKey: LocalizedStringKey,
        isExpanded: Binding<Bool>,
        @ViewBuilder content: @escaping () -> Content
    ) {
        self.init(isExpanded: isExpanded, content: content, label: { Text(titleKey) })
    }
}

extension View {
    public func disclosureGroupStyle<S: DisclosureGroupStyle>(_ style: S) -> some View {
        environment(\._disclosureGroupStyleRenderer) { config, env in
            resolveViewToLayoutNode(style.makeBody(configuration: config), environment: env)
        }
    }
}

// MARK: - LabeledContent, LabeledContentStyle & LabeledContentStyleConfiguration

public struct LabeledContentStyleConfiguration {
    public struct Label: View, _LayoutNodeConvertible {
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

    public struct Content: View, _LayoutNodeConvertible {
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

    private let _label: Label
    private let _content: Content

    public var label: Label { _label }
    public var content: Content { _content }

    internal init(label: Label, content: Content) {
        self._label = label
        self._content = content
    }
}

public protocol LabeledContentStyle {
    associatedtype Body: View
    @ViewBuilder func makeBody(configuration: Self.Configuration) -> Self.Body
    typealias Configuration = LabeledContentStyleConfiguration
}

public struct AutomaticLabeledContentStyle: LabeledContentStyle {
    public init() {}

    public func makeBody(configuration: Configuration) -> some View {
        HStack(alignment: .center, spacing: 8) {
            configuration.label
            Spacer()
            configuration.content
        }
    }
}

extension LabeledContentStyle where Self == AutomaticLabeledContentStyle {
    public static var automatic: AutomaticLabeledContentStyle {
        AutomaticLabeledContentStyle()
    }
}

private struct _AnyLabeledContentStyleKey: EnvironmentKey {
    static let defaultValue: (LabeledContentStyleConfiguration, EnvironmentValues) -> LayoutNode = { config, env in
        resolveViewToLayoutNode(AutomaticLabeledContentStyle().makeBody(configuration: config), environment: env)
    }
}

extension EnvironmentValues {
    fileprivate var _labeledContentStyleRenderer: (LabeledContentStyleConfiguration, EnvironmentValues) -> LayoutNode {
        get { self[_AnyLabeledContentStyleKey.self] }
        set { self[_AnyLabeledContentStyleKey.self] = newValue }
    }
}

public struct LabeledContent<Label, Content> {
    fileprivate let _label: Label
    fileprivate let _content: Content
}

extension LabeledContent: View, _LayoutNodeConvertible where Label: View, Content: View {
    public typealias Body = Never

    public init(
        @ViewBuilder content: () -> Content,
        @ViewBuilder label: () -> Label
    ) {
        self._content = content()
        self._label = label()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let lbl = _label
        let cnt = _content
        let config = LabeledContentStyleConfiguration(
            label: LabeledContentStyleConfiguration.Label { env in
                resolveViewToLayoutNode(lbl, environment: env)
            },
            content: LabeledContentStyleConfiguration.Content { env in
                resolveViewToLayoutNode(cnt, environment: env)
            }
        )
        return environment._labeledContentStyleRenderer(config, environment)
    }
}

extension LabeledContent where Label == Text, Content: View {
    public init(
        _ titleKey: LocalizedStringKey,
        @ViewBuilder content: () -> Content
    ) {
        self.init(content: content, label: { Text(titleKey) })
    }

    public init<S: StringProtocol>(
        _ title: S,
        @ViewBuilder content: () -> Content
    ) {
        self.init(content: content, label: { Text(String(title)) })
    }
}

extension LabeledContent where Label == Text, Content == Text {
    public init<S: StringProtocol>(
        _ titleKey: LocalizedStringKey,
        value: S
    ) {
        self.init(content: { Text(String(value)) }, label: { Text(titleKey) })
    }

    public init<S1: StringProtocol, S2: StringProtocol>(
        _ title: S1,
        value: S2
    ) {
        self.init(content: { Text(String(value)) }, label: { Text(String(title)) })
    }

    public init<F: FormatStyle>(
        _ titleKey: LocalizedStringKey,
        value: F.FormatInput,
        format: F
    ) where F.FormatInput: Equatable, F.FormatOutput == String {
        self.init(content: { Text(format.format(value)) }, label: { Text(titleKey) })
    }

    public init<S: StringProtocol, F: FormatStyle>(
        _ title: S,
        value: F.FormatInput,
        format: F
    ) where F.FormatInput: Equatable, F.FormatOutput == String {
        self.init(content: { Text(format.format(value)) }, label: { Text(String(title)) })
    }
}

extension View {
    public func labeledContentStyle<S: LabeledContentStyle>(_ style: S) -> some View {
        environment(\._labeledContentStyleRenderer) { config, env in
            resolveViewToLayoutNode(style.makeBody(configuration: config), environment: env)
        }
    }
}

// MARK: - PrimitiveButtonStyle & PrimitiveButtonStyleConfiguration

public struct PrimitiveButtonStyleConfiguration {
    public struct Label: View, _LayoutNodeConvertible {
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

    private let _role: ButtonRole?
    private let _label: Label
    private let _trigger: () -> Void

    public var role: ButtonRole? { _role }
    public var label: Label { _label }

    public func trigger() {
        _trigger()
    }

    internal init(role: ButtonRole? = nil, label: Label, trigger: @escaping () -> Void) {
        self._role = role
        self._label = label
        self._trigger = trigger
    }
}

public protocol PrimitiveButtonStyle {
    associatedtype Body: View
    @ViewBuilder func makeBody(configuration: Self.Configuration) -> Self.Body
    typealias Configuration = PrimitiveButtonStyleConfiguration
}

public struct LinkButtonStyle: PrimitiveButtonStyle {
    public init() {}

    public func makeBody(configuration: Configuration) -> some View {
        Button(action: configuration.trigger) {
            configuration.label
        }
        .foregroundColor(.accentColor)
    }
}

extension PrimitiveButtonStyle where Self == LinkButtonStyle {
    public static var link: LinkButtonStyle { LinkButtonStyle() }
}

extension PlainButtonStyle: PrimitiveButtonStyle {
    public func makeBody(configuration: Configuration) -> some View {
        Button(action: configuration.trigger) {
            configuration.label
        }
    }
}

extension PrimitiveButtonStyle where Self == PlainButtonStyle {
    public static var plain: PlainButtonStyle { PlainButtonStyle() }
}

extension BorderedButtonStyle: PrimitiveButtonStyle {
    public func makeBody(configuration: Configuration) -> some View {
        Button(action: configuration.trigger) {
            configuration.label
        }
    }
}

extension PrimitiveButtonStyle where Self == BorderedButtonStyle {
    public static var bordered: BorderedButtonStyle { BorderedButtonStyle() }
}

extension BorderlessButtonStyle: PrimitiveButtonStyle {
    public func makeBody(configuration: Configuration) -> some View {
        Button(action: configuration.trigger) {
            configuration.label
        }
    }
}

extension PrimitiveButtonStyle where Self == BorderlessButtonStyle {
    public static var borderless: BorderlessButtonStyle { BorderlessButtonStyle() }
}

extension View {
    public func buttonStyle<S: PrimitiveButtonStyle>(_ style: S) -> some View {
        if let kindStyle = style as? any ButtonStyle {
            return AnyView(environment(\.buttonStyleKind, kindStyle._styleKind))
        }
        return AnyView(self)
    }
}

// MARK: - CoordinateSpace & CoordinateSpaceProtocol

public enum CoordinateSpace: Hashable {
    case global
    case local
    case named(AnyHashable)

    public var isGlobal: Bool {
        if case .global = self { return true }
        return false
    }

    public var isLocal: Bool {
        if case .local = self { return true }
        return false
    }
}

public protocol CoordinateSpaceProtocol {
    var coordinateSpace: CoordinateSpace { get }
}

public struct LocalCoordinateSpace: CoordinateSpaceProtocol {
    public init() {}
    public var coordinateSpace: CoordinateSpace { .local }
}

extension CoordinateSpaceProtocol where Self == LocalCoordinateSpace {
    public static var local: LocalCoordinateSpace { LocalCoordinateSpace() }
}

public struct GlobalCoordinateSpace: CoordinateSpaceProtocol {
    public init() {}
    public var coordinateSpace: CoordinateSpace { .global }
}

extension CoordinateSpaceProtocol where Self == GlobalCoordinateSpace {
    public static var global: GlobalCoordinateSpace { GlobalCoordinateSpace() }
}

public struct NamedCoordinateSpace: CoordinateSpaceProtocol, Equatable {
    private let _name: AnyHashable

    internal init(_ name: AnyHashable) {
        self._name = name
    }

    public var coordinateSpace: CoordinateSpace { .named(_name) }

    public static func == (lhs: NamedCoordinateSpace, rhs: NamedCoordinateSpace) -> Bool {
        lhs._name == rhs._name
    }
}

extension CoordinateSpaceProtocol where Self == NamedCoordinateSpace {
    public static func named(_ name: some Hashable) -> NamedCoordinateSpace {
        NamedCoordinateSpace(AnyHashable(name))
    }
}

// MARK: - Gesture, GestureMask, TapGesture, DragGesture, _EndedGesture & _ChangedGesture

public struct _GestureInputs {
    public init() {}
}

public struct _GestureOutputs<Value> {
    public init() {}
}

public protocol Gesture<Value> {
    associatedtype Value
    associatedtype Body: Gesture
    var body: Self.Body { get }
    static func _makeGesture(gesture: _GraphValue<Self>, inputs: _GestureInputs) -> _GestureOutputs<Self.Value>
}

extension Never: Gesture {
    public typealias Value = Never
}

extension Gesture {
    public static func _makeGesture(gesture: _GraphValue<Self>, inputs: _GestureInputs) -> _GestureOutputs<Self.Value> {
        _ = gesture
        _ = inputs
        return _GestureOutputs()
    }
}

@frozen
public struct GestureMask: OptionSet {
    public let rawValue: UInt32

    public init(rawValue: UInt32) {
        self.rawValue = rawValue
    }

    public static let none: GestureMask = []
    public static let gesture = GestureMask(rawValue: 1 << 0)
    public static let subviews = GestureMask(rawValue: 1 << 1)
    public static let all: GestureMask = [.gesture, .subviews]
}

public struct TapGesture: Gesture {
    public typealias Value = Void
    public typealias Body = Never

    public var count: Int

    public init(count: Int = 1) {
        self.count = count
    }

    public var body: Never { fatalError() }
}

public struct DragGesture: Gesture {
    public typealias Body = Never

    public struct Value: Equatable, Sendable {
        public var time: Date
        public var location: CGPoint
        public var startLocation: CGPoint

        public var translation: CGSize {
            CGSize(width: location.x - startLocation.x, height: location.y - startLocation.y)
        }

        public var predictedEndLocation: CGPoint { location }
        public var predictedEndTranslation: CGSize { translation }

        public init(time: Date = Date(), location: CGPoint = .zero, startLocation: CGPoint = .zero) {
            self.time = time
            self.location = location
            self.startLocation = startLocation
        }
    }

    public var minimumDistance: CGFloat
    public var coordinateSpace: CoordinateSpace

    @_disfavoredOverload
    public init(minimumDistance: CGFloat = 10, coordinateSpace: CoordinateSpace = .local) {
        self.minimumDistance = minimumDistance
        self.coordinateSpace = coordinateSpace
    }

    public init<C: CoordinateSpaceProtocol>(minimumDistance: CGFloat = 10, coordinateSpace: C = .local) {
        self.minimumDistance = minimumDistance
        self.coordinateSpace = coordinateSpace.coordinateSpace
    }

    public var body: Never { fatalError() }
}

public struct _EndedGesture<Content: Gesture>: Gesture {
    public typealias Value = Content.Value
    public typealias Body = Never

    public var content: Content
    public var action: (Content.Value) -> Void

    internal init(content: Content, action: @escaping (Content.Value) -> Void) {
        self.content = content
        self.action = action
    }

    public var body: Never { fatalError() }
}

public struct _ChangedGesture<Content: Gesture>: Gesture where Content.Value: Equatable {
    public typealias Value = Content.Value
    public typealias Body = Never

    public var content: Content
    public var action: (Content.Value) -> Void

    internal init(content: Content, action: @escaping (Content.Value) -> Void) {
        self.content = content
        self.action = action
    }

    public var body: Never { fatalError() }
}

extension Gesture {
    public func onEnded(_ action: @escaping (Self.Value) -> Void) -> _EndedGesture<Self> {
        _EndedGesture(content: self, action: action)
    }
}

extension Gesture where Self.Value: Equatable {
    public func onChanged(_ action: @escaping (Self.Value) -> Void) -> _ChangedGesture<Self> {
        _ChangedGesture(content: self, action: action)
    }
}

extension View {
    public func onTapGesture(count: Int = 1, perform action: @escaping () -> Void) -> some View {
        _ = count
        return _ModifiedView(content: self) { content, env in
            .button(label: resolveViewToLayoutNode(content, environment: env), style: .plain, action: action, identifier: nil)
        }
    }

    public func simultaneousGesture<T: Gesture>(
        _ gesture: T,
        including mask: GestureMask = .all
    ) -> some View {
        _ = gesture
        _ = mask
        return self
    }
}
