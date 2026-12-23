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

@_silgen_name("_eden_dispatch_data_empty")
private func _eden_dispatch_data_empty() -> __DispatchData

@_silgen_name("_eden_dispatch_data_create_copy")
private func _eden_dispatch_data_create_copy(
  _ buffer: UnsafeRawPointer,
  _ size: Int
) -> __DispatchData

@_silgen_name("_eden_dispatch_data_create_nocopy")
private func _eden_dispatch_data_create_nocopy(
  _ buffer: UnsafeRawPointer,
  _ size: Int,
  _ deallocatorKind: Int32,
  _ queue: DispatchQueue?,
  _ customBlock: (@convention(block) () -> Void)?
) -> __DispatchData

@_silgen_name("_eden_dispatch_data_copy_byte")
private func _eden_dispatch_data_copy_byte(
  _ data: __DispatchData,
  _ index: Int
) -> UInt8

@_silgen_name("_eden_dispatch_assert_queue")
private func _eden_dispatch_assert_queue(_ queue: DispatchQueue)

@_silgen_name("_eden_dispatch_assert_queue_barrier")
private func _eden_dispatch_assert_queue_barrier(_ queue: DispatchQueue)

@_silgen_name("_eden_dispatch_assert_queue_not")
private func _eden_dispatch_assert_queue_not(_ queue: DispatchQueue)

@_silgen_name("_eden_dispatch_source_create")
private func _eden_dispatch_source_create_raw(
  _ kind: Int32,
  _ handle: UInt,
  _ mask: UInt,
  _ queue: DispatchQueue?
) -> DispatchSource

@_silgen_name("_eden_dispatch_source_activate")
private func _eden_dispatch_source_activate(_ source: DispatchSourceProtocol)

@_silgen_name("_eden_dispatch_source_resume")
private func _eden_dispatch_source_resume(_ source: DispatchSourceProtocol)

@_silgen_name("_eden_dispatch_source_suspend")
private func _eden_dispatch_source_suspend(_ source: DispatchSourceProtocol)

@_silgen_name("_eden_dispatch_nsec_to_mach")
private func _eden_dispatch_nsec_to_mach(_ ns: UInt64) -> UInt64

@_silgen_name("_eden_dispatch_mach_to_nsec")
private func _eden_dispatch_mach_to_nsec(_ ticks: UInt64) -> UInt64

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

@_silgen_name("dispatch_queue_set_specific")
private func _c_dispatch_queue_set_specific(
  _ queue: DispatchQueue,
  _ key: UnsafeRawPointer,
  _ context: UnsafeMutableRawPointer?,
  _ destructor: (@convention(c) (UnsafeMutableRawPointer?) -> Void)?
)

@_silgen_name("dispatch_queue_get_specific")
private func _c_dispatch_queue_get_specific(
  _ queue: DispatchQueue,
  _ key: UnsafeRawPointer
) -> UnsafeMutableRawPointer?

@_silgen_name("dispatch_get_specific")
private func _c_dispatch_get_specific(
  _ key: UnsafeRawPointer
) -> UnsafeMutableRawPointer?

@_silgen_name("dispatch_async")
private func _c_dispatch_async(_ queue: DispatchQueue, _ block: @escaping @convention(block) () -> Void)

@_silgen_name("dispatch_sync")
private func _c_dispatch_sync(_ queue: DispatchQueue, _ block: @escaping @convention(block) () -> Void)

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

@_silgen_name("dispatch_data_get_size")
private func _c_dispatch_data_get_size(_ data: __DispatchData) -> Int

@_silgen_name("dispatch_data_create_map")
private func _c_dispatch_data_create_map(
  _ data: __DispatchData,
  _ bufferPtr: UnsafeMutablePointer<UnsafeRawPointer?>?,
  _ sizePtr: UnsafeMutablePointer<Int>?
) -> __DispatchData

@_silgen_name("dispatch_data_create_concat")
private func _c_dispatch_data_create_concat(
  _ data1: __DispatchData,
  _ data2: __DispatchData
) -> __DispatchData

@_silgen_name("dispatch_data_create_subrange")
private func _c_dispatch_data_create_subrange(
  _ data: __DispatchData,
  _ offset: Int,
  _ length: Int
) -> __DispatchData

@_silgen_name("dispatch_data_apply")
private func _c_dispatch_data_apply(
  _ data: __DispatchData,
  _ applier: @convention(block) (__DispatchData, Int, UnsafeRawPointer, Int) -> Bool
) -> Bool

@_silgen_name("dispatch_data_copy_region")
private func _c_dispatch_data_copy_region(
  _ data: __DispatchData,
  _ location: Int,
  _ offsetPtr: UnsafeMutablePointer<Int>
) -> __DispatchData

@_silgen_name("dispatch_io_read")
private func _c_dispatch_io_read(
  _ channel: DispatchIO,
  _ offset: off_t,
  _ length: Int,
  _ queue: DispatchQueue,
  _ ioHandler: @escaping @convention(block) (Bool, __DispatchData?, Int32) -> Void
)

@_silgen_name("dispatch_io_write")
private func _c_dispatch_io_write(
  _ channel: DispatchIO,
  _ offset: off_t,
  _ data: __DispatchData,
  _ queue: DispatchQueue,
  _ ioHandler: @escaping @convention(block) (Bool, __DispatchData?, Int32) -> Void
)

@_silgen_name("dispatch_io_close")
private func _c_dispatch_io_close(_ channel: DispatchIO, _ flags: UInt)

@_silgen_name("dispatch_io_set_interval")
private func _c_dispatch_io_set_interval(
  _ channel: DispatchIO,
  _ interval: UInt64,
  _ flags: UInt
)

@_silgen_name("dispatch_read")
private func _c_dispatch_read(
  _ fd: Int32,
  _ length: Int,
  _ queue: DispatchQueue,
  _ handler: @escaping @convention(block) (__DispatchData, Int32) -> Void
)

@_silgen_name("dispatch_write")
private func _c_dispatch_write(
  _ fd: Int32,
  _ data: __DispatchData,
  _ queue: DispatchQueue,
  _ handler: @escaping @convention(block) (__DispatchData?, Int32) -> Void
)

@_silgen_name("_eden_dispatch_source_set_event_handler")
private func _c_dispatch_source_set_event_handler(
  _ source: DispatchSourceProtocol,
  _ handler: (@convention(block) () -> Void)?
)

@_silgen_name("_eden_dispatch_source_set_cancel_handler")
private func _c_dispatch_source_set_cancel_handler(
  _ source: DispatchSourceProtocol,
  _ handler: (@convention(block) () -> Void)?
)

@_silgen_name("_eden_dispatch_source_set_registration_handler")
private func _c_dispatch_source_set_registration_handler(
  _ source: DispatchSourceProtocol,
  _ handler: (@convention(block) () -> Void)?
)

@_silgen_name("_eden_dispatch_source_cancel")
private func _c_dispatch_source_cancel(_ source: DispatchSourceProtocol)

@_silgen_name("_eden_dispatch_source_testcancel")
private func _c_dispatch_source_testcancel(_ source: DispatchSourceProtocol) -> Int

@_silgen_name("_eden_dispatch_source_get_handle")
private func _c_dispatch_source_get_handle(_ source: DispatchSourceProtocol) -> UInt

@_silgen_name("_eden_dispatch_source_get_mask")
private func _c_dispatch_source_get_mask(_ source: DispatchSourceProtocol) -> UInt

@_silgen_name("_eden_dispatch_source_get_data")
private func _c_dispatch_source_get_data(_ source: DispatchSourceProtocol) -> UInt

@_silgen_name("_eden_dispatch_source_merge_data")
private func _c_dispatch_source_merge_data(_ source: DispatchSourceProtocol, _ value: UInt)

@_silgen_name("_eden_dispatch_source_set_timer")
private func _c_dispatch_source_set_timer(
  _ source: DispatchSourceProtocol,
  _ start: dispatch_time_t,
  _ interval: UInt64,
  _ leeway: UInt64
)

// MARK: - DispatchData & DispatchDataIterator

public struct DispatchData : RandomAccessCollection, _ObjectiveCBridgeable, Sendable {
  public typealias Iterator = DispatchDataIterator
  public typealias Index = Int
  public typealias Indices = DefaultIndices<DispatchData>
  public typealias Element = UInt8
  public typealias SubSequence = Slice<DispatchData>
  public typealias _ObjectiveCType = __DispatchData

  internal var _wrapped: __DispatchData

  public static let empty: DispatchData = DispatchData(data: _eden_dispatch_data_empty())

  public enum Deallocator : Sendable {
    case free
    case unmap
    @preconcurrency case custom(DispatchQueue?, @Sendable @convention(block) () -> Void)
  }

  internal init(data: __DispatchData) {
    self._wrapped = data
  }

  public init(bytes buffer: UnsafeBufferPointer<UInt8>) {
    self.init(bytes: UnsafeRawBufferPointer(buffer))
  }

  public init(bytes buffer: UnsafeRawBufferPointer) {
    if let base = buffer.baseAddress, buffer.count > 0 {
      self._wrapped = _eden_dispatch_data_create_copy(base, buffer.count)
    } else {
      self._wrapped = _eden_dispatch_data_empty()
    }
  }

  public init(
    bytesNoCopy bytes: UnsafeBufferPointer<UInt8>,
    deallocator: DispatchData.Deallocator = .free
  ) {
    self.init(bytesNoCopy: UnsafeRawBufferPointer(bytes), deallocator: deallocator)
  }

  public init(
    bytesNoCopy bytes: UnsafeRawBufferPointer,
    deallocator: DispatchData.Deallocator = .free
  ) {
    guard let base = bytes.baseAddress, bytes.count > 0 else {
      self._wrapped = _eden_dispatch_data_empty()
      return
    }
    switch deallocator {
    case .free:
      self._wrapped = _eden_dispatch_data_create_nocopy(base, bytes.count, 0, nil, nil)
    case .unmap:
      self._wrapped = _eden_dispatch_data_create_nocopy(base, bytes.count, 1, nil, nil)
    case .custom(let queue, let block):
      self._wrapped = _eden_dispatch_data_create_nocopy(base, bytes.count, 2, queue, block)
    }
  }

  public var count: Int {
    return _c_dispatch_data_get_size(_wrapped)
  }

  public var startIndex: Int {
    return 0
  }

  public var endIndex: Int {
    return count
  }

  public func index(before i: Int) -> Int {
    return i - 1
  }

  public func index(after i: Int) -> Int {
    return i + 1
  }

  public subscript(index: Int) -> UInt8 {
    precondition(index >= 0 && index < count, "DispatchData index out of range")
    return _eden_dispatch_data_copy_byte(_wrapped, index)
  }

  public subscript(bounds: Range<Int>) -> Slice<DispatchData> {
    return Slice(base: self, bounds: bounds)
  }

  public func makeIterator() -> DispatchDataIterator {
    return DispatchDataIterator(_data: self)
  }

  public func subdata(in range: Range<Int>) -> DispatchData {
    let sub = _c_dispatch_data_create_subrange(_wrapped, range.lowerBound, range.count)
    return DispatchData(data: sub)
  }

  public func region(location: Int) -> (data: DispatchData, offset: Int) {
    var offset: Int = 0
    let reg = _c_dispatch_data_copy_region(_wrapped, location, &offset)
    return (DispatchData(data: reg), offset)
  }

  public func withUnsafeBytes<Result, ContentType>(
    body: (UnsafePointer<ContentType>) throws -> Result
  ) rethrows -> Result {
    var ptr: UnsafeRawPointer? = nil
    var size: Int = 0
    let mapped = _c_dispatch_data_create_map(_wrapped, &ptr, &size)
    return try withExtendedLifetime(mapped) {
      let nonNull = ptr ?? UnsafeRawPointer(bitPattern: MemoryLayout<ContentType>.alignment)!
      return try body(nonNull.bindMemory(to: ContentType.self, capacity: size / Swift.max(1, MemoryLayout<ContentType>.stride)))
    }
  }

  public func enumerateBytes(
    _ block: (_ buffer: UnsafeBufferPointer<UInt8>, _ byteIndex: Int, _ stop: inout Bool) -> Void
  ) {
    _ = _c_dispatch_data_apply(_wrapped) { _, offset, ptr, size in
      var stop = false
      let buf = UnsafeBufferPointer(start: ptr.assumingMemoryBound(to: UInt8.self), count: size)
      block(buf, offset, &stop)
      return !stop
    }
  }

  public mutating func append(_ bytes: UnsafePointer<UInt8>, count: Int) {
    append(UnsafeRawBufferPointer(start: bytes, count: count))
  }

  public mutating func append(_ bytes: UnsafeRawBufferPointer) {
    let other = DispatchData(bytes: bytes)
    append(other)
  }

  public mutating func append(_ other: DispatchData) {
    _wrapped = _c_dispatch_data_create_concat(_wrapped, other._wrapped)
  }

  public mutating func append<SourceType>(_ buffer: UnsafeBufferPointer<SourceType>) {
    append(UnsafeRawBufferPointer(buffer))
  }

  public func copyBytes(to pointer: UnsafeMutablePointer<UInt8>, count: Int) {
    copyBytes(to: UnsafeMutableRawBufferPointer(start: pointer, count: count), count: count)
  }

  public func copyBytes(to pointer: UnsafeMutableRawBufferPointer, count: Int) {
    copyBytes(to: pointer, from: 0..<count)
  }

  public func copyBytes(to pointer: UnsafeMutablePointer<UInt8>, from range: Range<Int>) {
    copyBytes(to: UnsafeMutableRawBufferPointer(start: pointer, count: range.count), from: range)
  }

  public func copyBytes(to pointer: UnsafeMutableRawBufferPointer, from range: Range<Int>) {
    guard let dstBase = pointer.baseAddress, !range.isEmpty else { return }
    let sub = _c_dispatch_data_create_subrange(_wrapped, range.lowerBound, range.count)
    var srcPtr: UnsafeRawPointer? = nil
    var srcSize: Int = 0
    let mapped = _c_dispatch_data_create_map(sub, &srcPtr, &srcSize)
    withExtendedLifetime(mapped) {
      if let src = srcPtr, srcSize > 0 {
        let copyCount = Swift.min(srcSize, pointer.count)
        dstBase.copyMemory(from: src, byteCount: copyCount)
      }
    }
  }

  public func copyBytes<DestinationType>(
    to buffer: UnsafeMutableBufferPointer<DestinationType>,
    from range: Range<Int>? = nil
  ) -> Int {
    let targetRange = range ?? (0..<count)
    let rawBuf = UnsafeMutableRawBufferPointer(buffer)
    let copyCount = Swift.min(targetRange.count, rawBuf.count)
    if copyCount > 0 {
      copyBytes(to: rawBuf, from: targetRange.lowerBound..<(targetRange.lowerBound + copyCount))
    }
    return copyCount
  }

  @_semantics("convertToObjectiveC")
  public func _bridgeToObjectiveC() -> __DispatchData {
    return _wrapped
  }

  public static func _forceBridgeFromObjectiveC(_ input: __DispatchData, result: inout DispatchData?) {
    result = DispatchData(data: input)
  }

  public static func _conditionallyBridgeFromObjectiveC(
    _ input: __DispatchData,
    result: inout DispatchData?
  ) -> Bool {
    result = DispatchData(data: input)
    return true
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: __DispatchData?) -> DispatchData {
    if let s = source {
      return DispatchData(data: s)
    }
    return .empty
  }
}

public struct DispatchDataIterator : IteratorProtocol, Sequence, @unchecked Sendable {
  public typealias Element = UInt8
  public typealias Iterator = DispatchDataIterator

  internal var _mapped: __DispatchData
  internal var _ptr: UnsafeRawPointer?
  internal var _count: Int
  internal var _position: Int

  public init(_data: DispatchData) {
    var ptr: UnsafeRawPointer? = nil
    var size: Int = 0
    self._mapped = _c_dispatch_data_create_map(_data._wrapped, &ptr, &size)
    self._ptr = ptr
    self._count = size
    self._position = 0
  }

  public mutating func next() -> DispatchData.Element? {
    guard _position < _count, let ptr = _ptr else { return nil }
    let byte = ptr.load(fromByteOffset: _position, as: UInt8.self)
    _position += 1
    return byte
  }
}

// MARK: - DispatchPredicate

public enum DispatchPredicate : Sendable {
  case onQueue(DispatchQueue)
  case onQueueAsBarrier(DispatchQueue)
  case notOnQueue(DispatchQueue)
}

public func _dispatchPreconditionTest(_ condition: DispatchPredicate) -> Bool {
  switch condition {
  case .onQueue(let queue):
    _eden_dispatch_assert_queue(queue)
  case .onQueueAsBarrier(let queue):
    _eden_dispatch_assert_queue_barrier(queue)
  case .notOnQueue(let queue):
    _eden_dispatch_assert_queue_not(queue)
  }
  return true
}

// MARK: - DispatchWorkItemFlags & DispatchQoS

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
    return DispatchTime(rawValue: _c_dispatch_time(0, 0))
  }

  public static let distantFuture = DispatchTime(rawValue: ~0)

  fileprivate init(rawValue: dispatch_time_t) {
    self.rawValue = rawValue
  }

  public init(uptimeNanoseconds: UInt64) {
    self.rawValue = dispatch_time_t(_eden_dispatch_nsec_to_mach(uptimeNanoseconds))
  }

  public var uptimeNanoseconds: UInt64 {
    return _eden_dispatch_mach_to_nsec(UInt64(rawValue))
  }

  public func distance(to: DispatchTime) -> DispatchTimeInterval {
    let start = self.uptimeNanoseconds
    let end = to.uptimeNanoseconds
    if end >= start {
      let result = end &- start
      if result > UInt64(Int.max) {
        return .never
      }
      return .nanoseconds(Int(result))
    } else {
      let result = start &- end
      if result > UInt64(Int.max) {
        return .never
      }
      return .nanoseconds(-Int(result))
    }
  }

  public func advanced(by n: DispatchTimeInterval) -> DispatchTime {
    return self + n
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

  internal var _rawLeeway: UInt64 {
    guard let ns = _nanoseconds else { return ~0 }
    return ns > 0 ? UInt64(ns) : 0
  }

  internal var _rawInterval: UInt64 {
    guard let ns = _nanoseconds else { return ~0 }
    return ns > 0 ? UInt64(ns) : ~0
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

extension DispatchSpecificKey : Sendable where T : Sendable {}

private final class _DispatchSpecificBox<T> {
  let value: T
  init(_ value: T) { self.value = value }
}

private func _destroyDispatchSpecificBox(_ ptr: UnsafeMutableRawPointer?) {
  if let ptr = ptr {
    Unmanaged<AnyObject>.fromOpaque(ptr).release()
  }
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

  public class func getSpecific<T>(key: DispatchSpecificKey<T>) -> T? {
    let k = Unmanaged.passUnretained(key).toOpaque()
    guard let raw = _c_dispatch_get_specific(k) else { return nil }
    return Unmanaged<_DispatchSpecificBox<T>>.fromOpaque(raw).takeUnretainedValue().value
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

  public func getSpecific<T>(key: DispatchSpecificKey<T>) -> T? {
    let k = Unmanaged.passUnretained(key).toOpaque()
    guard let raw = _c_dispatch_queue_get_specific(self, k) else { return nil }
    return Unmanaged<_DispatchSpecificBox<T>>.fromOpaque(raw).takeUnretainedValue().value
  }

  public func setSpecific<T>(key: DispatchSpecificKey<T>, value: T?) {
    let k = Unmanaged.passUnretained(key).toOpaque()
    if let v = value {
      let box = _DispatchSpecificBox(v)
      let raw = Unmanaged.passRetained(box).toOpaque()
      _c_dispatch_queue_set_specific(self, k, raw, _destroyDispatchSpecificBox)
    } else {
      _c_dispatch_queue_set_specific(self, k, nil, nil)
    }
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

// MARK: - DispatchIO

extension DispatchIO {
  public enum StreamType : UInt, Sendable {
    case stream = 0
    case random = 1
  }

  public struct CloseFlags : OptionSet, RawRepresentable, Sendable {
    public let rawValue: UInt
    public init(rawValue: UInt) { self.rawValue = rawValue }

    public static let stop = CloseFlags(rawValue: 0x1)
  }

  public struct IntervalFlags : OptionSet, RawRepresentable, Sendable {
    public let rawValue: UInt
    public init(rawValue: UInt) { self.rawValue = rawValue }

    public static let strictInterval = IntervalFlags(rawValue: 0x1)
  }

  public class func read(
    fromFileDescriptor fd: Int32,
    maxLength: Int,
    runningHandlerOn queue: DispatchQueue,
    handler: @escaping (_ data: DispatchData, _ error: Int32) -> Void
  ) {
    _c_dispatch_read(fd, maxLength, queue) { rawData, error in
      handler(DispatchData(data: rawData), error)
    }
  }

  public class func write(
    toFileDescriptor fd: Int32,
    data: DispatchData,
    runningHandlerOn queue: DispatchQueue,
    handler: @escaping (_ data: DispatchData?, _ error: Int32) -> Void
  ) {
    _c_dispatch_write(fd, data._wrapped, queue) { rawData, error in
      handler(rawData.map { DispatchData(data: $0) }, error)
    }
  }

  public convenience init(
    type: DispatchIO.StreamType,
    fileDescriptor: Int32,
    queue: DispatchQueue,
    cleanupHandler: @escaping (_ error: Int32) -> Void
  ) {
    self.init(__type: type.rawValue, fd: fileDescriptor, queue: queue, handler: cleanupHandler)
  }

  public convenience init?(
    type: DispatchIO.StreamType,
    path: UnsafePointer<Int8>,
    oflag: Int32,
    mode: mode_t,
    queue: DispatchQueue,
    cleanupHandler: @escaping (_ error: Int32) -> Void
  ) {
    self.init(__type: type.rawValue, path: path, oflag: oflag, mode: mode, queue: queue, handler: cleanupHandler)
  }

  public convenience init(
    type: DispatchIO.StreamType,
    io: DispatchIO,
    queue: DispatchQueue,
    cleanupHandler: @escaping (_ error: Int32) -> Void
  ) {
    self.init(__type: type.rawValue, io: io, queue: queue, handler: cleanupHandler)
  }

  public func read(
    offset: off_t,
    length: Int,
    queue: DispatchQueue,
    ioHandler: @escaping (_ done: Bool, _ data: DispatchData?, _ error: Int32) -> Void
  ) {
    _c_dispatch_io_read(self, offset, length, queue) { done, rawData, error in
      ioHandler(done, rawData.map { DispatchData(data: $0) }, error)
    }
  }

  public func write(
    offset: off_t,
    data: DispatchData,
    queue: DispatchQueue,
    ioHandler: @escaping (_ done: Bool, _ data: DispatchData?, _ error: Int32) -> Void
  ) {
    _c_dispatch_io_write(self, offset, data._wrapped, queue) { done, rawData, error in
      ioHandler(done, rawData.map { DispatchData(data: $0) }, error)
    }
  }

  public func setInterval(
    interval: DispatchTimeInterval,
    flags: DispatchIO.IntervalFlags = []
  ) {
    _c_dispatch_io_set_interval(self, interval._rawInterval, flags.rawValue)
  }

  public func close(flags: DispatchIO.CloseFlags = []) {
    _c_dispatch_io_close(self, flags.rawValue)
  }
}

// MARK: - DispatchSource & Protocols

extension DispatchSourceProtocol {
  public typealias DispatchSourceHandler = @convention(block) () -> Void

  public func setEventHandler(
    qos: DispatchQoS = .unspecified,
    flags: DispatchWorkItemFlags = [],
    handler: Self.DispatchSourceHandler?
  ) {
    if let h = handler, qos != .unspecified || !flags.isEmpty {
      let block = _c_dispatch_block_create_with_qos_class(
        flags.rawValue,
        qos.qosClass.rawValue.rawValue,
        Int32(qos.relativePriority),
        h
      )
      _c_dispatch_source_set_event_handler(self, block)
    } else {
      _c_dispatch_source_set_event_handler(self, handler)
    }
  }

  public func setEventHandler(handler: DispatchWorkItem) {
    _c_dispatch_source_set_event_handler(self, handler._block)
  }

  public func setCancelHandler(
    qos: DispatchQoS = .unspecified,
    flags: DispatchWorkItemFlags = [],
    handler: Self.DispatchSourceHandler?
  ) {
    if let h = handler, qos != .unspecified || !flags.isEmpty {
      let block = _c_dispatch_block_create_with_qos_class(
        flags.rawValue,
        qos.qosClass.rawValue.rawValue,
        Int32(qos.relativePriority),
        h
      )
      _c_dispatch_source_set_cancel_handler(self, block)
    } else {
      _c_dispatch_source_set_cancel_handler(self, handler)
    }
  }

  public func setCancelHandler(handler: DispatchWorkItem) {
    _c_dispatch_source_set_cancel_handler(self, handler._block)
  }

  public func setRegistrationHandler(
    qos: DispatchQoS = .unspecified,
    flags: DispatchWorkItemFlags = [],
    handler: Self.DispatchSourceHandler?
  ) {
    if let h = handler, qos != .unspecified || !flags.isEmpty {
      let block = _c_dispatch_block_create_with_qos_class(
        flags.rawValue,
        qos.qosClass.rawValue.rawValue,
        Int32(qos.relativePriority),
        h
      )
      _c_dispatch_source_set_registration_handler(self, block)
    } else {
      _c_dispatch_source_set_registration_handler(self, handler)
    }
  }

  public func setRegistrationHandler(handler: DispatchWorkItem) {
    _c_dispatch_source_set_registration_handler(self, handler._block)
  }

  public func activate() {
    _eden_dispatch_source_activate(self)
  }

  public func cancel() {
    _c_dispatch_source_cancel(self)
  }

  public func resume() {
    _eden_dispatch_source_resume(self)
  }

  public func suspend() {
    _eden_dispatch_source_suspend(self)
  }

  public var handle: UInt {
    return _c_dispatch_source_get_handle(self)
  }

  public var mask: UInt {
    return _c_dispatch_source_get_mask(self)
  }

  public var data: UInt {
    return _c_dispatch_source_get_data(self)
  }

  public var isCancelled: Bool {
    return _c_dispatch_source_testcancel(self) != 0
  }
}

extension DispatchSource {
  public struct MachSendEvent : OptionSet, RawRepresentable, Sendable {
    public let rawValue: UInt
    public init(rawValue: UInt) { self.rawValue = rawValue }

    public static let dead = MachSendEvent(rawValue: 0x1)
  }

  public struct MemoryPressureEvent : OptionSet, RawRepresentable, Sendable {
    public let rawValue: UInt
    public init(rawValue: UInt) { self.rawValue = rawValue }

    public static let normal = MemoryPressureEvent(rawValue: 0x1)
    public static let warning = MemoryPressureEvent(rawValue: 0x2)
    public static let critical = MemoryPressureEvent(rawValue: 0x4)
    public static let all: MemoryPressureEvent = [.normal, .warning, .critical]
  }

  public struct ProcessEvent : OptionSet, RawRepresentable, Sendable {
    public let rawValue: UInt
    public init(rawValue: UInt) { self.rawValue = rawValue }

    public static let exit = ProcessEvent(rawValue: 0x80000000)
    public static let fork = ProcessEvent(rawValue: 0x40000000)
    public static let exec = ProcessEvent(rawValue: 0x20000000)
    public static let signal = ProcessEvent(rawValue: 0x08000000)
    public static let all: ProcessEvent = [.exit, .fork, .exec, .signal]
  }

  public struct TimerFlags : OptionSet, RawRepresentable, Sendable {
    public let rawValue: UInt
    public init(rawValue: UInt) { self.rawValue = rawValue }

    public static let strict = TimerFlags(rawValue: 0x1)
  }

  public struct FileSystemEvent : OptionSet, RawRepresentable, Sendable {
    public let rawValue: UInt
    public init(rawValue: UInt) { self.rawValue = rawValue }

    public static let delete = FileSystemEvent(rawValue: 0x1)
    public static let write = FileSystemEvent(rawValue: 0x2)
    public static let extend = FileSystemEvent(rawValue: 0x4)
    public static let attrib = FileSystemEvent(rawValue: 0x8)
    public static let link = FileSystemEvent(rawValue: 0x10)
    public static let rename = FileSystemEvent(rawValue: 0x20)
    public static let revoke = FileSystemEvent(rawValue: 0x40)
    public static let funlock = FileSystemEvent(rawValue: 0x100)
    public static let all: FileSystemEvent = [.delete, .write, .extend, .attrib, .link, .rename, .revoke, .funlock]
  }

  public class func makeTimerSource(
    flags: DispatchSource.TimerFlags = [],
    queue: DispatchQueue? = nil
  ) -> DispatchSourceTimer {
    let raw = _eden_dispatch_source_create_raw(0, 0, flags.rawValue, queue)
    return raw as DispatchSourceTimer
  }

  public class func makeReadSource(
    fileDescriptor: Int32,
    queue: DispatchQueue? = nil
  ) -> DispatchSourceRead {
    let raw = _eden_dispatch_source_create_raw(1, UInt(bitPattern: Int(fileDescriptor)), 0, queue)
    return raw as DispatchSourceRead
  }

  public class func makeWriteSource(
    fileDescriptor: Int32,
    queue: DispatchQueue? = nil
  ) -> DispatchSourceWrite {
    let raw = _eden_dispatch_source_create_raw(2, UInt(bitPattern: Int(fileDescriptor)), 0, queue)
    return raw as DispatchSourceWrite
  }

  public class func makeSignalSource(
    signal: Int32,
    queue: DispatchQueue? = nil
  ) -> DispatchSourceSignal {
    let raw = _eden_dispatch_source_create_raw(3, UInt(bitPattern: Int(signal)), 0, queue)
    return raw as DispatchSourceSignal
  }

  public class func makeProcessSource(
    identifier: pid_t,
    eventMask: DispatchSource.ProcessEvent,
    queue: DispatchQueue? = nil
  ) -> DispatchSourceProcess {
    let raw = _eden_dispatch_source_create_raw(4, UInt(bitPattern: Int(identifier)), eventMask.rawValue, queue)
    return raw as DispatchSourceProcess
  }

  public class func makeUserDataAddSource(
    queue: DispatchQueue? = nil
  ) -> DispatchSourceUserDataAdd {
    let raw = _eden_dispatch_source_create_raw(5, 0, 0, queue)
    return raw as DispatchSourceUserDataAdd
  }

  public class func makeUserDataOrSource(
    queue: DispatchQueue? = nil
  ) -> DispatchSourceUserDataOr {
    let raw = _eden_dispatch_source_create_raw(6, 0, 0, queue)
    return raw as DispatchSourceUserDataOr
  }

  public class func makeUserDataReplaceSource(
    queue: DispatchQueue? = nil
  ) -> DispatchSourceUserDataReplace {
    let raw = _eden_dispatch_source_create_raw(7, 0, 0, queue)
    return raw as DispatchSourceUserDataReplace
  }

  public class func makeFileSystemObjectSource(
    fileDescriptor: Int32,
    eventMask: DispatchSource.FileSystemEvent,
    queue: DispatchQueue? = nil
  ) -> DispatchSourceFileSystemObject {
    let raw = _eden_dispatch_source_create_raw(8, UInt(bitPattern: Int(fileDescriptor)), eventMask.rawValue, queue)
    return raw as DispatchSourceFileSystemObject
  }

  public class func makeMemoryPressureSource(
    eventMask: DispatchSource.MemoryPressureEvent,
    queue: DispatchQueue? = nil
  ) -> DispatchSourceMemoryPressure {
    let raw = _eden_dispatch_source_create_raw(9, 0, eventMask.rawValue, queue)
    return raw as DispatchSourceMemoryPressure
  }

  public class func makeMachSendSource(
    port: mach_port_t,
    eventMask: DispatchSource.MachSendEvent,
    queue: DispatchQueue? = nil
  ) -> DispatchSourceMachSend {
    let raw = _eden_dispatch_source_create_raw(10, UInt(port), eventMask.rawValue, queue)
    return raw as DispatchSourceMachSend
  }

  public class func makeMachReceiveSource(
    port: mach_port_t,
    queue: DispatchQueue? = nil
  ) -> DispatchSourceMachReceive {
    let raw = _eden_dispatch_source_create_raw(11, UInt(port), 0, queue)
    return raw as DispatchSourceMachReceive
  }
}

extension DispatchSourceProcess {
  public var handle: pid_t {
    return pid_t(_c_dispatch_source_get_handle(self))
  }

  public var data: DispatchSource.ProcessEvent {
    return DispatchSource.ProcessEvent(rawValue: _c_dispatch_source_get_data(self))
  }

  public var mask: DispatchSource.ProcessEvent {
    return DispatchSource.ProcessEvent(rawValue: _c_dispatch_source_get_mask(self))
  }
}

extension DispatchSourceTimer {
  public func schedule(
    deadline: DispatchTime,
    repeating interval: DispatchTimeInterval = .never,
    leeway: DispatchTimeInterval = .nanoseconds(0)
  ) {
    _c_dispatch_source_set_timer(self, deadline.rawValue, interval._rawInterval, leeway._rawLeeway)
  }

  public func schedule(
    deadline: DispatchTime,
    repeating interval: Double,
    leeway: DispatchTimeInterval = .nanoseconds(0)
  ) {
    let rawInterval: UInt64
    if !interval.isFinite || interval <= 0 {
      rawInterval = ~0
    } else {
      let ns = interval * 1_000_000_000.0
      rawInterval = ns >= Double(UInt64.max) ? ~0 : UInt64(ns)
    }
    _c_dispatch_source_set_timer(self, deadline.rawValue, rawInterval, leeway._rawLeeway)
  }

  public func schedule(
    wallDeadline: DispatchWallTime,
    repeating interval: DispatchTimeInterval = .never,
    leeway: DispatchTimeInterval = .nanoseconds(0)
  ) {
    _c_dispatch_source_set_timer(self, wallDeadline.rawValue, interval._rawInterval, leeway._rawLeeway)
  }

  public func schedule(
    wallDeadline: DispatchWallTime,
    repeating interval: Double,
    leeway: DispatchTimeInterval = .nanoseconds(0)
  ) {
    let rawInterval: UInt64
    if !interval.isFinite || interval <= 0 {
      rawInterval = ~0
    } else {
      let ns = interval * 1_000_000_000.0
      rawInterval = ns >= Double(UInt64.max) ? ~0 : UInt64(ns)
    }
    _c_dispatch_source_set_timer(self, wallDeadline.rawValue, rawInterval, leeway._rawLeeway)
  }
}

extension DispatchSourceUserDataAdd {
  public func add(data: UInt) {
    _c_dispatch_source_merge_data(self, data)
  }
}

extension DispatchSourceUserDataOr {
  public func or(data: UInt) {
    _c_dispatch_source_merge_data(self, data)
  }
}

extension DispatchSourceUserDataReplace {
  public func replace(data: UInt) {
    _c_dispatch_source_merge_data(self, data)
  }
}

// MARK: - DispatchGroup & DispatchSemaphore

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
