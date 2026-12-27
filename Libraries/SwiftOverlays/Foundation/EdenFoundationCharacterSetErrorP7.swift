// SPDX-License-Identifier: MPL-2.0
// Dual-arch Foundation overlay extensions for NSNotFound, CharacterSet,
// CustomNSError, _ErrorCodeProtocol, _BridgedStoredNSError, CocoaError, and POSIXError
// (FND-SWIFT-FOUNDATION-2).
// Compiled with -module-name Foundation -import-underlying-module -enable-library-evolution
// against FoundationEssentials.swiftmodule (-module-abi-name Foundation).

@_exported import Foundation
import Darwin
import FoundationEssentials

// MARK: - C / ObjC Runtime Helpers (EdenFoundationBridgeP7ObjC.m + FoundationBridgeObjC.o)

@_silgen_name("eden_nsstring_from_utf8")
private func _eden_cs_nsstring_from_utf8(_ utf8: UnsafePointer<UInt8>, _ len: Int) -> AnyObject

@_silgen_name("eden_nsstring_utf8_bytes")
private func _eden_cs_nsstring_utf8_bytes(_ str: AnyObject, _ outLen: UnsafeMutablePointer<Int>) -> UnsafePointer<CChar>

@_silgen_name("eden_nsarray_count")
private func _eden_cs_nsarray_count(_ arr: AnyObject) -> Int

@_silgen_name("eden_nsarray_object_at")
private func _eden_cs_nsarray_object_at(_ arr: AnyObject, _ idx: Int) -> AnyObject?

@_silgen_name("eden_nsdict_all_keys")
private func _eden_cs_nsdict_all_keys(_ dict: AnyObject) -> AnyObject?

@_silgen_name("eden_nsdict_object_for_key")
private func _eden_cs_nsdict_object_for_key(_ dict: AnyObject, _ key: AnyObject) -> AnyObject?

@_silgen_name("eden_nsdict_create")
private func _eden_cs_nsdict_create(
  _ keys: UnsafePointer<AnyObject>?,
  _ values: UnsafePointer<AnyObject>?,
  _ count: Int
) -> NSDictionary

@_silgen_name("eden_nsnumber_from_long_long")
private func _eden_cs_nsnumber_from_long_long(_ v: Int64) -> NSNumber

@_silgen_name("eden_nsnumber_from_unsigned_long_long")
private func _eden_cs_nsnumber_from_unsigned_long_long(_ v: UInt64) -> NSNumber

@_silgen_name("eden_nsnumber_from_double")
private func _eden_cs_nsnumber_from_double(_ v: Double) -> NSNumber

@_silgen_name("eden_nsnumber_from_float")
private func _eden_cs_nsnumber_from_float(_ v: Float) -> NSNumber

@_silgen_name("eden_nsnumber_from_bool")
private func _eden_cs_nsnumber_from_bool(_ v: Int32) -> NSNumber

@_silgen_name("eden_p7_nserror_domain")
private func _eden_cs_nserror_domain(_ obj: AnyObject) -> AnyObject?

@_silgen_name("eden_p7_nserror_code")
private func _eden_cs_nserror_code(_ obj: AnyObject) -> Int

@_silgen_name("eden_p7_nserror_user_info")
private func _eden_cs_nserror_user_info(_ obj: AnyObject) -> AnyObject?

@_silgen_name("eden_p7_nserror_create")
private func _eden_cs_nserror_create(_ domain: AnyObject, _ code: Int, _ userInfo: AnyObject?) -> NSError

@_silgen_name("eden_charset_create_from_utf8")
private func _eden_charset_create_from_utf8(_ utf8: UnsafePointer<UInt8>?, _ len: Int) -> Int

@_silgen_name("eden_charset_inverted")
private func _eden_charset_inverted(_ handle: Int) -> Int

@_silgen_name("eden_charset_union")
private func _eden_charset_union(_ h1: Int, _ h2: Int) -> Int

@_silgen_name("eden_charset_is_superset")
private func _eden_charset_is_superset(_ h1: Int, _ h2: Int) -> Int32

@_silgen_name("eden_charset_to_nsobject")
private func _eden_charset_to_nsobject(_ handle: Int) -> NSCharacterSet


@_silgen_name("eden_p7_box_nserror_as_error")
private func _eden_cs_box_nserror_as_error(_ err: NSError) -> Error

@_silgen_name("$s10Foundation3URLV36_unconditionallyBridgeFromObjectiveCyACSo5NSURLCSgFZ")
private func _eden_cs_url_from_nsurl(_ url: NSURL?) -> FoundationEssentials.URL

private func _eden_cs_make_nsstring(_ s: String) -> AnyObject {
  let bytes = Array(s.utf8)
  if bytes.isEmpty {
    var zero: UInt8 = 0
    return _eden_cs_nsstring_from_utf8(&zero, 0)
  }
  return bytes.withUnsafeBufferPointer { buf in
    _eden_cs_nsstring_from_utf8(buf.baseAddress!, buf.count)
  }
}

private func _eden_cs_read_nsstring(_ obj: AnyObject) -> String {
  var len = 0
  let cstr = _eden_cs_nsstring_utf8_bytes(obj, &len)
  return String(cString: cstr)
}

private func _eden_cs_bridge_any_to_objc(_ value: Any) -> AnyObject {
  if let s = value as? String {
    return _eden_cs_make_nsstring(s)
  }
  if let i = value as? Int {
    return _eden_cs_nsnumber_from_long_long(Int64(i))
  }
  if let u = value as? UInt {
    return _eden_cs_nsnumber_from_unsigned_long_long(UInt64(u))
  }
  if let b = value as? Bool {
    return _eden_cs_nsnumber_from_bool(b ? 1 : 0)
  }
  if let d = value as? Double {
    return _eden_cs_nsnumber_from_double(d)
  }
  if let f = value as? Float {
    return _eden_cs_nsnumber_from_float(f)
  }
  if let i64 = value as? Int64 {
    return _eden_cs_nsnumber_from_long_long(i64)
  }
  if let u64 = value as? UInt64 {
    return _eden_cs_nsnumber_from_unsigned_long_long(u64)
  }
  if let i32 = value as? Int32 {
    return _eden_cs_nsnumber_from_long_long(Int64(i32))
  }
  if let u32 = value as? UInt32 {
    return _eden_cs_nsnumber_from_unsigned_long_long(UInt64(u32))
  }
  if let u = value as? FoundationEssentials.URL {
    let abs = _eden_cs_make_nsstring(u.absoluteString)
    typealias _URLWithStringFn = @convention(c) (AnyObject, Selector, AnyObject) -> Unmanaged<NSURL>?
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      let fn = unsafeBitCast(sym, to: _URLWithStringFn.self)
      if let res = fn(NSURL.self, sel_registerName("URLWithString:"), abs)?.takeUnretainedValue() {
        return res
      }
      let p = _eden_cs_make_nsstring(u.path)
      if let res = fn(NSURL.self, sel_registerName("fileURLWithPath:"), p)?.takeUnretainedValue() {
        return res
      }
    }
  }
  return value as AnyObject
}

private func _eden_cs_bridge_user_info_to_nsdict(_ userInfo: [String: Any]) -> NSDictionary? {
  if userInfo.isEmpty { return nil }
  var keys: [AnyObject] = []
  var vals: [AnyObject] = []
  keys.reserveCapacity(userInfo.count)
  vals.reserveCapacity(userInfo.count)
  for (k, v) in userInfo {
    keys.append(_eden_cs_make_nsstring(k))
    vals.append(_eden_cs_bridge_any_to_objc(v))
  }
  return keys.withUnsafeBufferPointer { kbuf in
    vals.withUnsafeBufferPointer { vbuf in
      _eden_cs_nsdict_create(kbuf.baseAddress, vbuf.baseAddress, kbuf.count)
    }
  }
}

private func _eden_cs_read_user_info(_ nsError: NSError) -> [String: Any] {
  guard let ui = _eden_cs_nserror_user_info(nsError),
        let keysArr = _eden_cs_nsdict_all_keys(ui) else {
    return [:]
  }
  let count = _eden_cs_nsarray_count(keysArr)
  var dict: [String: Any] = [:]
  dict.reserveCapacity(count)
  for i in 0..<count {
    guard let kObj = _eden_cs_nsarray_object_at(keysArr, i),
          let vObj = _eden_cs_nsdict_object_for_key(ui, kObj) else {
      continue
    }
    let keyStr = _eden_cs_read_nsstring(kObj)
    if let nsurl = vObj as? NSURL {
      dict[keyStr] = _eden_cs_url_from_nsurl(nsurl)
    } else {
      dict[keyStr] = vObj
    }
  }
  return dict
}

// MARK: - NSNotFound

public var NSNotFound: Int {
  return Int.max
}

// MARK: - CharacterSet

@_silgen_name("eden_charset_register_nscharset")
private func _eden_charset_register_nscharset(_ ns: NSCharacterSet) -> Int

private func _eden_cs_register_nscharset(_ ns: NSCharacterSet) -> Int {
  return _eden_charset_register_nscharset(ns)
}

private func _eden_cs_resolve_nscharset(_ handle: Int) -> NSCharacterSet {
  return _eden_charset_to_nsobject(handle)
}

private func _eden_cs_mutable_copy(_ ns: NSCharacterSet) -> NSMutableCharacterSet {
  if let m = ns.mutableCopy() as? NSMutableCharacterSet {
    return m
  }
  return NSMutableCharacterSet()
}

private func _eden_cs_objc_get_class_charset(_ selectorName: String) -> NSCharacterSet {
  typealias _ClassGetFn = @convention(c) (AnyObject, Selector) -> Unmanaged<NSCharacterSet>?
  if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
    let fn = unsafeBitCast(sym, to: _ClassGetFn.self)
    if let res = fn(NSCharacterSet.self, sel_registerName(selectorName))?.takeUnretainedValue() {
      return res
    }
  }
  return NSCharacterSet()
}

private func _eden_make_charset(_ handle: Int) -> FoundationEssentials.CharacterSet {
  return withUnsafeTemporaryAllocation(of: FoundationEssentials.CharacterSet.self, capacity: 1) { buf in
    UnsafeMutableRawPointer(buf.baseAddress!).storeBytes(of: handle, as: Int.self)
    return buf[0]
  }
}

private func _eden_read_charset_handle(_ cs: FoundationEssentials.CharacterSet) -> Int {
  return withUnsafePointer(to: cs) { ptr in
    UnsafeRawPointer(ptr).load(as: Int.self)
  }
}

extension FoundationEssentials.CharacterSet {
  @_silgen_name("$s10Foundation12CharacterSetVACycfC")
  public init() {
    self = _eden_make_charset(_eden_charset_create_from_utf8(nil, 0))
  }

  @_silgen_name("$s10Foundation12CharacterSetV12charactersInACSSh_tcfC")
  public init(charactersIn aString: __shared String) {
    let bytes = Array(aString.utf8)
    let handle: Int
    if bytes.isEmpty {
      handle = _eden_charset_create_from_utf8(nil, 0)
    } else {
      handle = bytes.withUnsafeBufferPointer { buf in
        _eden_charset_create_from_utf8(buf.baseAddress, buf.count)
      }
    }
    self = _eden_make_charset(handle)
  }

  @_silgen_name("$s10Foundation12CharacterSetV12charactersInACSNys7UnicodeO6ScalarVG_tcfC")
  public init(charactersIn range: ClosedRange<Unicode.Scalar>) {
    let lo = Int(range.lowerBound.value)
    let len = Int(range.upperBound.value - range.lowerBound.value) + 1
    let nsRange = NSRange(location: lo, length: len)
    let m = NSMutableCharacterSet()
    m.addCharacters(in: nsRange)
    self = _eden_make_charset(_eden_cs_register_nscharset(m))
  }

  public static var alphanumerics: FoundationEssentials.CharacterSet {
    @_silgen_name("$s10Foundation12CharacterSetV13alphanumericsACvgZ")
    get { return _eden_make_charset(4) }
  }

  public static var decimalDigits: FoundationEssentials.CharacterSet {
    @_silgen_name("$s10Foundation12CharacterSetV13decimalDigitsACvgZ")
    get { return _eden_make_charset(5) }
  }

  public static var lowercaseLetters: FoundationEssentials.CharacterSet {
    @_silgen_name("$s10Foundation12CharacterSetV16lowercaseLettersACvgZ")
    get { return _eden_make_charset(6) }
  }

  public static var uppercaseLetters: FoundationEssentials.CharacterSet {
    @_silgen_name("$s10Foundation12CharacterSetV16uppercaseLettersACvgZ")
    get { return _eden_make_charset(7) }
  }

  public static var urlQueryAllowed: FoundationEssentials.CharacterSet {
    @_silgen_name("$s10Foundation12CharacterSetV15urlQueryAllowedACvgZ")
    get { return _eden_make_charset(_eden_cs_register_nscharset(_eden_cs_objc_get_class_charset("URLQueryAllowedCharacterSet"))) }
  }

  public static var controlCharacters: FoundationEssentials.CharacterSet {
    @_silgen_name("$s10Foundation12CharacterSetV17controlCharactersACvgZ")
    get { return _eden_make_charset(_eden_cs_register_nscharset(_eden_cs_objc_get_class_charset("controlCharacterSet"))) }
  }

  public static var illegalCharacters: FoundationEssentials.CharacterSet {
    @_silgen_name("$s10Foundation12CharacterSetV17illegalCharactersACvgZ")
    get { return _eden_make_charset(_eden_cs_register_nscharset(_eden_cs_objc_get_class_charset("illegalCharacterSet"))) }
  }

  public static var punctuationCharacters: FoundationEssentials.CharacterSet {
    @_silgen_name("$s10Foundation12CharacterSetV21punctuationCharactersACvgZ")
    get { return _eden_make_charset(_eden_cs_register_nscharset(_eden_cs_objc_get_class_charset("punctuationCharacterSet"))) }
  }

  @_silgen_name("$s10Foundation12CharacterSetV10isSuperset2ofSbAC_tF")
  public func isSuperset(of other: FoundationEssentials.CharacterSet) -> Bool {
    let h1 = _eden_read_charset_handle(self)
    let h2 = _eden_read_charset_handle(other)
    if h1 >= 0 && h2 >= 0 {
      return _eden_charset_is_superset(h1, h2) != 0
    }
    let ns1 = _eden_cs_resolve_nscharset(h1)
    let ns2 = _eden_cs_resolve_nscharset(h2)
    typealias _IsSupersetFn = @convention(c) (AnyObject, Selector, AnyObject) -> ObjCBool
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      let fn = unsafeBitCast(sym, to: _IsSupersetFn.self)
      return fn(ns1, sel_registerName("isSupersetOfSet:"), ns2).boolValue
    }
    return false
  }

  @_silgen_name("$s10Foundation12CharacterSetV5unionyA2CF")
  public func union(_ other: FoundationEssentials.CharacterSet) -> FoundationEssentials.CharacterSet {
    let h1 = _eden_read_charset_handle(self)
    let h2 = _eden_read_charset_handle(other)
    if h1 >= 0 && h2 >= 0 {
      return _eden_make_charset(_eden_charset_union(h1, h2))
    }
    let m = _eden_cs_mutable_copy(_eden_cs_resolve_nscharset(h1))
    let ns2 = _eden_cs_resolve_nscharset(h2)
    typealias _FormUnionFn = @convention(c) (AnyObject, Selector, AnyObject) -> Void
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      let fn = unsafeBitCast(sym, to: _FormUnionFn.self)
      fn(m, sel_registerName("formUnionWithCharacterSet:"), ns2)
    }
    return _eden_make_charset(_eden_cs_register_nscharset(m))
  }

  @_silgen_name("$s10Foundation12CharacterSetV11subtractingyA2CF")
  public func subtracting(_ other: FoundationEssentials.CharacterSet) -> FoundationEssentials.CharacterSet {
    let h1 = _eden_read_charset_handle(self)
    let h2 = _eden_read_charset_handle(other)
    let m = _eden_cs_mutable_copy(_eden_cs_resolve_nscharset(h1))
    let ns2 = _eden_cs_resolve_nscharset(h2)
    typealias _InvertedFn = @convention(c) (AnyObject, Selector) -> Unmanaged<NSCharacterSet>?
    typealias _FormInterFn = @convention(c) (AnyObject, Selector, AnyObject) -> Void
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      let invFn = unsafeBitCast(sym, to: _InvertedFn.self)
      let interFn = unsafeBitCast(sym, to: _FormInterFn.self)
      if let inv2 = invFn(ns2, sel_registerName("invertedSet"))?.takeUnretainedValue() {
        interFn(m, sel_registerName("formIntersectionWithCharacterSet:"), inv2)
      }
    }
    return _eden_make_charset(_eden_cs_register_nscharset(m))
  }

  @_silgen_name("$s10Foundation12CharacterSetV6insertySb8inserted_s7UnicodeO6ScalarV17memberAfterInserttAIF")
  public mutating func insert(_ character: Unicode.Scalar) -> (inserted: Bool, memberAfterInsert: Unicode.Scalar) {
    let ns = _eden_cs_resolve_nscharset(_eden_read_charset_handle(self))
    typealias _LongMemberFn = @convention(c) (AnyObject, Selector, UInt32) -> ObjCBool
    var already = false
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      let fn = unsafeBitCast(sym, to: _LongMemberFn.self)
      already = fn(ns, sel_registerName("longCharacterIsMember:"), character.value).boolValue
    }
    if !already {
      let m = _eden_cs_mutable_copy(ns)
      m.addCharacters(in: NSRange(location: Int(character.value), length: 1))
      self = _eden_make_charset(_eden_cs_register_nscharset(m))
    }
    return (inserted: !already, memberAfterInsert: character)
  }

  @_silgen_name("$s10Foundation12CharacterSetV6insert12charactersInySS_tF")
  public mutating func insert(charactersIn aString: String) {
    let ns = _eden_cs_resolve_nscharset(_eden_read_charset_handle(self))
    let m = _eden_cs_mutable_copy(ns)
    let nsStr = _eden_cs_make_nsstring(aString)
    typealias _AddStrFn = @convention(c) (AnyObject, Selector, AnyObject) -> Void
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      let fn = unsafeBitCast(sym, to: _AddStrFn.self)
      fn(m, sel_registerName("addCharactersInString:"), nsStr)
    }
    self = _eden_make_charset(_eden_cs_register_nscharset(m))
  }

  @_silgen_name("$s10Foundation12CharacterSetV6remove12charactersInySS_tF")
  public mutating func remove(charactersIn aString: String) {
    let ns = _eden_cs_resolve_nscharset(_eden_read_charset_handle(self))
    let m = _eden_cs_mutable_copy(ns)
    let nsStr = _eden_cs_make_nsstring(aString)
    typealias _RemoveStrFn = @convention(c) (AnyObject, Selector, AnyObject) -> Void
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      let fn = unsafeBitCast(sym, to: _RemoveStrFn.self)
      fn(m, sel_registerName("removeCharactersInString:"), nsStr)
    }
    self = _eden_make_charset(_eden_cs_register_nscharset(m))
  }

  @_silgen_name("$s10Foundation12CharacterSetV6insert12charactersInySNys7UnicodeO6ScalarVG_tF")
  public mutating func insert(charactersIn range: ClosedRange<Unicode.Scalar>) {
    let ns = _eden_cs_resolve_nscharset(_eden_read_charset_handle(self))
    let m = _eden_cs_mutable_copy(ns)
    let lo = Int(range.lowerBound.value)
    let len = Int(range.upperBound.value - range.lowerBound.value) + 1
    m.addCharacters(in: NSRange(location: lo, length: len))
    self = _eden_make_charset(_eden_cs_register_nscharset(m))
  }

  public var inverted: FoundationEssentials.CharacterSet {
    @_silgen_name("$s10Foundation12CharacterSetV8invertedACvg")
    get {
      let h = _eden_read_charset_handle(self)
      if h >= 0 {
        return _eden_make_charset(_eden_charset_inverted(h))
      }
      let ns = _eden_cs_resolve_nscharset(h)
      typealias _InvertedFn = @convention(c) (AnyObject, Selector) -> Unmanaged<NSCharacterSet>?
      if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
        let fn = unsafeBitCast(sym, to: _InvertedFn.self)
        if let inv = fn(ns, sel_registerName("invertedSet"))?.takeUnretainedValue() {
          return _eden_make_charset(_eden_cs_register_nscharset(inv))
        }
      }
      return _eden_make_charset(_eden_charset_create_from_utf8(nil, 0))
    }
  }

  @_silgen_name("$s10Foundation12CharacterSetV19_bridgeToObjectiveCSo011NSCharacterC0CyF")
  public func _bridgeToObjectiveC() -> NSCharacterSet {
    let h = _eden_read_charset_handle(self)
    return _eden_cs_resolve_nscharset(h)
  }

  @_silgen_name("$s10Foundation12CharacterSetV36_unconditionallyBridgeFromObjectiveCyACSo011NSCharacterC0CSgFZ")
  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSCharacterSet?) -> FoundationEssentials.CharacterSet {
    guard let s = source else {
      return _eden_make_charset(_eden_charset_create_from_utf8(nil, 0))
    }
    return _eden_make_charset(_eden_cs_register_nscharset(s))
  }
}

extension FoundationEssentials.CharacterSet : SetAlgebra {
  public typealias Element = Unicode.Scalar

  public func intersection(_ other: FoundationEssentials.CharacterSet) -> FoundationEssentials.CharacterSet {
    let m = _eden_cs_mutable_copy(_eden_cs_resolve_nscharset(_eden_read_charset_handle(self)))
    let ns2 = _eden_cs_resolve_nscharset(_eden_read_charset_handle(other))
    typealias _FormInterFn = @convention(c) (AnyObject, Selector, AnyObject) -> Void
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      let fn = unsafeBitCast(sym, to: _FormInterFn.self)
      fn(m, sel_registerName("formIntersectionWithCharacterSet:"), ns2)
    }
    return _eden_make_charset(_eden_cs_register_nscharset(m))
  }

  public func symmetricDifference(_ other: FoundationEssentials.CharacterSet) -> FoundationEssentials.CharacterSet {
    return self.union(other).subtracting(self.intersection(other))
  }

  public mutating func formUnion(_ other: FoundationEssentials.CharacterSet) {
    self = self.union(other)
  }

  public mutating func formIntersection(_ other: FoundationEssentials.CharacterSet) {
    self = self.intersection(other)
  }

  public mutating func formSymmetricDifference(_ other: FoundationEssentials.CharacterSet) {
    self = self.symmetricDifference(other)
  }

  public mutating func remove(_ character: Unicode.Scalar) -> Unicode.Scalar? {
    let ns = _eden_cs_resolve_nscharset(_eden_read_charset_handle(self))
    typealias _LongMemberFn = @convention(c) (AnyObject, Selector, UInt32) -> ObjCBool
    var present = false
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      let fn = unsafeBitCast(sym, to: _LongMemberFn.self)
      present = fn(ns, sel_registerName("longCharacterIsMember:"), character.value).boolValue
    }
    if !present {
      return nil
    }
    let m = _eden_cs_mutable_copy(ns)
    m.removeCharacters(in: NSRange(location: Int(character.value), length: 1))
    self = _eden_make_charset(_eden_cs_register_nscharset(m))
    return character
  }

  public mutating func update(with newMember: Unicode.Scalar) -> Unicode.Scalar? {
    let res = self.insert(newMember)
    return res.inserted ? nil : newMember
  }

  public var isEmpty: Bool {
    return self == FoundationEssentials.CharacterSet()
  }
}

// MARK: - _ObjectiveCBridgeableError / CustomNSError / _ErrorCodeProtocol / _BridgedStoredNSError

public protocol _ObjectiveCBridgeableError : Error {
  init?(_bridgedNSError: __shared NSError)
}

public func _bridgeNSErrorToError<T : _ObjectiveCBridgeableError>(
  _ error: NSError,
  out: UnsafeMutablePointer<T>
) -> Bool {
  if let bridged = T(_bridgedNSError: error) {
    out.initialize(to: bridged)
    return true
  }
  return false
}

public protocol CustomNSError : Error {
  static var errorDomain: String { get }
  var errorCode: Int { get }
  var errorUserInfo: [String : Any] { get }
}

extension CustomNSError {
  public static var errorDomain: String {
    return String(reflecting: self)
  }

  public var errorCode: Int {
    return Swift._getDefaultErrorCode(self)
  }

  public var errorUserInfo: [String : Any] {
    return [:]
  }
}

extension Error where Self : CustomNSError {
  public var _domain: String {
    return Self.errorDomain
  }

  public var _code: Int {
    return self.errorCode
  }
}

public protocol _ErrorCodeProtocol : Equatable {
  associatedtype _ErrorType: _BridgedStoredNSError where _ErrorType.Code == Self
}

extension _ErrorCodeProtocol {
  public static func ~= (match: Self, error: Error) -> Bool {
    if let specificError = error as? Self._ErrorType {
      return match == specificError.code
    }
    let boxed: Any = error
    if let nsErr = boxed as? NSError,
       let bridged = Self._ErrorType(_bridgedNSError: nsErr) {
      return match == bridged.code
    }
    return false
  }
}

public protocol _BridgedStoredNSError : _ObjectiveCBridgeableError, CustomNSError, Hashable {
  associatedtype Code: _ErrorCodeProtocol, RawRepresentable where Code.RawValue: FixedWidthInteger
  var _nsError: NSError { get }
  init(_nsError error: NSError)
}

extension _BridgedStoredNSError {
  public var errorCode: Int {
    return _eden_cs_nserror_code(_nsError)
  }

  public var errorUserInfo: [String : Any] {
    return _eden_cs_read_user_info(_nsError)
  }

  public var code: Code {
    let raw = Code.RawValue(truncatingIfNeeded: _eden_cs_nserror_code(_nsError))
    return Code(rawValue: raw)!
  }

  public init(_ code: Code, userInfo: [String : Any] = [:]) {
    let dom = _eden_cs_make_nsstring(Self.errorDomain)
    let ui = _eden_cs_bridge_user_info_to_nsdict(userInfo)
    let err = _eden_cs_nserror_create(dom, Int(truncatingIfNeeded: code.rawValue), ui)
    self.init(_nsError: err)
  }

  public init?(_bridgedNSError error: NSError) {
    let dom = _eden_cs_nserror_domain(error).map { _eden_cs_read_nsstring($0) } ?? ""
    if dom != Self.errorDomain {
      return nil
    }
    self.init(_nsError: error)
  }

  public func _getEmbeddedNSError() -> AnyObject? {
    return _nsError
  }

  public static func == (lhs: Self, rhs: Self) -> Bool {
    let lDom = _eden_cs_nserror_domain(lhs._nsError).map { _eden_cs_read_nsstring($0) } ?? ""
    let rDom = _eden_cs_nserror_domain(rhs._nsError).map { _eden_cs_read_nsstring($0) } ?? ""
    return lDom == rDom && _eden_cs_nserror_code(lhs._nsError) == _eden_cs_nserror_code(rhs._nsError)
  }

  public func hash(into hasher: inout Hasher) {
    hasher.combine(Self.errorDomain)
    hasher.combine(_eden_cs_nserror_code(_nsError))
  }
}

// MARK: - CocoaError & POSIXError Conformances

extension FoundationEssentials.CocoaError.Code : _ErrorCodeProtocol {
  public typealias _ErrorType = FoundationEssentials.CocoaError

  public static var coderReadCorrupt: FoundationEssentials.CocoaError.Code {
    @_silgen_name("$s10Foundation10CocoaErrorV4CodeV16coderReadCorruptAEvgZ")
    get { return FoundationEssentials.CocoaError.Code(rawValue: 4864) }
  }
}

extension FoundationEssentials.CocoaError : _BridgedStoredNSError, _ObjectiveCBridgeableError {
  public var _nsError: NSError {
    @_silgen_name("$s10Foundation10CocoaErrorV03_nsC0So7NSErrorCvg")
    get {
      let dom = _eden_cs_make_nsstring(FoundationEssentials.CocoaError.errorDomain)
      let ui = _eden_cs_bridge_user_info_to_nsdict(self.userInfo)
      return _eden_cs_nserror_create(dom, self.code.rawValue, ui)
    }
  }

  public init(_nsError error: NSError) {
    let c = _eden_cs_nserror_code(error)
    let ui = _eden_cs_read_user_info(error)
    self.init(FoundationEssentials.CocoaError.Code(rawValue: c), userInfo: ui)
  }

  public static func == (lhs: FoundationEssentials.CocoaError, rhs: FoundationEssentials.CocoaError) -> Bool {
    return lhs.code == rhs.code
  }

  public func hash(into hasher: inout Hasher) {
    hasher.combine(FoundationEssentials.CocoaError.errorDomain)
    hasher.combine(self.code.rawValue)
  }

  @_silgen_name("$s10Foundation10CocoaErrorV5error_8userInfo3urls0C0_pAC4CodeV_SDys11AnyHashableVypGSgAA3URLVSgtFZ")
  public static func error(
    _ code: FoundationEssentials.CocoaError.Code,
    userInfo: [AnyHashable : Any]? = nil,
    url: FoundationEssentials.URL? = nil
  ) -> Error {
    var info: [String : Any] = [:]
    if let ui = userInfo {
      for (k, v) in ui {
        if let ks = k.base as? String {
          info[ks] = v
        } else if let ns = k.base as? NSString {
          info[_eden_cs_read_nsstring(ns)] = v
        } else {
          info[String(describing: k.base)] = v
        }
      }
    }
    if let u = url {
      info["NSURL"] = u
    }
    let err = FoundationEssentials.CocoaError(code, userInfo: info)
    return _eden_cs_box_nserror_as_error(err._nsError)
  }
}

extension Darwin.POSIXErrorCode : _ErrorCodeProtocol {
  public typealias _ErrorType = FoundationEssentials.POSIXError
}

extension FoundationEssentials.POSIXError : _BridgedStoredNSError {
  public var _nsError: NSError {
    @_silgen_name("$s10Foundation10POSIXErrorV8_nsErrorSo7NSErrorCvg")
    get {
      let dom = _eden_cs_make_nsstring(FoundationEssentials.POSIXError.errorDomain)
      return _eden_cs_nserror_create(dom, Int(self.code.rawValue), nil)
    }
  }

  public init(_nsError error: NSError) {
    let c = Int32(truncatingIfNeeded: _eden_cs_nserror_code(error))
    let posixCode = Darwin.POSIXErrorCode(rawValue: c) ?? .EINVAL
    self.init(posixCode)
  }
}

// MARK: - URLError & URLError.Code (APP-SHARED-SWIFT-FOUNDATION-4)

public struct URLError : _BridgedStoredNSError, Error {
  public let _nsError: NSError

  public init(_nsError error: NSError) {
    self._nsError = error
  }

  public static var errorDomain: String {
    return "NSURLErrorDomain"
  }

  public struct Code : RawRepresentable, Hashable, Equatable, _ErrorCodeProtocol, Sendable {
    public typealias _ErrorType = URLError
    public typealias RawValue = Int

    public let rawValue: Int

    public init(rawValue: Int) {
      self.rawValue = rawValue
    }
  }
}

extension URLError.Code {
  public static var unknown: URLError.Code { return URLError.Code(rawValue: -1) }
  public static var cancelled: URLError.Code { return URLError.Code(rawValue: -999) }
  public static var badURL: URLError.Code { return URLError.Code(rawValue: -1000) }
  public static var timedOut: URLError.Code { return URLError.Code(rawValue: -1001) }
  public static var unsupportedURL: URLError.Code { return URLError.Code(rawValue: -1002) }
  public static var cannotFindHost: URLError.Code { return URLError.Code(rawValue: -1003) }
  public static var cannotConnectToHost: URLError.Code { return URLError.Code(rawValue: -1004) }
  public static var networkConnectionLost: URLError.Code { return URLError.Code(rawValue: -1005) }
  public static var dnsLookupFailed: URLError.Code { return URLError.Code(rawValue: -1006) }
  public static var httpTooManyRedirects: URLError.Code { return URLError.Code(rawValue: -1007) }
  public static var resourceUnavailable: URLError.Code { return URLError.Code(rawValue: -1008) }
  public static var notConnectedToInternet: URLError.Code { return URLError.Code(rawValue: -1009) }
  public static var redirectToNonExistentLocation: URLError.Code { return URLError.Code(rawValue: -1010) }
  public static var badServerResponse: URLError.Code { return URLError.Code(rawValue: -1011) }
  public static var userCancelledAuthentication: URLError.Code { return URLError.Code(rawValue: -1012) }
  public static var userAuthenticationRequired: URLError.Code { return URLError.Code(rawValue: -1013) }
  public static var zeroByteResource: URLError.Code { return URLError.Code(rawValue: -1014) }
  public static var cannotDecodeRawData: URLError.Code { return URLError.Code(rawValue: -1015) }
  public static var cannotDecodeContentData: URLError.Code { return URLError.Code(rawValue: -1016) }
  public static var cannotParseResponse: URLError.Code { return URLError.Code(rawValue: -1017) }
  public static var internationalRoamingOff: URLError.Code { return URLError.Code(rawValue: -1018) }
  public static var callIsActive: URLError.Code { return URLError.Code(rawValue: -1019) }
  public static var dataNotAllowed: URLError.Code { return URLError.Code(rawValue: -1020) }
  public static var requestBodyStreamExhausted: URLError.Code { return URLError.Code(rawValue: -1021) }
  public static var appTransportSecurityRequiresSecureConnection: URLError.Code { return URLError.Code(rawValue: -1022) }
  public static var fileDoesNotExist: URLError.Code { return URLError.Code(rawValue: -1100) }
  public static var fileIsDirectory: URLError.Code { return URLError.Code(rawValue: -1101) }
  public static var noPermissionsToReadFile: URLError.Code { return URLError.Code(rawValue: -1102) }
  public static var dataLengthExceedsMaximum: URLError.Code { return URLError.Code(rawValue: -1103) }
  public static var secureConnectionFailed: URLError.Code { return URLError.Code(rawValue: -1200) }
  public static var serverCertificateHasBadDate: URLError.Code { return URLError.Code(rawValue: -1201) }
  public static var serverCertificateUntrusted: URLError.Code { return URLError.Code(rawValue: -1202) }
  public static var serverCertificateHasUnknownRoot: URLError.Code { return URLError.Code(rawValue: -1203) }
  public static var serverCertificateNotYetValid: URLError.Code { return URLError.Code(rawValue: -1204) }
  public static var clientCertificateRejected: URLError.Code { return URLError.Code(rawValue: -1205) }
  public static var clientCertificateRequired: URLError.Code { return URLError.Code(rawValue: -1206) }
  public static var cannotLoadFromNetwork: URLError.Code { return URLError.Code(rawValue: -2000) }
}

extension URLError {
  public static var unknown: URLError.Code { return .unknown }
  public static var cancelled: URLError.Code { return .cancelled }
  public static var badURL: URLError.Code { return .badURL }
  public static var timedOut: URLError.Code { return .timedOut }
  public static var unsupportedURL: URLError.Code { return .unsupportedURL }
  public static var cannotFindHost: URLError.Code { return .cannotFindHost }
  public static var cannotConnectToHost: URLError.Code { return .cannotConnectToHost }
  public static var networkConnectionLost: URLError.Code { return .networkConnectionLost }
  public static var dnsLookupFailed: URLError.Code { return .dnsLookupFailed }
  public static var resourceUnavailable: URLError.Code { return .resourceUnavailable }
  public static var notConnectedToInternet: URLError.Code { return .notConnectedToInternet }
  public static var internationalRoamingOff: URLError.Code { return .internationalRoamingOff }
  public static var dataNotAllowed: URLError.Code { return .dataNotAllowed }
  public static var secureConnectionFailed: URLError.Code { return .secureConnectionFailed }
  public static var serverCertificateHasBadDate: URLError.Code { return .serverCertificateHasBadDate }
  public static var serverCertificateUntrusted: URLError.Code { return .serverCertificateUntrusted }
  public static var serverCertificateHasUnknownRoot: URLError.Code { return .serverCertificateHasUnknownRoot }
  public static var serverCertificateNotYetValid: URLError.Code { return .serverCertificateNotYetValid }
  public static var clientCertificateRejected: URLError.Code { return .clientCertificateRejected }
  public static var clientCertificateRequired: URLError.Code { return .clientCertificateRequired }
}

// MARK: - APP-ITERM2-SWIFT-FOUNDATION-1: URL/UUID/Locale/IndexPath Bridging & String File/CString

private func _eden_cs_make_nsurl(_ u: FoundationEssentials.URL) -> NSURL {
  typealias _URLWithStringFn = @convention(c) (AnyObject, Selector, AnyObject) -> Unmanaged<NSURL>?
  typealias _AllocFn = @convention(c) (AnyObject, Selector) -> Unmanaged<AnyObject>?
  typealias _InitFn = @convention(c) (AnyObject, Selector) -> Unmanaged<NSURL>?
  if let cls = objc_getClass("NSURL") as AnyObject?,
     let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
    let fn = unsafeBitCast(sym, to: _URLWithStringFn.self)
    let absStr = u.absoluteString
    if absStr.hasPrefix("file:") {
      let p = _eden_cs_make_nsstring(u.path)
      if let res = fn(cls, sel_registerName("fileURLWithPath:"), p)?.takeUnretainedValue() {
        return Unmanaged.passRetained(res).takeRetainedValue()
      }
    }
    let abs = _eden_cs_make_nsstring(absStr)
    if let res = fn(cls, sel_registerName("URLWithString:"), abs)?.takeUnretainedValue() {
      return Unmanaged.passRetained(res).takeRetainedValue()
    }
    let p = _eden_cs_make_nsstring(u.path)
    if let res = fn(cls, sel_registerName("fileURLWithPath:"), p)?.takeUnretainedValue() {
      return Unmanaged.passRetained(res).takeRetainedValue()
    }
    let allocFn = unsafeBitCast(sym, to: _AllocFn.self)
    let initFn = unsafeBitCast(sym, to: _InitFn.self)
    if let raw = allocFn(cls, sel_registerName("alloc"))?.takeRetainedValue(),
       let empty = initFn(raw, sel_registerName("init"))?.takeRetainedValue() {
      return empty
    }
  }
  fatalError("Failed to create NSURL")
}

extension FoundationEssentials.URL : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return (objc_getClass("NSURL") as! AnyClass)
  }

  @_silgen_name("eden_url_bridge_to_objc_witness")
  public func _bridgeToObjectiveC() -> NSURL {
    return _eden_cs_make_nsurl(self)
  }

  @_silgen_name("eden_url_force_bridge_from_objc_witness")
  public static func _forceBridgeFromObjectiveC(_ x: NSURL, result: inout FoundationEssentials.URL?) {
    result = _eden_cs_url_from_nsurl(x)
  }

  @_silgen_name("eden_url_cond_bridge_from_objc_witness")
  public static func _conditionallyBridgeFromObjectiveC(_ x: NSURL, result: inout FoundationEssentials.URL?) -> Bool {
    result = _eden_cs_url_from_nsurl(x)
    return true
  }

  @_silgen_name("eden_url_uncond_bridge_from_objc_witness")
  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSURL?) -> FoundationEssentials.URL {
    return _eden_cs_url_from_nsurl(source)
  }
}

extension FoundationEssentials.UUID {
  @_silgen_name("$s10Foundation4UUIDV36_unconditionallyBridgeFromObjectiveCyACSo6NSUUIDCSgFZ")
  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSUUID?) -> FoundationEssentials.UUID {
    guard let ns = source else {
      return FoundationEssentials.UUID()
    }
    typealias _UUIDStrFn = @convention(c) (AnyObject, Selector) -> Unmanaged<NSString>?
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      let fn = unsafeBitCast(sym, to: _UUIDStrFn.self)
      if let nsStr = fn(ns, sel_registerName("UUIDString"))?.takeUnretainedValue() {
        let s = _eden_cs_read_nsstring(nsStr)
        if let u = FoundationEssentials.UUID(uuidString: s) {
          return u
        }
      }
    }
    return FoundationEssentials.UUID()
  }
}

extension FoundationEssentials.Locale {
  @_silgen_name("$s10Foundation6LocaleV36_unconditionallyBridgeFromObjectiveCyACSo8NSLocaleCSgFZ")
  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSLocale?) -> FoundationEssentials.Locale {
    guard let ns = source else {
      return FoundationEssentials.Locale(identifier: "")
    }
    typealias _LocIdFn = @convention(c) (AnyObject, Selector) -> Unmanaged<NSString>?
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      let fn = unsafeBitCast(sym, to: _LocIdFn.self)
      if let nsStr = fn(ns, sel_registerName("localeIdentifier"))?.takeUnretainedValue() {
        return FoundationEssentials.Locale(identifier: _eden_cs_read_nsstring(nsStr))
      }
    }
    return FoundationEssentials.Locale(identifier: "")
  }
}

extension FoundationEssentials.IndexPath {
  @_silgen_name("$s10Foundation9IndexPathV19_bridgeToObjectiveCSo07NSIndexC0CyF")
  public func _bridgeToObjectiveC() -> NSIndexPath {
    let indices = Array(self).map { UInt(bitPattern: $0) }
    typealias _CreateFn = @convention(c) (AnyObject, Selector, UnsafePointer<UInt>?, UInt) -> Unmanaged<NSIndexPath>?
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      let fn = unsafeBitCast(sym, to: _CreateFn.self)
      let res: Unmanaged<NSIndexPath>? = indices.withUnsafeBufferPointer { buf in
        fn(NSIndexPath.self, sel_registerName("indexPathWithIndexes:length:"), buf.baseAddress, UInt(buf.count))
      }
      if let obj = res?.takeUnretainedValue() {
        return obj
      }
    }
    return NSIndexPath()
  }

  @_silgen_name("$s10Foundation9IndexPathV36_unconditionallyBridgeFromObjectiveCyACSo07NSIndexC0CSgFZ")
  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSIndexPath?) -> FoundationEssentials.IndexPath {
    guard let ns = source else {
      return FoundationEssentials.IndexPath()
    }
    typealias _LenFn = @convention(c) (AnyObject, Selector) -> UInt
    typealias _IdxAtPosFn = @convention(c) (AnyObject, Selector, UInt) -> UInt
    guard let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") else {
      return FoundationEssentials.IndexPath()
    }
    let lenFn = unsafeBitCast(sym, to: _LenFn.self)
    let idxFn = unsafeBitCast(sym, to: _IdxAtPosFn.self)
    let count = Int(lenFn(ns, sel_registerName("length")))
    if count <= 0 {
      return FoundationEssentials.IndexPath()
    }
    var arr: [Int] = []
    arr.reserveCapacity(count)
    let idxSel = sel_registerName("indexAtPosition:")
    for i in 0..<count {
      arr.append(Int(bitPattern: idxFn(ns, idxSel, UInt(i))))
    }
    return FoundationEssentials.IndexPath(indexes: arr)
  }
}

// MARK: - APP-ITERM2-SWIFT-FOUNDATION-1 (Part 2): Core ObjC Bridging & String/Localization/NSLog

extension Double {
  @_silgen_name("$s12CoreGraphics7CGFloatV10FoundationE19_bridgeToObjectiveCSo8NSNumberCyF")
  public func _eden_cgfloat_bridgeToObjectiveC() -> NSNumber {
    return _eden_cs_nsnumber_from_double(self)
  }
}

extension AnyHashable {
  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSObject?) -> AnyHashable {
    guard let obj = source else {
      return AnyHashable(NSNull())
    }
    if let nsStr = obj as? NSString {
      return AnyHashable(_eden_cs_read_nsstring(nsStr))
    }
    return AnyHashable(obj)
  }
}

private func _eden_cs_nsnumber_exact_signed<T: FixedWidthInteger & SignedInteger>(_ x: NSNumber) -> T? {
  let t = x.objCType.pointee
  if t == 100 /* 'd' */ { return T(exactly: x.doubleValue) }
  if t == 102 /* 'f' */ { return T(exactly: x.floatValue) }
  if t == 81 /* 'Q' */ || t == 76 /* 'L' */ { return T(exactly: x.uint64Value) }
  return T(exactly: x.int64Value)
}

private func _eden_cs_nsnumber_exact_unsigned<T: FixedWidthInteger & UnsignedInteger>(_ x: NSNumber) -> T? {
  let t = x.objCType.pointee
  if t == 100 /* 'd' */ { return T(exactly: x.doubleValue) }
  if t == 102 /* 'f' */ { return T(exactly: x.floatValue) }
  if t == 81 /* 'Q' */ || t == 76 /* 'L' */ { return T(exactly: x.uint64Value) }
  return T(exactly: x.int64Value)
}

private func _eden_cs_nsnumber_exact_double(_ x: NSNumber) -> Double? {
  let t = x.objCType.pointee
  if t == 100 /* 'd' */ { return x.doubleValue }
  if t == 102 /* 'f' */ { return Double(x.floatValue) }
  if t == 81 /* 'Q' */ || t == 76 /* 'L' */ { return Double(exactly: x.uint64Value) }
  return Double(exactly: x.int64Value)
}

private func _eden_cs_nsnumber_exact_float(_ x: NSNumber) -> Float? {
  let t = x.objCType.pointee
  if t == 102 /* 'f' */ { return x.floatValue }
  if t == 100 /* 'd' */ {
    let d = x.doubleValue
    if d.isNaN { return Float.nan }
    if d.isInfinite { return d.sign == .minus ? -Float.infinity : Float.infinity }
    return Float(exactly: d)
  }
  if t == 81 /* 'Q' */ || t == 76 /* 'L' */ { return Float(exactly: x.uint64Value) }
  return Float(exactly: x.int64Value)
}

private func _eden_cs_nsnumber_exact_bool(_ x: NSNumber) -> Bool? {
  let t = x.objCType.pointee
  if t == 100 /* 'd' */ {
    let d = x.doubleValue
    if d == 0.0 { return false }
    if d == 1.0 { return true }
    return nil
  }
  if t == 102 /* 'f' */ {
    let f = x.floatValue
    if f == 0.0 { return false }
    if f == 1.0 { return true }
    return nil
  }
  if t == 81 /* 'Q' */ || t == 76 /* 'L' */ {
    let u = x.uint64Value
    if u == 0 { return false }
    if u == 1 { return true }
    return nil
  }
  let v = x.int64Value
  if v == 0 { return false }
  if v == 1 { return true }
  return nil
}

extension Int {
  public init?(exactly number: __shared NSNumber) {
    guard let v: Int = _eden_cs_nsnumber_exact_signed(number) else {
      return nil
    }
    self = v
  }
}

extension UInt8 {
  public init(truncating number: __shared NSNumber) {
    self = number.uint8Value
  }
}

private func _eden_cs_bridge_objc_element<T>(_ obj: AnyObject) -> T? {
  if let direct = obj as? T {
    return direct
  }
  if let nsStr = obj as? NSString, let s = _eden_cs_read_nsstring(nsStr) as? T {
    return s
  }
  if let nsNum = obj as? NSNumber {
    if T.self == Int.self, let v: Int = _eden_cs_nsnumber_exact_signed(nsNum), let r = v as? T { return r }
    if T.self == UInt.self, let v: UInt = _eden_cs_nsnumber_exact_unsigned(nsNum), let r = v as? T { return r }
    if T.self == Bool.self, let v = _eden_cs_nsnumber_exact_bool(nsNum), let r = v as? T { return r }
    if T.self == Double.self, let v = _eden_cs_nsnumber_exact_double(nsNum), let r = v as? T { return r }
    if T.self == Float.self, let v = _eden_cs_nsnumber_exact_float(nsNum), let r = v as? T { return r }
    if T.self == Int64.self, let v: Int64 = _eden_cs_nsnumber_exact_signed(nsNum), let r = v as? T { return r }
    if T.self == UInt64.self, let v: UInt64 = _eden_cs_nsnumber_exact_unsigned(nsNum), let r = v as? T { return r }
    if T.self == Int32.self, let v: Int32 = _eden_cs_nsnumber_exact_signed(nsNum), let r = v as? T { return r }
    if T.self == UInt32.self, let v: UInt32 = _eden_cs_nsnumber_exact_unsigned(nsNum), let r = v as? T { return r }
    if T.self == Int16.self, let v: Int16 = _eden_cs_nsnumber_exact_signed(nsNum), let r = v as? T { return r }
    if T.self == UInt16.self, let v: UInt16 = _eden_cs_nsnumber_exact_unsigned(nsNum), let r = v as? T { return r }
    if T.self == Int8.self, let v: Int8 = _eden_cs_nsnumber_exact_signed(nsNum), let r = v as? T { return r }
    if T.self == UInt8.self, let v: UInt8 = _eden_cs_nsnumber_exact_unsigned(nsNum), let r = v as? T { return r }
  }
  if T.self == AnyHashable.self, let nsObj = obj as? NSObject {
    return AnyHashable._unconditionallyBridgeFromObjectiveC(nsObj) as? T
  }
  return nil
}

extension Array {
  public static func _forceBridgeFromObjectiveC(_ x: NSArray, result: inout [Element]?) {
    let count = _eden_cs_nsarray_count(x)
    var out: [Element] = []
    out.reserveCapacity(count)
    for i in 0..<count {
      guard let obj = _eden_cs_nsarray_object_at(x, i) else {
        continue
      }
      if let elem: Element = _eden_cs_bridge_objc_element(obj) {
        out.append(elem)
      } else {
        out.append(obj as! Element)
      }
    }
    result = out
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSArray, result: inout [Element]?) -> Bool {
    let count = _eden_cs_nsarray_count(x)
    var out: [Element] = []
    out.reserveCapacity(count)
    for i in 0..<count {
      guard let obj = _eden_cs_nsarray_object_at(x, i) else {
        result = nil
        return false
      }
      guard let elem: Element = _eden_cs_bridge_objc_element(obj) else {
        result = nil
        return false
      }
      out.append(elem)
    }
    result = out
    return true
  }
}

extension Dictionary {
  public static func _forceBridgeFromObjectiveC(_ x: NSDictionary, result: inout [Key : Value]?) {
    guard let keysArr = _eden_cs_nsdict_all_keys(x) else {
      result = [:]
      return
    }
    let count = _eden_cs_nsarray_count(keysArr)
    var dict: [Key : Value] = [:]
    dict.reserveCapacity(count)
    for i in 0..<count {
      guard let kObj = _eden_cs_nsarray_object_at(keysArr, i),
            let vObj = _eden_cs_nsdict_object_for_key(x, kObj) else {
        continue
      }
      let k: Key = _eden_cs_bridge_objc_element(kObj) ?? (kObj as! Key)
      let v: Value = _eden_cs_bridge_objc_element(vObj) ?? (vObj as! Value)
      dict[k] = v
    }
    result = dict
  }
}

extension Set {
  public static func _forceBridgeFromObjectiveC(_ x: NSSet, result: inout Set<Element>?) {
    typealias _AllObjsFn = @convention(c) (AnyObject, Selector) -> Unmanaged<NSArray>?
    guard let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") else {
      result = Set<Element>()
      return
    }
    let fn = unsafeBitCast(sym, to: _AllObjsFn.self)
    guard let arr = fn(x, sel_registerName("allObjects"))?.takeUnretainedValue() else {
      result = Set<Element>()
      return
    }
    let count = _eden_cs_nsarray_count(arr)
    var out = Set<Element>()
    out.reserveCapacity(count)
    for i in 0..<count {
      guard let obj = _eden_cs_nsarray_object_at(arr, i) else { continue }
      let elem: Element = _eden_cs_bridge_objc_element(obj) ?? (obj as! Element)
      out.insert(elem)
    }
    result = out
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSSet?) -> Set<Element> {
    guard let x = source else {
      return Set<Element>()
    }
    var result: Set<Element>? = nil
    _forceBridgeFromObjectiveC(x, result: &result)
    return result ?? Set<Element>()
  }
}

public func NSLocalizedString(
  _ key: String,
  tableName: String? = nil,
  bundle: Bundle = Bundle.main,
  value: String = "",
  comment: String
) -> String {
  _ = comment
  let nsKey = _eden_cs_make_nsstring(key)
  let nsVal = _eden_cs_make_nsstring(value)
  let nsTable: AnyObject? = tableName.map { _eden_cs_make_nsstring($0) }
  typealias _LocFn = @convention(c) (AnyObject, Selector, AnyObject, AnyObject?, AnyObject?) -> Unmanaged<NSString>?
  if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
    let fn = unsafeBitCast(sym, to: _LocFn.self)
    if let res = fn(bundle, sel_registerName("localizedStringForKey:value:table:"), nsKey, nsVal, nsTable)?.takeUnretainedValue() {
      return _eden_cs_read_nsstring(res)
    }
  }
  return value.isEmpty ? key : value
}

@_silgen_name("NSLogv")
private func _eden_cs_nslogv(_ format: AnyObject, _ args: CVaListPointer)

public func NSLog(_ format: String, _ args: CVarArg...) {
  let nsFmt = _eden_cs_make_nsstring(format)
  withVaList(args) { va in
    _eden_cs_nslogv(nsFmt, va)
  }
}




