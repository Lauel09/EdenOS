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

  @_silgen_name("$s10Foundation12CharacterSetV10isSuperset2ofSbAC_tF")
  public func isSuperset(of other: FoundationEssentials.CharacterSet) -> Bool {
    let h1 = _eden_read_charset_handle(self)
    let h2 = _eden_read_charset_handle(other)
    return _eden_charset_is_superset(h1, h2) != 0
  }

  @_silgen_name("$s10Foundation12CharacterSetV5unionyA2CF")
  public func union(_ other: FoundationEssentials.CharacterSet) -> FoundationEssentials.CharacterSet {
    let h1 = _eden_read_charset_handle(self)
    let h2 = _eden_read_charset_handle(other)
    return _eden_make_charset(_eden_charset_union(h1, h2))
  }

  public var inverted: FoundationEssentials.CharacterSet {
    @_silgen_name("$s10Foundation12CharacterSetV8invertedACvg")
    get {
      let h = _eden_read_charset_handle(self)
      return _eden_make_charset(_eden_charset_inverted(h))
    }
  }

  @_silgen_name("$s10Foundation12CharacterSetV19_bridgeToObjectiveCSo011NSCharacterC0CyF")
  public func _bridgeToObjectiveC() -> NSCharacterSet {
    let h = _eden_read_charset_handle(self)
    return _eden_charset_to_nsobject(h)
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
