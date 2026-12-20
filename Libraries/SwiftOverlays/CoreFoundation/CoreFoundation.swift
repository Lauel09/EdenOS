// SPDX-License-Identifier: MPL-2.0
// Dual-arch Darwin CoreFoundation Swift overlay for EdenOS (arm64 + x86_64).

@_exported import CoreFoundation

/// Protocol adopted by CoreFoundation opaque reference types for Swift
/// Equatable / Hashable conformance.
public protocol _CFObject: Hashable {}

extension _CFObject {
  public static func == (lhs: Self, rhs: Self) -> Bool {
    return CFEqual(lhs as AnyObject, rhs as AnyObject)
  }

  public var hashValue: Int {
    return Int(bitPattern: CFHash(self as AnyObject))
  }

  public func hash(into hasher: inout Hasher) {
    hasher.combine(CFHash(self as AnyObject))
  }
}
