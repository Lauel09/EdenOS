// SPDX-License-Identifier: MPL-2.0
// Dual-arch Foundation ObjC-bridging overlay extensions for EdenOS (P7-T17c).
// Compiled with -module-name Foundation -enable-library-evolution -import-underlying-module.

@_exported import Foundation
import Darwin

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
  if let cg = value as? CGFloat {
    return _eden_nsnumber_from_double(Double(cg))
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

private func _eden_bridge_objc_element<T>(_ obj: AnyObject) -> T? {
  if T.self == AnyHashable.self {
    if _eden_is_nsstring(obj) != 0 {
      return AnyHashable(_eden_read_nsstring(obj)) as? T
    }
    if let nsObj = obj as? NSObject {
      return AnyHashable(nsObj) as? T
    }
  }
  if let direct = obj as? T {
    return direct
  }
  if _eden_is_nsstring(obj) != 0, let s = _eden_read_nsstring(obj) as? T {
    return s
  }
  if let nsNum = obj as? NSNumber {
    if T.self == Int.self, let v: Int = _eden_nsnumber_exact_signed(nsNum), let r = v as? T { return r }
    if T.self == UInt.self, let v: UInt = _eden_nsnumber_exact_unsigned(nsNum), let r = v as? T { return r }
    if T.self == Bool.self, let v = _eden_nsnumber_exact_bool(nsNum), let r = v as? T { return r }
    if T.self == CGFloat.self, let v = _eden_nsnumber_exact_double(nsNum), let r = CGFloat(v) as? T { return r }
    if T.self == Double.self, let v = _eden_nsnumber_exact_double(nsNum), let r = v as? T { return r }
    if T.self == Float.self, let v = _eden_nsnumber_exact_float(nsNum), let r = v as? T { return r }
    if T.self == Int64.self, let v: Int64 = _eden_nsnumber_exact_signed(nsNum), let r = v as? T { return r }
    if T.self == UInt64.self, let v: UInt64 = _eden_nsnumber_exact_unsigned(nsNum), let r = v as? T { return r }
    if T.self == Int32.self, let v: Int32 = _eden_nsnumber_exact_signed(nsNum), let r = v as? T { return r }
    if T.self == UInt32.self, let v: UInt32 = _eden_nsnumber_exact_unsigned(nsNum), let r = v as? T { return r }
    if T.self == Int16.self, let v: Int16 = _eden_nsnumber_exact_signed(nsNum), let r = v as? T { return r }
    if T.self == UInt16.self, let v: UInt16 = _eden_nsnumber_exact_unsigned(nsNum), let r = v as? T { return r }
    if T.self == Int8.self, let v: Int8 = _eden_nsnumber_exact_signed(nsNum), let r = v as? T { return r }
    if T.self == UInt8.self, let v: UInt8 = _eden_nsnumber_exact_unsigned(nsNum), let r = v as? T { return r }
  }
  return nil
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
        if _eden_is_nsstring(kObj) != 0 {
          let k = _eden_read_nsstring(kObj)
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

extension Array : _ObjectiveCBridgeable {
  public typealias _ObjectiveCType = NSArray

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

  public static func _forceBridgeFromObjectiveC(_ x: NSArray, result: inout [Element]?) {
    let count = _eden_nsarray_count(x)
    var out: [Element] = []
    out.reserveCapacity(count)
    for i in 0..<count {
      guard let obj = _eden_nsarray_object_at(x, i) else {
        continue
      }
      if let elem: Element = _eden_bridge_objc_element(obj) {
        out.append(elem)
      } else {
        out.append(obj as! Element)
      }
    }
    result = out
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSArray, result: inout [Element]?) -> Bool {
    let count = _eden_nsarray_count(x)
    var out: [Element] = []
    out.reserveCapacity(count)
    for i in 0..<count {
      guard let obj = _eden_nsarray_object_at(x, i),
            let elem: Element = _eden_bridge_objc_element(obj) else {
        result = nil
        return false
      }
      out.append(elem)
    }
    result = out
    return true
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSArray?) -> [Element] {
    guard let x = source else { return [] }
    var result: [Element]? = nil
    _forceBridgeFromObjectiveC(x, result: &result)
    return result ?? []
  }
}

extension Dictionary : _ObjectiveCBridgeable {
  public typealias _ObjectiveCType = NSDictionary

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

  public static func _forceBridgeFromObjectiveC(_ x: NSDictionary, result: inout [Key : Value]?) {
    guard let keysArr = _eden_nsdict_all_keys(x) else {
      result = [:]
      return
    }
    let count = _eden_nsarray_count(keysArr)
    var dict: [Key : Value] = [:]
    dict.reserveCapacity(count)
    for i in 0..<count {
      guard let kObj = _eden_nsarray_object_at(keysArr, i),
            let vObj = _eden_nsdict_object_for_key(x, kObj) else {
        continue
      }
      let k: Key = _eden_bridge_objc_element(kObj) ?? (kObj as! Key)
      let v: Value = _eden_bridge_objc_element(vObj) ?? (vObj as! Value)
      dict[k] = v
    }
    result = dict
  }

  public static func _conditionallyBridgeFromObjectiveC(
    _ x: NSDictionary,
    result: inout [Key : Value]?
  ) -> Bool {
    guard let keysArr = _eden_nsdict_all_keys(x) else {
      result = [:]
      return true
    }
    let count = _eden_nsarray_count(keysArr)
    var dict: [Key : Value] = [:]
    dict.reserveCapacity(count)
    for i in 0..<count {
      guard let kObj = _eden_nsarray_object_at(keysArr, i),
            let vObj = _eden_nsdict_object_for_key(x, kObj) else {
        continue
      }
      guard let k: Key = _eden_bridge_objc_element(kObj),
            let v: Value = _eden_bridge_objc_element(vObj) else {
        result = nil
        return false
      }
      dict[k] = v
    }
    result = dict
    return true
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSDictionary?) -> [Key : Value] {
    guard let x = source else { return [:] }
    var result: [Key : Value]? = nil
    _forceBridgeFromObjectiveC(x, result: &result)
    return result ?? [:]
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

@_silgen_name("eden_p7_box_nserror_as_error")
public func _eden_p7_box_nserror_as_error(_ err: NSError) -> Error {
  return err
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

// MARK: - APP-SHARED-SWIFT-FOUNDATION-1: Shared String/Localization, URL/URLResourceValues, Core Bridging & Data

@_silgen_name("$s10Foundation22_convertNSErrorToErrorys0E0_pSo0C0CSgF")
public func _convertNSErrorToError(_ error: NSError?) -> Error

@_silgen_name("eden_p7_nserror_create")
private func _eden_nserror_create(_ domain: AnyObject, _ code: Int, _ userInfo: AnyObject?) -> NSError

@_silgen_name("eden_nsdata_create")
private func _eden_nsdata_create(_ bytes: UnsafeRawPointer?, _ length: Int) -> AnyObject

// MARK: _FormatSpecifiable

public protocol _FormatSpecifiable : Equatable, Sendable {
  associatedtype _Arg : CVarArg, Sendable
  var _arg: Self._Arg { get }
}

extension Int : _FormatSpecifiable {
  public typealias _Arg = Int64
  public var _arg: Int64 { return Int64(self) }
}

extension Int8 : _FormatSpecifiable {
  public typealias _Arg = Int32
  public var _arg: Int32 { return Int32(self) }
}

extension Int16 : _FormatSpecifiable {
  public typealias _Arg = Int32
  public var _arg: Int32 { return Int32(self) }
}

extension Int32 : _FormatSpecifiable {
  public typealias _Arg = Int32
  public var _arg: Int32 { return self }
}

extension Int64 : _FormatSpecifiable {
  public typealias _Arg = Int64
  public var _arg: Int64 { return self }
}

extension UInt : _FormatSpecifiable {
  public typealias _Arg = UInt64
  public var _arg: UInt64 { return UInt64(self) }
}

extension UInt8 : _FormatSpecifiable {
  public typealias _Arg = UInt32
  public var _arg: UInt32 { return UInt32(self) }
}

extension UInt16 : _FormatSpecifiable {
  public typealias _Arg = UInt32
  public var _arg: UInt32 { return UInt32(self) }
}

extension UInt32 : _FormatSpecifiable {
  public typealias _Arg = UInt32
  public var _arg: UInt32 { return self }
}

extension UInt64 : _FormatSpecifiable {
  public typealias _Arg = UInt64
  public var _arg: UInt64 { return self }
}

extension Float : _FormatSpecifiable {
  public typealias _Arg = Double
  public var _arg: Double { return Double(self) }
}

extension Double : _FormatSpecifiable {
  public typealias _Arg = Double
  public var _arg: Double { return self }
}

// MARK: String.LocalizationValue & String Initializers

private func _eden_static_string_to_string(_ s: StaticString) -> String {
  if s.hasPointerRepresentation {
    if s.utf8CodeUnitCount == 0 { return "" }
    return String(decoding: UnsafeBufferPointer(start: s.utf8Start, count: s.utf8CodeUnitCount), as: UTF8.self)
  }
  return String(s.unicodeScalar)
}

private func _eden_escape_percent(_ s: String) -> String {
  if !s.contains("%") { return s }
  var out = ""
  out.reserveCapacity(s.count + 4)
  for ch in s {
    if ch == "%" {
      out.append("%%")
    } else {
      out.append(ch)
    }
  }
  return out
}

extension String {
  public struct LocalizationValue : Equatable, ExpressibleByStringInterpolation {
    internal enum _Arg : Equatable {
      case string(String)
      case int64(Int64)
      case uint64(UInt64)
      case int32(Int32)
      case uint32(UInt32)
      case double(Double)

      var cVarArg: CVarArg {
        switch self {
        case .string(let s): return s
        case .int64(let v): return v
        case .uint64(let v): return v
        case .int32(let v): return v
        case .uint32(let v): return v
        case .double(let v): return v
        }
      }
    }

    internal var _key: String
    internal var _arguments: [_Arg]

    public init(_ value: String) {
      self._key = value
      self._arguments = []
    }

    public init(stringLiteral value: String) {
      self._key = value
      self._arguments = []
    }

    public init(stringInterpolation: StringInterpolation) {
      self._key = stringInterpolation._key
      self._arguments = stringInterpolation._arguments
    }

    public struct StringInterpolation : StringInterpolationProtocol {
      internal var _key: String
      internal var _arguments: [_Arg]

      public init(literalCapacity: Int, interpolationCount: Int) {
        self._key = ""
        self._key.reserveCapacity(Swift.max(0, literalCapacity))
        self._arguments = []
        self._arguments.reserveCapacity(Swift.max(0, interpolationCount))
      }

      public mutating func appendLiteral(_ literal: String) {
        self._key.append(_eden_escape_percent(literal))
      }

      public mutating func appendInterpolation(_ string: String) {
        self._key.append("%@")
        self._arguments.append(.string(string))
      }

      public mutating func appendInterpolation<T>(_ value: T, specifier: String) where T : _FormatSpecifiable {
        self._key.append(specifier)
        let a = value._arg
        if let v = a as? Int64 {
          self._arguments.append(.int64(v))
        } else if let v = a as? UInt64 {
          self._arguments.append(.uint64(v))
        } else if let v = a as? Int32 {
          self._arguments.append(.int32(v))
        } else if let v = a as? UInt32 {
          self._arguments.append(.uint32(v))
        } else if let v = a as? Double {
          self._arguments.append(.double(v))
        } else if let v = a as? Float {
          self._arguments.append(.double(Double(v)))
        } else if let v = a as? Int {
          self._arguments.append(.int64(Int64(v)))
        } else if let v = a as? UInt {
          self._arguments.append(.uint64(UInt64(v)))
        } else {
          self._arguments.append(.string(String(describing: value)))
        }
      }
    }
  }

  public init(format: __shared String, _ arguments: CVarArg...) {
    let ns = withVaList(arguments) { va in
      NSString(format: format, arguments: va)
    }
    self = _eden_read_nsstring(ns)
  }

  public init(utf16CodeUnits: UnsafePointer<unichar>, count: Int) {
    if count <= 0 {
      self = ""
    } else {
      self = String(decoding: UnsafeBufferPointer(start: utf16CodeUnits, count: count), as: UTF16.self)
    }
  }

  public init(_ cocoaString: NSString) {
    self = _eden_read_nsstring(cocoaString)
  }

  @_silgen_name("$sSS10FoundationE9localized12defaultValue5table6bundle6locale7commentSSs12StaticStringV_SSAAE012LocalizationD0VSSSgSo8NSBundleCSgAA6LocaleVAISgtcfC")
  public static func _eden_init_localized(
    _ key: StaticString,
    defaultValue: String.LocalizationValue,
    table: String?,
    bundle: Bundle?,
    localePtr: UnsafeMutableRawPointer,
    comment: StaticString?
  ) -> String {
    _ = comment
    defer { _eden_destroy_locale(localePtr) }
    let keyStr = _eden_static_string_to_string(key)
    let targetBundle = bundle ?? Bundle.main
    let resolved = targetBundle.localizedString(forKey: keyStr, value: defaultValue._key, table: table)
    if defaultValue._arguments.isEmpty {
      return resolved
    }
    let cArgs: [CVarArg] = defaultValue._arguments.map { $0.cVarArg }
    let ns = withVaList(cArgs) { va in
      NSString(format: resolved, arguments: va)
    }
    return _eden_read_nsstring(ns)
  }
}

// MARK: Resilient FoundationEssentials ABI Proxies (UUID, Locale, TimeZone, URL, Data)

@_silgen_name("$s10Foundation6LocaleVMa")
private func _eden_fe_locale_metadata(_ request: Int) -> UnsafeRawPointer

@_silgen_name("$s10Foundation3URLVMa")
private func _eden_fe_url_metadata(_ request: Int) -> UnsafeRawPointer

private typealias _EdenVWTDestroyFn = @convention(c) (UnsafeMutableRawPointer, UnsafeRawPointer) -> Void
private typealias _EdenVWTGetEnumTagSinglePayloadFn = @convention(c) (UnsafeRawPointer, UInt32, UnsafeRawPointer) -> UInt32

private func _eden_destroy_locale(_ ptr: UnsafeMutableRawPointer) {
  let meta = _eden_fe_locale_metadata(0)
  let vwt = meta.load(fromByteOffset: -8, as: UnsafeRawPointer.self)
  let destroy = unsafeBitCast(vwt.load(fromByteOffset: 8, as: UnsafeRawPointer.self), to: _EdenVWTDestroyFn.self)
  destroy(ptr, meta)
}

private func _eden_optional_url_is_some(_ ptr: UnsafeRawPointer) -> Bool {
  let meta = _eden_fe_url_metadata(0)
  let vwt = meta.load(fromByteOffset: -8, as: UnsafeRawPointer.self)
  let getTag = unsafeBitCast(
    vwt.load(fromByteOffset: 48, as: UnsafeRawPointer.self),
    to: _EdenVWTGetEnumTagSinglePayloadFn.self
  )
  return getTag(ptr, 1, meta) == 0
}

@frozen
public struct _EdenDataRaw {
  internal var _w0: UInt64
  internal var _w1: UInt64

  @_silgen_name("$s10Foundation4DataV5countSivg")
  internal func _fe_count() -> Int

  @_silgen_name("$s10Foundation4DataV9copyBytes2to5countySpys5UInt8VG_SitF")
  internal func _fe_copyBytes(to pointer: UnsafeMutablePointer<UInt8>, count: Int)

  @_silgen_name("$s10Foundation4DataV13base64Encoded7optionsACSgSSh_AC21Base64DecodingOptionsVtcfC")
  internal static func _fe_init_base64Encoded(
    _ base64String: __shared String,
    _ options: UnsafePointer<UInt>
  ) -> _EdenDataRaw

  @_silgen_name("$s10Foundation4DataV13base64Encoded7optionsACSgSSh_So27NSDataBase64DecodingOptionsVtcfC")
  public static func _eden_init_base64Encoded(
    _ base64String: __shared String,
    options: NSData.Base64DecodingOptions
  ) -> _EdenDataRaw {
    var rawOpts = options.rawValue
    return withUnsafePointer(to: &rawOpts) { ptr in
      _EdenDataRaw._fe_init_base64Encoded(base64String, ptr)
    }
  }
}

public struct _EdenResilientProxy {
  internal var _w0: UInt64 = 0
  internal var _w1: UInt64 = 0
}

extension _EdenResilientProxy {
  @_silgen_name("$s10Foundation4UUIDV10uuidStringSSvg")
  internal func _fe_uuidString() -> String

  @_silgen_name("$s10Foundation4UUIDV19_bridgeToObjectiveCSo6NSUUIDCyF")
  public func _eden_uuid_bridgeToObjectiveC() -> NSUUID {
    let s = self._fe_uuidString()
    return NSUUID(uuidString: s) ?? NSUUID()
  }

  @_silgen_name("$s10Foundation6LocaleV10identifierSSvg")
  internal func _fe_locale_identifier() -> String

  @_silgen_name("$s10Foundation6LocaleV16decimalSeparatorSSSgvg")
  internal func _fe_locale_decimalSeparator() -> String?

  @_silgen_name("$s10Foundation6LocaleV19_bridgeToObjectiveCSo8NSLocaleCyF")
  public func _eden_locale_bridgeToObjectiveC() -> NSLocale {
    let id = self._fe_locale_identifier()
    return NSLocale(localeIdentifier: id)
  }

  @_silgen_name("$s10Foundation8TimeZoneV10identifierSSvg")
  internal func _fe_tz_identifier() -> String

  @_silgen_name("$s10Foundation8TimeZoneV19_bridgeToObjectiveCSo06NSTimeC0CyF")
  public func _eden_tz_bridgeToObjectiveC() -> NSTimeZone {
    let id = self._fe_tz_identifier()
    if let tz = NSTimeZone(name: id) {
      return tz
    }
    return NSTimeZone(forSecondsFromGMT: 0)
  }
}

// MARK: URLResourceValues & URL Overlay Methods

public struct URLResourceValues {
  public var allValues: [URLResourceKey : Any]

  public init() {
    self.allValues = [:]
  }

  internal init(_ values: [URLResourceKey : Any]) {
    self.allValues = values
  }

  public var isDirectory: Bool? {
    if let b = allValues[.isDirectoryKey] as? Bool { return b }
    if let n = allValues[.isDirectoryKey] as? NSNumber { return n.boolValue }
    return nil
  }

  @_silgen_name("$s10Foundation17URLResourceValuesV13isRegularFileSbSgvg")
  public func _eden_get_isRegularFile() -> Bool? {
    if let b = allValues[.isRegularFileKey] as? Bool { return b }
    if let n = allValues[.isRegularFileKey] as? NSNumber { return n.boolValue }
    return nil
  }

  public var isSymbolicLink: Bool? {
    if let b = allValues[.isSymbolicLinkKey] as? Bool { return b }
    if let n = allValues[.isSymbolicLinkKey] as? NSNumber { return n.boolValue }
    return nil
  }

  public var fileSize: Int? {
    if let i = allValues[.fileSizeKey] as? Int { return i }
    if let n = allValues[.fileSizeKey] as? NSNumber { return n.intValue }
    return nil
  }

  @_silgen_name("$s10Foundation17URLResourceValuesV14typeIdentifierSSSgvg")
  public func _eden_get_typeIdentifier() -> String? {
    let k = URLResourceKey(rawValue: "NSURLTypeIdentifierKey")
    if let s = allValues[k] as? String { return s }
    if let ns = allValues[k] as? NSString { return _eden_read_nsstring(ns) }
    return nil
  }

  @_silgen_name("$s10Foundation17URLResourceValuesV16fileResourceTypeSo09NSURLFileeF0aSgvg")
  public func _eden_get_fileResourceType() -> NSString? {
    let k = URLResourceKey(rawValue: "NSURLFileResourceTypeKey")
    if let ns = allValues[k] as? NSString { return ns }
    if let s = allValues[k] as? String { return _eden_make_nsstring(s) as? NSString }
    return nil
  }

  @_silgen_name("$s10Foundation17URLResourceValuesV20isExcludedFromBackupSbSgvg")
  public func _eden_get_isExcludedFromBackup() -> Bool? {
    let k = URLResourceKey(rawValue: "NSURLIsExcludedFromBackupKey")
    if let b = allValues[k] as? Bool { return b }
    if let n = allValues[k] as? NSNumber { return n.boolValue }
    return nil
  }

  @_silgen_name("$s10Foundation17URLResourceValuesV20isExcludedFromBackupSbSgvs")
  public mutating func _eden_set_isExcludedFromBackup(_ newValue: Bool?) {
    let k = URLResourceKey(rawValue: "NSURLIsExcludedFromBackupKey")
    if let v = newValue {
      allValues[k] = v
    } else {
      allValues.removeValue(forKey: k)
    }
  }

  @_silgen_name("$s10Foundation17URLResourceValuesV32volumeSupportsCaseSensitiveNamesSbSgvg")
  public func _eden_get_volumeSupportsCaseSensitiveNames() -> Bool? {
    let k = URLResourceKey(rawValue: "NSURLVolumeSupportsCaseSensitiveNamesKey")
    if let b = allValues[k] as? Bool { return b }
    if let n = allValues[k] as? NSNumber { return n.boolValue }
    return nil
  }
}

extension _EdenResilientProxy {
  @_silgen_name("$s10Foundation3URLV4pathSSvg")
  internal func _fe_path() -> String

  @_silgen_name("$s10Foundation3URLV14absoluteStringSSvg")
  internal func _fe_absoluteString() -> String

  @_silgen_name("$s10Foundation3URLV15fileURLWithPathACSSh_tcfC")
  internal static func _fe_init_fileURLWithPath(_ path: __shared String) -> _EdenResilientProxy

  @_silgen_name("$s10Foundation3URLV15fileURLWithPath11isDirectoryACSSh_SbtcfC")
  internal static func _fe_init_fileURLWithPath(_ path: __shared String, isDirectory: Bool) -> _EdenResilientProxy

  internal func _toNSURL() -> NSURL {
    let abs = self._fe_absoluteString()
    if abs.hasPrefix("file:") {
      let p = self._fe_path()
      return NSURL(fileURLWithPath: p)
    }
    if let u = NSURL(string: abs) {
      return u
    }
    return NSURL(fileURLWithPath: self._fe_path())
  }

  @_silgen_name("$s10Foundation3URLV24checkResourceIsReachableSbyKF")
  public func _eden_checkResourceIsReachable() throws -> Bool {
    let nsurl = self._toNSURL()
    var err: NSError? = nil
    if nsurl.checkResourceIsReachableAndReturnError(&err) {
      return true
    }
    throw err ?? _eden_nserror_create(_eden_make_nsstring(NSCocoaErrorDomain), NSFileReadUnknownError, nil)
  }

  @_silgen_name("$s10Foundation3URLV14resourceValues7forKeysAA011URLResourceD0VShySo16NSURLResourceKeyaG_tKF")
  public func _eden_resourceValues(forKeys keys: Set<URLResourceKey>) throws -> URLResourceValues {
    let abs = self._fe_absoluteString()
    if !abs.hasPrefix("file:") {
      throw _eden_nserror_create(_eden_make_nsstring(NSCocoaErrorDomain), NSFileReadUnsupportedSchemeError, nil)
    }
    let p = self._fe_path()
    var st = stat()
    if lstat(p, &st) != 0 {
      let e = errno
      let code: Int
      if e == ENOENT || e == ENOTDIR {
        code = NSFileReadNoSuchFileError
      } else if e == EACCES || e == EPERM {
        code = NSFileReadNoPermissionError
      } else {
        code = NSFileReadUnknownError
      }
      throw _eden_nserror_create(_eden_make_nsstring(NSCocoaErrorDomain), code, nil)
    }
    let fmt = st.st_mode & S_IFMT
    var result: [URLResourceKey : Any] = [:]
    result.reserveCapacity(keys.count)
    var cachedNSURL: NSURL? = nil
    for key in keys {
      if key == .isDirectoryKey {
        result[key] = (fmt == S_IFDIR)
      } else if key == .isSymbolicLinkKey {
        result[key] = (fmt == S_IFLNK)
      } else if key == .isRegularFileKey {
        result[key] = (fmt == S_IFREG)
      } else if key == .fileSizeKey {
        if fmt == S_IFREG || fmt == S_IFLNK {
          result[key] = Int(st.st_size)
        }
      } else if key.rawValue == "NSURLFileResourceTypeKey" {
        switch fmt {
        case S_IFREG: result[key] = "NSURLFileResourceTypeRegular"
        case S_IFDIR: result[key] = "NSURLFileResourceTypeDirectory"
        case S_IFLNK: result[key] = "NSURLFileResourceTypeSymbolicLink"
        case S_IFIFO: result[key] = "NSURLFileResourceTypeNamedPipe"
        case S_IFCHR: result[key] = "NSURLFileResourceTypeCharacterSpecial"
        case S_IFBLK: result[key] = "NSURLFileResourceTypeBlockSpecial"
        case S_IFSOCK: result[key] = "NSURLFileResourceTypeSocket"
        default: result[key] = "NSURLFileResourceTypeUnknown"
        }
      } else if key.rawValue == "NSURLTypeIdentifierKey" {
        let u = cachedNSURL ?? NSURL(fileURLWithPath: p)
        cachedNSURL = u
        var val: AnyObject? = nil
        if (try? u.getResourceValue(&val, forKey: key)) != nil, let v = val {
          result[key] = v
        } else if fmt == S_IFDIR {
          result[key] = "public.folder"
        } else if fmt == S_IFLNK {
          result[key] = "public.symlink"
        } else if p.lowercased().hasSuffix(".txt") {
          result[key] = "public.plain-text"
        } else {
          result[key] = "public.data"
        }
      } else if key.rawValue == "NSURLVolumeSupportsCaseSensitiveNamesKey" {
        let u = cachedNSURL ?? NSURL(fileURLWithPath: p)
        cachedNSURL = u
        var val: AnyObject? = nil
        if (try? u.getResourceValue(&val, forKey: key)) != nil, let v = val {
          result[key] = v
        } else {
          let pc = pathconf(p, _PC_CASE_SENSITIVE)
          if pc >= 0 {
            result[key] = (pc != 0)
          } else {
            result[key] = true
          }
        }
      } else if key == .isReadableKey {
        result[key] = (access(p, R_OK) == 0)
      } else if key == .isWritableKey {
        result[key] = (access(p, W_OK) == 0)
      } else if key == .isExecutableKey {
        result[key] = (access(p, X_OK) == 0)
      } else if key == .isAliasFileKey {
        result[key] = (fmt == S_IFLNK)
      } else if key == .isUserImmutableKey {
        result[key] = ((st.st_flags & UInt32(UF_IMMUTABLE)) != 0)
      } else if key == .creationDateKey {
        let ts: Double
        if st.st_birthtimespec.tv_sec != 0 || st.st_birthtimespec.tv_nsec != 0 {
          ts = Double(st.st_birthtimespec.tv_sec) + Double(st.st_birthtimespec.tv_nsec) / 1_000_000_000.0
        } else {
          ts = Double(st.st_ctimespec.tv_sec) + Double(st.st_ctimespec.tv_nsec) / 1_000_000_000.0
        }
        result[key] = NSDate(timeIntervalSince1970: ts)
      } else if key == .contentModificationDateKey {
        let ts = Double(st.st_mtimespec.tv_sec) + Double(st.st_mtimespec.tv_nsec) / 1_000_000_000.0
        result[key] = NSDate(timeIntervalSince1970: ts)
      } else if key == .nameKey {
        if p == "/" {
          result[key] = "/"
        } else {
          let trimmed = p.hasSuffix("/") ? String(p.dropLast()) : p
          let lastComp = trimmed.split(separator: "/").last.map(String.init) ?? trimmed
          result[key] = lastComp
        }
      } else if key == .isHiddenKey {
        let trimmed = p.hasSuffix("/") && p != "/" ? String(p.dropLast()) : p
        let lastComp = trimmed.split(separator: "/").last.map(String.init) ?? ""
        let dotHidden = lastComp.hasPrefix(".") && lastComp != "." && lastComp != ".."
        let flagHidden = ((st.st_flags & UInt32(UF_HIDDEN)) != 0)
        result[key] = (dotHidden || flagHidden)
      } else {
        let u = cachedNSURL ?? NSURL(fileURLWithPath: p)
        cachedNSURL = u
        var val: AnyObject? = nil
        if (try? u.getResourceValue(&val, forKey: key)) != nil, let v = val {
          result[key] = v
        }
      }
    }
    return URLResourceValues(result)
  }

  @_silgen_name("$s10Foundation3URLV17setResourceValuesyyAA011URLResourceE0VKF")
  public mutating func _eden_setResourceValues(_ values: URLResourceValues) throws {
    let abs = self._fe_absoluteString()
    if !abs.hasPrefix("file:") {
      throw _eden_nserror_create(_eden_make_nsstring(NSCocoaErrorDomain), NSFileWriteUnsupportedSchemeError, nil)
    }
    let p = self._fe_path()
    var st = stat()
    if lstat(p, &st) != 0 {
      let e = errno
      let code = (e == ENOENT || e == ENOTDIR) ? NSFileNoSuchFileError : NSFileWriteUnknownError
      throw _eden_nserror_create(_eden_make_nsstring(NSCocoaErrorDomain), code, nil)
    }
    let nsurl = NSURL(fileURLWithPath: p)
    for (key, value) in values.allValues {
      let obj = _eden_bridge_any_to_objc(value)
      do {
        try nsurl.setResourceValue(obj, forKey: key)
      } catch {
        if key.rawValue == "NSURLIsExcludedFromBackupKey" {
          continue
        }
        throw error
      }
    }
  }

  @_silgen_name("$s10Foundation3URLV21resolvingBookmarkData7options10relativeTo08bookmarkE7IsStaleAcA0E0Vh_So30NSURLBookmarkResolutionOptionsVACSghSbztKcfC")
  public static func _eden_init_resolvingBookmarkData(
    _ data: __shared _EdenDataRaw,
    options: NSURL.BookmarkResolutionOptions,
    relativeTo relativePtr: UnsafeRawPointer,
    bookmarkDataIsStale: inout Bool
  ) throws -> _EdenResilientProxy {
    let count = data._fe_count()
    let nsData: NSData
    if count <= 0 {
      var zero: UInt8 = 0
      nsData = _eden_nsdata_create(&zero, 0) as! NSData
    } else {
      var buf = [UInt8](repeating: 0, count: count)
      buf.withUnsafeMutableBufferPointer { ptr in
        data._fe_copyBytes(to: ptr.baseAddress!, count: count)
      }
      nsData = buf.withUnsafeBytes { raw in
        _eden_nsdata_create(raw.baseAddress, count) as! NSData
      }
    }

    var nsRelative: NSURL? = nil
    if _eden_optional_url_is_some(relativePtr) {
      let relProxy = relativePtr.assumingMemoryBound(to: _EdenResilientProxy.self).pointee
      nsRelative = relProxy._toNSURL()
    }

    var staleObjC: ObjCBool = false
    var errUnmanaged: Unmanaged<NSError>? = nil
    typealias _ResolveBookmarkFn = @convention(c) (
      AnyObject,
      Selector,
      NSData,
      UInt,
      NSURL?,
      UnsafeMutablePointer<ObjCBool>,
      UnsafeMutablePointer<Unmanaged<NSError>?>
    ) -> Unmanaged<NSURL>?
    guard let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") else {
      throw _eden_nserror_create(_eden_make_nsstring(NSCocoaErrorDomain), NSFileReadUnknownError, nil)
    }
    let fn = unsafeBitCast(sym, to: _ResolveBookmarkFn.self)
    let sel = NSSelectorFromString("URLByResolvingBookmarkData:options:relativeToURL:bookmarkDataIsStale:error:")
    guard let resolvedUnmanaged = fn(NSURL.self, sel, nsData, options.rawValue, nsRelative, &staleObjC, &errUnmanaged) else {
      if let e = errUnmanaged?.takeUnretainedValue() {
        let dom = _eden_nserror_domain(e).map { _eden_read_nsstring($0) } ?? NSCocoaErrorDomain
        let code = _eden_nserror_code(e)
        if dom == NSCocoaErrorDomain && code == 3840 {
          throw _eden_nserror_create(_eden_make_nsstring(NSCocoaErrorDomain), NSFileReadCorruptFileError, nil)
        }
        throw e
      }
      throw _eden_nserror_create(_eden_make_nsstring(NSCocoaErrorDomain), NSFileReadCorruptFileError, nil)
    }
    let resolved = resolvedUnmanaged.takeUnretainedValue()
    bookmarkDataIsStale = staleObjC.boolValue
    let path = resolved.path ?? "/"
    var st = stat()
    let isDir = (lstat(path, &st) == 0) && ((st.st_mode & S_IFMT) == S_IFDIR)
    return _EdenResilientProxy._fe_init_fileURLWithPath(path, isDirectory: isDir)
  }
}

// MARK: - _convertErrorToNSError

public func _convertErrorToNSError(_ error: Error) -> NSError {
  if let ns = (error as Any) as? NSError {
    return ns
  }
  let dom = _eden_make_nsstring(error._domain)
  return _eden_nserror_create(dom, error._code, error._userInfo)
}

// MARK: - APP-SHARED-SWIFT-FOUNDATION-2: NSRange / Range<String.Index> & StringProtocol Overlay

private func _eden_optional_locale_is_some(_ ptr: UnsafeRawPointer) -> Bool {
  let meta = _eden_fe_locale_metadata(0)
  let vwt = meta.load(fromByteOffset: -8, as: UnsafeRawPointer.self)
  let getTag = unsafeBitCast(
    vwt.load(fromByteOffset: 48, as: UnsafeRawPointer.self),
    to: _EdenVWTGetEnumTagSinglePayloadFn.self
  )
  return getTag(ptr, 1, meta) == 0
}

private func _eden_optional_locale_to_nslocale(_ ptr: UnsafeRawPointer) -> NSLocale? {
  if !_eden_optional_locale_is_some(ptr) {
    return nil
  }
  return ptr.assumingMemoryBound(to: _EdenResilientProxy.self).pointee._eden_locale_bridgeToObjectiveC()
}

extension _EdenResilientProxy {
  @_silgen_name("$s10Foundation12CharacterSetV19_bridgeToObjectiveCSo011NSCharacterC0CyF")
  internal func _fe_charset_bridgeToObjectiveC() -> NSCharacterSet
}

private func _eden_range_from_nsrange<S : StringProtocol>(
  _ nsRange: NSRange,
  in target: S
) -> Range<String.Index>? {
  guard nsRange.location != NSNotFound, nsRange.location >= 0, nsRange.length >= 0 else {
    return nil
  }
  let u = target.utf16
  guard let start = u.index(u.startIndex, offsetBy: nsRange.location, limitedBy: u.endIndex),
        let end = u.index(start, offsetBy: nsRange.length, limitedBy: u.endIndex) else {
    return nil
  }
  return start..<end
}

extension Range where Bound == String.Index {
  public init?(_ range: NSRange, in string: __shared String) {
    guard let r = _eden_range_from_nsrange(range, in: string) else {
      return nil
    }
    self = r
  }
}

extension NSRange : CustomStringConvertible {
  public var description: String {
    return "{\(location), \(length)}"
  }

  public func intersection(_ other: NSRange) -> NSRange? {
    if self.location == NSNotFound || other.location == NSNotFound {
      return nil
    }
    if self.location < 0 || self.length < 0 || other.location < 0 || other.length < 0 {
      return nil
    }
    let (selfUpper, selfOverflow) = self.location.addingReportingOverflow(self.length)
    let (otherUpper, otherOverflow) = other.location.addingReportingOverflow(other.length)
    if selfOverflow || otherOverflow {
      return nil
    }
    if other.location > selfUpper || self.location > otherUpper {
      return nil
    }
    let lo = Swift.max(self.location, other.location)
    let hi = Swift.min(selfUpper, otherUpper)
    if lo < hi {
      return NSRange(location: lo, length: hi - lo)
    }
    if self.length == 0 && other.length > 0 && self.location >= other.location && self.location < otherUpper {
      return self
    }
    if other.length == 0 && self.length > 0 && other.location >= self.location && other.location < selfUpper {
      return other
    }
    return nil
  }

  public init<R : RangeExpression, S : StringProtocol>(
    _ region: R,
    in target: S
  ) where R.Bound == String.Index {
    let r = region.relative(to: target)
    let start = r.lowerBound.utf16Offset(in: target)
    let end = r.upperBound.utf16Offset(in: target)
    self.init(location: start, length: end - start)
  }
}

extension StringProtocol {
  public func getLineStart<R : RangeExpression>(
    _ start: UnsafeMutablePointer<String.Index>,
    end lineEnd: UnsafeMutablePointer<String.Index>,
    contentsEnd: UnsafeMutablePointer<String.Index>,
    for range: R
  ) where R.Bound == String.Index {
    let ns = _eden_make_nsstring(String(self)) as! NSString
    let nsRange = NSRange(range, in: self)
    var s = 0
    var e = 0
    var c = 0
    ns.getLineStart(&s, end: &e, contentsEnd: &c, for: nsRange)
    let u = self.utf16
    start.pointee = u.index(u.startIndex, offsetBy: s)
    lineEnd.pointee = u.index(u.startIndex, offsetBy: e)
    contentsEnd.pointee = u.index(u.startIndex, offsetBy: c)
  }

  public func enumerateLines(invoking body: @escaping (_ line: String, _ stop: inout Bool) -> Void) {
    let ns = _eden_make_nsstring(String(self)) as! NSString
    ns.enumerateLines { line, stopPtr in
      var stop = false
      body(line, &stop)
      if stop {
        stopPtr.pointee = ObjCBool(true)
      }
    }
  }

  @_silgen_name("$sSy10FoundationE16rangeOfCharacter4from7options0B0SnySS5IndexVGSgAA0D3SetV_So22NSStringCompareOptionsVAItF")
  public func _eden_rangeOfCharacter(
    from aSet: _EdenResilientProxy,
    options mask: NSString.CompareOptions = [],
    range aRange: Range<String.Index>? = nil
  ) -> Range<String.Index>? {
    let nsSet = aSet._fe_charset_bridgeToObjectiveC()
    let ns = _eden_make_nsstring(String(self)) as! NSString
    let searchRange = aRange.map { NSRange($0, in: self) } ?? NSRange(location: 0, length: ns.length)
    let found = ns.rangeOfCharacter(from: nsSet, options: mask, range: searchRange)
    return _eden_range_from_nsrange(found, in: self)
  }

  public var localizedLowercase: String {
    let ns = _eden_make_nsstring(String(self)) as! NSString
    let sel = NSSelectorFromString("localizedLowercaseString")
    if ns.responds(to: sel), let res = ns.perform(sel)?.takeUnretainedValue() as? NSString {
      return _eden_read_nsstring(res)
    }
    return String(self).lowercased()
  }

  public func enumerateSubstrings<R : RangeExpression>(
    in range: R,
    options opts: NSString.EnumerationOptions = [],
    _ body: @escaping (
      _ substring: String?,
      _ substringRange: Range<String.Index>,
      _ enclosingRange: Range<String.Index>,
      _ stop: inout Bool
    ) -> Void
  ) where R.Bound == String.Index {
    let ns = _eden_make_nsstring(String(self)) as! NSString
    let nsRange = NSRange(range, in: self)
    ns.enumerateSubstrings(in: nsRange, options: opts) { sub, subNSRange, encNSRange, stopPtr in
      let subRange = _eden_range_from_nsrange(subNSRange, in: self) ?? (self.startIndex..<self.startIndex)
      let encRange = _eden_range_from_nsrange(encNSRange, in: self) ?? (self.startIndex..<self.startIndex)
      var stop = false
      body(sub, subRange, encRange, &stop)
      if stop {
        stopPtr.pointee = ObjCBool(true)
      }
    }
  }

  @_silgen_name("$sSy10FoundationE21addingPercentEncoding21withAllowedCharactersSSSgAA12CharacterSetV_tF")
  public func _eden_addingPercentEncoding(
    withAllowedCharacters allowedCharacters: _EdenResilientProxy
  ) -> String? {
    let nsSet = allowedCharacters._fe_charset_bridgeToObjectiveC()
    let ns = _eden_make_nsstring(String(self)) as! NSString
    return ns.addingPercentEncoding(withAllowedCharacters: nsSet)
  }

  public func caseInsensitiveCompare<T : StringProtocol>(_ aString: T) -> ComparisonResult {
    let ns = _eden_make_nsstring(String(self)) as! NSString
    return ns.caseInsensitiveCompare(String(aString))
  }

  public var removingPercentEncoding: String? {
    let ns = _eden_make_nsstring(String(self)) as! NSString
    return ns.removingPercentEncoding
  }

  public func localizedStandardCompare<T : StringProtocol>(_ string: T) -> ComparisonResult {
    let ns = _eden_make_nsstring(String(self)) as! NSString
    return ns.localizedStandardCompare(String(string))
  }

  public func localizedCaseInsensitiveCompare<T : StringProtocol>(_ aString: T) -> ComparisonResult {
    let ns = _eden_make_nsstring(String(self)) as! NSString
    return ns.localizedCaseInsensitiveCompare(String(aString))
  }

  public var decomposedStringWithCanonicalMapping: String {
    let ns = _eden_make_nsstring(String(self)) as! NSString
    return ns.decomposedStringWithCanonicalMapping
  }

  public var precomposedStringWithCanonicalMapping: String {
    let ns = _eden_make_nsstring(String(self)) as! NSString
    return ns.precomposedStringWithCanonicalMapping
  }

  @_silgen_name("$sSy10FoundationE7compare_7options5range6localeSo18NSComparisonResultVqd___So22NSStringCompareOptionsVSnySS5IndexVGSgAA6LocaleVSgtSyRd__lF")
  public func _eden_compare<T : StringProtocol>(
    _ aString: T,
    options mask: NSString.CompareOptions = [],
    range: Range<String.Index>? = nil,
    locale localePtr: UnsafeRawPointer
  ) -> ComparisonResult {
    let ns = _eden_make_nsstring(String(self)) as! NSString
    let searchRange = range.map { NSRange($0, in: self) } ?? NSRange(location: 0, length: ns.length)
    let nsLocale = _eden_optional_locale_to_nslocale(localePtr)
    if let loc = nsLocale {
      let foldMask = mask.intersection([.caseInsensitive, .diacriticInsensitive, .widthInsensitive])
      if !foldMask.isEmpty {
        let subStr = (searchRange.location == 0 && searchRange.length == ns.length)
          ? ns
          : (_eden_make_nsstring(ns.substring(with: searchRange)) as! NSString)
        let otherNS = _eden_make_nsstring(String(aString)) as! NSString
        let foldedSelf = _eden_make_nsstring(subStr.folding(options: foldMask, locale: loc)) as! NSString
        let foldedOther = otherNS.folding(options: foldMask, locale: loc)
        let remOpts = mask.subtracting(foldMask)
        return foldedSelf.compare(foldedOther, options: remOpts, range: NSRange(location: 0, length: foldedSelf.length))
      }
    }
    return ns.compare(String(aString), options: mask, range: searchRange)
  }

  @_silgen_name("$sSy10FoundationE7folding7options6localeSSSo22NSStringCompareOptionsV_AA6LocaleVSgtF")
  public func _eden_folding(
    options: NSString.CompareOptions = [],
    locale localePtr: UnsafeRawPointer
  ) -> String {
    let ns = _eden_make_nsstring(String(self)) as! NSString
    let nsLocale = _eden_optional_locale_to_nslocale(localePtr)
    return ns.folding(options: options, locale: nsLocale)
  }

  public func padding<T : StringProtocol>(
    toLength newLength: Int,
    withPad padString: T,
    startingAt padIndex: Int
  ) -> String {
    let ns = _eden_make_nsstring(String(self)) as! NSString
    return ns.padding(toLength: newLength, withPad: String(padString), startingAt: padIndex)
  }
}

// MARK: - APP-SHARED-SWIFT-FOUNDATION-3: Collections, ObjC Helpers & NSDecimal Overlay

@_silgen_name("$s10Foundation4DataVMa")
private func _eden_fe_data_metadata(_ request: Int) -> UnsafeRawPointer

private typealias _EdenVWTStoreEnumTagSinglePayloadFn = @convention(c) (
  UnsafeMutableRawPointer,
  UInt32,
  UInt32,
  UnsafeRawPointer
) -> Void

extension _EdenDataRaw {
  @_silgen_name("$s10Foundation4DataV19_bridgeToObjectiveCSo6NSDataCyF")
  internal func _fe_bridgeToObjectiveC() -> NSData

  @_silgen_name("$s10Foundation4DataV36_unconditionallyBridgeFromObjectiveCyACSo6NSDataCSgFZ")
  internal static func _fe_unconditionallyBridgeFromObjectiveC(_ source: NSData?) -> _EdenDataRaw

  internal static func _eden_none() -> _EdenDataRaw {
    var raw = _EdenDataRaw(_w0: 0, _w1: 0)
    let meta = _eden_fe_data_metadata(0)
    let vwt = meta.load(fromByteOffset: -8, as: UnsafeRawPointer.self)
    let storeTag = unsafeBitCast(
      vwt.load(fromByteOffset: 56, as: UnsafeRawPointer.self),
      to: _EdenVWTStoreEnumTagSinglePayloadFn.self
    )
    withUnsafeMutableBytes(of: &raw) { buf in
      storeTag(buf.baseAddress!, 1, 1, meta)
    }
    return raw
  }
}

public struct NSFastEnumerationIterator : IteratorProtocol {
  private var _objects: [AnyObject]
  private var _index: Int

  public init(_ enumerable: NSFastEnumeration) {
    self._objects = []
    self._index = 0
    var state = NSFastEnumerationState(
      state: 0,
      itemsPtr: nil,
      mutationsPtr: nil,
      extra: (0, 0, 0, 0, 0)
    )
    var stackBuf = [AnyObject?](repeating: nil, count: 16)
    while true {
      let count = stackBuf.withUnsafeMutableBufferPointer { buf -> Int in
        let rawPtr = AutoreleasingUnsafeMutablePointer<AnyObject?>(buf.baseAddress!)
        return enumerable.countByEnumerating(with: &state, objects: rawPtr, count: buf.count)
      }
      if count == 0 {
        break
      }
      if let itemsPtr = state.itemsPtr {
        for i in 0..<count {
          if let obj = itemsPtr[i] {
            self._objects.append(obj)
          }
        }
      }
    }
  }

  public mutating func next() -> Any? {
    if _index >= _objects.count {
      return nil
    }
    let elem = _objects[_index]
    _index += 1
    return elem
  }
}

extension NSArray : Sequence {
  public func makeIterator() -> NSFastEnumerationIterator {
    return NSFastEnumerationIterator(self)
  }
}

private var _eden_nsdict_iter_lock: pthread_mutex_t = {
  var m = pthread_mutex_t()
  pthread_mutex_init(&m, nil)
  return m
}()
private var _eden_nsdict_iter_next_id: Int = 1
private var _eden_nsdict_iter_dicts: [Int: AnyObject] = [:]
private var _eden_nsdict_iter_keys: [Int: AnyObject] = [:]
private var _eden_nsdict_iter_pos: [Int: Int] = [:]
private var _eden_nsdict_iter_cnt: [Int: Int] = [:]

extension NSDictionary : Sequence {
  public final class Iterator : IteratorProtocol {
    public typealias Element = (key: Any, value: Any)

    private var _id: Int = 0

    internal init(_ dict: NSDictionary) {
      let keys = _eden_nsdict_all_keys(dict)
      let cnt = keys.map { _eden_nsarray_count($0) } ?? 0
      pthread_mutex_lock(&_eden_nsdict_iter_lock)
      let id = _eden_nsdict_iter_next_id
      _eden_nsdict_iter_next_id += 1
      _eden_nsdict_iter_dicts[id] = dict
      if let k = keys {
        _eden_nsdict_iter_keys[id] = k
      }
      _eden_nsdict_iter_cnt[id] = cnt
      _eden_nsdict_iter_pos[id] = 0
      pthread_mutex_unlock(&_eden_nsdict_iter_lock)
      self._id = id
    }

    deinit {
      pthread_mutex_lock(&_eden_nsdict_iter_lock)
      _eden_nsdict_iter_dicts.removeValue(forKey: _id)
      _eden_nsdict_iter_keys.removeValue(forKey: _id)
      _eden_nsdict_iter_pos.removeValue(forKey: _id)
      _eden_nsdict_iter_cnt.removeValue(forKey: _id)
      pthread_mutex_unlock(&_eden_nsdict_iter_lock)
    }

    public func next() -> (key: Any, value: Any)? {
      pthread_mutex_lock(&_eden_nsdict_iter_lock)
      let pos = _eden_nsdict_iter_pos[_id] ?? 0
      let cnt = _eden_nsdict_iter_cnt[_id] ?? 0
      guard pos < cnt,
            let keys = _eden_nsdict_iter_keys[_id],
            let dict = _eden_nsdict_iter_dicts[_id] else {
        pthread_mutex_unlock(&_eden_nsdict_iter_lock)
        return nil
      }
      _eden_nsdict_iter_pos[_id] = pos + 1
      pthread_mutex_unlock(&_eden_nsdict_iter_lock)
      guard let k = _eden_nsarray_object_at(keys, pos) else {
        return nil
      }
      let v: Any = _eden_nsdict_object_for_key(dict, k) ?? _eden_nsnull()
      return (key: k, value: v)
    }
  }

  public func makeIterator() -> NSDictionary.Iterator {
    return NSDictionary.Iterator(self)
  }
}

extension Set : _ObjectiveCBridgeable {
  public typealias _ObjectiveCType = NSSet

  public func _bridgeToObjectiveC() -> NSSet {
    if self.isEmpty {
      return NSSet()
    }
    let mutable = NSMutableSet(capacity: self.count)
    for elem in self {
      mutable.add(_eden_bridge_any_to_objc(elem))
    }
    return (mutable.copy() as? NSSet) ?? mutable
  }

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
    let count = _eden_nsarray_count(arr)
    var out = Set<Element>()
    out.reserveCapacity(count)
    for i in 0..<count {
      guard let obj = _eden_nsarray_object_at(arr, i) else { continue }
      let elem: Element = _eden_bridge_objc_element(obj) ?? (obj as! Element)
      out.insert(elem)
    }
    result = out
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSSet, result: inout Set<Element>?) -> Bool {
    typealias _AllObjsFn = @convention(c) (AnyObject, Selector) -> Unmanaged<NSArray>?
    guard let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") else {
      result = nil
      return false
    }
    let fn = unsafeBitCast(sym, to: _AllObjsFn.self)
    guard let arr = fn(x, sel_registerName("allObjects"))?.takeUnretainedValue() else {
      result = Set<Element>()
      return true
    }
    let count = _eden_nsarray_count(arr)
    var out = Set<Element>()
    out.reserveCapacity(count)
    for i in 0..<count {
      guard let obj = _eden_nsarray_object_at(arr, i),
            let elem: Element = _eden_bridge_objc_element(obj) else {
        result = nil
        return false
      }
      out.insert(elem)
    }
    result = out
    return true
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSSet?) -> Set<Element> {
    guard let x = source else { return Set<Element>() }
    var result: Set<Element>? = nil
    _forceBridgeFromObjectiveC(x, result: &result)
    return result ?? Set<Element>()
  }
}

extension FileHandle {
  @_silgen_name("$sSo12NSFileHandleC10FoundationE4read9upToCountAC4DataVSgSi_tKF")
  public func _eden_read(upToCount count: Int) throws -> _EdenDataRaw {
    if count <= 0 {
      return _EdenDataRaw._eden_none()
    }
    typealias _ReadUpToFn = @convention(c) (
      AnyObject,
      Selector,
      Int,
      UnsafeMutablePointer<Unmanaged<NSError>?>
    ) -> Unmanaged<NSData>?
    guard let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") else {
      throw _eden_nserror_create(_eden_make_nsstring(NSCocoaErrorDomain), NSFileReadUnknownError, nil)
    }
    let fn = unsafeBitCast(sym, to: _ReadUpToFn.self)
    let sel = NSSelectorFromString("readDataUpToLength:error:")
    var errUnmanaged: Unmanaged<NSError>? = nil
    guard let dataUnmanaged = fn(self, sel, count, &errUnmanaged) else {
      if let e = errUnmanaged?.takeUnretainedValue() {
        throw e
      }
      throw _eden_nserror_create(_eden_make_nsstring(NSCocoaErrorDomain), NSFileReadUnknownError, nil)
    }
    let nsData = dataUnmanaged.takeUnretainedValue()
    if nsData.length == 0 {
      return _EdenDataRaw._eden_none()
    }
    return _EdenDataRaw._fe_unconditionallyBridgeFromObjectiveC(nsData)
  }
}

extension UndoManager {
  public func registerUndo<TargetType : AnyObject>(
    withTarget target: TargetType,
    handler: @escaping (TargetType) -> Void
  ) {
    let op = BlockOperation {
      handler(target)
    }
    let proxy = self.prepare(withInvocationTarget: op) as AnyObject
    typealias _VoidMsgFn = @convention(c) (AnyObject, Selector) -> Void
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      let fn = unsafeBitCast(sym, to: _VoidMsgFn.self)
      fn(proxy, NSSelectorFromString("main"))
    }
  }
}

extension NSKeyedUnarchiver {
  @_silgen_name("$sSo17NSKeyedUnarchiverC10FoundationE16unarchivedObject7ofClass4fromxSgxm_AC4DataVtKSo8NSObjectCRbzSo8NSCodingRzlFZ")
  public class func _eden_unarchivedObject<DecodedObjectType : NSObject & NSCoding>(
    ofClass cls: DecodedObjectType.Type,
    from data: _EdenDataRaw
  ) throws -> DecodedObjectType? {
    let nsData = data._fe_bridgeToObjectiveC()
    typealias _UnarchiveFn = @convention(c) (
      AnyObject,
      Selector,
      AnyClass,
      NSData,
      UnsafeMutablePointer<Unmanaged<NSError>?>
    ) -> Unmanaged<AnyObject>?
    guard let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") else {
      throw _eden_nserror_create(_eden_make_nsstring(NSCocoaErrorDomain), NSFileReadCorruptFileError, nil)
    }
    let fn = unsafeBitCast(sym, to: _UnarchiveFn.self)
    let sel = NSSelectorFromString("unarchivedObjectOfClass:fromData:error:")
    var errUnmanaged: Unmanaged<NSError>? = nil
    guard let objUnmanaged = fn(NSKeyedUnarchiver.self, sel, cls, nsData, &errUnmanaged) else {
      if let e = errUnmanaged?.takeUnretainedValue() {
        throw e
      }
      return nil
    }
    return objUnmanaged.takeUnretainedValue() as? DecodedObjectType
  }
}

private func _eden_parse_nsdecimal(_ string: String, decimalSeparator: String) -> Decimal? {
  let chars = Array(string.unicodeScalars)
  var idx = 0
  while idx < chars.count && (chars[idx] == " " || chars[idx] == "\t" || chars[idx] == "\n" || chars[idx] == "\r") {
    idx += 1
  }
  if idx >= chars.count {
    return nil
  }

  var isNegative = false
  if chars[idx] == "-" {
    isNegative = true
    idx += 1
  } else if chars[idx] == "+" {
    idx += 1
  }

  let sepScalars = Array(decimalSeparator.unicodeScalars)
  var limbs: [UInt16] = [0, 0, 0, 0, 0, 0, 0, 0]
  var limbCount = 0
  var digitCount = 0
  var seenDecimal = false
  var fracDigits = 0
  var truncatedDigits = 0

  func multiplyAdd(_ digit: UInt32) -> Bool {
    var carry: UInt32 = digit
    var newCount = limbCount
    if newCount == 0 && digit != 0 {
      limbs[0] = UInt16(digit)
      limbCount = 1
      return true
    }
    for i in 0..<8 {
      if i >= newCount && carry == 0 {
        break
      }
      let prod = UInt32(limbs[i]) * 10 + carry
      limbs[i] = UInt16(prod & 0xFFFF)
      carry = prod >> 16
      if i >= newCount && limbs[i] != 0 {
        newCount = i + 1
      }
    }
    if carry != 0 {
      return false
    }
    limbCount = newCount
    return true
  }

  while idx < chars.count {
    let sc = chars[idx]
    if sc.value >= 0x30 && sc.value <= 0x39 {
      digitCount += 1
      let d = sc.value - 0x30
      if truncatedDigits == 0 {
        let savedLimbs = limbs
        let savedCount = limbCount
        if multiplyAdd(d) {
          if seenDecimal {
            fracDigits += 1
          }
        } else {
          limbs = savedLimbs
          limbCount = savedCount
          if !seenDecimal {
            truncatedDigits += 1
          }
        }
      } else if !seenDecimal {
        truncatedDigits += 1
      }
      idx += 1
    } else if !seenDecimal && !sepScalars.isEmpty && idx + sepScalars.count <= chars.count {
      var match = true
      for k in 0..<sepScalars.count {
        if chars[idx + k] != sepScalars[k] {
          match = false
          break
        }
      }
      if match {
        seenDecimal = true
        idx += sepScalars.count
      } else {
        break
      }
    } else {
      break
    }
  }

  if digitCount == 0 {
    return nil
  }

  var expOffset = 0
  if idx < chars.count && (chars[idx] == "e" || chars[idx] == "E") {
    let expStart = idx
    idx += 1
    var expNeg = false
    if idx < chars.count && chars[idx] == "-" {
      expNeg = true
      idx += 1
    } else if idx < chars.count && chars[idx] == "+" {
      idx += 1
    }
    var expVal = 0
    var expDigits = 0
    while idx < chars.count && chars[idx].value >= 0x30 && chars[idx].value <= 0x39 {
      expDigits += 1
      if expVal < 10000 {
        expVal = expVal * 10 + Int(chars[idx].value - 0x30)
      }
      idx += 1
    }
    if expDigits > 0 {
      expOffset = expNeg ? -expVal : expVal
    } else {
      idx = expStart
    }
  }

  if limbCount == 0 {
    var zero = Decimal()
    zero._exponent = 0
    zero._length = 0
    zero._isNegative = 0
    zero._isCompact = 1
    return zero
  }

  let totalExp = expOffset - fracDigits + truncatedDigits
  if totalExp < -128 || totalExp > 127 {
    return nil
  }

  var dec = Decimal()
  dec._exponent = Int32(totalExp)
  dec._length = UInt32(limbCount)
  dec._isNegative = isNegative ? 1 : 0
  dec._isCompact = 0
  dec._reserved = 0
  dec._mantissa = (
    limbs[0], limbs[1], limbs[2], limbs[3],
    limbs[4], limbs[5], limbs[6], limbs[7]
  )
  NSDecimalCompact(&dec)
  return dec
}

private func _eden_decimal_separator_for_locale_id(_ id: String) -> String {
  let base = id.split(separator: "@", maxSplits: 1).first.map(String.init) ?? id
  let norm = base.lowercased()
  let parts = norm.split { $0 == "_" || $0 == "-" }.map(String.init)
  guard let lang = parts.first, !lang.isEmpty else {
    return "."
  }
  var region = ""
  if parts.count >= 2 {
    for p in parts.dropFirst() {
      if p.count == 2 {
        region = p
      }
    }
  }
  if region == "ch" || region == "li" || region == "us" {
    return "."
  }
  if lang == "es" {
    let dotEsRegions: Set<String> = ["mx", "gt", "hn", "ni", "sv", "pa", "do", "pr", "pe"]
    return dotEsRegions.contains(region) ? "." : ","
  }
  let commaLangs: Set<String> = [
    "fr", "de", "it", "pt", "nl", "ru", "pl", "sv", "da", "nb", "nn", "no",
    "fi", "cs", "sk", "hu", "ro", "bg", "el", "tr", "uk", "vi", "id", "ca",
    "hr", "sr", "sl", "et", "lv", "lt", "is", "eu", "gl", "af", "sq", "be",
    "bs", "mk", "ka", "hy", "az", "kk", "uz", "ky", "tk", "mn"
  ]
  return commaLangs.contains(lang) ? "," : "."
}

extension Decimal : CustomStringConvertible, Encodable {
  public var description: String {
    var copy = self
    return NSDecimalString(&copy, nil)
  }

  @_silgen_name("$sSo9NSDecimala10FoundationE6string6localeABSgSSh_AC6LocaleVSghtcfC")
  public static func _eden_init_string_locale(
    _ string: __shared String,
    locale localePtr: UnsafeRawPointer
  ) -> Decimal? {
    var sep = "."
    if _eden_optional_locale_is_some(localePtr) {
      let locProxy = localePtr.assumingMemoryBound(to: _EdenResilientProxy.self).pointee
      if let s = locProxy._fe_locale_decimalSeparator(), !s.isEmpty, s != "." {
        sep = s
      } else if let s = locProxy._eden_locale_bridgeToObjectiveC().object(forKey: .decimalSeparator) as? String,
                !s.isEmpty, s != "." {
        sep = s
      } else {
        sep = _eden_decimal_separator_for_locale_id(locProxy._fe_locale_identifier())
      }
    }
    return _eden_parse_nsdecimal(string, decimalSeparator: sep)
  }

  public func encode(to encoder: Encoder) throws {
    var container = encoder.singleValueContainer()
    var copy = self
    let str = NSDecimalString(&copy, nil)
    if let d = Double(str) {
      try container.encode(d)
    } else {
      try container.encode(NSDecimalNumber(decimal: copy).doubleValue)
    }
  }
}

// MARK: - APP-SHARED-SWIFT-FOUNDATION-4: Swift KVO Overlay

public protocol _KeyValueCodingAndObserving {}

extension NSObject : _KeyValueCodingAndObserving {}

public struct NSKeyValueObservedChange<Value> {
  public typealias Kind = NSKeyValueChange

  public let kind: Kind
  public let newValue: Value?
  public let oldValue: Value?
  public let isPrior: Bool

  internal init(
    kind: Kind,
    newValue: Value?,
    oldValue: Value?,
    isPrior: Bool
  ) {
    self.kind = kind
    self.newValue = newValue
    self.oldValue = oldValue
    self.isPrior = isPrior
  }
}

extension NSKeyValueObservedChange : Sendable where Value : Sendable {}

private let _eden_kvo_install_observe_imp: Bool = {
  let sel = NSSelectorFromString("observeValueForKeyPath:ofObject:change:context:")
  let imp: @convention(c) (
    AnyObject,
    Selector,
    NSString?,
    AnyObject?,
    NSDictionary?,
    UnsafeMutableRawPointer?
  ) -> Void = { obsObj, _, _, object, change, context in
    guard let obs = obsObj as? NSKeyValueObservation else { return }
    obs._handleObserve(object: object, change: change, context: context)
  }
  _ = class_replaceMethod(NSKeyValueObservation.self, sel, unsafeBitCast(imp, to: IMP.self), "v@:@@@^v")
  return true
}()

@objc(_NSKeyValueObservation)
public class NSKeyValueObservation : NSObject {
  private var _lock = pthread_mutex_t()
  private weak var _object: NSObject?
  private let _path: String
  private var _isRegistered: Bool = false
  private var _callback: ((NSObject, NSDictionary?) -> Void)?

  internal init(
    object: NSObject,
    path: String,
    options: NSKeyValueObservingOptions,
    callback: @escaping (NSObject, NSDictionary?) -> Void
  ) {
    _ = _eden_kvo_install_observe_imp
    pthread_mutex_init(&_lock, nil)
    self._object = object
    self._path = path
    self._callback = callback
    self._isRegistered = true
    super.init()
    let ctx = Unmanaged.passUnretained(self).toOpaque()
    object.addObserver(self, forKeyPath: path, options: options, context: ctx)
  }

  @objc public func invalidate() {
    pthread_mutex_lock(&_lock)
    guard _isRegistered, let obj = _object else {
      _isRegistered = false
      _object = nil
      _callback = nil
      pthread_mutex_unlock(&_lock)
      return
    }
    _isRegistered = false
    _object = nil
    _callback = nil
    pthread_mutex_unlock(&_lock)
    let ctx = Unmanaged.passUnretained(self).toOpaque()
    obj.removeObserver(self, forKeyPath: _path, context: ctx)
  }

  deinit {
    invalidate()
    pthread_mutex_destroy(&_lock)
  }

  internal func _handleObserve(
    object: AnyObject?,
    change: NSDictionary?,
    context: UnsafeMutableRawPointer?
  ) {
    guard context == Unmanaged.passUnretained(self).toOpaque() else {
      return
    }
    pthread_mutex_lock(&_lock)
    let cb = _callback
    let target = (object as? NSObject) ?? _object
    pthread_mutex_unlock(&_lock)
    if let cb = cb, let target = target {
      cb(target, change)
    }
  }
}

extension NSKeyValueObservation : @unchecked Sendable {}

private func _eden_kvo_cast<Value>(_ raw: Any?) -> Value? {
  guard let raw = raw else { return nil }
  if raw is NSNull {
    return nil
  }
  if let typed = raw as? Value {
    return typed
  }
  if let nsStr = raw as? NSString {
    if let s = _eden_read_nsstring(nsStr) as? Value {
      return s
    }
  }
  if let nsNum = raw as? NSNumber {
    if Value.self == Int.self, let v = Int(exactly: nsNum.int64Value) as? Value { return v }
    if Value.self == Bool.self, let v = nsNum.boolValue as? Value { return v }
    if Value.self == Double.self, let v = nsNum.doubleValue as? Value { return v }
    if Value.self == Float.self, let v = nsNum.floatValue as? Value { return v }
    if Value.self == Int64.self, let v = nsNum.int64Value as? Value { return v }
    if Value.self == UInt64.self, let v = nsNum.uint64Value as? Value { return v }
    if Value.self == Int32.self, let v = nsNum.int32Value as? Value { return v }
    if Value.self == UInt32.self, let v = nsNum.uint32Value as? Value { return v }
    if Value.self == UInt.self, let v = UInt(exactly: nsNum.uint64Value) as? Value { return v }
  }
  return nil
}

private func _eden_kvo_dict_get(_ dict: NSDictionary?, _ key: NSKeyValueChangeKey) -> AnyObject? {
  guard let dict = dict else { return nil }
  let nsKey = _eden_make_nsstring(key.rawValue)
  return _eden_nsdict_object_for_key(dict, nsKey)
}

extension _KeyValueCodingAndObserving {
  public func observe<Value>(
    _ keyPath: KeyPath<Self, Value>,
    options: NSKeyValueObservingOptions = [],
    changeHandler: @escaping (Self, NSKeyValueObservedChange<Value>) -> Void
  ) -> NSKeyValueObservation {
    guard let obj = self as? NSObject,
          let path = keyPath._kvcKeyPathString else {
      fatalError("Could not extract a String from KeyPath \(keyPath)")
    }
    return NSKeyValueObservation(object: obj, path: path, options: options) { observedObj, rawChange in
      guard let typedObj = observedObj as? Self else { return }
      let kindRaw: UInt
      if let kNum = _eden_kvo_dict_get(rawChange, .kindKey) as? NSNumber {
        kindRaw = kNum.uintValue
      } else {
        kindRaw = NSKeyValueChange.setting.rawValue
      }
      let kind = NSKeyValueChange(rawValue: kindRaw) ?? .setting
      let newVal: Value? = _eden_kvo_cast(_eden_kvo_dict_get(rawChange, .newKey))
      let oldVal: Value? = _eden_kvo_cast(_eden_kvo_dict_get(rawChange, .oldKey))
      let isPrior: Bool
      if let pNum = _eden_kvo_dict_get(rawChange, .notificationIsPriorKey) as? NSNumber {
        isPrior = pNum.boolValue
      } else {
        isPrior = false
      }
      let change = NSKeyValueObservedChange<Value>(
        kind: kind,
        newValue: newVal,
        oldValue: oldVal,
        isPrior: isPrior
      )
      changeHandler(typedObj, change)
    }
  }

  public func willChangeValue<Value>(for keyPath: __owned KeyPath<Self, Value>) {
    guard let obj = self as? NSObject,
          let path = keyPath._kvcKeyPathString else {
      return
    }
    obj.willChangeValue(forKey: path)
  }

  public func didChangeValue<Value>(for keyPath: __owned KeyPath<Self, Value>) {
    guard let obj = self as? NSObject,
          let path = keyPath._kvcKeyPathString else {
      return
    }
    obj.didChangeValue(forKey: path)
  }
}

extension String {
  public static func localizedStringWithFormat(_ format: String, _ arguments: CVarArg...) -> String {
    let ns = withVaList(arguments) { va in
      NSString(format: format, locale: NSLocale.current, arguments: va)
    }
    return _eden_read_nsstring(ns)
  }

  public init(format: __shared String, arguments: __shared [CVarArg]) {
    let ns = withVaList(arguments) { va in
      NSString(format: format, arguments: va)
    }
    self = _eden_read_nsstring(ns)
  }
}

// MARK: - APP-ITERM2-SWIFT-FOUNDATION-2: URLRequest, Measurement, FileHandle, Collections, NSObject, Decimal, Scanner

private func _eden_destroy_url(_ ptr: UnsafeMutableRawPointer) {
  let meta = _eden_fe_url_metadata(0)
  let vwt = meta.load(fromByteOffset: -8, as: UnsafeRawPointer.self)
  let destroy = unsafeBitCast(vwt.load(fromByteOffset: 8, as: UnsafeRawPointer.self), to: _EdenVWTDestroyFn.self)
  destroy(ptr, meta)
}

private func _eden_optional_url_none() -> _EdenResilientProxy {
  var raw = _EdenResilientProxy()
  let meta = _eden_fe_url_metadata(0)
  let vwt = meta.load(fromByteOffset: -8, as: UnsafeRawPointer.self)
  let storeTag = unsafeBitCast(
    vwt.load(fromByteOffset: 56, as: UnsafeRawPointer.self),
    to: _EdenVWTStoreEnumTagSinglePayloadFn.self
  )
  withUnsafeMutableBytes(of: &raw) { buf in
    storeTag(buf.baseAddress!, 1, 1, meta)
  }
  return raw
}

extension _EdenResilientProxy {
  @_silgen_name("$s10Foundation3URLV36_unconditionallyBridgeFromObjectiveCyACSo5NSURLCSgFZ")
  internal static func _fe_url_unconditionallyBridgeFromObjectiveC(_ source: NSURL?) -> _EdenResilientProxy
}

internal final class _EdenURLRequestBox {
  var request: NSMutableURLRequest

  init(_ request: NSMutableURLRequest) {
    self.request = request
  }
}

public struct URLRequest {
  public typealias CachePolicy = NSURLRequest.CachePolicy
  public typealias NetworkServiceType = NSURLRequest.NetworkServiceType

  private var _box: _EdenURLRequestBox

  private mutating func _ensureUnique() -> NSMutableURLRequest {
    if !isKnownUniquelyReferenced(&_box) {
      let copy = (_box.request.mutableCopy() as? NSMutableURLRequest) ?? NSMutableURLRequest()
      _box = _EdenURLRequestBox(copy)
    }
    return _box.request
  }

  internal init(_mutableRequest request: NSMutableURLRequest) {
    self._box = _EdenURLRequestBox(request)
  }

  @_silgen_name("$s10Foundation10URLRequestV3url11cachePolicy15timeoutIntervalAcA3URLV_So017NSURLRequestCacheE0VSdtcfC")
  public init(
    _eden_urlPtr urlPtr: UnsafeMutableRawPointer,
    cachePolicy: CachePolicy = .useProtocolCachePolicy,
    timeoutInterval: TimeInterval = 60.0
  ) {
    defer { _eden_destroy_url(urlPtr) }
    let nsurl = urlPtr.assumingMemoryBound(to: _EdenResilientProxy.self).pointee._toNSURL()
    typealias _AllocFn = @convention(c) (AnyClass, Selector) -> Unmanaged<AnyObject>
    typealias _InitReqFn = @convention(c) (
      Unmanaged<AnyObject>,
      Selector,
      NSURL,
      UInt,
      Double
    ) -> Unmanaged<NSMutableURLRequest>
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      let allocFn = unsafeBitCast(sym, to: _AllocFn.self)
      let initFn = unsafeBitCast(sym, to: _InitReqFn.self)
      let obj = allocFn(NSMutableURLRequest.self, NSSelectorFromString("alloc"))
      let req = initFn(
        obj,
        NSSelectorFromString("initWithURL:cachePolicy:timeoutInterval:"),
        nsurl,
        cachePolicy.rawValue,
        timeoutInterval
      ).takeRetainedValue()
      self._box = _EdenURLRequestBox(req)
    } else {
      self._box = _EdenURLRequestBox(NSMutableURLRequest())
    }
  }

  @_silgen_name("$s10Foundation10URLRequestV3urlAA3URLVSgvg")
  public func _eden_get_url() -> _EdenResilientProxy {
    typealias _GetURLFn = @convention(c) (AnyObject, Selector) -> Unmanaged<NSURL>?
    guard let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") else {
      return _eden_optional_url_none()
    }
    let fn = unsafeBitCast(sym, to: _GetURLFn.self)
    guard let nsurl = fn(_box.request, NSSelectorFromString("URL"))?.takeUnretainedValue() else {
      return _eden_optional_url_none()
    }
    return _EdenResilientProxy._fe_url_unconditionallyBridgeFromObjectiveC(nsurl)
  }

  public var httpMethod: String? {
    get {
      return _box.request.httpMethod
    }
    set {
      let req = _ensureUnique()
      if let v = newValue {
        req.httpMethod = v
      } else {
        req.httpMethod = "GET"
      }
    }
  }

  @_silgen_name("$s10Foundation10URLRequestV8httpBodyAA4DataVSgvs")
  public mutating func _eden_set_httpBody(_ newValue: _EdenDataRaw) {
    var raw = newValue
    let meta = _eden_fe_data_metadata(0)
    let vwt = meta.load(fromByteOffset: -8, as: UnsafeRawPointer.self)
    let getTag = unsafeBitCast(
      vwt.load(fromByteOffset: 48, as: UnsafeRawPointer.self),
      to: _EdenVWTGetEnumTagSinglePayloadFn.self
    )
    let isSome = withUnsafeBytes(of: &raw) { buf in
      getTag(buf.baseAddress!, 1, meta) == 0
    }
    let req = _ensureUnique()
    typealias _SetBodyFn = @convention(c) (AnyObject, Selector, NSData?) -> Void
    guard let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") else {
      return
    }
    let fn = unsafeBitCast(sym, to: _SetBodyFn.self)
    let sel = NSSelectorFromString("setHTTPBody:")
    if isSome {
      let nsData = raw._fe_bridgeToObjectiveC()
      let destroy = unsafeBitCast(
        vwt.load(fromByteOffset: 8, as: UnsafeRawPointer.self),
        to: _EdenVWTDestroyFn.self
      )
      withUnsafeMutableBytes(of: &raw) { buf in
        destroy(buf.baseAddress!, meta)
      }
      fn(req, sel, nsData)
    } else {
      fn(req, sel, nil)
    }
  }

  public var httpBodyStream: InputStream? {
    get {
      return _box.request.httpBodyStream
    }
    set {
      _ensureUnique().httpBodyStream = newValue
    }
  }

  public var timeoutInterval: TimeInterval {
    get {
      return _box.request.timeoutInterval
    }
    set {
      _ensureUnique().timeoutInterval = newValue
    }
  }

  public mutating func setValue(_ value: String?, forHTTPHeaderField field: String) {
    let req = _ensureUnique()
    let upper = field.uppercased()
    if let v = value {
      req.setValue(v, forHTTPHeaderField: upper)
    } else {
      typealias _GetHdrsFn = @convention(c) (AnyObject, Selector) -> Unmanaged<NSDictionary>?
      typealias _SetHdrsFn = @convention(c) (AnyObject, Selector, NSDictionary?) -> Void
      guard let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") else { return }
      let getFn = unsafeBitCast(sym, to: _GetHdrsFn.self)
      let setFn = unsafeBitCast(sym, to: _SetHdrsFn.self)
      if let dict = getFn(req, NSSelectorFromString("allHTTPHeaderFields"))?.takeUnretainedValue(),
         let mut = dict.mutableCopy() as? NSMutableDictionary {
        mut.removeObject(forKey: _eden_make_nsstring(field))
        mut.removeObject(forKey: _eden_make_nsstring(upper))
        setFn(req, NSSelectorFromString("setAllHTTPHeaderFields:"), mut)
      }
    }
  }

  public func value(forHTTPHeaderField field: String) -> String? {
    return _box.request.value(forHTTPHeaderField: field)
  }
}

extension URLRequest : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSURLRequest.self
  }

  public func _bridgeToObjectiveC() -> NSURLRequest {
    return (_box.request.copy() as? NSURLRequest) ?? _box.request
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSURLRequest, result: inout URLRequest?) {
    result = _unconditionallyBridgeFromObjectiveC(x)
  }

  public static func _conditionallyBridgeFromObjectiveC(_ x: NSURLRequest, result: inout URLRequest?) -> Bool {
    result = _unconditionallyBridgeFromObjectiveC(x)
    return true
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSURLRequest?) -> URLRequest {
    if let s = source, let mut = s.mutableCopy() as? NSMutableURLRequest {
      return URLRequest(_mutableRequest: mut)
    }
    return URLRequest(_mutableRequest: NSMutableURLRequest())
  }
}

@_silgen_name("eden_urlrequest_to_nsurlrequest")
public func _eden_urlrequest_to_nsurlrequest(_ req: URLRequest) -> NSURLRequest {
  return req._bridgeToObjectiveC()
}

// MARK: Measurement<UnitType>

public struct Measurement<UnitType : Unit> : Equatable, Hashable, CustomStringConvertible, CustomDebugStringConvertible {
  public let unit: UnitType
  public var value: Double

  public init(value: Double, unit: UnitType) {
    self.value = value
    self.unit = unit
  }

  public static func == (lhs: Measurement<UnitType>, rhs: Measurement<UnitType>) -> Bool {
    return lhs.value == rhs.value && lhs.unit.isEqual(rhs.unit)
  }

  public func hash(into hasher: inout Hasher) {
    hasher.combine(value)
    hasher.combine(unit)
  }

  public var description: String {
    return "\(value) \(unit.symbol)"
  }

  public var debugDescription: String {
    return description
  }
}

extension Measurement : _ObjectiveCBridgeable {
  public static func _getObjectiveCType() -> Any.Type {
    return NSMeasurement.self
  }

  public func _bridgeToObjectiveC() -> NSMeasurement {
    return NSMeasurement(doubleValue: value, unit: unit)
  }

  public static func _forceBridgeFromObjectiveC(_ x: NSMeasurement, result: inout Measurement<UnitType>?) {
    if let u = x.unit as? UnitType {
      result = Measurement<UnitType>(value: x.doubleValue, unit: u)
    } else {
      fatalError("Unable to bridge NSMeasurement unit to \(UnitType.self)")
    }
  }

  public static func _conditionallyBridgeFromObjectiveC(
    _ x: NSMeasurement,
    result: inout Measurement<UnitType>?
  ) -> Bool {
    if let u = x.unit as? UnitType {
      result = Measurement<UnitType>(value: x.doubleValue, unit: u)
      return true
    }
    return false
  }

  public static func _unconditionallyBridgeFromObjectiveC(_ source: NSMeasurement?) -> Measurement<UnitType> {
    guard let x = source, let u = x.unit as? UnitType else {
      fatalError("Unable to bridge NSMeasurement to Measurement<\(UnitType.self)>")
    }
    return Measurement<UnitType>(value: x.doubleValue, unit: u)
  }
}

// MARK: FileHandle.seekToEnd()

extension FileHandle {
  @_silgen_name("$sSo12NSFileHandleC10FoundationE9seekToEnds6UInt64VyKF")
  public func _eden_seekToEnd() throws -> UInt64 {
    let sel = NSSelectorFromString("seekToEndReturningOffset:error:")
    if self.responds(to: sel), let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      typealias _SeekToEndFn = @convention(c) (
        AnyObject,
        Selector,
        UnsafeMutablePointer<UInt64>,
        UnsafeMutablePointer<Unmanaged<NSError>?>
      ) -> ObjCBool
      let fn = unsafeBitCast(sym, to: _SeekToEndFn.self)
      var offset: UInt64 = 0
      var errUnmanaged: Unmanaged<NSError>? = nil
      let ok = fn(self, sel, &offset, &errUnmanaged)
      if !ok.boolValue {
        if let e = errUnmanaged?.takeUnretainedValue() {
          throw e
        }
        throw _eden_nserror_create(_eden_make_nsstring(NSCocoaErrorDomain), NSFileReadUnknownError, nil)
      }
      return offset
    }
    let pos = lseek(self.fileDescriptor, 0, SEEK_END)
    if pos < 0 {
      throw _eden_nserror_create(_eden_make_nsstring(NSPOSIXErrorDomain), Int(errno), nil)
    }
    return UInt64(pos)
  }
}

// MARK: NSDictionary(dictionary:), NSEnumerator.makeIterator(), NSSet(arrayLiteral:), NSData indices

extension NSDictionary {
  @_silgen_name("$sSo12NSDictionaryC10FoundationE10dictionaryA2Bh_tcfC")
  public class func _eden_init_dictionary(_ otherDictionary: __shared NSDictionary) -> NSDictionary {
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      typealias _AllocFn = @convention(c) (AnyClass, Selector) -> Unmanaged<AnyObject>
      typealias _InitDictFn = @convention(c) (Unmanaged<AnyObject>, Selector, NSDictionary) -> Unmanaged<NSDictionary>
      let allocFn = unsafeBitCast(sym, to: _AllocFn.self)
      let initFn = unsafeBitCast(sym, to: _InitDictFn.self)
      let obj = allocFn(self, NSSelectorFromString("alloc"))
      return initFn(obj, NSSelectorFromString("initWithDictionary:"), otherDictionary).takeRetainedValue()
    }
    return (otherDictionary.copy() as? NSDictionary) ?? otherDictionary
  }
}

extension NSEnumerator : Sequence {
  public func makeIterator() -> NSFastEnumerationIterator {
    return NSFastEnumerationIterator(self)
  }
}

extension NSSet {
  @_silgen_name("$sSo5NSSetC10FoundationE12arrayLiteralABypd_tcfC")
  public class func _eden_init_arrayLiteral(_ elements: Any...) -> NSSet {
    let nsArr = elements._bridgeToObjectiveC()
    if let sym = dlsym(UnsafeMutableRawPointer(bitPattern: -2), "objc_msgSend") {
      typealias _AllocFn = @convention(c) (AnyClass, Selector) -> Unmanaged<AnyObject>
      typealias _InitArrFn = @convention(c) (Unmanaged<AnyObject>, Selector, NSArray) -> Unmanaged<NSSet>
      let allocFn = unsafeBitCast(sym, to: _AllocFn.self)
      let initFn = unsafeBitCast(sym, to: _InitArrFn.self)
      let obj = allocFn(self, NSSelectorFromString("alloc"))
      return initFn(obj, NSSelectorFromString("initWithArray:"), nsArr).takeRetainedValue()
    }
    return NSSet()
  }
}

extension NSData {
  public var startIndex: Int {
    return 0
  }

  public var endIndex: Int {
    return self.length
  }
}

// MARK: NSObject : CustomDebugStringConvertible

extension NSObject : CustomDebugStringConvertible {}

// MARK: Decimal ==

extension Decimal : Equatable {
  public static func == (lhs: Decimal, rhs: Decimal) -> Bool {
    var l = lhs
    var r = rhs
    let lNaN = (l._length == 0 && l._isNegative != 0)
    let rNaN = (r._length == 0 && r._isNegative != 0)
    if lNaN || rNaN {
      return lNaN && rNaN
    }
    return NSDecimalCompare(&l, &r) == .orderedSame
  }
}

// MARK: Scanner.NumberRepresentation & scanInt32(representation:)

extension Scanner {
  public enum NumberRepresentation : Sendable, Equatable, Hashable {
    case decimal
    case hexadecimal
  }

  public func scanInt32(representation: NumberRepresentation = .decimal) -> Int32? {
    var value: Int32 = 0
    switch representation {
    case .decimal:
      return self.scanInt32(&value) ? value : nil
    case .hexadecimal:
      var u32: UInt32 = 0
      if self.scanHexInt32(&u32) {
        return Int32(bitPattern: u32)
      }
      return nil
    }
  }
}


