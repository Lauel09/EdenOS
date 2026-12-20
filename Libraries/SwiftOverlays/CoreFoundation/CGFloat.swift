// SPDX-License-Identifier: MPL-2.0
// Dual-arch Darwin CGFloat Swift overlay hosted in libswiftCoreFoundation.dylib
// (matching macOS 13+ Swift ABI where CoreGraphics.CGFloat lives in libswiftCoreFoundation).

#if arch(x86_64) || arch(arm64)
public typealias CGFloatNativeType = Double
#else
public typealias CGFloatNativeType = Float
#endif

@frozen
public struct CGFloat: Sendable {
  public typealias NativeType = Double

  public var native: NativeType

  @inlinable
  public init() {
    self.native = 0.0
  }

  @inlinable
  public init(_ value: Float) {
    self.native = NativeType(value)
  }

  @inlinable
  public init(_ value: Double) {
    self.native = value
  }

  #if arch(x86_64)
  @inlinable
  public init(_ value: Float80) {
    self.native = NativeType(value)
  }
  #endif

  @inlinable
  public init(_ value: CGFloat) {
    self.native = value.native
  }

  @inlinable
  public init(bitPattern: UInt) {
    self.native = NativeType(bitPattern: UInt64(bitPattern))
  }

  @inlinable
  public var bitPattern: UInt {
    return UInt(native.bitPattern)
  }
}

extension CGFloat: FloatingPoint {
  public typealias Exponent = NativeType.Exponent
  public typealias Stride = CGFloat

  @inlinable
  public static var radix: Int { return NativeType.radix }

  @inlinable
  public static var nan: CGFloat { return CGFloat(NativeType.nan) }

  @inlinable
  public static var signalingNaN: CGFloat { return CGFloat(NativeType.signalingNaN) }

  @inlinable
  public static var infinity: CGFloat { return CGFloat(NativeType.infinity) }

  @inlinable
  public static var greatestFiniteMagnitude: CGFloat {
    return CGFloat(NativeType.greatestFiniteMagnitude)
  }

  @inlinable
  public static var pi: CGFloat { return CGFloat(NativeType.pi) }

  @inlinable
  public var ulp: CGFloat { return CGFloat(native.ulp) }

  @inlinable
  public static var leastNormalMagnitude: CGFloat {
    return CGFloat(NativeType.leastNormalMagnitude)
  }

  @inlinable
  public static var leastNonzeroMagnitude: CGFloat {
    return CGFloat(NativeType.leastNonzeroMagnitude)
  }

  @inlinable
  public var sign: FloatingPointSign { return native.sign }

  @inlinable
  public var exponent: Exponent { return native.exponent }

  @inlinable
  public var significand: CGFloat { return CGFloat(native.significand) }

  @inlinable
  public init(sign: FloatingPointSign, exponent: Exponent, significand: CGFloat) {
    self.native = NativeType(sign: sign, exponent: exponent, significand: significand.native)
  }

  @inlinable
  public mutating func round(_ rule: FloatingPointRoundingRule) {
    native.round(rule)
  }

  @inlinable
  public var nextUp: CGFloat { return CGFloat(native.nextUp) }

  @inlinable
  public mutating func negate() { native.negate() }

  @inlinable
  public static func + (lhs: CGFloat, rhs: CGFloat) -> CGFloat {
    return CGFloat(lhs.native + rhs.native)
  }

  @inlinable
  public static func += (lhs: inout CGFloat, rhs: CGFloat) {
    lhs.native += rhs.native
  }

  @inlinable
  public static func - (lhs: CGFloat, rhs: CGFloat) -> CGFloat {
    return CGFloat(lhs.native - rhs.native)
  }

  @inlinable
  public static func -= (lhs: inout CGFloat, rhs: CGFloat) {
    lhs.native -= rhs.native
  }

  @inlinable
  public static func * (lhs: CGFloat, rhs: CGFloat) -> CGFloat {
    return CGFloat(lhs.native * rhs.native)
  }

  @inlinable
  public static func *= (lhs: inout CGFloat, rhs: CGFloat) {
    lhs.native *= rhs.native
  }

  @inlinable
  public static func / (lhs: CGFloat, rhs: CGFloat) -> CGFloat {
    return CGFloat(lhs.native / rhs.native)
  }

  @inlinable
  public static func /= (lhs: inout CGFloat, rhs: CGFloat) {
    lhs.native /= rhs.native
  }

  @inlinable
  public mutating func formRemainder(dividingBy other: CGFloat) {
    native.formRemainder(dividingBy: other.native)
  }

  @inlinable
  public mutating func formTruncatingRemainder(dividingBy other: CGFloat) {
    native.formTruncatingRemainder(dividingBy: other.native)
  }

  @inlinable
  public mutating func formSquareRoot() {
    native.formSquareRoot()
  }

  @inlinable
  public mutating func addProduct(_ lhs: CGFloat, _ rhs: CGFloat) {
    native.addProduct(lhs.native, rhs.native)
  }

  @inlinable
  public func isEqual(to other: CGFloat) -> Bool {
    return native.isEqual(to: other.native)
  }

  @inlinable
  public func isLess(than other: CGFloat) -> Bool {
    return native.isLess(than: other.native)
  }

  @inlinable
  public func isLessThanOrEqualTo(_ other: CGFloat) -> Bool {
    return native.isLessThanOrEqualTo(other.native)
  }

  @inlinable
  public var isNormal: Bool { return native.isNormal }

  @inlinable
  public var isFinite: Bool { return native.isFinite }

  @inlinable
  public var isZero: Bool { return native.isZero }

  @inlinable
  public var isSubnormal: Bool { return native.isSubnormal }

  @inlinable
  public var isInfinite: Bool { return native.isInfinite }

  @inlinable
  public var isNaN: Bool { return native.isNaN }

  @inlinable
  public var isSignalingNaN: Bool { return native.isSignalingNaN }

  @inlinable
  public var isCanonical: Bool { return native.isCanonical }

  @inlinable
  public var floatingPointClass: FloatingPointClassification {
    return native.floatingPointClass
  }

  @inlinable
  public var binade: CGFloat { return CGFloat(native.binade) }

  @inlinable
  public var significandWidth: Int { return native.significandWidth }

  @inlinable
  public func distance(to other: CGFloat) -> CGFloat {
    return CGFloat(native.distance(to: other.native))
  }

  @inlinable
  public func advanced(by n: CGFloat) -> CGFloat {
    return CGFloat(native.advanced(by: n.native))
  }

  @inlinable
  public var magnitude: CGFloat { return CGFloat(native.magnitude) }

  @inlinable
  public init?<T: BinaryInteger>(exactly source: T) {
    guard let value = NativeType(exactly: source) else { return nil }
    self.native = value
  }
}

extension CGFloat: BinaryFloatingPoint {
  public typealias RawSignificand = UInt
  public typealias RawExponent = UInt

  @inlinable
  public static var exponentBitCount: Int { return NativeType.exponentBitCount }

  @inlinable
  public static var significandBitCount: Int { return NativeType.significandBitCount }

  @inlinable
  public var exponentBitPattern: UInt { return native.exponentBitPattern }

  @inlinable
  public var significandBitPattern: UInt { return UInt(native.significandBitPattern) }

  @inlinable
  public init(
    sign: FloatingPointSign,
    exponentBitPattern: UInt,
    significandBitPattern: UInt
  ) {
    self.native = NativeType(
      sign: sign,
      exponentBitPattern: exponentBitPattern,
      significandBitPattern: UInt64(significandBitPattern)
    )
  }

  @inlinable
  public init(nan payload: UInt, signaling: Bool) {
    self.native = NativeType(nan: UInt64(payload), signaling: signaling)
  }

  @inlinable
  public static var quietNaN: CGFloat { return CGFloat(NativeType.nan) }

  @inlinable
  public var isSignaling: Bool { return native.isSignalingNaN }
}

extension CGFloat: ExpressibleByIntegerLiteral {
  @inlinable
  public init(integerLiteral value: Int) {
    self.native = NativeType(value)
  }
}

extension CGFloat: ExpressibleByFloatLiteral {
  @inlinable
  public init(floatLiteral value: Double) {
    self.native = value
  }
}

extension CGFloat: Hashable {
  @inlinable
  public var hashValue: Int {
    return native.hashValue
  }

  @inlinable
  public func hash(into hasher: inout Hasher) {
    hasher.combine(native)
  }
}

extension CGFloat: CustomStringConvertible {
  @inlinable
  public var description: String { return native.description }
}

extension CGFloat: CustomReflectable {
  public var customMirror: Mirror {
    return Mirror(self, children: EmptyCollection())
  }
}

extension CGFloat: Codable {
  @inlinable
  public init(from decoder: Decoder) throws {
    let container = try decoder.singleValueContainer()
    self.native = try container.decode(Double.self)
  }

  @inlinable
  public func encode(to encoder: Encoder) throws {
    var container = encoder.singleValueContainer()
    try container.encode(self.native)
  }
}

extension CGFloat: CVarArg, _CVarArgPassedAsDouble, _CVarArgAligned {
  @inlinable
  public var _cVarArgEncoding: [Int] {
    return native._cVarArgEncoding
  }

  @inlinable
  public var _cVarArgAlignment: Int {
    return native._cVarArgAlignment
  }
}

extension Double {
  @inlinable
  public init(_ value: CGFloat) { self = value.native }
}

extension Float {
  @inlinable
  public init(_ value: CGFloat) { self = Float(value.native) }
}

extension Int {
  @inlinable
  public init(_ value: CGFloat) { self = Int(value.native) }
}

extension UInt {
  @inlinable
  public init(_ value: CGFloat) { self = UInt(value.native) }
}

extension Int8 {
  @inlinable
  public init(_ value: CGFloat) { self = Int8(value.native) }
}

extension Int16 {
  @inlinable
  public init(_ value: CGFloat) { self = Int16(value.native) }
}

extension Int32 {
  @inlinable
  public init(_ value: CGFloat) { self = Int32(value.native) }
}

extension Int64 {
  @inlinable
  public init(_ value: CGFloat) { self = Int64(value.native) }
}

extension UInt8 {
  @inlinable
  public init(_ value: CGFloat) { self = UInt8(value.native) }
}

extension UInt16 {
  @inlinable
  public init(_ value: CGFloat) { self = UInt16(value.native) }
}

extension UInt32 {
  @inlinable
  public init(_ value: CGFloat) { self = UInt32(value.native) }
}

extension UInt64 {
  @inlinable
  public init(_ value: CGFloat) { self = UInt64(value.native) }
}
