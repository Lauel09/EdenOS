// SPDX-License-Identifier: MPL-2.0
// Dual-arch Synchronization Swift overlay for EdenOS (arm64 + x86_64).
// ABI-compatible with Apple macOS 15+ libswiftSynchronization.dylib
// (@frozen _Cell, _MutexHandle, and Mutex<Value> backed by os_unfair_lock).

import Swift
import Darwin

@usableFromInline
@frozen
@_rawLayout(like: Value)
internal struct _Cell<Value: ~Copyable>: ~Copyable {
    @usableFromInline
    @_transparent
    internal var _address: UnsafeMutablePointer<Value> {
        UnsafeMutablePointer<Value>(_rawAddress)
    }

    @usableFromInline
    @_transparent
    internal var _rawAddress: Builtin.RawPointer {
        Builtin.addressOfRawLayout(self)
    }

    @usableFromInline
    @_transparent
    internal init(_ initialValue: consuming Value) {
        _address.initialize(to: initialValue)
    }

    @inlinable
    deinit {
        _address.deinitialize(count: 1)
    }
}

@frozen
@_staticExclusiveOnly
public struct _MutexHandle: ~Copyable {
    @usableFromInline
    internal let value: _Cell<os_unfair_lock>

    @_transparent
    public init() {
        value = _Cell(os_unfair_lock())
    }

    @usableFromInline
    @_transparent
    internal borrowing func _lock() {
        os_unfair_lock_lock(value._address)
    }

    @usableFromInline
    @_transparent
    internal borrowing func _tryLock() -> Bool {
        os_unfair_lock_trylock(value._address)
    }

    @usableFromInline
    @_transparent
    internal borrowing func _unlock() {
        os_unfair_lock_unlock(value._address)
    }
}

@frozen
@_staticExclusiveOnly
public struct Mutex<Value: ~Copyable>: ~Copyable {
    @usableFromInline
    internal let handle: _MutexHandle = _MutexHandle()

    @usableFromInline
    internal let value: _Cell<Value>

    @_transparent
    public init(_ initialValue: consuming sending Value) {
        value = _Cell(initialValue)
    }
}

extension Mutex: @unchecked Sendable where Value: ~Copyable {}

extension Mutex where Value: ~Copyable {
    @_transparent
    public borrowing func withLock<Result: ~Copyable, E: Error>(
        _ body: (inout sending Value) throws(E) -> sending Result
    ) throws(E) -> sending Result {
        handle._lock()
        defer {
            handle._unlock()
        }
        return try body(&value._address.pointee)
    }

    @_transparent
    public borrowing func withLockIfAvailable<Result: ~Copyable, E: Error>(
        _ body: (inout sending Value) throws(E) -> sending Result
    ) throws(E) -> sending Result? {
        guard handle._tryLock() else {
            return nil
        }
        defer {
            handle._unlock()
        }
        return try body(&value._address.pointee)
    }
}
