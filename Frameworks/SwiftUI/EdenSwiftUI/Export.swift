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

extension NSColor {
    public convenience init(_ color: Color) {
        let rgba = color.resolve(in: .light)
        self.init(srgbRed: rgba.red, green: rgba.green, blue: rgba.blue, alpha: rgba.alpha)
    }
}

// MARK: - ButtonRole & Role-Aware Button Initializer (Tier-1 ABI)

public struct ButtonRole: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static let destructive = ButtonRole(rawValue: 1)
    public static let cancel = ButtonRole(rawValue: 2)
    public static var close: ButtonRole { ButtonRole(rawValue: 3) }
}

extension Button {
    public init(role: ButtonRole?, action: @escaping () -> Void, @ViewBuilder label: () -> Label) {
        _ = role
        self.init(action: action, label: label)
    }
}

// ViewModifier, _ViewModifier_Content, ModifiedContent, and View.modifier(_:)
// are defined in SwiftUICore (with @_originallyDefinedIn(module: "SwiftUI")).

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

// _FrameLayout, _PaddingLayout, _ClipEffect, _OverlayModifier, and _EnvironmentKeyTransformModifier are defined in SwiftUICore.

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
    public var ignoresSafeAreaEdges: Edge.Set

    @inlinable
    public init(style: Style, ignoresSafeAreaEdges: Edge.Set = .all) {
        self.style = style
        self.ignoresSafeAreaEdges = ignoresSafeAreaEdges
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

// _FlexFrameLayout is defined in SwiftUICore.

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
@usableFromInline
internal final class UserDefaultLocation<Value>: AnyLocation<Value>, @unchecked Sendable {
    @usableFromInline
    internal var wasRead: Bool = false
    private let getter: () -> Value
    private let setter: (Value) -> Void

    internal init(getter: @escaping () -> Value, setter: @escaping (Value) -> Void) {
        self.getter = getter
        self.setter = setter
        super.init()
    }

    @usableFromInline
    internal override func get() -> Value {
        wasRead = true
        return getter()
    }

    @usableFromInline
    internal override func set(_ value: Value, transaction: Transaction) {
        _ = transaction
        setter(value)
    }

    @usableFromInline
    internal func update() -> (Value, Bool) {
        (getter(), false)
    }

    @usableFromInline
    internal static func == (lhs: UserDefaultLocation<Value>, rhs: UserDefaultLocation<Value>) -> Bool {
        lhs === rhs
    }
}

@frozen
@available(macOS 11.0, *)
@propertyWrapper
public struct AppStorage<Value> {
    @usableFromInline
    internal var location: UserDefaultLocation<Value>

    private init(getter: @escaping () -> Value, setter: @escaping (Value) -> Void) {
        self.location = UserDefaultLocation<Value>(getter: getter, setter: setter)
    }

    public var wrappedValue: Value {
        get { location.get() }
        nonmutating set { location.set(newValue, transaction: Transaction()) }
    }

    public var projectedValue: Binding<Value> {
        Binding<Value>(transaction: Transaction(), location: location, _value: location.get())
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

@frozen
@available(macOS 12.0, *)
@propertyWrapper
public struct FocusState<Value> where Value: Hashable {
    @frozen
    @propertyWrapper
    public struct Binding {
        private var _binding: SwiftUICore.Binding<Value>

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

    @usableFromInline
    internal var value: Value
    @usableFromInline
    internal var location: AnyLocation<Value>?
    @usableFromInline
    internal var resetValue: Value

    public init() where Value == Bool {
        self.value = false
        self.location = StateBoxLocation(initialValue: false)
        self.resetValue = false
    }

    public init<T>() where Value == T?, T: Hashable {
        self.value = nil
        self.location = StateBoxLocation(initialValue: nil)
        self.resetValue = nil
    }

    public var wrappedValue: Value {
        get { location?.get() ?? value }
        nonmutating set { location?.set(newValue, transaction: Transaction()) }
    }

    public var projectedValue: FocusState<Value>.Binding {
        let loc = location ?? StateBoxLocation(initialValue: value)
        return FocusState<Value>.Binding(
            _binding: SwiftUICore.Binding<Value>(transaction: Transaction(), location: loc, _value: loc.get())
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

// MARK: - Section (View & TableRowContent)

public struct Section<Parent, Content, Footer> {
    public let header: Parent
    public let content: Content
    public let footer: Footer
    public let isExpanded: Binding<Bool>?

    internal init(isExpanded: Binding<Bool>? = nil, content: Content, header: Parent, footer: Footer) {
        self.isExpanded = isExpanded
        self.content = content
        self.header = header
        self.footer = footer
    }

    public static func create(
        isExpanded: Binding<Bool>? = nil,
        content: Content,
        header: Parent,
        footer: Footer
    ) -> Section<Parent, Content, Footer> {
        Section(isExpanded: isExpanded, content: content, header: header, footer: footer)
    }
}

extension Section: View, _LayoutNodeConvertible where Parent: View, Content: View, Footer: View {
    public typealias Body = Never
    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        var nodes: [LayoutNode] = []
        let headerNode = resolveViewToLayoutNode(header, environment: environment)
        if case .empty = headerNode {} else { nodes.append(headerNode) }
        let contentNode = resolveViewToLayoutNode(content, environment: environment)
        if case .empty = contentNode {} else { nodes.append(contentNode) }
        let footerNode = resolveViewToLayoutNode(footer, environment: environment)
        if case .empty = footerNode {} else { nodes.append(footerNode) }
        return .vstack(alignment: .leading, spacing: 6, children: nodes)
    }
}

extension Section where Parent: View, Content: View, Footer: View {
    public init(
        @ViewBuilder content: () -> Content,
        @ViewBuilder header: () -> Parent,
        @ViewBuilder footer: () -> Footer
    ) {
        self.init(content: content(), header: header(), footer: footer())
    }

    public init(header: Parent, footer: Footer, @ViewBuilder content: () -> Content) {
        self.init(content: content(), header: header, footer: footer)
    }
}

extension Section where Parent == EmptyView, Content: View, Footer: View {
    public init(@ViewBuilder content: () -> Content, @ViewBuilder footer: () -> Footer) {
        self.init(content: content(), header: EmptyView(), footer: footer())
    }

    public init(footer: Footer, @ViewBuilder content: () -> Content) {
        self.init(content: content(), header: EmptyView(), footer: footer)
    }
}

extension Section where Parent: View, Content: View, Footer == EmptyView {
    public init(@ViewBuilder content: () -> Content, @ViewBuilder header: () -> Parent) {
        self.init(content: content(), header: header(), footer: EmptyView())
    }

    public init(header: Parent, @ViewBuilder content: () -> Content) {
        self.init(content: content(), header: header, footer: EmptyView())
    }

    public init(
        isExpanded: Binding<Bool>,
        @ViewBuilder content: () -> Content,
        @ViewBuilder header: () -> Parent
    ) {
        self.init(isExpanded: isExpanded, content: content(), header: header(), footer: EmptyView())
    }
}

extension Section where Parent == EmptyView, Content: View, Footer == EmptyView {
    public init(@ViewBuilder content: () -> Content) {
        self.init(content: content(), header: EmptyView(), footer: EmptyView())
    }
}

extension Section where Parent == Text, Content: View, Footer == EmptyView {
    public init(_ titleKey: LocalizedStringKey, @ViewBuilder content: () -> Content) {
        self.init(content: content(), header: Text(titleKey), footer: EmptyView())
    }

    @_disfavoredOverload
    public init<S: StringProtocol>(_ title: S, @ViewBuilder content: () -> Content) {
        self.init(content: content(), header: Text(String(title)), footer: EmptyView())
    }

    public init(
        _ titleKey: LocalizedStringKey,
        isExpanded: Binding<Bool>,
        @ViewBuilder content: () -> Content
    ) {
        self.init(isExpanded: isExpanded, content: content(), header: Text(titleKey), footer: EmptyView())
    }

    @_disfavoredOverload
    public init<S: StringProtocol>(
        _ title: S,
        isExpanded: Binding<Bool>,
        @ViewBuilder content: () -> Content
    ) {
        self.init(isExpanded: isExpanded, content: content(), header: Text(String(title)), footer: EmptyView())
    }
}

// MARK: - List, ListStyle, PlainListStyle & BorderedListStyle

public struct _ListValue<Style: ListStyle, SelectionValue: Hashable> {
    public init() {}
}

public protocol ListStyle {
    static func _makeView<SelectionValue: Hashable>(
        value: _GraphValue<_ListValue<Self, SelectionValue>>,
        inputs: _ViewInputs
    ) -> _ViewOutputs
    static func _makeViewList<SelectionValue: Hashable>(
        value: _GraphValue<_ListValue<Self, SelectionValue>>,
        inputs: _ViewListInputs
    ) -> _ViewListOutputs
}

extension ListStyle {
    public static func _makeView<SelectionValue: Hashable>(
        value: _GraphValue<_ListValue<Self, SelectionValue>>,
        inputs: _ViewInputs
    ) -> _ViewOutputs {
        _ = value
        _ = inputs
        return _ViewOutputs()
    }

    public static func _makeViewList<SelectionValue: Hashable>(
        value: _GraphValue<_ListValue<Self, SelectionValue>>,
        inputs: _ViewListInputs
    ) -> _ViewListOutputs {
        _ = value
        _ = inputs
        return _ViewListOutputs()
    }
}

public struct PlainListStyle: ListStyle {
    public init() {}
}

extension ListStyle where Self == PlainListStyle {
    public static var plain: PlainListStyle { PlainListStyle() }
}

public struct BorderedListStyle: ListStyle {
    public let alternatesRowBackgrounds: Bool

    public init() {
        self.alternatesRowBackgrounds = false
    }

    public init(alternatesRowBackgrounds: Bool) {
        self.alternatesRowBackgrounds = alternatesRowBackgrounds
    }
}

extension ListStyle where Self == BorderedListStyle {
    public static var bordered: BorderedListStyle { BorderedListStyle() }
    public static func bordered(alternatesRowBackgrounds: Bool) -> BorderedListStyle {
        BorderedListStyle(alternatesRowBackgrounds: alternatesRowBackgrounds)
    }
}

public struct List<SelectionValue: Hashable, Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let content: Content
    private let _selectionProvider: () -> Set<SelectionValue>

    public init(selection: Binding<Set<SelectionValue>>?, @ViewBuilder content: () -> Content) {
        self._selectionProvider = { selection?.wrappedValue ?? [] }
        self.content = content()
    }

    public init(selection: Binding<SelectionValue?>?, @ViewBuilder content: () -> Content) {
        self._selectionProvider = {
            guard let value = selection?.wrappedValue else { return [] }
            return [value]
        }
        self.content = content()
    }

    @_disfavoredOverload
    public init(selection: Binding<SelectionValue>, @ViewBuilder content: () -> Content) {
        self._selectionProvider = { [selection.wrappedValue] }
        self.content = content()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        var next = environment
        next._edenSelectionSet = Set(_selectionProvider().map { AnyHashable($0) })
        let resolved = resolveViewToLayoutNode(content, environment: next)
        let rows: LayoutNode
        if case .group(let children) = resolved {
            rows = .vstack(alignment: .leading, spacing: 0, children: children)
        } else {
            rows = resolved
        }
        return .padding(EdgeInsets(top: 0, leading: 10, bottom: 0, trailing: 10), rows)
    }
}

extension List where SelectionValue == Never {
    public init(@ViewBuilder content: () -> Content) {
        self._selectionProvider = { [] }
        self.content = content()
    }
}

/// Internal hook used by `.contextMenu(forSelectionType:menu:primaryAction:)`
/// so selection-aware menus receive the list's live selection.
protocol _EdenSelectionContextMenuHost {
    func _edenSelectionMenuNode(
        environment: EnvironmentValues,
        items: @escaping (Set<AnyHashable>) -> [MenuItemModel],
        primaryAction: ((Set<AnyHashable>) -> Void)?
    ) -> LayoutNode
}

extension List: _EdenSelectionContextMenuHost {
    func _edenSelectionMenuNode(
        environment: EnvironmentValues,
        items: @escaping (Set<AnyHashable>) -> [MenuItemModel],
        primaryAction: ((Set<AnyHashable>) -> Void)?
    ) -> LayoutNode {
        let selected = Set(_selectionProvider().map { AnyHashable($0) })
        let contentNode = resolveViewToLayoutNode(content, environment: environment)
        let menuItems = items(selected)
        let primary: (() -> Void)? = primaryAction.map { handler in
            { handler(selected) }
        }
        return .contextMenu(items: menuItems, primaryAction: primary, contentNode)
    }
}

extension View {
    public func listStyle<S: ListStyle>(_ style: S) -> some View {
        _ = style
        return self
    }
}

// MARK: - ForEach.create ABI

extension ForEach where Data.Element: Identifiable, ID == Data.Element.ID {
    public static func create(
        _ data: Data,
        @ViewBuilder content: @escaping (Data.Element) -> Content
    ) -> ForEach<Data, ID, Content> {
        ForEach(_data: data, id: \.id, content: content)
    }
}

extension ForEach {
    public static func create(
        _ data: Data,
        id: KeyPath<Data.Element, ID>,
        @ViewBuilder content: @escaping (Data.Element) -> Content
    ) -> ForEach<Data, ID, Content> {
        ForEach(_data: data, id: id, content: content)
    }
}

// MARK: - TextField, TextFieldStyle & PlainTextFieldStyle

public struct _TextFieldStyleLabel: View, _LayoutNodeConvertible {
    public typealias Body = Never
    fileprivate let _builder: (EnvironmentValues) -> LayoutNode

    public init(_builder: @escaping (EnvironmentValues) -> LayoutNode) {
        self._builder = _builder
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        _builder(environment)
    }
}

public protocol TextFieldStyle {
    associatedtype _Body: View
    @ViewBuilder func _body(configuration: TextField<Self._Label>) -> Self._Body
    typealias _Label = _TextFieldStyleLabel
}

public struct PlainTextFieldStyle: TextFieldStyle {
    public init() {}

    public func _body(configuration: TextField<PlainTextFieldStyle._Label>) -> some View {
        configuration
    }
}

extension TextFieldStyle where Self == PlainTextFieldStyle {
    public static var plain: PlainTextFieldStyle { PlainTextFieldStyle() }
}

public struct TextField<Label: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let label: Label
    public let prompt: Text?
    public let axis: Axis
    private let _textBinding: Binding<String>
    private let _onEditingChanged: ((Bool) -> Void)?
    private let _onCommit: (() -> Void)?

    public init(
        text: Binding<String>,
        prompt: Text? = nil,
        axis: Axis,
        @ViewBuilder label: () -> Label
    ) {
        self._textBinding = text
        self.prompt = prompt
        self.axis = axis
        self._onEditingChanged = nil
        self._onCommit = nil
        self.label = label()
    }

    public init(
        text: Binding<String>,
        prompt: Text? = nil,
        @ViewBuilder label: () -> Label
    ) {
        self._textBinding = text
        self.prompt = prompt
        self.axis = .horizontal
        self._onEditingChanged = nil
        self._onCommit = nil
        self.label = label()
    }

    internal init(
        text: Binding<String>,
        prompt: Text? = nil,
        axis: Axis = .horizontal,
        @ViewBuilder label: () -> Label,
        onEditingChanged: ((Bool) -> Void)?,
        onCommit: (() -> Void)?
    ) {
        self._textBinding = text
        self.prompt = prompt
        self.axis = axis
        self._onEditingChanged = onEditingChanged
        self._onCommit = onCommit
        self.label = label()
    }

    public init<F: ParseableFormatStyle>(
        value: Binding<F.FormatInput>,
        format: F,
        prompt: Text? = nil,
        @ViewBuilder label: () -> Label
    ) where F.FormatOutput == String {
        self._textBinding = Binding<String>(
            get: { format.format(value.wrappedValue) },
            set: { str in
                if let parsed = try? format.parseStrategy.parse(str) {
                    value.wrappedValue = parsed
                }
            }
        )
        self.prompt = prompt
        self.axis = .horizontal
        self._onEditingChanged = nil
        self._onCommit = nil
        self.label = label()
    }

    public init<F: ParseableFormatStyle>(
        value: Binding<F.FormatInput?>,
        format: F,
        prompt: Text? = nil,
        @ViewBuilder label: () -> Label
    ) where F.FormatOutput == String {
        self._textBinding = Binding<String>(
            get: { value.wrappedValue.map { format.format($0) } ?? "" },
            set: { str in
                if str.isEmpty {
                    value.wrappedValue = nil
                } else if let parsed = try? format.parseStrategy.parse(str) {
                    value.wrappedValue = parsed
                }
            }
        )
        self.prompt = prompt
        self.axis = .horizontal
        self._onEditingChanged = nil
        self._onCommit = nil
        self.label = label()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let binding = _textBinding
        let control = TextInputControl(
            text: binding.wrappedValue,
            isEditable: true,
            isMultiline: axis == .vertical,
            onTextChange: { binding.wrappedValue = $0 },
            onEditingChanged: _onEditingChanged,
            onCommit: _onCommit
        )
        return .textInput(
            control,
            font: environment.font ?? .body,
            color: environment.foregroundColor ?? .primary,
            background: nil
        )
    }
}

extension TextField where Label == Text {
    public init(_ titleKey: LocalizedStringKey, text: Binding<String>) {
        self.init(text: text, prompt: nil, label: { Text(titleKey) })
    }

    public init(_ titleKey: LocalizedStringKey, text: Binding<String>, prompt: Text?) {
        self.init(text: text, prompt: prompt, label: { Text(titleKey) })
    }

    public init(_ titleKey: LocalizedStringKey, text: Binding<String>, axis: Axis) {
        self.init(text: text, prompt: nil, axis: axis, label: { Text(titleKey) })
    }

    public init(_ titleKey: LocalizedStringKey, text: Binding<String>, prompt: Text?, axis: Axis) {
        self.init(text: text, prompt: prompt, axis: axis, label: { Text(titleKey) })
    }


    @_disfavoredOverload
    public init<S: StringProtocol>(_ title: S, text: Binding<String>) {
        self.init(text: text, prompt: nil, label: { Text(String(title)) })
    }

    @_disfavoredOverload
    public init<S: StringProtocol>(_ title: S, text: Binding<String>, prompt: Text?) {
        self.init(text: text, prompt: prompt, label: { Text(String(title)) })
    }

    @_disfavoredOverload
    public init<S: StringProtocol>(_ title: S, text: Binding<String>, axis: Axis) {
        self.init(text: text, prompt: nil, axis: axis, label: { Text(String(title)) })
    }

    @_disfavoredOverload
    public init<S: StringProtocol>(_ title: S, text: Binding<String>, prompt: Text?, axis: Axis) {
        self.init(text: text, prompt: prompt, axis: axis, label: { Text(String(title)) })
    }
}

extension View {
    public func textFieldStyle<S: TextFieldStyle>(_ style: S) -> some View {
        _ = style
        return self
    }
}

// MARK: - Table, TableColumn, TableRow & TableStyle ABI

public struct _TableColumnInputs {
    public init() {}
}

public struct _TableColumnOutputs {
    public init() {}
}

public struct _TableRowInputs {
    public init() {}
}

public struct _TableRowOutputs {
    public init() {}
}

public protocol TableColumnContent<TableRowValue, TableColumnSortComparator> {
    associatedtype TableRowValue: Identifiable = Self.TableColumnBody.TableRowValue
    associatedtype TableColumnSortComparator: SortComparator = Self.TableColumnBody.TableColumnSortComparator
    associatedtype TableColumnBody: TableColumnContent
    var tableColumnBody: Self.TableColumnBody { get }
    static func _makeContent(content: _GraphValue<Self>, inputs: _TableColumnInputs) -> _TableColumnOutputs
    static func _tableColumnCount(inputs: _TableColumnInputs) -> Int?
}

extension TableColumnContent {
    public static func _makeContent(content: _GraphValue<Self>, inputs: _TableColumnInputs) -> _TableColumnOutputs {
        _ = content
        _ = inputs
        return _TableColumnOutputs()
    }

    public static func _tableColumnCount(inputs: _TableColumnInputs) -> Int? {
        _ = inputs
        return nil
    }
}

extension TableColumnContent where TableColumnBody == Never {
    public var tableColumnBody: Never {
        fatalError("TableColumnContent.tableColumnBody should never be called")
    }
}

extension Never: TableColumnContent {
    public typealias TableRowValue = Never
    public typealias TableColumnSortComparator = Never
    public typealias TableColumnBody = Never
    public var tableColumnBody: Never { fatalError() }
}

public struct TableColumnAlignment: Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static var automatic: TableColumnAlignment { TableColumnAlignment(rawValue: 0) }
    public static var leading: TableColumnAlignment { TableColumnAlignment(rawValue: 1) }
    public static var center: TableColumnAlignment { TableColumnAlignment(rawValue: 2) }
    public static var trailing: TableColumnAlignment { TableColumnAlignment(rawValue: 3) }
    public static var numeric: TableColumnAlignment { TableColumnAlignment(rawValue: 4) }
}

public struct _AlignedTableColumnContent<Base: TableColumnContent>: TableColumnContent {
    public typealias TableRowValue = Base.TableRowValue
    public typealias TableColumnSortComparator = Base.TableColumnSortComparator
    public typealias TableColumnBody = Never

    public let base: Base
    public let alignment: TableColumnAlignment

    internal init(base: Base, alignment: TableColumnAlignment) {
        self.base = base
        self.alignment = alignment
    }
}

extension TableColumnContent {
    public func alignment(_ alignment: TableColumnAlignment) -> some TableColumnContent<Self.TableRowValue, Self.TableColumnSortComparator> {
        _AlignedTableColumnContent(base: self, alignment: alignment)
    }
}

@frozen
public struct TupleTableColumnContent<RowValue: Identifiable, Sort: SortComparator, T>: TableColumnContent {
    public typealias TableRowValue = RowValue
    public typealias TableColumnSortComparator = Sort
    public typealias TableColumnBody = Never

    public var value: T

    public init(_ value: T, valueType: RowValue.Type = RowValue.self, sortType: Sort.Type = Sort.self) {
        _ = valueType
        _ = sortType
        self.value = value
    }
}

public struct TableColumn<RowValue: Identifiable, Sort: SortComparator, Content: View, Label: View>: TableColumnContent {
    public typealias TableRowValue = RowValue
    public typealias TableColumnSortComparator = Sort
    public typealias TableColumnBody = Never

    public let label: Label
    public let content: (RowValue) -> Content
    public var minWidth: CGFloat?
    public var idealWidth: CGFloat?
    public var maxWidth: CGFloat?

    internal init(
        label: Label,
        content: @escaping (RowValue) -> Content,
        minWidth: CGFloat? = nil,
        idealWidth: CGFloat? = nil,
        maxWidth: CGFloat? = nil
    ) {
        self.label = label
        self.content = content
        self.minWidth = minWidth
        self.idealWidth = idealWidth
        self.maxWidth = maxWidth
    }

    public func width(_ width: CGFloat? = nil) -> TableColumn<RowValue, Sort, Content, Label> {
        var copy = self
        copy.minWidth = width
        copy.idealWidth = width
        copy.maxWidth = width
        return copy
    }

    public func width(
        min: CGFloat? = nil,
        ideal: CGFloat? = nil,
        max: CGFloat? = nil
    ) -> TableColumn<RowValue, Sort, Content, Label> {
        var copy = self
        copy.minWidth = min
        copy.idealWidth = ideal
        copy.maxWidth = max
        return copy
    }
}

extension TableColumn where RowValue == Sort.Compared, Label == Text {
    public init(
        _ text: Text,
        sortUsing comparator: Sort,
        @ViewBuilder content: @escaping (RowValue) -> Content
    ) {
        _ = comparator
        self.init(label: text, content: content)
    }

    public init(
        _ titleKey: LocalizedStringKey,
        sortUsing comparator: Sort,
        @ViewBuilder content: @escaping (RowValue) -> Content
    ) {
        self.init(Text(titleKey), sortUsing: comparator, content: content)
    }

    @_disfavoredOverload
    public init<S: StringProtocol>(
        _ title: S,
        sortUsing comparator: Sort,
        @ViewBuilder content: @escaping (RowValue) -> Content
    ) {
        self.init(Text(String(title)), sortUsing: comparator, content: content)
    }
}

extension TableColumn where Sort == Never, Label == Text {
    public init(
        _ text: Text,
        @ViewBuilder content: @escaping (RowValue) -> Content
    ) {
        self.init(label: text, content: content)
    }

    public init(
        _ titleKey: LocalizedStringKey,
        @ViewBuilder content: @escaping (RowValue) -> Content
    ) {
        self.init(Text(titleKey), content: content)
    }

    @_disfavoredOverload
    public init<S: StringProtocol>(
        _ title: S,
        @ViewBuilder content: @escaping (RowValue) -> Content
    ) {
        self.init(Text(String(title)), content: content)
    }

    public init(_ text: Text, value: KeyPath<RowValue, String>) where Content == Text {
        self.init(label: text, content: { row in Text(row[keyPath: value]) })
    }

    public init(_ titleKey: LocalizedStringKey, value: KeyPath<RowValue, String>) where Content == Text {
        self.init(Text(titleKey), value: value)
    }

    @_disfavoredOverload
    public init<S: StringProtocol>(_ title: S, value: KeyPath<RowValue, String>) where Content == Text {
        self.init(Text(String(title)), value: value)
    }
}


@resultBuilder
public struct TableColumnBuilder<RowValue: Identifiable, Sort: SortComparator> {
    public static func buildExpression<Content: View, Label: View>(
        _ column: TableColumn<RowValue, Sort, Content, Label>
    ) -> TableColumn<RowValue, Sort, Content, Label> {
        column
    }

    @_disfavoredOverload
    public static func buildExpression<Content: View, Label: View>(
        _ column: TableColumn<RowValue, Never, Content, Label>
    ) -> TableColumn<RowValue, Never, Content, Label> {
        column
    }

    public static func buildExpression<Column: TableColumnContent>(
        _ column: Column
    ) -> Column where RowValue == Column.TableRowValue, Sort == Column.TableColumnSortComparator {
        column
    }

    @_disfavoredOverload
    public static func buildExpression<Column: TableColumnContent>(
        _ column: Column
    ) -> Column where RowValue == Column.TableRowValue, Column.TableColumnSortComparator == Never {
        column
    }

    public static func buildBlock<Column: TableColumnContent>(
        _ column: Column
    ) -> Column where RowValue == Column.TableRowValue, Sort == Column.TableColumnSortComparator {
        column
    }

    @_disfavoredOverload
    public static func buildBlock<Column: TableColumnContent>(
        _ column: Column
    ) -> Column where RowValue == Column.TableRowValue, Column.TableColumnSortComparator == Never {
        column
    }

    public static func buildBlock<C0: TableColumnContent, C1: TableColumnContent>(
        _ c0: C0,
        _ c1: C1
    ) -> TupleTableColumnContent<RowValue, Sort, (C0, C1)>
    where C0.TableRowValue == RowValue, C1.TableRowValue == RowValue {
        TupleTableColumnContent((c0, c1))
    }

    public static func buildBlock<C0: TableColumnContent, C1: TableColumnContent, C2: TableColumnContent>(
        _ c0: C0,
        _ c1: C1,
        _ c2: C2
    ) -> TupleTableColumnContent<RowValue, Sort, (C0, C1, C2)>
    where C0.TableRowValue == RowValue, C1.TableRowValue == RowValue, C2.TableRowValue == RowValue {
        TupleTableColumnContent((c0, c1, c2))
    }

    public static func buildBlock<C0: TableColumnContent, C1: TableColumnContent, C2: TableColumnContent, C3: TableColumnContent>(
        _ c0: C0,
        _ c1: C1,
        _ c2: C2,
        _ c3: C3
    ) -> TupleTableColumnContent<RowValue, Sort, (C0, C1, C2, C3)>
    where C0.TableRowValue == RowValue, C1.TableRowValue == RowValue, C2.TableRowValue == RowValue, C3.TableRowValue == RowValue {
        TupleTableColumnContent((c0, c1, c2, c3))
    }
}

public protocol TableRowContent<TableRowValue> {
    associatedtype TableRowValue: Identifiable = Self.TableRowBody.TableRowValue
    associatedtype TableRowBody: TableRowContent
    var tableRowBody: Self.TableRowBody { get }
    static func _makeRows(content: _GraphValue<Self>, inputs: _TableRowInputs) -> _TableRowOutputs
    static func _tableRowCount(inputs: _TableRowInputs) -> Int?
    static func _containsOutlineSymbol(inputs: _TableRowInputs) -> Bool
}

extension TableRowContent {
    public static func _makeRows(content: _GraphValue<Self>, inputs: _TableRowInputs) -> _TableRowOutputs {
        _ = content
        _ = inputs
        return _TableRowOutputs()
    }

    public static func _tableRowCount(inputs: _TableRowInputs) -> Int? {
        _ = inputs
        return nil
    }

    public static func _containsOutlineSymbol(inputs: _TableRowInputs) -> Bool {
        _ = inputs
        return false
    }
}

extension TableRowContent where TableRowBody == Never {
    public var tableRowBody: Never {
        fatalError("TableRowContent.tableRowBody should never be called")
    }
}

extension Never: TableRowContent {
    public typealias TableRowBody = Never
    public var tableRowBody: Never { fatalError() }
}

public protocol DynamicTableRowContent: TableRowContent {
    associatedtype Data: Collection
    var data: Self.Data { get }
}

public struct TableRow<Value: Identifiable>: TableRowContent {
    public typealias TableRowValue = Value
    public typealias TableRowBody = Never

    public let value: Value

    public init(_ value: Value) {
        self.value = value
    }
}

public struct EmptyTableRowContent<Value: Identifiable>: TableRowContent {
    public typealias TableRowValue = Value
    public typealias TableRowBody = Never

    public init() {}
}

public struct TableHeaderRowContent<Value: Identifiable, Content: View>: TableRowContent {
    public typealias TableRowValue = Value
    public typealias TableRowBody = Never

    public let content: Content

    public init(_ content: Content) {
        self.content = content
    }
}

public struct TableForEachContent<Data: RandomAccessCollection>: TableRowContent where Data.Element: Identifiable {
    public typealias TableRowValue = Data.Element
    public typealias TableRowBody = Never

    public let data: Data

    public init(_ data: Data) {
        self.data = data
    }
}

extension ForEach: TableRowContent where Content: TableRowContent {
    public typealias TableRowValue = Content.TableRowValue
    public typealias TableRowBody = Never

    public init<V>(
        _ data: Data,
        id: KeyPath<Data.Element, ID>,
        @TableRowBuilder<V> content: @escaping (Data.Element) -> Content
    ) where V == Content.TableRowValue {
        self.init(_data: data, id: id, content: content)
    }

    public init<V>(
        _ data: Data,
        @TableRowBuilder<V> content: @escaping (Data.Element) -> Content
    ) where ID == Data.Element.ID, V == Content.TableRowValue, Data.Element: Identifiable {
        self.init(_data: data, id: \.id, content: content)
    }

    public init(_ data: Data) where ID == Data.Element.ID, Content == TableRow<Data.Element>, Data.Element: Identifiable {
        self.init(_data: data, id: \.id, content: { TableRow($0) })
    }
}

extension ForEach: DynamicTableRowContent where Content: TableRowContent {}

extension Section: TableRowContent where Parent: TableRowContent, Content: TableRowContent, Footer: TableRowContent {
    public typealias TableRowValue = Content.TableRowValue
    public typealias TableRowBody = Never

    public init<V, H: View>(
        @TableRowBuilder<V> content: () -> Content,
        @ViewBuilder header: () -> H
    ) where Parent == TableHeaderRowContent<V, H>, Footer == EmptyTableRowContent<V>, V == Content.TableRowValue {
        self.init(
            content: content(),
            header: TableHeaderRowContent<V, H>(header()),
            footer: EmptyTableRowContent<V>()
        )
    }

    public init<V>(
        _ titleKey: LocalizedStringKey,
        @TableRowBuilder<V> content: () -> Content
    ) where Parent == TableHeaderRowContent<V, Text>, Footer == EmptyTableRowContent<V>, V == Content.TableRowValue {
        self.init(content: content, header: { Text(titleKey) })
    }

    @_disfavoredOverload
    public init<V, S: StringProtocol>(
        _ title: S,
        @TableRowBuilder<V> content: () -> Content
    ) where Parent == TableHeaderRowContent<V, Text>, Footer == EmptyTableRowContent<V>, V == Content.TableRowValue {
        self.init(content: content, header: { Text(String(title)) })
    }

    public init<V>(
        @TableRowBuilder<V> content: () -> Content
    ) where Parent == EmptyTableRowContent<V>, Footer == EmptyTableRowContent<V>, V == Content.TableRowValue {
        self.init(
            content: content(),
            header: EmptyTableRowContent<V>(),
            footer: EmptyTableRowContent<V>()
        )
    }
}

@resultBuilder
public struct TableRowBuilder<Value: Identifiable> {
    public static func buildExpression<Content: TableRowContent>(
        _ content: Content
    ) -> Content where Content.TableRowValue == Value {
        content
    }

    public static func buildBlock() -> EmptyTableRowContent<Value> {
        EmptyTableRowContent<Value>()
    }

    public static func buildBlock<Content: TableRowContent>(
        _ content: Content
    ) -> Content where Content.TableRowValue == Value {
        content
    }
}

public struct Table<Value, Rows: TableRowContent, Columns: TableColumnContent>: View, _LayoutNodeConvertible
where Value == Rows.TableRowValue, Rows.TableRowValue == Columns.TableRowValue {
    public typealias Body = Never

    public let rows: Rows
    public let columns: Columns
    private var _edenSelectionProvider: () -> Set<AnyHashable> = { [] }
    private var _edenSelectionSetter: ((Set<AnyHashable>) -> Void)? = nil

    public init(
        @TableColumnBuilder<Value, Never> columns: () -> Columns,
        @TableRowBuilder<Value> rows: () -> Rows
    ) {
        self.columns = columns()
        self.rows = rows()
    }

    public init(
        of valueType: Value.Type,
        @TableColumnBuilder<Value, Never> columns: () -> Columns,
        @TableRowBuilder<Value> rows: () -> Rows
    ) {
        _ = valueType
        self.columns = columns()
        self.rows = rows()
    }

    public init(
        selection: Binding<Value.ID?>,
        @TableColumnBuilder<Value, Never> columns: () -> Columns,
        @TableRowBuilder<Value> rows: () -> Rows
    ) {
        let binding = selection
        self._edenSelectionProvider = {
            guard let id = binding.wrappedValue else { return [] }
            return [AnyHashable(id)]
        }
        self._edenSelectionSetter = { selected in
            if let first = selected.first, let id = first.base as? Value.ID {
                binding.wrappedValue = id
            } else {
                binding.wrappedValue = nil
            }
        }
        self.columns = columns()
        self.rows = rows()
    }

    public init(
        of valueType: Value.Type,
        selection: Binding<Value.ID?>,
        @TableColumnBuilder<Value, Never> columns: () -> Columns,
        @TableRowBuilder<Value> rows: () -> Rows
    ) {
        _ = valueType
        self.init(selection: selection, columns: columns, rows: rows)
    }

    public init(
        selection: Binding<Set<Value.ID>>,
        @TableColumnBuilder<Value, Never> columns: () -> Columns,
        @TableRowBuilder<Value> rows: () -> Rows
    ) {
        let binding = selection
        self._edenSelectionProvider = {
            Set(binding.wrappedValue.map { AnyHashable($0) })
        }
        self._edenSelectionSetter = { selected in
            let ids = Set(selected.compactMap { $0.base as? Value.ID })
            binding.wrappedValue = ids
        }
        self.columns = columns()
        self.rows = rows()
    }

    public init(
        of valueType: Value.Type,
        selection: Binding<Set<Value.ID>>,
        @TableColumnBuilder<Value, Never> columns: () -> Columns,
        @TableRowBuilder<Value> rows: () -> Rows
    ) {
        _ = valueType
        self.init(selection: selection, columns: columns, rows: rows)
    }

    public init<Data: RandomAccessCollection>(
        _ data: Data,
        @TableColumnBuilder<Value, Never> columns: () -> Columns
    ) where Rows == TableForEachContent<Data>, Columns.TableRowValue == Data.Element {
        self.rows = TableForEachContent(data)
        self.columns = columns()
    }

    public init<Data: RandomAccessCollection>(
        _ data: Data,
        selection: Binding<Value.ID?>,
        @TableColumnBuilder<Value, Never> columns: () -> Columns
    ) where Rows == TableForEachContent<Data>, Columns.TableRowValue == Data.Element {
        let binding = selection
        self._edenSelectionProvider = {
            guard let id = binding.wrappedValue else { return [] }
            return [AnyHashable(id)]
        }
        self._edenSelectionSetter = { selected in
            if let first = selected.first, let id = first.base as? Value.ID {
                binding.wrappedValue = id
            } else {
                binding.wrappedValue = nil
            }
        }
        self.rows = TableForEachContent(data)
        self.columns = columns()
    }

    public init<Data: RandomAccessCollection>(
        _ data: Data,
        selection: Binding<Set<Value.ID>>,
        @TableColumnBuilder<Value, Never> columns: () -> Columns
    ) where Rows == TableForEachContent<Data>, Columns.TableRowValue == Data.Element {
        let binding = selection
        self._edenSelectionProvider = {
            Set(binding.wrappedValue.map { AnyHashable($0) })
        }
        self._edenSelectionSetter = { selected in
            let ids = Set(selected.compactMap { $0.base as? Value.ID })
            binding.wrappedValue = ids
        }
        self.rows = TableForEachContent(data)
        self.columns = columns()
    }

    public init<Data: RandomAccessCollection, Sort: SortComparator>(
        _ data: Data,
        sortOrder: Binding<[Sort]>,
        @TableColumnBuilder<Value, Sort> columns: () -> Columns
    ) where Rows == TableForEachContent<Data>, Columns.TableRowValue == Data.Element, Data.Element == Sort.Compared {
        _ = sortOrder
        self.rows = TableForEachContent(data)
        self.columns = columns()
    }

    public init<Data: RandomAccessCollection, Sort: SortComparator>(
        _ data: Data,
        selection: Binding<Value.ID?>,
        sortOrder: Binding<[Sort]>,
        @TableColumnBuilder<Value, Sort> columns: () -> Columns
    ) where Rows == TableForEachContent<Data>, Columns.TableRowValue == Data.Element, Data.Element == Sort.Compared {
        let binding = selection
        self._edenSelectionProvider = {
            guard let id = binding.wrappedValue else { return [] }
            return [AnyHashable(id)]
        }
        self._edenSelectionSetter = { selected in
            if let first = selected.first, let id = first.base as? Value.ID {
                binding.wrappedValue = id
            } else {
                binding.wrappedValue = nil
            }
        }
        _ = sortOrder
        self.rows = TableForEachContent(data)
        self.columns = columns()
    }

    public init<Data: RandomAccessCollection, Sort: SortComparator>(
        _ data: Data,
        selection: Binding<Set<Value.ID>>,
        sortOrder: Binding<[Sort]>,
        @TableColumnBuilder<Value, Sort> columns: () -> Columns
    ) where Rows == TableForEachContent<Data>, Columns.TableRowValue == Data.Element, Data.Element == Sort.Compared {
        let binding = selection
        self._edenSelectionProvider = {
            Set(binding.wrappedValue.map { AnyHashable($0) })
        }
        self._edenSelectionSetter = { selected in
            let ids = Set(selected.compactMap { $0.base as? Value.ID })
            binding.wrappedValue = ids
        }
        _ = sortOrder
        self.rows = TableForEachContent(data)
        self.columns = columns()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        _edenMakeTableNode(environment: environment, rowMenu: nil)
    }

    internal func _edenSelect(_ id: AnyHashable) {
        _edenSelectionSetter?([id])
    }

    private func _edenMakeTableNode(
        environment: EnvironmentValues,
        rowMenu: ((Set<AnyHashable>) -> (items: [MenuItemModel], primaryAction: (() -> Void)?))?
    ) -> LayoutNode {
        let rowSpecs = _edenTableRows(from: rows)
        let columnSpecs = _edenTableColumns(from: columns)
        let selected = _edenSelectionProvider()
        let columnCount = max(1, columnSpecs.count)

        func framedCell(_ node: LayoutNode, alignment: TableColumnAlignment, minWidth: CGFloat?, maxWidth: CGFloat?, isHeader: Bool) -> LayoutNode {
            let horizontal: HorizontalAlignment
            switch alignment {
            case .center: horizontal = .center
            case .trailing, .numeric: horizontal = .trailing
            default: horizontal = .leading
            }
            let padded = LayoutNode.padding(
                EdgeInsets(top: isHeader ? 4 : 5, leading: 8, bottom: isHeader ? 4 : 5, trailing: 8),
                node
            )
            let explicitWidth: CGFloat? = {
                if let maxW = maxWidth, maxW.isFinite { return maxW }
                return nil
            }()
            let aligned: LayoutNode
            if let w = explicitWidth {
                aligned = .frame(
                    width: w, height: nil,
                    minWidth: nil, maxWidth: nil,
                    minHeight: nil, maxHeight: nil,
                    alignment: Alignment(horizontal: horizontal, vertical: .center),
                    child: padded
                )
            } else {
                aligned = .frame(
                    width: nil, height: nil,
                    minWidth: minWidth, maxWidth: .infinity,
                    minHeight: nil, maxHeight: nil,
                    alignment: Alignment(horizontal: horizontal, vertical: .center),
                    child: padded
                )
            }
            return .clip(.rectangle, aligned)
        }

        let headerCells: [LayoutNode] = columnSpecs.isEmpty
            ? [framedCell(.text("", font: .system(size: 11, weight: .semibold), color: .secondary, alignment: .leading, lineLimit: 1, truncationMode: .tail, reservesSpace: false), alignment: .leading, minWidth: nil, maxWidth: nil, isHeader: true)]
            : columnSpecs.map { spec in
                let titleNode = spec.title(environment)
                return framedCell(titleNode, alignment: spec.alignment, minWidth: spec.minWidth, maxWidth: spec.maxWidth, isHeader: true)
            }
        let headerRow = LayoutNode.background(
            background: .colorFill(.harmonySecondarySurface),
            child: .hstack(alignment: .center, spacing: 0, children: headerCells)
        )

        var rowNodes: [LayoutNode] = []
        for row in rowSpecs {
            let cells: [LayoutNode] = columnSpecs.map { spec in
                let cellNode = spec.cell(row.value, environment)
                return framedCell(cellNode, alignment: spec.alignment, minWidth: spec.minWidth, maxWidth: spec.maxWidth, isHeader: false)
            }
            var rowContent: LayoutNode = .hstack(alignment: .center, spacing: 0, children: cells)
            let isSelected = selected.contains(row.id)
            let action = LayoutNode.button(
                label: .empty,
                style: .plain,
                action: { [self] in self._edenSelect(row.id) },
                identifier: "eden-table-row-\(row.id)"
            )
            if isSelected {
                let highlight = LayoutNode.group([
                    .colorFill(.accentColor.opacity(0.18)),
                    action
                ])
                rowContent = .background(background: highlight, child: rowContent)
            } else {
                rowContent = .background(background: action, child: rowContent)
            }
            if let rowMenu {
                let menuSelection: Set<AnyHashable> = selected.contains(row.id) ? selected : [row.id]
                let menu = rowMenu(menuSelection)
                let primary: (() -> Void)? = menu.primaryAction.map { handler in
                    { [self] in
                        self._edenSelect(row.id)
                        handler()
                    }
                }
                rowContent = .contextMenu(items: menu.items, primaryAction: primary, rowContent)
            }
            rowNodes.append(rowContent)
            rowNodes.append(.divider)
        }

        var tableChildren: [LayoutNode] = [headerRow, .divider]
        if !rowNodes.isEmpty {
            tableChildren.append(.vstack(alignment: .leading, spacing: 0, children: rowNodes))
        }
        let content = LayoutNode.vstack(alignment: .leading, spacing: 0, children: tableChildren)
        _ = columnCount
        return .frame(
            width: nil, height: nil,
            minWidth: nil, maxWidth: .infinity,
            minHeight: nil, maxHeight: .infinity,
            alignment: .topLeading,
            child: content
        )
    }
}

internal struct _EdenTableColumnSpec {
    let title: (EnvironmentValues) -> LayoutNode
    let cell: (Any, EnvironmentValues) -> LayoutNode
    let alignment: TableColumnAlignment
    let minWidth: CGFloat?
    let maxWidth: CGFloat?
}

internal protocol _EdenTableColumnSpecsProvider {
    func _edenColumnSpecs() -> [_EdenTableColumnSpec]
}

internal func _edenTableColumns(from value: Any) -> [_EdenTableColumnSpec] {
    (value as? any _EdenTableColumnSpecsProvider)?._edenColumnSpecs() ?? []
}

extension TableColumn: _EdenTableColumnSpecsProvider {
    func _edenColumnSpecs() -> [_EdenTableColumnSpec] {
        let label = self.label
        let content = self.content
        return [_EdenTableColumnSpec(
            title: { env in resolveViewToLayoutNode(label, environment: env) },
            cell: { anyRow, env in
                guard let row = anyRow as? RowValue else { return .empty }
                return resolveViewToLayoutNode(content(row), environment: env)
            },
            alignment: .automatic,
            minWidth: minWidth,
            maxWidth: maxWidth
        )]
    }
}

extension _AlignedTableColumnContent: _EdenTableColumnSpecsProvider {
    func _edenColumnSpecs() -> [_EdenTableColumnSpec] {
        _edenTableColumns(from: base).map { spec in
            _EdenTableColumnSpec(
                title: spec.title,
                cell: spec.cell,
                alignment: alignment,
                minWidth: spec.minWidth,
                maxWidth: spec.maxWidth
            )
        }
    }
}

extension TupleTableColumnContent: _EdenTableColumnSpecsProvider {
    func _edenColumnSpecs() -> [_EdenTableColumnSpec] {
        let mirror = Mirror(reflecting: value)
        if mirror.children.isEmpty {
            return _edenTableColumns(from: value)
        }
        return mirror.children.flatMap { _edenTableColumns(from: $0.value) }
    }
}

internal struct _EdenTableRowSpec {
    let id: AnyHashable
    let value: Any
}

internal protocol _EdenTableRowSpecsProvider {
    func _edenRowSpecs() -> [_EdenTableRowSpec]
}

internal func _edenTableRows(from value: Any) -> [_EdenTableRowSpec] {
    (value as? any _EdenTableRowSpecsProvider)?._edenRowSpecs() ?? []
}

extension TableForEachContent: _EdenTableRowSpecsProvider {
    func _edenRowSpecs() -> [_EdenTableRowSpec] {
        data.map { _EdenTableRowSpec(id: AnyHashable($0.id), value: $0) }
    }
}

extension TableRow: _EdenTableRowSpecsProvider {
    func _edenRowSpecs() -> [_EdenTableRowSpec] {
        [_EdenTableRowSpec(id: AnyHashable(value.id), value: value)]
    }
}

extension ForEach: _EdenTableRowSpecsProvider where Content: TableRowContent {
    func _edenRowSpecs() -> [_EdenTableRowSpec] {
        var specs: [_EdenTableRowSpec] = []
        for item in data {
            specs.append(contentsOf: _edenTableRows(from: content(item)))
        }
        return specs
    }
}

extension EmptyTableRowContent: _EdenTableRowSpecsProvider {
    func _edenRowSpecs() -> [_EdenTableRowSpec] { [] }
}

extension Table: _EdenSelectionContextMenuHost {
    func _edenSelectionMenuNode(
        environment: EnvironmentValues,
        items: @escaping (Set<AnyHashable>) -> [MenuItemModel],
        primaryAction: ((Set<AnyHashable>) -> Void)?
    ) -> LayoutNode {
        let selected = _edenSelectionProvider()
        let menuBuilder: (Set<AnyHashable>) -> (items: [MenuItemModel], primaryAction: (() -> Void)?) = { selection in
            let menuItems = items(selection)
            let primary: (() -> Void)? = primaryAction.map { handler in
                { [self] in
                    if let first = selection.first {
                        self._edenSelect(first)
                    }
                    handler(selection)
                }
            }
            return (menuItems, primary)
        }
        _ = selected
        return _edenMakeTableNode(environment: environment, rowMenu: menuBuilder)
    }
}

public struct TableStyleConfiguration {
    public init() {}
}

public protocol TableStyle {
    associatedtype Body: View
    @ViewBuilder func makeBody(configuration: Self.Configuration) -> Self.Body
    typealias Configuration = TableStyleConfiguration
}

public struct BorderedTableStyle: TableStyle {
    public let alternatesRowBackgrounds: Bool

    public init() {
        self.alternatesRowBackgrounds = false
    }

    public init(alternatesRowBackgrounds: Bool) {
        self.alternatesRowBackgrounds = alternatesRowBackgrounds
    }

    public func makeBody(configuration: Configuration) -> some View {
        _ = configuration
        return EmptyView()
    }
}

extension TableStyle where Self == BorderedTableStyle {
    public static var bordered: BorderedTableStyle { BorderedTableStyle() }
}

extension View {
    public func tableStyle<S: TableStyle>(_ style: S) -> some View {
        _ = style
        return self
    }
}

// MARK: - Picker & PickerStyle ABI

public struct _PickerValue<Style: PickerStyle, SelectionValue: Hashable> {
    public init() {}
}

public protocol PickerStyle {
    static func _makeView<SelectionValue: Hashable>(
        value: _GraphValue<_PickerValue<Self, SelectionValue>>,
        inputs: _ViewInputs
    ) -> _ViewOutputs
    static func _makeViewList<SelectionValue: Hashable>(
        value: _GraphValue<_PickerValue<Self, SelectionValue>>,
        inputs: _ViewListInputs
    ) -> _ViewListOutputs
}

extension PickerStyle {
    public static func _makeView<SelectionValue: Hashable>(
        value: _GraphValue<_PickerValue<Self, SelectionValue>>,
        inputs: _ViewInputs
    ) -> _ViewOutputs {
        _ = value
        _ = inputs
        return _ViewOutputs()
    }

    public static func _makeViewList<SelectionValue: Hashable>(
        value: _GraphValue<_PickerValue<Self, SelectionValue>>,
        inputs: _ViewListInputs
    ) -> _ViewListOutputs {
        _ = value
        _ = inputs
        return _ViewListOutputs()
    }
}

public struct MenuPickerStyle: PickerStyle {
    public init() {}
}

extension PickerStyle where Self == MenuPickerStyle {
    public static var menu: MenuPickerStyle { MenuPickerStyle() }
}

public struct InlinePickerStyle: PickerStyle {
    public init() {}
}

extension PickerStyle where Self == InlinePickerStyle {
    public static var inline: InlinePickerStyle { InlinePickerStyle() }
}

public struct SegmentedPickerStyle: PickerStyle {
    public init() {}
}

extension PickerStyle where Self == SegmentedPickerStyle {
    public static var segmented: SegmentedPickerStyle { SegmentedPickerStyle() }
}

public struct RadioGroupPickerStyle: PickerStyle {
    public init() {}
}

extension PickerStyle where Self == RadioGroupPickerStyle {
    public static var radioGroup: RadioGroupPickerStyle { RadioGroupPickerStyle() }
}

public struct Picker<Label: View, SelectionValue: Hashable, Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let selection: Binding<SelectionValue>
    public let label: Label
    public let content: Content

    public init(
        selection: Binding<SelectionValue>,
        label: Label,
        @ViewBuilder content: () -> Content
    ) {
        self.selection = selection
        self.label = label
        self.content = content()
    }

    public init(
        selection: Binding<SelectionValue>,
        @ViewBuilder content: () -> Content,
        @ViewBuilder label: () -> Label
    ) {
        self.selection = selection
        self.content = content()
        self.label = label()
    }

    public init<CurrentValueLabel: View>(
        selection: Binding<SelectionValue>,
        @ViewBuilder content: () -> Content,
        @ViewBuilder label: () -> Label,
        @ViewBuilder currentValueLabel: () -> CurrentValueLabel
    ) {
        _ = currentValueLabel()
        self.selection = selection
        self.content = content()
        self.label = label()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let labelNode = resolveViewToLayoutNode(label, environment: environment)
        let contentNode = resolveViewToLayoutNode(content, environment: environment)
        let options = _edenPickerOptions(from: contentNode)
        if options.isEmpty {
            return .hstack(alignment: .center, spacing: 8, children: [labelNode, contentNode])
        }
        let binding = selection
        let selected = AnyHashable(selection.wrappedValue)
        let optionNodes: [LayoutNode] = options.map { option in
            let isSelected = option.tag == selected
            let labelPadded = LayoutNode.padding(
                EdgeInsets(top: 4, leading: 10, bottom: 4, trailing: 10),
                option.label
            )
            let action: () -> Void = {
                if let typed = option.tag.base as? SelectionValue {
                    binding.wrappedValue = typed
                }
            }
            let button = LayoutNode.button(
                label: labelPadded,
                style: .plain,
                action: action,
                identifier: "eden-picker-option-\(option.tag)"
            )
            let background = LayoutNode.shape(
                .roundedRectangle(cornerRadius: 6),
                fill: isSelected ? Color.accentColor.opacity(0.20) : Color.harmonySecondarySurface,
                stroke: isSelected ? Color.accentColor : Color.harmonyBorder,
                lineWidth: isSelected ? 1.2 : 1.0
            )
            return .background(background: background, child: button)
        }
        return .hstack(alignment: .center, spacing: 8, children: [labelNode] + optionNodes)
    }
}

private extension Picker {
    func _edenPickerOptions(from node: LayoutNode) -> [(tag: AnyHashable, label: LayoutNode)] {
        switch node {
        case .tag(let tag, let child):
            return [(tag, child)]
        case .group(let children), .vstack(_, _, let children), .hstack(_, _, let children), .zstack(_, let children):
            return children.flatMap { _edenPickerOptions(from: $0) }
        case .padding(_, let child), .frame(_, _, _, _, _, _, _, let child), .clip(_, let child),
             .shadow(_, _, _, _, let child), .opacity(_, let child),
             .tabItem(_, let child), .keyboardShortcut(_, _, let child),
             .contextMenu(_, _, let child), .confirmationDialog(_, let child):
            return _edenPickerOptions(from: child)
        case .background(_, let child), .overlay(_, let child):
            return _edenPickerOptions(from: child)
        default:
            return []
        }
    }
}

extension Picker where Label == Text {
    public init(
        _ titleKey: LocalizedStringKey,
        selection: Binding<SelectionValue>,
        @ViewBuilder content: () -> Content
    ) {
        self.init(selection: selection, label: Text(titleKey), content: content)
    }

    @_disfavoredOverload
    public init<S: StringProtocol>(
        _ title: S,
        selection: Binding<SelectionValue>,
        @ViewBuilder content: () -> Content
    ) {
        self.init(selection: selection, label: Text(String(title)), content: content)
    }
}

internal enum _EdenPickerStyleKind: Equatable {
    case automatic
    case segmented
    case menu
    case inline
    case radioGroup
}

private struct _EdenPickerStyleKey: EnvironmentKey {
    static let defaultValue: _EdenPickerStyleKind = .automatic
}

extension EnvironmentValues {
    internal var _edenPickerStyle: _EdenPickerStyleKind {
        get { self[_EdenPickerStyleKey.self] }
        set { self[_EdenPickerStyleKey.self] = newValue }
    }
}

extension View {
    public func pickerStyle<S: PickerStyle>(_ style: S) -> some View {
        let kind: _EdenPickerStyleKind
        if style is SegmentedPickerStyle {
            kind = .segmented
        } else if style is RadioGroupPickerStyle {
            kind = .radioGroup
        } else if style is InlinePickerStyle {
            kind = .inline
        } else if style is MenuPickerStyle {
            kind = .menu
        } else {
            kind = .automatic
        }
        return _ModifiedView(content: self) { content, env in
            var next = env
            next._edenPickerStyle = kind
            return resolveViewToLayoutNode(content, environment: next)
        }
    }
}

// MARK: - Toggle & ToggleStyle ABI

public struct ToggleStyleConfiguration {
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

    public let label: Label
    @Binding public var isOn: Bool
    public var isMixed: Bool

    internal init(label: Label, isOn: Binding<Bool>, isMixed: Bool = false) {
        self.label = label
        self._isOn = isOn
        self.isMixed = isMixed
    }
}

public protocol ToggleStyle {
    associatedtype Body: View
    @ViewBuilder func makeBody(configuration: Self.Configuration) -> Self.Body
    typealias Configuration = ToggleStyleConfiguration
}

public struct ButtonToggleStyle: ToggleStyle {
    public init() {}

    public func makeBody(configuration: Configuration) -> some View {
        Button(action: { configuration.isOn.toggle() }) {
            configuration.label
        }
    }
}

extension ToggleStyle where Self == ButtonToggleStyle {
    public static var button: ButtonToggleStyle { ButtonToggleStyle() }
}

public struct Toggle<Label: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let isOn: Binding<Bool>
    public let label: Label

    public init(isOn: Binding<Bool>, @ViewBuilder label: () -> Label) {
        self.isOn = isOn
        self.label = label()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(label, environment: environment)
    }
}

extension Toggle where Label == Text {
    public init(_ titleKey: LocalizedStringKey, isOn: Binding<Bool>) {
        self.init(isOn: isOn, label: { Text(titleKey) })
    }

    @_disfavoredOverload
    public init<S: StringProtocol>(_ title: S, isOn: Binding<Bool>) {
        self.init(isOn: isOn, label: { Text(String(title)) })
    }
}

extension View {
    public func toggleStyle<S: ToggleStyle>(_ style: S) -> some View {
        _ = style
        return self
    }
}

// MARK: - Label, LabelStyle & Label Modifiers ABI

public struct LabelStyleConfiguration {
    public struct Title: View, _LayoutNodeConvertible {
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

    public struct Icon: View, _LayoutNodeConvertible {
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

    public var title: Title
    public var icon: Icon

    internal init(title: Title, icon: Icon) {
        self.title = title
        self.icon = icon
    }
}

public protocol LabelStyle {
    associatedtype Body: View
    @ViewBuilder func makeBody(configuration: Self.Configuration) -> Self.Body
    typealias Configuration = LabelStyleConfiguration
}

public struct IconOnlyLabelStyle: LabelStyle {
    public init() {}

    public func makeBody(configuration: Configuration) -> some View {
        configuration.icon
    }
}

extension LabelStyle where Self == IconOnlyLabelStyle {
    public static var iconOnly: IconOnlyLabelStyle { IconOnlyLabelStyle() }
}

public struct TitleAndIconLabelStyle: LabelStyle {
    public init() {}

    public func makeBody(configuration: Configuration) -> some View {
        HStack(alignment: .center, spacing: 4) {
            configuration.icon
            configuration.title
        }
    }
}

extension LabelStyle where Self == TitleAndIconLabelStyle {
    public static var titleAndIcon: TitleAndIconLabelStyle { TitleAndIconLabelStyle() }
}

public struct Label<Title: View, Icon: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let title: Title
    public let icon: Icon

    public init(@ViewBuilder title: () -> Title, @ViewBuilder icon: () -> Icon) {
        self.title = title()
        self.icon = icon()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        HStack(alignment: .center, spacing: 4) {
            icon
            title
        }
        ._makeLayoutNode(environment: environment)
    }
}

extension Label where Title == Text, Icon == Image {
    public init(_ titleKey: LocalizedStringKey, systemImage name: String) {
        self.init(title: { Text(titleKey) }, icon: { Image(systemName: name) })
    }

    @_disfavoredOverload
    public init<S: StringProtocol>(_ title: S, systemImage name: String) {
        self.init(title: { Text(String(title)) }, icon: { Image(systemName: name) })
    }
}

extension View {
    public func labelStyle<S: LabelStyle>(_ style: S) -> some View {
        _ = style
        return self
    }

    public func labelsHidden() -> some View {
        self
    }

    public func labelsVisibility(_ visibility: Visibility) -> some View {
        _ = visibility
        return self
    }

    public func labelReservedIconWidth(_ value: CGFloat) -> some View {
        _ = value
        return self
    }

    public func labelIconToTitleSpacing(_ value: CGFloat) -> some View {
        _ = value
        return self
    }
}

// MARK: - Menu, MenuStyle, MenuOrder & ContextMenu ABI

public struct MenuStyleConfiguration {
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

    public init() {
        self._label = Label { _ in .empty }
        self._content = Content { _ in .empty }
    }

    internal init(
        label: Label,
        content: Content
    ) {
        self._label = label
        self._content = content
    }

    internal func _makeMenuLayoutNode(
        environment: EnvironmentValues,
        style: MenuStyleKind,
        labelNode: LayoutNode? = nil,
        primaryAction: (() -> Void)? = nil,
        orderRaw: Int? = nil
    ) -> LayoutNode {
        let resolvedLabel = labelNode ?? resolveViewToLayoutNode(_label, environment: environment)
        let contentNode = resolveViewToLayoutNode(_content, environment: environment)
        let items = contentNode._edenMenuItems()
        return .menu(
            label: resolvedLabel,
            items: items,
            primaryAction: primaryAction,
            style: style
        )
    }
}

public protocol MenuStyle {
    associatedtype Body: View
    @ViewBuilder func makeBody(configuration: Self.Configuration) -> Self.Body
    typealias Configuration = MenuStyleConfiguration
}

internal struct _EdenMenuStyleBody: View, _LayoutNodeConvertible {
    typealias Body = Never
    let configuration: MenuStyleConfiguration
    let kind: MenuStyleKind

    var body: Never { fatalError() }

    func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        configuration._makeMenuLayoutNode(environment: environment, style: kind)
    }
}

public struct ButtonMenuStyle: MenuStyle {
    public init() {}

    public func makeBody(configuration: Configuration) -> some View {
        _EdenMenuStyleBody(configuration: configuration, kind: .button)
    }
}

extension MenuStyle where Self == ButtonMenuStyle {
    public static var button: ButtonMenuStyle { ButtonMenuStyle() }
}

public struct MenuOrder: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static var automatic: MenuOrder { MenuOrder(rawValue: 0) }
    public static var fixed: MenuOrder { MenuOrder(rawValue: 1) }

    internal var _edenRawValue: Int { rawValue }
}

private struct _EdenMenuStyleRendererKey: EnvironmentKey {
    static let defaultValue: ((MenuStyleConfiguration, EnvironmentValues) -> LayoutNode)? = nil
}

private struct _EdenMenuOrderKey: EnvironmentKey {
    static let defaultValue: Int = 0
}

private struct _EdenSelectionSetKey: EnvironmentKey {
    static let defaultValue: Set<AnyHashable> = []
}

extension EnvironmentValues {
    internal var _edenSelectionSet: Set<AnyHashable> {
        get { self[_EdenSelectionSetKey.self] }
        set { self[_EdenSelectionSetKey.self] = newValue }
    }

    internal var _edenMenuStyleRenderer: ((MenuStyleConfiguration, EnvironmentValues) -> LayoutNode)? {
        get { self[_EdenMenuStyleRendererKey.self] }
        set { self[_EdenMenuStyleRendererKey.self] = newValue }
    }

    internal var _edenMenuOrderRaw: Int {
        get { self[_EdenMenuOrderKey.self] }
        set { self[_EdenMenuOrderKey.self] = newValue }
    }
}

// MARK: - LayoutNode Menu / Dialog Extraction

extension LayoutNode {
    func _edenPlainText() -> String {
        switch self {
        case .text(let string, _, _, _, _, _, _):
            return string
        case .group(let children), .vstack(_, _, let children), .hstack(_, _, let children), .zstack(_, let children):
            return children.map { $0._edenPlainText() }.filter { !$0.isEmpty }.joined(separator: " ")
        case .padding(_, let child), .frame(_, _, _, _, _, _, _, let child), .clip(_, let child),
             .shadow(_, _, _, _, let child), .opacity(_, let child), .tag(_, let child),
             .tabItem(_, let child), .keyboardShortcut(_, _, let child),
             .contextMenu(_, _, let child), .confirmationDialog(_, let child):
            return child._edenPlainText()
        case .background(_, let child), .overlay(_, let child):
            return child._edenPlainText()
        case .button(let label, _, _, _):
            return label._edenPlainText()
        case .menu(let label, _, _, _):
            return label._edenPlainText()
        case .textInput(let control, _, _, _):
            return control.text
        default:
            return ""
        }
    }

    func _edenMenuItems() -> [MenuItemModel] {
        switch self {
        case .empty, .spacer, .text, .symbolImage, .nsImage, .colorFill, .material, .shape, .textInput:
            return []
        case .divider:
            return [MenuItemModel(title: "", isSeparator: true)]
        case .button(let label, _, let action, _):
            let title = label._edenPlainText()
            return [MenuItemModel(title: title, action: action)]
        case .menu(let label, let items, let primaryAction, _):
            let title = label._edenPlainText()
            var item = MenuItemModel(title: title, action: primaryAction, submenu: items)
            if primaryAction == nil {
                item.action = nil
            }
            return [item]
        case .group(let children), .vstack(_, _, let children), .hstack(_, _, let children), .zstack(_, let children):
            return children.flatMap { $0._edenMenuItems() }
        case .padding(_, let child), .frame(_, _, _, _, _, _, _, let child), .clip(_, let child),
             .shadow(_, _, _, _, let child), .opacity(_, let child), .tag(_, let child),
             .tabItem(_, let child), .keyboardShortcut(_, _, let child),
             .contextMenu(_, _, let child), .confirmationDialog(_, let child):
            return child._edenMenuItems()
        case .background(_, let child), .overlay(_, let child):
            return child._edenMenuItems()
        }
    }

    func _edenDialogActions(isPresented: Binding<Bool>) -> [DialogActionModel] {
        switch self {
        case .button(let label, _, let action, _):
            return [DialogActionModel(title: label._edenPlainText()) {
                isPresented.wrappedValue = false
                action()
            }]
        case .group(let children), .vstack(_, _, let children), .hstack(_, _, let children), .zstack(_, let children):
            return children.flatMap { $0._edenDialogActions(isPresented: isPresented) }
        case .padding(_, let child), .frame(_, _, _, _, _, _, _, let child), .clip(_, let child),
             .shadow(_, _, _, _, let child), .opacity(_, let child), .tag(_, let child),
             .tabItem(_, let child), .keyboardShortcut(_, _, let child),
             .contextMenu(_, _, let child), .confirmationDialog(_, let child):
            return child._edenDialogActions(isPresented: isPresented)
        case .background(_, let child), .overlay(_, let child):
            return child._edenDialogActions(isPresented: isPresented)
        default:
            return []
        }
    }
}

public struct Menu<Label: View, Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let label: Label
    public let content: Content
    public let primaryAction: (() -> Void)?

    public init(@ViewBuilder content: () -> Content, @ViewBuilder label: () -> Label) {
        self.content = content()
        self.label = label()
        self.primaryAction = nil
    }

    public init(
        @ViewBuilder content: () -> Content,
        @ViewBuilder label: () -> Label,
        primaryAction: @escaping () -> Void
    ) {
        self.content = content()
        self.label = label()
        self.primaryAction = primaryAction
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let labelNode = resolveViewToLayoutNode(label, environment: environment)
        let contentNode = resolveViewToLayoutNode(content, environment: environment)
        if let renderer = environment._edenMenuStyleRenderer {
            let configuration = MenuStyleConfiguration(
                label: MenuStyleConfiguration.Label { env in
                    resolveViewToLayoutNode(label, environment: env)
                },
                content: MenuStyleConfiguration.Content { env in
                    resolveViewToLayoutNode(content, environment: env)
                }
            )
            return renderer(configuration, environment)
        }
        return .menu(
            label: labelNode,
            items: contentNode._edenMenuItems(),
            primaryAction: primaryAction,
            style: .automatic
        )
    }
}

extension Menu where Label == Text {
    public init(_ titleKey: LocalizedStringKey, @ViewBuilder content: () -> Content) {
        self.init(content: content, label: { Text(titleKey) })
    }

    @_disfavoredOverload
    public init<S: StringProtocol>(_ title: S, @ViewBuilder content: () -> Content) {
        self.init(content: content, label: { Text(String(title)) })
    }
}

extension View {
    public func menuStyle<S: MenuStyle>(_ style: S) -> some View {
        _ModifiedView(content: self) { content, env in
            var next = env
            next._edenMenuStyleRenderer = { configuration, styleEnv in
                let body = style.makeBody(configuration: configuration)
                return resolveViewToLayoutNode(body, environment: styleEnv)
            }
            return resolveViewToLayoutNode(content, environment: next)
        }
    }

    public func menuOrder(_ order: MenuOrder) -> some View {
        _ModifiedView(content: self) { content, env in
            var next = env
            next._edenMenuOrderRaw = order._edenRawValue
            return resolveViewToLayoutNode(content, environment: next)
        }
    }

    public func contextMenu<MenuItems: View>(@ViewBuilder menuItems: () -> MenuItems) -> some View {
        let menuView = menuItems()
        return _ModifiedView(content: self) { content, env in
            let contentNode = resolveViewToLayoutNode(content, environment: env)
            let itemNode = resolveViewToLayoutNode(menuView, environment: env)
            return .contextMenu(items: itemNode._edenMenuItems(), primaryAction: nil, contentNode)
        }
    }

    public func contextMenu<I: Hashable, M: View>(
        forSelectionType itemType: I.Type = I.self,
        @ViewBuilder menu: @escaping (Set<I>) -> M,
        primaryAction: ((Set<I>) -> Void)? = nil
    ) -> some View {
        _ModifiedView(content: self) { content, env in
            let itemBuilder: (Set<AnyHashable>) -> [MenuItemModel] = { selected in
                let typed = Set(selected.compactMap { $0.base as? I })
                return resolveViewToLayoutNode(menu(typed), environment: env)._edenMenuItems()
            }
            let primaryBuilder: ((Set<AnyHashable>) -> Void)? = primaryAction.map { handler in
                { selected in
                    handler(Set(selected.compactMap { $0.base as? I }))
                }
            }
            if let host = content as? any _EdenSelectionContextMenuHost {
                return host._edenSelectionMenuNode(
                    environment: env,
                    items: itemBuilder,
                    primaryAction: primaryBuilder
                )
            }
            let empty = Set<AnyHashable>()
            let contentNode = resolveViewToLayoutNode(content, environment: env)
            let action: (() -> Void)? = primaryBuilder.map { handler in { handler(empty) } }
            return .contextMenu(items: itemBuilder(empty), primaryAction: action, contentNode)
        }
    }
}

// MARK: - Stepper, Link, HelpLink, ProgressView & ColorPicker ABI

public struct Stepper<Label: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let label: Label

    public init<V: Strideable>(
        value: Binding<V>,
        in bounds: ClosedRange<V>,
        step: V.Stride = 1,
        onEditingChanged: @escaping (Bool) -> Void = { _ in },
        @ViewBuilder label: () -> Label
    ) {
        _ = value
        _ = bounds
        _ = step
        _ = onEditingChanged
        self.label = label()
    }

    public init<F: ParseableFormatStyle>(
        value: Binding<F.FormatInput>,
        in bounds: ClosedRange<F.FormatInput>,
        step: F.FormatInput.Stride = 1,
        format: F,
        @ViewBuilder label: () -> Label,
        onEditingChanged: @escaping (Bool) -> Void = { _ in }
    ) where F.FormatInput: BinaryFloatingPoint, F.FormatOutput == String {
        _ = value
        _ = bounds
        _ = step
        _ = format
        _ = onEditingChanged
        self.label = label()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(label, environment: environment)
    }
}

public struct Link<Label: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let destination: URL
    public let label: Label

    public init(destination: URL, @ViewBuilder label: () -> Label) {
        self.destination = destination
        self.label = label()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(label, environment: environment)
    }
}

extension Link where Label == Text {
    public init(_ titleKey: LocalizedStringKey, destination: URL) {
        self.init(destination: destination, label: { Text(titleKey) })
    }

    @_disfavoredOverload
    public init<S: StringProtocol>(_ title: S, destination: URL) {
        self.init(destination: destination, label: { Text(String(title)) })
    }
}

public struct HelpLink: View, _LayoutNodeConvertible {
    public typealias Body = Never
    private let _action: (() -> Void)?
    private let _anchor: String?

    public init(action: @escaping () -> Void) {
        self._action = action
        self._anchor = nil
    }

    public init(anchor: String) {
        self._action = nil
        self._anchor = anchor
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        _ = environment
        return .empty
    }
}

public struct ProgressView<Label: View, CurrentValueLabel: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let label: Label
    public let currentValueLabel: CurrentValueLabel
    public let fractionCompleted: Double?

    internal init(fractionCompleted: Double?, label: Label, currentValueLabel: CurrentValueLabel) {
        self.fractionCompleted = fractionCompleted
        self.label = label
        self.currentValueLabel = currentValueLabel
    }

    public init<V: BinaryFloatingPoint>(
        value: V?,
        total: V = 1.0,
        @ViewBuilder label: () -> Label,
        @ViewBuilder currentValueLabel: () -> CurrentValueLabel
    ) {
        if let v = value, total > 0 {
            self.fractionCompleted = Double(v / total)
        } else {
            self.fractionCompleted = nil
        }
        self.label = label()
        self.currentValueLabel = currentValueLabel()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(label, environment: environment)
    }
}

extension ProgressView where CurrentValueLabel == EmptyView {
    public init(@ViewBuilder label: () -> Label) {
        self.init(fractionCompleted: nil, label: label(), currentValueLabel: EmptyView())
    }

    public init() where Label == EmptyView {
        self.init(fractionCompleted: nil, label: EmptyView(), currentValueLabel: EmptyView())
    }
}

public struct ColorPicker<Label: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let selection: Binding<Color>
    public let supportsOpacity: Bool
    public let label: Label

    public init(
        selection: Binding<Color>,
        supportsOpacity: Bool = true,
        @ViewBuilder label: () -> Label
    ) {
        self.selection = selection
        self.supportsOpacity = supportsOpacity
        self.label = label()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(label, environment: environment)
    }
}

extension ColorPicker where Label == Text {
    public init(
        _ titleKey: LocalizedStringKey,
        selection: Binding<Color>,
        supportsOpacity: Bool = true
    ) {
        self.init(selection: selection, supportsOpacity: supportsOpacity, label: { Text(titleKey) })
    }

    @_disfavoredOverload
    public init<S: StringProtocol>(
        _ title: S,
        selection: Binding<Color>,
        supportsOpacity: Bool = true
    ) {
        self.init(selection: selection, supportsOpacity: supportsOpacity, label: { Text(String(title)) })
    }
}

func _edenPresentDialogNode(
    contentNode: LayoutNode,
    title: String,
    isPresented: Binding<Bool>,
    actionNode: LayoutNode,
    messageNode: LayoutNode
) -> LayoutNode {
    let actions = actionNode._edenDialogActions(isPresented: isPresented)
    let message = messageNode._edenPlainText()
    return .confirmationDialog(
        DialogModel(title: title, message: message, actions: actions),
        contentNode
    )
}

// MARK: - AppKit Hosting Options & Sheet Representation (APP-COTEDITOR-SWIFTUI-ABI-13)

public struct NSHostingSizingOptions: OptionSet, Sendable {
    public let rawValue: Int
    public init(rawValue: Int) { self.rawValue = rawValue }

    public static var minSize: NSHostingSizingOptions { NSHostingSizingOptions(rawValue: 1 << 0) }
    public static var intrinsicContentSize: NSHostingSizingOptions { NSHostingSizingOptions(rawValue: 1 << 1) }
    public static var maxSize: NSHostingSizingOptions { NSHostingSizingOptions(rawValue: 1 << 2) }
    public static var preferredContentSize: NSHostingSizingOptions { NSHostingSizingOptions(rawValue: 1 << 3) }
    public static var standardBounds: NSHostingSizingOptions { [.minSize, .intrinsicContentSize, .maxSize] }
}

@frozen
public struct SafeAreaRegions: OptionSet, Sendable {
    public let rawValue: UInt
    public init(rawValue: UInt) { self.rawValue = rawValue }

    public static var container: SafeAreaRegions { SafeAreaRegions(rawValue: 1 << 0) }
    public static var keyboard: SafeAreaRegions { SafeAreaRegions(rawValue: 1 << 1) }
    public static var all: SafeAreaRegions { [.container, .keyboard] }
}

extension NSWindow {
    public final class HostingSheetRepresentation<Content: View> {
        public let content: Content
        internal init(content: Content) { self.content = content }
    }

    @discardableResult
    public func beginSheet<Content: View>(
        @ViewBuilder content: () -> Content,
        completionHandler: (() -> Void)? = nil
    ) -> NSWindow.HostingSheetRepresentation<Content> {
        _ = completionHandler
        return NSWindow.HostingSheetRepresentation(content: content())
    }
}

// MARK: - PresentationSizing, Sheet, Alert, ConfirmationDialog & Help ABI

public struct PresentationSizingRoot {
    private let _size: CGSize

    internal init(size: CGSize = CGSize(width: 400, height: 300)) {
        self._size = size
    }

    public func sizeThatFits(_ proposal: ProposedViewSize) -> CGSize {
        CGSize(
            width: proposal.width ?? _size.width,
            height: proposal.height ?? _size.height
        )
    }
}

public struct PresentationSizingContext {
    public init() {}
}

public protocol PresentationSizing {
    func proposedSize(for root: PresentationSizingRoot, context: PresentationSizingContext) -> ProposedViewSize
}

public struct FittedPresentationSizing: PresentationSizing, Sendable {
    public init() {}

    public func proposedSize(for root: PresentationSizingRoot, context: PresentationSizingContext) -> ProposedViewSize {
        _ = context
        let sz = root.sizeThatFits(.unspecified)
        return ProposedViewSize(width: sz.width, height: sz.height)
    }
}

public struct _ModifiedPresentationSizing<Base: PresentationSizing>: PresentationSizing {
    public let base: Base
    public let horizontal: Bool
    public let vertical: Bool

    internal init(base: Base, horizontal: Bool, vertical: Bool) {
        self.base = base
        self.horizontal = horizontal
        self.vertical = vertical
    }

    public func proposedSize(for root: PresentationSizingRoot, context: PresentationSizingContext) -> ProposedViewSize {
        base.proposedSize(for: root, context: context)
    }
}

extension PresentationSizing where Self == FittedPresentationSizing {
    public static var fitted: FittedPresentationSizing { FittedPresentationSizing() }
}

extension PresentationSizing {
    public func fitted(horizontal: Bool = true, vertical: Bool = true) -> some PresentationSizing {
        _ModifiedPresentationSizing(base: self, horizontal: horizontal, vertical: vertical)
    }

    public func sticky(horizontal: Bool = true, vertical: Bool = true) -> some PresentationSizing {
        _ModifiedPresentationSizing(base: self, horizontal: horizontal, vertical: vertical)
    }
}

extension View {
    public func presentationSizing<S: PresentationSizing>(_ sizing: S) -> some View {
        _ = sizing
        return self
    }

    public func sheet<Content: View>(
        isPresented: Binding<Bool>,
        onDismiss: (() -> Void)? = nil,
        @ViewBuilder content: @escaping () -> Content
    ) -> some View {
        _ = isPresented
        _ = onDismiss
        _ = content
        return self
    }

    public func sheet<Item: Identifiable, Content: View>(
        item: Binding<Item?>,
        onDismiss: (() -> Void)? = nil,
        @ViewBuilder content: @escaping (Item) -> Content
    ) -> some View {
        _ = item
        _ = onDismiss
        _ = content
        return self
    }

    public func alert<E: LocalizedError, A: View, M: View>(
        isPresented: Binding<Bool>,
        error: E?,
        @ViewBuilder actions: (E) -> A,
        @ViewBuilder message: (E) -> M
    ) -> some View {
        let actionView = error.map { actions($0) }
        let messageView = error.map { message($0) }
        return _ModifiedView(content: self) { content, env in
            let contentNode = resolveViewToLayoutNode(content, environment: env)
            guard error != nil, isPresented.wrappedValue,
                  let actionView, let messageView else { return contentNode }
            return _edenPresentDialogNode(
                contentNode: contentNode,
                title: "",
                isPresented: isPresented,
                actionNode: resolveViewToLayoutNode(actionView, environment: env),
                messageNode: resolveViewToLayoutNode(messageView, environment: env)
            )
        }
    }

    public func alert<A: View, M: View, T>(
        _ title: Text,
        isPresented: Binding<Bool>,
        presenting data: T?,
        @ViewBuilder actions: (T) -> A,
        @ViewBuilder message: (T) -> M
    ) -> some View {
        let titleString = title.string
        let actionView = data.map { actions($0) }
        let messageView = data.map { message($0) }
        return _ModifiedView(content: self) { content, env in
            let contentNode = resolveViewToLayoutNode(content, environment: env)
            guard data != nil, isPresented.wrappedValue,
                  let actionView, let messageView else { return contentNode }
            return _edenPresentDialogNode(
                contentNode: contentNode,
                title: titleString,
                isPresented: isPresented,
                actionNode: resolveViewToLayoutNode(actionView, environment: env),
                messageNode: resolveViewToLayoutNode(messageView, environment: env)
            )
        }
    }

    public func confirmationDialog<A: View, M: View, T>(
        _ title: Text,
        isPresented: Binding<Bool>,
        titleVisibility: Visibility = .automatic,
        presenting data: T?,
        @ViewBuilder actions: (T) -> A,
        @ViewBuilder message: (T) -> M
    ) -> some View {
        _ = titleVisibility
        let titleString = title.string
        let actionView = data.map { actions($0) }
        let messageView = data.map { message($0) }
        return _ModifiedView(content: self) { content, env in
            let contentNode = resolveViewToLayoutNode(content, environment: env)
            guard data != nil, isPresented.wrappedValue,
                  let actionView, let messageView else { return contentNode }
            return _edenPresentDialogNode(
                contentNode: contentNode,
                title: titleString,
                isPresented: isPresented,
                actionNode: resolveViewToLayoutNode(actionView, environment: env),
                messageNode: resolveViewToLayoutNode(messageView, environment: env)
            )
        }
    }

    public func confirmationDialog<A: View, M: View>(
        _ title: Text,
        isPresented: Binding<Bool>,
        titleVisibility: Visibility = .automatic,
        @ViewBuilder actions: () -> A,
        @ViewBuilder message: () -> M
    ) -> some View {
        _ = titleVisibility
        let titleString = title.string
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

    public func help(_ text: Text) -> some View {
        _ = text
        return self
    }

    @_disfavoredOverload
    public func help<S: StringProtocol>(_ text: S) -> some View {
        _ = text
        return self
    }
}

// MARK: - LazyState, Bindable, TextSelectability, Namespace & Focus ABI

private final class LazyStateLocation<Value>: AnyLocation<Value>, @unchecked Sendable {
    var storage: LazyState<Value>.Storage

    init(_ storage: LazyState<Value>.Storage) {
        self.storage = storage
        super.init()
    }

    override func get() -> Value {
        switch storage {
        case .value(let v):
            return v
        case .thunk(let f):
            let v = f()
            storage = .value(v)
            return v
        }
    }

    override func set(_ value: Value, transaction: Transaction) {
        _ = transaction
        storage = .value(value)
    }
}

@propertyWrapper
public struct LazyState<Value> {
    public enum Storage {
        case thunk(() -> Value)
        case value(Value)
    }

    @usableFromInline
    var _storage: Storage

    @usableFromInline
    var _location: AnyLocation<Value>?

    public init(wrappedValue thunk: @autoclosure @escaping () -> Value) {
        self._storage = .thunk(thunk)
        self._location = LazyStateLocation(.thunk(thunk))
    }

    public var wrappedValue: Value {
        get {
            if let loc = _location {
                return loc.get()
            }
            switch _storage {
            case .thunk(let f): return f()
            case .value(let v): return v
            }
        }
        nonmutating set {
            _location?.set(newValue, transaction: Transaction())
        }
    }

    public var projectedValue: Binding<Value> {
        if let loc = _location {
            return Binding<Value>(
                get: { loc.get() },
                set: { loc.set($0, transaction: Transaction()) }
            )
        }
        return Binding<Value>.constant(wrappedValue)
    }
}

extension LazyState where Value: ExpressibleByNilLiteral {
    @inlinable
    public init() {
        self.init(wrappedValue: nil)
    }
}

@dynamicMemberLookup
@propertyWrapper
public struct Bindable<Value> {
    public var wrappedValue: Value

    public var projectedValue: Bindable<Value> { self }

    internal init(_rawWrappedValue: Value) {
        self.wrappedValue = _rawWrappedValue
    }
}

extension Bindable where Value: AnyObject, Value: Observable {
    public init(wrappedValue: Value) {
        self.wrappedValue = wrappedValue
    }
}

extension Bindable where Value: AnyObject {
    public subscript<Subject>(dynamicMember keyPath: ReferenceWritableKeyPath<Value, Subject>) -> Binding<Subject> {
        let obj = wrappedValue
        return Binding<Subject>(
            get: { obj[keyPath: keyPath] },
            set: { obj[keyPath: keyPath] = $0 }
        )
    }
}

public protocol TextSelectability {
    static var allowsSelection: Bool { get }
}

public struct EnabledTextSelectability: TextSelectability {
    public init() {}
    public static var allowsSelection: Bool { true }
}

extension TextSelectability where Self == EnabledTextSelectability {
    public static var enabled: EnabledTextSelectability { EnabledTextSelectability() }
}

public struct DisabledTextSelectability: TextSelectability {
    public init() {}
    public static var allowsSelection: Bool { false }
}

extension TextSelectability where Self == DisabledTextSelectability {
    public static var disabled: DisabledTextSelectability { DisabledTextSelectability() }
}

@frozen
@propertyWrapper
public struct Namespace: Sendable {
    @frozen
    public struct ID: Hashable, Sendable {
        @usableFromInline
        internal var id: Int
        @inlinable
        internal init(id: Int) { self.id = id }
    }

    @usableFromInline
    internal var id: Int

    @inlinable
    public init() {
        self.id = 0
    }

    public var wrappedValue: ID { ID(id: id) }
}

public struct ResetFocusAction {
    public init() {}

    public func callAsFunction(in namespace: Namespace.ID) {
        _ = namespace
    }
}

@frozen
@propertyWrapper
public struct AccessibilityFocusState<Value: Hashable> {
    @frozen
    @propertyWrapper
    public struct Binding {
        private var _binding: SwiftUICore.Binding<Value>

        internal init(_binding: SwiftUICore.Binding<Value>) {
            self._binding = _binding
        }

        public var wrappedValue: Value {
            get { _binding.wrappedValue }
            nonmutating set { _binding.wrappedValue = newValue }
        }

        public var projectedValue: AccessibilityFocusState<Value>.Binding { self }
    }

    @usableFromInline
    internal var technologies: AccessibilityTechnologies? = nil
    @usableFromInline
    internal var value: Value
    @usableFromInline
    internal var location: AnyLocation<Value>?
    @usableFromInline
    internal var resetValue: Value

    public init() where Value == Bool {
        self.technologies = nil
        self.value = false
        self.location = StateBoxLocation(initialValue: false)
        self.resetValue = false
    }

    public init(for technologies: AccessibilityTechnologies) where Value == Bool {
        self.technologies = technologies
        self.value = false
        self.location = StateBoxLocation(initialValue: false)
        self.resetValue = false
    }

    public init<T>() where Value == T?, T: Hashable {
        self.technologies = nil
        self.value = nil
        self.location = StateBoxLocation(initialValue: nil)
        self.resetValue = nil
    }

    public init<T>(for technologies: AccessibilityTechnologies) where Value == T?, T: Hashable {
        self.technologies = technologies
        self.value = nil
        self.location = StateBoxLocation(initialValue: nil)
        self.resetValue = nil
    }

    public var wrappedValue: Value {
        get { location?.get() ?? value }
        nonmutating set { location?.set(newValue, transaction: Transaction()) }
    }

    public var projectedValue: AccessibilityFocusState<Value>.Binding {
        let loc = location ?? StateBoxLocation(initialValue: value)
        return AccessibilityFocusState<Value>.Binding(
            _binding: SwiftUICore.Binding<Value>(transaction: Transaction(), location: loc, _value: loc.get())
        )
    }
}

private struct _EdenOnChangeView<Content: View, Value: Equatable>: View, _LayoutNodeConvertible {
    typealias Body = Never
    let content: Content
    let value: Value
    let initial: Bool
    let action: (Value, Value) -> Void

    var body: Never { fatalError() }

    func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let node = resolveViewToLayoutNode(content, environment: environment)
        ActiveEvaluationContext._edenResolveOnChange(
            value: value,
            initial: initial,
            action: action
        )
        return node
    }
}

extension View {
    public func textSelection<S: TextSelectability>(_ selectability: S) -> some View {
        _ = selectability
        return self
    }

    public func onChange<V: Equatable>(
        of value: V,
        initial: Bool = false,
        _ action: @escaping (_ oldValue: V, _ newValue: V) -> Void
    ) -> some View {
        return _EdenOnChangeView(content: self, value: value, initial: initial, action: action)
    }

    public func onChange<V: Equatable>(
        of value: V,
        initial: Bool = false,
        _ action: @escaping () -> Void
    ) -> some View {
        return _EdenOnChangeView(content: self, value: value, initial: initial) { _, _ in
            action()
        }
    }

    public func focused<Value: Hashable>(_ binding: FocusState<Value>.Binding, equals value: Value) -> some View {
        _ = binding
        _ = value
        return self
    }

    public func focused(_ condition: FocusState<Bool>.Binding) -> some View {
        _ = condition
        return self
    }

    public func focusScope(_ namespace: Namespace.ID) -> some View {
        _ = namespace
        return self
    }

    public func prefersDefaultFocus(_ prefersDefaultFocus: Bool = true, in namespace: Namespace.ID) -> some View {
        _ = prefersDefaultFocus
        _ = namespace
        return self
    }

    public func accessibilityFocused<Value: Hashable>(
        _ binding: AccessibilityFocusState<Value>.Binding,
        equals value: Value
    ) -> some View {
        _ = binding
        _ = value
        return self
    }
}

// MARK: - Scroll, Tabs & Layout ABI

public struct ScrollPosition: Sendable {
    private var _edge: Edge?

    public init(idType: (some Hashable & Sendable).Type = AnyHashable.self, edge: Edge) {
        _ = idType
        self._edge = edge
    }

    public mutating func scrollTo(id: some Hashable & Sendable, anchor: UnitPoint? = nil) {
        _ = id
        _ = anchor
    }
}

public struct ScrollEdgeEffectStyle: Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static var automatic: ScrollEdgeEffectStyle { ScrollEdgeEffectStyle(rawValue: 0) }
    public static var hard: ScrollEdgeEffectStyle { ScrollEdgeEffectStyle(rawValue: 1) }
    public static var soft: ScrollEdgeEffectStyle { ScrollEdgeEffectStyle(rawValue: 2) }
}

public struct ContentMarginPlacement: Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static var automatic: ContentMarginPlacement { ContentMarginPlacement(rawValue: 0) }
    public static var scrollContent: ContentMarginPlacement { ContentMarginPlacement(rawValue: 1) }
    public static var scrollIndicators: ContentMarginPlacement { ContentMarginPlacement(rawValue: 2) }
}

public struct PinnedScrollableViews: OptionSet, Sendable {
    public let rawValue: UInt32
    public init(rawValue: UInt32) { self.rawValue = rawValue }

    public static var sectionHeaders: PinnedScrollableViews { PinnedScrollableViews(rawValue: 1 << 0) }
    public static var sectionFooters: PinnedScrollableViews { PinnedScrollableViews(rawValue: 1 << 1) }
}

public struct LazyVStack<Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let alignment: HorizontalAlignment
    public let spacing: CGFloat?
    public let pinnedViews: PinnedScrollableViews
    public let content: Content

    public init(
        alignment: HorizontalAlignment = .center,
        spacing: CGFloat? = nil,
        pinnedViews: PinnedScrollableViews = .init(),
        @ViewBuilder content: () -> Content
    ) {
        self.alignment = alignment
        self.spacing = spacing
        self.pinnedViews = pinnedViews
        self.content = content()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        VStack(alignment: alignment, spacing: spacing) {
            content
        }._makeLayoutNode(environment: environment)
    }
}

public struct _TabViewValue<Style: TabViewStyle, SelectionValue: Hashable> {
    public init() {}
}

public protocol TabViewStyle {
    static func _makeView<SelectionValue: Hashable>(
        value: _GraphValue<_TabViewValue<Self, SelectionValue>>,
        inputs: _ViewInputs
    ) -> _ViewOutputs
    static func _makeViewList<SelectionValue: Hashable>(
        value: _GraphValue<_TabViewValue<Self, SelectionValue>>,
        inputs: _ViewListInputs
    ) -> _ViewListOutputs
}

extension TabViewStyle {
    public static func _makeView<SelectionValue: Hashable>(
        value: _GraphValue<_TabViewValue<Self, SelectionValue>>,
        inputs: _ViewInputs
    ) -> _ViewOutputs {
        _ = value
        _ = inputs
        return _ViewOutputs()
    }

    public static func _makeViewList<SelectionValue: Hashable>(
        value: _GraphValue<_TabViewValue<Self, SelectionValue>>,
        inputs: _ViewListInputs
    ) -> _ViewListOutputs {
        _ = value
        _ = inputs
        return _ViewListOutputs()
    }
}

public struct TabBarOnlyTabViewStyle: TabViewStyle {
    public init() {}
}

extension TabViewStyle where Self == TabBarOnlyTabViewStyle {
    public static var tabBarOnly: TabBarOnlyTabViewStyle { TabBarOnlyTabViewStyle() }
}

@frozen
public enum VerticalEdge: Int8, CaseIterable, Codable, Hashable, Sendable {
    case top
    case bottom

    @frozen
    public struct Set: OptionSet, Sendable {
        public let rawValue: Int8
        public init(rawValue: Int8) { self.rawValue = rawValue }

        public static var top: VerticalEdge.Set { VerticalEdge.Set(rawValue: 1 << 0) }
        public static var bottom: VerticalEdge.Set { VerticalEdge.Set(rawValue: 1 << 1) }
        public static var all: VerticalEdge.Set { [.top, .bottom] }

        public init(_ e: VerticalEdge) {
            switch e {
            case .top: self = .top
            case .bottom: self = .bottom
            }
        }
    }
}

extension View {
    public func scrollPosition(_ position: Binding<ScrollPosition>, anchor: UnitPoint? = nil) -> some View {
        _ = position
        _ = anchor
        return self
    }

    public func scrollEdgeEffectStyle(_ style: ScrollEdgeEffectStyle?, for edges: Edge.Set) -> some View {
        _ = style
        _ = edges
        return self
    }

    public func contentMargins(_ length: CGFloat, for placement: ContentMarginPlacement = .automatic) -> some View {
        _ = length
        _ = placement
        return self
    }

    public func contentMargins(
        _ edges: Edge.Set = .all,
        _ length: CGFloat?,
        for placement: ContentMarginPlacement = .automatic
    ) -> some View {
        _ = edges
        _ = length
        _ = placement
        return self
    }

    public func tabViewStyle<S: TabViewStyle>(_ style: S) -> some View {
        _ = style
        return self
    }

    public func navigationSplitViewColumnWidth(_ width: CGFloat) -> some View {
        _ = width
        return self
    }

    public func navigationSplitViewColumnWidth(
        min: CGFloat? = nil,
        ideal: CGFloat,
        max: CGFloat? = nil
    ) -> some View {
        _ = min
        _ = ideal
        _ = max
        return self
    }

    public func scenePadding(_ edges: Edge.Set = .all) -> some View {
        _ = edges
        return self
    }
}

// MARK: - Symbols, Styling, Transitions, Traits, Accessibility & Commands ABI

public struct SymbolVariants: Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static var none: SymbolVariants { SymbolVariants(rawValue: 0) }
    public static var circle: SymbolVariants { SymbolVariants(rawValue: 1 << 0) }
    public static var square: SymbolVariants { SymbolVariants(rawValue: 1 << 1) }
    public static var rectangle: SymbolVariants { SymbolVariants(rawValue: 1 << 2) }
    public static var fill: SymbolVariants { SymbolVariants(rawValue: 1 << 3) }
    public static var slash: SymbolVariants { SymbolVariants(rawValue: 1 << 4) }

    public var circle: SymbolVariants { SymbolVariants(rawValue: rawValue | (1 << 0)) }
    public var square: SymbolVariants { SymbolVariants(rawValue: rawValue | (1 << 1)) }
    public var rectangle: SymbolVariants { SymbolVariants(rawValue: rawValue | (1 << 2)) }
    public var fill: SymbolVariants { SymbolVariants(rawValue: rawValue | (1 << 3)) }
    public var slash: SymbolVariants { SymbolVariants(rawValue: rawValue | (1 << 4)) }
}

public struct TintShapeStyle: ShapeStyle, Equatable, Hashable, Sendable {
    public init() {}
}

extension ShapeStyle where Self == TintShapeStyle {
    public static var tint: TintShapeStyle { TintShapeStyle() }
}

public struct TransitionProperties: Sendable {
    public var hasMotion: Bool
    public init(hasMotion: Bool = true) { self.hasMotion = hasMotion }
}

@frozen
public enum TransitionPhase: Equatable, Hashable, Sendable {
    case willAppear
    case identity
    case didDisappear

    public var isIdentity: Bool { self == .identity }
    public var value: Double {
        switch self {
        case .willAppear: return -1.0
        case .identity: return 0.0
        case .didDisappear: return 1.0
        }
    }
}

public struct PlaceholderContentView<Value>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public var body: Never { fatalError() }
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        _ = environment
        return .empty
    }
}

public protocol Transition {
    associatedtype Body: View
    @ViewBuilder func body(content: Self.Content, phase: TransitionPhase) -> Self.Body
    static var properties: TransitionProperties { get }
    typealias Content = PlaceholderContentView<Self>
}

extension Transition {
    public static var properties: TransitionProperties { TransitionProperties() }
}

public struct _AnimatedTransition<Base: Transition>: Transition {
    public let base: Base
    public let animation: Animation?

    internal init(base: Base, animation: Animation?) {
        self.base = base
        self.animation = animation
    }

    public func body(content: Content, phase: TransitionPhase) -> some View {
        _ = phase
        return content
    }
}

extension Transition {
    public func animation(_ animation: Animation?) -> some Transition {
        _AnimatedTransition(base: self, animation: animation)
    }
}

public struct OpacityTransition: Transition {
    public init() {}

    public func body(content: Content, phase: TransitionPhase) -> some View {
        content.opacity(phase.isIdentity ? 1.0 : 0.0)
    }
}

@usableFromInline
internal class AnyTransitionBox {
    @usableFromInline
    internal init() {}
}

@frozen
public struct AnyTransition {
    fileprivate let box: AnyTransitionBox

    public init<T: Transition>(_ transition: T) {
        _ = transition
        self.box = AnyTransitionBox()
    }
}

public protocol _ViewTraitKey {
    associatedtype Value
    static var defaultValue: Self.Value { get }
}

public struct TagValueTraitKey<V: Hashable>: _ViewTraitKey {
    public enum Value {
        case untagged
        case tagged(V)
    }

    public static var defaultValue: Value { .untagged }
}

internal protocol _EdenTagTraitExtractor {
    static func _edenExtractTag(from value: Any) -> AnyHashable?
}

internal func _edenUnwrapOptionalTag(_ value: Any) -> AnyHashable? {
    let mirror = Mirror(reflecting: value)
    if mirror.displayStyle == .optional {
        guard let child = mirror.children.first?.value else { return nil }
        return _edenUnwrapOptionalTag(child)
    }
    return value as? AnyHashable
}

extension TagValueTraitKey: _EdenTagTraitExtractor {
    internal static func _edenExtractTag(from value: Any) -> AnyHashable? {
        guard let typed = value as? Value else { return nil }
        switch typed {
        case .untagged:
            return nil
        case .tagged(let raw):
            return _edenUnwrapOptionalTag(raw)
        }
    }
}

public struct TransitionTraitKey: _ViewTraitKey {
    public static var defaultValue: AnyTransition? { nil }
}

public struct AccessibilityTraits: OptionSet, Sendable {
    public let rawValue: UInt64
    public init(rawValue: UInt64) { self.rawValue = rawValue }

    public static var isButton: AccessibilityTraits { AccessibilityTraits(rawValue: 1 << 0) }
    public static var isHeader: AccessibilityTraits { AccessibilityTraits(rawValue: 1 << 1) }
    public static var isSelected: AccessibilityTraits { AccessibilityTraits(rawValue: 1 << 2) }
    public static var isLink: AccessibilityTraits { AccessibilityTraits(rawValue: 1 << 3) }
    public static var isSearchField: AccessibilityTraits { AccessibilityTraits(rawValue: 1 << 4) }
    public static var isImage: AccessibilityTraits { AccessibilityTraits(rawValue: 1 << 5) }
    public static var updatesFrequently: AccessibilityTraits { AccessibilityTraits(rawValue: 1 << 6) }
    public static var isStaticText: AccessibilityTraits { AccessibilityTraits(rawValue: 1 << 7) }
}

public struct KeyboardShortcut: Equatable, Hashable, Sendable {
    internal let key: Character
    internal let modifiersRaw: Int

    public init(_ key: KeyEquivalent, modifiers: EventModifiers = .command) {
        self.key = key.character
        self.modifiersRaw = modifiers.rawValue
    }

    internal init(key: Character, modifiersRaw: Int) {
        self.key = key
        self.modifiersRaw = modifiersRaw
    }

    public static var defaultAction: KeyboardShortcut {
        KeyboardShortcut(key: "\r", modifiersRaw: 0)
    }

    public static var cancelAction: KeyboardShortcut {
        KeyboardShortcut(key: "\u{001B}", modifiersRaw: 0)
    }
}

extension View {
    public func symbolVariant(_ variant: SymbolVariants) -> some View {
        _ = variant
        return self
    }

    public func lineLimit(_ number: Int, reservesSpace: Bool) -> some View {
        _ModifiedView(content: self) { content, env in
            var next = env
            next.lineLimit = number
            let node = resolveViewToLayoutNode(content, environment: next)
            return node._edenReservingTextLinesSpace(reservesSpace)
        }
    }

    public func lineLimit(_ limit: ClosedRange<Int>) -> some View {
        lineLimit(limit.upperBound)
    }

    public func monospacedDigit() -> some View {
        self
    }

    public func listRowSeparator(_ visibility: Visibility, edges: VerticalEdge.Set = .all) -> some View {
        _ = visibility
        _ = edges
        return self
    }

    public func keyboardShortcut(_ shortcut: KeyboardShortcut) -> some View {
        _ModifiedView(content: self) { content, env in
            let node = resolveViewToLayoutNode(content, environment: env)
            return .keyboardShortcut(key: shortcut.key, modifiersRaw: shortcut.modifiersRaw, node)
        }
    }

    public func onDeleteCommand(perform action: (() -> Void)?) -> some View {
        _ = action
        return self
    }

    public func onExitCommand(perform action: (() -> Void)?) -> some View {
        _ = action
        return self
    }
}


private extension LayoutNode {
    func _edenReservingTextLinesSpace(_ reserves: Bool) -> LayoutNode {
        switch self {
        case .text(let str, let font, let color, let alignment, let lineLimit, let truncationMode, _):
            return .text(
                str,
                font: font,
                color: color,
                alignment: alignment,
                lineLimit: lineLimit,
                truncationMode: truncationMode,
                reservesSpace: reserves
            )
        case .group(let children):
            return .group(children.map { $0._edenReservingTextLinesSpace(reserves) })
        default:
            return self
        }
    }
}
