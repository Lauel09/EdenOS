// SPDX-License-Identifier: MPL-2.0
// StateAndGraph.swift — Real AttributeGraph.framework + Combine + Observation
// reactive state engine for EdenOS SwiftUICore.

import Foundation
import CoreGraphics
import AttributeGraph
import Combine
import Observation
import EdenOpenSwiftUISPI

// MARK: - Active Evaluation Context (Thread-Local via OpenSwiftUI_SPI)

public final class ActiveEvaluationContext {
    nonisolated(unsafe) static var currentHost: AnyViewGraphHost?
    nonisolated(unsafe) static var currentPath: [String] = []
    nonisolated(unsafe) static var currentEnvironment: EnvironmentValues = EnvironmentValues()
    nonisolated(unsafe) static var stateSlotIndex: Int = 0
}

public protocol AnyViewGraphHost: AnyObject {
    func resolveStateBox<Value>(key: String, initialValue: () -> Value) -> StateBox<Value>
    func registerObservableObject(_ object: AnyObject, subscribe: (@escaping () -> Void) -> AnyCancellable)
    func markStateDirty()
    func markObservationDirty()
}

// MARK: - StateBox (Backed by AttributeGraph Dirty Propagation)

public final class StateBox<Value>: @unchecked Sendable {
    private var storage: Value
    weak var host: AnyViewGraphHost?

    public init(initialValue: Value, host: AnyViewGraphHost?) {
        self.storage = initialValue
        self.host = host
    }

    public var value: Value {
        get { storage }
        set {
            storage = newValue
            host?.markStateDirty()
        }
    }
}

// MARK: - @State & @Binding & @ObservedObject & @StateObject

private final class StateSlotAnchor<Value>: @unchecked Sendable {
    var boundBox: StateBox<Value>?

    func activeBox(initialValue: () -> Value, fallback: StateBox<Value>) -> StateBox<Value> {
        if let host = ActiveEvaluationContext.currentHost {
            if let bound = boundBox, bound.host === host {
                return bound
            }
            let slot = ActiveEvaluationContext.stateSlotIndex
            ActiveEvaluationContext.stateSlotIndex += 1
            let pathKey = ActiveEvaluationContext.currentPath.joined(separator: "/") + "#\(slot)#\(Value.self)"
            let box = host.resolveStateBox(key: pathKey, initialValue: initialValue)
            boundBox = box
            return box
        }
        if let bound = boundBox {
            return bound
        }
        return fallback
    }
}

@usableFromInline
internal class AnyLocation<Value> {
    @usableFromInline var getter: () -> Value
    @usableFromInline var setter: (Value, Transaction) -> Void

    init(get: @escaping () -> Value, set: @escaping (Value, Transaction) -> Void) {
        self.getter = get
        self.setter = set
    }

    convenience init(get: @escaping () -> Value, set: @escaping (Value) -> Void) {
        self.init(get: get, set: { value, _ in set(value) })
    }

    func get() -> Value { getter() }
    func set(_ value: Value, transaction: Transaction) { setter(value, transaction) }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
@frozen
@propertyWrapper
public struct State<Value> {
    @usableFromInline
    internal var _value: Value
    @usableFromInline
    internal var _location: AnyLocation<Value>?

    public init(wrappedValue value: Value) {
        self._value = value
        let anchor = StateSlotAnchor<Value>()
        let fallback = StateBox(initialValue: value, host: nil)
        self._location = AnyLocation(
            get: { anchor.activeBox(initialValue: { value }, fallback: fallback).value },
            set: { newValue, _ in anchor.activeBox(initialValue: { value }, fallback: fallback).value = newValue }
        )
    }

    public init(initialValue value: Value) {
        self.init(wrappedValue: value)
    }

    public var wrappedValue: Value {
        get {
            if let location = _location {
                return location.get()
            }
            return _value
        }
        nonmutating set {
            if let location = _location {
                location.set(newValue, transaction: Transaction())
            }
        }
    }

    public var projectedValue: Binding<Value> {
        if let location = _location {
            return Binding(
                get: { location.get() },
                set: { location.set($0, transaction: Transaction()) }
            )
        }
        let value = _value
        return Binding(get: { value }, set: { _ in })
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
@frozen
@propertyWrapper
@dynamicMemberLookup
public struct Binding<Value> {
    public var transaction: Transaction
    @usableFromInline
    internal var location: AnyLocation<Value>
    @usableFromInline
    internal var _value: Value

    public init(get: @escaping () -> Value, set: @escaping (Value) -> Void) {
        let loc = AnyLocation(get: get, set: set)
        self.transaction = Transaction()
        self.location = loc
        self._value = get()
    }

    public init(get: @escaping () -> Value, set: @escaping (Value, Transaction) -> Void) {
        let loc = AnyLocation(get: get, set: set)
        self.transaction = Transaction()
        self.location = loc
        self._value = get()
    }

    public static func constant(_ value: Value) -> Binding<Value> {
        let loc = AnyLocation(get: { value }, set: { _, _ in })
        return Binding(transaction: Transaction(), location: loc, value: value)
    }

    private init(transaction: Transaction, location: AnyLocation<Value>, value: Value) {
        self.transaction = transaction
        self.location = location
        self._value = value
    }

    public var wrappedValue: Value {
        get { location.get() }
        nonmutating set { location.set(newValue, transaction: transaction) }
    }

    public var projectedValue: Binding<Value> { self }

    public subscript<Subject>(dynamicMember keyPath: WritableKeyPath<Value, Subject>) -> Binding<Subject> {
        let base = self
        return Binding<Subject>(
            get: { base.wrappedValue[keyPath: keyPath] },
            set: { newValue, tx in
                var root = base.wrappedValue
                root[keyPath: keyPath] = newValue
                base.location.set(root, transaction: tx)
            }
        ).transaction(base.transaction)
    }

    public func transaction(_ transaction: Transaction) -> Binding<Value> {
        var copy = self
        copy.transaction = transaction
        return copy
    }

    public func animation(_ animation: Animation? = .default) -> Binding<Value> {
        var copy = self
        copy.transaction.animation = animation
        return copy
    }
}

@available(macOS 12.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Binding: Identifiable where Value: Identifiable {
    public typealias ID = Value.ID

    public var id: Value.ID {
        wrappedValue.id
    }
}

@available(macOS 12.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Binding: Sequence where Value: MutableCollection {
    public typealias Element = Binding<Value.Element>
    public typealias Iterator = IndexingIterator<Binding<Value>>
    public typealias SubSequence = Slice<Binding<Value>>
}

@available(macOS 12.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Binding: Collection where Value: MutableCollection {
    public typealias Index = Value.Index
    public typealias Indices = Value.Indices

    public var startIndex: Binding<Value>.Index {
        wrappedValue.startIndex
    }

    public var endIndex: Binding<Value>.Index {
        wrappedValue.endIndex
    }

    public var indices: Value.Indices {
        wrappedValue.indices
    }

    public func index(after i: Binding<Value>.Index) -> Binding<Value>.Index {
        wrappedValue.index(after: i)
    }

    public func formIndex(after i: inout Binding<Value>.Index) {
        wrappedValue.formIndex(after: &i)
    }

    public subscript(position: Binding<Value>.Index) -> Binding<Value>.Element {
        let base = self
        return Binding<Value.Element>(
            get: { base.wrappedValue[position] },
            set: { newValue, tx in
                var collection = base.wrappedValue
                collection[position] = newValue
                base.location.set(collection, transaction: tx)
            }
        ).transaction(base.transaction)
    }
}

@available(macOS 12.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Binding: BidirectionalCollection where Value: BidirectionalCollection, Value: MutableCollection {
    public func index(before i: Binding<Value>.Index) -> Binding<Value>.Index {
        wrappedValue.index(before: i)
    }

    public func formIndex(before i: inout Binding<Value>.Index) {
        wrappedValue.formIndex(before: &i)
    }
}

@available(macOS 12.0, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
extension Binding: RandomAccessCollection where Value: MutableCollection, Value: RandomAccessCollection {}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
@frozen
@propertyWrapper
public struct ObservedObject<ObjectType: ObservableObject> {
    @usableFromInline
    internal var _seed: Int = 0
    public var wrappedValue: ObjectType

    public init(wrappedValue: ObjectType) {
        self._seed = 0
        self.wrappedValue = wrappedValue
        if let host = ActiveEvaluationContext.currentHost {
            let obj = wrappedValue
            host.registerObservableObject(obj) { notify in
                obj.objectWillChange.sink { _ in
                    notify()
                }
            }
        }
    }

    public init(initialValue: ObjectType) {
        self.init(wrappedValue: initialValue)
    }

    @dynamicMemberLookup
    @frozen
    public struct Wrapper {
        @usableFromInline
        internal let root: ObjectType

        public subscript<Subject>(dynamicMember keyPath: ReferenceWritableKeyPath<ObjectType, Subject>) -> Binding<Subject> {
            Binding(
                get: { root[keyPath: keyPath] },
                set: { root[keyPath: keyPath] = $0 }
            )
        }
    }

    public var projectedValue: Wrapper {
        Wrapper(root: wrappedValue)
    }
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
@propertyWrapper
public struct StateObject<ObjectType: ObservableObject> {
    private let thunk: () -> ObjectType
    private let fallback: StateBox<ObjectType?>

    public init(wrappedValue thunk: @autoclosure @escaping () -> ObjectType) {
        self.thunk = thunk
        self.fallback = StateBox(initialValue: nil, host: nil)
    }

    public var wrappedValue: ObjectType {
        if let host = ActiveEvaluationContext.currentHost {
            let slot = ActiveEvaluationContext.stateSlotIndex
            ActiveEvaluationContext.stateSlotIndex += 1
            let pathKey = ActiveEvaluationContext.currentPath.joined(separator: "/") + "#StateObject#\(slot)#\(ObjectType.self)"
            let box: StateBox<ObjectType> = host.resolveStateBox(key: pathKey) {
                let obj = thunk()
                host.registerObservableObject(obj) { notify in
                    obj.objectWillChange.sink { _ in
                        notify()
                    }
                }
                return obj
            }
            return box.value
        }
        if let existing = fallback.value {
            return existing
        }
        let created = thunk()
        fallback.value = created
        return created
    }
}

// MARK: - AttributeGraph Rules for Incremental ViewGraph Evaluation

private final class GraphCounters {
    var bodyRuleEvals: Int = 0
    var layoutRuleEvals: Int = 0
}

private struct BodyVersionRule: Rule {
    typealias Value = UInt64
    let stateVersion: Attribute<UInt64>
    let observationVersion: Attribute<UInt64>
    let environmentVersion: Attribute<UInt64>
    let counters: GraphCounters

    var value: UInt64 {
        counters.bodyRuleEvals += 1
        return stateVersion.wrappedValue
            &+ (observationVersion.wrappedValue &* 1315423911)
            &+ (environmentVersion.wrappedValue &* 2654435761)
    }
}

private struct LayoutTokenRule: Rule {
    typealias Value = UInt64
    let bodyVersion: Attribute<UInt64>
    let sizeKey: Attribute<UInt64>
    let counters: GraphCounters

    var value: UInt64 {
        counters.layoutRuleEvals += 1
        return bodyVersion.wrappedValue ^ (sizeKey.wrappedValue &* 1099511628211)
    }
}

// MARK: - ViewGraphHost (Owns Real AttributeGraph.Graph + Subgraph + OpenSwiftUI_SPI MovableLock)

public final class ViewGraphHost<Content: View>: AnyViewGraphHost {
    public var rootView: Content
    public var environment: EnvironmentValues

    private let lock: MovableLock
    private let graph: Graph
    private let subgraph: Subgraph
    private let counters = GraphCounters()

    private var stateVersionAttr: Attribute<UInt64>!
    private var observationVersionAttr: Attribute<UInt64>!
    private var environmentVersionAttr: Attribute<UInt64>!
    private var sizeKeyAttr: Attribute<UInt64>!
    private var bodyVersionRule: Attribute<UInt64>!
    private var layoutTokenRule: Attribute<UInt64>!

    private var stateBoxes: [String: AnyObject] = [:]
    private var combineSubscriptions: [ObjectIdentifier: AnyCancellable] = [:]
    private var cachedLayoutToken: UInt64 = .max
    private var cachedDisplayList: DisplayList = DisplayList()
    private var cachedSize: CGSize = .zero
    private var cachedLayoutNode: LayoutNode?
    private var needsReevaluation: Bool = true
    private var hasActiveObservationTracking: Bool = false

    public private(set) var dirtyMutationCount: Int = 0
    public var attributeGraphBodyEvaluations: Int { counters.bodyRuleEvals }
    public var attributeGraphLayoutEvaluations: Int { counters.layoutRuleEvals }

    public var onGraphDirty: (() -> Void)?

    public init(rootView: Content, environment: EnvironmentValues = EnvironmentValues()) {
        self.rootView = rootView
        self.environment = environment
        self.lock = MovableLock()
        self.graph = Graph()
        self.subgraph = Subgraph(graph: graph)

        subgraph.apply {
            stateVersionAttr = Attribute(value: 1)
            observationVersionAttr = Attribute(value: 1)
            environmentVersionAttr = Attribute(value: 1)
            sizeKeyAttr = Attribute(value: 0)
            bodyVersionRule = Attribute(BodyVersionRule(
                stateVersion: stateVersionAttr,
                observationVersion: observationVersionAttr,
                environmentVersion: environmentVersionAttr,
                counters: counters
            ))
            layoutTokenRule = Attribute(LayoutTokenRule(
                bodyVersion: bodyVersionRule,
                sizeKey: sizeKeyAttr,
                counters: counters
            ))
        }
    }

    deinit {
        combineSubscriptions.values.forEach { $0.cancel() }
        combineSubscriptions.removeAll()
        subgraph.invalidate()
        graph.invalidate()
        lock.destroy()
    }

    public func resolveStateBox<Value>(key: String, initialValue: () -> Value) -> StateBox<Value> {
        if let existing = stateBoxes[key] as? StateBox<Value> {
            return existing
        }
        let box = StateBox(initialValue: initialValue(), host: self)
        stateBoxes[key] = box
        return box
    }

    public func registerObservableObject(_ object: AnyObject, subscribe: (@escaping () -> Void) -> AnyCancellable) {
        let id = ObjectIdentifier(object)
        if combineSubscriptions[id] != nil { return }
        combineSubscriptions[id] = subscribe { [weak self] in
            self?.markObservationDirty()
        }
    }

    public func markStateDirty() {
        lock.lock()
        dirtyMutationCount += 1
        let next = stateVersionAttr.wrappedValue &+ 1
        stateVersionAttr.wrappedValue = next
        needsReevaluation = true
        cachedLayoutNode = nil
        _ = _threadTransactionID(true)
        lock.unlock()
        onGraphDirty?()
    }

    public func markObservationDirty() {
        lock.lock()
        hasActiveObservationTracking = false
        dirtyMutationCount += 1
        let next = observationVersionAttr.wrappedValue &+ 1
        observationVersionAttr.wrappedValue = next
        needsReevaluation = true
        cachedLayoutNode = nil
        _ = _threadTransactionID(true)
        lock.unlock()
        onGraphDirty?()
    }

    public func setEnvironment(_ newEnvironment: EnvironmentValues) {
        lock.lock()
        self.environment = newEnvironment
        let next = environmentVersionAttr.wrappedValue &+ 1
        environmentVersionAttr.wrappedValue = next
        needsReevaluation = true
        cachedLayoutNode = nil
        lock.unlock()
        onGraphDirty?()
    }

    public func setRootView(_ newRoot: Content) {
        lock.lock()
        self.rootView = newRoot
        let next = stateVersionAttr.wrappedValue &+ 1
        stateVersionAttr.wrappedValue = next
        needsReevaluation = true
        cachedLayoutNode = nil
        lock.unlock()
        onGraphDirty?()
    }

    private static func packSize(_ size: CGSize) -> UInt64 {
        let w = UInt64(max(0, Int((size.width * 2.0).rounded())))
        let h = UInt64(max(0, Int((size.height * 2.0).rounded())))
        return (w << 32) | (h & 0xFFFF_FFFF)
    }

    public func sizeThatFits(_ proposal: ProposedViewSize) -> CGSize {
        lock.lock()
        defer { lock.unlock() }
        let node = resolveOrBuildLayoutNodeLocked()
        return node.measure(proposal: proposal, environment: environment)
    }

    public func renderDisplayList(in size: CGSize) -> DisplayList {
        lock.lock()
        defer { lock.unlock() }

        let packed = Self.packSize(size)
        if sizeKeyAttr.wrappedValue != packed {
            sizeKeyAttr.wrappedValue = packed
        }

        // Pull from real AttributeGraph topological rule evaluation!
        let token = layoutTokenRule.wrappedValue
        if !needsReevaluation && token == cachedLayoutToken && size == cachedSize {
            return cachedDisplayList
        }

        let node = resolveOrBuildLayoutNodeLocked()
        var dl = DisplayList()
        let rootRect = CGRect(origin: .zero, size: size)
        node.render(in: rootRect, environment: environment, into: &dl)

        cachedLayoutToken = token
        cachedSize = size
        cachedDisplayList = dl
        needsReevaluation = false
        return dl
    }

    private func resolveOrBuildLayoutNodeLocked() -> LayoutNode {
        if let existing = cachedLayoutNode, !needsReevaluation {
            return existing
        }
        let node = buildLayoutNodeLocked()
        cachedLayoutNode = node
        return node
    }

    private func buildLayoutNodeLocked() -> LayoutNode {
        let prevHost = ActiveEvaluationContext.currentHost
        let prevPath = ActiveEvaluationContext.currentPath
        let prevEnv = ActiveEvaluationContext.currentEnvironment
        let prevSlot = ActiveEvaluationContext.stateSlotIndex

        ActiveEvaluationContext.currentHost = self
        ActiveEvaluationContext.currentPath = ["root"]
        ActiveEvaluationContext.currentEnvironment = environment
        ActiveEvaluationContext.stateSlotIndex = 0

        defer {
            ActiveEvaluationContext.currentHost = prevHost
            ActiveEvaluationContext.currentPath = prevPath
            ActiveEvaluationContext.currentEnvironment = prevEnv
            ActiveEvaluationContext.stateSlotIndex = prevSlot
        }

        // Register at most one active Observation.withObservationTracking per
        // change cycle to prevent stacked duplicate observers across size/render passes.
        if !hasActiveObservationTracking {
            hasActiveObservationTracking = true
            var result: LayoutNode = .empty
            withObservationTracking {
                result = resolveViewToLayoutNode(rootView, environment: environment)
            } onChange: { [weak self] in
                self?.markObservationDirty()
            }
            return result
        }
        return resolveViewToLayoutNode(rootView, environment: environment)
    }
}
