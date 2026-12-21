// SPDX-License-Identifier: MPL-2.0
// Canonical Apple MacOSX.sdk ABI conformance for DispatchQueue: Combine.Scheduler
// Compiled into module Dispatch (libswiftDispatch.dylib) so unmodified stock-SDK binaries
// importing _$sSo17OS_dispatch_queueC7Combine9Scheduler8DispatchMc resolve directly.

import Combine
import Darwin

@_silgen_name("dispatch_time")
private func _eden_dispatch_time(_ when: dispatch_time_t, _ delta: Int64) -> dispatch_time_t

@_silgen_name("dispatch_after")
private func _eden_dispatch_after(
    _ when: dispatch_time_t,
    _ queue: DispatchQueue,
    _ block: @escaping @convention(block) () -> Void
)

@_silgen_name("dispatch_source_create")
private func _eden_dispatch_source_create(
    _ type: UnsafeRawPointer,
    _ handle: UInt,
    _ mask: UInt,
    _ queue: DispatchQueue?
) -> AnyObject

@_silgen_name("dispatch_source_set_timer")
private func _eden_dispatch_source_set_timer(
    _ source: AnyObject,
    _ start: dispatch_time_t,
    _ interval: UInt64,
    _ leeway: UInt64
)

@_silgen_name("dispatch_source_set_event_handler")
private func _eden_dispatch_source_set_event_handler(
    _ source: AnyObject,
    _ handler: @escaping @convention(block) () -> Void
)

@_silgen_name("dispatch_source_cancel")
private func _eden_dispatch_source_cancel(_ source: AnyObject)

@_silgen_name("dispatch_resume")
private func _eden_dispatch_resume(_ object: AnyObject)

@_silgen_name("_dispatch_source_type_timer")
private var _eden_dispatch_source_type_timer_sym: Int8

private func _eden_c_dispatch_time(for deadline: DispatchTime) -> dispatch_time_t {
    let targetNs = deadline.uptimeNanoseconds
    if targetNs == UInt64.max {
        return ~UInt64(0)
    }
    let nowNs = DispatchTime.now().uptimeNanoseconds
    let deltaNs: Int64
    if targetNs <= nowNs {
        deltaNs = 0
    } else {
        let diff = targetNs &- nowNs
        deltaNs = diff > UInt64(Int64.max) ? Int64.max : Int64(diff)
    }
    return _eden_dispatch_time(0, deltaNs)
}

private func _clampedProduct64(_ lhs: Int64, _ rhs: Int64) -> Int64 {
    let (result, overflow) = lhs.multipliedReportingOverflow(by: rhs)
    if overflow {
        return lhs > 0 ? .max : .min
    }
    return result
}

extension DispatchTime {
    public func distance(to other: DispatchTime) -> DispatchTimeInterval {
        let start = rawValue
        let end = other.rawValue
        if end >= start {
            let diff = end &- start
            if diff > UInt64(Int.max) {
                return .never
            }
            return .nanoseconds(Int(diff))
        } else {
            let diff = start &- end
            if diff > UInt64(Int.max) {
                return .never
            }
            return .nanoseconds(-Int(diff))
        }
    }
}

extension DispatchQueue: Combine.Scheduler {

    public struct SchedulerTimeType: Strideable, Codable, Hashable {

        public var dispatchTime: DispatchTime

        public init(_ time: DispatchTime) {
            self.dispatchTime = time
        }

        public func distance(to other: SchedulerTimeType) -> Stride {
            let start = dispatchTime.rawValue
            let end = other.dispatchTime.rawValue
            if end >= start {
                let diff = end &- start
                if diff > UInt64(Int.max) {
                    return .nanoseconds(.max)
                }
                return .nanoseconds(Int(diff))
            } else {
                let diff = start &- end
                if diff > UInt64(Int.max) {
                    return .nanoseconds(.min)
                }
                return .nanoseconds(-Int(diff))
            }
        }

        public func advanced(by stride: Stride) -> SchedulerTimeType {
            if stride.magnitude == .max || dispatchTime.uptimeNanoseconds == UInt64.max {
                return SchedulerTimeType(.distantFuture)
            }
            let base = dispatchTime.uptimeNanoseconds
            let delta = Int64(stride.magnitude)
            if delta >= 0 {
                let (sum, overflow) = base.addingReportingOverflow(UInt64(delta))
                return SchedulerTimeType(overflow ? .distantFuture : DispatchTime(uptimeNanoseconds: sum))
            } else {
                let mag = delta == .min ? UInt64(Int64.max) + 1 : UInt64(-delta)
                let sub = base > mag ? base - mag : 0
                return SchedulerTimeType(DispatchTime(uptimeNanoseconds: sub))
            }
        }

        public func hash(into hasher: inout Hasher) {
            hasher.combine(dispatchTime.rawValue)
        }

        public static func == (lhs: SchedulerTimeType, rhs: SchedulerTimeType) -> Bool {
            return lhs.dispatchTime == rhs.dispatchTime
        }

        public func encode(to encoder: Encoder) throws {
            var container = encoder.singleValueContainer()
            try container.encode(dispatchTime.uptimeNanoseconds)
        }

        public init(from decoder: Decoder) throws {
            let container = try decoder.singleValueContainer()
            let ns = try container.decode(UInt64.self)
            self.dispatchTime = DispatchTime(uptimeNanoseconds: ns)
        }

        public struct Stride: SchedulerTimeIntervalConvertible,
                              Comparable,
                              SignedNumeric,
                              ExpressibleByFloatLiteral,
                              Hashable,
                              Codable {

            public typealias FloatLiteralType = Double
            public typealias IntegerLiteralType = Int
            public typealias Magnitude = Int

            private var _nanoseconds: Int64

            public var magnitude: Int {
                get { return Int(_nanoseconds) }
                set { _nanoseconds = Int64(newValue) }
            }

            public var timeInterval: DispatchTimeInterval {
                return .nanoseconds(magnitude)
            }

            private init(nanoseconds64: Int64) {
                self._nanoseconds = nanoseconds64
            }

            public init(_ timeInterval: DispatchTimeInterval) {
                switch timeInterval {
                case .seconds(let s):
                    self = .seconds(s)
                case .milliseconds(let ms):
                    self = .milliseconds(ms)
                case .microseconds(let us):
                    self = .microseconds(us)
                case .nanoseconds(let ns):
                    self = .nanoseconds(ns)
                case .never:
                    self = .nanoseconds(.max)
                }
            }

            public init(floatLiteral value: Double) {
                self = .seconds(value)
            }

            public init(integerLiteral value: Int) {
                self = .seconds(value)
            }

            public init?<Source: BinaryInteger>(exactly source: Source) {
                guard let value = Int(exactly: source) else { return nil }
                self = .seconds(value)
            }

            public static func < (lhs: Stride, rhs: Stride) -> Bool {
                return lhs._nanoseconds < rhs._nanoseconds
            }

            public static func == (lhs: Stride, rhs: Stride) -> Bool {
                return lhs._nanoseconds == rhs._nanoseconds
            }

            public static func * (lhs: Stride, rhs: Stride) -> Stride {
                return Stride(nanoseconds64: 0)
            }

            public static func + (lhs: Stride, rhs: Stride) -> Stride {
                return Stride(nanoseconds64: lhs._nanoseconds &+ rhs._nanoseconds)
            }

            public static func - (lhs: Stride, rhs: Stride) -> Stride {
                return Stride(nanoseconds64: lhs._nanoseconds &- rhs._nanoseconds)
            }

            public static func -= (lhs: inout Stride, rhs: Stride) {
                lhs._nanoseconds &-= rhs._nanoseconds
            }

            public static func *= (lhs: inout Stride, rhs: Stride) {
                lhs._nanoseconds = 0
            }

            public static func += (lhs: inout Stride, rhs: Stride) {
                lhs._nanoseconds &+= rhs._nanoseconds
            }

            public static func seconds(_ value: Double) -> Stride {
                let ns = value * 1_000_000_000.0
                if ns >= Double(Int64.max) {
                    return Stride(nanoseconds64: .max)
                }
                if ns <= Double(Int64.min) {
                    return Stride(nanoseconds64: .min)
                }
                return Stride(nanoseconds64: Int64(ns))
            }

            public static func seconds(_ value: Int) -> Stride {
                return Stride(nanoseconds64: _clampedProduct64(Int64(value), 1_000_000_000))
            }

            public static func milliseconds(_ value: Int) -> Stride {
                return Stride(nanoseconds64: _clampedProduct64(Int64(value), 1_000_000))
            }

            public static func microseconds(_ value: Int) -> Stride {
                return Stride(nanoseconds64: _clampedProduct64(Int64(value), 1_000))
            }

            public static func nanoseconds(_ value: Int) -> Stride {
                return Stride(nanoseconds64: Int64(value))
            }
        }
    }

    public struct SchedulerOptions {
        public var qos: DispatchQoS
        public var flags: DispatchWorkItemFlags
        public var group: DispatchGroup?

        public init(
            qos: DispatchQoS = .unspecified,
            flags: DispatchWorkItemFlags = [],
            group: DispatchGroup? = nil
        ) {
            self.qos = qos
            self.flags = flags
            self.group = group
        }
    }

    public var minimumTolerance: SchedulerTimeType.Stride {
        return .nanoseconds(0)
    }

    public var now: SchedulerTimeType {
        return SchedulerTimeType(.now())
    }

    public func schedule(options: SchedulerOptions?, _ action: @escaping () -> Void) {
        let opts = options ?? SchedulerOptions()
        self.async(group: opts.group, qos: opts.qos, flags: opts.flags, execute: action)
    }

    public func schedule(
        after date: SchedulerTimeType,
        tolerance: SchedulerTimeType.Stride,
        options: SchedulerOptions?,
        _ action: @escaping () -> Void
    ) {
        let opts = options ?? SchedulerOptions()
        let when = _eden_c_dispatch_time(for: date.dispatchTime)
        if opts.qos != .unspecified || !opts.flags.isEmpty {
            let item = DispatchWorkItem(qos: opts.qos, flags: opts.flags, block: action)
            _eden_dispatch_after(when, self) { item.perform() }
        } else {
            _eden_dispatch_after(when, self, action)
        }
    }

    public func schedule(
        after date: SchedulerTimeType,
        interval: SchedulerTimeType.Stride,
        tolerance: SchedulerTimeType.Stride,
        options: SchedulerOptions?,
        _ action: @escaping () -> Void
    ) -> Cancellable {
        let timerTypePtr = withUnsafePointer(to: &_eden_dispatch_source_type_timer_sym) { UnsafeRawPointer($0) }
        let timer = _eden_dispatch_source_create(timerTypePtr, 0, 0, self)
        let intervalNs = UInt64(max(1, interval.magnitude))
        let leewayNs = UInt64(max(0, tolerance.magnitude))
        let start = _eden_c_dispatch_time(for: date.dispatchTime)
        _eden_dispatch_source_set_timer(timer, start, intervalNs, leewayNs)
        _eden_dispatch_source_set_event_handler(timer, action)
        _eden_dispatch_resume(timer)
        return AnyCancellable {
            _eden_dispatch_source_cancel(timer)
        }
    }
}
