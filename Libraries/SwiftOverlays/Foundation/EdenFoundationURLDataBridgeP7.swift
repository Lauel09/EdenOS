// SPDX-License-Identifier: MPL-2.0
// Dual-arch URL & Data Objective-C bridging thunks for EdenOS libswiftFoundation.dylib (P7-T17c).
// Compiled as an auxiliary module importing Foundation so URL and Data use the exact
// resilient ABI layout of FoundationEssentials.

import Foundation

@_silgen_name("eden_nsstring_utf8_bytes")
private func _eden_nsstring_utf8_bytes(_ str: AnyObject, _ outLen: UnsafeMutablePointer<Int>) -> UnsafePointer<CChar>

@_silgen_name("eden_nsurl_absolute_string")
private func _eden_nsurl_absolute_string(_ url: AnyObject) -> AnyObject?

@_silgen_name("eden_nsurl_path")
private func _eden_nsurl_path(_ url: AnyObject) -> AnyObject?

@_silgen_name("eden_nsurl_is_file_url")
private func _eden_nsurl_is_file_url(_ url: AnyObject) -> Int32

@_silgen_name("eden_nsdata_create")
private func _eden_nsdata_create(_ bytes: UnsafeRawPointer?, _ length: Int) -> AnyObject

@_silgen_name("eden_nsdata_bytes")
private func _eden_nsdata_bytes(_ data: AnyObject) -> UnsafeRawPointer?

@_silgen_name("eden_nsdata_length")
private func _eden_nsdata_length(_ data: AnyObject) -> Int

extension URL {
  @_silgen_name("$s10Foundation3URLV36_unconditionallyBridgeFromObjectiveCyACSo5NSURLCSgFZ")
  public static func _eden_url_unconditionallyBridgeFromObjectiveC(_ source: AnyObject?) -> URL {
    guard let nsurl = source else {
      return URL(fileURLWithPath: "/")
    }
    if _eden_nsurl_is_file_url(nsurl) != 0, let pathObj = _eden_nsurl_path(nsurl) {
      var len = 0
      let cstr = _eden_nsstring_utf8_bytes(pathObj, &len)
      let pathStr = String(cString: cstr)
      if !pathStr.isEmpty {
        return URL(fileURLWithPath: pathStr)
      }
    }
    if let absObj = _eden_nsurl_absolute_string(nsurl) {
      var len = 0
      let cstr = _eden_nsstring_utf8_bytes(absObj, &len)
      let absStr = String(cString: cstr)
      if let u = URL(string: absStr) {
        return u
      }
    }
    return URL(fileURLWithPath: "/")
  }
}

extension Data {
  @_silgen_name("$s10Foundation4DataV19_bridgeToObjectiveCSo6NSDataCyF")
  public func _eden_data_bridgeToObjectiveC() -> AnyObject {
    let n = self.count
    if n == 0 {
      var zero: UInt8 = 0
      return _eden_nsdata_create(&zero, 0)
    }
    var buf = [UInt8](repeating: 0, count: n)
    self.copyBytes(to: &buf, count: n)
    return buf.withUnsafeBytes { raw in
      _eden_nsdata_create(raw.baseAddress, n)
    }
  }

  @_silgen_name("$s10Foundation4DataV36_unconditionallyBridgeFromObjectiveCyACSo6NSDataCSgFZ")
  public static func _eden_data_unconditionallyBridgeFromObjectiveC(_ source: AnyObject?) -> Data {
    guard let nsdata = source else { return Data() }
    let len = _eden_nsdata_length(nsdata)
    guard len > 0, let ptr = _eden_nsdata_bytes(nsdata) else { return Data() }
    return Data(bytes: ptr, count: len)
  }
}

@_silgen_name("eden_nsdate_create")
private func _eden_nsdate_create(_ ti: Double) -> AnyObject

@_silgen_name("eden_nsdate_time_interval_since_ref")
private func _eden_nsdate_time_interval_since_ref(_ date: AnyObject) -> Double

extension Date {
  @_silgen_name("$s10Foundation4DateV19_bridgeToObjectiveCSo6NSDateCyF")
  public func _eden_date_bridgeToObjectiveC() -> AnyObject {
    return _eden_nsdate_create(self.timeIntervalSinceReferenceDate)
  }

  @_silgen_name("$s10Foundation4DateV36_unconditionallyBridgeFromObjectiveCyACSo6NSDateCSgFZ")
  public static func _eden_date_unconditionallyBridgeFromObjectiveC(_ source: AnyObject?) -> Date {
    guard let nsdate = source else { return Date(timeIntervalSinceReferenceDate: 0) }
    return Date(timeIntervalSinceReferenceDate: _eden_nsdate_time_interval_since_ref(nsdate))
  }
}
