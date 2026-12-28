// SPDX-License-Identifier: MPL-2.0
// AppABICluster15.swift — SwiftUI ABI Cluster 15 (APP-COTEDITOR-SWIFTUI-ABI-15):
// Keyboard/Focus/Submit/Commands, Accessibility & TableRowContent modifiers,
// internal ViewModifier/Trait ABI types, Popover/Anchor/ShareLink, and Log.

import SwiftUICore
import Combine
import Foundation
import CoreGraphics
import AppKit
import Symbols
import os.log

// MARK: - Image AppKit Bridge

extension NSImage: _EdenSwiftUIImageSizing {
    public var _edenSwiftUIImageSize: CGSize {
        CGSize(width: size.width, height: size.height)
    }
}

extension Image {
    public init(nsImage: NSImage) {
        self.init(anyImage: nsImage)
    }
}

// MARK: - KeyEquivalent, EventModifiers, SubmitTriggers & KeyPress

public struct KeyEquivalent: Equatable, Hashable, Sendable {
    public var character: Character

    public init(_ character: Character) {
        self.character = character
    }

    public static let upArrow = KeyEquivalent("\u{F700}")
    public static let downArrow = KeyEquivalent("\u{F701}")
    public static let leftArrow = KeyEquivalent("\u{F702}")
    public static let rightArrow = KeyEquivalent("\u{F703}")
    public static let clear = KeyEquivalent("\u{F739}")
    public static let delete = KeyEquivalent("\u{0008}")
    public static let deleteForward = KeyEquivalent("\u{F728}")
    public static let end = KeyEquivalent("\u{F72B}")
    public static let escape = KeyEquivalent("\u{001B}")
    public static let home = KeyEquivalent("\u{F729}")
    public static let pageDown = KeyEquivalent("\u{F72D}")
    public static let pageUp = KeyEquivalent("\u{F72C}")
    public static let `return` = KeyEquivalent("\r")
    public static let space = KeyEquivalent(" ")
    public static let tab = KeyEquivalent("\t")
}

@frozen
public struct EventModifiers: OptionSet, Hashable, Sendable {
    public let rawValue: Int

    public init(rawValue: Int) {
        self.rawValue = rawValue
    }

    public static let capsLock = EventModifiers(rawValue: 1 << 0)
    public static let shift = EventModifiers(rawValue: 1 << 1)
    public static let control = EventModifiers(rawValue: 1 << 2)
    public static let option = EventModifiers(rawValue: 1 << 3)
    public static let command = EventModifiers(rawValue: 1 << 4)
    public static let numericPad = EventModifiers(rawValue: 1 << 5)
    public static let function = EventModifiers(rawValue: 1 << 6)
    public static let all: EventModifiers = [
        .capsLock, .shift, .control, .option, .command, .numericPad, .function
    ]
}

public struct SubmitTriggers: OptionSet, Hashable, Sendable {
    public let rawValue: Int

    public init(rawValue: Int) {
        self.rawValue = rawValue
    }

    public static let text = SubmitTriggers(rawValue: 1 << 0)
    public static let search = SubmitTriggers(rawValue: 1 << 1)
}

public struct KeyPress: Sendable {
    public enum Result: Hashable, Sendable {
        case handled
        case ignored
    }

    public let key: KeyEquivalent
    public let characters: String
    public let modifiers: EventModifiers

    public init(key: KeyEquivalent, characters: String = "", modifiers: EventModifiers = []) {
        self.key = key
        self.characters = characters
        self.modifiers = modifiers
    }
}

extension View {
    public func onKeyPress(
        _ key: KeyEquivalent,
        action: @escaping () -> KeyPress.Result
    ) -> some View {
        _ = key
        _ = action
        return self
    }

    public func onSubmit(
        of triggers: SubmitTriggers = .text,
        _ action: @escaping () -> Void
    ) -> some View {
        _ = triggers
        _ = action
        return self
    }

    public func modifierKeyAlternate<V: View>(
        _ modifiers: EventModifiers,
        @ViewBuilder _ content: () -> V
    ) -> some View {
        _ = modifiers
        _ = content()
        return self
    }

    public func onModifierKeysChanged(
        mask: EventModifiers = .all,
        initial: Bool = true,
        _ action: @escaping (_ old: EventModifiers, _ new: EventModifiers) -> Void
    ) -> some View {
        _ = mask
        if initial {
            action([], [])
        }
        return self
    }

    public func onCommand(
        _ command: Selector,
        perform action: (() -> Void)?
    ) -> some View {
        _ = command
        _ = action
        return self
    }

    @inlinable
    public func onReceive<P: Publisher>(
        _ publisher: P,
        perform action: @escaping (P.Output) -> Void
    ) -> some View where P.Failure == Never {
        SubscriptionView(content: self, publisher: publisher, action: action)
    }
}

// MARK: - Accessibility Types & Modifiers

public struct AccessibilityActionKind: Equatable, Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static var `default`: AccessibilityActionKind { AccessibilityActionKind(rawValue: 0) }
    public static var escape: AccessibilityActionKind { AccessibilityActionKind(rawValue: 1) }
    public static var magicTap: AccessibilityActionKind { AccessibilityActionKind(rawValue: 2) }
}

public struct AccessibilityTechnologies: OptionSet, Hashable, Sendable {
    public let rawValue: UInt32

    public init(rawValue: UInt32) {
        self.rawValue = rawValue
    }

    public static var voiceOver: AccessibilityTechnologies { AccessibilityTechnologies(rawValue: 1 << 0) }
    public static var switchControl: AccessibilityTechnologies { AccessibilityTechnologies(rawValue: 1 << 1) }
}

public struct AccessibilityChildBehavior: Hashable, Sendable {
    private let rawValue: Int
    private init(rawValue: Int) { self.rawValue = rawValue }

    public static var ignore: AccessibilityChildBehavior { AccessibilityChildBehavior(rawValue: 0) }
    public static var contain: AccessibilityChildBehavior { AccessibilityChildBehavior(rawValue: 1) }
    public static var combine: AccessibilityChildBehavior { AccessibilityChildBehavior(rawValue: 2) }
}

@frozen
public enum AccessibilityLabeledPairRole: Hashable, Sendable {
    case label
    case content
}

public struct AccessibilityAttachmentModifier: ViewModifier {
    public var label: Text?
    public var hint: Text?
    public var value: Text?
    public var isHidden: Bool
    public var sortPriority: Double
    public var headingLevel: AccessibilityHeadingLevel
    public var addedTraits: AccessibilityTraits
    public var removedTraits: AccessibilityTraits

    public init(
        label: Text? = nil,
        hint: Text? = nil,
        value: Text? = nil,
        isHidden: Bool = false,
        sortPriority: Double = 0,
        headingLevel: AccessibilityHeadingLevel = .unspecified,
        addedTraits: AccessibilityTraits = [],
        removedTraits: AccessibilityTraits = []
    ) {
        self.label = label
        self.hint = hint
        self.value = value
        self.isHidden = isHidden
        self.sortPriority = sortPriority
        self.headingLevel = headingLevel
        self.addedTraits = addedTraits
        self.removedTraits = removedTraits
    }

    public func body(content: Content) -> some View {
        content
    }
}

extension ModifiedContent where Modifier == AccessibilityAttachmentModifier {
    public func accessibilityLabel(_ label: Text) -> ModifiedContent<Content, AccessibilityAttachmentModifier> {
        var mod = modifier
        mod.label = label
        return ModifiedContent(content: content, modifier: mod)
    }

    public func accessibilityAction(
        _ actionKind: AccessibilityActionKind = .default,
        _ handler: @escaping () -> Void
    ) -> ModifiedContent<Content, AccessibilityAttachmentModifier> {
        _ = actionKind
        _ = handler
        return self
    }

    public func accessibilityHeading(
        _ level: AccessibilityHeadingLevel
    ) -> ModifiedContent<Content, AccessibilityAttachmentModifier> {
        var mod = modifier
        mod.headingLevel = level
        return ModifiedContent(content: content, modifier: mod)
    }

    public func accessibilityAddTraits(
        _ traits: AccessibilityTraits
    ) -> ModifiedContent<Content, AccessibilityAttachmentModifier> {
        var mod = modifier
        mod.addedTraits.formUnion(traits)
        return ModifiedContent(content: content, modifier: mod)
    }
}

extension View {
    public func accessibilityHint<S: StringProtocol>(
        _ hint: S
    ) -> ModifiedContent<Self, AccessibilityAttachmentModifier> {
        modifier(AccessibilityAttachmentModifier(hint: Text(String(hint))))
    }

    public func accessibilityLabel(
        _ label: Text,
        isEnabled: Bool
    ) -> ModifiedContent<Self, AccessibilityAttachmentModifier> {
        modifier(AccessibilityAttachmentModifier(label: isEnabled ? label : nil))
    }

    public func accessibilityLabel(
        _ label: Text
    ) -> ModifiedContent<Self, AccessibilityAttachmentModifier> {
        modifier(AccessibilityAttachmentModifier(label: label))
    }

    @_disfavoredOverload
    public func accessibilityLabel<S: StringProtocol>(
        _ label: S
    ) -> ModifiedContent<Self, AccessibilityAttachmentModifier> {
        modifier(AccessibilityAttachmentModifier(label: Text(String(label))))
    }

    public func accessibilityValue(
        _ valueDescription: Text
    ) -> ModifiedContent<Self, AccessibilityAttachmentModifier> {
        modifier(AccessibilityAttachmentModifier(value: valueDescription))
    }

    @_disfavoredOverload
    public func accessibilityValue<S: StringProtocol>(
        _ valueDescription: S
    ) -> ModifiedContent<Self, AccessibilityAttachmentModifier> {
        modifier(AccessibilityAttachmentModifier(value: Text(String(valueDescription))))
    }

    public func accessibilityHidden(
        _ hidden: Bool
    ) -> ModifiedContent<Self, AccessibilityAttachmentModifier> {
        modifier(AccessibilityAttachmentModifier(isHidden: hidden))
    }

    public func accessibilityAddTraits(
        _ traits: AccessibilityTraits
    ) -> ModifiedContent<Self, AccessibilityAttachmentModifier> {
        modifier(AccessibilityAttachmentModifier(addedTraits: traits))
    }

    public func accessibilityRemoveTraits(
        _ traits: AccessibilityTraits
    ) -> ModifiedContent<Self, AccessibilityAttachmentModifier> {
        modifier(AccessibilityAttachmentModifier(removedTraits: traits))
    }

    public func accessibilitySortPriority(
        _ sortPriority: Double
    ) -> ModifiedContent<Self, AccessibilityAttachmentModifier> {
        modifier(AccessibilityAttachmentModifier(sortPriority: sortPriority))
    }

    public func accessibilityElement(
        children behavior: AccessibilityChildBehavior = .ignore
    ) -> some View {
        _ = behavior
        return self
    }

    public func accessibilityRotor<EntryModel, ID: Hashable>(
        _ label: Text,
        entries: [EntryModel],
        entryID: KeyPath<EntryModel, ID>,
        entryLabel: KeyPath<EntryModel, String>
    ) -> some View {
        _ = label
        _ = entries
        _ = entryID
        _ = entryLabel
        return self
    }

    public func accessibilityLabeledPair<ID: Hashable>(
        role: AccessibilityLabeledPairRole,
        id: ID,
        in namespace: Namespace.ID
    ) -> some View {
        _ = role
        _ = id
        _ = namespace
        return self
    }

    public func accessibilityRepresentation<V: View>(
        @ViewBuilder representation: () -> V
    ) -> some View {
        _ = representation()
        return self
    }
}

// MARK: - TableRowContent Modifiers

public protocol _TableRowContentModifier {
    static func _makeRows(
        modifier: _GraphValue<Self>,
        inputs: _TableRowInputs,
        body: (_Graph, _TableRowInputs) -> _TableRowOutputs
    ) -> _TableRowOutputs
}

extension _TableRowContentModifier {
    public static func _makeRows(
        modifier: _GraphValue<Self>,
        inputs: _TableRowInputs,
        body: (_Graph, _TableRowInputs) -> _TableRowOutputs
    ) -> _TableRowOutputs {
        _ = modifier
        return body(_Graph(), inputs)
    }
}

extension ModifiedContent: TableRowContent where Content: TableRowContent, Modifier: _TableRowContentModifier {
    public typealias TableRowValue = Content.TableRowValue
    public typealias TableRowBody = Never
}

public struct OnInsertTableRowModifier: _TableRowContentModifier {
    public init() {}
}

// MARK: - Core Internal Modifiers, Locations & Trait Keys

@frozen
public struct _OffsetEffect: ViewModifier, Equatable {
    public var offset: CGSize

    public init(offset: CGSize) {
        self.offset = offset
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _TaskModifier: ViewModifier {
    public var action: @Sendable () async -> Void
    public var priority: TaskPriority

    @inlinable
    public init(priority: TaskPriority = .userInitiated, action: @escaping @Sendable () async -> Void) {
        self.action = action
        self.priority = priority
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _TaskValueModifier<Value: Equatable>: ViewModifier {
    public var action: @Sendable () async -> Void
    public var priority: TaskPriority
    public var value: Value

    @inlinable
    public init(value: Value, priority: TaskPriority = .userInitiated, action: @escaping @Sendable () async -> Void) {
        self.action = action
        self.priority = priority
        self.value = value
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _AnimationModifier<Value: Equatable>: ViewModifier {
    public var animation: Animation?
    public var value: Value

    public init(animation: Animation?, value: Value) {
        self.animation = animation
        self.value = value
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _MaskAlignmentEffect<Mask: View>: ViewModifier {
    public var alignment: Alignment
    public var mask: Mask

    @inlinable
    public init(alignment: Alignment = .center, mask: Mask) {
        self.alignment = alignment
        self.mask = mask
    }

    public init(mask: Mask, alignment: Alignment = .center) {
        self.alignment = alignment
        self.mask = mask
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _ContentShapeModifier<S: Shape>: ViewModifier {
    public var shape: S
    public var eoFill: Bool

    public init(shape: S, eoFill: Bool = false) {
        self.shape = shape
        self.eoFill = eoFill
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _TraitWritingModifier<Trait: _ViewTraitKey>: ViewModifier {
    public var value: Trait.Value

    public init(value: Trait.Value) {
        self.value = value
    }

    public func body(content: Content) -> some View {
        let extracted = (Trait.self as? any _EdenTagTraitExtractor.Type)?
            ._edenExtractTag(from: value)
        return _ModifiedView(content: content) { view, environment in
            let node = resolveViewToLayoutNode(view, environment: environment)
            guard let extracted else { return node }
            return .tag(extracted, node)
        }
    }
}

@frozen
public struct _TagTraitWritingModifier<TagValue: Hashable>: ViewModifier {
    public let tag: TagValue
    public let includeOptional: Bool

    @_alwaysEmitIntoClient
    public init(tag: TagValue, includeOptional: Bool = true) {
        self.tag = tag
        self.includeOptional = includeOptional
    }

    public func body(content: Content) -> some View {
        let mirror = Mirror(reflecting: tag)
        let isNilOptional = mirror.displayStyle == .optional && mirror.children.isEmpty
        let extracted: AnyHashable? = (isNilOptional && !includeOptional)
            ? nil
            : _edenUnwrapOptionalTag(tag)
        return _ModifiedView(content: content) { view, environment in
            let node = resolveViewToLayoutNode(view, environment: environment)
            guard let extracted else { return node }
            return .tag(extracted, node)
        }
    }
}

@frozen
public struct MatchedGeometryProperties: OptionSet, Hashable, Sendable {
    public let rawValue: UInt32

    public init(rawValue: UInt32) {
        self.rawValue = rawValue
    }

    public static let position = MatchedGeometryProperties(rawValue: 1 << 0)
    public static let size = MatchedGeometryProperties(rawValue: 1 << 1)
    public static let frame: MatchedGeometryProperties = [.position, .size]
}

@frozen
public struct _MatchedGeometryEffect<ID: Hashable>: ViewModifier {
    public var id: ID
    public var namespace: Namespace.ID
    public var args: (properties: MatchedGeometryProperties, anchor: UnitPoint, isSource: Bool)

    @inlinable
    public init(
        id: ID,
        namespace: Namespace.ID,
        properties: MatchedGeometryProperties = .frame,
        anchor: UnitPoint = .center,
        isSource: Bool = true
    ) {
        self.id = id
        self.namespace = namespace
        self.args = (properties: properties, anchor: anchor, isSource: isSource)
    }

    public init(
        id: ID,
        in namespace: Namespace.ID,
        properties: MatchedGeometryProperties = .frame,
        anchor: UnitPoint = .center,
        isSource: Bool = true
    ) {
        self.id = id
        self.namespace = namespace
        self.args = (properties: properties, anchor: anchor, isSource: isSource)
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _GeometryActionModifier<Value: Equatable & Sendable>: ViewModifier {
    public var value: @Sendable (GeometryProxy) -> Value
    public var action: (Value) -> Void

    @inlinable
    public init(value: @escaping @Sendable (GeometryProxy) -> Value, action: @escaping (Value) -> Void) {
        self.value = value
        self.action = action
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _ForegroundStyleModifier<Style: ShapeStyle>: ViewModifier {
    public var style: Style

    public init(style: Style) {
        self.style = style
    }

    public func body(content: Content) -> some View {
        if let color = style as? Color {
            content.foregroundColor(color)
        } else {
            content
        }
    }
}

@frozen
public struct _AlignmentWritingModifier: ViewModifier {
    public let key: AlignmentKey
    @usableFromInline
    internal let computeValue: @Sendable (ViewDimensions) -> CGFloat

    @inlinable
    internal init(key: AlignmentKey, computeValue: @escaping @Sendable (ViewDimensions) -> CGFloat) {
        self.key = key
        self.computeValue = computeValue
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _AllowsHitTestingModifier: ViewModifier {
    public var enabled: Bool

    public init(enabled: Bool) {
        self.enabled = enabled
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _AppearanceActionModifier: ViewModifier {
    public var appear: (() -> Void)?
    public var disappear: (() -> Void)?

    public init(appear: (() -> Void)? = nil, disappear: (() -> Void)? = nil) {
        self.appear = appear
        self.disappear = disappear
    }

    public func body(content: Content) -> some View {
        content
    }
}

extension _AppearanceActionModifier: _EdenAppearanceActionProviding {
    public var _edenAppearAction: (() -> Void)? { appear }
    public var _edenDisappearAction: (() -> Void)? { disappear }
}

extension View {
    public func onAppear(perform action: (() -> Void)? = nil) -> some View {
        modifier(_AppearanceActionModifier(appear: action, disappear: nil))
    }

    public func onDisappear(perform action: (() -> Void)? = nil) -> some View {
        modifier(_AppearanceActionModifier(appear: nil, disappear: action))
    }
}

@frozen
public struct _IndefiniteSymbolEffectModifier: ViewModifier {
    @usableFromInline
    internal var config: SymbolEffectConfiguration
    @usableFromInline
    internal var options: SymbolEffectOptions
    @usableFromInline
    internal var isActive: Bool

    @inlinable
    internal init(config: SymbolEffectConfiguration, options: SymbolEffectOptions, isActive: Bool) {
        self.config = config
        self.options = options
        self.isActive = isActive
    }

    public func body(content: Content) -> some View {
        content
    }
}

@frozen
public struct _InsettableBackgroundShapeModifier<Style: ShapeStyle, Bounds: InsettableShape>: ViewModifier {
    public var style: Style
    public var bounds: Bounds
    public var fillStyle: FillStyle

    public init(style: Style, bounds: Bounds, fillStyle: FillStyle = FillStyle()) {
        self.style = style
        self.bounds = bounds
        self.fillStyle = fillStyle
    }

    public func body(content: Content) -> some View {
        content
    }
}

// MARK: - Trait Keys

public struct OnMoveTraitKey: _ViewTraitKey {
    public static var defaultValue: ((IndexSet, Int) -> Void)? { nil }
}

public struct ZIndexTraitKey: _ViewTraitKey {
    public static var defaultValue: Double { 0 }
}

public struct LayoutPriorityTraitKey: _ViewTraitKey {
    public static var defaultValue: Double { 0 }
}

public struct IsSelectionEnabledTraitKey: _ViewTraitKey {
    public static var defaultValue: Bool { true }
}

// MARK: - Anchor, PopoverAttachmentAnchor & Container/Popover Modifiers

@usableFromInline
internal class AnchorValueBoxBase<Value> {
    internal let value: Value
    @usableFromInline
    internal init(value: Value) { self.value = value }
}

@usableFromInline
internal class AnchorBoxBase<Value> {
    internal let tag: Int
    @usableFromInline
    internal init(tag: Int) { self.tag = tag }
}

@frozen
public struct Anchor<Value> {
    @frozen
    public struct Source {
        private var box: AnchorBoxBase<Value>
        internal init(tag: Int) { self.box = AnchorBoxBase(tag: tag) }
    }

    fileprivate let box: AnchorValueBoxBase<Value>
    internal var value: Value { box.value }
    internal init(value: Value) { self.box = AnchorValueBoxBase(value: value) }
}

extension Anchor.Source where Value == CGRect {
    public static var bounds: Anchor<CGRect>.Source {
        Anchor<CGRect>.Source(tag: 0)
    }
}

public enum PopoverAttachmentAnchor {
    case rect(Anchor<CGRect>.Source)
    case point(UnitPoint)
}

extension View {
    public func popover<Content: View>(
        isPresented: Binding<Bool>,
        attachmentAnchor: PopoverAttachmentAnchor = .rect(.bounds),
        arrowEdge: Edge = .top,
        @ViewBuilder content: @escaping () -> Content
    ) -> some View {
        _ = isPresented
        _ = attachmentAnchor
        _ = arrowEdge
        _ = content
        return self
    }

    public func popoverCore<Content: View>(
        isPresented: Binding<Bool>,
        attachmentAnchor: PopoverAttachmentAnchor,
        arrowEdges: Edge.Set?,
        isDetachable: Bool,
        @ViewBuilder content: @escaping () -> Content
    ) -> some View {
        _ = isPresented
        _ = attachmentAnchor
        _ = arrowEdges
        _ = isDetachable
        _ = content
        return self
    }

    public func safeAreaBar<V: View>(
        edge: VerticalEdge,
        alignment: HorizontalAlignment = .center,
        spacing: CGFloat? = nil,
        @ViewBuilder content: () -> V
    ) -> some View {
        _ = edge
        _ = alignment
        _ = spacing
        _ = content()
        return self
    }

    public func containerCornerOffset(
        _ edges: Edge.Set,
        sizeToFit: Bool = false
    ) -> some View {
        _ = edges
        _ = sizeToFit
        return self
    }

    public func containerRelativeFrame(
        _ axes: Axis.Set,
        alignment: Alignment = .center
    ) -> some View {
        _ = axes
        _ = alignment
        return self
    }

    public func draggable<ID: Hashable & Sendable>(
        containerItemID: ID,
        containerNamespace: Namespace.ID? = nil
    ) -> some View {
        _ = containerItemID
        _ = containerNamespace
        return self
    }
}

// MARK: - ShareLink & DefaultShareLinkLabel

public struct DefaultShareLinkLabel: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public init() {}
    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(Text("Share"), environment: environment)
    }
}

public struct ShareLink<Data: RandomAccessCollection, PreviewImage, PreviewIcon, Label: View>: View, _LayoutNodeConvertible {
    public typealias Body = Never
    public let data: Data
    public let subject: Text?
    public let message: Text?
    public let label: Label

    internal init(data: Data, subject: Text? = nil, message: Text? = nil, label: Label) {
        self.data = data
        self.subject = subject
        self.message = message
        self.label = label
    }

    public var body: Never { fatalError() }

    public func _makeLayoutNode(environment: EnvironmentValues) -> LayoutNode {
        resolveViewToLayoutNode(label, environment: environment)
    }
}

extension ShareLink where PreviewImage == Never, PreviewIcon == Never, Label == DefaultShareLinkLabel {
    public init(
        item: URL,
        subject: Text? = nil,
        message: Text? = nil
    ) where Data == CollectionOfOne<URL> {
        self.init(
            data: CollectionOfOne(item),
            subject: subject,
            message: message,
            label: DefaultShareLinkLabel()
        )
    }
}

// MARK: - Log

@_silgen_name("os_log_create")
private func _eden_os_log_create(
    _ subsystem: UnsafePointer<CChar>,
    _ category: UnsafePointer<CChar>
) -> OSLog

public enum Log {
    public static var runtimeIssuesLog: OSLog {
        _eden_os_log_create("com.apple.SwiftUI", "Runtime Issues")
    }
}
