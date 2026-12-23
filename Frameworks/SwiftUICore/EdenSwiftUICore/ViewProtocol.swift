// SPDX-License-Identifier: MPL-2.0
// ViewProtocol.swift — SwiftUICore View protocol, ViewBuilder, primitive views,
// layout containers (VStack/HStack/ZStack), and modifiers.

import Foundation
import CoreGraphics

// MARK: - View Protocol & Graph ABI Placeholders

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _Graph {
    public init() {}
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _GraphValue<Value> {
    public init() {}
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _GraphInputs {
    public init() {}
}

// MARK: - Animatable

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public protocol Animatable {
    associatedtype AnimatableData: VectorArithmetic = EmptyAnimatableData
    var animatableData: Self.AnimatableData { get set }
    static func _makeAnimatable(value: inout _GraphValue<Self>, inputs: _GraphInputs)
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Animatable where Self: VectorArithmetic {
    public var animatableData: Self {
        get { self }
        set { self = newValue }
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Animatable where Self.AnimatableData == EmptyAnimatableData {
    public var animatableData: EmptyAnimatableData {
        get { EmptyAnimatableData() }
        set {}
    }

    public static func _makeAnimatable(value: inout _GraphValue<Self>, inputs: _GraphInputs) {
        _ = value
        _ = inputs
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Animatable {
    public static func _makeAnimatable(value: inout _GraphValue<Self>, inputs: _GraphInputs) {
        _ = value
        _ = inputs
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _ViewInputs {
    public init() {}
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _ViewOutputs {
    public init() {}
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _ViewListInputs {
    public init() {}
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _ViewListOutputs {
    public init() {}
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _ViewListCountInputs {
    public init() {}
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public protocol View {
    associatedtype Body: View
    @ViewBuilder var body: Self.Body { get }
    static func _makeView(view: _GraphValue<Self>, inputs: _ViewInputs) -> _ViewOutputs
    static func _makeViewList(view: _GraphValue<Self>, inputs: _ViewListInputs) -> _ViewListOutputs
    static func _viewListCount(inputs: _ViewListCountInputs) -> Int?
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension View {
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

    public static func _viewListCount(inputs: _ViewListCountInputs) -> Int? {
        _ = inputs
        return nil
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Never: View {
    public typealias Body = Never
    public var body: Never { fatalError("Never.body should never be called") }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Optional: View where Wrapped: View {
    public typealias Body = Never
    public var body: Never { fatalError() }
}

extension Optional: _LayoutNodeConvertible where Wrapped: View {
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        guard let wrapped = self else { return .empty }
        return resolveViewToLayoutNode(wrapped, environment: environment)
    }
}

public protocol _LayoutNodeConvertible {
    func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode
}

public func resolveViewToLayoutNode<V: View>(_ view: V, environment: EnvironmentValues) -> LayoutNode {
    if let convertible = view as? _LayoutNodeConvertible {
        return convertible._makeLayoutNode(environment: environment)
    }
    let prevPath = ActiveEvaluationContext.currentPath
    let prevSlot = ActiveEvaluationContext.stateSlotIndex
    let prevEnv = ActiveEvaluationContext.currentEnvironment

    ActiveEvaluationContext.currentPath = prevPath + [String(describing: V.self)]
    ActiveEvaluationContext.stateSlotIndex = 0
    ActiveEvaluationContext.currentEnvironment = environment

    defer {
        ActiveEvaluationContext.currentPath = prevPath
        ActiveEvaluationContext.stateSlotIndex = prevSlot
        ActiveEvaluationContext.currentEnvironment = prevEnv
    }

    return resolveViewToLayoutNode(view.body, environment: environment)
}

// MARK: - EmptyView, TupleView, ConditionalContent, AnyView, Group, ForEach

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct EmptyView: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public init() {}
    public var body: Never { fatalError() }
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode { .empty }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct TupleView<T>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public var value: T
    public init(_ value: T) { self.value = value }
    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let children = extractChildren(environment: environment)
        return .group(children)
    }

    public func extractChildren(environment: EnvironmentValues) -> [LayoutNode] {
        var result: [LayoutNode] = []
        let mirror = Mirror(reflecting: value)
        for (idx, child) in mirror.children.enumerated() {
            if let v = child.value as? any View {
                let prevPath = ActiveEvaluationContext.currentPath
                ActiveEvaluationContext.currentPath = prevPath + ["tuple[\(idx)]"]
                let node = _resolveExistentialView(v, environment: environment)
                ActiveEvaluationContext.currentPath = prevPath
                if case .group(let nested) = node {
                    result.append(contentsOf: nested)
                } else if case .empty = node {
                    continue
                } else {
                    result.append(node)
                }
            }
        }
        return result
    }
}

private func _resolveExistentialView<V: View>(_ view: V, environment: EnvironmentValues) -> LayoutNode {
    resolveViewToLayoutNode(view, environment: environment)
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _ConditionalContent<TrueContent, FalseContent> {
    public enum Storage {
        case trueContent(TrueContent)
        case falseContent(FalseContent)
    }
    public let storage: Storage
    public init(storage: Storage) { self.storage = storage }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension _ConditionalContent: View where TrueContent: View, FalseContent: View {
    public typealias Body = Never
    public var body: Never { fatalError() }
}

extension _ConditionalContent: _LayoutNodeConvertible where TrueContent: View, FalseContent: View {
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        switch storage {
        case .trueContent(let v):
            return resolveViewToLayoutNode(v, environment: environment)
        case .falseContent(let v):
            return resolveViewToLayoutNode(v, environment: environment)
        }
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct AnyView: View, _LayoutNodeConvertible {
    public typealias Body = Never
    private let builder: (EnvironmentValues) -> LayoutNode

    public init<V: View>(_ view: V) {
        self.builder = { env in resolveViewToLayoutNode(view, environment: env) }
    }

    public var body: Never { fatalError() }
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode { builder(environment) }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Group<Content> {
    public let content: Content
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Group: View where Content: View {
    public typealias Body = Never
    public init(@ViewBuilder content: () -> Content) { self.content = content() }
    public var body: Never { fatalError() }
}

extension Group: _LayoutNodeConvertible where Content: View {
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(content, environment: environment)
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct ForEach<Data: RandomAccessCollection, ID: Hashable, Content> {
    public var data: Data
    public var id: KeyPath<Data.Element, ID>
    public var content: (Data.Element) -> Content

    public init(_data data: Data, id: KeyPath<Data.Element, ID>, content: @escaping (Data.Element) -> Content) {
        self.data = data
        self.id = id
        self.content = content
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension ForEach: View where Content: View {
    public typealias Body = Never

    public init(_ data: Data, id: KeyPath<Data.Element, ID>, @ViewBuilder content: @escaping (Data.Element) -> Content) {
        self.data = data
        self.id = id
        self.content = content
    }

    public var body: Never { fatalError() }
}

extension ForEach: _LayoutNodeConvertible where Content: View {
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        var nodes: [LayoutNode] = []
        for (idx, item) in data.enumerated() {
            let prevPath = ActiveEvaluationContext.currentPath
            ActiveEvaluationContext.currentPath = prevPath + ["forEach[\(idx)]"]
            nodes.append(resolveViewToLayoutNode(content(item), environment: environment))
            ActiveEvaluationContext.currentPath = prevPath
        }
        return .group(nodes)
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension ForEach where Data.Element: Identifiable, ID == Data.Element.ID, Content: View {
    public init(_ data: Data, @ViewBuilder content: @escaping (Data.Element) -> Content) {
        self.init(data, id: \.id, content: content)
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension ForEach where Data == Range<Int>, ID == Int, Content: View {
    public init(_ data: Range<Int>, @ViewBuilder content: @escaping (Int) -> Content) {
        self.init(data, id: \.self, content: content)
    }
}

// MARK: - ViewBuilder

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
@resultBuilder
public struct ViewBuilder {
    public static func buildBlock() -> EmptyView { EmptyView() }
    public static func buildBlock<Content: View>(_ content: Content) -> Content { content }
    public static func buildBlock<C0: View, C1: View>(_ c0: C0, _ c1: C1) -> TupleView<(C0, C1)> {
        TupleView((c0, c1))
    }
    public static func buildBlock<C0: View, C1: View, C2: View>(_ c0: C0, _ c1: C1, _ c2: C2) -> TupleView<(C0, C1, C2)> {
        TupleView((c0, c1, c2))
    }
    public static func buildBlock<C0: View, C1: View, C2: View, C3: View>(_ c0: C0, _ c1: C1, _ c2: C2, _ c3: C3) -> TupleView<(C0, C1, C2, C3)> {
        TupleView((c0, c1, c2, c3))
    }
    public static func buildBlock<C0: View, C1: View, C2: View, C3: View, C4: View>(_ c0: C0, _ c1: C1, _ c2: C2, _ c3: C3, _ c4: C4) -> TupleView<(C0, C1, C2, C3, C4)> {
        TupleView((c0, c1, c2, c3, c4))
    }
    public static func buildBlock<C0: View, C1: View, C2: View, C3: View, C4: View, C5: View>(_ c0: C0, _ c1: C1, _ c2: C2, _ c3: C3, _ c4: C4, _ c5: C5) -> TupleView<(C0, C1, C2, C3, C4, C5)> {
        TupleView((c0, c1, c2, c3, c4, c5))
    }
    public static func buildBlock<C0: View, C1: View, C2: View, C3: View, C4: View, C5: View, C6: View>(_ c0: C0, _ c1: C1, _ c2: C2, _ c3: C3, _ c4: C4, _ c5: C5, _ c6: C6) -> TupleView<(C0, C1, C2, C3, C4, C5, C6)> {
        TupleView((c0, c1, c2, c3, c4, c5, c6))
    }
    public static func buildBlock<C0: View, C1: View, C2: View, C3: View, C4: View, C5: View, C6: View, C7: View>(_ c0: C0, _ c1: C1, _ c2: C2, _ c3: C3, _ c4: C4, _ c5: C5, _ c6: C6, _ c7: C7) -> TupleView<(C0, C1, C2, C3, C4, C5, C6, C7)> {
        TupleView((c0, c1, c2, c3, c4, c5, c6, c7))
    }
    public static func buildBlock<C0: View, C1: View, C2: View, C3: View, C4: View, C5: View, C6: View, C7: View, C8: View>(_ c0: C0, _ c1: C1, _ c2: C2, _ c3: C3, _ c4: C4, _ c5: C5, _ c6: C6, _ c7: C7, _ c8: C8) -> TupleView<(C0, C1, C2, C3, C4, C5, C6, C7, C8)> {
        TupleView((c0, c1, c2, c3, c4, c5, c6, c7, c8))
    }
    public static func buildBlock<C0: View, C1: View, C2: View, C3: View, C4: View, C5: View, C6: View, C7: View, C8: View, C9: View>(_ c0: C0, _ c1: C1, _ c2: C2, _ c3: C3, _ c4: C4, _ c5: C5, _ c6: C6, _ c7: C7, _ c8: C8, _ c9: C9) -> TupleView<(C0, C1, C2, C3, C4, C5, C6, C7, C8, C9)> {
        TupleView((c0, c1, c2, c3, c4, c5, c6, c7, c8, c9))
    }

    public static func buildOptional<Content: View>(_ content: Content?) -> _ConditionalContent<Content, EmptyView> {
        if let content {
            return _ConditionalContent(storage: .trueContent(content))
        } else {
            return _ConditionalContent(storage: .falseContent(EmptyView()))
        }
    }

    public static func buildEither<TrueContent: View, FalseContent: View>(first: TrueContent) -> _ConditionalContent<TrueContent, FalseContent> {
        _ConditionalContent(storage: .trueContent(first))
    }

    public static func buildEither<TrueContent: View, FalseContent: View>(second: FalseContent) -> _ConditionalContent<TrueContent, FalseContent> {
        _ConditionalContent(storage: .falseContent(second))
    }
}

// MARK: - Primitive Views (Text, Image, Color, Spacer, Divider, Shapes, Button)

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Text: View, _LayoutNodeConvertible {
    public typealias Body = Never

    public enum TruncationMode: Hashable, CaseIterable, Sendable {
        case head
        case tail
        case middle
    }

    @available(macOS 14.0, *)
    public struct Scale: Equatable, Hashable, Sendable {
        private let rawValue: Int
        private init(rawValue: Int) { self.rawValue = rawValue }

        public static let `default` = Scale(rawValue: 0)
        public static let secondary = Scale(rawValue: 1)
    }

    public struct LineStyle: Equatable, Hashable, Sendable {
        private let rawValue: Int
        private init(rawValue: Int) { self.rawValue = rawValue }

        public static let single = LineStyle(rawValue: 1)
    }

    public let string: String
    public var fontOverride: Font?
    public var colorOverride: Color?
    public var alignment: TextAlignment = .leading
    public var lineLimit: Int? = nil
    public var isItalic: Bool = false
    public var kerningValue: CGFloat = 0

    @_disfavoredOverload
    public init<S: StringProtocol>(_ content: S) {
        self.string = String(content)
    }

    public init(verbatim content: String) {
        self.string = content
    }

    public init(
        _ key: LocalizedStringKey,
        tableName: String? = nil,
        bundle: Bundle? = nil,
        comment: StaticString? = nil
    ) {
        _ = comment
        if let b = bundle {
            let localized = b.localizedString(forKey: key.key, value: key.resolvedString, table: tableName)
            self.string = localized == key.key ? key.resolvedString : localized
        } else {
            self.string = key.resolvedString
        }
    }

    @available(macOS 12.0, *)
    public init<F: FormatStyle>(_ input: F.FormatInput, format: F) where F.FormatInput: Equatable, F.FormatOutput == String {
        self.string = format.format(input)
    }

    public var body: Never { fatalError() }

    public func font(_ font: Font?) -> Text {
        var copy = self
        copy.fontOverride = font
        return copy
    }

    public func bold() -> Text {
        var copy = self
        copy.fontOverride = (copy.fontOverride ?? .body).bold()
        return copy
    }

    @available(macOS 13.0, *)
    public func bold(_ isActive: Bool) -> Text {
        isActive ? bold() : self
    }

    public func italic() -> Text {
        var copy = self
        copy.isItalic = true
        return copy
    }

    @available(macOS 13.0, *)
    public func italic(_ isActive: Bool) -> Text {
        var copy = self
        copy.isItalic = isActive
        return copy
    }

    public func monospacedDigit() -> Text {
        var copy = self
        copy.fontOverride = (copy.fontOverride ?? .body).monospacedDigit()
        return copy
    }

    public func kerning(_ kerning: CGFloat) -> Text {
        var copy = self
        copy.kerningValue = kerning
        return copy
    }

    @available(macOS 14.0, *)
    public func textScale(_ scale: Text.Scale, isEnabled: Bool = true) -> Text {
        _ = scale
        _ = isEnabled
        return self
    }

    public func fontWeight(_ weight: Font.Weight?) -> Text {
        var copy = self
        if let weight {
            copy.fontOverride = (copy.fontOverride ?? .body).weight(weight)
        }
        return copy
    }

    public func foregroundColor(_ color: Color?) -> Text {
        var copy = self
        copy.colorOverride = color
        return copy
    }

    @available(macOS 14.0, *)
    public func foregroundStyle<S: ShapeStyle>(_ style: S) -> Text {
        if let color = style as? Color {
            return foregroundColor(color)
        }
        return self
    }

    @available(macOS 12.0, *)
    public func accessibilityLabel(_ label: Text) -> Text {
        _ = label
        return self
    }

    @available(macOS 12.0, *)
    public func accessibilityLabel(_ labelKey: LocalizedStringKey) -> Text {
        _ = labelKey
        return self
    }

    @available(macOS 12.0, *)
    @_disfavoredOverload
    public func accessibilityLabel<S: StringProtocol>(_ label: S) -> Text {
        _ = label
        return self
    }

    @available(macOS 12.0, *)
    public func accessibilityHeading(_ level: AccessibilityHeadingLevel) -> Text {
        _ = level
        return self
    }

    @available(macOS 12.0, *)
    public func accessibilityTextContentType(_ value: AccessibilityTextContentType) -> Text {
        _ = value
        return self
    }

    @available(macOS 12.0, *)
    public func speechSpellsOutCharacters(_ value: Bool = true) -> Text {
        _ = value
        return self
    }

    @available(macOS 12.0, *)
    public func speechAlwaysIncludesPunctuation(_ value: Bool = true) -> Text {
        _ = value
        return self
    }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let resolvedFont = fontOverride ?? environment.font ?? .body
        let resolvedColor = colorOverride ?? environment.foregroundColor ?? .primary
        return .text(string, font: resolvedFont, color: resolvedColor, alignment: alignment, lineLimit: lineLimit)
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension LocalizedStringKey.StringInterpolation {
    public mutating func appendInterpolation(_ text: Text) {
        segments.append(text.string)
        keySegments.append("%@")
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Image: View, _LayoutNodeConvertible {
    public typealias Body = Never

    public enum Scale: Hashable, CaseIterable, Sendable {
        case small
        case medium
        case large
    }

    public enum ResizingMode: Hashable, Sendable {
        case tile
        case stretch
    }

    public enum Source: Equatable, Hashable, Sendable {
        case systemName(String)
    }

    public let source: Source
    public var isResizable: Bool = false
    public var renderingSize: CGFloat? = nil
    public var capInsets: EdgeInsets = EdgeInsets()
    public var resizingMode: ResizingMode = .stretch
    public var symbolRenderingModeValue: SymbolRenderingMode? = nil

    public init(systemName: String) {
        self.source = .systemName(systemName)
    }

    public var body: Never { fatalError() }

    public func resizable(
        capInsets: EdgeInsets = EdgeInsets(),
        resizingMode: Image.ResizingMode = .stretch
    ) -> Image {
        var copy = self
        copy.isResizable = true
        copy.capInsets = capInsets
        copy.resizingMode = resizingMode
        return copy
    }

    @available(macOS 12.0, *)
    public func symbolRenderingMode(_ mode: SymbolRenderingMode?) -> Image {
        var copy = self
        copy.symbolRenderingModeValue = mode
        return copy
    }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        switch source {
        case .systemName(let name):
            let pointSize = renderingSize ?? max(16, (environment.font ?? .body).size * 1.15)
            return .symbolImage(name: name, pointSize: pointSize, color: environment.foregroundColor ?? .primary, resizable: isResizable)
        }
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Color: View {
    public typealias Body = Never
    public var body: Never { fatalError() }
}

extension Color: _LayoutNodeConvertible {
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        .colorFill(self)
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Spacer: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let minLength: CGFloat

    public init(minLength: CGFloat? = nil) {
        self.minLength = minLength ?? 8
    }

    public var body: Never { fatalError() }
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        .spacer(minLength: minLength)
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Divider: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public init() {}
    public var body: Never { fatalError() }
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        .divider
    }
}

// MARK: - Shapes

public enum ClipShapeKind: Equatable, Hashable, Sendable {
    case rectangle
    case roundedRectangle(cornerRadius: CGFloat)
    case circle
    case capsule
}

public protocol _ClipShapeProvider {
    var _clipShapeKind: ClipShapeKind { get }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public protocol Shape: Animatable, View {
    func path(in rect: CGRect) -> Path

    @available(macOS 12.0, *)
    static var role: ShapeRole { get }

    @available(macOS 14.0, *)
    var layoutDirectionBehavior: LayoutDirectionBehavior { get }

    @available(macOS 13.0, *)
    func sizeThatFits(_ proposal: ProposedViewSize) -> CGSize
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Shape {
    @available(macOS 13.0, *)
    public func sizeThatFits(_ proposal: ProposedViewSize) -> CGSize {
        proposal.replacingUnspecifiedDimensions()
    }

    @available(macOS 12.0, *)
    public static var role: ShapeRole {
        .fill
    }

    @available(macOS 14.0, *)
    public var layoutDirectionBehavior: LayoutDirectionBehavior {
        .mirrors
    }

    public var body: _ShapeView<Self, ForegroundStyle> {
        _ShapeView(shape: self, style: ForegroundStyle())
    }

    @available(macOS 12.0, *)
    public static func _makeView(view: _GraphValue<Self>, inputs: _ViewInputs) -> _ViewOutputs {
        _ = view
        _ = inputs
        return _ViewOutputs()
    }

    @available(macOS 12.0, *)
    public static func _makeViewList(view: _GraphValue<Self>, inputs: _ViewListInputs) -> _ViewListOutputs {
        _ = view
        _ = inputs
        return _ViewListOutputs()
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public protocol InsettableShape: Shape {
    associatedtype InsetShape: InsettableShape
    func inset(by amount: CGFloat) -> Self.InsetShape
}

extension Shape {
    internal var _clipShapeKind: ClipShapeKind {
        (self as? _ClipShapeProvider)?._clipShapeKind ?? .rectangle
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Rectangle: InsettableShape, _ClipShapeProvider, _LayoutNodeConvertible {
    public struct _Inset: InsettableShape, Sendable {
        public typealias Body = Never
        public var amount: CGFloat
        public init(amount: CGFloat = 0) { self.amount = amount }
        public var body: Never { fatalError() }
        public func path(in rect: CGRect) -> Path { Path(rect.insetBy(dx: amount, dy: amount)) }
        public func inset(by amount: CGFloat) -> Rectangle._Inset { Rectangle._Inset(amount: self.amount + amount) }
    }
    public func inset(by amount: CGFloat) -> Rectangle._Inset {
        Rectangle._Inset(amount: amount)
    }
    public typealias Body = Never
    public init() {}
    public var body: Never { fatalError() }
    public func path(in rect: CGRect) -> Path { Path(rect) }
    public var _clipShapeKind: ClipShapeKind { .rectangle }
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        .shape(.rectangle, fill: environment.foregroundColor ?? .primary, stroke: nil, lineWidth: 0)
    }
    public func fill(_ color: Color) -> _FilledShapeView { _FilledShapeView(kind: .rectangle, fill: color) }
    public func stroke(_ color: Color, lineWidth: CGFloat = 1) -> _StrokedShapeView { _StrokedShapeView(kind: .rectangle, stroke: color, lineWidth: lineWidth) }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct RoundedRectangle: InsettableShape, _ClipShapeProvider, _LayoutNodeConvertible {
    public struct _Inset: InsettableShape, Sendable {
        public typealias Body = Never
        public var cornerRadius: CGFloat
        public var style: RoundedCornerStyle
        public var amount: CGFloat
        public init(cornerRadius: CGFloat = 0, style: RoundedCornerStyle = .circular, amount: CGFloat = 0) {
            self.cornerRadius = cornerRadius
            self.style = style
            self.amount = amount
        }
        public var body: Never { fatalError() }
        public func path(in rect: CGRect) -> Path {
            Path(roundedRect: rect.insetBy(dx: amount, dy: amount), cornerRadius: max(0, cornerRadius - amount), style: style)
        }
        public func inset(by amount: CGFloat) -> RoundedRectangle._Inset {
            RoundedRectangle._Inset(cornerRadius: cornerRadius, style: style, amount: self.amount + amount)
        }
    }
    public func inset(by amount: CGFloat) -> RoundedRectangle._Inset {
        RoundedRectangle._Inset(cornerRadius: cornerRadius, style: style, amount: amount)
    }
    public typealias Body = Never
    public let cornerRadius: CGFloat
    public let style: RoundedCornerStyle
    public init(cornerRadius: CGFloat, style: RoundedCornerStyle = .circular) {
        self.cornerRadius = cornerRadius
        self.style = style
    }
    public var body: Never { fatalError() }
    public func path(in rect: CGRect) -> Path { Path(roundedRect: rect, cornerRadius: cornerRadius, style: style) }
    public var _clipShapeKind: ClipShapeKind { .roundedRectangle(cornerRadius: cornerRadius) }
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        .shape(.roundedRectangle(cornerRadius: cornerRadius), fill: environment.foregroundColor ?? .primary, stroke: nil, lineWidth: 0)
    }
    public func fill(_ color: Color) -> _FilledShapeView { _FilledShapeView(kind: .roundedRectangle(cornerRadius: cornerRadius), fill: color) }
    public func stroke(_ color: Color, lineWidth: CGFloat = 1) -> _StrokedShapeView { _StrokedShapeView(kind: .roundedRectangle(cornerRadius: cornerRadius), stroke: color, lineWidth: lineWidth) }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Circle: InsettableShape, _ClipShapeProvider, _LayoutNodeConvertible {
    public struct _Inset: InsettableShape, Sendable {
        public typealias Body = Never
        public var amount: CGFloat
        public init(amount: CGFloat = 0) { self.amount = amount }
        public var body: Never { fatalError() }
        public func path(in rect: CGRect) -> Path { Path(ellipseIn: rect.insetBy(dx: amount, dy: amount)) }
        public func inset(by amount: CGFloat) -> Circle._Inset { Circle._Inset(amount: self.amount + amount) }
    }
    public func inset(by amount: CGFloat) -> Circle._Inset {
        Circle._Inset(amount: amount)
    }
    public typealias Body = Never
    public init() {}
    public var body: Never { fatalError() }
    public func path(in rect: CGRect) -> Path { Path(ellipseIn: rect) }
    public var _clipShapeKind: ClipShapeKind { .circle }
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        .shape(.circle, fill: environment.foregroundColor ?? .primary, stroke: nil, lineWidth: 0)
    }
    public func fill(_ color: Color) -> _FilledShapeView { _FilledShapeView(kind: .circle, fill: color) }
    public func stroke(_ color: Color, lineWidth: CGFloat = 1) -> _StrokedShapeView { _StrokedShapeView(kind: .circle, stroke: color, lineWidth: lineWidth) }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Capsule: Shape, _ClipShapeProvider, _LayoutNodeConvertible {
    public typealias Body = Never
    public init() {}
    public var body: Never { fatalError() }
    public func path(in rect: CGRect) -> Path { Path(roundedRect: rect, cornerRadius: min(rect.width, rect.height) * 0.5) }
    public var _clipShapeKind: ClipShapeKind { .capsule }
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        .shape(.capsule, fill: environment.foregroundColor ?? .primary, stroke: nil, lineWidth: 0)
    }
    public func fill(_ color: Color) -> _FilledShapeView { _FilledShapeView(kind: .capsule, fill: color) }
    public func stroke(_ color: Color, lineWidth: CGFloat = 1) -> _StrokedShapeView { _StrokedShapeView(kind: .capsule, stroke: color, lineWidth: lineWidth) }
}

public struct _FilledShapeView: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let kind: ClipShapeKind
    public let fill: Color
    public var body: Never { fatalError() }
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        .shape(kind, fill: fill, stroke: nil, lineWidth: 0)
    }
}

public struct _StrokedShapeView: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let kind: ClipShapeKind
    public let stroke: Color
    public let lineWidth: CGFloat
    public var body: Never { fatalError() }
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        .shape(kind, fill: nil, stroke: stroke, lineWidth: lineWidth)
    }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _ShapeView<Content: Shape, Style: ShapeStyle>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public var shape: Content
    public var style: Style

    public init(shape: Content, style: Style) {
        self.shape = shape
        self.style = style
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let fill = (style as? Color) ?? environment.foregroundColor ?? .primary
        return .shape(shape._clipShapeKind, fill: fill, stroke: nil, lineWidth: 0)
    }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _StrokedShape<S: Shape>: Shape, _ClipShapeProvider, _LayoutNodeConvertible {
    public typealias Body = Never
    public var shape: S
    public var style: StrokeStyle

    public init(shape: S, style: StrokeStyle) {
        self.shape = shape
        self.style = style
    }

    public var body: Never { fatalError() }
    public func path(in rect: CGRect) -> Path { shape.path(in: rect) }
    public var _clipShapeKind: ClipShapeKind { shape._clipShapeKind }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        .shape(shape._clipShapeKind, fill: nil, stroke: environment.foregroundColor ?? .primary, lineWidth: style.lineWidth)
    }
}

// MARK: - GeometryProxy, GeometryReader, Stack Layouts, VariadicView

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct GeometryProxy {
    private let _size: CGSize
    public let safeAreaInsets: EdgeInsets

    public init(size: CGSize = .zero, safeAreaInsets: EdgeInsets = EdgeInsets()) {
        self._size = size
        self.safeAreaInsets = safeAreaInsets
    }

    public var size: CGSize { _size }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct GeometryReader<Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public var content: (GeometryProxy) -> Content

    public init(@ViewBuilder content: @escaping (GeometryProxy) -> Content) {
        self.content = content
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let proxy = GeometryProxy(size: CGSize(width: 320, height: 240))
        return resolveViewToLayoutNode(content(proxy), environment: environment)
    }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _HStackLayout {
    public var alignment: VerticalAlignment
    public var spacing: CGFloat?

    public init(alignment: VerticalAlignment = .center, spacing: CGFloat? = nil) {
        self.alignment = alignment
        self.spacing = spacing
    }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _VStackLayout {
    public var alignment: HorizontalAlignment
    public var spacing: CGFloat?

    public init(alignment: HorizontalAlignment = .center, spacing: CGFloat? = nil) {
        self.alignment = alignment
        self.spacing = spacing
    }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _ZStackLayout {
    public var alignment: Alignment

    public init(alignment: Alignment = .center) {
        self.alignment = alignment
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public enum _VariadicView {
    public struct Children: RandomAccessCollection {
        public typealias Element = AnyView
        public typealias Index = Int

        public var startIndex: Int { 0 }
        public var endIndex: Int { 0 }

        public subscript(position: Int) -> AnyView {
            fatalError("Empty _VariadicView.Children")
        }
    }

    @frozen
    public struct Tree<Root, Content> {
        public var root: Root
        public var content: Content

        public init(_ root: Root, @ViewBuilder content: () -> Content) {
            self.root = root
            self.content = content()
        }
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public protocol _VariadicView_Root {
    static var _viewListOptions: Int { get }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension _VariadicView_Root {
    public static var _viewListOptions: Int { 0 }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public protocol _VariadicView_ViewRoot: _VariadicView_Root {
    associatedtype Body: View
    @ViewBuilder func body(children: _VariadicView.Children) -> Self.Body
    static func _makeView(
        root: _GraphValue<Self>,
        inputs: _ViewInputs,
        body: (_Graph, _ViewInputs) -> _ViewListOutputs
    ) -> _ViewOutputs
    static func _makeViewList(
        root: _GraphValue<Self>,
        inputs: _ViewListInputs,
        body: @escaping (_Graph, _ViewListInputs) -> _ViewListOutputs
    ) -> _ViewListOutputs
    static func _viewListCount(
        inputs: _ViewListCountInputs,
        body: (_ViewListCountInputs) -> Int?
    ) -> Int?
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension _VariadicView_ViewRoot {
    public static func _makeView(
        root: _GraphValue<Self>,
        inputs: _ViewInputs,
        body: (_Graph, _ViewInputs) -> _ViewListOutputs
    ) -> _ViewOutputs {
        _ = root
        _ = body(_Graph(), inputs)
        return _ViewOutputs()
    }

    public static func _makeViewList(
        root: _GraphValue<Self>,
        inputs: _ViewListInputs,
        body: @escaping (_Graph, _ViewListInputs) -> _ViewListOutputs
    ) -> _ViewListOutputs {
        _ = root
        return body(_Graph(), inputs)
    }

    public static func _viewListCount(
        inputs: _ViewListCountInputs,
        body: (_ViewListCountInputs) -> Int?
    ) -> Int? {
        body(inputs)
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension _VariadicView_ViewRoot where Body == Never {
    public func body(children: _VariadicView.Children) -> Never {
        _ = children
        fatalError("_VariadicView_ViewRoot.body should never be called")
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension _VariadicView.Tree: View where Root: _VariadicView_ViewRoot, Content: View {
    public typealias Body = Never
    public var body: Never { fatalError() }
}

extension _VariadicView.Tree: _LayoutNodeConvertible where Root: _VariadicView_ViewRoot, Content: View {
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(content, environment: environment)
    }
}

// MARK: - Layout, LayoutSubview, LayoutSubviews & _LayoutRoot

@available(macOS 13.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct LayoutSubview: Equatable, Sendable {
    private let id: Int
    private let idealSize: CGSize
    public var priority: Double
    public var spacing: ViewSpacing

    public init(id: Int = 0, idealSize: CGSize = .zero, priority: Double = 0, spacing: ViewSpacing = ViewSpacing()) {
        self.id = id
        self.idealSize = idealSize
        self.priority = priority
        self.spacing = spacing
    }

    public func sizeThatFits(_ proposal: ProposedViewSize) -> CGSize {
        proposal.replacingUnspecifiedDimensions(by: idealSize)
    }

    public func place(at position: CGPoint, anchor: UnitPoint = .topLeading, proposal: ProposedViewSize) {
        _ = position
        _ = anchor
        _ = proposal
    }

    public static func == (lhs: LayoutSubview, rhs: LayoutSubview) -> Bool {
        lhs.id == rhs.id
    }
}

@available(macOS 13.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct LayoutSubviews: Equatable, RandomAccessCollection, Sendable {
    public typealias Element = LayoutSubview
    public typealias Index = Int
    public typealias SubSequence = LayoutSubviews

    private var storage: [LayoutSubview]
    public var layoutDirection: LayoutDirection

    public init(_ subviews: [LayoutSubview] = [], layoutDirection: LayoutDirection = .leftToRight) {
        self.storage = subviews
        self.layoutDirection = layoutDirection
    }

    public var startIndex: Int { storage.startIndex }
    public var endIndex: Int { storage.endIndex }

    public subscript(index: Int) -> LayoutSubview {
        storage[index]
    }

    public subscript(bounds: Range<Int>) -> LayoutSubviews {
        LayoutSubviews(Array(storage[bounds]), layoutDirection: layoutDirection)
    }

    public subscript<S: Sequence>(indices: S) -> LayoutSubviews where S.Element == Int {
        LayoutSubviews(indices.map { storage[$0] }, layoutDirection: layoutDirection)
    }
}

@available(macOS 13.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public protocol Layout: Animatable {
    static var layoutProperties: LayoutProperties { get }
    associatedtype Cache = Void
    typealias Subviews = LayoutSubviews

    func makeCache(subviews: Self.Subviews) -> Self.Cache
    func updateCache(_ cache: inout Self.Cache, subviews: Self.Subviews)
    func spacing(subviews: Self.Subviews, cache: inout Self.Cache) -> ViewSpacing
    func sizeThatFits(proposal: ProposedViewSize, subviews: Self.Subviews, cache: inout Self.Cache) -> CGSize
    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Self.Subviews, cache: inout Self.Cache)
    func explicitAlignment(
        of guide: HorizontalAlignment,
        in bounds: CGRect,
        proposal: ProposedViewSize,
        subviews: Self.Subviews,
        cache: inout Self.Cache
    ) -> CGFloat?
    func explicitAlignment(
        of guide: VerticalAlignment,
        in bounds: CGRect,
        proposal: ProposedViewSize,
        subviews: Self.Subviews,
        cache: inout Self.Cache
    ) -> CGFloat?
    @available(macOS 14.0, *)
    static func _makeLayoutView(
        root: _GraphValue<Self>,
        inputs: _ViewInputs,
        body: (_Graph, _ViewInputs) -> _ViewListOutputs
    ) -> _ViewOutputs
}

@available(macOS 13.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Layout {
    public static var layoutProperties: LayoutProperties {
        LayoutProperties()
    }

    public func updateCache(_ cache: inout Self.Cache, subviews: Self.Subviews) {
        cache = makeCache(subviews: subviews)
    }

    public func spacing(subviews: Self.Subviews, cache: inout Self.Cache) -> ViewSpacing {
        _ = cache
        var result = ViewSpacing.zero
        for subview in subviews {
            result.formUnion(subview.spacing)
        }
        return result
    }

    public func explicitAlignment(
        of guide: HorizontalAlignment,
        in bounds: CGRect,
        proposal: ProposedViewSize,
        subviews: Self.Subviews,
        cache: inout Self.Cache
    ) -> CGFloat? {
        _ = guide
        _ = bounds
        _ = proposal
        _ = subviews
        _ = cache
        return nil
    }

    public func explicitAlignment(
        of guide: VerticalAlignment,
        in bounds: CGRect,
        proposal: ProposedViewSize,
        subviews: Self.Subviews,
        cache: inout Self.Cache
    ) -> CGFloat? {
        _ = guide
        _ = bounds
        _ = proposal
        _ = subviews
        _ = cache
        return nil
    }

    @available(macOS 14.0, *)
    public static func _makeLayoutView(
        root: _GraphValue<Self>,
        inputs: _ViewInputs,
        body: (_Graph, _ViewInputs) -> _ViewListOutputs
    ) -> _ViewOutputs {
        _ = root
        _ = body(_Graph(), inputs)
        return _ViewOutputs()
    }

    public func callAsFunction<V: View>(@ViewBuilder _ content: () -> V) -> some View {
        _VariadicView.Tree(_LayoutRoot(self)) { content() }
    }
}

@available(macOS 13.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Layout where Self.Cache == Void {
    public func makeCache(subviews: Self.Subviews) -> Self.Cache {
        _ = subviews
        return ()
    }
}

@frozen
@available(macOS 13.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct _LayoutRoot<L: Layout>: _VariadicView_ViewRoot {
    public typealias Body = Never
    public var layout: L

    public init(_ layout: L) {
        self.layout = layout
    }

    public static func _makeView(
        root: _GraphValue<_LayoutRoot<L>>,
        inputs: _ViewInputs,
        body: (_Graph, _ViewInputs) -> _ViewListOutputs
    ) -> _ViewOutputs {
        _ = root
        _ = body(_Graph(), inputs)
        return _ViewOutputs()
    }
}

// MARK: - Button

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct Button<Label: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let action: () -> Void
    public let label: Label
    public var identifier: String?

    public init(action: @escaping () -> Void, @ViewBuilder label: () -> Label) {
        self.action = action
        self.label = label()
    }

    public init(_ title: String, action: @escaping () -> Void) where Label == Text {
        self.action = action
        self.label = Text(title)
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        var childEnv = environment
        let style = environment.buttonStyleKind
        if style == .borderedProminent || style == .automatic {
            childEnv.foregroundColor = .white
            childEnv.font = Font.system(size: 13.5, weight: .semibold)
        } else if style == .bordered {
            childEnv.foregroundColor = .primary
            childEnv.font = Font.system(size: 13.5, weight: .medium)
        }
        let childNode = resolveViewToLayoutNode(label, environment: childEnv)
        return .button(label: childNode, style: style, action: action, identifier: identifier)
    }
}

// MARK: - Stacks (VStack, HStack, ZStack)

private func flattenGroupChildren(_ node: LayoutNode) -> [LayoutNode] {
    switch node {
    case .empty:
        return []
    case .group(let children):
        return children.flatMap(flattenGroupChildren)
    default:
        return [node]
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct VStack<Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let alignment: HorizontalAlignment
    public let spacing: CGFloat
    public let content: Content

    public init(alignment: HorizontalAlignment = .center, spacing: CGFloat? = nil, @ViewBuilder content: () -> Content) {
        self.alignment = alignment
        self.spacing = spacing ?? 8
        self.content = content()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let raw = resolveViewToLayoutNode(content, environment: environment)
        return .vstack(alignment: alignment, spacing: spacing, children: flattenGroupChildren(raw))
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct HStack<Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let alignment: VerticalAlignment
    public let spacing: CGFloat
    public let content: Content

    public init(alignment: VerticalAlignment = .center, spacing: CGFloat? = nil, @ViewBuilder content: () -> Content) {
        self.alignment = alignment
        self.spacing = spacing ?? 8
        self.content = content()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let raw = resolveViewToLayoutNode(content, environment: environment)
        return .hstack(alignment: alignment, spacing: spacing, children: flattenGroupChildren(raw))
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
public struct ZStack<Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let alignment: Alignment
    public let content: Content

    public init(alignment: Alignment = .center, @ViewBuilder content: () -> Content) {
        self.alignment = alignment
        self.content = content()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let raw = resolveViewToLayoutNode(content, environment: environment)
        return .zstack(alignment: alignment, children: flattenGroupChildren(raw))
    }
}

// MARK: - View Modifiers

public struct _ModifiedView<Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let content: Content
    public let transform: (Content, EnvironmentValues) -> LayoutNode

    public init(content: Content, transform: @escaping (Content, EnvironmentValues) -> LayoutNode) {
        self.content = content
        self.transform = transform
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        transform(content, environment)
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension View {
    public func padding(_ insets: EdgeInsets) -> _ModifiedView<Self> {
        _ModifiedView(content: self) { content, env in
            .padding(insets, resolveViewToLayoutNode(content, environment: env))
        }
    }

    public func padding(_ edges: Edge.Set = .all, _ length: CGFloat? = nil) -> some View {
        let v = length ?? 16
        let insets = EdgeInsets(
            top: edges.contains(.top) ? v : 0,
            leading: edges.contains(.leading) ? v : 0,
            bottom: edges.contains(.bottom) ? v : 0,
            trailing: edges.contains(.trailing) ? v : 0
        )
        return padding(insets)
    }

    public func padding(_ length: CGFloat) -> some View {
        padding(.all, length)
    }

    public func frame(
        width: CGFloat? = nil,
        height: CGFloat? = nil,
        alignment: Alignment = .center
    ) -> some View {
        _ModifiedView(content: self) { content, env in
            .frame(
                width: width, height: height,
                minWidth: nil, maxWidth: nil, minHeight: nil, maxHeight: nil,
                alignment: alignment,
                child: resolveViewToLayoutNode(content, environment: env)
            )
        }
    }

    public func frame(
        minWidth: CGFloat? = nil,
        idealWidth: CGFloat? = nil,
        maxWidth: CGFloat? = nil,
        minHeight: CGFloat? = nil,
        idealHeight: CGFloat? = nil,
        maxHeight: CGFloat? = nil,
        alignment: Alignment = .center
    ) -> _ModifiedView<Self> {
        _ = idealWidth
        _ = idealHeight
        return _ModifiedView(content: self) { content, env in
            .frame(
                width: nil, height: nil,
                minWidth: minWidth, maxWidth: maxWidth,
                minHeight: minHeight, maxHeight: maxHeight,
                alignment: alignment,
                child: resolveViewToLayoutNode(content, environment: env)
            )
        }
    }

    public func font(_ font: Font?) -> _ModifiedView<Self> {
        _ModifiedView(content: self) { content, env in
            var next = env
            if let font { next.font = font }
            return resolveViewToLayoutNode(content, environment: next)
        }
    }

    public func foregroundColor(_ color: Color?) -> _ModifiedView<Self> {
        _ModifiedView(content: self) { content, env in
            var next = env
            if let color { next.foregroundColor = color }
            return resolveViewToLayoutNode(content, environment: next)
        }
    }

    public func foregroundStyle(_ color: Color) -> _ModifiedView<Self> {
        foregroundColor(color)
    }

    public func background(_ color: Color) -> _ModifiedView<Self> {
        _ModifiedView(content: self) { content, env in
            .background(
                background: .colorFill(color),
                child: resolveViewToLayoutNode(content, environment: env)
            )
        }
    }

    public func background(_ material: Material) -> _ModifiedView<Self> {
        _ModifiedView(content: self) { content, env in
            .background(
                background: .material(material, cornerRadius: 0),
                child: resolveViewToLayoutNode(content, environment: env)
            )
        }
    }

    public func background<S: Shape>(_ material: Material, in shape: S) -> _ModifiedView<Self> {
        let radius: CGFloat
        switch shape._clipShapeKind {
        case .roundedRectangle(let r): radius = r
        case .capsule: radius = 999
        case .circle: radius = 999
        case .rectangle: radius = 0
        }
        return _ModifiedView(content: self) { content, env in
            .background(
                background: .material(material, cornerRadius: radius),
                child: resolveViewToLayoutNode(content, environment: env)
            )
        }
    }

    public func background<V: View>(alignment: Alignment = .center, @ViewBuilder content bg: @escaping () -> V) -> _ModifiedView<Self> {
        _ = alignment
        return _ModifiedView(content: self) { content, env in
            .background(
                background: resolveViewToLayoutNode(bg(), environment: env),
                child: resolveViewToLayoutNode(content, environment: env)
            )
        }
    }

    public func overlay<V: View>(alignment: Alignment = .center, @ViewBuilder content: () -> V) -> some View {
        _ = alignment
        let ov = content()
        return _ModifiedView(content: self) { base, env in
            .overlay(
                overlay: resolveViewToLayoutNode(ov, environment: env),
                child: resolveViewToLayoutNode(base, environment: env)
            )
        }
    }

    public func overlay<Overlay: View>(_ overlay: Overlay, alignment: Alignment = .center) -> some View {
        _ = alignment
        return _ModifiedView(content: self) { base, env in
            .overlay(
                overlay: resolveViewToLayoutNode(overlay, environment: env),
                child: resolveViewToLayoutNode(base, environment: env)
            )
        }
    }

    public func cornerRadius(_ radius: CGFloat) -> _ModifiedView<Self> {
        _ModifiedView(content: self) { content, env in
            .clip(.roundedRectangle(cornerRadius: radius), resolveViewToLayoutNode(content, environment: env))
        }
    }

    public func clipShape<S: Shape>(_ shape: S, style: FillStyle = FillStyle()) -> some View {
        _ = style
        return _ModifiedView(content: self) { content, env in
            .clip(shape._clipShapeKind, resolveViewToLayoutNode(content, environment: env))
        }
    }

    public func disabled(_ disabled: Bool) -> some View {
        _ = disabled
        return self
    }

    public func shadow(color: Color = Color.black.opacity(0.18), radius: CGFloat, x: CGFloat = 0, y: CGFloat = 0) -> _ModifiedView<Self> {
        _ModifiedView(content: self) { content, env in
            .shadow(color: color, radius: radius, x: x, y: y, child: resolveViewToLayoutNode(content, environment: env))
        }
    }

    public func opacity(_ opacity: Double) -> _ModifiedView<Self> {
        _ModifiedView(content: self) { content, env in
            .opacity(CGFloat(opacity), resolveViewToLayoutNode(content, environment: env))
        }
    }

    public func environment<V>(_ keyPath: WritableKeyPath<EnvironmentValues, V>, _ value: V) -> _ModifiedView<Self> {
        _ModifiedView(content: self) { content, env in
            var next = env
            next[keyPath: keyPath] = value
            return resolveViewToLayoutNode(content, environment: next)
        }
    }

    public func preferredColorScheme(_ colorScheme: ColorScheme?) -> _ModifiedView<Self> {
        _ModifiedView(content: self) { content, env in
            var next = env
            if let colorScheme { next.colorScheme = colorScheme }
            return resolveViewToLayoutNode(content, environment: next)
        }
    }

    @_disfavoredOverload
    public func buttonStyle<S: ButtonStyle>(_ style: S) -> _ModifiedView<Self> {
        _ModifiedView(content: self) { content, env in
            var next = env
            next.buttonStyleKind = style._styleKind
            return resolveViewToLayoutNode(content, environment: next)
        }
    }

    public func accessibilityIdentifier(_ identifier: String) -> _ModifiedView<Self> {
        _ModifiedView(content: self) { content, env in
            let child = resolveViewToLayoutNode(content, environment: env)
            if case .button(let label, let style, let action, _) = child {
                return .button(label: label, style: style, action: action, identifier: identifier)
            }
            return child
        }
    }

    @_disfavoredOverload
    public func onTapGesture(perform action: @escaping () -> Void) -> _ModifiedView<Self> {
        _ModifiedView(content: self) { content, env in
            .button(label: resolveViewToLayoutNode(content, environment: env), style: .plain, action: action, identifier: nil)
        }
    }

    @available(macOS 13.0, *)
    public func fontWeight(_ weight: Font.Weight?) -> some View {
        _ModifiedView(content: self) { content, env in
            var next = env
            if let weight {
                next.font = (next.font ?? .body).weight(weight)
            }
            return resolveViewToLayoutNode(content, environment: next)
        }
    }

    @available(macOS 14.0, *)
    public func textScale(_ scale: Text.Scale, isEnabled: Bool = true) -> some View {
        _ = scale
        _ = isEnabled
        return self
    }
}
