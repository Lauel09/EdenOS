// SPDX-License-Identifier: MPL-2.0
// Dual-arch Foundation ObjC-bridging overlay extensions for EdenOS (P7-T17c).
// Compiled with -module-name Foundation -enable-library-evolution -import-underlying-module.

@_exported import Foundation

@_silgen_name("eden_nsstring_from_utf8")
private func _eden_nsstring_from_utf8(_ utf8: UnsafePointer<UInt8>, _ len: Int) -> AnyObject

@_silgen_name("eden_nsstring_utf8_bytes")
private func _eden_nsstring_utf8_bytes(_ str: AnyObject, _ outLen: UnsafeMutablePointer<Int>) -> UnsafePointer<CChar>

@_silgen_name("eden_nsnotification_create")
private func _eden_nsnotification_create(_ name: Notification.Name, _ object: AnyObject?, _ userInfo: AnyObject?) -> NSNotification

@_silgen_name("eden_nsnotification_name")
private func _eden_nsnotification_name(_ notif: AnyObject?) -> Notification.Name

@_silgen_name("eden_nsnotification_object")
private func _eden_nsnotification_object(_ notif: AnyObject) -> AnyObject?

@_silgen_name("eden_nsnotification_user_info")
private func _eden_nsnotification_user_info(_ notif: AnyObject) -> AnyObject?

@_silgen_name("eden_nsarray_count")
private func _eden_nsarray_count(_ arr: AnyObject) -> Int

@_silgen_name("eden_nsarray_object_at")
private func _eden_nsarray_object_at(_ arr: AnyObject, _ idx: Int) -> AnyObject?

@_silgen_name("eden_nsarray_create")
private func _eden_nsarray_create(_ objects: UnsafePointer<AnyObject>?, _ count: Int) -> NSArray

@_silgen_name("eden_nsdict_all_keys")
private func _eden_nsdict_all_keys(_ dict: AnyObject) -> AnyObject?

@_silgen_name("eden_nsdict_object_for_key")
private func _eden_nsdict_object_for_key(_ dict: AnyObject, _ key: AnyObject) -> AnyObject?

@_silgen_name("eden_nsdict_create")
private func _eden_nsdict_create(_ keys: UnsafePointer<AnyObject>?, _ values: UnsafePointer<AnyObject>?, _ count: Int) -> NSDictionary

@_silgen_name("eden_nsnumber_from_long_long")
private func _eden_nsnumber_from_long_long(_ v: Int64) -> NSNumber

@_silgen_name("eden_nsnumber_from_unsigned_long_long")
private func _eden_nsnumber_from_unsigned_long_long(_ v: UInt64) -> NSNumber

@_silgen_name("eden_nsnumber_from_double")
private func _eden_nsnumber_from_double(_ v: Double) -> NSNumber

@_silgen_name("eden_nsnumber_from_float")
private func _eden_nsnumber_from_float(_ v: Float) -> NSNumber

@_silgen_name("eden_nsnumber_from_bool")
private func _eden_nsnumber_from_bool(_ v: Int32) -> NSNumber

@_silgen_name("eden_nsnull")
private func _eden_nsnull() -> AnyObject

@_silgen_name("eden_nspredicate_with_format_valist")
private func _eden_nspredicate_with_format_valist(_ fmt: AnyObject, _ args: CVaListPointer) -> NSPredicate

@_silgen_name("eden_objc_autorelease_borrowed")
private func _eden_objc_autorelease_borrowed(_ obj: AnyObject)

private func _eden_make_nsstring(_ s: String) -> AnyObject {
  let bytes = Array(s.utf8)
  if bytes.isEmpty {
    var zero: UInt8 = 0
    return _eden_nsstring_from_utf8(&zero, 0)
  }
  return bytes.withUnsafeBufferPointer { buf in
    _eden_nsstring_from_utf8(buf.baseAddress!, buf.count)
  }
}

private func _eden_read_nsstring(_ obj: AnyObject) -> String {
  var len = 0
  let cstr = _eden_nsstring_utf8_bytes(obj, &len)
  return String(cString: cstr)
}

private func _eden_bridge_any_to_objc(_ value: Any) -> AnyObject {
  if let s = value as? String {
    return _eden_make_nsstring(s)
  }
  if let i = value as? Int {
    return _eden_nsnumber_from_long_long(Int64(i))
  }
  if let u = value as? UInt {
    return _eden_nsnumber_from_unsigned_long_long(UInt64(u))
  }
  if let b = value as? Bool {
    return _eden_nsnumber_from_bool(b ? 1 : 0)
  }
  if let d = value as? Double {
    return _eden_nsnumber_from_double(d)
  }
  if let f = value as? Float {
    return _eden_nsnumber_from_float(f)
  }
  if let i64 = value as? Int64 {
    return _eden_nsnumber_from_long_long(i64)
  }
  if let u64 = value as? UInt64 {
    return _eden_nsnumber_from_unsigned_long_long(u64)
  }
  if let i32 = value as? Int32 {
    return _eden_nsnumber_from_long_long(Int64(i32))
  }
  if let u32 = value as? UInt32 {
    return _eden_nsnumber_from_unsigned_long_long(UInt64(u32))
  }
  if let arr = value as? [Any] {
    return arr._bridgeToObjectiveC()
  }
  if let dict = value as? [AnyHashable: Any] {
    return dict._bridgeToObjectiveC()
  }
  return value as AnyObject
}

// MARK: - Notification <-> NSNotification

public struct Notification : Equatable, Hashable, CustomStringConvertible, CustomDebugStringConvertible {
  public typealias ReferenceType = NSNotification
  public typealias Name = NSNotification.Name

  public var name: Notification.Name
  public var object: Any?
  public var userInfo: [AnyHashable : Any]?

  public init(name: Notification.Name, object: Any? = nil, userInfo: [AnyHashable : Any]? = nil) {
    self.name = name
    self.object = object
    self.userInfo = userInfo
  }

  public static func == (lhs: Notification, rhs: Notification) -> Bool {
    if lhs.name.rawValue != rhs.name.rawValue { return false }
    if (lhs.object == nil) != (rhs.object == nil) { return false }
    if let lo = lhs.object as? NSObject, let ro = rhs.object as? NSObject {
      if !lo.isEqual(ro) { return false }
    }
    if (lhs.userInfo == nil) != (rhs.userInfo == nil) { return false }
    if let lu = lhs.userInfo, let ru = rhs.userInfo {
      if lu.count != ru.count { return false }
    }
    return true
  }

  public func hash(into hasher: inout Hasher) {
    hasher.combine(name.rawValue)
  }

  public var description: String {
    return "name = \(name.rawValue), object = \(String(describing: object)), userInfo = \(String(describing: userInfo))"
  }

  public var debugDescription: String {
    return description
  }
}

extension Notification : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSNotification.self
  }

  public func _bridgeToObjectiveC() -> NSNotification {
    let nsObj: AnyObject? = object.map { _eden_bridge_any_to_objc($0) }
    let nsUserInfo: AnyObject? = userInfo.map { $0._bridgeToObjectiveC() }
    return _eden_nsnotification_create(name, nsObj, nsUserInfo)
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSNotification, result: inout Notification?) {
    result = _unconditionallyBridgeFromObjectiveC(x)
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSNotification, result: inout Notification?) -> Bool {
    result = _unconditionallyBridgeFromObjectiveC(x)
    return true
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSNotification?) -> Notification {
    guard let n = source else {
      return Notification(name: _eden_nsnotification_name(nil))
    }
    let notifName = _eden_nsnotification_name(n)
    let obj: Any? = _eden_nsnotification_object(n)
    var info: [AnyHashable: Any]? = nil
    if let ui = _eden_nsnotification_user_info(n), let keysArr = _eden_nsdict_all_keys(ui) {
      let count = _eden_nsarray_count(keysArr)
      var dict: [AnyHashable: Any] = [:]
      dict.reserveCapacity(count)
      for i in 0..<count {
        guard let kObj = _eden_nsarray_object_at(keysArr, i),
              let vObj = _eden_nsdict_object_for_key(ui, kObj) else { continue }
        if let nsStr = kObj as? NSString {
          let k = _eden_read_nsstring(nsStr)
          dict[AnyHashable(k)] = vObj
        } else if let kObjNS = kObj as? NSObject {
          dict[AnyHashable(kObjNS)] = vObj
        }
      }
      info = dict
    }
    return Notification(name: notifName, object: obj, userInfo: info)
  }
}

// MARK: - Array / Dictionary / Numeric -> Objective-C Bridging

extension Array {
  public func _bridgeToObjectiveC() -> NSArray {
    if self.isEmpty {
      return _eden_nsarray_create(nil, 0)
    }
    var objs: [AnyObject] = []
    objs.reserveCapacity(self.count)
    for elem in self {
      objs.append(_eden_bridge_any_to_objc(elem))
    }
    return objs.withUnsafeBufferPointer { buf in
      _eden_nsarray_create(buf.baseAddress, buf.count)
    }
  }
}

extension Dictionary {
  public func _bridgeToObjectiveC() -> NSDictionary {
    if self.isEmpty {
      return _eden_nsdict_create(nil, nil, 0)
    }
    var keys: [AnyObject] = []
    var vals: [AnyObject] = []
    keys.reserveCapacity(self.count)
    vals.reserveCapacity(self.count)
    for (k, v) in self {
      keys.append(_eden_bridge_any_to_objc(k))
      vals.append(_eden_bridge_any_to_objc(v))
    }
    return keys.withUnsafeBufferPointer { kbuf in
      vals.withUnsafeBufferPointer { vbuf in
        _eden_nsdict_create(kbuf.baseAddress, vbuf.baseAddress, kbuf.count)
      }
    }
  }
}

@_silgen_name("eden_is_nsnumber")
private func _eden_is_nsnumber(_ obj: AnyObject) -> Int32

@_silgen_name("eden_is_nsstring")
private func _eden_is_nsstring(_ obj: AnyObject) -> Int32

@_silgen_name("eden_nsnumber_to_long_long")
private func _eden_nsnumber_to_long_long(_ num: AnyObject) -> Int64

extension String : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSString.self
  }

  @_silgen_name("eden_string_bridge_to_objc")
  public func _bridgeToObjectiveC() -> NSString {
    return _eden_make_nsstring(self) as! NSString
  }

  @_silgen_name("eden_string_force_bridge_from_objc")
  public static func _forceBridgeFromObjectiveC(_ x: NSString, result: inout String?) {
    result = _eden_read_nsstring(x)
  }

  @_silgen_name("eden_string_cond_bridge_from_objc")
  public static func _conditionallyBridgeFromObjectiveC(_ x: NSString, result: inout String?) -> Bool {
    if _eden_is_nsstring(x) != 0 {
      result = _eden_read_nsstring(x)
      return true
    }
    return false
  }

  @_silgen_name("eden_string_uncond_bridge_from_objc")
  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSString?) -> String {
    guard let x = source else { return "" }
    return _eden_read_nsstring(x)
  }
}

private func _eden_nsnumber_exact_signed<T: FixedWidthInteger & SignedInteger>(_ x: NSNumber) -> T? {
  let t = x.objCType.pointee
  if t == 100 /* 'd' */ {
    return T(exactly: x.doubleValue)
  }
  if t == 102 /* 'f' */ {
    return T(exactly: x.floatValue)
  }
  if t == 81 /* 'Q' */ || t == 76 /* 'L' */ {
    return T(exactly: x.uint64Value)
  }
  return T(exactly: x.int64Value)
}

private func _eden_nsnumber_exact_unsigned<T: FixedWidthInteger & UnsignedInteger>(_ x: NSNumber) -> T? {
  let t = x.objCType.pointee
  if t == 100 /* 'd' */ {
    return T(exactly: x.doubleValue)
  }
  if t == 102 /* 'f' */ {
    return T(exactly: x.floatValue)
  }
  if t == 81 /* 'Q' */ || t == 76 /* 'L' */ {
    return T(exactly: x.uint64Value)
  }
  return T(exactly: x.int64Value)
}

private func _eden_nsnumber_exact_double(_ x: NSNumber) -> Double? {
  let t = x.objCType.pointee
  if t == 100 /* 'd' */ {
    return x.doubleValue
  }
  if t == 102 /* 'f' */ {
    return Double(x.floatValue)
  }
  if t == 81 /* 'Q' */ || t == 76 /* 'L' */ {
    return Double(exactly: x.uint64Value)
  }
  return Double(exactly: x.int64Value)
}

private func _eden_nsnumber_exact_float(_ x: NSNumber) -> Float? {
  let t = x.objCType.pointee
  if t == 102 /* 'f' */ {
    return x.floatValue
  }
  if t == 100 /* 'd' */ {
    let d = x.doubleValue
    if d.isNaN { return Float.nan }
    if d.isInfinite { return d.sign == .minus ? -Float.infinity : Float.infinity }
    return Float(exactly: d)
  }
  if t == 81 /* 'Q' */ || t == 76 /* 'L' */ {
    return Float(exactly: x.uint64Value)
  }
  return Float(exactly: x.int64Value)
}

private func _eden_nsnumber_exact_bool(_ x: NSNumber) -> Bool? {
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

extension Int : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSNumber.self
  }

  public func _bridgeToObjectiveC() -> NSNumber {
    return _eden_nsnumber_from_long_long(Int64(self))
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSNumber, result: inout Int?) {
    result = Int(truncatingIfNeeded: _eden_nsnumber_to_long_long(x))
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSNumber, result: inout Int?) -> Bool {
    if _eden_is_nsnumber(x) != 0, let v: Int = _eden_nsnumber_exact_signed(x) {
      result = v
      return true
    }
    return false
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSNumber?) -> Int {
    guard let x = source else { return 0 }
    return Int(truncatingIfNeeded: _eden_nsnumber_to_long_long(x))
  }
}

extension UInt : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSNumber.self
  }

  public func _bridgeToObjectiveC() -> NSNumber {
    return _eden_nsnumber_from_unsigned_long_long(UInt64(self))
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSNumber, result: inout UInt?) {
    result = UInt(truncatingIfNeeded: x.uint64Value)
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSNumber, result: inout UInt?) -> Bool {
    if _eden_is_nsnumber(x) != 0, let v: UInt = _eden_nsnumber_exact_unsigned(x) {
      result = v
      return true
    }
    return false
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSNumber?) -> UInt {
    guard let x = source else { return 0 }
    return UInt(truncatingIfNeeded: x.uint64Value)
  }
}

extension Bool : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSNumber.self
  }

  public func _bridgeToObjectiveC() -> NSNumber {
    return _eden_nsnumber_from_bool(self ? 1 : 0)
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSNumber, result: inout Bool?) {
    result = x.boolValue
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSNumber, result: inout Bool?) -> Bool {
    if _eden_is_nsnumber(x) != 0, let v = _eden_nsnumber_exact_bool(x) {
      result = v
      return true
    }
    return false
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSNumber?) -> Bool {
    guard let x = source else { return false }
    return x.boolValue
  }
}

extension Double : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSNumber.self
  }

  public func _bridgeToObjectiveC() -> NSNumber {
    return _eden_nsnumber_from_double(self)
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSNumber, result: inout Double?) {
    result = x.doubleValue
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSNumber, result: inout Double?) -> Bool {
    if _eden_is_nsnumber(x) != 0, let v = _eden_nsnumber_exact_double(x) {
      result = v
      return true
    }
    return false
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSNumber?) -> Double {
    guard let x = source else { return 0.0 }
    return x.doubleValue
  }
}

extension Float : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSNumber.self
  }

  public func _bridgeToObjectiveC() -> NSNumber {
    return _eden_nsnumber_from_float(self)
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSNumber, result: inout Float?) {
    result = x.floatValue
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSNumber, result: inout Float?) -> Bool {
    if _eden_is_nsnumber(x) != 0, let v = _eden_nsnumber_exact_float(x) {
      result = v
      return true
    }
    return false
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSNumber?) -> Float {
    guard let x = source else { return 0.0 }
    return x.floatValue
  }
}

extension Int64 : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSNumber.self
  }

  public func _bridgeToObjectiveC() -> NSNumber {
    return _eden_nsnumber_from_long_long(self)
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSNumber, result: inout Int64?) {
    result = x.int64Value
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSNumber, result: inout Int64?) -> Bool {
    if _eden_is_nsnumber(x) != 0, let v: Int64 = _eden_nsnumber_exact_signed(x) {
      result = v
      return true
    }
    return false
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSNumber?) -> Int64 {
    guard let x = source else { return 0 }
    return x.int64Value
  }
}

extension UInt64 : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSNumber.self
  }

  public func _bridgeToObjectiveC() -> NSNumber {
    return _eden_nsnumber_from_unsigned_long_long(self)
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSNumber, result: inout UInt64?) {
    result = x.uint64Value
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSNumber, result: inout UInt64?) -> Bool {
    if _eden_is_nsnumber(x) != 0, let v: UInt64 = _eden_nsnumber_exact_unsigned(x) {
      result = v
      return true
    }
    return false
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSNumber?) -> UInt64 {
    guard let x = source else { return 0 }
    return x.uint64Value
  }
}

extension Int32 : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSNumber.self
  }

  public func _bridgeToObjectiveC() -> NSNumber {
    return _eden_nsnumber_from_long_long(Int64(self))
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSNumber, result: inout Int32?) {
    result = x.int32Value
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSNumber, result: inout Int32?) -> Bool {
    if _eden_is_nsnumber(x) != 0, let v: Int32 = _eden_nsnumber_exact_signed(x) {
      result = v
      return true
    }
    return false
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSNumber?) -> Int32 {
    guard let x = source else { return 0 }
    return x.int32Value
  }
}

extension UInt32 : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSNumber.self
  }

  public func _bridgeToObjectiveC() -> NSNumber {
    return _eden_nsnumber_from_unsigned_long_long(UInt64(self))
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSNumber, result: inout UInt32?) {
    result = x.uint32Value
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSNumber, result: inout UInt32?) -> Bool {
    if _eden_is_nsnumber(x) != 0, let v: UInt32 = _eden_nsnumber_exact_unsigned(x) {
      result = v
      return true
    }
    return false
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSNumber?) -> UInt32 {
    guard let x = source else { return 0 }
    return x.uint32Value
  }
}

extension Int16 : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSNumber.self
  }

  public func _bridgeToObjectiveC() -> NSNumber {
    return _eden_nsnumber_from_long_long(Int64(self))
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSNumber, result: inout Int16?) {
    result = x.int16Value
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSNumber, result: inout Int16?) -> Bool {
    if _eden_is_nsnumber(x) != 0, let v: Int16 = _eden_nsnumber_exact_signed(x) {
      result = v
      return true
    }
    return false
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSNumber?) -> Int16 {
    guard let x = source else { return 0 }
    return x.int16Value
  }
}

extension UInt16 : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSNumber.self
  }

  public func _bridgeToObjectiveC() -> NSNumber {
    return _eden_nsnumber_from_unsigned_long_long(UInt64(self))
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSNumber, result: inout UInt16?) {
    result = x.uint16Value
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSNumber, result: inout UInt16?) -> Bool {
    if _eden_is_nsnumber(x) != 0, let v: UInt16 = _eden_nsnumber_exact_unsigned(x) {
      result = v
      return true
    }
    return false
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSNumber?) -> UInt16 {
    guard let x = source else { return 0 }
    return x.uint16Value
  }
}

extension Int8 : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSNumber.self
  }

  public func _bridgeToObjectiveC() -> NSNumber {
    return _eden_nsnumber_from_long_long(Int64(self))
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSNumber, result: inout Int8?) {
    result = x.int8Value
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSNumber, result: inout Int8?) -> Bool {
    if _eden_is_nsnumber(x) != 0, let v: Int8 = _eden_nsnumber_exact_signed(x) {
      result = v
      return true
    }
    return false
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSNumber?) -> Int8 {
    guard let x = source else { return 0 }
    return x.int8Value
  }
}

extension UInt8 : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSNumber.self
  }

  public func _bridgeToObjectiveC() -> NSNumber {
    return _eden_nsnumber_from_unsigned_long_long(UInt64(self))
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSNumber, result: inout UInt8?) {
    result = x.uint8Value
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSNumber, result: inout UInt8?) -> Bool {
    if _eden_is_nsnumber(x) != 0, let v: UInt8 = _eden_nsnumber_exact_unsigned(x) {
      result = v
      return true
    }
    return false
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSNumber?) -> UInt8 {
    guard let x = source else { return 0 }
    return x.uint8Value
  }
}

// MARK: - NSNumber literal initializers

extension NSNumber {
  @_silgen_name("$sSo8NSNumberC10FoundationE14booleanLiteralABSb_tcfC")
  public static func _eden_init_booleanLiteral(_ value: Bool) -> NSNumber {
    return _eden_nsnumber_from_bool(value ? 1 : 0)
  }

  @_silgen_name("$sSo8NSNumberC10FoundationE14integerLiteralABSi_tcfC")
  public static func _eden_init_integerLiteral(_ value: Int) -> NSNumber {
    return _eden_nsnumber_from_long_long(Int64(value))
  }

  @_silgen_name("$sSo8NSNumberC10FoundationE12floatLiteralABSd_tcfC")
  public static func _eden_init_floatLiteral(_ value: Double) -> NSNumber {
    return _eden_nsnumber_from_double(value)
  }
}

// MARK: - String: CVarArg + StringProtocol.localizedCaseInsensitiveContains

extension String : CVarArg {
  public var _cVarArgEncoding: [Int] {
    let ns = _eden_make_nsstring(self)
    _eden_objc_autorelease_borrowed(ns)
    return _encodeBitsAsWords(ns)
  }
}

extension StringProtocol {
  public func localizedCaseInsensitiveContains<T : StringProtocol>(_ other: T) -> Bool {
    if other.isEmpty { return false }
    let hay = self.lowercased()
    let needle = other.lowercased()
    return hay.contains(needle)
  }
}

// MARK: - NSPredicate(format:_:)

extension NSPredicate {
  @_silgen_name("$sSo11NSPredicateC10FoundationE6format_ABSSh_s7CVarArg_pdtcfC")
  public static func _eden_init_format(_ predicateFormat: __shared String, _ args: CVarArg...) -> NSPredicate {
    let nsFmt = _eden_make_nsstring(predicateFormat)
    return withVaList(args) { va in
      _eden_nspredicate_with_format_valist(nsFmt, va)
    }
  }
}

// MARK: - NSArray(arrayLiteral:) / NSDictionary(dictionaryLiteral:)

extension NSArray {
  @_silgen_name("$sSo7NSArrayC10FoundationE12arrayLiteralABypd_tcfC")
  public static func _eden_init_arrayLiteral(_ elements: Any...) -> NSArray {
    return elements._bridgeToObjectiveC()
  }
}

extension NSDictionary {
  @_silgen_name("$sSo12NSDictionaryC10FoundationE17dictionaryLiteralAByp_yptd_tcfC")
  public static func _eden_init_dictionaryLiteral(_ elements: (Any, Any)...) -> NSDictionary {
    if elements.isEmpty {
      return _eden_nsdict_create(nil, nil, 0)
    }
    var keys: [AnyObject] = []
    var vals: [AnyObject] = []
    keys.reserveCapacity(elements.count)
    vals.reserveCapacity(elements.count)
    for (k, v) in elements {
      keys.append(_eden_bridge_any_to_objc(k))
      vals.append(_eden_bridge_any_to_objc(v))
    }
    return keys.withUnsafeBufferPointer { kbuf in
      vals.withUnsafeBufferPointer { vbuf in
        _eden_nsdict_create(kbuf.baseAddress, vbuf.baseAddress, kbuf.count)
      }
    }
  }
}

// MARK: - NSError / CFError : Error conformance (required by swift_getErrorValue)

@_silgen_name("eden_p7_nserror_domain")
private func _eden_nserror_domain(_ obj: AnyObject) -> AnyObject?

@_silgen_name("eden_p7_nserror_code")
private func _eden_nserror_code(_ obj: AnyObject) -> Int

extension NSError : Error {
  public var _domain: String {
    if let d = _eden_nserror_domain(self) {
      return _eden_read_nsstring(d)
    }
    return ""
  }
  public var _code: Int { return _eden_nserror_code(self) }
}

extension CFError : Error {
  public var _domain: String {
    if let d = _eden_nserror_domain(self) {
      return _eden_read_nsstring(d)
    }
    return ""
  }
  public var _code: Int { return _eden_nserror_code(self) }
}
