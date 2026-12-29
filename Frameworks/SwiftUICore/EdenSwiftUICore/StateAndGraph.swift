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
    nonisolated(unsafe) static var appearanceSlotIndex: Int = 0
    nonisolated(unsafe) static var onChangeSlotIndex: Int = 0
    nonisolated(unsafe) static var resolveDepth: Int = 0
    nonisolated(unsafe) static var resolveTrace: [String] = []

    public static var currentHostForViewGraph: AnyViewGraphHost? {
        currentHost
    }

    public static func _edenResolveOnChange<Value: Equatable>(
        value: Value,
        initial: Bool,
        action: @escaping (Value, Value) -> Void
    ) {
        let slot = onChangeSlotIndex
        onChangeSlotIndex += 1
        let path = currentPath.joined(separator: "/")
        let key = "\(path)#onChange#\(slot)#\(Value.self)"
        currentHost?.resolveOnChange(
            key: key,
            value: value,
            initial: initial,
            action: action
        )
    }
}

public protocol AnyViewGraphHost: AnyObject {
    func resolveStateBox<Value>(key: String, initialValue: () -> Value) -> StateBox<Value>
    func registerObservableObject(_ object: AnyObject, subscribe: (@escaping () -> Void) -> AnyCancellable)
    func registerEnvironmentObject(key: String, object: AnyObject?, subscribe: (@escaping () -> Void) -> AnyCancellable)
    func resolveOnChange<Value: Equatable>(
        key: String,
        value: Value,
        initial: Bool,
        action: @escaping (Value, Value) -> Void
    )
    func registerAppearanceAction(key: String, appear: (() -> Void)?, disappear: (() -> Void)?)
    func markStateDirty()
    func markObservationDirty()
}

private final class OnChangeValueBox<Value> {
    let value: Value

    init(_ value: Value) {
        self.value = value
    }
}

private struct EnvironmentObjectSubscription {
    let object: AnyObject
    let cancellable: AnyCancellable
}

/// SPI used by SwiftUI modifiers that carry appearance lifecycle closures.
public protocol _EdenAppearanceActionProviding {
    var _edenAppearAction: (() -> Void)? { get }
    var _edenDisappearAction: (() -> Void)? { get }
}

/// SPI used by the view resolver to connect `State(initialValue:)` storage
/// (whose inlined initializer leaves `_location` nil) to the owning graph host.
public protocol _EdenStateProperty {
    static func _edenInjectState(host: AnyViewGraphHost, key: String, into storage: UnsafeMutableRawPointer)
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

// MARK: - AnyLocation (SDK-Compatible @State / @Binding / @FocusState Backing)

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
open class AnyLocationBase: @unchecked Sendable {
    public init() {}
}

@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
open class AnyLocation<Value>: AnyLocationBase, @unchecked Sendable {
    public override init() {
        super.init()
    }

    open func get() -> Value {
        fatalError("AnyLocation.get() must be overridden")
    }

    open func set(_ value: Value, transaction: Transaction) {
        _ = (value, transaction)
        fatalError("AnyLocation.set(_:transaction:) must be overridden")
    }
}

public final class StateBoxLocation<Value>: AnyLocation<Value>, @unchecked Sendable {
    private let fallbackBox: StateBox<Value>
    private var boundBox: StateBox<Value>?
    private let initialValue: () -> Value

    public init(initialValue: Value) {
        self.initialValue = { initialValue }
        self.fallbackBox = StateBox(initialValue: initialValue, host: nil)
        super.init()
    }

    internal func _edenBind(to box: StateBox<Value>) {
        boundBox = box
    }

    private var activeBox: StateBox<Value> {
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
        return fallbackBox
    }

    public override func get() -> Value {
        activeBox.value
    }

    public override func set(_ value: Value, transaction: Transaction) {
        _ = transaction
        activeBox.value = value
    }
}

public final class ClosureLocation<Value>: AnyLocation<Value>, @unchecked Sendable {
    private let getter: () -> Value
    private let setter: (Value, Transaction) -> Void

    public init(get: @escaping () -> Value, set: @escaping (Value, Transaction) -> Void) {
        self.getter = get
        self.setter = set
        super.init()
    }

    public override func get() -> Value {
        getter()
    }

    public override func set(_ value: Value, transaction: Transaction) {
        setter(value, transaction)
    }
}

// MARK: - @State & @Binding & @ObservedObject & @StateObject

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
@propertyWrapper
public struct State<Value> {
    @usableFromInline
    internal var _value: Value
    @usableFromInline
    internal var _location: AnyLocation<Value>?

    public init(wrappedValue value: Value) {
        self._value = value
        self._location = StateBoxLocation(initialValue: value)
    }

    @_alwaysEmitIntoClient
    public init(initialValue value: Value) {
        self._value = value
        self._location = nil
    }

    public var wrappedValue: Value {
        get {
            if let loc = _location {
                return loc.get()
            }
            return _value
        }
        nonmutating set {
            _location?.set(newValue, transaction: Transaction())
        }
    }

    public var projectedValue: Binding<Value> {
        if let loc = _location {
            return Binding(transaction: Transaction(), location: loc, _value: loc.get())
        }
        let fallback = StateBoxLocation(initialValue: _value)
        return Binding(transaction: Transaction(), location: fallback, _value: _value)
    }
}

@available(macOS 10.15, *)
extension State: _EdenStateProperty {
    public static func _edenInjectState(host: AnyViewGraphHost, key: String, into storage: UnsafeMutableRawPointer) {
        let state = storage.assumingMemoryBound(to: State<Value>.self)
        guard state.pointee._location == nil else { return }
        let initial = state.pointee._value
        let box = host.resolveStateBox(key: key, initialValue: { initial })
        let location = StateBoxLocation(initialValue: initial)
        location._edenBind(to: box)
        state.pointee._location = location
    }
}

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
@propertyWrapper
@dynamicMemberLookup
public struct Binding<Value> {
    public var transaction: Transaction
    public var location: AnyLocation<Value>
    public var _value: Value

    public init(transaction: Transaction, location: AnyLocation<Value>, _value: Value) {
        self.transaction = transaction
        self.location = location
        self._value = _value
    }

    public init(get: @escaping () -> Value, set: @escaping (Value) -> Void) {
        let loc = ClosureLocation<Value>(get: get, set: { value, _ in set(value) })
        self.transaction = Transaction()
        self.location = loc
        self._value = get()
    }

    public init(get: @escaping () -> Value, set: @escaping (Value, Transaction) -> Void) {
        let loc = ClosureLocation<Value>(get: get, set: set)
        self.transaction = Transaction()
        self.location = loc
        self._value = get()
    }

    public static func constant(_ value: Value) -> Binding<Value> {
        let loc = ClosureLocation<Value>(get: { value }, set: { _, _ in })
        return Binding(transaction: Transaction(), location: loc, _value: value)
    }

    public var wrappedValue: Value {
        get { location.get() }
        nonmutating set { location.set(newValue, transaction: transaction) }
    }

    public var projectedValue: Binding<Value> { self }

    public subscript<Subject>(dynamicMember keyPath: WritableKeyPath<Value, Subject>) -> Binding<Subject> {
        let baseLoc = self.location
        let baseTransaction = self.transaction
        return Binding<Subject>(
            get: { baseLoc.get()[keyPath: keyPath] },
            set: { newValue, tx in
                var root = baseLoc.get()
                root[keyPath: keyPath] = newValue
                baseLoc.set(root, transaction: tx)
            }
        ).transaction(baseTransaction)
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
        let baseLoc = self.location
        let baseTransaction = self.transaction
        return Binding<Value.Element>(
            get: { baseLoc.get()[position] },
            set: { newValue, tx in
                var collection = baseLoc.get()
                collection[position] = newValue
                baseLoc.set(collection, transaction: tx)
            }
        ).transaction(baseTransaction)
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

@frozen
@available(macOS 10.15, *)
@_originallyDefinedIn(module: "SwiftUI", macOS 14.0)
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

private struct AppearanceActionEntry {
    let appear: (() -> Void)?
    let disappear: (() -> Void)?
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
    private var environmentObjectSubscriptions: [String: EnvironmentObjectSubscription] = [:]
    private var environmentObjectActiveKeys: Set<String> = []
    private var onChangeValues: [String: Any] = [:]
    private var onChangeActiveKeys: Set<String> = []
    private var pendingOnChangeActions: [() -> Void] = []
    private var cachedLayoutToken: UInt64 = .max
    private var cachedDisplayList: DisplayList = DisplayList()
    private var cachedSize: CGSize = .zero
    private var cachedLayoutNode: LayoutNode?
    private var needsReevaluation: Bool = true
    private var hasActiveObservationTracking: Bool = false
    private var pendingAppearanceActions: [String: AppearanceActionEntry] = [:]
    private var pendingAppearanceOrder: [String] = []
    private var activeAppearanceActions: [String: AppearanceActionEntry] = [:]
    private var activeAppearanceOrder: [String] = []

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
        environmentObjectSubscriptions.values.forEach { $0.cancellable.cancel() }
        environmentObjectSubscriptions.removeAll()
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

    public func registerEnvironmentObject(
        key: String,
        object: AnyObject?,
        subscribe: (@escaping () -> Void) -> AnyCancellable
    ) {
        lock.lock()
        defer { lock.unlock() }
        environmentObjectActiveKeys.insert(key)
        guard let object else {
            if let existing = environmentObjectSubscriptions.removeValue(forKey: key) {
                existing.cancellable.cancel()
            }
            return
        }
        if let existing = environmentObjectSubscriptions[key], existing.object === object {
            return
        }
        if let existing = environmentObjectSubscriptions.removeValue(forKey: key) {
            existing.cancellable.cancel()
        }
        let cancellable = subscribe { [weak self] in
            self?.markObservationDirty()
        }
        environmentObjectSubscriptions[key] = EnvironmentObjectSubscription(
            object: object,
            cancellable: cancellable
        )
    }

    public func resolveOnChange<Value: Equatable>(
        key: String,
        value: Value,
        initial: Bool,
        action: @escaping (Value, Value) -> Void
    ) {
        lock.lock()
        defer { lock.unlock() }
        onChangeActiveKeys.insert(key)
        if let box = onChangeValues[key] as? OnChangeValueBox<Value> {
            let oldValue = box.value
            if oldValue != value {
                onChangeValues[key] = OnChangeValueBox(value)
                pendingOnChangeActions.append { action(oldValue, value) }
            }
        } else {
            onChangeValues[key] = OnChangeValueBox(value)
            if initial {
                pendingOnChangeActions.append { action(value, value) }
            }
        }
    }

    public func registerAppearanceAction(key: String, appear: (() -> Void)?, disappear: (() -> Void)?) {
        if pendingAppearanceActions[key] == nil {
            pendingAppearanceOrder.append(key)
        }
        pendingAppearanceActions[key] = AppearanceActionEntry(appear: appear, disappear: disappear)
    }

    private func commitAppearanceActionsLocked() {
        let pending = pendingAppearanceActions
        let pendingOrder = pendingAppearanceOrder
        var actions: [() -> Void] = []
        for key in activeAppearanceOrder where pending[key] == nil {
            if let disappear = activeAppearanceActions[key]?.disappear {
                actions.append(disappear)
            }
        }
        for key in pendingOrder {
            guard let entry = pending[key] else { continue }
            if activeAppearanceActions[key] == nil, let appear = entry.appear {
                actions.append(appear)
            }
        }
        activeAppearanceActions = pending
        activeAppearanceOrder = pendingOrder
        pendingAppearanceActions.removeAll(keepingCapacity: true)
        pendingAppearanceOrder.removeAll(keepingCapacity: true)
        guard !actions.isEmpty else { return }
        DispatchQueue.main.async {
            for action in actions {
                action()
            }
        }
    }

    public func viewDidDisappear() {
        lock.lock()
        let actions = activeAppearanceOrder.compactMap { activeAppearanceActions[$0]?.disappear }
        activeAppearanceActions.removeAll()
        activeAppearanceOrder.removeAll()
        pendingAppearanceActions.removeAll()
        pendingAppearanceOrder.removeAll()
        lock.unlock()
        guard !actions.isEmpty else { return }
        DispatchQueue.main.async {
            for action in actions {
                action()
            }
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
        if Thread.isMainThread {
            DispatchQueue.main.async { [weak self] in
                self?.onGraphDirty?()
            }
        } else {
            onGraphDirty?()
        }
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

        let packed = Self.packSize(size)
        if sizeKeyAttr.wrappedValue != packed {
            sizeKeyAttr.wrappedValue = packed
        }

        // Pull from real AttributeGraph topological rule evaluation!
        let token = layoutTokenRule.wrappedValue
        if !needsReevaluation && token == cachedLayoutToken && size == cachedSize {
            let actions = pendingOnChangeActions
            pendingOnChangeActions.removeAll(keepingCapacity: true)
            let result = cachedDisplayList
            lock.unlock()
            for action in actions {
                action()
            }
            return result
        }

        let node = resolveOrBuildLayoutNodeLocked()
        commitAppearanceActionsLocked()
        var dl = DisplayList()
        let rootRect = CGRect(origin: .zero, size: size)
        node.render(in: rootRect, environment: environment, into: &dl)

        cachedLayoutToken = token
        cachedSize = size
        cachedDisplayList = dl
        needsReevaluation = false
        let actions = pendingOnChangeActions
        pendingOnChangeActions.removeAll(keepingCapacity: true)
        lock.unlock()
        for action in actions {
            action()
        }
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
        let prevAppearanceSlot = ActiveEvaluationContext.appearanceSlotIndex
        let prevOnChangeSlot = ActiveEvaluationContext.onChangeSlotIndex

        ActiveEvaluationContext.currentHost = self
        ActiveEvaluationContext.currentPath = ["root"]
        ActiveEvaluationContext.currentEnvironment = environment
        ActiveEvaluationContext.stateSlotIndex = 0
        ActiveEvaluationContext.appearanceSlotIndex = 0
        ActiveEvaluationContext.onChangeSlotIndex = 0
        pendingAppearanceActions.removeAll(keepingCapacity: true)
        pendingAppearanceOrder.removeAll(keepingCapacity: true)
        onChangeActiveKeys.removeAll(keepingCapacity: true)
        environmentObjectActiveKeys.removeAll(keepingCapacity: true)

        defer {
            ActiveEvaluationContext.currentHost = prevHost
            ActiveEvaluationContext.currentPath = prevPath
            ActiveEvaluationContext.currentEnvironment = prevEnv
            ActiveEvaluationContext.stateSlotIndex = prevSlot
            ActiveEvaluationContext.appearanceSlotIndex = prevAppearanceSlot
            ActiveEvaluationContext.onChangeSlotIndex = prevOnChangeSlot
        }

        // Register at most one active Observation.withObservationTracking per
        // change cycle to prevent stacked duplicate observers across size/render passes.
        let result: LayoutNode
        if !hasActiveObservationTracking {
            hasActiveObservationTracking = true
            var built: LayoutNode = .empty
            withObservationTracking {
                built = resolveViewToLayoutNode(rootView, environment: environment)
            } onChange: { [weak self] in
                self?.markObservationDirty()
            }
            result = built
        } else {
            result = resolveViewToLayoutNode(rootView, environment: environment)
        }
        pruneInactiveViewObservationsLocked()
        return result
    }

    private func pruneInactiveViewObservationsLocked() {
        for key in onChangeValues.keys.filter({ !onChangeActiveKeys.contains($0) }) {
            onChangeValues.removeValue(forKey: key)
        }
        for key in environmentObjectSubscriptions.keys.filter({ !environmentObjectActiveKeys.contains($0) }) {
            environmentObjectSubscriptions.removeValue(forKey: key)?.cancellable.cancel()
        }
        onChangeActiveKeys.removeAll(keepingCapacity: true)
        environmentObjectActiveKeys.removeAll(keepingCapacity: true)
    }
}
