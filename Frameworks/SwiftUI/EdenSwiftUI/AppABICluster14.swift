// SPDX-License-Identifier: MPL-2.0
// AppABICluster14.swift — APP-COTEDITOR-SWIFTUI-ABI-14:
//   1. Scroll, Split, Grid, Tab, Timeline & Layout
//   2. Controls, Slider, Button & Form
//   3. Graphics, Shape, Color & Shadow
//   4. Drag/Drop & FileDocument

import Foundation
import CoreGraphics
import Combine
import AppKit
import UniformTypeIdentifiers
import SwiftUICore

// ============================================================================
// MARK: - 1. Scroll, Split, Grid, Tab, Timeline & Layout
// ============================================================================

public struct ScrollView<Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public var axes: Axis.Set
    public var showsIndicators: Bool
    public var content: Content

    public init(
        _ axes: Axis.Set = .vertical,
        showsIndicators: Bool = true,
        @ViewBuilder content: () -> Content
    ) {
        self.axes = axes
        self.showsIndicators = showsIndicators
        self.content = content()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(content, environment: environment)
    }
}

public struct ScrollBounceBehavior: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static var automatic: ScrollBounceBehavior { ScrollBounceBehavior(rawValue: 0) }
    public static var always: ScrollBounceBehavior { ScrollBounceBehavior(rawValue: 1) }
    public static var basedOnSize: ScrollBounceBehavior { ScrollBounceBehavior(rawValue: 2) }
}

public struct VSplitView<Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let content: Content

    public init(@ViewBuilder content: () -> Content) {
        self.content = content()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        VStack(alignment: .leading, spacing: 0) {
            content
        }._makeLayoutNode(environment: environment)
    }
}

public struct HSplitView<Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let content: Content

    public init(@ViewBuilder content: () -> Content) {
        self.content = content()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        HStack(alignment: .top, spacing: 0) {
            content
        }._makeLayoutNode(environment: environment)
    }
}

public struct NavigationSplitViewVisibility: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static var automatic: NavigationSplitViewVisibility { NavigationSplitViewVisibility(rawValue: 0) }
    public static var all: NavigationSplitViewVisibility { NavigationSplitViewVisibility(rawValue: 1) }
    public static var doubleColumn: NavigationSplitViewVisibility { NavigationSplitViewVisibility(rawValue: 2) }
    public static var detailOnly: NavigationSplitViewVisibility { NavigationSplitViewVisibility(rawValue: 3) }
}

public struct NavigationSplitView<Sidebar: View, Content: View, Detail: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let sidebar: Sidebar
    public let content: Content
    public let detail: Detail

    public init(
        columnVisibility: Binding<NavigationSplitViewVisibility>,
        @ViewBuilder sidebar: () -> Sidebar,
        @ViewBuilder detail: () -> Detail
    ) where Content == EmptyView {
        _ = columnVisibility
        self.sidebar = sidebar()
        self.content = EmptyView()
        self.detail = detail()
    }

    public init(
        @ViewBuilder sidebar: () -> Sidebar,
        @ViewBuilder detail: () -> Detail
    ) where Content == EmptyView {
        self.sidebar = sidebar()
        self.content = EmptyView()
        self.detail = detail()
    }

    public init(
        columnVisibility: Binding<NavigationSplitViewVisibility>,
        @ViewBuilder sidebar: () -> Sidebar,
        @ViewBuilder content: () -> Content,
        @ViewBuilder detail: () -> Detail
    ) {
        _ = columnVisibility
        self.sidebar = sidebar()
        self.content = content()
        self.detail = detail()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        HStack(alignment: .top, spacing: 0) {
            sidebar
            content
            detail
        }._makeLayoutNode(environment: environment)
    }
}

// MARK: Grid, GridRow, GridLayout & Grid Modifiers

@frozen
public struct GridLayout: Layout, _VariadicView_UnaryViewRoot {
    public typealias Body = Never
    public var alignment: Alignment
    public var horizontalSpacing: CGFloat?
    public var verticalSpacing: CGFloat?

    public init(
        alignment: Alignment = .center,
        horizontalSpacing: CGFloat? = nil,
        verticalSpacing: CGFloat? = nil
    ) {
        self.alignment = alignment
        self.horizontalSpacing = horizontalSpacing
        self.verticalSpacing = verticalSpacing
    }

    public func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        _ = (subviews, cache)
        return proposal.replacingUnspecifiedDimensions()
    }

    public func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        _ = (bounds, proposal, subviews, cache)
    }
}

@frozen
public struct Grid<Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    @usableFromInline
    internal var _tree: _VariadicView.Tree<GridLayout, Content>

    public var alignment: Alignment { _tree.root.alignment }
    public var horizontalSpacing: CGFloat? { _tree.root.horizontalSpacing }
    public var verticalSpacing: CGFloat? { _tree.root.verticalSpacing }
    public var content: Content { _tree.content }

    @inlinable
    public init(
        alignment: Alignment = .center,
        horizontalSpacing: CGFloat? = nil,
        verticalSpacing: CGFloat? = nil,
        @ViewBuilder content: () -> Content
    ) {
        let root = GridLayout(
            alignment: alignment,
            horizontalSpacing: horizontalSpacing,
            verticalSpacing: verticalSpacing
        )
        _tree = .init(root) { content() }
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        VStack(alignment: alignment.horizontal, spacing: verticalSpacing) {
            content
        }._makeLayoutNode(environment: environment)
    }
}

@frozen
public struct GridRow<Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let alignment: VerticalAlignment?
    public let content: Content

    public init(
        alignment: VerticalAlignment? = nil,
        @ViewBuilder content: () -> Content
    ) {
        self.alignment = alignment
        self.content = content()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        HStack(alignment: alignment ?? .center, spacing: 8) {
            content
        }._makeLayoutNode(environment: environment)
    }
}

@frozen
public struct _GridAnchorModifier: ViewModifier {
    @usableFromInline
    internal var anchor: UnitPoint
    @inlinable
    internal init(anchor: UnitPoint) { self.anchor = anchor }
    public init(anchor: UnitPoint?) { self.anchor = anchor ?? .center }
    public func body(content: Content) -> some View { content }
}

@frozen
public struct _GridCellSizeModifier: ViewModifier {
    @usableFromInline
    internal var count: Int
    @usableFromInline
    internal var axis: Axis
    @inlinable
    internal init(count: Int, axis: Axis) {
        self.count = count
        self.axis = axis
    }
    public init(count: Int) {
        self.count = count
        self.axis = .horizontal
    }
    public func body(content: Content) -> some View { content }
}

@frozen
public struct _GridAlignmentModifier: ViewModifier {
    @usableFromInline
    internal var alignment: AlignmentKey
    @inlinable
    internal init(alignment: AlignmentKey) { self.alignment = alignment }
    public init(alignment: HorizontalAlignment) { self.alignment = alignment.key }
    public func body(content: Content) -> some View { content }
}

@frozen
public struct _GridUnsizedAxesModifier: ViewModifier {
    public var axes: Axis.Set
    public init(axes: Axis.Set) { self.axes = axes }
    public func body(content: Content) -> some View { content }
}

// MARK: TabContent, Tab, TabView & TabContentBuilder

public protocol TabContent<TabValue> {
    associatedtype TabValue: Hashable
    associatedtype _IdentifiedView: View
    var _identifiedView: Self._IdentifiedView { get }
}

public struct _TupleTabContent<TabValue: Hashable, T>: TabContent {
    public var value: T
    public init(_ value: T) { self.value = value }
    public var _identifiedView: EmptyView { EmptyView() }
}

@resultBuilder
public struct TabContentBuilder<TabValue: Hashable> {
    public struct Content<Value: TabContent>: View, _LayoutNodeConvertible {
        public typealias Body = Never
        public let value: Value
        public init(_ value: Value) { self.value = value }
        public var body: Never { fatalError() }
        public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
            resolveViewToLayoutNode(value._identifiedView, environment: environment)
        }
    }

    public static func buildBlock<C: TabContent>(_ content: C) -> C where C.TabValue == TabValue {
        content
    }

    public static func buildBlock<C0: TabContent, C1: TabContent>(
        _ c0: C0,
        _ c1: C1
    ) -> _TupleTabContent<TabValue, (C0, C1)> where C0.TabValue == TabValue, C1.TabValue == TabValue {
        _TupleTabContent((c0, c1))
    }

    public static func buildBlock<C0: TabContent, C1: TabContent, C2: TabContent>(
        _ c0: C0,
        _ c1: C1,
        _ c2: C2
    ) -> _TupleTabContent<TabValue, (C0, C1, C2)> where C0.TabValue == TabValue, C1.TabValue == TabValue, C2.TabValue == TabValue {
        _TupleTabContent((c0, c1, c2))
    }
}

public struct Tab<Value, Content, Label> {
    public let content: Content
    public let label: Label
    public let value: Value?

    internal init(value: Value?, content: Content, label: Label) {
        self.value = value
        self.content = content
        self.label = label
    }
}

extension Tab: TabContent where Value: Hashable, Content: View, Label: View {
    public typealias TabValue = Value
    public var _identifiedView: some View { content }
}

extension Tab where Value == Never, Content: View, Label: View {
    public init(@ViewBuilder content: () -> Content, @ViewBuilder label: () -> Label) {
        self.init(value: nil, content: content(), label: label())
    }
}

extension Tab where Value: Hashable, Content: View, Label: View {
    public init(value: Value, @ViewBuilder content: () -> Content, @ViewBuilder label: () -> Label) {
        self.init(value: value, content: content(), label: label())
    }
}

private struct _EdenTabEntry {
    var identifier: AnyHashable?
    var label: LayoutNode?
    var content: LayoutNode
}

private func _edenExtractTabEntries(_ node: LayoutNode) -> [_EdenTabEntry] {
    switch node {
    case .empty:
        return []
    case .group(let children):
        return children.flatMap { _edenExtractTabEntries($0) }
    case .tag(let identifier, let child):
        var entries = _edenExtractTabEntries(child)
        if entries.isEmpty {
            return entries
        }
        entries[0].identifier = identifier
        return entries
    case .tabItem(let label, let child):
        var entries = _edenExtractTabEntries(child)
        if entries.isEmpty {
            return entries
        }
        entries[0].label = label
        return entries
    default:
        return [_EdenTabEntry(identifier: nil, label: nil, content: node)]
    }
}

public struct TabView<SelectionValue: Hashable, Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let content: Content
    private let selection: Binding<SelectionValue>?
    @State private var localSelection: Int = 0

    public init(selection: Binding<SelectionValue>?, @ViewBuilder content: () -> Content) {
        self.selection = selection
        self.content = content()
    }

    public init(@ViewBuilder content: () -> Content) where SelectionValue == Int {
        self.selection = nil
        self.content = content()
    }

    public init<C: TabContent>(
        @TabContentBuilder<Never> content: () -> C
    ) where SelectionValue == Never, Content == TabContentBuilder<Never>.Content<C> {
        self.selection = nil
        self.content = TabContentBuilder<Never>.Content(content())
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        let root = resolveViewToLayoutNode(content, environment: environment)
        let entries = _edenExtractTabEntries(root)
        guard !entries.isEmpty else { return .empty }
        let selectedIndex: Int
        if let selection {
            let selectedValue = AnyHashable(selection.wrappedValue)
            selectedIndex = entries.firstIndex { $0.identifier == selectedValue } ?? 0
        } else {
            let local = localSelection
            selectedIndex = (local >= 0 && local < entries.count) ? local : 0
        }
        let selectedEntry = entries[selectedIndex]
        let host = ActiveEvaluationContext.currentHostForViewGraph
        let tabButtons: [LayoutNode] = entries.enumerated().map { index, entry in
            let labelNode = entry.label ?? entry.content
            let isSelected = index == selectedIndex
            let action: () -> Void = {
                if let selection {
                    if let selected = entry.identifier?.base as? SelectionValue {
                        selection.wrappedValue = selected
                    }
                } else {
                    self.localSelection = index
                }
                host?.markStateDirty()
            }
            let button = LayoutNode.button(
                label: labelNode,
                style: isSelected ? .bordered : .plain,
                action: action,
                identifier: "eden-tab-\(index)"
            )
            return LayoutNode.padding(
                EdgeInsets(top: 4, leading: 8, bottom: 4, trailing: 8),
                button
            )
        }
        let tabBar = LayoutNode.hstack(alignment: .center, spacing: 4, children: tabButtons)
        let content = LayoutNode.vstack(
            alignment: .leading,
            spacing: 6,
            children: [tabBar, .divider, selectedEntry.content]
        )
        return .frame(
            width: nil,
            height: nil,
            minWidth: nil,
            maxWidth: .infinity,
            minHeight: nil,
            maxHeight: .infinity,
            alignment: .topLeading,
            child: content
        )
    }
}

extension View {
    public func tag<V: Hashable>(_ tag: V) -> some View {
        _ModifiedView(content: self) { content, env in
            .tag(AnyHashable(tag), resolveViewToLayoutNode(content, environment: env))
        }
    }

    public func tag<V: Hashable>(_ tag: V, includeOptional: Bool) -> some View {
        let mirror = Mirror(reflecting: tag)
        let isNilOptional = mirror.displayStyle == .optional && mirror.children.isEmpty
        let encoded = (isNilOptional && !includeOptional) ? nil : _edenUnwrapOptionalTag(tag)
        return _ModifiedView(content: self) { content, env in
            let node = resolveViewToLayoutNode(content, environment: env)
            guard let encoded else { return node }
            return .tag(encoded, node)
        }
    }
}

// MARK: ControlGroup, OutlineGroup, TimelineView, IDView, SubscriptionView, ContentUnavailableView

public struct ControlGroup<Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let content: Content

    public init(@ViewBuilder content: () -> Content) {
        self.content = content()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        HStack(alignment: .center, spacing: 4) {
            content
        }._makeLayoutNode(environment: environment)
    }
}

public struct OutlineGroup<Data: RandomAccessCollection, ID: Hashable, Parent, Leaf, Subgroup> {
    public let data: Data
    internal init(data: Data) { self.data = data }
}

extension OutlineGroup: TableRowContent
where ID == Data.Element.ID, Parent: TableRowContent, Parent == Leaf, Leaf == Subgroup, Data.Element == Parent.TableRowValue {
    public typealias TableRowValue = Parent.TableRowValue
    public typealias TableRowBody = Never

    public init<DataElement>(
        _ root: Data,
        children: KeyPath<DataElement, Data?>
    ) where ID == DataElement.ID,
            Parent == TableRow<DataElement>,
            Leaf == TableRow<DataElement>,
            Subgroup == TableRow<DataElement>,
            DataElement: Identifiable,
            DataElement == Data.Element
    {
        _ = children
        self.init(data: root)
    }
}

public protocol TimelineSchedule {
    associatedtype Entries: Sequence where Entries.Element == Date
    func entries(from startDate: Date, mode: TimelineScheduleMode) -> Self.Entries
}

public enum TimelineScheduleMode: Hashable, Sendable {
    case normal
    case lowFrequency
}

public struct PeriodicTimelineSchedule: TimelineSchedule {
    public struct Entries: Sequence, IteratorProtocol {
        private var current: Date
        private let interval: TimeInterval

        internal init(start: Date, interval: TimeInterval) {
            self.current = start
            self.interval = Swift.max(interval, 0.001)
        }

        public mutating func next() -> Date? {
            let result = current
            current = current.addingTimeInterval(interval)
            return result
        }
    }

    public let startDate: Date
    public let interval: TimeInterval

    public init(from startDate: Date, by interval: TimeInterval) {
        self.startDate = startDate
        self.interval = interval
    }

    public func entries(from startDate: Date, mode: TimelineScheduleMode) -> Entries {
        _ = mode
        return Entries(start: startDate, interval: interval)
    }
}

extension TimelineSchedule where Self == PeriodicTimelineSchedule {
    public static func periodic(from startDate: Date, by interval: TimeInterval) -> PeriodicTimelineSchedule {
        PeriodicTimelineSchedule(from: startDate, by: interval)
    }
}

public struct EveryMinuteTimelineSchedule: TimelineSchedule {
    public init() {}
    public func entries(from startDate: Date, mode: TimelineScheduleMode) -> PeriodicTimelineSchedule.Entries {
        _ = mode
        return PeriodicTimelineSchedule.Entries(start: startDate, interval: 60.0)
    }
}

extension TimelineSchedule where Self == EveryMinuteTimelineSchedule {
    public static var everyMinute: EveryMinuteTimelineSchedule { EveryMinuteTimelineSchedule() }
}

public struct TimelineView<Schedule: TimelineSchedule, Content> {
    public struct Context {
        public enum Cadence: Comparable, Hashable, Sendable {
            case live
            case seconds
            case minutes
        }

        public let date: Date
        public let cadence: Cadence

        internal init(date: Date = Date(), cadence: Cadence = .seconds) {
            self.date = date
            self.cadence = cadence
        }
    }

    public let schedule: Schedule
    public let content: (TimelineView<Schedule, Content>.Context) -> Content
}

extension TimelineView: View, _LayoutNodeConvertible where Content: View {
    public typealias Body = Never

    public init(_ schedule: Schedule, @ViewBuilder content: @escaping (TimelineView<Schedule, Content>.Context) -> Content) {
        self.schedule = schedule
        self.content = content
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(content(Context()), environment: environment)
    }
}

@frozen
public struct IDView<Content: View, ID: Hashable>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public var content: Content
    public var id: ID

    @inlinable
    public init(_ content: Content, id: ID) {
        self.content = content
        self.id = id
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(content, environment: environment)
    }
}

@frozen
public struct SubscriptionView<PublisherType: Publisher, Content: View>: View, _LayoutNodeConvertible
where PublisherType.Failure == Never {
    public typealias Body = Never
    public var content: Content
    public var publisher: PublisherType
    public var action: (PublisherType.Output) -> Void

    @inlinable
    public init(content: Content, publisher: PublisherType, action: @escaping (PublisherType.Output) -> Void) {
        self.content = content
        self.publisher = publisher
        self.action = action
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(content, environment: environment)
    }
}

public struct ContentUnavailableView<Label: View, Description: View, Actions: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let label: Label
    public let description: Description
    public let actions: Actions

    public init(
        @ViewBuilder label: () -> Label,
        @ViewBuilder description: () -> Description = { EmptyView() },
        @ViewBuilder actions: () -> Actions = { EmptyView() }
    ) {
        self.label = label()
        self.description = description()
        self.actions = actions()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        VStack(alignment: .center, spacing: 8) {
            label
            description
            actions
        }._makeLayoutNode(environment: environment)
    }
}

extension View {
    public func scrollBounceBehavior(_ behavior: ScrollBounceBehavior, axes: Axis.Set = [.vertical]) -> some View {
        _ = (behavior, axes)
        return self
    }

    public func scrollContentBackground(_ visibility: Visibility) -> some View {
        _ = visibility
        return self
    }
}

// ============================================================================
// MARK: - 2. Controls, Slider, Button & Form
// ============================================================================

public struct DefaultButtonLabel: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public init() {}
    public var body: Never { fatalError() }
    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        _ = environment
        return .empty
    }
}

extension Button where Label == DefaultButtonLabel {
    public init(role: ButtonRole, action: @escaping () -> Void) {
        _ = role
        self.init(action: action, label: { DefaultButtonLabel() })
    }
}

extension Button where Label == Text {
    @_disfavoredOverload
    public init<S: StringProtocol>(_ title: S, action: @escaping () -> Void) {
        self.init(String(title), action: action)
    }
}

public struct ButtonSizing: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static var automatic: ButtonSizing { ButtonSizing(rawValue: 0) }
    public static var fitted: ButtonSizing { ButtonSizing(rawValue: 1) }
    public static var flexible: ButtonSizing { ButtonSizing(rawValue: 2) }
}

public protocol SliderTickContent<Value> {
    associatedtype Value: Strideable
}

public struct SliderTick<V: Strideable>: SliderTickContent {
    public typealias Value = V
    public let value: V

    public init(_ value: V) {
        self.value = value
    }
}

public struct SliderTickContentForEach<Data: RandomAccessCollection, ID: Hashable, Content: SliderTickContent>: SliderTickContent {
    public typealias Value = Content.Value
    public let data: Data
    public let id: KeyPath<Data.Element, ID>
    public let content: (Data.Element) -> Content

    public init<Element>(
        _ data: Data,
        id: KeyPath<Element, ID>,
        content: @escaping (Element) -> Content
    ) where Element == Data.Element, Data.Element == Content.Value {
        self.data = data
        self.id = id
        self.content = content
    }
}

public struct Slider<Label: View, ValueLabel: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let label: Label
    public let minimumValueLabel: ValueLabel
    public let maximumValueLabel: ValueLabel

    public init<V: BinaryFloatingPoint>(
        value: Binding<V>,
        in bounds: ClosedRange<V> = 0...1,
        onEditingChanged: @escaping (Bool) -> Void = { _ in }
    ) where Label == EmptyView, ValueLabel == EmptyView {
        _ = (value, bounds, onEditingChanged)
        self.label = EmptyView()
        self.minimumValueLabel = EmptyView()
        self.maximumValueLabel = EmptyView()
    }

    public init<V, CurrentValueLabel: View, Ticks: SliderTickContent>(
        value: Binding<V>,
        in bounds: ClosedRange<V>,
        neutralValue: V? = nil,
        enabledBounds: ClosedRange<V>? = nil,
        @ViewBuilder label: () -> Label,
        @ViewBuilder currentValueLabel: () -> CurrentValueLabel,
        @ViewBuilder minimumValueLabel: () -> ValueLabel,
        @ViewBuilder maximumValueLabel: () -> ValueLabel,
        ticks: () -> Ticks,
        onEditingChanged: @escaping (Bool) -> Void = { _ in }
    ) where V == Ticks.Value, V.Stride: BinaryFloatingPoint {
        _ = (value, bounds, neutralValue, enabledBounds, currentValueLabel(), ticks(), onEditingChanged)
        self.label = label()
        self.minimumValueLabel = minimumValueLabel()
        self.maximumValueLabel = maximumValueLabel()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(label, environment: environment)
    }
}

public struct FormStyleConfiguration {
    public struct Content: View, _LayoutNodeConvertible {
        public typealias Body = Never
        fileprivate let _builder: (EnvironmentValues) -> LayoutNode
        fileprivate init(_builder: @escaping (EnvironmentValues) -> LayoutNode) { self._builder = _builder }
        public var body: Never { fatalError() }
        public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode { _builder(environment) }
    }

    public let content: Content
    internal init(content: Content) { self.content = content }
}

public protocol FormStyle {
    associatedtype Body: View
    @ViewBuilder func makeBody(configuration: Self.Configuration) -> Self.Body
    typealias Configuration = FormStyleConfiguration
}

public struct GroupedFormStyle: FormStyle {
    public init() {}
    public func makeBody(configuration: Configuration) -> some View {
        configuration.content
    }
}

extension FormStyle where Self == GroupedFormStyle {
    public static var grouped: GroupedFormStyle { GroupedFormStyle() }
}

public struct Form<Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let content: Content

    public init(@ViewBuilder content: () -> Content) {
        self.content = content()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        VStack(alignment: .leading, spacing: 8) {
            content
        }._makeLayoutNode(environment: environment)
    }
}

public struct GroupBox<Label: View, Content: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let label: Label
    public let content: Content

    public init(@ViewBuilder content: () -> Content, @ViewBuilder label: () -> Label) {
        self.content = content()
        self.label = label()
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        VStack(alignment: .leading, spacing: 6) {
            label
            content
        }._makeLayoutNode(environment: environment)
    }
}

extension GroupBox where Label == EmptyView {
    public init(@ViewBuilder content: () -> Content) {
        self.init(content: content, label: { EmptyView() })
    }
}

public struct AlternatingRowBackgroundBehavior: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static var automatic: AlternatingRowBackgroundBehavior { AlternatingRowBackgroundBehavior(rawValue: 0) }
    public static var enabled: AlternatingRowBackgroundBehavior { AlternatingRowBackgroundBehavior(rawValue: 1) }
    public static var disabled: AlternatingRowBackgroundBehavior { AlternatingRowBackgroundBehavior(rawValue: 2) }
}

extension View {
    public func buttonSizing(_ sizing: ButtonSizing) -> some View {
        _ = sizing
        return self
    }

    public func formStyle<S: FormStyle>(_ style: S) -> some View {
        _ = style
        return self
    }

    public func alternatingRowBackgrounds(_ behavior: AlternatingRowBackgroundBehavior = .enabled) -> some View {
        _ = behavior
        return self
    }

    public func tableColumnHeaders(_ visibility: Visibility) -> some View {
        _ = visibility
        return self
    }

    public func horizontalRadioGroupLayout() -> some View {
        self
    }

    public func interactiveDismissDisabled(_ isDisabled: Bool = true) -> some View {
        _ = isDisabled
        return self
    }

    public func badge(_ count: Int) -> some View {
        _ = count
        return self
    }
}

// ============================================================================
// MARK: - 3. Graphics, Shape, Color & Shadow
// ============================================================================

public struct ShadowStyle: Equatable, Hashable, Sendable {
    public let color: Color
    public let radius: CGFloat
    public let x: CGFloat
    public let y: CGFloat

    private init(color: Color, radius: CGFloat, x: CGFloat, y: CGFloat) {
        self.color = color
        self.radius = radius
        self.x = x
        self.y = y
    }

    public static func drop(
        color: Color = Color.black.opacity(0.33),
        radius: CGFloat,
        x: CGFloat = 0,
        y: CGFloat = 0
    ) -> ShadowStyle {
        ShadowStyle(color: color, radius: radius, x: x, y: y)
    }

    public static func inner(
        color: Color = Color.black.opacity(0.55),
        radius: CGFloat,
        x: CGFloat = 0,
        y: CGFloat = 0
    ) -> ShadowStyle {
        ShadowStyle(color: color, radius: radius, x: x, y: y)
    }
}

@frozen
public struct _ShadowShapeStyle<Style: ShapeStyle>: ShapeStyle {
    @usableFromInline
    internal var style: Style
    @usableFromInline
    internal var shadowStyle: ShadowStyle
    @inlinable
    internal init(style: Style, shadowStyle: ShadowStyle) {
        self.style = style
        self.shadowStyle = shadowStyle
    }
    public init(base: Style, style: ShadowStyle) {
        self.style = base
        self.shadowStyle = style
    }
}

@frozen
public struct _OpacityShapeStyle<Style: ShapeStyle>: ShapeStyle {
    public var style: Style
    public var opacity: Float
    @inlinable
    public init(style: Style, opacity: Float) {
        self.style = style
        self.opacity = opacity
    }
    public init(base: Style, opacity: Double) {
        self.style = base
        self.opacity = Float(opacity)
    }
}

@frozen
public struct FillShapeView<Content: Shape, Style: ShapeStyle, Background: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    @usableFromInline
    internal typealias ViewType = ModifiedContent<_ShapeView<Content, Style>, _BackgroundModifier<Background>>
    @usableFromInline
    internal var view: ViewType

    @_alwaysEmitIntoClient
    public var shape: Content {
        get { view.content.shape }
        set { view.content.shape = newValue }
    }
    @_alwaysEmitIntoClient
    public var style: Style {
        get { view.content.style }
        set { view.content.style = newValue }
    }
    @_alwaysEmitIntoClient
    public var fillStyle: FillStyle {
        get { view.content.fillStyle }
        set { view.content.fillStyle = newValue }
    }
    @_alwaysEmitIntoClient
    public var background: Background {
        get { view.modifier.background }
        set { view.modifier.background = newValue }
    }

    @_alwaysEmitIntoClient
    public init(shape: Content, style: Style, fillStyle: FillStyle = FillStyle(), background: Background) {
        view = .init(
            content: _ShapeView(shape: shape, style: style, fillStyle: fillStyle),
            modifier: .init(background: background)
        )
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(shape, environment: environment)
    }
}

@frozen
public struct FillShapeStyle: ShapeStyle, Equatable, Hashable, Sendable {
    public init() {}
}

@frozen
public struct StrokeShapeView<Content: Shape, Style: ShapeStyle, Background: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    @usableFromInline
    internal typealias ViewType = ModifiedContent<_ShapeView<_StrokedShape<Content>, Style>, _BackgroundModifier<Background>>
    @usableFromInline
    internal var view: ViewType

    @_alwaysEmitIntoClient
    public var shape: Content {
        get { view.content.shape.shape }
        set { view.content.shape.shape = newValue }
    }
    @_alwaysEmitIntoClient
    public var style: Style {
        get { view.content.style }
        set { view.content.style = newValue }
    }
    @_alwaysEmitIntoClient
    public var strokeStyle: StrokeStyle {
        get { view.content.shape.style }
        set { view.content.shape.style = newValue }
    }
    @_alwaysEmitIntoClient
    public var isAntialiased: Bool {
        get { view.content.fillStyle.isAntialiased }
        set { view.content.fillStyle.isAntialiased = newValue }
    }
    @_alwaysEmitIntoClient
    public var background: Background {
        get { view.modifier.background }
        set { view.modifier.background = newValue }
    }

    @_alwaysEmitIntoClient
    public init(shape: Content, style: Style, strokeStyle: StrokeStyle = StrokeStyle(), isAntialiased: Bool = true, background: Background) {
        view = .init(
            content: _ShapeView(
                shape: _StrokedShape(shape: shape, style: strokeStyle),
                style: style,
                fillStyle: FillStyle(antialiased: isAntialiased)
            ),
            modifier: .init(background: background)
        )
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(shape, environment: environment)
    }
}

@frozen
public struct StrokeBorderShapeView<Content: InsettableShape, Style: ShapeStyle, Background: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    @usableFromInline
    internal typealias ViewType = ModifiedContent<_ShapeView<_StrokedShape<Content.InsetShape>, Style>, _BackgroundModifier<Background>>
    public var shape: Content
    @usableFromInline
    internal var view: ViewType

    @_alwaysEmitIntoClient
    public var style: Style {
        get { view.content.style }
        set { view.content.style = newValue }
    }
    @_alwaysEmitIntoClient
    public var strokeStyle: StrokeStyle {
        get { view.content.shape.style }
        set { view.content.shape.style = newValue }
    }
    @_alwaysEmitIntoClient
    public var isAntialiased: Bool {
        get { view.content.fillStyle.isAntialiased }
        set { view.content.fillStyle.isAntialiased = newValue }
    }
    @_alwaysEmitIntoClient
    public var background: Background {
        get { view.modifier.background }
        set { view.modifier.background = newValue }
    }

    @_alwaysEmitIntoClient
    public init(shape: Content, style: Style, strokeStyle: StrokeStyle = StrokeStyle(), isAntialiased: Bool = true, background: Background) {
        self.shape = shape
        view = .init(
            content: _ShapeView(
                shape: _StrokedShape(
                    shape: shape.inset(by: strokeStyle.lineWidth * 0.5),
                    style: strokeStyle
                ),
                style: style,
                fillStyle: FillStyle(antialiased: isAntialiased)
            ),
            modifier: .init(background: background)
        )
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(shape, environment: environment)
    }
}

public struct ViewDimensions: Equatable, Sendable {
    public let width: CGFloat
    public let height: CGFloat

    public init(width: CGFloat = 0, height: CGFloat = 0) {
        self.width = width
        self.height = height
    }

    public subscript(guide: HorizontalAlignment) -> CGFloat {
        width * guide.fraction
    }

    public subscript(guide: VerticalAlignment) -> CGFloat {
        height * guide.fraction
    }
}

@frozen
public struct BackgroundStyle: ShapeStyle, Equatable, Hashable, Sendable {
    public init() {}
}

public struct SeparatorShapeStyle: ShapeStyle, Equatable, Hashable, Sendable {
    public init() {}
}

@frozen
public struct PlaceholderTextShapeStyle: ShapeStyle, Equatable, Hashable, Sendable {
    public init() {}
}

public struct WindowBackgroundShapeStyle: ShapeStyle, Equatable, Hashable, Sendable {
    public init() {}
}

@frozen
public struct HierarchicalShapeStyleModifier<Base: ShapeStyle>: ShapeStyle {
    @usableFromInline
    internal var base: Base
    @usableFromInline
    internal var level: Int
    @_alwaysEmitIntoClient
    internal init(base: Base, level: Int) {
        self.base = base
        self.level = level
    }
}

public enum BlendMode: Hashable, CaseIterable, Sendable {
    case normal
    case multiply
    case screen
    case overlay
    case darken
    case lighten
    case colorDodge
    case colorBurn
    case softLight
    case hardLight
    case difference
    case exclusion
    case hue
    case saturation
    case color
    case luminosity
    case sourceAtop
    case destinationOver
    case destinationOut
    case plusDarker
    case plusLighter
}

@frozen
public struct _BlendModeEffect: ViewModifier, Equatable {
    public var blendMode: BlendMode
    public init(blendMode: BlendMode) { self.blendMode = blendMode }
    public func body(content: Content) -> some View { content }
}

public struct Glass: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static var regular: Glass { Glass(rawValue: 0) }
    public static var clear: Glass { Glass(rawValue: 1) }
    public static var identity: Glass { Glass(rawValue: 2) }
}

public struct DefaultGlassEffectShape: Shape, Sendable {
    public typealias Body = Never
    public init() {}
    public var body: Never { fatalError() }
    public func path(in rect: CGRect) -> Path {
        Path(roundedRect: rect, cornerRadius: min(rect.width, rect.height) * 0.5)
    }
}

extension View {
    public func glassEffect<S: Shape>(_ glass: Glass = .regular, in shape: S = DefaultGlassEffectShape()) -> some View {
        _ = (glass, shape)
        return self
    }
}

// ============================================================================
// MARK: - 4. Drag/Drop & FileDocument
// ============================================================================

public enum DropOperation: Equatable, Hashable, Sendable {
    case cancel
    case forbidden
    case copy
    case move
    case delete
}

public struct DragSession: @unchecked Sendable {
    public enum Phase: Equatable, Hashable, Sendable {
        case initial
        case active
        case ending(DropOperation)
        case ended(DropOperation)
        case dataTransferCompleted
    }

    public let phase: Phase
    private let _ids: [AnyHashable]

    internal init(phase: Phase = .initial, ids: [AnyHashable] = []) {
        self.phase = phase
        self._ids = ids
    }

    public func draggedItemIDs<ID: Hashable>(for type: ID.Type = ID.self) -> [ID] {
        _ = type
        return _ids.compactMap { $0.base as? ID }
    }
}

public struct DropSession: Sendable {
    public struct LocalSession: Sendable {
        public init() {}
    }

    public let localSession: LocalSession?

    internal init(localSession: LocalSession? = nil) {
        self.localSession = localSession
    }
}

public struct DragConfiguration: Equatable, Hashable, Sendable {
    public let allowMove: Bool
    public let allowDelete: Bool

    public init(allowMove: Bool = true, allowDelete: Bool = false) {
        self.allowMove = allowMove
        self.allowDelete = allowDelete
    }
}

public struct DragDropPreviewsFormation: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static var `default`: DragDropPreviewsFormation { DragDropPreviewsFormation(rawValue: 0) }
    public static var stack: DragDropPreviewsFormation { DragDropPreviewsFormation(rawValue: 1) }
    public static var list: DragDropPreviewsFormation { DragDropPreviewsFormation(rawValue: 2) }
}

public struct FileDocumentReadConfiguration {
    public let contentType: UTType
    public let file: FileWrapper

    public init(contentType: UTType, file: FileWrapper) {
        self.contentType = contentType
        self.file = file
    }
}

public struct FileDocumentWriteConfiguration {
    public let contentType: UTType
    public let existingFile: FileWrapper?

    public init(contentType: UTType, existingFile: FileWrapper? = nil) {
        self.contentType = contentType
        self.existingFile = existingFile
    }
}

public protocol FileDocument {
    static var readableContentTypes: [UTType] { get }
    static var writableContentTypes: [UTType] { get }
    init(configuration: Self.ReadConfiguration) throws
    func fileWrapper(configuration: Self.WriteConfiguration) throws -> FileWrapper
    typealias ReadConfiguration = FileDocumentReadConfiguration
    typealias WriteConfiguration = FileDocumentWriteConfiguration
}

extension FileDocument {
    public static var writableContentTypes: [UTType] {
        readableContentTypes
    }
}

extension View {
    public func dragConfiguration(_ configuration: DragConfiguration) -> some View {
        _ = configuration
        return self
    }

    public func dragPreviewsFormation(_ formation: DragDropPreviewsFormation) -> some View {
        _ = formation
        return self
    }

    public func onDragSessionUpdated(_ action: @escaping (DragSession) -> Void) -> some View {
        _ = action
        return self
    }

    public func fileExporter<D: FileDocument>(
        isPresented: Binding<Bool>,
        document: D?,
        contentTypes: [UTType] = [],
        defaultFilename: String? = nil,
        onCompletion: @escaping (Result<URL, any Error>) -> Void,
        onCancellation: @escaping () -> Void = {}
    ) -> some View {
        _ = (isPresented, document, contentTypes, defaultFilename, onCompletion, onCancellation)
        return self
    }

    public func fileImporter(
        isPresented: Binding<Bool>,
        allowedContentTypes: [UTType],
        onCompletion: @escaping (Result<URL, any Error>) -> Void
    ) -> some View {
        _ = (isPresented, allowedContentTypes, onCompletion)
        return self
    }

    public func fileImporter(
        isPresented: Binding<Bool>,
        allowedContentTypes: [UTType],
        allowsMultipleSelection: Bool,
        onCompletion: @escaping (Result<[URL], any Error>) -> Void
    ) -> some View {
        _ = (isPresented, allowedContentTypes, allowsMultipleSelection, onCompletion)
        return self
    }

    public func fileDialogMessage(_ message: Text?) -> some View {
        _ = message
        return self
    }

    public func fileDialogDefaultDirectory(_ defaultDirectory: URL?) -> some View {
        _ = defaultDirectory
        return self
    }

    public func fileDialogConfirmationLabel(_ label: Text?) -> some View {
        _ = label
        return self
    }
}
