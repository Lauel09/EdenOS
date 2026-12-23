// SPDX-License-Identifier: MPL-2.0
// Differential parity probe for APP-SHARED-SWIFT-FOUNDATION-1:
// Exercises all 25 shared Foundation Swift overlay ABI symbols required by
// both iterm2 3.7.10 and coteditor 7.2.1.
// Strictly macOS-clean: runs identically on host macOS and EdenOS arm64 HVF.

import Foundation

private enum ProbeCustomError: Error {
  case sampleFailure
}

@main
struct AppSharedSwiftFoundationProbe {
  static var checks = 0
  static var fails = 0

  static func check(_ key: String, _ ok: Bool, _ value: String) {
    checks += 1
    if !ok {
      fails += 1
      print("CHECK \(key): FAIL(\(value))")
    } else {
      print("CHECK \(key): \(value)")
    }
  }

  static func main() {
    // 1. String & LocalizationValue (12 symbols)
    let lvPlain: String.LocalizationValue = "Hello plain"
    let sPlain = String(
      localized: "app_shared_plain_key",
      defaultValue: lvPlain,
      table: nil,
      bundle: nil,
      locale: Locale(identifier: "en_US"),
      comment: "plain test"
    )
    check("loc_plain", sPlain == "Hello plain", sPlain)

    let user = "Eden"
    let count = 42
    let ratio = 3.14159
    let lvInterp: String.LocalizationValue = "User \(user) has \(count) items (\(ratio, specifier: "%.2f"))"
    let sInterp = String(
      localized: "app_shared_interp_key",
      defaultValue: lvInterp,
      table: nil,
      bundle: nil,
      locale: Locale(identifier: "en_US"),
      comment: nil
    )
    check("loc_interp", sInterp == "User Eden has 42 items (3.14)", sInterp)

    let sFmt = String(format: "fmt:%@:%d:%.1f", "abc", 42, 3.5)
    check("string_format", sFmt == "fmt:abc:42:3.5", sFmt)

    let utf16Units: [unichar] = [0x0048, 0x0069, 0x0021, 0x2605]
    let sUtf16 = utf16Units.withUnsafeBufferPointer { buf in
      String(utf16CodeUnits: buf.baseAddress!, count: buf.count)
    }
    let utf16Scalars = sUtf16.unicodeScalars.map { String($0.value, radix: 16) }.joined(separator: ",")
    check("string_utf16", sUtf16 == "Hi!★", "scalars=\(utf16Scalars)")

    let sUtf16Empty = utf16Units.withUnsafeBufferPointer { buf in
      String(utf16CodeUnits: buf.baseAddress!, count: 0)
    }
    check("string_utf16_empty", sUtf16Empty.isEmpty, "len=\(sUtf16Empty.count)")

    let nsStr = NSString(string: "bridged-nsstring")
    let sFromNS = String(nsStr)
    check("string_from_nsstring", sFromNS == "bridged-nsstring", sFromNS)

    // 2. URL & URLResourceValues (7 symbols)
    let fm = FileManager.default
    let tmpRoot = URL(fileURLWithPath: NSTemporaryDirectory(), isDirectory: true)
    let baseDir = tmpRoot.appendingPathComponent("eden_app_shared_\(ProcessInfo.processInfo.processIdentifier)")
    try? fm.removeItem(at: baseDir)
    do {
      try fm.createDirectory(at: baseDir, withIntermediateDirectories: true)
    } catch {
      check("setup_tmpdir", false, "create_dir_failed")
    }
    defer {
      try? fm.removeItem(at: baseDir)
    }

    let fileURL = baseDir.appendingPathComponent("sample.txt")
    let payload = Data("hello eden!".utf8)
    do {
      try payload.write(to: fileURL)
      check("setup_file", true, "written=11")
    } catch {
      check("setup_file", false, "write_failed")
    }

    let linkURL = baseDir.appendingPathComponent("sample_link.txt")
    if symlink(fileURL.path, linkURL.path) == 0 {
      check("setup_link", true, "linked")
    } else {
      check("setup_link", false, "link_failed")
    }

    let missingURL = baseDir.appendingPathComponent("does_not_exist.txt")

    do {
      let r = try fileURL.checkResourceIsReachable()
      check("url_reachable_file", r == true, "\(r)")
    } catch {
      check("url_reachable_file", false, "threw")
    }

    do {
      _ = try missingURL.checkResourceIsReachable()
      check("url_reachable_missing", false, "no_throw")
    } catch {
      let ns = error as NSError
      check("url_reachable_missing", ns.domain == NSCocoaErrorDomain && ns.code == 260, "\(ns.domain):\(ns.code)")
    }

    if let httpURL = URL(string: "https://example.com") {
      do {
        _ = try httpURL.checkResourceIsReachable()
        check("url_reachable_http", false, "no_throw")
      } catch {
        let ns = error as NSError
        check("url_reachable_http", ns.domain == NSCocoaErrorDomain && ns.code == 262, "\(ns.domain):\(ns.code)")
      }
    }

    do {
      let fv = try fileURL.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey, .fileSizeKey])
      let ok = (fv.isDirectory == false) && (fv.isSymbolicLink == false) && (fv.fileSize == 11)
      check("url_rv_file", ok, "dir=\(String(describing: fv.isDirectory)),sym=\(String(describing: fv.isSymbolicLink)),sz=\(String(describing: fv.fileSize))")
    } catch {
      check("url_rv_file", false, "threw")
    }

    do {
      let dv = try baseDir.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey, .fileSizeKey])
      let ok = (dv.isDirectory == true) && (dv.isSymbolicLink == false) && (dv.fileSize == nil)
      check("url_rv_dir", ok, "dir=\(String(describing: dv.isDirectory)),sym=\(String(describing: dv.isSymbolicLink)),sz=\(String(describing: dv.fileSize))")
    } catch {
      check("url_rv_dir", false, "threw")
    }

    do {
      let lv = try linkURL.resourceValues(forKeys: [.isDirectoryKey, .isSymbolicLinkKey, .fileSizeKey])
      let ok = (lv.isDirectory == false) && (lv.isSymbolicLink == true) && ((lv.fileSize ?? 0) > 0)
      check("url_rv_link", ok, "dir=\(String(describing: lv.isDirectory)),sym=\(String(describing: lv.isSymbolicLink)),hasSize=\((lv.fileSize ?? 0) > 0)")
    } catch {
      check("url_rv_link", false, "threw")
    }

    do {
      let pv = try fileURL.resourceValues(forKeys: [.isDirectoryKey])
      let ok = (pv.isDirectory == false) && (pv.fileSize == nil) && (pv.isSymbolicLink == nil)
      check("url_rv_partial", ok, "dir=\(String(describing: pv.isDirectory)),sz=\(String(describing: pv.fileSize))")
    } catch {
      check("url_rv_partial", false, "threw")
    }

    // Bookmark creation & resolution
    do {
      let nsFileURL = fileURL as NSURL
      let bmData = try nsFileURL.bookmarkData(options: [], includingResourceValuesForKeys: nil, relativeTo: nil)
      var isStale = true
      let resolved = try URL(
        resolvingBookmarkData: bmData,
        options: [],
        relativeTo: nil,
        bookmarkDataIsStale: &isStale
      )
      let ok = (resolved.lastPathComponent == "sample.txt") && (isStale == false)
      check("url_bookmark_roundtrip", ok, "name=\(resolved.lastPathComponent),stale=\(isStale)")
    } catch {
      check("url_bookmark_roundtrip", false, "threw:\(error)")
    }

    do {
      var isStale = false
      _ = try URL(
        resolvingBookmarkData: Data([0x01, 0x02, 0x03]),
        options: [],
        relativeTo: nil,
        bookmarkDataIsStale: &isStale
      )
      check("url_bookmark_corrupt", false, "no_throw")
    } catch {
      let ns = error as NSError
      check("url_bookmark_corrupt", ns.domain == NSCocoaErrorDomain && ns.code == 259, "\(ns.domain):\(ns.code)")
    }

    // 3. Core Bridging & Data (6 symbols)
    let b64OptsEmpty: NSData.Base64DecodingOptions = []
    if let d1 = Data(base64Encoded: "SGVsbG8sIEVkZW4h", options: b64OptsEmpty),
       let s1 = String(data: d1, encoding: .utf8) {
      check("data_base64_basic", s1 == "Hello, Eden!", s1)
    } else {
      check("data_base64_basic", false, "nil")
    }

    let b64OptsIgnore: NSData.Base64DecodingOptions = [.ignoreUnknownCharacters]
    if let d2 = Data(base64Encoded: "SGVs\nbG8h", options: b64OptsIgnore),
       let s2 = String(data: d2, encoding: .utf8) {
      check("data_base64_ignore_ws", s2 == "Hello!", s2)
    } else {
      check("data_base64_ignore_ws", false, "nil")
    }

    let dInvalid = Data(base64Encoded: "!!!not_base64!!!", options: b64OptsEmpty)
    check("data_base64_invalid", dInvalid == nil, dInvalid == nil ? "nil" : "non-nil")

    let uuidStr = "12345678-1234-5678-9ABC-DEF012345678"
    let uuid = UUID(uuidString: uuidStr)!
    let nsUUID: NSUUID = uuid as NSUUID
    check("uuid_bridge_to_objc", nsUUID.uuidString == uuidStr, nsUUID.uuidString)

    let locale = Locale(identifier: "en_001")
    let nsLocale: NSLocale = locale as NSLocale
    check("locale_bridge_to_objc", nsLocale.localeIdentifier == locale.identifier && nsLocale.localeIdentifier == "en_001", nsLocale.localeIdentifier)

    let tz = TimeZone(secondsFromGMT: 0)!
    let nsTZ: NSTimeZone = tz as NSTimeZone
    check("timezone_bridge_to_objc", nsTZ.secondsFromGMT == 0, "offset=\(nsTZ.secondsFromGMT)")

    let nsDictGood: NSDictionary = ["a": NSNumber(value: 10), "b": NSNumber(value: 20)]
    if let bridgedGood = nsDictGood as? [String: Int] {
      let ok = bridgedGood.count == 2 && bridgedGood["a"] == 10 && bridgedGood["b"] == 20
      check("dict_cond_bridge_ok", ok, "count=\(bridgedGood.count),a=\(bridgedGood["a"] ?? -1),b=\(bridgedGood["b"] ?? -1)")
    } else {
      check("dict_cond_bridge_ok", false, "nil")
    }

    let nsDictBad: NSDictionary = ["a": NSNumber(value: 10), "b": NSString(string: "not_an_int")]
    let bridgedBad = nsDictBad as? [String: Int]
    check("dict_cond_bridge_mismatch", bridgedBad == nil, bridgedBad == nil ? "nil" : "non-nil")

    let customErr: Error = ProbeCustomError.sampleFailure
    let nsFromCustom: NSError = customErr as NSError
    check("error_convert_custom", !nsFromCustom.domain.isEmpty && nsFromCustom.code == 0, "code=\(nsFromCustom.code)")

    let origNSErr = NSError(domain: "com.eden.shared.test", code: 77, userInfo: nil)
    let roundTripErr: Error = origNSErr
    let nsRoundTrip: NSError = roundTripErr as NSError
    check("error_convert_nserror", nsRoundTrip.domain == "com.eden.shared.test" && nsRoundTrip.code == 77, "\(nsRoundTrip.domain):\(nsRoundTrip.code)")

    print("CHECKS=\(checks)")
    print("FAILS=\(fails)")
    print("HB-APP-SHARED-SWIFT-FOUNDATION-PROBE-DONE")
    if fails != 0 {
      exit(1)
    }
  }
}
