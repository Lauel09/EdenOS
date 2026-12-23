// SPDX-License-Identifier: MPL-2.0
// Dual-arch os Swift overlay for EdenOS (arm64 + x86_64).

import Darwin
import os.log

@_silgen_name("os_log_create")
private func _c_os_log_create(_ subsystem: UnsafePointer<CChar>, _ category: UnsafePointer<CChar>) -> OSLog

@_silgen_name("eden_os_log_default")
private func _eden_os_log_default() -> OSLog

@_silgen_name("eden_swift_os_log_emit")
private func _eden_swift_os_log_emit(_ log: OSLog, _ type: OSLogType, _ msg: UnsafePointer<CChar>)

public struct Logger {
    public let logObject: OSLog

    public init(subsystem: String, category: String) {
        self.logObject = subsystem.withCString { sub in
            category.withCString { cat in
                _c_os_log_create(sub, cat)
            }
        }
    }
}

extension OSLogType {
    public static var `default`: OSLogType { OSLogType(0x00) }
    public static var info: OSLogType { OSLogType(0x01) }
    public static var debug: OSLogType { OSLogType(0x02) }
    public static var error: OSLogType { OSLogType(0x10) }
    public static var fault: OSLogType { OSLogType(0x11) }
}

extension OSLog {
    public static var `default`: OSLog { _eden_os_log_default() }
}

@_silgen_name("$sSo9OS_os_logC0B0E9subsystem8categoryABSS_SStcfC")
public func _eden_os_log_alloc_init(subsystem: String, category: String) -> OSLog {
    return subsystem.withCString { sub in
        category.withCString { cat in
            _c_os_log_create(sub, cat)
        }
    }
}

private func _emitStaticString(_ message: StaticString, log: OSLog, type: OSLogType) {
    message.withUTF8Buffer { buf in
        var bytes = [UInt8](buf)
        bytes.append(0)
        bytes.withUnsafeBufferPointer { ptr in
            ptr.baseAddress!.withMemoryRebound(to: CChar.self, capacity: bytes.count) { cstr in
                _eden_swift_os_log_emit(log, type, cstr)
            }
        }
    }
}

public func os_log(
    _ message: StaticString,
    dso: UnsafeRawPointer? = #dsohandle,
    log: OSLog = .default,
    type: OSLogType = .default,
    _ args: CVarArg...
) {
    _emitStaticString(message, log: log, type: type)
}

public func os_log(
    _ type: OSLogType,
    dso: UnsafeRawPointer = #dsohandle,
    log: OSLog = .default,
    _ message: StaticString,
    _ args: CVarArg...
) {
    _emitStaticString(message, log: log, type: type)
}

// MARK: - OSAllocatedUnfairLock

public struct OSAllocatedUnfairLockFlags: OptionSet, RawRepresentable, Sendable {
    public let rawValue: UInt32

    public init(rawValue: UInt32) {
        self.rawValue = rawValue
    }

    public static let adaptiveSpin = OSAllocatedUnfairLockFlags(rawValue: 0x00040000)

    @usableFromInline
    internal var _translatedValue: UInt32 {
        return rawValue
    }
}

@frozen
public struct OSAllocatedUnfairLock<State>: @unchecked Sendable {
    @usableFromInline
    internal let __lock: ManagedBuffer<State, os_unfair_lock>

    public init(uncheckedState initialState: State) {
        __lock = .create(minimumCapacity: 1) { buffer in
            buffer.withUnsafeMutablePointerToElements { lock in
                lock.initialize(to: os_unfair_lock())
            }
            return initialState
        }
    }

    @usableFromInline
    internal func withLockUncheckedInternal<R>(body: (inout State) throws -> R) rethrows -> R {
        return try self.__lock.withUnsafeMutablePointers { header, lock in
            os_unfair_lock_lock(lock)
            defer {
                os_unfair_lock_unlock(lock)
            }
            return try body(&header.pointee)
        }
    }

    public func withLockUnchecked<R>(_ body: (inout State) throws -> R) rethrows -> R {
        return try self.withLockUncheckedInternal(body: body)
    }

    public func withLock<R>(_ body: @Sendable (inout State) throws -> R) rethrows -> R where R: Sendable {
        return try self.withLockUncheckedInternal(body: body)
    }

    public func withLockIfAvailableUnchecked<R>(_ body: (inout State) throws -> R) rethrows -> R? {
        return try self.__lock.withUnsafeMutablePointers { header, lock in
            guard os_unfair_lock_trylock(lock) else {
                return nil
            }
            defer {
                os_unfair_lock_unlock(lock)
            }
            return try body(&header.pointee)
        }
    }

    public func withLockIfAvailable<R>(_ body: @Sendable (inout State) throws -> R) rethrows -> R? where R: Sendable {
        return try self.withLockIfAvailableUnchecked(body)
    }

    public enum Ownership: Equatable, Hashable, Sendable {
        case owner
        case notOwner
    }

    public func precondition(_ condition: Ownership) {
        self.__lock.withUnsafeMutablePointerToElements { lock in
            switch condition {
            case .owner:
                os_unfair_lock_assert_owner(lock)
            case .notOwner:
                os_unfair_lock_assert_not_owner(lock)
            }
        }
    }
}

extension OSAllocatedUnfairLock where State == () {
    public init() {
        self.init(uncheckedState: ())
    }

    public func withLockUnchecked<R>(_ body: () throws -> R) rethrows -> R {
        return try self.withLockUncheckedInternal { _ in
            try body()
        }
    }

    public func withLock<R>(_ body: @Sendable () throws -> R) rethrows -> R where R: Sendable {
        return try self.withLockUncheckedInternal { _ in
            try body()
        }
    }

    public func withLockIfAvailableUnchecked<R>(_ body: () throws -> R) rethrows -> R? {
        return try self.withLockIfAvailableUnchecked { _ in
            try body()
        }
    }

    public func withLockIfAvailable<R>(_ body: @Sendable () throws -> R) rethrows -> R? where R: Sendable {
        return try self.withLockIfAvailableUnchecked { _ in
            try body()
        }
    }

    public func lock() {
        self.__lock.withUnsafeMutablePointerToElements { lock in
            os_unfair_lock_lock(lock)
        }
    }

    public func unlock() {
        self.__lock.withUnsafeMutablePointerToElements { lock in
            os_unfair_lock_unlock(lock)
        }
    }

    public func lockIfAvailable() -> Bool {
        return self.__lock.withUnsafeMutablePointerToElements { lock in
            os_unfair_lock_trylock(lock)
        }
    }
}

extension OSAllocatedUnfairLock where State: Sendable {
    public init(initialState: State) {
        self.init(uncheckedState: initialState)
    }
}
