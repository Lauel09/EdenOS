// SPDX-License-Identifier: MPL-2.0
// Dual-arch Darwin QuartzCore Swift overlay for EdenOS (arm64 + x86_64).

@_exported import QuartzCore
import Foundation

extension CATransform3D: _ObjectiveCBridgeable {
  public func _bridgeToObjectiveC() -> NSValue {
    return NSValue(caTransform3D: self)
  }

  public static func _forceBridgeFromObjectiveC(
    _ source: NSValue,
    result: inout CATransform3D?
  ) {
    result = source.caTransform3DValue
  }

  public static func _conditionallyBridgeFromObjectiveC(
    _ source: NSValue,
    result: inout CATransform3D?
  ) -> Bool {
    result = source.caTransform3DValue
    return true
  }

  public static func _unconditionallyBridgeFromObjectiveC(
    _ source: NSValue?
  ) -> CATransform3D {
    return source?.caTransform3DValue ?? CATransform3DIdentity
  }
}

extension CAFrameRateRange: Equatable {
  public init(minimum: Float, maximum: Float, preferred: Float? = nil) {
    self.init(minimum: minimum, maximum: maximum, __preferred: preferred ?? 0)
  }

  public var preferred: Float? {
    get {
      return __preferred == 0 ? nil : __preferred
    }
    set {
      __preferred = newValue ?? 0
    }
  }

  public static func == (lhs: CAFrameRateRange, rhs: CAFrameRateRange) -> Bool {
    return lhs.minimum == rhs.minimum
      && lhs.maximum == rhs.maximum
      && lhs.__preferred == rhs.__preferred
  }
}
