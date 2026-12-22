// SPDX-License-Identifier: MPL-2.0
// Dual-arch Darwin ObjectiveC Swift overlay for EdenOS (arm64 + x86_64).

@_exported import ObjectiveC

@frozen public struct ObjCBool : ExpressibleByBooleanLiteral, Sendable {
#if arch(x86_64)
  @usableFromInline
  internal var _value: Int8

  @_transparent public init(_ value: Bool) {
    self._value = value ? 1 : 0
  }

  @_transparent public var boolValue: Bool {
    @_transparent get {
      return _value != 0
    }
  }
#else
  @usableFromInline
  internal var _value: Bool

  @_transparent public init(_ value: Bool) {
    self._value = value
  }

  @_transparent public var boolValue: Bool {
    @_transparent get {
      return _value
    }
  }
#endif

  @_transparent public init(booleanLiteral value: Bool) {
    self.init(value)
  }

  public typealias BooleanLiteralType = Bool
}

extension ObjCBool : CustomReflectable {
  public var customMirror: Mirror {
    return Mirror(reflecting: boolValue)
  }
}

extension ObjCBool : CustomStringConvertible {
  public var description: String {
    return boolValue.description
  }
}

@_transparent public func _convertBoolToObjCBool(_ x: Bool) -> ObjCBool {
  return ObjCBool(x)
}

@_transparent public func _convertObjCBoolToBool(_ x: ObjCBool) -> Bool {
  return x.boolValue
}

@frozen public struct Selector : ExpressibleByStringLiteral, @unchecked Sendable {
  internal var ptr: OpaquePointer

  public init(_ str: String) {
    self = str.withCString { sel_registerName($0) }
  }

  public init(stringLiteral value: String) {
    self.init(value)
  }

  public typealias ExtendedGraphemeClusterLiteralType = String
  public typealias StringLiteralType = String
  public typealias UnicodeScalarLiteralType = String
}

extension Selector : Equatable, Hashable {
  public static func == (a: Selector, b: Selector) -> Bool {
    return sel_isEqual(a, b)
  }

  public func hash(into hasher: inout Hasher) {
    hasher.combine(ptr)
  }

  public var hashValue: Int {
    var hasher = Hasher()
    hash(into: &hasher)
    return hasher.finalize()
  }
}

extension Selector : CustomStringConvertible {
  public var description: String {
    return String(cString: sel_getName(self))
  }
}

extension String {
  public init(_sel: Selector) {
    self = String(cString: sel_getName(_sel))
  }
}

extension Selector : CustomReflectable {
  public var customMirror: Mirror {
    return Mirror(reflecting: description)
  }
}

@frozen public struct NSZone {
  internal var pointer: OpaquePointer
}

@_silgen_name("_objc_autoreleasePoolPush")
public func _autoreleasePoolPush() -> UnsafeMutableRawPointer

@_silgen_name("_objc_autoreleasePoolPop")
public func _autoreleasePoolPop(_: UnsafeMutableRawPointer)

public func autoreleasepool<Result>(invoking body: () throws -> Result) rethrows -> Result {
  let pool = _objc_autoreleasePoolPush()
  defer {
    _objc_autoreleasePoolPop(pool)
  }
  return try body()
}

@_silgen_name("objc_autoreleasePoolPush")
private func _objc_autoreleasePoolPush() -> UnsafeMutableRawPointer

@_silgen_name("objc_autoreleasePoolPop")
private func _objc_autoreleasePoolPop(_ pool: UnsafeMutableRawPointer)

extension NSObject : Equatable, Hashable {
  public static func == (lhs: NSObject, rhs: NSObject) -> Bool {
    return lhs.isEqual(rhs)
  }

  @nonobjc public var hashValue: Int {
    return hash
  }

  public func hash(into hasher: inout Hasher) {
    hasher.combine(hash)
  }

  public func _rawHashValue(seed: Int) -> Int {
    return hash._rawHashValue(seed: seed)
  }

}

extension NSObject : CVarArg {
  public var _cVarArgEncoding: [Int] {
    _autorelease(self)
    return _encodeBitsAsWords(self)
  }
}

@_silgen_name("objc_autorelease")
private func _objc_autorelease(_ obj: AnyObject) -> AnyObject

private func _autorelease(_ obj: AnyObject) {
  _ = _objc_autorelease(obj)
}
