// SPDX-License-Identifier: MPL-2.0
// Dual-arch Darwin Dispatch Swift overlay for EdenOS (arm64 + x86_64).

@_exported import Dispatch
import Darwin

@_silgen_name("_eden_dispatch_get_main_queue")
private func _eden_dispatch_get_main_queue() -> DispatchQueue

@_silgen_name("_eden_dispatch_queue_attr_make")
private func _eden_dispatch_queue_attr_make(
  _ concurrent: Int32,
  _ initiallyInactive: Int32,
  _ autoreleaseFreq: UInt,
  _ qosClass: UInt32,
  _ relativePriority: Int32
) -> dispatch_queue_attr_t?

@_silgen_name("_eden_dispatch_sync_f_helper")
private func _eden_dispatch_sync_f_helper(
  _ queue: DispatchQueue,
  _ context: UnsafeMutableRawPointer?,
  _ work: @convention(c) (UnsafeMutableRawPointer?) -> Void
)

@_silgen_name("_eden_dispatch_barrier_sync_f_helper")
private func _eden_dispatch_barrier_sync_f_helper(
  _ queue: DispatchQueue,
  _ context: UnsafeMutableRawPointer?,
  _ work: @convention(c) (UnsafeMutableRawPointer?) -> Void
)

@_silgen_name("dispatch_time")
private func _c_dispatch_time(_ when: dispatch_time_t, _ delta: Int64) -> dispatch_time_t

@_silgen_name("dispatch_walltime")
private func _c_dispatch_walltime(_ when: UnsafePointer<timespec>?, _ delta: Int64) -> dispatch_time_t

@_silgen_name("dispatch_block_create")
private func _c_dispatch_block_create(
  _ flags: UInt,
  _ block: @escaping @convention(block) () -> Void
) -> @convention(block) () -> Void

@_silgen_name("dispatch_block_create_with_qos_class")
private func _c_dispatch_block_create_with_qos_class(
  _ flags: UInt,
  _ qosClass: UInt32,
  _ relativePriority: Int32,
  _ block: @escaping @convention(block) () -> Void
) -> @convention(block) () -> Void

@_silgen_name("dispatch_block_wait")
private func _c_dispatch_block_wait(
  _ block: @convention(block) () -> Void,
  _ timeout: dispatch_time_t
) -> Int

@_silgen_name("dispatch_block_notify")
private func _c_dispatch_block_notify(
  _ block: @convention(block) () -> Void,
  _ queue: DispatchQueue,
  _ notificationBlock: @escaping @convention(block) () -> Void
)

@_silgen_name("dispatch_block_cancel")
private func _c_dispatch_block_cancel(_ block: @convention(block) () -> Void)

@_silgen_name("dispatch_block_testcancel")
private func _c_dispatch_block_testcancel(_ block: @convention(block) () -> Void) -> Int

@_silgen_name("dispatch_get_global_queue")
private func _c_dispatch_get_global_queue(_ identifier: Int, _ flags: UInt) -> DispatchQueue

@_silgen_name("dispatch_queue_get_label")
private func _c_dispatch_queue_get_label(_ queue: DispatchQueue?) -> UnsafePointer<CChar>

@_silgen_name("dispatch_queue_get_qos_class")
private func _c_dispatch_queue_get_qos_class(
  _ queue: DispatchQueue,
  _ relativePriorityPtr: UnsafeMutablePointer<Int32>?
) -> UInt32

@_silgen_name("dispatch_async")
private func _c_dispatch_async(_ queue: DispatchQueue, _ block: @escaping @convention(block) () -> Void)

@_silgen_name("dispatch_sync")
private func _c_dispatch_sync(_ queue: DispatchQueue, _ block: @convention(block) () -> Void)

@_silgen_name("dispatch_barrier_async")
private func _c_dispatch_barrier_async(_ queue: DispatchQueue, _ block: @escaping @convention(block) () -> Void)

@_silgen_name("dispatch_after")
private func _c_dispatch_after(
  _ when: dispatch_time_t,
  _ queue: DispatchQueue,
  _ block: @escaping @convention(block) () -> Void
)

@_silgen_name("dispatch_apply")
private func _c_dispatch_apply(
  _ iterations: Int,
  _ queue: DispatchQueue?,
  _ block: @convention(block) (Int) -> Void
)

@_silgen_name("dispatch_group_async")
private func _c_dispatch_group_async(
  _ group: DispatchGroup,
  _ queue: DispatchQueue,
  _ block: @escaping @convention(block) () -> Void
)

@_silgen_name("dispatch_group_notify")
private func _c_dispatch_group_notify(
  _ group: DispatchGroup,
  _ queue: DispatchQueue,
  _ block: @escaping @convention(block) () -> Void
)

@_silgen_name("dispatch_group_wait")
private func _c_dispatch_group_wait(_ group: DispatchGroup, _ timeout: dispatch_time_t) -> Int

@_silgen_name("dispatch_semaphore_wait")
private func _c_dispatch_semaphore_wait(_ dsema: DispatchSemaphore, _ timeout: dispatch_time_t) -> Int

@_silgen_name("dispatch_semaphore_signal")
private func _c_dispatch_semaphore_signal(_ dsema: DispatchSemaphore) -> Int

public struct DispatchWorkItemFlags : OptionSet, RawRepresentable, Sendable {
  public let rawValue: UInt
  public init(rawValue: UInt) { self.rawValue = rawValue }

  public static let barrier = DispatchWorkItemFlags(rawValue: 0x1)
  public static let detached = DispatchWorkItemFlags(rawValue: 0x2)
  public static let assignCurrentContext = DispatchWorkItemFlags(rawValue: 0x4)
  public static let noQoS = DispatchWorkItemFlags(rawValue: 0x8)
  public static let inheritQoS = DispatchWorkItemFlags(rawValue: 0x10)
  public static let enforceQoS = DispatchWorkItemFlags(rawValue: 0x20)
}

public struct DispatchQoS : Equatable, Sendable {
  public let qosClass: DispatchQoS.QoSClass
  public let relativePriority: Int

  public static let background = DispatchQoS(qosClass: .background, relativePriority: 0)
  public static let utility = DispatchQoS(qosClass: .utility, relativePriority: 0)
  public static let `default` = DispatchQoS(qosClass: .default, relativePriority: 0)
  public static let userInitiated = DispatchQoS(qosClass: .userInitiated, relativePriority: 0)
  public static let userInteractive = DispatchQoS(qosClass: .userInteractive, relativePriority: 0)
  public static let unspecified = DispatchQoS(qosClass: .unspecified, relativePriority: 0)

  public enum QoSClass : Sendable, Hashable {
    case background
    case utility
    case `default`
    case userInitiated
    case userInteractive
    case unspecified

    public init?(rawValue: qos_class_t) {
      switch rawValue {
      case QOS_CLASS_BACKGROUND: self = .background
      case QOS_CLASS_UTILITY: self = .utility
      case QOS_CLASS_DEFAULT: self = .default
      case QOS_CLASS_USER_INITIATED: self = .userInitiated
      case QOS_CLASS_USER_INTERACTIVE: self = .userInteractive
      case QOS_CLASS_UNSPECIFIED: self = .unspecified
      default: return nil
      }
    }

    public var rawValue: qos_class_t {
      switch self {
      case .background: return QOS_CLASS_BACKGROUND
      case .utility: return QOS_CLASS_UTILITY
      case .default: return QOS_CLASS_DEFAULT
      case .userInitiated: return QOS_CLASS_USER_INITIATED
      case .userInteractive: return QOS_CLASS_USER_INTERACTIVE
      case .unspecified: return QOS_CLASS_UNSPECIFIED
      }
    }
  }

  public init(qosClass: DispatchQoS.QoSClass, relativePriority: Int) {
    self.qosClass = qosClass
    self.relativePriority = relativePriority
  }

  public static func == (a: DispatchQoS, b: DispatchQoS) -> Bool {
    return a.qosClass == b.qosClass && a.relativePriority == b.relativePriority
  }
}

@frozen public enum DispatchTimeoutResult : Sendable, Hashable {
  case success
  case timedOut
}

public struct DispatchTime : Comparable, Sendable {
  public let rawValue: dispatch_time_t

  public static func now() -> DispatchTime {
    return DispatchTime(uptimeNanoseconds: clock_gettime_nsec_np(CLOCK_UPTIME_RAW))
  }

  public static let distantFuture = DispatchTime(rawValue: ~0)

  fileprivate init(rawValue: dispatch_time_t) {
    self.rawValue = rawValue
  }

  public init(uptimeNanoseconds: UInt64) {
    self.rawValue = dispatch_time_t(uptimeNanoseconds)
  }

  public var uptimeNanoseconds: UInt64 {
    return UInt64(rawValue)
  }

  public static func < (a: DispatchTime, b: DispatchTime) -> Bool {
    return a.rawValue < b.rawValue
  }

  public static func == (a: DispatchTime, b: DispatchTime) -> Bool {
    return a.rawValue == b.rawValue
  }
}

public struct DispatchWallTime : Comparable, Sendable {
  public let rawValue: dispatch_time_t

  public static func now() -> DispatchWallTime {
    return DispatchWallTime(rawValue: _c_dispatch_walltime(nil, 0))
  }

  public static let distantFuture = DispatchWallTime(rawValue: ~0)

  fileprivate init(rawValue: dispatch_time_t) {
    self.rawValue = rawValue
  }

  public init(timespec: timespec) {
    var ts = timespec
    self.rawValue = _c_dispatch_walltime(&ts, 0)
  }

  public static func < (a: DispatchWallTime, b: DispatchWallTime) -> Bool {
    if a.rawValue == ~0 { return false }
    if b.rawValue == ~0 { return true }
    return -Int64(bitPattern: a.rawValue) < -Int64(bitPattern: b.rawValue)
  }

  public static func == (a: DispatchWallTime, b: DispatchWallTime) -> Bool {
    return a.rawValue == b.rawValue
  }
}

public enum DispatchTimeInterval : Equatable, Sendable {
  case seconds(Int)
  case milliseconds(Int)
  case microseconds(Int)
  case nanoseconds(Int)
  case never

  internal var _nanoseconds: Int64? {
    switch self {
    case .seconds(let s): return Int64(s) * 1_000_000_000
    case .milliseconds(let ms): return Int64(ms) * 1_000_000
    case .microseconds(let us): return Int64(us) * 1_000
    case .nanoseconds(let ns): return Int64(ns)
    case .never: return nil
    }
  }
}

public func + (time: DispatchTime, interval: DispatchTimeInterval) -> DispatchTime {
  guard let ns = interval._nanoseconds else { return .distantFuture }
  return DispatchTime(rawValue: _c_dispatch_time(time.rawValue, ns))
}

public func - (time: DispatchTime, interval: DispatchTimeInterval) -> DispatchTime {
  guard let ns = interval._nanoseconds else { return .distantFuture }
  return DispatchTime(rawValue: _c_dispatch_time(time.rawValue, -ns))
}

public func + (time: DispatchTime, seconds: Double) -> DispatchTime {
  let ns = Int64(seconds * 1_000_000_000.0)
  return DispatchTime(rawValue: _c_dispatch_time(time.rawValue, ns))
}

public func - (time: DispatchTime, seconds: Double) -> DispatchTime {
  let ns = Int64(-seconds * 1_000_000_000.0)
  return DispatchTime(rawValue: _c_dispatch_time(time.rawValue, ns))
}

public func + (time: DispatchWallTime, interval: DispatchTimeInterval) -> DispatchWallTime {
  guard let ns = interval._nanoseconds else { return .distantFuture }
  return DispatchWallTime(rawValue: _c_dispatch_time(time.rawValue, ns))
}

public func - (time: DispatchWallTime, interval: DispatchTimeInterval) -> DispatchWallTime {
  guard let ns = interval._nanoseconds else { return .distantFuture }
  return DispatchWallTime(rawValue: _c_dispatch_time(time.rawValue, -ns))
}

public func + (time: DispatchWallTime, seconds: Double) -> DispatchWallTime {
  let ns = Int64(seconds * 1_000_000_000.0)
  return DispatchWallTime(rawValue: _c_dispatch_time(time.rawValue, ns))
}

public func - (time: DispatchWallTime, seconds: Double) -> DispatchWallTime {
  let ns = Int64(-seconds * 1_000_000_000.0)
  return DispatchWallTime(rawValue: _c_dispatch_time(time.rawValue, ns))
}

@_objcRuntimeName(_TtC8Dispatch17_DispatchWorkItem)
public class DispatchWorkItem {
  internal var _block: @convention(block) () -> Void

  public init(
    qos: DispatchQoS = .unspecified,
    flags: DispatchWorkItemFlags = [],
    block: @escaping @convention(block) () -> Void
  ) {
    self._block = _c_dispatch_block_create_with_qos_class(
      flags.rawValue,
      qos.qosClass.rawValue.rawValue,
      Int32(qos.relativePriority),
      block
    )
  }

  public init(
    flags: DispatchWorkItemFlags = [],
    block: @escaping @convention(block) () -> Void
  ) {
    self._block = _c_dispatch_block_create(flags.rawValue, block)
  }

  public func perform() {
    _block()
  }

  public func wait() {
    _ = _c_dispatch_block_wait(_block, DispatchTime.distantFuture.rawValue)
  }

  public func wait(timeout: DispatchTime) -> DispatchTimeoutResult {
    return _c_dispatch_block_wait(_block, timeout.rawValue) == 0 ? .success : .timedOut
  }

  public func wait(wallTimeout: DispatchWallTime) -> DispatchTimeoutResult {
    return _c_dispatch_block_wait(_block, wallTimeout.rawValue) == 0 ? .success : .timedOut
  }

  public func notify(
    qos: DispatchQoS = .unspecified,
    flags: DispatchWorkItemFlags = [],
    queue: DispatchQueue,
    execute: @escaping @convention(block) () -> Void
  ) {
    if qos != .unspecified || !flags.isEmpty {
      let item = DispatchWorkItem(qos: qos, flags: flags, block: execute)
      _c_dispatch_block_notify(_block, queue, item._block)
    } else {
      _c_dispatch_block_notify(_block, queue, execute)
    }
  }

  public func notify(queue: DispatchQueue, execute: DispatchWorkItem) {
    _c_dispatch_block_notify(_block, queue, execute._block)
  }

  public func cancel() {
    _c_dispatch_block_cancel(_block)
  }

  public var isCancelled: Bool {
    return _c_dispatch_block_testcancel(_block) != 0
  }
}

public final class DispatchSpecificKey<T> {
  public init() {}
}

private final class _DispatchSyncThunk {
  let run: () -> Void
  init(_ run: @escaping () -> Void) { self.run = run }
}

private func _rethrowHelper<T>(
  fn: (@escaping () -> Void) -> Void,
  execute work: () throws -> T,
  rescue: (Error) throws -> T
) rethrows -> T {
  var result: T!
  var error: Error?
  withoutActuallyEscaping(work) { escapingWork in
    fn {
      do {
        result = try escapingWork()
      } catch let e {
        error = e
      }
    }
  }
  if let e = error {
    return try rescue(e)
  }
  return result
}

extension DispatchQueue {
  public struct Attributes : OptionSet, Sendable {
    public let rawValue: UInt64
    public init(rawValue: UInt64) { self.rawValue = rawValue }

    public static let concurrent = Attributes(rawValue: 1 << 1)
    public static let initiallyInactive = Attributes(rawValue: 1 << 2)
  }

  public enum GlobalQueuePriority : Sendable, Hashable {
    case high
    case `default`
    case low
    case background

    internal var _rawValue: Int {
      switch self {
      case .high: return Int(DISPATCH_QUEUE_PRIORITY_HIGH)
      case .default: return Int(DISPATCH_QUEUE_PRIORITY_DEFAULT)
      case .low: return Int(DISPATCH_QUEUE_PRIORITY_LOW)
      case .background: return Int(DISPATCH_QUEUE_PRIORITY_BACKGROUND)
      }
    }
  }

  public enum AutoreleaseFrequency : Sendable, Hashable {
    case inherit
    case workItem
    case never

    internal var _rawValue: UInt {
      switch self {
      case .inherit: return 0
      case .workItem: return 1
      case .never: return 2
      }
    }
  }

  public class var main: DispatchQueue {
    return _eden_dispatch_get_main_queue()
  }

  public class func global(priority: DispatchQueue.GlobalQueuePriority) -> DispatchQueue {
    return _c_dispatch_get_global_queue(priority._rawValue, 0)
  }

  public class func global(qos: DispatchQoS.QoSClass = .default) -> DispatchQueue {
    return _c_dispatch_get_global_queue(Int(qos.rawValue.rawValue), 0)
  }

  public convenience init(
    label: String,
    qos: DispatchQoS = .unspecified,
    attributes: DispatchQueue.Attributes = [],
    autoreleaseFrequency: DispatchQueue.AutoreleaseFrequency = .inherit,
    target: DispatchQueue? = nil
  ) {
    let attr = _eden_dispatch_queue_attr_make(
      attributes.contains(.concurrent) ? 1 : 0,
      attributes.contains(.initiallyInactive) ? 1 : 0,
      autoreleaseFrequency._rawValue,
      qos.qosClass.rawValue.rawValue,
      Int32(qos.relativePriority)
    )
    self.init(__label: label, attr: attr, queue: target)
  }

  public var label: String {
    return String(cString: _c_dispatch_queue_get_label(self))
  }

  public var qos: DispatchQoS {
    var relPrio: Int32 = 0
    let cls = qos_class_t(_c_dispatch_queue_get_qos_class(self, &relPrio))
    return DispatchQoS(qosClass: DispatchQoS.QoSClass(rawValue: cls) ?? .unspecified, relativePriority: Int(relPrio))
  }

  public func sync(execute workItem: DispatchWorkItem) {
    _c_dispatch_sync(self, workItem._block)
  }

  public func async(execute workItem: DispatchWorkItem) {
    _c_dispatch_async(self, workItem._block)
  }

  public func async(group: DispatchGroup, execute workItem: DispatchWorkItem) {
    _c_dispatch_group_async(group, self, workItem._block)
  }

  public func async(
    group: DispatchGroup? = nil,
    qos: DispatchQoS = .unspecified,
    flags: DispatchWorkItemFlags = [],
    execute work: @escaping @convention(block) () -> Void
  ) {
    if group == nil && qos == .unspecified && flags.isEmpty {
      _c_dispatch_async(self, work)
      return
    }
    let block: @convention(block) () -> Void
    if qos != .unspecified || !flags.isEmpty {
      block = _c_dispatch_block_create_with_qos_class(
        flags.rawValue,
        qos.qosClass.rawValue.rawValue,
        Int32(qos.relativePriority),
        work
      )
    } else {
      block = work
    }
    if let g = group {
      _c_dispatch_group_async(g, self, block)
    } else if flags.contains(.barrier) {
      _c_dispatch_barrier_async(self, block)
    } else {
      _c_dispatch_async(self, block)
    }
  }

  public func sync<T>(execute work: () throws -> T) rethrows -> T {
    return try _rethrowHelper(fn: { body in
      let thunk = _DispatchSyncThunk(body)
      let raw = Unmanaged.passUnretained(thunk).toOpaque()
      _eden_dispatch_sync_f_helper(self, raw) { ptr in
        guard let ptr = ptr else { return }
        Unmanaged<_DispatchSyncThunk>.fromOpaque(ptr).takeUnretainedValue().run()
      }
    }, execute: work, rescue: { throw $0 })
  }

  public func sync<T>(flags: DispatchWorkItemFlags, execute work: () throws -> T) rethrows -> T {
    return try _rethrowHelper(fn: { body in
      let thunk = _DispatchSyncThunk(body)
      let raw = Unmanaged.passUnretained(thunk).toOpaque()
      let cfn: @convention(c) (UnsafeMutableRawPointer?) -> Void = { ptr in
        guard let ptr = ptr else { return }
        Unmanaged<_DispatchSyncThunk>.fromOpaque(ptr).takeUnretainedValue().run()
      }
      if flags.contains(.barrier) {
        _eden_dispatch_barrier_sync_f_helper(self, raw, cfn)
      } else {
        _eden_dispatch_sync_f_helper(self, raw, cfn)
      }
    }, execute: work, rescue: { throw $0 })
  }

  public func asyncAfter(
    deadline: DispatchTime,
    qos: DispatchQoS = .unspecified,
    flags: DispatchWorkItemFlags = [],
    execute work: @escaping @convention(block) () -> Void
  ) {
    let block: @convention(block) () -> Void
    if qos != .unspecified || !flags.isEmpty {
      block = _c_dispatch_block_create_with_qos_class(
        flags.rawValue,
        qos.qosClass.rawValue.rawValue,
        Int32(qos.relativePriority),
        work
      )
    } else {
      block = work
    }
    _c_dispatch_after(deadline.rawValue, self, block)
  }

  public func asyncAfter(
    wallDeadline: DispatchWallTime,
    qos: DispatchQoS = .unspecified,
    flags: DispatchWorkItemFlags = [],
    execute work: @escaping @convention(block) () -> Void
  ) {
    let block: @convention(block) () -> Void
    if qos != .unspecified || !flags.isEmpty {
      block = _c_dispatch_block_create_with_qos_class(
        flags.rawValue,
        qos.qosClass.rawValue.rawValue,
        Int32(qos.relativePriority),
        work
      )
    } else {
      block = work
    }
    _c_dispatch_after(wallDeadline.rawValue, self, block)
  }

  public func asyncAfter(deadline: DispatchTime, execute: DispatchWorkItem) {
    _c_dispatch_after(deadline.rawValue, self, execute._block)
  }

  public func asyncAfter(wallDeadline: DispatchWallTime, execute: DispatchWorkItem) {
    _c_dispatch_after(wallDeadline.rawValue, self, execute._block)
  }

  public class func concurrentPerform(iterations: Int, execute work: (Int) -> Void) {
    _c_dispatch_apply(iterations, nil) { idx in
      work(idx)
    }
  }
}

extension DispatchGroup {
  public func notify(
    qos: DispatchQoS = .unspecified,
    flags: DispatchWorkItemFlags = [],
    queue: DispatchQueue,
    execute work: @escaping @convention(block) () -> Void
  ) {
    let block: @convention(block) () -> Void
    if qos != .unspecified || !flags.isEmpty {
      block = _c_dispatch_block_create_with_qos_class(
        flags.rawValue,
        qos.qosClass.rawValue.rawValue,
        Int32(qos.relativePriority),
        work
      )
    } else {
      block = work
    }
    _c_dispatch_group_notify(self, queue, block)
  }

  public func notify(queue: DispatchQueue, work: DispatchWorkItem) {
    _c_dispatch_group_notify(self, queue, work._block)
  }

  public func wait() {
    _ = _c_dispatch_group_wait(self, DispatchTime.distantFuture.rawValue)
  }

  public func wait(timeout: DispatchTime) -> DispatchTimeoutResult {
    return _c_dispatch_group_wait(self, timeout.rawValue) == 0 ? .success : .timedOut
  }

  public func wait(wallTimeout: DispatchWallTime) -> DispatchTimeoutResult {
    return _c_dispatch_group_wait(self, wallTimeout.rawValue) == 0 ? .success : .timedOut
  }
}

extension DispatchSemaphore {
  @discardableResult
  public func signal() -> Int {
    return _c_dispatch_semaphore_signal(self)
  }

  public func wait() {
    _ = _c_dispatch_semaphore_wait(self, DispatchTime.distantFuture.rawValue)
  }

  public func wait(timeout: DispatchTime) -> DispatchTimeoutResult {
    return _c_dispatch_semaphore_wait(self, timeout.rawValue) == 0 ? .success : .timedOut
  }

  public func wait(wallTimeout: DispatchWallTime) -> DispatchTimeoutResult {
    return _c_dispatch_semaphore_wait(self, wallTimeout.rawValue) == 0 ? .success : .timedOut
  }
}
