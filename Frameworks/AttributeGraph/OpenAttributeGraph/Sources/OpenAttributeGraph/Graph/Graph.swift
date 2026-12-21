//
//  Graph.swift
//  OpenAttributeGraph
//
//  Audited for 3.2.1
//  Status: WIP

public import OpenAttributeGraphCxx

private final class _OAGUpdateClosureBox {
    let fn: (UnsafeMutableRawPointer, AnyAttribute) -> Void
    init(_ fn: @escaping (UnsafeMutableRawPointer, AnyAttribute) -> Void) {
        self.fn = fn
    }
}

private let _oagUpdateTrampoline: @convention(c) (UnsafeMutableRawPointer?, UnsafeMutableRawPointer, AnyAttribute) -> Void = { ctx, bodyPtr, attr in
    guard let ctx else { return }
    let box = Unmanaged<_OAGUpdateClosureBox>.fromOpaque(ctx).takeUnretainedValue()
    box.fn(bodyPtr, attr)
}

@_silgen_name("_OAGGraphInternAttributeType")
private func _OAGGraphInternAttributeType(
    _ ctx: GraphContext,
    _ bodyType: Metadata,
    _ valueType: Metadata,
    _ flags: UInt32,
    _ trampoline: @convention(c) (UnsafeMutableRawPointer?, UnsafeMutableRawPointer, AnyAttribute) -> Void,
    _ closureCtx: UnsafeMutableRawPointer
) -> Int

extension Graph {
    public static func typeIndex(
        ctx: GraphContext,
        body: _AttributeBody.Type,
        valueType: Metadata,
        flags: _AttributeType.Flags,
        update: AttributeUpdateBlock
    ) -> Int {
        let fn = update()
        let boxPtr = Unmanaged.passRetained(_OAGUpdateClosureBox(fn)).toOpaque()
        return _OAGGraphInternAttributeType(
            ctx,
            Metadata(body),
            valueType,
            flags.rawValue,
            _oagUpdateTrampoline,
            boxPtr
        )
    }
}

@_silgen_name("OAGGraphSetInvalidationCallback")
private func OAGGraphSetInvalidationCallback(
    graph: Graph,
    _ callback: @escaping (AnyAttribute) -> Void
)

@_silgen_name("OAGGraphSetUpdateCallback")
private func OAGGraphSetUpdateCallback(
    graph: Graph,
    _ callback: @escaping () -> Void
)

extension Graph {
    public static func withoutUpdate<V>(_ body: () -> V) -> V {
        let update = clearUpdate()
        defer { setUpdate(update) }
        return body()
    }

    public func withoutSubgraphInvalidation<V>(_ body: () -> V) -> V {
        preconditionFailure("TODO")
    }

    public func withDeadline<V>(
        _: UInt64,
        _: () -> V
    ) -> V {
        preconditionFailure("TODO")
    }

    public func onInvalidation(_ callback: @escaping (AnyAttribute) -> Void) {
        OAGGraphSetInvalidationCallback(graph: self, callback)
    }

    public func onUpdate(_ callback: @escaping () -> Void) {
        OAGGraphSetUpdateCallback(graph: self, callback)
    }

    public func withMainThreadHandler(_: (() -> Void) -> Void, do: () -> Void) {
        // TODO: OAGGraphWithMainThreadHandler
        preconditionFailure("TODO")
    }
}

extension Graph {
    @_transparent
    public func startProfiling() {
        __OAGGraphStartProfiling(self)
    }

    @_transparent
    public func stopProfiling() {
        __OAGGraphStopProfiling(self)
    }

    @_transparent
    public func resetProfile() {
        __OAGGraphResetProfile(self)
    }

    public static func startProfiling() {
        __OAGGraphStartProfiling(nil)
    }

    public static func stopProfiling() {
        __OAGGraphStopProfiling(nil)
    }

    public static func resetProfile() {
        __OAGGraphResetProfile(nil)
    }
}

extension Graph {
    @_transparent
    public var mainUpdates: Int { numericCast(counter(for: .mainThreadUpdates)) }
}

extension Graph {
    // NOTE: Currently Swift does not support generic computed variable
    @_silgen_name("OAGGraphGetOutputValue")
    @inline(__always)
    @inlinable
    public static func outputValue<Value>() -> UnsafePointer<Value>?

    @_silgen_name("OAGGraphSetOutputValue")
    @inline(__always)
    @inlinable
    public static func setOutputValue<Value>(_ value: UnsafePointer<Value>)
}

extension Graph {
    public func archiveJSON(name: String?) {
        _ = name
    }
}
